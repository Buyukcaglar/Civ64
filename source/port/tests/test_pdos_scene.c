/*
 * test_pdos_scene.c - the scene table, the scene stack and the font map of extension D4a (present/dos/
 * pdos_scene.c, pdos_scene_tab.c, pdos_fontmap.c; design docs/verify/ext-d1-draft-B.md 9.1, 9.2, 10.1):
 * the table's invariants and its resolution against the observer's tables (no configuration error),
 * pushes and pops by entry, own exit, configured exit and window destruction, call-site specific rows
 * against wildcard rows, window-bound rows (pending, bound, re-targeted by the dialog template,
 * withdrawn), nesting and the 16-level limit, the listener, the renderer-ready flags and the frame-kind
 * question, and the font map's lookup, tracker and coverage log (extension D4b3, F2: the tracker per graf
 * with SetTextFontSizeColor's size, and the logical text's port word).
 * Extension D5a: O3, a dialog's creation with more than one pending window-bound slot.
 *
 * The probes are synthetic (tests/pdos_obs.h); under CIV_OBSERVER 0 a call site is compared by its full
 * return address.  Nothing is read from DOS and nothing is held of it.
 * Usage: test_pdos_scene <gamedata> <outdir>
 */
#include <stdio.h>
#include <string.h>

#include "../present/dos/pdos_common.h"
#include "../present/dos/pdos_fontmap.h"
#include "../present/dos/pdos_scene.h"
#include "pdos_check.h"
#include "pdos_obs.h"

static uint64_t g_t;

static void enter(uint16_t id, uint32_t ra)
{
    ObsProbe p = pdos_mkprobe(id, OBS_ENTER, ra, ++g_t);
    pdos_scene_on_probe(&p);
}

static void leave(uint16_t id, uint32_t ra)
{
    ObsProbe p = pdos_mkprobe(id, OBS_EXIT, ra, ++g_t);
    pdos_scene_on_probe(&p);
}

static void create(uint16_t hwnd, uint16_t tmpl)
{
    ObsEvent e = pdos_mkevent(OBS_DLG_CREATE, hwnd, ++g_t);
    e.u.create.tmpl = tmpl;
    pdos_scene_on_event(&e);
}

static void destroy(uint16_t hwnd)
{
    ObsEvent e = pdos_mkevent(OBS_WND_DESTROY, hwnd, ++g_t);
    pdos_scene_on_event(&e);
}

static int top_row(void)
{
    const PdosSceneRow *r = pdos_scene_top();
    return r != NULL ? (int)r->row : 0;
}

static void fresh(void)
{
    pdos_scene_listen(NULL);
    pdos_scene_reset();
    pdos_diag_reset();
    g_t = 0u;
}

/* ---- the listener's log ----------------------------------------------------------------------------- */
static int g_lrow[64];
static int g_lent[64];
static uint64_t g_lt[64];
static int g_ln;

static void listener(const PdosSceneRow *r, int entered, uint64_t t_us)
{
    if (g_ln < 64) {
        g_lrow[g_ln] = (int)r->row;
        g_lent[g_ln] = entered;
        g_lt[g_ln] = t_us;
        g_ln++;
    }
}

/* ---- the table ---------------------------------------------------------------------------------------- */
static void test_table(void)
{
    int i, nrow = 0, cls[5] = {0, 0, 0, 0, 0}, bad_nokey = 0, bad_dlg = 0, bad_cls = 0, entries = 0;
    fresh();
    for (i = 0; i < PDOS_SCENE_ROWS; i++) {
        const PdosSceneRow *r = &pdos_scene_rows[i];
        nrow += r->row == (uint16_t)(i + 1);
        if (r->cls >= PDOS_N && r->cls <= PDOS_W) {
            cls[r->cls]++;
        } else {
            bad_cls++;
        }
        if (r->entry == PDOS_NO_KEY) {
            bad_nokey += r->ra != 0u || r->exit != PDOS_NO_KEY || r->dlg != 0u;
        } else {
            entries++;
        }
        bad_dlg += r->dlg != 0u && r->entry != OBS_P_GR_DialogOpen;
        bad_cls += r->exit != PDOS_NO_KEY && r->exit_at != PDOS_AT_ENTER && r->exit_at != PDOS_AT_EXIT;
    }
    CHECK(nrow == PDOS_SCENE_ROWS, "rows are numbered 1..141 in order (%d)", nrow);
    /* ---- extension SL (begin): rows 4 and 29 are N (the DOS slot screens), W 10 -> 8 ---- */
    /* extension D7h: rows 79..84 (the Civilopedia's sections) are N (the DOS index O8:0000), R 44 -> 38 */
    CHECK(cls[PDOS_N] == 65 && cls[PDOS_R] == 38 && cls[PDOS_A] == 30 && cls[PDOS_W] == 8 && bad_cls == 0,
          "DOS-PROFILE.md 1.8: 65 N, 38 R, 30 A, 8 W (%d, %d, %d, %d; %d bad)", cls[PDOS_N], cls[PDOS_R], cls[PDOS_A],
          cls[PDOS_W], bad_cls);
    /* ---- extension SL (end) ---- */
    CHECK(bad_nokey == 0, "a row without an entry key has no call site, exit key or dialog (%d)", bad_nokey);
    CHECK(bad_dlg == 0, "a row with a dialog template is a GR_DialogOpen row (%d)", bad_dlg);
    CHECK(entries > 60 && entries < PDOS_SCENE_ROWS, "rows that can be pushed: %d", entries);
    CHECK(pdos_scene_config_errors() == 0, "every key, call site and phase resolves against the observer (%d errors)",
          pdos_scene_config_errors());
    CHECK(pdos_diag_count(PDOS_DIAG_SCENE_CONFIG) == 0u, "and none is counted (%u)", pdos_diag_count(PDOS_DIAG_SCENE_CONFIG));
    CHECK(pdos_scene_row_index(&pdos_scene_rows[5]) == 5 && pdos_scene_row_index(&pdos_scene_rows[140]) == 140 &&
              pdos_scene_row_index(NULL) == -1 && pdos_scene_row_index(&pdos_scene_rows[PDOS_SCENE_ROWS]) == -1,
          "pdos_scene_row_index: a row's index, -1 for anything else");
    CHECK(pdos_scene_depth() == 0 && pdos_scene_top() == NULL && pdos_scene_at(0) == NULL && pdos_scene_at(-1) == NULL &&
              pdos_scene_top_non_r() == NULL && pdos_scene_wants_n() == 0,
          "the stack is empty after a reset");
}

