/*
 * test_pdos_setup.c - the DOS setup pages (present/dos/pdos_scn_setup.c; extension D5c; SCENES 9, 9.1..9.3;
 * design docs/verify/ext-d1-draft-B.md 11.5, draft C C.8.7, C.8.8, C.12.7) on the real DOS store, with
 * structural checks only (no DOS byte: page 0 is compared with page 1, with itself and with colours):
 * - T4: the hand-over with the core still in its Birth: DIFFS.PIC with its palette in page 1, page 0 equal to it
 *   outside the frameless box at (160, 35), five levels and no added row (D5cR), the row map, row 0;
 * - the core's MenuZ ready at step 0: only the highlight moves (setup_row); D5cR: the core's Go Back text and state
 *   change nothing on page 0 (no setup_goback, setup_text_diff 0), no row is disabled;
 * - the difficulty result: the left 150 columns black but the portrait at (20, 100), the right part page 1's;
 * - the competition page and its result: the portraits' stack at (20 + 2k, 100 + 3k), k = comp..0;
 * - the tribe page: the row map (tribe rows -> items 1..; D5cR: no Custom. or Go Back row drawn or hittable, the
 *   core's 13 items); while the core's selection is Custom. (item 0) the bar stays on its row; a Custom. exit gives
 *   no result, and the name page is drawn over the tribe page with the bar the DOS -1 left; the tribe result:
 *   x >= 150 black, the name in colour 15 at (46, 92);
 * - extension D5d, the name pages (SCENES 9.4, 9.5, 10.4): the tribe name (step 3, after Custom.) over the tribe
 *   page, the leader name (step 4) over the typed plural or over the tribe's result screen: page 0 equal to the
 *   screen below outside the box at (158, 88), the box's colours, the field's cells, capacity and scrolling from
 *   the core's EDIT (the test query), the cursor cell recoloured 15 -> 11 per the 10 + 10 frame blink restarted
 *   by an EDIT event, the box kept with the cursor off when the core's text page returns;
 * - extension D5d, dialog 151 (SCENES 9.6, pdos_scn_init.c): the screen in colour 15, the difficulty's portrait
 *   from page 1 at (134, 20), the border and the text (structure only: the leader once, the plural twice, the
 *   advances the core's PlayerKnowsAdvance rule admits with the separators, the break after the second and the
 *   closing text), the effect "border"'s ordinals (RV2-18: started only at a core point, one per dialog, the
 *   same pixels for the same ordinal after a reset), the view's end at the window's destruction and at play;
 * - the seven-civilization tribe page (the line count of font 7, printed), play and abandon hide the view;
 * - extension D5e, Customize World (SCENES 7.4, 10.3, pdos_scn_custom.c): the entry (rows 6 and 20 ready, the
 *   title's screen kept until dialog 143), the transition's fade frames (the
 *   session's first fade one more, M4), CUSTOM.PIC with its palette in page 1 and on page 0, the four frameless
 *   boxes at (200, 1 + 50q) with DOS's three items only (D5eR: no Cancel row drawn or hittable; the box left stays
 *   as drawn), the row maps 4q + i, the highlight following the core's selection at core points (D5eR item 2: a
 *   Windows radio click in an answered, the current or a later group; pdos_custom_stale, the harness's check), the help
 *   screen for the core's dialog 135 (colour 2, HELP.TXT's section, the screen restored after), the fourth
 *   question's help asking the third again, a help request during the transition, the core unread, the end at
 *   dialog 143's close and at the core's next scene, a scene change during the transition;
 * - the shadow owner "setup": a template-144 window is claimed, its draws are explained, never on page 0;
 *   template 151 (D5d) is the owner's too, as are 143 and, while the Customize view runs, 135 (D5e).
 * Usage: test_pdos_setup <gamedata> <outdir>
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../platform/w16/host.h"
#include "../present/dos/pdos_assets.h"
#include "../present/dos/pdos_charmap.h"
#include "../present/dos/pdos_clock.h"
#include "../present/dos/pdos_common.h"
#include "../present/dos/pdos_compose.h"
#include "../present/dos/pdos_draw.h"
#include "../present/dos/pdos_fx.h"
#include "../present/dos/pdos_glyph.h"
#include "../present/dos/pdos_mach.h"
#include "../present/dos/pdos_pal.h"
#include "../present/dos/pdos_registry.h"
#include "../present/dos/pdos_scene.h"
#include "../present/dos/pdos_scn_custom.h"
#include "../present/dos/pdos_scn_fame.h"
#include "../present/dos/pdos_scn_init.h"
#include "../present/dos/pdos_scn_setup.h"
#include "../present/dos/pdos_seq.h"
#include "../present/dos/pdos_shadow.h"
#include "../present/dos/pdos_ui.h"
#include "headless/host_headless.h"
#include "pdos_check.h"
#include "pdos_obs.h"

#define W PDOS_SCR_W
#define H PDOS_SCR_H

static uint64_t g_t;
static char g_op[32];
static int32_t g_arg;
static int g_logs;
static PdosSetupCtl g_ctl;
static int g_ctl_found;
static int g_queries;
static uint8_t g_save[PDOS_PAGE_BYTES];
static uint8_t g_left[PDOS_PAGE_BYTES];

static void on_log(const char *op, const char *dos, int32_t arg, uint64_t t_us)
{
    (void)dos;
    (void)t_us;
    snprintf(g_op, sizeof g_op, "%s", op);
    g_arg = arg;
    g_logs++;
}

static int on_query(uint16_t dlg, PdosSetupCtl *out)
{
    (void)dlg;
    g_queries++;
    *out = g_ctl;
    return g_ctl_found;
}

static void set_ctl(uint16_t goback, int enabled, const char *gb, const char *item0)
{
    memset(&g_ctl, 0, sizeof g_ctl);
    g_ctl.goback = goback;
    g_ctl.goback_enabled = (uint8_t)enabled;
    snprintf(g_ctl.goback_text, sizeof g_ctl.goback_text, "%s", gb);
    snprintf(g_ctl.item0_text, sizeof g_ctl.item0_text, "%s", item0);
    g_ctl_found = 1;
}

static uint8_t p0(int x, int y)
{
    const PdosSurf *s = &pdos_mn()->page[0];
    return s->px[(size_t)y * (size_t)s->stride + (size_t)x];
}

static uint8_t p1(int x, int y)
{
    const PdosSurf *s = &pdos_mn()->page[1];
    return s->px[(size_t)y * (size_t)s->stride + (size_t)x];
}

static void save0(uint8_t *dst)
{
    int y;
    for (y = 0; y < H; y++) {
        int x;
        for (x = 0; x < W; x++) {
            dst[(size_t)y * W + (size_t)x] = p0(x, y);
        }
    }
}

static int in_box(const PdosMenuBox *b, int x, int y)
{
    return b != NULL && x >= b->x && x <= b->right && y >= b->y && y <= b->bottom;
}

/* page 0 against page 1 in columns x0..x1 - 1: differing pixels outside and inside the box */
static void diff01(const PdosMenuBox *b, int x0, int x1, int *out, int *in)
{
    int x, y;
    *out = 0;
    *in = 0;
    for (y = 0; y < H; y++) {
        for (x = x0; x < x1; x++) {
            if (p0(x, y) != p1(x, y)) {
                if (in_box(b, x, y)) {
                    (*in)++;
                } else {
                    (*out)++;
                }
            }
        }
    }
}

/* page 0 against a saved copy: the differing pixels and their bounding rows / columns */
static int diff_saved(const uint8_t *sv, int x0, int x1, int *ymin, int *ymax, int *xmin, int *xmax)
{
    int n = 0;
    int x, y;
    *ymin = *xmin = 1000;
    *ymax = *xmax = -1;
    for (y = 0; y < H; y++) {
        for (x = x0; x < x1; x++) {
            if (p0(x, y) != sv[(size_t)y * W + (size_t)x]) {
                n++;
                *ymin = y < *ymin ? y : *ymin;
                *ymax = y > *ymax ? y : *ymax;
                *xmin = x < *xmin ? x : *xmin;
                *xmax = x > *xmax ? x : *xmax;
            }
        }
    }
    return n;
}

/* the portrait of level d at (dx, dy) on page 0 equals page 1's source (O5:00D4..00FB); the pixels that differ */
static int portrait_diff(int d, int dx, int dy)
{
    int sx = (d & 1) != 0 ? 0x50 : 0x15;
    int sy = 0x23 * d + 6;
    int n = 0;
    int x, y;
    for (y = 0; y < PDOS_SETUP_PORTRAIT_H; y++) {
        for (x = 0; x < PDOS_SETUP_PORTRAIT_W; x++) {
            n += p0(dx + x, dy + y) != p1(sx + x, sy + y);
        }
    }
    return n;
}

static void core_setup(PdosCore *c, int step, int sel, int items, uint16_t dlg, int goback)
{
    c->scene = PDOS_CS_SETUP;
    c->mz_active = 1u;
    c->mz_ready = 1u;
    c->mz_kind = PDOS_MZ_SETUP;
    c->mz_sel = (int8_t)sel;
    c->mz_items = (uint8_t)items;
    c->mz_dlg = dlg;
    c->setup_step = (uint8_t)step;
    c->mz_goback = (int8_t)goback;
}

static void core_exit(PdosCore *c, int step, int result)
{
    c->mz_active = 0u;
    c->mz_ready = 0u;
    c->mz_sel = -1;
    c->setup_mz_exits++;
    c->setup_mz_result = (int8_t)result;
    c->setup_mz_step = (uint8_t)step;
}

static void sync(PdosCore *c)
{
    pdos_setup_sync(c, ++g_t, 1);
}

static int expect_rmap(const int8_t *want, int nwant, int ncwant, const char *what)
{
    int n = 0;
    int nc = 0;
    const int8_t *r = pdos_setup_row_items(&n, &nc);
    int ok = r != NULL && n == nwant && nc == ncwant;
    int i;
    for (i = 0; ok && i < n; i++) {
        ok = r[i] == want[i];
    }
    CHECK(ok, "%s: the row map (%d rows, %d core items)", what, n, nc);
    return ok;
}

/* ---- extension D5d: the name pages ---------------------------------------------------------------------------- */
static PdosSetupEdit g_edit;
static int g_edit_queries;
static uint8_t g_under[PDOS_PAGE_BYTES];      /* the screen below a name box */

static int on_edit(uint16_t edit, PdosSetupEdit *out)
{
    (void)edit;
    g_edit_queries++;
    *out = g_edit;
    return 1;
}

static void set_edit(const char *text, int caret, int limit)
{
    memset(&g_edit, 0, sizeof g_edit);
    snprintf(g_edit.text, sizeof g_edit.text, "%s", text);
    g_edit.len = (uint16_t)strlen(g_edit.text);
    g_edit.caret = (uint16_t)caret;
    g_edit.limit = (uint16_t)limit;
}

/* the box's rectangle with its outline (one pixel more on each side than drawn, whatever the outline's convention) */
static int in_name_box(int x, int y)
{
    return x >= PDOS_NAME_BOX_X - 1 && x <= PDOS_NAME_BOX_X + PDOS_NAME_BOX_W && y >= PDOS_NAME_BOX_Y - 1 &&
           y <= PDOS_NAME_BOX_Y + PDOS_NAME_BOX_H;
}

/* page 0 against the saved screen below outside the box */
static int outside_box_diff(const uint8_t *sv)
{
    int n = 0;
    int x, y;
    for (y = 0; y < H; y++) {
        for (x = 0; x < W; x++) {
            n += !in_name_box(x, y) && p0(x, y) != sv[(size_t)y * W + (size_t)x];
        }
    }
    return n;
}

/* pixels of colour k in (x, y, w, h) on page 0 */
static int count_colour(int x0, int y0, int w, int h, uint8_t k)
{
    int n = 0;
    int x, y;
    for (y = y0; y < y0 + h; y++) {
        for (x = x0; x < x0 + w; x++) {
            n += p0(x, y) == k;
        }
    }
    return n;
}

/* inside the box: pixels of a colour other than 15, 11 (outline, cursor) and 0 (prompt, field outline, text) */
static int box_foreign(void)
{
    int n = 0;
    int x, y;
    for (y = PDOS_NAME_BOX_Y; y < PDOS_NAME_BOX_Y + PDOS_NAME_BOX_H; y++) {
        for (x = PDOS_NAME_BOX_X; x < PDOS_NAME_BOX_X + PDOS_NAME_BOX_W; x++) {
            uint8_t k = p0(x, y);
            n += k != PDOS_NAME_BOX_COLOUR && k != PDOS_NAME_OUTLINE && k != 0u;
        }
    }
    return n;
}

/* the cursor's recoloured pixels (colour 11 in its rectangle) */
static int cursor_px(const PdosNameField *f)
{
    return count_colour(f->cur_x, PDOS_NAME_FIELD_Y + 1, f->cur_w, PDOS_NAME_CURSOR_H, PDOS_NAME_CURSOR);
}

