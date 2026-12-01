/*
 * ssf2t: the Linux window program (64-bit, SDL3 + OpenGL). Linux counterpart of the Windows UI thread:
 * window, video filters, artwork, F1 settings menu, keyboard, gamepads, sound output, setup, patches.
 *
 * The game itself runs in ssf2t-core (32-bit, see core_linux.c), started by this program. The two share one
 * memory block (memfd): the frame buffer, palette, keyboard queue, settings and a sound ring, followed by the
 * game image, so the gamepad / menu code reads the game's key tables exactly as on Windows.
 *
 * Data folder (everything the setup creates, ssf2t.ini, artwork, patches, screenshots):
 *   SSF2T_HOME if set; inside an AppImage the folder "ssf2t-data" next to the .AppImage file;
 *   otherwise the folder of this program. If that is not writable: ~/.local/share/ssf2t.
 */
#include "compat_posix.h"
#include <SDL3/SDL.h>
#include <spawn.h>
#include <sys/wait.h>
#include <libgen.h>
extern char **environ;

#define SSF2T_SHM
#include "shared.h"
#include "gamepad.h"
#include "video_gl.h"
static char g_base_dir[MAX_PATH], g_exe_dir[MAX_PATH];
#include "artwork_gl.h"
#include "panels_gl.h"
#include "menu.h"
#include "setup.h"

static SDL_Window *g_win;
static pid_t g_core_pid;
static int g_shm_fd = -1;

/* ------------------------------------------------------------------ platform hooks used by menu.h */
static void platform_fullscreen(int on) { if (g_win) SDL_SetWindowFullscreen(g_win, on); }
static void open_folder(const char *dir)
{
    char p[MAX_PATH * 2]; xpath(dir, p);
    char *argv[] = { "xdg-open", p, NULL }; pid_t pid;
    if (posix_spawnp(&pid, "xdg-open", NULL, NULL, argv, environ) != 0) lg("cannot run xdg-open");
}

/* ------------------------------------------------------------------ gamepads: SDL behind an XInput-style reader */
static SDL_Gamepad *g_gp[2];
static void gp_added(SDL_JoystickID id)
{
    for (int i = 0; i < 2; i++) if (g_gp[i] && SDL_GetGamepadID(g_gp[i]) == id) return;
    for (int i = 0; i < 2; i++) if (!g_gp[i]) {
        g_gp[i] = SDL_OpenGamepad(id);
        if (g_gp[i]) lg("gamepad %d: %s", i + 1, SDL_GetGamepadName(g_gp[i]));
        return;
    }
}
static void gp_removed(SDL_JoystickID id)
{
    for (int i = 0; i < 2; i++) if (g_gp[i] && SDL_GetGamepadID(g_gp[i]) == id) { SDL_CloseGamepad(g_gp[i]); g_gp[i] = NULL; }
}
static DWORD WINAPI sdl_get_state(DWORD i, XSTATE *st)
{
    if (i > 1 || !g_gp[i]) return 1167;   /* ERROR_DEVICE_NOT_CONNECTED */
    SDL_Gamepad *g = g_gp[i]; XPAD *x = &st->Gamepad; WORD b = 0;
    static const struct { SDL_GamepadButton s; WORD x; } map[] = {
        { SDL_GAMEPAD_BUTTON_DPAD_UP, XB_UP }, { SDL_GAMEPAD_BUTTON_DPAD_DOWN, XB_DOWN }, { SDL_GAMEPAD_BUTTON_DPAD_LEFT, XB_LEFT },
        { SDL_GAMEPAD_BUTTON_DPAD_RIGHT, XB_RIGHT }, { SDL_GAMEPAD_BUTTON_START, XB_START }, { SDL_GAMEPAD_BUTTON_BACK, XB_BACK },
        { SDL_GAMEPAD_BUTTON_LEFT_STICK, 0x0040 }, { SDL_GAMEPAD_BUTTON_RIGHT_STICK, 0x0080 },
        { SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, XB_LB }, { SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, XB_RB },
        { SDL_GAMEPAD_BUTTON_SOUTH, XB_A }, { SDL_GAMEPAD_BUTTON_EAST, XB_B }, { SDL_GAMEPAD_BUTTON_WEST, XB_X }, { SDL_GAMEPAD_BUTTON_NORTH, XB_Y },
    };
    for (size_t k = 0; k < sizeof map / sizeof map[0]; k++) if (SDL_GetGamepadButton(g, map[k].s)) b |= map[k].x;
    x->wButtons = b;
    x->bLeftTrigger = (BYTE)(SDL_GetGamepadAxis(g, SDL_GAMEPAD_AXIS_LEFT_TRIGGER) / 129);
    x->bRightTrigger = (BYTE)(SDL_GetGamepadAxis(g, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) / 129);
    int lx = SDL_GetGamepadAxis(g, SDL_GAMEPAD_AXIS_LEFTX), ly = -(int)SDL_GetGamepadAxis(g, SDL_GAMEPAD_AXIS_LEFTY) - 1;   /* XInput: up = positive */
    x->sThumbLX = (SHORT)lx; x->sThumbLY = (SHORT)(ly < -32768 ? -32768 : ly > 32767 ? 32767 : ly);
    st->dwPacketNumber++;
    return 0;
}
static void pad_init(void) { pXInputGetState = sdl_get_state; lg("gamepad: SDL3"); }

