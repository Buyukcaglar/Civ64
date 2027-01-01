/*
 * test_psnes_brief.c - the SNES graphics' briefing (OPT-GFX-SNES-05, tenth part; docs/snes-graphics-record.md 35):
 * the core's text wrapped into the box's lines (at a blank, a long word at the letter, the leading blanks, the
 * limit, no text), the tribe page made the briefing page (the heading cleared, the box emptied, the frame kept, the
 * quill hidden, the level's portrait from the difficulty page's objects with their palette, the places kept; refused
 * for a level out of range or objects not as expected), the text drawn into the box (the stroke and the shadow, the
 * lines 16 pixels apart, a later page, nothing past the box) and the bridge idle.
 * No byte of the cartridge is in the repository: the pages, the objects, the glyph and the colours are written here.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../present/psnes_brief.h"
#include "../present/psnes_ppu.h"
#include "headless/host_headless.h"
#include "pdos_check.h"

#define ROM_SIZE 0x130000u
#define FONT 0x120000u                  /* D2:0000 */
#define MAP 0x5800u
#define W 256

static uint8_t *g_rom;
static const int k_portrait[9] = {7, 8, 9, 12, 13, 14, 17, 18, 19};   /* the tribe page's portrait objects */

static void glyph_col(unsigned code, unsigned col, int plane, int t, int b)
{
    unsigned top = (code / 16u) * 32u + code % 16u;
    int y;
    for (y = t; y < b; y++) {
        uint32_t o = FONT + (top + (unsigned)(y / 8) * 16u) * 16u + (uint32_t)(y % 8) * 2u + (uint32_t)plane;
        g_rom[o] |= (uint8_t)(0x80u >> col);
    }
}

static void test_wrap(void)
{
    static PsnesBriefModel m;
    static char text[2048];
    int i, ok = 1;
    int n = psnes_brief_wrap("Caesar, you have risen to become leader of the Romans. May your reign be long.", &m);
    CHECK(n == 4 && strcmp(m.line[0], "Caesar, you have risen") == 0 &&
          strcmp(m.line[1], "to become leader of the") == 0 && strcmp(m.line[2], "Romans. May your reign") == 0 &&
          strcmp(m.line[3], "be long.") == 0 && m.first == 0,
          "the text wrapped at the blanks (%d lines: '%s' '%s')", n, m.line[0], m.line[1]);
    m.first = 3;
    n = psnes_brief_wrap("   abcdefghijklmnopqrstuvwxyz0123 end", &m);
    CHECK(n == 2 && strcmp(m.line[0], "abcdefghijklmnopqrstuvwx") == 0 && strcmp(m.line[1], "yz0123 end") == 0 &&
          m.first == 0, "a word longer than a line cut at the letter, the leading blanks dropped");
    n = psnes_brief_wrap("123456789012345678901234 next", &m);
    CHECK(n == 2 && strcmp(m.line[0], "123456789012345678901234") == 0 && strcmp(m.line[1], "next") == 0,
          "a line of exactly 24 letters");
    CHECK(psnes_brief_wrap("", &m) == 0 && psnes_brief_wrap("    ", &m) == 0 && m.nlines == 0, "no text: no lines");
    for (i = 0; i < 100; i++) memcpy(text + 20 * i, "word word word word ", 20);
    text[2000] = '\0';
    n = psnes_brief_wrap(text, &m);
    for (i = 0; i < n; i++)
        if (strlen(m.line[i]) > PSNES_BRIEF_COLS) ok = 0;
    CHECK(n == PSNES_BRIEF_LINES && ok, "a long text kept to %d lines of at most %d letters", PSNES_BRIEF_LINES,
          PSNES_BRIEF_COLS);
}

/* object i at (x, y) with tile t and palette pal (priority 1) */
static void obj(PsnesPpu *p, int i, int x, int y, unsigned t, unsigned pal)
{
    p->oam[4 * i] = (uint8_t)x;
    p->oam[4 * i + 1] = (uint8_t)y;
    p->oam[4 * i + 2] = (uint8_t)(t & 0xFFu);
    p->oam[4 * i + 3] = (uint8_t)(0x10u | pal << 1 | (t >> 8 & 1u));
}

