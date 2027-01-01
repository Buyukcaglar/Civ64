/*
 * test_psnes_report.c - the SNES graphics' advisor pages (OPT-GFX-SNES-05, second part; docs/snes-graphics-record.md
 * 27): the lists' lines and their clamp, each page's maps (the boxes, the year, the dividers and marks, the digits
 * and icons of City Status, Military and its losses, Intelligence with and without its embassy, Attitude's gauge and
 * citizens, Trade's totals, tabs and lines, Science's progress), the controls, the page drawn (the logo's backdrop,
 * the fill, the title's letters, the chosen civ's box) and the bridge idle.
 * No byte of the cartridge is in the repository: the sheet's tiles, the font's glyphs and the labels are written here.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../platform/w16/host.h"
#include "../present/psnes_report.h"
#include "headless/host_headless.h"
#include "pdos_check.h"

#define ROM_SIZE 0x130000u
#define FONT 0x120000u                  /* D2:0000 */
#define LABELS 0x1270D9u                /* D2:70D9 */
#define E(t, p) ((uint16_t)((unsigned)(t) | (unsigned)(p) << 10))
#define HF 0x4000u
#define VF 0x8000u
#define W 256
#define H 224

static uint8_t *g_rom;
static PsnesReportModel g_m;
static uint16_t g_bg1[28][32], g_bg2[28][32];

static void glyph_col(unsigned code, unsigned col, int plane, int t, int b)
{
    unsigned top = (code / 16u) * 32u + code % 16u;
    int y;
    for (y = t; y < b; y++) {
        uint32_t o = FONT + (top + (unsigned)(y / 8) * 16u) * 16u + (uint32_t)(y % 8) * 2u + (uint32_t)plane;
        g_rom[o] |= (uint8_t)(0x80u >> col);
    }
}

/* the font's 'A' (stroke column 1, shadow column 2) and 27 labels of "AA" */
static void build_rom(void)
{
    uint32_t o = LABELS;
    int i;
    glyph_col(0x0Bu, 1u, 0, 3, 14);
    glyph_col(0x0Bu, 2u, 1, 3, 14);
    for (i = 0; i < 27; i++) {
        g_rom[o++] = 0x0Bu;
        g_rom[o++] = 0x0Bu;
        g_rom[o++] = 0xFFu;
    }
}

static void reset_model(int kind)
{
    memset(&g_m, 0, sizeof g_m);
    g_m.kind = kind;
    g_m.year = -3980;
    g_m.income = g_m.costs = g_m.turns = -1;
    g_m.target = -1;
}

static void city(int size, int happy, int unhappy)
{
    PsnesReportCity *c = &g_m.city[g_m.ncities++];
    memset(c, 0, sizeof *c);
    (void)snprintf(c->name, sizeof c->name, "City%d", g_m.ncities);
    c->size = size;
    c->happy = happy;
    c->unhappy = unhappy;
    c->food = 28;
    c->shields = 8;
    c->trade = 65;
    c->luxury = 3;
    c->tax = 12;
    c->science = 40;
}

static void test_lists(void)
{
    int i;
    reset_model(PSNES_REPORT_STATUS);
    for (i = 0; i < 20; i++) city(5, 1, 1);
    CHECK(psnes_report_lines(&g_m) == 20 && psnes_report_shown(&g_m) == 7, "status: lines %d shown %d",
          psnes_report_lines(&g_m), psnes_report_shown(&g_m));
    g_m.top = 30;
    psnes_report_clamp(&g_m);
    CHECK(g_m.top == 13, "status: top clamped to 13: %d", g_m.top);
    g_m.top = -4;
    psnes_report_clamp(&g_m);
    CHECK(g_m.top == 0, "status: top clamped to 0: %d", g_m.top);
    g_m.kind = PSNES_REPORT_ATTITUDE;
    CHECK(psnes_report_shown(&g_m) == 4, "attitude: four cities shown");
    g_m.kind = PSNES_REPORT_TRADE;
    g_m.nmaint = 9;
    CHECK(psnes_report_lines(&g_m) == 20 && psnes_report_shown(&g_m) == 3, "trade income: the cities, three shown");
    g_m.sel = 1;
    CHECK(psnes_report_lines(&g_m) == 9 && psnes_report_shown(&g_m) == 6, "trade cost: the improvements, six shown");
    g_m.sel = 5;
    psnes_report_clamp(&g_m);
    CHECK(g_m.sel == 1, "trade: the tab clamped to Cost: %d", g_m.sel);
    reset_model(PSNES_REPORT_SCIENCE);
    g_m.nadv = 11;
    CHECK(psnes_report_lines(&g_m) == 6 && psnes_report_shown(&g_m) == 5, "science: two advances a line");
    reset_model(PSNES_REPORT_INTELLIGENCE);
    g_m.ncivs = 3;
    g_m.sel = 7;
    psnes_report_clamp(&g_m);
    CHECK(g_m.sel == 2, "intelligence: the chosen civ clamped: %d", g_m.sel);
    CHECK(psnes_report_lines(&g_m) == 3, "intelligence: a line a civ");
}

