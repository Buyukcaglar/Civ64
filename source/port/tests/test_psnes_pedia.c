/*
 * test_psnes_pedia.c - the SNES graphics' Civilopedia (OPT-GFX-SNES-05, eighth part; docs/snes-graphics-record.md 33):
 * C6:00B8's decompression (a hand-made prefix code, a broken stream, a short output), the art read from the image,
 * an advance's picture in either bank, the text wrapped into the lower box's lines, an advance's panels from the
 * rules, the index's and an entry's clamp, the controls, the index and the entries drawn (the box, the bulbs, the
 * chosen line red, the gold frame and the picture, a concept without them, a long name on two lines, the lines, the
 * panels and the turn button) and the bridge idle; the quiz (record 34): its clamp, its controls, its page drawn (the
 * title on two lines, the pages, the picture, the lines in their inks, the answers with the circle, the chosen one red,
 * a pair in the edition's names, the core's text for an unknown pair) and its bridge idle.
 * No byte of the cartridge is in the repository: the streams, the tiles, the glyphs, the names and the colours are
 * written here.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../platform/w16/host.h"
#include "../present/psnes_menu.h"
#include "../present/psnes_pedia.h"
#include "../present/psnes_ppu.h"
#include "../present/psnes_quiz.h"
#include "headless/host_headless.h"
#include "pdos_check.h"

#define ROM_SIZE 0x130000u
#define ROM(b, o) ((uint32_t)((b) - 0xC0) << 16 | (uint32_t)(o))
#define FONT ROM(0xD2, 0x0000)
#define W 256
#define H 224

static uint8_t *g_rom;

static void put16(uint32_t at, unsigned v)
{
    g_rom[at] = (uint8_t)(v & 0xFFu);
    g_rom[at + 1u] = (uint8_t)(v >> 8);
}

/* bit i of the stream from bit `at`, the first one lowest */
static void bits(uint32_t base, uint32_t *at, unsigned v, unsigned n)
{
    unsigned i;
    for (i = 0; i < n; i++, (*at)++)
        if ((v >> i) & 1u) g_rom[base + (*at >> 3)] |= (uint8_t)(1u << (*at & 7u));
}

/* data[0..n) packed at `at` for C6:00B8 with the code (symbols, lengths, codes): the bytes written */
static uint32_t pack(uint32_t at, const uint8_t *data, unsigned n, const uint8_t *sym, const uint8_t *len,
                     const unsigned *code, unsigned nsym)
{
    uint32_t p = at, bit = 0, area, i, k;
    put16(p, n);
    put16(p + 2u, nsym);
    p += 4u;
    for (i = 0; i < nsym; i++) {
        g_rom[p + i] = sym[i];
        g_rom[p + nsym + i] = len[i];
    }
    p += 2u * nsym;
    for (i = 0; i < nsym; i++) bits(p + 2u, &bit, code[i], len[i]);
    area = (bit + 7u) / 8u;
    put16(p, area);
    p += 2u + area;
    bit = 0;
    for (i = 0; i < n; i++) {
        for (k = 0; k < nsym && sym[k] != data[i]; k++) {}
        bits(p, &bit, code[k], len[k]);
    }
    return p + (bit + 7u) / 8u + 2u - at;
}

/* data of 00h and FFh bytes only, a bit each */
static uint32_t pack2(uint32_t at, const uint8_t *data, unsigned n)
{
    static const uint8_t sym[2] = {0x00u, 0xFFu}, len[2] = {1u, 1u};
    static const unsigned code[2] = {0u, 1u};
    return pack(at, data, n, sym, len, code, 2u);
}

static void palette(uint32_t at, unsigned base)
{
    unsigned c;
    for (c = 0; c < 16u; c++) put16(at + 2u * c, base + c);
}

static void glyph_col(unsigned code, unsigned col, int plane, int t, int b)
{
    unsigned top = (code / 16u) * 32u + code % 16u;
    int y;
    for (y = t; y < b; y++) {
        uint32_t o = FONT + (top + (unsigned)(y / 8) * 16u) * 16u + (uint32_t)(y % 8) * 2u + (uint32_t)plane;
        g_rom[o] |= (uint8_t)(0x80u >> col);
    }
}

