/*
 * test_pdos_rdlg.c - the class R dialogs of extension D7f (present/dos/pdos_rdlg.c, the help line of pdos_ui.c;
 * docs/verify/BRIEF-d7.md D7f; DOS-PROFILE.md rows 12, 15, 17, 18, 87; SCENES-PLAY 7.12, 7.19, SCENES 10.4):
 *   - the production menu R:0ADE:0421: its paging rule (1 + entries above 30, the human player's city without the
 *     status bit 10h), its font (font 2 above 20 or paged) and its rows (all, page 1 the units and "more...", page 2
 *     the others and "more...");
 *   - Find City's window (the rows that fit, following the bar);
 *   - the list box pick (PDOS_A_LBPICK): a click on a shown item, Home, End, Page Down and Page Up from the live
 *     state, a click that takes the focus first, the predicted selection and first item;
 *   - the text entry O23:0000: the field's cells, caret and capacity (D5d's model), the box, prompt and field drawn
 *     at DOS's places, the cursor cell's x and width (O23:073B..0756);
 *   - the unit stack popup R:0866:1F69: its top 96 - 8 n, the row under a point (R:0866:21C6..21FC: x in 101..219,
 *     (y - top - 5) / 16 truncated toward zero), the box, each unit at (106, y0) through the hook, the name in colour
 *     15 and the home city in colour 14;
 *   - the buy question's text (the core's form: name, cost, treasury, items or the civil disorder line);
 *   - the menu box's help line (R:1D05:05BA..05C1, 075B..0796): the box two pixels taller, the line in colour 10 in
 *     font 2 at (right - 74, bottom - 4), the port's font restored;
 *   - extension D7g2, the notes O4:02D3 and O4:03AA (rows 13, 117, 118): the form of ShowTextNoteDialog's caller (the
 *     instant advice, the error note; never ShowHelpNote's, and none while a Customize view runs, so D5e's help screen
 *     and a note never claim PDOS_AS_HELP together), the colours, the height 6 n + 10, R:1F4D:0088's line count, the
 *     box (56, 16, 208, 6 n + 10) with its inclusive outline, the title centred at (160, 19) in colour 0 and the text
 *     from (64, 25) in colour 15 in font 2, the port's font restored.
 * The fonts come from the DOS copy's store at run time (as test_pdos_seq); every vector and text is hand-written and
 * no DOS byte is held.  The observer side (the dialogs' events, the core's state) is exercised by ext_adapt.py's
 * d7f pairs.
 * Usage: test_pdos_rdlg <gamedata> <outdir>
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../platform/w16/host.h"
#include "../present/dos/pdos_adapt.h"
#include "../present/dos/pdos_assets.h"
#include "../present/dos/pdos_common.h"
#include "../present/dos/pdos_draw.h"
#include "../present/dos/pdos_glyph.h"
#include "../present/dos/pdos_mach.h"
#include "../present/dos/pdos_rdlg.h"
#include "../present/dos/pdos_registry.h"
#include "../present/dos/pdos_reskin.h"
#include "../present/dos/pdos_scn_custom.h"
#include "../present/dos/pdos_compose.h"          /* OPT-GFX-PC98-06: PDOS_N_W */
#include "../present/dos/pdos_shapes98.h"         /* PDOS_P98_MAP_DAC */
#include "../present/dos/pdos_ui.h"
#include "headless/host_headless.h"
#include "pdos_check.h"

static uint8_t px_at(const PdosMach *m, int x, int y)
{
    return m->page[0].px[y * PDOS_SCR_W + x];
}

/* pixels of colour c in [l, r) x [t, b) of page 0 */
static int count_c(const PdosMach *m, int l, int t, int r, int b, uint8_t c)
{
    int n = 0;
    int x;
    int y;
    for (y = t; y < b; y++) {
        for (x = l; x < r; x++) {
            if (x >= 0 && y >= 0 && x < PDOS_SCR_W && y < PDOS_SCR_H) {
                n += px_at(m, x, y) == c;
            }
        }
    }
    return n;
}

/* ---- the production menu ------------------------------------------------------------------------------------------ */
static void test_prod(void)
{
    int16_t it[40];
    int n;
    int i;
    int ok = 1;
    CHECK(pdos_rd_prod_pages(29, 0) == 0 && pdos_rd_prod_pages(30, 0) == 1 && pdos_rd_prod_pages(30, 1) == 0 &&
              pdos_rd_prod_pages(0, 0) == 0,
          "paging: 1 + entries above 30 (R:0ADE:08F4), not with status bit 10h or another player's city");
    CHECK(pdos_rd_prod_font(19, 0) == 1 && pdos_rd_prod_font(20, 0) == 2 && pdos_rd_prod_font(3, 1) == 2 &&
              pdos_rd_prod_font(0, 0) == 1,
          "the font: 2 when 1 + entries is above 20 or the menu is paged, else 1 (R:0ADE:1438..1449)");
    n = pdos_rd_prod_rows(10, 4, 0, it, 40);
    for (i = 0; i < n; i++) {
        ok &= it[i] == i;
    }
    CHECK(n == 10 && ok, "unpaged: every core item, in the core's order (%d rows)", n);
    n = pdos_rd_prod_rows(40, 12, 1, it, 40);
    ok = 1;
    for (i = 0; i < 12; i++) {
        ok &= it[i] == i;
    }
    CHECK(n == 13 && ok && it[12] == PDOS_RL_MORE, "page 1: the 12 units, then \"more...\" (R:0ADE:0901..0924)");
    n = pdos_rd_prod_rows(40, 12, 2, it, 40);
    CHECK(n == 29 && it[0] == 12 && it[27] == 39 && it[28] == PDOS_RL_MORE,
          "page 2: the improvements and wonders after the units, then \"more...\" (R:0ADE:0949)");
    n = pdos_rd_prod_rows(40, 12, 2, it, 10);
    CHECK(n == 10 && it[8] == 20 && it[9] == PDOS_RL_MORE, "a page cut at max keeps its \"more...\" row last");
    CHECK(pdos_rd_prod_rows(40, 12, 0, it, 5) == 5 && pdos_rd_prod_rows(0, 0, 0, it, 40) == 0 &&
              pdos_rd_prod_rows(3, 9, 1, it, 40) == 4 && it[3] == PDOS_RL_MORE &&
              pdos_rd_prod_rows(5, 0, 0, NULL, 40) == 0,
          "cut at max; none for no item; nunits clamped to n; no array: none");
}

