/*
 * SSF2T loader - carica SF2TURBO.EXE (PE32 Borland DPMI32) in un processo Win32
 * e sostituisce l'hardware DOS con emulazione/HLE.
 *
 * Milestone 1: caricamento, import, VEH per I/O e DPMI, video 13h in finestra GDI,
 *              IRQ0/IRQ1 emulati iniettandoli nel thread di gioco.
 *
 * Indirizzi "VA originali" = quelli dell'analisi (ImageBase 0x100000); G(x) li traduce.
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <mmsystem.h>
#include <shellapi.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <stdarg.h>
#include <stdlib.h>

#include "shared.h"
#include "core.h"

#include "gamepad.h"
/* ------------------------------------------------------------------ finestra */
static HWND g_hwnd;
static int g_scale = 3;
static volatile LONG g_quit;
#include "video_d3d.h"
#include "artwork.h"
#include "panels.h"
#include "menu.h"

static char g_base_dir[MAX_PATH];   /* folder of ssf2t.exe: everything is relative to it */

static void screenshot(void)
{
    char nm[MAX_PATH]; SYSTEMTIME t; GetLocalTime(&t);
    snprintf(nm, MAX_PATH, "%s\\screenshots", g_base_dir); CreateDirectoryA(nm, NULL);
    snprintf(nm, MAX_PATH, "%s\\screenshots\\ssf2t_%04d%02d%02d_%02d%02d%02d.bmp", g_base_dir, t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond);
    if (g_d3d_ok) d3d_capture(nm); else save_bmp(nm);
    lg("screenshot: %s", nm);
}

static uint8_t sc_from_lparam(LPARAM lp, int *ext) { *ext = (lp >> 24) & 1; return (lp >> 16) & 0x7f; }

static LRESULT CALLBACK wndproc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    switch (m) {
    case WM_CLOSE:
        lg("window closed");
        if (V && g_base && !g_close_req) { g_close_req = 1; SetTimer(h, 77, 2000, NULL); return 0; }   /* the game thread saves and exits */
        g_quit = 1; ExitProcess(0);
    case WM_TIMER: if (w == 77) { lg("closing: the game did not answer, quitting without saving"); ExitProcess(0); } break;
    case WM_KEYDOWN: case WM_SYSKEYDOWN: case WM_KEYUP: case WM_SYSKEYUP: {
        int isdown = (m == WM_KEYDOWN || m == WM_SYSKEYDOWN);
        if (isdown && w == VK_F1 && !(l & 0x40000000)) { menu_set_open(!g_menu_open); return 0; }
        if (isdown && w == VK_F12 && !(l & 0x40000000)) { screenshot(); return 0; }
        if (m == WM_SYSKEYDOWN && w == VK_RETURN && !(l & 0x40000000)) { set_fullscreen(!g_fullscreen); cfg_save(); return 0; }
        if (m == WM_SYSKEYDOWN && w == VK_F4) { PostMessageA(h, WM_CLOSE, 0, 0); return 0; }
        if (w == VK_F1 || w == VK_F12) return 0;
        if (g_menu_open) { if (isdown) menu_vk((int)w); return 0; }
        if (w == VK_PAUSE) return 0;   /* not passed on: sending the game its pause code broke version 1.0's controls */
        int ext; uint8_t sc = sc_from_lparam(l, &ext);
        int up = (m == WM_KEYUP || m == WM_SYSKEYUP);
        if ((m == WM_KEYDOWN || m == WM_SYSKEYDOWN) && (l & 0x40000000)) return 0;   /* autorepeat: il gioco legge lo stato */
        if (ext) kq_push(0xe0);
        kq_push(sc | (up ? 0x80 : 0));
        return 0;
    }
    /* Alt+letter would reach DefWindowProc as a menu shortcut and Windows would ding: the game reads Alt itself */
    case WM_SYSCHAR: case WM_CHAR: return 0;
    case WM_MENUCHAR: return MAKELRESULT(0, MNC_CLOSE);
    case WM_SYSCOMMAND: if ((w & 0xfff0) == SC_KEYMENU) return 0; break;
    case WM_PAINT: { PAINTSTRUCT ps; BeginPaint(h, &ps); EndPaint(h, &ps); return 0; }
    }
    return DefWindowProcA(h, m, w, l);
}