/* ---- own exit, call-site rows against wildcard rows, recursion ----------------------------------------- */
static void test_basic(void)
{
    uint32_t s0;
    fresh();
    s0 = pdos_scene_serial();
    enter(OBS_P_ShowHallOfFame, 0x11E00847u);                       /* row 7: the title menu's call site */
    CHECK(pdos_scene_depth() == 1 && top_row() == 7 && pdos_scene_top()->cls == PDOS_N,
          "a call-site row is pushed at the entry from its call site (row %d)", top_row());
    CHECK(pdos_scene_serial() != s0, "a push bumps the serial");
    leave(OBS_P_ShowHallOfFame, 0x108006E5u);
    CHECK(pdos_scene_depth() == 1, "an exit with another return address pops nothing");
    leave(OBS_P_ShowHallOfFame, 0x11E00847u);
    CHECK(pdos_scene_depth() == 0, "the exit of the entry function pops the row");
    enter(OBS_P_ShowHallOfFame, 0x108006E5u);                       /* another known call site: row 105 */
    CHECK(top_row() == 105, "another call site falls to the wildcard row (%d)", top_row());
    leave(OBS_P_ShowHallOfFame, 0x108006E5u);
    enter(OBS_P_ShowHallOfFame, 0x12345678u);
    CHECK(top_row() == 105, "an unknown call site falls to the wildcard row too (%d)", top_row());
    leave(OBS_P_ShowHallOfFame, 0x12345678u);
    CHECK(pdos_scene_depth() == 0, "and pops with its exit");
    enter(OBS_P_ShowTextDialog, 0x11F03D01u);                       /* row 30, class R */
    CHECK(top_row() == 30 && pdos_scene_top()->cls == PDOS_R, "a class R row is pushed (%d)", top_row());
    leave(OBS_P_ShowTextDialog, 0x11F03D01u);
    enter(OBS_P_SetCivFont, 0x10680A0Eu);                           /* a probe with no row */
    leave(OBS_P_SetCivFont, 0x10680A0Eu);
    CHECK(pdos_scene_depth() == 0, "a probe that no row names changes nothing");
    /* recursion: one return pops one level */
    enter(OBS_P_ShowHallOfFame, 0x11E00847u);
    enter(OBS_P_ShowHallOfFame, 0x11E00847u);
    CHECK(pdos_scene_depth() == 2, "the same row is pushed again by a recursive entry");
    leave(OBS_P_ShowHallOfFame, 0x11E00847u);
    CHECK(pdos_scene_depth() == 1, "the first return pops one level, not both");
    leave(OBS_P_ShowHallOfFame, 0x11E00847u);
    CHECK(pdos_scene_depth() == 0, "the second pops the other");
    /* RunIntroAndTitleMenu: row 1, any call site */
    enter(OBS_P_RunIntroAndTitleMenu, 0x10100000u);
    CHECK(top_row() == 1, "RunIntroAndTitleMenu pushes row 1 (%d)", top_row());
    leave(OBS_P_RunIntroAndTitleMenu, 0x10100000u);
    CHECK(pdos_scene_depth() == 0, "and pops at its return");
}

