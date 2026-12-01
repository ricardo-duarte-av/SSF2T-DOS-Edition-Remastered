/*
 * Game side of the loader: runs in the game's thread (Windows) or in the 32-bit game process (Linux).
 * Function hooks, video/IRQ/timer emulation, I/O ports, DPMI, the exception handler that emulates the
 * privileged instructions, the import wrappers and the PE loader. Platform calls go through the Win32 API
 * (on Linux: compat_posix.h). Included after shared.h.
 */
static uint32_t to_orig(uint32_t real) { return real - (uint32_t)g_base + ORIG_BASE; }
static int in_image(uint32_t real) { return real >= (uint32_t)g_base && real < (uint32_t)g_base + g_size; }

/* ------------------------------------------------------------------ stato VGA */
static uint8_t  g_dac_w, g_dac_r, g_dac_sub_w, g_dac_sub_r;
static int      g_mode = 3;

/* ------------------------------------------------------------------ stato PIT/PIC/IRQ */
static volatile uint32_t g_pit_div = 0;      /* 0 = 65536 */
static uint8_t  g_pit_latch_lo, g_pit_state;

static volatile uint32_t g_irq_vec[256];     /* handler PM installati via DPMI 0205h */
static volatile uint16_t g_irq_sel[256];
static volatile LONG g_pend_irq0;
static HANDLE g_game_thread;
static uint8_t  g_port60, g_pic_mask = 0;


/* ------------------------------------------------------------------ memoria "DOS" finta (1 MB) */
static uint8_t *g_dosmem;

/* ------------------------------------------------------------------ hook a livello di funzione */
typedef struct {
    uint32_t eflags, edi, esi, ebp, esp, ebx, edx, ecx, eax;
} REGS;
typedef void (__cdecl *hookfn)(REGS *);
static uint8_t *g_thunks; static int g_nthunks;

static void hook(uint32_t orig_va, hookfn fn, const char *name)
{
    {   /* test: SF2T_SKIPHOOK=name,name leaves those game functions unhooked */
        const char *sk = getenv("SF2T_SKIPHOOK"); size_t n = strlen(name);
        for (const char *q = sk; q && (q = strstr(q, name)); q += n)
            if ((q == sk || q[-1] == ',') && (q[n] == ',' || !q[n])) { lg("hook %s skipped", name); return; }
    }
    uint8_t *t = g_thunks + g_nthunks++ * 32, *p = t;
    *p++ = 0x60;                         /* pushad */
    *p++ = 0x9c;                         /* pushfd */
    *p++ = 0x54;                         /* push esp */
    *p++ = 0xe8; *(int32_t *)p = (int32_t)((uint8_t *)fn - (p + 4)); p += 4;
    *p++ = 0x83; *p++ = 0xc4; *p++ = 0x04;   /* add esp,4 */
    *p++ = 0x9d;                         /* popfd */
    *p++ = 0x61;                         /* popad */
    *p++ = 0xc3;                         /* ret */
    uint8_t *f = G(orig_va);
    DWORD old; VirtualProtect(f, 5, PAGE_EXECUTE_READWRITE, &old);
    f[0] = 0xe9; *(int32_t *)(f + 1) = (int32_t)(t - (f + 5));
    lg("hook %-22s 0x%06x -> %p", name, orig_va, fn);
}
static uint32_t arg(REGS *r, int i) { return ((uint32_t *)r->esp)[1 + i]; }

/* ------------------------------------------------------------------ video HLE */
static LARGE_INTEGER g_qpf, g_t0;
static HANDLE g_vsync_evt;

static void deliver_pending_sync(void);
static volatile LONG g_vif;
static volatile LONG g_in_irq;
/* Consegna gli IRQ in attesa a un punto sicuro (ingresso di una funzione sostituita). Serve perche' i cicli
 * che non toccano porte ne' la pagina dei contatori non riceverebbero mai interrupt: es. il menu OPTIONS. */
static void deliver_pending_safe(void) { if (g_vif && !g_in_irq) deliver_pending_sync(); }

/* Limitatore di frame: alcune schermate (es. OPTIONS) disegnano in un ciclo senza aspettare il retrace;
 * sui PC veloci dell'epoca andavano a velocita' folle (da cui l'opzione FRAME LOCK del gioco).
 * Se il gioco presenta due schermate intere nello stesso frame a 70 Hz, si aspetta il successivo. */
static volatile LONG g_last_present = -1;
static void game_close_check(void)
{
    if (!g_close_req || !V || !g_base) return;
    lg("closing: saving high scores and configuration");
    ((void (*)(void))G(V->fn_save_hiscores))();
    ((void (*)(void))G(V->fn_save_config))();
    lg("closed");
    ExitProcess(0);
}
static void present_limit_ex(int always)
{
    game_close_check();
    while (g_menu_open) { Sleep(5); game_close_check(); }
    if (g_framelimit || always) {
        while (g_frames == g_last_present) { deliver_pending_safe(); WaitForSingleObject(g_vsync_evt, 2); }
    }
    deliver_pending_safe();
    g_last_present = g_frames;
}
static void present_limit(void) { present_limit_ex(0); }

static void __cdecl h_clear_screen(REGS *r) { (void)r; memset(g_vga, 0, sizeof g_vga); }

static void __cdecl h_blit_full(REGS *r) { present_limit(); memcpy(g_vga, (void *)arg(r, 0), 64000); G32(V->blit_src) = arg(r, 0); }

static void __cdecl h_blit_rect(REGS *r)
{
    uint8_t *src = (uint8_t *)arg(r, 0);
    int x = (int16_t)arg(r, 1), y = (int16_t)arg(r, 2), w = (int16_t)arg(r, 3), h = (int16_t)arg(r, 4);
    G32(V->blit_src) = (uint32_t)src;
    if (w <= 0 || h <= 0) return;
    for (int j = 0; j < h; j++) {
        int off = (y + j) * 320 + x;
        if (off < 0 || off + w > 64000) break;
        memcpy(g_vga + off, src + off, w);
    }
}

