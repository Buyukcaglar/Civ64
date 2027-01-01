/*
 * test_pdos_menu.c - the DOS game's menus in play (present/dos/pdos_menu.c; extension D6fS-b, docs/ext-D6fS-b-record.md)
 * on a synthetic font set, the DOS strings read through E's store at run time (no DOS byte held):
 * - the bar's zones (x / 60 clamped to 0..4, R:1C84:0019..002E; the ADVISORS / WORLD boundary at 184, ruling 3), the
 *   titles' x (8, 64, 128, 192, 240), the boxes' DOS places (R:1C84:00C0..07C5; Options (24, 16)), the DOS menu of a
 *   Windows popup by its first command and the command group of a DOS menu;
 * - the bar drawn at the DOS resolution (pdos_menu_bar_draw: a w x h bar rectangle at 2x, every row in colour 0, the
 *   five MENU_TITLES strings at their x, y 1, from colour 15 with 87h's switch to 7; no title highlighted);
 * - each menu box's rows and their commands (the item map): GAME (Save Game disabled at turn 0, View Replay with the
 *   flag 100h, a blank row without a command), Options (its header, the marks), ADVISORS, WORLD (SpaceShips disabled
 *   without a flag of FE00h), CIVILOPEDIA, ORDERS as R:1C84:01D8 builds it per unit and square (settlers' rows, road
 *   and railroad, irrigation with and without water, "Change to" with the terrain's name through TERRAIN_BY_COLOUR and
 *   TERRAIN_NAMES, mines, pollution, the fortress by Construction, Fortify for a land unit, Pillage, Home City,
 *   Unload, the blank row and Disband; no box without a unit);
 * - the facts from a synthetic core memory (pdos_menu_facts_read): the turn, the spaceship flags, the unit, its type,
 *   the map page's improvements and terrain (the offset wrapping in its segment, 0 off the page), the terrain's
 *   effects, the two advances; no unit for the grayed Orders menu, unit 80h or a free slot; a failed read.
 * Usage: test_pdos_menu <gamedata> <outdir> (<gamedata>\..\dosdata read through E's store)
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../platform/w16/host.h"
#include "../present/dos/pdos_assets.h"
#include "../present/dos/pdos_common.h"
#include "../present/dos/pdos_font.h"
#include "../present/dos/pdos_glyph.h"
#include "../present/dos/pdos_mach.h"
#include "../present/dos/pdos_menu.h"
#include "../present/dos/pdos_registry.h"
#include "../present/dos/pdos_reskin.h"
#include "headless/host_headless.h"
#include "pdos_check.h"

/* one font of the codes 20h..7Eh, fixed width 5 + spacing 1 (6 pixels a character), every glyph but the space a full
 * 5-column block, height 7 + line spacing 2 (FontLineHeight 9) */
#define NGLYPH 95
#define F1_P 14u
#define F1_ROWS 9u
#define FILE_SIZE (F1_P + NGLYPH * F1_ROWS)
static uint8_t g_file[FILE_SIZE];
static PdosFontSet g_set;

static void build_font(void)
{
    uint32_t r;
    uint32_t g;
    memset(g_file, 0, sizeof g_file);
    g_file[0] = 1u;
    g_file[2] = (uint8_t)(F1_P & 0xFFu);
    g_file[3] = (uint8_t)(F1_P >> 8);
    g_file[F1_P - 8u] = 0x20u;
    g_file[F1_P - 7u] = 0x7Eu;
    g_file[F1_P - 6u] = 1u;
    g_file[F1_P - 5u] = 5u;
    g_file[F1_P - 4u] = 7u;
    g_file[F1_P - 3u] = 1u;
    g_file[F1_P - 2u] = 2u;
    for (r = 0u; r < 7u; r++) {
        for (g = 1u; g < NGLYPH; g++) {
            g_file[F1_P + r * NGLYPH + g] = 0xF8u;
        }
    }
}

