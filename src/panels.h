/*
 * Move list side panels (menu F1 > Artwork > Move list panels): in the space at the sides of the game the
 * character of the chosen player gets its Super Combo and special moves (right) and tips (left). The panels
 * follow the character: they change with the cursor on the player select screen and stay during the fight.
 * Drawn with GDI into a texture as large as the window, only when something changes, and composited by the
 * shader over the sides (artwork included). Only with Direct3D. Included by loader.c after video_d3d.h.
 */
#include "moves.h"

static int g_panels = 1;            /* 0 = off, 1 = player 1, 2 = player 2 */
static ID3D11Texture2D *g_t_side;
static int g_side_w, g_side_h;
static uint32_t g_side_key = 0xffffffffu;

/* the character to show, -1 = none. The cursor word is valid from the player select screen on; before the
   first selection screen of the session (title, attract mode) nothing is shown. */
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

typedef struct { HDC dc; uint32_t *px; int w, h; int x0, x1, y; struct { int y0, y1; COLORREF c; } span[64]; int ns; } PCANVAS;

static void pc_text(PCANVAS *pc, HFONT f, const char *utf8, COLORREF c, int indent, int gap)
{
    WCHAR w[512]; int n = MultiByteToWideChar(CP_UTF8, 0, utf8, -1, w, 512) - 1;
    if (n <= 0) return;
    SelectObject(pc->dc, f);
    RECT r = { pc->x0 + indent, pc->y, pc->x1, pc->y + 4000 };
    DrawTextW(pc->dc, w, n, &r, DT_WORDBREAK | DT_NOPREFIX | DT_CALCRECT);
    r.right = pc->x1;
    DrawTextW(pc->dc, w, n, &r, DT_WORDBREAK | DT_NOPREFIX);
    if (pc->ns < 64) { pc->span[pc->ns].y0 = pc->y; pc->span[pc->ns].y1 = r.bottom; pc->span[pc->ns].c = c; pc->ns++; }
    pc->y = r.bottom + gap;
}

/* converts the white-on-black GDI text of a column into colour + alpha over a dark box (the panel zone) */
static void pc_finish(PCANVAS *pc, uint32_t *out, int bx0, int by0, int bx1, int by1)
{
    if (bx0 < 0) bx0 = 0;
    if (bx1 > pc->w) bx1 = pc->w;
    if (by0 < 0) by0 = 0;
    if (by1 > pc->h) by1 = pc->h;
    const double abg = 0.72;
    for (int y = by0; y < by1; y++) {
        COLORREF c = RGB(255, 255, 255);
        for (int i = 0; i < pc->ns; i++) if (y >= pc->span[i].y0 && y < pc->span[i].y1) c = pc->span[i].c;
        int cr = GetRValue(c), cg = GetGValue(c), cb = GetBValue(c);
        for (int x = bx0; x < bx1; x++) {
            uint32_t s = pc->px[y * pc->w + x];
            int g = (int)((s >> 16) & 255); if ((int)((s >> 8) & 255) > g) g = (s >> 8) & 255; if ((int)(s & 255) > g) g = s & 255;
            double cov = g / 255.0, a = 1.0 - (1.0 - abg) * (1.0 - cov);
            int r = (int)(cr * cov / a + 0.5), gg = (int)(cg * cov / a + 0.5), bb = (int)(cb * cov / a + 0.5);
            out[y * pc->w + x] = (uint32_t)r | ((uint32_t)gg << 8) | ((uint32_t)bb << 16) | ((uint32_t)(a * 255 + 0.5) << 24);
        }
    }
}

static int CALLBACK pc_font_found(const LOGFONTA *lf, const TEXTMETRICA *tm, DWORD type, LPARAM l)
{
    (void)lf; (void)tm; (void)type; *(int *)l = 1; return 0;
}
/* first installed face of the list (the arrows need a font that has them: Segoe UI Symbol on Windows,
   DejaVu Sans under Wine / Proton) */
