/*
 * psnes_city_page.c - the SNES graphics' city pages (psnes_city.h; docs/snes-graphics-record.md 18..22).
 *
 * The pages are the edition's city screen as the viewer's dumps show it (build/snes-analysis/emu: the BG1 map at
 * 5800h, 32 x 28 entries; BG2 at 4800h; the objects): the Production Display, the City Display and the Armed Forces
 * Display, which the edition reaches from its City Menu.  Each map is built entry by entry as the cartridge leaves it
 * (the tiles at their VRAM numbers: 000h..0AFh the city sheet C8:409B with 01Ch..020h from C8:6FDB, 0B0h..0DFh the
 * status bar's entries C4:1B34, 0E0h..0FFh the citizens D2:0B30), the text in the in-game font over the boxes'
 * fill, the icons as the objects (units 16 x 16 as the map's, buildings 24 x 16 from D3:0000), the city's squares as
 * the map's squares (psnes_map.h) and the icons of a worked square's food, shields and trade as the cartridge's
 * 2 x 2 blocks (C1:4CE9, C8:7873).  The palettes are the cartridge's CGRAM sources (BG rows C8:73D3, C8:73F3,
 * C8:7413, CB:0060, CB:0080, CB:00A0, C8:7EFB, C8:7433; OBJ rows 12..14 D3:23E0, D3:2400, D3:2420), checked against
 * the dumps' CGRAM.  The happiness page has a layout of its own (record 20): the edition's logo pattern behind (BG3,
 * D2:405D, D2:388D), its BG2 tiles numbered as that page's VRAM (000h.. D2:0B30, 100h.. C4:1B34) in the palettes
 * CA:0333, CB:0000, C8:7EFB, CC:406F, D3:23E0, D3:2400, D3:2420, CB:0120.  The build list (record 21) is the
 * edition's production change page in the city pages' tiles and palettes; the core's buy and sell questions (record
 * 22) are the edition's box over the improvement list.  Pure C over the given image and model.
 */
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "frame.h"
#include "psnes_city.h"
#include "psnes_menu.h"
#include "psnes_play.h"
#include "psnes_ppu.h"

#define ROM(b, o) ((uint32_t)((b) - 0xC0) << 16 | (uint32_t)(o))
#define SHEET ROM(0xC8, 0x409B)         /* VRAM tiles 000h..0AFh */
#define CHANGE ROM(0xC8, 0x6FDB)        /* 01Ch..020h: "change" */
#define STATUS ROM(0xC4, 0x1B34)        /* 0B0h..0DFh */
#define PEOPLE ROM(0xD2, 0x0B30)        /* 0E0h..0FFh */
#define ICONS ROM(0xD3, 0x0000)         /* the building icons: five 24 x 16 a row pair (0400h bytes), from tile 1 */
#define ICON_PAL ROM(0xD3, 0x23E0)      /* OBJ palettes 4..6 */
#define IMP_PAL ROM(0xD3, 0x2440)       /* an improvement's palette - 4 (24 bytes) */
#define WON_PAL ROM(0xD3, 0x2458)       /* a wonder's (21 bytes) */
#define NAME_WON ROM(0xC8, 0x0C72)      /* the names, each ended by FFh: the wonders (Pyramid ..), */
#define NAME_IMP ROM(0xC8, 0x0D43)      /* the improvements (Palace ..), */
#define NAME_UNIT ROM(0xC8, 0x0E20)     /* the units (SETTLER ..) */
#define SQ_TRIPLE ROM(0xC1, 0x4CE9)     /* the 100 (food, shields, trade) of a worked square's icon blocks */
#define SQ_BLOCK ROM(0xC8, 0x7873)      /* each one's block (a word in bank C8: four entries), the 101st: any other */
#define SQ_KINDS 100
#define LOGO_MAP ROM(0xD2, 0x405D)      /* the logo pattern: 16 rows of 32 entries (repeated down), */
#define LOGO_TILES ROM(0xD2, 0x388D)    /* its tiles of 2 bits a pixel */
#define ROM_END ROM(0xD3, 0x2470)

#define W PSNES_PPU_W
#define H PSNES_PPU_LINES
#define HF 0x4000u
#define VF 0x8000u
#define E(t, p) ((uint16_t)((unsigned)(t) | (unsigned)(p) << 10))

#define T_TOPLINE 0x01Au
#define T_EDGE 0x0B0u                   /* a box's corner; 0B1h its edge, 0B2h its side, 0B3h the fill */
#define T_FILL 0x0B3u
#define T_DIGIT_TOP 0x0C0u              /* the big digits: 0C0h + d over 0D0h + d */
#define T_DIGIT 0x0D0u
#define T_SMALL 0x010u                  /* the small digits 010h + d */
#define T_SHIELD 0x05Eu
#define T_WHEAT 0x05Du
#define T_BAR 0x054u
#define T_CITIZEN 0x0E0u                /* 0E0h + k over 0F0h + k */
#define T_COIN 0x0CFu                   /* the coin under a price */

/* the denominations' kinds (C1:51B3: five blocks each in bank C8): food, a food deficit, shields, a shield deficit,
 * trade, corruption.  100, 50 and 10 are a 2 x 2 icon (its top row, its lower right; the lower left the label), 5
 * the one's icon with the five's three entries, 1 one entry. */
enum { K_FOOD, K_HUNGER, K_SHIELD, K_WASTE, K_TRADE, K_CORRUPT };
static const uint16_t k_big[6][3] = {{0x070u, 0x071u, 0x081u}, {0x076u, 0x077u, 0x087u}, {0x072u, 0x073u, 0x083u},
                                     {0x078u, 0x079u, 0x089u}, {0x074u, 0x075u, 0x085u}, {0x07Au, 0x07Bu, 0x08Bu}};
static const uint16_t k_label[3] = {0x01Bu, 0x06Fu, 0x00Cu};
static const uint16_t k_one[6] = {T_WHEAT, 0x068u, T_SHIELD, 0x069u, 0x0DFu, 0x06Au};

static const uint32_t k_bgpal[8] = {ROM(0xC8, 0x73D3), ROM(0xC8, 0x73F3), ROM(0xC8, 0x7413), ROM(0xCB, 0x0060),
                                    ROM(0xCB, 0x0080), ROM(0xCB, 0x00A0), ROM(0xC8, 0x7EFB), ROM(0xC8, 0x7433)};
static const uint32_t k_hpal[8] = {ROM(0xCA, 0x0333), ROM(0xCB, 0x0000), ROM(0xC8, 0x7EFB), ROM(0xCC, 0x406F),
                                   ROM(0xD3, 0x23E0), ROM(0xD3, 0x2400), ROM(0xD3, 0x2420), ROM(0xCB, 0x0120)};

/* the City Menu's entries (its lines as the cartridge shows them) */
static const char *const k_menu[PSNES_CITY_MENU_ITEMS] = {"City", "Production", "Armed forces", "View", "Happy",
                                                           "Rename"};

int psnes_city_art_init(PsnesCityArt *a, const uint8_t *rom, uint32_t size)
{
    int p, c;
    memset(a, 0, sizeof *a);
    if (rom == NULL || size < ROM_END) return 0;
    for (p = 0; p < 8; p++)
        for (c = 0; c < 16; c++) {
            a->bg[p][c] = psnes_ppu_xrgb((uint16_t)(rom[k_bgpal[p] + 2u * (unsigned)c] |
                                                    rom[k_bgpal[p] + 2u * (unsigned)c + 1u] << 8));
            a->hbg[p][c] = psnes_ppu_xrgb((uint16_t)(rom[k_hpal[p] + 2u * (unsigned)c] |
                                                     rom[k_hpal[p] + 2u * (unsigned)c + 1u] << 8));
        }
    for (p = 0; p < 3; p++)
        for (c = 0; c < 16; c++) {
            uint32_t s = ICON_PAL + 32u * (unsigned)p + 2u * (unsigned)c;
            a->obj[p][c] = psnes_ppu_xrgb((uint16_t)(rom[s] | rom[s + 1u] << 8));
        }
    a->rom = rom;
    a->ok = 1;
    return 1;
}

