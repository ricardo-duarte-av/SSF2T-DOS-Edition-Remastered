/*
 * HLE degli effetti sonori. Il gioco non chiama i driver HMI SOS direttamente: passa da poche funzioni Eurocom
 * (mappate il 2026-11-29, vedi analisi/AUDIO.md):
 *
 *   0x115384 snd_init_drivers(devID, ...)  carica i driver .386 secondo hmiset.cfg      -> sostituita: "ok" (0)
 *   0x115614 snd_shutdown()                                                              -> sostituita: nulla
 *   0x13e260 snd_play(ptr, size, rate_hz, vol)  avvia un campione (8 bit senza segno, mono)
 *   0x13e394 snd_is_playing()              1 se l'ultimo campione avviato suona ancora
 *   0x13e3c8 snd_stop_all()
 *
 * I campioni vengono caricati e decompressi dal gioco stesso (sfx\NNN.raw, 0x1f1c18 -> 0x1f20ec);
 * la tabella dei comandi (0x23053c) fornisce numero campione e frequenza (8000/11025/12000/14000/16000 Hz).
 * Il mixer suona nella stessa uscita waveOut della musica CD (cdda_out.h).
 */
#define SFX_VOICES 16
static struct {
    const uint8_t *data;
    uint32_t len;
    uint64_t pos;        /* 32.32 */
    uint64_t step;
    int vol;             /* 0..256 */
    int active;
    uint32_t serial;
} g_vc[SFX_VOICES];
static CRITICAL_SECTION g_sfxcs;
static uint32_t g_sfx_serial, g_sfx_last;

static volatile LONG g_sfx_count;

static void sfx_mix(int16_t *out, int frames)
{
    EnterCriticalSection(&g_sfxcs);
    for (int v = 0; v < SFX_VOICES; v++) {
        if (!g_vc[v].active) continue;
        int vol = g_vc[v].vol * g_sfx_gain / 256;
        for (int i = 0; i < frames; i++) {
            uint32_t idx = (uint32_t)(g_vc[v].pos >> 32);
            if (idx >= g_vc[v].len) { g_vc[v].active = 0; break; }
            int s = ((int)g_vc[v].data[idx] - 128) * vol;          /* 8 bit senza segno -> 16 bit */
            int l = out[i * 2] + s, r = out[i * 2 + 1] + s;
            out[i * 2]     = (int16_t)(l > 32767 ? 32767 : l < -32768 ? -32768 : l);
            out[i * 2 + 1] = (int16_t)(r > 32767 ? 32767 : r < -32768 ? -32768 : r);
            g_vc[v].pos += g_vc[v].step;
        }
    }
    LeaveCriticalSection(&g_sfxcs);
}

static void __cdecl h_snd_init(REGS *r) { r->eax = 0; lg("snd_init_drivers: driver HMI sostituiti dal mixer del loader"); }
static void __cdecl h_snd_nop(REGS *r)  { r->eax = 0; }

static void __cdecl h_snd_play(REGS *r)
{
    const uint8_t *p = (const uint8_t *)arg(r, 0);
    uint32_t size = arg(r, 1), rate = arg(r, 2), vol = arg(r, 3);
    if (!G32(V->sfx_enabled) || !p || !size) return;
    if (rate < 2000 || rate > 48000) rate = 11025;
    int v, best = 0; uint32_t oldest = 0xffffffffu;
    EnterCriticalSection(&g_sfxcs);
    for (v = 0; v < SFX_VOICES; v++) if (!g_vc[v].active) break;
    if (v == SFX_VOICES) {   /* tutte occupate: ruba la piu' vecchia */
        for (int i = 0; i < SFX_VOICES; i++) if (g_vc[i].serial < oldest) { oldest = g_vc[i].serial; best = i; }
        v = best;
    }
    g_vc[v].data = p; g_vc[v].len = size; g_vc[v].pos = 0;
    g_vc[v].step = ((uint64_t)rate << 32) / 44100;
    g_vc[v].vol = vol > 255 ? 256 : (int)vol + (vol ? 1 : 0);
    g_vc[v].serial = ++g_sfx_serial; g_vc[v].active = 1;
    g_sfx_last = g_vc[v].serial;
    LeaveCriticalSection(&g_sfxcs);
    if (InterlockedIncrement(&g_sfx_count) <= 30 || getenv("SF2T_SNDLOG"))
        lg("snd_play: %u byte a %u Hz, volume %u (voce %d) frame %ld ptr %08x", size, rate, vol, v, (long)g_frames, arg(r, 0));
    G32(V->snd_handle) = (uint32_t)v;   /* "handle" dell'ultimo campione, usato dal gioco solo come indice */
}

static void __cdecl h_snd_is_playing(REGS *r)
{
    int playing = 0;
    deliver_pending_safe();   /* chiamata in cicli di attesa */
    EnterCriticalSection(&g_sfxcs);
    for (int v = 0; v < SFX_VOICES; v++) if (g_vc[v].active && g_vc[v].serial == g_sfx_last) playing = 1;
    LeaveCriticalSection(&g_sfxcs);
    r->eax = (uint32_t)playing;
}

static void __cdecl h_snd_stop_all(REGS *r)
{
    (void)r;
    EnterCriticalSection(&g_sfxcs);
    for (int v = 0; v < SFX_VOICES; v++) g_vc[v].active = 0;
    LeaveCriticalSection(&g_sfxcs);
}

static void sfx_install(void)
{
    InitializeCriticalSection(&g_sfxcs);
    hook(V->fn_snd_init, h_snd_init,       "snd_init_drivers");
    hook(V->fn_snd_shutdown, h_snd_nop,        "snd_shutdown");
    hook(V->fn_snd_play, h_snd_play,       "snd_play");
    hook(V->fn_snd_is_playing, h_snd_is_playing, "snd_is_playing");
    hook(V->fn_snd_stop_all, h_snd_stop_all,   "snd_stop_all");
}