/* ---- Find City's window ------------------------------------------------------------------------------------------- */
static void test_window(void)
{
    CHECK(pdos_rd_window(50, 10, 0, 5) == 0 && pdos_rd_window(50, 10, 0, 12) == 3 &&
              pdos_rd_window(50, 10, 5, 2) == 2 && pdos_rd_window(50, 10, 40, 49) == 40 &&
              pdos_rd_window(50, 10, 45, 49) == 40 && pdos_rd_window(5, 10, 0, 4) == 0 &&
              pdos_rd_window(50, 0, 0, 7) == 7 && pdos_rd_window(50, 10, 3, 8) == 3,
          "the window follows the bar: kept while the bar is in view, else the bar at its first or last row, "
          "clamped to n - rows");
}

/* ---- the list box pick ------------------------------------------------------------------------------------------ */
static int is_key(const PdosRdStep *s, uint16_t vk, uint16_t scan)
{
    return s->click == 0u && s->vk == vk && s->scan == scan;
}

static int is_click(const PdosRdStep *s, int x, int y)
{
    return s->click == 1u && s->x == x && s->y == y;
}

static void test_pick(void)
{
    PdosRdLb lb;
    PdosRdStep st[PDOS_RD_STEPS];
    int16_t sel = -9;
    int16_t top = -9;
    int n;
    memset(&lb, 0, sizeof lb);
    lb.n = 50;
    lb.sel = 3;
    lb.top = 0;
    lb.rows = 10;
    lb.item_h = 16;
    lb.l = 100;
    lb.t = 200;
    lb.r = 300;
    lb.b = 360;
    lb.focus = 1u;
    n = pdos_rd_lb_pick(&lb, 3, st, 32, &sel, &top);
    CHECK(n == 0 && sel == 3 && top == 0, "item k already selected: no step");
    n = pdos_rd_lb_pick(&lb, 5, st, 32, &sel, &top);
    CHECK(n == 1 && is_click(&st[0], 200, 200 + 5 * 16 + 8) && sel == 5 && top == 0,
          "a shown item: a click at the middle of its row (its move, press and release: 3 events)");
    n = pdos_rd_lb_pick(&lb, 30, st, 32, &sel, &top);
    CHECK(n == 3 && is_key(&st[0], 0x22u, 0x151u) && is_key(&st[1], 0x22u, 0x151u) && is_key(&st[2], 0x22u, 0x151u) &&
              sel == 30 && top == 21,
          "farther down: Page Down (the selection + rows - 1, scrolled into view) three times, 3 -> 12 -> 21 -> 30: "
          "the keys select k, no click (%d)", n);
    n = pdos_rd_lb_pick(&lb, 31, st, 32, &sel, &top);
    CHECK(n == 5 && is_key(&st[3], 0x22u, 0x151u) && is_click(&st[4], 200, 200 + 1 * 16 + 8) && sel == 31 && top == 30,
          "one further: a fourth Page Down (30 -> 39, the first item 30) passes it, then a click on its shown row (%d)",
          n);
    n = pdos_rd_lb_pick(&lb, 31, st, 10, &sel, &top);
    CHECK(n == 4 && is_key(&st[3], 0x22u, 0x151u) && sel == 39 && top == 30,
          "its events at most room (10: four keys, 8; the click's 3 do not fit): the steps that fit, the prediction "
          "after them (%d)", n);
    n = pdos_rd_lb_pick(&lb, 45, st, 32, &sel, &top);
    CHECK(n == 2 && is_key(&st[0], 0x23u, 0x14Fu) && is_click(&st[1], 200, 200 + 5 * 16 + 8) && sel == 45 && top == 40,
          "in the last page: End, then the click");
    lb.sel = 25;
    lb.top = 20;
    n = pdos_rd_lb_pick(&lb, 2, st, 32, &sel, &top);
    CHECK(n == 2 && is_key(&st[0], 0x24u, 0x147u) && is_click(&st[1], 200, 200 + 2 * 16 + 8) && sel == 2 && top == 0,
          "in the first page: Home, then the click");
    lb.sel = 30;
    lb.top = 25;
    n = pdos_rd_lb_pick(&lb, 15, st, 32, &sel, &top);
    CHECK(n == 3 && is_key(&st[0], 0x21u, 0x149u) && is_key(&st[1], 0x21u, 0x149u) &&
              is_click(&st[2], 200, 200 + 3 * 16 + 8) && sel == 15 && top == 12,
          "farther up: Page Up twice (30 -> 21 -> 12, the first item following), then the click (%d)", n);
    lb.sel = 3;
    lb.top = 0;
    lb.focus = 0u;
    n = pdos_rd_lb_pick(&lb, 30, st, 32, &sel, &top);
    CHECK(n == 5 && is_click(&st[0], 200, 200 + 9 * 16 + 8) && is_key(&st[1], 0x22u, 0x151u) &&
              is_click(&st[4], 200, 200 + 3 * 16 + 8) && sel == 30 && top == 27,
          "without the focus: a click on the shown row nearest k first (it takes the focus), then the keys (%d)", n);
    lb.focus = 1u;
    CHECK(pdos_rd_lb_pick(&lb, 5, st, 2, &sel, &top) == -1 && pdos_rd_lb_pick(&lb, 50, st, 32, &sel, &top) == -1 &&
              pdos_rd_lb_pick(&lb, -1, st, 32, &sel, &top) == -1 && pdos_rd_lb_pick(NULL, 1, st, 32, &sel, &top) == -1,
          "refused: no room, k out of range, no list");
}

