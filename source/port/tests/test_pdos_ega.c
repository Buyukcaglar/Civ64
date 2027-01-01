/*
 * test_pdos_ega.c - the EGA driver's colours (present/dos/pdos_ega.h; OPT-GFX-EGA-02, docs/dos-gfx-ega-record.md 2;
 * docs/dos/EGA-DRIVER.md 2.4, 2.5, 4.2) and the E0 chunk of the picture decoder (pdos_pic.h).  Checks: the 200-line
 * register format, the BIOS's registers and their colours against the 16 standard EGA colours (a PC fact written
 * here), the DAC an EGA page is composed with; the dither table's loads (the flag, the kept entries, the length
 * word 0, a malformed chunk), the row and sprite phases, the fill colours and their dither; the decoder on
 * hand-made palette files (a good chunk, every malformed one leaving the picture decoded for VGA, a second chunk,
 * M0 beside E0); the machine's EGA state at start-up and after a reset; the drawing primitives on an EGA machine
 * (pixels, a line ordered by x, the fill's checkerboards and phase, the recolour, a row through the table, a
 * sprite's transparency, ClearPage, ShowPage's flip, the dissolve into the shown page) and the same on VGA.  Then
 * on the real DOS files read at run time from build\dosdata: the EGA admission, the root's map (register 5 black,
 * the border black), the 96 tables over 0..255 and the pictures without one, the counts of EGA-DRIVER.md 2.5 (27
 * tables solid in 0..15, 21 mapping 1..15 to 11h, 14 of them with entry 0 black), and text of style 2 (opaque on
 * EGA only).  No DOS byte is held here.
 *
 * Usage: test_pdos_ega <gamedata> <outdir>
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../present/dos/pdos_assets.h"
#include "../present/dos/pdos_birth.h"
#include "../present/dos/pdos_clock.h"
#include "../present/dos/pdos_compose.h"
#include "../present/dos/pdos_draw.h"
#include "../present/dos/pdos_ega.h"
#include "../present/dos/pdos_glyph.h"
#include "../present/dos/pdos_intro.h"
#include "../present/dos/pdos_pic.h"
#include "../present/dos/pdos_scn_custom.h"
#include "../present/dos/pdos_seq.h"
#include "../present/dos/pdos_text.h"
#include "../present/dos/pdos_tl.h"
#include "../present/dos/pdos_ui.h"
#include "headless/host_headless.h"
#include "pdos_check.h"

static const uint8_t EGA6[16][3] = {                    /* the 16 standard EGA colours, 6-bit (PC fact) */
    {0, 0, 0},    {0, 0, 42},   {0, 42, 0},   {0, 42, 42}, {42, 0, 0},   {42, 0, 42},
    {42, 21, 0},  {42, 42, 42}, {21, 21, 21}, {21, 21, 63}, {21, 63, 21}, {21, 63, 63},
    {63, 21, 21}, {63, 21, 63}, {63, 63, 21}, {63, 63, 63}};

static uint8_t g_px[PDOS_PIC_MAX_PX];

static void test_registers(void)
{
    uint8_t reg[PDOS_EGA_REGS], rgb[3];
    static PdosDac d;
    int i, ok = 1;
    for (i = 0; i < 8; i++) {
        ok &= pdos_ega_reg((uint8_t)i) == i && pdos_ega_reg((uint8_t)(i + 8)) == 0x10 + i;
    }
    CHECK(ok, "the register format: 0..7 kept, 8..15 to 10h..17h");
    CHECK(pdos_ega_reg(0x35u) == 5u && pdos_ega_reg(0xFFu) == 0x17u, "the register format ignores the high nibble");
    pdos_ega_regs_bios(reg);
    ok = reg[PDOS_EGA_COLOURS] == 0u;
    for (i = 0; i < PDOS_EGA_COLOURS; i++) {
        pdos_ega_rgb6(reg[i], rgb);
        ok &= memcmp(rgb, EGA6[i], 3u) == 0;
    }
    CHECK(ok, "the BIOS's registers show the 16 standard EGA colours (6 brown), the overscan 0");
    pdos_ega_rgb6(0x16u, rgb);
    CHECK(rgb[0] == 63u && rgb[1] == 63u && rgb[2] == 21u, "intensity with red and green is yellow, not brown");
    {
        uint8_t map[PDOS_EGA_REGS];
        for (i = 0; i < PDOS_EGA_REGS; i++) {
            map[i] = (uint8_t)(15 - (i & 15));
        }
        pdos_ega_regs_map(reg, map);
        CHECK(reg[0] == 0x17u && reg[15] == 0u && reg[16] == 0x17u && reg[7] == 0x10u,
              "E#27: every byte of the map converted, the overscan last");
    }
    memset(&d, 0x3F, sizeof d.v);
    d.gen = 7u;
    pdos_ega_regs_bios(reg);
    reg[5] = 0u;
    pdos_ega_dac(&d, reg);
    ok = d.gen == 8u && d.v[5][0] == 0u && d.v[5][1] == 0u && d.v[5][2] == 0u && memcmp(d.v[6], EGA6[6], 3u) == 0;
    for (i = 16; i < 256; i++) {
        ok &= d.v[i][0] == 0u && d.v[i][1] == 0u && d.v[i][2] == 0u;
    }
    CHECK(ok, "the EGA page's DAC: the registers' colours in 0..15, black above, gen bumped");
}

static PdosPic make_e0(uint8_t first, uint8_t last, const uint8_t *b, uint16_t n)
{
    PdosPic p;
    memset(&p, 0, sizeof p);
    p.has_e0 = 1u;
    p.e0_first = first;
    p.e0_last = last;
    p.e0_n = n;
    memcpy(p.e0, b, n);
    return p;
}

