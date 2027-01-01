/*
 * psnes_report_page.c - the SNES graphics' advisor pages (psnes_report.h; docs/snes-graphics-record.md 27).
 *
 * The pages are the edition's advisor screens as the viewer's dumps show them (build/snes-analysis/emu: mode 1, the
 * logo pattern on BG3, the boxes on BG1, the lists' content on BG2 over them with its priority bit): each map is
 * built entry by entry as the cartridge leaves it, the tiles at their numbers in the advisor sheet (000h..0CFh
 * C4:0B60 through the C6:0000 decompression, 0D0h..0FFh C4:1B34), the text in the in-game font over the boxes'
 * fill, the units as the map's objects.  The boxes (rows, columns of the 32 x 28 map): City Status 4..25 / 1..30 with
 * its divider at column 12; Military 4..26 / 1..30; Intelligence the civs 4..19 / 1..12 and the civ 4..26 / 13..30;
 * Attitude 4..7 and 9..26 / 1..30; Trade 4..11 / 4..27, its tabs 13..18 / 1..8, the cities 13..26 / 9..30; Science
 * 4..10 / 2..29 and 11..26 / 1..30.  Pure C over the given image and model.
 */
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "psnes_cityview.h"
#include "psnes_menu.h"
#include "psnes_play.h"
#include "psnes_ppu.h"
#include "psnes_report.h"

#define ROM(b, o) ((uint32_t)((b) - 0xC0) << 16 | (uint32_t)(o))
#define SHEET_PACKED ROM(0xC4, 0x0B60)  /* tiles 000h..0CFh, packed (C6:0000) */
#define SHEET_TAIL ROM(0xC4, 0x1B34)    /* 0D0h..0FFh */
#define SHEET_SPLIT 0x1A00u
#define LOGO_MAP ROM(0xD2, 0x71F6)      /* the logo pattern: 28 rows of 32 entries, */
#define LOGO_TILES ROM(0xD2, 0x388D)    /* its tiles of 2 bits a pixel, */
#define LOGO_PAL ROM(0xD2, 0x78F6)      /* its four colours */
#define NAME_IMP ROM(0xC8, 0x0D43)      /* the names, each ended by FFh: the improvements (Palace ..), */
#define NAME_UNIT ROM(0xC8, 0x0E20)     /* the units (SETTLER ..), */
#define NAME_ADV ROM(0xC8, 0x0EFB)      /* the advances (Alphabet ..: the core's order), */
#define NAME_GOV ROM(0xC8, 0x117C)      /* the governments (Despotism .. Democracy, Anarchy), */
#define NAME_FUTURE ROM(0xC8, 0x11B4)   /* FutrTech1 .., */
#define LABELS ROM(0xD2, 0x70D9)        /* the advisors' labels (CityStatus ..) */
#define ROM_END ROM(0xD2, 0x7900)

#define W PSNES_PPU_W
#define H PSNES_PPU_LINES
#define HF 0x4000u
#define VF 0x8000u
#define E(t, p) ((uint16_t)((unsigned)(t) | (unsigned)(p) << 10))

/* the labels' order at D2:70D9 */
enum { L_STATUS, L_MILITARY, L_LOSS, L_INTEL, L_CAPITAL, L_GOVERNMENT, L_TREASURY, L_MILITARY_LABEL, L_PEACE, L_WAR,
       L_NOEMB, L_ATTITUDE, L_TRADE, L_DISCOVERY, L_INCOME, L_COST, L_TURN, L_SCIENCE, L_RESEARCHING, L_AGGRESSIVE,
       L_FRIENDLY, L_EXPANSION, L_PERFECTION, L_CIVILIZED, L_MILITARISTIC, L_BLANK, L_RIOTING };

#define T_CORNER 0x0D0u                 /* a box: its corner, edge, side, fill */
#define T_EDGE 0x0D1u
#define T_SIDE 0x0D2u
#define T_FILL 0x0D3u
#define T_MARK 0x0D4u                   /* the scroll marks: 0D4h over 0D5h */
#define T_TAB 0x0D6u                    /* City Status' tab: 0D6h, 0D7h */
#define T_COLON 0x0D8u
#define T_COLON2 0x0DBu
#define T_DIVIDE 0x03Cu                 /* City Status' divider: 03Ch the edges, 03Dh the column */
#define T_YEAR 0x020u                   /* the year's digits 020h + d over 030h + d */
#define T_BIG 0x0E0u                    /* the bold digits 0E0h + d over 0F0h + d */
#define T_SMALL 0x040u
#define T_SLASH 0x02Eu                  /* 02Eh over 03Eh */
#define T_PERSON 0x0EEu
#define T_COIN 0x0EFu
#define T_WHEAT 0x02Cu
#define T_SHIELD 0x02Du
#define T_TRADE 0x0FFu
#define T_LUXURY 0x0FEu
#define T_BULB 0x010u
#define T_GAUGE 0x060u                  /* 060h empty, 060h + k: k blue pixels from the left */
#define T_RED 0x070u                    /* 070h + k: k red pixels from the right */
#define T_PEOPLE 0x080u                 /* the citizens 080h + k over 090h + k */