/* ------------------------------------------------------------------ keyboard: SDL scancode -> PC set 1 (0x100 = E0 prefix) */
static uint16_t g_scmap[SDL_SCANCODE_COUNT];
static void scmap_init(void)
{
    static const struct { SDL_Scancode s; uint16_t p; } m[] = {
        { SDL_SCANCODE_ESCAPE, 0x01 }, { SDL_SCANCODE_1, 0x02 }, { SDL_SCANCODE_2, 0x03 }, { SDL_SCANCODE_3, 0x04 }, { SDL_SCANCODE_4, 0x05 },
        { SDL_SCANCODE_5, 0x06 }, { SDL_SCANCODE_6, 0x07 }, { SDL_SCANCODE_7, 0x08 }, { SDL_SCANCODE_8, 0x09 }, { SDL_SCANCODE_9, 0x0a },
        { SDL_SCANCODE_0, 0x0b }, { SDL_SCANCODE_MINUS, 0x0c }, { SDL_SCANCODE_EQUALS, 0x0d }, { SDL_SCANCODE_BACKSPACE, 0x0e },
        { SDL_SCANCODE_TAB, 0x0f }, { SDL_SCANCODE_Q, 0x10 }, { SDL_SCANCODE_W, 0x11 }, { SDL_SCANCODE_E, 0x12 }, { SDL_SCANCODE_R, 0x13 },
        { SDL_SCANCODE_T, 0x14 }, { SDL_SCANCODE_Y, 0x15 }, { SDL_SCANCODE_U, 0x16 }, { SDL_SCANCODE_I, 0x17 }, { SDL_SCANCODE_O, 0x18 },
        { SDL_SCANCODE_P, 0x19 }, { SDL_SCANCODE_LEFTBRACKET, 0x1a }, { SDL_SCANCODE_RIGHTBRACKET, 0x1b }, { SDL_SCANCODE_RETURN, 0x1c },
        { SDL_SCANCODE_LCTRL, 0x1d }, { SDL_SCANCODE_A, 0x1e }, { SDL_SCANCODE_S, 0x1f }, { SDL_SCANCODE_D, 0x20 }, { SDL_SCANCODE_F, 0x21 },
        { SDL_SCANCODE_G, 0x22 }, { SDL_SCANCODE_H, 0x23 }, { SDL_SCANCODE_J, 0x24 }, { SDL_SCANCODE_K, 0x25 }, { SDL_SCANCODE_L, 0x26 },
        { SDL_SCANCODE_SEMICOLON, 0x27 }, { SDL_SCANCODE_APOSTROPHE, 0x28 }, { SDL_SCANCODE_GRAVE, 0x29 }, { SDL_SCANCODE_LSHIFT, 0x2a },
        { SDL_SCANCODE_BACKSLASH, 0x2b }, { SDL_SCANCODE_Z, 0x2c }, { SDL_SCANCODE_X, 0x2d }, { SDL_SCANCODE_C, 0x2e }, { SDL_SCANCODE_V, 0x2f },
        { SDL_SCANCODE_B, 0x30 }, { SDL_SCANCODE_N, 0x31 }, { SDL_SCANCODE_M, 0x32 }, { SDL_SCANCODE_COMMA, 0x33 }, { SDL_SCANCODE_PERIOD, 0x34 },
        { SDL_SCANCODE_SLASH, 0x35 }, { SDL_SCANCODE_RSHIFT, 0x36 }, { SDL_SCANCODE_KP_MULTIPLY, 0x37 }, { SDL_SCANCODE_LALT, 0x38 },
        { SDL_SCANCODE_SPACE, 0x39 }, { SDL_SCANCODE_CAPSLOCK, 0x3a }, { SDL_SCANCODE_F1, 0x3b }, { SDL_SCANCODE_F2, 0x3c }, { SDL_SCANCODE_F3, 0x3d },
        { SDL_SCANCODE_F4, 0x3e }, { SDL_SCANCODE_F5, 0x3f }, { SDL_SCANCODE_F6, 0x40 }, { SDL_SCANCODE_F7, 0x41 }, { SDL_SCANCODE_F8, 0x42 },
        { SDL_SCANCODE_F9, 0x43 }, { SDL_SCANCODE_F10, 0x44 }, { SDL_SCANCODE_NUMLOCKCLEAR, 0x45 }, { SDL_SCANCODE_SCROLLLOCK, 0x46 },
        { SDL_SCANCODE_KP_7, 0x47 }, { SDL_SCANCODE_KP_8, 0x48 }, { SDL_SCANCODE_KP_9, 0x49 }, { SDL_SCANCODE_KP_MINUS, 0x4a },
        { SDL_SCANCODE_KP_4, 0x4b }, { SDL_SCANCODE_KP_5, 0x4c }, { SDL_SCANCODE_KP_6, 0x4d }, { SDL_SCANCODE_KP_PLUS, 0x4e },
        { SDL_SCANCODE_KP_1, 0x4f }, { SDL_SCANCODE_KP_2, 0x50 }, { SDL_SCANCODE_KP_3, 0x51 }, { SDL_SCANCODE_KP_0, 0x52 },
        { SDL_SCANCODE_KP_PERIOD, 0x53 }, { SDL_SCANCODE_NONUSBACKSLASH, 0x56 }, { SDL_SCANCODE_F11, 0x57 }, { SDL_SCANCODE_F12, 0x58 },
        { SDL_SCANCODE_KP_ENTER, 0x11c }, { SDL_SCANCODE_RCTRL, 0x11d }, { SDL_SCANCODE_KP_DIVIDE, 0x135 }, { SDL_SCANCODE_RALT, 0x138 },
        { SDL_SCANCODE_HOME, 0x147 }, { SDL_SCANCODE_UP, 0x148 }, { SDL_SCANCODE_PAGEUP, 0x149 }, { SDL_SCANCODE_LEFT, 0x14b },
        { SDL_SCANCODE_RIGHT, 0x14d }, { SDL_SCANCODE_END, 0x14f }, { SDL_SCANCODE_DOWN, 0x150 }, { SDL_SCANCODE_PAGEDOWN, 0x151 },
        { SDL_SCANCODE_INSERT, 0x152 }, { SDL_SCANCODE_DELETE, 0x153 }, { SDL_SCANCODE_LGUI, 0x15b }, { SDL_SCANCODE_RGUI, 0x15c },
    };
    for (size_t i = 0; i < sizeof m / sizeof m[0]; i++) g_scmap[m[i].s] = m[i].p;
}
static int vk_of(SDL_Scancode s)
{
    switch (s) {
    case SDL_SCANCODE_UP: return VK_UP; case SDL_SCANCODE_DOWN: return VK_DOWN; case SDL_SCANCODE_LEFT: return VK_LEFT;
    case SDL_SCANCODE_RIGHT: return VK_RIGHT; case SDL_SCANCODE_RETURN: case SDL_SCANCODE_KP_ENTER: return VK_RETURN;
    case SDL_SCANCODE_SPACE: return VK_SPACE; case SDL_SCANCODE_ESCAPE: return VK_ESCAPE; case SDL_SCANCODE_F1: return VK_F1;
    default: return 0;
    }
}

