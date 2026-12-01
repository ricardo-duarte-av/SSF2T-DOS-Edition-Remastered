/*
 * Linux artwork / bezels: PNG, JPG or BMP images in the "artwork" folder, as on Windows (artwork.h):
 * - an opaque image is drawn around the game (background);
 * - an image with transparency (MAME-style bezel with a "window") is drawn over the game.
 * Decoded with stb_image, shown as an OpenGL texture. Included by frontend_sdl.c after video_gl.h.
 */
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#define STBI_ONLY_BMP
#define STBI_NO_STDIO
#include "../third_party/stb_image.h"

#define ART_MAX 32
static char g_art_files[ART_MAX][MAX_PATH];
static const char *g_art_opts[ART_MAX + 1];
static int g_art_n;                 /* number of entries (0 = "None") */
static int g_art_sel;               /* chosen entry */
static char g_art_dir[MAX_PATH];

static void art_scan(void)
{
    GetModuleFileNameA(NULL, g_art_dir, MAX_PATH);
    char *sl = strrchr(g_art_dir, '\\'); if (sl) strcpy(sl + 1, "artwork"); else strcpy(g_art_dir, "artwork");
    CreateDirectoryA(g_art_dir, NULL);
    g_art_opts[0] = T(S_O_NONE); g_art_n = 1;
    const char *pats[] = { "*.png", "*.jpg", "*.jpeg", "*.bmp" };
    for (int k = 0; k < 4; k++) {
        char pat[MAX_PATH]; snprintf(pat, MAX_PATH, "%s\\%s", g_art_dir, pats[k]);
        WIN32_FIND_DATAA fd; HANDLE h = FindFirstFileA(pat, &fd);
        if (h == INVALID_HANDLE_VALUE) continue;
        do {
            if (g_art_n > ART_MAX) break;
            int dup = 0; for (int i = 1; i < g_art_n; i++) if (!_stricmp(g_art_files[i - 1], fd.cFileName)) dup = 1;
            if (dup) continue;
            strcpy(g_art_files[g_art_n - 1], fd.cFileName);
            g_art_opts[g_art_n] = g_art_files[g_art_n - 1];
            g_art_n++;
        } while (FindNextFileA(h, &fd));
        FindClose(h);
    }
    lg("artwork: %d images in %s", g_art_n - 1, g_art_dir);
}

static void art_unload(void)
{
    if (g_t_art) { pglDeleteTextures(1, &g_t_art); g_t_art = 0; }
    g_art_w = g_art_h = 0;
}

/* loads the chosen artwork (g_art_sel) into a texture */
static void art_load(void)
{
    art_unload();
    if (!g_gl_ok || g_art_sel <= 0 || g_art_sel >= g_art_n) return;
    char path[MAX_PATH]; snprintf(path, MAX_PATH, "%s\\%s", g_art_dir, g_art_files[g_art_sel - 1]);
    FILE *f = fopen(path, "rb");
    if (!f) { lg("artwork: cannot open %s", path); return; }
    fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
    uint8_t *buf = n > 0 && n < (64l << 20) ? malloc(n) : NULL;
    size_t got = buf ? fread(buf, 1, n, f) : 0; fclose(f);
    int w = 0, h = 0, ch = 0;
    uint8_t *px = got ? stbi_load_from_memory(buf, (int)got, &w, &h, &ch, 4) : NULL;
    free(buf);
    if (!px || w <= 0 || h <= 0 || w > 8192 || h > 8192) { lg("artwork: cannot load %s", path); stbi_image_free(px); return; }
    int alpha = 0;
    for (size_t i = 0; i < (size_t)w * h; i++) if (px[i * 4 + 3] < 250) { alpha = 1; break; }
    g_t_art = gl_tex(w, h, GL_RGBA8, GL_RGBA, 1);
    pglTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, px);
    stbi_image_free(px);
    g_art_w = w; g_art_h = h; g_art_alpha = alpha;
    lg("artwork: %s (%dx%d, %s)", g_art_files[g_art_sel - 1], w, h, alpha ? "transparent bezel: over the game" : "opaque: around the game");
}

static void art_select_by_name(const char *name)
{
    g_art_sel = 0;
    for (int i = 1; i < g_art_n; i++) if (!_stricmp(g_art_files[i - 1], name)) g_art_sel = i;
}