static const uint32_t k_pal[7] = {ROM(0xC8, 0x7E9B), ROM(0xC8, 0x7EBB), ROM(0xC8, 0x7EDB), ROM(0xC8, 0x7EFB),
                                  ROM(0xCB, 0x00A0), ROM(0xCB, 0x0120), ROM(0xCB, 0x0120)};

int psnes_report_art_init(PsnesReportArt *a, const uint8_t *rom, uint32_t size)
{
    int p, c, n;
    memset(a, 0, sizeof *a);
    if (rom == NULL || size < ROM_END) return 0;
    n = psnes_cv_decompress(rom, size, SHEET_PACKED, a->sheet, SHEET_SPLIT);
    if (n != (int)SHEET_SPLIT) return 0;
    memcpy(a->sheet + SHEET_SPLIT, rom + SHEET_TAIL, PSNES_REPORT_SHEET - SHEET_SPLIT);
    for (c = 0; c < 4; c++)
        a->bg[0][c] = psnes_ppu_xrgb((uint16_t)(rom[LOGO_PAL + 2u * (unsigned)c] |
                                                rom[LOGO_PAL + 2u * (unsigned)c + 1u] << 8));
    a->bg[0][0] = psnes_ppu_xrgb(0u);  /* the backdrop: CGRAM 0 */
    for (p = 1; p < 8; p++)
        for (c = 0; c < 16; c++)
            a->bg[p][c] = psnes_ppu_xrgb((uint16_t)(rom[k_pal[p - 1] + 2u * (unsigned)c] |
                                                    rom[k_pal[p - 1] + 2u * (unsigned)c + 1u] << 8));
    a->rom = rom;
    a->ok = 1;
    return 1;
}

/* ---- the lists ------------------------------------------------------------------------------------------------ */
int psnes_report_lines(const PsnesReportModel *m)
{
    switch (m->kind) {
    case PSNES_REPORT_STATUS:
    case PSNES_REPORT_ATTITUDE: return m->ncities;
    case PSNES_REPORT_MILITARY:
    case PSNES_REPORT_LOSSES: return m->nunits;
    case PSNES_REPORT_TRADE: return m->sel == 1 ? m->nmaint : m->ncities;
    case PSNES_REPORT_SCIENCE: return (m->nadv + 1) / 2;
    case PSNES_REPORT_INTELLIGENCE: return m->ncivs;
    default: return 0;
    }
}

int psnes_report_shown(const PsnesReportModel *m)
{
    switch (m->kind) {
    case PSNES_REPORT_ATTITUDE: return 4;
    case PSNES_REPORT_TRADE: return m->sel == 1 ? 6 : 3;
    case PSNES_REPORT_SCIENCE: return 5;
    default: return 7;
    }
}

void psnes_report_clamp(PsnesReportModel *m)
{
    int last = psnes_report_lines(m) - psnes_report_shown(m);
    if (m->top > last) m->top = last;
    if (m->top < 0) m->top = 0;
    if (m->sel < 0) m->sel = 0;
    if (m->kind == PSNES_REPORT_INTELLIGENCE && m->sel >= m->ncivs) m->sel = m->ncivs > 0 ? m->ncivs - 1 : 0;
    if (m->kind == PSNES_REPORT_TRADE && m->sel > 1) m->sel = 1;
}

/* ---- the maps ------------------------------------------------------------------------------------------------- */
static void set(uint16_t map[28][32], int r, int c, uint16_t e)
{
    if (r >= 0 && r < 28 && c >= 0 && c < 32) map[r][c] = e;
}

/* a box from (r0, c0) to (r1, c1), its fill inside */
static void box(uint16_t map[28][32], int r0, int c0, int r1, int c1)
{
    int r, c;
    for (c = c0 + 1; c < c1; c++) {
        set(map, r0, c, E(T_EDGE, 1));
        set(map, r1, c, (uint16_t)(E(T_EDGE, 1) | VF));
    }
    for (r = r0 + 1; r < r1; r++) {
        set(map, r, c0, E(T_SIDE, 1));
        set(map, r, c1, (uint16_t)(E(T_SIDE, 1) | HF));
        for (c = c0 + 1; c < c1; c++) set(map, r, c, E(T_FILL, 1));
    }
    set(map, r0, c0, E(T_CORNER, 1));
    set(map, r0, c1, (uint16_t)(E(T_CORNER, 1) | HF));
    set(map, r1, c0, (uint16_t)(E(T_CORNER, 1) | VF));
    set(map, r1, c1, (uint16_t)(E(T_CORNER, 1) | HF | VF));
}

