/*
 * ssf2t-core: the Linux game process. 32-bit, statically linked (it needs no library from the system).
 *
 * Runs SF2TURBO.EXE exactly like the Windows loader does (same core.h): the game's code runs natively,
 * its kernel32/user32 imports go to compat_posix.h, the privileged instructions arrive as SIGSEGV and are
 * emulated by the same handler. Video, keyboard queue, settings and sound are exchanged with the window
 * program (ssf2t, 64-bit) through one shared memory block, which also holds the game image.
 *
 *   ssf2t-core --base <folder> --shm <fd> [game arguments]
 *
 * Without --shm it runs headless (tests): SF2T_EXIT=s quits after s seconds, SF2T_SHOT=n saves every n-th
 * frame as shot_NNNNN.bmp, SF2T_AUTOKEY=frame:scancode,... presses keys.
 */
#include "compat_posix.h"
#include <sys/prctl.h>
#define SSF2T_SHM
#include "shared.h"
#include "core.h"

#ifndef MAP_FIXED_NOREPLACE
#define MAP_FIXED_NOREPLACE 0x100000
#endif

static int g_shm_fd = -1;

static uint8_t *shm_map_image(uint32_t size)
{
    size = (size + 0xfff) & ~0xfffu;
    if (size > SHM_IMAGE_MAX) return NULL;
    /* at the build's own base when possible (no relocation), otherwise anywhere below 2 GB */
    void *r = mmap((void *)ORIG_BASE, size, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_SHARED | MAP_FIXED_NOREPLACE, g_shm_fd, SHM_HDR_SIZE);
    if (r == MAP_FAILED || r != (void *)ORIG_BASE) {
        if (r != MAP_FAILED) munmap(r, size);
        r = mmap(NULL, size, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_SHARED, g_shm_fd, SHM_HDR_SIZE);
        if (r == MAP_FAILED) return NULL;
    }
    g_sh->image_off = SHM_HDR_SIZE; g_sh->image_size = size;
    return r;
}

static void msgbox_to_window(const char *cap, const char *text)
{
    (void)cap;
    snprintf(g_sh->message, sizeof g_sh->message, "%s", text);
}

/* headless mode: the window program is not there, so time passes and keys are pressed here */
static DWORD WINAPI headless_thread(LPVOID p)
{
    (void)p;
    int exit_after = getenv("SF2T_EXIT") ? atoi(getenv("SF2T_EXIT")) : 0;
    int shot_every = getenv("SF2T_SHOT") ? atoi(getenv("SF2T_SHOT")) : 0;
    long ak_f[64]; int ak_sc[64], ak_n = 0, ak_i = 0;
    for (const char *e = getenv("SF2T_AUTOKEY"); e && *e && ak_n < 64; ) {
        char *q; ak_f[ak_n] = strtol(e, &q, 10); if (*q != ':') break;
        ak_sc[ak_n++] = (int)strtol(q + 1, &q, 16); e = *q == ',' ? q + 1 : q;
    }
    LONG last = -1;
    for (;;) {
        LONG f = g_frames;
        if (shot_every && f != last && f / shot_every != last / shot_every && last >= 0) {
            char nm[64]; sprintf(nm, "shot_%05ld.bmp", (long)f); save_bmp(nm);
        }
        last = f;
        while (ak_i < ak_n && f >= ak_f[ak_i]) {
            kq_push((uint8_t)ak_sc[ak_i]); kq_push((uint8_t)(ak_sc[ak_i] | 0x80));
            lg("AUTOKEY frame %ld: scancode 0x%02x", (long)f, ak_sc[ak_i]); ak_i++;
        }
        {   /* nobody plays the sound: consume it in real time, so CD tracks last as long as they should */
            static LARGE_INTEGER t0; LARGE_INTEGER t; QueryPerformanceCounter(&t);
            if (!t0.QuadPart) t0 = t;
            uint32_t n = (uint32_t)((t.QuadPart - t0.QuadPart) * 44100 / 1000000000LL);
            if (n) {
                t0.QuadPart += (LONGLONG)n * 1000000000LL / 44100;
                uint32_t w = g_sh->audio_w, r = g_sh->audio_r;
                __atomic_store_n(&g_sh->audio_r, r + (w - r < n ? w - r : n), __ATOMIC_RELEASE);
            }
        }
        if (exit_after && f > exit_after * 70) {
            lg("SF2T_EXIT: exit after %d s (frame %ld, exceptions %ld)", exit_after, (long)f, (long)g_exc_count);
            save_bmp("ultimo_frame.bmp"); ExitProcess(0);
        }
        Sleep(5);
    }
    return 0;
}

static void *game_thread(void *arg)
{
    void **st = arg;
    compat_thread_sigstack();
    if (!compat_setup_tib(st[0], st[1])) { lg("cannot set up the thread block at FS:"); ExitProcess(1); }
    g_sh->core_state = 1;
    void (*entry)(void) = core_entry();
    lg("salto all'entry point %p", entry);
    entry();
    lg("entry point ritornato");
    ExitProcess(0);
    return NULL;
}

