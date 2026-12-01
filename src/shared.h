/*
 * State and helpers shared by the game side (core.h) and the window side (menu, gamepad, video).
 * Windows: one process, the game thread and the window thread share these globals.
 * Linux: two processes (32-bit game, 64-bit window); with SSF2T_SHM the shared state lives in a memory block
 * that both map, and so does the game image (the window side reads the game's key tables and variables).
 */
#define ORIG_BASE 0x100000u

static FILE *g_log;
static CRITICAL_SECTION g_logcs;
static void lg(const char *fmt, ...)
{
    va_list ap;
    EnterCriticalSection(&g_logcs);
    va_start(ap, fmt);
    vfprintf(g_log ? g_log : stderr, fmt, ap);
    va_end(ap);
    fputc('\n', g_log ? g_log : stderr);
    fflush(g_log ? g_log : stderr);
    LeaveCriticalSection(&g_logcs);
}

/* ------------------------------------------------------------------ immagine */
static uint8_t *g_base;          /* indirizzo reale dell'immagine */
static uint32_t g_size;
#define G(x)   ((void *)(g_base + ((uint32_t)(x) - ORIG_BASE)))
#define G8(x)  (*(volatile uint8_t  *)G(x))
#define G16(x) (*(volatile uint16_t *)G(x))
#define G32(x) (*(volatile uint32_t *)G(x))
#include "versions.h"
#include "lang.h"

/* ------------------------------------------------------------------ shared state */
#define KQ 256
#ifdef SSF2T_SHM
#define AUDIO_RING 8192                  /* stereo frames, power of two */
typedef struct {
    uint32_t magic, size;
    volatile LONG core_state;            /* 0 starting, 1 game running, 2 exited */
    volatile LONG version;               /* index in g_versions, -1 unknown */
    uint32_t image_off, image_size;      /* where the game image is in this block */
    volatile LONG frames, pal_dirty, kq_r, kq_w;
    volatile LONG menu_open, close_req, framelimit, sfx_gain, music_vol;
    volatile uint32_t audio_w, audio_r;  /* frames written by the game process / read by the window */
    char message[1024];                  /* MessageBox text from the game process, shown by the window */
    volatile uint8_t kq[KQ];
    volatile uint8_t pad_shadow[128];
    uint8_t vga[320 * 200];
    uint8_t pal[256 * 3];
    int16_t audio[AUDIO_RING * 2];
} SHARED;
#define SHM_MAGIC 0x53463254u
#define SHM_HDR_SIZE 0x100000u
#define SHM_IMAGE_MAX 0x1000000u
static SHARED *g_sh;
#define g_frames      (g_sh->frames)
#define g_pal_dirty   (g_sh->pal_dirty)
#define g_kq          (g_sh->kq)
#define g_kq_r        (g_sh->kq_r)
#define g_kq_w        (g_sh->kq_w)
#define g_menu_open   (g_sh->menu_open)
#define g_close_req   (g_sh->close_req)
#define g_framelimit  (g_sh->framelimit)
#define g_sfx_gain    (g_sh->sfx_gain)
#define g_music_vol   (g_sh->music_vol)
#define g_pad_shadow  (g_sh->pad_shadow)
#define g_vga         (g_sh->vga)
#define g_pal         (g_sh->pal)
#else
static uint8_t  g_vga[320 * 200];
static uint8_t  g_pal[256 * 3];      /* 6 bit per componente */
static volatile LONG g_pal_dirty = 1;
static volatile LONG g_frames;
static volatile uint8_t g_kq[KQ];
static volatile LONG g_kq_r, g_kq_w;
static volatile LONG g_menu_open;   /* menu F1 aperto (menu.h): gioco in pausa */
/* closing the window (X, Alt+F4): the game thread saves the high scores and the configuration (keys and
   options changed in the game's menus) the way "Exit to DOS" does, then quits */
static volatile LONG g_close_req;
static int g_framelimit = 1;
static int g_sfx_gain = 200;     /* volume generale effetti (256 = pieno: con piu' voci insieme satura); impostato da menu.h */
static int g_music_vol = 100;
static volatile uint8_t g_pad_shadow[128];   /* codici interni tenuti premuti dal pad come tasti del giocatore */
#endif
/* coda scancode tastiera (window -> game) */
static void kq_push(uint8_t sc) { LONG w = g_kq_w; g_kq[w % KQ] = sc; InterlockedIncrement(&g_kq_w); }

/* screenshot su richiesta (F12) e automatica per i test */
static void save_bmp(const char *path)
{
    FILE *f = fopen(path, "wb"); if (!f) return;
    uint32_t pal[256];
    for (int i = 0; i < 256; i++)
        pal[i] = ((g_pal[i*3+2]&63)*255/63) | (((g_pal[i*3+1]&63)*255/63) << 8) | (((g_pal[i*3]&63)*255/63) << 16);
    BITMAPFILEHEADER fh = {0}; BITMAPINFOHEADER ih = {0};
    fh.bfType = 0x4d42; fh.bfOffBits = sizeof fh + sizeof ih + 1024; fh.bfSize = fh.bfOffBits + 64000;
    ih.biSize = sizeof ih; ih.biWidth = 320; ih.biHeight = -200; ih.biPlanes = 1; ih.biBitCount = 8; ih.biClrUsed = 256;
    fwrite(&fh, sizeof fh, 1, f); fwrite(&ih, sizeof ih, 1, f); fwrite(pal, 1024, 1, f); fwrite(g_vga, 64000, 1, f);
    fclose(f);
}