static void names(uint32_t at, int n)
{
    int i;
    for (i = 0; i < n; i++) {
        g_rom[at++] = 0x0Bu;
        g_rom[at++] = 0xFFu;
    }
}

/* a tile of the sheet whose planes are all 00h or FFh */
static void plane_tile(uint8_t *sheet, unsigned t, unsigned colour)
{
    unsigned r, p;
    for (r = 0; r < 8u; r++)
        for (p = 0; p < 4u; p++)
            sheet[32u * t + (p < 2u ? 2u * r + p : 16u + 2u * r + p - 2u)] = (colour >> p) & 1u ? 0xFFu : 0x00u;
}

static void build_rom(void)
{
    static uint8_t sheet[0x200], obj[0x200], pic[PSNES_PEDIA_PICTURE];
    unsigned i;
    plane_tile(sheet, 0u, 1u);          /* 060h..062h the box: colour 1 */
    plane_tile(sheet, 1u, 1u);
    plane_tile(sheet, 2u, 1u);
    plane_tile(sheet, 3u, 3u);          /* 063h the fill: colour 3 */
    plane_tile(sheet, 4u, 2u);          /* 064h the gold corner: colour 2 */
    plane_tile(sheet, 5u, 1u);
    plane_tile(sheet, 6u, 1u);
    plane_tile(sheet, 7u, 1u);          /* 067h, 068h the bulb */
    plane_tile(sheet, 8u, 1u);
    plane_tile(obj, 1u, 1u);            /* the turn button's tiles */
    plane_tile(obj, 2u, 2u);
    (void)pack2(ROM(0xC9, 0x0000), sheet, sizeof sheet);
    (void)pack2(ROM(0xCA, 0x06E3), obj, sizeof obj);
    palette(ROM(0xC9, 0x0958), 0x0040u);                /* palette 4 */
    palette(ROM(0xC9, 0x0978), 0x0080u);                /* palette 5 */
    palette(ROM(0xCA, 0x07C5 + 32), 0x0100u);           /* the object palettes 1, 2 */
    palette(ROM(0xCA, 0x07C5 + 64), 0x0140u);
    palette(ROM(0xC3, 0x6462), 0x0180u);
    palette(ROM(0xC3, 0x64C2), 0x01C0u);
    for (i = 0; i < PSNES_PEDIA_PICTURE; i++) pic[i] = 0xFFu;      /* colour 15 everywhere */
    /* advance 0 in bank C9, advance 34 in bank CA: the stream at 1000h, the map at 3000h, the colours at 3100h */
    put16(ROM(0xC1, 0xF37E), 0x1000u);
    put16(ROM(0xC1, 0xF875), 0x3000u);
    put16(ROM(0xC1, 0xF404), 0x3100u);
    put16(ROM(0xC1, 0xF37E + 68), 0x1000u);
    put16(ROM(0xC1, 0xF875 + 68), 0x3000u);
    put16(ROM(0xC1, 0xF404 + 68), 0x3100u);
    (void)pack2(ROM(0xC9, 0x1000), pic, sizeof pic);
    (void)pack2(ROM(0xCA, 0x1000), pic, sizeof pic);
    put16(ROM(0xC1, 0xF37E + 6), 0x2000u);             /* advance 3: 32 tiles; advance 4: 40.5 tiles */
    put16(ROM(0xC1, 0xF875 + 6), 0x3000u);
    put16(ROM(0xC1, 0xF404 + 6), 0x3100u);
    put16(ROM(0xC1, 0xF37E + 8), 0x2400u);
    (void)pack2(ROM(0xC9, 0x2000), pic, 0x400u);
    (void)pack2(ROM(0xC9, 0x2400), pic, 0x510u);
    for (i = 0; i < 80u; i++) {
        put16(ROM(0xC9, 0x3000) + 2u * i, 0x1C00u + i);
        put16(ROM(0xCA, 0x3000) + 2u * i, 0x5C00u + i);     /* flipped */
    }
    palette(ROM(0xC9, 0x3100), 0x0200u);
    palette(ROM(0xCA, 0x3100), 0x0240u);
    names(ROM(0xC1, 0xF60F), 4);        /* "unit/building", "/wonder", "New Techno", "Needed" */
    names(ROM(0xC8, 0x0C72), 21);
    names(ROM(0xC8, 0x0D43), 24);
    names(ROM(0xC8, 0x0E20), 28);
    names(ROM(0xC8, 0x0EFB), 67);
    g_rom[ROM(0xD2, 0x1580)] = 0xFFu;                   /* the up button's and the down button's first rows */
    g_rom[ROM(0xD2, 0x1580) + 32u * 6u] = 0xFFu;
    glyph_col(0x0Bu, 1u, 0, 3, 14);     /* the font's 'A': the stroke column 1, the shadow column 2 */
    glyph_col(0x0Bu, 2u, 1, 3, 14);
    glyph_col(0x4Eu, 3u, 0, 5, 10);     /* the circle: a stroke in column 3 */
}