static uint8_t spx(const PdosSurf *s, int32_t x, int32_t y)
{
    return x >= 0 && y >= 0 && x < s->w && y < s->h ? s->px[y * s->stride + x] : 0xEEu;
}

/* a spec's row text after its leading space (NUL-terminated) */
static const char *row_text(const PdosRSpec *s, int row)
{
    return (const char *)s->line[s->nhdr + row] + 1;
}

/* 1 when the row's text contains the string `str` of `table` (its bytes up to a line feed) */
static int row_has(const PdosRSpec *s, int row, int table, uint32_t str)
{
    uint32_t len = 0u;
    const uint8_t *t = pdos_table_str(table, str, &len);
    char want[96];
    uint32_t i = 0u;
    uint32_t n = 0u;
    if (t == NULL) {
        return 0;
    }
    while (i < len && (t[i] == ' ' || t[i] == 0x0Au)) {
        i++;                                      /* the item's leading space (and a leading line feed) */
    }
    while (i < len && t[i] != 0x0Au && n + 1u < sizeof want) {
        want[n++] = (char)t[i++];
    }
    want[n] = '\0';
    return n > 0u && strstr(row_text(s, row), want) != NULL;
}

static int menu(int m, const PdosMenuFacts *f, PdosRSpec *s)
{
    pdos_r_spec_init(s, 0x7777u, PDOS_RK_DROP, 0, 0);
    return pdos_menu_spec(m, f, s);
}

static int cmds_are(const PdosRSpec *s, const uint16_t *want, int n)
{
    int i;
    if (s->nrows != n) {
        return 0;
    }
    for (i = 0; i < n; i++) {
        if (s->cmd[i] != want[i]) {
            return 0;
        }
    }
    return 1;
}

static void test_places(void)
{
    int16_t x = 0;
    int16_t y = 0;
    CHECK(pdos_menu_zone(0) == PDOS_M_GAME && pdos_menu_zone(59) == PDOS_M_GAME && pdos_menu_zone(60) == PDOS_M_ORDERS &&
              pdos_menu_zone(119) == PDOS_M_ORDERS && pdos_menu_zone(120) == PDOS_M_ADVISORS &&
              pdos_menu_zone(179) == PDOS_M_ADVISORS && pdos_menu_zone(180) == PDOS_M_ADVISORS &&
              pdos_menu_zone(183) == PDOS_M_ADVISORS && pdos_menu_zone(184) == PDOS_M_WORLD &&
              pdos_menu_zone(239) == PDOS_M_WORLD && pdos_menu_zone(240) == PDOS_M_PEDIA &&
              pdos_menu_zone(319) == PDOS_M_PEDIA && pdos_menu_zone(400) == PDOS_M_PEDIA &&
              pdos_menu_zone(-5) == PDOS_M_GAME,
          "the bar's zones: x / 60 clamped to 0..4 (R:1C84:0019..002E), ADVISORS up to 183 and WORLD from 184 (ruling 3)");
    CHECK(pdos_menu_title_x(PDOS_M_GAME) == 8 && pdos_menu_title_x(PDOS_M_ORDERS) == 64 &&
              pdos_menu_title_x(PDOS_M_ADVISORS) == 128 && pdos_menu_title_x(PDOS_M_WORLD) == 192 &&
              pdos_menu_title_x(PDOS_M_PEDIA) == 240 && pdos_menu_title_x(PDOS_M_OPTIONS) == -1 &&
              pdos_menu_title_x(-1) == -1,
          "the titles' x (R:0238:100D..106D)");
    CHECK(pdos_menu_box_xy(PDOS_M_GAME, &x, &y) && x == 16 && y == 8 && pdos_menu_box_xy(PDOS_M_ORDERS, &x, &y) &&
              x == 72 && y == 8 && pdos_menu_box_xy(PDOS_M_ADVISORS, &x, &y) && x == 112 && y == 8 &&
              pdos_menu_box_xy(PDOS_M_WORLD, &x, &y) && x == 144 && y == 8 && pdos_menu_box_xy(PDOS_M_PEDIA, &x, &y) &&
              x == 182 && y == 8 && pdos_menu_box_xy(PDOS_M_OPTIONS, &x, &y) && x == 24 && y == 16 &&
              !pdos_menu_box_xy(PDOS_M_COUNT, &x, &y) && !pdos_menu_box_xy(-1, &x, &y),
          "the boxes' DOS places (R:1C84:00C0..07C5)");
    CHECK(pdos_menu_of(101) == PDOS_M_GAME && pdos_menu_of(102) == PDOS_M_GAME && pdos_menu_of(105) == PDOS_M_OPTIONS &&
              pdos_menu_of(301) == PDOS_M_ORDERS && pdos_menu_of(401) == PDOS_M_ADVISORS &&
              pdos_menu_of(501) == PDOS_M_WORLD && pdos_menu_of(601) == PDOS_M_PEDIA && pdos_menu_of(201) == -1 &&
              pdos_menu_of(701) == -1 && pdos_menu_of(901) == -1 && pdos_menu_of(0) == -1,
          "a popup's DOS menu by its first command (File GAME, its Options popup, Orders, Advisors, World, Civilopedia; "
          "Edit, City, Help none)");
    CHECK(pdos_menu_group(PDOS_M_GAME) == 1 && pdos_menu_group(PDOS_M_OPTIONS) == 1 &&
              pdos_menu_group(PDOS_M_ORDERS) == 3 && pdos_menu_group(PDOS_M_PEDIA) == 6 && pdos_menu_group(9) == 0,
          "the command groups");
}

