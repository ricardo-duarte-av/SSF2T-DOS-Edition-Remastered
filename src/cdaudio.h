/*
 * HLE della libreria CD del gioco (0x1f32a6-0x1f39d2): invece di costruire richieste MSCDEX in memoria DOS,
 * ogni funzione viene sostituita con un'implementazione nativa basata sul .cue.
 * Incluso da loader.c (stesso modulo, usa hook/lg/G()).
 *
 * Mappa delle funzioni (nomi nostri):
 *   0x1f32a6 cd_init()            -> AX = numero unita' (0=A:) oppure 0xFFFE
 *   0x1f349c cd_close_lock()      -> chiude il cassetto e blocca lo sportello
 *   0x1f33af cd_unlock()          -> (uscita) stop + sblocca lo sportello
 *   0x1f3516 cd_status()          -> bit0 sportello aperto, bit9 (0x200) audio in riproduzione
 *   0x1f3626 cd_get_toc(buf)      -> buf[word]: n.tracce, lead-out m,s,f, poi m,s,f per traccia, poi di nuovo il lead-out
 *   0x1f37ab cd_play(m1,s1,f1,m2,s2,f2) -> PLAY AUDIO dall'indirizzo 1 al 2 (MSF assoluti, con i 150 settori di pregap)
 *   0x1f38ac cd_stop()            0x1f38ed cd_pause()          0x1f3927 cd_resume()
 *   0x1f3962 cd_volume(v)
 */
#define MAXTR 100
/* Disc layout written by the setup in audio\disc.txt: track 1 = data (length only), then one WAV per audio track.
 * LBAs are contiguous from 0 (the game only uses the TOC we give it, so any consistent layout works). */
static struct { int num, audio; uint32_t lba, len; HANDLE fh; uint32_t data_off; } g_tr[MAXTR];
static int g_ntr;
static uint32_t g_leadout;
static char g_audio_dir[MAX_PATH];

static volatile LONG g_cd_playing;
static uint32_t g_play_from, g_play_len;  /* sectors */
static LONGLONG g_play_t0, g_play_paused_at;
static int g_cd_volume = 255;
static int g_play_fast;                   /* the current play is the fast (near KO) part of the stage music */

#include "sfx.h"
#include "cdda_out.h"

static uint32_t msf2lba(int m, int s, int f) { return (uint32_t)(m * 4500 + s * 75 + f); }

/* opens a WAV and finds its PCM data (RIFF chunks); returns data size or 0 */
static uint32_t wav_open(const char *path, HANDLE *fh, uint32_t *data_off)
{
    *fh = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    if (*fh == INVALID_HANDLE_VALUE) return 0;
    uint8_t h[12]; DWORD got;
    if (!ReadFile(*fh, h, 12, &got, NULL) || got < 12 || memcmp(h, "RIFF", 4) || memcmp(h + 8, "WAVE", 4)) goto bad;
    uint32_t pos = 12;
    for (;;) {
        uint8_t c[8];
        if (!ReadFile(*fh, c, 8, &got, NULL) || got < 8) goto bad;
        uint32_t sz = *(uint32_t *)(c + 4);
        if (!memcmp(c, "data", 4)) { *data_off = pos + 8; return sz; }
        pos += 8 + sz + (sz & 1);
        SetFilePointer(*fh, pos, NULL, FILE_BEGIN);
    }
bad:
    CloseHandle(*fh); *fh = INVALID_HANDLE_VALUE; return 0;
}