/* extension D7h: the Civilopedia's multicolumn list box (LBS_MULTICOLUMN, user_listbox.c: columns of colw, a column of
 * `rows` items, Page Down and Up by rows * the shown columns, the top a whole column) */
static void test_pick_mc(void)
{
    PdosRdLb lb;
    PdosRdStep st[PDOS_RD_STEPS];
    int16_t sel = -9;
    int16_t top = -9;
    int n;
    memset(&lb, 0, sizeof lb);
    lb.n = 200;
    lb.sel = 0;
    lb.top = 0;
    lb.rows = 26;
    lb.item_h = 16;
    lb.colw = 159;
    lb.l = 0;
    lb.t = 0;
    lb.r = 477;
    lb.b = 416;
    lb.focus = 1u;
    n = pdos_rd_lb_pick(&lb, 30, st, 32, &sel, &top);
    CHECK(n == 1 && is_click(&st[0], 159 + 79, 4 * 16 + 8) && sel == 30 && top == 0,
          "multicolumn: a shown item (column 1, row 4): a click at the middle of its cell (%d)", n);
    n = pdos_rd_lb_pick(&lb, 100, st, 32, &sel, &top);
    CHECK(n == 2 && is_key(&st[0], 0x22u, 0x151u) && is_click(&st[1], 2 * 159 + 79, 22 * 16 + 8) && sel == 100 &&
              top == 26,
          "farther: Page Down (0 -> 78, three columns of 26; its column made the last shown, top 26), then the click "
          "in the third shown column (%d)", n);
    n = pdos_rd_lb_pick(&lb, 190, st, 32, &sel, &top);
    CHECK(n == 2 && is_key(&st[0], 0x23u, 0x14Fu) && is_click(&st[1], 2 * 159 + 79, 8 * 16 + 8) && sel == 190 &&
              top == 130,
          "in the last columns: End (199, top 130: eight columns, the last three shown), then the click (%d)", n);
    lb.sel = 150;
    lb.top = 110;
    n = pdos_rd_lb_pick(&lb, 5, st, 32, &sel, &top);
    CHECK(n == 2 && is_key(&st[0], 0x24u, 0x147u) && is_click(&st[1], 79, 5 * 16 + 8) && sel == 5 && top == 0,
          "in the first columns (top 110 taken as the whole column 104): Home, then the click (%d)", n);
    lb.sel = 0;
    lb.top = 0;
    lb.focus = 0u;
    n = pdos_rd_lb_pick(&lb, 100, st, 32, &sel, &top);
    CHECK(n == 3 && is_click(&st[0], 2 * 159 + 79, 25 * 16 + 8) && is_key(&st[1], 0x22u, 0x151u) &&
              is_click(&st[2], 79, 22 * 16 + 8) && sel == 100 && top == 78,
          "without the focus: a click on the last shown item (77) first, then Page Down (77 -> 155, top 78) and the "
          "click (%d)", n);
    lb.focus = 1u;
    lb.sel = 100;
    n = pdos_rd_lb_pick(&lb, 100, st, 32, &sel, &top);
    CHECK(n == 0 && sel == 100, "item k already selected: no step");
    CHECK(pdos_rd_lb_pick(&lb, 30, st, 2, &sel, &top) == -1, "refused: no room");
}

/* ---- the text entry ------------------------------------------------------------------------------------------- */
static void test_field(void)
{
    PdosRdField f;
    char t[32];
    memset(&f, 0, sizeof f);
    pdos_rd_field_layout(&f, "Rome", 4, 12);
    CHECK(f.cells == 4 && f.caret == 4 && f.n == PDOS_RL_FIELD_MAX && f.first == 0 && f.cell[0] == 'R' &&
              f.cell[3] == 'e',
          "a short name: its cells, the caret after it, the DOS max 12 (O23:006D)");
    pdos_rd_field_layout(&f, "Rome", 1, 12);
    CHECK(f.caret == 1 && f.first == 0, "the caret's cell is the EDIT's moving end");
    pdos_rd_field_layout(&f, "Ab", 2, 5);
    CHECK(f.n == 5, "the EDIT's limit below 12 is the field's capacity");
    memset(t, 'a', 20);
    t[20] = '\0';
    memset(&f, 0, sizeof f);
    pdos_rd_field_layout(&f, t, 20, 0);
    CHECK(f.cells == 20 && f.n == PDOS_RL_FIELD_ROOM && f.first == 3,
          "a longer text: the field grows to the room (18 cells), the caret's cell in view (first %d)", (int)f.first);
    pdos_rd_field_layout(&f, t, 0, 0);
    CHECK(f.first == 0 && f.caret == 0, "the caret back at the start: the field scrolls back");
}

