/*
 * Setup: builds the game folder from the user's own disc image (or from an existing installation).
 *
 *   <loader folder>\game\    game files: the CD archive SF2TURBO.1 (PKWARE DCL "implode", index in IMAGE.DAT)
 *                            unpacked exactly like the original INSTALL.EXE, plus the CD root files
 *   <loader folder>\cd\      what the game checks on the "CD" (root files; SF2TURBO.1 as an empty marker)
 *   <loader folder>\audio\   one WAV per CD audio track + disc.txt (layout for the virtual CD)
 *
 * Nothing outside the loader folder is referenced, so the folder can be renamed or moved.
 * Included by loader.c.
 */
#ifdef _WIN32
#include <commdlg.h>
#include <shlobj.h>
#endif
#include "../third_party/blast.h"
#define DR_MP3_IMPLEMENTATION
#include "../third_party/dr_mp3.h"
#define DR_FLAC_IMPLEMENTATION
#include "../third_party/dr_flac.h"
#define DR_WAV_IMPLEMENTATION
#include "../third_party/dr_wav.h"
#define STB_VORBIS_HEADER_ONLY
#include "../third_party/stb_vorbis.c"
#include "discimage.h"

static HWND g_setup_wnd, g_setup_text;
static char g_setup_status[512];
static volatile LONG g_setup_status_n;   /* bumped at every new status (the Linux window polls it) */
static void setup_status(const char *fmt, ...)
{
    va_list ap; va_start(ap, fmt); vsnprintf(g_setup_status, sizeof g_setup_status, fmt, ap); va_end(ap);
    InterlockedIncrement(&g_setup_status_n);
#ifdef _WIN32
    if (g_setup_text) PostMessageA(g_setup_wnd, WM_APP, 0, 0);
#endif
    lg("setup: %s", g_setup_status);
}

static int mkdirs(const char *path)   /* creates every level of path (a folder) */
{
    char p[MAX_PATH]; strcpy(p, path);
    for (char *c = p + 3; *c; c++) if (*c == '\\' || *c == '/') { char k = *c; *c = 0; CreateDirectoryA(p, NULL); *c = k; }
    CreateDirectoryA(p, NULL);
    return GetFileAttributesA(p) & FILE_ATTRIBUTE_DIRECTORY;
}
static int write_file(const char *path, const void *data, size_t n)
{
    char dir[MAX_PATH]; path_dir(path, dir); if (dir[0]) mkdirs(dir);
    FILE *f = fopen(path, "wb"); if (!f) return 0;
    int ok = fwrite(data, 1, n, f) == n; fclose(f);
    return ok;
}

#include "rtpatch.h"

/* ------------------------------------------------------------------ ISO9660 */
typedef struct { const DTRACK *t; uint32_t root_lba, root_len; } ISOFS;
typedef struct { char name[64]; uint32_t lba, size; int dir; } ISOENT;

static int iso_open(ISOFS *fs, const DTRACK *t)
{
    uint8_t s[2048];
    fs->t = t;
    if (!disc_read_data(t, 16, 1, s) || memcmp(s + 1, "CD001", 5)) return 0;
    fs->root_lba = *(uint32_t *)(s + 156 + 2); fs->root_len = *(uint32_t *)(s + 156 + 10);
    return 1;
}
/* lists a directory; returns entry count */
static int iso_list(ISOFS *fs, uint32_t lba, uint32_t len, ISOENT *out, int max)
{
    uint32_t ns = (len + 2047) / 2048; uint8_t *b = malloc(ns * 2048); int n = 0;
    if (!disc_read_data(fs->t, lba, ns, b)) { free(b); return 0; }
    for (uint32_t p = 0; p < len && n < max; ) {
        int rl = b[p];
        if (!rl) { p = (p / 2048 + 1) * 2048; continue; }
        int nl = b[p + 32];
        if (!(nl == 1 && (b[p + 33] == 0 || b[p + 33] == 1))) {
            ISOENT *e = &out[n++];
            memcpy(e->name, b + p + 33, nl < 63 ? nl : 63); e->name[nl < 63 ? nl : 63] = 0;
            char *sc = strchr(e->name, ';'); if (sc) *sc = 0;
            size_t L = strlen(e->name); if (L && e->name[L - 1] == '.') e->name[L - 1] = 0;
            e->lba = *(uint32_t *)(b + p + 2); e->size = *(uint32_t *)(b + p + 10); e->dir = b[p + 25] & 2;
        }
        p += rl;
    }
    free(b);
    return n;
}
static uint8_t *iso_read(ISOFS *fs, const ISOENT *e)
{
    uint32_t ns = (e->size + 2047) / 2048; uint8_t *b = malloc(ns * 2048 + 1);
    if (!disc_read_data(fs->t, e->lba, ns, b)) { free(b); return NULL; }
    return b;
}