static void __cdecl h_blit_scroll(REGS *r)
{
    (void)r;
    /* fights are always paced at 70 Hz: version 1.0 has no other wait in its fight loop, and unpaced it reads
       the controls thousands of times per game tick, so the press of a button is lost (normal attacks fail,
       stage sounds retrigger nonstop) */
    present_limit_ex(1);
    uint8_t *src = (uint8_t *)(G32(V->scroll_buf) + 4);
    uint32_t idx = G32(V->scroll_idx);
    src += *(uint32_t *)(G32(V->row_table) + idx * 4);
    src += G32(V->scroll_x) - 0xa0;
    uint32_t ebx = G32(V->scroll_stride);
    ebx = (ebx & 0xffff0000u) | (uint16_t)((uint16_t)ebx - 0x140);
    uint8_t *dst = g_vga;
    for (int row = 0; row < 200; row++) { memcpy(dst, src, 320); dst += 320; src += 320 + ebx; }
}

static void __cdecl h_vsync(REGS *r)
{
    (void)r;
    game_close_check();
    /* aspetta il prossimo "retrace" a 70 Hz, consegnando nel frattempo gli IRQ */
    while (g_menu_open) Sleep(5);     /* menu F1 aperto: gioco in pausa */
    LONG f = g_frames;
    for (;;) {
        deliver_pending_sync();
        if (g_frames != f) break;
        WaitForSingleObject(g_vsync_evt, 2);
    }
}

/* ------------------------------------------------------------------ chiamata di un handler IRQ (termina con iretd) */
static void __attribute__((noinline)) call_iret(uint32_t handler)
{
    __asm__ volatile(
        "pushfl\n\t"
        "pushl %%cs\n\t"
        "call *%0\n\t"
        : : "r"(handler) : "eax", "ecx", "edx", "memory", "cc");
}

/* Trampolini IRQ: l'handler IRQ0 del gioco salva solo EAX e DS (sotto 32RTM ci pensava l'host DPMI),
 * quindi lo si chiama da un trampolino che salva tutti i registri:
 *   pushad; pushfd; push cs; call [g_irq_vec[8+irq]]; popad; iretd */
static uint8_t *g_irq_tramp[2];
static void build_irq_tramps(uint8_t *mem)
{
    for (int i = 0; i < 2; i++) {
        uint8_t *p = g_irq_tramp[i] = mem + i * 32;
        *p++ = 0x60; *p++ = 0x9c; *p++ = 0x0e;
        *p++ = 0xff; *p++ = 0x15; *(uint32_t *)p = (uint32_t)&g_irq_vec[8 + i]; p += 4;
        *p++ = 0x61; *p++ = 0xcf;
    }
}

static void run_irq(int irq)
{
    uint32_t h = (uint32_t)g_irq_tramp[irq];
    if (!g_irq_vec[8 + irq]) return;
    InterlockedExchange(&g_in_irq, 1);
    LONG saved = g_vif; g_vif = 0;
    call_iret(h);
    g_vif = saved ? 1 : g_vif;
    InterlockedExchange(&g_in_irq, 0);
}

static void deliver_pending_sync(void)
{
    while (g_pend_irq0 > 0) { InterlockedDecrement(&g_pend_irq0); run_irq(0); }
    while (g_kq_r != g_kq_w) {
        g_port60 = g_kq[g_kq_r % KQ];
        InterlockedIncrement(&g_kq_r);
        run_irq(1);
    }
}

/* ------------------------------------------------------------------ thread timer: PIT + iniezione IRQ nel thread di gioco */

static int g_noinject;
static DWORD WINAPI timer_thread(LPVOID p)
{
    g_noinject = getenv("SF2T_NOINJECT") != NULL;
    (void)p;
    LARGE_INTEGER now, next; QueryPerformanceCounter(&next);
    double frame_acc = 0;
    timeBeginPeriod(1);
    for (;;) {
        uint32_t div = g_pit_div ? g_pit_div : 65536;
        double hz = 1193182.0 / div;
        LONGLONG step = (LONGLONG)(g_qpf.QuadPart / hz);
        next.QuadPart += step;
        for (;;) {
            QueryPerformanceCounter(&now);
            LONGLONG left = next.QuadPart - now.QuadPart;
            if (left <= 0) break;
            if (left > g_qpf.QuadPart / 1000) Sleep(1); else SwitchToThread();
        }
        if (now.QuadPart - next.QuadPart > g_qpf.QuadPart / 4) next = now; /* troppo indietro: risincronizza */
        if (g_irq_vec[8] && !g_menu_open) InterlockedIncrement(&g_pend_irq0);   /* menu aperto: tempo fermo */
        /* retrace a 70 Hz */
        frame_acc += 70.0 / hz;
        while (frame_acc >= 1.0) { frame_acc -= 1.0; InterlockedIncrement(&g_frames); SetEvent(g_vsync_evt); }

        /* IRQ in attesa e il gioco non passa da un punto sicuro (es. ciclo di attesa sui contatori):
         * si arma la pagina dei contatori IRQ (0x2df000) come PAGE_GUARD. Il prossimo accesso del gioco
         * genera un'eccezione sincrona nel suo thread e il VEH consegna l'interrupt li'. Niente SuspendThread. */
        if (getenv("SF2T_DEBUG")) {
            static LONGLONG lastdbg; LARGE_INTEGER t; QueryPerformanceCounter(&t);
            if (t.QuadPart - lastdbg > g_qpf.QuadPart) { lastdbg = t.QuadPart;
                lg("DBG vif=%ld in_irq=%ld pend0=%ld kq=%ld ticks=%u frames=%ld exc=%ld", (long)g_vif, (long)g_in_irq, (long)g_pend_irq0,
                   (long)(g_kq_w - g_kq_r), G32(V->tick_counter), (long)g_frames, 0L); }
        }
        if (!g_noinject && (g_pend_irq0 > 0 || g_kq_r != g_kq_w)) {
            DWORD old;
            VirtualProtect(G(V->tick_counter & ~0xfffu), 0x1000, PAGE_READWRITE | PAGE_GUARD, &old);
        }
    }
    return 0;
}