static void test_entry_draw(PdosMach *m)
{
    static const uint8_t prompt[] = "City";
    PdosRdField f;
    PdosPort *p = &m->port[0];
    int16_t cx = -1;
    int16_t cw = -1;
    int16_t wa;
    int16_t wb;
    pdos_mach_reset(m);
    p = &m->port[0];
    p->font = PDOS_RL_ENTRY_FONT;
    memset(&f, 0, sizeof f);
    pdos_rd_field_layout(&f, "Ab", 2, 12);
    pdos_rd_entry_draw(p, &f, prompt, &cx, &cw);
    wa = pdos_char_width(1, 'A');
    wb = pdos_char_width(1, 'b');
    CHECK(px_at(m, 80, 80) == 11u && px_at(m, 240, 112) == 11u && px_at(m, 81, 81) == 15u && px_at(m, 239, 81) == 15u,
          "the box: (80, 80, 160, 32) in colour 15 with its outline 11 (O23:0010..0043)");
    CHECK(px_at(m, 88, 95) == 0u && px_at(m, 88 + 8 * 12 + 8, 95 + 13) == 0u,
          "the field's outline (88, 95, 8 max + 8, 13) in colour 0 (O23:0442..0462)");
    CHECK(count_c(m, 88, 82, 160, 90, 0u) > 0, "the prompt at (88, 82) in colour 0 (O23:0046..0055)");
    CHECK(wa > 0 && wb > 0 && cx == 90 + wa + wb && cw == pdos_char_width(1, ' '),
          "the cursor's cell: after 'A' and 'b' from x 90, its width the blank's (O23:073B..0756): x %d w %d", (int)cx,
          (int)cw);
    CHECK(count_c(m, 90, 98, 90 + wa, 106, 0u) > 0, "the field's characters in colour 0 at (90, 98)");
}

/* ---- the unit stack popup ------------------------------------------------------------------------------------------ */
static int g_hn;
static int g_hcall[4][4];

static void hook(PdosPort *p, int civ, int unit, int16_t x, int16_t y)
{
    (void)p;
    if (g_hn < 4) {
        g_hcall[g_hn][0] = civ;
        g_hcall[g_hn][1] = unit;
        g_hcall[g_hn][2] = x;
        g_hcall[g_hn][3] = y;
    }
    g_hn++;
}

static void test_stack(PdosMach *m)
{
    PdosRdUnit u[2];
    PdosPort *p;
    CHECK(pdos_rd_stack_top(1) == 88 && pdos_rd_stack_top(3) == 72 && pdos_rd_stack_top(12) == 0,
          "the box's top: 96 - 8 n (R:0866:1FD3..1FDF)");
    CHECK(pdos_rd_stack_row(3, 150, 72 + 5 + 16 + 3) == 1 && pdos_rd_stack_row(3, 101, 77) == 0 &&
              pdos_rd_stack_row(3, 219, 77) == 0 && pdos_rd_stack_row(3, 100, 77) == -1 &&
              pdos_rd_stack_row(3, 220, 77) == -1,
          "the row under the point: x in 101..219 (R:0866:21C6..21D6)");
    CHECK(pdos_rd_stack_row(3, 150, 77 - 15) == 0 && pdos_rd_stack_row(3, 150, 77 - 16) == -1 &&
              pdos_rd_stack_row(3, 150, 77 + 47) == 2 && pdos_rd_stack_row(3, 150, 77 + 48) == -1 &&
              pdos_rd_stack_row(0, 150, 90) == -1,
          "(y - top - 5) / 16 truncated toward zero (|v| >> 4 with v's sign), in 0..n - 1");
    memset(u, 0, sizeof u);
    u[0].id = 7;
    memcpy(u[0].name, "Settlers", 9);
    memcpy(u[0].home, "Rome", 5);
    u[1].id = 9;
    u[1].veteran = 1u;
    memcpy(u[1].name, "Militia (V)", 12);
    memcpy(u[1].home, "Veii", 5);
    pdos_mach_reset(m);
    p = &m->port[0];
    p->font = 1u;
    g_hn = 0;
    pdos_rd_stack_draw(p, m, 1, u, 2, hook);
    CHECK(g_hn == 2 && g_hcall[0][0] == 1 && g_hcall[0][1] == 7 && g_hcall[0][2] == 106 && g_hcall[0][3] == 85 &&
              g_hcall[1][1] == 9 && g_hcall[1][3] == 101,
          "each row's unit through the hook at (106, top + 5 + 16 r) (R:0866:2025)");
    CHECK(px_at(m, 110, 84) == 3u && px_at(m, 215, 110) == 3u,
          "the box (100, 80, 120, 37) filled with colour 3 (R:0866:1FE2..1FFC)");
    CHECK(count_c(m, 128, 85, 220, 93, 15u) > 0 && count_c(m, 128, 93, 220, 101, 14u) > 0 &&
              count_c(m, 128, 101, 220, 109, 15u) > 0 && count_c(m, 128, 109, 220, 117, 14u) > 0,
          "the name at (128, y0) in colour 15, the home city at (128, y0 + 8) in colour 14");
}

