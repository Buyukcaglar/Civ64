/*
 * test_psnes_map.c - the SNES graphics' map squares and units and the play frame (OPT-GFX-SNES-04,
 * docs/snes-graphics-record.md 12, 13): the art read from a hand-made image laid out as the cartridge's (present/
 * psnes_map.c), the display codes of the core's terrain and neighbours, the squares, cities and units drawn as
 * colour numbers of the art's table, the in-game font's codes, the play frame's copy of the core's frame
 * (present/psnes_play.c) and the menu bar and menus in the edition's box and font (present/psnes_menu.c, record 14),
 * the names' index text and the world of the map's zoom levels out (present/psnes_zoom.c, record 15), the Status
 * window (present/psnes_status.c, record 16) and the World Map window (present/psnes_world.c, record 17).
 * No byte of the cartridge is in the repository: the image is written here.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../platform/w16/host.h"
#include "../present/psnes_map.h"
#include "../present/psnes_menu.h"
#include "../present/psnes_play.h"
#include "../present/psnes_ppu.h"
#include "../present/psnes_status.h"
#include "../present/psnes_zoom.h"
#include "../present/map/pmap_int.h"
#include "headless/host_headless.h"
#include "pdos_check.h"

#define ROM_SIZE 0x180000u
#define AT(b, a) ((((uint32_t)(b) & 0x3Fu) << 16) | (uint32_t)(a))
#define MAP_SHEET AT(0xCB, 0x0160)
#define UNIT_SHEET AT(0xCC, 0x000F)

static uint8_t *g_rom;
static PsnesMapArt g_art;
static uint8_t g_out[PSNES_SQ * PSNES_SQ];

static void put_word(uint32_t o, unsigned v)
{
    g_rom[o] = (uint8_t)(v & 0xFFu);
    g_rom[o + 1u] = (uint8_t)(v >> 8);
}

/* image i of the sheet at s with the colour numbers px (16 x 16), in the sheet's planar layout */
static void put_image(uint32_t s, unsigned i, const uint8_t *px)
{
    static const uint32_t quarter[4] = {0x000u, 0x020u, 0x200u, 0x220u};
    uint32_t b = s + (uint32_t)(i >> 3) * 0x400u + (uint32_t)(i & 7u) * 0x40u;
    unsigned q, y, x;
    for (q = 0; q < 4u; q++) {
        uint8_t *t = g_rom + b + quarter[q];
        memset(t, 0, 8u);
        memset(t + 16, 0, 16u);
        for (y = 0; y < 8u; y++) {
            uint8_t p[4] = {0, 0, 0, 0};
            for (x = 0; x < 8u; x++) {
                unsigned v = px[((q >> 1) * 8u + y) * PSNES_SQ + (q & 1u) * 8u + x], k;
                for (k = 0; k < 4u; k++)
                    if (v >> k & 1u) p[k] = (uint8_t)(p[k] | 0x80u >> x);
            }
            t[2u * y] = p[0];
            t[2u * y + 1u] = p[1];
            t[16u + 2u * y] = p[2];
            t[17u + 2u * y] = p[3];
        }
    }
}

static void fill_image(uint32_t s, unsigned i, uint8_t v)
{
    uint8_t px[PSNES_SQ * PSNES_SQ];
    memset(px, v, sizeof px);
    put_image(s, i, px);
}

/* one pixel (x, y) of colour v, the rest 0 */
static void dot_image(uint32_t s, unsigned i, int x, int y, uint8_t v)
{
    uint8_t px[PSNES_SQ * PSNES_SQ];
    memset(px, 0, sizeof px);
    px[y * PSNES_SQ + x] = v;
    put_image(s, i, px);
}

static int all(const uint8_t *out, unsigned v)
{
    int i;
    for (i = 0; i < PSNES_SQ * PSNES_SQ; i++)
        if (out[i] != v) return 0;
    return 1;
}

static void sq_land(PsnesSq *q, int t)
{
    int d;
    memset(q, 0, sizeof *q);
    q->t = (int8_t)t;
    q->ci = -1;
    for (d = 0; d < 8; d++) q->tn[d] = 2;    /* grassland around */
}

static void sq_sea(PsnesSq *q)
{
    int d;
    sq_land(q, 10);
    for (d = 0; d < 8; d++) q->tn[d] = 10;
}

static void build_rom(void)
{
    uint8_t px[PSNES_SQ * PSNES_SQ];
    unsigned i;
    /* the palette words: their rows in bits 10..12 */
    put_word(AT(0xCB, 0x8560), 2u << 10);     /* the unexplored square: row 2 */
    put_word(AT(0xCB, 0x8562), 3u << 10);     /* the cities */
    put_word(AT(0xCB, 0x8564), 7u << 10);     /* the sea, even codes */
    put_word(AT(0xCB, 0x8566), 6u << 10);     /* odd */
    put_word(AT(0xCB, 0x8568), 4u << 10);     /* the sea's specials */
    put_word(AT(0xCB, 0x857C), (5u << 10) + 0x400u);   /* the irrigated desert: row 5 after - 400h */
    put_word(AT(0xCB, 0x8580), 5u << 10);     /* the hut */
    for (i = 0; i < 12u; i++) put_word(AT(0xC2, 0x0F63) + 2u * i, 0x8600u + 2u * i);
    for (i = 0; i < 12u; i++) put_word(AT(0xCB, 0x8600) + 2u * i, (i == 0x0Au || i == 0x0Bu ? 5u : 4u) << 10);
    /* the display codes' images: code c -> image c + 1 (0 none); the specials' only where set below */
    for (i = 0; i < 0x80u; i++) put_word(AT(0xC2, 0x0D63) + 2u * i, i + 1u);
    put_word(AT(0xC2, 0x0D63) + 2u * 0xC7u, 0x0C8u);    /* grassland's special */
    put_word(AT(0xC2, 0x0D63) + 2u * 0xAFu, 0x0B0u);    /* a river's special (2F) */
    put_word(AT(0xC2, 0x0D63) + 2u * 0xB7u, 0x0B8u);    /* 37: present, but the river guard refuses it */
    /* the images: each code's image of its own colour (code & 15, 0 as 1) */
    for (i = 1; i < 0x100u; i++) fill_image(MAP_SHEET, i, (uint8_t)((i - 1u) % 15u + 1u));
    memset(px, 0, sizeof px);
    for (i = 0; i < PSNES_SQ * PSNES_SQ; i++) px[i] = (uint8_t)((i % PSNES_SQ + i / PSNES_SQ) & 15u);
    put_image(MAP_SHEET, 0x2Fu, px);          /* the hut: a pattern */
    fill_image(MAP_SHEET, 0xF7u, 3u);         /* the unexplored square */
    fill_image(MAP_SHEET, 0xFBu, 1u);         /* the city of colour 3 */
    fill_image(MAP_SHEET, 0x103u, 2u);        /* walled */
    dot_image(MAP_SHEET, 0xD9u, 5, 5, 9u);    /* size 4 */
    dot_image(MAP_SHEET, 0xDFu, 2, 6, 10u);   /* the left '1' */
    dot_image(MAP_SHEET, 0xE2u, 9, 6, 10u);   /* the right '1': the left digits 7 pixels to the left */
    dot_image(MAP_SHEET, 0xE3u, 11, 7, 11u);  /* the right '2' */
    dot_image(MAP_SHEET, 0xE4u, 9, 6, 10u);   /* the right '3' */
    dot_image(MAP_SHEET, 0x6Cu, 4, 4, 12u);   /* disorder */
    dot_image(MAP_SHEET, 0xC0u, 1, 1, 13u);   /* occupied walls */
    dot_image(MAP_SHEET, 0xEDu, 0, 0, 14u);   /* the unexplored edge to the north */
    dot_image(MAP_SHEET, 0xC2u, 8, 8, 6u);    /* the road's centre */
    dot_image(MAP_SHEET, 0x90u, 8, 0, 7u);    /* the road north */
    for (i = 0; i < 8u; i++) g_rom[AT(0xC2, 0x1018) + 2u * i] = (uint8_t)(0x90u + i);
    for (i = 0; i < 8u; i++) g_rom[AT(0xC2, 0x1028) + 2u * i] = (uint8_t)(0x98u + i);
    /* the units: each type's first image (index type + 1), the settlers' eight forms, the militia's four */
    g_rom[AT(0xC2, 0x7922) + 0] = 0x00;
    g_rom[AT(0xC2, 0x7922) + 1] = 0x08;
    g_rom[AT(0xC2, 0x7922) + 2] = 0x10;
    for (i = 3; i < 29u; i++) g_rom[AT(0xC2, 0x7922) + i] = (uint8_t)(0x10u + 4u * (i - 2u));
    for (i = 0; i < 7u; i++) g_rom[AT(0xC0, 0x4112) + i] = (uint8_t)((i + 3u) & 7u);   /* civ 1: colour 3 */
    for (i = 0; i < PSNES_UNIT_IMAGES; i++) fill_image(UNIT_SHEET, i, 0u);
    fill_image(UNIT_SHEET, 0x08u + 5u, 7u);  /* settlers, irrigating */
    dot_image(UNIT_SHEET, 0x10u, 3, 3, 4u);  /* militia */
    /* the palettes: BG row 1 colour 5, the backdrop, unit row 3 colour 7, the waves' rows */
    put_word(AT(0xCB, 0x0000) + 32u + 10u, 0x7FFFu);
    put_word(AT(0xCC, 0x4BE7), 0x001Fu);
    put_word(AT(0xCC, 0x400F) + 3u * 32u + 14u, 0x03E0u);
    put_word(AT(0xC0, 0x33C3) + 0u, 0x00C0u);
    put_word(AT(0xC0, 0x33C3) + 2u, 0x0120u);
    put_word(AT(0xC0, 0x33C3) + 4u, 0x0140u);
    put_word(AT(0xC0, 0x33C3) + 6u, 0x0120u);
    put_word(AT(0xC0, 0x33CB) + 0u, 0x00E0u);
    put_word(AT(0xC0, 0x33CB) + 2u, 0x0120u);
    put_word(AT(0xC0, 0x33CB) + 4u, 0x0100u);
    put_word(AT(0xC0, 0x33CB) + 6u, 0x0120u);
    put_word(AT(0xCB, 0x00C0) + 2u, 0x1111u);
    put_word(AT(0xCB, 0x0140) + 2u, 0x2222u);
    put_word(AT(0xCB, 0x0100) + 4u, 0x3333u);
}