static void test_table(void)
{
    static PdosEgaTable t;
    static const uint8_t b1[3] = {0x12u, 0x34u, 0xABu};
    static const uint8_t b2[2] = {0x9Fu, 0x0Cu};
    PdosPic p;
    pdos_ega_table_init(&t);
    CHECK(!t.on && t.pair[255][1] == 0u, "the file's table: the flag clear, the pairs 0");
    CHECK(pdos_ega_row(&t, 0x37u, 0, 0) == 7u && pdos_ega_row(&t, 16u, 1, 0) == 0u &&
          pdos_ega_sprite(&t, 0xFEu, 0, 0) == 14u, "flag clear: rows and sprites take c AND 0Fh");
    p = make_e0(10u, 12u, b1, 3u);
    pdos_ega_table_load(&t, &p);
    CHECK(t.on && t.pair[10][0] == 1u && t.pair[10][1] == 2u && t.pair[12][0] == 10u && t.pair[12][1] == 11u &&
          t.pair[9][0] == 0u && t.pair[13][1] == 0u, "an E0 chunk: the flag set, entries 10..12 high and low");
    CHECK(pdos_ega_row(&t, 11u, 4, 2) == 3u && pdos_ega_row(&t, 11u, 4, 3) == 4u &&
          pdos_ega_row(&t, 11u, 5, 3) == 3u, "a row: the high nibble at even x + y, the low at odd");
    CHECK(pdos_ega_sprite(&t, 11u, 0, 0) == 4u && pdos_ega_sprite(&t, 11u, 1, 0) == 3u,
          "a sprite: the opposite phase (the high nibble at odd i + r)");
    CHECK(pdos_ega_plain(0xABu) == 11u, "pixels, lines and text: the low nibble, whatever the table");
    p = make_e0(11u, 12u, b2, 2u);
    pdos_ega_table_load(&t, &p);
    CHECK(t.pair[10][0] == 1u && t.pair[11][0] == 9u && t.pair[11][1] == 15u && t.pair[12][1] == 12u,
          "a second picture replaces its entries only; entry 10 keeps the first picture's pair");
    memset(&p, 0, sizeof p);
    pdos_ega_table_load(&t, &p);
    CHECK(!t.on && t.pair[11][0] == 9u, "a picture without E0: the flag cleared, the pairs kept");
    CHECK(pdos_ega_row(&t, 11u, 0, 0) == 11u, "and its rows take c AND 0Fh again");
    p = make_e0(0u, 0u, b1, 0u);
    pdos_ega_table_load(&t, &p);
    CHECK(t.on && t.pair[11][0] == 9u && t.pair[0][0] == 0u, "a length word of 0: the flag alone");
    p = make_e0(11u, 12u, b1, 2u);
    p.e0_bad = 1u;
    pdos_ega_table_load(&t, &p);
    CHECK(!t.on && t.pair[11][0] == 9u, "a malformed chunk: the clear only");
    pdos_ega_table_load(&t, NULL);
    CHECK(!t.on, "no picture: the clear");
}

static void test_fill(void)
{
    uint8_t hi = 0u, lo = 0u;
    CHECK(pdos_ega_fill(0x80u, &hi, &lo) == 1 && hi == 2u && lo == 3u, "fill 80h: the checkerboard 2/3");
    CHECK(pdos_ega_fill(0xFFu, &hi, &lo) == 1 && hi == 15u && lo == 14u, "fill FFh: the checkerboard F/E");
    CHECK(pdos_ega_fill(0x0Cu, &hi, &lo) == 0 && hi == 12u && lo == 12u, "fill 0Ch: solid");
    CHECK(pdos_ega_fill(0x37u, &hi, &lo) == 0 && hi == 7u && lo == 7u, "fill 37h: its low nibble");
    CHECK(pdos_ega_fill(0x81u, &hi, &lo) == 0 && hi == 1u, "fill 81h: not in the list, its low nibble");
    CHECK(pdos_ega_dither(2u, 3u, 0, 0u) == 2u && pdos_ega_dither(2u, 3u, 1, 0u) == 3u &&
          pdos_ega_dither(2u, 3u, 0, 1u) == 3u && pdos_ega_dither(2u, 3u, 7, 1u) == 2u,
          "the fill's dither: the high colour where x + phase is even");
}

/* a palette file: the chunks, then X0 with width and height 0 */
static uint32_t pal_file(uint8_t *f, const uint8_t *chunks, uint32_t n)
{
    static const uint8_t x0[8] = {'X', '0', 4u, 0u, 0u, 0u, 0u, 0u};
    memcpy(f, chunks, n);
    memcpy(f + n, x0, sizeof x0);
    return n + (uint32_t)sizeof x0;
}

static void test_decoder(void)
{
    uint8_t f[64];
    PdosPic p;
    uint32_t n;
    int r;
    static const uint8_t good[] = {'E', '0', 6u, 0u, 20u, 22u, 0x12u, 0x34u, 0x56u, 0u};
    static const uint8_t odd[] = {'E', '0', 5u, 0u, 20u, 22u, 0x12u, 0x34u};
    static const uint8_t back[] = {'E', '0', 6u, 0u, 22u, 20u, 0x12u, 0x34u, 0x56u, 0u};
    static const uint8_t zero[] = {'E', '0', 0u, 0u};
    static const uint8_t one[] = {'E', '0', 1u, 0u};
    static const uint8_t twice[] = {'E', '0', 4u, 0u, 1u, 1u, 0x77u, 0u, 'E', '0', 4u, 0u, 2u, 2u, 0x88u, 0u};
    static const uint8_t both[] = {'M', '0', 6u, 0u, 3u, 3u, 1u, 2u, 3u, 0u, 'E', '0', 4u, 0u, 0u, 0u, 0x5Au, 0u};
    n = pal_file(f, good, sizeof good);
    r = pdos_pic_decode(f, n, &p, g_px);
    CHECK(r == PDOS_D_OK && p.has_e0 && !p.e0_bad && p.e0_first == 20u && p.e0_last == 22u && p.e0_n == 3u &&
          p.e0[0] == 0x12u && p.e0[2] == 0x56u, "E0 20..22: three entries read (%d)", r);
    n = pal_file(f, odd, sizeof odd);
    r = pdos_pic_decode(f, n, &p, g_px);
    CHECK(r == PDOS_D_OK && p.has_e0 && p.e0_bad,
          "E0 with an odd length (an entry DOS would read past the copy): e0_bad, the file still decoded (%d)", r);
    n = pal_file(f, back, sizeof back);
    r = pdos_pic_decode(f, n, &p, g_px);
    CHECK(r == PDOS_D_OK && p.e0_bad, "E0 22..20: e0_bad (%d)", r);
    n = pal_file(f, zero, sizeof zero);
    r = pdos_pic_decode(f, n, &p, g_px);
    CHECK(r == PDOS_D_OK && p.has_e0 && !p.e0_bad && p.e0_n == 0u, "E0 of length 0: the flag alone (%d)", r);
    n = pal_file(f, one, sizeof one);
    r = pdos_pic_decode(f, n, &p, g_px);
    CHECK(r == PDOS_D_OK && p.e0_bad, "E0 of length 1 (no first and last): e0_bad (%d)", r);
    n = pal_file(f, twice, sizeof twice);
    r = pdos_pic_decode(f, n, &p, g_px);
    CHECK(r == PDOS_D_OK && p.e0_bad && p.e0[0] == 0x77u, "two E0 chunks: e0_bad, the first kept (%d)", r);
    n = pal_file(f, both, sizeof both);
    r = pdos_pic_decode(f, n, &p, g_px);
    CHECK(r == PDOS_D_OK && p.has_m0 && p.m0_first == 3u && p.m0[2] == 3u && p.has_e0 && p.e0_n == 1u &&
          p.e0[0] == 0x5Au, "M0 and E0: both read, M0 as before (%d)", r);
    n = pal_file(f, good, 0u);
    r = pdos_pic_decode(f, n, &p, g_px);
    CHECK(r == PDOS_D_OK && !p.has_e0 && !p.e0_bad && p.e0_n == 0u, "no E0: nothing set (%d)", r);
}

