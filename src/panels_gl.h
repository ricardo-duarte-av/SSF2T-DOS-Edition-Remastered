/*
 * Move list side panels on Linux (menu F1 > Artwork > Move list panels): the counterpart of panels.h, which
 * draws them with GDI on Windows. Same zones, layout, colours, move lists (moves.h) and shrink-to-fit rule;
 * the text is drawn with stb_truetype in DejaVu Sans (the face panels.h also uses under Wine), which has the
 * arrows. The font comes with the AppImage (usr/share/ssf2t/fonts), else from the usual system folders.
 * The texture is as large as the window and composited by the shader over the sides (artwork included).
 * Included by frontend_sdl.c after video_gl.h.
 */
#define STB_TRUETYPE_IMPLEMENTATION
#define STBTT_STATIC
#include "../third_party/stb_truetype.h"
#include "moves.h"

static int g_panels = 1;            /* 0 = off, 1 = player 1, 2 = player 2 */
static int g_side_w, g_side_h;
static uint32_t g_side_key = 0xffffffffu;

/* ------------------------------------------------------------------ fonts */
enum { PF_REG, PF_BOLD };
static struct { stbtt_fontinfo info; unsigned char *data; float asc, desc; int ok; } g_pf[2];
static int g_pf_tried;

static unsigned char *pf_read(const char *path)
{
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
    unsigned char *d = n > 0 && n < (32 << 20) ? malloc(n) : NULL;
    if (d && fread(d, 1, n, f) != (size_t)n) { free(d); d = NULL; }
    fclose(f);
    return d;
}
static int pf_load(int i, const char *file)
{
    static const char *const dirs[] = { NULL, "/usr/share/fonts/truetype/dejavu", "/usr/share/fonts/TTF",
                                         "/usr/share/fonts/dejavu-sans-fonts", "/usr/share/fonts/dejavu",
                                         "/usr/share/fonts/truetype", "/usr/local/share/fonts", NULL };
    char shipped[MAX_PATH]; snprintf(shipped, sizeof shipped, "%s/../share/ssf2t/fonts", g_exe_dir);
    for (int d = 0; d == 0 || dirs[d]; d++) {
        char p[MAX_PATH * 2]; snprintf(p, sizeof p, "%s/%s", d ? dirs[d] : shipped, file);
        unsigned char *data = pf_read(p);
        if (!data) continue;
        if (stbtt_InitFont(&g_pf[i].info, data, stbtt_GetFontOffsetForIndex(data, 0))) {
            int a, de, lg_; stbtt_GetFontVMetrics(&g_pf[i].info, &a, &de, &lg_);
            g_pf[i].data = data; g_pf[i].asc = (float)a; g_pf[i].desc = (float)de; g_pf[i].ok = 1;
            lg("move panels: font %s", p);
            return 1;
        }
        free(data);
    }
    return 0;
}
static int pf_init(void)
{
    if (!g_pf_tried) {
        g_pf_tried = 1;
        if (!pf_load(PF_REG, "DejaVuSans.ttf")) lg("move panels: DejaVuSans.ttf not found, panels off");
        else if (!pf_load(PF_BOLD, "DejaVuSans-Bold.ttf")) g_pf[PF_BOLD] = g_pf[PF_REG];
    }
    return g_pf[PF_REG].ok;
}

static uint32_t utf8_next(const char **ps, const char *end)
{
    const unsigned char *s = (const unsigned char *)*ps;
    uint32_t c = *s++;
    int n = c >= 0xf0 ? 3 : c >= 0xe0 ? 2 : c >= 0xc0 ? 1 : 0;
    if (n) c &= 0x3f >> n;
    while (n-- && (const char *)s < end && (*s & 0xc0) == 0x80) c = c << 6 | (*s++ & 0x3f);
    *ps = (const char *)s;
    return c;
}
static float pf_width(int f, float sc, const char *s, const char *e)
{
    float w = 0;
    while (s < e) { int adv, lsb; stbtt_GetCodepointHMetrics(&g_pf[f].info, (int)utf8_next(&s, e), &adv, &lsb); w += adv * sc; }
    return w;
}

