/*
 * test_psnes_info.c - the SNES graphics' World reports (OPT-GFX-SNES-05, sixth part; docs/snes-graphics-record.md
 * 31): the core's words read (the Demographics' values and units, the numbers, a wonder's two rows, the historian's
 * short line), the clamp, each page's map (Top Five's box; the Score's capitals, citizens' pairs and points with a
 * minus; the Demographics' buttons, large digits, units and ranks on both pages; the Wonders' buttons), the controls,
 * the pages drawn (the box, the labels, the titles, the digits, the citizens, the minus, the historian's two pages),
 * the Hall of Fame (an entry's two rows: the year at the right end, BC, the names cut, an empty entry, the rating's
 * 16-bit product; its page: the title, the box, the rows, the new entry in red) and the bridge idle.
 * No byte of the cartridge is in the repository: the sheets' tiles, the font's glyph and the texts are written here.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../platform/w16/host.h"
#include "../present/psnes_info.h"
#include "headless/host_headless.h"
#include "pdos_check.h"

#define ROM_SIZE 0x130000u
#define FONT 0x120000u                  /* D2:0000 */
#define TEXTS 0x040000u                 /* C4:0000 */
#define SCORE_SHEET 0x121880u           /* D2:1880 */
#define UNITS 0x1212D0u                 /* D2:12D0 */
#define DIGIT_TOP 0x120F30u             /* D2:0F30 */
#define BUTTONS 0x121580u               /* D2:1580 */
#define PAL_TEXT 0x0A0333u              /* CA:0333 */
#define WMAP 0x127916u                  /* D2:7916 */
#define WTILES 0x129116u                /* D2:9116 */
#define E(t, p) ((uint16_t)((unsigned)(t) | (unsigned)(p) << 10))
#define HF 0x4000u
#define VF 0x8000u
#define W 256
#define H 224

static uint8_t *g_rom;
static PsnesInfoModel g_m;
static uint16_t g_map[28][32];

static void glyph_col(unsigned code, unsigned col, int plane, int t, int b)
{
    unsigned top = (code / 16u) * 32u + code % 16u;
    int y;
    for (y = t; y < b; y++) {
        uint32_t o = FONT + (top + (unsigned)(y / 8) * 16u) * 16u + (uint32_t)(y % 8) * 2u + (uint32_t)plane;
        g_rom[o] |= (uint8_t)(0x80u >> col);
    }
}

/* text entry e: n items of "AA" */
static uint32_t entry(uint32_t at, int e, int n)
{
    int i;
    g_rom[TEXTS + 2u * (unsigned)e] = (uint8_t)((at - TEXTS) & 0xFFu);
    g_rom[TEXTS + 2u * (unsigned)e + 1u] = (uint8_t)((at - TEXTS) >> 8);
    for (i = 0; i < n; i++) {
        g_rom[at++] = 0x0Bu;
        g_rom[at++] = 0x0Bu;
        g_rom[at++] = i + 1 < n ? 0xFEu : 0xFFu;
    }
    return at;
}

/* the font's 'A' (stroke column 1, shadow column 2), the texts used, a pixel in the sheets' tiles drawn */
static void build_rom(void)
{
    uint32_t o = TEXTS + 0x100u;
    glyph_col(0x0Bu, 1u, 0, 3, 14);
    glyph_col(0x0Bu, 2u, 1, 3, 14);
    glyph_col(0x34u, 1u, 0, 3, 14);                     /* 'p' */
    glyph_col(0x12u, 1u, 0, 3, 14);                     /* 'H', 'S' */
    glyph_col(0x1Du, 1u, 0, 3, 14);
    o = entry(o, 11, 10);
    o = entry(o, 36, 1);
    o = entry(o, 41, 13);
    (void)entry(o, 44, 1);
    g_rom[SCORE_SHEET] = 0xFFu;                         /* 'C': its first row in colour 1 */
    g_rom[SCORE_SHEET + 16u * 12u + 6u] = 0x7Eu;        /* '-': its row 3 in colour 1 */
    g_rom[DIGIT_TOP + 32u * 3u] = 0x80u;                /* '3': its first pixel in colour 1 */
    g_rom[BUTTONS + 32u * 2u] = 0x80u;                  /* left: its first pixel in colour 1 */
    g_rom[UNITS + 16u * 7u + 1u] = 0x80u;               /* '%': its first pixel in colour 2 */
    g_rom[PAL_TEXT + 2u] = 0xFFu;                       /* the texts' ink: white */
    g_rom[PAL_TEXT + 3u] = 0x7Fu;
}

static void reset_model(int kind)
{
    memset(&g_m, 0, sizeof g_m);
    g_m.kind = kind;
}