static volatile LONG g_exc_count;

/* ------------------------------------------------------------------ porte I/O */
static int g_port_logged[0x10000 / 8 * 0 + 1];
static uint8_t g_seen_in[0x10000 / 8], g_seen_out[0x10000 / 8];

static uint32_t g_cur_eip;   /* EIP (originale) dell'istruzione emulata, per i log */
static uint32_t port_in(uint16_t port, int size)
{
    uint32_t v = 0xffffffffu;
    switch (port) {
    case 0x3da: { static int t; t ^= 1; v = t ? 0x09 : 0x00; break; }  /* retrace alternato */
    case 0x3c9: v = g_pal[g_dac_r * 3 + g_dac_sub_r]; if (++g_dac_sub_r == 3) { g_dac_sub_r = 0; g_dac_r++; } break;
    case 0x3c7: v = 0; break;
    case 0x60: v = g_port60; break;
    case 0x61: v = 0x00; break;
    case 0x21: v = g_pic_mask; break;
    case 0x201: v = 0xf0; break;   /* nessun joystick: assi gia' a 0, pulsanti non premuti */
    }
    if (!(g_seen_in[port >> 3] & (1 << (port & 7)))) { g_seen_in[port >> 3] |= 1 << (port & 7); lg("IN  porta 0x%03x (size %d) -> 0x%x  [prima volta, da 0x%06x]", port, size, v, g_cur_eip); }
    return size == 1 ? (v & 0xff) : size == 2 ? (v & 0xffff) : v;
}

static void port_out(uint16_t port, uint32_t v, int size)
{
    (void)g_port_logged;
    switch (port) {
    case 0x3c8: g_dac_w = (uint8_t)v; g_dac_sub_w = 0; if (size == 2) goto dac_data_hi; return;
    case 0x3c7: g_dac_r = (uint8_t)v; g_dac_sub_r = 0; return;
    case 0x3c9:
        g_pal[g_dac_w * 3 + g_dac_sub_w] = (uint8_t)v & 63;
        if (++g_dac_sub_w == 3) { g_dac_sub_w = 0; g_dac_w++; }
        g_pal_dirty = 1;
        return;
    case 0x43: g_pit_state = 0; return;
    case 0x40:
        if (g_pit_state == 0) { g_pit_latch_lo = (uint8_t)v; g_pit_state = 1; }
        else { g_pit_div = g_pit_latch_lo | ((v & 0xff) << 8); g_pit_state = 0;
               lg("PIT: divisore %u -> %.2f Hz", g_pit_div, 1193182.0 / (g_pit_div ? g_pit_div : 65536)); }
        return;
    case 0x21: g_pic_mask = (uint8_t)v; return;
    case 0x20: case 0x61: return;
    }
    if (!(g_seen_out[port >> 3] & (1 << (port & 7)))) { g_seen_out[port >> 3] |= 1 << (port & 7); lg("OUT porta 0x%03x <- 0x%x (size %d)  [prima volta, da 0x%06x]", port, v, size, g_cur_eip); }
    return;
dac_data_hi:
    port_out(0x3c9, (v >> 8) & 0xff, 1);
}

/* ------------------------------------------------------------------ DPMI / interrupt software */
#define CF(c,on) do { if (on) (c)->EFlags |= 1; else (c)->EFlags &= ~1u; } while (0)
static uint8_t *g_dummy_iret;  /* vettori "vecchi" restituiti dalla 0204h */

static void set_mode(int mode)
{
    g_mode = mode & 0x7f;
    if (!(mode & 0x80)) memset(g_vga, 0, sizeof g_vga);
    lg("INT 10h: modo video 0x%02x", mode);
}

static int int10(CONTEXT *c)
{
    uint8_t ah = (c->Eax >> 8) & 0xff;
    if (ah == 0x00) { set_mode(c->Eax & 0xff); return 1; }
    if (ah == 0x0f) { c->Eax = (c->Eax & 0xffff0000u) | (40 << 8) | g_mode; return 1; }
    lg("INT 10h AX=%04x non gestito", c->Eax & 0xffff);
    return 1;
}

/* MSCDEX (INT 2Fh, AH=15h) chiamato in real mode tramite DPMI 0300h.
 * rm[] = struttura DPMI: 0 EDI,1 ESI,2 EBP,3 -,4 EBX,5 EDX,6 ECX,7 EAX, poi flags/segmenti a word */
static char g_cd_letter = 'Q';
static char g_cd_dir[MAX_PATH];
static void mscdex_rm(uint32_t *rm)
{
    uint16_t ax = rm[7] & 0xffff;
    uint16_t *flags = (uint16_t *)&rm[8];
    switch (ax) {
    case 0x1500:   /* installazione: BX = numero unita', CX = prima unita' (0 = A:) */
        rm[4] = (rm[4] & 0xffff0000u) | (g_cd_dir[0] ? 1 : 0);
        rm[6] = (rm[6] & 0xffff0000u) | (uint16_t)(g_cd_letter - 'A');
        lg("MSCDEX 1500h: %d unita', lettera %c:", g_cd_dir[0] ? 1 : 0, g_cd_letter);
        break;
    case 0x150b:   /* verifica unita': AX!=0 se CD, BX=ADADh */
        rm[7] = (rm[7] & 0xffff0000u) | (((rm[6] & 0xffff) == (uint16_t)(g_cd_letter - 'A')) ? 0x5ad4 : 0);
        rm[4] = (rm[4] & 0xffff0000u) | 0xadad;
        break;
    case 0x150c:   /* versione 2.23 */
        rm[4] = (rm[4] & 0xffff0000u) | 0x0217;
        break;
    default:
        lg("MSCDEX %04xh non gestita (ES:BX=%04x:%04x)", ax, ((uint16_t *)&rm[8])[1], rm[4] & 0xffff);
        *flags |= 1;
        break;
    }
}