int main(int argc, char **argv)
{
    char base[MAX_PATH] = ".";
    InitializeCriticalSection(&g_logcs);
    int i = 1;
    for (; i < argc; i++) {
        if (!strcmp(argv[i], "--base") && i + 1 < argc) snprintf(base, sizeof base, "%s", argv[++i]);
        else if (!strcmp(argv[i], "--shm") && i + 1 < argc) g_shm_fd = atoi(argv[++i]);
        else { strncat(g_user_args, argv[i], sizeof g_user_args - strlen(g_user_args) - 2); strcat(g_user_args, " "); }
    }
    compat_set_base(base);
    int headless = g_shm_fd < 0;
    if (!headless) prctl(PR_SET_PDEATHSIG, SIGKILL);   /* the window program owns this process */
    char logp[MAX_PATH]; snprintf(logp, MAX_PATH, "%s\\ssf2t.log", base);
    g_log = fopen(logp, headless ? "w" : "a");
    lg("SSF2T game process, Linux (%s %s) in %s%s", __DATE__, __TIME__, base, headless ? ", headless" : "");
    lang_init();

    if (headless) {
        g_shm_fd = memfd_create("ssf2t", 0);
        if (g_shm_fd < 0 || ftruncate(g_shm_fd, SHM_HDR_SIZE + SHM_IMAGE_MAX) != 0) { lg("memfd_create failed"); return 1; }
    }
    g_sh = mmap(NULL, SHM_HDR_SIZE, PROT_READ | PROT_WRITE, MAP_SHARED, g_shm_fd, 0);
    if (g_sh == MAP_FAILED) { lg("cannot map the shared memory"); return 1; }
    if (headless) {
        g_sh->magic = SHM_MAGIC; g_sh->size = sizeof(SHARED);
        g_sh->framelimit = getenv("SF2T_FRAMELIMIT") ? atoi(getenv("SF2T_FRAMELIMIT")) : 1;
        g_sh->sfx_gain = 200; g_sh->music_vol = 100;
    } else if (g_sh->magic != SHM_MAGIC || g_sh->size != sizeof(SHARED)) { lg("shared memory: wrong layout"); return 1; }
    g_sh->version = -1; g_pal_dirty = 1;
    g_compat_msgbox = msgbox_to_window;

    char game_dir[MAX_PATH], cd_dir[MAX_PATH], audio_dir[MAX_PATH], exe_path[MAX_PATH];
    snprintf(game_dir, MAX_PATH, "%s\\game", base);
    snprintf(cd_dir, MAX_PATH, "%s\\cd", base);
    snprintf(audio_dir, MAX_PATH, "%s\\audio", base);
    snprintf(exe_path, MAX_PATH, "%s\\SF2TURBO.EXE", game_dir);
    { char b[MAX_PATH * 2]; char abs[PATH_MAX];   /* the CD folder must stay valid after the chdir into game\ (realpath needs PATH_MAX) */
      if (realpath(xpath(cd_dir, b), abs)) snprintf(cd_dir, MAX_PATH, "%s", abs);
      if (realpath(xpath(audio_dir, b), abs)) snprintf(audio_dir, MAX_PATH, "%s", abs);
      if (realpath(xpath(exe_path, b), abs)) snprintf(exe_path, MAX_PATH, "%s", abs); }
    if (!core_init(game_dir, cd_dir, audio_dir, exe_path)) { g_sh->core_state = 2; return 1; }
    {   /* the int86 helper's table holds "int 80h; ret": a system call on Linux, so it becomes ud2 (see veh) */
        static const uint8_t sig[] = { 0xcd, 0x7f, 0xc3, 0x90, 0xcd, 0x80, 0xc3, 0x90, 0xcd, 0x81, 0xc3, 0x90 };
        for (uint32_t i = 0; i + sizeof sig <= g_size; i++)
            if (!memcmp(g_base + i, sig, sizeof sig)) { g_int80_stub = g_base + i + 4; g_int80_stub[0] = 0x0f; g_int80_stub[1] = 0x0b; lg("int 80h stub at 0x%06x -> ud2", to_orig((uint32_t)g_int80_stub)); break; }
    }

    CreateThread(NULL, 0, timer_thread, NULL, 0, NULL);
    if (headless) CreateThread(NULL, 0, headless_thread, NULL, 0, NULL);

    /* the game runs in its own thread: a known stack (for the thread block) and an alternate signal stack */
    size_t ss = 16u << 20;
    uint8_t *stack = VirtualAlloc(NULL, ss, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    static void *st[2]; st[0] = stack; st[1] = stack + ss;
    pthread_attr_t a; pthread_attr_init(&a); pthread_attr_setstack(&a, stack, ss);
    pthread_t th;
    if (pthread_create(&th, &a, game_thread, st) != 0) { lg("cannot start the game thread"); return 1; }
    pthread_join(th, NULL);
    return 0;
}