/* a list box's scroll marks in column c: the upper pair from row up, the lower from row down */
static void marks(uint16_t map[28][32], int c, int up, int down)
{
    set(map, up, c, E(T_MARK, 1));
    set(map, up + 1, c, E(T_MARK + 1u, 1));
    set(map, down, c, (uint16_t)(E(T_MARK + 1u, 1) | VF));
    set(map, down + 1, c, (uint16_t)(E(T_MARK, 1) | VF));
}

/* n's digits right-aligned to column c: the bold (rows r, r + 1, top t), the small (row r) */
static int digits(uint16_t map[28][32], long n, int r, int c, unsigned top, unsigned low, int pal)
{
    char s[16];
    int i, len = snprintf(s, sizeof s, "%ld", n < 0 ? -n : n);
    for (i = len - 1; i >= 0; i--, c--) {
        unsigned d = (unsigned)(s[i] - '0');
        set(map, r, c, E(top + d, pal));
        if (low != 0u) set(map, r + 1, c, E(low + d, pal));
    }
    return c + 1;
}

static int bold(uint16_t map[28][32], long n, int r, int c)
{
    return digits(map, n, r, c, T_BIG, T_BIG + 0x10u, 1);
}

static void small(uint16_t map[28][32], long n, int r, int c)
{
    (void)digits(map, n, r, c, T_SMALL, 0u, 1);
}

/* tiles t.. in a row */
static void run(uint16_t map[28][32], int r, int c, unsigned t, int n, int pal)
{
    int i;
    for (i = 0; i < n; i++) set(map, r, c + i, E(t + (unsigned)i, pal));
}

/* the year: its digits to column 27 (rows 1, 2), its era at row 2, columns 29, 30 */
static void year(uint16_t bg1[28][32], int y)
{
    (void)digits(bg1, y, 1, 27, T_YEAR, T_YEAR + 0x10u, 3);
    set(bg1, 2, 29, E(y < 0 ? 0x02Au : 0x03Au, 3));
    set(bg1, 2, 30, E(y < 0 ? 0x02Bu : 0x03Bu, 3));
}

/* the citizen tile of the n-th citizen (0..): happy, content, unhappy (a man at an even place, a woman at an odd
 * one), then the specialists (entertainer, taxman, scientist; from the ninth an entertainer) */
static unsigned citizen(const PsnesReportCity *c, int n)
{
    int content = c->size - c->specialists - c->happy - c->unhappy;
    unsigned sex = (unsigned)(n & 1);
    if (n < c->happy) return sex;
    n -= c->happy;
    if (n < content) return 2u + sex;
    n -= content;
    if (n < c->unhappy) return 4u + sex;
    n -= c->unhappy;
    if (n >= 8) return 6u;
    {
        unsigned t = (c->specialist_types >> (2 * n)) & 3u;
        return 5u + (t != 0u ? t : 1u);
    }
}

unsigned psnes_report_gauge(int i, int happy, int unhappy)
{
    int hp = happy * 104 / 100, up = unhappy * 104 / 100, x = 8 * i, blue, red;
    blue = hp - x;
    red = x + 8 - (104 - up);
    if (blue < 0) blue = 0;
    if (blue > 8) blue = 8;
    if (red < 0) red = 0;
    if (red > 8) red = 8;
    if (blue >= red && blue > 0) return T_GAUGE + (unsigned)blue;
    if (red > 0) return T_RED + (unsigned)red;
    return T_GAUGE;
}

static void status_maps(uint16_t bg1[28][32], const PsnesReportModel *m)
{
    int r, i;
    box(bg1, 4, 1, 25, 30);
    set(bg1, 4, 12, E(T_DIVIDE, 1));
    for (r = 5; r < 25; r++) set(bg1, r, 12, E(T_DIVIDE + 1u, 1));
    set(bg1, 25, 12, (uint16_t)(E(T_DIVIDE, 1) | VF));
    set(bg1, 4, 28, E(T_TAB, 1));
    set(bg1, 4, 29, E(T_TAB + 1u, 1));
    marks(bg1, 1, 5, 23);
    for (i = 0; i < 7 && m->top + i < m->ncities; i++) {
        const PsnesReportCity *c = &m->city[m->top + i];
        r = 5 + 3 * i;
        (void)bold(bg1, c->size, r, 15);
        set(bg1, r + 1, 16, E(T_PERSON, 1));
        (void)bold(bg1, c->food, r, 19);
        set(bg1, r + 1, 20, E(T_WHEAT, 1));
        (void)bold(bg1, c->shields, r, 23);
        set(bg1, r + 1, 24, E(T_SHIELD, 1));
        (void)bold(bg1, c->trade, r, 27);
        set(bg1, r + 1, 28, E(T_TRADE, 1));
    }
}