static void test_art(void)
{
    PsnesMapArt *a = &g_art;
    CHECK(psnes_map_art_init(a, g_rom, 0x1000u) == 0, "a short image: no art");
    CHECK(psnes_map_art_init(a, g_rom, ROM_SIZE) == 1, "the art read");
    CHECK(a->row_black == 2 && a->row_city == 3 && a->row_even == 7 && a->row_odd == 6 && a->row_ospec == 4 &&
              a->row_idesert == 5 && a->row_hut == 5,
          "the palette words' rows: %d %d %d %d %d %d %d", a->row_black, a->row_city, a->row_even, a->row_odd,
          a->row_ospec, a->row_idesert, a->row_hut);
    CHECK(a->row_terrain[0x0A] == 5 && a->row_terrain[0x03] == 4, "the terrain rows (C2:0F63)");
    CHECK(a->base[0x47] == 0x48 && a->base[0xC7] == 0xC8 && a->base[0xC8] == 0, "the display codes' images");
    CHECK(a->first[1] == 0x08 && a->first[2] == 0x10 && a->colour[1] == 3 && a->colour[0] == 7,
          "the units' first images and the colours");
    CHECK(a->road[0] == 0x90 && a->rail[7] == 0x9F, "the road and rail pieces");
    CHECK(a->tens_dx == -7, "the left digits' place: %d", a->tens_dx);
    CHECK(a->rgb[16 + 5] == psnes_ppu_xrgb(0x7FFFu), "a BG colour");
    CHECK(a->rgb[0] == psnes_ppu_xrgb(0x001Fu) && a->rgb[16 * 4] == psnes_ppu_xrgb(0x001Fu),
          "colour 0 of every row: the backdrop");
    CHECK(a->rgb[128 + 16 * 3 + 7] == psnes_ppu_xrgb(0x03E0u), "a unit colour");
    CHECK(a->wave[0][1] == psnes_ppu_xrgb(0x1111u) && a->wave[2][1] == psnes_ppu_xrgb(0x2222u) &&
              a->wave[2][16 + 2] == psnes_ppu_xrgb(0x3333u) && a->wave[1][0] == a->rgb[0],
          "the waves' rows");
    psnes_map_wave(a, 6u);
    CHECK(a->rgb[96 + 1] == psnes_ppu_xrgb(0x2222u) && a->rgb[112 + 2] == psnes_ppu_xrgb(0x3333u),
          "a wave step (6: step 2)");
    psnes_map_wave(a, 0u);
}

static void test_codes(void)
{
    const PsnesMapArt *a = &g_art;
    PsnesSq q;
    sq_sea(&q);
    CHECK(psnes_map_code(a, &q) == 0x00u, "the open sea");
    q.tn[0] = 2;
    CHECK(psnes_map_code(a, &q) == 0x0Fu, "the sea, land to the north");
    q.tn[2] = 2;
    CHECK(psnes_map_code(a, &q) == 0x18u, "the sea, land to the north and east");
    q.tn[1] = 2;
    CHECK(psnes_map_code(a, &q) == 0x18u, "a diagonal beside land is no corner of its own");
    sq_sea(&q);
    q.tn[3] = 2;
    CHECK(psnes_map_code(a, &q) == 0x05u, "the sea, land to the south-east only: %02X", psnes_map_code(a, &q));
    sq_land(&q, 2);
    CHECK(psnes_map_code(a, &q) == 0x47u, "grassland");
    q.known = 2;
    CHECK(psnes_map_code(a, &q) == 0x48u, "irrigated grassland");
    q.known = 0;
    q.special = 1;
    CHECK(psnes_map_code(a, &q) == 0xC7u, "grassland's special");
    sq_land(&q, 1);
    q.special = 1;
    CHECK(psnes_map_code(a, &q) == 0x45u, "plains: no special image, no special code");
    sq_land(&q, 4);
    q.known = 4;
    CHECK(psnes_map_code(a, &q) == 0x4Bu, "mined hills");
    sq_land(&q, 0);
    CHECK(psnes_map_code(a, &q) == 0x51u, "a lone desert");
    q.alt = 1;
    CHECK(psnes_map_code(a, &q) == 0x55u, "a lone desert, the second form");
    q.alt = 0;
    q.tn[0] = q.tn[4] = 0;
    CHECK(psnes_map_code(a, &q) == 0x52u, "a desert between deserts north and south");
    q.known = 2;
    CHECK(psnes_map_code(a, &q) == 0x5Au, "irrigated");
    q.known = 4;
    CHECK(psnes_map_code(a, &q) == 0x62u, "mined");
    sq_land(&q, 5);
    q.tn[2] = q.tn[6] = 5;
    CHECK(psnes_map_code(a, &q) == 0x6Bu, "a mountain between mountains east and west");
    sq_land(&q, 11);
    q.tn[4] = 10;
    CHECK(psnes_map_code(a, &q) == 0x37u, "a river alone, the sea to the south");
    q.special = 1;
    CHECK(psnes_map_code(a, &q) == 0x37u, "its special: no image of its own for 37");
    sq_land(&q, 11);
    q.tn[0] = q.tn[4] = 11;
    CHECK(psnes_map_code(a, &q) == 0x2Fu, "a river north to south");
    q.special = 1;
    CHECK(psnes_map_code(a, &q) == 0xAFu, "with its special");
    q.special = 0;
    q.known = 2;
    CHECK(psnes_map_code(a, &q) == 0x3Bu, "irrigated");
    sq_land(&q, 12);
    CHECK(psnes_map_code(a, &q) == 0u, "no terrain");
}