static void test_bar(void)
{
    PdosSurf s;
    int i;
    int ok = 1;
    memset(&s, 0, sizeof s);
    CHECK(pdos_menu_bar_draw(&s, 640, 19) == 0 && s.w == 320 && s.h == 10,
          "the bar at the DOS resolution: a 640 x 19 rectangle at 2x is 320 x 10");
    for (i = 0; i < PDOS_M_TITLES; i++) {
        int16_t x = pdos_menu_title_x(i);
        uint32_t len = 0u;
        const uint8_t *t = pdos_table_str(PDOS_T_MENU_TITLES, (uint32_t)i, &len);
        int colour_two = t != NULL && len >= 3u && t[1] == 0x87u;
        if (spx(&s, x, 1) != 15u || spx(&s, x + 4, 7) != 15u || spx(&s, x, 0) != 0u || spx(&s, x, 8) != 0u ||
            spx(&s, x - 1, 1) != 0u || (colour_two && spx(&s, x + 6, 1) != 7u)) {
            ok = 0;
        }
    }
    CHECK(ok, "each title's first letter at its x, y 1..7 in colour 15, the rest after 87h in 7; rows 0 and 8 and "
              "left of it colour 0");
    CHECK(spx(&s, 0, 0) == 0u && spx(&s, 319, 9) == 0u && spx(&s, 2, 4) == 0u && spx(&s, 300, 9) == 0u,
          "every row of the rectangle filled with colour 0 (R:0238:0FEA; the Windows bar is 9.5 DOS rows high)");
    CHECK(pdos_menu_bar_draw(&s, 641, 18) == 0 && s.w == 321 && s.h == 9, "an odd width rounds up: 321 x 9");
    CHECK(pdos_menu_bar_draw(&s, 0, 18) == -1, "an empty rectangle: nothing drawn");
    pdos_surf_free(&s);
}