static void test_words(void)
{
    static const struct {
        const char *s, *c;
        int unit;
    } k_values[] = {{"80,560,000", "80560000", PSNES_INFO_UNIT_NONE},
                    {"6223 million $", "6223", PSNES_INFO_UNIT_MILLION},
                    {"2.0 children", "2.0", PSNES_INFO_UNIT_CHILDREN},
                    {"-19%", "-19", PSNES_INFO_UNIT_PERCENT},
                    {"50 tons/year", "50", PSNES_INFO_UNIT_TONS_YEAR},
                    {"1,000 sq.miles", "1000", PSNES_INFO_UNIT_SQMILES},
                    {"12$ per capita", "12", PSNES_INFO_UNIT_PER_CAPITA},
                    {"45 years", "45", PSNES_INFO_UNIT_YEARS},
                    {"3 yrs", "3", PSNES_INFO_UNIT_YEARS},
                    {"8 Mtons", "8", PSNES_INFO_UNIT_MTONS},
                    {"00 tons/year", "0", PSNES_INFO_UNIT_TONS_YEAR},
                    {"-007", "-7", PSNES_INFO_UNIT_NONE},
                    {"0.5 children", "0.5", PSNES_INFO_UNIT_CHILDREN}};
    static const struct {
        const char *s, *first, *second;
        int width;
    } k_split[] = {{"The Pyramids of Rome. (Roman)", "The Pyramids of", "Rome. (Roman)", 23},
                   {"Colossus", "Colossus", "", 23},
                   {"Great Library in Babylon. (Babylonian)", "Great Library in", "Babylon. (Babylonian)", 23},
                   {"Toynbee completes his epic history:", "Toynbee completes his epic", "history:", 30},
                   {"'The HAPPIEST Civilizations in the World'", "'The HAPPIEST Civilizations in", "the World'", 30},
                   {"ABCDEFGHIJKLMNOPQRSTUVWXYZ", "ABCDEFGHIJ", "KLMNOPQRSTUVWXYZ", 10}};
    PsnesInfoValue v;
    char a[PSNES_INFO_TEXT], b[PSNES_INFO_TEXT];
    size_t i;
    for (i = 0; i < sizeof k_values / sizeof k_values[0]; i++) {
        int ok = psnes_info_value(k_values[i].s, &v);
        CHECK(ok && v.n == (int)strlen(k_values[i].c) && memcmp(v.c, k_values[i].c, (size_t)v.n) == 0 &&
                  v.unit == k_values[i].unit,
              "the value \"%s\": %d chars, unit %d", k_values[i].s, v.n, v.unit);
    }
    CHECK(!psnes_info_value("none", &v) && v.n == 0, "no value without a digit");
    CHECK(psnes_info_number("5th") == 5 && psnes_info_number("(+12)") == 12 && psnes_info_number("-30") == -30 &&
              psnes_info_number("SpaceShip: (120 possible)") == 120 && psnes_info_number("x") == 0 &&
              psnes_info_number("Pollution: (-30)") == -30,
          "the leading numbers");
    for (i = 0; i < sizeof k_split / sizeof k_split[0]; i++) {
        psnes_info_split(k_split[i].s, k_split[i].width, a, b, sizeof a);
        CHECK(strcmp(a, k_split[i].first) == 0 && strcmp(b, k_split[i].second) == 0, "split \"%s\": \"%s\" / \"%s\"",
              k_split[i].s, a, b);
    }
    psnes_info_short("3. The Fine Civilization of the Romans.", a, sizeof a);
    CHECK(strcmp(a, "3. The Fine Romans.") == 0, "the historian's short line: \"%s\"", a);
    psnes_info_short("1. Rome", a, sizeof a);
    CHECK(strcmp(a, "1. Rome") == 0, "a line without the words kept: \"%s\"", a);
}

static void test_clamp(void)
{
    reset_model(PSNES_INFO_WONDERS);
    g_m.nwonders = 9;
    g_m.top = 7;
    psnes_info_clamp(&g_m);
    CHECK(g_m.top == 5, "wonders: the last four shown at most (%d)", g_m.top);
    g_m.top = -2;
    psnes_info_clamp(&g_m);
    CHECK(g_m.top == 0, "wonders: from the first at least");
    reset_model(PSNES_INFO_DEMO);
    g_m.ndemo = 13;
    g_m.page = 3;
    psnes_info_clamp(&g_m);
    CHECK(g_m.page == 1, "demographics: two pages");
    g_m.ndemo = 5;
    psnes_info_clamp(&g_m);
    CHECK(g_m.page == 0, "demographics: one page for seven rows or fewer");
    reset_model(PSNES_INFO_HISTORY);
    g_m.page = 1;
    psnes_info_clamp(&g_m);
    CHECK(g_m.page == 1, "the historian: its second page");
    reset_model(PSNES_INFO_TOP5);
    g_m.page = 1;
    g_m.top = 3;
    psnes_info_clamp(&g_m);
    CHECK(g_m.page == 0 && g_m.top == 0, "top five: one page, no list");
}