/* the machine's EGA state at start-up and after a reset */
static void test_machine(void)
{
    static PdosMach m;
    uint8_t bios[PDOS_EGA_REGS];
    pdos_ega_regs_bios(bios);
    pdos_mach_init(&m);
    CHECK(m.vga == 1u && !m.ega_table.on && m.ega_table.pair[77][0] == 0u && m.shown == 0u &&
          memcmp(m.ega_reg, bios, sizeof bios) == 0, "a new machine: VGA, the EGA table clear, the BIOS's registers");
    m.ega_table.on = 1u;
    m.ega_table.pair[77][0] = 9u;
    m.ega_reg[5] = 0u;
    m.shown = 3u;
    pdos_mach_reset(&m);
    CHECK(!m.ega_table.on && m.ega_table.pair[77][0] == 0u && m.shown == 0u && memcmp(m.ega_reg, bios, sizeof bios) == 0,
          "a reset machine: the same EGA state");
    pdos_mach_free(&m);
}

/* OPT-GFX-EGA-05: a surface outside a machine that DOS draws on (a DOS shadow, drv) draws by the program's driver,
 * the A machine's (pdos_mach_set_driver from the composer) */
static void test_drv(void)
{
    PdosSurf s;
    PdosPort p;
    pdos_compose_reset();
    pdos_surf_init(&s, 32, 8, 0);
    s.drv = 1u;
    pdos_port_init(&p, &s, 1);
    pdos_fill_rect(&p, 0, 0, 32, 8, 0x2Cu);
    CHECK(pdos_surf_ega(&s) == NULL && s.px[0] == 0x2Cu, "VGA: a drv surface draws by MGRAPHIC's rules");
    pdos_ega_select(1);
    pdos_fill_rect(&p, 0, 0, 32, 8, 0x2Cu);
    pdos_pixel(&p, 3, 3, 0xFDu);
    CHECK(pdos_surf_ega(&s) == pdos_ma() && s.px[0] == 0x0Cu && s.px[7 * 32 + 31] == 0x0Cu && s.px[3 * 32 + 3] == 0x0Du,
          "EGA: by EGRAPHIC's rules, the A machine's driver (E#39's solid colour and E#38's pixel, their low nibbles)");
    s.drv = 0u;
    CHECK(pdos_surf_ega(&s) == NULL, "EGA: a surface without the flag stays MGRAPHIC's");
    s.drv = 1u;
    pdos_surf_resize(&s, 16, 4);
    CHECK(s.drv == 1u && pdos_surf_ega(&s) == pdos_ma(), "a resize keeps the flag");
    pdos_ega_select(0);
    CHECK(pdos_surf_ega(&s) == NULL, "VGA again");
    pdos_surf_free(&s);
}

static uint8_t px(const PdosMach *m, int page, int x, int y)
{
    return m->page[page].px[y * PDOS_SCR_W + x];
}