/* ---- the maps ---------------------------------------------------------------------------------------------- */
static void edge(uint16_t map[28][32], int r, unsigned fl)
{
    int c;
    map[r][0] = (uint16_t)(E(T_EDGE, 0) | fl);
    for (c = 1; c < 31; c++) map[r][c] = (uint16_t)(E(T_EDGE + 1u, 0) | fl);
    map[r][31] = (uint16_t)(E(T_EDGE, 0) | fl | HF);
}

/* n's digits right-aligned to column c: big (rows r, r + 1) or small (row r) */
static void number(uint16_t map[28][32], long n, int r, int c, int big)
{
    char s[16];
    int i, len = snprintf(s, sizeof s, "%ld", n < 0 ? -n : n);
    for (i = len - 1; i >= 0 && c >= 1; i--, c--) {
        unsigned d = (unsigned)(s[i] - '0');
        if (big) {
            map[r][c] = E(T_DIGIT_TOP + d, 0);
            map[r + 1][c] = E(T_DIGIT + d, 0);
        } else {
            map[r][c] = E(T_SMALL + d, 0);
        }
    }
}

/* n's big digits from column c on (C1:63F2: the leading zeros of its five left out, at least one digit) */
static void number_left(uint16_t map[28][32], int n, int r, int c)
{
    char s[16];
    int i, len = snprintf(s, sizeof s, "%d", n < 0 ? 0 : n % 100000);
    for (i = 0; i < len && c + i < 31; i++) {
        map[r][c + i] = E(T_DIGIT_TOP + (unsigned)(s[i] - '0'), 0);
        map[r + 1][c + i] = E(T_DIGIT + (unsigned)(s[i] - '0'), 0);
    }
}

static int is_improvement(int id)
{
    return id >= 1 && id <= 24;
}

/* the citizen tile k of the n-th citizen (0..) of happy and unhappy ones: happy, content, unhappy (a man at an even
 * place of the row, a woman at an odd one: the dumps' size 9 row, 7 content then a woman and a man unhappy), then
 * the specialists (1 entertainer, 2 taxman, 3 scientist: 7, 8, 9; from the ninth an entertainer, as the core's) */
static unsigned citizen_of(const PsnesCityModel *m, int happy, int unhappy, int n)
{
    int content = m->size - m->specialists - happy - unhappy;
    unsigned sex = (unsigned)(n & 1);
    if (n < happy) return 1u + sex;
    n -= happy;
    if (n < content) return 3u + sex;
    n -= content;
    if (n < unhappy) return 5u + sex;
    n -= unhappy;
    if (n >= 8) return 7u;
    {
        unsigned t = (m->specialist_types >> (2 * n)) & 3u;
        return 6u + (t != 0u ? t : 1u);
    }
}

static unsigned citizen(const PsnesCityModel *m, int n)
{
    return citizen_of(m, m->happy, m->unhappy, n);
}

/* n as the cartridge counts it out (C1:7B76): hundreds, fifties, tens, fives, ones */
static void deco(int n, int d[5])
{
    if (n < 0) n = 0;
    d[0] = n / 100;
    d[1] = n % 100 / 50;
    d[2] = n % 50 / 10;
    d[3] = n % 10 / 5;
    d[4] = n % 5;
}

/* denomination q (0..3) of a kind as the 2 x 2 entries from (r, c) */
static void big(uint16_t map[28][32], int r, int c, int q, int kind)
{
    uint16_t e[4];
    if (q < 3) {
        e[0] = k_big[kind][0];
        e[1] = k_big[kind][1];
        e[2] = k_label[q];
        e[3] = k_big[kind][2];
    } else {
        e[0] = k_one[kind];
        e[1] = 0x09Fu;
        e[2] = 0x08Eu;
        e[3] = 0x0AFu;
    }
    if (r < 0 || r > 26 || c < 0 || c > 30) return;
    map[r][c] = E(e[0], 0);
    map[r][c + 1] = E(e[1], 0);
    map[r + 1][c] = E(e[2], 0);
    map[r + 1][c + 1] = E(e[3], 0);
}

/* n in a box's cells (the cell j's top left at (r0 + 2 (j / per), c0 + 2 (j % per)), j < cells): each big
 * denomination a cell, then the ones in the next cell's quarters (C1:9B61, C1:9C33) */
static void box(uint16_t map[28][32], int n, int kind, int r0, int c0, int per, int cells)
{
    int d[5], j = 0, q, i;
    deco(n, d);
    for (q = 0; q < 4; q++)
        for (i = 0; i < d[q] && j < cells; i++, j++) big(map, r0 + 2 * (j / per), c0 + 2 * (j % per), q, kind);
    if (j < cells)
        for (i = 0; i < d[4]; i++) map[r0 + 2 * (j / per) + i / 2][c0 + 2 * (j % per) + i % 2] = E(k_one[kind], 0);
}

/* the entry offset of slot s from a group's origin (C1:5123: each 2 x 2 cell's quarters in turn) */
static int slot(int s)
{
    return 2 * (s / 4) + s % 2 + 32 * ((s % 4) / 2);
}

/* a row of the lower box (C1:9D0A, C1:9D65, C1:9DC6) from (r, 1): the first group, a bar, the second group.  The
 * icons take the slots in turn, a big denomination four, a one one; an icon whose top left would be column 30 or 31
 * of the row is not drawn and keeps its slot (C1:8126); the bar stands after the first group's last icon and the
 * second group starts after it, when it is left of column 30 (C1:A467). */
static void lower(uint16_t map[28][32], int r, int n1, int k1, int n2, int k2)
{
    int origin = 32 * r + 1, s = 0, g;
    for (g = 0; g < 2; g++) {
        int d[5], q, i, kind = g == 0 ? k1 : k2;
        deco(g == 0 ? n1 : n2, d);
        for (q = 0; q < 5; q++)
            for (i = 0; i < d[q]; i++) {
                int e = origin + slot(s);
                if (e == 32 * r + 30 || e == 32 * r + 31 || e < 0 || e >= 27 * 32) continue;
                if (q < 4) {
                    big(map, e / 32, e % 32, q, kind);
                    s += 4;
                } else {
                    map[e / 32][e % 32] = E(k_one[kind], 0);
                    s++;
                }
            }
        if (g == 0) {
            int e = origin + slot(s) + (d[4] == 2 ? -30 : d[4] == 3 ? -31 : 0);
            origin = e + 1;
            if (e + 1 <= 32 * r + 30 && e >= 0) {
                map[e / 32][e % 32] = E(T_BAR, 0);
                map[e / 32 + 1][e % 32] = (uint16_t)(E(T_BAR, 0) | VF);
                s = 0;
            }
        }
    }
}

/* the frame common to the pages: the brown line, the top box (rows 1..6), the second box's edges (7, 27) */
static void frame(uint16_t map[28][32])
{
    int r, c;
    for (c = 0; c < 32; c++) map[0][c] = E(T_TOPLINE, 6);
    for (r = 1; r < 28; r++) {
        for (c = 1; c < 31; c++) map[r][c] = E(T_FILL, 0);
        map[r][0] = E(T_EDGE + 2u, 0);
        map[r][31] = (uint16_t)(E(T_EDGE + 2u, 0) | HF);
    }
    edge(map, 1, 0u);
    edge(map, 6, VF);
    map[6][1] = E(0x001u, 0);
    map[6][2] = E(0x002u, 0);
    map[6][29] = (uint16_t)(E(0x002u, 0) | HF);
    map[6][30] = (uint16_t)(E(0x001u, 0) | HF);
    edge(map, 7, 0u);
    edge(map, 27, VF);
}