/* ------------------------------------------------------------------ sound: the game process mixes, SDL plays */
static SDL_AudioStream *g_audio;
static void SDLCALL audio_cb(void *ud, SDL_AudioStream *s, int additional, int total)
{
    (void)ud; (void)total;
    static int16_t buf[4096 * 2];
    int frames = additional / 4;
    while (frames > 0) {
        int n = frames > 4096 ? 4096 : frames;
        uint32_t w = __atomic_load_n(&g_sh->audio_w, __ATOMIC_ACQUIRE), r = g_sh->audio_r, avail = w - r;
        uint32_t k = avail < (uint32_t)n ? avail : (uint32_t)n;
        for (uint32_t i = 0; i < k; i++) { uint32_t j = (r + i) & (AUDIO_RING - 1); buf[i * 2] = g_sh->audio[j * 2]; buf[i * 2 + 1] = g_sh->audio[j * 2 + 1]; }
        memset(buf + k * 2, 0, (n - k) * 4);   /* the game process is late: silence */
        __atomic_store_n(&g_sh->audio_r, r + k, __ATOMIC_RELEASE);
        SDL_PutAudioStreamData(s, buf, n * 4);
        frames -= n;
    }
}
static void audio_init(void)
{
    SDL_AudioSpec spec = { SDL_AUDIO_S16, 2, 44100 };
    g_audio = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, audio_cb, NULL);
    if (!g_audio) { lg("audio: no output device (%s): the game runs silent", SDL_GetError()); return; }
    SDL_ResumeAudioStreamDevice(g_audio);
    lg("audio: SDL output open (44,1 kHz stereo, %s)", SDL_GetCurrentAudioDriver());
}
/* without an output device the sound is still consumed in real time, so the music keeps the game's pace */
static void audio_drain_silent(void)
{
    static uint64_t last; uint64_t now = SDL_GetTicksNS();
    if (!last) { last = now; return; }
    uint32_t n = (uint32_t)((now - last) * 44100 / 1000000000ull);
    if (!n) return;
    last += (uint64_t)n * 1000000000ull / 44100;
    uint32_t w = g_sh->audio_w, r = g_sh->audio_r;
    g_sh->audio_r = r + (w - r < n ? w - r : n);
}

