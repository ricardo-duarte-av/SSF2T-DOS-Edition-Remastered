/*
 * Menu impostazioni sovrapposto al gioco (F1, oppure Back+Start sul pad) e file ssf2t.ini.
 * Mentre il menu e' aperto il gioco e' in pausa (timer, retrace, musica ed effetti fermi).
 * Disegna in g_ovl (640x400 RGBA) che il renderer compone sopra l'immagine. Incluso da loader.c
 * dopo video_d3d.h e gamepad.h.
 */
#include "font.h"

static int g_menu_sel = 1, g_menu_top;
static int g_fullscreen;
static int g_sfx_vol = 78;
static char g_ini_path[MAX_PATH];
static char g_menu_msg[160];


static const char *btn_name(uint32_t m)
{
    switch (m) {
    case XB_A: return "A"; case XB_B: return "B"; case XB_X: return "X"; case XB_Y: return "Y";
    case XB_LB: return "LB"; case XB_RB: return "RB"; case XB_LT: return "LT"; case XB_RT: return "RT";
    case 0x0040: return "L3"; case 0x0080: return "R3"; case 0: return "-";
    }
    return "?";
}

/* ------------------------------------------------------------------ ini */
static void ini_path_init(void)
{
    GetModuleFileNameA(NULL, g_ini_path, MAX_PATH);
    char *sl = strrchr(g_ini_path, '\\'); if (sl) strcpy(sl + 1, "ssf2t.ini"); else strcpy(g_ini_path, "ssf2t.ini");
}
static int ini_get(const char *k, int def) { return GetPrivateProfileIntA("ssf2t", k, def, g_ini_path); }
static void ini_set(const char *k, int v) { char b[32]; sprintf(b, "%d", v); WritePrivateProfileStringA("ssf2t", k, b, g_ini_path); }

static void cfg_apply_audio(void);
static void cfg_load(void)
{
    ini_path_init();
    g_fullscreen = ini_get("schermo_intero", 0);
    g_vid.scale = ini_get("proporzioni", 0);
    g_vid.filter = ini_get("filtro", 0);
    g_vid.scan = ini_get("scanline", 60);
    g_vid.curve = ini_get("curvatura", 30);
    g_vid.mask = ini_get("maschera", 1);
    g_vid.bloom = ini_get("bagliore", 1);
    g_vid.vignette = ini_get("vignettatura", 1);
    g_game_size = ini_get("dimensione_gioco", 100);
    g_art_fit = ini_get("artwork_adatta", 0);
    { char a[MAX_PATH]; GetPrivateProfileStringA("ssf2t", "artwork", "", a, MAX_PATH, g_ini_path); art_scan(); art_select_by_name(a); }
    g_music_vol = ini_get("volume_musica", 100);
    g_sfx_vol = ini_get("volume_effetti", 78);
    g_framelimit = ini_get("limitatore_frame", 1);
    g_akuma_easy = ini_get("akuma", 0);
    g_super_easy = ini_get("super", 0);
    g_panels = ini_get("pannelli_mosse", 1);
    if (getenv("SF2T_FRAMELIMIT")) g_framelimit = atoi(getenv("SF2T_FRAMELIMIT"));
    if (getenv("SF2T_SFXVOL")) g_sfx_vol = atoi(getenv("SF2T_SFXVOL"));
    for (int p = 0; p < 2; p++) for (int i = 0; i < 6; i++) {
        char k[32]; sprintf(k, "pad%d_colpo%d", p + 1, i + 1);
        g_padbtn[p][i] = (uint32_t)ini_get(k, (int)g_padbtn_def[i]);
    }
    cfg_apply_audio();
    lg("impostazioni: %s (filtro %d, proporzioni %d, schermo intero %d)", g_ini_path, g_vid.filter, g_vid.scale, g_fullscreen);
}
static void cfg_save(void)
{
    ini_set("schermo_intero", g_fullscreen); ini_set("proporzioni", g_vid.scale); ini_set("filtro", g_vid.filter);
    ini_set("scanline", g_vid.scan); ini_set("curvatura", g_vid.curve); ini_set("maschera", g_vid.mask);
    ini_set("bagliore", g_vid.bloom); ini_set("vignettatura", g_vid.vignette);
    ini_set("dimensione_gioco", g_game_size); ini_set("artwork_adatta", g_art_fit);
    WritePrivateProfileStringA("ssf2t", "artwork", g_art_sel > 0 ? g_art_files[g_art_sel - 1] : "", g_ini_path);
    WritePrivateProfileStringA("ssf2t", "language", g_lang_codes[g_lang], g_ini_path);
    ini_set("volume_musica", g_music_vol); ini_set("volume_effetti", g_sfx_vol); ini_set("limitatore_frame", g_framelimit); ini_set("akuma", g_akuma_easy);
    ini_set("super", g_super_easy); ini_set("pannelli_mosse", g_panels);
    for (int p = 0; p < 2; p++) for (int i = 0; i < 6; i++) { char k[32]; sprintf(k, "pad%d_colpo%d", p + 1, i + 1); ini_set(k, (int)g_padbtn[p][i]); }
}