/* the top box's content: the year and its era, the population and its sign, the citizens */
static void top_box(uint16_t map[28][32], const PsnesCityModel *m)
{
    int i;
    number(map, m->year, 2, 4, 1);
    map[3][6] = E(m->year < 0 ? 0x0CAu : 0x0DAu, 0);
    map[3][7] = E(m->year < 0 ? 0x0CBu : 0x0DBu, 0);
    number(map, (long)m->size * (m->size + 1) / 2 * 10000L, 2, 29, 1);
    map[3][30] = E(0x0CEu, 0);
    for (i = 0; i < m->size && i < 30; i++) {
        unsigned k = citizen(m, i);
        map[4][1 + i] = E(T_CITIZEN + k, 6);
        map[5][1 + i] = E(T_CITIZEN + 0x10u + k, 6);
    }
}

static void production_map(uint16_t map[28][32], const PsnesCityModel *m)
{
    static const unsigned rest[6] = {0x080u, 0x082u, 0x084u, 0x08Cu, 0x08Cu, 0x08Cu};
    static const unsigned need[6] = {0x086u, 0x088u, 0x08Au, 0x08Cu, 0x08Cu, 0x08Cu};
    int r, c, i, n, left;
    map[10][0] = E(0x003u, 0);          /* under the production: "change", "buy" */
    for (c = 1; c < 20; c++) map[10][c] = E(0x007u, 0);
    map[10][20] = E(0x006u, 0);
    for (c = 21; c < 26; c++) map[10][c] = E(0x01Cu + (unsigned)(c - 21), 1);
    for (c = 26; c < 31; c++) map[10][c] = E(0x021u + (unsigned)(c - 26), 0);
    for (r = 11; r < 21; r++) map[r][20] = E(0x008u, 0);
    map[11][1] = E(0x0B4u, 0);          /* the list's scroll marks */
    map[12][1] = E(0x0B5u, 0);
    map[19][1] = (uint16_t)(E(0x0B5u, 0) | VF);
    map[20][1] = (uint16_t)(E(0x0B4u, 0) | VF);
    map[21][0] = E(0x003u, 0);          /* above the two lower boxes */
    for (c = 1; c < 31; c++) map[21][c] = E(0x007u, 0);
    map[21][16] = (uint16_t)(E(0x005u, 0) | VF);
    map[21][20] = E(0x005u, 0);
    map[21][31] = (uint16_t)(E(0x003u, 0) | HF);
    for (r = 22; r < 27; r++) map[r][16] = E(0x008u, 0);
    map[27][16] = (uint16_t)(E(0x004u, 0) | VF);
    for (c = 0; c < 6; c++) {
        map[19][21 + c] = E(rest[c], 0);
        map[20][21 + c] = E(need[c], 0);
    }
    map[19][30] = E(T_SHIELD, 0);
    map[20][30] = E(T_SHIELD, 0);
    if (m == NULL) return;
    /* the turns to complete (the core's surplus; none while it is not positive) */
    left = m->box - m->stored;
    if (left < 0) left = 0;
    if (m->surplus > 0) {
        n = (left + m->surplus - 1) / m->surplus;
        if (n < 1) n = 1;
        number(map, n, 8, 26, 1);
        map[9][27] = E(0x009u, 0);
        map[9][28] = E(0x00Au, 0);
        if (n != 1) map[9][29] = E(0x00Bu, 0);
    }
    /* the money bags of the improvements shown */
    for (i = 0; i < PSNES_CITY_ROWS && m->top + i < m->nbuild; i++)
        if (is_improvement(m->build[m->top + i])) {
            r = 11 + 2 * i;
            map[r][18] = E(0x050u, 0);
            map[r][19] = E(0x051u, 0);
            map[r + 1][18] = E(0x052u, 0);
            map[r + 1][19] = E(0x053u, 0);
        }
    box(map, m->stored, K_SHIELD, 11, 21, 5, PSNES_CITY_CELLS);
    number(map, left, 19, 29, 0);
    number(map, m->box, 20, 29, 0);
}

/* the City Display: the food box (left), the city's squares in their frame (middle), the trade routes (right),
 * the food, shields and trade (lower box) and the luxuries, taxes and science */
static void city_map(uint16_t map[28][32], const PsnesCityModel *m)
{
    static const unsigned rest[4] = {0x080u, 0x082u, 0x084u, 0x08Cu};
    static const unsigned need[4] = {0x086u, 0x088u, 0x08Au, 0x08Cu};
    int r, c, left;
    map[7][9] = E(0x058u, 0);           /* the squares' frame, columns 9..20, rows 7..18 */
    map[7][10] = E(0x059u, 0);
    map[7][11] = E(0x066u, 0);
    for (c = 12; c < 18; c++) map[7][c] = E(0x059u, 0);
    map[7][18] = (uint16_t)(E(0x066u, 0) | HF);
    map[7][19] = (uint16_t)(E(0x059u, 0) | HF);
    map[7][20] = (uint16_t)(E(0x058u, 0) | HF);
    for (r = 8; r < 18; r++) {
        unsigned fl = r == 17 ? VF : 0u;
        map[r][9] = (uint16_t)(E(0x05Cu, 0) | fl);
        map[r][20] = (uint16_t)(E(0x05Cu, 0) | fl | HF);
        for (c = 10; c < 20; c++) map[r][c] = 0u;
    }
    for (r = 8; r < 18; r += 9) {       /* the cross's corners: rows 8, 9 and 16, 17 */
        unsigned fl = r == 8 ? 0u : VF;
        int a = r == 8 ? 8 : 17, b = r == 8 ? 9 : 16;
        map[a][10] = (uint16_t)(E(0x09Eu, 0) | fl);
        map[a][11] = (uint16_t)(E(0x064u, 0) | fl);
        map[a][18] = (uint16_t)(E(0x064u, 0) | fl | HF);
        map[a][19] = (uint16_t)(E(0x09Eu, 0) | fl | HF);
        map[b][9] = (uint16_t)(E(0x062u, 0) | fl);
        map[b][10] = (uint16_t)(E(0x063u, 0) | fl);
        map[b][11] = (uint16_t)(E(0x065u, 0) | fl);
        map[b][18] = (uint16_t)(E(0x065u, 0) | fl | HF);
        map[b][19] = (uint16_t)(E(0x063u, 0) | fl | HF);
        map[b][20] = (uint16_t)(E(0x062u, 0) | fl | HF);
    }
    map[18][0] = E(0x003u, 0);          /* above the lower box */
    for (c = 1; c < 31; c++) map[18][c] = E(0x007u, 0);
    map[18][31] = (uint16_t)(E(0x003u, 0) | HF);
    map[18][9] = E(0x05Au, 0);
    map[18][10] = E(0x05Bu, 0);
    map[18][11] = E(0x067u, 0);
    for (c = 12; c < 18; c++) map[18][c] = E(0x05Bu, 0);
    map[18][18] = (uint16_t)(E(0x067u, 0) | HF);
    map[18][19] = (uint16_t)(E(0x05Bu, 0) | HF);
    map[18][20] = (uint16_t)(E(0x05Au, 0) | HF);
    for (c = 0; c < 4; c++) {
        map[16][1 + c] = E(rest[c], 0);
        map[17][1 + c] = E(need[c], 0);
    }
    map[16][8] = E(T_WHEAT, 0);
    map[17][8] = E(T_WHEAT, 0);
    map[25][2] = E(0x07Cu, 0);          /* the luxuries' diamond, the taxes' coin, the science's bulb */
    map[25][3] = E(0x07Du, 0);
    map[26][2] = E(0x07Eu, 0);
    map[26][3] = E(0x08Du, 0);
    map[25][12] = (uint16_t)(E(0x07Fu, 0) | HF);
    map[25][13] = E(0x07Fu, 0);
    map[26][12] = (uint16_t)(E(0x08Fu, 0) | HF);
    map[26][13] = E(0x08Fu, 0);
    map[25][22] = E(0x0CCu, 0);
    map[26][22] = E(0x0DCu, 0);
    if (m == NULL) return;
    box(map, m->food, K_FOOD, 8, 1, 4, PSNES_CITY_FOOD_CELLS);
    left = m->food_box - m->food;
    number(map, left < 0 ? 0 : left, 16, 7, 0);
    number(map, m->food_box, 17, 7, 0);
    {
        int f = m->food_yield, s = m->shield_yield, t = m->trade_yield - m->corruption;
        lower(map, 19, f < m->consumption ? f : m->consumption, K_FOOD, f >= m->consumption ? f - m->consumption :
              m->consumption - f, f >= m->consumption ? K_FOOD : K_HUNGER);
        lower(map, 21, s < m->support ? s : m->support, K_SHIELD, s >= m->support ? s - m->support : m->support - s,
              s >= m->support ? K_SHIELD : K_WASTE);
        lower(map, 23, t < 0 ? 0 : t, K_TRADE, m->corruption, K_CORRUPT);
    }
    number_left(map, m->luxury, 25, 5);
    number_left(map, m->tax, 25, 15);
    number_left(map, m->science, 25, 24);
}