/* ------------------------------------------------------------------ PKWARE DCL (blast) */
typedef struct { const uint8_t *p; size_t n; int used; } BIN_IN;
typedef struct { uint8_t *p; size_t n, cap; } BIN_OUT;
static unsigned dcl_in(void *h, unsigned char **buf) { BIN_IN *i = h; if (i->used) return 0; i->used = 1; *buf = (unsigned char *)i->p; return (unsigned)i->n; }
static int dcl_out(void *h, unsigned char *buf, unsigned len)
{
    BIN_OUT *o = h;
    if (o->n + len > o->cap) { o->cap = (o->n + len) * 2; o->p = realloc(o->p, o->cap); if (!o->p) return 1; }
    memcpy(o->p + o->n, buf, len); o->n += len; return 0;
}
static uint8_t *dcl_unpack(const uint8_t *src, size_t n, size_t expect, size_t *got)
{
    BIN_IN in = { src, n, 0 }; BIN_OUT out = { malloc(expect + 1), 0, expect + 1 };
    int r = blast(dcl_in, &in, dcl_out, &out, NULL, NULL);
    *got = out.n;
    if (r != 0 && r != -1) { free(out.p); return NULL; }   /* -1 = input ended after the stream: fine */
    return out.p;
}

/* ------------------------------------------------------------------ audio tracks -> WAV 44.1 kHz stereo 16 bit */
static int wav_write(const char *path, const int16_t *pcm, uint64_t frames)
{
    FILE *f = fopen(path, "wb"); if (!f) return 0;
    uint32_t data = (uint32_t)(frames * 4);
    uint8_t h[44] = { 'R','I','F','F' }; *(uint32_t *)(h + 4) = 36 + data; memcpy(h + 8, "WAVEfmt ", 8);
    *(uint32_t *)(h + 16) = 16; *(uint16_t *)(h + 20) = 1; *(uint16_t *)(h + 22) = 2; *(uint32_t *)(h + 24) = 44100;
    *(uint32_t *)(h + 28) = 44100 * 4; *(uint16_t *)(h + 32) = 4; *(uint16_t *)(h + 34) = 16; memcpy(h + 36, "data", 4);
    *(uint32_t *)(h + 40) = data;
    int ok = fwrite(h, 1, 44, f) == 44 && fwrite(pcm, 4, (size_t)frames, f) == frames;
    fclose(f);
    return ok;
}
/* converts any channel count / rate to 44.1 kHz stereo (linear resampling); frees src */
static int16_t *to_cd_format(int16_t *src, uint64_t frames, int ch, int rate, uint64_t *out_frames)
{
    if (ch == 2 && rate == 44100) { *out_frames = frames; return src; }
    uint64_t n = rate == 44100 ? frames : (uint64_t)((double)frames * 44100 / rate);
    int16_t *o = malloc((size_t)n * 4 + 4);
    for (uint64_t i = 0; i < n; i++) {
        double sp = rate == 44100 ? (double)i : (double)i * rate / 44100; uint64_t a = (uint64_t)sp; double fr = sp - a;
        if (a + 1 >= frames) { a = frames ? frames - 1 : 0; fr = 0; }
        for (int c = 0; c < 2; c++) {
            int sc = ch == 1 ? 0 : c;
            double v = src[a * ch + sc] * (1 - fr) + src[(a + 1 < frames ? a + 1 : a) * ch + sc] * fr;
            o[i * 2 + c] = (int16_t)v;
        }
    }
    free(src); *out_frames = n; return o;
}
static int convert_track(const DTRACK *t, const char *out)
{
    int16_t *pcm = NULL; uint64_t frames = 0; int ch = 2, rate = 44100;
    if (t->ftype == TF_RAW) {
        FILE *f = fopen(t->file, "rb"); if (!f) return 0;
        uint32_t ns = t->sectors; pcm = malloc((size_t)ns * 2352 + 4);
        uint8_t *raw = malloc(t->sector_size);
        for (uint32_t i = 0; i < ns; i++) {
            _fseeki64(f, (long long)(t->offset + (uint64_t)i * t->sector_size), SEEK_SET);
            if (fread(raw, 1, t->sector_size, f) != (size_t)t->sector_size) { ns = i; break; }
            memcpy((uint8_t *)pcm + (size_t)i * 2352, raw, 2352);   /* 2448-byte sectors: skip the subchannel */
        }
        free(raw); fclose(f);
        frames = (uint64_t)ns * 588;
        if (t->swap) for (uint64_t i = 0; i < frames * 2; i++) { uint16_t v = (uint16_t)pcm[i]; pcm[i] = (int16_t)(v << 8 | v >> 8); }
    } else if (t->ftype == TF_WAV) {
        unsigned int c, r; drwav_uint64 fc;
        pcm = drwav_open_file_and_read_pcm_frames_s16(t->file, &c, &r, &fc, NULL); ch = c; rate = r; frames = fc;
    } else if (t->ftype == TF_MP3) {
        drmp3_config cfg; drmp3_uint64 fc;
        pcm = drmp3_open_file_and_read_pcm_frames_s16(t->file, &cfg, &fc, NULL); ch = cfg.channels; rate = cfg.sampleRate; frames = fc;
    } else if (t->ftype == TF_FLAC) {
        unsigned int c, r; drflac_uint64 fc;
        pcm = drflac_open_file_and_read_pcm_frames_s16(t->file, &c, &r, &fc, NULL); ch = c; rate = r; frames = fc;
    } else if (t->ftype == TF_OGG) {
        int c, r; short *o = NULL;
        int n = stb_vorbis_decode_filename(t->file, &c, &r, &o);
        if (n > 0) { pcm = (int16_t *)o; ch = c; rate = r; frames = (uint64_t)n; }
    }
    if (!pcm || !frames || ch < 1 || ch > 2) { free(pcm); return 0; }
    if (t->ftype != TF_RAW) {   /* decoders allocate with their own allocator: copy into ours */
        int16_t *c = malloc((size_t)frames * ch * 2 + 4); memcpy(c, pcm, (size_t)frames * ch * 2);
        if (t->ftype == TF_WAV) drwav_free(pcm, NULL); else if (t->ftype == TF_MP3) drmp3_free(pcm, NULL);
        else if (t->ftype == TF_FLAC) drflac_free(pcm, NULL); else free(pcm);
        pcm = c;
    }
    pcm = to_cd_format(pcm, frames, ch, rate, &frames);
    int ok = wav_write(out, pcm, frames);
    free(pcm);
    return ok;
}