static int dpmi(CONTEXT *c)
{
    uint16_t ax = c->Eax & 0xffff;
    uint8_t bl = c->Ebx & 0xff;
    switch (ax) {
    case 0x0002:   /* segmento real-mode -> selettore (solo A000h, gestito via hook video) */
        lg("DPMI 0002h seg=%04x -> selettore finto", c->Ebx & 0xffff);
        c->Eax = (c->Eax & 0xffff0000u) | (c->SegDs & 0xffff); CF(c, 0); return 1;
    case 0x0204:
        c->Ecx = (c->Ecx & 0xffff0000u) | (c->SegCs & 0xffff);
        c->Edx = g_irq_vec[bl] ? g_irq_vec[bl] : (uint32_t)g_dummy_iret; CF(c, 0); return 1;
    case 0x0205:
        g_irq_vec[bl] = c->Edx; g_irq_sel[bl] = c->Ecx & 0xffff;
        if (c->Edx == (uint32_t)g_dummy_iret) g_irq_vec[bl] = 0;
        lg("DPMI 0205h: INT %02xh -> 0x%06x", bl, g_irq_vec[bl] ? to_orig(c->Edx) : 0); CF(c, 0); return 1;
    case 0x0001:   /* libera descrittore LDT */
        CF(c, 0); return 1;
    case 0x0006:   /* base del segmento: i selettori Win32 sono piatti -> 0 */
        c->Ecx &= 0xffff0000u; c->Edx &= 0xffff0000u; CF(c, 0); return 1;
    case 0x0600: case 0x0601: case 0x0602: case 0x0603: CF(c, 0); return 1;
    case 0x0900: c->Eax = (c->Eax & 0xffffff00u) | (g_vif ? 1 : 0); g_vif = 0; CF(c, 0); return 1;
    case 0x0901: c->Eax = (c->Eax & 0xffffff00u) | (g_vif ? 1 : 0); g_vif = 1; CF(c, 0); return 1;
    case 0x0902: c->Eax = (c->Eax & 0xffffff00u) | (g_vif ? 1 : 0); CF(c, 0); return 1;
    case 0x0400: c->Eax = 0x0009; c->Ebx = 0x0003; c->Ecx = 0x0003; c->Edx = 0x0870; CF(c, 0); return 1;
    case 0x0300: {   /* simula interrupt real-mode: struttura in ES:EDI (ES = DS piatto) */
        uint32_t *rm = (uint32_t *)c->Edi;
        lg("DPMI 0300h: INT %02xh real-mode AX=%04x", bl, rm[7] & 0xffff);
        if (bl == 0x10) { CONTEXT t = *c; t.Eax = rm[7]; t.Ebx = rm[4]; int10(&t); rm[7] = t.Eax; }
        else if (bl == 0x2f) mscdex_rm(rm);
        CF(c, 0); return 1;
    }
    }
    lg("DPMI %04xh NON gestita (BX=%04x CX=%04x DX=%04x) da 0x%06x", ax, c->Ebx & 0xffff, c->Ecx & 0xffff, c->Edx & 0xffff, to_orig(c->Eip));
    CF(c, 1);
    return 1;
}

static int soft_int(CONTEXT *c, uint8_t n)
{
    switch (n) {
    case 0x31: return dpmi(c);
    case 0x10: return int10(c);
    case 0x21: {
        uint8_t ah = (c->Eax >> 8) & 0xff;
        lg("INT 21h AH=%02x da 0x%06x", ah, to_orig(c->Eip));
        if (ah == 0x62) { c->Ebx = c->SegDs; return 1; }
        CF(c, 1); return 1;
    }
    case 0x2f: lg("INT 2Fh AX=%04x da 0x%06x", c->Eax & 0xffff, to_orig(c->Eip));
        if ((c->Eax & 0xffff) == 0x1600) c->Eax &= 0xffff0000u;   /* Windows non presente */
        return 1;
    }
    lg("INT %02xh AX=%04x non gestito da 0x%06x", n, c->Eax & 0xffff, to_orig(c->Eip));
    return 1;
}

/* ------------------------------------------------------------------ VEH */
#ifdef SSF2T_SHM
static uint8_t *g_int80_stub;
#endif

/* consegna un IRQ nel thread di gioco modificando il CONTEXT di un'eccezione: equivale a un interrupt
 * hardware tra due istruzioni (frame per iretd: EIP, CS, EFLAGS) */
static void deliver_in_context(CONTEXT *c)
{
    if (!g_vif || g_in_irq) return;
    int irq = -1;
    if (g_pend_irq0 > 0 && g_irq_vec[8]) { InterlockedDecrement(&g_pend_irq0); irq = 0; }
    else if (g_kq_r != g_kq_w && g_irq_vec[9]) { g_port60 = g_kq[g_kq_r % KQ]; InterlockedIncrement(&g_kq_r); irq = 1; }
    if (irq < 0) return;
    uint32_t *sp = (uint32_t *)c->Esp;
    *--sp = c->EFlags; *--sp = c->SegCs; *--sp = c->Eip;
    c->Esp = (uint32_t)sp; c->Eip = (uint32_t)g_irq_tramp[irq];
    g_vif = 0;   /* l'handler lo riabilita con DPMI 0901h prima di iretd */
}