/* the drawing primitives on an EGA machine (OPT-GFX-EGA-03; EGA-DRIVER.md 4.1..4.10), and the same calls on VGA */
static void test_draw(void)
{
    static PdosMach m;
    static uint8_t row[32];
    static const uint8_t b[2] = {0x12u, 0x34u};
    static const uint8_t spx[4] = {16u, 0x23u, 0u, 5u};
    PdosShape sh;
    PdosPic pic;
    PdosDissolve d;
    PdosPort *p0;
    int i, ok;
    pdos_mach_init(&m);
    p0 = pdos_mach_port(&m, 0);
    CHECK(pdos_surf_ega(&m.page[0]) == NULL, "a VGA machine's page is not an EGA surface");
    pdos_pixel(p0, 1, 1, 0x37u);
    CHECK(px(&m, 0, 1, 1) == 0x37u, "VGA: a pixel keeps its index");
    pdos_ega_mode(&m, 1);
    CHECK(pdos_surf_ega(&m.page[2]) == &m && m.vga == 0u && m.dac.v[5][0] == 42u && m.dac.v[1][2] == 42u &&
          m.dac.v[16][0] == 0u, "EGA mode: the pages are EGA surfaces, the DAC the registers' colours");
    pdos_pixel(p0, 2, 1, 0x37u);
    pdos_line(p0, 5, 10, 0, 13, 0x1Cu);
    CHECK(px(&m, 0, 2, 1) == 7u, "EGA: a pixel takes the low nibble (E#38)");
    ok = 1;
    {
        static const int lx[6] = {0, 1, 2, 3, 4, 5}, ly[6] = {13, 12, 12, 11, 11, 10};
        for (i = 0; i < 6; i++) {
            ok &= px(&m, 0, lx[i], ly[i]) == 12u;
        }
    }
    CHECK(ok, "EGA: a line ordered by x, y stepping up, its low nibble (E#42)");
    pdos_fill_rect(p0, 10, 20, 4, 3, 0x80u);
    CHECK(px(&m, 0, 10, 20) == 2u && px(&m, 0, 11, 20) == 3u && px(&m, 0, 10, 21) == 3u && px(&m, 0, 11, 21) == 2u &&
          px(&m, 0, 13, 22) == 3u, "EGA: fill 80h is the 2/3 checkerboard, 2 at even x + y (E#39)");
    pdos_fill_rect(p0, 10, 31, 2, 1, 0xFFu);
    CHECK(px(&m, 0, 10, 31) == 14u && px(&m, 0, 11, 31) == 15u, "EGA: fill FFh from an odd row: the phase from the row");
    pdos_fill_rect(p0, 20, 20, 2, 2, 0x5Au);
    CHECK(px(&m, 0, 20, 20) == 10u && px(&m, 0, 21, 21) == 10u, "EGA: fill 5Ah solid, its low nibble");
    pdos_recolour(p0, 20, 20, 2, 2, 0x1Au, 0x0Bu);
    CHECK(px(&m, 0, 20, 20) == 11u && px(&m, 0, 21, 21) == 11u, "EGA: the recolour compares old's low nibble (E#3)");
    memset(&pic, 0, sizeof pic);
    pic.has_e0 = 1u;
    pic.e0_first = 40u;
    pic.e0_last = 41u;
    pic.e0_n = 2u;
    memcpy(pic.e0, b, 2u);
    pdos_ega_chunks(&m, &pic);
    memset(row, 40, sizeof row);
    memset(m.page[1].px, 9, PDOS_PAGE_BYTES);
    row[1] = 41u;
    row[16] = 0x27u;
    pdos_write_row(&m.page[1], 5, 7, row, 3u);
    CHECK(px(&m, 1, 0, 7) == 2u && px(&m, 1, 1, 7) == 3u && px(&m, 1, 2, 7) == 2u && px(&m, 1, 15, 7) == 1u &&
          px(&m, 1, 16, 7) == 9u, "EGA: a row from x AND ~7, 16 pixels for a count of 3, through the table (E#19)");
    pdos_write_row(&m.page[1], 0, 8, row, 17u);
    CHECK(px(&m, 1, 16, 8) == 0u && px(&m, 1, 31, 8) == 2u && px(&m, 1, 32, 8) == 9u,
          "EGA: a count of 17 writes 32 pixels; an index the table does not set takes its pair, 0 and 0");
    sh.w = 4u;
    sh.h = 1u;
    sh.px = spx;
    memset(m.page[2].px, 9, PDOS_PAGE_BYTES);
    pdos_sprite(pdos_mach_port(&m, 2), 0, 0, &sh);
    CHECK(px(&m, 2, 0, 0) == 9u && px(&m, 2, 1, 0) == 3u && px(&m, 2, 2, 0) == 9u && px(&m, 2, 3, 0) == 5u,
          "EGA: a sprite's index 16 is EGA colour 0, transparent; 23h draws 3");
    pdos_clear_page(&m, 3, 0x1Du);
    CHECK(px(&m, 3, 100, 100) == 13u, "EGA: ClearPage with the low nibble (E#5)");
    m.page[0].px[0] = 1u;
    pdos_show_page(&m, 3);
    CHECK(m.shown == 3u && px(&m, 0, 0, 0) == 1u, "EGA: ShowPage(3) flips, page 0 kept (E#31)");
    pdos_show_page(&m, 0);
    CHECK(m.shown == 0u, "EGA: ShowPage(0) flips back");
    pdos_show_page(&m, 3);
    pdos_dissolve_start(&d, 1, 0u);
    (void)pdos_dissolve_frame(&d, &m);
    CHECK(px(&m, 3, 0, 7) == 2u && px(&m, 0, 0, 7) == 0u, "EGA: the dissolve copies into the shown page 3 (E#10)");
    pdos_dissolve_start(&d, 3, 0u);
    CHECK(pdos_dissolve_frame(&d, &m) == 1 && px(&m, 3, 100, 100) == 9u,
          "EGA: a dissolve of the shown page does nothing");
    pdos_ega_mode(&m, 0);
    CHECK(pdos_surf_ega(&m.page[0]) == NULL && m.vga == 1u, "back on VGA");
    pdos_show_page(&m, 2);
    CHECK(px(&m, 0, 0, 0) == 9u, "VGA: ShowPage(2) copies into page 0");
    pdos_mach_free(&m);
}

/* ---- the scenes on EGA (OPT-GFX-EGA-03; EGA-BRANCHES.md 1..4), on the real store ------------------------------ */
#define SLOG_MAX 40000
typedef struct SLog {
    int n;
    int over;
    PdosLogStep s[SLOG_MAX];
} SLog;
static SLog g_elog, g_vlog;

static void slog_sink(void *ctx, const PdosLogStep *st)
{
    SLog *l = (SLog *)ctx;
    if (l->n < SLOG_MAX) {
        l->s[l->n++] = *st;
    } else {
        l->over = 1;
    }
}

static int slog_count(const SLog *l, const char *op)
{
    int i, n = 0;
    for (i = 0; i < l->n; i++) {
        n += strcmp(l->s[i].op, op) == 0;
    }
    return n;
}

static const PdosLogStep *slog_find(const SLog *l, const char *op, int nth)
{
    int i;
    for (i = 0; i < l->n; i++) {
        if (strcmp(l->s[i].op, op) == 0 && nth-- == 0) {
            return &l->s[i];
        }
    }
    return NULL;
}

/* the pixels of the four pages that are not EGA colours (16 and above) */
static uint32_t not_ega(const PdosMach *m)
{
    uint32_t bad = 0u, i;
    int k;
    for (k = 0; k < PDOS_PAGES; k++) {
        for (i = 0u; i < PDOS_PAGE_BYTES; i++) {
            bad += m->page[k].px[i] >= PDOS_EGA_COLOURS;
        }
    }
    return bad;
}

static uint64_t at_frame(uint64_t t0, uint32_t k)
{
    PdosGrid g;
    g.t0_us = t0;
    return pdos_frame_us(&g, k);
}

static int page_of(const PdosMach *m, const PdosPort *p)
{
    int i;
    for (i = 0; i < PDOS_PAGES; i++) {
        if (p->s == &m->page[i]) {
            return i;
        }
    }
    return -1;
}