#ifdef _WIN32   /* Linux: the window program provides set_fullscreen() and open_folder() */
/* ------------------------------------------------------------------ schermo intero senza bordi */
static RECT g_win_rect;
static void set_fullscreen(int on)
{
    g_fullscreen = on;
    if (on) {
        GetWindowRect(g_hwnd, &g_win_rect);
        MONITORINFO mi = { sizeof mi };
        GetMonitorInfoA(MonitorFromWindow(g_hwnd, MONITOR_DEFAULTTONEAREST), &mi);
        SetWindowLongA(g_hwnd, GWL_STYLE, WS_POPUP | WS_VISIBLE);
        SetWindowPos(g_hwnd, HWND_TOP, mi.rcMonitor.left, mi.rcMonitor.top, mi.rcMonitor.right - mi.rcMonitor.left,
                     mi.rcMonitor.bottom - mi.rcMonitor.top, SWP_FRAMECHANGED | SWP_SHOWWINDOW);
    } else {
        SetWindowLongA(g_hwnd, GWL_STYLE, WS_OVERLAPPEDWINDOW | WS_VISIBLE);
        if (g_win_rect.right > g_win_rect.left)
            SetWindowPos(g_hwnd, HWND_NOTOPMOST, g_win_rect.left, g_win_rect.top, g_win_rect.right - g_win_rect.left,
                         g_win_rect.bottom - g_win_rect.top, SWP_FRAMECHANGED | SWP_SHOWWINDOW);
        else SetWindowPos(g_hwnd, NULL, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_FRAMECHANGED);
    }
}
static void open_folder(const char *dir) { ShellExecuteA(NULL, "open", dir, NULL, NULL, SW_SHOWNORMAL); }
#else
static void platform_fullscreen(int on);   /* frontend_sdl.c */
static void open_folder(const char *dir);
static void set_fullscreen(int on) { g_fullscreen = on; platform_fullscreen(on); }
#endif

/* ------------------------------------------------------------------ voci del menu */
enum { IT_HDR, IT_CHOICE, IT_PERC, IT_BTN, IT_ACT };
typedef struct { int type; const char *label; int *val; const char **opts; int nopts; int arg; } ITEM;
static const char *o_screen[2], *o_scale[3], *o_filter[4], *o_onoff[2], *o_artfit[2], *o_hits[6], *o_akuma[2], *o_super[2], *o_panels[3];
static int g_dummy;
static void menu_strings(void)
{
    o_screen[0] = T(S_O_WINDOW); o_screen[1] = T(S_O_FULLSCREEN);
    o_scale[0] = T(S_O_43); o_scale[1] = T(S_O_43INT); o_scale[2] = T(S_O_STRETCH);
    o_filter[0] = T(S_O_SHARP); o_filter[1] = T(S_O_SOFT); o_filter[2] = T(S_O_SCANLINES); o_filter[3] = T(S_O_CRT);
    o_onoff[0] = T(S_O_NO); o_onoff[1] = T(S_O_YES);
    o_akuma[0] = T(S_O_AKUMA_CODE); o_akuma[1] = T(S_O_AKUMA_EASY);
    o_super[0] = T(S_O_AKUMA_CODE); o_super[1] = T(S_O_SUPER_EASY);
    o_panels[0] = T(S_O_NO); o_panels[1] = T(S_O_PLAYER1); o_panels[2] = T(S_O_PLAYER2);
    o_artfit[0] = T(S_O_ART_FILL); o_artfit[1] = T(S_O_ART_FIT);
    for (int i = 0; i < 6; i++) o_hits[i] = T(S_HIT_LP + i);
    g_art_opts[0] = T(S_O_NONE);
}