static LONG CALLBACK veh(EXCEPTION_POINTERS *ep)
{
    DWORD code = ep->ExceptionRecord->ExceptionCode;
    CONTEXT *c = ep->ContextRecord;
    if (code == STATUS_GUARD_PAGE_VIOLATION) {
        /* la guardia si e' gia' tolta da sola: l'istruzione verra' rieseguita */
        if (in_image(c->Eip)) deliver_in_context(c);
        return EXCEPTION_CONTINUE_EXECUTION;
    }
    if (code != EXCEPTION_PRIV_INSTRUCTION && code != EXCEPTION_ACCESS_VIOLATION && code != EXCEPTION_ILLEGAL_INSTRUCTION)
        return EXCEPTION_CONTINUE_SEARCH;
    if (!in_image(c->Eip)) goto fail;
    uint8_t *ip = (uint8_t *)c->Eip, *p = ip;
    int opsz = 4, rep = 0;
    for (;; p++) {
        if (*p == 0x66) opsz = 2;
        else if (*p == 0xf3 || *p == 0xf2) rep = 1;
        else if (*p == 0x2e || *p == 0x3e || *p == 0x26 || *p == 0x36 || *p == 0x64 || *p == 0x65) ;
        else break;
    }
    InterlockedIncrement(&g_exc_count);
    g_cur_eip = to_orig(c->Eip);
    uint16_t dx = c->Edx & 0xffff;
    switch (*p) {
    case 0xe4: c->Eax = (c->Eax & ~0xffu) | port_in(p[1], 1); p += 2; break;
    case 0xe5: { uint32_t v = port_in(p[1], opsz); c->Eax = opsz == 2 ? (c->Eax & ~0xffffu) | v : v; p += 2; break; }
    case 0xe6: port_out(p[1], c->Eax & 0xff, 1); p += 2; break;
    case 0xe7: port_out(p[1], opsz == 2 ? c->Eax & 0xffff : c->Eax, opsz); p += 2; break;
    case 0xec: c->Eax = (c->Eax & ~0xffu) | port_in(dx, 1); p++; break;
    case 0xed: { uint32_t v = port_in(dx, opsz); c->Eax = opsz == 2 ? (c->Eax & ~0xffffu) | v : v; p++; break; }
    case 0xee: port_out(dx, c->Eax & 0xff, 1); p++; break;
    case 0xef: port_out(dx, opsz == 2 ? c->Eax & 0xffff : c->Eax, opsz); p++; break;
    case 0x6e: case 0x6f: {    /* outsb / outsd */
        int sz = *p == 0x6e ? 1 : opsz;
        uint32_t n = rep ? c->Ecx : 1;
        for (uint32_t i = 0; i < n; i++) {
            uint32_t v = sz == 1 ? *(uint8_t *)c->Esi : sz == 2 ? *(uint16_t *)c->Esi : *(uint32_t *)c->Esi;
            port_out(dx, v, sz); c->Esi += (c->EFlags & 0x400) ? -sz : sz;
        }
        if (rep) c->Ecx = 0;
        p++; break;
    }
    case 0x6c: case 0x6d: {    /* insb / insd */
        int sz = *p == 0x6c ? 1 : opsz;
        uint32_t n = rep ? c->Ecx : 1;
        for (uint32_t i = 0; i < n; i++) {
            uint32_t v = port_in(dx, sz);
            if (sz == 1) *(uint8_t *)c->Edi = v; else if (sz == 2) *(uint16_t *)c->Edi = v; else *(uint32_t *)c->Edi = v;
            c->Edi += (c->EFlags & 0x400) ? -sz : sz;
        }
        if (rep) c->Ecx = 0;
        p++; break;
    }
    case 0xfa: g_vif = 0; p++; break;    /* cli */
    case 0xfb: g_vif = 1; p++; break;    /* sti */
    case 0xf4: p++; Sleep(0); break;      /* hlt */
    case 0xcd: soft_int(c, p[1]); p += 2; break;
#ifdef SSF2T_SHM
    /* Linux: "int 80h" is a system call there, so its stub in the game's int86 table is patched to ud2
       (core_linux.c) and handled here like any other software interrupt */
    case 0x0f: if (p[1] != 0x0b || p != g_int80_stub) goto fail; soft_int(c, 0x80); p += 2; break;
#endif
    default: goto fail;
    }
    c->Eip = (DWORD)p;
    deliver_in_context(c);   /* punto sicuro: consegna eventuali IRQ in attesa */
    return EXCEPTION_CONTINUE_EXECUTION;
fail:
    {
        static volatile LONG once;
        if (InterlockedExchange(&once, 1) == 0) {
            lg("ECCEZIONE 0x%08lx a EIP=%08lx (orig 0x%06x) addr=%08lx", code, c->Eip,
               in_image(c->Eip) ? to_orig(c->Eip) : 0,
               ep->ExceptionRecord->NumberParameters > 1 ? (unsigned long)ep->ExceptionRecord->ExceptionInformation[1] : 0);
            lg("  EAX=%08lx EBX=%08lx ECX=%08lx EDX=%08lx ESI=%08lx EDI=%08lx EBP=%08lx ESP=%08lx",
               c->Eax, c->Ebx, c->Ecx, c->Edx, c->Esi, c->Edi, c->Ebp, c->Esp);
            lg("  CS=%04lx DS=%04lx ES=%04lx FS=%04lx GS=%04lx SS=%04lx", c->SegCs, c->SegDs, c->SegEs, c->SegFs, c->SegGs, c->SegSs);
            if (in_image(c->Eip)) { char b[64] = {0}; for (int i = 0; i < 12; i++) sprintf(b + i * 3, "%02x ", ((uint8_t *)c->Eip)[i]); lg("  byte: %s", b); }
            uint32_t *sp = (uint32_t *)c->Esp;
            for (int i = 0; i < 16; i++) { uint32_t v = sp[i]; if (in_image(v)) lg("  stack[%d] = 0x%06x", i, to_orig(v)); }
            if (getenv("SF2T_DUMP")) {   /* es. SF2T_DUMP=21d87c:4,21d88c:2 */
                char tmp[512]; strncpy(tmp, getenv("SF2T_DUMP"), 511); tmp[511] = 0;
                for (char *t = strtok(tmp, ","); t; t = strtok(NULL, ",")) {
                    uint32_t a = strtoul(t, NULL, 16); int sz = strchr(t, ':') ? atoi(strchr(t, ':') + 1) : 4;
                    uint32_t v = sz == 1 ? G8(a) : sz == 2 ? G16(a) : G32(a);
                    lg("  [0x%06x] = 0x%x (%d)%s", a, v, sz == 2 ? (int16_t)v : (int)v, (sz == 4 && in_image(v)) ? " -> immagine" : "");
                }
            }
            save_bmp("crash.bmp");
        }
    }
    return EXCEPTION_CONTINUE_SEARCH;
}