/* ---- the buy question ------------------------------------------------------------------------------------------ */
static void test_buy(void)
{
    char name[32];
    char cost[8];
    char gold[8];
    int dis = -1;
    CHECK(pdos_rd_buy_parts("Cost to complete Settlers: $40\rTreasury: $120\r_No_Yes", name, sizeof name, cost,
                            sizeof cost, gold, sizeof gold, &dis) == 1 &&
              strcmp(name, "Settlers") == 0 && strcmp(cost, "40") == 0 && strcmp(gold, "120") == 0 && dis == 0,
          "the core's form with the items: the name, the cost and the treasury");
    CHECK(pdos_rd_buy_parts("Cost to complete Hanging Gardens: $523\rTreasury: $9\rCIVIL DISORDER\r", name,
                            sizeof name, cost, sizeof cost, gold, sizeof gold, &dis) == 1 &&
              strcmp(name, "Hanging Gardens") == 0 && strcmp(cost, "523") == 0 && strcmp(gold, "9") == 0 && dis == 1,
          "a name with a space; the civil disorder line instead of the items");
    CHECK(pdos_rd_buy_parts("Cost to complete Settlers $40\rTreasury: $120\r_No_Yes", name, sizeof name, cost,
                            sizeof cost, gold, sizeof gold, &dis) == 0 &&
              pdos_rd_buy_parts("Cost to complete Settlers: $40\rTreasury: $120", name, sizeof name, cost, sizeof cost,
                                gold, sizeof gold, &dis) == 0 &&
              pdos_rd_buy_parts("Cost to complete Settlers: $40\rTreasury: $x\r_No_Yes", name, sizeof name, cost,
                                sizeof cost, gold, sizeof gold, &dis) == 0 &&
              pdos_rd_buy_parts("Cost to complete Settlers: $40\rTreasury: $1\r", name, sizeof name, cost, sizeof cost,
                                gold, sizeof gold, &dis) == 0 &&
              pdos_rd_buy_parts("Cost Settlers: $40\rTreasury: $1\r_No_Yes", name, sizeof name, cost, sizeof cost,
                                gold, sizeof gold, &dis) == 0 &&
              pdos_rd_buy_parts("Cost to complete Settlers: $40\rTreasury: $1\r_No_Yes", name, 4, cost, sizeof cost,
                                gold, sizeof gold, &dis) == 0,
          "another form keeps the generic box: no \": $\", no third line, no digits, an empty third line, fewer "
          "words, a name too long");
}

/* ---- the help line --------------------------------------------------------------------------------------------- */
static void test_help(PdosMach *m)
{
    static const uint8_t l0[] = "What?";
    static const uint8_t l1[] = " Settlers";
    static const uint8_t l2[] = " Militia";
    static const uint8_t help[] = "(HELP)";
    const uint8_t *lines[3];
    PdosMenuBox b0;
    PdosMenuBox b1;
    PdosPort *p;
    int hx;
    int hy;
    int with;
    int without;
    lines[0] = l0;
    lines[1] = l1;
    lines[2] = l2;
    pdos_mach_reset(m);
    p = &m->port[0];
    p->font = 1u;
    memset(&b0, 0, sizeof b0);
    memset(&b1, 0, sizeof b1);
    b1.help = 1u;
    (void)pdos_menubox_layout(&b0, m, p, lines, 3, 80, 8);
    (void)pdos_menubox_layout(&b1, m, p, lines, 3, 80, 8);
    CHECK(b1.help == 1u && b0.help == 0u && b1.bottom == b0.bottom + 2 && b1.right == b0.right,
          "a box with the help line is two pixels taller (R:1D05:05BA..05C1); the input is kept");
    hx = b1.right - 0x4A;
    hy = b1.bottom - 4;
    pdos_menubox_set_help_text(help);
    p->font = 2u;
    with = pdos_text_width(p, help);
    p->font = 1u;
    pdos_menubox_draw(m, p, &b1, lines);
    with = count_c(m, hx, hy, hx + with + 8, hy + 8, 10u);
    CHECK(with > 0 && p->font == 1u,
          "the help line in colour 10 at (right - 74, bottom - 4) (R:1D05:0771..0783); the port's font restored");
    pdos_mach_reset(m);
    p = &m->port[0];
    p->font = 1u;
    (void)pdos_menubox_layout(&b0, m, p, lines, 3, 80, 8);
    pdos_menubox_draw(m, p, &b0, lines);
    without = count_c(m, hx, hy, hx + 60, hy + 8, 10u);
    CHECK(without == 0, "no help line without the flag (%d pixels of colour 10)", without);
    pdos_menubox_set_help_text(NULL);
}