/* ---- configured exits ---------------------------------------------------------------------------------- */
static void test_exits(void)
{
    fresh();
    /* row 98: ends at CloseReportScreen's entry, not at its own return */
    enter(OBS_P_OpenReportScreenWithHeader, 0x10100000u);
    CHECK(top_row() == 98, "OpenReportScreenWithHeader pushes row 98 (%d)", top_row());
    leave(OBS_P_OpenReportScreenWithHeader, 0x10100000u);
    CHECK(pdos_scene_depth() == 1, "the row with a configured exit survives the return of its entry function");
    leave(OBS_P_CloseReportScreen, 0x10100000u);
    CHECK(pdos_scene_depth() == 1, "the exit key's own return is not its trigger (the phase is the entry)");
    enter(OBS_P_CloseReportScreen, 0x10100000u);
    CHECK(pdos_scene_depth() == 0, "the entry of CloseReportScreen pops it");

    /* row 9, Birth: SeekSequence from 11E0:01A5 until DestroySequencePlayer from 11E0:01E3 */
    enter(OBS_P_SeekSequence, 0x11E001AAu);
    CHECK(top_row() == 9, "SeekSequence from the Birth call site pushes row 9 (%d)", top_row());
    enter(OBS_P_DestroySequencePlayer, 0x10100000u);
    CHECK(pdos_scene_depth() == 1, "DestroySequencePlayer from another call site does not pop it");
    enter(OBS_P_DestroySequencePlayer, 0x11E001E8u);
    CHECK(pdos_scene_depth() == 0, "from its own call site it does");
    enter(OBS_P_SeekSequence, 0x11E00889u);
    CHECK(pdos_scene_depth() == 0, "SeekSequence from the title's call site pushes no row");

    /* rows 3 and 5: GenerateWorldMap runs inside BeginWorldCreation; the return of the latter ends both */
    enter(OBS_P_BeginWorldCreation, 0x11E001B2u);
    CHECK(top_row() == 3, "BeginWorldCreation pushes row 3 (%d)", top_row());
    enter(OBS_P_GenerateWorldMap, 0x11080216u);
    CHECK(pdos_scene_depth() == 2 && top_row() == 5, "GenerateWorldMap from its call site pushes row 5 (%d)", top_row());
    leave(OBS_P_GenerateWorldMap, 0x11080216u);
    CHECK(pdos_scene_depth() == 2, "the return of GenerateWorldMap pops nothing (row 5 ends later)");
    leave(OBS_P_BeginWorldCreation, 0x11E001B2u);
    CHECK(pdos_scene_depth() == 0,
          "one return is the own exit of row 3 and the configured exit of row 5: both pop (%d left)", pdos_scene_depth());

    /* an exit pops the row and everything pushed above it */
    enter(OBS_P_RunIntroAndTitleMenu, 0x10100000u);                 /* row 1 */
    enter(OBS_P_ShowHallOfFame, 0x11E00847u);                       /* row 7 */
    enter(OBS_P_ShowTextDialog, 0x11F03D01u);                       /* row 30 */
    CHECK(pdos_scene_depth() == 3, "three rows nest");
    leave(OBS_P_ShowHallOfFame, 0x11E00847u);
    CHECK(pdos_scene_depth() == 1 && top_row() == 1, "the return of the middle row pops it and the row above (%d, %d)",
          pdos_scene_depth(), top_row());
    leave(OBS_P_RunIntroAndTitleMenu, 0x10100000u);
    CHECK(pdos_scene_depth() == 0, "and the bottom row goes with its return");
}