static const char *pc_face(HDC dc, const char *const *names)
{
    for (int i = 0; names[i]; i++) {
        LOGFONTA lf = {0}; lf.lfCharSet = DEFAULT_CHARSET; lstrcpynA(lf.lfFaceName, names[i], LF_FACESIZE);
        int found = 0; EnumFontFamiliesExA(dc, &lf, pc_font_found, (LPARAM)&found, 0);
        if (found) return names[i];
    }
    return names[0];
}
static HFONT pc_font(int px, int bold, const char *face)
{
    return CreateFontA(-px, 0, 0, 0, bold ? FW_BOLD : FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS,
                       ANTIALIASED_QUALITY, DEFAULT_PITCH, face);
}

/* Panel zones: one column on each side of the game, from 6% to 94% of the height, with a margin from the
   screen edge and from the game (the example bezel example_panels.png has its frames in the same place).
   The text always stays inside: if it does not fit, the font gets smaller. */
static void panel_zone(int w, int h, int vx, int vw, int side, int *x0, int *y0, int *x1, int *y1)
{
    int m = w / 96;
    if (side == 0) { *x0 = m; *x1 = vx - m; } else { *x0 = vx + vw + m; *x1 = w - m; }
    *y0 = h * 6 / 100; *y1 = h * 94 / 100;
}

static int panels_draw(PCANVAS *L, PCANVAS *R, int fs, int ch, int sup, int ybot)
{
    static const char *const txt_faces[] = { "Segoe UI", "DejaVu Sans", "Arial", NULL };
    static const char *const sym_faces[] = { "Segoe UI Symbol", "DejaVu Sans", "Arial Unicode MS", "Lucida Sans Unicode", NULL };
    const char *ft = pc_face(L->dc, txt_faces), *fy = pc_face(L->dc, sym_faces);
    HFONT fName = pc_font(fs * 2, 1, ft), fHdr = pc_font(fs * 5 / 4, 1, ft), fTxt = pc_font(fs, 0, ft),
          fMove = pc_font(fs, 1, ft), fIn = pc_font(fs, 0, fy), fSmall = pc_font(fs * 4 / 5, 0, ft);
    const COLORREF cName = RGB(255, 204, 64), cHdr = RGB(255, 110, 90), cMove = RGB(255, 255, 255), cIn = RGB(150, 215, 255),
                   cTxt = RGB(230, 225, 235), cNote = RGB(175, 170, 185);
    const MOVESET *m = &g_moves[ch];
    int gap = fs / 2;
    char name[64]; snprintf(name, sizeof name, "%s%s", sup ? "Super " : "", m->name);
    memset(L->px, 0, (size_t)L->w * L->h * 4);
    L->ns = R->ns = 0;
    int ly = L->y, ry = R->y;

    pc_text(L, fName, name, cName, 0, gap);
    pc_text(L, fHdr, T(S_PAN_TIPS), cHdr, 0, gap);
    for (int i = 0; i < 3; i++) {
        char t[400]; snprintf(t, sizeof t, "\xe2\x80\xa2 %s", m->tips[i][g_lang]);
        pc_text(L, fTxt, t, cTxt, 0, gap);
    }
    if (sup) { L->y += gap; pc_text(L, fSmall, T(S_PAN_SUPERVER), cNote, 0, gap); }
    L->y += gap; pc_text(L, fSmall, T(S_PAN_LEGEND), cNote, 0, 0);

    pc_text(R, fName, name, cName, 0, gap);
    if (m->super.name && !sup) {
        pc_text(R, fHdr, "SUPER COMBO", cHdr, 0, gap / 2);
        pc_text(R, fMove, m->super.name, cMove, 0, 0);
        pc_text(R, fIn, m->super.input, cIn, fs, gap * 2);
    }
    pc_text(R, fHdr, T(S_PAN_SPECIALS), cHdr, 0, gap / 2);
    for (int i = 0; i < 6 && m->sp[i].name; i++) {
        pc_text(R, fMove, m->sp[i].name, cMove, 0, 0);
        pc_text(R, fIn, m->sp[i].input, cIn, fs, gap);
    }
    GdiFlush();
    DeleteObject(fName); DeleteObject(fHdr); DeleteObject(fTxt); DeleteObject(fMove); DeleteObject(fIn); DeleteObject(fSmall);
    int fits = L->y <= ybot && R->y <= ybot;
    if (!fits) { L->y = ly; R->y = ry; }
    return fits;
}