static void test_top5_score_maps(void)
{
    reset_model(PSNES_INFO_TOP5);
    psnes_info_map(g_map, &g_m);
    CHECK(g_map[5][1] == E(0x0D0u, 1) && g_map[26][30] == (uint16_t)(E(0x0D0u, 1) | HF | VF) &&
              g_map[10][10] == E(0x0D3u, 1) && g_map[4][10] == 0u,
          "top five: its box 5..26 / 1..30");
    reset_model(PSNES_INFO_SCORE);
    g_m.citizens = 7;
    g_m.people[0] = 1;
    g_m.people[1] = 5;
    g_m.wonders = 80;
    g_m.total = 87;
    psnes_info_map(g_map, &g_m);
    CHECK(g_map[1][1] == E(0x0D0u, 1) && g_map[26][30] == (uint16_t)(E(0x0D0u, 1) | HF | VF), "score: its box");
    CHECK(g_map[3][7] == E(0x100u, 1) && g_map[3][20] == E(0x109u, 1) && g_map[3][24] == E(0x10Bu, 1) &&
              g_map[3][19] == E(0x0D3u, 1),
          "score: CIVILIZATION SCORE in the score sheet's capitals");
    CHECK(g_map[6][10] == E(0x10Eu, 1) && g_map[7][10] == E(0x10Fu, 1) && g_map[6][11] == E(0x0E7u, 1) &&
              g_map[7][11] == E(0x0F7u, 1) && g_map[6][12] == E(0x110u, 1) && g_map[7][12] == E(0x111u, 1),
          "score: the citizens' points (7)");
    CHECK(g_map[6][14] == E(0x080u, 4) && g_map[6][15] == E(0x081u, 4) && g_map[7][14] == E(0x090u, 4) &&
              g_map[6][16] == E(0x0E1u, 1) && g_map[6][17] == E(0x0D3u, 1) && g_map[6][18] == E(0x082u, 4) &&
              g_map[6][19] == E(0x083u, 4) && g_map[6][20] == E(0x0E5u, 1),
          "score: the happy and content pairs with their counts");
    CHECK(g_map[12][13] == E(0x10Eu, 1) && g_map[12][14] == E(0x0E8u, 1) && g_map[12][15] == E(0x0E0u, 1) &&
              g_map[12][16] == E(0x110u, 1),
          "score: Wonders (80) at row 12");
    CHECK(g_map[16][13] == E(0x10Eu, 1) && g_map[16][14] == E(0x0E8u, 1) && g_map[16][15] == E(0x0E7u, 1),
          "score: the total after a blank pair of rows");
    reset_model(PSNES_INFO_SCORE);
    g_m.total = 5;
    psnes_info_map(g_map, &g_m);
    CHECK(g_map[14][13] == E(0x10Eu, 1) && g_map[14][14] == E(0x0E5u, 1) && g_map[12][13] == E(0x0D3u, 1),
          "score: without items, the total at row 14");
    g_m.pollution = -30;
    psnes_info_map(g_map, &g_m);
    CHECK(g_map[12][13] == E(0x10Eu, 1) && g_map[12][14] == E(0x0D3u, 1) && g_map[12][15] == E(0x0E3u, 1) &&
              g_map[12][16] == E(0x0E0u, 1) && g_map[12][17] == E(0x110u, 1),
          "score: a negative item leaves the minus's column");
    reset_model(PSNES_INFO_SCORE);
    g_m.citizens = 1041;
    g_m.people[0] = 383;
    g_m.people[1] = 162;
    g_m.people[2] = 13;
    psnes_info_map(g_map, &g_m);
    CHECK(g_map[6][14] == E(0x0E1u, 1) && g_map[6][15] == E(0x110u, 1) && g_map[6][16] == E(0x0D3u, 1) &&
              g_map[6][17] == E(0x080u, 4) && g_map[6][19] == E(0x0E3u, 1) && g_map[6][23] == E(0x082u, 4),
          "score: long points push the pairs on");
    CHECK(g_map[8][17] == E(0x084u, 4) && g_map[9][18] == E(0x095u, 4) && g_map[8][19] == E(0x0E1u, 1) &&
              g_map[9][20] == E(0x0F3u, 1) && g_map[6][29] == E(0x0D3u, 1),
          "score: the pair that does not fit on the next rows");
}

