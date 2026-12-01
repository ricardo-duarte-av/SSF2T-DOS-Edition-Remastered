/*
 * Gamepad XInput -> tastiera del gioco.
 * Il gioco legge i tasti dei giocatori da due tabelle di codici interni (configurabili nelle opzioni del gioco):
 *   P1: 0x22cfe4..0x22cfed   P2: 0x22cfee..0x22cff7
 *   [0] su  [1] giu'  [2] sinistra  [3] destra  [4..6] pugni (LP MP HP)  [7..9] calci (LK MK HK)
 * Il codice interno viene riconvertito nello scancode con le tabelle dell'handler tastiera
 * (0x21fab1 normali, 0x21fb31 estesi con prefisso E0) e iniettato come un tasto vero:
 * funziona quindi anche nei menu e rispetta la configurazione dei tasti del gioco.
 * Controller 1 -> giocatore 1, controller 2 -> giocatore 2. Incluso da loader.c.
 */
typedef struct { WORD wButtons; BYTE bLeftTrigger, bRightTrigger; SHORT sThumbLX, sThumbLY, sThumbRX, sThumbRY; } XPAD;
typedef struct { DWORD dwPacketNumber; XPAD Gamepad; } XSTATE;
typedef DWORD (WINAPI *XInputGetState_t)(DWORD, XSTATE *);
static XInputGetState_t pXInputGetState;

#define XB_UP 0x0001
#define XB_DOWN 0x0002
#define XB_LEFT 0x0004
#define XB_RIGHT 0x0008
#define XB_START 0x0010
#define XB_BACK 0x0020
#define XB_LB 0x0100
#define XB_RB 0x0200
#define XB_A 0x1000
#define XB_B 0x2000
#define XB_X 0x4000
#define XB_Y 0x8000
/* pseudo-pulsanti per i grilletti */
#define XB_LT 0x10000
#define XB_RT 0x20000

/* direzioni fisse (croce + stick) sugli slot 0..3; i 6 colpi (slot 4..9) sono assegnabili dal menu F1.
 * Predefinito stile "Street Fighter su pad moderno": X Y RB = pugni, A B RT = calci. */
static uint32_t g_padbtn[2][6] = {
    { XB_X, XB_Y, XB_RB, XB_A, XB_B, XB_RT },
    { XB_X, XB_Y, XB_RB, XB_A, XB_B, XB_RT },
};
static const uint32_t g_padbtn_def[6] = { XB_X, XB_Y, XB_RB, XB_A, XB_B, XB_RT };
static const uint32_t g_dirmask[4] = { XB_UP, XB_DOWN, XB_LEFT, XB_RIGHT };
static uint32_t slot_mask(int player, int slot) { return slot < 4 ? g_dirmask[slot] : g_padbtn[player][slot - 4]; }

static int g_akuma_easy;          /* F1 > Game > Akuma: 1 = holding Back (pad) or Tab completes the secret code */
static int g_akuma_hold[2];       /* set by the pad code each frame: player n holds Back */
static int g_super_easy;          /* F1 > Game > Super characters: 1 = holding Start (pad) or Backspace while selecting */
static int g_super_hold[2];       /* player n holds Start */
static int g_menu_capture = -1;
static void menu_set_open(int on);
static void menu_move(int dir);
static void menu_change(int dir);
static void menu_activate(void);
static void menu_capture_button(int player, uint32_t mask);

static uint32_t g_pad_prev[2];
static int g_back_combo[2];
static DWORD g_esc_up_at;   /* rilascio ritardato di Esc: il gioco deve vederlo premuto almeno un frame */
static int g_pad_present[2];

/* codice interno -> scancode (bit 8 = esteso, serve il prefisso E0); 0 se non trovato */
static int code_to_scan(uint8_t code)
{
    if (!code) return 0;
    for (int sc = 1; sc < 0x80; sc++) if (G8(V->kbd_table + sc) == code) return sc;
    for (int sc = 1; sc < 0x80; sc++) if (G8(V->kbd_table_ext + sc) == code) return 0x100 | sc;
    return 0;
}

static void send_scan(int sc, int down)
{
    if (!sc) return;
    if (sc & 0x100) kq_push(0xe0);
    kq_push((sc & 0x7f) | (down ? 0 : 0x80));
}