static uint32_t at(const uint32_t *px, int x, int y)
{
    return px[(size_t)y * W + (size_t)x];
}

static void test_unpack(void)
{
    static const uint8_t sym[3] = {0xAAu, 0x55u, 0x77u}, len[3] = {1u, 2u, 2u}, bad_len[3] = {1u, 2u, 17u};
    static const uint8_t two_len[2] = {2u, 2u};
    static const unsigned code[3] = {0u, 1u, 3u};
    static const uint8_t data[6] = {0xAAu, 0x55u, 0x77u, 0xAAu, 0x77u, 0x55u};
    uint8_t out[8];
    uint32_t base = ROM(0xC0, 0x8000), n;
    n = pack(base, data, 6u, sym, len, code, 3u);
    CHECK(n == 4u + 6u + 2u + 1u + 2u + 2u, "the stream's length: %u", (unsigned)n);
    CHECK(g_rom[base + 12u] == 0x1Au, "the codes' area: 0, 10, 11 low bit first: %02X", g_rom[base + 12u]);
    memset(out, 0, sizeof out);
    CHECK(psnes_pedia_unpack(g_rom, ROM_SIZE, base, out, sizeof out) == 6u && memcmp(out, data, 6u) == 0,
          "the prefix code decoded: %02X %02X %02X %02X %02X %02X", out[0], out[1], out[2], out[3], out[4], out[5]);
    CHECK(psnes_pedia_unpack(g_rom, ROM_SIZE, base, out, 5u) == 0u, "an output longer than the room: nothing");
    CHECK(psnes_pedia_unpack(NULL, ROM_SIZE, base, out, sizeof out) == 0u &&
          psnes_pedia_unpack(g_rom, base + 3u, base, out, sizeof out) == 0u, "no image, a short image: nothing");
    base = ROM(0xC0, 0x9000);
    (void)pack(base, data, 6u, sym, bad_len, code, 3u);
    CHECK(psnes_pedia_unpack(g_rom, ROM_SIZE, base, out, sizeof out) == 0u, "a code longer than 16 bits: nothing");
    base = ROM(0xC0, 0xA000);
    (void)pack(base, data, 1u, sym, two_len, code, 2u);     /* AAh 00, 55h 10: nothing begins 11 */
    g_rom[base + 11u] = 0xFFu;
    CHECK(psnes_pedia_unpack(g_rom, ROM_SIZE, base, out, sizeof out) == 0u, "bits no code matches: nothing");
}