static void name_field(PdosNameField *f)
{
    memset(f, 0, sizeof *f);
    (void)pdos_setup_name_field(f);
}

/* a sequencer step at t_us (core_point: a probe or event step; 0: an advance step) */
static void sync_at(PdosCore *c, uint64_t t_us, int core_point)
{
    g_t = t_us;
    pdos_setup_sync(c, t_us, core_point);
}

/* an EDIT event of the core's control (OBS_EDIT / OBS_FOCUS, pdos_seq.c) at t_us */
static void edit_event(PdosCore *c, uint64_t t_us)
{
    c->edit_events++;
    c->edit_t_us = t_us;
}

/* the tribe name (step 3, after Custom.) and then the leader name over the typed plural (step 4, custom); the
 * tribe page as Custom. left it is on page 0 */
static void test_names_custom(PdosCore *c)
{
    PdosNameField f;
    PdosGrid gg;
    uint64_t te;
    int n, x, y, bad;
    int16_t wsp = pdos_char_width(PDOS_SETUP_FONT, ' ');

    save0(g_under);
    pdos_setup_set_edit_query(on_edit);
    set_edit("", 0, 0);
    c->text_active = 1u;
    c->setup_step = 3u;
    c->edit_wnd = 0x0790u;
    c->edit_focus = 1u;
    g_logs = 0;
    sync(c);
    name_field(&f);
    CHECK(pdos_setup_shown() && pdos_setup_phase() == PDOS_SP_TEXT && pdos_setup_step() == 3,
          "the tribe name page (step 3, O23:0173) shown");
    CHECK(g_logs >= 1 && strcmp(g_op, "setup_name") == 0 && g_arg == 3 * 256 + 1,
          "logged setup_name, step 3, over the Custom. tribe page");
    CHECK(outside_box_diff(g_under) == 0, "page 0 outside the box is the tribe page as Custom. left it");
    CHECK(p0(PDOS_NAME_BOX_X, PDOS_NAME_BOX_Y + 16) == PDOS_NAME_OUTLINE &&
              p0(PDOS_NAME_BOX_X + 80, PDOS_NAME_BOX_Y) == PDOS_NAME_OUTLINE &&
              p0(PDOS_NAME_BOX_X + 4, PDOS_NAME_BOX_Y + 16) == PDOS_NAME_BOX_COLOUR,
          "the box: colour 15 inside its outline in colour 11 (O23:017E..019E)");
    n = count_colour(PDOS_NAME_PROMPT_X, PDOS_NAME_PROMPT_Y, PDOS_NAME_BOX_X + PDOS_NAME_BOX_W - PDOS_NAME_PROMPT_X - 1,
                     PDOS_NAME_FIELD_Y - 2 - PDOS_NAME_PROMPT_Y, 0u);
    CHECK(n > 0 && box_foreign() == 0, "the prompt in colour 0 at (166, 90) (%d pixels); no other colour in the box", n);
    CHECK(p0(PDOS_NAME_FIELD_X, PDOS_NAME_FIELD_Y + 6) == 0u && p0(PDOS_NAME_FIELD_X + 1, PDOS_NAME_FIELD_Y + 1) ==
                                                                    PDOS_NAME_FIELD_COLOUR,
          "the field's outline in colour 0 at x 166, its fill in colour 15 (O23:041B..0462)");
    printf("tribe name field: n %d cells %d caret %d first %d cursor x %d w %d on %d (space width %d)\n", f.n, f.cells,
           f.caret, f.first, f.cur_x, f.cur_w, f.cur_on, wsp);
    CHECK(f.n == PDOS_NAME_TRIBE_MAX && f.cells == 0 && f.caret == 0 && f.first == 0,
          "an empty field of the DOS max 11 cells (O23:01E7), the caret in cell 0");
    CHECK(f.cur_on && f.cur_x == PDOS_NAME_FIELD_X + 2 && f.cur_w == wsp && cursor_px(&f) == f.cur_w * 10,
          "the cursor shown at the page's first draw: cell 0 (x 168, its width) recoloured 15 -> 11 over 10 rows");

    /* typing: the core's EDIT holds "Qxz", caret 3 (an OBS_EDIT event restarts the blink) */
    te = g_t + 1u;
    set_edit("Qxz", 3, 0);
    edit_event(c, te);
    sync(c);                                                   /* at te */
    name_field(&f);
    CHECK(strcmp(g_op, "setup_field") == 0 && g_arg == 3 && f.cells == 3 && f.caret == 3 && f.n == 11,
          "an EDIT event: the field redrawn (setup_field, O23:06C1), 3 cells, the caret's cell 3");
    n = count_colour(PDOS_NAME_FIELD_X + 2, PDOS_NAME_FIELD_Y + 2, 3 * PDOS_NAME_CELL, PDOS_NAME_CELL, 0u);
    CHECK(n > 0 && f.cur_on && cursor_px(&f) == f.cur_w * 10 && outside_box_diff(g_under) == 0,
          "the three characters in colour 0 (%d pixels), the cursor on cell 3, nothing outside the box", n);
    /* the blink: 10 frames on, 10 off from the event (O23:04DE, O23:0514; pdos_fx) */
    gg.t0_us = te;
    sync_at(c, pdos_frame_us(&gg, 10) - 1u, 1);
    name_field(&f);
    CHECK(f.cur_on && cursor_px(&f) == f.cur_w * 10, "frame 9 after the event: the cursor still on");
    sync_at(c, pdos_frame_us(&gg, 10), 1);
    name_field(&f);
    CHECK(!f.cur_on && cursor_px(&f) == 0 && box_foreign() == 0, "frame 10: off, the cell back to colour 15");
    sync_at(c, pdos_frame_us(&gg, 20), 0);                     /* an advance step: no core point */
    name_field(&f);
    CHECK(f.cur_on && cursor_px(&f) == f.cur_w * 10, "frame 20: on again (at an advance step too)");
    sync_at(c, pdos_frame_us(&gg, 30) - 1u, 0);
    name_field(&f);
    CHECK(f.cur_on, "frame 29: still on");
    sync_at(c, pdos_frame_us(&gg, 30), 0);
    name_field(&f);
    CHECK(!f.cur_on && outside_box_diff(g_under) == 0, "frame 30: off");

    /* a long text: the capacity grows to the box's room (17 cells), the cells scrolled to the caret */
    set_edit("WWWWWWWWWWWWWWWWWWWW", 20, 0);
    edit_event(c, g_t);
    sync(c);
    name_field(&f);
    CHECK(f.cells == 20 && f.n == PDOS_NAME_ROOM && f.caret == 20 && f.first == 20 - PDOS_NAME_ROOM + 1,
          "20 characters: %d cells shown from cell %d (the room 17, the caret's cell in view)", f.n, f.first);
    CHECK(p0(PDOS_NAME_FIELD_X + 8 * PDOS_NAME_ROOM + 8, PDOS_NAME_FIELD_Y + 6) == 0u && outside_box_diff(g_under) == 0,
          "the outline grown to 8 x 17 + 8 pixels (its right edge at x 310), inside the box");
    set_edit("Qxz", 0, 0);
    edit_event(c, g_t);
    sync(c);
    name_field(&f);
    CHECK(f.n == 11 && f.first == 0 && f.caret == 0 && f.cur_x == PDOS_NAME_FIELD_X + 2,
          "shorter again: 11 cells from cell 0, the caret in cell 0");
    CHECK(p0(PDOS_NAME_FIELD_X + 8 * PDOS_NAME_ROOM + 8, PDOS_NAME_FIELD_Y + 6) == PDOS_NAME_BOX_COLOUR &&
              p0(PDOS_NAME_FIELD_X + 8 * 11 + 8, PDOS_NAME_FIELD_Y + 6) == 0u && outside_box_diff(g_under) == 0,
          "the box drawn again: the longer outline gone, the 11-cell one there (right edge x 262)");
    set_edit("Qxz", 3, 0);
    edit_event(c, g_t);
    sync(c);

    /* the core's text page returns: the box stays, the cursor off */
    c->text_active = 0u;
    sync(c);
    name_field(&f);
    CHECK(pdos_setup_shown() && pdos_setup_phase() == PDOS_SP_TEXT && !f.cur_on && cursor_px(&f) == 0,
          "the text page returned: the box kept, the cursor off (as DOS leaves it)");

    /* the leader name over the typed plural (O5:0587 with the text of step 3, O23:0208) */
    set_edit("", 0, 0);
    c->text_active = 1u;
    c->setup_step = 4u;
    c->edit_wnd = 0x0794u;
    sync(c);
    name_field(&f);
    CHECK(pdos_setup_phase() == PDOS_SP_TEXT && pdos_setup_step() == 4 && strcmp(g_op, "setup_name") == 0 &&
              g_arg == 4 * 256 + 1 && f.n == PDOS_NAME_LEADER_MAX && f.cur_on,
          "the leader name page (step 4, O23:00D6) on the Custom. path: 13 cells (O23:0144), the cursor on");
    n = 0;
    bad = 0;
    for (y = 0; y < H; y++) {
        for (x = 0; x < PDOS_SETUP_RESTORE_X; x++) {
            if (p0(x, y) != g_under[(size_t)y * W + (size_t)x]) {
                n++;
                bad += p0(x, y) != PDOS_SETUP_NAME_COLOUR;
            }
        }
    }
    CHECK(n > 0 && bad == 0, "the typed plural in colour 15 over the tribe page's left part (%d pixels, %d other)", n,
          bad);
    bad = 0;
    for (y = 0; y < H; y++) {
        for (x = PDOS_SETUP_RESTORE_X; x < W; x++) {
            bad += !in_name_box(x, y) && p0(x, y) != 0u;
        }
    }
    CHECK(bad == 0, "x >= 150 black outside the box (O5:0645; %d)", bad);
    c->text_active = 0u;
    sync(c);
}

/* the leader name over the tribe's result screen (step 4, a listed tribe); the result screen is on page 0 */
static void test_name_result(PdosCore *c)
{
    PdosNameField f;
    save0(g_under);
    set_edit("", 0, 0);
    c->text_active = 1u;
    c->setup_step = 4u;
    c->edit_wnd = 0x0798u;
    edit_event(c, g_t);
    sync(c);
    name_field(&f);
    CHECK(pdos_setup_phase() == PDOS_SP_TEXT && pdos_setup_step() == 4 && strcmp(g_op, "setup_name") == 0 &&
              g_arg == 4 * 256 + 0 && f.n == PDOS_NAME_LEADER_MAX && f.cur_on,
          "the leader name page over the tribe's result screen (a listed tribe)");
    CHECK(outside_box_diff(g_under) == 0 && box_foreign() == 0, "page 0 outside the box is the result screen");
    c->text_active = 0u;
    sync(c);
    pdos_setup_set_edit_query(NULL);
}

/* ---- extension D5d: dialog 151 ------------------------------------------------------------------------------- */
static PdosInitCore g_ic;
static int g_ic_ok;

static int on_init_query(PdosInitCore *out)
{
    *out = g_ic;
    return g_ic_ok;
}

static size_t count_sub(const uint8_t *s, const char *sub)
{
    size_t n = 0u;
    size_t k = strlen(sub);
    const char *p = (const char *)s;
    while (k > 0u && (p = strstr(p, sub)) != NULL) {
        n++;
        p += k;
    }
    return n;
}

/* text + an advance record's name (NUL-terminated within its 22 bytes) */
static size_t put_adv(uint8_t *buf, size_t at, size_t cap, int i)
{
    uint32_t len = 0u;
    const uint8_t *t = pdos_table(PDOS_T_ADVANCE_NAMES, &len);
    size_t k = 0u;
    if (t == NULL || (uint32_t)(i + 1) * PDOS_INIT_ADV_RECORD > len) {
        return at;
    }
    t += (size_t)i * PDOS_INIT_ADV_RECORD;
    while (k < PDOS_INIT_ADV_RECORD && t[k] != 0u && at + 1u < cap) {
        buf[at++] = t[k++];
    }
    buf[at] = 0u;
    return at;
}

static size_t put_tab(uint8_t *buf, size_t at, size_t cap, int table)
{
    uint32_t len = 0u;
    const uint8_t *s = pdos_table_str(table, 0u, &len);
    uint32_t k;
    for (k = 0u; s != NULL && k < len && at + 1u < cap; k++) {
        buf[at++] = s[k];
    }
    buf[at] = 0u;
    return at;
}

/* page 0's 8 x 8 tile at (dx, dy) equals page 2's at (sx, sy) (the border's copies, R:0866:2649..277D) */
static int tile_eq(int dx, int dy, int sx, int sy)
{
    const PdosSurf *s = &pdos_mn()->page[2];
    int x, y;
    for (y = 0; y < 8; y++) {
        for (x = 0; x < 8; x++) {
            if (p0(dx + x, dy + y) != s->px[(size_t)(sy + y) * (size_t)s->stride + (size_t)(sx + x)]) {
                return 0;
            }
        }
    }
    return 1;
}