static void test_fixed(void)
{
    static PdosRSpec s;
    static const uint16_t game[10] = {102u, 103u, 104u, PDOS_M_POPUP | 105u, 101u, 113u, PDOS_M_GAP, 114u, 115u,
                                      PDOS_M_GAP};
    static const uint16_t opts[8] = {105u, 106u, 107u, 108u, 109u, 110u, 111u, 112u};
    static const uint16_t adv[6] = {401u, 402u, 403u, 404u, 405u, 406u};
    static const uint16_t world[6] = {501u, 502u, 503u, 504u, 505u, 506u};
    static const uint16_t pedia[6] = {601u, 602u, 603u, 604u, 605u, 606u};
    PdosMenuFacts f;
    memset(&f, 0, sizeof f);
    CHECK(menu(PDOS_M_GAME, &f, &s) == 9 && s.nhdr == 0 && cmds_are(&s, game, 9) && s.disabled == 0u && s.x == 16 &&
              s.y == 8 && s.id == 0x7777u && s.kind == PDOS_RK_DROP && row_text(&s, 6)[0] == '\0',
          "GAME: nine rows (DGROUP:2BD4), the item map 102, 103, 104, the Options popup, 101, 113, the blank row (no "
          "command), 114, 115; at (16, 8); the spec's id and kind kept");
    f.turn0 = 1u;
    f.replay = 1u;
    CHECK(menu(PDOS_M_GAME, &f, &s) == 10 && cmds_are(&s, game, 10) && s.disabled == 1u << 4 &&
              row_has(&s, 9, PDOS_T_MENU_REPLAY, 0u),
          "turn 0: Save Game (row 4) disabled ([B276] = 10h); the flag 100h: View Replay (DGROUP:2C30) as row 9, no "
          "command");
    memset(&f, 0, sizeof f);
    f.options = 0xA5u;
    CHECK(menu(PDOS_M_OPTIONS, &f, &s) == 8 && s.nhdr == 1 && cmds_are(&s, opts, 8) && s.marks == 0xA5u && s.x == 24 &&
              s.y == 16,
          "Options: its header line and eight rows 105..112, the marks by row ([19C0]), at (24, 16)");
    CHECK(menu(PDOS_M_ADVISORS, &f, &s) == 6 && cmds_are(&s, adv, 6) && s.x == 112 &&
              menu(PDOS_M_PEDIA, &f, &s) == 6 && cmds_are(&s, pedia, 6) && s.x == 182,
          "ADVISORS 401..406 at x 112 (DGROUP:2DD6 + 2E32), CIVILOPEDIA 601..606 at x 182");
    CHECK(menu(PDOS_M_WORLD, &f, &s) == 6 && cmds_are(&s, world, 6) && s.disabled == 1u << 5 && s.x == 144,
          "WORLD 501..506 at x 144; no spaceship flag: SpaceShips (row 5) disabled");
    f.spaceships = 1u;
    CHECK(menu(PDOS_M_WORLD, &f, &s) == 6 && s.disabled == 0u, "a flag of FE00h: enabled");
    CHECK(menu(PDOS_M_COUNT, &f, &s) == -1 && menu(-1, &f, &s) == -1, "no such menu: -1");
}