static void test_art(PsnesPediaArt *a)
{
    static uint8_t tiles[PSNES_PEDIA_PICTURE];
    uint16_t map[80];
    uint32_t pal[16];
    CHECK(!psnes_pedia_art_init(a, NULL, 0u) && !psnes_pedia_art_init(a, g_rom, 0x100000u),
          "no art from a missing or short image");
    CHECK(psnes_pedia_art_init(a, g_rom, ROM_SIZE), "the art read");
    CHECK(a->sheet[32u * 3u] == 0xFFu && a->sheet[32u * 3u + 16u] == 0x00u && a->obj[32u * 2u + 1u] == 0xFFu,
          "the sheet and the objects unpacked");
    CHECK(a->pal[0][1] == psnes_ppu_xrgb(0x0041u) && a->pal[1][3] == psnes_ppu_xrgb(0x0083u) &&
          a->objpal[1][2] == psnes_ppu_xrgb(0x0142u) && a->button[1][1] == psnes_ppu_xrgb(0x01C1u),
          "the palettes 4, 5, the objects', the buttons'");
    CHECK(a->red[1] == PSNES_MENU_RED && a->red[2] == a->pal[0][2], "the chosen line: the menus' red, the shadow");
    memset(tiles, 0, sizeof tiles);
    CHECK(psnes_pedia_picture(a, 0, tiles, map, pal) && tiles[0] == 0xFFu && tiles[PSNES_PEDIA_PICTURE - 1u] == 0xFFu &&
          map[0] == 0x1C00u && map[79] == 0x1C4Fu && pal[5] == psnes_ppu_xrgb(0x0205u),
          "advance 0's picture from bank C9");
    CHECK(psnes_pedia_picture(a, 34, tiles, map, pal) && map[0] == 0x5C00u && pal[5] == psnes_ppu_xrgb(0x0245u),
          "advance 34's from bank CA");
    CHECK(psnes_pedia_picture(a, 3, tiles, map, pal) && tiles[0x3FF] == 0xFFu && tiles[0x400] == 0u &&
          tiles[PSNES_PEDIA_PICTURE - 1u] == 0u, "a picture of 32 tiles, the rest empty");
    CHECK(!psnes_pedia_picture(a, 4, tiles, map, pal), "no picture of a part of a tile");
    CHECK(!psnes_pedia_picture(a, -1, tiles, map, pal) && !psnes_pedia_picture(a, 67, tiles, map, pal) &&
          !psnes_pedia_picture(a, 1, tiles, map, pal), "no picture out of range or without a stream");
}

static void test_wrap(void)
{
    static char line[PSNES_PEDIA_LINES][PSNES_PEDIA_COLS + 1];
    int n = psnes_pedia_wrap("The quick brown fox jumps over the lazy dog\rSecond\r\rThird "
                             "abcdefghijklmnopqrstuvwxyzABCD", line, 0, PSNES_PEDIA_LINES);
    CHECK(n == 7, "the lines: %d", n);
    CHECK(strcmp(line[0], "The quick brown fox jumps") == 0 && strcmp(line[1], "over the lazy dog") == 0,
          "cut at a space: '%s' '%s'", line[0], line[1]);
    CHECK(strcmp(line[2], "Second") == 0 && line[3][0] == '\0' && strcmp(line[4], "Third") == 0,
          "a paragraph's end, an empty paragraph");
    CHECK(strcmp(line[5], "abcdefghijklmnopqrstuvwxy") == 0 && strcmp(line[6], "zABCD") == 0,
          "a word longer than a line cut at the box: '%s' '%s'", line[5], line[6]);
    n = psnes_pedia_wrap("One two", line, 7, 8);
    CHECK(n == 8 && strcmp(line[7], "One two") == 0, "from line 7");
    CHECK(psnes_pedia_wrap("More", line, 8, 8) == 8, "no room: no line");
    CHECK(psnes_pedia_wrap("   ", line, 0, 8) == 0 && psnes_pedia_wrap("", line, 0, 8) == 0, "no text: no line");
}

static void test_rules(PsnesPediaModel *m)
{
    static int8_t prereq[72][2];
    int16_t unit_req[28], impr_req[46];
    int i;
    for (i = 0; i < 72; i++) prereq[i][0] = prereq[i][1] = -1;
    for (i = 0; i < 28; i++) unit_req[i] = -1;
    for (i = 0; i < 46; i++) impr_req[i] = -1;
    prereq[5][0] = 1;
    prereq[5][1] = 2;
    prereq[6][0] = prereq[6][1] = 2;
    prereq[10][0] = 5;
    prereq[10][1] = 3;
    prereq[11][0] = 4;
    prereq[11][1] = 5;
    prereq[12][0] = 5;
    prereq[70][0] = 5;                  /* past the advances with a picture: left out */
    unit_req[3] = 5;
    impr_req[7] = 5;
    impr_req[30] = 5;
    memset(m, 0, sizeof *m);
    m->entry.cat = PSNES_PEDIA_ADVANCE;
    m->entry.id = 5;
    psnes_pedia_rules(m, prereq, PSNES_PEDIA_ADVANCES, unit_req, impr_req);
    CHECK(m->nneeds == 2 && m->needs[0] == 1 && m->needs[1] == 2, "needs: %d", m->nneeds);
    CHECK(m->nallows == 3 && m->allows[0] == 3 && m->allows[1] == -7 && m->allows[2] == -30,
          "allows the unit, then the improvements: %d", m->nallows);
    CHECK(m->nleads == 3 && m->leads[0][0] == 10 && m->leads[0][1] == 3 && m->leads[1][0] == 11 &&
          m->leads[1][1] == 4 && m->leads[2][0] == 12 && m->leads[2][1] == -1, "leads with the other need: %d",
          m->nleads);
    m->entry.id = 6;
    psnes_pedia_rules(m, prereq, PSNES_PEDIA_ADVANCES, unit_req, impr_req);
    CHECK(m->nneeds == 1 && m->needs[0] == 2 && m->nallows == 0 && m->nleads == 0, "one need named twice");
    m->entry.cat = PSNES_PEDIA_UNIT;
    psnes_pedia_rules(m, prereq, PSNES_PEDIA_ADVANCES, unit_req, impr_req);
    CHECK(m->nneeds == 0 && m->nallows == 0 && m->nleads == 0 && m->needs[0] == -1, "no panels for a unit");
}