static DWORD WINAPI ui_thread(LPVOID p)
{
    (void)p;
    WNDCLASSA wc = {0};
    wc.lpfnWndProc = wndproc; wc.hInstance = GetModuleHandleA(NULL);
    wc.lpszClassName = "SSF2T"; wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.hIcon = LoadIconA(wc.hInstance, MAKEINTRESOURCEA(1));
    wc.hbrBackground = GetStockObject(BLACK_BRUSH);
    RegisterClassA(&wc);
    cfg_load();
    RECT rc = {0, 0, 320 * g_scale, 240 * g_scale};   /* 4:3 */
    AdjustWindowRect(&rc, WS_OVERLAPPEDWINDOW, FALSE);
    g_hwnd = CreateWindowA("SSF2T", "Super Street Fighter II Turbo - loader", WS_OVERLAPPEDWINDOW | WS_VISIBLE,
                           CW_USEDEFAULT, CW_USEDEFAULT, rc.right - rc.left, rc.bottom - rc.top, NULL, NULL, wc.hInstance, NULL);
    struct { BITMAPINFOHEADER h; RGBQUAD c[256]; } bmi = {0};
    bmi.h.biSize = sizeof bmi.h; bmi.h.biWidth = 320; bmi.h.biHeight = -200; bmi.h.biPlanes = 1;
    bmi.h.biBitCount = 8; bmi.h.biCompression = BI_RGB; bmi.h.biClrUsed = 256;
    LONG last = -1;
    pad_init();
    g_d3d_ok = d3d_init(g_hwnd);
    art_load();
    if (g_fullscreen) set_fullscreen(1);
    int final_shots = getenv("SF2T_SHOTFINAL") != NULL;
    static uint32_t comp[640 * 400];   /* GDI: immagine + menu composti */
    /* opzioni di test: SF2T_SHOT=n salva uno screenshot ogni n frame, SF2T_EXIT=s esce dopo s secondi */
    int shot_every = getenv("SF2T_SHOT") ? atoi(getenv("SF2T_SHOT")) : 0;
    int exit_after = getenv("SF2T_EXIT") ? atoi(getenv("SF2T_EXIT")) : 0;
    for (;;) {
        MSG msg;
        {   /* test: SF2T_MEMDUMP=frame,frame,... writes the game's data area (0x210000-0x2f0000) to memdump_<frame>.bin */
            static const char *md; static int md_init; if (!md_init) { md = getenv("SF2T_MEMDUMP"); md_init = 1; }
            if (md && last >= 0) for (const char *q = md; *q; ) {
                long f = strtol(q, (char **)&q, 10); if (*q == ',') q++;
                if (f > last && f <= g_frames) {
                    char nm[64]; sprintf(nm, "memdump_%05ld.bin", f); FILE *o = fopen(nm, "wb");
                    if (o) { fwrite(G(0x210000), 1, 0xf0000, o); fclose(o); }
                }
                if (!f) break;
            }
        }
        if (shot_every && g_frames / shot_every != last / shot_every && last >= 0) {
            char nm[64]; sprintf(nm, "shot_%05ld.bmp", (long)g_frames); save_bmp(nm);
        }
        {   /* test: SF2T_CLOSEAT=frame closes the window like the X button */
            static long ca = -2; if (ca == -2) { const char *e = getenv("SF2T_CLOSEAT"); ca = e ? atol(e) : -1; }
            if (ca > 0 && g_frames >= ca) { ca = -1; PostMessageA(g_hwnd, WM_CLOSE, 0, 0); }
        }
        {   /* test: SF2T_WATCH=addr,addr,... logs every change of those game bytes, with the frame */
            static uint32_t wa[16]; static int wn = -1; static int wv[16];
            if (wn < 0) { wn = 0; const char *e = getenv("SF2T_WATCH");
                while (e && *e && wn < 16) { char *q; wa[wn] = strtoul(e, &q, 16); wv[wn++] = -1; if (q == e) break; e = *q == ',' ? q + 1 : q; } }
            if (V && g_base) for (int i = 0; i < wn; i++) { int v = G8(wa[i]); if (v != wv[i]) { wv[i] = v; lg("WATCH f%ld %06x=%02x", (long)g_frames, wa[i], v); } }
        }
        {   /* test: SF2T_POKE=frame:addr:word,... writes a game word at that frame */
            static long pf[32]; static uint32_t pa[32], pv[32]; static int pn = -1, pi;
            if (pn < 0) { pn = 0; const char *e = getenv("SF2T_POKE");
                while (e && *e && pn < 32) { char *q; pf[pn] = strtol(e, &q, 10); if (*q != ':') break; pa[pn] = strtoul(q + 1, &q, 16); if (*q != ':') break;
                    pv[pn++] = strtoul(q + 1, &q, 16); e = *q == ',' ? q + 1 : q; } }
            while (V && g_base && pi < pn && g_frames >= pf[pi]) { G16(pa[pi]) = (uint16_t)pv[pi]; lg("POKE f%ld %06x=%04x", (long)g_frames, pa[pi], pv[pi]); pi++; }
        }
        {   /* test: SF2T_RAWSC=frame:byte,... pushes raw keyboard bytes (no automatic release) */
            static long rf[64]; static int rb[64], rn = -1, ri;
            if (rn < 0) { rn = 0; const char *e = getenv("SF2T_RAWSC");
                while (e && *e && rn < 64) { char *q; rf[rn] = strtol(e, &q, 10); if (*q != ':') break; rb[rn++] = (int)strtol(q + 1, &q, 16); e = *q == ',' ? q + 1 : q; } }
            while (ri < rn && g_frames >= rf[ri]) kq_push((uint8_t)rb[ri++]);
        }
        /* test: SF2T_AUTOKEY=frame:scancode,... preme e rilascia un tasto (scancode set 1, esadecimale) */
        {
            static long ak_f[64]; static int ak_sc[64], ak_n = -1, ak_i;
            if (ak_n < 0) {
                ak_n = 0;
                const char *e = getenv("SF2T_AUTOKEY");
                while (e && *e && ak_n < 64) {
                    char *q; ak_f[ak_n] = strtol(e, &q, 10);
                    if (*q != ':') break;
                    ak_sc[ak_n++] = (int)strtol(q + 1, &q, 16);
                    e = (*q == ',') ? q + 1 : q;
                }
            }
            while (ak_i < ak_n && g_frames >= ak_f[ak_i]) {
                kq_push(ak_sc[ak_i]); kq_push(ak_sc[ak_i] | 0x80);
                lg("AUTOKEY frame %ld: scancode 0x%02x", (long)g_frames, ak_sc[ak_i]); ak_i++;
            }
        }
        if (exit_after && g_frames > exit_after * 70) { lg("SF2T_EXIT: uscita dopo %d s (frame %ld, eccezioni %ld)", exit_after, (long)g_frames, (long)g_exc_count); save_bmp("ultimo_frame.bmp"); ExitProcess(0); }
        while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) { TranslateMessage(&msg); DispatchMessageA(&msg); }
        /* test: SF2T_AUTOVK=frame:vk,... simula tasti alla finestra (es. F1 = 70, frecce 26/28/25/27, Invio 0d) */
        {
            static long av_f[64]; static int av_vk[64], av_n = -1, av_i;
            if (av_n < 0) {
                av_n = 0; const char *e = getenv("SF2T_AUTOVK");
                while (e && *e && av_n < 64) {
                    char *q; av_f[av_n] = strtol(e, &q, 10); if (*q != ':') break;
                    av_vk[av_n++] = (int)strtol(q + 1, &q, 16); e = (*q == ',') ? q + 1 : q;
                }
            }
            while (av_i < av_n && g_frames >= av_f[av_i]) {
                PostMessageA(g_hwnd, WM_KEYDOWN, av_vk[av_i], 1); PostMessageA(g_hwnd, WM_KEYUP, av_vk[av_i], 0xC0000001);
                lg("AUTOVK frame %ld: vk 0x%02x", (long)g_frames, av_vk[av_i]); av_i++;
            }
        }
        LONG f = g_frames;
        if (g_d3d_ok) {
            if (f != last || g_ovl_dirty) {
                int newf = f != last; last = f;
                d3d_present(g_vga, g_pal, 1, 1);
                if (final_shots && shot_every && newf && f % shot_every == 0) { char nm[64]; sprintf(nm, "final_%05ld.bmp", (long)f); d3d_capture(nm); }
            }
        } else if (f != last) {
            last = f;
            for (int i = 0; i < 256; i++) {
                bmi.c[i].rgbRed   = (g_pal[i * 3 + 0] & 63) * 255 / 63;
                bmi.c[i].rgbGreen = (g_pal[i * 3 + 1] & 63) * 255 / 63;
                bmi.c[i].rgbBlue  = (g_pal[i * 3 + 2] & 63) * 255 / 63;
            }
            RECT cr; GetClientRect(g_hwnd, &cr);
            int vx, vy, vw, vh; view_rect(cr.right, cr.bottom, g_vid.scale, &vx, &vy, &vw, &vh);
            HDC dc = GetDC(g_hwnd);
            SetStretchBltMode(dc, COLORONCOLOR);
            if (vx > 0) { RECT a = {0, 0, vx, cr.bottom}, b = {vx + vw, 0, cr.right, cr.bottom}; FillRect(dc, &a, GetStockObject(BLACK_BRUSH)); FillRect(dc, &b, GetStockObject(BLACK_BRUSH)); }
            if (vy > 0) { RECT a = {0, 0, cr.right, vy}, b = {0, vy + vh, cr.right, cr.bottom}; FillRect(dc, &a, GetStockObject(BLACK_BRUSH)); FillRect(dc, &b, GetStockObject(BLACK_BRUSH)); }
            if (g_menu_open) {   /* GDI: compone immagine 2x + menu */
                for (int y = 0; y < 400; y++) for (int x = 0; x < 640; x++) {
                    RGBQUAD c = bmi.c[g_vga[(y / 2) * 320 + x / 2]];
                    uint32_t o = g_ovl[y * 640 + x], a = o >> 24;
                    uint32_t r = (c.rgbRed * (255 - a) + (o & 255) * a) / 255, g = (c.rgbGreen * (255 - a) + ((o >> 8) & 255) * a) / 255,
                             b = (c.rgbBlue * (255 - a) + ((o >> 16) & 255) * a) / 255;
                    comp[y * 640 + x] = b | (g << 8) | (r << 16);
                }
                BITMAPINFOHEADER h32 = { sizeof h32, 640, -400, 1, 32, BI_RGB, 0, 0, 0, 0, 0 };
                StretchDIBits(dc, vx, vy, vw, vh, 0, 0, 640, 400, comp, (BITMAPINFO *)&h32, DIB_RGB_COLORS, SRCCOPY);
            } else
                StretchDIBits(dc, vx, vy, vw, vh, 0, 0, 320, 200, g_vga, (BITMAPINFO *)&bmi, DIB_RGB_COLORS, SRCCOPY);
            ReleaseDC(g_hwnd, dc);
        }
        pad_poll();
        akuma_shortcut(GetForegroundWindow() == g_hwnd && (GetAsyncKeyState(VK_TAB) & 0x8000));
        super_shortcut(GetForegroundWindow() == g_hwnd && (GetAsyncKeyState(VK_BACK) & 0x8000));
        MsgWaitForMultipleObjects(0, NULL, FALSE, 5, QS_ALLINPUT);
    }
    return 0;
}