/* ------------------------------------------------------------------ copy of an installed game folder */
static int copy_tree(const char *src, const char *dst, int *count)
{
    char pat[MAX_PATH]; snprintf(pat, MAX_PATH, "%s\\*", src);
    WIN32_FIND_DATAA fd; HANDLE h = FindFirstFileA(pat, &fd);
    if (h == INVALID_HANDLE_VALUE) return 0;
    mkdirs(dst);
    do {
        if (!strcmp(fd.cFileName, ".") || !strcmp(fd.cFileName, "..")) continue;
        char s[MAX_PATH], d[MAX_PATH]; snprintf(s, MAX_PATH, "%s\\%s", src, fd.cFileName); snprintf(d, MAX_PATH, "%s\\%s", dst, fd.cFileName);
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) copy_tree(s, d, count);
        else { CopyFileA(s, d, FALSE); if (++*count % 50 == 0) setup_status(T(S_SETUP_STEP_COPY), *count); }
    } while (FindNextFileA(h, &fd));
    FindClose(h);
    return 1;
}

/* default configuration files normally written by the DOS installer / SETUP */
static void write_defaults(const char *game)
{
    char p[MAX_PATH], q[MAX_PATH];
    snprintf(p, MAX_PATH, "%s\\RESOURCE.CFG", game); snprintf(q, MAX_PATH, "%s\\DEFAULT.CFG", game);
    if (!file_exists(p) && file_exists(q)) CopyFileA(q, p, TRUE);
    snprintf(p, MAX_PATH, "%s\\HMISET.CFG", game);
    if (!file_exists(p)) {
        static const char hmi[] = "\r\n[DIGITAL]\r\nDeviceName  = Sound Blaster 16\r\nDeviceIRQ   = 7\r\nDeviceDMA   = 1\r\nDevicePort  = 0x220\r\nDeviceID    = 0xe015\r\n\r\n"
                                  "[MIDI]\r\nDeviceName  = MPU-401\r\nDevicePort  = 0x330\r\nDeviceID    = 0xa001\r\n";
        write_file(p, hmi, sizeof hmi - 1);
    }
}