static void test_draw(void)
{
    const PsnesMapArt *a = &g_art;
    PsnesSq q;
    int i, ok;
    sq_land(&q, 2);
    q.black = 1;
    psnes_map_draw(a, &q, 1, g_out);
    CHECK(all(g_out, 2u * 16u + 3u), "the unexplored square");
    sq_land(&q, 2);
    q.hut = 1;
    psnes_map_draw(a, &q, 1, g_out);
    ok = 1;
    for (i = 0; i < PSNES_SQ * PSNES_SQ; i++)
        if (g_out[i] != 5u * 16u + (unsigned)((i % PSNES_SQ + i / PSNES_SQ) & 15)) ok = 0;
    CHECK(ok, "the hut, its image decoded");
    sq_land(&q, 2);
    psnes_map_draw(a, &q, 1, g_out);
    CHECK(all(g_out, 4u * 16u + (0x48u - 1u) % 15u + 1u), "grassland in its row: %u", g_out[0]);
    sq_sea(&q);
    q.tn[0] = 2;
    psnes_map_draw(a, &q, 1, g_out);
    CHECK(all(g_out, 6u * 16u + (0x10u - 1u) % 15u + 1u), "an odd sea code in the odd row: %u", g_out[0]);
    sq_land(&q, 2);
    q.fog = 1;
    q.known = 8;
    q.kn[0] = 8;
    psnes_map_draw(a, &q, 1, g_out);
    CHECK(g_out[0] == 4u * 16u + 14u && g_out[8 * PSNES_SQ + 8] == 4u * 16u + 6u && g_out[8] == 4u * 16u + 7u &&
              g_out[PSNES_SQ + 1] == 4u * 16u + (0x48u - 1u) % 15u + 1u,
          "the road to the north, its centre and the unexplored edge");
    /* a road on the sea (settlers aboard a ship, a core feature kept): the sea in its wave row, the road in the
     * grassland's row (record 40: no blinking with the waves) */
    sq_sea(&q);
    q.tn[0] = 2;
    q.known = 8;
    q.kn[0] = 8;
    psnes_map_draw(a, &q, 1, g_out);
    CHECK(g_out[8 * PSNES_SQ + 8] == 4u * 16u + 6u && g_out[8] == 4u * 16u + 7u &&
              g_out[PSNES_SQ + 1] == 6u * 16u + (0x10u - 1u) % 15u + 1u,
          "a road on the sea: its pieces in the grassland's row, the sea in its wave row (%u, %u)",
          g_out[8 * PSNES_SQ + 8], g_out[PSNES_SQ + 1]);
    /* a city of civilization 1 (colour 3) */
    sq_land(&q, 2);
    q.city = 1;
    q.owner = 1;
    q.size = 4;
    psnes_map_draw(a, &q, 1, g_out);
    CHECK(g_out[5 * PSNES_SQ + 5] == 3u * 16u + 9u && g_out[0] == 3u * 16u + 1u, "a city of size 4");
    q.size = 12;
    psnes_map_draw(a, &q, 1, g_out);
    CHECK(g_out[6 * PSNES_SQ + 2] == 3u * 16u + 10u && g_out[7 * PSNES_SQ + 11] == 3u * 16u + 11u &&
              g_out[6 * PSNES_SQ + 9] == 3u * 16u + 1u,
          "size 12: the left '1' and the right '2'");
    q.size = 31;
    psnes_map_draw(a, &q, 1, g_out);
    CHECK(g_out[6 * PSNES_SQ + 2] == 3u * 16u + 10u && g_out[6 * PSNES_SQ + 9] == 3u * 16u + 10u,
          "size 31: the right '3' moved left, the right '1'");
    q.size = 4;
    q.cflags = 1;
    psnes_map_draw(a, &q, 1, g_out);
    CHECK(g_out[4 * PSNES_SQ + 4] == 3u * 16u + 12u && g_out[5 * PSNES_SQ + 5] == 3u * 16u + 1u,
          "disorder instead of the size");
    q.cflags = 6;
    psnes_map_draw(a, &q, 1, g_out);
    CHECK(g_out[0] == 3u * 16u + 2u && g_out[PSNES_SQ + 1] == 3u * 16u + 13u, "walled, occupied");
    /* units */
    sq_land(&q, 2);
    q.ucivp1 = 2;
    q.utype = 0;
    q.ustat = 0x40;
    psnes_map_draw(a, &q, 1, g_out);
    CHECK(all(g_out, (8u + 3u) * 16u + 7u), "irrigating settlers of civilization 1 (unit row 3)");
    psnes_map_draw(a, &q, 0, g_out);
    CHECK(all(g_out, 4u * 16u + (0x48u - 1u) % 15u + 1u), "the square without its unit");
    q.uflags = 1;
    psnes_map_draw(a, &q, 1, g_out);
    CHECK(all(g_out, 4u * 16u + (0x48u - 1u) % 15u + 1u), "a carried unit: not drawn");
    memset(g_out, 0, sizeof g_out);
    CHECK(psnes_map_unit(a, 0, 1u, 0u, 1, g_out) == 1 && g_out[3 * PSNES_SQ + 3] == (8u + 7u) * 16u + 4u &&
              g_out[4 * PSNES_SQ + 4] == (8u + 7u) * 16u + 4u,
          "the barbarians' militia, a stack (a copy one pixel down and right)");
    CHECK(psnes_map_unit(a, 1, 28u, 0u, 0, g_out) == 0 && psnes_map_unit(a, 8, 0u, 0u, 0, g_out) == 0,
          "no unit of type 28 or civilization 8");
}

/* each 8 x 8 quarter of out of one value: top left, top right, bottom left, bottom right */
static int quarters(const uint8_t *out, unsigned tl, unsigned tr, unsigned bl, unsigned br)
{
    int x, y;
    for (y = 0; y < PSNES_SQ; y++)
        for (x = 0; x < PSNES_SQ; x++)
            if (out[y * PSNES_SQ + x] != (y < 8 ? (x < 8 ? tl : tr) : (x < 8 ? bl : br))) return 0;
    return 1;
}

/* the sea's lands without a stored form (the user's report of 2026-11-09, the sea west of Astrakhan): the nearest
 * form with the missing corners' quarters of the one-corner forms; code c's image has colour c % 15 + 1 */