static int disc_load(const char *dir)
{
    char p[MAX_PATH]; snprintf(p, MAX_PATH, "%s\\disc.txt", dir);
    FILE *f = fopen(p, "r");
    if (!f) return 0;
    strcpy(g_audio_dir, dir);
    char line[512]; uint32_t lba = 0;
    while (fgets(line, sizeof line, f) && g_ntr < MAXTR) {
        int n; char name[400]; uint32_t len;
        if (sscanf(line, "data %u", &len) == 1) {
            g_tr[g_ntr].num = 1; g_tr[g_ntr].audio = 0; g_tr[g_ntr].lba = lba; g_tr[g_ntr].len = len;
            g_tr[g_ntr].fh = INVALID_HANDLE_VALUE; lba += len; g_ntr++;
        } else if (sscanf(line, "track %d %399[^\r\n]", &n, name) == 2) {
            char wp[MAX_PATH]; snprintf(wp, MAX_PATH, "%s\\%s", dir, name);
            HANDLE fh = INVALID_HANDLE_VALUE; uint32_t off = 0; uint32_t sz = wav_open(wp, &fh, &off);
            if (!sz) { lg("CD: %s missing or not a WAV: track %d silent", wp, n); sz = 2352 * 75; }
            g_tr[g_ntr].num = n; g_tr[g_ntr].audio = 1; g_tr[g_ntr].lba = lba;
            g_tr[g_ntr].len = (sz + 2351) / 2352; g_tr[g_ntr].fh = fh; g_tr[g_ntr].data_off = off;
            lba += g_tr[g_ntr].len; g_ntr++;
        }
    }
    fclose(f);
    g_leadout = lba;
    lg("CD: %d tracks, lead-out LBA %u (%s)", g_ntr, g_leadout, dir);
    return g_ntr > 0;
}

/* reads PCM bytes at an absolute disc position (bytes from LBA 0), across track files; returns bytes read */
static DWORD cd_read(uint64_t pos, void *buf, DWORD n)
{
    uint8_t *out = buf; DWORD done = 0;
    while (done < n) {
        uint32_t lba = (uint32_t)(pos / 2352);
        int t = -1;
        for (int i = 0; i < g_ntr; i++) if (lba >= g_tr[i].lba && lba < g_tr[i].lba + g_tr[i].len) t = i;
        if (t < 0) break;
        uint64_t toff = pos - (uint64_t)g_tr[t].lba * 2352, tend = (uint64_t)g_tr[t].len * 2352;
        DWORD chunk = (DWORD)((tend - toff) < (n - done) ? (tend - toff) : (n - done)), got = 0;
        if (g_tr[t].audio && g_tr[t].fh != INVALID_HANDLE_VALUE) {
            LARGE_INTEGER o; o.QuadPart = g_tr[t].data_off + toff;
            SetFilePointerEx(g_tr[t].fh, o, NULL, FILE_BEGIN);
            ReadFile(g_tr[t].fh, out + done, chunk, &got, NULL);
        }
        if (got < chunk) memset(out + done + got, 0, chunk - got);
        done += chunk; pos += chunk;
    }
    return done;
}

static int track_of(uint32_t lba)
{
    int t = -1;
    for (int i = 0; i < g_ntr; i++) if (g_tr[i].lba <= lba) t = i;
    return t;
}

static LONGLONG now_qpc(void) { LARGE_INTEGER t; QueryPerformanceCounter(&t); return t.QuadPart; }

static void cd_update(void)
{
    if (g_ntr) return;   /* with audio files the audio thread decides when a track ends */
    if (g_cd_playing && !g_play_paused_at) {
        double el = (double)(now_qpc() - g_play_t0) / g_qpf.QuadPart;
        if (el * 75.0 >= g_play_len) { g_cd_playing = 0; lg("CD: fine riproduzione"); }
    }
}