static void test_clamp(PsnesPediaModel *m)
{
    memset(m, 0, sizeof *m);
    m->kind = PSNES_PEDIA_INDEX;
    m->count = 25;
    m->sel = 30;
    psnes_pedia_clamp(m);
    CHECK(m->sel == 24 && m->top == 15, "the last item, its page: %d %d", m->sel, m->top);
    m->sel = 3;
    psnes_pedia_clamp(m);
    CHECK(m->sel == 3 && m->top == 3, "back up: %d %d", m->sel, m->top);
    m->sel = -4;
    psnes_pedia_clamp(m);
    CHECK(m->sel == 0 && m->top == 0, "the first");
    m->count = 4;
    m->sel = 3;
    m->top = 2;
    psnes_pedia_clamp(m);
    CHECK(m->top == 0, "a short list from its top");
    m->kind = PSNES_PEDIA_ENTRY;
    m->nlines = 10;
    m->first = 9;
    m->panel = 5;
    psnes_pedia_clamp(m);
    CHECK(m->first == 4 && m->panel == 0, "the last six lines, the first panel: %d", m->first);
    m->nlines = 3;
    psnes_pedia_clamp(m);
    CHECK(m->first == 0, "a short page from its top");
}

static void test_hit(PsnesPediaModel *m)
{
    int arg = 0;
    memset(m, 0, sizeof *m);
    CHECK(psnes_pedia_hit(m, 100, 100, &arg) == PSNES_PEDIA_HIT_NONE && arg == -1, "nothing shown");
    m->kind = PSNES_PEDIA_INDEX;
    m->count = 15;
    m->top = 3;
    CHECK(psnes_pedia_hit(m, 100, 39 + 32 + 5, &arg) == PSNES_PEDIA_HIT_LINE && arg == 5, "the third line: %d", arg);
    CHECK(psnes_pedia_hit(m, 230, 44, &arg) == PSNES_PEDIA_HIT_UP &&
          psnes_pedia_hit(m, 230, 190, &arg) == PSNES_PEDIA_HIT_DOWN,
          "the arrow buttons");
    CHECK(psnes_pedia_hit(m, 8, 60, &arg) == PSNES_PEDIA_HIT_NONE && psnes_pedia_hit(m, 100, 20, &arg) == 0,
          "beside and above the lines");
    m->count = 4;
    m->top = 0;
    CHECK(psnes_pedia_hit(m, 100, 39 + 16 * 5, &arg) == PSNES_PEDIA_HIT_NONE &&
          psnes_pedia_hit(m, 230, 44, &arg) == PSNES_PEDIA_HIT_NONE, "past the last item, no buttons for 4");
    m->kind = PSNES_PEDIA_ENTRY;
    m->entry.cat = PSNES_PEDIA_ADVANCE;
    m->page = 1;
    CHECK(psnes_pedia_hit(m, 230, 108, &arg) == PSNES_PEDIA_HIT_TURN &&
          psnes_pedia_hit(m, 100, 150, &arg) == PSNES_PEDIA_HIT_PAGE, "the turn button, the page");
    m->page = 0;
    m->nlines = 10;
    CHECK(psnes_pedia_hit(m, 230, 108, &arg) == PSNES_PEDIA_HIT_UP &&
          psnes_pedia_hit(m, 230, 190, &arg) == PSNES_PEDIA_HIT_DOWN, "the lines' buttons");
    m->nlines = 3;
    CHECK(psnes_pedia_hit(m, 230, 108, &arg) == PSNES_PEDIA_HIT_PAGE, "no buttons for three lines");
}