/* ---- window-bound rows --------------------------------------------------------------------------------- */
static void test_windows(void)
{
    fresh();
    /* row 21: dialog 144 from 10E8:0062 */
    enter(OBS_P_GR_DialogOpen, 0x10E80067u);
    CHECK(top_row() == 21 && pdos_scene_hwnd_at(0) == 0u, "the dialog row is pushed pending (row %d, hwnd %u)",
          top_row(), (unsigned)pdos_scene_hwnd_at(0));
    destroy(0u);
    CHECK(pdos_scene_depth() == 1, "the destruction of window 0 pops nothing (a pending row has no window)");
    leave(OBS_P_GR_DialogOpen, 0x10E80067u);
    CHECK(pdos_scene_depth() == 0, "a pending row pops with the return of GR_DialogOpen (no window was made)");

    enter(OBS_P_GR_DialogOpen, 0x10E80067u);
    create(77u, 144u);
    CHECK(pdos_scene_hwnd_at(0) == 77u && top_row() == 21, "the creation of its template binds the window (%u)",
          (unsigned)pdos_scene_hwnd_at(0));
    leave(OBS_P_GR_DialogOpen, 0x10E80067u);
    CHECK(pdos_scene_depth() == 1, "a bound row stays after GR_DialogOpen returns (the dialog function returns "
                                   "once the window is open)");
    destroy(5u);
    CHECK(pdos_scene_depth() == 1, "another window's destruction pops nothing");
    destroy(77u);
    CHECK(pdos_scene_depth() == 0, "the destruction of its window pops it");

    /* an unknown template withdraws the speculative push */
    enter(OBS_P_GR_DialogOpen, 0x10E80067u);
    create(78u, 999u);
    CHECK(pdos_scene_depth() == 0, "a template that no row names withdraws the push");

    /* the template picks the row among those that share a call site: 146/147 at 1170:246D */
    g_ln = 0;
    pdos_scene_listen(listener);
    enter(OBS_P_GR_DialogOpen, 0x11702472u);
    CHECK(top_row() == 23, "the lowest row of the call site is pushed first (%d)", top_row());
    create(90u, 147u);
    CHECK(pdos_scene_depth() == 1 && top_row() == 24 && pdos_scene_hwnd_at(0) == 90u,
          "dialog 147 re-targets the pending row to row 24 (row %d)", top_row());
    CHECK(g_ln == 3 && g_lrow[0] == 23 && g_lent[0] == 1 && g_lrow[1] == 23 && g_lent[1] == 0 && g_lrow[2] == 24 &&
              g_lent[2] == 1,
          "and the listener sees row 23 leave and row 24 enter (%d events)", g_ln);
    destroy(90u);
    CHECK(pdos_scene_depth() == 0 && g_ln == 4 && g_lrow[3] == 24 && g_lent[3] == 0, "its window ends it");
    enter(OBS_P_GR_DialogOpen, 0x11702472u);
    create(91u, 148u);                                              /* row 25: any call site, dialog 148 */
    CHECK(top_row() == 25 && pdos_scene_hwnd_at(0) == 91u, "a wildcard row of the template is reached too (%d)", top_row());
    destroy(91u);
    pdos_scene_listen(NULL);

    /* two pending dialogs: the topmost one that matches takes the window */
    enter(OBS_P_GR_DialogOpen, 0x10E80067u);                        /* row 21 */
    enter(OBS_P_GR_DialogOpen, 0x11E006C5u);                        /* row 2: dialog 139 */
    CHECK(pdos_scene_depth() == 2 && top_row() == 2, "the title menu's dialog row (%d)", top_row());
    create(40u, 139u);
    CHECK(pdos_scene_hwnd_at(1) == 40u && pdos_scene_hwnd_at(0) == 0u, "dialog 139 binds the topmost pending row");
    create(41u, 144u);
    CHECK(pdos_scene_hwnd_at(0) == 41u, "dialog 144 binds the one below");
    /* destroying a lower window pops everything above it */
    destroy(41u);
    CHECK(pdos_scene_depth() == 0, "the destruction of the lower window pops both rows");

    /* row 2 also ends at SeekSequence (the skip to frame 1164), bound or not */
    enter(OBS_P_GR_DialogOpen, 0x11E006C5u);
    create(42u, 139u);
    enter(OBS_P_ShowHallOfFame, 0x11E00847u);                       /* row 7 above it */
    CHECK(pdos_scene_depth() == 2, "the title menu with the Hall of Fame over it");
    enter(OBS_P_SeekSequence, 0x11E00889u);
    CHECK(pdos_scene_depth() == 0, "SeekSequence from the title's call site pops the title row and what is above it");
    destroy(42u);
    CHECK(pdos_scene_depth() == 0, "and the late destruction of its window pops nothing more");
}

/* ---- extension D5a (O3, D4a record "What is left"): OBS_DLG_CREATE with more than one pending slot ---- */
static void test_o3(void)
{
    fresh();
    /* row 21 (dialog 144) pending, a spurious inner push of row 23 (dialog 146, no configured exit) pending
     * above it */
    enter(OBS_P_GR_DialogOpen, 0x10E80067u);
    enter(OBS_P_GR_DialogOpen, 0x11702472u);
    CHECK(pdos_scene_depth() == 2 && pdos_scene_hwnd_at(0) == 0u && pdos_scene_hwnd_at(1) == 0u,
          "D5a: two pending window-bound slots");
    create(50u, 144u);
    CHECK(pdos_scene_depth() == 2 && pdos_scene_hwnd_at(0) == 50u && pdos_scene_hwnd_at(1) == 0u &&
              pdos_scene_at(0)->row == 21 && top_row() == 23,
          "D5a: dialog 144 binds the lower slot whose template it is; the upper stays pending (D4a withdrew it)");
    leave(OBS_P_GR_DialogOpen, 0x11702472u);
    CHECK(pdos_scene_depth() == 1 && top_row() == 21 && pdos_scene_hwnd_at(0) == 50u,
          "D5a: the spurious pending slot pops with its own return");
    leave(OBS_P_GR_DialogOpen, 0x10E80067u);
    CHECK(pdos_scene_depth() == 1, "D5a: the bound row stays after its GR_DialogOpen returns");
    destroy(50u);
    CHECK(pdos_scene_depth() == 0, "D5a: and ends with its window");

    /* a re-target of the upper slot is tried before a lower slot (146/147 at 1170:246D over row 21) */
    enter(OBS_P_GR_DialogOpen, 0x10E80067u);
    enter(OBS_P_GR_DialogOpen, 0x11702472u);
    create(51u, 147u);
    CHECK(pdos_scene_depth() == 2 && top_row() == 24 && pdos_scene_hwnd_at(1) == 51u && pdos_scene_hwnd_at(0) == 0u,
          "D5a: the upper slot re-targeted to row 24, the lower one still pending");
    destroy(51u);
    leave(OBS_P_GR_DialogOpen, 0x10E80067u);
    CHECK(pdos_scene_depth() == 0, "D5a: both gone");

    /* no slot for the template: only the topmost pending slot is withdrawn, as in D4a */
    enter(OBS_P_GR_DialogOpen, 0x10E80067u);
    enter(OBS_P_GR_DialogOpen, 0x11E006C5u);
    create(52u, 999u);
    CHECK(pdos_scene_depth() == 1 && top_row() == 21 && pdos_scene_hwnd_at(0) == 0u,
          "D5a: an unknown template withdraws the topmost pending slot only");
    create(53u, 144u);
    CHECK(pdos_scene_depth() == 1 && pdos_scene_hwnd_at(0) == 53u, "D5a: the lower slot binds its own dialog later");
    destroy(53u);
    CHECK(pdos_scene_depth() == 0, "D5a: ended");
}
/* ---- end of extension D5a ---- */