/* the Armed Forces Display: one box with the list's scroll marks */
static void units_map(uint16_t map[28][32])
{
    map[8][1] = E(0x0B4u, 0);
    map[9][1] = E(0x0B5u, 0);
    map[24][1] = (uint16_t)(E(0x0B5u, 0) | VF);
    map[25][1] = (uint16_t)(E(0x0B4u, 0) | VF);
}

void psnes_city_map(uint16_t map[28][32], const PsnesCityModel *m)
{
    int page = m != NULL ? m->page : PSNES_CITY_PAGE_PRODUCTION;
    frame(map);
    if (m != NULL) top_box(map, m);
    if (page == PSNES_CITY_PAGE_CITY) city_map(map, m);
    else if (page == PSNES_CITY_PAGE_UNITS) units_map(map);
    else production_map(map, m);
}

/* square k's icon block (C1:832F: the triple's place in C1:4CE9, else the 101st) */
static uint32_t square_block(const uint8_t *rom, const int8_t y[3])
{
    int i;
    uint32_t p;
    for (i = 0; i < SQ_KINDS; i++) {
        const uint8_t *t = rom + SQ_TRIPLE + 3u * (unsigned)i;
        if (t[0] == (uint8_t)y[0] && t[1] == (uint8_t)y[1] && t[2] == (uint8_t)y[2]) break;
    }
    p = SQ_BLOCK + 2u * (unsigned)i;
    return ROM(0xC8, rom[p] | rom[p + 1u] << 8);
}

/* the square of offset (dx, dy) within the fat cross */
static int in_cross(int dx, int dy)
{
    return dx >= -2 && dx <= 2 && dy >= -2 && dy <= 2 && !((dx == -2 || dx == 2) && (dy == -2 || dy == 2));
}

void psnes_city_map2(uint16_t map[28][32], const PsnesCityModel *m, const PsnesCityArt *a)
{
    int k, q;
    memset(map, 0, 28u * sizeof map[0]);
    if (m == NULL || !a->ok || m->page != PSNES_CITY_PAGE_CITY) return;
    for (k = 0; k < PSNES_CITY_SQUARES; k++) {
        int dx = m->dx[k], dy = m->dy[k];
        uint32_t b;
        if (!in_cross(dx, dy) || ((dx != 0 || dy != 0) && !(m->worked & 1u << k)) || m->yields[k][0] < 0 ||
            m->yields[k][1] < 0 || m->yields[k][2] < 0)
            continue;
        b = square_block(a->rom, m->yields[k]);
        for (q = 0; q < 4; q++)
            map[12 + 2 * dy + q / 2][14 + 2 * dx + q % 2] =
                (uint16_t)(a->rom[b + 2u * (unsigned)q] | a->rom[b + 2u * (unsigned)q + 1u] << 8);
    }
}

/* a row's happy and unhappy citizens: the stage's, or the city's final ones (-1) */
static void counts(const PsnesCityModel *m, int row, int *happy, int *unhappy)
{
    *happy = row >= 0 ? m->stage[row][0] : m->happy;
    *unhappy = row >= 0 ? m->stage[row][1] : m->unhappy;
}

int psnes_city_happy_rows(const PsnesCityModel *m, int rows[PSNES_CITY_STAGES])
{
    int i, n = 0;
    if (m == NULL || !m->stages_ok) {
        rows[0] = -1;
        return 1;
    }
    for (i = 0; i < PSNES_CITY_STAGES; i++) {
        const int *s = m->stage[i];
        if (i == PSNES_CITY_STAGE_LUXURY && s[0] == 0) continue;
        if (i == PSNES_CITY_STAGE_BUILDINGS && !(m->buildings & 0x2408u)) continue;   /* temple, cathedral, colosseum */
        if (i == PSNES_CITY_STAGE_WONDERS && s[0] - s[1] == m->stage[PSNES_CITY_STAGE_MILITARY][0] -
                                                          m->stage[PSNES_CITY_STAGE_MILITARY][1])
            continue;
        rows[n++] = i;
    }
    return n;
}

void psnes_city_happy_map(uint16_t map[28][32], const PsnesCityModel *m)
{
    int rows[PSNES_CITY_STAGES], n, r, c, i, j, bottom, len;
    char s[16];
    memset(map, 0, 28u * sizeof map[0]);
    if (m == NULL) return;
    n = psnes_city_happy_rows(m, rows);
    /* the year in the citizens' sheet's big digits (020h + d over 030h + d) to column 23, its era at row 3 */
    len = snprintf(s, sizeof s, "%d", m->year < 0 ? -m->year : m->year);
    for (i = len - 1, c = 23; i >= 0 && c >= 0; i--, c--) {
        map[2][c] = E(0x020u + (unsigned)(s[i] - '0'), 2);
        map[3][c] = E(0x030u + (unsigned)(s[i] - '0'), 2);
    }
    map[3][25] = E(m->year < 0 ? 0x02Au : 0x03Au, 2);
    map[3][26] = E(m->year < 0 ? 0x02Bu : 0x03Bu, 2);
    /* the box (columns 1..30, rows 7 .. 4 n + 6) and each row's citizens at rows 8 + 4 j, 9 + 4 j from column 2 */
    bottom = 4 * n + 6;
    for (r = 7; r <= bottom; r++) {
        unsigned fl = r == bottom ? VF : 0u;
        int edge = r == 7 || r == bottom;
        map[r][1] = (uint16_t)(E(edge ? 0x100u : 0x102u, 1) | fl);
        for (c = 2; c < 30; c++) map[r][c] = (uint16_t)(E(edge ? 0x101u : 0x103u, 1) | fl);
        map[r][30] = (uint16_t)(E(edge ? 0x100u : 0x102u, 1) | fl | HF);
    }
    for (j = 0; j < n; j++) {
        int h, u;
        counts(m, rows[j], &h, &u);
        for (i = 0; i < m->size && i < 28; i++) {
            unsigned k = citizen_of(m, h, u, i);
            map[8 + 4 * j][2 + i] = E(k, 2);
            map[9 + 4 * j][2 + i] = E(0x010u + k, 2);
        }
    }
}

/* ---- the core's questions (record 22) ------------------------------------------------------------------------ */
/* the digits from s to end (one to six) into *v */
static int digits(const char *s, const char *end, long *v)
{
    long n = 0;
    if (s == NULL || end == NULL || end <= s || end - s > 6) return 0;
    for (; s < end; s++) {
        if (*s < '0' || *s > '9') return 0;
        n = n * 10 + (*s - '0');
    }
    *v = n;
    return 1;
}

/* the name from s to end into out (20h..7Eh, others '?') */
static int name_of(const char *s, const char *end, char out[PSNES_CITY_NAME])
{
    size_t n = 0;
    if (s == NULL || end == NULL || end <= s) return 0;
    for (; s < end && n < PSNES_CITY_NAME - 1u; s++)
        out[n++] = (char)((unsigned char)*s >= 0x20u && (unsigned char)*s < 0x7Fu ? *s : '?');
    out[n] = '\0';
    return 1;
}