static void military_maps(uint16_t bg1[28][32], uint16_t bg2[28][32], const PsnesReportModel *m)
{
    int i, r;
    box(bg1, 4, 1, 26, 30);
    marks(bg1, 1, 5, 24);
    if (m->kind == PSNES_REPORT_MILITARY) {
        set(bg1, 5, 14, E(0x079u, 1));  /* A, D, M */
        set(bg1, 5, 15, (uint16_t)(E(0x079u, 1) | HF));
        set(bg1, 5, 17, E(0x07Au, 1));
        set(bg1, 5, 18, E(0x07Bu, 1));
        set(bg1, 5, 20, E(0x07Cu, 1));
        set(bg1, 5, 21, (uint16_t)(E(0x07Cu, 1) | HF));
    }
    for (i = 0; i < 7 && m->top + i < m->nunits; i++) {
        const PsnesReportUnit *u = &m->unit[m->top + i];
        r = 6 + 3 * i;
        if (m->kind == PSNES_REPORT_LOSSES) {   /* the civ's own losses (the port's: the rivals' not shown) */
            (void)bold(bg2, u->lost, r, 21);
            continue;
        }
        (void)bold(bg2, u->attack, r, 15);
        set(bg2, r, 16, E(T_SLASH, 1));
        set(bg2, r + 1, 16, E(T_SLASH + 0x10u, 1));
        (void)bold(bg2, u->defense, r, 18);
        set(bg2, r, 19, E(T_SLASH, 1));
        set(bg2, r + 1, 19, E(T_SLASH + 0x10u, 1));
        (void)bold(bg2, u->moves, r, 21);
        small(bg2, u->active, r, 25);   /* "n Active", "n Product" */
        run(bg2, r, 26, 0x04Au, 4, 1);
        small(bg2, u->production, r + 1, 25);
        run(bg2, r + 1, 26, 0x05Au, 4, 1);
    }
}

static void intel_maps(uint16_t bg1[28][32], uint16_t bg2[28][32], const PsnesReportModel *m)
{
    const PsnesReportCiv *v = m->sel >= 0 && m->sel < m->ncivs ? &m->civs[m->sel] : NULL;
    box(bg1, 4, 13, 26, 30);
    marks(bg1, 13, 5, 24);
    box(bg2, 4, 1, 19, 12);
    if (v == NULL || !v->embassy) return;
    set(bg2, 5, 14, E(0x001u, 1));     /* Leader */
    set(bg2, 5, 17, E(0x004u, 1));
    run(bg2, 6, 14, 0x011u, 5, 1);
    run(bg2, 15, 14, 0x006u, 5, 1);     /* Capital */
    run(bg2, 16, 14, 0x016u, 5, 1);
    set(bg2, 18, 14, E(0x002u, 1));    /* Government */
    set(bg2, 19, 14, E(0x01Fu, 1));
    set(bg2, 19, 15, E(0x003u, 1));
    set(bg2, 19, 16, E(0x005u, 1));
    set(bg2, 19, 17, E(0x00Cu, 1));
    set(bg2, 19, 18, E(0x00Fu, 1));
    set(bg2, 5, 19, E(0x05Fu, 1));     /* their colons */
    set(bg2, 6, 19, E(0x05Fu, 1));
    set(bg2, 15, 19, E(0x05Fu, 1));
    set(bg2, 16, 19, E(0x05Fu, 1));
    set(bg2, 18, 19, E(0x05Fu, 1));
    set(bg2, 19, 19, E(0x05Fu, 1));
    set(bg2, 21, 22, E(T_COLON, 1));   /* Treasury: n coin */
    set(bg2, 22, 22, E(T_COLON, 1));
    (void)bold(bg2, v->treasury, 21, 27);
    set(bg2, 22, 28, E(T_COIN, 1));
    if (m->show_units) {                /* Military: n Units */
        set(bg2, 24, 22, E(T_COLON, 1));
        set(bg2, 25, 22, E(T_COLON, 1));
        (void)bold(bg2, v->units, 24, 25);
        set(bg2, 24, 26, E(0x00Bu, 1));
        set(bg2, 24, 28, E(0x00Du, 1));
        set(bg2, 24, 29, E(0x00Eu, 1));
        run(bg2, 25, 26, 0x01Bu, 4, 1);
    }
}

static void attitude_maps(uint16_t bg1[28][32], const PsnesReportModel *m)
{
    int i, k, total = m->happy + m->content + m->unhappy;
    box(bg1, 4, 1, 7, 30);
    run(bg1, 5, 2, 0x069u, 4, 1);       /* HAPPY, UnHAPPY */
    set(bg1, 5, 11, E(0x06Du, 1));
    run(bg1, 5, 12, 0x069u, 4, 1);
    for (i = 0; i < 13; i++)
        set(bg1, 6, 2 + i, E(psnes_report_gauge(i, total > 0 ? m->happy * 100 / total : 0,
                                                 total > 0 ? m->unhappy * 100 / total : 0), 1));
    (void)bold(bg1, m->population, 5, 28);
    set(bg1, 6, 29, E(T_PERSON, 1));
    box(bg1, 9, 1, 26, 30);
    marks(bg1, 1, 10, 24);
    for (i = 0; i < 4 && m->top + i < m->ncities; i++) {
        const PsnesReportCity *c = &m->city[m->top + i];
        for (k = 0; k < c->size && k < 28; k++) {
            unsigned t = citizen(c, k);
            set(bg1, 12 + 4 * i, 2 + k, E(T_PEOPLE + t, 4));
            set(bg1, 13 + 4 * i, 2 + k, E(T_PEOPLE + 0x10u + t, 4));
        }
    }
}