/* ------------------------------------------------------------------ dialogs */
static void black_frame(void);
static int msgbox(const char *text, int kind)   /* kind 0 = OK, 1 = OK/Cancel, 2 = Yes/No, 3 = error; returns 1 = OK/Yes */
{
    SDL_MessageBoxButtonData b[2] = {
        { SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT, 1, kind == 2 ? T(S_O_YES) : "OK" },
        { SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT, 0, kind == 2 ? T(S_O_NO) : "Cancel" } };
    SDL_MessageBoxData d = { kind == 3 ? SDL_MESSAGEBOX_ERROR : SDL_MESSAGEBOX_INFORMATION, g_win, T(S_SETUP_TITLE), text,
                             kind == 1 || kind == 2 ? 2 : 1, b, NULL };
    int id = 0;
    if (!SDL_ShowMessageBox(&d, &id)) { lg("message box failed (%s): %s", SDL_GetError(), text); return kind == 0 || kind == 3; }
    return id == 1;
}
typedef struct { volatile int done, failed; char path[MAX_PATH]; } DLG;
static void SDLCALL dlg_cb(void *ud, const char *const *list, int filter)
{
    (void)filter; DLG *d = ud;
    if (!list) { d->failed = 1; lg("file dialog: %s", SDL_GetError()); }
    else if (list[0]) snprintf(d->path, sizeof d->path, "%s", list[0]);
    d->done = 1;
}
static void dlg_wait(DLG *d)
{
    while (!d->done) { SDL_Event e; while (SDL_PollEvent(&e)) ; black_frame(); SDL_Delay(15); }
    if (d->failed) msgbox("No file dialog is available on this system (it needs xdg-desktop-portal or zenity).\n\n"
                          "Run the program from a terminal instead:\n  ssf2t --setup /path/to/your/disc.cue", 3);
}
static int pick_image(char *out)
{
    SDL_DialogFileFilter f[2] = { { T(S_SETUP_FILTER_IMG), "cue;mds;ccd;nrg;iso;bin;img;mdf" }, { T(S_SETUP_FILTER_ALL), "*" } };
    DLG d = { 0 };
    SDL_ShowOpenFileDialog(dlg_cb, &d, g_win, f, 2, NULL, false);
    dlg_wait(&d);
    snprintf(out, MAX_PATH, "%s", d.path);
    return out[0] != 0;
}
static int pick_folder(char *out)
{
    DLG d = { 0 };
    SDL_ShowOpenFolderDialog(dlg_cb, &d, g_win, NULL, false);
    dlg_wait(&d);
    snprintf(out, MAX_PATH, "%s", d.path);
    return out[0] != 0;
}

/* a screen with a title and a line of text (setup progress), drawn with the menu font */
static void status_screen(const char *title, const char *msg)
{
    memset(g_ovl, 0, sizeof g_ovl);
    ovl_rect(0, 0, OVL_W, OVL_H, RGBA(12, 14, 34, 255));
    ovl_rect(0, 150, OVL_W, 2, RGBA(240, 180, 40, 255)); ovl_rect(0, 250, OVL_W, 2, RGBA(240, 180, 40, 255));
    ovl_text((OVL_W - text_w(title)) / 2, 170, title, RGBA(255, 210, 60, 0));
    ovl_text((OVL_W - text_w(msg)) / 2, 210, msg, RGBA(220, 220, 230, 0));
    g_ovl_dirty = 1;
}
static void black_frame(void)
{
    static uint8_t vga[64000], pal[768];
    if (g_gl_ok) gl_present(g_win, vga, pal, 1);
}

/* first run (no game\SF2TURBO.EXE) or --setup: same questions and same work as the Windows setup */
static int setup_main(const char *base, const char *src)
{
    static SETUPJOB j; memset(&j, 0, sizeof j);
    snprintf(j.base, sizeof j.base, "%s", base);
    int quiet = getenv("SF2T_SETUP_QUIET") != NULL;
    if (src) {
        DWORD a = GetFileAttributesA(src);
        if (a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY)) snprintf(j.folder, sizeof j.folder, "%s", src);
        else snprintf(j.image, sizeof j.image, "%s", src);
        const char *img2 = getenv("SF2T_SETUP_IMAGE");   /* folder + image (tests) */
        if (j.folder[0] && img2) snprintf(j.image, sizeof j.image, "%s", img2);
    } else {
        status_screen(T(S_SETUP_TITLE), ""); black_frame();
        if (!msgbox(T(S_SETUP_WELCOME), 1)) return 0;
        if (!pick_image(j.image)) {
            if (!msgbox(T(S_SETUP_ASK_FOLDER), 2) || !pick_folder(j.folder)) return 0;
            if (msgbox(T(S_SETUP_ASK_AUDIO), 2)) pick_image(j.image);
        }
    }
    lg("setup: base %s, image '%s', folder '%s'", j.base, j.image, j.folder);
    HANDLE th = CreateThread(NULL, 0, setup_worker, &j, 0, NULL);
    LONG shown = -1;
    while (WaitForSingleObject(th, 0) == WAIT_TIMEOUT) {
        SDL_Event e; while (SDL_PollEvent(&e)) ;
        if (shown != g_setup_status_n) { shown = g_setup_status_n; char st[512]; snprintf(st, sizeof st, "%s", g_setup_status); status_screen(T(S_SETUP_TITLE), st); }
        black_frame(); SDL_Delay(15);
    }
    char m[800];
    if (!j.ok) {
        snprintf(m, sizeof m, T(S_SETUP_FAILED), j.err); lg("setup FAILED: %s", j.err);
        if (!quiet) msgbox(m, 3);
        return 0;
    }
    snprintf(m, sizeof m, T(j.audio_tracks ? S_SETUP_DONE : S_SETUP_DONE_NOAUDIO), j.ver);
    lg("setup OK: %s, %d audio tracks", j.ver, j.audio_tracks);
    if (!quiet) msgbox(m, 0);
    return 1;
}