/* the border's tile set (base 0C0h + 32 * pdos_random(2), R:0866:261A..2629) as page 0 shows it: its base, or -1
 * when the corners and edges do not all match one set */
static int border_base(void)
{
    int base;
    for (base = 0xC0; base <= 0xE0; base += 0x20) {
        if (tile_eq(0, 0, base, 120) && tile_eq(312, 0, base + 8, 120) && tile_eq(312, 192, base + 24, 120) &&
            tile_eq(0, 192, base + 16, 120) && tile_eq(0, 96, base + 24, 128) && tile_eq(312, 96, base + 8, 128) &&
            tile_eq(160, 0, base, 128) && tile_eq(160, 192, base + 16, 128)) {
            return base;
        }
    }
    return -1;
}

static void open_init(PdosCore *c, uint16_t wnd)
{
    c->dlg_intro_text = wnd;
    sync(c);
}

static void test_init(PdosCore *c)
{
    static uint8_t tail[512];
    static uint8_t text0[PDOS_INIT_BUF];
    static uint8_t first[PDOS_PAGE_BYTES];
    const uint8_t *txt;
    size_t tl, xl, rl, n;
    int px, d;
    int sx, sy, x, y, bad;

    memset(&g_ic, 0, sizeof g_ic);
    g_ic.human = 1;
    g_ic.difficulty = 2;
    snprintf(g_ic.leader, sizeof g_ic.leader, "%s", "Lqv");
    snprintf(g_ic.plural, sizeof g_ic.plural, "%s", "Pjkw");
    g_ic.adv[0] = (uint16_t)((1u << 1) | (1u << 3));          /* advances 1 and 3 */
    g_ic.adv[2] = (uint16_t)(1u << 8);                         /* advance 40 */
    g_ic.adv[4] = (uint16_t)(1u << 7);                         /* advance 71 = 47h: PlayerKnowsAdvance says no */
    g_ic_ok = 1;
    pdos_init_set_query(on_init_query);
    CHECK(pdos_page2_from_store(pdos_mn()) != 0, "page 2 holds SP299.PIC's art (R:01A8:0576; the border's tiles)");
    c->scene = PDOS_CS_SETUP;
    c->text_active = 0u;
    c->mz_active = 0u;
    c->mz_ready = 0u;
    c->dlg_intro_text = 0x07A0u;
    g_logs = 0;
    pdos_setup_sync(c, ++g_t, 0);                              /* an advance step: no core point, no start */
    CHECK(!pdos_init_shown() && pdos_fx_count("border") == 0u, "dialog 151 at an advance step: not started");
    sync(c);
    txt = pdos_init_text();
    CHECK(pdos_init_shown() && pdos_init_wnd() == 0x07A0u && !pdos_setup_shown() &&
              pdos_setup_phase() == PDOS_SP_NONE,
          "dialog 151 at a core point: its view shown (row 27), the setup view gone");
    CHECK(strcmp(g_op, "init_text") == 0 && g_arg == 0 && pdos_init_ordinal() == 0u && pdos_fx_count("border") == 1u,
          "logged init_text (O5:0657), the border's instance 0 (effect \"border\" started once)");
    CHECK(txt != NULL && count_sub(txt, "Lqv") == 1u && count_sub(txt, "Pjkw") == 2u,
          "the text: $RPLC1 = the leader once, $US = the plural twice");
    tl = put_adv(tail, 0u, sizeof tail, 1);
    tl = put_tab(tail, tl, sizeof tail, PDOS_T_INIT_SEP);
    tl = put_adv(tail, tl, sizeof tail, 3);
    tl = put_tab(tail, tl, sizeof tail, PDOS_T_INIT_SEP);
    tl = put_tab(tail, tl, sizeof tail, PDOS_T_INIT_BREAK);
    tl = put_adv(tail, tl, sizeof tail, 40);
    tl = put_tab(tail, tl, sizeof tail, PDOS_T_INIT_SEP);
    tl = put_tab(tail, tl, sizeof tail, PDOS_T_INIT_ROADS);
    xl = txt != NULL ? strlen((const char *)txt) : 0u;
    if (txt != NULL && xl < sizeof text0) {
        memcpy(text0, txt, xl + 1u);
    }
    CHECK(txt != NULL && tl > 0u && xl > tl && memcmp(txt + xl - tl, tail, tl) == 0,
          "then advances 1, 3 (the break after the second) and 40 with their separators, and the closing text; not "
          "advance 71 (O5:06B6..0719, PlayerKnowsAdvance)");
    d = g_ic.difficulty;
    sx = (d & 1) != 0 ? 0x50 : 0x15;
    sy = 0x23 * d + 6;
    bad = 0;
    for (y = 0; y < PDOS_SETUP_PORTRAIT_H; y++) {
        for (x = 0; x < PDOS_SETUP_PORTRAIT_W; x++) {
            bad += p0(PDOS_INIT_PORTRAIT_X + x, PDOS_INIT_PORTRAIT_Y + y) != p1(sx + x, sy + y);
        }
    }
    CHECK(bad == 0, "the difficulty's portrait from page 1 at (134, 20) (O5:0766..0799; %d differ)", bad);
    px = count_colour(PDOS_INIT_TEXT_X, PDOS_INIT_TEXT_Y, W - PDOS_INIT_TEXT_X - 8, H - PDOS_INIT_TEXT_Y - 8, 0u);
    n = (size_t)count_colour(0, 0, W, H, PDOS_INIT_SCREEN);
    bad = 0;
    for (y = 0; y < H; y++) {
        for (x = 0; x < W; x++) {
            bad += (x < 4 || x >= W - 4 || y < 4 || y >= H - 4) && p0(x, y) != PDOS_INIT_SCREEN;
        }
    }
    printf("dialog 151: %u text bytes, %d text pixels, %u pixels of colour 15, %d border-frame pixels not 15, "
           "border tiles from page 2 x %d\n", (unsigned)xl, px, (unsigned)n, bad, border_base());
    CHECK(px > 0 && n > (size_t)(W * H / 2) && bad > 0, "the screen in colour 15, the border, the text in colour 0");
    CHECK(border_base() >= 0, "the border: corners and edges are page 2's tiles of one set (R:0866:260E)");
    save0(first);

    /* RV2-18: more steps while it is shown start nothing */
    sync(c);
    pdos_setup_sync(c, ++g_t, 0);
    CHECK(pdos_fx_count("border") == 1u && pdos_init_shown(), "further steps: still one instance");
    /* the window destroyed (pdos_seq.c clears dlg_intro_text): the view ends */
    c->dlg_intro_text = 0u;
    pdos_setup_sync(c, ++g_t, 0);
    CHECK(!pdos_init_shown() && pdos_init_wnd() == 0u && !pdos_setup_shown(), "its window destroyed: not shown");
    /* another dialog 151 (the core's own state now with player 0: no advance known) */
    g_ic.human = 0;
    open_init(c, 0x07A2u);
    txt = pdos_init_text();
    CHECK(pdos_init_shown() && pdos_init_ordinal() == 1u && pdos_fx_count("border") == 2u && g_arg == 1,
          "a second dialog 151: instance 1");
    rl = put_tab(tail, 0u, sizeof tail, PDOS_T_INIT_ROADS);   /* tail: the closing text alone */
    n = txt != NULL ? strlen((const char *)txt) : 0u;
    CHECK(txt != NULL && rl > 0u && n == xl - tl + rl && memcmp(txt, text0, xl - tl) == 0 &&
              memcmp(txt + n - rl, tail, rl) == 0,
          "player 0: no advance listed, the closing text right after the section (PlayerKnowsAdvance)");
    c->scene = PDOS_CS_PLAY;
    pdos_setup_sync(c, ++g_t, 0);
    CHECK(!pdos_init_shown(), "the core in play: not shown");
    /* the same instance after a reset draws the same pixels */
    pdos_setup_reset();
    CHECK(pdos_fx_count("border") == 0u, "the profile's reset: no instance");
    g_ic.human = 1;
    c->scene = PDOS_CS_SETUP;
    open_init(c, 0x07A4u);
    CHECK(pdos_init_shown() && pdos_init_ordinal() == 0u, "after the reset: instance 0 again");
    bad = diff_saved(first, 0, W, &sx, &sy, &x, &y);
    CHECK(bad == 0, "the same instance and core state: the same screen (%d pixels differ)", bad);
    /* an unread core state: the screen without names, advances or portrait */
    g_ic_ok = 0;
    c->dlg_intro_text = 0u;
    pdos_setup_sync(c, ++g_t, 0);
    open_init(c, 0x07A6u);
    txt = pdos_init_text();
    CHECK(pdos_init_shown() && pdos_init_ordinal() == 1u && txt != NULL && count_sub(txt, "Lqv") == 0u,
          "the core's state unread: shown without the names (instance 1)");
    c->dlg_intro_text = 0u;
    pdos_setup_sync(c, ++g_t, 0);
    pdos_init_set_query(NULL);
}