static void trade_maps(uint16_t bg1[28][32], const PsnesReportModel *m)
{
    int i, r;
    box(bg1, 4, 4, 11, 27);
    for (r = 6; r <= 10; r += 2) set(bg1, r, 16, E(T_COLON2, 1));
    if (m->turns >= 0) (void)bold(bg1, m->turns, 5, 21);
    if (m->income >= 0) {
        (void)bold(bg1, m->income, 7, 21);
        set(bg1, 8, 22, E(T_COIN, 1));
    }
    if (m->costs >= 0) {
        (void)bold(bg1, m->costs, 9, 21);
        set(bg1, 10, 22, E(T_COIN, 1));
    }
    box(bg1, 13, 1, 18, 8);             /* the tabs: Income, Cost (the chosen one in palette 3) */
    run(bg1, 14, 2, 0x0B0u, 6, m->sel == 0 ? 3 : 1);
    run(bg1, 15, 2, 0x0C0u, 6, m->sel == 0 ? 3 : 1);
    run(bg1, 16, 2, 0x0B6u, 6, m->sel == 1 ? 3 : 1);
    run(bg1, 17, 2, 0x0C6u, 6, m->sel == 1 ? 3 : 1);
    box(bg1, 13, 9, 26, 30);
    marks(bg1, 9, 14, 24);
    if (m->sel == 1) {
        for (i = 0; i < 6 && m->top + i < m->nmaint; i++) {
            (void)bold(bg1, m->maint[m->top + i].cost, 14 + 2 * i, 28);
            set(bg1, 15 + 2 * i, 29, E(T_COIN, 1));
        }
        return;
    }
    for (i = 0; i < 3 && m->top + i < m->ncities; i++) {
        const PsnesReportCity *c = &m->city[m->top + i];
        r = 16 + 4 * i;
        if (c->disorder) continue;
        (void)bold(bg1, c->luxury, r, 20);
        set(bg1, r + 1, 21, E(T_LUXURY, 1));
        (void)bold(bg1, c->tax, r, 24);
        set(bg1, r + 1, 25, E(T_COIN, 1));
        (void)bold(bg1, c->science, r, 28);
        set(bg1, r + 1, 29, E(T_BULB, 1));
    }
}

/* the Science page's progress (rows 7..9, the port's: the edition's box has no bar): the bulbs and the cost with
 * the bulb, the gauge in Attitude's blue */
static void science_maps(uint16_t bg1[28][32], const PsnesReportModel *m)
{
    int i, c;
    box(bg1, 4, 2, 10, 29);
    box(bg1, 11, 1, 26, 30);
    marks(bg1, 1, 12, 24);
    if (m->cost <= 0) return;
    c = bold(bg1, m->cost, 7, 27);
    set(bg1, 8, 28, E(T_BULB, 1));
    set(bg1, 7, c - 1, E(T_SLASH, 1));
    set(bg1, 8, c - 1, E(T_SLASH + 0x10u, 1));
    (void)bold(bg1, m->progress < 0 ? 0 : m->progress, 7, c - 2);
    for (i = 0; i < 26; i++) {
        long p = m->progress < 0 ? 0 : m->progress > m->cost ? m->cost : m->progress;
        int blue = (int)(p * 208 / m->cost) - 8 * i;
        set(bg1, 9, 3 + i, E(T_GAUGE + (unsigned)(blue < 0 ? 0 : blue > 8 ? 8 : blue), 1));
    }
}

void psnes_report_maps(uint16_t bg1[28][32], uint16_t bg2[28][32], const PsnesReportModel *m)
{
    memset(bg1, 0, 28u * 32u * sizeof bg1[0][0]);
    memset(bg2, 0, 28u * 32u * sizeof bg2[0][0]);
    if (m == NULL || m->kind == PSNES_REPORT_NONE) return;
    year(bg1, m->year);
    switch (m->kind) {
    case PSNES_REPORT_STATUS: status_maps(bg1, m); break;
    case PSNES_REPORT_MILITARY:
    case PSNES_REPORT_LOSSES: military_maps(bg1, bg2, m); break;
    case PSNES_REPORT_INTELLIGENCE: intel_maps(bg1, bg2, m); break;
    case PSNES_REPORT_ATTITUDE: attitude_maps(bg1, m); break;
    case PSNES_REPORT_TRADE: trade_maps(bg1, m); break;
    case PSNES_REPORT_SCIENCE: science_maps(bg1, m); break;
    default: break;
    }
}

/* ---- the drawing ---------------------------------------------------------------------------------------------- */
/* the page's pixel (x, y): the console shows the BG's rows 1..224 on its lines 1..224 (vertical scroll 0), so the
 * frame's row y is the page's row y + 1 (psnes_city_page.c) */