static void test_draw(const PsnesPediaArt *a, PsnesPediaModel *m)
{
    uint32_t *px = (uint32_t *)calloc((size_t)W * H, sizeof *px);
    int i;
    CHECK(px != NULL, "the frame");
    if (px == NULL) return;
    memset(m, 0, sizeof *m);
    m->kind = PSNES_PEDIA_INDEX;
    (void)snprintf(m->title, sizeof m->title, "A");
    m->count = 12;
    m->sel = 1;
    for (i = 0; i < m->count; i++) {
        (void)snprintf(m->item[i].name, sizeof m->item[i].name, "A");
        m->item[i].cat = PSNES_PEDIA_ADVANCE;
    }
    psnes_pedia_draw(px, m, a, NULL, NULL, NULL);
    CHECK(at(px, 8, 7) == a->pal[1][1] && at(px, 100, 100) == a->pal[1][3] && at(px, 2, 2) == 0u,
          "the box, its fill, the backdrop");
    CHECK(at(px, 25, 15 + 3) == a->pal[1][1], "the title in palette 5: %06X", at(px, 25, 18));
    CHECK(at(px, 49, 42) == a->pal[0][1] && at(px, 49, 58) == PSNES_MENU_RED && at(px, 50, 58) == a->pal[0][2],
          "an item in palette 4, the chosen one red");
    CHECK(at(px, 24, 39) == a->pal[1][1], "an advance's bulb");
    CHECK(at(px, 224, 39) == a->button[1][1] && at(px, 224, 183) == a->button[0][1],
          "the arrow buttons: up not available, down available");
    memset(m, 0, sizeof *m);
    m->kind = PSNES_PEDIA_ENTRY;
    m->entry.cat = PSNES_PEDIA_ADVANCE;
    m->entry.id = 0;
    (void)snprintf(m->entry.name, sizeof m->entry.name, "A");
    m->nlines = 2;
    (void)snprintf(m->line[0], sizeof m->line[0], "A");
    psnes_pedia_draw(px, m, a, NULL, NULL, NULL);
    CHECK(at(px, 16, 7) == a->pal[0][2] && at(px, 20, 30) != a->pal[1][3], "the gold frame round the picture");
    CHECK(at(px, 24, 15) == psnes_ppu_xrgb(0x020Fu), "the picture in its colours: %06X", at(px, 24, 15));
    CHECK(at(px, 128, 31) == a->pal[1][1] && at(px, 216, 31) == a->pal[1][1], "the bulbs");
    CHECK(at(px, 129, 50) == a->pal[0][1], "the name in the name box");
    CHECK(at(px, 17, 106) == a->pal[0][1] && at(px, 100, 150) == a->pal[1][3], "the first line, the lower box");
    m->page = 1;
    m->nallows = 1;
    m->allows[0] = 3;
    psnes_pedia_draw(px, m, a, NULL, NULL, NULL);
    CHECK(at(px, 49, 106) == a->pal[1][1] && at(px, 49, 130) == a->pal[0][1], "page B: the panel's words, a unit");
    CHECK(at(px, 224, 103) == a->objpal[1][2] && at(px, 232, 103) == a->objpal[0][1], "the first panel's button");
    m->panel = PSNES_PEDIA_LEADS;
    psnes_pedia_draw(px, m, a, NULL, NULL, NULL);
    CHECK(at(px, 224, 103) == a->objpal[0][1] && at(px, 232, 103) == a->objpal[1][2], "the last panel's button");
    m->panel = PSNES_PEDIA_NEEDS;
    m->nneeds = 1;
    psnes_pedia_draw(px, m, a, NULL, NULL, NULL);
    CHECK(at(px, 25, 106) == a->pal[1][1] && at(px, 25, 130) == a->pal[0][1], "the needs' word and advance");
    m->page = 0;
    (void)snprintf(m->entry.name, sizeof m->entry.name, "AAAAAAAAAAAAAAA AAAA");
    psnes_pedia_draw(px, m, a, NULL, NULL, NULL);
    CHECK(at(px, 129, 34) == a->pal[0][1] && at(px, 129, 50) == a->pal[0][1] && at(px, 128, 31) == a->pal[1][3],
          "a long name on two lines, without the bulbs");
    m->entry.cat = PSNES_PEDIA_CONCEPT;
    psnes_pedia_draw(px, m, a, NULL, NULL, NULL);
    CHECK(at(px, 16, 7) == 0u && at(px, 16, 23) == a->pal[1][1], "a concept: no frame, the name box from column 2");
    m->kind = PSNES_PEDIA_NONE;
    px[0] = 0x123456u;
    psnes_pedia_draw(px, m, a, NULL, NULL, NULL);
    CHECK(px[0] == 0x123456u, "nothing drawn without a page");
    free(px);
}