static void test_flow(void)
{
    static const int8_t map01[5] = {0, 1, 2, 3, 4};   /* D5cR: DOS's rows only */
    int8_t map2[16];
    PdosCore c;
    const PdosMenuBox *b;
    PdosDac dac;
    const PdosPic *pic = pdos_pic(PDOS_F_DIFFS_PIC);
    int out, in, n, ymin, ymax, xmin, xmax, x, y, bad, i, dis;
    int16_t lh = pdos_line_height(PDOS_SETUP_FONT);

    printf("font %d: line height %d, box rows %d, so at most (192 - 35) / rows = %d lines\n", PDOS_SETUP_FONT, lh,
           lh == 9 ? 8 : lh, lh > 0 ? (192 - PDOS_SETUP_Y) / (lh == 9 ? 8 : lh) : 0);
    CHECK(pic != NULL && pic->px != NULL && pic->w == W && pic->h == H, "DIFFS.PIC: 320 x 200");
    if (pic == NULL || pic->px == NULL) {
        return;
    }
    pdos_compose_reset();
    pdos_setup_reset();
    pdos_setup_set_log(on_log);
    pdos_setup_set_query(on_query);
    pdos_dac_clear(&pdos_mn()->dac);

    /* T4: the hand-over in the core's Birth (C.8.7: SETUP_PAGE(0, row 0)) */
    memset(&c, 0, sizeof c);
    c.scene = PDOS_CS_BIRTH;
    c.setup_mz_result = -1;
    c.mz_sel = -1;
    c.mz_goback = -1;
    g_logs = 0;
    pdos_setup_handover(&c, ++g_t);
    b = pdos_ui_box(PDOS_BOX_SETUP);
    CHECK(pdos_setup_shown() && pdos_setup_phase() == PDOS_SP_PAGE && pdos_setup_step() == 0 && b != NULL,
          "T4: the difficulty page shown");
    CHECK(g_logs == 1 && strcmp(g_op, "setup_page") == 0 && g_arg == 0, "logged once: setup_page, step 0, row 0");
    bad = 0;
    for (y = 0; y < H; y++) {
        bad += memcmp(pdos_mn()->page[1].px + (size_t)y * (size_t)pdos_mn()->page[1].stride, pic->px + (size_t)y * W,
                      W) != 0;
    }
    CHECK(bad == 0, "page 1 holds DIFFS.PIC (%d rows differ)", bad);
    pdos_dac_clear(&dac);
    pdos_dac_load_m0(&dac, pic);
    CHECK(memcmp(dac.v, pdos_mn()->dac.v, sizeof dac.v) == 0, "with its palette (R:1FA1:0220)");
    if (b == NULL) {
        return;
    }
    printf("difficulty box: x %d y %d right %d bottom %d w %d h %d nlines %d first_item %d nitems %d framed %d\n",
           b->x, b->y, b->right, b->bottom, b->w, b->h, b->nlines, b->first_item, b->nitems, b->framed);
    CHECK(b->x == PDOS_SETUP_X && b->y == PDOS_SETUP_Y && !b->framed && b->h == (lh == 9 ? 8 : lh),
          "the box at (160, 35), frameless (y odd), rows of font 7's height (FontLineHeight 9 -> 8)");
    CHECK(b->nitems == 5 && b->first_item >= 0 && b->nlines == b->first_item + b->nitems,
          "five levels and no Go Back row (D5cR), every line drawn");
    CHECK(b->sel == 0 && b->disabled == 0u, "row 0 highlighted; no disabled row (D5cR)");
    dis = 0;
    CHECK(pdos_menubox_row(b, b->x + 10, b->y + 4 + b->h * (b->first_item + 5) + b->h / 2, &dis) < 0,
          "D5cR: no row where D5c's Go Back row was (the release there is outside the box)");
    (void)expect_rmap(map01, 5, 5, "difficulty");
    diff01(b, 0, W, &out, &in);
    CHECK(out == 0 && in > 0, "page 0 is page 1 outside the box (%d differ outside, %d inside)", out, in);

    /* the core's MenuZ ready at step 0 with item 2 selected: only the highlight moves */
    save0(g_save);
    set_ctl(0x0702u, 0, "Go Back", "");
    core_setup(&c, 0, 2, 5, 0x0700u, 0);
    g_logs = 0;
    sync(&c);
    b = pdos_ui_box(PDOS_BOX_SETUP);
    n = diff_saved(g_save, 0, W, &ymin, &ymax, &xmin, &xmax);
    CHECK(b != NULL && b->sel == 2 && g_logs == 1 && strcmp(g_op, "setup_row") == 0 && g_arg == 2 && g_queries == 1,
          "takeover: the core's item 2 highlighted (setup_row), the controls read once");
    CHECK(n > 0 && b != NULL && in_box(b, xmin, ymin) && in_box(b, xmax, ymax), "only inside the box (%d pixels)", n);
    CHECK(pdos_setup_goback_wnd() == 0x0702u && pdos_setup_text_diffs() == 0u, "Go Back's window known; same text");

    /* D5cR: another Go Back text, Go Back enabled, then the constant text again: nothing is drawn (no Go Back row) */
    save0(g_save);
    set_ctl(0x0712u, 0, "&Back", "");
    core_setup(&c, 0, 2, 5, 0x0710u, 0);
    g_logs = 0;
    sync(&c);
    core_setup(&c, 0, 2, 5, 0x0710u, 1);
    sync(&c);
    b = pdos_ui_box(PDOS_BOX_SETUP);
    n = diff_saved(g_save, 0, W, &ymin, &ymax, &xmin, &xmax);
    CHECK(b != NULL && g_logs == 0 && n == 0 && pdos_setup_text_diffs() == 0u && b->disabled == 0u && b->sel == 2,
          "D5cR: a new Go Back text and Go Back enabled change nothing (%d logs, %d pixels, setup_text_diff 0)",
          g_logs, n);
    core_setup(&c, 0, 2, 5, 0x0720u, 0);
    set_ctl(0x0722u, 0, "Go Back", "");
    sync(&c);
    b = pdos_ui_box(PDOS_BOX_SETUP);
    diff01(b, 0, W, &out, &in);
    CHECK(b != NULL && b->disabled == 0u && out == 0, "back to the constant text: still no row (%d outside)", out);

    /* the difficulty result 3: the left part black but the portrait, the right part page 1's */
    core_exit(&c, 0, 3);
    g_logs = 0;
    sync(&c);
    CHECK(pdos_setup_phase() == PDOS_SP_RESULT && pdos_ui_box(PDOS_BOX_SETUP) == NULL && g_logs == 1 &&
              strcmp(g_op, "setup_result") == 0 && g_arg == 3,
          "the difficulty result (setup_result, level 3), no box");
    CHECK(portrait_diff(3, PDOS_SETUP_PORTRAIT_X, PDOS_SETUP_PORTRAIT_Y) == 0,
          "level 3's portrait: page 1 (80, 111), 53 x 47, at (20, 100)");
    bad = 0;
    for (y = 0; y < H; y++) {
        for (x = 0; x < PDOS_SETUP_RESTORE_X; x++) {
            int inp = x >= PDOS_SETUP_PORTRAIT_X && x < PDOS_SETUP_PORTRAIT_X + PDOS_SETUP_PORTRAIT_W &&
                      y >= PDOS_SETUP_PORTRAIT_Y && y < PDOS_SETUP_PORTRAIT_Y + PDOS_SETUP_PORTRAIT_H;
            bad += !inp && p0(x, y) != 0u;
        }
    }
    diff01(NULL, PDOS_SETUP_RESTORE_X, PDOS_SETUP_RESTORE_X + 160, &out, &in);
    CHECK(bad == 0 && out == 0, "x < 150 black elsewhere (%d), x 150..309 page 1's (%d)", bad, out);
    save0(g_left);

    /* the competition page: the left part kept, Go Back enabled */
    set_ctl(0x0732u, 1, "Go Back", "");
    core_setup(&c, 1, 0, 5, 0x0730u, 1);
    sync(&c);
    b = pdos_ui_box(PDOS_BOX_SETUP);
    CHECK(pdos_setup_phase() == PDOS_SP_PAGE && pdos_setup_step() == 1 && b != NULL && b->nitems == 5 &&
              b->disabled == 0u && b->sel == 0 && strcmp(g_op, "setup_page") == 0 && g_arg == 256,
          "the competition page: 7..3 civilizations, no Go Back row (D5cR), row 0");
    (void)expect_rmap(map01, 5, 5, "competition");
    n = diff_saved(g_left, 0, PDOS_SETUP_RESTORE_X, &ymin, &ymax, &xmin, &xmax);
    diff01(b, PDOS_SETUP_RESTORE_X, W, &out, &in);
    CHECK(n == 0 && out == 0 && in > 0, "the left part as the result left it (%d), the right page 1's (%d)", n, out);

    /* its result: row 1, comp = 6 - 1 = 5: the stack */
    core_exit(&c, 1, 1);
    sync(&c);
    CHECK(pdos_setup_phase() == PDOS_SP_RESULT && strcmp(g_op, "setup_result") == 0 && g_arg == 256 + 5,
          "the competition result: 5 rivals");
    CHECK(portrait_diff(3, PDOS_SETUP_PORTRAIT_X, PDOS_SETUP_PORTRAIT_Y) == 0, "the stack's top portrait (k 0)");
    CHECK(p0(PDOS_SETUP_PORTRAIT_X + 10 + 52, PDOS_SETUP_PORTRAIT_Y + 15 + 46) == p1(0x50 + 52, 0x23 * 3 + 6 + 46),
          "k 5's lower right corner at (82, 161)");
    save0(g_left);

    /* the tribe page: comp 5 from the core's list (13 items: Custom. and 2 x 6 names) */
    set_ctl(0x0742u, 1, "Go Back", "Custom.");
    core_setup(&c, 2, 1, 13, 0x0740u, 1);
    sync(&c);
    b = pdos_ui_box(PDOS_BOX_SETUP);
    for (i = 0; i < 12; i++) {
        map2[i] = (int8_t)(i + 1);
    }
    CHECK(pdos_setup_step() == 2 && b != NULL && b->nitems == 12 && b->sel == 0 && strcmp(g_op, "setup_page") == 0,
          "the tribe page: 12 tribes, no Custom. or Go Back row (D5cR); the core's item 1 is row 0");
    dis = 0;
    CHECK(b != NULL && pdos_menubox_row(b, b->x + 10, b->y + 4 + b->h * (b->first_item + 12) + b->h / 2, &dis) < 0 &&
              pdos_menubox_row(b, b->x + 10, b->y + 4 + b->h * (b->first_item + 13) + b->h / 2, &dis) < 0,
          "D5cR: no row where D5c's Custom. and Go Back rows were (a release there is outside the box)");
    if (b != NULL) {
        printf("tribe box (5 rivals): nlines %d first_item %d nitems %d bottom %d\n", b->nlines, b->first_item,
               b->nitems, b->bottom);
        CHECK(b->nlines == b->first_item + b->nitems, "every line drawn (5 rivals)");
    }
    (void)expect_rmap(map2, 12, 13, "tribe");
    n = diff_saved(g_left, 0, PDOS_SETUP_RESTORE_X, &ymin, &ymax, &xmin, &xmax);
    diff01(b, PDOS_SETUP_RESTORE_X, PDOS_SETUP_RESTORE_X + 160, &out, &in);
    CHECK(n == 0 && out == 0, "the stack kept (%d), the right part restored (O5:03BA, %d)", n, out);
    /* D5cR: the core's item 0 (Custom.) has no row: the bar stays on its row (here row 3, the core's item 4) */
    core_setup(&c, 2, 4, 13, 0x0740u, 1);
    sync(&c);
    b = pdos_ui_box(PDOS_BOX_SETUP);
    CHECK(b != NULL && b->sel == 3 && strcmp(g_op, "setup_row") == 0 && g_arg == 3, "the core's item 4: row 3");
    save0(g_save);
    g_logs = 0;
    core_setup(&c, 2, 0, 13, 0x0740u, 1);
    sync(&c);
    b = pdos_ui_box(PDOS_BOX_SETUP);
    n = diff_saved(g_save, 0, W, &ymin, &ymax, &xmin, &xmax);
    CHECK(b != NULL && b->sel == 3 && g_logs == 0 && n == 0,
          "D5cR: the core's item 0 (Custom., no row): the bar stays on row 3, nothing drawn (%d pixels)", n);
    /* Custom. chosen: no result; extension D5d: the core's name pages (the tribe's, the leader's); back */
    g_logs = 0;
    core_exit(&c, 2, 0);
    sync(&c);
    CHECK(pdos_setup_phase() == PDOS_SP_PAGE && g_logs == 0, "Custom. (item 0): no result screen");
    test_names_custom(&c);                                     /* over the tribe page with the bar on row 3 */
    CHECK(pdos_ui_box(PDOS_BOX_SETUP) == NULL, "a name page: no setup menu box");
    core_setup(&c, 2, 3, 13, 0x0750u, 1);
    set_ctl(0x0752u, 1, "Go Back", "Custom.");
    sync(&c);
    b = pdos_ui_box(PDOS_BOX_SETUP);
    CHECK(pdos_setup_shown() && b != NULL && b->sel == 2, "back at the tribe page, item 3 on row 2");

    /* the tribe result: row 2 (item 3) */
    core_exit(&c, 2, 3);
    sync(&c);
    CHECK(pdos_setup_phase() == PDOS_SP_RESULT && strcmp(g_op, "setup_result") == 0 && g_arg == 512 + 2,
          "the tribe result: row 2");
    bad = 0;
    for (y = 0; y < H; y++) {
        for (x = PDOS_SETUP_RESTORE_X; x < W; x++) {
            bad += p0(x, y) != 0u;
        }
    }
    n = 0;
    out = 0;
    for (y = 80; y < PDOS_SETUP_PORTRAIT_Y; y++) {
        for (x = 0; x < PDOS_SETUP_RESTORE_X; x++) {
            n += p0(x, y) == PDOS_SETUP_NAME_COLOUR;
            out += p0(x, y) != 0u && p0(x, y) != PDOS_SETUP_NAME_COLOUR;
        }
    }
    CHECK(bad == 0, "x >= 150 black (O5:0645; %d)", bad);
    CHECK(n > 0 && out == 0, "the plural in colour 15 near (46, 92): %d pixels, %d of another colour", n, out);
    n = 0;
    for (y = 80; y < PDOS_SETUP_PORTRAIT_Y; y++) {
        for (x = 0; x < PDOS_SETUP_RESTORE_X; x++) {
            if (p0(x, y) == PDOS_SETUP_NAME_COLOUR) {
                n += x < PDOS_SETUP_NAME_X ? -1 : 1;
            }
        }
    }
    CHECK(n > -40 && n < 40, "centred on x 46 (left/right balance %d)", n);

    /* extension D5d: the leader name over this result screen, then dialog 151 */
    test_name_result(&c);
    test_init(&c);

    /* play: hidden */
    c.scene = PDOS_CS_PLAY;
    sync(&c);
    CHECK(!pdos_setup_shown() && pdos_setup_phase() == PDOS_SP_NONE, "play: not shown");
    sync(&c);
    CHECK(!pdos_setup_shown(), "and stays so");

    /* the seven-civilization tribe page (competition row 0: comp 6, 15 items) */
    pdos_setup_page(pdos_mn(), 0, 0);
    CHECK(pdos_setup_shown(), "SETUP_PAGE(0, 0) shown again");
    memset(&c, 0, sizeof c);
    c.setup_mz_result = -1;
    core_setup(&c, 0, 1, 5, 0x0760u, 0);
    set_ctl(0x0762u, 0, "Go Back", "Custom.");
    sync(&c);
    core_exit(&c, 0, 1);
    sync(&c);
    core_setup(&c, 1, 0, 5, 0x0770u, 1);
    sync(&c);
    core_exit(&c, 1, 0);
    sync(&c);
    core_setup(&c, 2, 1, 15, 0x0780u, 1);
    sync(&c);
    b = pdos_ui_box(PDOS_BOX_SETUP);
    CHECK(b != NULL && b->nitems == 14 && b->sel == 0,
          "6 rivals: 14 tribes, no Custom. or Go Back row (D5cR); the core's item 1 is row 0");
    /* D5cR: a fresh tribe page with the core's preselection Custom. (item 0): the bar on row 0 (R:1D05:0031) */
    core_setup(&c, 2, 0, 15, 0x0790u, 1);
    sync(&c);
    b = pdos_ui_box(PDOS_BOX_SETUP);
    CHECK(b != NULL && b->sel == 0, "the core's item 0 selected: the bar stays on row 0");
    if (b != NULL) {
        printf("tribe box (6 rivals): nlines %d first_item %d nitems %d bottom %d\n", b->nlines, b->first_item,
               b->nitems, b->bottom);
        CHECK(b->nlines == b->first_item + b->nitems, "every line drawn (6 rivals): %d of %d", b->nlines,
              b->first_item + b->nitems);
    }
    pdos_setup_abandon();
    CHECK(!pdos_setup_shown() && pdos_ui_box(PDOS_BOX_SETUP) == NULL && pdos_setup_row_items(NULL, NULL) == NULL,
          "abandoned (C.11.6): not shown");
    pdos_setup_set_query(NULL);
    pdos_setup_set_log(NULL);
}

