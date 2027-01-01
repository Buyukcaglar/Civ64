/*
 * test_psnes_city.c - the SNES graphics' city screen (OPT-GFX-SNES-04, sixth part; docs/snes-graphics-record.md
 * 18..21): the pages' BG1 entries for a model (present/psnes_city_page.c: the boxes, the year and its era, the
 * population, the citizens, the turns, the money bags, the shield box's cells, rest and need; the City Display's
 * frame, food box, lower rows with their bars, its big digits; the Armed Forces Display's box), the worked squares'
 * icon blocks, the pages and the City Menu drawn from a hand-made image laid out as the cartridge's (the line offset
 * of the console's display, the palettes, a building icon's palette table, a wonder's icon, the font, a unit as the
 * map's object), and the controls' places; the build list (record 21): the core's labels read, its map against the
 * dump, its lines drawn, its controls, the bridge idle; the buy and sell questions (record 22): the core's texts
 * read, the box against the dump, drawn over the list, their buttons.
 * No byte of the cartridge is in the repository: the image is written here.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../platform/w16/host.h"
#include "../present/psnes_city.h"
#include "../present/psnes_menu.h"
#include "../present/psnes_ppu.h"
#include "../present/psnes_production.h"
#include "headless/host_headless.h"
#include "pdos_check.h"

#define ROM_SIZE 0x180000u
#define AT(b, a) ((((uint32_t)(b) & 0x3Fu) << 16) | (uint32_t)(a))
#define E(t, p) ((uint16_t)((unsigned)(t) | (unsigned)(p) << 10))
#define HF 0x4000u
#define VF 0x8000u
#define FILL E(0x0B3u, 0)

static uint8_t *g_rom;
static uint16_t g_map[28][32];
static uint32_t g_px[PSNES_PPU_W * PSNES_PPU_LINES];

static void put_word(uint32_t o, unsigned v)
{
    g_rom[o] = (uint8_t)(v & 0xFFu);
    g_rom[o + 1u] = (uint8_t)(v >> 8);
}

/* pixel (x, y) of the 4-bit tile at o set to colour v */
static void tile_px(uint32_t o, unsigned x, unsigned y, unsigned v)
{
    unsigned b = 0x80u >> x, i;
    static const unsigned plane[4] = {0u, 1u, 16u, 17u};
    for (i = 0; i < 4u; i++) {
        uint8_t *d = g_rom + o + plane[i] + 2u * y;
        *d = (uint8_t)((v >> i & 1u) ? (*d | b) : (*d & ~b));
    }
}

static uint32_t px(int x, int y)
{
    return g_px[(size_t)y * PSNES_PPU_W + (size_t)x];
}

static void base_model(PsnesCityModel *m)
{
    memset(m, 0, sizeof *m);
    strcpy(m->name, "A");
    m->owner = 1;
    m->year = -3540;
    m->size = 2;
    m->production = 0;
    m->stored = 34;
    m->box = 40;
    m->surplus = 1;
    m->nbuild = 1;
    m->build[0] = 1;
    m->nunits = 1;
    m->unit[0] = 1;
}

static void test_frame(void)
{
    int c;
    psnes_city_map(g_map, NULL);
    for (c = 0; c < 32 && g_map[0][c] == E(0x01Au, 6); c++) {
    }
    CHECK(c == 32, "row 0: the dark line, entry 01Ah in palette 6");
    CHECK(g_map[1][0] == E(0x0B0u, 0) && g_map[1][5] == E(0x0B1u, 0) && g_map[1][31] == (E(0x0B0u, 0) | HF) &&
              g_map[3][0] == E(0x0B2u, 0) && g_map[3][31] == (E(0x0B2u, 0) | HF) && g_map[3][9] == FILL,
          "the top box's top edge, sides and fill");
    CHECK(g_map[6][0] == (E(0x0B0u, 0) | VF) && g_map[6][31] == (E(0x0B0u, 0) | VF | HF) &&
              g_map[6][1] == E(0x001u, 0) && g_map[6][2] == E(0x002u, 0) && g_map[6][29] == (E(0x002u, 0) | HF) &&
              g_map[6][30] == (E(0x001u, 0) | HF) && g_map[6][10] == (E(0x0B1u, 0) | VF),
          "its bottom edge with the arrows' tabs");
    CHECK(g_map[10][0] == E(0x003u, 0) && g_map[10][19] == E(0x007u, 0) && g_map[10][20] == E(0x006u, 0) &&
              g_map[10][21] == E(0x01Cu, 1) && g_map[10][25] == E(0x020u, 1) && g_map[10][26] == E(0x021u, 0) &&
              g_map[10][30] == E(0x025u, 0) && g_map[10][31] == (E(0x0B2u, 0) | HF),
          "the line under the production: \"change\" in palette 1, \"buy\" in palette 0");
    CHECK(g_map[11][1] == E(0x0B4u, 0) && g_map[12][1] == E(0x0B5u, 0) && g_map[19][1] == (E(0x0B5u, 0) | VF) &&
              g_map[20][1] == (E(0x0B4u, 0) | VF) && g_map[15][1] == FILL && g_map[15][20] == E(0x008u, 0),
          "the list's scroll marks and the divider");
    CHECK(g_map[21][0] == E(0x003u, 0) && g_map[21][16] == (E(0x005u, 0) | VF) && g_map[21][20] == E(0x005u, 0) &&
              g_map[21][31] == (E(0x003u, 0) | HF) && g_map[24][16] == E(0x008u, 0) &&
              g_map[27][16] == (E(0x004u, 0) | VF) && g_map[27][31] == (E(0x0B0u, 0) | VF | HF),
          "the two lower boxes");
    CHECK(g_map[19][21] == E(0x080u, 0) && g_map[19][23] == E(0x084u, 0) && g_map[20][21] == E(0x086u, 0) &&
              g_map[20][26] == E(0x08Cu, 0) && g_map[19][30] == E(0x05Eu, 0) && g_map[20][30] == E(0x05Eu, 0),
          "rest and need with their shields");
}