/* EGA-BRANCHES 2: the intro on EGA beside the same intro on VGA */
static void test_intro(void)
{
    static PdosMach mv, me;
    static PdosTl tv, te;
    static PdosTlSession sv, se;
    static PdosIntroCtx cv, ce;
    static uint8_t keep[PDOS_PAGE_BYTES];
    const uint64_t t0 = 1000000u;
    const PdosLogStep *a, *b;
    uint32_t n_txt = 0u, bad = 0u, x, y, f;
    int ok, i;
    pdos_mach_init(&mv);
    pdos_mach_init(&me);
    pdos_ega_mode(&me, 1);
    pdos_tl_session_init(&sv);
    pdos_tl_session_init(&se);
    pdos_intro_bind(&tv, &mv, &sv, &cv);
    pdos_intro_bind(&te, &me, &se, &ce);
    g_elog.n = g_elog.over = 0;
    g_vlog.n = g_vlog.over = 0;
    pdos_tl_set_log(&te, slog_sink, &g_elog);
    pdos_tl_set_log(&tv, slog_sink, &g_vlog);
    pdos_intro_start(&tv, t0);
    pdos_intro_start(&te, t0);
    CHECK(me.ega_reg[5] == 0u && me.dac.v[5][0] == 0u && me.dac.v[5][2] == 0u && me.dac.v[7][0] == 42u &&
              me.dac.v[6][1] == 21u, "EGA intro: O2:020E's map (register 5 black) in the DAC, 7 grey, 6 brown");
    CHECK(slog_count(&g_elog, "cycle_setup") == 1 && slog_count(&g_elog, "cycle_start") == 0 &&
              slog_count(&g_vlog, "cycle_start") == 3,
          "EGA intro: O2:02F4's set-up on both paths, no start on EGA (O2:02FC), three on VGA");
    a = slog_find(&g_elog, "ega_page", 0);
    b = slog_find(&g_elog, "ega_page", 1);
    CHECK(a != NULL && b != NULL && a->arg == 3 && b->arg == 0 && slog_find(&g_elog, "ega_show", 0) != NULL &&
              slog_find(&g_elog, "ega_show", 0)->arg == 3 && slog_find(&g_elog, "ega_show", 1)->arg == 0 &&
              me.shown == 0u && page_of(&me, me.cur) == 0 && me.page[0].px[0] == 0u,
          "EGA intro at t0: column 0 composed on page 3 and shown, column 1 on page 0 and shown; pixel (0, 0) black");
    CHECK(slog_find(&g_vlog, "ega_page", 0) == NULL && slog_find(&g_vlog, "ega_show", 0) == NULL && mv.shown == 0u,
          "VGA intro: no toggle, no flip");
    /* C.6.3: line 1 is on the strip from frame 54 to 299: its three layers on page 1 (O2:0352..03AF) */
    pdos_tl_run(&tv, at_frame(t0, 120u));
    pdos_tl_run(&te, at_frame(t0, 120u));
    for (y = 176u; y < 200u; y++) {
        for (x = 0u; x < PDOS_SCR_W; x++) {
            uint8_t v = mv.page[1].px[y * PDOS_SCR_W + x], e = me.page[1].px[y * PDOS_SCR_W + x];
            if (v == 248u || v == 250u || v == 252u) {
                n_txt++;
                bad += e != (v == 252u ? 7u : 15u);
            }
        }
    }
    CHECK(n_txt > 100u && bad == 0u, "EGA credits: the layer at y 184 in 7, those at 182 and 183 in 15, where VGA "
          "draws 252, 248 and 250 (%u text pixels, %u differ)", (unsigned)n_txt, (unsigned)bad);
    CHECK(slog_count(&g_elog, "ega_show") == slog_count(&g_elog, "column_a") &&
              slog_count(&g_elog, "ega_page") == slog_count(&g_elog, "column_a") && not_ega(&me) == 0u,
          "EGA intro to frame 120: one toggle and one flip per column (%d columns); every page holds EGA colours",
          slog_count(&g_elog, "column_a"));
    /* the whole intro to the title */
    pdos_tl_run(&tv, t0 + 90000000u);
    pdos_tl_run(&te, t0 + 90000000u);
    a = slog_find(&g_elog, "title", 0);
    b = slog_find(&g_vlog, "title", 0);
    CHECK(!g_elog.over && pdos_intro_at_title(&te) && pdos_intro_at_title(&tv) && a != NULL && b != NULL &&
              a->frame == b->frame,
          "EGA intro: the title at the same frame as on VGA (%u, %u): the EGA path adds no waits (EGA-BRANCHES 13)",
          a != NULL ? (unsigned)a->frame : 0u, b != NULL ? (unsigned)b->frame : 0u);
    printf("EGA intro: %u credit pixels against VGA's layers, %d flips, the title at frame %u\n", (unsigned)n_txt,
           slog_count(&g_elog, "ega_show"), a != NULL ? (unsigned)a->frame : 0u);
    CHECK(slog_count(&g_elog, "cycle_start") == 0 && slog_count(&g_elog, "cycle_stop") == 0 &&
              slog_count(&g_vlog, "cycle_stop") == 4 && slog_find(&g_elog, "ega_page", 0) != NULL,
          "EGA logo: no slot 4 (O2:0A89), no stops at the end (O2:0B26); VGA stops slots 1..4");
    a = NULL;
    for (i = 0; i < g_elog.n; i++) {
        if (strcmp(g_elog.s[i].op, "ega_page") == 0 && strcmp(g_elog.s[i].dos, "O2:0B4E") == 0) {
            a = &g_elog.s[i];
        }
    }
    CHECK(a != NULL && a->arg == 0 && me.shown == 0u && page_of(&me, me.cur) == 0 &&
              memcmp(me.page[0].px, me.page[1].px, PDOS_PAGE_BYTES) == 0 && not_ega(&me) == 0u,
          "EGA logo end: the port back on page 0 (O2:0B4A), page 1 copied there and shown (O2:0BAB..0BB6)");
    /* an intro stopped in the pan (the core first): the shown page becomes page 0 (pdos_intro_settle) */
    pdos_mach_reset(&me);
    pdos_ega_mode(&me, 1);
    pdos_tl_session_init(&se);
    pdos_intro_bind(&te, &me, &se, &ce);
    pdos_intro_start(&te, t0);
    ok = 0;
    for (f = 1u; f < 40u && !ok; f++) {
        pdos_tl_run(&te, at_frame(t0, f));
        ok = me.shown == 3u;
    }
    if (ok) {
        memcpy(keep, me.page[3].px, sizeof keep);
        pdos_tl_finish(&te, at_frame(t0, f));
        pdos_intro_settle(&te);
    }
    CHECK(ok && me.shown == 0u && page_of(&me, me.cur) == 0 && memcmp(me.page[0].px, keep, sizeof keep) == 0,
          "EGA intro finished while page 3 is shown (frame %u): page 3's screen copied to page 0, page 0 shown and "
          "drawn on", (unsigned)f);
    pdos_mach_free(&mv);
    pdos_mach_free(&me);
}