/* ---- extension D7g2: the notes (O4:02D3, O4:03AA) ---------------------------------------------------------------- */
static void test_note_form(void)
{
    uint8_t f = 0u;
    uint8_t o = 0u;
    CHECK(pdos_rd_note_form(PDOS_RL_NOTE_RA_ADVICE, PDOS_CU_NONE) == PDOS_RL_NOTE_ADVICE &&
              pdos_rd_note_form(PDOS_RL_NOTE_RA_ERROR, PDOS_CU_NONE) == PDOS_RL_NOTE_ERROR,
          "ShowInstantAdvice's call (10E0:07DE) is the instant advice, ShowErrorNote's (10E0:083F) the error note");
    CHECK(pdos_rd_note_form(PDOS_RL_NOTE_RA_HELP, PDOS_CU_NONE) == PDOS_RL_NOTE_NONE &&
              pdos_rd_note_form(PDOS_RL_NOTE_RA_HELP, PDOS_CU_ASK) == PDOS_RL_NOTE_NONE &&
              pdos_rd_note_form(PDOS_RL_NOTE_RA_HELP, PDOS_CU_HELP) == PDOS_RL_NOTE_NONE,
          "ShowHelpNote's call (10E0:0045) is never a note: its dialog 135 is D5e's help screen's (row 116)");
    CHECK(pdos_rd_note_form(PDOS_RL_NOTE_RA_ADVICE, PDOS_CU_ASK) == PDOS_RL_NOTE_NONE &&
              pdos_rd_note_form(PDOS_RL_NOTE_RA_ERROR, PDOS_CU_HELP) == PDOS_RL_NOTE_NONE &&
              pdos_rd_note_form(PDOS_RL_NOTE_RA_ADVICE, PDOS_CU_FADE) == PDOS_RL_NOTE_NONE &&
              pdos_rd_note_form(PDOS_RL_NOTE_RA_ERROR, PDOS_CU_DONE) == PDOS_RL_NOTE_NONE,
          "no note while a Customize view runs: the help screen alone claims PDOS_AS_HELP there, a note only outside");
    CHECK(pdos_rd_note_form(0x10E007E2u, PDOS_CU_NONE) == PDOS_RL_NOTE_NONE &&
              pdos_rd_note_form(0u, PDOS_CU_NONE) == PDOS_RL_NOTE_NONE,
          "any other return address is no note");
    pdos_rd_note_colours(PDOS_RL_NOTE_ADVICE, &f, &o);
    CHECK(f == 2u && o == 10u, "the instant advice: fill 2, outline 10 (O4:031F, O4:033C): %u %u", f, o);
    pdos_rd_note_colours(PDOS_RL_NOTE_ERROR, &f, &o);
    CHECK(f == 4u && o == 12u, "the error note: fill 4, outline 12 (O4:03EE, O4:040B): %u %u", f, o);
    CHECK(pdos_rd_note_h(0) == 10 && pdos_rd_note_h(3) == 28 && pdos_rd_note_h(-2) == 10,
          "the height 6 n + 10 (O4:0314..031C)");
}

/* the lines R:1F4D:0088 draws of text (pdos_wrap_draw on page 0): (y_end - y) / the line height */
static int drawn_lines(PdosMach *m, const char *text)
{
    uint8_t buf[256];
    PdosPort *p = &m->port[0];
    int16_t y;
    pdos_mach_reset(m);
    p->font = PDOS_RL_NOTE_FONT;
    snprintf((char *)buf, sizeof buf, "%s", text);
    y = pdos_wrap_draw(p, buf, PDOS_RL_NOTE_COLS, PDOS_RL_NOTE_TEXT_X, PDOS_RL_NOTE_TEXT_Y, PDOS_RL_NOTE_INK);
    return (y - PDOS_RL_NOTE_TEXT_Y) / pdos_line_height(PDOS_RL_NOTE_FONT);
}

static void test_note_draw(PdosMach *m)
{
    static const char *const texts[] = {
        "Short note. ",
        "A forced^ break and a line feed\nhere. ",
        ("Many words of a longer text that runs past the box's two hundred and fifty six pixels of width more than "
         "once, so that it takes several lines in the small font. ")};
    uint8_t text[128];
    uint32_t tl = 0u;
    const uint8_t *title = pdos_table_str(PDOS_T_NOTE_TITLE, 0u, &tl);
    PdosPort *p;
    size_t i;
    int16_t h = pdos_rd_note_h(2);
    int lh = pdos_line_height(PDOS_RL_NOTE_FONT);
    for (i = 0u; i < sizeof texts / sizeof texts[0]; i++) {
        int want = drawn_lines(m, texts[i]);
        int got = pdos_rd_note_lines((const uint8_t *)texts[i], PDOS_RL_NOTE_FONT, PDOS_RL_NOTE_COLS);
        CHECK(want > 0 && got == want, "R:1F4D:0088's line count of text %u: %d, drawn %d", (unsigned)i, got, want);
    }
    CHECK(title != NULL && tl > 0u, "NOTE_TITLE read from the DOS copy (DGROUP:34E7)");
    pdos_mach_reset(m);
    p = &m->port[0];
    p->font = 1u;
    snprintf((char *)text, sizeof text, "%s", "Two words. ");
    pdos_rd_note_draw(p, PDOS_RL_NOTE_ADVICE, 2, title, text);
    CHECK(px_at(m, 56, 16) == 10u && px_at(m, 264, 16) == 10u && px_at(m, 56, 16 + h) == 10u &&
              px_at(m, 264, 16 + h) == 10u && px_at(m, 160, 16 + h) == 10u,
          "the outline (56, 16) .. (264, 6 n + 26) inclusive in colour 10 (R:1D05:0A05, O4:033C..034D)");
    CHECK(px_at(m, 57, 17) == 2u && px_at(m, 263, 15 + h) == 2u && px_at(m, 265, 20) == 0u &&
              px_at(m, 57, 17 + h) == 0u,
          "the box (56, 16, 208, 6 n + 10) in colour 2 (R:0000:0BFA, O4:031F..0334), nothing outside");
    CHECK(count_c(m, 57, 19, 264, 19 + lh, 0u) > 0 && count_c(m, 57, 19, 80, 19 + lh, 0u) == 0 &&
              count_c(m, 240, 19, 264, 19 + lh, 0u) == 0,
          "the title centred at (160, 19) in colour 0 (R:0182:00B3, O4:035E..036D)");
    CHECK(count_c(m, 64, 25, 264, 25 + lh, 15u) > 0 && count_c(m, 57, 17, 64, 16 + h, 15u) == 0 &&
              count_c(m, 57, 17, 264, 25, 15u) == 0,
          "the text from (64, 25) in colour 15 (R:1F4D:0088(32, 64, 25, 15), O4:0375..0385)");
    CHECK(p->font == 1u, "the port's font restored (O4:038D..0391)");
    pdos_mach_reset(m);
    p = &m->port[0];
    snprintf((char *)text, sizeof text, "%s", "Error. ");
    pdos_rd_note_draw(p, PDOS_RL_NOTE_ERROR, 1, NULL, text);
    CHECK(px_at(m, 56, 16) == 12u && px_at(m, 57, 17) == 4u && px_at(m, 264, 16 + pdos_rd_note_h(1)) == 12u &&
              count_c(m, 57, 17, 264, 25, 0u) == 0,
          "the error note: fill 4, outline 12 (O4:03EE..041C), no title when none is given");
}