static void test_model(void)
{
    PsnesCityModel m;
    base_model(&m);
    psnes_city_map(g_map, &m);
    CHECK(g_map[2][1] == E(0x0C3u, 0) && g_map[2][2] == E(0x0C5u, 0) && g_map[2][4] == E(0x0C0u, 0) &&
              g_map[3][1] == E(0x0D3u, 0) && g_map[3][4] == E(0x0D0u, 0) && g_map[3][6] == E(0x0CAu, 0) &&
              g_map[3][7] == E(0x0CBu, 0) && g_map[2][6] == FILL,
          "the year in big digits to column 4, BC in the small capitals");
    CHECK(g_map[2][25] == E(0x0C3u, 0) && g_map[2][29] == E(0x0C0u, 0) && g_map[3][29] == E(0x0D0u, 0) &&
              g_map[2][24] == FILL && g_map[3][30] == E(0x0CEu, 0),
          "the population 30000 (size 2) to column 29, its sign");
    CHECK(g_map[4][1] == E(0x0E3u, 6) && g_map[5][1] == E(0x0F3u, 6) && g_map[4][2] == E(0x0E4u, 6) &&
              g_map[4][3] == FILL,
          "two content citizens, a man and a woman");
    CHECK(g_map[8][26] == E(0x0C6u, 0) && g_map[9][26] == E(0x0D6u, 0) && g_map[8][25] == FILL &&
              g_map[9][27] == E(0x009u, 0) && g_map[9][28] == E(0x00Au, 0) && g_map[9][29] == E(0x00Bu, 0),
          "6 turns (6 shields left at 1 a turn)");
    CHECK(g_map[11][18] == E(0x050u, 0) && g_map[11][19] == E(0x051u, 0) && g_map[12][18] == E(0x052u, 0) &&
              g_map[12][19] == E(0x053u, 0) && g_map[13][18] == FILL,
          "the Palace's money bag");
    CHECK(g_map[11][21] == E(0x072u, 0) && g_map[11][22] == E(0x073u, 0) && g_map[12][21] == E(0x00Cu, 0) &&
              g_map[12][22] == E(0x083u, 0) && g_map[12][25] == E(0x00Cu, 0) && g_map[11][27] == E(0x05Eu, 0) &&
              g_map[11][28] == E(0x05Eu, 0) && g_map[12][27] == E(0x05Eu, 0) && g_map[12][28] == E(0x05Eu, 0) &&
              g_map[11][29] == FILL && g_map[13][21] == FILL,
          "34 shields: three tens, four ones in a cell");
    CHECK(g_map[19][29] == E(0x016u, 0) && g_map[19][28] == FILL && g_map[20][28] == E(0x014u, 0) &&
              g_map[20][29] == E(0x010u, 0),
          "rest 6, need 40 in the small digits");
    m.stored = 125;
    m.box = 200;
    psnes_city_map(g_map, &m);
    CHECK(g_map[12][21] == E(0x01Bu, 0) && g_map[12][23] == E(0x00Cu, 0) && g_map[12][25] == E(0x00Cu, 0) &&
              g_map[11][27] == E(0x05Eu, 0) && g_map[11][28] == E(0x09Fu, 0) && g_map[12][27] == E(0x08Eu, 0) &&
              g_map[12][28] == E(0x0AFu, 0) && g_map[11][29] == FILL,
          "125 shields: a hundred, two tens and a five");
    m.stored = 3;
    psnes_city_map(g_map, &m);
    CHECK(g_map[11][21] == E(0x05Eu, 0) && g_map[11][22] == E(0x05Eu, 0) && g_map[12][21] == E(0x05Eu, 0) &&
              g_map[12][22] == FILL,
          "3 shields: the cell's top left, top right and bottom left");
    m.stored = 40;
    m.box = 40;
    psnes_city_map(g_map, &m);
    CHECK(g_map[8][26] == E(0x0C1u, 0) && g_map[9][28] == E(0x00Au, 0) && g_map[9][29] == FILL &&
              g_map[19][29] == E(0x010u, 0),
          "complete: 1 turn (no s), rest 0");
    m.surplus = 0;
    psnes_city_map(g_map, &m);
    CHECK(g_map[8][26] == FILL && g_map[9][27] == FILL, "no surplus: no turns");
    base_model(&m);
    m.year = 1990;
    m.size = 4;
    m.specialists = 2;
    m.specialist_types = 0x0Eu;         /* a taxman, then a scientist */
    m.nbuild = 2;
    m.build[1] = 26;                    /* a wonder: no money bag */
    psnes_city_map(g_map, &m);
    CHECK(g_map[3][6] == E(0x0DAu, 0) && g_map[3][7] == E(0x0DBu, 0), "AD");
    CHECK(g_map[4][1] == E(0x0E3u, 6) && g_map[4][2] == E(0x0E4u, 6) && g_map[4][3] == E(0x0E8u, 6) &&
              g_map[4][4] == E(0x0E9u, 6) && g_map[5][4] == E(0x0F9u, 6),
          "two content, a taxman and a scientist");
    CHECK(g_map[13][18] == FILL && g_map[11][18] == E(0x050u, 0), "a wonder's row has no money bag");
    m.happy = 1;
    m.unhappy = 1;
    m.specialists = 0;
    psnes_city_map(g_map, &m);
    CHECK(g_map[4][1] == E(0x0E1u, 6) && g_map[4][2] == E(0x0E4u, 6) && g_map[4][3] == E(0x0E3u, 6) &&
              g_map[4][4] == E(0x0E6u, 6),
          "happy, content, unhappy in that order, a man at the even places");
    m.happy = 0;
    m.unhappy = 2;
    m.size = 9;
    psnes_city_map(g_map, &m);
    CHECK(g_map[4][7] == E(0x0E3u, 6) && g_map[4][8] == E(0x0E6u, 6) && g_map[4][9] == E(0x0E5u, 6),
          "size 9: 7 content, a woman and a man unhappy (the dump)");
}

static void test_draw(void)
{
    PsnesCityArt a;
    PsnesMapArt *ma = (PsnesMapArt *)calloc(1, sizeof *ma);
    PsnesCityModel m;
    unsigned r;
    if (ma == NULL) return;
    CHECK(psnes_city_art_init(&a, g_rom, 0x100000u) == 0 && a.ok == 0, "an image too small is refused");
    put_word(AT(0xC8, 0x73D3) + 2u, 0x001Fu);          /* palette 0: 1 red (the ink), 3 blue (the fill) */
    put_word(AT(0xC8, 0x73D3) + 6u, 0x7C00u);
    put_word(AT(0xC8, 0x7EFB) + 2u, 0x7FFFu);          /* palette 6: 1 white, 2 red */
    put_word(AT(0xC8, 0x7EFB) + 4u, 0x001Fu);
    put_word(AT(0xD3, 0x23E0) + 2u, 0x001Fu);          /* OBJ palettes 4, 5, 6: colour 1 red, white, green */
    put_word(AT(0xD3, 0x2400) + 2u, 0x7FFFu);
    put_word(AT(0xD3, 0x2420) + 2u, 0x03E0u);
    CHECK(psnes_city_art_init(&a, g_rom, ROM_SIZE) == 1 && a.bg[0][3] == 0x0000FFu && a.obj[2][1] == 0x00FF00u,
          "the palettes as XRGB");
    for (r = 0; r < 8u; r++) {          /* the fill entry 0B3h all colour 3 */
        g_rom[AT(0xC4, 0x1B34) + 3u * 32u + 2u * r] = 0xFFu;
        g_rom[AT(0xC4, 0x1B34) + 3u * 32u + 2u * r + 1u] = 0xFFu;
    }
    tile_px(AT(0xC8, 0x409B) + 0x1Au * 32u, 0u, 0u, 2u);   /* entry 01Ah: row 0 red, row 1 white */
    tile_px(AT(0xC8, 0x409B) + 0x1Au * 32u, 0u, 1u, 1u);
    tile_px(AT(0xC8, 0x409B), 0u, 0u, 3u);                 /* entry 000h (row 28) */
    g_rom[AT(0xD3, 0x2440) + 0u] = 2u;                     /* the Palace in OBJ palette 6, the Granary in 4 */
    tile_px(AT(0xD3, 0x0000) + 32u, 0u, 0u, 1u);           /* icon 0 (the Palace), icon 2 (the Granary) */
    tile_px(AT(0xD3, 0x0000) + 7u * 32u, 0u, 0u, 1u);
    g_rom[AT(0xD3, 0x2458) + 20u] = 1u;                    /* Cure for Cancer (icon 24) in palette 5 */
    tile_px(AT(0xD3, 0x1000) + 13u * 32u, 0u, 0u, 1u);
    tile_px(AT(0xD3, 0x1400) + 32u, 1u, 0u, 1u);           /* the Pyramids (icon 25) */
    tile_px(AT(0xD3, 0x2000), 2u, 0u, 1u);                 /* Women's Suffrage (icon 40): the last pair from tile 0 */
    g_rom[AT(0xD2, 0x0000) + 11u * 16u] = 0x80u;           /* the font's A (code 0Bh): row 0, column 0 */
    ma->first[2] = 0;                   /* type 1 (Militia): image 0, one form; civ 1's colour 2 */
    ma->first[3] = 1;
    ma->unit[0][0] = 5u;
    ma->colour[1] = 2u;
    ma->rgb[(8u + 2u) * 16u + 5u] = 0x123456u;
    base_model(&m);
    m.nbuild = 3;
    m.build[1] = 3;
    m.build[2] = 45;
    m.production = -25;
    psnes_city_draw(g_px, &m, &a, ma);
    CHECK(px(0, 0) == 0xFFFFFFu, "the frame's row 0 is the page's row 1 (the console's display)");
    CHECK(px(40, 103) == 0x0000FFu && px(40, 110) == 0x0000FFu, "the fill at the page's rows 104..111");
    CHECK(px(0, 223) == 0x0000FFu, "the last row: the map's row 28 (entry 0000h)");
    CHECK(px(80, 15) == 0xFF0000u, "the city's name in the ink at (80, 16)");
    CHECK(px(16, 87) == 0x00FF00u && px(16, 103) == 0xFF0000u && px(16, 119) == 0xFFFFFFu,
          "the icons with their palettes: the Palace (6), the Granary (4), Cure for Cancer (5)");
    CHECK(px(17, 63) == 0xFF0000u, "the Pyramids' icon in production");
    psnes_city_icon(g_px, &a, 24 + 16, 200, 180);
    CHECK(px(202, 179) == 0xFF0000u, "Women's Suffrage's icon from the last row pair's tile 0");
    CHECK(px(16, 175) == 0x123456u && px(17, 175) == 0x0000FFu, "a supported unit as the map's object");
    m.production = 1;
    psnes_city_draw(g_px, &m, &a, ma);
    CHECK(px(16, 63) == 0x123456u, "a unit in production");
    psnes_city_draw(g_px, NULL, &a, ma);
    CHECK(px(16, 175) == 0x0000FFu && px(0, 0) == 0xFFFFFFu, "no model: the boxes only");
    free(ma);
}