/* ---- extension D5e: Customize World (pdos_scn_custom.c) ------------------------------------------------------- */
enum { CL_START, CL_PIC, CL_POINTER, CL_BOX, CL_LEFT, CL_SEL, CL_NEXT, CL_HELP, CL_NONE, CL_HEND, CL_END, CL_N };
static const char *const g_cops[CL_N] = {"custom", "custom_pic", "pointer", "custom_box", "custom_left",
                                         "custom_sel", "custom_next", "help", "help_none", "help_end",
                                         "custom_end"};
static PdosCustomCore g_cc;
static int g_cc_ok;
static int g_cqueries;
static int g_clogs[CL_N];
static uint32_t g_cframe;            /* the frame of the last "custom_pic" step */

static int on_cquery(uint16_t dlg, PdosCustomCore *out)
{
    g_cqueries++;
    if (!g_cc_ok || dlg != 0x0400u) {
        return 0;
    }
    *out = g_cc;
    return 1;
}

static void on_clog(void *ctx, const PdosLogStep *s)
{
    int i;
    (void)ctx;
    for (i = 0; i < CL_N; i++) {
        if (strcmp(s->op, g_cops[i]) == 0) {
            g_clogs[i]++;
            if (i == CL_PIC) {
                g_cframe = s->frame;
            }
        }
    }
}

/* page 0's pixels unlike page 1's inside a box's rectangle */
static int box_diff(const PdosMenuBox *b)
{
    int n = 0;
    int x, y;
    for (y = b->y; y <= b->bottom && y < H; y++) {
        for (x = b->x; x <= b->right && x < W; x++) {
            n += p0(x, y) != p1(x, y);
        }
    }
    return n;
}

/* page 0's pixels unlike page 1's outside the given boxes */
static int outside_diff(const PdosMenuBox *const *bs, int nb)
{
    int n = 0;
    int x, y, k;
    for (y = 0; y < H; y++) {
        for (x = 0; x < W; x++) {
            int in = 0;
            for (k = 0; k < nb; k++) {
                in |= in_box(bs[k], x, y);
            }
            n += !in && p0(x, y) != p1(x, y);
        }
    }
    return n;
}

/* page 0's pixels unlike a saved screen */
static int saved_diff(const uint8_t *sv)
{
    int n = 0;
    int x, y;
    for (y = 0; y < H; y++) {
        for (x = 0; x < W; x++) {
            n += p0(x, y) != sv[(size_t)y * W + (size_t)x];
        }
    }
    return n;
}

/* the transition run in 5 ms instants until the questions (at most 3 s) */
static uint64_t run_fade(uint64_t t)
{
    uint64_t end = t + 3000000u;
    while (pdos_custom_phase() == PDOS_CU_FADE && t < end) {
        t += 5000u;
        pdos_custom_run(t);
    }
    return t;
}

/* the core's dialog 135 created or destroyed, as the sequencer passes it to the owner and the view */
static void help_event(uint16_t type, uint16_t hwnd, uint64_t t)
{
    ObsEvent e = pdos_mkevent(type, hwnd, t);
    if (type == OBS_DLG_CREATE) {
        e.u.create.tmpl = 135u;
    }
    pdos_setup_on_event(&e);
    pdos_custom_on_event(&e);
}

static void test_custom(void)
{
    static uint8_t shot[PDOS_PAGE_BYTES];
    static PdosTlSession ses;
    const PdosPic *pic = pdos_pic(PDOS_F_CUSTOM_PIC);
    const PdosMenuBox *b;
    const PdosMenuBox *bs[2];
    const int8_t *rm;
    const uint8_t *txt;
    PdosMenuBox b0, b1;
    PdosDac want;
    PdosCore c;
    int n = 0;
    int d0, d1, bad, x, y;
    uint32_t seq0;
    uint64_t t;

    CHECK(pic != NULL && pic->px != NULL && pic->w == W && pic->h == H, "CUSTOM.PIC: 320 x 200");
    if (pic == NULL || pic->px == NULL || pic->w != W || pic->h != H) {
        return;
    }
    pdos_compose_reset();
    pdos_setup_reset();
    pdos_tl_session_init(&ses);
    memset(g_clogs, 0, sizeof g_clogs);
    pdos_custom_set_log(on_clog, NULL);
    pdos_custom_set_query(on_cquery);
    pdos_custom_reset(&ses);
    pdos_fill_rect(pdos_mn()->cur, 0, 0, W, H, 9u);           /* the title's screen stands in */
    memset(pdos_mn()->dac.v, 0x3F, sizeof pdos_mn()->dac.v);
    memset(&c, 0, sizeof c);
    c.scene = PDOS_CS_CUSTOM;
    c.dlg_custom = 0x0400u;
    memset(&g_cc, 0, sizeof g_cc);
    g_cc.sel[0] = 1;
    g_cc.sel[1] = 0;
    g_cc.sel[2] = 2;
    g_cc.sel[3] = 1;
    g_cc_ok = 1;
    g_cqueries = 0;
    t = 1000000u;

    /* CustomizeWorldDialog's entry: rows 6 and 20 ready, the title's screen kept */
    save0(shot);
    seq0 = pdos_diag_count(PDOS_DIAG_SEQ);
    pdos_custom_enter(t);
    pdos_custom_sync(&c, t, 1);
    CHECK(pdos_custom_phase() == PDOS_CU_WAIT && pdos_scene_is_ready(6u) && pdos_scene_is_ready(20u) &&
              saved_diff(shot) == 0 && !pdos_custom_pointer_hidden() && pdos_custom_box() == NULL && g_cqueries == 0,
          "CustomizeWorldDialog entered: rows 6 and 20 ready, page 0 kept, nothing read before dialog 143");
    /* R:01A8:0591..0619: the transition */
    pdos_custom_open(&c, t);
    CHECK(pdos_diag_count(PDOS_DIAG_SEQ) == seq0, "dialog 143 after the entry: no unexpected order");
    CHECK(pdos_custom_phase() == PDOS_CU_FADE && pdos_custom_pointer_hidden() && g_cqueries == 1 &&
              pdos_scene_is_ready(6u) && pdos_scene_is_ready(20u) && pdos_custom_box() == NULL &&
              g_clogs[CL_START] == 1,
          "Customize opened (R:01A8:0591): the transition, the pointer hidden, the core read, rows 6 and 20 ready");
    t = run_fade(t);
    CHECK(pdos_custom_phase() == PDOS_CU_ASK && pdos_custom_q() == 0 && !pdos_custom_pointer_hidden() &&
              g_cframe == 1u + pdos_fade_frames(PDOS_CUSTOM_FADE) && g_clogs[CL_PIC] == 1 && g_clogs[CL_POINTER] == 1,
          "the transition: the picture at frame %u (the session's first fade, M4: %u + 1), then the pointer",
          (unsigned)g_cframe, (unsigned)pdos_fade_frames(PDOS_CUSTOM_FADE));
    printf("Customize transition: fade(5) %u frames, the picture at frame %u\n",
           (unsigned)pdos_fade_frames(PDOS_CUSTOM_FADE), (unsigned)g_cframe);
    pdos_dac_load_m0(&want, pic);
    CHECK(memcmp(pdos_mn()->dac.v, want.v, sizeof want.v) == 0, "the DAC: CUSTOM.PIC's palette (R:1FA1:0220)");
    bad = 0;
    for (y = 0; y < H; y++) {
        for (x = 0; x < W; x++) {
            bad += p1(x, y) != pic->px[(size_t)y * W + (size_t)x];
        }
    }
    CHECK(bad == 0, "page 1: CUSTOM.PIC (%d pixels unlike)", bad);

    /* R:01A8:061D..064F: question 1 */
    b = pdos_custom_box();
    rm = pdos_custom_rows(&n);
    CHECK(b != NULL && b->x == PDOS_CUSTOM_X && b->y == PDOS_CUSTOM_Y0 && !b->framed && b->nitems == 3 &&
              b->nlines == b->first_item + 3 && b->sel == 1 && g_clogs[CL_BOX] == 1,
          "question 1 (R:0238:0008(text, 200, 1)): frameless, DOS's three items only (D5eR: no Cancel row), the "
          "highlight the core's 1");
    CHECK(rm != NULL && n == 3 && rm[0] == 0 && rm[1] == 1 && rm[2] == 2, "its row map: Region 0x323 + i");
    if (b == NULL || rm == NULL) {
        return;
    }
    d0 = 0;
    CHECK(pdos_menubox_row(b, b->x + 10, b->y + 4 + b->h * (b->first_item + 3) + b->h / 2, &d0) < 0,
          "D5eR: no row where ruling 5's Cancel row was (a release there is outside the box: the question asked "
          "again)");
    bs[0] = b;
    CHECK(outside_diff(bs, 1) == 0 && box_diff(b) > 0, "page 0: the picture, the box drawn over it");
    b0 = *b;
    g_cc.sel[0] = 2;
    pdos_custom_sync(&c, ++t, 0);
    CHECK(pdos_custom_box() != NULL && pdos_custom_box()->sel == 1 && g_clogs[CL_SEL] == 0,
          "between core points: the highlight stays");
    pdos_custom_sync(&c, ++t, 1);
    CHECK(pdos_custom_box() != NULL && pdos_custom_box()->sel == 2 && g_clogs[CL_SEL] == 1,
          "at a core point: the highlight follows the core's selection 2");
    b0.sel = 2;

    /* the view's next question (the adapter's PDOS_AV_CUSTOM) */
    d0 = box_diff(&b0);
    CHECK(pdos_custom_next(++t) == 1 && pdos_custom_q() == 1 && g_clogs[CL_NEXT] == 1 && g_clogs[CL_LEFT] == 0 &&
              g_clogs[CL_BOX] == 2 && pdos_custom_drawn(0),
          "the next question: question 1 stays as drawn (D5eR: no Cancel row to remove), question 2 drawn");
    b = pdos_custom_box();
    rm = pdos_custom_rows(&n);
    CHECK(b != NULL && rm != NULL && b->y == PDOS_CUSTOM_Y0 + PDOS_CUSTOM_DY && b->sel == 0 && n == 3 &&
              rm[0] == 4 && rm[2] == 6,
          "question 2 at (200, 51): the highlight 0, the row map 4 + i");
    if (b == NULL) {
        return;
    }
    d1 = box_diff(&b0);
    CHECK(d1 > 0 && d1 == d0 && pdos_custom_box_sel(0) == 2,
          "question 1's box unchanged, its highlight 2 kept (%d -> %d pixels over the picture)", d0, d1);
    b1 = *b;
    bs[0] = &b0;
    bs[1] = &b1;
    CHECK(outside_diff(bs, 2) == 0, "page 0: the picture outside the two boxes");

    /* D5eR item 2: the core's selections changed by Windows radio clicks in the answered group 0, the current group 1
       and group 3 (no box yet): the harness's check sees the two drawn boxes unlike the core until the next core
       point, where both follow; the view's question stays (a Windows click selects, it does not answer) */
    g_cc.sel[0] = 0;
    g_cc.sel[1] = 2;
    g_cc.sel[3] = 0;
    CHECK(pdos_custom_stale() == 2, "before the core point: two drawn boxes unlike the core's selections");
    pdos_custom_sync(&c, ++t, 0);
    CHECK(pdos_custom_box_sel(0) == 2 && pdos_custom_box_sel(1) == 0 && g_clogs[CL_SEL] == 1,
          "between core points: nothing read, nothing drawn");
    pdos_custom_sync(&c, ++t, 1);
    CHECK(pdos_custom_box_sel(0) == 0 && pdos_custom_box_sel(1) == 2 && pdos_custom_box_sel(3) == -1 &&
              pdos_custom_q() == 1 && pdos_custom_stale() == 0 && g_clogs[CL_SEL] == 3 && g_clogs[CL_NEXT] == 1,
          "at the core point: the answered box and the current one show the core's 0 and 2, question 2 still asked");
    b0.sel = 0;
    b1.sel = 2;

    /* SCENES 10.3: the help screen for the core's dialog 135 */
    save0(shot);
    help_event(OBS_DLG_CREATE, 0x0410u, ++t);
    CHECK(pdos_setup_is_dialog(0x0410u), "the core's dialog 135 during the view: the owner's");
    pdos_custom_sync(&c, ++t, 1);
    txt = pdos_custom_help_text();
    CHECK(pdos_custom_phase() == PDOS_CU_HELP && g_clogs[CL_HELP] == 1 && g_clogs[CL_NONE] == 0 &&
              pdos_custom_help_wnd() == 0x0410u && pdos_custom_pointer_hidden() && pdos_custom_box() == NULL &&
              txt[0] != 0u,
          "question 2's help (O4:0000): HELP.TXT's section found, the pointer hidden");
    CHECK(count_colour(0, 0, W, PDOS_CUSTOM_HELP_TEXT_Y, PDOS_CUSTOM_HELP_SCREEN) == W * PDOS_CUSTOM_HELP_TEXT_Y &&
              count_colour(0, 0, W, H, PDOS_CUSTOM_HELP_COLOUR) > 0 &&
              count_colour(0, PDOS_CUSTOM_HELP_NAME_Y, W, H - PDOS_CUSTOM_HELP_NAME_Y, 0u) > 0,
          "the help screen: colour 2, the text in colour 15 from (32, 32), the name in colour 0 at y 192 (%u bytes)",
          (unsigned)strlen((const char *)txt));
    pdos_custom_sync(&c, ++t, 1);
    CHECK(pdos_custom_phase() == PDOS_CU_HELP && g_clogs[CL_HELP] == 1, "drawn once while the dialog stays open");
    help_event(OBS_WND_DESTROY, 0x0410u, ++t);
    pdos_custom_sync(&c, ++t, 1);
    CHECK(pdos_custom_phase() == PDOS_CU_ASK && pdos_custom_q() == 1 && g_clogs[CL_HEND] == 1 &&
              saved_diff(shot) == 0 && pdos_custom_box() != NULL && !pdos_custom_pointer_hidden() &&
              !pdos_setup_is_dialog(0x0410u),
          "the dialog closed: the screen restored (O4:009B), question 2 asked again");

    /* the fourth question; its help asks the third again (R:01A8:078C: jmp 072F) */
    (void)pdos_custom_next(++t);
    (void)pdos_custom_next(++t);
    b = pdos_custom_box();
    rm = pdos_custom_rows(&n);
    CHECK(pdos_custom_q() == 3 && b != NULL && rm != NULL && b->y == PDOS_CUSTOM_Y0 + 3 * PDOS_CUSTOM_DY &&
              b->nlines == 4 && n == 3 && rm[0] == 12 && b->sel == 0 && pdos_custom_stale() == 0,
          "the fourth question at (200, 151): its four lines, the row map 12 + i, the highlight the core's 0 (D5eR: "
          "chosen by the Windows click before the box was drawn)");
    help_event(OBS_DLG_CREATE, 0x0411u, ++t);
    pdos_custom_sync(&c, ++t, 1);
    CHECK(pdos_custom_phase() == PDOS_CU_HELP && g_clogs[CL_HELP] == 2, "the fourth question's help");
    help_event(OBS_WND_DESTROY, 0x0411u, ++t);
    pdos_custom_sync(&c, ++t, 1);
    rm = pdos_custom_rows(&n);
    CHECK(pdos_custom_phase() == PDOS_CU_ASK && pdos_custom_q() == 2 && rm != NULL && rm[0] == 8 &&
              pdos_custom_drawn(3),
          "after it the third question is asked again (the DOS listing's jmp 072F)");

    /* dialog 143 closed, then the core's next scene */
    c.dlg_custom = 0u;
    pdos_custom_sync(&c, ++t, 1);
    CHECK(pdos_custom_phase() == PDOS_CU_DONE && g_clogs[CL_END] == 1 && pdos_custom_box() == NULL &&
              pdos_scene_is_ready(6u) && pdos_custom_next(++t) == 0,
          "dialog 143 closed (R:01A8:078E): the view done, its screen kept for the core's next scene");
    c.scene = PDOS_CS_BIRTH;
    pdos_custom_sync(&c, ++t, 1);
    CHECK(pdos_custom_phase() == PDOS_CU_NONE && !pdos_scene_is_ready(6u) && !pdos_scene_is_ready(20u) &&
              pdos_custom_q() == -1,
          "the core's next scene: the view ends, rows 6 and 20 not ready");

    /* the session's second transition; the core unread */
    g_cc_ok = 0;
    seq0 = pdos_diag_count(PDOS_DIAG_SEQ);
    c.scene = PDOS_CS_CUSTOM;
    c.dlg_custom = 0x0401u;
    pdos_custom_open(&c, t);
    t = run_fade(t);
    b = pdos_custom_box();
    CHECK(pdos_diag_count(PDOS_DIAG_SEQ) == seq0 + 1u && g_cframe == pdos_fade_frames(PDOS_CUSTOM_FADE) &&
              b != NULL && b->sel == -1 && b->nitems == 3 && pdos_custom_stale() == 0,
          "a second transition: the picture at frame %u (M4: no extra frame); the core unread: no highlight (and "
          "nothing to check), no Cancel row", (unsigned)g_cframe);
    c.scene = PDOS_CS_BIRTH;
    pdos_custom_sync(&c, ++t, 1);

    /* a help request during the transition; then a scene change during one */
    g_cc_ok = 1;
    c.scene = PDOS_CS_CUSTOM;
    c.dlg_custom = 0x0400u;
    pdos_custom_open(&c, t);
    pdos_custom_run(t + 50000u);
    help_event(OBS_DLG_CREATE, 0x0412u, t + 60000u);
    pdos_custom_sync(&c, t + 70000u, 1);
    CHECK(pdos_custom_phase() == PDOS_CU_HELP && pdos_custom_drawn(0) && pdos_custom_help_wnd() == 0x0412u,
          "a help request during the transition: the transition ends at once, then the help screen");
    help_event(OBS_WND_DESTROY, 0x0412u, t + 80000u);
    c.scene = PDOS_CS_BIRTH;
    pdos_custom_sync(&c, t + 90000u, 1);
    t += 100000u;
    pdos_fill_rect(pdos_mn()->cur, 0, 0, W, H, 9u);
    c.scene = PDOS_CS_CUSTOM;
    pdos_custom_open(&c, t);
    pdos_custom_run(t + 50000u);
    CHECK(pdos_custom_phase() == PDOS_CU_FADE, "a transition running");
    c.scene = PDOS_CS_BIRTH;
    pdos_custom_sync(&c, t + 60000u, 1);
    bs[0] = NULL;
    CHECK(pdos_custom_phase() == PDOS_CU_NONE && outside_diff(bs, 0) == 0 && !pdos_custom_pointer_hidden(),
          "the core's next scene during the transition: its tail at once (the picture on page 0), the view ends");
    pdos_custom_set_query(NULL);
    pdos_custom_set_log(NULL, NULL);
    pdos_custom_reset(&ses);
    pdos_setup_reset();
}