int psnes_city_question_parse(int kind, const char *t, PsnesCityModel *m)
{
    static const char k_buy[] = "Cost to complete ", k_sell[] = "Do you want to sell your ";
    const char *a, *b, *c, *end;
    m->q_options = m->q_disorder = 0;
    m->q_cost = m->q_gold = 0;
    m->q_name[0] = '\0';
    if (t == NULL) return 0;
    if (kind == PSNES_CITY_Q_BUY) {
        if (strncmp(t, k_buy, sizeof k_buy - 1u) != 0) return 0;
        a = t + sizeof k_buy - 1u;
        b = strstr(a, ": $");
        c = b != NULL ? strstr(b + 3, "\rTreasury: $") : NULL;
        end = c != NULL ? strchr(c + 12, '\r') : NULL;
        if (end == NULL || !name_of(a, b, m->q_name) || !digits(b + 3, c, &m->q_cost) ||
            !digits(c + 12, end, &m->q_gold))
            return 0;
        if (strcmp(end + 1, "_No_Yes") == 0) m->q_options = 2;
        else if (strcmp(end + 1, "CIVIL DISORDER\r") == 0) m->q_disorder = 1;
        else if (end[1] != '\0') return 0;
        return 1;
    }
    if (kind != PSNES_CITY_Q_SELL || strncmp(t, k_sell, sizeof k_sell - 1u) != 0) return 0;
    a = t + sizeof k_sell - 1u;
    b = strstr(a, " for ");
    end = b != NULL ? strstr(b + 5, "$?_No_Yes") : NULL;
    if (end == NULL || end[9] != '\0' || !name_of(a, b, m->q_name) || !digits(b + 5, end, &m->q_cost)) return 0;
    m->q_options = 2;
    return 1;
}

/* the dump's buy question (BG2 4800h): the box over the improvement list (columns 1..19, rows 11..20); the price
 * and the treasury in the big digits to column 18 of rows 13, 15 with the coin 0CFh at column 19 of their lower
 * rows; "Yes" (030h..033h over 040h..043h) at columns 11..14 and "No" (034h..037h over 044h..047h) at 15..18 of rows
 * 18, 19, the chosen one in palette 1 (red) */
void psnes_city_question_map(uint16_t map[28][32], const PsnesCityModel *m)
{
    int r, c;
    memset(map, 0, 28u * sizeof map[0]);
    if (m == NULL || m->question == PSNES_CITY_Q_NONE) return;
    for (r = 11; r <= 20; r++)
        for (c = 1; c <= 19; c++) map[r][c] = E(T_FILL, 0);
    if (m->question == PSNES_CITY_Q_BUY) {
        number(map, m->q_cost, 13, 18, 1);
        map[14][19] = E(T_COIN, 0);
        number(map, m->q_gold, 15, 18, 1);
        map[16][19] = E(T_COIN, 0);
    }
    if (m->q_options == 2)
        for (c = 0; c < 4; c++) {
            unsigned yes = m->q_yes ? 1u : 0u;
            map[18][11 + c] = E(0x030u + (unsigned)c, yes);
            map[19][11 + c] = E(0x040u + (unsigned)c, yes);
            map[18][15 + c] = E(0x034u + (unsigned)c, 1u - yes);
            map[19][15 + c] = E(0x044u + (unsigned)c, 1u - yes);
        }
}

/* ---- the build list (record 21) ------------------------------------------------------------------------------ */
int psnes_build_parse(const char *s, PsnesBuildItem *it)
{
    const char *p = NULL, *q;
    char *end;
    long v;
    int i;
    it->turns = -1;
    it->adm[0] = it->adm[1] = it->adm[2] = -1;
    it->obsolete = (uint8_t)(s != NULL && s[0] == '*');
    for (q = s != NULL ? strstr(s, " (") : NULL; q != NULL; q = strstr(q + 1, " (")) p = q;
    if (p == NULL) return 0;
    v = strtol(p + 2, &end, 10);
    if (end == p + 2 || v < 0 || v > 32767 || strncmp(end, " turn", 5) != 0) return 0;
    it->turns = (int16_t)v;
    q = strstr(end, ", ADM:");
    if (q == NULL) return 1;
    q += 6;
    for (i = 0; i < 3; i++) {
        v = strtol(q, &end, 10);
        if (end == q || v < 0 || v > 99 || (i < 2 && *end != '/')) break;
        it->adm[i] = (int8_t)v;
        q = end + 1;
    }
    if (i < 3) it->adm[0] = it->adm[1] = it->adm[2] = -1;
    return 1;
}

/* the dump's map (the production change page, BG2 4800h): one box (rows 1..27), "Advice" (rows 2, 3, columns
 * 26..30), the heads A, D, M (row 3), the scroll marks (column 1, rows 4, 5 and 24, 25); each line from row 4 two
 * rows tall: the attack, defence and moves to columns 16, 19, 22 with the colons at 17, 20 of its lower row, the
 * turns to column 26 with "turns" at 27..29 ("turn" for one), "H" at 30 */
void psnes_build_map(uint16_t map[28][32], const PsnesBuildList *l)
{
    static const uint16_t k_advice[2][5] = {{0x090u, 0x091u, 0x092u, 0x097u, 0x098u},
                                            {0x0A0u, 0x0A1u, 0x0A2u, 0x0A7u, 0x0A8u}};
    int r, c, i;
    memset(map, 0, 28u * sizeof map[0]);
    for (r = 2; r < 27; r++) {
        map[r][0] = E(T_EDGE + 2u, 0);
        for (c = 1; c < 31; c++) map[r][c] = E(T_FILL, 0);
        map[r][31] = (uint16_t)(E(T_EDGE + 2u, 0) | HF);
    }
    edge(map, 1, 0u);
    edge(map, 27, VF);
    for (r = 0; r < 2; r++)
        for (c = 0; c < 5; c++) map[2 + r][26 + c] = E(k_advice[r][c], 0);
    map[3][15] = E(0x06Bu, 0);
    map[3][16] = (uint16_t)(E(0x06Bu, 0) | HF);
    map[3][18] = E(0x06Cu, 0);
    map[3][19] = E(0x06Du, 0);
    map[3][21] = E(0x06Eu, 0);
    map[3][22] = (uint16_t)(E(0x06Eu, 0) | HF);
    map[4][1] = E(0x0B4u, 0);
    map[5][1] = E(0x0B5u, 0);
    map[24][1] = (uint16_t)(E(0x0B5u, 0) | VF);
    map[25][1] = (uint16_t)(E(0x0B4u, 0) | VF);
    if (l == NULL) return;
    for (i = 0; i < PSNES_BUILD_LINES && l->top + i < l->count; i++) {
        const PsnesBuildItem *it = &l->item[l->top + i];
        r = 4 + 2 * i;
        if (it->adm[0] >= 0) {
            for (c = 0; c < 3; c++) number(map, it->adm[c], r, 16 + 3 * c, 1);
            map[r + 1][17] = E(0x0BBu, 0);
            map[r + 1][20] = E(0x0BBu, 0);
        }
        if (it->turns >= 0) {
            number(map, it->turns > 9999 ? 9999 : it->turns, r, 26, 1);
            map[r + 1][27] = E(0x009u, 0);
            map[r + 1][28] = E(0x00Au, 0);
            if (it->turns != 1) map[r + 1][29] = E(0x00Bu, 0);
        }
        map[r][30] = E(0x096u, 0);
        map[r + 1][30] = E(0x0A6u, 0);
    }
}

/* ---- the drawing ------------------------------------------------------------------------------------------- */
static uint32_t bg_addr(unsigned t)
{
    if (t >= 0x01Cu && t <= 0x020u) return CHANGE + 32u * (t - 0x01Cu);
    if (t < 0x0B0u) return SHEET + 32u * t;
    if (t < 0x0E0u) return STATUS + 32u * (t - 0x0B0u);
    if (t < 0x100u) return PEOPLE + 32u * (t - 0x0E0u);
    return 0u;
}