static void test_sea_corners(void)
{
    static PsnesMapArt b;
    const PsnesMapArt *a = &g_art;
    PsnesSq q;
    sq_sea(&q);
    q.tn[4] = q.tn[6] = q.tn[1] = 2;    /* S, W and NE: 1C */
    CHECK(psnes_map_code(a, &q) == 0x17u, "S + W + NE: the code of S + W (%02X)", psnes_map_code(a, &q));
    psnes_map_draw(a, &q, 1, g_out);
    CHECK(quarters(g_out, 6u * 16u + 9u, 6u * 16u + 13u, 6u * 16u + 9u, 6u * 16u + 9u),
          "S + W + NE: S + W (17) with the top right of NE (0C), in the odd row (%u %u)", g_out[0], g_out[8]);
    sq_sea(&q);
    q.tn[0] = q.tn[2] = q.tn[5] = 2;    /* N, E and SW: 43 */
    psnes_map_draw(a, &q, 1, g_out);
    CHECK(quarters(g_out, 7u * 16u + 10u, 7u * 16u + 10u, 7u * 16u + 7u, 7u * 16u + 10u),
          "N + E + SW: N + E (18) with the bottom left of SW (06)");
    sq_sea(&q);
    q.tn[1] = q.tn[5] = 2;              /* NE and SW: 50 */
    psnes_map_draw(a, &q, 1, g_out);
    CHECK(quarters(g_out, 7u * 16u + 7u, 7u * 16u + 13u, 7u * 16u + 7u, 7u * 16u + 7u),
          "NE + SW: SW (06) with the top right of NE (0C)");
    sq_sea(&q);
    q.tn[3] = q.tn[7] = 2;              /* SE and NW: A0 */
    psnes_map_draw(a, &q, 1, g_out);
    CHECK(quarters(g_out, 6u * 16u + 14u, 6u * 16u + 6u, 6u * 16u + 6u, 6u * 16u + 6u),
          "SE + NW: SE (05) with the top left of NW (0D)");
    sq_sea(&q);
    q.tn[6] = q.tn[1] = 2;              /* W and NE: a stored form (27), drawn whole */
    psnes_map_draw(a, &q, 1, g_out);
    CHECK(all(g_out, 6u * 16u + 10u), "W + NE: its own form (27), unchanged");
    /* with the special: the special forms' quarters (86 with 8C's top right) in the specials' row */
    b = g_art;
    b.base[0x86] = 0x87;                /* colour 15 */
    b.base[0x8C] = 0x8D;                /* colour 6 */
    sq_sea(&q);
    q.tn[1] = q.tn[5] = 2;
    q.special = 1;
    CHECK(psnes_map_code(&b, &q) == 0x86u, "NE + SW, a special: SW's special (%02X)", psnes_map_code(&b, &q));
    psnes_map_draw(&b, &q, 1, g_out);
    CHECK(quarters(g_out, 4u * 16u + 15u, 4u * 16u + 6u, 4u * 16u + 15u, 4u * 16u + 15u),
          "NE + SW, a special: 86 with the top right of 8C, in the specials' row (%u %u)", g_out[0], g_out[8]);
}

static void test_font(void)
{
    CHECK(psnes_font_code('0') == 0x01u && psnes_font_code('9') == 0x0Au && psnes_font_code('A') == 0x0Bu &&
              psnes_font_code('Z') == 0x24u && psnes_font_code('a') == 0x25u && psnes_font_code('z') == 0x3Eu,
          "the in-game font's letters and digits");
    CHECK(psnes_font_code('(') == 0x4Au && psnes_font_code(')') == 0x4Bu && psnes_font_code(';') == 0x4Cu &&
              psnes_font_code('/') == 0x49u,
          "the brackets and the semicolon (the glyphs at 4Ah..4Ch)");
    CHECK(psnes_font_code('.') == 0x3Fu && psnes_font_code('+') == 0x4Fu && psnes_font_code(' ') == 0u &&
              psnes_font_code(0xE9) == 0u,
          "its signs; a blank for the rest");
}

static void test_play(void)
{
    PresentFrame core;
    PresentFrame *f;
    PresentRect d = {0, 0, 0, 0};
    PsnesBlink b;
    int32_t i;
    int same = 1;
    memset(&b, 0, sizeof b);
    present_frame_init(&core, 64, 48);
    for (i = 0; i < 64 * 48; i++) core.px[i] = (uint32_t)i * 2654435761u;
    CHECK(psnes_play_frame() == NULL, "no play frame before an update");
    CHECK(psnes_play_update(&g_art, g_rom, NULL, &d, 0u, &b, NULL) == 0, "no core frame: no play frame");
    CHECK(psnes_play_update(&g_art, g_rom, &core, &d, 0u, &b, NULL) == 1 && (f = psnes_play_frame()) != NULL &&
              f->w == 64 && f->h == 48,
          "the play frame of the core frame's size");
    f = psnes_play_frame();
    for (i = 0; i < 64 * 48; i++)
        if (f->px[i] != core.px[i]) same = 0;
    CHECK(same && f->damage.r == 64 && f->damage.b == 48, "a new frame takes the core frame whole (no map)");
    memset(&f->damage, 0, sizeof f->damage);
    core.px[10 * 64 + 20] = 1u;
    core.px[40 * 64 + 60] = 2u;
    d.l = 16;
    d.t = 8;
    d.r = 24;
    d.b = 12;
    (void)psnes_play_update(&g_art, g_rom, &core, &d, 0u, &b, NULL);
    CHECK(f->px[10 * 64 + 20] == 1u && f->px[40 * 64 + 60] != 2u && f->damage.l == 16 && f->damage.b == 12,
          "the core's damage only");
    psnes_play_reset();
    psnes_play_free();
    CHECK(psnes_play_frame() == NULL, "freed");
    present_frame_free(&core);
}

#define C_FILL 0x009C9CACu
#define C_INK 0x00202931u
#define C_SHADOW 0x00E6E6E6u
#define C_GRAY 0x00837B8Bu
#define C_DARK 0x00625A6Au
#define C_DARKER 0x0041314Au
#define C_RED 0x009C0829u

static void set_item(PsnesMenuItem *it, const char *text, const char *accel, uint16_t flags, int mnemonic,
                     int32_t l, int32_t t, int32_t r, int32_t b)
{
    memset(it, 0, sizeof *it);
    (void)snprintf(it->text, sizeof it->text, "%s", text);
    (void)snprintf(it->accel, sizeof it->accel, "%s", accel);
    it->flags = flags;
    it->mnemonic = (int16_t)mnemonic;
    it->r.l = l;
    it->r.t = t;
    it->r.r = r;
    it->r.b = b;
}

static uint32_t px_at(const PresentFrame *f, int32_t x, int32_t y)
{
    return f->px[(size_t)y * (size_t)f->w + (size_t)x] & 0xFFFFFFu;
}