/* ------------------------------------------------------------------ import: wrapper */
static char g_user_args[512];
static FARPROC WINAPI my_GetProcAddress(HMODULE h, LPCSTR name)
{
    if ((uintptr_t)name > 0xffff && !strcmp(name, "Borland32")) { lg("GetProcAddress(\"Borland32\") -> simulato 32RTM"); return (FARPROC)g_dummy_iret; }
    return GetProcAddress(h, name);
}
/* unita' CD virtuale: "Q:\..." -> cartella con i file estratti dalla traccia dati */
static const char *map_path(const char *n, char *buf)
{
    if (n && g_cd_dir[0] && n[0] && n[1] == ':' && (n[0] & ~0x20) == g_cd_letter) {
        snprintf(buf, MAX_PATH, "%s%s", g_cd_dir, n + 2);
        return buf;
    }
    return n;
}
static HANDLE WINAPI my_CreateFileA(LPCSTR n, DWORD a, DWORD s, LPSECURITY_ATTRIBUTES sa, DWORD d, DWORD f, HANDLE t)
{
    char b[MAX_PATH]; const char *m = map_path(n, b);
    if (m != n && (a & GENERIC_WRITE)) {   /* il CD e' di sola lettura (il gioco lo verifica con sf2test.tst) */
        lg("CreateFile(\"%s\", W) -> negato: CD in sola lettura", n);
        SetLastError(ERROR_WRITE_PROTECT);
        return INVALID_HANDLE_VALUE;
    }
    HANDLE r = CreateFileA(m, a, s, sa, d, f, t);
    lg("CreateFile(\"%s\"%s%s, %s) -> %s", n, m != n ? " => " : "", m != n ? m : "", (a & GENERIC_WRITE) ? "W" : "R",
       r == INVALID_HANDLE_VALUE ? "NON TROVATO" : "ok");
    return r;
}
static HANDLE WINAPI my_FindFirstFileA(LPCSTR n, LPWIN32_FIND_DATAA fd)
{
    char b[MAX_PATH]; const char *m = map_path(n, b);
    HANDLE r = FindFirstFileA(m, fd);
    lg("FindFirstFile(\"%s\"%s%s) -> %s", n, m != n ? " => " : "", m != n ? m : "", r == INVALID_HANDLE_VALUE ? "nessuno" : fd->cFileName);
    return r;
}
static DWORD WINAPI my_GetFileAttributesA(LPCSTR n)
{
    char b[MAX_PATH]; const char *m = map_path(n, b);
    DWORD r = GetFileAttributesA(m);
    lg("GetFileAttributes(\"%s\") -> 0x%lx", n, r);
    return r;
}
static VOID WINAPI my_ExitProcess(UINT code)
{
    lg("ExitProcess(%u) chiamato dal gioco", code);
    save_bmp("ultimo_frame.bmp");
    ExitProcess(code);
}
static int WINAPI my_MessageBoxA(HWND h, LPCSTR t, LPCSTR c, UINT f)
{
    lg("MessageBox: %s / %s", c ? c : "", t ? t : "");
    return MessageBoxA(h, t, c, f);
}
static BOOL WINAPI my_WriteFile(HANDLE h, LPCVOID b, DWORD n, LPDWORD w, LPOVERLAPPED o)
{
    if (h == GetStdHandle(STD_OUTPUT_HANDLE) || h == GetStdHandle(STD_ERROR_HANDLE)) {
        char tmp[512]; DWORD k = n < 511 ? n : 511; memcpy(tmp, b, k); tmp[k] = 0;
        for (DWORD i = 0; i < k; i++) if (tmp[i] == '\r' || tmp[i] == '\n') tmp[i] = ' ';
        lg("console: %s", tmp);
    }
    return WriteFile(h, b, n, w, o);
}

