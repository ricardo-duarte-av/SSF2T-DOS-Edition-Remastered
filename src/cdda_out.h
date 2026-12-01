/*
 * Single audio output (CD music + effects). CD audio comes from the track WAV files prepared by the setup
 * e lo invia a waveOut (winmm), seguendo i comandi della libreria CD emulata (cdaudio.h).
 * Incluso da cdaudio.h.
 */
static DWORD cd_read(uint64_t pos, void *buf, DWORD n);
#define CDDA_BUFS   4
#define CDDA_FRAMES 882                       /* 20 ms: latenza bassa per gli effetti */
#define CDDA_BYTES  (CDDA_FRAMES * 4)

static CRITICAL_SECTION g_cdcs;
static uint64_t g_play_pos;                  /* byte gia' inviati all'uscita, relativi all'inizio del brano */
static FILE *g_cdda_dump;                    /* SF2T_CDDUMP=file.wav: copia di cio' che viene suonato (test) */
static uint32_t g_cdda_dumped;

static void cdda_fill(int16_t *out)
{
    memset(out, 0, CDDA_BYTES);
    if (g_menu_open) return;   /* menu F1: pausa anche per l'audio */
    EnterCriticalSection(&g_cdcs);
    if (g_cd_playing && !g_play_paused_at && g_ntr) {
        uint64_t total = (uint64_t)g_play_len * 2352;
        uint64_t left = total > g_play_pos ? total - g_play_pos : 0;
        DWORD n = (DWORD)(left < CDDA_BYTES ? left : CDDA_BYTES), got = 0;
        if (n) got = cd_read((uint64_t)g_play_from * 2352 + g_play_pos, out, n);
        g_play_pos += got;
        if (!got || g_play_pos >= total) { g_cd_playing = 0; lg("CD: fine brano"); }
        int vol = g_cd_volume * g_music_vol / 100;
        if (vol < 255) for (DWORD i = 0; i < got / 2; i++) out[i] = (int16_t)(out[i] * vol / 255);
    }
    LeaveCriticalSection(&g_cdcs);
    sfx_mix(out, CDDA_FRAMES);
    if (g_cdda_dump) { fwrite(out, 1, CDDA_BYTES, g_cdda_dump); g_cdda_dumped += CDDA_BYTES; }
}

#ifdef _WIN32
static DWORD WINAPI cdda_thread(LPVOID p)
{
    (void)p;
    WAVEFORMATEX wf = {0};
    wf.wFormatTag = WAVE_FORMAT_PCM; wf.nChannels = 2; wf.nSamplesPerSec = 44100; wf.wBitsPerSample = 16;
    wf.nBlockAlign = 4; wf.nAvgBytesPerSec = 44100 * 4;
    HANDLE ev = CreateEventA(NULL, FALSE, FALSE, NULL);
    HWAVEOUT wo = NULL;
    MMRESULT mr = waveOutOpen(&wo, WAVE_MAPPER, &wf, (DWORD_PTR)ev, 0, CALLBACK_EVENT);
    if (mr != MMSYSERR_NOERROR) { lg("CDDA: waveOutOpen fallita (%u): musica disattivata", mr); wo = NULL; }
    else lg("CDDA: uscita audio aperta (44,1 kHz stereo)");
    static int16_t buf[CDDA_BUFS][CDDA_BYTES / 2];
    WAVEHDR wh[CDDA_BUFS] = {{0}};
    for (int i = 0; i < CDDA_BUFS; i++) {
        wh[i].lpData = (LPSTR)buf[i]; wh[i].dwBufferLength = CDDA_BYTES;
        if (wo) { waveOutPrepareHeader(wo, &wh[i], sizeof wh[i]); cdda_fill(buf[i]); waveOutWrite(wo, &wh[i], sizeof wh[i]); }
    }
    for (;;) {
        if (!wo) {   /* nessun dispositivo: avanza comunque in tempo reale, cosi' la logica del gioco resta corretta */
            Sleep(20); cdda_fill(buf[0]); continue;
        }
        WaitForSingleObject(ev, 100);
        for (int i = 0; i < CDDA_BUFS; i++)
            if (wh[i].dwFlags & WHDR_DONE) { cdda_fill(buf[i]); waveOutWrite(wo, &wh[i], sizeof wh[i]); }
        if (g_cdda_dump && g_cdda_dumped > 44100 * 4 * 120) {   /* massimo 2 minuti di dump */
            fclose(g_cdda_dump); g_cdda_dump = NULL; lg("CDDA: dump chiuso");
        }
    }
    return 0;
}
#else
/* Linux: the window process plays the sound; the mix goes into a ring in the shared memory, kept ~80 ms ahead */
static DWORD WINAPI cdda_thread(LPVOID p)
{
    (void)p;
    static int16_t buf[CDDA_BYTES / 2];
    lg("CDDA: audio output through the window process (44,1 kHz stereo)");
    for (;;) {
        uint32_t w = g_sh->audio_w, r = __atomic_load_n(&g_sh->audio_r, __ATOMIC_ACQUIRE);
        if (w - r + CDDA_FRAMES > CDDA_BUFS * CDDA_FRAMES) { Sleep(2); continue; }
        cdda_fill(buf);
        for (int i = 0; i < CDDA_FRAMES; i++) {
            uint32_t k = (w + i) & (AUDIO_RING - 1);
            g_sh->audio[k * 2] = buf[i * 2]; g_sh->audio[k * 2 + 1] = buf[i * 2 + 1];
        }
        __atomic_store_n(&g_sh->audio_w, w + CDDA_FRAMES, __ATOMIC_RELEASE);
        if (g_cdda_dump && g_cdda_dumped > 44100 * 4 * 120) { fclose(g_cdda_dump); g_cdda_dump = NULL; lg("CDDA: dump chiuso"); }
    }
    return 0;
}
#endif

static void cdda_start(void)
{
    InitializeCriticalSection(&g_cdcs);
    if (getenv("SF2T_CDDUMP")) {
        g_cdda_dump = fopen(getenv("SF2T_CDDUMP"), "wb");
        if (g_cdda_dump) { static const uint8_t hdr[44] = {'R','I','F','F',0xff,0xff,0xff,0x7f,'W','A','V','E','f','m','t',' ',16,0,0,0,1,0,2,0,
            0x44,0xac,0,0,0x10,0xb1,2,0,4,0,16,0,'d','a','t','a',0xff,0xff,0xff,0x7f}; fwrite(hdr, 1, 44, g_cdda_dump); }
    }
    CreateThread(NULL, 0, cdda_thread, NULL, 0, NULL);
}