static void pages(PsnesPpu *tribe, PsnesPpu *diff)
{
    uint16_t *map = tribe->vram + MAP;
    int k, x, y, level;
    memset(tribe, 0, sizeof *tribe);
    memset(diff, 0, sizeof *diff);
    tribe->bgsc[0] = 0x58u;
    for (x = 8; x < 26; x++) map[1 * 32 + x] = map[2 * 32 + x] = (uint16_t)(0x0C00u | 0x34Au);  /* the heading */
    for (y = 11; y <= 26; y++)
        for (x = 3; x <= 28; x++) {
            int edge = y == 11 || y == 26 || x == 3 || x == 28;
            map[y * 32 + x] = (uint16_t)(0x2000u | 0x0400u | (edge ? 0x011u : 0x060u + (unsigned)x));
        }
    obj(tribe, 0, 32, 104, 0x1EEu, 7u);                 /* the quill */
    for (k = 0; k < 9; k++)
        obj(tribe, k_portrait[k], 100 + 16 * (k % 3), 36 + 16 * (k / 3), 0x008u + 2u * (unsigned)k, 1u);
    for (level = 0; level < 5; level++)
        for (k = 0; k < 9; k++)
            obj(diff, 7 + 25 * level + 5 * (k / 3) + k % 3, 16 + 64 * level, 16 + 16 * (k / 3),
                0x020u * (unsigned)level + 0x100u + (unsigned)k, (unsigned)level + 1u);
}

static void test_page(void)
{
    static PsnesPpu tribe, diff, keep;
    uint16_t *map = tribe.vram + MAP;
    int x, y, cleared = 1, filled = 1, frame = 1, tiles = 1, places = 1, k;
    pages(&tribe, &diff);
    keep = tribe;
    CHECK(psnes_brief_page(&tribe, &diff, 3) == 1, "the King's portrait taken");
    for (x = 0; x < 32; x++)
        if (map[32 + x] != map[0] || map[64 + x] != map[0]) cleared = 0;
    for (y = 12; y <= 25; y++)
        for (x = 4; x <= 27; x++)
            if (map[y * 32 + x] != (uint16_t)(0x2000u | 0x0400u | 0x013u)) filled = 0;
    for (y = 11; y <= 26; y++)
        for (x = 3; x <= 28; x++)
            if ((y == 11 || y == 26 || x == 3 || x == 28) && map[y * 32 + x] != keep.vram[MAP + y * 32 + x]) frame = 0;
    CHECK(cleared && filled && frame, "the heading cleared, the box's inside filled, its frame kept");
    CHECK(tribe.oam[1] == 0xE0u && tribe.oam[0] == 32u, "the quill hidden");
    for (k = 0; k < 9; k++) {
        int to = k_portrait[k];
        unsigned t = tribe.oam[4 * to + 2] | (tribe.oam[4 * to + 3] & 1u) << 8, pal = (tribe.oam[4 * to + 3] >> 1) & 7u;
        if (t != 0x060u + 0x100u + (unsigned)k || pal != 4u) tiles = 0;
        if (tribe.oam[4 * to] != keep.oam[4 * to] || tribe.oam[4 * to + 1] != keep.oam[4 * to + 1]) places = 0;
    }
    CHECK(tiles && places, "the portrait's nine objects: the level's tiles and palette 4 at the tribe page's places");
    CHECK(memcmp(tribe.cgram, keep.cgram, sizeof keep.cgram) == 0 && tribe.oam[4 * 20 + 2] == keep.oam[4 * 20 + 2],
          "the colours and the other objects kept");

    pages(&tribe, &diff);
    keep = tribe;
    CHECK(psnes_brief_page(&tribe, &diff, 0) == 1 && tribe.oam[4 * 7 + 2] == 0x00u &&
          ((tribe.oam[4 * 7 + 3] >> 1) & 7u) == 1u && (tribe.oam[4 * 7 + 3] & 1u) == 1u,
          "Chieftain: the first block (tile 100h, palette 1)");
    pages(&tribe, &diff);
    keep = tribe;
    CHECK(psnes_brief_page(&tribe, &diff, 5) == 0 && memcmp(tribe.oam + 28, keep.oam + 28, 4u * 13u) == 0 &&
          map[32 + 8] == map[0], "a level out of range: the tribe page's portrait kept, the page made");
    pages(&tribe, &diff);
    diff.oam[4 * (7 + 25 * 2 + 5) + 3] = (uint8_t)(0x10u | 1u << 1);
    keep = tribe;
    CHECK(psnes_brief_page(&tribe, &diff, 2) == 0 && memcmp(tribe.oam + 28, keep.oam + 28, 4u * 13u) == 0,
          "a block not in its palette: the tribe page's portrait kept");
    pages(&tribe, &diff);
    tribe.oam[4 * 13 + 3] = (uint8_t)(0x10u | 2u << 1);
    keep = tribe;
    CHECK(psnes_brief_page(&tribe, &diff, 1) == 0 && memcmp(tribe.oam + 28, keep.oam + 28, 4u * 13u) == 0,
          "a tribe page whose portrait is not in palette 1: kept");
}