/* ---- OPT-GFX-PC98-06: the notes on a surface of k 2 (the PC-98 driver's: OVL06 1000:0374, 0454; record 4.20) ---- */
static uint8_t s98(const PdosSurf *s, int x, int y)
{
    return s->px[(size_t)y * (size_t)s->stride + (size_t)x];
}

static int count98(const PdosSurf *s, int x0, int y0, int x1, int y1, uint8_t c)
{
    int n = 0;
    int x;
    int y;
    for (y = y0; y < y1; y++) {
        for (x = x0; x < x1; x++) {
            n += s98(s, x, y) == c;
        }
    }
    return n;
}

static void test_note98(void)
{
    PdosSurf s;
    PdosPort p;
    uint8_t text[64];
    uint32_t tl = 0u;
    const uint8_t *title = pdos_table_str(PDOS_T_NOTE_TITLE, 0u, &tl);
    int16_t h = pdos_rd_note_h(2);
    int hh = 2 * h;
    const uint8_t m = (uint8_t)PDOS_P98_MAP_DAC;
    /* as note_build's own surface: (W + 1) x (h + 1) DOS pixels at (X, Y), two surface pixels a DOS pixel */
    pdos_surf_init(&s, 2 * (PDOS_RL_NOTE_W + 1), 2 * (h + 1), 0);
    s.k = 2u;
    pdos_port_init(&p, &s, 2);
    p.ox = (int16_t)(-2 * PDOS_RL_NOTE_X);
    p.oy = (int16_t)(-2 * PDOS_RL_NOTE_Y);
    p.maxx = PDOS_N_W - 1;
    p.maxy = PDOS_N_H - 1;
    p.font = 1u;
    snprintf((char *)text, sizeof text, "%s", "Two words. ");
    pdos_rd_note_draw(&p, PDOS_RL_NOTE_ADVICE, 2, title, text);
    CHECK(s98(&s, 0, 0) == m + 6u && s98(&s, 0x1A0, 0) == m + 6u && s98(&s, 0, hh) == m + 6u &&
              s98(&s, 0x1A0, hh) == m + 6u && s98(&s, 200, hh) == m + 6u && s98(&s, 0, 5) == m + 6u,
          "PC-98 advice: DrawRect(70h, 20h, 1A0h, 12 n + 20) in 6, inclusive (1000:03F6)");
    CHECK(s98(&s, 1, 1) == m + 8u && s98(&s, 1, 5) == m + 8u && s98(&s, 0x19F, hh - 1) == m + 8u &&
              s98(&s, 0x1A1, 5) == 0u && s98(&s, 5, hh + 1) == 0u,
          "PC-98 advice: FillRect in 8 inside a one-pixel frame (1000:03DD), nothing outside");
    CHECK(count98(&s, 1, 2 * 19 - 2 * PDOS_RL_NOTE_Y, 0x1A0, 2 * 25 - 2 * PDOS_RL_NOTE_Y, m) > 0 &&
              count98(&s, 1, 2 * 25 - 2 * PDOS_RL_NOTE_Y, 0x1A0, hh, m + 15u) > 0 &&
              count98(&s, 0, 0, 0x1A2, hh + 2, 2u) == 0 && count98(&s, 0, 0, 0x1A2, hh + 2, 10u) == 0,
          "PC-98 advice: the title in 0 at (320, 26h), the text in 0Fh from (80h, 32h) (1000:0416, 042E); none of "
          "DOS's colours");
    CHECK(p.font == 1u, "PC-98 advice: the port's font restored (1000:043A)");
    memset(s.px, 0, (size_t)s.stride * (size_t)s.h);
    snprintf((char *)text, sizeof text, "%s", "Error. ");
    pdos_rd_note_draw(&p, PDOS_RL_NOTE_ERROR, 1, NULL, text);
    CHECK(s98(&s, 0, 0) == m + 13u && s98(&s, 1, 1) == m + 4u && s98(&s, 0x1A0, 2 * pdos_rd_note_h(1)) == m + 13u &&
              count98(&s, 1, 2 * 25 - 2 * PDOS_RL_NOTE_Y, 0x1A0, 2 * pdos_rd_note_h(1), m + 13u) > 0 &&
              count98(&s, 1, 1, 0x1A0, 2 * 25 - 2 * PDOS_RL_NOTE_Y, m) == 0,
          "PC-98 error note: fill 4, frame 0Dh, the text in 0Dh (1000:04A4..0506), no title when none is given");
    pdos_surf_free(&s);
}