/* ------------------------------------------------------------------ canvas (as in panels.h) */
#define PRGB(r, g, b) ((uint32_t)(r) | (uint32_t)(g) << 8 | (uint32_t)(b) << 16)
typedef struct { uint8_t *cov; int w, h; int x0, x1, y; int render; struct { int y0, y1; uint32_t c; } span[64]; int ns; } PCANVAS;

static void pc_glyphs(PCANVAS *pc, int f, float sc, float x, int base, const char *s, const char *e)
{
    stbtt_fontinfo *fi = &g_pf[f].info;
    static uint8_t gb[256 * 256];
    while (s < e) {
        int cp = (int)utf8_next(&s, e), adv, lsb, x0, y0, x1, y1;
        stbtt_GetCodepointHMetrics(fi, cp, &adv, &lsb);
        float fx = x - floorf(x);
        stbtt_GetCodepointBitmapBoxSubpixel(fi, cp, sc, sc, fx, 0, &x0, &y0, &x1, &y1);
        int gw = x1 - x0, gh = y1 - y0;
        if (gw > 0 && gh > 0 && gw <= 256 && gh <= 256) {
            stbtt_MakeCodepointBitmapSubpixel(fi, gb, gw, gh, gw, sc, sc, fx, 0, cp);
            int ox = (int)floorf(x) + x0, oy = base + y0;
            for (int j = 0; j < gh; j++) {
                int py = oy + j; if (py < 0 || py >= pc->h) continue;
                for (int i = 0; i < gw; i++) {
                    int px = ox + i; if (px < 0 || px >= pc->w) continue;
                    uint8_t *d = &pc->cov[(size_t)py * pc->w + px], v = gb[j * gw + i];
                    if (v > *d) *d = v;
                }
            }
        }
        x += adv * sc;
    }
}

/* the DrawText(DT_WORDBREAK) of panels.h: words wrapped inside [x0 + indent, x1), one line = ascent + descent */
static void pc_text(PCANVAS *pc, int f, int px, const char *utf8, uint32_t c, int indent, int gap)
{
    if (!*utf8) return;
    float sc = stbtt_ScaleForMappingEmToPixels(&g_pf[f].info, (float)px);
    int lh = (int)ceilf((g_pf[f].asc - g_pf[f].desc) * sc), asc = (int)(g_pf[f].asc * sc + 0.5f);
    float width = (float)(pc->x1 - pc->x0 - indent), spw = pf_width(f, sc, " ", " " + 1);
    int y = pc->y;
    const char *s = utf8;
    while (*s) {
        while (*s == ' ') s++;
        if (!*s) break;
        const char *ls = s, *le = s; float lw = 0;
        for (;;) {   /* add words while they fit (the first one always) */
            const char *we = s; while (*we && *we != ' ') we++;
            float ww = pf_width(f, sc, s, we);
            if (le != ls && lw + spw + ww > width) break;
            lw += (le != ls ? spw : 0) + ww; le = we; s = we;
            while (*s == ' ') s++;
            if (!*s) break;
        }
        if (pc->render) pc_glyphs(pc, f, sc, (float)(pc->x0 + indent), y + asc, ls, le);
        y += lh;
        s = le;
    }
    if (pc->ns < 64) { pc->span[pc->ns].y0 = pc->y; pc->span[pc->ns].y1 = y; pc->span[pc->ns].c = c; pc->ns++; }
    pc->y = y + gap;
}