static void test_hit(void)
{
    PsnesCityModel m;
    int arg = 0;
    base_model(&m);
    m.nbuild = 3;
    m.build[1] = 26;
    m.build[2] = 2;
    CHECK(psnes_city_hit(&m, 168, 80, &arg) == PSNES_CITY_HIT_CHANGE &&
              psnes_city_hit(&m, 207, 87, &arg) == PSNES_CITY_HIT_CHANGE &&
              psnes_city_hit(&m, 208, 84, &arg) == PSNES_CITY_HIT_BUY &&
              psnes_city_hit(&m, 247, 84, &arg) == PSNES_CITY_HIT_BUY &&
              psnes_city_hit(&m, 248, 84, &arg) == PSNES_CITY_HIT_NONE &&
              psnes_city_hit(&m, 200, 88, &arg) == PSNES_CITY_HIT_NONE,
          "change and buy");
    CHECK(psnes_city_hit(&m, 150, 90, &arg) == PSNES_CITY_HIT_SELL && arg == 0, "the first money bag");
    CHECK(psnes_city_hit(&m, 150, 110, &arg) == PSNES_CITY_HIT_NONE, "a wonder's row: nothing");
    CHECK(psnes_city_hit(&m, 159, 135, &arg) == PSNES_CITY_HIT_SELL && arg == 2, "the third row");
    CHECK(psnes_city_hit(&m, 150, 140, &arg) == PSNES_CITY_HIT_NONE, "below the list");
    m.top = 2;
    CHECK(psnes_city_hit(&m, 150, 90, &arg) == PSNES_CITY_HIT_SELL && arg == 2, "the list moved");
    CHECK(psnes_city_hit(&m, 10, 90, &arg) == PSNES_CITY_HIT_UP && psnes_city_hit(&m, 10, 160, &arg) ==
                                                                        PSNES_CITY_HIT_DOWN,
          "the scroll marks");
    CHECK(psnes_city_hit(&m, 12, 40, &arg) == PSNES_CITY_HIT_CITIZEN && arg == 0 &&
              psnes_city_hit(&m, 23, 47, &arg) == PSNES_CITY_HIT_CITIZEN && arg == 1 &&
              psnes_city_hit(&m, 24, 40, &arg) == PSNES_CITY_HIT_NONE,
          "the citizens (two)");
    CHECK(psnes_city_hit(NULL, 180, 84, &arg) == PSNES_CITY_HIT_NONE && arg == -1, "no model");
}

/* a City Display model: Rome as the cartridge shows it in 3980 BC (size 1, 2 of 20 food, 4 food for 2 eaten, a
 * shield, a trade, its taxes) */
static void city_model(PsnesCityModel *m)
{
    int k;
    base_model(m);
    m->page = PSNES_CITY_PAGE_CITY;
    m->size = 1;
    m->food = 2;
    m->food_box = 20;
    m->food_yield = 4;
    m->consumption = 2;
    m->shield_yield = 1;
    m->trade_yield = 1;
    m->tax = 1;
    for (k = 0; k < PSNES_CITY_SQUARES; k++) {
        m->dx[k] = m->dy[k] = -2;      /* outside the fat cross: never drawn */
        m->yields[k][0] = m->yields[k][1] = m->yields[k][2] = -1;
    }
    m->dx[3] = 1;
    m->dy[3] = -1;
    m->dx[20] = m->dy[20] = 0;
}