static ITEM g_items[64];
static int g_nitems;
static void menu_build(void)
{
    int n = 0;
    menu_strings();
#define ADD(t, l, v, o, no, a) g_items[n++] = (ITEM){ t, l, v, o, no, a }
    ADD(IT_HDR, T(S_HDR_VIDEO), NULL, NULL, 0, 0);
    ADD(IT_CHOICE, T(S_SCREEN), &g_fullscreen, o_screen, 2, 1);
    ADD(IT_CHOICE, T(S_ASPECT), &g_vid.scale, o_scale, 3, 0);
    ADD(IT_CHOICE, T(S_FILTER), &g_vid.filter, o_filter, 4, 0);
    ADD(IT_PERC, T(S_SCAN), &g_vid.scan, NULL, 0, 0);
    ADD(IT_PERC, T(S_CURVE), &g_vid.curve, NULL, 0, 0);
    ADD(IT_CHOICE, T(S_MASK), &g_vid.mask, o_onoff, 2, 0);
    ADD(IT_CHOICE, T(S_BLOOM), &g_vid.bloom, o_onoff, 2, 0);
    ADD(IT_CHOICE, T(S_VIGNETTE), &g_vid.vignette, o_onoff, 2, 0);
    ADD(IT_HDR, T(S_HDR_ARTWORK), NULL, NULL, 0, 0);
    ADD(IT_CHOICE, T(S_ART_IMAGE), &g_art_sel, g_art_opts, g_art_n, 2);
    ADD(IT_CHOICE, T(S_ART_FIT), &g_art_fit, o_artfit, 2, 0);
    ADD(IT_PERC, T(S_GAME_SIZE), &g_game_size, NULL, 0, 5);
#ifdef _WIN32   /* move list panels: drawn with GDI, not on Linux yet */
    ADD(IT_CHOICE, T(S_PANELS), &g_panels, o_panels, 3, 0);
#endif
    ADD(IT_ACT, T(S_ART_OPEN), NULL, NULL, 0, 4);
    ADD(IT_HDR, T(S_HDR_AUDIO), NULL, NULL, 0, 0);
    ADD(IT_PERC, T(S_MUSIC_VOL), &g_music_vol, NULL, 0, 0);
    ADD(IT_PERC, T(S_SFX_VOL), &g_sfx_vol, NULL, 0, 0);
    ADD(IT_HDR, T(S_HDR_GAME), NULL, NULL, 0, 0);
    ADD(IT_CHOICE, T(S_LANGUAGE), &g_lang, g_lang_names, L_COUNT, 5);
    ADD(IT_CHOICE, T(S_FRAMELIMIT), &g_framelimit, o_onoff, 2, 0);
    ADD(IT_CHOICE, T(S_AKUMA), &g_akuma_easy, o_akuma, 2, 0);
    ADD(IT_CHOICE, T(S_SUPER), &g_super_easy, o_super, 2, 0);
    for (int p = 0; p < 2; p++) {
        ADD(IT_HDR, T(p ? S_HDR_PAD2 : S_HDR_PAD1), NULL, NULL, 0, 0);
        for (int i = 0; i < 6; i++) ADD(IT_BTN, o_hits[i], &g_dummy, NULL, 0, p * 6 + i);
    }
    ADD(IT_HDR, "", NULL, NULL, 0, 0);
    ADD(IT_ACT, T(S_PAD_RESET), NULL, NULL, 0, 1);
    ADD(IT_ACT, T(S_CLOSE), NULL, NULL, 0, 2);
    ADD(IT_ACT, T(S_QUIT), NULL, NULL, 0, 3);
#undef ADD
    g_nitems = n;
}