static void test_orders(void)
{
    static PdosRSpec s;
    PdosMenuFacts f;
    uint32_t nlen = 0u;
    const uint8_t *names = pdos_table(PDOS_T_TERRAIN_NAMES, &nlen);
    uint32_t mlen = 0u;
    uint16_t k;
    char name[24];
    size_t i;
    memset(&f, 0, sizeof f);
    f.irr = -1;
    f.mine = -1;
    CHECK(menu(PDOS_M_ORDERS, &f, &s) == 0 && s.nrows == 0, "no unit (-1 or 80h): no ORDERS box (R:1C84:01E0..01F0)");
    f.unit = 1u;
    f.type = 1u;
    f.next = 0xFFu;
    {
        static const uint16_t w[7] = {301u, 307u, 308u, 309u, 310u, PDOS_M_GAP, 318u};
        CHECK(menu(PDOS_M_ORDERS, &f, &s) == 7 && cmds_are(&s, w, 7) && s.x == 72 && s.y == 8 && s.disabled == 0u &&
                  row_has(&s, 0, PDOS_T_MENU_ORDERS, 0u) && row_has(&s, 1, PDOS_T_MENU_ORDERS, 13u) &&
                  row_text(&s, 5)[0] == '\0',
              "a land unit on open land: No Orders, Fortify (f), Wait, Sentry, GoTo, the blank row, Disband Unit (D) at "
              "(72, 8)");
    }
    f.domain = 2u;
    {
        static const uint16_t w[6] = {301u, 308u, 309u, 310u, PDOS_M_GAP, 318u};
        CHECK(menu(PDOS_M_ORDERS, &f, &s) == 6 && cmds_are(&s, w, 6), "a sea unit: no Fortify");
    }
    f.domain = 0u;
    f.impr = 0x09u;                                       /* a city with a road */
    {
        static const uint16_t w[9] = {301u, 307u, 308u, 309u, 310u, 311u, 312u, PDOS_M_GAP, 318u};
        CHECK(menu(PDOS_M_ORDERS, &f, &s) == 9 && cmds_are(&s, w, 9) && row_has(&s, 5, PDOS_T_MENU_ORDERS, 15u) &&
                  row_has(&s, 6, PDOS_T_MENU_ORDERS, 16u),
              "improvements & 1Eh: Pillage (P); a city: Home City (h)");
    }
    f.type = 0x0Eu;
    {
        static const uint16_t w[8] = {301u, 307u, 308u, 309u, 310u, 312u, PDOS_M_GAP, 318u};
        CHECK(menu(PDOS_M_ORDERS, &f, &s) == 8 && cmds_are(&s, w, 8), "type 0Eh: no Pillage");
    }
    f.type = 0x1Au;
    f.impr = 0x08u;
    f.role = 5u;
    f.next = 3u;
    {
        static const uint16_t w[8] = {301u, 307u, 308u, 309u, 310u, 313u, PDOS_M_GAP, 318u};
        CHECK(menu(PDOS_M_ORDERS, &f, &s) == 8 && cmds_are(&s, w, 8) && row_has(&s, 5, PDOS_T_MENU_ORDERS, 17u),
              "type 1Ah: no Pillage; a transport (role 5) with a unit after it: Unload (u)");
    }
    f.next = 0xFFu;
    CHECK(menu(PDOS_M_ORDERS, &f, &s) == 7, "nothing after it: no Unload");
    f.role = 0u;
    f.type = 0x17u;
    f.next = 4u;
    CHECK(menu(PDOS_M_ORDERS, &f, &s) == 9 && s.cmd[6] == 313u, "type 17h with a unit after it: Unload (and Pillage)");
    /* settlers */
    memset(&f, 0, sizeof f);
    f.unit = 1u;
    f.next = 0xFFu;
    f.irr = -2;
    f.mine = -2;
    f.water = 1u;
    {
        static const uint16_t w[11] = {301u, 302u, 303u, 304u, 305u, 307u, 308u, 309u, 310u, PDOS_M_GAP, 318u};
        CHECK(menu(PDOS_M_ORDERS, &f, &s) == 11 && cmds_are(&s, w, 11) && s.disabled == 1u << 5 &&
                  row_has(&s, 1, PDOS_T_MENU_ORDERS, 2u) && row_has(&s, 2, PDOS_T_MENU_ORDERS, 3u) &&
                  row_has(&s, 3, PDOS_T_MENU_ORDERS, 5u) && row_has(&s, 4, PDOS_T_MENU_ORDERS, 8u) &&
                  row_has(&s, 5, PDOS_T_MENU_ORDERS, 12u),
              "settlers on open land with water: Found New City (b), Build Road (r), Build Irrigation (i), Build Mines "
              "(m), Build Fortress (f) disabled without Construction, Wait, Sentry, GoTo, the blank row, Disband");
    }
    f.water = 0u;
    f.fortress = 1u;
    CHECK(menu(PDOS_M_ORDERS, &f, &s) == 11 && s.disabled == 1u << 3,
          "no water: Build Irrigation disabled (R:1C84:030F..0323); Construction: the fortress enabled");
    f.impr = 0x01u | 0x08u | 0x40u;                       /* a city with a road and pollution, no railroad known */
    {
        static const uint16_t w[13] = {301u, 302u, 304u, 305u, 306u, 307u, 308u, 309u, 310u, 311u, 312u, PDOS_M_GAP,
                                       318u};
        CHECK(menu(PDOS_M_ORDERS, &f, &s) == 13 && cmds_are(&s, w, 13) && s.disabled == 1u << 2 &&
                  row_has(&s, 1, PDOS_T_MENU_ORDERS, 1u) && row_has(&s, 4, PDOS_T_MENU_ORDERS, 11u),
              "a city: Add to City; a road without Railroad: no road row; no water: Build Irrigation disabled; "
              "pollution: Clean up Pollution (p); Pillage and Home City; the blank row and Disband");
    }
    f.rail = 1u;
    CHECK(menu(PDOS_M_ORDERS, &f, &s) == 14 && s.cmd[2] == 303u && row_has(&s, 2, PDOS_T_MENU_ORDERS, 4u),
          "Railroad known: Build RailRoad (r)");
    f.impr = 0x18u | 0x02u | 0x04u;                       /* railroad, irrigation and a mine already */
    {
        static const uint16_t w[10] = {301u, 302u, 307u, 308u, 309u, 310u, 311u, PDOS_M_GAP, 318u, 0u};
        CHECK(menu(PDOS_M_ORDERS, &f, &s) == 9 && cmds_are(&s, w, 9), "irrigated, mined, a railroad: none of them");
    }
    f.impr = 0u;
    f.irr = -1;
    f.mine = -1;
    CHECK(menu(PDOS_M_ORDERS, &f, &s) == 9 && s.cmd[3] == 307u, "effects -1: no irrigation or mine rows");
    if (names != NULL && pdos_table(PDOS_T_TERRAIN_BY_COLOUR, &mlen) != NULL && mlen >= 32u) {
        f.irr = 2;
        f.mine = 0;
        k = pdos_table_u16(PDOS_T_TERRAIN_BY_COLOUR, 2u);
        for (i = 0u; i + 1u < sizeof name && (uint32_t)k * 19u + i < nlen && names[k * 19u + i] != 0u; i++) {
            name[i] = (char)names[k * 19u + i];
        }
        name[i] = '\0';
        CHECK(menu(PDOS_M_ORDERS, &f, &s) == 11 && s.cmd[3] == 304u && s.cmd[4] == 305u && i > 0u &&
                  strstr(row_text(&s, 3), name) != NULL && row_has(&s, 3, PDOS_T_MENU_ORDERS, 6u) &&
                  row_has(&s, 4, PDOS_T_MENU_ORDERS, 9u),
              "effects 2 and 0: \"Change to\" and the terrain's name (TERRAIN_NAMES[TERRAIN_BY_COLOUR[2]]: %s) on the "
              "irrigation (i) and mine (m) rows",
              name);
    } else {
        CHECK(0, "the terrain tables in the store");
    }
}