/* the help screen on the PC-98 driver's 640 x 400 page: every pixel back after it */
static void test_custom_help98(void)
{
    static uint8_t shot[640u * 400u];
    static PdosTlSession ses;
    PdosSurf *s;
    PdosCore c;
    uint64_t t = 1000000u;
    int changed = 0;
    int y;
    int same = 1;
    pdos_compose_reset();
    pdos_setup_reset();
    pdos_mach_set_p98(pdos_mn(), 1);
    pdos_tl_session_init(&ses);
    pdos_custom_set_query(on_cquery);
    pdos_custom_reset(&ses);
    memset(&c, 0, sizeof c);
    c.scene = PDOS_CS_CUSTOM;
    c.dlg_custom = 0x0400u;
    memset(&g_cc, 0, sizeof g_cc);
    g_cc_ok = 1;
    pdos_custom_enter(t);
    pdos_custom_sync(&c, t, 1);
    pdos_custom_open(&c, t);
    t = run_fade(t);
    s = &pdos_mn()->page[0];
    CHECK(pdos_custom_phase() == PDOS_CU_ASK && s->w == 640 && s->h == 400, "PC-98 Customize: question 1 on 640 x 400");
    for (y = 0; y < 400; y++) {
        memcpy(shot + (size_t)y * 640u, s->px + (size_t)y * (size_t)s->stride, 640u);
    }
    help_event(OBS_DLG_CREATE, 0x0410u, ++t);
    pdos_custom_sync(&c, ++t, 1);
    CHECK(pdos_custom_phase() == PDOS_CU_HELP, "PC-98 Customize: the help screen");
    for (y = 200; y < 400; y++) {
        changed |= memcmp(shot + (size_t)y * 640u, s->px + (size_t)y * (size_t)s->stride, 640u) != 0;
    }
    help_event(OBS_WND_DESTROY, 0x0410u, ++t);
    pdos_custom_sync(&c, ++t, 1);
    for (y = 0; y < 400; y++) {
        same &= memcmp(shot + (size_t)y * 640u, s->px + (size_t)y * (size_t)s->stride, 640u) == 0;
    }
    CHECK(changed && same, "PC-98 Customize: the help covers the page's lower half and the whole page comes back");
    pdos_custom_set_query(NULL);
    pdos_custom_reset(&ses);
    pdos_setup_reset();
    pdos_mach_set_p98(pdos_mn(), 0);
}

/* ---- the shadow owner "setup" -------------------------------------------------------------------------------- */
static int q_dc(uint16_t hdc, uint8_t *kind, uint16_t *key)
{
    (void)hdc;
    (void)kind;
    (void)key;
    return 0;
}

static int q_wnd(uint16_t hwnd, int32_t *w, int32_t *h)
{
    if (hwnd != 0x0300u && hwnd != 0x0301u && hwnd != 0x0305u && hwnd != 0x0306u) {   /* D5f: 0x0305, 0x0306 */
        return 0;
    }
    *w = 640;
    *h = 480;
    return 1;
}

static uint32_t q_read(uint32_t vptr, void *dst, uint32_t n)
{
    (void)vptr;
    (void)dst;
    (void)n;
    return 0u;
}

static int q_place(uint16_t hwnd, int32_t *dx, int32_t *dy)
{
    (void)hwnd;
    *dx = 0;
    *dy = 0;
    return 1;
}

static const PdosShadowQ g_sq = {q_dc, q_wnd, q_read, q_place};

static void feed(const ObsEvent *e)
{
    pdos_setup_on_event(e);
    pdos_shadow_on_event(e);
}

static void dialog(uint16_t hwnd, uint16_t tmpl)
{
    ObsEvent e = pdos_mkevent(OBS_WND_CREATE, hwnd, ++g_t);
    feed(&e);
    e = pdos_mkevent(OBS_DLG_CREATE, hwnd, ++g_t);
    e.u.create.tmpl = tmpl;
    feed(&e);
}

static void fill_win(uint16_t hwnd)
{
    ObsDraw d;
    ObsEvent e = pdos_mkevent(OBS_DRAW, hwnd, ++g_t);
    memset(&d, 0, sizeof d);
    d.op = OBS_OP_FILLRECT;
    d.rect.r = 40;
    d.rect.b = 30;
    d.changed = d.rect;
    d.screen = 1u;
    e.u.draw = &d;
    feed(&e);
}

/* ---- extension D5f: the Hall of Fame (pdos_scn_fame.h; SCENES 7.5) --------------------------------------------- */
static PdosFameEntry g_fame[PDOS_FAME_ENTRIES];
static int g_fame_ok = 1;

static int fame_q(PdosFameEntry out[PDOS_FAME_ENTRIES])
{
    memcpy(out, g_fame, sizeof g_fame);
    return g_fame_ok;
}

static uint32_t tlen(int table, int i)
{
    uint32_t n = 0u;
    (void)pdos_table_str(table, (uint32_t)i, &n);
    return n;
}

static PdosFameEntry fame_entry(int16_t score, int16_t diff, int16_t year, int16_t pop, const char *ldr,
                                const char *civ)
{
    PdosFameEntry e;
    memset(&e, 0, sizeof e);
    e.score = score;
    e.difficulty = diff;
    e.year = year;
    e.population = pop;
    memcpy(e.leader, ldr, strlen(ldr) < PDOS_FAME_NAME ? strlen(ldr) : PDOS_FAME_NAME);
    memcpy(e.civ, civ, strlen(civ) < PDOS_FAME_NAME ? strlen(civ) : PDOS_FAME_NAME);
    return e;
}

static int at(const uint8_t *buf, size_t off, const char *s)
{
    return memcmp(buf + off, s, strlen(s)) == 0;
}

/* pixels other than colour c in rows y0..y1 of page 0 */
static int not_colour(const PdosMach *m, int y0, int y1, uint8_t c)
{
    int n = 0;
    int x;
    int y;
    for (y = y0; y <= y1; y++) {
        for (x = 0; x < PDOS_SCR_W; x++) {
            n += pdos_get_pixel(&m->page[0], (int16_t)x, (int16_t)y) != c;
        }
    }
    return n;
}