/* OPT-GFX-EGA-07: the intro skipped in the pan, at the EGA driver's 60 Hz: the logo's dissolve (G#10(1, 20),
 * 146 frames) brings the title as many frames after the key as on VGA */
static void test_intro_skip(void)
{
    static PdosMach mv, me;
    static PdosTl tv, te;
    static PdosTlSession sv, se;
    static PdosIntroCtx cv, ce;
    const uint64_t t0 = 1000000u;
    uint32_t f, fv = 0u, fe = 0u;
    pdos_set_frame_clk(PDOS_FRAME_CLK_EGA);
    pdos_mach_init(&mv);
    pdos_mach_init(&me);
    pdos_ega_mode(&me, 1);
    pdos_tl_session_init(&sv);
    pdos_tl_session_init(&se);
    pdos_intro_bind(&tv, &mv, &sv, &cv);
    pdos_intro_bind(&te, &me, &se, &ce);
    pdos_intro_start(&tv, t0);
    pdos_intro_start(&te, t0);
    pdos_tl_run(&tv, at_frame(t0, 150u));
    pdos_tl_run(&te, at_frame(t0, 150u));
    pdos_tl_key(&tv, at_frame(t0, 150u), 0x20);
    pdos_tl_key(&te, at_frame(t0, 150u), 0x20);
    for (f = 151u; f < 2000u && (fv == 0u || fe == 0u); f++) {
        pdos_tl_run(&tv, at_frame(t0, f));
        pdos_tl_run(&te, at_frame(t0, f));
        if (fv == 0u && pdos_intro_at_title(&tv)) {
            fv = f;
        }
        if (fe == 0u && pdos_intro_at_title(&te)) {
            fe = f;
        }
    }
    printf("intro skipped at frame 150: the title at frame %u on VGA, %u on EGA\n", (unsigned)fv, (unsigned)fe);
    CHECK(fv != 0u && fe == fv && fe - 150u < 200u && me.shown == 0u &&
              memcmp(me.page[0].px, me.page[1].px, PDOS_PAGE_BYTES) == 0 && not_ega(&me) == 0u,
          "EGA-07: the intro skipped at frame 150: the title %u frames on, as on VGA (%u)", (unsigned)(fe - 150u),
          (unsigned)(fv - 150u));
    pdos_mach_free(&mv);
    pdos_mach_free(&me);
    pdos_set_frame_clk(PDOS_FRAME_CLK);
}

/* strlen of a STORY.TXT record as fscanf's %[^\n] leaves it */
static uint32_t rec_len(uint32_t i)
{
    uint32_t len = 0u, n = 0u;
    const uint8_t *r = pdos_text_line(PDOS_F_STORY_TXT, i, &len);
    while (r != NULL && n < len && n < 255u && r[n] != 0u) {
        n++;
    }
    return n;
}

/* EGA-BRANCHES 3: Birth on EGA, the whole story and the post-Birth steps */
static void test_birth(void)
{
    static PdosMach m;
    static PdosTl tl;
    static PdosTlSession ses;
    static PdosBirthCtx bc;
    PdosDac want;
    const uint64_t t0 = 1000000u;
    const PdosLogStep *st, *pic, *po, *pc;
    uint32_t i, nrec = pdos_text_count(PDOS_F_STORY_TXT), npic = 0u, f1 = 0u;
    int bad = 0, n;
    for (i = 0u; i < nrec; i++) {
        npic += rec_len(i) <= 3u;
    }
    pdos_mach_init(&m);
    pdos_ega_mode(&m, 1);
    pdos_ega_root_map(&m);
    pdos_tl_session_init(&ses);
    memset(&bc, 0, sizeof bc);
    bc.world_done = 1u;
    pdos_birth_bind(&tl, &m, &ses, &bc);
    g_elog.n = g_elog.over = 0;
    pdos_tl_set_log(&tl, slog_sink, &g_elog);
    pdos_birth_start(&tl, t0);
    pdos_tl_run(&tl, t0 + 1200000000u);
    n = slog_count(&g_elog, "show_picture");
    for (i = 0u; (int)i < n; i++) {
        st = slog_find(&g_elog, "show_picture", (int)i);
        pic = slog_find(&g_elog, "picture", (int)i);
        bad += st == NULL || pic == NULL || st->frame != pic->frame || st->arg != pic->arg;
        if (i == 0u && st != NULL) {
            f1 = st->frame;
        }
    }
    CHECK(!g_elog.over && npic > 0u && n == (int)npic && bad == 0,
          "EGA Birth: each of the %u picture events shows its picture at its own instant (no fade out, O7:1A2E)",
          (unsigned)npic);
    st = slog_find(&g_elog, "post", 0);
    printf("EGA Birth: %u picture events, the first shown at frame %u, the post-Birth steps at frame %u\n",
           (unsigned)npic, (unsigned)f1, st != NULL ? (unsigned)st->frame : 0u);
    CHECK(slog_count(&g_elog, "fade") == 0 && slog_count(&g_elog, "cycle_start") == 0 &&
              slog_count(&g_elog, "cycle_stop") == 0,
          "EGA Birth: no fade, no slot started or stopped (O7:19FA, 1A66, 1B99; R:01A8:081B)");
    po = slog_find(&g_elog, "post", 0);
    pc = slog_find(&g_elog, "post_clear", 0);
    CHECK(pdos_birth_at_setup(&tl) && po != NULL && pc != NULL && po->frame == pc->frame && not_ega(&m) == 0u,
          "EGA post-Birth: the clear at the post's own frame (no fade, R:01A8:081B); every page holds EGA colours");
    pdos_ega_dac(&want, m.ega_reg);
    CHECK(m.ega_reg[5] == 0u && memcmp(&m.dac.v, &want.v, sizeof want.v) == 0,
          "EGA Birth: the DAC is the registers' colours throughout (no palette load, fade or cycle reached it)");
    /* the first picture event again, to its instant */
    pdos_mach_reset(&m);
    pdos_ega_mode(&m, 1);
    pdos_tl_session_init(&ses);
    pdos_birth_bind(&tl, &m, &ses, &bc);
    pdos_tl_set_log(&tl, NULL, NULL);
    pdos_birth_start(&tl, t0);
    pdos_tl_run(&tl, at_frame(t0, f1));
    CHECK(f1 > 0u && tl.v.birth.text == PDOS_BIRTH_TEXT_DICT && pdos_birth_pictured(&tl) &&
              memcmp(m.page[0].px, m.page[2].px, PDOS_PAGE_BYTES) == 0 && not_ega(&m) == 0u,
          "EGA Birth at frame %u: picture 1 on page 0 as loaded into page 2 through its E0 table, BA06 the decoder's "
          "dictionary", (unsigned)f1);
    pdos_mach_free(&m);
}