static uint32_t pad_read(XSTATE *st)
{
    XPAD *g = &st->Gamepad;
    uint32_t b = g->wButtons & 0xffff;
    if (g->bLeftTrigger > 100) b |= XB_LT;
    if (g->bRightTrigger > 100) b |= XB_RT;
    /* stick sinistro come croce digitale (8 direzioni, zona morta ~40%) */
    if (g->sThumbLX < -13000) b |= XB_LEFT;
    if (g->sThumbLX >  13000) b |= XB_RIGHT;
    if (g->sThumbLY >  13000) b |= XB_UP;
    if (g->sThumbLY < -13000) b |= XB_DOWN;
    return b;
}

static void pad_apply(int player, uint32_t now)
{
    uint32_t prev = g_pad_prev[player], diff = now ^ prev;
    if (!diff) return;
    static int nlog;
    if (nlog++ < 60) lg("pad %d: pulsanti 0x%05x", player + 1, now);
    uint32_t tbl = player ? V->keys_p2 : V->keys_p1;
    for (int slot = 0; slot < 10; slot++) {
        uint32_t m = slot_mask(player, slot);
        if (!m || !(diff & m)) continue;
        int down = (now & m) != 0;
        uint8_t code = G8(tbl + slot);
        if (code < 128) g_pad_shadow[code] = (uint8_t)down;
        send_scan(code_to_scan(code), down);
    }
    /* I menu (titolo, opzioni) non leggono i tasti del giocatore ma le frecce/tastierino (0x142054):
     * le direzioni del pad inviano anche le frecce, se nessun giocatore le usa nella sua configurazione. */
    {
        static const struct { uint32_t m; int sc; } arrows[] = {
            { XB_UP, 0x148 }, { XB_DOWN, 0x150 }, { XB_LEFT, 0x14b }, { XB_RIGHT, 0x14d } };
        for (int i = 0; i < 4; i++) {
            if (!(diff & arrows[i].m)) continue;
            int used = 0;
            for (int k = 0; k < 20; k++) if (code_to_scan(G8((k < 10 ? V->keys_p1 + k : V->keys_p2 + k - 10))) == arrows[i].sc) used = 1;
            if (!used) send_scan(arrows[i].sc, (now & arrows[i].m) != 0);
        }
    }
    if ((diff & XB_START) && !(now & XB_BACK)) send_scan(0x1c, (now & XB_START) != 0);   /* Start = Enter */
    /* Back + another button (Akuma shortcut) is a combination too: no Esc on release */
    g_akuma_hold[player] = (now & XB_BACK) != 0;
    g_super_hold[player] = (now & XB_START) != 0;
    if ((now & XB_BACK) && (now & ~prev & ~XB_BACK)) g_back_combo[player] = 1;
    /* Back = Esc, inviato al rilascio: cosi' Back+Start (menu F1) non manda Esc al gioco */
    if ((diff & XB_BACK) && !(now & XB_BACK)) {
        if (!g_back_combo[player]) { send_scan(0x01, 1); g_esc_up_at = GetTickCount() + 120; }
        g_back_combo[player] = 0;
    }
    g_pad_prev[player] = now;
}

/* smista il pad tra gioco e menu F1. Back+Start insieme apre/chiude il menu. */
static uint32_t g_pad_menu_prev[2];
static void pad_route(int player, uint32_t now)
{
    uint32_t pm = g_pad_menu_prev[player], edge = now & ~pm;
    g_pad_menu_prev[player] = now;
    if ((now & (XB_BACK | XB_START)) == (XB_BACK | XB_START) && (edge & (XB_BACK | XB_START))) {
        menu_set_open(!g_menu_open);
        g_back_combo[player] = 1;
        g_pad_prev[player] = now;   /* nessun tasto al gioco per questa combinazione */
        return;
    }
    if (g_menu_open) {
        g_pad_prev[player] = now;
        if (g_menu_capture >= 0) { if (edge) menu_capture_button(player, edge); return; }
        if (edge & XB_UP) menu_move(-1);
        if (edge & XB_DOWN) menu_move(+1);
        if (edge & XB_LEFT) menu_change(-1);
        if (edge & XB_RIGHT) menu_change(+1);
        if (edge & XB_A) menu_activate();
        if (edge & (XB_B | XB_BACK)) menu_set_open(0);
        return;
    }
    pad_apply(player, now);
}