static void test_menu(void)
{
    static PsnesMenuModel m;
    PresentFrame f;
    PresentRect r[4];
    int32_t y;
    const uint32_t *px = NULL;
    int32_t cx, cy, cw, ch;
    /* 'A' (code 0Bh: tiles 11 and 27): its stroke in column 1, its shadow in column 2, rows 3..13 */
    for (y = 3; y < 14; y++) {
        uint32_t o = 0x120000u + (uint32_t)(y < 8 ? 11 : 27) * 16u + (uint32_t)(y % 8) * 2u;
        g_rom[o] = 0x40u;
        g_rom[o + 1u] = 0x20u;
    }
    memset(&m, 0, sizeof m);
    m.bar.r = 80;
    m.bar.b = 19;
    m.nbarvis = 2;
    m.barvis[0] = m.bar;
    m.barvis[0].r = 60;
    m.barvis[1] = m.bar;
    m.barvis[1].l = 70;
    m.ntitles = 2;
    m.sel = 0;
    set_item(&m.title[0], "A", "", 0u, 0, 0, 0, 24, 18);
    set_item(&m.title[1], "AA", "", 1u, -1, 24, 0, 48, 18);
    m.npop = 1;
    m.pop[0].frame.l = 8;
    m.pop[0].frame.t = 20;
    m.pop[0].frame.r = 80;
    m.pop[0].frame.b = 66;
    m.pop[0].n = 3;
    m.pop[0].sel = 2;
    set_item(&m.pop[0].item[0], "A", "A", PSNES_MF_CHECKED, -1, 9, 21, 79, 39);
    set_item(&m.pop[0].item[1], "", "", PSNES_MF_SEPARATOR, -1, 9, 39, 79, 47);
    set_item(&m.pop[0].item[2], "A", "", 1u | PSNES_MF_POPUP, -1, 9, 47, 79, 65);
    present_frame_init(&f, 90, 70);
    for (y = 0; y < 70 * 90; y++) f.px[y] = 0x123456u;
    psnes_menu_draw(&f, g_rom, &m);
    CHECK(px_at(&f, 40, 0) == C_SHADOW && px_at(&f, 40, 10) == C_FILL && px_at(&f, 40, 17) == C_DARK &&
              px_at(&f, 40, 18) == 0u,
          "the bar: its white top row, the fill, its dark and black bottom rows");
    CHECK(px_at(&f, 65, 10) == 0x123456u && px_at(&f, 59, 10) == C_FILL && px_at(&f, 70, 10) == C_FILL,
          "only over its visible parts (a window over the bar keeps its pixels)");
    CHECK(px_at(&f, 9, 4) == C_RED && px_at(&f, 10, 4) == C_SHADOW && px_at(&f, 9, 16) == C_RED &&
              px_at(&f, 10, 16) == C_RED && px_at(&f, 29, 5) == C_GRAY && px_at(&f, 37, 5) == C_GRAY,
          "the titles centred: the chosen one red with its mnemonic underlined, a grayed one gray");
    CHECK(px_at(&f, 8, 20) == 0u && px_at(&f, 9, 21) == C_DARK && px_at(&f, 10, 22) == C_SHADOW &&
              px_at(&f, 11, 23) == 0u && px_at(&f, 12, 24) == 0u && px_at(&f, 13, 23) == C_SHADOW &&
              px_at(&f, 76, 23) == 0u && px_at(&f, 11, 62) == 0u && px_at(&f, 76, 62) == 0u,
          "the box's corners (entry 10h, mirrored): the bolts");
    CHECK(px_at(&f, 40, 20) == 0u && px_at(&f, 40, 22) == C_SHADOW && px_at(&f, 40, 23) == C_DARKER &&
              px_at(&f, 10, 40) == C_SHADOW && px_at(&f, 77, 40) == C_SHADOW && px_at(&f, 40, 63) == C_SHADOW &&
              px_at(&f, 40, 30) == C_FILL,
          "its edges (entries 11h, 12h) and fill");
    CHECK(px_at(&f, 26, 26) == C_INK && px_at(&f, 27, 26) == C_SHADOW && px_at(&f, 57, 26) == C_INK &&
              px_at(&f, 21, 29) == C_INK && px_at(&f, 22, 30) == C_SHADOW,
          "an item after the check marks' column (its row spread into the box), its accelerator right-aligned, "
          "its check mark");
    CHECK(px_at(&f, 40, 42) == C_DARK && px_at(&f, 40, 43) == C_SHADOW, "a separator's two rows");
    CHECK(px_at(&f, 26, 47) == C_RED && px_at(&f, 27, 47) == C_FILL && px_at(&f, 66, 50) == C_RED &&
              px_at(&f, 70, 54) == C_SHADOW,
          "the chosen grayed item red without its shadow; a popup item's triangle");
    CHECK(psnes_menu_rects(&m, r, 4) == 2 && r[0].r == 80 && r[1].l == 8 && r[1].b == 66,
          "the bar and the popup");
    /* a popup too narrow for the edition's advance: the letters closed up */
    memset(&m, 0, sizeof m);
    m.sel = -1;
    m.npop = 1;
    m.pop[0].frame.r = 40;
    m.pop[0].frame.b = 20;
    m.pop[0].n = 1;
    m.pop[0].sel = -1;
    set_item(&m.pop[0].item[0], "AAAA", "", 0u, -1, 1, 1, 39, 19);
    for (y = 0; y < 70 * 90; y++) f.px[y] = 0x123456u;
    psnes_menu_draw(&f, g_rom, &m);
    CHECK(px_at(&f, 8, 5) == C_INK && px_at(&f, 9, 5) == C_SHADOW && px_at(&f, 11, 5) == C_INK &&
              px_at(&f, 25, 5) == C_FILL &&
              px_at(&f, 40, 5) == 0x123456u,
          "closed up: three pixels a letter (its inked columns and one), nothing outside the box");
    CHECK(psnes_menu_read(&m, 0u) == 0 && m.sel == -1 && m.ntitles == 0 && m.npop == 0, "no window: no bar");
    CHECK(psnes_play_mirror(1u, &cx, &cy, &cw, &ch, &px) == 0, "no mirror before the map");
    present_frame_free(&f);
}

/* the names' text into an index image, clipped (psnes_text_ix; record 15) */
static void test_text_ix(void)
{
    uint8_t px[20 * 32];
    PresentRect clip = {0, 0, 31, 20};
    memset(px, 7, sizeof px);
    psnes_text_ix(g_rom, "A", -1, 0, px, 32, &clip);
    psnes_text_ix(g_rom, "A", 29, 0, px, 32, &clip);
    CHECK(px[3 * 32 + 0] == PSNES_IX_LABEL && px[3 * 32 + 1] == PSNES_IX_BLACK && px[13 * 32 + 0] == PSNES_IX_LABEL &&
              px[2 * 32 + 0] == 7u && px[14 * 32 + 0] == 7u,
          "a name's stroke and shadow as the label's and black's indices");
    CHECK(px[5 * 32 + 30] == PSNES_IX_LABEL && px[5 * 32 + 31] == 7u, "clipped (the shadow beyond the clip not drawn)");
}

/* a pixel of the status bar's entry t (C4:1B34, 4 bits a pixel) */
static void put_entry(unsigned t, unsigned row, unsigned col, unsigned v)
{
    uint8_t *d = g_rom + AT(0xC4, 0x1B34) + (t - 0x10u) * 32u;
    unsigned k;
    for (k = 0; k < 4u; k++) {
        uint8_t *b = d + (k >> 1) * 16u + 2u * row + (k & 1u);
        if (v >> k & 1u) *b = (uint8_t)(*b | 0x80u >> col);
    }
}

#define SW 200
#define SH 300
#define SAT(x, y) ((size_t)(y) * SW + (size_t)(x))