static void __cdecl h_cd_init(REGS *r)
{
    if (!g_ntr) { r->eax = (r->eax & 0xffff0000u) | 0xfffe; G16(V->cd_drive) = 0; lg("cd_init: nessun CD"); return; }
    uint16_t drv = (uint16_t)(g_cd_letter - 'A');
    G16(V->cd_drive) = drv;
    r->eax = (r->eax & 0xffff0000u) | drv;
    lg("cd_init -> unita' %c:", g_cd_letter);
}
static void __cdecl h_cd_ok(REGS *r) { r->eax &= 0xffff0000u; }
static void __cdecl h_cd_status(REGS *r)
{
    deliver_pending_safe();
    cd_update();
    /* 1995 bug: when a player is close to KO the game switches the CD to the fast part of the music, and at the
       next round it clears its flag but lets the CD go on, so the fast music lasts into the following rounds.
       When the flag goes back to 0 the fast part is stopped: the game then starts the normal music again. */
    if (g_play_fast && !G32(V->music_fast)) {
        EnterCriticalSection(&g_cdcs);
        g_play_fast = 0;
        if (g_cd_playing) { g_cd_playing = 0; lg("CD: new round, fast music stopped"); }
        LeaveCriticalSection(&g_cdcs);
    }
    r->eax = (r->eax & 0xffff0000u) | ((g_cd_playing && !g_play_paused_at) ? 0x200 : 0);
}
static void __cdecl h_cd_get_toc(REGS *r)
{
    uint16_t *b = (uint16_t *)arg(r, 0);
    int first = g_tr[0].num, last = g_tr[g_ntr - 1].num;
    uint32_t lo = g_leadout + 150;
    b[0] = (uint16_t)(last - first + 1);
    b[1] = lo / 4500; b[2] = (lo / 75) % 60; b[3] = lo % 75;
    uint16_t *p = b + 4;
    for (int i = 0; i < g_ntr; i++) {
        uint32_t a = g_tr[i].lba + 150;
        p[0] = a / 4500; p[1] = (a / 75) % 60; p[2] = a % 75; p += 3;
    }
    p[0] = b[1]; p[1] = b[2]; p[2] = b[3];
    G32(V->cd_toc_ptr) = (uint32_t)b;
    r->eax &= 0xffff0000u;
    lg("cd_get_toc: %d tracce, lead-out %02u:%02u:%02u", b[0], b[1], b[2], b[3]);
}
static void __cdecl h_cd_play(REGS *r)
{
    uint32_t a = msf2lba(arg(r, 0), arg(r, 1), arg(r, 2)), e = msf2lba(arg(r, 3), arg(r, 4), arg(r, 5));
    if (e < a) { r->eax = (r->eax & 0xffff0000u) | 0xfff3; return; }
    EnterCriticalSection(&g_cdcs);
    g_play_from = a - 150; g_play_len = e - a; g_play_pos = 0;
    g_play_t0 = now_qpc(); g_play_paused_at = 0; g_cd_playing = 1;
    g_play_fast = G32(V->music_fast) != 0;
    LeaveCriticalSection(&g_cdcs);
    int t = track_of(g_play_from);
    lg("cd_play: traccia %d (+%u settori) per %.1f s%s", t >= 0 ? g_tr[t].num : -1, t >= 0 ? g_play_from - g_tr[t].lba : 0, g_play_len / 75.0, g_play_fast ? " (fast)" : "");
    r->eax &= 0xffff0000u;
}
static void __cdecl h_cd_stop(REGS *r)
{
    EnterCriticalSection(&g_cdcs);
    if (g_cd_playing) {
        if (!g_play_paused_at) g_play_paused_at = now_qpc();   /* il primo STOP di MSCDEX mette in pausa */
        else g_cd_playing = 0;
    }
    LeaveCriticalSection(&g_cdcs);
    r->eax &= 0xffff0000u;
}
static void __cdecl h_cd_pause(REGS *r)
{
    cd_update();
    if (g_cd_playing && !g_play_paused_at) { g_play_paused_at = now_qpc(); r->eax &= 0xffff0000u; }
    else r->eax = (r->eax & 0xffff0000u) | 0xfff3;
}
static void __cdecl h_cd_resume(REGS *r)
{
    if (g_cd_playing && g_play_paused_at) { g_play_t0 += now_qpc() - g_play_paused_at; g_play_paused_at = 0; }
    r->eax &= 0xffff0000u;
}
static void __cdecl h_cd_volume(REGS *r) { g_cd_volume = arg(r, 0) & 0xff; r->eax &= 0xffff0000u; }

static void cd_install(const char *audio_dir)
{
    if (!disc_load(audio_dir)) lg("WARNING: %s\\disc.txt not found: no CD music (run the setup again)", audio_dir);
    sfx_install();
    cdda_start();
    hook(V->fn_cd_init, h_cd_init,    "cd_init");
    hook(V->fn_cd_close_lock, h_cd_ok,      "cd_close_lock");
    hook(V->fn_cd_unlock, h_cd_ok,      "cd_unlock");
    hook(V->fn_cd_status, h_cd_status,  "cd_status");
    hook(V->fn_cd_get_toc, h_cd_get_toc, "cd_get_toc");
    hook(V->fn_cd_play, h_cd_play,    "cd_play");
    hook(V->fn_cd_stop, h_cd_stop,    "cd_stop");
    hook(V->fn_cd_pause, h_cd_pause,   "cd_pause");
    hook(V->fn_cd_resume, h_cd_resume,  "cd_resume");
    hook(V->fn_cd_volume, h_cd_volume,  "cd_volume");
}