#ifdef _WIN32   /* Linux: the window program provides pad_init() and an XInput-style reader on SDL */
static void pad_init(void)
{
    const char *dlls[] = { "xinput1_4.dll", "xinput1_3.dll", "xinput9_1_0.dll" };
    for (int i = 0; i < 3 && !pXInputGetState; i++) {
        HMODULE m = LoadLibraryA(dlls[i]);
        if (m) { pXInputGetState = (XInputGetState_t)GetProcAddress(m, "XInputGetState"); if (pXInputGetState) lg("gamepad: %s", dlls[i]); }
    }
    if (!pXInputGetState) lg("gamepad: XInput non disponibile");
}
#endif

/* chiamata dal thread della finestra a ogni giro (~5 ms) */
static void pad_poll(void)
{
    if (g_esc_up_at && (LONG)(GetTickCount() - g_esc_up_at) >= 0) { send_scan(0x01, 0); g_esc_up_at = 0; }
    /* test: SF2T_FAKEPAD=frame:pulsantiHex,... simula il controller 1 */
    static long fk_f[64]; static uint32_t fk_b[64]; static int fk_n = -1, fk_i; static uint32_t fk_cur;
    if (fk_n < 0) {
        fk_n = 0;
        const char *e = getenv("SF2T_FAKEPAD");
        while (e && *e && fk_n < 64) {
            char *q; fk_f[fk_n] = strtol(e, &q, 10);
            if (*q != ':') break;
            fk_b[fk_n++] = (uint32_t)strtoul(q + 1, &q, 16);
            e = (*q == ',') ? q + 1 : q;
        }
    }
    if (fk_n > 0) {
        while (fk_i < fk_n && g_frames >= fk_f[fk_i]) { fk_cur = fk_b[fk_i++]; lg("FAKEPAD frame %ld: 0x%x", (long)g_frames, fk_cur); }
        pad_route(0, fk_cur);
        return;
    }
    if (!pXInputGetState) return;
    for (int p = 0; p < 2; p++) {
        XSTATE st; memset(&st, 0, sizeof st);
        int ok = pXInputGetState(p, &st) == 0;
        if (ok != g_pad_present[p]) {
            g_pad_present[p] = ok;
            lg("gamepad %d %s", p + 1, ok ? "collegato -> giocatore" : "scollegato");
            if (!ok) pad_apply(p, 0);   /* rilascia tutto */
        }
        if (ok) pad_route(p, pad_read(&st));
    }
}

/* Akuma shortcut: while the player holds Back (or Tab on the keyboard) with the cursor on Ryu, the game's own
   code state is set to "complete" (step 9, timer inside the window the game checks), so Jab then selects Akuma
   exactly as if the code had been entered. Steps 0-9 only exist on the player select screen.
   tab: Tab is held in the game window (called by the window loop). */
static void akuma_shortcut(int tab)
{
    if (!g_akuma_easy || !V || !g_base) return;
    for (int p = 0; p < 2; p++) {
        if (!(g_akuma_hold[p] || tab)) continue;
        uint32_t step = V->akuma_step + 2 * p, timer = V->akuma_timer + 2 * p;
        if (G32(V->select_cursor + 4 * p) != 0 || G16(step) > 9) continue;
        G16(step) = 9; G16(timer) = 0x500;
    }
}
/* Super shortcut: right after a selection the game listens for the Super code (Jab, 4 directions, Jab, about
   one second). While the player holds Start (or Backspace), the code for the character under the cursor is put in
   the game's own buffer, read from the game's own table: the game then checks it and picks the Super version,
   with its voice sample, exactly as if the code had been typed.
   bs: Backspace is held in the game window (called by the window loop). */
static void super_shortcut(int bs)
{
    if (!g_super_easy || !V || !g_base) return;
    for (int p = 0; p < 2; p++) {
        if (!(g_super_hold[p] || bs)) continue;
        uint32_t cnt = V->super_count + 2 * p, buf = V->super_count + 0xc + 0xc * p;
        uint32_t ch = G32(V->select_cursor + 4 * p);
        uint16_t n = G16(cnt);
        if (ch > 15 || n == 0 || n == 7 || G16(V->colour + 2 * p) >= 8) continue;
        for (int i = 0; i < 5; i++) G16(buf + 2 + 2 * i) = G8(V->super_table + 5 * ch + i);
        G16(buf + 12) = 0x10;
        G16(cnt) = 7;
        static int nlog; if (nlog++ < 8) lg("Super shortcut: player %d, character %u", p + 1, ch);
    }
}