static void put(uint32_t *px, int x, int y, uint32_t c)
{
    if (x >= 0 && x < W && y >= 1 && y <= H) px[(size_t)(y - 1) * W + (size_t)x] = c;
}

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

static void layer(uint32_t *px, const PsnesReportArt *a, uint16_t map[28][32])
{
    int r, c;
    for (r = 0; r < 28; r++)
        for (c = 0; c < 32; c++) {
            unsigned e = map[r][c], t = e & 0x3FFu;
            if (e != 0u && t < 0x100u)
                tile(px, a->sheet + 32u * t, a->bg[(e >> 10) & 7u], 8 * c, 8 * r, (e & HF) != 0u, (e & VF) != 0u);
        }
}

/* the logo pattern (BG3: 2 bits a pixel in row 0's four colours, colour 0 the backdrop) */
static void logo(uint32_t *px, const PsnesReportArt *a)
{
    int r, c, y, x;
    for (r = 0; r < 28; r++)
        for (c = 0; c < 32; c++) {
            uint32_t at = LOGO_MAP + 2u * (unsigned)(32 * r + c);
            unsigned e = a->rom[at] | a->rom[at + 1u] << 8, t = e & 0x3FFu;
            const uint8_t *d = a->rom + LOGO_TILES + 16u * t;
            if (t == 0u || t > 0x80u) continue;
            for (y = 0; y < 8; y++) {
                int s = (e & VF) ? 7 - y : y;
                for (x = 0; x < 8; x++) {
                    int b = (e & HF) ? x : 7 - x;
                    unsigned v = ((d[2 * s] >> b) & 1u) | ((d[2 * s + 1] >> b) & 1u) << 1;
                    if (v != 0u) put(px, 8 * c + x, 8 * r + y, a->bg[0][v]);
                }
            }
        }
}

/* text in the in-game font (8 x 16 cells) at (x, y), left of x_end; codes: the font's own, else ASCII; ink and
 * shadow of palette pal (1: the boxes', 3: the titles' and the chosen line's) */
static void text(uint32_t *px, const PsnesReportArt *a, const uint8_t *s, size_t n, int codes, int x, int y,
                 int x_end, int pal)
{
    size_t i;
    for (i = 0; i < n && x + 8 <= x_end; i++, x += 8) {
        unsigned code = codes ? s[i] : psnes_font_code(s[i]), r, c;
        for (r = 0; code != 0u && r < 16u; r++)
            for (c = 0; c < 8u; c++) {
                unsigned v = psnes_glyph_px(a->rom, code, c, r);
                if (v != 0u) put(px, x + (int)c, y + (int)r, v == 1u ? a->bg[pal][1] : a->bg[pal][2]);
            }
    }
}

static void say(uint32_t *px, const PsnesReportArt *a, const char *s, int x, int y, int x_end)
{
    text(px, a, (const uint8_t *)s, strlen(s), 0, x, y, x_end, 1);
}

/* the cartridge's name `index` in the table at t (each ended by FFh): its codes into out, its length */
static size_t name(const uint8_t *rom, uint32_t t, int index, uint8_t *out, size_t cap)
{
    size_t n = 0;
    int k = 0;
    while (k < index && n < 4096u) {
        if (rom[t++] == 0xFFu) k++;
        n++;
    }
    for (n = 0; n < cap && rom[t + n] != 0xFFu; n++) out[n] = rom[t + n];
    return n;
}

static void label(uint32_t *px, const PsnesReportArt *a, int index, int x, int y, int x_end)
{
    uint8_t s[32];
    size_t n = name(a->rom, LABELS, index, s, sizeof s);
    text(px, a, s, n, 1, x, y, x_end, 1);
}

static void fill(uint32_t *px, int x, int y, int w, int h, uint32_t c)
{
    int i, j;
    for (j = 0; j < h; j++)
        for (i = 0; i < w; i++) put(px, x + i, y + j, c);
}

/* the chosen line's box (x, y; w x 16): palette 3's fill, its dark top and right (colour 8), its white left and
 * bottom (colour 7), as the dumps' chosen line */
static void chosen(uint32_t *px, const PsnesReportArt *a, int x, int y, int w)
{
    fill(px, x, y, w, 16, a->bg[3][3]);
    fill(px, x + 1, y, w - 1, 1, a->bg[3][8]);
    fill(px, x + w - 1, y + 1, 1, 14, a->bg[3][8]);
    fill(px, x, y + 1, 1, 15, a->bg[3][7]);
    fill(px, x + 1, y + 15, w - 2, 1, a->bg[3][7]);
}