/* the Status window's panels and drawing (psnes_status.h; record 16) */
static void test_status(void)
{
    static PsnesStatusModel m;
    static uint32_t core[SW * SH], px[SW * SH];
    PresentRect pal, info, unit;
    uint8_t idx[PSNES_SQ * PSNES_SQ];
    size_t i;
    psnes_status_rects(SW, SH, &pal, &info, &unit);
    CHECK(pal.l == 30 && pal.t == 11 && pal.r == 169 && pal.b == 39 && info.t == 51 && info.b == 89 &&
              unit.t == 101 && unit.r == 169 && unit.b == 289,
          "the panels of a 200 x 300 client (si 10): %d %d %d %d, %d %d, %d %d", pal.l, pal.t, pal.r, pal.b, info.t,
          info.b, unit.t, unit.b);
    psnes_status_rects(100, 200, &pal, &info, &unit);
    CHECK(pal.l == -20 && pal.t == 1 && pal.r == 119 && info.t == 31 && unit.t == 71 && unit.b == 199,
          "a small client: di below zero (toward zero), si 0");
    /* the entries: '1' (21h row 6 shadow, 31h row 0 stroke), the point, B and C, the signs, the bulb */
    put_entry(0x21u, 6u, 3u, 2u);
    put_entry(0x31u, 0u, 3u, 1u);
    put_entry(0x18u, 5u, 2u, 1u);
    put_entry(0x2Au, 0u, 0u, 1u);
    put_entry(0x2Bu, 1u, 1u, 1u);
    put_entry(0x2Eu, 3u, 4u, 0xCu);
    put_entry(0x2Fu, 2u, 2u, 5u);
    put_entry(0x2Fu, 0u, 0u, 3u);
    put_entry(0x2Cu, 1u, 0u, 9u);
    put_entry(0x3Cu, 7u, 7u, 0xEu);
    for (i = 0; i < SW * SH; i++) core[i] = 0x00100000u + (uint32_t)i;
    core[SAT(168, 88)] = 0x00C0C0C0u;   /* the info panel's fill (its last inner pixel) */
    core[SAT(150, 66)] = 0x00C0C0C0u;   /* in the warming sign: the panel's fill, not copied */
    memset(&m, 0, sizeof m);
    m.civ.valid = 1;
    m.civ.n = 3;
    m.civ.line[0].x = 34;
    m.civ.line[0].y = 53;
    strcpy(m.civ.line[0].s, "A1");
    m.civ.line[1].x = 34;
    m.civ.line[1].y = 65;
    strcpy(m.civ.line[1].s, "1 BC");
    m.civ.line[2].x = 34;
    m.civ.line[2].y = 77;
    strcpy(m.civ.line[2].s, "1.1#$");
    m.civ.research = 2;
    m.civ.rx = 129;
    m.civ.ry = 65;
    m.civ.warming = 1;
    m.civ.wx = 149;
    m.civ.wy = 65;
    m.unit.valid = 1;
    m.unit.n = 1;
    m.unit.line[0].x = 34;
    m.unit.line[0].y = 105;
    strcpy(m.unit.line[0].s, "A");
    m.unit.nicon = 1;
    m.unit.icon[0].x = 32;
    m.unit.icon[0].y = 120;
    m.unit.icon[0].type = 1u;           /* the militia: a dot at (3, 3) */
    psnes_status_draw(px, SW, SH, &m, &g_art, g_rom, core);
    CHECK(px[SAT(0, 0)] == 0x00292129u && px[SAT(5, 150)] == 0x00292129u, "the surround");
    CHECK(px[SAT(100, 47)] == 0u && px[SAT(100, 49)] == PSNES_MENU_SHADOW && px[SAT(110, 88)] == PSNES_MENU_FILL,
          "the info panel's box: its frame four pixels outside the core's border, the fill inside");
    CHECK(px[SAT(100, 7)] == 0u && px[SAT(36, 17)] == core[SAT(36, 17)] && px[SAT(31, 12)] == core[SAT(31, 12)] &&
              px[SAT(168, 38)] == core[SAT(168, 38)] && px[SAT(30, 12)] != core[SAT(30, 12)],
          "the palace panel: the box round the core's fill, which is kept");
    CHECK(px[SAT(35, 53)] == PSNES_MENU_INK && px[SAT(36, 53)] == PSNES_MENU_SHADOW &&
              px[SAT(35, 63)] == PSNES_MENU_INK && px[SAT(35, 64)] != PSNES_MENU_INK,
          "a letter in the in-game font, its cell three pixels above the core's origin");
    CHECK(px[SAT(45, 57)] == PSNES_MENU_INK && px[SAT(45, 55)] == PSNES_MENU_SHADOW,
          "a big digit: the upper entry's rows 6 and 7 over the lower one");
    CHECK(px[SAT(50, 69)] == PSNES_MENU_INK && px[SAT(59, 70)] == PSNES_MENU_INK, "the era in small capitals");
    CHECK(px[SAT(44, 86)] == PSNES_MENU_INK && px[SAT(62, 84)] == 0x00E7BD00u && px[SAT(68, 83)] == 0x00635A6Bu &&
              px[SAT(66, 81)] == PSNES_MENU_FILL,
          "the point between digits, the population and gold signs (the fill's colour left)");
    CHECK(px[SAT(133, 65)] == 0u && px[SAT(140, 79)] == 0x00EFC608u, "the research bulb at the core's sign");
    CHECK(px[SAT(151, 66)] == core[SAT(151, 66)] && px[SAT(150, 66)] == PSNES_MENU_FILL &&
              px[SAT(165, 66)] != core[SAT(165, 66)],
          "the warming sign: the core's 16 x 16 less its panel's fill");
    CHECK(px[SAT(35, 105)] == PSNES_MENU_INK, "the unit panel's line");
    memset(idx, 0, sizeof idx);
    (void)psnes_map_unit(&g_art, 0, 1u, 0u, 0, idx);
    CHECK(idx[3 * PSNES_SQ + 3] != 0u && px[SAT(38, 126)] == g_art.rgb[idx[3 * PSNES_SQ + 3]] &&
              px[SAT(39, 127)] == px[SAT(38, 126)] && px[SAT(40, 128)] == PSNES_MENU_FILL,
          "a unit as the edition's object, each pixel 2 x 2, its colour 0 left");
    m.civ.valid = 0;
    m.unit.valid = 0;
    psnes_status_draw(px, SW, SH, &m, &g_art, g_rom, core);
    CHECK(px[SAT(100, 70)] == core[SAT(100, 70)] && px[SAT(169, 89)] == core[SAT(169, 89)] &&
              px[SAT(30, 101)] == core[SAT(30, 101)] && px[SAT(100, 7)] == 0x00292129u,
          "no content yet: the core's panels, borders included");
}

/* pixel (c, r) of the World Map's entry e (D2:9916: rows 0..3 of planes 0..3, then 4..7; bits 7..4) as v */
static void put_mini(unsigned e, unsigned r, unsigned c, unsigned v)
{
    uint8_t *t = g_rom + AT(0xD2, 0x9916) + 32u * e;
    unsigned k;
    for (k = 0; k < 8u; k++) {
        uint8_t *b = t + 16u * (k >> 2) + 8u * ((k >> 1) & 1u) + 2u * r + (k & 1u);
        *b = (uint8_t)((*b & ~(0x80u >> c)) | ((v >> k & 1u) != 0u ? 0x80u >> c : 0u));
    }
}

static void put_mini_rows(unsigned e, const uint8_t v[16])
{
    unsigned i;
    for (i = 0; i < 16u; i++) put_mini(e, i / 4u, i % 4u, v[i]);
}

#define WW 200
#define WH 120
#define WAT(x, y) ((size_t)(y) * WW + (size_t)(x))