/* ---- depth, listener and serial ------------------------------------------------------------------------ */
static void test_depth_listener(void)
{
    int i;
    uint32_t s0;
    fresh();
    for (i = 0; i < 16; i++) {
        enter(OBS_P_ShowHallOfFame, 0x11E00847u);
    }
    CHECK(pdos_scene_depth() == 16 && pdos_diag_count(PDOS_DIAG_SCENE_DEEP) == 0u, "16 levels fit");
    enter(OBS_P_ShowHallOfFame, 0x11E00847u);
    CHECK(pdos_scene_depth() == 16 && pdos_diag_count(PDOS_DIAG_SCENE_DEEP) == 1u,
          "the 17th push is ignored and counted (%u)", pdos_diag_count(PDOS_DIAG_SCENE_DEEP));
    for (i = 0; i < 16; i++) {
        leave(OBS_P_ShowHallOfFame, 0x11E00847u);
    }
    CHECK(pdos_scene_depth() == 0, "16 returns empty the stack");
    CHECK(pdos_scene_at(0) == NULL && pdos_scene_hwnd_at(0) == 0u && pdos_scene_hwnd_at(-1) == 0u,
          "levels beyond the depth read as empty");

    fresh();
    g_ln = 0;
    pdos_scene_listen(listener);
    s0 = pdos_scene_serial();
    enter(OBS_P_ShowHallOfFame, 0x11E00847u);                       /* t = 1 */
    enter(OBS_P_ShowTextDialog, 0x11F03D01u);                       /* t = 2 */
    leave(OBS_P_ShowTextDialog, 0x11F03D01u);                       /* t = 3 */
    leave(OBS_P_ShowHallOfFame, 0x11E00847u);                       /* t = 4 */
    CHECK(g_ln == 4 && g_lrow[0] == 7 && g_lent[0] == 1 && g_lrow[1] == 30 && g_lent[1] == 1 && g_lrow[2] == 30 &&
              g_lent[2] == 0 && g_lrow[3] == 7 && g_lent[3] == 0,
          "the listener sees every push and pop in order (%d events)", g_ln);
    CHECK(g_lt[0] == 1u && g_lt[1] == 2u && g_lt[2] == 3u && g_lt[3] == 4u, "with the time of the event that caused it");
    CHECK(pdos_scene_serial() - s0 == 4u, "the serial counts them (%u)", (unsigned)(pdos_scene_serial() - s0));
    pdos_scene_listen(NULL);
    enter(OBS_P_ShowHallOfFame, 0x11E00847u);
    CHECK(g_ln == 4, "no listener, no call");
    pdos_scene_reset();
    CHECK(pdos_scene_depth() == 0, "a reset forgets the stack");
}