/* coverage of a column -> colour + alpha over a dark box (the panel zone), as in panels.h */
static void pc_finish(PCANVAS *pc, uint32_t *out, int bx0, int by0, int bx1, int by1)
{
    if (bx0 < 0) bx0 = 0;
    if (bx1 > pc->w) bx1 = pc->w;
    if (by0 < 0) by0 = 0;
    if (by1 > pc->h) by1 = pc->h;
    const double abg = 0.72;
    for (int y = by0; y < by1; y++) {
        uint32_t c = PRGB(255, 255, 255);
        for (int i = 0; i < pc->ns; i++) if (y >= pc->span[i].y0 && y < pc->span[i].y1) c = pc->span[i].c;
        int cr = c & 255, cg = (c >> 8) & 255, cb = (c >> 16) & 255;
        for (int x = bx0; x < bx1; x++) {
            double cov = pc->cov[(size_t)y * pc->w + x] / 255.0, a = 1.0 - (1.0 - abg) * (1.0 - cov);
            int r = (int)(cr * cov / a + 0.5), gg = (int)(cg * cov / a + 0.5), bb = (int)(cb * cov / a + 0.5);
            out[(size_t)y * pc->w + x] = (uint32_t)r | ((uint32_t)gg << 8) | ((uint32_t)bb << 16) | ((uint32_t)(a * 255 + 0.5) << 24);
        }
    }
}

/* ------------------------------------------------------------------ layout (as in panels.h) */
static int g_panel_seen;
static int panel_char(int p, int *sup)
{
    if (!V || !g_base) return -1;
    if (!g_panel_seen) {
        if (G16(V->akuma_timer) || G16(V->akuma_timer + 2) || G16(V->super_count) || G16(V->super_count + 2)) g_panel_seen = 1;
        else return -1;
    }
    uint32_t ch = G32(V->select_cursor + 4 * p);
    if (ch > 16) return -1;
    *sup = ch < 16 && G16(V->colour + 2 * p) >= 8 && G16(V->colour + 2 * p) <= 9;
    return (int)ch;
}

static void panel_zone(int w, int h, int vx, int vw, int side, int *x0, int *y0, int *x1, int *y1)
{
    int m = w / 96;
    if (side == 0) { *x0 = m; *x1 = vx - m; } else { *x0 = vx + vw + m; *x1 = w - m; }
    *y0 = h * 6 / 100; *y1 = h * 94 / 100;
}

static int panels_draw(PCANVAS *L, PCANVAS *R, int fs, int ch, int sup, int ybot)
{
    const int fName = fs * 2, fHdr = fs * 5 / 4, fTxt = fs, fSmall = fs * 4 / 5;
    const uint32_t cName = PRGB(255, 204, 64), cHdr = PRGB(255, 110, 90), cMove = PRGB(255, 255, 255), cIn = PRGB(150, 215, 255),
                   cTxt = PRGB(230, 225, 235), cNote = PRGB(175, 170, 185);
    const MOVESET *m = &g_moves[ch];
    int gap = fs / 2;
    char name[64]; snprintf(name, sizeof name, "%s%s", sup ? "Super " : "", m->name);
    L->ns = R->ns = 0;
    int ly = L->y, ry = R->y;

    pc_text(L, PF_BOLD, fName, name, cName, 0, gap);
    pc_text(L, PF_BOLD, fHdr, T(S_PAN_TIPS), cHdr, 0, gap);
    for (int i = 0; i < 3; i++) {
        char t[400]; snprintf(t, sizeof t, "\xe2\x80\xa2 %s", m->tips[i][g_lang]);
        pc_text(L, PF_REG, fTxt, t, cTxt, 0, gap);
    }
    if (sup) { L->y += gap; pc_text(L, PF_REG, fSmall, T(S_PAN_SUPERVER), cNote, 0, gap); }
    L->y += gap; pc_text(L, PF_REG, fSmall, T(S_PAN_LEGEND), cNote, 0, 0);

    pc_text(R, PF_BOLD, fName, name, cName, 0, gap);
    if (m->super.name && !sup) {
        pc_text(R, PF_BOLD, fHdr, "SUPER COMBO", cHdr, 0, gap / 2);
        pc_text(R, PF_BOLD, fTxt, m->super.name, cMove, 0, 0);
        pc_text(R, PF_REG, fTxt, m->super.input, cIn, fs, gap * 2);
    }
    pc_text(R, PF_BOLD, fHdr, T(S_PAN_SPECIALS), cHdr, 0, gap / 2);
    for (int i = 0; i < 6 && m->sp[i].name; i++) {
        pc_text(R, PF_BOLD, fTxt, m->sp[i].name, cMove, 0, 0);
        pc_text(R, PF_REG, fTxt, m->sp[i].input, cIn, fs, gap);
    }
    int fits = L->y <= ybot && R->y <= ybot;
    if (!fits || !L->render) { L->y = ly; R->y = ry; }
    return fits;
}