#include "setup.h"

int main(int argc, char **argv)
{
    InitializeCriticalSection(&g_logcs);
    GetModuleFileNameA(NULL, g_base_dir, MAX_PATH);
    { char *sl = strrchr(g_base_dir, '\\'); if (sl) *sl = 0; }
    char game_dir[MAX_PATH], cd_dir[MAX_PATH], audio_dir[MAX_PATH], logp[MAX_PATH];
    snprintf(game_dir, MAX_PATH, "%s\\game", g_base_dir);
    snprintf(cd_dir, MAX_PATH, "%s\\cd", g_base_dir);
    snprintf(audio_dir, MAX_PATH, "%s\\audio", g_base_dir);
    snprintf(logp, MAX_PATH, "%s\\ssf2t.log", g_base_dir);
    g_log = fopen(logp, "w");
    lg("SSF2T loader (%s %s) in %s", __DATE__, __TIME__, g_base_dir);
    lang_init();

    /* setup: on first run (no game\SF2TURBO.EXE) or when asked with --setup [image or folder] */
    int force_setup = 0; const char *setup_src = NULL;
    for (int i = 1; i < argc; i++) {
        if (!_stricmp(argv[i], "--setup")) { force_setup = 1; if (i + 1 < argc && argv[i + 1][0] != '-') setup_src = argv[++i]; continue; }
        strncat(g_user_args, argv[i], sizeof g_user_args - strlen(g_user_args) - 2); strcat(g_user_args, " ");
    }
    char exe_path[MAX_PATH]; snprintf(exe_path, MAX_PATH, "%s\\SF2TURBO.EXE", game_dir);
    if (force_setup || GetFileAttributesA(exe_path) == INVALID_FILE_ATTRIBUTES) {
        if (!setup_main(g_base_dir, setup_src)) return 1;
        if (getenv("SF2T_SETUP_ONLY")) return 0;
    }
    {   /* patches dropped in later are applied at the next start, no new setup needed */
        int n = patches_apply(g_base_dir, game_dir);
        if (n) lg("%d patch(es) applied at start", n);
    }
    if (!core_init(game_dir, cd_dir, audio_dir, exe_path)) return 1;
    DuplicateHandle(GetCurrentProcess(), GetCurrentThread(), GetCurrentProcess(), &g_game_thread, 0, FALSE, DUPLICATE_SAME_ACCESS);
    CreateThread(NULL, 0, ui_thread, NULL, 0, NULL);
    CreateThread(NULL, 0, timer_thread, NULL, 0, NULL);

    /* il gioco parte dall'entry point Borland come se fosse caricato da 32RTM */
    void (*entry)(void) = core_entry();
    lg("salto all'entry point %p", entry);
    entry();
    lg("entry point ritornato");
    return 0;
}