/* ------------------------------------------------------------------ the actual work */
typedef struct { char base[MAX_PATH], image[MAX_PATH], folder[MAX_PATH]; int ok, audio_tracks, patches; char err[512], ver[64]; } SETUPJOB;

static int setup_from_image(SETUPJOB *j, int want_game)
{
    char game[MAX_PATH], cd[MAX_PATH], audio[MAX_PATH], p[MAX_PATH];
    snprintf(game, MAX_PATH, "%s\\game", j->base); snprintf(cd, MAX_PATH, "%s\\cd", j->base); snprintf(audio, MAX_PATH, "%s\\audio", j->base);
    setup_status("%s", T(S_SETUP_STEP_READ));
    static DISC d;
    if (!disc_open(j->image, &d)) { strcpy(j->err, d.err); return 0; }
    const DTRACK *data = NULL;
    for (int i = 0; i < d.n; i++) if (!d.t[i].audio) { data = &d.t[i]; break; }
    if (!data) { strcpy(j->err, T(S_E_NODATA)); return 0; }
    lg("setup: image %s, %d tracks, data track %d (%s, %d-byte sectors, %u sectors)", j->image, d.n, data->num, data->file, data->sector_size, data->sectors);
    ISOFS fs;
    if (!iso_open(&fs, data)) { strcpy(j->err, T(S_E_ISO)); return 0; }
    static ISOENT root[256];
    int nr = iso_list(&fs, fs.root_lba, fs.root_len, root, 256);
    const ISOENT *e_img = NULL, *e_arc = NULL;
    for (int i = 0; i < nr; i++) {
        if (!_stricmp(root[i].name, "IMAGE.DAT")) e_img = &root[i];
        if (!_stricmp(root[i].name, "SF2TURBO.1")) e_arc = &root[i];
    }
    if (!e_img || !e_arc) { snprintf(j->err, sizeof j->err, T(S_E_NOGAME), !e_img ? "IMAGE.DAT" : "SF2TURBO.1"); return 0; }
    /* cd\: root files of the disc (the archive only as an empty marker: the game just checks it exists) */
    mkdirs(cd);
    for (int i = 0; i < nr; i++) {
        if (root[i].dir) continue;
        snprintf(p, MAX_PATH, "%s\\%s", cd, root[i].name);
        if (&root[i] == e_arc) { write_file(p, "", 0); continue; }
        uint8_t *b = iso_read(&fs, &root[i]); if (!b) continue;
        write_file(p, b, root[i].size);
        if (want_game) { snprintf(p, MAX_PATH, "%s\\%s", game, root[i].name); write_file(p, b, root[i].size); }
        free(b);
    }
    if (want_game) {
        /* unpack the archive like INSTALL.EXE: IMAGE.DAT = count, then name / first byte / last byte / size */
        uint8_t *idx = iso_read(&fs, e_img), *arc = iso_read(&fs, e_arc);
        if (!idx || !arc) { snprintf(j->err, sizeof j->err, T(S_E_OPEN), "SF2TURBO.1"); free(idx); free(arc); return 0; }
        idx[e_img->size] = 0;
        char *save, *tok = strtok_r((char *)idx, "\r\n", &save);
        int count = tok ? atoi(tok) : 0;
        for (int k = 0; k < count; k++) {
            char *name = strtok_r(NULL, "\r\n", &save), *sa = strtok_r(NULL, "\r\n", &save);
            char *sb = strtok_r(NULL, "\r\n", &save), *ss = strtok_r(NULL, "\r\n", &save);
            if (!name || !sa || !sb || !ss) break;
            long a = atol(sa), b = atol(sb); size_t sz = (size_t)atol(ss), got = 0;
            if (b >= (long)e_arc->size) b = (long)e_arc->size - 1;   /* the last entry ends one byte past the archive */
            if (a < 0 || b < a) continue;
            /* each file is a separate DCL stream; in this archive the stream can start one byte before the listed offset */
            uint8_t *out = NULL;
            for (int back = 0; back <= 1 && !out; back++) {
                if (a - back < 0) break;
                out = dcl_unpack(arc + a - back, (size_t)(b - a + back + 1), sz, &got);
                if (out && got != sz) { free(out); out = NULL; }
            }
            if (!out) { lg("setup: cannot unpack %s", name); continue; }
            snprintf(p, MAX_PATH, "%s\\%s", game, name);
            if (!write_file(p, out, sz)) { snprintf(j->err, sizeof j->err, T(S_E_WRITE), p); free(out); free(idx); free(arc); return 0; }
            free(out);
            if (k % 25 == 0 || k == count - 1) setup_status(T(S_SETUP_STEP_EXTRACT), k + 1, count);
        }
        free(idx); free(arc);
        write_defaults(game);
    }
    /* audio tracks */
    mkdirs(audio);
    snprintf(p, MAX_PATH, "%s\\disc.txt", audio);
    FILE *dt = fopen(p, "w");
    if (!dt) { snprintf(j->err, sizeof j->err, T(S_E_WRITE), p); return 0; }
    fprintf(dt, "# SSF2T virtual CD layout (written by the setup)\ndata %u\n", data->sectors ? data->sectors : 5559);
    int na = 0, total = 0;
    for (int i = 0; i < d.n; i++) total += d.t[i].audio;
    for (int i = 0; i < d.n; i++) {
        if (!d.t[i].audio) continue;
        setup_status(T(S_SETUP_STEP_AUDIO), na + 1, total);
        char name[32]; snprintf(name, sizeof name, "track%02d.wav", d.t[i].num);
        snprintf(p, MAX_PATH, "%s\\%s", audio, name);
        if (convert_track(&d.t[i], p)) { fprintf(dt, "track %d %s\n", d.t[i].num, name); na++; }
        else lg("setup: audio track %d (%s) could not be converted", d.t[i].num, d.t[i].file);
    }
    fclose(dt);
    j->audio_tracks = na;
    return 1;
}