/* ------------------------------------------------------------------ disegno */
static void ovl_rect(int x, int y, int w, int h, uint32_t rgba)
{
    for (int j = y; j < y + h; j++) if (j >= 0 && j < OVL_H)
        for (int i = x; i < x + w; i++) if (i >= 0 && i < OVL_W) g_ovl[j * OVL_W + i] = rgba;
}
static int glyph_index(const unsigned char **s)
{
    unsigned c = **s; (*s)++;
    if (c < 0x80) return (c >= 32 && c < 127) ? (int)c - 32 : 0;
    if ((c & 0xe0) == 0xc0 && **s) { unsigned u = ((c & 0x1f) << 6) | (**s & 0x3f); (*s)++;
        for (int i = 0; g_font_extra[i]; i++) if ((unsigned char)g_font_extra[i] == u) return 95 + i; }
    return 0;
}
static int text_w(const char *t) { int n = 0; const unsigned char *s = (const unsigned char *)t; while (*s) { glyph_index(&s); n++; } return n * FONT_W; }
static void ovl_text(int x, int y, const char *t, uint32_t rgb)
{
    const unsigned char *s = (const unsigned char *)t;
    while (*s) {
        const unsigned char *g = g_font[glyph_index(&s)];
        for (int j = 0; j < FONT_H; j++) for (int i = 0; i < FONT_W; i++) {
            int a = g[j * FONT_W + i]; if (!a) continue;
            int X = x + i, Y = y + j; if (X < 0 || X >= OVL_W || Y < 0 || Y >= OVL_H) continue;
            uint32_t *d = &g_ovl[Y * OVL_W + X];
            uint32_t dr = *d & 255, dg = (*d >> 8) & 255, db = (*d >> 16) & 255, da = *d >> 24;
            uint32_t sr = rgb & 255, sg = (rgb >> 8) & 255, sb = (rgb >> 16) & 255;
            dr = (sr * a + dr * (255 - a)) / 255; dg = (sg * a + dg * (255 - a)) / 255; db = (sb * a + db * (255 - a)) / 255;
            da = da > (uint32_t)a ? da : (uint32_t)a;
            *d = dr | (dg << 8) | (db << 16) | (da << 24);
        }
        x += FONT_W;
    }
}
#define RGBA(r, g, b, a) ((uint32_t)(r) | ((uint32_t)(g) << 8) | ((uint32_t)(b) << 16) | ((uint32_t)(a) << 24))

static void menu_value(ITEM *it, char *buf)
{
    switch (it->type) {
    case IT_CHOICE: strcpy(buf, it->opts[*it->val < it->nopts && *it->val >= 0 ? *it->val : 0]); break;
    case IT_PERC: sprintf(buf, "%d%%", *it->val); break;
    case IT_BTN:
        if (g_menu_capture == g_menu_sel && &g_items[g_menu_sel] == it) strcpy(buf, T(S_PRESS_BUTTON));
        else strcpy(buf, btn_name(g_padbtn[it->arg / 6][it->arg % 6]));
        break;
    default: buf[0] = 0;
    }
}

static void menu_draw(void)
{
    memset(g_ovl, 0, sizeof g_ovl);
    if (!g_menu_open) { g_ovl_dirty = 1; return; }
    int px = 60, py = 16, pw = 520, ph = 368;
    ovl_rect(0, 0, OVL_W, OVL_H, RGBA(0, 0, 0, 110));
    ovl_rect(px, py, pw, ph, RGBA(12, 14, 34, 235));
    ovl_rect(px, py, pw, 2, RGBA(240, 180, 40, 255)); ovl_rect(px, py + ph - 2, pw, 2, RGBA(240, 180, 40, 255));
    const char *title = T(S_MENU_TITLE);
    ovl_text(px + (pw - text_w(title)) / 2, py + 8, title, RGBA(255, 210, 60, 0));
    int lines = 18, y0 = py + 32;
    if (g_menu_sel < g_menu_top + 1) g_menu_top = g_menu_sel - 1;
    if (g_menu_sel >= g_menu_top + lines) g_menu_top = g_menu_sel - lines + 1;
    if (g_menu_top < 0) g_menu_top = 0;
    for (int k = 0; k < lines && g_menu_top + k < g_nitems; k++) {
        int i = g_menu_top + k; ITEM *it = &g_items[i]; int y = y0 + k * 17;
        if (it->type == IT_HDR) { ovl_text(px + 16, y, it->label, RGBA(110, 170, 255, 0)); continue; }
        if (i == g_menu_sel) ovl_rect(px + 8, y - 1, pw - 16, 17, RGBA(60, 70, 140, 255));
        ovl_text(px + 32, y, it->label, i == g_menu_sel ? RGBA(255, 255, 255, 0) : RGBA(200, 200, 210, 0));
        char v[64]; menu_value(it, v);
        if (v[0]) {
            char s[80]; if (it->type == IT_CHOICE || it->type == IT_PERC) sprintf(s, "< %s >", v); else strcpy(s, v);
            ovl_text(px + pw - 24 - text_w(s), y, s, i == g_menu_sel ? RGBA(255, 220, 90, 0) : RGBA(230, 190, 80, 0));
        }
    }
    const char *help = g_menu_msg[0] ? g_menu_msg : T(S_MENU_HELP);
    ovl_text(px + (pw - text_w(help)) / 2, py + ph - 22, help, RGBA(170, 170, 190, 0));
    g_ovl_dirty = 1;
}