static void test_status_maps(void)
{
    reset_model(PSNES_REPORT_STATUS);
    city(14, 2, 1);
    psnes_report_maps(g_bg1, g_bg2, &g_m);
    CHECK(g_bg1[4][1] == E(0x0D0u, 1) && g_bg1[4][30] == (E(0x0D0u, 1) | HF) && g_bg1[25][1] == (E(0x0D0u, 1) | VF) &&
          g_bg1[25][30] == (E(0x0D0u, 1) | HF | VF), "status: the box's corners");
    CHECK(g_bg1[4][2] == E(0x0D1u, 1) && g_bg1[25][2] == (E(0x0D1u, 1) | VF) && g_bg1[10][1] == E(0x0D2u, 1) &&
          g_bg1[10][30] == (E(0x0D2u, 1) | HF) && g_bg1[10][5] == E(0x0D3u, 1), "status: edges, sides and fill");
    CHECK(g_bg1[4][12] == E(0x03Cu, 1) && g_bg1[12][12] == E(0x03Du, 1) && g_bg1[25][12] == (E(0x03Cu, 1) | VF),
          "status: the divider");
    CHECK(g_bg1[4][28] == E(0x0D6u, 1) && g_bg1[4][29] == E(0x0D7u, 1), "status: the tab");
    CHECK(g_bg1[5][1] == E(0x0D4u, 1) && g_bg1[6][1] == E(0x0D5u, 1) && g_bg1[23][1] == (E(0x0D5u, 1) | VF) &&
          g_bg1[24][1] == (E(0x0D4u, 1) | VF), "status: the scroll marks");
    CHECK(g_bg1[1][24] == E(0x023u, 3) && g_bg1[1][25] == E(0x029u, 3) && g_bg1[1][27] == E(0x020u, 3) &&
          g_bg1[2][24] == E(0x033u, 3) && g_bg1[2][29] == E(0x02Au, 3) && g_bg1[2][30] == E(0x02Bu, 3),
          "the year 3980 BC");
    CHECK(g_bg1[5][14] == E(0x0E1u, 1) && g_bg1[5][15] == E(0x0E4u, 1) && g_bg1[6][15] == E(0x0F4u, 1) &&
          g_bg1[6][16] == E(0x0EEu, 1), "status: the size and its person");
    CHECK(g_bg1[5][18] == E(0x0E2u, 1) && g_bg1[6][20] == E(0x02Cu, 1) && g_bg1[5][23] == E(0x0E8u, 1) &&
          g_bg1[6][24] == E(0x02Du, 1) && g_bg1[5][26] == E(0x0E6u, 1) && g_bg1[6][28] == E(0x0FFu, 1),
          "status: food, shields and trade with their icons");
    CHECK(g_bg1[8][15] == E(0x0D3u, 1), "status: no second city");
    g_m.year = 2065;
    psnes_report_maps(g_bg1, g_bg2, &g_m);
    CHECK(g_bg1[2][29] == E(0x03Au, 3) && g_bg1[2][30] == E(0x03Bu, 3), "the year AD");
}