static DWORD WINAPI setup_worker(LPVOID arg)
{
    SETUPJOB *j = arg;
    char game[MAX_PATH], exe[MAX_PATH];
    snprintf(game, MAX_PATH, "%s\\game", j->base); snprintf(exe, MAX_PATH, "%s\\SF2TURBO.EXE", game);
    j->ok = 0;
    if (j->folder[0]) {
        int n = 0;
        if (!copy_tree(j->folder, game, &n)) { snprintf(j->err, sizeof j->err, T(S_E_OPEN), j->folder); goto done; }
        write_defaults(game);
        if (j->image[0] && !setup_from_image(j, 0)) goto done;
        if (!j->image[0]) {   /* no disc: empty layout so that the game starts (without music) */
            char p[MAX_PATH]; snprintf(p, MAX_PATH, "%s\\cd\\SF2TURBO.1", j->base); write_file(p, "", 0);
            snprintf(p, MAX_PATH, "%s\\audio\\disc.txt", j->base); write_file(p, "data 5559\n", 10);
        }
    } else if (!setup_from_image(j, 1)) goto done;
    /* official patches the user put in the patches folder (1.0 -> 1.5 -> 1.6) */
    setup_status("%s", T(S_SETUP_STEP_PATCH));
    j->patches = patches_apply(j->base, game);
    /* identify the executable we ended up with */
    {
        FILE *f = fopen(exe, "rb");
        if (!f) { snprintf(j->err, sizeof j->err, T(S_E_NOGAME), "SF2TURBO.EXE"); goto done; }
        fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
        uint8_t *b = malloc(n); fread(b, 1, n, f); fclose(f);
        const GAMEVER *v = version_detect(b, n);
        if (!v) { snprintf(j->err, sizeof j->err, T(S_ERR_VERSION), n, crc32_buf(b, n)); free(b); goto done; }
        strcpy(j->ver, v->name); free(b);
    }
    j->ok = 1;
done:
#ifdef _WIN32
    if (g_setup_wnd) PostMessageA(g_setup_wnd, WM_APP + 1, 0, 0);
#endif
    return 0;
}