/* ---- ready flags and the frame-kind question ------------------------------------------------------------- */
static void test_ready(void)
{
    fresh();
    enter(OBS_P_ShowHallOfFame, 0x11E00847u);                       /* row 7, N */
    CHECK(pdos_scene_top_non_r() == pdos_scene_top() && pdos_scene_wants_n() == 0,
          "an N row without a renderer does not ask for the N frame");
    pdos_scene_set_ready(7u, 1);
    CHECK(pdos_scene_is_ready(7u) == 1 && pdos_scene_wants_n() == 1, "with a renderer it does");
    enter(OBS_P_ShowTextDialog, 0x11F03D01u);                       /* row 30, R over it */
    CHECK(pdos_scene_top_non_r() != NULL && pdos_scene_top_non_r()->row == 7 && pdos_scene_wants_n() == 1,
          "a class R row over it does not change the choice");
    enter(OBS_P_ShowHallOfFame, 0x12345678u);                       /* row 105, N, not ready */
    CHECK(pdos_scene_top_non_r()->row == 105 && pdos_scene_wants_n() == 0, "a newer N row decides, ready or not");
    pdos_scene_set_ready(105u, 1);
    CHECK(pdos_scene_wants_n() == 1, "ready");
    leave(OBS_P_ShowHallOfFame, 0x12345678u);
    leave(OBS_P_ShowTextDialog, 0x11F03D01u);
    leave(OBS_P_ShowHallOfFame, 0x11E00847u);
    CHECK(pdos_scene_depth() == 0 && pdos_scene_wants_n() == 0 && pdos_scene_is_ready(7u) == 1 &&
              pdos_scene_is_ready(105u) == 1,
          "the flags survive pops");
    enter(OBS_P_AnimateNuclearExplosion, 0u);                       /* row 110, class A */
    pdos_scene_set_ready(110u, 1);
    CHECK(pdos_scene_top()->cls == PDOS_A && pdos_scene_wants_n() == 0, "a class A row is never the N frame");
    leave(OBS_P_AnimateNuclearExplosion, 0u);
    pdos_scene_set_ready(0u, 1);
    pdos_scene_set_ready(142u, 1);
    CHECK(pdos_scene_is_ready(0u) == 0 && pdos_scene_is_ready(142u) == 0, "rows out of range are ignored");
    pdos_scene_reset();
    CHECK(pdos_scene_is_ready(7u) == 0 && pdos_scene_is_ready(105u) == 0, "a reset clears the flags");
}

/* ---- the font map ----------------------------------------------------------------------------------------- */
static int lk(int id, uint32_t ra)
{
    int m;
    return pdos_fontmap_lookup(id, ra, &m);
}

static int lkm(int id, uint32_t ra)
{
    int m = -1;
    (void)pdos_fontmap_lookup(id, ra, &m);
    return m;
}