/* a synthetic core memory: a few words and bytes by address */
#define MEM_N 64
static struct {
    uint32_t a;
    uint8_t v;
} g_mem[MEM_N * 8];
static int g_nmem;
static uint32_t g_fail_at;

static void put8(uint32_t a, uint8_t v)
{
    int i;
    for (i = 0; i < g_nmem; i++) {
        if (g_mem[i].a == a) {
            g_mem[i].v = v;
            return;
        }
    }
    if (g_nmem < (int)(sizeof g_mem / sizeof g_mem[0])) {
        g_mem[g_nmem].a = a;
        g_mem[g_nmem].v = v;
        g_nmem++;
    }
}

static void put16(uint32_t a, uint16_t v)
{
    put8(a, (uint8_t)(v & 0xFFu));
    put8(a + 1u, (uint8_t)(v >> 8));
}

static uint32_t fake_read(uint32_t vptr, void *dst, uint32_t n)
{
    uint8_t *d = (uint8_t *)dst;
    uint32_t i;
    for (i = 0u; i < n; i++) {
        int j;
        if (g_fail_at != 0u && vptr + i == g_fail_at) {
            return i;
        }
        d[i] = 0u;
        for (j = 0; j < g_nmem; j++) {
            if (g_mem[j].a == vptr + i) {
                d[i] = g_mem[j].v;
            }
        }
    }
    return n;
}

