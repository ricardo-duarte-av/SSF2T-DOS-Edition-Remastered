/*
 * Supported SF2TURBO.EXE builds. The loader identifies the executable by size + CRC32 and takes all game
 * addresses from this table (addresses are the original virtual addresses, ImageBase 0x100000).
 *
 * To add a build: run tools/port_addresses.py REFERENCE.EXE NEW.EXE tools/addresses.txt, then check by hand
 * every entry with few confirmations (see docs/). The table contains addresses only, never game code or data.
 */
typedef struct {
    const char *name;
    uint32_t size, crc32;
    /* functions replaced by the loader */
    uint32_t fn_snd_init, fn_snd_shutdown, fn_snd_play, fn_snd_is_playing, fn_snd_stop_all;
    uint32_t fn_menu_key;
    uint32_t fn_clear_screen, fn_blit_scroll, fn_blit_full, fn_blit_rect, fn_wait_vretrace;
    uint32_t fn_cd_init, fn_cd_unlock, fn_cd_close_lock, fn_cd_status, fn_cd_get_toc, fn_cd_play,
             fn_cd_stop, fn_cd_pause, fn_cd_resume, fn_cd_volume;
    /* variables */
    uint32_t blit_src, scroll_x, scroll_idx, scroll_buf, scroll_stride, row_table;
    uint32_t sfx_enabled, snd_handle;
    uint32_t kbd_table, kbd_table_ext, keys_p1, keys_p2, key_state;
    uint32_t cd_drive, cd_toc_ptr;
    uint32_t tick_counter;        /* its 4 KB page holds every counter the IRQ handlers update */
    int snd_init_returns_int;     /* 1.5: the replaced init returns 0 = ok; 1.0: void routine */
    /* player select, Akuma code: per-player words (P2 = P1 + 2) holding the code timer and the code step
       (9 = code complete, Jab on Ryu then picks Akuma); P1 cursor (dword, P2 = P1 + 4, 0 = Ryu) */
    uint32_t akuma_timer, akuma_step, select_cursor;
    uint32_t fn_save_hiscores, fn_save_config;   /* what "Exit to DOS" calls before quitting */
    /* Super (SSF2) characters: after a selection the game records the next presses (P1 counter word, P2 = +2;
       P1 buffer = counter + 0xc, 7 words, P2 = +0xc) and compares them with its table (5 bytes per character:
       Jab and the 4 directions, then Jab); a match sets the player's colour word (P2 = +2) to 8 or 9 = Super */
    uint32_t super_count, super_table, colour;
    uint32_t music_fast;          /* dword: 1 = the CD plays the fast (near KO) part of the stage music */
} GAMEVER;

static const GAMEVER g_versions[] = {
    {   "1.6 (official patches 1.5 + 1.6)", 1818624, 0xe656242bu,
        0x115384, 0x115614, 0x13e260, 0x13e394, 0x13e3c8,
        0x1420f8,
        0x155fa2, 0x15602f, 0x15654b, 0x156578, 0x1566bd,
        0x1f32a6, 0x1f33af, 0x1f349c, 0x1f3516, 0x1f3626, 0x1f37ab, 0x1f38ac, 0x1f38ed, 0x1f3927, 0x1f3962,
        0x21d87c, 0x21d974, 0x21d978, 0x21ecac, 0x2dd9a4, 0x2e43bc,
        0x21fa98, 0x2c8010,
        0x21fab1, 0x21fb31, 0x22cfe4, 0x22cfee, 0x2dfbc0,
        0x232728, 0x23272a,
        0x2dfce0, 1,
        0x2c93e6, 0x2c93ea, 0x2c83a4,
        0x154d70, 0x145984,
        0x2c93ee, 0x21cf72, 0x21d01e, 0x2c81b0 },
    {   "1.5 (official US patch)", 1908736, 0x8720f0dcu,
        0x115c84, 0x115f14, 0x142938, 0x142a58, 0x142a8b,
        0x146e70,
        0x15b21e, 0x15b2ab, 0x15b7c7, 0x15b7f4, 0x15b939,
        0x2036af, 0x2037b8, 0x2038a5, 0x20391f, 0x203a2f, 0x203bb4, 0x203cb5, 0x203cf6, 0x203d30, 0x203d6b,
        0x22e44c, 0x22e544, 0x22e548, 0x22f87c, 0x2eee44, 0x2f585c,
        0x230668, 0x2d94b0,
        0x230681, 0x230701, 0x23e464, 0x23e46e, 0x2f1060,
        0x243bc8, 0x243bca,
        0x2f1180, 1,
        0x2da886, 0x2da88a, 0x2d9844,
        0x15a00f, 0x14a7b8,
        0x2da88e, 0x22db42, 0x22dbee, 0x2d9650 },
    {   "1.0 (original CD)", 1900544, 0xbf996840u,
        0x140d29, 0x1412a1, 0x1410d1, 0x1411f1, 0x141224,
        0x1452e1,
        0x158fef, 0x15907c, 0x159598, 0x1595c5, 0x15970a,
        0x203c50, 0x203d98, 0x203e85, 0x203eff, 0x20400f, 0x204194, 0x204295, 0x2042d6, 0x204310, 0x20434b,
        0x22d0d8, 0x22d1d0, 0x22d1d4, 0x22e508, 0x2edf8c, 0x2f4998,
        0x22f2e0, 0x2d6d80,
        0x22f2f9, 0x22f379, 0x23ce8c, 0x23ce96, 0x2f01a4,
        0x242588, 0x24258a,
        0x2f02bc, 0,
        0x2d8156, 0x2d815a, 0x2d7114,
        0x157f63, 0x148a74,
        0x2d815e, 0x22c7f6, 0x22c8a2, 0x2d6f20 },
};
static const GAMEVER *V;

static uint32_t crc32_buf(const uint8_t *p, size_t n)
{
    uint32_t c = 0xffffffffu;
    for (size_t i = 0; i < n; i++) {
        c ^= p[i];
        for (int k = 0; k < 8; k++) c = (c >> 1) ^ (0xedb88320u & (0u - (c & 1)));
    }
    return ~c;
}

static const GAMEVER *version_detect(const uint8_t *exe, size_t n)
{
    uint32_t c = crc32_buf(exe, n);
    for (size_t i = 0; i < sizeof g_versions / sizeof g_versions[0]; i++)
        if (g_versions[i].size == n && g_versions[i].crc32 == c) return &g_versions[i];
    return NULL;
}