static void test_fontmap(void)
{
    int i, n = 0, id, dos, mapped;
    uint32_t ra, count;
    uint8_t leader[16];
    const PdosFontRow *rows = pdos_fontmap_rows(&n);
    fresh();
    pdos_fontmap_reset();
    CHECK(rows != NULL && n == 11, "the table has 11 rows (%d)", n);   /* extension D7a: + the report titles;
                                                                           extension D7o: + ShowPediaEntry's TextFont(0) */
    /* extension D7o (a D7h follow-up, row 79): id 0 at the TextFont wrapper's SetCivFont (1100:0A40) -> font 1 */
    CHECK(lk(0, 0x11000A45u) == 1 && lkm(0, 0x11000A45u) == 1, "id 0 at TextFont 1100:0A40 -> font 1, mapped");
    for (i = 1; i <= 8; i++) {
        CHECK(lk(i, 0u) == i && lkm(i, 0u) == 1, "id %d -> font %d (DOS-PROFILE.md 2.4 F1..F8)", i, i);
        CHECK(lk(i, 0x12345678u) == i, "id %d at an unknown site is the same number", i);
    }
    CHECK(lk(4, 0x10680A0Eu) == 6 && lkm(4, 0x10680A0Eu) == 1, "the Civilopedia name: id 4 at 1068:0A09 -> font 6");
    CHECK(lk(3, 0x10680A2Eu) == 7, "the Civilopedia category: id 3 at 1068:0A29 -> font 7");
    CHECK(lk(7, 0x10680A9Bu) == 7, "id 7 at 1068:0A96 -> font 7");
    CHECK(lk(4, 0x10680A2Eu) == 4, "a site row applies to its own id only");
    CHECK(lk(8, 0x12082027u) == 1 && lk(8, 0x11100B70u) == 1, "city labels and size digits (id 8 at 1208:2022, 1110:0B6B) -> 1");
    CHECK(lk(8, 0u) == 8, "id 8 elsewhere -> 8 by number");
    /* extension D7a (D4a second review F1; 2.4 F18): the report titles' logical text, id 7 at its text call */
    CHECK(lk(7, 0x10180234u) == 1 && lkm(7, 0x10180234u) == 1,
          "the O14 frame's title (DrawReportHeader, id 7 at 1018:022F) -> font 1");
    CHECK(lk(7, 0x10800AFCu) == 1, "the Top 5 Cities title (id 7 at 1080:0AF7) -> font 1");
    CHECK(lk(7, 0u) == 7 && lk(7, 0x108007FCu) == 7, "id 7 elsewhere (the rating ladder's 1080:07F7) -> 7 by number");
    CHECK(lk(1, 0x10180234u) == 1 && lk(8, 0x10180234u) == 8, "the title rows apply to id 7 only");
    CHECK(pdos_fontmap_port_font(7, 0x10180234u) == 1 && pdos_fontmap_port_font(7, 0x101802D7u) == 7,
          "the port word 7 at the title's site -> 1; at the realm line's (1018:02D2) -> 7");
    CHECK(lk(333, 0u) == PDOS_FONT_NOT_DRAWN && lkm(333, 0u) == 1, "id 333 (the intro caption) is not drawn");
    CHECK(lk(216, 0u) == PDOS_FONT_NOT_DRAWN && lkm(216, 0u) == 1, "the About family 216 is not drawn");
    CHECK(pdos_diag_count(PDOS_DIAG_FONT_UNMAPPED) == 0u, "no unmapped pair so far (%u)", pdos_diag_count(PDOS_DIAG_FONT_UNMAPPED));
    CHECK(lk(9, 0u) == 1 && lkm(9, 0u) == 0 && lk(0, 0u) == 1 && lk(200, 0u) == 1 && lkm(200, 0u) == 0,
          "ids no row decides map to font 1, unmapped (9, 0, 200 without the leader table)");
    CHECK(pdos_diag_count(PDOS_DIAG_FONT_UNMAPPED) >= 5u, "and each is counted (%u)", pdos_diag_count(PDOS_DIAG_FONT_UNMAPPED));

    for (i = 0; i < 16; i++) {
        leader[i] = (uint8_t)(i % 3);
    }
    pdos_fontmap_set_leader_table(leader);
    /* extension D7k (B 10.1, OB8; ext-D4a F2): the byte is the audience's tribe's, g_playerCivId[n] of the leader's
       civ n (DOS DGROUP:D7F4[n], O6:17EA..181E), not id - 200 */
    CHECK(pdos_fontmap_leader_tribe() == -1 && lkm(200, 0u) == 0 && lk(200, 0u) == 1 && lkm(203, 0u) == 0,
          "D7k: with the table but no tribe a per-civ id is unmapped (font 1, counted)");
    pdos_fontmap_set_leader_tribe(0);
    CHECK(lk(200, 0u) == 8 && lk(201, 0u) == 8 && lk(205, 0u) == 8 && lk(215, 0u) == 8 && lkm(215, 0u) == 1,
          "D7k: tribe 0: every per-civ id 200..215 takes 8 + the tribe's byte (0)");
    pdos_fontmap_set_leader_tribe(1);
    CHECK(lk(200, 0u) == 9 && lk(207, 0u) == 9, "D7k: tribe 1: font 9 for 200 and 207 alike");
    pdos_fontmap_set_leader_tribe(5);
    CHECK(lk(200, 0u) == 3 && lkm(200, 0u) == 1 && lk(201, 0u) == 3,
          "D7k: tribe 5 (byte 2): 8 + 2, 10 replaced by 3 (O6:181A..181E)");
    pdos_fontmap_set_leader_tribe(13);
    CHECK(lk(213, 0u) == 9 && lk(202, 0u) == 9, "D7k: tribe 13 (byte 1) decides 213 and 202, not their id - 200");
    CHECK(lk(216, 0u) == PDOS_FONT_NOT_DRAWN && lk(199, 0u) == 1, "the range ends at 215");
    pdos_fontmap_note(205, 0x11E80B40u);
    pdos_fontmap_set_leader_tribe(0);
    CHECK(pdos_fontmap_current() == 9 && pdos_fontmap_current_id() == 205 && lk(205, 0u) == 8,
          "D7k: a note keeps the tribe it was set with (13: 9) after the tribe changes (0: 8)");
    pdos_fontmap_set_leader_tribe(16);
    CHECK(pdos_fontmap_leader_tribe() == -1 && lkm(200, 0u) == 0, "D7k: a tribe outside 0..15 is none: unmapped");
    pdos_fontmap_set_leader_tribe(-1);
    CHECK(pdos_leader_font(0) == 8 && pdos_leader_font(1) == 9 && pdos_leader_font(2) == 3 && pdos_leader_font(3) == 11,
          "pdos_leader_font");
    pdos_fontmap_set_leader_table(NULL);
    pdos_fontmap_set_leader_tribe(2);
    CHECK(lkm(200, 0u) == 0, "without the table the per-civ ids are unmapped again (with a tribe)");
    pdos_fontmap_set_leader_tribe(-1);

    /* the tracker */
    pdos_fontmap_reset();
    CHECK(pdos_fontmap_current() == 0 && pdos_fontmap_current_id() == 0 && pdos_fontmap_seen_count() == 0,
          "nothing noted yet");
    pdos_fontmap_note(4, 0x10680A0Eu);
    CHECK(pdos_fontmap_current() == 6 && pdos_fontmap_current_id() == 4, "the current font is the mapped one (6)");
    pdos_fontmap_note(3, 0x10100000u);
    CHECK(pdos_fontmap_current() == 3 && pdos_fontmap_current_id() == 3, "the last note decides (3)");
    pdos_fontmap_note(4, 0x10680A0Eu);
    pdos_fontmap_note(4, 0x10680A0Eu);
    CHECK(pdos_fontmap_seen_count() == 2, "the coverage log holds distinct (id, site) pairs (%d)", pdos_fontmap_seen_count());
    CHECK(pdos_fontmap_seen(0, &id, &ra, &dos, &count, &mapped) && id == 4 && ra == 0x10680A0Eu && dos == 6 &&
              count == 3u && mapped == 1,
          "the first pair: id 4 at 1068:0A09 -> 6, seen 3 times");
    CHECK(pdos_fontmap_seen(1, &id, &ra, &dos, &count, &mapped) && id == 3 && dos == 3 && count == 1u && mapped == 1,
          "the second pair: id 3 -> 3, once");
    CHECK(pdos_fontmap_seen(2, &id, &ra, &dos, &count, &mapped) == 0 && pdos_fontmap_seen(-1, NULL, NULL, NULL, NULL, NULL) == 0,
          "beyond the log nothing is returned");
    pdos_fontmap_note(9, 0x10100000u);
    CHECK(pdos_fontmap_seen(2, &id, &ra, &dos, &count, &mapped) && id == 9 && mapped == 0 && dos == 1,
          "an unmapped pair is logged as such");
    for (i = 0; i < 80; i++) {
        pdos_fontmap_note(1, 0x10000000u + (uint32_t)i);
    }
    CHECK(pdos_fontmap_seen_count() == 64 && pdos_fontmap_current_id() == 1,
          "the log holds 64 pairs; the tracker goes on (%d)", pdos_fontmap_seen_count());
    pdos_fontmap_reset();
    CHECK(pdos_fontmap_seen_count() == 0 && pdos_fontmap_current() == 0, "a reset forgets the log and the tracker");

    /* F2 (second review; extension D4b3): the tracker per graf, the size, the logical text's port word */
    {
        const uint32_t ga = 0x14209000u;
        const uint32_t gb = 0x14209100u;
        int sz = 0;
        pdos_fontmap_note_on(ga, 4, PDOS_FM_SIZE_NONE, 0x10680A0Eu);    /* SetCivFont(4) on graf A */
        pdos_fontmap_note_on(gb, 3, 12, 0x10100000u);                   /* SetTextFontSizeColor(3, 12) on B */
        id = -1;
        CHECK(pdos_fontmap_current_on(ga, &id, &sz) == 6 && id == 4 && sz == PDOS_FM_SIZE_NONE,
              "F2: text on graf A after a note on graf B answers A's font (6, id 4, no size)");
        CHECK(pdos_fontmap_current_on(gb, &id, &sz) == 3 && id == 3 && sz == 12,
              "F2: graf B keeps its own (id 3, font 3) and SetTextFontSizeColor's size (12)");
        CHECK(pdos_fontmap_current() == 3 && pdos_fontmap_current_id() == 3, "the last note overall is B's");
        pdos_fontmap_note_on(ga, 7, 9, 0x10680A9Bu);
        CHECK(pdos_fontmap_current_on(ga, &id, &sz) == 7 && id == 7 && sz == 9 &&
                  pdos_fontmap_current_on(gb, &id, NULL) == 3 && id == 3,
              "a later note on A replaces A's only");
        CHECK(pdos_fontmap_current_on(0x14209200u, &id, &sz) == 0 && id == 0 && sz == PDOS_FM_SIZE_NONE,
              "a graf with no note: 0");
        for (i = 0; i < 8; i++) {
            pdos_fontmap_note_on(0x15000000u + (uint32_t)i, 1, PDOS_FM_SIZE_NONE, 0u);
        }
        CHECK(pdos_fontmap_current_on(ga, NULL, NULL) == 0 && pdos_fontmap_current_on(0x15000007u, &id, NULL) == 1 &&
                  id == 1,
              "the tracker keeps the 8 grafs noted last");
        CHECK(pdos_fontmap_port_font(4, 0x10680A0Eu) == 6 && pdos_fontmap_port_font(1, 0u) == 1 &&
                  pdos_fontmap_port_font(333, 0u) == PDOS_FONT_NOT_DRAWN,
              "the logical text's port word maps as an id at its site (4 at 1068:0A09 -> 6; 1 -> 1; 333 not drawn)");
#if !CIV_OBSERVER
        CHECK(pdos_fontmap_logical(0u, &id) == 0 && id == 0, "without the observer the port word is not read");
#endif
        pdos_fontmap_reset();
        CHECK(pdos_fontmap_current_on(gb, &id, NULL) == 0 && pdos_fontmap_current() == 0, "a reset forgets every graf");
    }
}

int main(int argc, char **argv)
{
    (void)argc;
    (void)argv;
    test_table();
    test_basic();
    test_exits();
    test_windows();
    test_o3();                          /* extension D5a */
    test_depth_listener();
    test_ready();
    test_fontmap();
    pdos_scene_listen(NULL);
    pdos_scene_reset();
    return pdos_check_finish("test_pdos_scene");
}