static void test_military_maps(void)
{
    PsnesReportUnit *u;
    reset_model(PSNES_REPORT_MILITARY);
    u = &g_m.unit[g_m.nunits++];
    u->type = 25;
    u->attack = 10;
    u->defense = 5;
    u->moves = 3;
    u->active = 13;
    u->production = 0;
    u->lost = 4;
    psnes_report_maps(g_bg1, g_bg2, &g_m);
    CHECK(g_bg1[5][14] == E(0x079u, 1) && g_bg1[5][15] == (E(0x079u, 1) | HF) && g_bg1[5][17] == E(0x07Au, 1) &&
          g_bg1[5][21] == (E(0x07Cu, 1) | HF), "military: the A, D, M heading");
    CHECK(g_bg2[6][14] == E(0x0E1u, 1) && g_bg2[6][15] == E(0x0E0u, 1) && g_bg2[6][16] == E(0x02Eu, 1) &&
          g_bg2[7][16] == E(0x03Eu, 1) && g_bg2[6][18] == E(0x0E5u, 1) && g_bg2[6][21] == E(0x0E3u, 1),
          "military: attack / defense / moves");
    CHECK(g_bg2[6][24] == E(0x041u, 1) && g_bg2[6][25] == E(0x043u, 1) && g_bg2[6][26] == E(0x04Au, 1) &&
          g_bg2[7][25] == E(0x040u, 1) && g_bg2[7][29] == E(0x05Du, 1), "military: n Active, n Product");
    CHECK(g_bg1[26][30] == (E(0x0D0u, 1) | HF | VF) && g_bg1[24][1] == (E(0x0D5u, 1) | VF), "military: its box");
    g_m.kind = PSNES_REPORT_LOSSES;
    psnes_report_maps(g_bg1, g_bg2, &g_m);
    CHECK(g_bg1[5][14] == E(0x0D3u, 1) && g_bg2[6][21] == E(0x0E4u, 1) && g_bg2[6][16] == 0u,
          "losses: no heading, the civ's losses");
}

static void test_intel_maps(void)
{
    PsnesReportCiv *v;
    reset_model(PSNES_REPORT_INTELLIGENCE);
    v = &g_m.civs[g_m.ncivs++];
    v->civ = 3;
    v->embassy = 0;
    psnes_report_maps(g_bg1, g_bg2, &g_m);
    CHECK(g_bg1[4][13] == E(0x0D0u, 1) && g_bg2[4][1] == E(0x0D0u, 1) && g_bg2[19][12] == (E(0x0D0u, 1) | HF | VF),
          "intelligence: the civ's box and the list's");
    CHECK(g_bg2[5][14] == 0u && g_bg2[21][22] == 0u, "intelligence: no embassy, no labels");
    v->embassy = 1;
    v->treasury = 301;
    v->units = 7;
    psnes_report_maps(g_bg1, g_bg2, &g_m);
    CHECK(g_bg2[5][14] == E(0x001u, 1) && g_bg2[6][18] == E(0x015u, 1) && g_bg2[5][19] == E(0x05Fu, 1) &&
          g_bg2[15][14] == E(0x006u, 1) && g_bg2[19][18] == E(0x00Fu, 1), "intelligence: Leader, Capital, Government");
    CHECK(g_bg2[21][25] == E(0x0E3u, 1) && g_bg2[21][27] == E(0x0E1u, 1) && g_bg2[22][28] == E(0x0EFu, 1) &&
          g_bg2[21][22] == E(0x0D8u, 1), "intelligence: the treasury and its coin");
    CHECK(g_bg2[24][22] == 0u, "intelligence: the units hidden (the core's difficulty rule)");
    g_m.show_units = 1;
    psnes_report_maps(g_bg1, g_bg2, &g_m);
    CHECK(g_bg2[24][25] == E(0x0E7u, 1) && g_bg2[24][26] == E(0x00Bu, 1) && g_bg2[25][29] == E(0x01Eu, 1),
          "intelligence: n Units");
}