/* ------------------------------------------------------------------ folders */
static int dir_writable(const char *d) { return access(d, W_OK) == 0; }
static void mkdir_p(const char *d)
{
    char p[MAX_PATH]; snprintf(p, sizeof p, "%s", d);
    for (char *c = p + 1; *c; c++) if (*c == '/') { *c = 0; mkdir(p, 0755); *c = '/'; }
    mkdir(p, 0755);
}
static void find_folders(void)
{
    char exe[MAX_PATH]; ssize_t n = readlink("/proc/self/exe", exe, sizeof exe - 1);
    exe[n > 0 ? n : 0] = 0;
    snprintf(g_exe_dir, sizeof g_exe_dir, "%s", n > 0 ? dirname(exe) : ".");
    const char *home = getenv("SSF2T_HOME"), *ai = getenv("APPIMAGE");
    if (home && *home) snprintf(g_base_dir, sizeof g_base_dir, "%s", home);
    else if (ai && *ai) { char t[MAX_PATH]; snprintf(t, sizeof t, "%s", ai); snprintf(g_base_dir, sizeof g_base_dir, "%s/ssf2t-data", dirname(t)); }
    else snprintf(g_base_dir, sizeof g_base_dir, "%s", g_exe_dir);
    mkdir_p(g_base_dir);
    if (!dir_writable(g_base_dir)) {
        const char *x = getenv("XDG_DATA_HOME");
        if (x && *x) snprintf(g_base_dir, sizeof g_base_dir, "%s/ssf2t", x);
        else snprintf(g_base_dir, sizeof g_base_dir, "%s/.local/share/ssf2t", getenv("HOME") ? getenv("HOME") : ".");
        mkdir_p(g_base_dir);
    }
    /* first run: the example bezel shipped with the program */
    char art[MAX_PATH]; snprintf(art, sizeof art, "%s/artwork", g_base_dir);
    struct stat st;
    if (stat(art, &st) != 0) {
        mkdir_p(art);
        static const char *const ex[] = { "example_cabinet.png", "example_panels.png" };
        for (int i = 0; i < 2; i++) {
            char src[MAX_PATH], dst[MAX_PATH];
            snprintf(src, sizeof src, "%s/../share/ssf2t/artwork/%s", g_exe_dir, ex[i]);
            if (stat(src, &st) != 0) snprintf(src, sizeof src, "%s/artwork/%s", g_exe_dir, ex[i]);
            snprintf(dst, sizeof dst, "%s/%s", art, ex[i]);
            if (stat(src, &st) == 0) CopyFileA(src, dst, TRUE);
        }
    }
}

/* ------------------------------------------------------------------ the game process */
static int core_start(void)
{
    g_shm_fd = memfd_create("ssf2t", 0);   /* inherited by the game process */
    if (g_shm_fd < 0 || ftruncate(g_shm_fd, SHM_HDR_SIZE + SHM_IMAGE_MAX) != 0) { lg("memfd_create failed"); return 0; }
    void *m = mmap(NULL, SHM_HDR_SIZE + SHM_IMAGE_MAX, PROT_READ | PROT_WRITE, MAP_SHARED, g_shm_fd, 0);
    if (m == MAP_FAILED) { lg("cannot map the shared memory"); return 0; }
    g_sh = m;
    g_sh->magic = SHM_MAGIC; g_sh->size = sizeof(SHARED); g_sh->version = -1;
    g_sh->framelimit = 1; g_sh->sfx_gain = 200; g_sh->music_vol = 100; g_sh->pal_dirty = 1;
    return 1;
}
static int core_spawn(int nargs, char **args)
{
    char core[MAX_PATH], fd[16];
    snprintf(core, sizeof core, "%s/ssf2t-core", g_exe_dir); snprintf(fd, sizeof fd, "%d", g_shm_fd);
    char *argv[80]; int k = 0;
    argv[k++] = core; argv[k++] = "--base"; argv[k++] = g_base_dir; argv[k++] = "--shm"; argv[k++] = fd;
    for (int i = 0; i < nargs && k < 78; i++) argv[k++] = args[i];
    argv[k] = NULL;
    int r = posix_spawn(&g_core_pid, core, NULL, NULL, argv, environ);
    if (r) {
        lg("cannot start %s: %s", core, strerror(r));
        char m[600];
        snprintf(m, sizeof m, r == ENOEXEC || r == EINVAL ?
                 "This system cannot run 32-bit programs, which the game needs (the kernel option IA32_EMULATION is off).\n\n%s" :
                 "Cannot start the game process:\n%s", r == ENOEXEC || r == EINVAL ? core : strerror(r));
        msgbox(m, 3);
        return 0;
    }
    lg("game process started (pid %d)", (int)g_core_pid);
    return 1;
}
static void core_kill(void) { if (g_core_pid > 0) { kill(g_core_pid, SIGKILL); waitpid(g_core_pid, NULL, 0); g_core_pid = 0; } }