static int cquery(uint16_t dlg, PdosCustomCore *out)
{
    (void)dlg;
    memset(out, 0, sizeof *out);
    return 1;
}

/* EGA-BRANCHES 1 (R:01A8:05A6), on the sequencer's machine, and the composer's shown page */
static void test_custom_compose(void)
{
    static PdosTlSession ses;
    PdosMach *mn;
    PdosCore c;
    const uint8_t *px = NULL;
    uint8_t rgb[768];
    int32_t w = 0, h = 0;
    int k;
    const uint64_t t = 1000000u;
    pdos_compose_reset();
    mn = pdos_mn();
    pdos_ega_mode(mn, 1);
    memset(mn->page[3].px, 12, PDOS_PAGE_BYTES);
    pdos_show_page(mn, 3);
    k = pdos_compose_indexed(&px, &w, &h, rgb);
    CHECK(k == 1 && px == mn->page[3].px && rgb[3 * 7] == 170u && rgb[3 * 6] == 170u && rgb[3 * 6 + 1] == 85u &&
              rgb[3 * 5 + 1] == 0u && rgb[3 * 16] == 0u,
          "EGA: the composer shows the CRT controller's page 3 through the BIOS's EGA colours (7 grey, 6 brown) "
          "(%d, page %d)", k, px == mn->page[3].px ? 3 : px == mn->page[0].px ? 0 : -1);
    pdos_ega_mode(mn, 0);
    CHECK(pdos_compose_indexed(&px, &w, &h, rgb) == 1 && px == mn->page[0].px && mn->shown == 0u,
          "back on VGA: page 0 shown");
    pdos_compose_reset();
    mn = pdos_mn();
    pdos_ega_mode(mn, 1);
    pdos_tl_session_init(&ses);
    g_elog.n = g_elog.over = 0;
    pdos_custom_set_log(slog_sink, &g_elog);
    pdos_custom_set_query(cquery);
    pdos_custom_reset(&ses);
    memset(&c, 0, sizeof c);
    c.scene = PDOS_CS_CUSTOM;
    c.dlg_custom = 0x0400u;
    pdos_custom_enter(t);
    pdos_custom_open(&c, t);
    k = memcmp(mn->page[1].px, mn->page[0].px, PDOS_PAGE_BYTES) == 0;   /* R:01A8:0611 at the open's instant */
    pdos_custom_run(t);
    CHECK(slog_count(&g_elog, "fade") == 0 && slog_find(&g_elog, "custom_pic", 0) != NULL &&
              slog_find(&g_elog, "custom_pic", 0)->frame == 0u && pdos_custom_phase() == PDOS_CU_ASK && k &&
              not_ega(mn) == 0u,
          "EGA Customize World: no fade, CUSTOM.PIC through its E0 table at once, then the first question (%d fades, "
          "phase %d, %u not EGA)", slog_count(&g_elog, "fade"), pdos_custom_phase(), (unsigned)not_ega(mn));
    pdos_custom_set_query(NULL);
    pdos_custom_set_log(NULL, NULL);
    pdos_custom_reset(&ses);
    pdos_compose_reset();
}

/* EGA-BRANCHES 4 (R:1D05:034E): the chosen row recoloured on EGA only */
static void test_confirm(void)
{
    static PdosMach m;
    PdosMenuBox b;
    PdosPort *p;
    memset(&b, 0, sizeof b);
    b.x = 100;
    b.y = 40;
    b.w = 60;
    b.h = 8;
    b.first_item = 1;
    b.hdr = 15u;
    pdos_mach_init(&m);
    p = pdos_mach_port(&m, 0);
    memset(m.page[0].px, 11, PDOS_PAGE_BYTES);
    pdos_menubox_confirm(&m, p, &b, 2, 0);
    CHECK(m.page[0].px[(40 + 4 + 3 * 8) * PDOS_SCR_W + 103] == 11u, "VGA: no recolour after a choice");
    pdos_ega_mode(&m, 1);
    pdos_menubox_confirm(&m, p, &b, 2, 1);
    CHECK(m.page[0].px[(40 + 4 + 3 * 8) * PDOS_SCR_W + 103] == 11u, "EGA with the help flag: 11 to 11");
    pdos_menubox_confirm(&m, p, &b, 2, 0);
    CHECK(m.page[0].px[(40 + 4 + 3 * 8) * PDOS_SCR_W + 103] == 15u &&
              m.page[0].px[(40 + 4 + 3 * 8) * PDOS_SCR_W + 103 + 64] == 15u &&
              m.page[0].px[(40 + 4 + 3 * 8) * PDOS_SCR_W + 103 + 65] == 11u &&
              m.page[0].px[(40 + 4 + 3 * 8 - 1) * PDOS_SCR_W + 103] == 11u &&
              m.page[0].px[(40 + 4 + 4 * 8) * PDOS_SCR_W + 103] == 11u &&
              m.page[0].px[(40 + 4 + 4 * 8 - 1) * PDOS_SCR_W + 103] == 15u,
          "EGA: the chosen item's row (x + 3, y + 4 + (item + first) h, W + 5, h) recoloured 11 -> 15");
    pdos_menubox_confirm(&m, p, &b, -1, 0);
    pdos_mach_free(&m);
}