static void test_attitude(void)
{
    CHECK(psnes_report_gauge(0, 50, 0) == 0x068u && psnes_report_gauge(6, 50, 0) == 0x064u &&
          psnes_report_gauge(7, 50, 0) == 0x060u, "the gauge: blue from the left");
    CHECK(psnes_report_gauge(12, 0, 50) == 0x078u && psnes_report_gauge(6, 0, 50) == 0x074u &&
          psnes_report_gauge(5, 0, 50) == 0x060u, "the gauge: red from the right");
    CHECK(psnes_report_gauge(6, 50, 50) == 0x064u, "the gauge: the larger share where they meet");
    reset_model(PSNES_REPORT_ATTITUDE);
    city(3, 1, 1);
    g_m.population = 60000;
    g_m.happy = 1;
    g_m.content = 1;
    g_m.unhappy = 1;
    psnes_report_maps(g_bg1, g_bg2, &g_m);
    CHECK(g_bg1[5][2] == E(0x069u, 1) && g_bg1[5][11] == E(0x06Du, 1) && g_bg1[5][15] == E(0x06Cu, 1),
          "attitude: HAPPY, UnHAPPY");
    CHECK(g_bg1[6][2] == E(0x068u, 1) && g_bg1[6][14] == E(0x078u, 1), "attitude: the gauge's ends");
    CHECK(g_bg1[5][24] == E(0x0E6u, 1) && g_bg1[5][28] == E(0x0E0u, 1) && g_bg1[6][29] == E(0x0EEu, 1),
          "attitude: the population");
    CHECK(g_bg1[12][2] == E(0x080u, 4) && g_bg1[12][3] == E(0x083u, 4) && g_bg1[12][4] == E(0x084u, 4) &&
          g_bg1[13][2] == E(0x090u, 4) && g_bg1[12][5] == E(0x0D3u, 1), "attitude: happy, content, unhappy");
    g_m.city[0].specialists = 1;
    g_m.city[0].unhappy = 0;
    g_m.city[0].specialist_types = 3;
    psnes_report_maps(g_bg1, g_bg2, &g_m);
    CHECK(g_bg1[12][4] == E(0x088u, 4), "attitude: a scientist");
}

static void test_trade_maps(void)
{
    reset_model(PSNES_REPORT_TRADE);
    city(5, 1, 1);
    city(5, 1, 1);
    g_m.city[1].disorder = 1;
    psnes_report_maps(g_bg1, g_bg2, &g_m);
    CHECK(g_bg1[4][4] == E(0x0D0u, 1) && g_bg1[11][27] == (E(0x0D0u, 1) | HF | VF) && g_bg1[6][16] == E(0x0DBu, 1) &&
          g_bg1[10][16] == E(0x0DBu, 1), "trade: the totals' box and colons");
    CHECK(g_bg1[5][21] == E(0x0D3u, 1) && g_bg1[8][22] == E(0x0D3u, 1), "trade: no totals before the core's");
    CHECK(g_bg1[14][2] == E(0x0B0u, 3) && g_bg1[15][7] == E(0x0C5u, 3) && g_bg1[16][2] == E(0x0B6u, 1),
          "trade: Income chosen");
    CHECK(g_bg1[16][20] == E(0x0E3u, 1) && g_bg1[17][21] == E(0x0FEu, 1) && g_bg1[16][24] == E(0x0E2u, 1) &&
          g_bg1[17][25] == E(0x0EFu, 1) && g_bg1[16][28] == E(0x0E0u, 1) && g_bg1[17][29] == E(0x010u, 1),
          "trade: luxuries, taxes, science");
    CHECK(g_bg1[20][24] == E(0x0D3u, 1), "trade: no numbers in disorder");
    g_m.turns = 7;
    g_m.income = 1345;
    g_m.costs = 0;
    g_m.sel = 1;
    g_m.nmaint = 1;
    g_m.maint[0].id = 2;
    g_m.maint[0].count = 15;
    g_m.maint[0].cost = 30;
    psnes_report_maps(g_bg1, g_bg2, &g_m);
    CHECK(g_bg1[5][21] == E(0x0E7u, 1) && g_bg1[7][18] == E(0x0E1u, 1) && g_bg1[8][22] == E(0x0EFu, 1) &&
          g_bg1[9][21] == E(0x0E0u, 1), "trade: the core's totals");
    CHECK(g_bg1[14][2] == E(0x0B0u, 1) && g_bg1[16][2] == E(0x0B6u, 3), "trade: Cost chosen");
    CHECK(g_bg1[14][27] == E(0x0E3u, 1) && g_bg1[14][28] == E(0x0E0u, 1) && g_bg1[15][29] == E(0x0EFu, 1) &&
          g_bg1[16][24] == E(0x0D3u, 1), "trade: an improvement's cost");
}