static void test_city_page(void)
{
    PsnesCityModel m;
    city_model(&m);
    psnes_city_map(g_map, &m);
    CHECK(g_map[7][9] == E(0x058u, 0) && g_map[7][11] == E(0x066u, 0) && g_map[7][12] == E(0x059u, 0) &&
              g_map[7][20] == (E(0x058u, 0) | HF) && g_map[7][1] == E(0x0B1u, 0) && g_map[8][9] == E(0x05Cu, 0) &&
              g_map[17][9] == (E(0x05Cu, 0) | VF) && g_map[12][20] == (E(0x05Cu, 0) | HF),
          "the squares' frame");
    CHECK(g_map[8][10] == E(0x09Eu, 0) && g_map[8][11] == E(0x064u, 0) && g_map[8][19] == (E(0x09Eu, 0) | HF) &&
              g_map[9][9] == E(0x062u, 0) && g_map[9][11] == E(0x065u, 0) && g_map[17][10] == (E(0x09Eu, 0) | VF) &&
              g_map[16][9] == (E(0x062u, 0) | VF) && g_map[16][20] == (E(0x062u, 0) | VF | HF),
          "the fat cross's corners");
    CHECK(g_map[8][12] == 0u && g_map[12][14] == 0u && g_map[17][17] == 0u && g_map[10][10] == 0u,
          "the squares' entries left transparent");
    CHECK(g_map[18][0] == E(0x003u, 0) && g_map[18][1] == E(0x007u, 0) && g_map[18][9] == E(0x05Au, 0) &&
              g_map[18][11] == E(0x067u, 0) && g_map[18][20] == (E(0x05Au, 0) | HF) && g_map[18][21] == E(0x007u, 0),
          "the line above the lower box");
    CHECK(g_map[8][1] == E(0x05Du, 0) && g_map[8][2] == E(0x05Du, 0) && g_map[9][1] == FILL &&
              g_map[16][1] == E(0x080u, 0) && g_map[17][4] == E(0x08Cu, 0) && g_map[16][6] == E(0x011u, 0) &&
              g_map[16][7] == E(0x018u, 0) && g_map[17][6] == E(0x012u, 0) && g_map[17][7] == E(0x010u, 0) &&
              g_map[16][8] == E(0x05Du, 0),
          "2 food in the box, rest 18, need 20");
    CHECK(g_map[19][1] == E(0x05Du, 0) && g_map[19][2] == E(0x05Du, 0) && g_map[19][3] == E(0x054u, 0) &&
              g_map[20][3] == (E(0x054u, 0) | VF) && g_map[19][4] == E(0x05Du, 0) && g_map[19][5] == E(0x05Du, 0) &&
              g_map[19][6] == FILL && g_map[20][1] == FILL,
          "food: 2 eaten, the bar, 2 more (the dump's row 19)");
    CHECK(g_map[21][1] == E(0x054u, 0) && g_map[22][1] == (E(0x054u, 0) | VF) && g_map[21][2] == E(0x05Eu, 0) &&
              g_map[21][3] == FILL,
          "shields: nothing for support, the bar, a shield");
    CHECK(g_map[23][1] == E(0x0DFu, 0) && g_map[23][2] == E(0x054u, 0) && g_map[23][3] == FILL,
          "trade: a trade, the bar, no corruption");
    CHECK(g_map[25][2] == E(0x07Cu, 0) && g_map[26][3] == E(0x08Du, 0) && g_map[25][12] == (E(0x07Fu, 0) | HF) &&
              g_map[26][13] == E(0x08Fu, 0) && g_map[25][22] == E(0x0CCu, 0) && g_map[26][22] == E(0x0DCu, 0),
          "the luxuries', taxes' and science's signs");
    CHECK(g_map[25][5] == E(0x0C0u, 0) && g_map[26][5] == E(0x0D0u, 0) && g_map[25][6] == FILL &&
              g_map[25][15] == E(0x0C1u, 0) && g_map[26][15] == E(0x0D1u, 0) && g_map[25][24] == E(0x0C0u, 0),
          "0, 1, 0 in big digits from columns 5, 15, 24");
    CHECK(g_map[10][21] == FILL && g_map[19][30] == FILL && g_map[11][1] == FILL,
          "no production lines on the City Display");
    m.food = 75;
    m.science = 120;
    m.food_yield = 23;
    m.consumption = 12;
    m.shield_yield = 3;
    m.support = 5;
    m.trade_yield = 1600;
    psnes_city_map(g_map, &m);
    CHECK(g_map[8][1] == E(0x070u, 0) && g_map[8][2] == E(0x071u, 0) && g_map[9][1] == E(0x06Fu, 0) &&
              g_map[9][2] == E(0x081u, 0) && g_map[9][3] == E(0x00Cu, 0) && g_map[9][5] == E(0x00Cu, 0) &&
              g_map[8][7] == E(0x05Du, 0) && g_map[8][8] == E(0x09Fu, 0) && g_map[9][7] == E(0x08Eu, 0) &&
              g_map[9][8] == E(0x0AFu, 0) && g_map[10][1] == FILL,
          "75 food: a fifty, two tens, a five");
    CHECK(g_map[25][24] == E(0x0C1u, 0) && g_map[25][25] == E(0x0C2u, 0) && g_map[25][26] == E(0x0C0u, 0) &&
              g_map[26][26] == E(0x0D0u, 0),
          "science 120 left-aligned");
    CHECK(g_map[19][1] == E(0x070u, 0) && g_map[20][1] == E(0x00Cu, 0) && g_map[20][2] == E(0x081u, 0) &&
              g_map[19][3] == E(0x05Du, 0) && g_map[19][4] == E(0x05Du, 0) && g_map[20][3] == FILL &&
              g_map[19][5] == E(0x054u, 0) && g_map[20][5] == (E(0x054u, 0) | VF) && g_map[19][6] == E(0x070u, 0) &&
              g_map[20][7] == E(0x081u, 0) && g_map[19][8] == E(0x05Du, 0) && g_map[19][9] == FILL,
          "food 23 for 12: a ten and two, the bar after their cell, a ten and one");
    CHECK(g_map[21][1] == E(0x05Eu, 0) && g_map[21][2] == E(0x05Eu, 0) && g_map[22][1] == E(0x05Eu, 0) &&
              g_map[22][2] == FILL && g_map[21][3] == E(0x054u, 0) && g_map[21][4] == E(0x069u, 0) &&
              g_map[21][5] == E(0x069u, 0) && g_map[21][6] == FILL,
          "3 shields for 5 supported: three, the bar beside their cell, the two short");
    CHECK(g_map[23][1] == E(0x074u, 0) && g_map[24][1] == E(0x01Bu, 0) && g_map[23][29] == E(0x074u, 0) &&
              g_map[23][30] == E(0x075u, 0) && g_map[24][30] == E(0x085u, 0) && g_map[23][31] == (E(0x0B2u, 0) | HF) &&
              g_map[24][31] == (E(0x0B2u, 0) | HF),
          "16 hundreds of trade: 15 to column 29, the 16th left out, no bar");
    m.stored = 75;
    m.page = PSNES_CITY_PAGE_PRODUCTION;
    psnes_city_map(g_map, &m);
    CHECK(g_map[11][21] == E(0x072u, 0) && g_map[11][22] == E(0x073u, 0) && g_map[12][21] == E(0x06Fu, 0) &&
              g_map[12][22] == E(0x083u, 0) && g_map[12][23] == E(0x00Cu, 0),
          "75 shields in the shield box: a fifty first");
    m.page = PSNES_CITY_PAGE_UNITS;
    psnes_city_map(g_map, &m);
    CHECK(g_map[8][1] == E(0x0B4u, 0) && g_map[9][1] == E(0x0B5u, 0) && g_map[24][1] == (E(0x0B5u, 0) | VF) &&
              g_map[25][1] == (E(0x0B4u, 0) | VF) && g_map[10][20] == FILL && g_map[21][16] == FILL &&
              g_map[18][9] == FILL && g_map[7][0] == E(0x0B0u, 0) && g_map[27][31] == (E(0x0B0u, 0) | VF | HF),
          "the Armed Forces Display: one box with the scroll marks");
}

static void test_map2(void)
{
    PsnesCityArt a;
    PsnesCityModel m;
    static uint16_t map2[28][32];
    put_word(AT(0xC8, 0x7873), 0x9000u);              /* triple 0 (2, 1, 1): its block at C8:9000 */
    put_word(AT(0xC8, 0x7873) + 200u, 0x9008u);       /* the 101st: any other */
    g_rom[AT(0xC1, 0x4CE9)] = 2u;
    g_rom[AT(0xC1, 0x4CE9) + 1u] = 1u;
    g_rom[AT(0xC1, 0x4CE9) + 2u] = 1u;
    put_word(AT(0xC8, 0x9000), 0x2026u);
    put_word(AT(0xC8, 0x9002), 0x200Du);
    put_word(AT(0xC8, 0x9004), 0x200Eu);
    put_word(AT(0xC8, 0x9006), 0x2027u);
    put_word(AT(0xC8, 0x9008), 0x2100u);
    CHECK(psnes_city_art_init(&a, g_rom, ROM_SIZE) == 1, "the image");
    city_model(&m);
    m.worked = 1u << 3;
    m.yields[3][0] = 9;
    m.yields[3][1] = 9;
    m.yields[3][2] = 9;
    m.yields[20][0] = 2;
    m.yields[20][1] = 1;
    m.yields[20][2] = 1;
    psnes_city_map2(map2, &m, &a);
    CHECK(map2[12][14] == 0x2026u && map2[12][15] == 0x200Du && map2[13][14] == 0x200Eu && map2[13][15] == 0x2027u,
          "the centre's (2, 1, 1): its block at its square");
    CHECK(map2[10][16] == 0x2100u && map2[11][17] == 0u && map2[14][14] == 0u && map2[8][10] == 0u,
          "square 3 (1, -1): an unknown triple's block, nothing elsewhere");
    m.worked = 0u;
    psnes_city_map2(map2, &m, &a);
    CHECK(map2[10][16] == 0u && map2[12][14] == 0x2026u, "not worked: no block (the centre always)");
    m.yields[20][1] = -1;
    psnes_city_map2(map2, &m, &a);
    CHECK(map2[12][14] == 0u, "yields not read: no block");
    m.yields[20][1] = 1;
    m.page = PSNES_CITY_PAGE_PRODUCTION;
    psnes_city_map2(map2, &m, &a);
    CHECK(map2[12][14] == 0u, "only on the City Display");
}