/* ------------------------------------------------------------------ apertura / azioni */
static void keys_release_all(void)
{
    memset((void *)G(V->key_state), 0, 0x80);
    memset((void *)g_pad_shadow, 0, sizeof g_pad_shadow);
}
static void menu_set_open(int on)
{
    if (on == (int)g_menu_open) return;
    keys_release_all();
    g_menu_capture = -1; g_menu_msg[0] = 0;
    if (on) {
        char cur[MAX_PATH] = ""; if (g_art_sel > 0) strcpy(cur, g_art_files[g_art_sel - 1]);
        art_scan(); art_select_by_name(cur);
        menu_build(); if (g_menu_sel <= 0 || g_menu_sel >= g_nitems || g_items[g_menu_sel].type == IT_HDR) g_menu_sel = 1;
    }
    else cfg_save();
    g_menu_open = on;
    lg("menu %s", on ? "aperto" : "chiuso");
    menu_draw();
}
static void cfg_apply_audio(void)
{
    g_sfx_gain = g_sfx_vol * 256 / 100;
}
static void menu_change(int dir)
{
    ITEM *it = &g_items[g_menu_sel];
    if (it->type == IT_CHOICE) {
        int v = (*it->val + dir + it->nopts) % it->nopts;
        if (it->arg == 1) set_fullscreen(v);
        else if (it->arg == 2) { *it->val = v; art_load(); }
        else if (it->arg == 5) { *it->val = v; menu_build(); }   /* language: rebuild the labels */
        else *it->val = v;
    } else if (it->type == IT_PERC) {
        int step = it->arg ? it->arg : 10, lo = it->arg ? 40 : 0;
        int v = *it->val + dir * step; if (v < lo) v = lo; if (v > 100) v = 100; *it->val = v;
        cfg_apply_audio();
    }
    menu_draw();
}
static void menu_activate(void)
{
    ITEM *it = &g_items[g_menu_sel];
    if (it->type == IT_CHOICE) { menu_change(+1); return; }
    if (it->type == IT_BTN) { g_menu_capture = g_menu_sel; snprintf(g_menu_msg, sizeof g_menu_msg, T(S_PRESS_BUTTON_MSG), it->arg / 6 + 1); menu_draw(); return; }
    if (it->type == IT_ACT) {
        if (it->arg == 1) { for (int p = 0; p < 2; p++) memcpy(g_padbtn[p], g_padbtn_def, sizeof g_padbtn_def); menu_draw(); }
        if (it->arg == 2) menu_set_open(0);
        if (it->arg == 3) { cfg_save(); lg("uscita dal menu"); ExitProcess(0); }
        if (it->arg == 4) {   /* apre Esplora risorse; per vedere i file nuovi basta richiudere e riaprire il menu */
            if (g_fullscreen) set_fullscreen(0);
            open_folder(g_art_dir);
            menu_set_open(0);
        }
    }
}
static void menu_move(int dir)
{
    for (int k = 0; k < g_nitems; k++) {
        g_menu_sel = (g_menu_sel + dir + g_nitems) % g_nitems;
        if (g_items[g_menu_sel].type != IT_HDR) break;
    }
    menu_draw();
}
/* pulsante del pad catturato per la rimappatura */
static void menu_capture_button(int player, uint32_t mask)
{
    if (g_menu_capture < 0) return;
    ITEM *it = &g_items[g_menu_capture];
    if (it->arg / 6 != player) return;
    static const uint32_t ok[] = { XB_A, XB_B, XB_X, XB_Y, XB_LB, XB_RB, XB_LT, XB_RT, 0x0040, 0x0080 };
    for (int i = 0; i < 10; i++) if (mask & ok[i]) {
        uint32_t *slot = &g_padbtn[player][it->arg % 6];
        for (int j = 0; j < 6; j++) if (g_padbtn[player][j] == ok[i]) g_padbtn[player][j] = *slot;   /* scambio se gia' usato */
        *slot = ok[i];
        g_menu_capture = -1; g_menu_msg[0] = 0; menu_draw();
        return;
    }
}
/* tasti della tastiera quando il menu e' aperto */
static void menu_vk(int vk)
{
    if (g_menu_capture >= 0) { if (vk == VK_ESCAPE) { g_menu_capture = -1; g_menu_msg[0] = 0; menu_draw(); } return; }
    switch (vk) {
    case VK_UP: menu_move(-1); break;
    case VK_DOWN: menu_move(+1); break;
    case VK_LEFT: menu_change(-1); break;
    case VK_RIGHT: menu_change(+1); break;
    case VK_RETURN: case VK_SPACE: menu_activate(); break;
    case VK_ESCAPE: case VK_F1: menu_set_open(0); break;
    }
}