static void test_quiz_clamp_hit(PsnesQuizModel *q)
{
    int arg = 0;
    memset(q, 0, sizeof *q);
    q->nlines = 10;
    q->first = 7;
    q->n = 14;
    q->sel = 13;
    q->top = 9;
    psnes_quiz_clamp(q);
    CHECK(q->first == 4 && q->n == PSNES_QUIZ_OPTIONS && q->sel == 11 && q->top == 6, "the quiz's clamp: %d %d %d %d",
          q->first, q->n, q->sel, q->top);
    CHECK(psnes_quiz_hit(q, 100, 100, &arg) == PSNES_PEDIA_HIT_NONE && arg == -1, "no quiz shown");
    q->shown = 1;
    q->first = 0;
    CHECK(psnes_quiz_hit(q, 230, 103, &arg) == PSNES_PEDIA_HIT_UP &&
          psnes_quiz_hit(q, 230, 184, &arg) == PSNES_PEDIA_HIT_DOWN &&
          psnes_quiz_hit(q, 100, 150, &arg) == PSNES_PEDIA_HIT_PAGE, "the text's buttons, a page");
    q->nlines = 3;
    CHECK(psnes_quiz_hit(q, 230, 103, &arg) == PSNES_PEDIA_HIT_PAGE, "no buttons for three lines");
    q->stage = PSNES_QUIZ_ANSWERS;
    q->n = 8;
    q->top = 1;
    CHECK(psnes_quiz_hit(q, 100, 103 + 32, &arg) == PSNES_PEDIA_HIT_LINE && arg == 3, "the third answer shown: %d",
          arg);
    CHECK(psnes_quiz_hit(q, 230, 103, &arg) == PSNES_PEDIA_HIT_UP && psnes_quiz_hit(q, 8, 110, &arg) ==
          PSNES_PEDIA_HIT_NONE, "the answers' up button, the box's side");
    q->n = 3;
    q->top = 0;
    CHECK(psnes_quiz_hit(q, 100, 103 + 64, &arg) == PSNES_PEDIA_HIT_NONE && arg == -1 &&
          psnes_quiz_hit(q, 230, 103, &arg) == PSNES_PEDIA_HIT_NONE, "below the last answer; no buttons for three");
}