static void test_pages_draw(void)
{
    PsnesCityArt a;
    PsnesMapArt *ma = (PsnesMapArt *)calloc(1, sizeof *ma);
    PsnesCityModel m;
    uint32_t closed;
    int k;
    if (ma == NULL) return;
    put_word(AT(0xCB, 0x0080) + 10u, 0x7C1Fu);        /* palette 4, colour 5: magenta */
    put_word(AT(0xC8, 0x73F3) + 2u, 0x03FFu);         /* palette 1, colour 1: yellow (the chosen entry) */
    CHECK(psnes_city_art_init(&a, g_rom, ROM_SIZE) == 1 && a.bg[4][5] == 0xFF00FFu && a.bg[1][1] == 0xFFFF00u,
          "the palettes");
    ma->sheet[0xF7][0] = 5u;            /* the black square's image (F7h) in row 7 (the sea's: shown as row 4) */
    ma->row_black = 7u;
    ma->first[2] = 0;
    ma->first[3] = 1;
    ma->unit[0][0] = 5u;
    ma->colour[1] = 2u;
    ma->rgb[(8u + 2u) * 16u + 5u] = 0x123456u;
    city_model(&m);
    for (k = 0; k < PSNES_CITY_SQUARES; k++) m.sq[k].black = 1;
    m.nroutes = 2;
    strcpy(m.route[0], "A");
    strcpy(m.route[1], "AAAAAAAAAAA");
    psnes_city_draw(g_px, &m, &a, ma);
    CHECK(px(128, 79) == 0xFF00FFu && px(112, 95) == 0xFF00FFu, "the squares at (112 + 16 dx, 96 + 16 dy)");
    CHECK(px(113, 95) == 0x000000u, "a square's colour 0 lets the page show");
    CHECK(px(80, 63) != 0xFF00FFu, "a square outside the cross is not drawn");
    CHECK(px(168, 71) == 0xFF0000u && px(168, 95) == 0xFF0000u && px(240, 95) == 0xFF0000u &&
              px(248, 95) != 0xFF0000u,
          "the trade routes' cities from (168, 72), 24 apart, ten characters");
    m.page = PSNES_CITY_PAGE_UNITS;
    m.npresent = 3;
    m.utop = 1;
    m.present[1].type = 1;
    strcpy(m.present[1].home, "AAAAAAAAAAA");
    m.present[2].type = 1;
    psnes_city_draw(g_px, &m, &a, ma);
    closed = px(100, 200);
    CHECK(px(32, 71) == 0x123456u && px(32, 87) == 0x123456u && px(32, 103) != 0x123456u,
          "the units from the list's first at (32, 72), 16 apart");
    CHECK(px(144, 71) == 0xFF0000u && px(216, 71) == 0xFF0000u && px(224, 71) != 0xFF0000u && px(144, 87) != 0xFF0000u,
          "the home city at (144, 72), ten characters; none for a unit without one");
    m.menu_open = 1;
    m.menu_sel = 2;
    psnes_city_draw(g_px, &m, &a, ma);
    CHECK(px(16, 143) == 0xFFFF00u && px(100, 200) != closed, "the City Menu: its box, \"Armed forces\" chosen");
    m.menu_sel = 0;
    psnes_city_draw(g_px, &m, &a, ma);
    CHECK(px(16, 143) == PSNES_MENU_INK, "an entry not chosen in the menu's ink");
    free(ma);
}

static void test_pages_hit(void)
{
    PsnesCityModel m;
    int arg = 0;
    city_model(&m);
    CHECK(psnes_city_hit(&m, 133, 85, &arg) == PSNES_CITY_HIT_SQUARE && arg == 3 &&
              psnes_city_hit(&m, 112, 96, &arg) == PSNES_CITY_HIT_SQUARE && arg == 20 &&
              psnes_city_hit(&m, 127, 111, &arg) == PSNES_CITY_HIT_SQUARE && arg == 20,
          "the squares by their offsets");
    CHECK(psnes_city_hit(&m, 82, 66, &arg) == PSNES_CITY_HIT_NONE && psnes_city_hit(&m, 100, 100, &arg) ==
                                                                          PSNES_CITY_HIT_NONE &&
              psnes_city_hit(&m, 79, 100, &arg) == PSNES_CITY_HIT_NONE &&
              psnes_city_hit(&m, 168, 84, &arg) == PSNES_CITY_HIT_NONE,
          "a corner, a square of no offset, outside; no change on the City Display");
    m.page = PSNES_CITY_PAGE_UNITS;
    m.npresent = 3;
    CHECK(psnes_city_hit(&m, 20, 72, &arg) == PSNES_CITY_HIT_UNIT && arg == 0 &&
              psnes_city_hit(&m, 239, 119, &arg) == PSNES_CITY_HIT_UNIT && arg == 2 &&
              psnes_city_hit(&m, 20, 120, &arg) == PSNES_CITY_HIT_NONE,
          "the units' lines");
    m.utop = 1;
    CHECK(psnes_city_hit(&m, 20, 72, &arg) == PSNES_CITY_HIT_UNIT && arg == 1 &&
              psnes_city_hit(&m, 20, 104, &arg) == PSNES_CITY_HIT_NONE,
          "the list moved");
    CHECK(psnes_city_hit(&m, 10, 70, &arg) == PSNES_CITY_HIT_UP && psnes_city_hit(&m, 10, 200, &arg) ==
                                                                       PSNES_CITY_HIT_DOWN &&
              psnes_city_hit(&m, 12, 40, &arg) == PSNES_CITY_HIT_CITIZEN && arg == 0,
          "the scroll marks, the citizens");
    m.menu_open = 1;
    CHECK(psnes_city_hit(&m, 8, 112, &arg) == PSNES_CITY_HIT_MENU && arg == 0 &&
              psnes_city_hit(&m, 119, 207, &arg) == PSNES_CITY_HIT_MENU && arg == 5 &&
              psnes_city_hit(&m, 60, 150, &arg) == PSNES_CITY_HIT_MENU && arg == 2,
          "the menu's six lines");
    CHECK(psnes_city_hit(&m, 120, 112, &arg) == PSNES_CITY_HIT_NONE &&
              psnes_city_hit(&m, 10, 111, &arg) == PSNES_CITY_HIT_NONE &&
              psnes_city_hit(&m, 10, 208, &arg) == PSNES_CITY_HIT_NONE &&
              psnes_city_hit(&m, 12, 40, &arg) == PSNES_CITY_HIT_NONE,
          "nothing else while the menu is open");
}

/* Rome made size 8 with a temple in the viewer's state (record 20): the base 6 content and 2 unhappy, the temple's 7
 * and 1, martial law's 8 content */
static void happy_model(PsnesCityModel *m)
{
    base_model(m);
    m->page = PSNES_CITY_PAGE_HAPPY;
    m->year = -3980;
    m->size = 8;
    m->stages_ok = 1;
    m->stage[0][1] = 2;
    m->stage[1][1] = 2;
    m->stage[2][1] = 1;
    m->buildings = 1u << 3;
    m->nhappy_units = 1;
    m->happy_unit[0] = 1;
}

static void test_happy_map(void)
{
    PsnesCityModel m;
    int rows[PSNES_CITY_STAGES], n, c;
    static const unsigned k_row8[8] = {3, 4, 3, 4, 3, 4, 5, 6}, k_row12[8] = {3, 4, 3, 4, 3, 4, 3, 6};
    happy_model(&m);
    n = psnes_city_happy_rows(&m, rows);
    CHECK(n == 3 && rows[0] == PSNES_CITY_STAGE_BASE && rows[1] == PSNES_CITY_STAGE_BUILDINGS &&
              rows[2] == PSNES_CITY_STAGE_MILITARY,
          "the stages shown: base, buildings, military (no luxuries, no wonders' change)");
    psnes_city_happy_map(g_map, &m);
    CHECK(g_map[2][20] == E(0x023u, 2) && g_map[2][21] == E(0x029u, 2) && g_map[2][22] == E(0x028u, 2) &&
              g_map[2][23] == E(0x020u, 2) && g_map[3][20] == E(0x033u, 2) && g_map[3][23] == E(0x030u, 2) &&
              g_map[3][25] == E(0x02Au, 2) && g_map[3][26] == E(0x02Bu, 2) && g_map[2][19] == 0u,
          "3980 BC as the dump (columns 20..23, the era at 25, 26 of row 3)");
    CHECK(g_map[7][1] == E(0x100u, 1) && g_map[7][2] == E(0x101u, 1) && g_map[7][30] == (E(0x100u, 1) | HF) &&
              g_map[8][1] == E(0x102u, 1) && g_map[8][30] == (E(0x102u, 1) | HF) && g_map[10][10] == E(0x103u, 1) &&
              g_map[8][10] == E(0x103u, 1) && g_map[18][1] == (E(0x100u, 1) | VF) &&
              g_map[18][29] == (E(0x101u, 1) | VF) && g_map[18][30] == (E(0x100u, 1) | VF | HF) &&
              g_map[19][1] == 0u && g_map[7][0] == 0u && g_map[7][31] == 0u,
          "the box to row 18 for three stages, as the dump");
    for (c = 0; c < 8 && g_map[8][2 + c] == E(k_row8[c], 2) && g_map[9][2 + c] == E(0x010u + k_row8[c], 2) &&
                g_map[12][2 + c] == E(k_row12[c], 2) && g_map[16][2 + c] == E(3u + (unsigned)(c & 1), 2);
         c++) {
    }
    CHECK(c == 8, "the stages' citizens as the dump: a woman at the odd places, also among the unhappy");
    m.buildings = 0u;
    n = psnes_city_happy_rows(&m, rows);
    psnes_city_happy_map(g_map, &m);
    CHECK(n == 2 && rows[1] == PSNES_CITY_STAGE_MILITARY && g_map[14][1] == (E(0x100u, 1) | VF) &&
              g_map[12][2] == E(3u, 2),
          "no temple: two stages, the box to row 14 (the dump of Rome size 1)");
    m.stage[1][0] = 1;
    m.stage[4][0] = 1;
    n = psnes_city_happy_rows(&m, rows);
    CHECK(n == 4 && rows[1] == PSNES_CITY_STAGE_LUXURY && rows[3] == PSNES_CITY_STAGE_WONDERS,
          "luxuries making a citizen happy, the wonders a change: their stages shown");
    m.stages_ok = 0;
    m.happy = 1;
    m.year = 1990;
    n = psnes_city_happy_rows(&m, rows);
    psnes_city_happy_map(g_map, &m);
    CHECK(n == 1 && rows[0] == -1 && g_map[8][2] == E(1u, 2) && g_map[8][3] == E(4u, 2) &&
              g_map[10][1] == (E(0x100u, 1) | VF) && g_map[3][25] == E(0x03Au, 2) && g_map[3][26] == E(0x03Bu, 2),
          "no stages read: the city's citizens once; AD");
    psnes_city_happy_map(g_map, NULL);
    CHECK(g_map[8][1] == 0u && g_map[2][23] == 0u, "no model: nothing");
}