static void test_demo_wonders_maps(void)
{
    reset_model(PSNES_INFO_DEMO);
    g_m.ndemo = 13;
    (void)psnes_info_value("33%", &g_m.value[0]);
    g_m.rank[0] = 2;
    (void)psnes_info_value("0 million $", &g_m.value[2]);
    g_m.rank[2] = 1;
    (void)psnes_info_value("1,000 sq.miles", &g_m.value[4]);
    g_m.rank[4] = 3;
    (void)psnes_info_value("2.0 children", &g_m.value[7]);
    g_m.rank[7] = 5;
    (void)psnes_info_value("12$ per capita", &g_m.value[8]);
    psnes_info_map(g_map, &g_m);
    CHECK(g_map[4][13] == E(0x1A2u, 7) && g_map[4][14] == E(0x1A3u, 7) && g_map[5][13] == E(0x1B2u, 7) &&
              g_map[4][15] == E(0x1A6u, 6) && g_map[5][16] == E(0x1B7u, 6) && g_map[4][17] == E(0x1A4u, 5),
          "demographics: left not available, down chosen, right on the first page");
    CHECK(g_map[6][16] == E(0x183u, 4) && g_map[7][16] == E(0x193u, 4) && g_map[6][17] == E(0x183u, 4) &&
              g_map[7][18] == E(0x147u, 0) && g_map[6][28] == E(0x182u, 4) && g_map[7][29] == E(0x144u, 0),
          "demographics: 33%% ranked 2nd");
    CHECK(g_map[12][16] == E(0x180u, 4) && g_map[13][17] == E(0x149u, 0) && g_map[13][19] == E(0x14Bu, 0) &&
              g_map[13][20] == E(0x148u, 0) && g_map[13][29] == E(0x143u, 0),
          "demographics: 0 million and the coin, 1st");
    CHECK(g_map[18][19] == E(0x180u, 4) && g_map[19][20] == E(0x150u, 0) && g_map[19][23] == E(0x153u, 0) &&
              g_map[19][29] == E(0x145u, 0),
          "demographics: 1000 sq.miles, 3rd");
    g_m.page = 1;
    psnes_info_map(g_map, &g_m);
    CHECK(g_map[4][13] == E(0x1A2u, 5) && g_map[4][17] == E(0x1A4u, 7), "demographics: the second page's buttons");
    CHECK(g_map[6][16] == E(0x182u, 4) && g_map[7][17] == E(0x141u, 0) && g_map[6][18] == E(0x180u, 4) &&
              g_map[7][19] == E(0x15Cu, 0) && g_map[7][22] == E(0x15Fu, 0) && g_map[7][29] == E(0x146u, 0),
          "demographics: 2.0 children, 5th, first on the second page");
    CHECK(g_map[9][16] == E(0x181u, 4) && g_map[10][17] == E(0x192u, 4) && g_map[10][18] == E(0x148u, 0) &&
              g_map[10][19] == E(0x160u, 0) && g_map[10][23] == E(0x164u, 0) && g_map[9][28] == 0u,
          "demographics: 12 coin per capita, no rank");
    reset_model(PSNES_INFO_WONDERS);
    psnes_info_map(g_map, &g_m);
    CHECK(g_map[5][26] == 0u && g_map[5][28] == 0u, "wonders: none, no buttons");
    g_m.nwonders = 6;
    psnes_info_map(g_map, &g_m);
    CHECK(g_map[5][26] == E(0x1A0u, 7) && g_map[6][27] == E(0x1B1u, 7) && g_map[5][28] == E(0x1A6u, 6),
          "wonders: up not available, down chosen");
    g_m.top = 2;
    psnes_info_map(g_map, &g_m);
    CHECK(g_map[5][26] == E(0x1A0u, 5) && g_map[5][28] == E(0x1A6u, 7), "wonders: at the end, up only");
}

static void test_hit(void)
{
    reset_model(PSNES_INFO_DEMO);
    CHECK(psnes_info_hit(&g_m, 13 * 8, 35) == PSNES_INFO_HIT_PREV, "demographics: left");
    CHECK(psnes_info_hit(&g_m, 18 * 8 + 3, 45) == PSNES_INFO_HIT_NEXT, "demographics: right");
    CHECK(psnes_info_hit(&g_m, 15 * 8, 35) == PSNES_INFO_HIT_PAGE, "demographics: down is the page's");
    CHECK(psnes_info_hit(&g_m, 13 * 8, 100) == PSNES_INFO_HIT_PAGE, "demographics: the page elsewhere");
    CHECK(psnes_info_hit(&g_m, 100, 300) == PSNES_INFO_HIT_OUT, "outside the page");
    reset_model(PSNES_INFO_WONDERS);
    CHECK(psnes_info_hit(&g_m, 26 * 8, 43) == PSNES_INFO_HIT_UP, "wonders: up");
    CHECK(psnes_info_hit(&g_m, 29 * 8 + 7, 52) == PSNES_INFO_HIT_DOWN, "wonders: down");
    reset_model(PSNES_INFO_HISTORY);
    CHECK(psnes_info_hit(&g_m, 26 * 8, 43) == PSNES_INFO_HIT_PAGE, "the historian: the page only");
    reset_model(PSNES_INFO_NONE);
    CHECK(psnes_info_hit(&g_m, 10, 10) == PSNES_INFO_HIT_OUT, "no page");
}