/* ------------------------------------------------------------------ input */
static void screenshot(void)
{
    char nm[MAX_PATH]; SYSTEMTIME t; GetLocalTime(&t);
    snprintf(nm, MAX_PATH, "%s\\screenshots", g_base_dir); CreateDirectoryA(nm, NULL);
    snprintf(nm, MAX_PATH, "%s\\screenshots\\ssf2t_%04d%02d%02d_%02d%02d%02d.bmp", g_base_dir, t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond);
    char p[MAX_PATH * 2]; xpath(nm, p); snprintf(g_capture_path, sizeof g_capture_path, "%s", p);
    g_capture_req = 1;
    lg("screenshot: %s", nm);
}
static uint64_t g_close_deadline;
static void request_close(void)
{
    lg("window closed");
    if (V && g_base && g_core_pid > 0 && !g_close_req) { g_close_req = 1; g_close_deadline = SDL_GetTicks() + 2000; return; }   /* the game saves and exits */
    core_kill(); cfg_save(); ExitProcess(0);
}
static void key_event(const SDL_KeyboardEvent *k)
{
    int down = k->down, rep = k->repeat;
    SDL_Scancode s = k->scancode;
    int alt = (k->mod & SDL_KMOD_ALT) != 0;
    if (down && !rep && s == SDL_SCANCODE_F1) { if (V && g_base) menu_set_open(!g_menu_open); return; }
    if (down && !rep && s == SDL_SCANCODE_F12) { screenshot(); return; }
    if (down && !rep && alt && (s == SDL_SCANCODE_RETURN || s == SDL_SCANCODE_KP_ENTER)) { set_fullscreen(!g_fullscreen); cfg_save(); return; }
    if (s == SDL_SCANCODE_F1 || s == SDL_SCANCODE_F12) return;
    if (g_menu_open) { if (down && vk_of(s)) menu_vk(vk_of(s)); return; }
    if (s == SDL_SCANCODE_PAUSE) return;   /* not passed on: sending the game its pause code broke version 1.0's controls */
    if (rep) return;                       /* autorepeat: the game reads the key state */
    uint16_t sc = g_scmap[s];
    if (!sc || !V) return;
    if (sc & 0x100) kq_push(0xe0);
    kq_push((uint8_t)((sc & 0x7f) | (down ? 0 : 0x80)));
}

/* test options, as on Windows: SF2T_SHOT, SF2T_SHOTFINAL, SF2T_EXIT, SF2T_AUTOKEY, SF2T_AUTOVK, SF2T_RAWSC,
   SF2T_CLOSEAT, SF2T_WATCH, SF2T_POKE, SF2T_MEMDUMP, SF2T_WINSIZE (and SF2T_FAKEPAD in gamepad.h) */