#ifdef _WIN32   /* Linux: setup_main() is in the window program (SDL dialogs) */
/* ------------------------------------------------------------------ user interface */
static LRESULT CALLBACK setup_wndproc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    if (m == WM_APP) { SetWindowTextW(g_setup_text, W(g_setup_status)); return 0; }
    if (m == WM_CLOSE) return 0;   /* cannot be closed while working */
    return DefWindowProcW(h, m, w, l);
}

static int pick_image(char *out)
{
    WCHAR file[MAX_PATH] = L"", filter[512];
    WCHAR *f = filter;
    f += swprintf(f, 200, L"%ls (*.cue;*.mds;*.ccd;*.nrg;*.iso;*.bin;*.img;*.mdf)", W(T(S_SETUP_FILTER_IMG))) + 1;
    f += swprintf(f, 100, L"*.cue;*.mds;*.ccd;*.nrg;*.iso;*.bin;*.img;*.mdf") + 1;
    f += swprintf(f, 100, L"%ls (*.*)", W(T(S_SETUP_FILTER_ALL))) + 1;
    f += swprintf(f, 10, L"*.*") + 1; *f = 0;
    OPENFILENAMEW o = { sizeof o };
    o.lpstrFilter = filter; o.lpstrFile = file; o.nMaxFile = MAX_PATH; o.lpstrTitle = W(T(S_SETUP_PICK));
    o.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
    if (!GetOpenFileNameW(&o)) return 0;
    WideCharToMultiByte(CP_ACP, 0, file, -1, out, MAX_PATH, NULL, NULL);
    return 1;
}
static int pick_folder(char *out)
{
    BROWSEINFOW bi = { 0 }; WCHAR disp[MAX_PATH];
    bi.lpszTitle = W(T(S_SETUP_PICK_FOLDER)); bi.pszDisplayName = disp; bi.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE;
    LPITEMIDLIST id = SHBrowseForFolderW(&bi);
    if (!id) return 0;
    WCHAR path[MAX_PATH]; int ok = SHGetPathFromIDListW(id, path); CoTaskMemFree(id);
    if (ok) WideCharToMultiByte(CP_ACP, 0, path, -1, out, MAX_PATH, NULL, NULL);
    return ok;
}