/* 32RTM non distingue riserva e commit: tutta la memoria richiesta e' subito utilizzabile */
static LPVOID WINAPI my_VirtualAlloc(LPVOID a, SIZE_T n, DWORD type, DWORD prot)
{
    /* le nuove regioni hanno 1 MB di margine gia' utilizzabile: sotto DOS le scritture oltre la fine
     * di un buffer finivano su altra memoria valida (es. blit degli sprite dell'intro a 0x156ca8) */
    LPVOID r;
    if (!a)                     r = VirtualAlloc(NULL, n + 0x100000, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    else if (type & MEM_RESERVE) r = VirtualAlloc(a, n, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);  /* fallisce sul margine: ok */
    else                        r = VirtualAlloc(a, n, MEM_COMMIT, PAGE_READWRITE);
    if (!r && a) r = VirtualAlloc(a, n, MEM_COMMIT, PAGE_READWRITE);
    static int cnt; if ((type & MEM_RESERVE) || cnt++ < 3) lg("VirtualAlloc(%p, %lu, 0x%lx) -> %p", a, (unsigned long)n, type, r);
    (void)prot;
    return r;
}

/* riga di comando per il gioco: gli argomenti dell'utente (es. NOSFX, NOMUSIC). Gli effetti ora sono emulati
 * (sfx.h), quindi non serve piu' forzare NOSFX; SF2T_NOSFX lo rimette per confronto. */
static LPSTR WINAPI my_GetCommandLineA(void)
{
    static char cl[1024];
    if (!cl[0]) {
        snprintf(cl, sizeof cl, "SF2TURBO.EXE %s%s", g_user_args, getenv("SF2T_NOSFX") ? " NOSFX" : "");
        lg("riga di comando per il gioco: %s", cl);
    }
    return cl;
}

static void *resolve(const char *dll, const char *name)
{
    if (!strcmp(name, "GetCommandLineA")) return my_GetCommandLineA;
    if (!strcmp(name, "VirtualAlloc")) return my_VirtualAlloc;
    if (!strcmp(name, "GetProcAddress")) return my_GetProcAddress;
    if (!strcmp(name, "CreateFileA")) return my_CreateFileA;
    if (!strcmp(name, "FindFirstFileA")) return my_FindFirstFileA;
    if (!strcmp(name, "GetFileAttributesA")) return my_GetFileAttributesA;
    if (!strcmp(name, "ExitProcess")) return my_ExitProcess;
    if (!strcmp(name, "MessageBoxA")) return my_MessageBoxA;
    if (!strcmp(name, "WriteFile")) return my_WriteFile;
    HMODULE m = LoadLibraryA(dll);
    return m ? (void *)GetProcAddress(m, name) : NULL;
}

#include "cdaudio.h"

/* ------------------------------------------------------------------ caricamento PE */
#ifdef SSF2T_SHM
static uint8_t *shm_map_image(uint32_t size);   /* core_linux.c */
#endif
static int load_pe(const char *path)
{
    FILE *f = fopen(path, "rb");
    if (!f) { lg("impossibile aprire %s", path); return 0; }
    fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
    uint8_t *d = malloc(n); fread(d, 1, n, f); fclose(f);
    IMAGE_DOS_HEADER *dos = (IMAGE_DOS_HEADER *)d;
    IMAGE_NT_HEADERS32 *nt = (IMAGE_NT_HEADERS32 *)(d + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE) { lg("not a PE file"); return 0; }
    V = version_detect(d, n);
    if (!V) {
        lg("unknown SF2TURBO.EXE: %ld bytes, CRC32 %08x", n, crc32_buf(d, n));
        char m[512]; snprintf(m, sizeof m, T(S_ERR_VERSION), n, crc32_buf(d, n));
        MessageBoxA(NULL, m, "SSF2T", MB_ICONERROR);
        return 0;
    }
    lg("game version: %s", V->name);
    g_size = nt->OptionalHeader.SizeOfImage;
#ifdef SSF2T_SHM   /* Linux: the image lives in the memory shared with the window process */
    g_base = shm_map_image(g_size);
    if (!g_base) { lg("cannot map the game image (%u bytes)", g_size); return 0; }
    g_sh->version = (LONG)(V - g_versions);
#else
    g_base = VirtualAlloc((void *)ORIG_BASE, g_size, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE);
    if (!g_base) g_base = VirtualAlloc(NULL, g_size, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE);
#endif
    lg("immagine: %u byte a %p (originale 0x%x), entry RVA 0x%lx", g_size, g_base, ORIG_BASE, nt->OptionalHeader.AddressOfEntryPoint);
    memcpy(g_base, d, nt->OptionalHeader.SizeOfHeaders);
    IMAGE_SECTION_HEADER *s = IMAGE_FIRST_SECTION(nt);
    for (int i = 0; i < nt->FileHeader.NumberOfSections; i++) {
        uint32_t raw = s[i].SizeOfRawData;
        if (s[i].PointerToRawData + raw > (uint32_t)n) raw = n - s[i].PointerToRawData;
        memcpy(g_base + s[i].VirtualAddress, d + s[i].PointerToRawData, raw);
        lg("  sezione %-8.8s RVA 0x%06lx vsize 0x%06lx raw 0x%06x", s[i].Name, s[i].VirtualAddress, s[i].Misc.VirtualSize, raw);
    }
    /* rilocazioni */
    int32_t delta = (int32_t)((uint32_t)g_base - nt->OptionalHeader.ImageBase);
    IMAGE_DATA_DIRECTORY *rd = &nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_BASERELOC];
    int nrel = 0;
    if (delta && rd->VirtualAddress) {
        uint8_t *p = g_base + rd->VirtualAddress, *end = p + rd->Size;
        while (p < end) {
            IMAGE_BASE_RELOCATION *b = (IMAGE_BASE_RELOCATION *)p;
            if (!b->SizeOfBlock) break;
            uint16_t *e = (uint16_t *)(b + 1);
            int cnt = (b->SizeOfBlock - sizeof *b) / 2;
            for (int i = 0; i < cnt; i++) {
                if ((e[i] >> 12) == IMAGE_REL_BASED_HIGHLOW) { *(uint32_t *)(g_base + b->VirtualAddress + (e[i] & 0xfff)) += delta; nrel++; }
            }
            p += b->SizeOfBlock;
        }
    }
    lg("rilocazioni applicate: %d (delta 0x%x)", nrel, delta);
    /* import */
    IMAGE_DATA_DIRECTORY *id = &nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    IMAGE_IMPORT_DESCRIPTOR *imp = (IMAGE_IMPORT_DESCRIPTOR *)(g_base + id->VirtualAddress);
    int nimp = 0, miss = 0;
    for (; imp->Name || imp->FirstThunk; imp++) {
        const char *dll = (const char *)(g_base + imp->Name);
        uint32_t *lookup = (uint32_t *)(g_base + (imp->OriginalFirstThunk ? imp->OriginalFirstThunk : imp->FirstThunk));
        uint32_t *iat = (uint32_t *)(g_base + imp->FirstThunk);
        for (; *lookup; lookup++, iat++) {
            const char *nm = (const char *)(g_base + *lookup + 2);
            void *fn = resolve(dll, nm);
            if (!fn) { lg("  import mancante: %s!%s", dll, nm); miss++; }
            *iat = (uint32_t)fn; nimp++;
        }
    }
    lg("import risolti: %d (mancanti %d)", nimp, miss);
    free(d);
    return 1;
}