static void test_hooks(LONG last)
{
    LONG f = g_frames;
    static const char *md; static int md_init; if (!md_init) { md = getenv("SF2T_MEMDUMP"); md_init = 1; }
    if (md && last >= 0 && g_base) for (const char *q = md; *q; ) {
        long fr = strtol(q, (char **)&q, 10); if (*q == ',') q++;
        if (fr > last && fr <= f) { char nm[64]; sprintf(nm, "memdump_%05ld.bin", fr); FILE *o = fopen(nm, "wb"); if (o) { fwrite(G(0x210000), 1, 0xf0000, o); fclose(o); } }
        if (!fr) break;
    }
    static int shot_every = -1, final_shots; if (shot_every < 0) { shot_every = getenv("SF2T_SHOT") ? atoi(getenv("SF2T_SHOT")) : 0; final_shots = getenv("SF2T_SHOTFINAL") != NULL; }
    if (shot_every && last >= 0 && f / shot_every != last / shot_every) {
        char nm[64];
        if (final_shots) { sprintf(nm, "final_%05ld.bmp", (long)f); char p[MAX_PATH * 2]; snprintf(g_capture_path, sizeof g_capture_path, "%s", xpath(nm, p)); g_capture_req = 1; }
        else { sprintf(nm, "shot_%05ld.bmp", (long)f); save_bmp(nm); }
    }
    static long ca = -2; if (ca == -2) { const char *e = getenv("SF2T_CLOSEAT"); ca = e ? atol(e) : -1; }
    if (ca > 0 && f >= ca) { ca = -1; request_close(); }
    static uint32_t wa[16]; static int wn = -1, wv[16];
    if (wn < 0) { wn = 0; const char *e = getenv("SF2T_WATCH");
        while (e && *e && wn < 16) { char *q; wa[wn] = strtoul(e, &q, 16); wv[wn++] = -1; if (q == e) break; e = *q == ',' ? q + 1 : q; } }
    if (V && g_base) for (int i = 0; i < wn; i++) { int v = G8(wa[i]); if (v != wv[i]) { wv[i] = v; lg("WATCH f%ld %06x=%02x", (long)f, wa[i], v); } }
    /* SF2T_POKE=frame:addr:word,... writes a game word at that frame */
    static long pf[32]; static uint32_t pa[32], pv[32]; static int pn = -1, pi;
    if (pn < 0) { pn = 0; const char *e = getenv("SF2T_POKE");
        while (e && *e && pn < 32) { char *q; pf[pn] = strtol(e, &q, 10); if (*q != ':') break; pa[pn] = strtoul(q + 1, &q, 16); if (*q != ':') break;
            pv[pn++] = strtoul(q + 1, &q, 16); e = *q == ',' ? q + 1 : q; } }
    while (V && g_base && pi < pn && f >= pf[pi]) { G16(pa[pi]) = (uint16_t)pv[pi]; lg("POKE f%ld %06x=%04x", (long)f, pa[pi], pv[pi]); pi++; }
    static long rf[64]; static int rb[64], rn = -1, ri;
    if (rn < 0) { rn = 0; const char *e = getenv("SF2T_RAWSC");
        while (e && *e && rn < 64) { char *q; rf[rn] = strtol(e, &q, 10); if (*q != ':') break; rb[rn++] = (int)strtol(q + 1, &q, 16); e = *q == ',' ? q + 1 : q; } }
    while (ri < rn && f >= rf[ri]) kq_push((uint8_t)rb[ri++]);
    static long ak_f[64]; static int ak_sc[64], ak_n = -1, ak_i;
    if (ak_n < 0) { ak_n = 0; const char *e = getenv("SF2T_AUTOKEY");
        while (e && *e && ak_n < 64) { char *q; ak_f[ak_n] = strtol(e, &q, 10); if (*q != ':') break; ak_sc[ak_n++] = (int)strtol(q + 1, &q, 16); e = *q == ',' ? q + 1 : q; } }
    while (ak_i < ak_n && f >= ak_f[ak_i]) {
        kq_push((uint8_t)ak_sc[ak_i]); kq_push((uint8_t)(ak_sc[ak_i] | 0x80));
        lg("AUTOKEY frame %ld: scancode 0x%02x", (long)f, ak_sc[ak_i]); ak_i++;
    }
    static long av_f[64]; static int av_vk[64], av_n = -1, av_i;
    if (av_n < 0) { av_n = 0; const char *e = getenv("SF2T_AUTOVK");
        while (e && *e && av_n < 64) { char *q; av_f[av_n] = strtol(e, &q, 10); if (*q != ':') break; av_vk[av_n++] = (int)strtol(q + 1, &q, 16); e = *q == ',' ? q + 1 : q; } }
    while (av_i < av_n && f >= av_f[av_i] && V && g_base) {
        int vk = av_vk[av_i];
        if (vk == VK_F1) menu_set_open(!g_menu_open);
        else if (vk == VK_F12) screenshot();
        else if (g_menu_open) menu_vk(vk);
        lg("AUTOVK frame %ld: vk 0x%02x", (long)f, vk); av_i++;
    }
    static int exit_after = -1; if (exit_after < 0) exit_after = getenv("SF2T_EXIT") ? atoi(getenv("SF2T_EXIT")) : 0;
    if (exit_after && f > exit_after * 70) { lg("SF2T_EXIT: exit after %d s (frame %ld)", exit_after, (long)f); save_bmp("ultimo_frame.bmp"); core_kill(); ExitProcess(0); }
}

/* window icon (X11 taskbars; Wayland takes it from the .desktop file) */
static void set_icon(void)
{
    const char *cand[] = { "../share/icons/hicolor/256x256/apps/ssf2t.png", "../res/ssf2t.png", "res/ssf2t.png" };
    for (int i = 0; i < 3; i++) {
        char p[MAX_PATH]; snprintf(p, sizeof p, "%s/%s", g_exe_dir, cand[i]);
        FILE *f = fopen(p, "rb"); if (!f) continue;
        fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
        uint8_t *b = malloc(n > 0 ? n : 1); size_t got = fread(b, 1, n > 0 ? n : 0, f); fclose(f);
        int w, h, ch; uint8_t *px = stbi_load_from_memory(b, (int)got, &w, &h, &ch, 4); free(b);
        if (!px) continue;
        SDL_Surface *s = SDL_CreateSurfaceFrom(w, h, SDL_PIXELFORMAT_RGBA32, px, w * 4);
        if (s) { SDL_SetWindowIcon(g_win, s); SDL_DestroySurface(s); }
        stbi_image_free(px);
        return;
    }
}