/* the World Map's art, entries and drawing (psnes_world.h; record 17) */
static void test_world(void)
{
    static const uint8_t coast[16] = {0x4E, 0x4E, 0x48, 0x45, 0x4D, 0x4C, 0x48, 0x46,
                                      0x4D, 0x4C, 0x45, 0x46, 0x4E, 0x4D, 0x47, 0x44};
    static const uint8_t city[16] = {0x33, 0x33, 0x33, 0x33, 0x33, 0x3F, 0x3F, 0x33,
                                     0x33, 0x3F, 0x3F, 0x33, 0x33, 0x33, 0x33, 0x33};
    static PsnesWorldArt w;
    static PsnesWorldModel m;
    static uint32_t px[WW * WH];
    uint8_t sea[16], unseen[16];
    int x, y;
    memset(sea, 0x4E, sizeof sea);
    memset(unseen, 0x6F, sizeof unseen);
    put_mini_rows(7u, sea);
    put_mini_rows(0x20u, coast);
    put_mini_rows(0x5Au, city);
    put_mini_rows(PSNES_WORLD_UNSEEN, unseen);
    g_rom[AT(0xC2, 0xF413)] = 7u;                       /* the open sea */
    g_rom[AT(0xC2, 0xF413) + 0x80u] = 7u;               /* its special: its own entry */
    g_rom[AT(0xC2, 0xF413) + 0x45u] = 0x20u;
    g_rom[AT(0xC2, 0xF413) + 0x0Eu] = 0x10u;            /* 8Eh none: the plain code's */
    g_rom[AT(0xC2, 0xF413) + 0x10u] = 0x11u;
    g_rom[AT(0xC2, 0xF413) + 0x90u] = 0x58u;            /* a city's entry: the plain code's */
    put_word(AT(0xD2, 0xA516) + 2u * 0x4Eu, 0x7C00u);
    put_word(AT(0xD2, 0xA516) + 2u * 0x48u, 0x001Fu);
    put_word(AT(0xD2, 0xA516) + 2u * 0x4Du, 0x03E0u);
    put_word(AT(0xD2, 0xA516) + 2u * 0x45u, 0x0210u);
    put_word(AT(0xD2, 0xA516) + 2u * 0x6Fu, 0x0421u);
    put_word(AT(0xD2, 0xA516) + 2u * 0x6Du, 0x7FFFu);   /* replaced by black */
    put_word(AT(0xC2, 0xF20A) + 2u * 2u, 0x1234u);      /* the third tribe's colour: 33h */
    CHECK(!psnes_world_art_init(&w, g_rom, AT(0xD2, 0xA516) + 255u) && !w.ok, "an image too small");
    CHECK(psnes_world_art_init(&w, g_rom, ROM_SIZE) && w.ok, "read");
    CHECK(w.px[0x20][0] == 0x4Eu && w.px[0x20][2] == 0x48u && w.px[0x20][15] == 0x44u && w.px[0x5A][5] == 0x3Fu,
          "the entries' 8-bit colour numbers, planes 4..7 in the second half");
    CHECK(w.one[0x20] == 0x4Eu && w.four[0x20][0] == 0x4Eu && w.four[0x20][1] == 0x48u && w.four[0x20][2] == 0x4Du &&
              w.four[0x20][3] == 0x45u && w.one[0x5A] == 0x33u,
          "the most frequent colour of the entry and of each quarter, a tie to the first");
    CHECK(w.rgb[0x4E] == psnes_ppu_xrgb(0x7C00u) && w.rgb[0x33] == psnes_ppu_xrgb(0x1234u) && w.rgb[0x6D] == 0u,
          "the colours, the civilizations' and the cross's dark half");
    CHECK(psnes_world_entry(&w, 1, 0, 0, 0x45u) == PSNES_WORLD_UNSEEN && psnes_world_entry(&w, 0, 1, 3, 0u) == 0x5Au &&
              psnes_world_entry(&w, 0, 1, 0, 0u) == 0x5Fu && psnes_world_entry(&w, 0, 0, 0, 0x45u) == 0x20u &&
              psnes_world_entry(&w, 0, 0, 0, 0x80u) == 7u && psnes_world_entry(&w, 0, 0, 0, 0x8Eu) == 0x10u &&
              psnes_world_entry(&w, 0, 0, 0, 0x90u) == 0x11u,
          "the entries of an unseen square, the cities, the codes and the specials' fallback");
    memset(&m, 0, sizeof m);
    for (y = 0; y < PSNES_WORLD_H; y++)
        for (x = 0; x < PSNES_WORLD_W; x++) m.sq[y][x] = 7u;
    m.sq[0][0] = 0x20u;
    m.sq[49][79] = PSNES_WORLD_UNSEEN;
    m.scale = 2;
    m.ox = 10;
    m.oy = 6;
    m.nframe = 1;
    m.frame[0].l = 30;
    m.frame[0].t = 20;
    m.frame[0].r = 60;
    m.frame[0].b = 50;
    psnes_world_draw(px, WW, WH, &m, &w);
    CHECK(px[WAT(10, 6)] == w.rgb[0x4E] && px[WAT(11, 6)] == w.rgb[0x48] && px[WAT(10, 7)] == w.rgb[0x4D] &&
              px[WAT(11, 7)] == w.rgb[0x45] && px[WAT(12, 6)] == w.rgb[0x4E],
          "scale 2: each quarter's colour");
    CHECK(px[WAT(168, 104)] == w.rgb[0x6F] && px[WAT(8, 104)] == w.rgb[0x6F] && px[WAT(8, 6)] == w.rgb[0x4E],
          "the copy 160 pixels to the left");
    CHECK(px[WAT(5, 2)] == 0u && px[WAT(190, 50)] == 0u && px[WAT(50, 110)] == 0u, "black beyond the image");
    CHECK(px[WAT(30, 20)] == 0x00084231u && px[WAT(31, 20)] == 0x00CECECEu && px[WAT(30, 21)] == 0x00CECECEu &&
              px[WAT(31, 21)] == 0x00CECECEu && px[WAT(32, 20)] == 0x00FFFFFFu && px[WAT(30, 22)] == 0x00FFFFFFu &&
              px[WAT(59, 49)] == 0x00084231u && px[WAT(58, 49)] == 0x00CECECEu && px[WAT(45, 49)] == 0x00FFFFFFu &&
              px[WAT(59, 35)] == 0x00FFFFFFu && px[WAT(45, 35)] == w.rgb[0x4E],
          "the view's frame on FrameRect's border, its corners rounded");
    m.scale = 1;
    m.ox = 0;
    m.oy = 0;
    m.sq[0][1] = 0x5Au;
    m.nframe = 0;
    psnes_world_draw(px, WW, WH, &m, &w);
    CHECK(px[WAT(0, 0)] == w.rgb[0x4E] && px[WAT(1, 0)] == w.rgb[0x33] && px[WAT(81, 0)] == w.rgb[0x33] &&
              px[WAT(79, 49)] == w.rgb[0x6F] && px[WAT(0, 50)] == 0u,
          "scale 1: each entry's most frequent colour, the copy 80 pixels to the right");
}

#if CIV_OBSERVER
static PmapSnap g_sn;
static PmapSrc g_src;

static void snap_reset(void)
{
    static const int16_t dx[9] = {0, 0, 1, 1, 1, 0, -1, -1, -1};
    static const int16_t dy[9] = {0, -1, -1, 0, 1, 1, 1, 0, -1};
    int i, x, y;
    memset(&g_sn, 0, sizeof g_sn);
    for (i = 0; i < 256; i++) g_sn.tbm[i] = (int16_t)i;
    memcpy(g_sn.dir_dx, dx, sizeof dx);
    memcpy(g_sn.dir_dy, dy, sizeof dy);
    for (x = 0; x < 80; x++)
        for (y = 0; y < 50; y++) g_sn.scr[y * 320 + x] = 10u;  /* the ocean */
    for (i = 0; i < 128; i++) g_sn.cities[28 * i + 6] = 0xFFu;
    for (i = 0; i < 8 * 128; i++) g_sn.units[12 * i + 3] = 0xFFu;
    memset(g_sn.vis, 0xFF, sizeof g_sn.vis);
    g_sn.human = 1;
    g_sn.viewer_mask = 2;
    g_sn.gen = 1u;
    pmap_src_snap(&g_src, &g_sn);
}