#define T_UNITS 0x142062FCu
#define T_TYPES 0x14201A38u
#define T_SCREEN 0x13000010u               /* the map page's far pointer (offset 10h) */

static uint32_t page(int x, int y)
{
    return 0x13000000u | ((0x10u + (uint32_t)y * 320u + (uint32_t)x) & 0xFFFFu);
}

static void test_facts(void)
{
    PdosMenuFacts f;
    uint32_t u = T_UNITS + 0x600u * 2u + 12u * 5u;          /* civ 2, unit 5 */
    g_nmem = 0;
    g_fail_at = 0u;
    put16(0x12D842FEu, 0u);                               /* g_gameTurn */
    put16(0x12D000B6u, 0x0300u);                          /* g_spaceshipFlags */
    put16(0x14202E9Au, 0u);                               /* g_ordersMenuGrayed */
    put8(u + 1u, 10u);                                    /* x */
    put8(u + 2u, 20u);                                    /* y */
    put8(u + 3u, 0u);                                     /* settlers */
    put8(u + 10u, 0xFFu);                                 /* next */
    put16(T_TYPES + 2u, 0u);                              /* domain */
    put16(T_TYPES + 0x12u, 0u);                           /* role */
    put16(0x1420B394u, (uint16_t)(T_SCREEN & 0xFFFFu));
    put16(0x1420B396u, (uint16_t)(T_SCREEN >> 16));
    put8(page(10, 20), 3u);                               /* the terrain colour */
    put8(page(10, 120), 0x0Au);                           /* irrigation, road */
    put8(page(10, 170), 0x04u);                           /* (high nibble) pollution */
    put16(0x12D80000u + 2u * 3u, 5u);                     /* colour 3 -> terrain 5 */
    put16(0x12B80000u + 0x0Cu * 5u, 0xFFFEu);             /* irrigation -2 */
    put16(0x12B80000u + 0x0Cu * 5u + 4u, 7u);             /* mining 7 */
    put16(0x12D83F0Eu + 10u * 2u + 2u * 3u, 0x0002u);     /* civ 2: advance 31h */
    put16(0x12D83F0Eu + 10u * 2u + 2u * 2u, 0x0000u);
    CHECK(pdos_menu_facts_read(&f, fake_read, 2, 5) == 1 && f.turn0 == 1u && f.replay == 1u && f.spaceships == 1u &&
              f.unit == 1u && f.type == 0u && f.next == 0xFFu && f.domain == 0u && f.role == 0u && f.impr == 0x4Au &&
              f.irr == -2 && f.mine == 7 && f.rail == 1u && f.fortress == 0u && f.water == 0u && f.options == 0u,
          "the facts: turn 0, flags 300h, settlers at (10, 20), improvements 0Ah + (4 << 4), terrain 5's effects -2 "
          "and 7, Railroad known and Construction not (water and the marks the caller's)");
    put16(0x12D83F0Eu + 10u * 2u + 2u * 2u, 0x2000u);
    put16(0x12D842FEu, 7u);
    put16(0x12D000B6u, 0x0100u);
    CHECK(pdos_menu_facts_read(&f, fake_read, 2, 5) == 1 && f.fortress == 1u && f.turn0 == 0u && f.replay == 1u &&
              f.spaceships == 0u,
          "Construction (bit 13 of word 2); turn 7; only the replay flag");
    put16(0x14202E9Au, 1u);
    CHECK(pdos_menu_facts_read(&f, fake_read, 2, 5) == 1 && f.unit == 0u && f.irr == -1 && f.mine == -1,
          "the core's Orders menu grayed: no unit");
    put16(0x14202E9Au, 0u);
    CHECK(pdos_menu_facts_read(&f, fake_read, 2, 0x80) == 1 && f.unit == 0u && f.replay == 1u &&
              pdos_menu_facts_read(&f, fake_read, -1, -1) == 1 && f.unit == 0u &&
              pdos_menu_facts_read(&f, fake_read, 8, 5) == 1 && f.unit == 0u,
          "unit 80h, no unit or no civilization: no unit, the turn and flags read");
    put8(u + 3u, 0xFFu);
    CHECK(pdos_menu_facts_read(&f, fake_read, 2, 5) == 1 && f.unit == 0u, "a free slot (type FFh): no unit");
    put8(u + 3u, 0u);
    put8(u + 1u, 79u);
    put8(u + 2u, 49u);
    put16(0x1420B394u, 0xFF00u);                          /* the offset wraps within the segment */
    put8(0x13000000u | ((0xFF00u + 49u * 320u + 79u) & 0xFFFFu), 3u);
    put8(0x13000000u | ((0xFF00u + 149u * 320u + 79u) & 0xFFFFu), 0x08u);
    put8(0x13000000u | ((0xFF00u + 199u * 320u + 79u) & 0xFFFFu), 0x01u);
    CHECK(pdos_menu_facts_read(&f, fake_read, 2, 5) == 1 && f.unit == 1u && f.impr == 0x18u && f.irr == -2,
          "a page offset past FFFFh wraps within its segment (11E8:0DF3)");
    put8(u + 2u, 60u);                                    /* y + 150 off the page: 0 (GetScreenBufferPixel) */
    put8(0x13000000u | ((0xFF00u + 160u * 320u + 79u) & 0xFFFFu), 0x02u);
    put8(0x13000000u | ((0xFF00u + 60u * 320u + 79u) & 0xFFFFu), 3u);
    CHECK(pdos_menu_facts_read(&f, fake_read, 2, 5) == 1 && f.impr == 0x02u, "a row below 200: pixel 0");
    g_fail_at = u + 3u;
    CHECK(pdos_menu_facts_read(&f, fake_read, 2, 5) == 0 && f.unit == 0u, "a failed read: 0, no unit");
    g_fail_at = 0x12D842FEu;
    CHECK(pdos_menu_facts_read(&f, fake_read, 2, 5) == 0 && pdos_menu_facts_read(&f, NULL, 2, 5) == 0,
          "the turn unread, or no reader: 0");
    g_fail_at = 0u;
}