/* ------------------------------------------------------------------ main */
int main(int argc, char **argv)
{
    InitializeCriticalSection(&g_logcs);
    find_folders();
    compat_set_base(g_base_dir);
    char logp[MAX_PATH]; snprintf(logp, MAX_PATH, "%s\\ssf2t.log", g_base_dir);
    { FILE *t = fopen(logp, "w"); if (t) fclose(t); }   /* both processes append to the same log */
    g_log = fopen(logp, "a");
    lg("SSF2T loader, Linux (%s %s) in %s", __DATE__, __TIME__, g_base_dir);
    lang_init();

    int force_setup = 0; const char *setup_src = NULL;
    char *user_args[64]; int nuser = 0;
    for (int i = 1; i < argc; i++) {
        if (!strcasecmp(argv[i], "--setup")) { force_setup = 1; if (i + 1 < argc && argv[i + 1][0] != '-') setup_src = argv[++i]; continue; }
        if (nuser < 64) user_args[nuser++] = argv[i];
    }

    SDL_SetAppMetadata("Super Street Fighter II Turbo", "1.0", "ssf2t");
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMEPAD)) {
        lg("SDL_Init failed: %s", SDL_GetError());
        fprintf(stderr, "SSF2T: cannot open a window (%s)\n", SDL_GetError());
        return 1;
    }
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3); SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    int win_w = 320 * 3, win_h = 240 * 3;
    {   /* test: SF2T_WINSIZE=WxH, the starting window size (e.g. widescreen under the offscreen driver) */
        const char *e = getenv("SF2T_WINSIZE"); int w, h;
        if (e && sscanf(e, "%dx%d", &w, &h) == 2 && w > 0 && h > 0) { win_w = w; win_h = h; }
    }
    g_win = SDL_CreateWindow("Super Street Fighter II Turbo - loader", win_w, win_h, SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE);
    SDL_GLContext gl = g_win ? SDL_GL_CreateContext(g_win) : NULL;
    if (!g_win || !gl) {
        lg("window / OpenGL 3.3 context: %s", SDL_GetError());
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "SSF2T", "Cannot create an OpenGL 3.3 window. Check the graphics drivers.", NULL);
        return 1;
    }
    set_icon();
    SDL_GL_MakeCurrent(g_win, gl);
    SDL_GL_SetSwapInterval(1);
    g_gl_ok = gl_init();
    if (!g_gl_ok) { SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "SSF2T", "OpenGL 3.3 initialisation failed: see ssf2t.log.", g_win); return 1; }
    scmap_init();

    /* setup: on first run (no game\SF2TURBO.EXE) or when asked with --setup [image or folder] */
    char game_dir[MAX_PATH], exe_path[MAX_PATH];
    snprintf(game_dir, MAX_PATH, "%s\\game", g_base_dir);
    snprintf(exe_path, MAX_PATH, "%s\\SF2TURBO.EXE", game_dir);
    if (force_setup || GetFileAttributesA(exe_path) == INVALID_FILE_ATTRIBUTES) {
        if (!setup_main(g_base_dir, setup_src)) return 1;
        if (getenv("SF2T_SETUP_ONLY")) return 0;
    }
    {   /* patches dropped in later are applied at the next start, no new setup needed */
        int n = patches_apply(g_base_dir, game_dir);
        if (n) lg("%d patch(es) applied at start", n);
    }
    if (!core_start()) return 1;
    cfg_load();
    art_load();
    if (g_fullscreen) set_fullscreen(1);
    pad_init();
    audio_init();
    if (!core_spawn(nuser, user_args)) return 1;
    SetCurrentDirectoryA(game_dir);   /* test screenshots land in game\, as on Windows */

    LONG last = -1;
    for (;;) {
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            switch (e.type) {
            case SDL_EVENT_QUIT: case SDL_EVENT_WINDOW_CLOSE_REQUESTED: request_close(); break;
            case SDL_EVENT_KEY_DOWN: case SDL_EVENT_KEY_UP: key_event(&e.key); break;
            case SDL_EVENT_GAMEPAD_ADDED: gp_added(e.gdevice.which); break;
            case SDL_EVENT_GAMEPAD_REMOVED: gp_removed(e.gdevice.which); break;
            case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED: case SDL_EVENT_WINDOW_EXPOSED: g_ovl_dirty = 1; break;
            }
        }
        /* the game image becomes readable here once the game process has loaded it */
        if (!V && g_sh->version >= 0) {
            V = &g_versions[g_sh->version];
            g_base = (uint8_t *)g_sh + SHM_HDR_SIZE;
            lg("game version (from the game process): %s", V->name);
        }
        int status;
        if (g_core_pid > 0 && waitpid(g_core_pid, &status, WNOHANG) == g_core_pid) {
            g_core_pid = 0;
            lg("game process ended (%s %d)", WIFEXITED(status) ? "exit" : "signal", WIFEXITED(status) ? WEXITSTATUS(status) : WTERMSIG(status));
            if (g_sh->message[0]) msgbox(g_sh->message, 3);
            else if (!g_close_req && !(WIFEXITED(status) && WEXITSTATUS(status) == 0)) msgbox("The game stopped unexpectedly: see ssf2t.log.", 3);
            cfg_save();
            ExitProcess(0);
        }
        if (g_close_deadline && SDL_GetTicks() > g_close_deadline) { lg("closing: the game did not answer, quitting without saving"); core_kill(); ExitProcess(0); }
        if (!g_audio) audio_drain_silent();
        if (V && g_base) {
            test_hooks(last);
            pad_poll();
            SDL_WindowFlags wf = SDL_GetWindowFlags(g_win);
            akuma_shortcut((wf & SDL_WINDOW_INPUT_FOCUS) && SDL_GetKeyboardState(NULL)[SDL_SCANCODE_TAB]);
            super_shortcut((wf & SDL_WINDOW_INPUT_FOCUS) && SDL_GetKeyboardState(NULL)[SDL_SCANCODE_BACKSPACE]);
        }
        LONG f = g_frames;
        if (f != last || g_ovl_dirty) { last = f; gl_present(g_win, g_vga, g_pal, 1); }   /* waits for the vertical blank */
        else SDL_Delay(2);
    }
}