static void test_quiz_draw(const PsnesPediaArt *a, PsnesQuizModel *q)
{
    uint32_t *px = (uint32_t *)calloc((size_t)W * H, sizeof *px);
    CHECK(px != NULL, "the quiz's frame");
    if (px == NULL) return;
    memset(q, 0, sizeof *q);
    q->shown = 1;
    q->advance = 0;
    (void)snprintf(q->title, sizeof q->title, "AAAAAAAAAAAA AAAA");
    (void)snprintf(q->pages, sizeof q->pages, "A");
    q->nlines = 3;
    (void)snprintf(q->line[0], sizeof q->line[0], "A");
    (void)snprintf(q->line[1], sizeof q->line[1], "A");
    (void)snprintf(q->line[2], sizeof q->line[2], "A");
    q->ink[0] = PSNES_QUIZ_RED;
    q->ink[1] = PSNES_QUIZ_BLUE;
    psnes_quiz_draw(px, q, a, NULL);
    CHECK(at(px, 120, 7) == a->pal[1][1] && at(px, 200, 20) == a->pal[1][3], "the title box from row 1, its fill");
    CHECK(at(px, 129, 30) == a->pal[0][1] && at(px, 129, 46) == a->pal[0][1], "the title on two lines");
    CHECK(at(px, 129, 70) == a->pal[1][1], "the pages in blue");
    CHECK(at(px, 24, 15) == psnes_ppu_xrgb(0x020Fu), "the advance's picture: %06X", at(px, 24, 15));
    CHECK(at(px, 17, 106) == PSNES_MENU_RED && at(px, 17, 122) == a->pal[1][1] && at(px, 17, 138) == a->pal[0][1],
          "the lines red, blue and dark");
    CHECK(at(px, 224, 103) == a->pal[1][3], "no arrow buttons for three lines");
    q->nlines = 8;
    psnes_quiz_draw(px, q, a, NULL);
    CHECK(at(px, 224, 103) == a->button[1][1] && at(px, 224, 183) == a->button[0][1], "the text's arrow buttons");
    q->stage = PSNES_QUIZ_ANSWERS;
    q->n = 3;
    q->sel = 1;
    q->pair[0][0] = 0;
    q->pair[0][1] = 1;
    q->pair[1][0] = q->pair[1][1] = -1;
    q->pair[2][0] = 0;
    q->pair[2][1] = 99;
    (void)snprintf(q->option[1], sizeof q->option[1], "A");
    (void)snprintf(q->option[2], sizeof q->option[2], "AA");
    psnes_quiz_draw(px, q, a, NULL);
    CHECK(at(px, 19, 108) == a->pal[0][1] && at(px, 19, 124) == PSNES_MENU_RED, "the circles, the chosen one red");
    CHECK(at(px, 25, 106) == a->pal[0][1] && at(px, 73, 106) == a->pal[0][1] && at(px, 41, 106) == a->pal[1][3],
          "a pair: the edition's names and \"and\"");
    CHECK(at(px, 25, 122) == PSNES_MENU_RED && at(px, 33, 138) == a->pal[0][1],
          "the core's text: the chosen one, an unknown pair");
    CHECK(at(px, 224, 103) == a->pal[1][3], "no arrow buttons for three answers");
    q->shown = 0;
    px[0] = 0x123456u;
    psnes_quiz_draw(px, q, a, NULL);
    CHECK(px[0] == 0x123456u, "no quiz page drawn while none is shown");
    free(px);
}

static void test_bridge(void)
{
    HostEvent e, out[4];
    psnes_pedia_reset();
    memset(&e, 0, sizeof e);
    e.type = HOST_EV_KEYDOWN;
    e.vk = 0x0Du;
    CHECK(!psnes_pedia_ready() && psnes_pedia_model()->kind == PSNES_PEDIA_NONE, "the bridge idle");
    CHECK(psnes_pedia_filter(&e, out, 4) == 0 && psnes_pedia_release(out, 4) == 0, "no input taken while idle");
    psnes_quiz_reset();
    psnes_quiz_key(0x0Du);
    CHECK(!psnes_quiz_ready() && !psnes_quiz_model()->shown && !psnes_quiz_paging() &&
          psnes_quiz_filter(&e, out, 4) == 0, "the quiz's bridge idle");
}

int main(int argc, char **argv)
{
    static PsnesPediaArt a;
    static PsnesPediaModel m;
    static PsnesQuizModel q;
    long live0 = hh_live_allocs;
    if (argc < 3) {
        printf("usage: test_psnes_pedia <gamedata> <outdir>\n");
        return 2;
    }
    (void)argv;
    g_rom = (uint8_t *)calloc(1, ROM_SIZE);
    if (g_rom == NULL) return 2;
    build_rom();
    test_unpack();
    test_art(&a);
    test_wrap();
    test_rules(&m);
    test_clamp(&m);
    test_hit(&m);
    test_draw(&a, &m);
    test_quiz_clamp_hit(&q);
    test_quiz_draw(&a, &q);
    test_bridge();
    free(g_rom);
    CHECK(hh_live_allocs == live0, "host allocations at the end: %ld", hh_live_allocs - live0);
    return pdos_check_finish("test_psnes_pedia");
}