/* city i of the human at (x, y), named names[name], its square's city bit known */
static void put_city(int i, int x, int y, int name, const char *text)
{
    uint8_t *c = g_sn.cities + 28 * i;
    c[4] = (uint8_t)x;
    c[5] = (uint8_t)y;
    c[6] = 0u;
    c[7] = 3u;
    c[8] = 3u;
    c[0x0B] = 1u;
    c[0x16] = (uint8_t)name;
    c[0x1A] = 0xFFu;
    (void)snprintf(g_sn.names + 32 * name, 32, "%s", text);
    g_sn.scr[(y + 100) * 320 + x + 80] = 1u;   /* the human's known improvements: the city */
}

static int square_is(const uint8_t *world, int x, int y)
{
    PsnesSq q;
    int r, c;
    psnes_map_sq(&q, &g_src, x, y);
    psnes_map_draw(&g_art, &q, 1, g_out);
    for (r = 0; r < 32; r++)
        for (c = 0; c < 32; c++)
            if (world[(size_t)(32 * y + r) * 2560u + (size_t)(32 * x + c)] != g_out[(r >> 1) * PSNES_SQ + (c >> 1)])
                return 0;
    return 1;
}

/* the world of the levels out (psnes_zoom.c, record 15) */
static void test_zoom(void)
{
    const uint8_t *w;
    int n;
    snap_reset();
    CHECK(psnes_zoom_world() == NULL, "no world before its first update");
    n = psnes_zoom_update(&g_art, g_rom, &g_src);
    w = psnes_zoom_world();
    CHECK(n == 4000 && w != NULL && square_is(w, 10, 10) && square_is(w, 79, 49) && square_is(w, 0, 0),
          "the first update draws every square as the play frame composes it, 2 x 2 (%d)", n);
    CHECK(psnes_zoom_update(&g_art, g_rom, &g_src) == 0, "the same snapshot: nothing drawn");
    put_city(0, 5, 5, 0, "AA");
    put_city(1, 0, 9, 1, "AAAAAAAA");
    g_sn.gen = 2u;
    pmap_src_snap(&g_src, &g_sn);
    n = psnes_zoom_update(&g_art, g_rom, &g_src);
    CHECK(n > 2 && n < 40 && square_is(w, 5, 5) && square_is(w, 10, 10),
          "two cities: their squares, the neighbours and those under the names drawn again (%d)", n);
    /* "AA" at (32 * 5 + 16 - 8, 32 * 5 + 34): the first letter's stroke in column 1, its shadow in 2, rows 3..13 */
    CHECK(w[(size_t)197 * 2560u + 169u] == PSNES_IX_LABEL && w[(size_t)197 * 2560u + 170u] == PSNES_IX_BLACK &&
              w[(size_t)207 * 2560u + 177u] == PSNES_IX_LABEL,
          "the name under its square in the in-game font");
    /* "AAAAAAAA" from x -16: its first letter at the world's east edge, the third at 0 */
    CHECK(w[(size_t)325 * 2560u + 2545u] == PSNES_IX_LABEL && w[(size_t)325 * 2560u + 1u] == PSNES_IX_LABEL,
          "a name across the date line on both sides");
    g_sn.cities[6] = 0xFFu;
    g_sn.scr[105 * 320 + 85] = 0u;
    g_sn.viewer_mask = 3;               /* the gen unchanged: the new mask draws again */
    pmap_src_snap(&g_src, &g_sn);
    n = psnes_zoom_update(&g_art, g_rom, &g_src);
    CHECK(n > 0 && square_is(w, 5, 6) && square_is(w, 5, 5) && w[(size_t)325 * 2560u + 2545u] == PSNES_IX_LABEL,
          "a city gone: its name's squares drawn again without it, the other name kept (%d)", n);
    psnes_zoom_free();
    CHECK(psnes_zoom_world() == NULL, "freed");
}

/* the World Map window over the frame (psnes_world_update; record 17) */
static void test_world_update(void)
{
    PmapSmMap sm;
    PresentFrame f;
    PresentRect d;
    size_t i;
    snap_reset();
    (void)psnes_world_art_init(&g_art.world, g_rom, ROM_SIZE);
    memset(&sm, 0, sizeof sm);
    sm.usable = 1u;
    sm.drawn = 1u;
    sm.hwnd = 7u;
    sm.cx = 20;
    sm.cy = 10;
    sm.cw = 200;
    sm.ch = 120;
    sm.nvis = 1;
    sm.vis[0].l = 20;                   /* the client's left half visible */
    sm.vis[0].t = 10;
    sm.vis[0].r = 120;
    sm.vis[0].b = 130;
    sm.fl = 40;
    sm.ft = 20;
    sm.fr = 70;
    sm.fb = 44;
    sm.scale = 2;
    sm.view_left = 10;
    sm.view_top = 5;
    pmap_test_smmap(&sm);
    present_frame_init(&f, 300, 200);
    for (i = 0; i < 300u * 200u; i++) f.px[i] = 0x00123456u;
    psnes_world_force();
    CHECK(psnes_world_update(&f, &g_art, &g_src, NULL, -1, -1) == 1, "the World Map drawn");
    /* the image's origin on the client (40 - 20, 20 - 10): square (0, 0) at the screen's (40, 20) */
    CHECK(f.px[20 * 300 + 40] == g_art.world.rgb[0x4E] && f.px[125 * 300 + 50] == 0u &&
              f.px[30 * 300 + 60] == 0x00084231u && f.px[30 * 300 + 62] == 0x00FFFFFFu,
          "the sea's entry at the image's origin, black below it, the frame at the core's");
    CHECK(f.px[50 * 300 + 130] == 0x00123456u && f.px[5 * 300 + 40] == 0x00123456u,
          "nothing beyond the visible region");
    CHECK(psnes_world_update(&f, &g_art, &g_src, NULL, -1, -1) == 0, "unchanged: nothing drawn");
    d.l = 0;
    d.t = 0;
    d.r = 25;
    d.b = 15;
    CHECK(psnes_world_update(&f, &g_art, &g_src, &d, -1, -1) == 1, "the core's damage on the client: shown again");
    CHECK(psnes_world_update(&f, &g_art, &g_src, NULL, 0, 0) == 1 && f.px[20 * 300 + 40] == g_art.world.rgb[0] &&
              f.px[20 * 300 + 42] == g_art.world.rgb[0x4E],
          "the blinking cross on its square");
    sm.drawn = 0u;
    pmap_test_smmap(&sm);
    CHECK(psnes_world_update(&f, &g_art, &g_src, NULL, -1, -1) == 0, "not drawn by the core: the core's");
    pmap_test_smmap(NULL);
    psnes_world_free();
    present_frame_free(&f);
}
#endif

int main(int argc, char **argv)
{
    long live0 = hh_live_allocs;
    if (argc < 3) {
        printf("usage: test_psnes_map <gamedata> <outdir>\n");
        return 2;
    }
    (void)argv;
    g_rom = (uint8_t *)calloc(1, ROM_SIZE);
    if (g_rom == NULL) return 2;
    build_rom();
    test_art();
    test_codes();
    test_draw();
    test_sea_corners();
    test_font();
    test_play();
    test_menu();
    test_text_ix();
    test_status();
    test_world();
#if CIV_OBSERVER
    test_zoom();
    test_world_update();
#endif
    free(g_rom);
    CHECK(hh_live_allocs == live0, "host allocations at the end: %ld", hh_live_allocs - live0);
    return pdos_check_finish("test_psnes_map");
}