/* extension D7g2: the sale question's DOS text (pdos_r_sale_text) for the core's title, from SALE_TEXTS */
static void test_sale(void)
{
    static const char *const rows[2] = {"No", "Yes"};
    static const char *const rows3[3] = {"No", "Yes", "Maybe"};
    char want[256];
    char wr[2][32];
    PdosRPair pt;
    uint32_t l[3] = {0u, 0u, 0u};
    const uint8_t *s[3];
    const char *title = "Do you want to sell your City Walls for 600$?\r";
    size_t n = 0u;
    size_t i;
    int k;
    int r = 0;
    int lf = 0;
    for (k = 0; k < 3; k++) {
        s[k] = pdos_table_str(PDOS_T_SALE_TEXTS, (uint32_t)k, &l[k]);
        CHECK(s[k] != NULL && l[k] > 0u && l[k] < 64u, "SALE_TEXTS %d read (%u bytes)", k, (unsigned)l[k]);
        if (s[k] == NULL || l[k] == 0u || l[k] >= 64u) {
            return;
        }
    }
    memcpy(want + n, s[0], l[0]);
    n += l[0];
    memcpy(want + n, "City Walls", 10u);
    n += 10u;
    memcpy(want + n, s[1], l[1]);
    n += l[1];
    memcpy(want + n, "600", 3u);
    n += 3u;
    memset(wr, 0, sizeof wr);
    {                                             /* the third part: the line's end, then the rows (" No.", " Yes.") */
        size_t a = 0u;
        int seg = 0;
        while (a <= l[2]) {
            size_t b = a;
            while (b < l[2] && s[2][b] != 0x0Au) {
                b++;
            }
            if (seg == 0) {
                memcpy(want + n, s[2] + a, b - a);
                n += b - a;
                want[n++] = '\n';
            } else if (b > a && s[2][a] == ' ' && r < 2 && b - a < sizeof wr[0]) {
                memcpy(wr[r], s[2] + a + 1u, b - a - 1u);
                r++;
            }
            seg++;
            a = b + 1u;
        }
    }
    want[n] = '\0';
    CHECK(pdos_r_sale_text(title, strlen(title), rows, 2, &pt) == 1 && pt.nrows == 2 &&
              strcmp((const char *)pt.hdr, want) == 0 && strcmp((const char *)pt.row[0], wr[0]) == 0 &&
              strcmp((const char *)pt.row[1], wr[1]) == 0,
          "the sale question's DOS text: header %s, rows %s / %s (want %s, %s / %s)", (const char *)pt.hdr,
          (const char *)pt.row[0], (const char *)pt.row[1], want, wr[0], wr[1]);
    for (i = 0u, lf = 0; i < pt.nhdr; i++) {
        lf += pt.hdr[i] == 0x0Au;
    }
    CHECK(lf == 2 && wr[0][0] != '\0' && wr[1][0] != '\0',
          "DOS breaks the question into two lines (%d), its rows No. and Yes. read", lf);
    CHECK(pdos_r_sale_text(title, strlen(title), rows3, 3, &pt) == 0 && pt.nrows == 0,
          "three rows: unpaired");
    CHECK(pdos_r_sale_text("Do you want to sell your Palace for $?", 38u, rows, 2, &pt) == 0,
          "no price: unpaired");
    CHECK(pdos_r_sale_text("Do you want to sell your Palace", 31u, rows, 2, &pt) == 0, "no \" for \": unpaired");
    CHECK(pdos_r_sale_text("Sell your Palace for 200$?", 26u, rows, 2, &pt) == 0, "four words: unpaired");
    CHECK(pdos_r_sale_text(NULL, 0u, rows, 2, &pt) == 0 && pdos_r_sale_text(title, strlen(title), rows, 2, NULL) == 0,
          "no title, no output: unpaired");
}

int main(int argc, char **argv)
{
    long live0 = hh_live_allocs;
    char dos[1100];
    char full[1100];
    PdosMach m;
    if (argc < 3) {
        printf("usage: test_pdos_rdlg <gamedata> <outdir>\n");
        return 2;
    }
    snprintf(dos, sizeof dos, "%s\\..\\dosdata", argv[1]);
    if (_fullpath(full, dos, sizeof full) != NULL) {
        snprintf(dos, sizeof dos, "%s", full);
    }
    test_prod();
    test_window();
    test_pick();
    test_pick_mc();                      /* extension D7h */
    test_field();
    test_buy();
    test_note_form();                             /* extension D7g2 */
    if (hh_set_dos_source(dos) != 0 || pdos_assets_open() != PDOS_OK) {
        CHECK(0, "the DOS copy %s does not open: %s", dos, pdos_assets_message());
        return pdos_check_finish("test_pdos_rdlg");
    }
    pdos_mach_init(&m);
    test_entry_draw(&m);
    test_stack(&m);
    test_help(&m);
    test_note_draw(&m);                           /* extension D7g2 */
    test_note98();                                /* OPT-GFX-PC98-06 */
    test_sale();                                  /* extension D7g2 */
    pdos_mach_free(&m);
    pdos_assets_close();
    CHECK(hh_live_allocs == live0, "host allocations at the end: %ld", hh_live_allocs - live0);
    return pdos_check_finish("test_pdos_rdlg");
}