static void test_science_maps(void)
{
    reset_model(PSNES_REPORT_SCIENCE);
    g_m.cost = 28;
    g_m.progress = 14;
    psnes_report_maps(g_bg1, g_bg2, &g_m);
    CHECK(g_bg1[4][2] == E(0x0D0u, 1) && g_bg1[11][1] == E(0x0D0u, 1) && g_bg1[12][1] == E(0x0D4u, 1),
          "science: its boxes");
    CHECK(g_bg1[7][26] == E(0x0E2u, 1) && g_bg1[7][27] == E(0x0E8u, 1) && g_bg1[8][28] == E(0x010u, 1) &&
          g_bg1[7][25] == E(0x02Eu, 1) && g_bg1[7][23] == E(0x0E1u, 1) && g_bg1[7][24] == E(0x0E4u, 1),
          "science: bulbs / cost");
    CHECK(g_bg1[9][3] == E(0x068u, 1) && g_bg1[9][15] == E(0x068u, 1) && g_bg1[9][16] == E(0x060u, 1) &&
          g_bg1[9][28] == E(0x060u, 1), "science: the gauge half full");
    g_m.progress = 99;
    psnes_report_maps(g_bg1, g_bg2, &g_m);
    CHECK(g_bg1[9][28] == E(0x068u, 1), "science: the gauge full past the cost");
    g_m.cost = 0;
    psnes_report_maps(g_bg1, g_bg2, &g_m);
    CHECK(g_bg1[9][3] == E(0x0D3u, 1), "science: no gauge without a cost");
    reset_model(PSNES_REPORT_NONE);
    psnes_report_maps(g_bg1, g_bg2, &g_m);
    CHECK(g_bg1[4][1] == 0u && g_bg1[1][27] == 0u, "nothing for no report");
}

static void test_hit(void)
{
    int arg = 0;
    reset_model(PSNES_REPORT_STATUS);
    CHECK(psnes_report_hit(&g_m, 10, 5 * 8 - 1, &arg) == PSNES_REPORT_HIT_UP, "status: the upper mark");
    CHECK(psnes_report_hit(&g_m, 10, 24 * 8 + 3, &arg) == PSNES_REPORT_HIT_DOWN, "status: the lower mark");
    CHECK(psnes_report_hit(&g_m, 100, 100, &arg) == PSNES_REPORT_HIT_PAGE, "status: the page elsewhere");
    CHECK(psnes_report_hit(&g_m, 100, 300, &arg) == PSNES_REPORT_HIT_OUT, "outside the page");
    reset_model(PSNES_REPORT_INTELLIGENCE);
    g_m.ncivs = 4;
    CHECK(psnes_report_hit(&g_m, 40, 71, &arg) == PSNES_REPORT_HIT_LINE && arg == 2, "intelligence: line 2 (%d)", arg);
    CHECK(psnes_report_hit(&g_m, 40, 5 + 8 * 13, &arg) == PSNES_REPORT_HIT_PAGE, "intelligence: past its civs");
    reset_model(PSNES_REPORT_TRADE);
    CHECK(psnes_report_hit(&g_m, 24, 127, &arg) == PSNES_REPORT_HIT_TAB && arg == 1, "trade: the Cost tab");
    CHECK(psnes_report_hit(&g_m, 24, 111, &arg) == PSNES_REPORT_HIT_TAB && arg == 0, "trade: the Income tab");
    CHECK(psnes_report_hit(&g_m, 74, 115, &arg) == PSNES_REPORT_HIT_UP, "trade: its list's mark in column 9");
}

static uint32_t at(const uint32_t *px, int x, int y)
{
    return px[(size_t)(y - 1) * W + (size_t)x];      /* the page's row y on the frame's y - 1 */
}