static void unit(uint32_t *px, const PsnesMapArt *ma, int civ, int type, int x, int y)
{
    uint8_t out[PSNES_SQ * PSNES_SQ];
    int r, c;
    memset(out, 0, sizeof out);
    if (ma == NULL || !psnes_map_unit(ma, civ, (unsigned)type, 0u, 0, out)) return;
    for (r = 0; r < PSNES_SQ; r++)
        for (c = 0; c < PSNES_SQ; c++)
            if (out[r * PSNES_SQ + c] != 0u) put(px, x + c, y + r, ma->rgb[out[r * PSNES_SQ + c]]);
}

/* the title (rows 1, 2; the labels without their space get it as the edition shows them) */
static void title(uint32_t *px, const PsnesReportArt *a, int kind)
{
    static const int k_label[8] = {0, L_SCIENCE, L_MILITARY, L_TRADE, L_ATTITUDE, L_STATUS, L_INTEL, L_LOSS};
    static const int k_split[8] = {0, 0, 8, 0, 0, 4, 12, 0};
    static const int k_col[8] = {0, 1, 2, 2, 2, 3, 2, 2};
    uint8_t s[32];
    size_t n = name(a->rom, LABELS, k_label[kind], s, sizeof s), split = (size_t)k_split[kind];
    int x = 8 * k_col[kind];
    if (split == 0u || split > n) split = n;
    text(px, a, s, split, 1, x, 8, W, 3);
    text(px, a, s + split, n - split, 1, x + 8 * (int)split + 8, 8, W, 3);
}

static void status_draw(uint32_t *px, const PsnesReportModel *m, const PsnesReportArt *a)
{
    int i;
    for (i = 0; i < 7 && m->top + i < m->ncities; i++) say(px, a, m->city[m->top + i].name, 16, 40 + 24 * i, 96);
}

static void military_draw(uint32_t *px, const PsnesReportModel *m, const PsnesReportArt *a, const PsnesMapArt *ma)
{
    uint8_t s[24];
    int i;
    for (i = 0; i < 7 && m->top + i < m->nunits; i++) {
        const PsnesReportUnit *u = &m->unit[m->top + i];
        size_t n = name(a->rom, NAME_UNIT, u->type, s, sizeof s);
        int y = 48 + 24 * i;
        unit(px, ma, m->civ, u->type, 16, y);
        text(px, a, s, n, 1, 32, y, 112, 1);
    }
}

static void intel_draw(uint32_t *px, const PsnesReportModel *m, const PsnesReportArt *a)
{
    uint8_t s[32];
    size_t n;
    int i, k, line;
    const PsnesReportCiv *v;
    for (i = 0; i < m->ncivs && i < 7; i++) {
        int y = 40 + 16 * i;
        if (i == m->sel) chosen(px, a, 16, y, 80);
        text(px, a, (const uint8_t *)m->civs[i].adjective, strlen(m->civs[i].adjective), 0, 16, y, 96,
             i == m->sel ? 3 : 1);
    }
    if (m->sel < 0 || m->sel >= m->ncivs) return;
    v = &m->civs[m->sel];
    if (!v->embassy) {
        label(px, a, L_NOEMB, 112, 64, 240);
        return;
    }
    say(px, a, v->leader, 160, 40, 240);
    for (k = line = 0; k < 3; k++) {
        static const int k_trait[3][2] = {{L_AGGRESSIVE, L_FRIENDLY}, {L_EXPANSION, L_PERFECTION},
                                          {L_CIVILIZED, L_MILITARISTIC}};
        if (v->traits[k] != 1 && v->traits[k] != -1) continue;
        label(px, a, k_trait[k][v->traits[k] == 1 ? 0 : 1], 112, 64 + 16 * line++, 240);
    }
    say(px, a, v->capital, 160, 120, 240);
    if (v->government >= 0 && v->government <= 5) {
        n = name(a->rom, NAME_GOV, v->government == 0 ? 5 : v->government - 1, s, sizeof s);
        text(px, a, s, n, 1, 160, 144, 240, 1);
    }
    label(px, a, L_TREASURY, 112, 168, 176);
    if (m->show_units) label(px, a, L_MILITARY_LABEL, 112, 192, 176);
}

static void attitude_draw(uint32_t *px, const PsnesReportModel *m, const PsnesReportArt *a)
{
    int i;
    for (i = 0; i < 4 && m->top + i < m->ncities; i++) say(px, a, m->city[m->top + i].name, 16, 80 + 32 * i, 144);
}

static void trade_draw(uint32_t *px, const PsnesReportModel *m, const PsnesReportArt *a)
{
    uint8_t s[48];
    int i;
    label(px, a, L_DISCOVERY, 40, 40, 128);
    label(px, a, L_INCOME, 40, 56, 128);
    label(px, a, L_COST, 40, 72, 128);
    if (m->turns >= 0) label(px, a, L_TURN, 176, 40, 216);
    if (m->sel == 1) {
        for (i = 0; i < 6 && m->top + i < m->nmaint; i++) {
            const PsnesReportMaint *t = &m->maint[m->top + i];
            char count[8];
            size_t n, k;
            int len = snprintf(count, sizeof count, "%d ", t->count);
            for (k = 0; k < (size_t)len && k < sizeof s; k++) s[k] = (uint8_t)psnes_font_code((unsigned char)count[k]);
            n = k + name(a->rom, NAME_IMP, t->id - 1, s + k, sizeof s - k);
            text(px, a, s, n, 1, 80, 112 + 16 * i, 184, 1);
        }
        return;
    }
    for (i = 0; i < 3 && m->top + i < m->ncities; i++) {
        const PsnesReportCity *c = &m->city[m->top + i];
        say(px, a, c->name, 80, 112 + 32 * i, 208);
        if (c->disorder) label(px, a, L_RIOTING, 120, 128 + 32 * i, 232);
    }
}