/* ------------------------------------------------------------------ main */

/* RESOURCE.CFG is written by the game's DOS setup (sound card choice). A copy of DEFAULT.CFG says "no sound card",
   which turns off both the effects and the CD music; the loader always provides a sound card, so the two
   device blocks (digital + music, bytes 1-10) get the values the DOS setup writes for a Sound Blaster. */
static void fix_resource_cfg(void)
{
    uint8_t c[256]; size_t n = 0;
    FILE *f = fopen("RESOURCE.CFG", "rb");
    if (!f) f = fopen("DEFAULT.CFG", "rb");
    if (f) { n = fread(c, 1, sizeof c, f); fclose(f); }
    if (n < 11) { lg("RESOURCE.CFG/DEFAULT.CFG missing or too short"); return; }
    static const uint8_t sb[10] = { 0x04, 0xdc, 0x00, 0x07, 0x01, 0x04, 0xdc, 0x00, 0x07, 0x01 };
    int empty = 1; for (int i = 1; i <= 10; i++) if (c[i]) empty = 0;
    FILE *chk = fopen("RESOURCE.CFG", "rb"); int exists = chk != NULL; if (chk) fclose(chk);
    if (!empty && exists) return;
    if (empty) memcpy(c + 1, sb, 10);
    f = fopen("RESOURCE.CFG", "wb");
    if (f) { fwrite(c, 1, n, f); fclose(f); lg("RESOURCE.CFG: sound card set (was %s)", exists ? "none" : "missing"); }
}

/* 0x1420f8 menu_key(): i menu accettano un tasto solo se e' l'UNICO premuto (scansione di 0x2dfbc0).
 * Col pad la direzione preme sia il tasto del giocatore sia la freccia: qui si ignorano i tasti "ombra"
 * del pad quando c'e' anche un altro tasto premuto. Con la sola tastiera il comportamento e' identico. */
static void __cdecl h_menu_key(REGS *r)
{
    deliver_pending_safe();   /* il menu OPTIONS cicla senza punti sicuri: gli IRQ (tasti, timer) arrivano qui */
    volatile uint8_t *ks = (volatile uint8_t *)G(V->key_state);
    int n = 0, last = 0, n2 = 0, last2 = 0;
    for (int c = 0; c < 0x7e; c++) {
        if (!ks[c]) continue;
        n++; last = c;
        if (!g_pad_shadow[c]) { n2++; last2 = c; }
    }
    int res = (n == 1) ? last : (n2 == 1 ? last2 : 0);
    r->eax = (r->eax & 0xffff0000u) | (uint16_t)res;
}

/* ------------------------------------------------------------------ start: everything before the game's entry point */
static int core_init(const char *game_dir, const char *cd_dir, const char *audio_dir, const char *exe_path)
{
    SetCurrentDirectoryA(game_dir);
    fix_resource_cfg();
    QueryPerformanceFrequency(&g_qpf); QueryPerformanceCounter(&g_t0);
    g_vsync_evt = CreateEventA(NULL, FALSE, FALSE, NULL);
    g_thunks = VirtualAlloc(NULL, 65536, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE);
    g_dummy_iret = g_thunks + 60000; g_dummy_iret[0] = 0xcf;   /* iretd */
    build_irq_tramps(g_thunks + 61000);
    g_dosmem = VirtualAlloc(NULL, 0x110000, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    g_vif = 1;
    if (!load_pe(exe_path)) return 0;

    /* virtual CD drive Q: -> cd\ (root files of the disc; the game only checks that it exists and is read-only) */
    strcpy(g_cd_dir, cd_dir);
    if (getenv("SF2T_CDLETTER")) g_cd_letter = getenv("SF2T_CDLETTER")[0] & ~0x20;
    lg("virtual CD %c: -> %s", g_cd_letter, g_cd_dir);

    /* hook video (le uniche 4 funzioni che scrivono in A000h) e vertical retrace */
    hook(V->fn_clear_screen, h_clear_screen, "clear_screen");
    hook(V->fn_blit_scroll, h_blit_scroll,  "blit_scroll");
    hook(V->fn_blit_full, h_blit_full,    "blit_full");
    hook(V->fn_blit_rect, h_blit_rect,    "blit_rect");
    hook(V->fn_wait_vretrace, h_vsync,        "wait_vretrace");
    cd_install(audio_dir);
    hook(V->fn_menu_key, h_menu_key,     "menu_key");

    AddVectoredExceptionHandler(1, veh);
    return 1;
}
static void (*core_entry(void))(void)
{
    IMAGE_NT_HEADERS32 *nt = (IMAGE_NT_HEADERS32 *)(g_base + ((IMAGE_DOS_HEADER *)g_base)->e_lfanew);
    return (void (*)(void))(g_base + nt->OptionalHeader.AddressOfEntryPoint);
}