static void test_draw(void)
{
    static PsnesReportArt a;
    uint32_t *px = (uint32_t *)calloc((size_t)W * H, sizeof *px);
    int p, c;
    CHECK(px != NULL, "the frame");
    if (px == NULL) return;
    CHECK(!psnes_report_art_init(&a, NULL, 0u) && !psnes_report_art_init(&a, g_rom, 0x100u),
          "no art from a missing or short image");
    memset(&a, 0, sizeof a);
    a.ok = 1;
    a.rom = g_rom;
    for (p = 0; p < 8; p++)
        for (c = 0; c < 16; c++) a.bg[p][c] = 0x010000u * (unsigned)p + (unsigned)c;
    a.bg[0][0] = 0x000000u;
    memset(a.sheet + 32u * 0x0D3u, 0xFF, 16u);         /* the fill: colour 3 all over */
    reset_model(PSNES_REPORT_INTELLIGENCE);
    g_m.ncivs = 2;
    (void)snprintf(g_m.civs[0].adjective, sizeof g_m.civs[0].adjective, "AA");
    (void)snprintf(g_m.civs[1].adjective, sizeof g_m.civs[1].adjective, "AA");
    g_m.sel = 1;
    psnes_report_draw(px, &g_m, &a, NULL);
    CHECK(at(px, 2, 2) == 0x000000u, "the backdrop where the logo has nothing: %06X", at(px, 2, 2));
    CHECK(at(px, 200, 100) == 0x010003u, "the civ's box filled in palette 1's colour 3: %06X", at(px, 200, 100));
    CHECK(at(px, 17, 11) == 0x030001u && at(px, 18, 11) == 0x030002u && at(px, 25, 11) == 0x030001u,
          "the title's letters in palette 3 from column 2 (%06X %06X)", at(px, 17, 11), at(px, 18, 11));
    CHECK(at(px, 17, 43) == 0x010001u, "the first civ in palette 1: %06X", at(px, 17, 43));
    CHECK(at(px, 16, 56) == 0x030003u && at(px, 17, 56) == 0x030008u && at(px, 95, 56) == 0x030008u &&
          at(px, 16, 57) == 0x030007u && at(px, 95, 57) == 0x030008u && at(px, 20, 71) == 0x030007u &&
          at(px, 95, 71) == 0x030003u && at(px, 40, 64) == 0x030003u, "the chosen civ's box");
    CHECK(at(px, 17, 59) == 0x030001u && at(px, 18, 59) == 0x030002u, "the chosen civ in palette 3");
    CHECK(at(px, 113, 67) == 0x010001u, "no embassy: its words: %06X", at(px, 113, 67));
    a.ok = 0;
    psnes_report_draw(px, &g_m, &a, NULL);
    CHECK(at(px, 200, 100) == 0x000000u, "no art: the backdrop only");
    free(px);
}

static void test_bridge(void)
{
    HostEvent e, out[4];
    psnes_report_reset();
    memset(&e, 0, sizeof e);
    e.type = HOST_EV_KEYDOWN;
    e.vk = 0x1Bu;
    CHECK(!psnes_report_ready() && psnes_report_model()->kind == PSNES_REPORT_NONE, "the bridge idle");
    CHECK(psnes_report_filter(&e, out, 4) == 0 && psnes_report_release(out, 4) == 0, "no input taken while idle");
}

int main(int argc, char **argv)
{
    long live0 = hh_live_allocs;
    if (argc < 3) {
        printf("usage: test_psnes_report <gamedata> <outdir>\n");
        return 2;
    }
    (void)argv;
    g_rom = (uint8_t *)calloc(1, ROM_SIZE);
    if (g_rom == NULL) return 2;
    build_rom();
    test_lists();
    test_status_maps();
    test_military_maps();
    test_intel_maps();
    test_attitude();
    test_trade_maps();
    test_science_maps();
    test_hit();
    test_draw();
    test_bridge();
    free(g_rom);
    CHECK(hh_live_allocs == live0, "host allocations at the end: %ld", hh_live_allocs - live0);
    return pdos_check_finish("test_psnes_report");
}