/* the page's pixel (x, y): the console shows the BG's rows 1..224 on its lines 1..224 (vertical scroll 0), the
 * objects at their Y + 1, so the frame's row y is the page's row y + 1 */
static void put(uint32_t *px, int x, int y, uint32_t c)
{
    if (x >= 0 && x < W && y >= 1 && y <= H) px[(size_t)(y - 1) * W + (size_t)x] = c;
}

/* an 8 x 8 tile of 4 bits a pixel at d into px at (x, y) in pal, colour 0 left */
static void tile(uint32_t *px, const uint8_t *d, const uint32_t pal[16], int x, int y, int hf, int vf)
{
    int r, c;
    for (r = 0; r < 8; r++) {
        int s = vf ? 7 - r : r;
        for (c = 0; c < 8; c++) {
            int b = hf ? c : 7 - c;
            unsigned v = ((d[2 * s] >> b) & 1u) | ((d[2 * s + 1] >> b) & 1u) << 1 | ((d[16 + 2 * s] >> b) & 1u) << 2 |
                         ((d[17 + 2 * s] >> b) & 1u) << 3;
            if (v != 0u) put(px, x + c, y + r, pal[v]);
        }
    }
}

/* a BG map's entries, each tile at addr(its number) in its palette row (overlay: the entries 0000h left out, the
 * layer having nothing there) */
static void layer_of(uint32_t *px, const uint8_t *rom, const uint32_t pal[8][16], uint32_t (*addr)(unsigned),
                     uint16_t map[28][32], int overlay)
{
    int r, c;
    for (r = 0; r < 28; r++)
        for (c = 0; c < 32; c++) {
            unsigned e = map[r][c];
            uint32_t at = addr(e & 0x3FFu);
            if (at != 0u && (!overlay || e != 0u))
                tile(px, rom + at, pal[(e >> 10) & 7u], 8 * c, 8 * r, (e & HF) != 0u, (e & VF) != 0u);
        }
}

static void layer(uint32_t *px, const PsnesCityArt *a, uint16_t map[28][32], int overlay)
{
    layer_of(px, a->rom, a->bg, bg_addr, map, overlay);
}

/* text in the in-game font (8 x 16 cells) at (x, y), at most n characters left of x_end; codes: the font's own (the
 * cartridge's names), else ASCII; ink, shadow: the stroke's and the shadow's colours */
static void text(uint32_t *px, const PsnesCityArt *a, const uint8_t *s, size_t n, int codes, int x, int y, int x_end,
                 uint32_t ink, uint32_t shadow)
{
    size_t i;
    for (i = 0; i < n && x + 8 <= x_end; i++, x += 8) {
        unsigned code = codes ? s[i] : psnes_font_code(s[i]), r, c;
        for (r = 0; code != 0u && r < 16u; r++)
            for (c = 0; c < 8u; c++) {
                unsigned v = psnes_glyph_px(a->rom, code, c, r);
                if (v != 0u) put(px, x + (int)c, y + (int)r, v == 1u ? ink : shadow);
            }
    }
}

static void say(uint32_t *px, const PsnesCityArt *a, const uint8_t *s, size_t n, int codes, int x, int y, int x_end)
{
    text(px, a, s, n, codes, x, y, x_end, a->bg[0][1], a->bg[0][2]);
}

/* the cartridge's name `index` in the table at t (each ended by FFh): its codes into out, its length */
static size_t name(const uint8_t *rom, uint32_t t, int index, uint8_t *out, size_t cap)
{
    size_t n = 0;
    int k = 0;
    while (k < index && n < 1024u) {
        if (rom[t++] == 0xFFu) k++;
        n++;
    }
    for (n = 0; n < cap && rom[t + n] != 0xFFu; n++) out[n] = rom[t + n];
    return n;
}

static void icon(uint32_t *px, const PsnesCityArt *a, int id, int x, int y)
{
    int i, w = id - 24, p, tx, ty;
    uint32_t base;
    if (id < 1 || id > PSNES_CITY_BUILDINGS) return;
    i = is_improvement(id) ? id - 1 : 24 + w % 21;
    p = a->rom[is_improvement(id) ? IMP_PAL + (uint32_t)(id - 1) : WON_PAL + (uint32_t)(w - 1)];
    if (p < 0 || p > 2) p = 0;
    base = ICONS + (uint32_t)(i / 5) * 0x400u + (uint32_t)((i < 40) + 3 * (i % 5)) * 32u;     /* 40.. from tile 0 */
    for (ty = 0; ty < 2; ty++)
        for (tx = 0; tx < 3; tx++)
            tile(px, a->rom + base + (uint32_t)ty * 0x200u + (uint32_t)tx * 32u, a->obj[p], x + 8 * tx, y + 8 * ty, 0,
                 0);
}

void psnes_city_icon(uint32_t *px, const PsnesCityArt *a, int id, int x, int y)
{
    if (a != NULL && a->ok) icon(px, a, id, x, y);
}

static void unit(uint32_t *px, const PsnesMapArt *ma, int civ, unsigned type, unsigned flags, int x, int y)
{
    uint8_t out[PSNES_SQ * PSNES_SQ];
    int r, c;
    memset(out, 0, sizeof out);
    if (!psnes_map_unit(ma, civ, type, flags, 0, out)) return;
    for (r = 0; r < PSNES_SQ; r++)
        for (c = 0; c < PSNES_SQ; c++)
            if (out[r * PSNES_SQ + c] != 0u) put(px, x + c, y + r, ma->rgb[out[r * PSNES_SQ + c]]);
}

/* a building's name in the cartridge's spelling */
static size_t building(const uint8_t *rom, int id, uint8_t *s, size_t cap)
{
    return is_improvement(id) ? name(rom, NAME_IMP, id - 1, s, cap) : name(rom, NAME_WON, id - 25, s, cap);
}

static void production_draw(uint32_t *px, const PsnesCityModel *m, const PsnesCityArt *a, const PsnesMapArt *ma)
{
    uint8_t s[24];
    size_t n;
    int i;
    if (m->production >= 0 && m->production < 28) {
        if (ma != NULL) unit(px, ma, m->owner, (unsigned)m->production, 0u, 16, 64);
        n = name(a->rom, NAME_UNIT, m->production, s, 13u);
        say(px, a, s, n, 1, 32, 64, W);
    } else if (m->production < 0 && -m->production <= PSNES_CITY_BUILDINGS) {
        int id = -m->production;
        icon(px, a, id, 16, 64);
        n = building(a->rom, id, s, 13u);
        say(px, a, s, n, 1, 40, 64, W);
    }
    for (i = 0; m->question == PSNES_CITY_Q_NONE && i < PSNES_CITY_ROWS && m->top + i < m->nbuild; i++) {
        int id = m->build[m->top + i];
        icon(px, a, id, 16, 88 + 16 * i);
        n = building(a->rom, id, s, 13u);
        say(px, a, s, n, 1, 40, 88 + 16 * i, W);
    }
    for (i = 0; ma != NULL && i < m->nunits && i < PSNES_CITY_UNITS; i++)
        unit(px, ma, m->owner, m->unit[i], 0u, 16 + 16 * (i % 7), 176 + 16 * (i / 7));
}

/* the squares (the map's squares in BG palette rows of the page: the sea's rows 6, 7 as row 4, C1:6546), then the
 * worked squares' icons (BG2, over them) and the trade routes' cities */
