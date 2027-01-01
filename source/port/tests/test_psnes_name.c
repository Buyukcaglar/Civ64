/*
 * test_psnes_name.c - the SNES graphics' city name page (OPT-GFX-SNES-04, sixth part; docs/snes-graphics-record.md
 * 23): a hand-made state laid out as the setup's NAME template (BG1's map at 5000h, its tiles from 1000h, the
 * heading's entries 120h..129h centred, the quill, the bracket and the caret objects) made the city name page
 * (present/psnes_name.c: the heading moved to column 4, the year and its era, the glyphs of the name and the text,
 * the caret, the quill hidden, the bracket at a cell), the grid's cells and keys, the proposed name's rule, the
 * bridge idle.
 * No byte of the cartridge is in the repository: the image is written here.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../platform/w16/host.h"
#include "../present/psnes_name.h"
#include "../present/psnes_ppu.h"
#include "headless/host_headless.h"
#include "pdos_check.h"

#define ROM_SIZE 0x180000u
#define FONT 0x120000u
#define E(t, p) ((uint16_t)((unsigned)(t) | (unsigned)(p) << 10))
#define MAP 0x5000u
#define CHR 0x1000u

static uint8_t *g_rom;
static PsnesPpu g_tpl, g_p;

/* the font's glyph `code`: its top half's first row (plane 0) the byte v */
static void font_row(unsigned code, uint8_t v)
{
    unsigned top = (code / 16u) * 32u + code % 16u;
    g_rom[FONT + top * 16u] = v;
}

/* BG1's tile t's first row word */
static uint16_t tile_row(unsigned t)
{
    return g_p.vram[CHR + t * 16u];
}

static void make_template(void)
{
    int i;
    psnes_ppu_reset(&g_tpl);
    g_tpl.bgsc[0] = 0x51u;
    g_tpl.bgnba[0] = 0x11u;
    for (i = 0; i < 10; i++) {
        g_tpl.vram[MAP + 2u * 32u + 11u + (unsigned)i] = E(0x120u + (unsigned)i, 1);
        g_tpl.vram[MAP + 3u * 32u + 11u + (unsigned)i] = E(0x130u + (unsigned)i, 1);
    }
    g_tpl.oam[0] = 0xC0u;               /* the quill at the keep arrow */
    g_tpl.oam[1] = 0xB0u;
    for (i = 0; i < 4; i++) {           /* the bracket's corners around it */
        g_tpl.oam[(1 + i) * 4] = (uint8_t)(0xC0 + 8 * (i & 1));
        g_tpl.oam[(1 + i) * 4 + 1] = (uint8_t)(0xAF + 8 * (i >> 1));
    }
    g_tpl.oam[20] = g_tpl.oam[24] = 0x58u;   /* the caret */
    g_tpl.oam[21] = 0x2Fu;
    g_tpl.oam[25] = 0x37u;
    g_tpl.oam[512] = 0x02u;
    g_tpl.oam[513] = 0x14u;             /* objects 5 and 6: X bit 8 set (cleared by the page) */
}

static uint16_t at(int r, int c)
{
    return g_p.vram[MAP + (unsigned)r * 32u + (unsigned)c];
}

static void base(PsnesNameModel *m)
{
    memset(m, 0, sizeof *m);
    m->kind = PSNES_NAME_RENAME;
    strcpy(m->heading, "Rome");
    m->year = -3980;
    m->focus = 1;
    m->cell = PSNES_NAME_KEEP_CELL;
}