int main(int argc, char **argv)
{
    long live0;
    char dos[1100];
    char full[1100];
    if (argc < 3) {
        printf("usage: test_pdos_menu <gamedata> <outdir>\n");
        return 2;
    }
    snprintf(dos, sizeof dos, "%s\\..\\dosdata", argv[1]);
    if (_fullpath(full, dos, sizeof full) != NULL) {
        snprintf(dos, sizeof dos, "%s", full);
    }
    if (hh_set_dos_source(dos) != 0 || pdos_assets_open() != PDOS_OK) {
        CHECK(0, "the DOS copy %s does not open: %s", dos, pdos_assets_message());
        return pdos_check_finish("test_pdos_menu");
    }
    build_font();
    CHECK(pdos_font_parse(g_file, sizeof g_file, &g_set) == PDOS_D_OK && g_set.count == 1, "the synthetic font");
    pdos_glyph_fonts(&g_set);
    live0 = hh_live_allocs;
    test_places();
    test_bar();
    test_fixed();
    test_orders();
    test_facts();
    pdos_glyph_fonts(NULL);
    CHECK(hh_live_allocs == live0, "host allocations at the end: %ld", hh_live_allocs - live0);
    pdos_assets_close();
    (void)hh_set_dos_source(NULL);
    return pdos_check_finish("test_pdos_menu");
}