static void test_text(void)
{
    static PsnesPpu p;
    static PsnesBriefModel m;
    static uint32_t px[W * PSNES_PPU_LINES];
    uint32_t stroke, shadow;
    int i, n, outside = 1;
    memset(&p, 0, sizeof p);
    p.cgram[17] = 0x18A4u;
    p.cgram[18] = 0x739Cu;
    stroke = psnes_ppu_xrgb(0x18A4u);
    shadow = psnes_ppu_xrgb(0x739Cu);
    memset(&m, 0, sizeof m);
    for (i = 0; i < 9; i++) strcpy(m.line[i], i == 1 ? "AA" : "A");
    m.nlines = 9;
    memset(px, 0, sizeof px);
    psnes_brief_text(px, g_rom, &p, &m);
    CHECK(px[(96 + 3 - 1) * W + 33] == stroke && px[(96 + 3 - 1) * W + 34] == shadow &&
          px[(96 + 14 - 1) * W + 33] == 0u && px[(96 + 3 - 1) * W + 35] == 0u,
          "the first line at the box's inside (32, 96): the glyph's stroke and shadow in palette 1's colours");
    CHECK(px[(112 + 3 - 1) * W + 33] == stroke && px[(112 + 3 - 1) * W + 41] == stroke &&
          px[(96 + 3 - 1) * W + 41] == 0u, "the second line 16 pixels below, its second letter 8 pixels on");
    CHECK(px[(96 + 16 * 6 + 3 - 1) * W + 33] == stroke && px[(96 + 16 * 7 + 3 - 1) * W + 33] == 0u,
          "seven lines a page");
    for (i = 0, n = 0; i < W * PSNES_PPU_LINES; i++) {
        int x = i % W, y = i / W + 1;
        if (px[i] != 0u) n++;
        if (px[i] != 0u && (x < 32 || x >= 224 || y < 96 || y >= 208)) outside = 0;
    }
    CHECK(outside && n == 8 * 11 * 2, "nothing outside the box (%d pixels drawn)", n);
    memset(px, 0, sizeof px);
    m.first = 7;
    strcpy(m.line[8], "AA");
    psnes_brief_text(px, g_rom, &p, &m);
    CHECK(px[(96 + 3 - 1) * W + 33] == stroke && px[(112 + 3 - 1) * W + 41] == stroke &&
          px[(128 + 3 - 1) * W + 33] == 0u, "a later page: its lines from the box's top");
}

static void test_bridge(void)
{
    uint32_t gen;
    psnes_brief_reset();
    gen = psnes_brief_generation();
    psnes_brief_next();
    CHECK(psnes_brief_read(0u) == 0 && !psnes_brief_more() && psnes_brief_model()->nlines == 0 &&
          psnes_brief_generation() == gen, "the bridge idle");
}

int main(int argc, char **argv)
{
    long live0 = hh_live_allocs;
    if (argc < 3) {
        printf("usage: test_psnes_brief <gamedata> <outdir>\n");
        return 2;
    }
    (void)argv;
    g_rom = (uint8_t *)calloc(1, ROM_SIZE);
    if (g_rom == NULL) return 2;
    glyph_col(0x0Bu, 1u, 0, 3, 14);     /* the font's 'A': the stroke column 1, the shadow column 2 */
    glyph_col(0x0Bu, 2u, 1, 3, 14);
    test_wrap();
    test_page();
    test_text();
    test_bridge();
    free(g_rom);
    CHECK(hh_live_allocs == live0, "host allocations at the end: %ld", hh_live_allocs - live0);
    return pdos_check_finish("test_psnes_brief");
}