/* returns 1 when the game folder is ready */
static int setup_main(const char *base, const char *src)
{
    static SETUPJOB j; memset(&j, 0, sizeof j);
    strcpy(j.base, base);
    int quiet = getenv("SF2T_SETUP_QUIET") != NULL;
    CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
    if (src) {
        if (GetFileAttributesA(src) & FILE_ATTRIBUTE_DIRECTORY && GetFileAttributesA(src) != INVALID_FILE_ATTRIBUTES) strcpy(j.folder, src);
        else strcpy(j.image, src);
        const char *img2 = getenv("SF2T_SETUP_IMAGE");   /* folder + image (tests) */
        if (j.folder[0] && img2) strcpy(j.image, img2);
    } else {
        if (MessageBoxW(NULL, W(T(S_SETUP_WELCOME)), W(T(S_SETUP_TITLE)), MB_OKCANCEL | MB_ICONINFORMATION) != IDOK) return 0;
        if (!pick_image(j.image)) {
            if (MessageBoxW(NULL, W(T(S_SETUP_ASK_FOLDER)), W(T(S_SETUP_TITLE)), MB_YESNO | MB_ICONQUESTION) != IDYES || !pick_folder(j.folder)) return 0;
            if (MessageBoxW(NULL, W(T(S_SETUP_ASK_AUDIO)), W(T(S_SETUP_TITLE)), MB_YESNO | MB_ICONQUESTION) == IDYES) pick_image(j.image);
        }
    }
    lg("setup: base %s, image '%s', folder '%s'", j.base, j.image, j.folder);
    /* small progress window */
    WNDCLASSW wc = { 0 }; wc.lpfnWndProc = setup_wndproc; wc.hInstance = GetModuleHandleA(NULL); wc.lpszClassName = L"SSF2TSetup";
    wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1); wc.hCursor = LoadCursor(NULL, IDC_WAIT);
    wc.hIcon = LoadIconW(wc.hInstance, MAKEINTRESOURCEW(1));
    RegisterClassW(&wc);
    g_setup_wnd = CreateWindowW(L"SSF2TSetup", W(T(S_SETUP_TITLE)), WS_CAPTION | WS_VISIBLE, CW_USEDEFAULT, CW_USEDEFAULT, 460, 120, NULL, NULL, wc.hInstance, NULL);
    g_setup_text = CreateWindowW(L"STATIC", W(T(S_SETUP_STEP_READ)), WS_CHILD | WS_VISIBLE, 16, 24, 420, 40, g_setup_wnd, NULL, wc.hInstance, NULL);
    SendMessageW(g_setup_text, WM_SETFONT, (WPARAM)GetStockObject(DEFAULT_GUI_FONT), TRUE);
    HANDLE th = CreateThread(NULL, 0, setup_worker, &j, 0, NULL);
    MSG msg;
    while (WaitForSingleObject(th, 0) == WAIT_TIMEOUT) {
        while (PeekMessageW(&msg, NULL, 0, 0, PM_REMOVE)) { TranslateMessage(&msg); DispatchMessageW(&msg); }
        MsgWaitForMultipleObjects(1, &th, FALSE, 50, QS_ALLINPUT);
    }
    DestroyWindow(g_setup_wnd); g_setup_wnd = NULL; g_setup_text = NULL;
    char m[800];
    if (!j.ok) {
        snprintf(m, sizeof m, T(S_SETUP_FAILED), j.err); lg("setup FAILED: %s", j.err);
        if (!quiet) MessageBoxW(NULL, W(m), W(T(S_SETUP_TITLE)), MB_ICONERROR);
        return 0;
    }
    snprintf(m, sizeof m, T(j.audio_tracks ? S_SETUP_DONE : S_SETUP_DONE_NOAUDIO), j.ver);
    lg("setup OK: %s, %d audio tracks", j.ver, j.audio_tracks);
    if (!quiet) MessageBoxW(NULL, W(m), W(T(S_SETUP_TITLE)), MB_ICONINFORMATION);
    return 1;
}
#endif