static uint32_t at(const uint32_t *px, int x, int y)
{
    return px[(size_t)(y - 1) * W + (size_t)x];      /* the page's row y on the frame's y - 1 */
}

static void test_draw(void)
{
    static PsnesInfoArt a;
    static PsnesReportArt ra;
    uint32_t *px = (uint32_t *)calloc((size_t)W * H, sizeof *px);
    int p, c;
    CHECK(px != NULL, "the frame");
    if (px == NULL) return;
    CHECK(!psnes_info_art_init(&a, NULL, 0u) && !psnes_info_art_init(&a, g_rom, 0x100u),
          "no art from a missing or short image");
    CHECK(psnes_info_art_init(&a, g_rom, ROM_SIZE) && a.ok && a.pal[0][1] != a.pal[0][0],
          "the art from the image: the texts' palette");
    for (p = 0; p < 4; p++)
        for (c = 0; c < 16; c++) a.pal[p][c] = 0x800000u + 0x010000u * (unsigned)p + (unsigned)c;
    memset(&ra, 0, sizeof ra);
    ra.ok = 1;
    ra.rom = g_rom;                     /* its logo pattern all blank */
    for (p = 0; p < 8; p++)
        for (c = 0; c < 16; c++) ra.bg[p][c] = 0x010000u * (unsigned)p + (unsigned)c;
    ra.bg[0][0] = 0x000000u;
    memset(ra.sheet + 32u * 0x0D3u, 0xFF, 16u);        /* the fill: colour 3 all over */
    ra.sheet[32u * 0x080u] = 0x80u;                     /* the happy man: his first pixel in colour 1 */

    reset_model(PSNES_INFO_SCORE);
    g_m.citizens = 7;
    g_m.people[0] = 1;
    g_m.pollution = -30;
    g_m.total = 50;
    psnes_info_draw(px, &g_m, &a, &ra, NULL);
    CHECK(at(px, 200, 150) == 0x010003u, "score: the box's fill: %06X", at(px, 200, 150));
    CHECK(at(px, 56, 24) == 0x010001u && at(px, 63, 24) == 0x010001u, "score: C's first row in the boxes' palette");
    CHECK(at(px, 17, 53) == 0x010001u && at(px, 18, 53) == 0x010002u, "score: Citizens in the boxes' ink and shadow");
    CHECK(at(px, 112, 48) == 0x040001u, "score: the happy pair in the citizens' palette: %06X", at(px, 112, 48));
    CHECK(at(px, 113, 103) == 0x010001u && at(px, 112, 103) == 0x010003u, "score: the pollution's minus (%06X)",
          at(px, 113, 103));
    CHECK(at(px, 17, 101) == 0x010001u, "score: the pollution's label at row 12");

    reset_model(PSNES_INFO_DEMO);
    g_m.ndemo = 13;
    (void)psnes_info_value("33%", &g_m.value[0]);
    g_m.rank[0] = 2;
    (void)snprintf(g_m.title, sizeof g_m.title, "AA");
    psnes_info_draw(px, &g_m, &a, &ra, NULL);
    CHECK(at(px, 113, 21) == 0x800001u, "demographics: the core's title centred: %06X", at(px, 113, 21));
    CHECK(at(px, 17, 53) == 0x800001u && at(px, 18, 53) == 0x800002u, "demographics: a label in the texts' palette");
    CHECK(at(px, 128, 48) == 0x040001u && at(px, 136, 48) == 0x040001u, "demographics: the large 3s (%06X)",
          at(px, 128, 48));
    CHECK(at(px, 104, 32) == 0x830001u, "demographics: left in the not-available palette: %06X", at(px, 104, 32));
    CHECK(at(px, 144, 56) == 0x800002u, "demographics: '%%' in the texts' palette: %06X", at(px, 144, 56));

    reset_model(PSNES_INFO_TOP5);
    g_m.ncities = 1;
    (void)snprintf(g_m.city[0].line, sizeof g_m.city[0].line, "AA");
    g_m.city[0].size = 3;
    g_m.city[0].happy = 1;
    psnes_info_draw(px, &g_m, &a, &ra, NULL);
    CHECK(at(px, 17, 21) == 0x800001u, "top five: the edition's title in the texts' ink");
    CHECK(at(px, 33, 53) == 0x010001u, "top five: the city's line in the boxes' ink: %06X", at(px, 33, 53));
    CHECK(at(px, 16, 64) == 0x040001u, "top five: its first citizen (happy): %06X", at(px, 16, 64));
    g_m.city[0].size = 40;
    g_m.city[0].happy = 40;
    g_m.city[0].nwonders = 3;
    psnes_info_draw(px, &g_m, &a, &ra, NULL);
    CHECK(at(px, 22, 64) == 0x040001u, "top five: a big city's citizens 3 pixels apart: %06X", at(px, 22, 64));

    reset_model(PSNES_INFO_SCORE);
    g_m.spaceship_shown = 1;
    g_m.spaceship = 120;
    psnes_info_draw(px, &g_m, &a, &ra, NULL);
    CHECK(at(px, 153, 101) == 0x010003u, "score: an arrived spaceship's points alone");
    g_m.possible = 1;
    psnes_info_draw(px, &g_m, &a, &ra, NULL);
    CHECK(at(px, 153, 101) == 0x010001u, "score: \"possible\" after the spaceship's points: %06X", at(px, 153, 101));

    reset_model(PSNES_INFO_WONDERS);
    (void)snprintf(g_m.heading, sizeof g_m.heading, "AA");
    psnes_info_draw(px, &g_m, &a, &ra, NULL);
    CHECK(at(px, 33, 21) == 0x800001u && at(px, 33, 61) == 0x800001u, "wonders: the title and the core's \"none\"");
    g_m.nwonders = 1;
    (void)snprintf(g_m.wonder_line[0], sizeof g_m.wonder_line[0], "AAAAAAAAAAAAAAAAAAAA of AA");
    psnes_info_draw(px, &g_m, &a, &ra, NULL);
    CHECK(at(px, 49, 61) == 0x800001u && at(px, 49, 77) == 0x800001u && at(px, 17, 61) == 0x000000u,
          "wonders: a line on its two rows, no icon art");

    reset_model(PSNES_INFO_HISTORY);
    (void)snprintf(g_m.title, sizeof g_m.title, "AA");
    (void)snprintf(g_m.heading, sizeof g_m.heading, "AA");
    g_m.nlines = 1;
    (void)snprintf(g_m.line[0], sizeof g_m.line[0], "AA");
    psnes_info_draw(px, &g_m, &a, &ra, NULL);
    CHECK(at(px, 17, 21) == 0x800001u && at(px, 25, 61) == 0x000000u, "the historian: the first heading alone");
    g_m.page = 1;
    psnes_info_draw(px, &g_m, &a, &ra, NULL);
    CHECK(at(px, 17, 21) == 0x800001u && at(px, 25, 61) == 0x800001u, "the historian: the heading and its lines");

    ra.ok = 0;
    psnes_info_draw(px, &g_m, &a, &ra, NULL);
    CHECK(at(px, 200, 100) == 0x000000u && at(px, 17, 21) == 0x000000u, "no advisor art: the backdrop only");
    free(px);
}