static void test_fame(void)
{
    PdosMach *m = pdos_mn();
    PdosPort *p = m->cur;
    uint8_t buf[PDOS_FAME_TEXT];
    size_t n;
    size_t want;
    size_t o;
    uint32_t d0;
    uint32_t dt;
    int32_t wfull;
    ObsEvent e;
    const uint32_t ldot = tlen(PDOS_T_FAME_TEXT, PDOS_FT_DOT), lcomma = tlen(PDOS_T_FAME_TEXT, PDOS_FT_COMMA);
    const uint32_t lof = tlen(PDOS_T_FAME_TEXT, PDOS_FT_OF), lto = tlen(PDOS_T_FAME_TEXT, PDOS_FT_TO);
    const uint32_t lbc = tlen(PDOS_T_FAME_TEXT, PDOS_FT_BC), lad = tlen(PDOS_T_FAME_TEXT, PDOS_FT_AD);
    const uint32_t lpop = tlen(PDOS_T_FAME_TEXT, PDOS_FT_POP), lscore = tlen(PDOS_T_FAME_TEXT, PDOS_FT_SCORE);
    const uint32_t lrate = tlen(PDOS_T_FAME_TEXT, PDOS_FT_RATING), lpct = tlen(PDOS_T_FAME_TEXT, PDOS_FT_PERCENT);
    const uint32_t lp0 = tlen(PDOS_T_FAME_POP, 0), lp1 = tlen(PDOS_T_FAME_POP, 1), lp2 = tlen(PDOS_T_FAME_POP, 2);
    CHECK(ldot > 0u && lcomma > 0u && lof > 0u && lto > 0u && lbc > 0u && lad > 0u && lpop > 0u && lscore > 0u &&
              lrate > 0u && lpct > 0u && lp0 > 0u && lp1 > 0u && lp2 > 0u &&
              tlen(PDOS_T_FAME_TEXT, PDOS_FT_TITLE) > 0u && tlen(PDOS_T_FAME_TEXT, PDOS_FT_HEADING) > 0u &&
              tlen(PDOS_T_FAME_TEXT, PDOS_FT_EMPTY) > 0u && tlen(PDOS_T_FAME_RANKS, 4) > 0u &&
              tlen(PDOS_T_FAME_TEXT, PDOS_FT_LEVEL + 4) > 0u,
          "D5f: FAME_TEXT's 18 strings, FAME_RANKS' 5 and FAME_POP's 3 in the store");
    g_fame[0] = fame_entry(300, 2, -1000, 1234, "Ldr", "Plr");
    g_fame[1] = fame_entry(0, 1, 100, 10, "Unused", "Unused");
    g_fame[2] = fame_entry(50, 0, 1850, 5, "A", "B");
    g_fame[3] = fame_entry(20, 4, 1990, 400, "WWWWWWWWWWWWWWWWWWWW", "WWWWWWWWWWWWWWWWWWWW");
    g_fame[4] = fame_entry(10000, 4, 0, 105, "C", "D");
    g_fame[5] = fame_entry(999, 9, -1, 0, "E", "F");
    /* line 1 of entry 1 (O3:0220..037C) */
    n = pdos_fame_line(p, &g_fame[0], 1, 0, buf, sizeof buf);
    want = 1u + ldot + 3u + lcomma + tlen(PDOS_T_FAME_RANKS, 2) + lof + 3u + lto + 4u + lbc;
    o = 1u + ldot;
    CHECK(n == want && buf[0] == '1' && at(buf, o, "Ldr") && at(buf, o + 3u + lcomma + tlen(PDOS_T_FAME_RANKS, 2) + lof,
                                                                "Plr") &&
              at(buf, n - lbc - 4u, "1000"),
          "D5f: the first line: rank, the leader, the title of difficulty 2, the civilization, |year| and BC (%u, want %u)",
          (unsigned)n, (unsigned)want);
    n = pdos_fame_line(p, &g_fame[0], 1, 1, buf, sizeof buf);
    want = lpop + 2u + lp0 + 2u + lp2 + lscore + 3u + tlen(PDOS_T_FAME_TEXT, PDOS_FT_LEVEL + 2);
    CHECK(n == want && at(buf, lpop, "12") && at(buf, lpop + 2u + lp0, "34") &&
              at(buf, lpop + 2u + lp0 + 2u + lp2 + lscore, "300"),
          "D5f: the second line: the population 1234 as 12 , 34 and the tail (R:1DC4:0337), the score, the level (%u, "
          "want %u)", (unsigned)n, (unsigned)want);
    n = pdos_fame_line(p, &g_fame[0], 1, 2, buf, sizeof buf);
    CHECK(n == lrate + 2u + lpct && at(buf, lrate, "18"), "D5f: the rating (2 + 1) * 300 / 50 = 18 (%u)", (unsigned)n);
    n = pdos_fame_line(p, &g_fame[1], 2, 0, buf, sizeof buf);
    CHECK(n == tlen(PDOS_T_FAME_TEXT, PDOS_FT_EMPTY) && pdos_fame_line(p, &g_fame[1], 2, 1, buf, sizeof buf) == 0u,
          "D5f: a score of 0: the empty entry's one line (O3:01EF)");
    n = pdos_fame_line(p, &g_fame[2], 3, 0, buf, sizeof buf);
    CHECK(at(buf, n - lad - 4u, "1850") && buf[0] == '3', "D5f: a year of 0 or more: AD");
    n = pdos_fame_line(p, &g_fame[2], 3, 1, buf, sizeof buf);
    CHECK(n == lpop + 1u + lp2 + lscore + 2u + tlen(PDOS_T_FAME_TEXT, PDOS_FT_LEVEL) && at(buf, lpop, "5"),
          "D5f: a population below 100: its digits and the tail only");
    n = pdos_fame_line(p, &g_fame[2], 3, 2, buf, sizeof buf);
    CHECK(n == lrate + 1u + lpct && at(buf, lrate, "1"), "D5f: the rating (0 + 1) * 50 / 50 = 1");
    n = pdos_fame_line(p, &g_fame[4], 5, 1, buf, sizeof buf);
    CHECK(at(buf, lpop, "1") && at(buf, lpop + 1u + lp0 + lp1, "5") &&
              n == lpop + 1u + lp0 + lp1 + 1u + lp2 + lscore + 5u + tlen(PDOS_T_FAME_TEXT, PDOS_FT_LEVEL + 4),
          "D5f: a population of 105: the 0 before a remainder below 10 (R:1DC4:0380)");
    n = pdos_fame_line(p, &g_fame[4], 5, 2, buf, sizeof buf);
    CHECK(n == lrate + 4u + lpct && at(buf, lrate, "-310"),
          "D5f: the rating's 16-bit product: 5 * 10000 = -15536, / 50 = -310 (O3:046E..0477)");
    d0 = pdos_diag_count(PDOS_DIAG_TABLE);
    n = pdos_fame_line(p, &g_fame[5], 6, 0, buf, sizeof buf);
    dt = pdos_diag_count(PDOS_DIAG_TABLE) - d0;
    CHECK(n == 1u + ldot + 1u + lcomma + lof + 1u + lto + 1u + lbc && dt == 1u,
          "D5f: a difficulty out of 0..4: no title (counted: DOS indexes past the table) (%u, %u)", (unsigned)n,
          (unsigned)dt);
    n = pdos_fame_line(p, &g_fame[5], 6, 1, buf, sizeof buf);
    CHECK(n == lpop + 1u + lp2 + lscore + 3u, "D5f: and no level after the score");
    /* the width limit (O3:0357..036A): the full line measured without a port, then cut with it */
    n = pdos_fame_line(NULL, &g_fame[3], 4, 0, buf, sizeof buf);
    wfull = pdos_text_width(p, buf);
    want = 1u + ldot + PDOS_FAME_NAME + lcomma + tlen(PDOS_T_FAME_RANKS, 4) + lof + PDOS_FAME_NAME;
    CHECK(n == want + lto + 4u + lad && wfull + PDOS_FAME_X >= PDOS_FAME_WIDTH,
          "D5f: 16-character names (the DOS records' 16 bytes); the full line reaches x 320 (%d)", (int)wfull);
    n = pdos_fame_line(p, &g_fame[3], 4, 0, buf, sizeof buf);
    CHECK(n == want && buf[n] == 0u, "D5f: so the line ends after the civilization's name (%u, want %u)", (unsigned)n,
          (unsigned)want);
    n = pdos_fame_line(p, &g_fame[2], 3, 0, buf, sizeof buf);
    CHECK(pdos_text_width(p, buf) + PDOS_FAME_X < PDOS_FAME_WIDTH && at(buf, n - lad - 4u, "1850"),
          "D5f: a short line keeps its year");
    /* the screen (O3:00D7) */
    pdos_fame_draw(p, g_fame, -1);
    CHECK(pdos_get_pixel(&m->page[0], 0, 0) == PDOS_FAME_SCREEN && pdos_get_pixel(&m->page[0], 319, 199) == 15,
          "D5f: the screen filled with colour 15");
    CHECK(pdos_get_pixel(&m->page[0], 80, 32) == 14 && pdos_get_pixel(&m->page[0], 240, 32) == 14 &&
              pdos_get_pixel(&m->page[0], 160, 32) == 14 && pdos_get_pixel(&m->page[0], 79, 32) == 15 &&
              pdos_get_pixel(&m->page[0], 241, 32) == 15,
          "D5f: the rule (80, 32)..(240, 32) in colour 14");
    CHECK(not_colour(m, 14, 30, 15) > 0 && not_colour(m, 40, 47, 15) > 0, "D5f: the headings and the first line drawn");
    CHECK(not_colour(m, 40 + 5 * PDOS_FAME_DY, 199, 15) == 0 && not_colour(m, 38, 39, 15) == 0,
          "D5f: five entries (the sixth only for slot 5); no highlight without a slot");
    pdos_fame_draw(p, g_fame, 0);
    CHECK(pdos_get_pixel(&m->page[0], 4, 38) == 14 && pdos_get_pixel(&m->page[0], 299, 38) == 14 &&
              pdos_get_pixel(&m->page[0], 3, 38) == 15 && pdos_get_pixel(&m->page[0], 300, 38) == 15 &&
              pdos_get_pixel(&m->page[0], 4, 63) == 14 && pdos_get_pixel(&m->page[0], 4, 64) == 15,
          "D5f: slot 0: its entry recoloured 15 -> 14 over (4, 38, 296, 26) (O3:04C6)");
    pdos_fame_draw(p, g_fame, 5);
    CHECK(pdos_get_pixel(&m->page[0], 4, 40 + 4 * PDOS_FAME_DY - 2) == 14 && pdos_get_pixel(&m->page[0], 4, 38) == 15 &&
              not_colour(m, 40 + 5 * PDOS_FAME_DY, 199, 15) == 0,
          "D5f: slot 5: entry 4 left out, entry 5 in its place with the highlight (O3:0151..015B)");
    /* the view */
    pdos_fame_set_query(fame_q);
    pdos_fame_reset();
    pdos_fame_open(-1, 1, 1000u);
    CHECK(pdos_fame_shown() && pdos_fame_title() && pdos_fame_slot() == -1 && pdos_fame_pointer_hidden() &&
              pdos_fame_entries()[0].score == 300 && pdos_get_pixel(&m->page[0], 4, 38) == 15 &&
              pdos_get_pixel(&m->page[0], 80, 32) == 14,
          "D5f: ShowHallOfFame from the title: the core's entries read, the screen drawn on page 0, the pointer hidden");
    e = pdos_mkevent(OBS_DLG_CREATE, 0x0390u, ++g_t);
    e.u.create.tmpl = 148u;
    pdos_fame_on_event(&e);
    CHECK(pdos_fame_wnd() == 0x0390u, "D5f: its dialog 148 is the view's window");
    e = pdos_mkevent(OBS_WND_DESTROY, 0x0390u, ++g_t);
    pdos_fame_on_event(&e);
    CHECK(pdos_fame_wnd() == 0u, "D5f: forgotten at its destruction");
    pdos_fame_close(2000u);
    CHECK(!pdos_fame_shown() && !pdos_fame_pointer_hidden() && pdos_get_pixel(&m->page[0], 80, 32) == 14,
          "D5f: the exit: the view ends, the screen stays");
    pdos_fame_open(2, 0, 3000u);
    CHECK(pdos_fame_shown() && !pdos_fame_title() && !pdos_fame_pointer_hidden() &&
              pdos_get_pixel(&m->page[0], 4, 40 + 2 * PDOS_FAME_DY - 2) == 14,
          "D5f: at the end of a game (row 105): the slot's entry highlighted, the pointer left as it is");
    pdos_fame_close(4000u);
    g_fame_ok = 0;
    d0 = pdos_diag_count(PDOS_DIAG_SEQ);
    pdos_fame_open(-1, 1, 5000u);
    CHECK(pdos_diag_count(PDOS_DIAG_SEQ) == d0 + 1u && pdos_fame_entries()[0].score == 0 &&
              not_colour(m, 40 + 8, 40 + 5 * PDOS_FAME_DY, 15) > 0,
          "D5f: the core's entries unread: five empty rows, counted");
    pdos_fame_close(6000u);
    g_fame_ok = 1;
    pdos_fame_set_query(NULL);
    pdos_fame_reset();
}