static int panels_build(uint32_t *out, int w, int h, int vx, int vw, int ch, int sup)
{
    memset(out, 0, (size_t)w * h * 4);
    int lx0, ly0, lx1, ly1, rx0, ry0, rx1, ry1;
    panel_zone(w, h, vx, vw, 0, &lx0, &ly0, &lx1, &ly1);
    panel_zone(w, h, vx, vw, 1, &rx0, &ry0, &rx1, &ry1);
    int zw = lx1 - lx0;
    if (zw < w / 14) return 0;            /* no room at the sides */
    BITMAPINFO bi = {{ sizeof(BITMAPINFOHEADER), w, -h, 1, 32, BI_RGB, 0, 0, 0, 0, 0 }};
    void *bits = NULL;
    HDC dc = CreateCompatibleDC(NULL);
    HBITMAP bm = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, NULL, 0);
    if (!bm || !bits) { DeleteDC(dc); return 0; }
    HGDIOBJ oldbm = SelectObject(dc, bm);
    SetBkMode(dc, TRANSPARENT); SetTextColor(dc, RGB(255, 255, 255));
    int pad = zw / 12; if (pad < 6) pad = 6;
    PCANVAS L = { dc, bits, w, h, lx0 + pad, lx1 - pad, ly0 + pad };
    PCANVAS R = { dc, bits, w, h, rx0 + pad, rx1 - pad, ry0 + pad };
    int fs = (zw - 2 * pad) / 9; if (fs > h / 30) fs = h / 30;
    while (fs > 8 && !panels_draw(&L, &R, fs, ch, sup, ly1 - pad)) fs--;
    if (fs <= 8) panels_draw(&L, &R, 8, ch, sup, 1 << 30);
    pc_finish(&L, out, lx0, ly0, lx1, ly1);
    pc_finish(&R, out, rx0, ry0, rx1, ry1);
    SelectObject(dc, oldbm);
    DeleteObject(bm); DeleteDC(dc);
    return 1;
}

/* called by d3d_present with the game rectangle: rebuilds the panels texture when needed */
static void panels_update(int vx, int vy, int vw, int vh)
{
    (void)vy; (void)vh;
    int sup = 0, ch = g_panels ? panel_char(g_panels - 1, &sup) : -1;
    if (ch < 0) { g_side_on = 0; g_side_key = 0xffffffffu; return; }
    uint32_t key = (uint32_t)ch | (uint32_t)sup << 5 | (uint32_t)g_lang << 6 | (uint32_t)(vx & 0xfff) << 8 | (uint32_t)(g_bb_w + g_bb_h * 7) << 20;
    if (key == g_side_key) return;
    g_side_key = key;
    if (g_side_w != g_bb_w || g_side_h != g_bb_h || !g_t_side) {
        if (g_s_side) { ID3D11ShaderResourceView_Release(g_s_side); g_s_side = NULL; }
        if (g_t_side) { ID3D11Texture2D_Release(g_t_side); g_t_side = NULL; }
        g_t_side = d3d_tex(g_bb_w, g_bb_h, DXGI_FORMAT_R8G8B8A8_UNORM, &g_s_side);
        g_side_w = g_bb_w; g_side_h = g_bb_h;
    }
    g_side_on = 0;
    if (!g_t_side) return;
    uint32_t *buf = malloc((size_t)g_bb_w * g_bb_h * 4);
    if (!buf) return;
    if (panels_build(buf, g_bb_w, g_bb_h, vx, vw, ch, sup)) { d3d_upload(g_t_side, buf, g_bb_w * 4, g_bb_h); g_side_on = 1; }
    free(buf);
    lg("move panels: %s%s (%dx%d)%s", sup ? "Super " : "", g_moves[ch].name, g_bb_w, g_bb_h, g_side_on ? "" : ", no room at the sides");
}