static void test_happy_draw(void)
{
    PsnesCityArt a;
    PsnesMapArt *ma = (PsnesMapArt *)calloc(1, sizeof *ma);
    PsnesCityModel m;
    int arg = 0;
    if (ma == NULL) return;
    put_word(AT(0xD2, 0x405D), 0x0801u);              /* the logo's row 0, column 0: tile 1 in palette 2 */
    g_rom[AT(0xD2, 0x388D) + 16u + 2u] = 0x80u;       /* tile 1 (2 bits a pixel): (0, 1) colour 1 */
    put_word(AT(0xCA, 0x0333) + 18u, 0x7C00u);        /* CGRAM 9 (palette 2's colour 1): blue */
    put_word(AT(0xCA, 0x0333) + 2u, 0x7FFFu);         /* colour 1: the text's white */
    put_word(AT(0xCB, 0x0000) + 6u, 0x03E0u);         /* the box's palette, colour 3: green */
    tile_px(AT(0xD3, 0x0000) + 10u * 32u, 0u, 0u, 1u);  /* the Temple's icon (3, from tile 10) */
    CHECK(psnes_city_art_init(&a, g_rom, ROM_SIZE) == 1 && a.hbg[0][9] == 0x0000FFu && a.hbg[1][3] == 0x00FF00u,
          "the happiness page's palettes");
    ma->first[2] = 0;
    ma->first[3] = 1;
    ma->unit[0][0] = 5u;
    ma->colour[1] = 2u;
    ma->rgb[(8u + 2u) * 16u + 5u] = 0x123456u;
    happy_model(&m);
    psnes_city_draw(g_px, &m, &a, ma);
    CHECK(px(0, 0) == 0x0000FFu && px(0, 128) == 0x0000FFu && px(1, 0) == 0x000000u,
          "the logo pattern (its 16 rows repeated), colour 0 the backdrop");
    CHECK(px(100, 70) == 0x00FF00u && px(100, 140) == 0x00FF00u && px(100, 160) != 0x00FF00u,
          "the box's fill to row 18");
    CHECK(px(40, 15) == 0xFFFFFFu, "the city's name at (40, 16)");
    CHECK(px(160, 79) == 0xFF0000u, "the temple between the base and the buildings' row");
    CHECK(px(176, 111) == 0x123456u, "the unit keeping order between the buildings' and the military row");
    CHECK(psnes_city_hit(&m, 12, 40, &arg) == PSNES_CITY_HIT_NONE && psnes_city_hit(&m, 20, 70, &arg) ==
                                                                         PSNES_CITY_HIT_NONE,
          "no controls on the happiness page");
    m.menu_open = 1;
    CHECK(psnes_city_hit(&m, 10, 112, &arg) == PSNES_CITY_HIT_MENU && arg == 0, "the City Menu over it");
    free(ma);
}

static void test_build_parse(void)
{
    PsnesBuildItem it;
    memset(&it, 0, sizeof it);
    CHECK(psnes_build_parse("Settlers (10 turns, ADM:1/1/1)", &it) == 1 && it.turns == 10 && it.adm[0] == 1 &&
              it.adm[1] == 1 && it.adm[2] == 1 && it.obsolete == 0,
          "a unit's label: its turns and attack/defence/moves");
    CHECK(psnes_build_parse("Battleship (12 turns, ADM:18/12/4)", &it) == 1 && it.adm[0] == 18 && it.adm[1] == 12 &&
              it.adm[2] == 4,
          "two digits");
    CHECK(psnes_build_parse("Barracks (40 turns)", &it) == 1 && it.turns == 40 && it.adm[0] == -1 && it.adm[2] == -1,
          "a building's label: its turns, no attack/defence/moves");
    CHECK(psnes_build_parse("Warriors (1 turn, ADM:1/1/1)", &it) == 1 && it.turns == 1, "one turn");
    CHECK(psnes_build_parse("*Pyramids (300 turns)", &it) == 1 && it.obsolete == 1 && it.turns == 300,
          "the core's '*' (an obsolete wonder)");
    CHECK(psnes_build_parse("Cannon (3 turns, ADM:8/x/1)", &it) == 1 && it.turns == 3 && it.adm[0] == -1 &&
              it.adm[1] == -1,
          "attack/defence/moves not read: none of them");
    CHECK(psnes_build_parse("Strange", &it) == 0 && it.turns == -1 && psnes_build_parse("X (a turns)", &it) == 0 &&
              psnes_build_parse("X (4 days)", &it) == 0 && psnes_build_parse(NULL, &it) == 0,
          "no turns read: 0");
}

/* the dump's list (the production change page of Rome): SETTLER, MILITIA, LCAV, Barrack, Granary, B. Garden */
static void dump_list(PsnesBuildList *l)
{
    static const int k_turns[6] = {40, 10, 20, 40, 60, 300}, k_adm[3][3] = {{0, 1, 1}, {1, 1, 1}, {2, 1, 2}};
    int i, j;
    memset(l, 0, sizeof *l);
    l->count = 6;
    for (i = 0; i < 6; i++) {
        l->item[i].code = (int16_t)(i < 3 ? i : -(i - 1));
        l->item[i].turns = (int16_t)k_turns[i];
        for (j = 0; j < 3; j++) l->item[i].adm[j] = (int8_t)(i < 3 ? k_adm[i][j] : -1);
    }
}