static void test_compose(void)
{
    PsnesNameModel m;
    base(&m);
    g_p = g_tpl;
    psnes_name_compose(&g_p, g_rom, ROM_SIZE, &m, 1);
    CHECK(at(2, 4) == E(0x120u, 1) && at(3, 4) == E(0x130u, 1) && at(2, 13) == E(0x129u, 1) &&
              at(3, 13) == E(0x139u, 1),
          "the heading's tiles from column 4 (the dump: 1201h over 1301h ..)");
    CHECK(at(2, 14) == 0u && at(3, 19) == 0u && at(2, 3) == 0u, "the template's centred heading cleared");
    CHECK(at(2, 20) == E(0x023u, 2) && at(3, 20) == E(0x033u, 2) && at(3, 21) == E(0x039u, 2) &&
              at(2, 22) == E(0x028u, 2) && at(3, 23) == E(0x030u, 2),
          "3980 at columns 20..23 (020h + d over 030h + d, palette 2)");
    CHECK(at(3, 25) == E(0x02Au, 2) && at(3, 26) == E(0x02Bu, 2) && at(2, 25) == 0u, "BC at row 3, columns 25, 26");
    CHECK(tile_row(0x120u) == 0x0081u && tile_row(0x121u) == 0x0042u && tile_row(0x124u) == 0u &&
              tile_row(0x100u) == 0u,
          "the city's name in the font (R, o), the rest and the empty text blank");
    CHECK(g_p.oam[1] == 0xF0u, "the quill hidden");
    CHECK(g_p.oam[4] == 0xC0u && g_p.oam[5] == 0xAFu && g_p.oam[16] == 0xC8u && g_p.oam[17] == 0xB7u,
          "the bracket at the keep arrow (the dump's places)");
    CHECK(g_p.oam[20] == 88u && g_p.oam[21] == 0x2Fu && g_p.oam[25] == 0x37u && (g_p.oam[513] & 0x14u) == 0u,
          "the caret at the box's first cell, shown");

    m.year = 1500;
    strcpy(m.edit, "Ab");
    m.caret = 2;
    m.cell = 0;
    g_p = g_tpl;
    psnes_name_compose(&g_p, g_rom, ROM_SIZE, &m, 1);
    CHECK(at(3, 25) == E(0x03Au, 2) && at(3, 26) == E(0x03Bu, 2) && at(3, 20) == E(0x031u, 2),
          "1500 AD: the era's AD tiles");
    CHECK(tile_row(0x100u) == 0x0018u && tile_row(0x101u) == 0x0024u && tile_row(0x102u) == 0u,
          "the text's glyphs (A, b)");
    CHECK(g_p.oam[20] == 104u && g_p.oam[24] == 104u, "the caret after two characters");
    CHECK(g_p.oam[4] == 32u && g_p.oam[5] == 95u && g_p.oam[12] == 32u && g_p.oam[13] == 103u,
          "the bracket at the cell A (the dump after typing)");

    m.year = -500;
    strcpy(m.edit, "ABCDEFGHIJKLMNO");
    m.caret = 15;
    m.focus = 0;
    g_p = g_tpl;
    psnes_name_compose(&g_p, g_rom, ROM_SIZE, &m, 1);
    CHECK(at(2, 20) == 0u && at(3, 21) == E(0x035u, 2) && at(3, 23) == E(0x030u, 2), "500 BC to column 23");
    CHECK(g_p.oam[20] == 160u && g_p.oam[21] == 0xF0u && tile_row(0x100u) == 0u,
          "a long text: its last ten up to the caret (G first, no glyph), the caret hidden without the focus");
    m.focus = 1;
    g_p = g_tpl;
    psnes_name_compose(&g_p, g_rom, ROM_SIZE, &m, 0);
    CHECK(g_p.oam[21] == 0xF0u && g_p.oam[25] == 0xF0u, "the caret's blink off");
    g_p = g_tpl;
    psnes_name_compose(&g_p, g_rom, 0x1000u, &m, 1);
    CHECK(tile_row(0x120u) == 0u && at(2, 4) == E(0x120u, 1), "a short image: no glyphs, the map still made");
}

static void test_grid(void)
{
    CHECK(psnes_name_cell(32, 95) == 0 && psnes_name_cell(47, 110) == 0 && psnes_name_cell(48, 95) == 1 &&
              psnes_name_cell(223, 190) == 71,
          "the cells: 16 x 16 from (32, 96) of the page (the frame's line 95)");
    CHECK(psnes_name_cell(31, 100) == -1 && psnes_name_cell(224, 100) == -1 && psnes_name_cell(100, 94) == -1 &&
              psnes_name_cell(100, 191) == -1,
          "outside the grid: none");
    CHECK(psnes_name_key(0) == 'A' && psnes_name_key(11) == 'L' && psnes_name_key(24) == 'Y' &&
              psnes_name_key(26) == 'a' && psnes_name_key(47) == 'v' && psnes_name_key(48) == 'w',
          "the letters (C2:4574's rows)");
    CHECK(psnes_name_key(52) == '.' && psnes_name_key(53) == ' ' && psnes_name_key(54) == '"' &&
              psnes_name_key(58) == '?',
          "the signs, the middle dot as a space");
    CHECK(psnes_name_key(59) == PSNES_NAME_BACK && psnes_name_key(60) == '0' && psnes_name_key(69) == '9' &&
              psnes_name_key(70) == PSNES_NAME_KEEP && psnes_name_key(71) == PSNES_NAME_ENTER,
          "back, the digits, keep, enter");
    CHECK(psnes_name_key(-1) == 0 && psnes_name_key(72) == 0, "no cell");
    CHECK(psnes_name_proposal(4, 0, 4) == 1 && psnes_name_proposal(4, 4, 0) == 1 &&
              psnes_name_proposal(4, 4, 4) == 0 && psnes_name_proposal(4, 1, 4) == 0 &&
              psnes_name_proposal(0, 0, 0) == 0,
          "the proposed name: the whole text selected (either way), not a caret, a part or an empty text");
}

static void test_bridge(void)
{
    HostEvent e, out[4];
    psnes_name_reset();
    memset(&e, 0, sizeof e);
    e.type = HOST_EV_LBUTTONDOWN;
    e.x = 40;
    e.y = 100;
    CHECK(psnes_name_ready() == 0 && psnes_name_filter(&e, out, 4) == 0 && psnes_name_release(out, 4) == 0 &&
              psnes_name_edit() == 0u && psnes_name_model()->kind == PSNES_NAME_NONE &&
              psnes_name_model()->cell == PSNES_NAME_KEEP_CELL,
          "no prompt: never ready, no events");
}

int main(int argc, char **argv)
{
    long live0 = hh_live_allocs;
    if (argc < 3) {
        printf("usage: test_psnes_name <gamedata> <outdir>\n");
        return 2;
    }
    (void)argv;
    g_rom = (uint8_t *)calloc(1, ROM_SIZE);
    if (g_rom == NULL) return 2;
    font_row(0x1Cu, 0x81u);             /* R */
    font_row(0x33u, 0x42u);             /* o */
    font_row(0x0Bu, 0x18u);             /* A */
    font_row(0x26u, 0x24u);             /* b */
    make_template();
    test_compose();
    test_grid();
    test_bridge();
    free(g_rom);
    CHECK(hh_live_allocs == live0, "host allocations at the end: %ld", hh_live_allocs - live0);
    return pdos_check_finish("test_psnes_name");
}