static void test_scenes(void)
{
    test_intro();
    test_intro_skip();                  /* OPT-GFX-EGA-07 */
    test_birth();
    test_custom_compose();
    test_confirm();
}

static void test_store(const char *dosdir)
{
    char err[300];
    uint8_t reg[PDOS_EGA_REGS], bios[PDOS_EGA_REGS];
    int id, with = 0, full = 0, solid = 0, eleven = 0, eleven0 = 0, i, ok;
    static const char *const none[] = {"SPRITES.PIC", "KINK00.PIC", "KINK03.PIC", "SLAG2.PIC", "SLAM2.PIC",
                                       "TER257.PIC", "SP257.PIC", "MAP.PIC", "KING03.PIC", "TORCH.PIC"};
    size_t k;
    CHECK(pdos_ega_admit(err, sizeof err) == -1 && strstr(err, "DOS EGA needs the DOS game's files") == err,
          "no store: the admission refused (%s)", err);
    if (hh_set_dos_source(dosdir) != 0 || pdos_assets_open() != PDOS_OK) {
        CHECK(0, "the DOS copy %s does not open: %s", dosdir, pdos_assets_message());
        return;
    }
    CHECK(pdos_ega_admit(err, sizeof err) == 0 && err[0] == '\0', "the real store admitted for EGA (%s)", err);
    CHECK(pdos_ega_regs_root(reg) == 0, "the root's map DGROUP:19FE");
    pdos_ega_regs_bios(bios);
    ok = reg[5] == 0u && reg[PDOS_EGA_COLOURS] == 0u;
    for (i = 0; i < PDOS_EGA_COLOURS; i++) {
        ok &= i == 5 || reg[i] == bios[i];
    }
    CHECK(ok, "E#27 with the root's map: the BIOS's registers with register 5 black, the border black");
    for (id = 0; id < PDOS_F_COUNT; id++) {
        const PdosPic *p;
        if (pdos_pins[id].use != PDOS_USE_REQ || (pdos_pins[id].kind != PDOS_K_PIC && pdos_pins[id].kind != PDOS_K_PAL)) {
            continue;
        }
        p = pdos_pic(id);
        if (p == NULL || !p->has_e0) {
            continue;
        }
        with++;
        if (!p->e0_bad && p->e0_first == 0u && p->e0_last == 255u && p->e0_n == 256u) {
            full++;
        }
        ok = 1;
        for (i = 0; i < 16; i++) {
            ok &= p->e0[i] == (uint8_t)(0x11 * i);
        }
        solid += ok;
        ok = 1;
        for (i = 1; i < 16; i++) {
            ok &= p->e0[i] == 0x11u;
        }
        eleven += ok;
        eleven0 += ok && p->e0[0] == 0u;
    }
    CHECK(with == 96 && full == 96, "96 pictures with an E0 chunk, every one over 0..255 (%d, %d)", with, full);
    CHECK(solid == 27 && eleven == 21 && eleven0 == 14,
          "EGA-DRIVER.md 2.5: 27 tables solid in 0..15, 21 mapping 1..15 to 11h, 14 of them 0 to 00h (%d, %d, %d)",
          solid, eleven, eleven0);
    ok = 1;
    for (k = 0u; k < sizeof none / sizeof none[0]; k++) {
        int f = pdos_file_id(none[k]);
        ok &= f >= 0 && pdos_pic(f) != NULL && !pdos_pic(f)->has_e0;
    }
    CHECK(ok, "SPRITES, KINK00, KINK03, SLAG2 and the other six of EGA-DRIVER.md 2.5 have no E0 chunk");
    {
        static PdosEgaTable t;
        const PdosPic *a = pdos_pic(pdos_file_id("BACK0A.PIC"));
        pdos_ega_table_init(&t);
        pdos_ega_table_load(&t, a);
        CHECK(a != NULL && a->has_e0 && t.on && t.pair[200][0] == a->e0[200] >> 4 &&
              t.pair[200][1] == (a->e0[200] & 15u), "BACK0A.PIC's table loaded");
        pdos_ega_table_load(&t, pdos_pic(pdos_file_id("SPRITES.PIC")));
        CHECK(!t.on, "then SPRITES.PIC clears the flag: its terrain draws with c AND 0Fh");
    }
    {
        /* E#21 (EGA-DRIVER 4.5): style 2 is opaque on EGA, transparent on VGA; the background through the ALU */
        static PdosMach m;
        static const uint8_t sp[2] = {' ', 0u};
        PdosPort *p0;
        uint8_t vga_px, ega_px;
        pdos_mach_init(&m);
        p0 = pdos_mach_port(&m, 0);
        memset(m.page[0].px, 9, PDOS_PAGE_BYTES);
        p0->style = 2u;
        p0->bg = 0x24u;
        p0->colour = 0x0Fu;
        (void)pdos_draw_text(p0, 10, 10, sp);
        vga_px = px(&m, 0, 11, 11);
        pdos_ega_mode(&m, 1);
        (void)pdos_draw_text(p0, 10, 10, sp);
        ega_px = px(&m, 0, 11, 11);
        CHECK(vga_px == 9u && ega_px == 4u, "text of style 2: transparent on VGA (%u), opaque on EGA, background 24h as "
              "4 (%u)", vga_px, ega_px);
        pdos_mach_free(&m);
    }
    test_scenes();
    pdos_assets_close();
    (void)hh_set_dos_source(NULL);
}

int main(int argc, char **argv)
{
    long live0;
    char dos[1100];
    char full[1100];
    pdos_compose_reset();                                      /* the sequencer's machines live for the run */
    live0 = hh_live_allocs;
    if (argc < 3) {
        printf("usage: test_pdos_ega <gamedata> <outdir>\n");
        return 2;
    }
    snprintf(dos, sizeof dos, "%s\\..\\dosdata", argv[1]);
    if (_fullpath(full, dos, sizeof full) != NULL) {
        snprintf(dos, sizeof dos, "%s", full);
    }
    test_registers();
    test_table();
    test_fill();
    test_decoder();
    test_machine();
    test_drv();
    test_draw();
    test_store(dos);
    CHECK(hh_live_allocs == live0, "host allocations at the end: %ld", hh_live_allocs - live0);
    return pdos_check_finish("test_pdos_ega");
}