static void test_build_map(void)
{
    PsnesBuildList l;
    int c;
    dump_list(&l);
    psnes_build_map(g_map, &l);
    for (c = 0; c < 32 && g_map[0][c] == 0u; c++) {
    }
    CHECK(c == 32 && g_map[1][0] == E(0x0B0u, 0) && g_map[1][9] == E(0x0B1u, 0) &&
              g_map[1][31] == (E(0x0B0u, 0) | HF) && g_map[2][0] == E(0x0B2u, 0) &&
              g_map[26][31] == (E(0x0B2u, 0) | HF) && g_map[16][10] == FILL && g_map[27][0] == (E(0x0B0u, 0) | VF) &&
              g_map[27][31] == (E(0x0B0u, 0) | VF | HF),
          "row 0 entry 0000h, one box on rows 1..27 (the dump)");
    CHECK(g_map[2][26] == E(0x090u, 0) && g_map[2][28] == E(0x092u, 0) && g_map[2][30] == E(0x098u, 0) &&
              g_map[3][26] == E(0x0A0u, 0) && g_map[3][30] == E(0x0A8u, 0),
          "\"Advice\" at rows 2, 3, columns 26..30");
    CHECK(g_map[3][15] == E(0x06Bu, 0) && g_map[3][16] == (E(0x06Bu, 0) | HF) && g_map[3][18] == E(0x06Cu, 0) &&
              g_map[3][19] == E(0x06Du, 0) && g_map[3][21] == E(0x06Eu, 0) && g_map[3][22] == (E(0x06Eu, 0) | HF),
          "the heads A, D, M");
    CHECK(g_map[4][1] == E(0x0B4u, 0) && g_map[5][1] == E(0x0B5u, 0) && g_map[24][1] == (E(0x0B5u, 0) | VF) &&
              g_map[25][1] == (E(0x0B4u, 0) | VF),
          "the scroll marks");
    CHECK(g_map[4][16] == E(0x0C0u, 0) && g_map[5][16] == E(0x0D0u, 0) && g_map[5][17] == E(0x0BBu, 0) &&
              g_map[4][19] == E(0x0C1u, 0) && g_map[5][20] == E(0x0BBu, 0) && g_map[4][22] == E(0x0C1u, 0) &&
              g_map[8][16] == E(0x0C2u, 0) && g_map[8][22] == E(0x0C2u, 0),
          "SETTLER's 0:1:1 and LCAV's 2:1:2 as the dump");
    CHECK(g_map[4][25] == E(0x0C4u, 0) && g_map[4][26] == E(0x0C0u, 0) && g_map[5][27] == E(0x009u, 0) &&
              g_map[5][28] == E(0x00Au, 0) && g_map[5][29] == E(0x00Bu, 0) && g_map[4][30] == E(0x096u, 0) &&
              g_map[5][30] == E(0x0A6u, 0),
          "40 turns and \"H\"");
    CHECK(g_map[10][16] == FILL && g_map[11][17] == FILL && g_map[10][25] == E(0x0C4u, 0) &&
              g_map[14][24] == E(0x0C3u, 0) && g_map[14][25] == E(0x0C0u, 0) && g_map[14][26] == E(0x0C0u, 0) &&
              g_map[15][29] == E(0x00Bu, 0),
          "the buildings: no attack/defence/moves, B. Garden's 300 turns");
    CHECK(g_map[16][30] == FILL && g_map[17][29] == FILL && g_map[16][26] == FILL, "nothing below the sixth line");
    l.item[1].turns = 1;
    l.top = 1;
    psnes_build_map(g_map, &l);
    CHECK(g_map[4][26] == E(0x0C1u, 0) && g_map[5][28] == E(0x00Au, 0) && g_map[5][29] == FILL &&
              g_map[14][30] == FILL,
          "from the second item: MILITIA first, \"turn\" for one");
    psnes_build_map(g_map, NULL);
    CHECK(g_map[4][30] == FILL && g_map[4][1] == E(0x0B4u, 0), "no list: the frame");
}

static void test_build_draw(void)
{
    static const uint8_t k_units[] = {0x0Bu, 0x0Bu, 0x0Bu, 0x0Bu, 0x0Bu, 0x0Bu, 0x0Bu, 0x0Bu, 0x0Bu, 0x0Bu, 0x0Bu,
                                      0x0Bu, 0x0Bu, 0xFFu, 0x0Bu, 0xFFu};
    static const uint8_t k_imps[] = {0x0Bu, 0xFFu, 0x0Bu, 0xFFu, 0x0Bu, 0xFFu};
    PsnesCityArt a;
    PsnesMapArt *ma = (PsnesMapArt *)calloc(1, sizeof *ma);
    PsnesBuildList l;
    int i, arg = 0;
    if (ma == NULL) return;
    memcpy(g_rom + AT(0xC8, 0x0E20), k_units, sizeof k_units);   /* SETTLER as 13 A's, MILITIA as A */
    memcpy(g_rom + AT(0xC8, 0x0D43), k_imps, sizeof k_imps);
    CHECK(psnes_city_art_init(&a, g_rom, ROM_SIZE) == 1, "the art");
    ma->first[2] = 0;
    ma->first[3] = 1;
    ma->unit[0][0] = 5u;
    ma->colour[1] = 2u;
    ma->rgb[(8u + 2u) * 16u + 5u] = 0x123456u;
    memset(&l, 0, sizeof l);
    l.owner = 1;
    l.count = 13;
    l.sel = 1;
    l.item[0].code = 1;
    l.item[1].code = -1;
    l.item[2].code = -3;
    for (i = 0; i < 13; i++) l.item[i].turns = l.item[i].adm[0] = -1;
    psnes_build_draw(g_px, &l, &a, ma);
    CHECK(px(16, 31) == 0x123456u && px(32, 31) == 0xFF0000u, "line 0: the unit at (16, 32), its name from x 32");
    CHECK(px(16, 47) == 0x00FF00u && px(40, 47) == 0xFFFF00u,
          "line 1: the Palace's icon, its name from x 40 in the chosen item's red (BG palette 1)");
    CHECK(px(16, 63) == 0xFF0000u && px(40, 63) == 0xFF0000u, "line 2: the Granary, not chosen");
    CHECK(px(112, 79) == 0xFF0000u && px(120, 79) == 0x0000FFu, "a unit's name to the A head (eleven characters)");
    CHECK(px(32, 191) == 0xFF0000u && px(32, 207) == 0x0000FFu, "eleven lines: the eleventh at y 192, no twelfth");
    CHECK(px(0, 223) == 0x0000FFu, "the last row: the map's row 28 (entry 0000h)");
    CHECK(psnes_build_hit(&l, 20, 40, &arg) == PSNES_BUILD_HIT_ITEM && arg == 0 &&
              psnes_build_hit(&l, 244, 56, &arg) == PSNES_BUILD_HIT_HELP && arg == 1 &&
              psnes_build_hit(&l, 10, 40, &arg) == PSNES_BUILD_HIT_UP &&
              psnes_build_hit(&l, 10, 200, &arg) == PSNES_BUILD_HIT_DOWN &&
              psnes_build_hit(&l, 220, 20, &arg) == PSNES_BUILD_HIT_ADVICE &&
              psnes_build_hit(&l, 20, 32 + 16 * PSNES_BUILD_LINES, &arg) == PSNES_BUILD_HIT_NONE && arg == -1,
          "the controls: a line, its \"H\", the scroll marks, \"Advice\", nothing below the eleventh line");
    l.top = 2;
    CHECK(psnes_build_hit(&l, 20, 40, &arg) == PSNES_BUILD_HIT_ITEM && arg == 2, "a line from the first line's item");
    l.count = 3;
    CHECK(psnes_build_hit(&l, 20, 56, &arg) == PSNES_BUILD_HIT_NONE &&
              psnes_build_hit(NULL, 20, 40, &arg) == PSNES_BUILD_HIT_NONE,
          "no item there, no list: nothing");
    free(ma);
}