static int panels_build(uint32_t *out, uint8_t *cov, int w, int h, int vx, int vw, int ch, int sup)
{
    memset(out, 0, (size_t)w * h * 4);
    memset(cov, 0, (size_t)w * h);
    int lx0, ly0, lx1, ly1, rx0, ry0, rx1, ry1;
    panel_zone(w, h, vx, vw, 0, &lx0, &ly0, &lx1, &ly1);
    panel_zone(w, h, vx, vw, 1, &rx0, &ry0, &rx1, &ry1);
    int zw = lx1 - lx0;
    if (zw < w / 14) return 0;            /* no room at the sides */
    int pad = zw / 12; if (pad < 6) pad = 6;
    PCANVAS L = { cov, w, h, lx0 + pad, lx1 - pad, ly0 + pad, 0 };
    PCANVAS R = { cov, w, h, rx0 + pad, rx1 - pad, ry0 + pad, 0 };
    int fs = (zw - 2 * pad) / 9; if (fs > h / 30) fs = h / 30;
    while (fs > 8 && !panels_draw(&L, &R, fs, ch, sup, ly1 - pad)) fs--;   /* measure only */
    if (fs < 8) fs = 8;
    L.render = R.render = 1;
    panels_draw(&L, &R, fs, ch, sup, 1 << 30);
    pc_finish(&L, out, lx0, ly0, lx1, ly1);
    pc_finish(&R, out, rx0, ry0, rx1, ry1);
    return 1;
}

/* called by gl_present with the game rectangle: rebuilds the panels texture when needed */
static void panels_update(int vx, int vy, int vw, int vh)
{
    (void)vy; (void)vh;
    int sup = 0, ch = g_panels ? panel_char(g_panels - 1, &sup) : -1;
    if (ch < 0 || !pf_init()) { g_side_on = 0; g_side_key = 0xffffffffu; return; }
    uint32_t key = (uint32_t)ch | (uint32_t)sup << 5 | (uint32_t)g_lang << 6 | (uint32_t)(vx & 0xfff) << 8 | (uint32_t)(g_bb_w + g_bb_h * 7) << 20;
    if (key == g_side_key) return;
    g_side_key = key;
    pglActiveTexture(GL_TEXTURE4);
    if (g_side_w != g_bb_w || g_side_h != g_bb_h || !g_t_side) {
        if (g_t_side) { pglDeleteTextures(1, &g_t_side); g_t_side = 0; }
        g_t_side = gl_tex(g_bb_w, g_bb_h, GL_RGBA8, GL_RGBA, 0);
        g_side_w = g_bb_w; g_side_h = g_bb_h;
    }
    g_side_on = 0;
    uint32_t *buf = malloc((size_t)g_bb_w * g_bb_h * 4);
    uint8_t *cov = malloc((size_t)g_bb_w * g_bb_h);
    if (buf && cov && panels_build(buf, cov, g_bb_w, g_bb_h, vx, vw, ch, sup)) {
        pglBindTexture(GL_TEXTURE_2D, g_t_side);
        pglTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, g_bb_w, g_bb_h, GL_RGBA, GL_UNSIGNED_BYTE, buf);
        g_side_on = 1;
    }
    free(buf); free(cov);
    lg("move panels: %s%s (%dx%d)%s", sup ? "Super " : "", g_moves[ch].name, g_bb_w, g_bb_h, g_side_on ? "" : ", no room at the sides");
}