static size_t advance(const uint8_t *rom, int id, uint8_t *s, size_t cap)
{
    if (id >= 0 && id < 67) return name(rom, NAME_ADV, id, s, cap);
    if (id >= 67 && id < 73) return name(rom, NAME_FUTURE, id - 67, s, cap);
    return 0u;
}

static void science_draw(uint32_t *px, const PsnesReportModel *m, const PsnesReportArt *a)
{
    uint8_t s[24];
    size_t n;
    int i;
    label(px, a, L_RESEARCHING, 24, 40, 120);
    if (m->target >= 0) {
        n = advance(a->rom, m->target, s, sizeof s);
        text(px, a, s, n, 1, 120, 40, 224, 1);
    }
    for (i = 0; i < 10 && 2 * m->top + i < m->nadv; i++) {
        n = advance(a->rom, m->adv[2 * m->top + i], s, sizeof s);
        text(px, a, s, n, 1, i % 2 ? 136 : 24, 96 + 24 * (i / 2), i % 2 ? 240 : 128, 1);
    }
}

void psnes_report_backdrop(uint32_t *px, const PsnesReportArt *a)
{
    int i;
    for (i = 0; i < W * H; i++) px[i] = a->bg[0][0];
    if (a->ok) logo(px, a);
}

void psnes_report_draw(uint32_t *px, const PsnesReportModel *m, const PsnesReportArt *a, const PsnesMapArt *ma)
{
    uint16_t bg1[28][32], bg2[28][32];
    int i;
    for (i = 0; i < W * H; i++) px[i] = a->bg[0][0];
    if (!a->ok || m == NULL || m->kind == PSNES_REPORT_NONE) return;
    logo(px, a);
    psnes_report_maps(bg1, bg2, m);
    layer(px, a, bg1);
    layer(px, a, bg2);
    title(px, a, m->kind);
    switch (m->kind) {
    case PSNES_REPORT_STATUS: status_draw(px, m, a); break;
    case PSNES_REPORT_MILITARY:
    case PSNES_REPORT_LOSSES: military_draw(px, m, a, ma); break;
    case PSNES_REPORT_INTELLIGENCE: intel_draw(px, m, a); break;
    case PSNES_REPORT_ATTITUDE: attitude_draw(px, m, a); break;
    case PSNES_REPORT_TRADE: trade_draw(px, m, a); break;
    case PSNES_REPORT_SCIENCE: science_draw(px, m, a); break;
    default: break;
    }
}

/* ---- the controls --------------------------------------------------------------------------------------------- */
int psnes_report_hit(const PsnesReportModel *m, int x, int y, int *arg)
{
    /* each list box's scroll marks: their column, the upper pair's row, the lower pair's */
    static const int k_marks[8][3] = {{0, 0, 0}, {1, 12, 24}, {1, 5, 24}, {9, 14, 24}, {1, 10, 24}, {1, 5, 23},
                                      {0, 0, 0}, {1, 5, 24}};
    int c, r;
    *arg = -1;
    if (m == NULL || m->kind <= PSNES_REPORT_NONE || m->kind > PSNES_REPORT_LOSSES || x < 0 || x >= W || y < 0 ||
        y >= H)
        return PSNES_REPORT_HIT_OUT;
    c = x / 8;
    r = (y + 1) / 8;
    if (k_marks[m->kind][0] != 0 && x >= 8 * k_marks[m->kind][0] - 4 && x < 8 * k_marks[m->kind][0] + 12) {
        if (r == k_marks[m->kind][1] || r == k_marks[m->kind][1] + 1) return PSNES_REPORT_HIT_UP;
        if (r == k_marks[m->kind][2] || r == k_marks[m->kind][2] + 1) return PSNES_REPORT_HIT_DOWN;
    }
    if (m->kind == PSNES_REPORT_INTELLIGENCE && c >= 2 && c <= 11 && r >= 5 && r < 5 + 2 * m->ncivs && r < 19) {
        *arg = (r - 5) / 2;
        return PSNES_REPORT_HIT_LINE;
    }
    if (m->kind == PSNES_REPORT_TRADE && c >= 2 && c <= 7 && r >= 14 && r <= 17) {
        *arg = (r - 14) / 2;
        return PSNES_REPORT_HIT_TAB;
    }
    return PSNES_REPORT_HIT_PAGE;
}