/* ---- OPT-GFX-PC98-06: the PC-98 driver's Hall of Fame (OVL05 1000:00EA; docs/pc98-graphics-record.md 4.19) ---- */
static PdosMach g_f98;

/* pixels of colour c in [x0, x1) x [y0, y1) of page 0 (PC-98 pixels) */
static int count98(const PdosSurf *s, int x0, int y0, int x1, int y1, uint8_t c)
{
    int n = 0;
    int x;
    int y;
    for (y = y0; y < y1; y++) {
        for (x = x0; x < x1; x++) {
            n += s->px[(size_t)y * (size_t)s->w + (size_t)x] == c;
        }
    }
    return n;
}

static uint8_t px98(const PdosSurf *s, int x, int y)
{
    return s->px[(size_t)y * (size_t)s->w + (size_t)x];
}

static void test_fame98(void)
{
    PdosSurf *s;
    PdosPort *p;
    int x;
    int first = -1;
    pdos_mach_init(&g_f98);
    pdos_mach_set_p98(&g_f98, 1);
    s = &g_f98.page[0];
    p = pdos_mach_port(&g_f98, 0);
    g_fame[0] = fame_entry(300, 2, -1000, 1234, "Ldr", "Plr");
    g_fame[1] = fame_entry(0, 1, 100, 10, "Unused", "Unused");
    g_fame[2] = fame_entry(50, 0, 1850, 5, "A", "B");
    pdos_fame_draw98(p, g_fame, -1, 0);
    CHECK(s->w == 640 && s->h == 400 && px98(s, 5, 5) == 2u && px98(s, 639, 399) == 2u,
          "PC-98 HoF: the screen filled in [C330] (play: 2) over 640 x 400 (1000:0107)");
    CHECK(px98(s, 160, 64) == 14u && px98(s, 480, 64) == 14u && px98(s, 159, 64) != 14u && px98(s, 481, 64) != 14u &&
              px98(s, 300, 63) != 14u && px98(s, 300, 65) != 14u,
          "PC-98 HoF: the rule (160, 64)..(480, 64) in 14, one PC-98 pixel high (1000:0153)");
    CHECK(count98(s, 0, 32, 640, 64, 0u) > 0 && count98(s, 0, 32, 640, 64, 14u) == 0,
          "PC-98 HoF: the headings in [BBF0] (play: 0) at y 32 and 48 (1000:011F, 0137)");
    for (x = 0; x < 640 && first < 0; x++) {
        if (count98(s, x, 80, x + 1, 96, 0u) > 0) {
            first = x;
        }
    }
    CHECK(first >= 8 && first < 16, "PC-98 HoF: entry 1's first line from x 8 (1000:0429) (%d)", first);
    CHECK(count98(s, 0, 96, 640, 112, 7u) > 0 && count98(s, 0, 112, 640, 128, 12u) > 0 &&
              count98(s, 0, 96, 0x20, 112, 7u) == 0 && count98(s, 0, 112, 0x14, 128, 12u) == 0,
          "PC-98 HoF: its second line in 7 from x 20h at y 60h, its third in 12 from x 14h at y 70h (1000:04E6, 055F)");
    CHECK(count98(s, 0, 0x84, 640, 0x84 + 16, 0u) > 0 && count98(s, 0, 0xB8, 640, 0xB8 + 16, 0u) > 0 &&
              count98(s, 0, 0x84 + 16, 640, 0xB8, 0u) == 0,
          "PC-98 HoF: entry 2 at y 84h (+10h, +10h, +14h), empty, then entry 3 at y B8h (+34h: 1000:023A)");
    CHECK(count98(s, 0, 0, 640, 400, 15u) == 0 && count98(s, 0, 0, 640, 400, 14u) == 321,
          "PC-98 HoF: nothing in 15 or 14 but the rule");
    pdos_fame_draw98(p, g_fame, 0, 1);
    CHECK(px98(s, 5, 5) == 10u && count98(s, 0, 32, 640, 64, 3u) > 0 && count98(s, 0, 0, 640, 400, 14u) == 321 &&
              count98(s, 0, 0, 640, 400, 15u) == 0,
          "PC-98 HoF from the title: [C330] 10, headings 3; slot 0's recolour (0, 28, 250h, 34h, 15 -> 14) finds no "
          "15 on the PC-98 screen (1000:059C: changes nothing)");
    pdos_fame_set_query(fame_q);
    pdos_fame_reset();
    pdos_mach_set_p98(pdos_mn(), 1);
    pdos_fame_open(-1, 1, 7000u);
    CHECK(pdos_fame_shown() && pdos_mn()->page[0].w == 640 && px98(&pdos_mn()->page[0], 5, 5) == 10u &&
              px98(&pdos_mn()->page[0], 160, 64) == 14u,
          "PC-98 HoF view: ShowHallOfFame draws the PC-98 screen on the driver's page 0");
    pdos_fame_close(8000u);
    pdos_mach_set_p98(pdos_mn(), 0);
    CHECK(pdos_mn()->page[0].w == PDOS_SCR_W && pdos_mn()->port[0].k == 1u, "PC-98 off: DOS's pages again");
    pdos_fame_set_query(NULL);
    pdos_fame_reset();
    pdos_mach_free(&g_f98);
}

static uint16_t g_row7;
static uint16_t row_fn(void)
{
    return g_row7;
}

static void test_owner(void)
{
    PdosShadow *s;
    uint32_t u0;
    ObsEvent e;
    pdos_shadow_reset();
    pdos_shadow_set_query(&g_sq);
    pdos_setup_reset();
    u0 = pdos_shadow_unexplained();
    dialog(0x0300u, 144u);
    CHECK(pdos_setup_is_dialog(0x0300u) && !pdos_setup_is_dialog(0x0301u), "dialog 144 known to the owner");
    dialog(0x0302u, 151u);
    fill_win(0x0302u);
    CHECK(pdos_setup_is_dialog(0x0302u) && pdos_shadow_unexplained() == u0,
          "dialog 151 (extension D5d) the owner's too, its drawing explained");
    dialog(0x0303u, 143u);
    fill_win(0x0303u);
    CHECK(pdos_setup_is_dialog(0x0303u) && pdos_shadow_unexplained() == u0,
          "dialog 143 (extension D5e) the owner's too, its drawing explained");
    dialog(0x0304u, 135u);
    CHECK(!pdos_setup_is_dialog(0x0304u), "dialog 135 outside the Customize view: not the owner's");
    fill_win(0x0300u);
    s = pdos_shadow_find(PDOS_SK_WINDOW, 0x0300u, PDOS_RS_DOS);
    CHECK(s != NULL && pdos_shadow_ctx(s) != NULL && pdos_shadow_unexplained() == u0,
          "its window: claimed by the owner, the core's drawing explained");
    CHECK(pdos_shadow_n_attached() != s || s == NULL, "and never page 0's");
    /* extension D5f: dialog 148 is the owner's only as the DOS view's picture window */
    dialog(0x0305u, 148u);
    fill_win(0x0305u);
    CHECK(pdos_shadow_unexplained() == u0 + 1u, "D5f: a dialog 148 outside the views: not the owner's (unexplained %u, "
          "movie %d, fame %u)", (unsigned)(pdos_shadow_unexplained() - u0), pdos_seq_movie_opening(), pdos_fame_wnd());
    u0 = pdos_shadow_unexplained();
    pdos_fame_set_query(fame_q);
    pdos_fame_open(-1, 1, ++g_t);
    {
        ObsEvent f = pdos_mkevent(OBS_WND_CREATE, 0x0306u, ++g_t);
        pdos_fame_on_event(&f);
        feed(&f);
        f = pdos_mkevent(OBS_DLG_CREATE, 0x0306u, ++g_t);
        f.u.create.tmpl = 148u;
        pdos_fame_on_event(&f);
        feed(&f);
    }
    fill_win(0x0306u);
    s = pdos_shadow_find(PDOS_SK_WINDOW, 0x0306u, PDOS_RS_DOS);
    CHECK(s != NULL && pdos_shadow_ctx(s) != NULL && pdos_shadow_unexplained() == u0,
          "D5f: ShowHallOfFame's dialog 148 the owner's, its drawing explained");
    pdos_fame_close(++g_t);
    pdos_fame_set_query(NULL);
    /* extension D5f (ruling 8): the counters by scene row */
    pdos_diag_reset();
    g_row7 = 7u;
    pdos_diag_set_row_fn(row_fn);
    fill_win(0x0305u);
    g_row7 = 9u;
    fill_win(0x0305u);
    fill_win(0x0305u);
    {
        uint32_t c7[PDOS_DR_COUNT];
        uint32_t c9[PDOS_DR_COUNT];
        uint16_t r7 = pdos_diag_row_at(0, c7);
        uint16_t r9 = pdos_diag_row_at(1, c9);
        CHECK(pdos_diag_rows() == 2 && r7 == 7u && c7[PDOS_DR_UNEXPLAINED] == 1u && r9 == 9u &&
                  c9[PDOS_DR_UNEXPLAINED] == 2u && c9[PDOS_DR_W_OVER_N] == 0u &&
                  pdos_diag_count(PDOS_DIAG_UNEXPLAINED) == 3u,
              "D5f: each unexplained event also counted for the row the row function names (%d rows: %u %u, %u %u)",
              pdos_diag_rows(), (unsigned)r7, (unsigned)c7[PDOS_DR_UNEXPLAINED], (unsigned)r9,
              (unsigned)c9[PDOS_DR_UNEXPLAINED]);
        /* D6b's two counters by row as well (D5f's decision-8 table covers all five) */
        pdos_diag_note(PDOS_DIAG_COLOUR_NEAREST);
        pdos_diag_note(PDOS_DIAG_PROV_UNKNOWN);
        pdos_diag_note(PDOS_DIAG_PROV_UNKNOWN);
        r9 = pdos_diag_row_at(1, c9);
        CHECK(r9 == 9u && c9[PDOS_DR_COLOUR_NEAREST] == 1u && c9[PDOS_DR_PROV_UNKNOWN] == 2u &&
                  strcmp(pdos_diag_row_name(PDOS_DR_COLOUR_NEAREST), "colour_nearest") == 0 &&
                  strcmp(pdos_diag_row_name(PDOS_DR_PROV_UNKNOWN), "prov_unknown") == 0,
              "D5f with D6b: colour_nearest and prov_unknown counted for the row too (%u, %u)",
              (unsigned)c9[PDOS_DR_COLOUR_NEAREST], (unsigned)c9[PDOS_DR_PROV_UNKNOWN]);
    }
    pdos_diag_set_row_fn(NULL);
    pdos_diag_reset();
    CHECK(pdos_diag_rows() == 0, "D5f: the rows cleared with the counters");
    u0 = pdos_shadow_unexplained();
    dialog(0x0301u, 139u);
    fill_win(0x0301u);
    CHECK(!pdos_setup_is_dialog(0x0301u) &&
              pdos_shadow_unexplained() == u0 + (pdos_shadow_logical_template(139u) ? 1u : 0u),
          "another logical dialog is not the owner's (the default: unexplained)");
    e = pdos_mkevent(OBS_WND_DESTROY, 0x0300u, ++g_t);
    feed(&e);
    CHECK(!pdos_setup_is_dialog(0x0300u) && pdos_shadow_find(PDOS_SK_WINDOW, 0x0300u, PDOS_RS_DOS) == NULL,
          "destroyed: forgotten");
    pdos_shadow_set_query(NULL);
    pdos_shadow_reset();
    pdos_setup_reset();
}

int main(int argc, char **argv)
{
    long live0;
    char dos[1100];
    char full[1100];
    if (argc < 3) {
        printf("usage: test_pdos_setup <gamedata> <outdir>\n");
        return 2;
    }
    snprintf(dos, sizeof dos, "%s\\..\\dosdata", argv[1]);
    if (_fullpath(full, dos, sizeof full) != NULL) {
        snprintf(dos, sizeof dos, "%s", full);
    }
    if (hh_set_dos_source(dos) != 0 || pdos_assets_open() != PDOS_OK) {
        CHECK(0, "the DOS copy %s does not open: %s", dos, pdos_assets_message());
        return pdos_check_finish("test_pdos_setup");
    }
    pdos_compose_reset();
    (void)pdos_mn();
    pdos_shadow_reset();
    live0 = hh_live_allocs;
    test_flow();
    test_custom();
    test_custom_help98();
    test_fame();                        /* extension D5f */
    test_fame98();                      /* OPT-GFX-PC98-06 */
    test_owner();
    pdos_compose_reset();
    CHECK(hh_live_allocs == live0, "host allocations at the end: %ld", hh_live_allocs - live0);
    pdos_assets_close();
    return pdos_check_finish("test_pdos_setup");
}