/* the World Map: its window's clamp, the pad, the art it needs, the drawing (a hand-made world art, BG2 entries and
 * a tile) */
static void test_world(void)
{
    static PsnesInfoArt a;
    static PsnesReportArt ra;
    static PsnesWorldArt wa;
    uint32_t *px = (uint32_t *)calloc((size_t)W * H, sizeof *px);
    int i;
    if (px == NULL) return;
    reset_model(PSNES_INFO_WORLD);
    g_m.wx = -4;
    g_m.wy = 20;
    psnes_info_clamp(&g_m);
    CHECK(g_m.wx == 76 && g_m.wy == 10, "the World Map: the window wraps, stops at the last rows");
    g_m.wx = 85;
    g_m.wy = -3;
    psnes_info_clamp(&g_m);
    CHECK(g_m.wx == 5 && g_m.wy == 0, "the World Map: the window wraps, stops at the first row");
    g_m.kind = PSNES_INFO_SCORE;
    psnes_info_clamp(&g_m);
    CHECK(g_m.wx == 0 && g_m.wy == 0, "the other pages: no window");
    reset_model(PSNES_INFO_WORLD);
    CHECK(psnes_info_hit(&g_m, 127, 190) == PSNES_INFO_HIT_UP &&
              psnes_info_hit(&g_m, 127, 205) == PSNES_INFO_HIT_DOWN &&
              psnes_info_hit(&g_m, 110, 199) == PSNES_INFO_HIT_PREV &&
              psnes_info_hit(&g_m, 140, 199) == PSNES_INFO_HIT_NEXT,
          "the World Map: the pad's four buttons");
    CHECK(psnes_info_hit(&g_m, 100, 188) == PSNES_INFO_HIT_PAGE && psnes_info_hit(&g_m, 50, 50) == PSNES_INFO_HIT_PAGE,
          "the World Map: the page elsewhere");
    CHECK(psnes_info_art_init(&a, g_rom, ROM_SIZE) && a.world_ok && !psnes_info_drawable(&g_m, &a),
          "the World Map: not without the world's art");
    wa.ok = 1;
    for (i = 0; i < 128; i++) wa.rgb[i] = 0x200000u + (unsigned)i;
    memset(wa.px[1], 0x41, sizeof wa.px[1]);            /* entry 1: colour 41h; entry 2: its (1, 1) 42h */
    wa.px[2][5] = 0x42u;
    a.world = &wa;
    CHECK(psnes_info_drawable(&g_m, &a), "the World Map: drawn with the world's art");
    g_rom[WMAP + 2u * 32u] = 0x01u;                     /* BG2 row 1, column 0: tile 1 in palette 6 */
    g_rom[WMAP + 2u * 32u + 1u] = 0x18u;
    g_rom[WMAP + 2u * 65u] = 0x01u;                     /* row 2, column 1: the same flipped */
    g_rom[WMAP + 2u * 65u + 1u] = 0x58u;
    g_rom[WTILES + 32u + 2u] = 0x80u;                   /* tile 1: its row 1's first pixel in colour 1 */
    g_m.sq[0][0] = 1u;
    g_m.sq[1][79] = 2u;
    g_m.wx = 79;
    g_m.view[0] = 0;
    g_m.view[1] = 10;
    g_m.view[2] = 3;
    g_m.view[3] = 2;
    psnes_info_draw(px, &g_m, &a, &ra, NULL);
    CHECK(at(px, 20, 24) == 0x200041u, "the World Map: a square's entry, the world wrapping: %06X", at(px, 20, 24));
    CHECK(at(px, 17, 29) == 0x200042u && at(px, 16, 28) == 0x200000u,
          "the World Map: the window's first column the world's last");
    CHECK(at(px, 0, 1) == 0x200061u && at(px, 15, 9) == 0x200061u, "the World Map: BG2 in palette 6, one flipped");
    CHECK(at(px, 20, 64) == 0x084231u && at(px, 21, 64) == 0xCECECEu && at(px, 22, 64) == 0xFFFFFFu,
          "the World Map: the view's frame at its square");
    CHECK(at(px, 250, 220) == 0x200000u, "the World Map: the backdrop");
    a.world = NULL;
    px[0] = 0x123456u;
    psnes_info_draw(px, &g_m, &a, &ra, NULL);
    CHECK(px[0] == 0x123456u, "the World Map: nothing drawn without the world's art");
    free(px);
}