static void test_question_parse(void)
{
    PsnesCityModel m;
    memset(&m, 0, sizeof m);
    CHECK(psnes_city_question_parse(PSNES_CITY_Q_BUY, "Cost to complete Settlers: $13\rTreasury: $1\r", &m) == 1 &&
              m.q_options == 0 && m.q_cost == 13 && m.q_gold == 1 && strcmp(m.q_name, "Settlers") == 0 &&
              m.q_disorder == 0,
          "the buy question the treasury cannot pay: a message");
    CHECK(psnes_city_question_parse(PSNES_CITY_Q_BUY, "Cost to complete Militia: $50\rTreasury: $300\r_No_Yes", &m) ==
                  1 &&
              m.q_options == 2 && m.q_cost == 50 && m.q_gold == 300,
          "the buy question with No and Yes");
    CHECK(psnes_city_question_parse(PSNES_CITY_Q_BUY, "Cost to complete Militia: $50\rTreasury: $300\rCIVIL DISORDER\r",
                                    &m) == 1 &&
              m.q_disorder == 1 && m.q_options == 0,
          "civil disorder");
    CHECK(psnes_city_question_parse(PSNES_CITY_Q_BUY, "Cost to complete Militia: $50\rTreasury: $300\r_Yes", &m) == 0 &&
              psnes_city_question_parse(PSNES_CITY_Q_BUY, "Cost to complete Militia: $5x\rTreasury: $3\r", &m) == 0 &&
              psnes_city_question_parse(PSNES_CITY_Q_SELL, "Cost to complete A: $1\rTreasury: $1\r", &m) == 0,
          "another form: not read");
    CHECK(psnes_city_question_parse(PSNES_CITY_Q_SELL, "Do you want to sell your Palace for 1$?_No_Yes", &m) == 1 &&
              m.q_options == 2 && m.q_cost == 1 && strcmp(m.q_name, "Palace") == 0,
          "the sell question");
    CHECK(psnes_city_question_parse(PSNES_CITY_Q_SELL, "Do you want to sell your Palace for 1$?_No", &m) == 0 &&
              psnes_city_question_parse(PSNES_CITY_Q_NONE, "Do you want to sell your A for 1$?_No_Yes", &m) == 0 &&
              psnes_city_question_parse(PSNES_CITY_Q_BUY, NULL, &m) == 0,
          "not the sell question's form, no kind, no text");
}

/* the dump's buy question (Rome: MILITIA for 50 with 300 in the treasury, No chosen) */
static void buy_model(PsnesCityModel *m)
{
    base_model(m);
    m->production = 1;
    m->question = PSNES_CITY_Q_BUY;
    m->q_options = 2;
    m->q_cost = 50;
    m->q_gold = 300;
}

static void test_question_map(void)
{
    PsnesCityModel m;
    buy_model(&m);
    psnes_city_question_map(g_map, &m);
    CHECK(g_map[11][1] == FILL && g_map[20][19] == FILL && g_map[17][10] == FILL && g_map[11][0] == 0u &&
              g_map[11][20] == 0u && g_map[10][5] == 0u && g_map[21][5] == 0u,
          "the box over the improvement list: columns 1..19 of rows 11..20 (the dump)");
    CHECK(g_map[13][17] == E(0x0C5u, 0) && g_map[14][17] == E(0x0D5u, 0) && g_map[13][18] == E(0x0C0u, 0) &&
              g_map[14][19] == E(0x0CFu, 0) && g_map[13][16] == FILL,
          "the price 50 to column 18, the coin below column 19");
    CHECK(g_map[15][16] == E(0x0C3u, 0) && g_map[15][18] == E(0x0C0u, 0) && g_map[16][18] == E(0x0D0u, 0) &&
              g_map[16][19] == E(0x0CFu, 0),
          "the treasury 300 and its coin");
    CHECK(g_map[18][11] == E(0x030u, 0) && g_map[19][14] == E(0x043u, 0) && g_map[18][15] == E(0x034u, 1) &&
              g_map[19][18] == E(0x047u, 1),
          "Yes and No, No chosen (palette 1)");
    m.q_yes = 1;
    psnes_city_question_map(g_map, &m);
    CHECK(g_map[18][11] == E(0x030u, 1) && g_map[18][15] == E(0x034u, 0), "Yes chosen");
    m.q_options = 0;
    psnes_city_question_map(g_map, &m);
    CHECK(g_map[18][11] == FILL && g_map[19][18] == FILL, "a message: no buttons");
    m.question = PSNES_CITY_Q_SELL;
    m.q_options = 2;
    psnes_city_question_map(g_map, &m);
    CHECK(g_map[13][17] == FILL && g_map[14][19] == FILL && g_map[18][15] == E(0x034u, 0),
          "the sell question: the text's price, the buttons");
    m.question = PSNES_CITY_Q_NONE;
    psnes_city_question_map(g_map, &m);
    CHECK(g_map[11][1] == 0u && g_map[18][11] == 0u, "no question: nothing");
}

static void test_question_draw(void)
{
    PsnesCityArt a;
    PsnesCityModel m;
    int arg = 0;
    tile_px(AT(0xC8, 0x409B) + 0x34u * 32u, 0u, 0u, 1u);  /* "No": its tile 034h, (0, 0) colour 1 */
    tile_px(AT(0xC4, 0x1B34) + 0x1Fu * 32u, 0u, 0u, 1u);  /* the coin 0CFh */
    CHECK(psnes_city_art_init(&a, g_rom, ROM_SIZE) == 1, "the art");
    base_model(&m);
    m.production = 1;
    psnes_city_draw(g_px, &m, &a, NULL);
    CHECK(px(16, 87) == 0x00FF00u && px(150, 87) != 0x0000FFu, "without a question: the Palace and its money bag");
    buy_model(&m);
    psnes_city_draw(g_px, &m, &a, NULL);
    CHECK(px(16, 87) == 0x0000FFu && px(150, 87) == 0x0000FFu, "the question's box over the list");
    CHECK(px(8, 103) == 0xFF0000u, "the production's name (MILITIA as A) at (8, 104)");
    CHECK(px(120, 143) == 0xFFFF00u && px(152, 111) == 0xFF0000u, "No chosen in red, the price's coin");
    CHECK(psnes_city_hit(&m, 100, 150, &arg) == PSNES_CITY_HIT_YES && psnes_city_hit(&m, 130, 150, &arg) ==
                                                                          PSNES_CITY_HIT_NO &&
              psnes_city_hit(&m, 20, 40, &arg) == PSNES_CITY_HIT_NONE &&
              psnes_city_hit(&m, 180, 84, &arg) == PSNES_CITY_HIT_NONE,
          "the buttons only (no citizen, no \"change\")");
    m.q_yes = 1;
    psnes_city_draw(g_px, &m, &a, NULL);
    CHECK(px(120, 143) == 0xFF0000u, "Yes chosen: No in the ink");
    m.question = PSNES_CITY_Q_SELL;
    m.q_building = 1;
    psnes_city_draw(g_px, &m, &a, NULL);
    CHECK(px(48, 103) == 0xFF0000u && px(152, 111) != 0xFF0000u,
          "the sell question: \"your \" and the building (the Palace as A), no big price");
    m.q_options = 0;
    CHECK(psnes_city_hit(&m, 100, 150, &arg) == PSNES_CITY_HIT_NONE, "a message: no buttons");
}

static void test_bridge(void)
{
    HostEvent e, out[4];
    psnes_city_reset();
    memset(&e, 0, sizeof e);
    e.type = HOST_EV_KEYDOWN;
    e.vk = 0x1Bu;
    CHECK(psnes_city_ready() == 0 && psnes_city_filter(&e, out, 4) == 0 && psnes_city_release(out, 4) == 0,
          "no city: never ready, no events");
    psnes_production_reset();
    CHECK(psnes_production_ready() == 0 && psnes_production_filter(&e, out, 4) == 0 &&
              psnes_production_release(out, 4) == 0 && psnes_production_list()->count == 0,
          "no production list: never ready, no events");
}

int main(int argc, char **argv)
{
    long live0 = hh_live_allocs;
    if (argc < 3) {
        printf("usage: test_psnes_city <gamedata> <outdir>\n");
        return 2;
    }
    (void)argv;
    g_rom = (uint8_t *)calloc(1, ROM_SIZE);
    if (g_rom == NULL) return 2;
    test_frame();
    test_model();
    test_draw();
    test_hit();
    test_city_page();
    test_map2();
    test_pages_draw();
    test_pages_hit();
    test_happy_map();
    test_happy_draw();
    test_build_parse();
    test_build_map();
    test_build_draw();
    test_question_parse();
    test_question_map();
    test_question_draw();
    test_bridge();
    free(g_rom);
    CHECK(hh_live_allocs == live0, "host allocations at the end: %ld", hh_live_allocs - live0);
    return pdos_check_finish("test_psnes_city");
}