static void city_draw(uint32_t *px, const PsnesCityModel *m, const PsnesCityArt *a, const PsnesMapArt *ma)
{
    uint16_t map2[28][32];
    uint8_t out[PSNES_SQ * PSNES_SQ];
    int k, r, c, i;
    for (k = 0; ma != NULL && k < PSNES_CITY_SQUARES; k++) {
        int dx = m->dx[k], dy = m->dy[k];
        if (!in_cross(dx, dy)) continue;
        psnes_map_draw(ma, &m->sq[k], 0, out);
        for (r = 0; r < PSNES_SQ; r++)
            for (c = 0; c < PSNES_SQ; c++) {
                unsigned v = out[r * PSNES_SQ + c], row = v >> 4;
                if (v >= 128u || (v & 15u) == 0u) continue;
                if (row >= 6u) row = 4u;
                put(px, 112 + 16 * dx + c, 96 + 16 * dy + r, a->bg[row][v & 15u]);
            }
    }
    psnes_city_map2(map2, m, a);
    layer(px, a, map2, 1);
    for (i = 0; i < m->nroutes && i < 3; i++)
        say(px, a, (const uint8_t *)m->route[i], strlen(m->route[i]), 0, 168, 72 + 24 * i, 248);
}

static void units_draw(uint32_t *px, const PsnesCityModel *m, const PsnesCityArt *a, const PsnesMapArt *ma)
{
    uint8_t s[24];
    size_t n;
    int i;
    for (i = 0; i < PSNES_CITY_LINES && m->utop + i < m->npresent; i++) {
        const PsnesCityUnit *u = &m->present[m->utop + i];
        int y = 72 + 16 * i;
        if (ma != NULL) unit(px, ma, m->owner, u->type, u->flags, 32, y);
        n = name(a->rom, NAME_UNIT, u->type, s, 10u);
        say(px, a, s, n, 1, 56, y, 136);
        say(px, a, (const uint8_t *)u->home, strlen(u->home), 0, 144, y, 224);
    }
}

/* the City Menu over the page (the edition's menu box, columns 1..14, rows 13..26; the chosen entry red) */
static void menu_draw(uint32_t *px, const PsnesCityModel *m, const PsnesCityArt *a)
{
    PresentFrame f;
    PresentRect r;
    int i;
    f.w = W;
    f.h = H;
    f.px = px;
    f.damage.l = f.damage.t = f.damage.r = f.damage.b = 0;
    r.l = 8;
    r.t = 104 - 1;
    r.r = 120;
    r.b = 216 - 1;
    psnes_menu_box(&f, &r);
    for (i = 0; i < PSNES_CITY_MENU_ITEMS; i++)
        text(px, a, (const uint8_t *)k_menu[i], strlen(k_menu[i]), 0, 16, 112 + 16 * i, 120,
             i == m->menu_sel ? a->bg[1][1] : PSNES_MENU_INK, PSNES_MENU_SHADOW);
}

/* the happiness page's tile t: 000h.. the citizens' sheet, 100h..103h the box */
static uint32_t happy_addr(unsigned t)
{
    if (t < 0x100u) return PEOPLE + 32u * t;
    if (t < 0x104u) return STATUS + 32u * (t - 0x100u);
    return 0u;
}

/* the logo pattern behind the happiness page (BG3: 2 bits a pixel, palette p's colours the CGRAM's 4 p.., colour 0
 * left to the backdrop) */
static void logo(uint32_t *px, const PsnesCityArt *a)
{
    int r, c, y, x;
    for (r = 0; r <= 28; r++)
        for (c = 0; c < 32; c++) {
            uint32_t at = LOGO_MAP + 2u * (unsigned)(32 * (r % 16) + c);
            unsigned e = a->rom[at] | a->rom[at + 1u] << 8, t = e & 0x3FFu, p = (e >> 10) & 7u;
            const uint8_t *d = a->rom + LOGO_TILES + 16u * t;
            if (t == 0u || t > 0x80u) continue;
            for (y = 0; y < 8; y++) {
                int s = (e & VF) ? 7 - y : y;
                for (x = 0; x < 8; x++) {
                    int b = (e & HF) ? x : 7 - x;
                    unsigned v = ((d[2 * s] >> b) & 1u) | ((d[2 * s + 1] >> b) & 1u) << 1;
                    if (v != 0u) put(px, 8 * c + x, 8 * r + y, a->hbg[(4u * p + v) / 16u][(4u * p + v) % 16u]);
                }
            }
        }
}

/* the happiness page: the logo, the box with each stage's citizens, the city's name, the title and each stage's
 * cause between its row and the row before (the buildings' icons from x 160, the units keeping order from x 176) */
static void happy_draw(uint32_t *px, const PsnesCityModel *m, const PsnesCityArt *a, const PsnesMapArt *ma)
{
    static const uint8_t k_title[] = "Happy";
    static const int k_bit[3] = {3, 13, 10}, k_id[3] = {4, 14, 11};    /* temple, colosseum, cathedral */
    uint16_t map[28][32];
    int rows[PSNES_CITY_STAGES], n = psnes_city_happy_rows(m, rows), j, k, b;
    logo(px, a);
    psnes_city_happy_map(map, m);
    layer_of(px, a->rom, a->hbg, happy_addr, map, 1);
    text(px, a, (const uint8_t *)m->name, strlen(m->name), 0, 40, 16, W, a->hbg[0][1], a->hbg[0][2]);
    text(px, a, k_title, sizeof k_title - 1u, 0, 104, 40, W, a->hbg[0][1], a->hbg[0][2]);
    for (j = 0; j < n; j++) {
        int y = 48 + 32 * j;
        if (rows[j] == PSNES_CITY_STAGE_BUILDINGS) {
            for (k = b = 0; k < 3; k++)
                if (m->buildings & 1u << k_bit[k]) icon(px, a, k_id[k], 160 - 24 * b++, y);
        } else if (rows[j] == PSNES_CITY_STAGE_MILITARY && ma != NULL) {
            for (k = 0; k < m->nhappy_units && k < 3; k++)
                unit(px, ma, m->owner, m->happy_unit[k], 0u, 176 - 16 * k, y);
        }
    }
}

/* text as the font's codes (the in-game font: psnes_font_code) */
static size_t codes_of(const char *t, uint8_t *s, size_t cap)
{
    size_t n;
    for (n = 0; t[n] != '\0' && n < cap; n++) s[n] = (uint8_t)psnes_font_code((unsigned char)t[n]);
    return n;
}

/* the question's item in the cartridge's spelling: the production bought, the building sold (else the core's) */
static size_t item_codes(const PsnesCityArt *a, const PsnesCityModel *m, uint8_t *s, size_t cap)
{
    int id = m->question == PSNES_CITY_Q_SELL ? m->q_building : m->production < 0 ? -m->production : 0;
    if (m->question == PSNES_CITY_Q_BUY && m->production >= 0 && m->production < 28)
        return name(a->rom, NAME_UNIT, m->production, s, cap);
    if (id >= 1 && id <= PSNES_CITY_BUILDINGS) return building(a->rom, id, s, cap);
    return codes_of(m->q_name, s, cap);
}

/* the question over the improvement list: its box, digits and buttons, the cartridge's words (C8:7E48: "Do you want
 * to sell" / "your <name>" / "for <n><coin>?"; C8:7E6A: "Cost to complete" / "<name>:" / "Treasury:", "CIVIL
 * DISORDER") from x 8 on the rows 11, 13, 15 */
static void question_draw(uint32_t *px, const PsnesCityModel *m, const PsnesCityArt *a)
{
    uint16_t map[28][32];
    uint8_t s[48];
    size_t n;
    char num[16];
    psnes_city_question_map(map, m);
    layer(px, a, map, 1);
    if (m->question == PSNES_CITY_Q_BUY) {
        n = codes_of("Cost to complete", s, sizeof s);
        say(px, a, s, n, 1, 8, 88, 160);
        n = item_codes(a, m, s, 13u);
        s[n++] = (uint8_t)psnes_font_code(':');
        say(px, a, s, n, 1, 8, 104, 128);
        n = codes_of("Treasury:", s, sizeof s);
        say(px, a, s, n, 1, 8, 120, 160);
        if (m->q_disorder) {
            n = codes_of("CIVIL DISORDER", s, sizeof s);
            say(px, a, s, n, 1, 8, 144, 160);
        }
        return;
    }
    n = codes_of("Do you want to sell", s, sizeof s);
    say(px, a, s, n, 1, 8, 88, 160);
    n = codes_of("your ", s, sizeof s);
    n += item_codes(a, m, s + n, 14u);
    say(px, a, s, n, 1, 8, 104, 160);
    (void)snprintf(num, sizeof num, "for %ld", m->q_cost);
    n = codes_of(num, s, sizeof s - 2u);
    s[n++] = 0x4Du;                     /* the font's coin */
    s[n++] = (uint8_t)psnes_font_code('?');
    say(px, a, s, n, 1, 8, 120, 160);
}