static void fame(PsnesInfoFame *f, const char *leader, const char *civ, int year, int score, int difficulty)
{
    memset(f, 0, sizeof *f);
    (void)snprintf(f->leader, sizeof f->leader, "%s", leader);
    (void)snprintf(f->civ, sizeof f->civ, "%s", civ);
    f->year = year;
    f->score = score;
    f->difficulty = difficulty;
}

static void test_fame(void)
{
    static PsnesInfoArt a;
    static PsnesReportArt ra;
    char first[PSNES_INFO_TEXT], second[PSNES_INFO_TEXT];
    PsnesInfoFame f;
    uint32_t *px;
    int p, c;

    fame(&f, "Caesar", "Romans", 1950, 456, 4);
    psnes_info_fame_rows(&f, 1, first, second, sizeof first);
    CHECK(strcmp(first, "1. Caesar, Romans    1950 AD") == 0 && strlen(first) == PSNES_INFO_FAME_COLS,
          "fame: the first row, the year at its end: \"%s\"", first);
    CHECK(strcmp(second, "Score: 456  Rating: 45%") == 0, "fame: the score and the rating: \"%s\"", second);
    fame(&f, "Abcdefghijklmnop", "Qrstuvwxyz", -3000, 120, 0);
    psnes_info_fame_rows(&f, 5, first, second, sizeof first);
    CHECK(strcmp(first, "5. Abcdefghijklmnop  3000 BC") == 0, "fame: the names cut (no comma left), BC: \"%s\"",
          first);
    CHECK(strcmp(second, "Score: 120  Rating: 2%") == 0, "fame: Chieftain's rating: \"%s\"", second);
    fame(&f, "", "Zulus", 2, 1, 2);
    psnes_info_fame_rows(&f, 2, first, second, sizeof first);
    CHECK(strcmp(first, "2. Zulus                2 AD") == 0, "fame: no leader's name: \"%s\"", first);
    fame(&f, "Caesar", "Romans", 1950, 20000, 4);
    psnes_info_fame_rows(&f, 1, first, second, sizeof first);
    CHECK(strcmp(second, "Score: 20000  Rating: -621%") == 0, "fame: the core's 16-bit product: \"%s\"", second);
    fame(&f, "Caesar", "Romans", 1950, 0, 4);
    psnes_info_fame_rows(&f, 3, first, second, sizeof first);
    CHECK(strcmp(first, "   Empty") == 0 && second[0] == '\0', "fame: an empty entry: \"%s\" / \"%s\"", first, second);

    reset_model(PSNES_INFO_FAME);
    g_m.page = 1;
    g_m.top = 2;
    psnes_info_clamp(&g_m);
    CHECK(g_m.page == 0 && g_m.top == 0, "fame: one page, no list");
    CHECK(psnes_info_hit(&g_m, 100, 100) == PSNES_INFO_HIT_PAGE, "fame: a click on the page is the page's");
    psnes_info_map(g_map, &g_m);
    CHECK(g_map[5][1] == E(0x0D0u, 1u) && g_map[26][30] == (uint16_t)(E(0x0D0u, 1u) | HF | VF),
          "fame: Top Five's box");

    px = (uint32_t *)calloc((size_t)W * H, sizeof *px);
    CHECK(px != NULL, "fame: the frame");
    if (px == NULL) return;
    (void)psnes_info_art_init(&a, g_rom, ROM_SIZE);
    for (p = 0; p < 4; p++)
        for (c = 0; c < 16; c++) a.pal[p][c] = 0x800000u + 0x010000u * (unsigned)p + (unsigned)c;
    memset(&ra, 0, sizeof ra);
    ra.ok = 1;
    ra.rom = g_rom;
    for (p = 0; p < 8; p++)
        for (c = 0; c < 16; c++) ra.bg[p][c] = 0x010000u * (unsigned)p + (unsigned)c;
    memset(ra.sheet + 32u * 0x0D3u, 0xFF, 16u);        /* the fill: colour 3 all over */
    g_m.nfame = PSNES_INFO_FAME_SHOWN;
    g_m.fame_new = 1;
    fame(&g_m.fame[0], "AA", "AA", 1950, 456, 4);
    fame(&g_m.fame[1], "AA", "AA", 1950, 400, 4);
    fame(&g_m.fame[2], "AA", "AA", 1950, 0, 4);
    psnes_info_draw(px, &g_m, &a, &ra, NULL);
    CHECK(at(px, 81, 21) == 0x800001u, "fame: the title centred in the texts' ink: %06X", at(px, 81, 21));
    CHECK(at(px, 200, 150) == 0x010003u, "fame: the box's fill");
    CHECK(at(px, 41, 53) == 0x010001u && at(px, 42, 53) == 0x010002u, "fame: the first entry's names (%06X)",
          at(px, 41, 53));
    CHECK(at(px, 41, 69) == 0x010001u, "fame: its second row at x 40: %06X", at(px, 41, 69));
    CHECK(at(px, 41, 85) == 0x9C0829u && at(px, 42, 85) == 0x010002u && at(px, 41, 101) == 0x9C0829u,
          "fame: the new entry in red (%06X)", at(px, 41, 85));
    CHECK(at(px, 41, 117) == 0x010003u && at(px, 41, 133) == 0x010003u, "fame: an empty entry: no names, no row");
    g_m.nfame = 0;
    psnes_info_draw(px, &g_m, &a, &ra, NULL);
    CHECK(at(px, 41, 53) == 0x010003u && at(px, 81, 21) == 0x800001u, "fame: no entries read: the title and box");
    free(px);
}

static void test_bridge(void)
{
    HostEvent e, out[4];
    psnes_info_reset();
    memset(&e, 0, sizeof e);
    e.type = HOST_EV_KEYDOWN;
    e.vk = 0x1Bu;
    CHECK(!psnes_info_ready() && psnes_info_model()->kind == PSNES_INFO_NONE, "the bridge idle");
    CHECK(psnes_info_filter(&e, out, 4) == 0, "no input taken while idle");
}

int main(int argc, char **argv)
{
    long live0 = hh_live_allocs;
    if (argc < 3) {
        printf("usage: test_psnes_info <gamedata> <outdir>\n");
        return 2;
    }
    (void)argv;
    g_rom = (uint8_t *)calloc(1, ROM_SIZE);
    if (g_rom == NULL) return 2;
    build_rom();
    test_words();
    test_clamp();
    test_top5_score_maps();
    test_demo_wonders_maps();
    test_hit();
    test_draw();
    test_world();
    test_fame();
    test_bridge();
    free(g_rom);
    CHECK(hh_live_allocs == live0, "host allocations at the end: %ld", hh_live_allocs - live0);
    return pdos_check_finish("test_psnes_info");
}