void psnes_city_draw(uint32_t *px, const PsnesCityModel *m, const PsnesCityArt *a, const PsnesMapArt *ma)
{
    uint16_t map[28][32];
    int i, c;
    for (i = 0; i < W * H; i++) px[i] = a->bg[0][0];
    if (!a->ok) return;
    if (m != NULL && m->page == PSNES_CITY_PAGE_HAPPY) {
        for (i = 0; i < W * H; i++) px[i] = a->hbg[0][0];
        happy_draw(px, m, a, ma);
    } else {
        psnes_city_map(map, m);
        layer(px, a, map, 0);
        for (c = 0; c < 32; c++) tile(px, a->rom + SHEET, a->bg[0], 8 * c, 224, 0, 0);   /* row 28: entry 0000h */
        if (m == NULL) return;
        say(px, a, (const uint8_t *)m->name, strlen(m->name), 0, 80, 16, W);
        if (m->page == PSNES_CITY_PAGE_CITY) city_draw(px, m, a, ma);
        else if (m->page == PSNES_CITY_PAGE_UNITS) units_draw(px, m, a, ma);
        else production_draw(px, m, a, ma);
        if (m->question != PSNES_CITY_Q_NONE) question_draw(px, m, a);
    }
    if (m->menu_open) menu_draw(px, m, a);
}

int psnes_city_hit(const PsnesCityModel *m, int x, int y, int *arg)
{
    *arg = -1;
    if (m == NULL) return PSNES_CITY_HIT_NONE;
    if (m->question != PSNES_CITY_Q_NONE) {   /* the question's buttons only */
        if (m->q_options == 2 && y >= 144 && y < 160 && x >= 88 && x < 152)
            return x < 120 ? PSNES_CITY_HIT_YES : PSNES_CITY_HIT_NO;
        return PSNES_CITY_HIT_NONE;
    }
    if (m->menu_open) {
        if (x >= 8 && x < 120 && y >= 112 && y < 112 + 16 * PSNES_CITY_MENU_ITEMS) {
            *arg = (y - 112) / 16;
            return PSNES_CITY_HIT_MENU;
        }
        return PSNES_CITY_HIT_NONE;
    }
    if (m->page == PSNES_CITY_PAGE_HAPPY) return PSNES_CITY_HIT_NONE;
    if (y >= 32 && y < 48 && x >= 8 && x < 8 + 8 * (m->size < 30 ? m->size : 30)) {
        *arg = (x - 8) / 8;
        return PSNES_CITY_HIT_CITIZEN;
    }
    if (m->page == PSNES_CITY_PAGE_CITY) {
        int dx, dy, k;
        if (x < 80 || x >= 160 || y < 64 || y >= 144) return PSNES_CITY_HIT_NONE;
        dx = (x - 80) / 16 - 2;
        dy = (y - 64) / 16 - 2;
        for (k = 0; k < PSNES_CITY_SQUARES; k++)
            if (m->dx[k] == dx && m->dy[k] == dy && in_cross(dx, dy)) {
                *arg = k;
                return PSNES_CITY_HIT_SQUARE;
            }
        return PSNES_CITY_HIT_NONE;
    }
    if (m->page == PSNES_CITY_PAGE_UNITS) {
        if (x >= 8 && x < 16 && y >= 64 && y < 80) return PSNES_CITY_HIT_UP;
        if (x >= 8 && x < 16 && y >= 192 && y < 208) return PSNES_CITY_HIT_DOWN;
        if (x >= 16 && x < 240 && y >= 72 && y < 72 + 16 * PSNES_CITY_LINES && m->utop + (y - 72) / 16 < m->npresent) {
            *arg = m->utop + (y - 72) / 16;
            return PSNES_CITY_HIT_UNIT;
        }
        return PSNES_CITY_HIT_NONE;
    }
    if (y >= 80 && y < 88 && x >= 168 && x < 208) return PSNES_CITY_HIT_CHANGE;
    if (y >= 80 && y < 88 && x >= 208 && x < 248) return PSNES_CITY_HIT_BUY;
    if (x >= 8 && x < 16 && y >= 88 && y < 104) return PSNES_CITY_HIT_UP;
    if (x >= 8 && x < 16 && y >= 152 && y < 168) return PSNES_CITY_HIT_DOWN;
    if (x >= 144 && x < 160 && y >= 88 && y < 88 + 16 * PSNES_CITY_ROWS) {
        int k = m->top + (y - 88) / 16;
        if (k < m->nbuild && is_improvement(m->build[k])) {
            *arg = k;
            return PSNES_CITY_HIT_SELL;
        }
    }
    return PSNES_CITY_HIT_NONE;
}

/* the build list: the map; each line's icon at x 16 (the unit as the map's object, a building's 24 x 16 icon) and
 * its name in the cartridge's spelling (a unit's from x 32 to the A head, a building's from x 40 to column 17), the
 * chosen item's in the City Menu's red (BG palette 1) */
void psnes_build_draw(uint32_t *px, const PsnesBuildList *l, const PsnesCityArt *a, const PsnesMapArt *ma)
{
    uint16_t map[28][32];
    uint8_t s[24];
    size_t n;
    int i, c;
    for (i = 0; i < W * H; i++) px[i] = a->bg[0][0];
    if (!a->ok) return;
    psnes_build_map(map, l);
    layer(px, a, map, 0);
    for (c = 0; c < 32; c++) tile(px, a->rom + SHEET, a->bg[0], 8 * c, 224, 0, 0);
    for (i = 0; l != NULL && i < PSNES_BUILD_LINES && l->top + i < l->count; i++) {
        const PsnesBuildItem *it = &l->item[l->top + i];
        int y = 32 + 16 * i, red = l->top + i == l->sel;
        uint32_t ink = a->bg[red][1], shadow = a->bg[red][2];
        if (it->code >= 0 && it->code < 28) {
            if (ma != NULL) unit(px, ma, l->owner, (unsigned)it->code, 0u, 16, y);
            n = name(a->rom, NAME_UNIT, it->code, s, 13u);
            text(px, a, s, n, 1, 32, y, 120, ink, shadow);
        } else if (it->code < 0 && -it->code <= PSNES_CITY_BUILDINGS) {
            icon(px, a, -it->code, 16, y);
            n = building(a->rom, -it->code, s, 13u);
            text(px, a, s, n, 1, 40, y, 144, ink, shadow);
        }
    }
}

int psnes_build_hit(const PsnesBuildList *l, int x, int y, int *arg)
{
    int i;
    *arg = -1;
    if (l == NULL) return PSNES_BUILD_HIT_NONE;
    if (x >= 208 && x < 248 && y >= 16 && y < 32) return PSNES_BUILD_HIT_ADVICE;
    if (x >= 8 && x < 16 && y >= 32 && y < 48) return PSNES_BUILD_HIT_UP;
    if (x >= 8 && x < 16 && y >= 192 && y < 208) return PSNES_BUILD_HIT_DOWN;
    if (y < 32 || y >= 32 + 16 * PSNES_BUILD_LINES || x < 16 || x >= 248) return PSNES_BUILD_HIT_NONE;
    i = l->top + (y - 32) / 16;
    if (i >= l->count) return PSNES_BUILD_HIT_NONE;
    *arg = i;
    return x >= 240 ? PSNES_BUILD_HIT_HELP : PSNES_BUILD_HIT_ITEM;
}
