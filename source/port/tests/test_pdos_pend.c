/*
 * test_pdos_pend.c - the DOS profile's pending translations of extension D4c2 (present/dos/pdos_pend.c; prompt
 * 5.6 I1, I4; design docs/verify/ext-d1-draft-C.md C.13, OPEN.md P22).
 *
 * Part A (synthetic: a state source, the core's MenuZ items and the points are the test's): the structures and
 * the refused starts (C.13.1, C.13.4), the release one step per sync with the first sync's freshness (C.13.2),
 * every predicate of C.13.3, the lost states, the 10 s limit at its boundary and from each re-arming, the
 * resolution failures and the overflow, no room, the cancellation by a user action on every frame through the
 * filter stage and its note (and not by repeats, releases or moves), I1 (no translation without a user
 * action, nothing time-driven releases one, the timeout never produces input, only user kinds of events at
 * frame 0) and the worked examples 4 and 6 of C.13.6 on synthetic setup and stack states (D5, D6).
 *
 * Part B (the real sequencer driven by synthetic probes, as test_pdos_adapt does; the DOS store read at run time
 * from build\dosdata, no DOS byte held): the worked examples 1, 2, 3 and 5 of C.13.6 through pdos_adapt_filter,
 * the default queue and pdos_pend_release; C.15.4 case 12 (a Windows key on frame 0 cancels a waiting
 * translation, nothing is released afterwards); a translation whose core never comes is cancelled at the limit
 * and never produces input; the DOS generator is never called (P0).  Extension D4cF (review R4): example 5's
 * Return waits for MenuZ's fourth key poll after the click (PDOS_PEND_SEL_POLLS); the review's other vectors
 * (R1, R4 with the row at the selection, R6) are test_pdos_adapt.c's.
 * Usage: test_pdos_pend <gamedata> <outdir>
 */
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../platform/w16/host.h"
#include "../present/dos/pdos_adapt.h"
#include "../present/dos/pdos_assets.h"
#include "../present/dos/pdos_common.h"
#include "../present/dos/pdos_intro.h"
#include "../present/dos/pdos_mouse.h"
#include "../present/dos/pdos_pend.h"
#include "../present/dos/pdos_rand.h"
#include "../present/dos/pdos_seq.h"
#include "../present/dos/pdos_tl.h"
#include "../present/dos/pdos_ui.h"
#include "../present/profile.h"
#include "headless/host_headless.h"
#include "pdos_check.h"
#include "pdos_obs.h"

/* the call sites (OBS_CALLSITES rows; as test_pdos_adapt.c) */
#define RA_T0 0x11E000A5u            /* CreateSequencePlayer@11E0:00A0 */
#define RA_SKIP 0x11E008D7u          /* SetGameCursor@11E0:08D2: the core's intro skip */
#define RA_TITLE_DLG 0x11E006C5u     /* GR_DialogOpen@11E0:06C0: dialog 139 */
#define RA_MOVIE_DLG 0x11E00044u     /* GR_DialogOpen@11E0:003F: dialog 148, the movie window */
#define RA_MZ_TITLE 0x11E00729u      /* MenuZ@11E0:0724 */
#define RA_OUTRO 0x11E00889u         /* SeekSequence@11E0:0884 (100000) */
#define RA_BIRTH 0x11E001AAu         /* SeekSequence@11E0:01A5 */
#define RA_ANY 0x11E01234u           /* RunIntroAndTitleMenu's own caller (any) */
#define RA_KEYPOLL 0x12200AA5u       /* IsKeyPending@1220:0AA0: MenuZ's key poll */
#define T_MENU 1000000ull
#define T0 2345678ull
#define TICK 16667ull
#define MOVIE 7u                     /* dialog 148's hwnd in these runs */
#define OUT_MAX 16                   /* PI_MAX_OUT */

/* ---- the synthetic reads -------------------------------------------------------------------------------- */
static uint64_t g_now;
static uint16_t g_ax;
static int g_sel = -1;               /* the core's g_menuSelection (part B's probes; part A's MenuZ), -1 unreadable */
static int g_menu_ok = 1;
/* the core's title MenuZ items (synthetic letters; the item windows 0x300 + i) */
static const uint8_t g_first[6] = {'S', 'L', 'P', 'C', 'V', 'Q'};

static uint16_t q_ax(void)
{
    return g_ax;
}

static int q_sel(int *sel)
{
    *sel = g_sel;
    return g_sel >= 0;
}

static uint64_t h_now(void)
{
    return g_now;
}

static int h_menu(PdosAdaptMenu *m)
{
    int i;
    if (!g_menu_ok) {
        return 0;
    }
    m->n = 6;
    m->sel = g_sel < 0 ? 0 : g_sel;
    m->disabled = 0u;
    for (i = 0; i < m->n; i++) {
        m->hwnd[i] = (uint16_t)(0x300 + i);
        m->first[i] = g_first[i];
    }
    return 1;
}

/* a point: x = 1000 + the class, y = the window (none for window 0) */
static int h_point(int cls, uint16_t hwnd, int32_t lx, int32_t ly, int16_t *sx, int16_t *sy)
{
    (void)lx;
    (void)ly;
    if (hwnd == 0u) {
        return 0;
    }
    *sx = (int16_t)(1000 + cls);
    *sy = (int16_t)hwnd;
    return 1;
}

static uint16_t h_movie(void)
{
    return MOVIE;
}

/* part A's scene: no D4 scene, the core waiting (the filter passes keys, I-none/key) */
static void h_scene_none(uint64_t now_us, PdosAdaptSc *sc)
{
    (void)now_us;
    sc->scene = PDOS_AS_NONE;
    sc->core = PDOS_AC_WAIT;
    sc->box = NULL;
}

/* part A's synthetic pan: the DOS intro's pan with the core in its intro */
static void h_scene_pan(uint64_t now_us, PdosAdaptSc *sc)
{
    (void)now_us;
    sc->scene = PDOS_AS_PAN;
    sc->core = PDOS_AC_INTRO;
    sc->box = NULL;
}

static void h_view_key(uint64_t t_us, int code)
{
    (void)t_us;
    (void)code;
}

static int h_view_row(uint64_t t_us, int row)
{
    (void)t_us;
    (void)row;
    return 0;
}

/* the state source of part A */
static PdosPendState g_st;
static void st_fn(PdosPendState *s)
{
    *s = g_st;
}

static void st_set(uint32_t known, uint8_t scene, int active, int ready, int kind, int sel)
{
    memset(&g_st, 0, sizeof g_st);
    g_st.known = known;
    g_st.scene = scene;
    g_st.mz_active = (uint8_t)active;
    g_st.mz_ready = (uint8_t)ready;
    g_st.mz_kind = (uint8_t)kind;
    g_st.mz_sel = (int8_t)sel;
    g_st.dlg = -1;
    g_st.cursor = -1;
    g_st.stack_row = -1;
}

#define K_D4 ((1u << PDOS_PR_NONE) | (1u << PDOS_PR_MZ_READY) | (1u << PDOS_PR_MZ_SEL))
#define K_ALL ((1u << PDOS_PR_COUNT) - 1u)

/* ---- the log ---------------------------------------------------------------------------------------------- */
static int g_lkinds[64];
static int g_lwhy[64];
static int g_ln;
static void log_fn(void *ctx, const PdosPendLog *l)
{
    (void)ctx;
    if (g_ln < 64) {
        g_lkinds[g_ln] = l->kind;
        g_lwhy[g_ln] = l->why;
    }
    g_ln++;
}

static int last_log(int kind, int why)
{
    return g_ln > 0 && g_ln <= 64 && g_lkinds[g_ln - 1] == kind && g_lwhy[g_ln - 1] == why;
}

/* ---- steps ------------------------------------------------------------------------------------------------ */
static PdosStep step(uint8_t pred, int16_t arg, int16_t arg2, uint8_t a0, uint8_t a1, int16_t k)
{
    PdosStep s;
    memset(&s, 0, sizeof s);
    s.pred = pred;
    s.arg = arg;
    s.arg2 = arg2;
    s.n = 0u;
    if (a0 != PDOS_A_NONE) {
        s.act[s.n].kind = a0;
        s.act[s.n++].arg = k;
    }
    if (a1 != PDOS_A_NONE) {
        s.act[s.n].kind = a1;
        s.act[s.n++].arg = k;
    }
    return s;
}

static HostEvent g_rout[OUT_MAX];
static int g_rn;

static int rel(uint64_t t)
{
    memset(g_rout, 0, sizeof g_rout);
    g_rn = pdos_pend_release(g_rout, OUT_MAX, t);
    return g_rn;
}

static int rev_key(int i, uint16_t type, uint16_t vk, uint16_t scan, uint16_t ch)
{
    return i < g_rn && g_rout[i].type == type && g_rout[i].vk == vk && g_rout[i].scan == scan &&
           g_rout[i].ch == ch && g_rout[i].frame == 0u;
}

static int rev_at(int i, uint16_t type, int x, int y)
{
    return i < g_rn && g_rout[i].type == type && g_rout[i].x == x && g_rout[i].y == y && g_rout[i].frame == 0u;
}

/* the released events are kinds a user can produce on the Windows profile, at frame 0 (C.13.5) */
static int user_kinds(void)
{
    int i;
    for (i = 0; i < g_rn; i++) {
        uint16_t t = g_rout[i].type;
        if (g_rout[i].frame != 0u || !(t == HOST_EV_KEYDOWN || t == HOST_EV_KEYUP || t == HOST_EV_MOUSEMOVE ||
                                       t == HOST_EV_LBUTTONDOWN || t == HOST_EV_LBUTTONUP)) {
            return 0;
        }
    }
    return 1;
}

static int is_letter_return(char up, uint16_t scan)
{
    return g_rn == 4 && rev_key(0, HOST_EV_KEYDOWN, (uint16_t)up, scan, (uint16_t)(0x8000u | (uint8_t)up)) &&
           rev_key(1, HOST_EV_KEYUP, (uint16_t)up, scan, 0u) && rev_key(2, HOST_EV_KEYDOWN, 0x0Du, 0x1Cu, 0x800Du) &&
           rev_key(3, HOST_EV_KEYUP, 0x0Du, 0x1Cu, 0u);
}

static int is_return(void)
{
    return g_rn == 2 && rev_key(0, HOST_EV_KEYDOWN, 0x0Du, 0x1Cu, 0x800Du) && rev_key(1, HOST_EV_KEYUP, 0x0Du, 0x1Cu, 0u);
}

static PdosPendStats stats(void)
{
    PdosPendStats s;
    pdos_pend_stats(&s);
    return s;
}

/* one cancellation counter (an rvalue's array member is not portable C) */
static uint32_t cancels(int why)
{
    PdosPendStats s;
    pdos_pend_stats(&s);
    return s.cancels[why];
}

static void a_setup(void)
{
    PdosAdaptHooks h;
    memset(&h, 0, sizeof h);
    h.now_us = h_now;
    h.scene = h_scene_none;
    h.view_key = h_view_key;
    h.view_row = h_view_row;
    h.menu = h_menu;
    h.movie = h_movie;
    h.point = h_point;
    pdos_adapt_set_hooks(&h);
    pdos_adapt_set_pend(pdos_pend_ops());
    pdos_adapt_reset();
    pdos_pend_reset();
    pdos_pend_set_state(st_fn);
    pdos_pend_set_log(log_fn, NULL);
    g_ln = 0;
    g_sel = 0;
    g_menu_ok = 1;
    g_now = 1000u;
    st_set(K_D4, PDOS_CS_TITLE, 0, 0, PDOS_MZ_NONE, -1);
}

/* ---- part A ------------------------------------------------------------------------------------------------- */
static void a_refusals(void)
{
    PdosStep s[PDOS_PEND_STEPS + 1];
    int i;
    a_setup();
    for (i = 0; i <= PDOS_PEND_STEPS; i++) {
        s[i] = step(PDOS_PR_MZ_READY, PDOS_MZ_TITLE, 0, PDOS_A_RETURN, PDOS_A_NONE, 0);
    }
    CHECK(pdos_pend_start(NULL, 1, 0u, 1u) == 0 && pdos_pend_start(s, 0, 0u, 1u) == 0 &&
              pdos_pend_start(s, PDOS_PEND_STEPS + 1, 0u, 1u) == 0 && !pdos_pend_active()->active &&
              stats().refused == 3u && last_log(PDOS_PL_REFUSE, PDOS_PF_STEPS),
          "C.13.1: no steps, or more than %d: refused, nothing kept (the filter consumes the action whole)",
          PDOS_PEND_STEPS);
    CHECK(pdos_pend_start(s, PDOS_PEND_STEPS, 0u, 1u) == 1 && pdos_pend_active()->n == PDOS_PEND_STEPS,
          "six steps: kept");
    pdos_pend_cancel(PDOS_PC_ACTION, 2u);
    s[1].n = 0u;
    CHECK(pdos_pend_start(s, 2, 0u, 3u) == 0 && last_log(PDOS_PL_REFUSE, PDOS_PF_ACTS), "a step without an act: refused");
    s[1].n = PDOS_STEP_ACTS + 1u;
    CHECK(pdos_pend_start(s, 2, 0u, 3u) == 0 && last_log(PDOS_PL_REFUSE, PDOS_PF_ACTS),
          "a step of more than %d acts: refused", PDOS_STEP_ACTS);
    s[1] = step(PDOS_PR_MZ_SEL, 1, 0, PDOS_A_OWN, PDOS_A_NONE, 0);
    CHECK(pdos_pend_start(s, 2, 0u, 3u) == 0 && last_log(PDOS_PL_REFUSE, PDOS_PF_ACT),
          "OWN (the user's own press) is never queued: refused");
    s[1] = step(PDOS_PR_MZ_SEL, 1, 0, PDOS_A_NONE, PDOS_A_NONE, 0);
    s[1].n = 1u;
    CHECK(pdos_pend_start(s, 2, 0u, 3u) == 0 && last_log(PDOS_PL_REFUSE, PDOS_PF_ACT), "an act NONE: refused");
    s[1] = step(PDOS_PR_DLG_OPEN, 144, 0, PDOS_A_RETURN, PDOS_A_NONE, 0);
    CHECK(pdos_pend_start(s, 2, 0u, 3u) == 0 && last_log(PDOS_PL_REFUSE, PDOS_PF_PRED),
          "a predicate the D4 state source cannot tell (DLG_OPEN): refused");
    s[1].pred = PDOS_PR_COUNT;
    CHECK(pdos_pend_start(s, 2, 0u, 3u) == 0 && last_log(PDOS_PL_REFUSE, PDOS_PF_PRED), "an unknown predicate: refused");
    st_set(K_ALL, PDOS_CS_TITLE, 0, 0, PDOS_MZ_NONE, -1);
    s[1] = step(PDOS_PR_DLG_OPEN, 144, 0, PDOS_A_RETURN, PDOS_A_NONE, 0);
    CHECK(pdos_pend_start(s, 2, 0u, 3u) == 1 && stats().refused == 9u && stats().starts == 2u,
          "with a source that tells it (D5): kept");
    pdos_pend_set_state(NULL);
    pdos_pend_cancel(PDOS_PC_ACTION, 4u);
    CHECK(pdos_pend_start(s, 2, 0u, 5u) == 0 && !pdos_pend_active()->active,
          "the default source (the sequencer, D4) tells NONE, MZ_READY and MZ_SEL only: DLG_OPEN refused");
    s[1] = step(PDOS_PR_MZ_SEL, 1, 0, PDOS_A_RETURN, PDOS_A_NONE, 0);
    CHECK(pdos_pend_start(s, 2, 0u, 5u) == 1, "and MZ_READY, MZ_SEL kept");
    pdos_pend_set_state(st_fn);
    pdos_pend_reset();
    CHECK(!pdos_pend_active()->active && stats().starts == 0u && stats().refused == 0u, "pdos_pend_reset: nothing kept");
}

static void a_release(void)
{
    PdosStep s[2];
    a_setup();
    s[0] = step(PDOS_PR_MZ_READY, PDOS_MZ_TITLE, 0, PDOS_A_LETTER, PDOS_A_RETURN, 2);
    CHECK(pdos_pend_start(s, 1, 7u, 1000u) == 1 && pdos_pend_active()->active && pdos_pend_active()->fresh &&
              pdos_pend_active()->row == 7u && pdos_pend_active()->armed_us == 1000u,
          "a start: active, armed at the action's sync, fresh");
    CHECK(rel(1000u) == 0 && pdos_pend_active()->active && !pdos_pend_active()->fresh,
          "C.13.2: the start's own sync releases nothing (its first step was the filter's)");
    st_set(K_D4, PDOS_CS_TITLE, 0, 0, PDOS_MZ_NONE, -1);
    CHECK(rel(2000u) == 0 && pdos_pend_active()->active, "the title MenuZ not entered: nothing, still waiting");
    st_set(K_D4, PDOS_CS_TITLE, 1, 0, PDOS_MZ_TITLE, -1);
    CHECK(rel(2500u) == 0 && pdos_pend_active()->active, "entered, not yet in its key poll: nothing");
    st_set(K_D4, PDOS_CS_TITLE, 1, 1, PDOS_MZ_TITLE, 0);
    CHECK(rel(3000u) == 4 && is_letter_return('P', 0x19u) && user_kinds() && !pdos_pend_active()->active,
          "MZ_READY(title) holds: item 2's letter P (press, release) and Return, frame 0; the translation done");
    CHECK(stats().releases == 1u && stats().done == 1u && stats().events == 4u && g_ln == 3 &&
              g_lkinds[0] == PDOS_PL_START && g_lkinds[1] == PDOS_PL_RELEASE && g_lkinds[2] == PDOS_PL_DONE,
          "logged: start, release, done");
    CHECK(rel(4000u) == 0, "nothing afterwards");
    /* one step per sync */
    s[0] = step(PDOS_PR_MZ_READY, PDOS_MZ_TITLE, 0, PDOS_A_CLICK, PDOS_A_NONE, 3);
    s[1] = step(PDOS_PR_MZ_SEL, 3, 0, PDOS_A_RETURN, PDOS_A_NONE, 3);
    st_set(K_D4, PDOS_CS_TITLE, 1, 1, PDOS_MZ_TITLE, 3);
    (void)pdos_pend_start(s, 2, 7u, 5000u);
    CHECK(rel(5000u) == 0, "two steps whose predicates both hold: nothing at the start's sync");
    CHECK(rel(5100u) == 3 && rev_at(0, HOST_EV_MOUSEMOVE, 1000 + PDOS_I5_C, 0x303) &&
              rev_at(1, HOST_EV_LBUTTONDOWN, 1000 + PDOS_I5_C, 0x303) && rev_at(2, HOST_EV_LBUTTONUP, 1000 + PDOS_I5_C, 0x303) &&
              g_rout[1].buttons == 1u && g_rout[2].buttons == 0u && user_kinds() && pdos_pend_active()->active &&
              pdos_pend_active()->cur == 1u && pdos_pend_active()->armed_us == 5100u,
          "the first: a click on item 3's control (class C), the second armed at this sync");
    CHECK(rel(5200u) == 2 && is_return() && !pdos_pend_active()->active, "the second at the next sync: Return");
}

static void a_predicates(void)
{
    PdosStep s;
    a_setup();
    s = step(PDOS_PR_NONE, 0, 0, PDOS_A_RETURN, PDOS_A_NONE, 0);
    st_set(0u, PDOS_CS_BOOT, 0, 0, 0, -1);
    CHECK(pdos_pend_holds(&s, &g_st) == 0, "a source telling nothing: no predicate holds (pdos_pend_holds reads `known`)");
    st_set(K_D4, PDOS_CS_BOOT, 0, 0, 0, -1);
    CHECK(pdos_pend_holds(&s, &g_st) == 1, "NONE: always");
    s = step(PDOS_PR_MZ_READY, PDOS_MZ_TITLE, 0, PDOS_A_RETURN, PDOS_A_NONE, 0);
    st_set(K_D4, PDOS_CS_TITLE, 0, 1, PDOS_MZ_TITLE, 0);
    CHECK(!pdos_pend_holds(&s, &g_st), "MZ_READY: not while MenuZ is not entered");
    st_set(K_D4, PDOS_CS_TITLE, 1, 0, PDOS_MZ_TITLE, 0);
    CHECK(!pdos_pend_holds(&s, &g_st), "MZ_READY: not before its key poll");
    st_set(K_D4, PDOS_CS_TITLE, 1, 1, PDOS_MZ_OTHER, 0);
    CHECK(!pdos_pend_holds(&s, &g_st), "MZ_READY(title): not another kind's MenuZ");
    st_set(K_D4, PDOS_CS_TITLE, 1, 1, PDOS_MZ_TITLE, -1);
    CHECK(!pdos_pend_holds(&s, &g_st), "MZ_READY: not without a readable selection");
    st_set(K_D4, PDOS_CS_TITLE, 1, 1, PDOS_MZ_TITLE, 0);
    CHECK(pdos_pend_holds(&s, &g_st), "MZ_READY(title): entered, in its key poll, a selection");
    s = step(PDOS_PR_MZ_READY, PDOS_MZ_SETUP, 2, PDOS_A_RETURN, PDOS_A_NONE, 0);
    st_set(K_D4, PDOS_CS_SETUP, 1, 1, PDOS_MZ_SETUP, 0);
    g_st.setup_step = 2u;
    CHECK(pdos_pend_holds(&s, &g_st), "MZ_READY(setup, 2): at setup step 2");
    g_st.setup_step = 1u;
    CHECK(!pdos_pend_holds(&s, &g_st), "MZ_READY(setup, 2): not at step 1");
    s = step(PDOS_PR_MZ_SEL, 3, 0, PDOS_A_RETURN, PDOS_A_NONE, 0);
    st_set(K_D4, PDOS_CS_TITLE, 1, 1, PDOS_MZ_TITLE, 3);
    CHECK(pdos_pend_holds(&s, &g_st), "MZ_SEL(3): the selection 3 at the key poll");
    g_st.mz_sel = 2;
    CHECK(!pdos_pend_holds(&s, &g_st), "MZ_SEL(3): not at 2");
    st_set(K_D4, PDOS_CS_TITLE, 1, 0, PDOS_MZ_TITLE, 3);
    CHECK(!pdos_pend_holds(&s, &g_st), "MZ_SEL(3): not outside the key poll");
    s = step(PDOS_PR_DLG_OPEN, 144, 0, PDOS_A_RETURN, PDOS_A_NONE, 0);
    st_set(K_ALL, PDOS_CS_SETUP, 0, 0, 0, -1);
    g_st.dlg = 144;
    CHECK(pdos_pend_holds(&s, &g_st), "DLG_OPEN(144): dialog 144 open and enabled");
    g_st.dlg = 139;
    CHECK(!pdos_pend_holds(&s, &g_st), "DLG_OPEN(144): not another dialog");
    g_st.dlg = 144;
    g_st.known = K_D4;
    CHECK(!pdos_pend_holds(&s, &g_st), "DLG_OPEN with a source that cannot tell it: never");
    s = step(PDOS_PR_EDIT_FOCUS, 0, 0, PDOS_A_RETURN, PDOS_A_NONE, 0);
    st_set(K_ALL, PDOS_CS_SETUP, 0, 0, 0, -1);
    CHECK(!pdos_pend_holds(&s, &g_st), "EDIT_FOCUS: not without the focus");
    g_st.edit_focus = 1u;
    CHECK(pdos_pend_holds(&s, &g_st), "EDIT_FOCUS: control 450 focused");
    s = step(PDOS_PR_CURSOR, 5, 0, PDOS_A_RETURN, PDOS_A_NONE, 0);
    g_st.cursor = 5;
    CHECK(pdos_pend_holds(&s, &g_st), "CURSOR(5): the core's cursor 5");
    g_st.cursor = 4;
    CHECK(!pdos_pend_holds(&s, &g_st), "CURSOR(5): not 4");
    s = step(PDOS_PR_STACK_WOKEN, 2, 0, PDOS_A_RETURN, PDOS_A_NONE, 0);
    CHECK(!pdos_pend_holds(&s, &g_st), "STACK_WOKEN(2): no wake yet");
    g_st.stack_row = 2;
    CHECK(pdos_pend_holds(&s, &g_st), "STACK_WOKEN(2): woken with row 2");
    s.pred = PDOS_PR_COUNT;
    CHECK(!pdos_pend_holds(&s, &g_st) && !pdos_pend_lost(&s, &g_st), "an unknown predicate: neither holds nor lost");
}

static void a_lost(void)
{
    PdosStep s;
    uint32_t d0;
    static const uint8_t keep[3] = {PDOS_CS_BOOT, PDOS_CS_INTRO, PDOS_CS_TITLE};
    static const uint8_t lose[6] = {PDOS_CS_LOAD, PDOS_CS_CUSTOM, PDOS_CS_HOF, PDOS_CS_OUTRO, PDOS_CS_BIRTH, PDOS_CS_PLAY};
    int i;
    int ok = 1;
    a_setup();
    s = step(PDOS_PR_MZ_READY, PDOS_MZ_TITLE, 0, PDOS_A_RETURN, PDOS_A_NONE, 0);
    for (i = 0; i < 3; i++) {
        st_set(K_D4, keep[i], 0, 0, 0, -1);
        ok = ok && !pdos_pend_lost(&s, &g_st);
    }
    for (i = 0; i < 6; i++) {
        st_set(K_D4, lose[i], 0, 0, 0, -1);
        ok = ok && pdos_pend_lost(&s, &g_st);
    }
    CHECK(ok, "MZ_READY(title): kept in BOOT, INTRO and TITLE; lost in a branch, the outro, Birth or play");
    s = step(PDOS_PR_MZ_READY, PDOS_MZ_SETUP, 0, PDOS_A_RETURN, PDOS_A_NONE, 0);
    st_set(K_D4, PDOS_CS_BIRTH, 0, 0, 0, -1);
    ok = !pdos_pend_lost(&s, &g_st);
    g_st.scene = PDOS_CS_SETUP;
    ok = ok && !pdos_pend_lost(&s, &g_st);
    g_st.scene = PDOS_CS_PLAY;
    CHECK(ok && pdos_pend_lost(&s, &g_st), "MZ_READY(setup): kept in Birth and the setup, lost in play");
    s = step(PDOS_PR_MZ_SEL, 3, 0, PDOS_A_RETURN, PDOS_A_NONE, 0);
    st_set(K_D4, PDOS_CS_TITLE, 1, 1, PDOS_MZ_TITLE, 1);
    ok = !pdos_pend_lost(&s, &g_st);
    g_st.mz_active = 0u;
    CHECK(ok && pdos_pend_lost(&s, &g_st), "MZ_SEL: lost once its MenuZ has exited");
    /* through the release */
    s = step(PDOS_PR_MZ_READY, PDOS_MZ_TITLE, 0, PDOS_A_LETTER, PDOS_A_RETURN, 1);
    st_set(K_D4, PDOS_CS_INTRO, 0, 0, 0, -1);
    (void)pdos_pend_start(&s, 1, 3u, 1000u);
    (void)rel(1000u);
    d0 = pdos_diag_count(PDOS_DIAG_PEND_CANCEL);
    g_st.scene = PDOS_CS_BIRTH;
    g_st.mz_active = g_st.mz_ready = 1u;
    g_st.mz_kind = PDOS_MZ_TITLE;
    g_st.mz_sel = 0;
    CHECK(rel(2000u) == 0 && !pdos_pend_active()->active && cancels(PDOS_PC_STATE) == 1u &&
              pdos_diag_count(PDOS_DIAG_PEND_CANCEL) == d0 + 1u && last_log(PDOS_PL_CANCEL, PDOS_PC_STATE),
          "the core in Birth while MZ_READY(title) waits: cancelled (state), never released, pend_cancel counted");
}

static void a_timeout(void)
{
    PdosStep s[2];
    uint64_t t0 = 5000000u;
    uint32_t d0;
    a_setup();
    s[0] = step(PDOS_PR_MZ_READY, PDOS_MZ_TITLE, 0, PDOS_A_LETTER, PDOS_A_RETURN, 1);
    st_set(K_D4, PDOS_CS_INTRO, 0, 0, 0, -1);
    (void)pdos_pend_start(s, 1, 3u, t0);
    (void)rel(t0);
    CHECK(rel(t0 + PDOS_PEND_LIMIT_US) == 0 && pdos_pend_active()->active, "waiting exactly 10 s: still waiting");
    d0 = pdos_diag_count(PDOS_DIAG_PEND_CANCEL);
    st_set(K_D4, PDOS_CS_TITLE, 1, 1, PDOS_MZ_TITLE, 0);
    CHECK(rel(t0 + PDOS_PEND_LIMIT_US + 1u) == 0 && !pdos_pend_active()->active &&
              cancels(PDOS_PC_TIMEOUT) == 1u && pdos_diag_count(PDOS_DIAG_PEND_CANCEL) == d0 + 1u &&
              last_log(PDOS_PL_CANCEL, PDOS_PC_TIMEOUT),
          "P22: more than 10 s: cancelled even though the predicate now holds; it never produces input");
    CHECK(rel(t0 + PDOS_PEND_LIMIT_US + 2u) == 0, "and nothing later");
    st_set(K_D4, PDOS_CS_INTRO, 0, 0, 0, -1);
    (void)pdos_pend_start(s, 1, 3u, t0);
    (void)rel(t0);
    st_set(K_D4, PDOS_CS_TITLE, 1, 1, PDOS_MZ_TITLE, 0);
    CHECK(rel(t0 + PDOS_PEND_LIMIT_US) == 4 && is_letter_return('L', 0x26u), "the predicate at exactly 10 s: released");
    /* each step's limit runs from its own arming */
    s[0] = step(PDOS_PR_MZ_READY, PDOS_MZ_TITLE, 0, PDOS_A_CLICK, PDOS_A_NONE, 3);
    s[1] = step(PDOS_PR_MZ_SEL, 3, 0, PDOS_A_RETURN, PDOS_A_NONE, 3);
    st_set(K_D4, PDOS_CS_TITLE, 1, 1, PDOS_MZ_TITLE, 0);
    (void)pdos_pend_start(s, 2, 9u, t0);
    (void)rel(t0);
    CHECK(rel(t0 + 9000000u) == 3 && pdos_pend_active()->armed_us == t0 + 9000000u, "the click at 9 s re-arms");
    CHECK(rel(t0 + 9000000u + PDOS_PEND_LIMIT_US) == 0 && pdos_pend_active()->active,
          "the second step 10 s after its arming: still waiting (19 s after the action)");
    CHECK(rel(t0 + 9000001u + PDOS_PEND_LIMIT_US) == 0 && !pdos_pend_active()->active &&
              cancels(PDOS_PC_TIMEOUT) == 2u,
          "and cancelled just after");
}

static void a_resolve(void)
{
    PdosStep s;
    a_setup();
    st_set(K_D4, PDOS_CS_TITLE, 1, 1, PDOS_MZ_TITLE, 0);
    s = step(PDOS_PR_MZ_READY, PDOS_MZ_TITLE, 0, PDOS_A_LETTER, PDOS_A_RETURN, 1);
    (void)pdos_pend_start(&s, 1, 3u, 1000u);
    (void)rel(1000u);
    g_menu_ok = 0;
    CHECK(rel(2000u) == 0 && !pdos_pend_active()->active && cancels(PDOS_PC_STATE) == 1u,
          "a step that cannot be resolved at its release (no MenuZ items): cancelled (state), nothing posted");
    g_menu_ok = 1;
    s = step(PDOS_PR_MZ_READY, PDOS_MZ_TITLE, 0, PDOS_A_CLICK, PDOS_A_CLICK, 1);
    s.act[2].kind = PDOS_A_CLICK;
    s.act[2].arg = 1;
    s.act[3].kind = PDOS_A_CLICK;
    s.act[3].arg = 1;
    s.n = 4u;
    (void)pdos_pend_start(&s, 1, 3u, 3000u);
    (void)rel(3000u);
    CHECK(rel(4000u) == 0 && !pdos_pend_active()->active && cancels(PDOS_PC_OVERFLOW) == 1u &&
              last_log(PDOS_PL_CANCEL, PDOS_PC_OVERFLOW),
          "a step of 12 events (four clicks) > %d: cancelled (overflow), nothing partial", PDOS_PEND_EVENTS);
    s = step(PDOS_PR_MZ_READY, PDOS_MZ_TITLE, 0, PDOS_A_LETTER, PDOS_A_RETURN, 1);
    (void)pdos_pend_start(&s, 1, 3u, 5000u);
    (void)rel(5000u);
    memset(g_rout, 0, sizeof g_rout);
    g_rn = pdos_pend_release(g_rout, 3, 6000u);
    CHECK(g_rn == 0 && pdos_pend_active()->active, "room for 3 of its 4 events: nothing now, the step waits");
    CHECK(rel(7000u) == 4 && is_letter_return('L', 0x26u), "with room: released whole");
}

static void a_cancel_action(void)
{
    PdosStep s;
    HostEvent e;
    HostEvent out[OUT_MAX];
    uint32_t d0;
    a_setup();
    st_set(K_D4, PDOS_CS_INTRO, 0, 0, 0, -1);
    s = step(PDOS_PR_MZ_READY, PDOS_MZ_TITLE, 0, PDOS_A_LETTER, PDOS_A_RETURN, 1);
    pdos_pend_cancel(PDOS_PC_ACTION, 1u);
    CHECK(cancels(PDOS_PC_ACTION) == 0u && g_ln == 0, "a cancellation with nothing waiting: nothing");
    (void)pdos_pend_start(&s, 1, 3u, 1000u);
    d0 = pdos_diag_count(PDOS_DIAG_PEND_CANCEL);
    pdos_pend_cancel(PDOS_PC_ACTION, 1500u);
    CHECK(!pdos_pend_active()->active && cancels(PDOS_PC_ACTION) == 1u &&
              pdos_diag_count(PDOS_DIAG_PEND_CANCEL) == d0 && last_log(PDOS_PL_CANCEL, PDOS_PC_ACTION),
          "another user action: cancelled, not a diagnostic (an ordinary outcome)");
    /* through the filter stage (C.13.4): frames 0, 3 and 4 in the note; 1 and 2 in the filter */
    memset(&e, 0, sizeof e);
    (void)pdos_pend_start(&s, 1, 3u, 2000u);
    e.type = HOST_EV_KEYUP;
    e.vk = 0x41u;
    e.frame = PDOS_EVF_WINDOWS;
    (void)pdos_adapt_note(&e);
    e.type = HOST_EV_MOUSEMOVE;
    (void)pdos_adapt_note(&e);
    CHECK(pdos_pend_active()->active, "a key release and a move on frame 0: no cancellation");
    e.type = HOST_EV_KEYDOWN;
    (void)pdos_adapt_note(&e);
    CHECK(!pdos_pend_active()->active, "a key press on frame 0 (the Windows profile after a switch): cancelled");
    (void)pdos_pend_start(&s, 1, 3u, 2100u);
    e.type = HOST_EV_KEYDOWN;
    e.frame = PDOS_EVF_WINDOWS;
    (void)pdos_adapt_note(&e);
    CHECK(pdos_pend_active()->active, "its auto-repeat (the key still down): no cancellation");
    e.type = HOST_EV_KEYUP;
    (void)pdos_adapt_note(&e);
    e.type = HOST_EV_CHAR;
    e.ch = 0x8061u;
    (void)pdos_adapt_note(&e);
    CHECK(!pdos_pend_active()->active, "a character on frame 0: cancelled");
    (void)pdos_pend_start(&s, 1, 3u, 2200u);
    memset(&e, 0, sizeof e);
    e.type = HOST_EV_LBUTTONDOWN;
    e.buttons = 1u;
    e.frame = PDOS_EVF_LAYER;
    (void)pdos_adapt_note(&e);
    CHECK(!pdos_pend_active()->active, "a press on the map layer (frame 3): cancelled");
    e.type = HOST_EV_LBUTTONUP;
    e.buttons = 0u;
    (void)pdos_adapt_note(&e);
    (void)pdos_pend_start(&s, 1, 3u, 2300u);
    e.type = HOST_EV_RBUTTONDOWN;
    e.buttons = 2u;
    e.frame = PDOS_EVF_RING;
    (void)pdos_adapt_note(&e);
    CHECK(!pdos_pend_active()->active, "a press on a ring square (frame 4): cancelled");
    e.type = HOST_EV_RBUTTONUP;
    e.buttons = 0u;
    (void)pdos_adapt_note(&e);
    (void)pdos_pend_start(&s, 1, 3u, 2400u);
    memset(&e, 0, sizeof e);
    e.type = HOST_EV_KEYDOWN;
    e.vk = 0x58u;
    e.scan = 0x2Du;
    e.ch = 0x8078u;
    e.frame = PDOS_EVF_N;
    CHECK(pdos_adapt_filter(&e, out, OUT_MAX) == 1 && !pdos_pend_active()->active,
          "a key press on the N canvas (frame 1): cancelled before its own decision (I-none/key passes it)");
    e.type = HOST_EV_KEYUP;
    (void)pdos_adapt_filter(&e, out, OUT_MAX);
    (void)pdos_pend_start(&s, 1, 3u, 2500u);
    e.type = HOST_EV_KEYDOWN;
    e.frame = PDOS_EVF_A;
    CHECK(pdos_adapt_filter(&e, out, OUT_MAX) == 1 && !pdos_pend_active()->active, "on the A canvas (frame 2): cancelled");
    e.type = HOST_EV_KEYUP;
    (void)pdos_adapt_filter(&e, out, OUT_MAX);
    CHECK(cancels(PDOS_PC_ACTION) == 7u, "seven cancellations by user actions");
}

/* I1 (C.13.5): no translation without a user action; time alone releases nothing; a translation starts only in
 * the filter's decision of a user action, with that action's ordinal */
static void a_i1(void)
{
    PdosAdaptHooks h;
    HostEvent e;
    HostEvent out[OUT_MAX];
    uint64_t t;
    int produced = 0;
    a_setup();
    st_set(K_D4, PDOS_CS_TITLE, 1, 1, PDOS_MZ_TITLE, 0);
    for (t = 0u; t <= 30000000u; t += 16667u) {
        produced += rel(t);
    }
    CHECK(produced == 0 && stats().starts == 0u && stats().releases == 0u,
          "30 s of syncs with the core's MenuZ ready and no user action: nothing produced (the auto-continue off)");
    memset(&h, 0, sizeof h);
    h.now_us = h_now;
    h.scene = h_scene_pan;
    h.view_key = h_view_key;
    h.view_row = h_view_row;
    h.menu = h_menu;
    h.movie = h_movie;
    h.point = h_point;
    pdos_adapt_set_hooks(&h);
    st_set(K_D4, PDOS_CS_INTRO, 0, 0, 0, -1);
    g_now = 5000000u;
    memset(&e, 0, sizeof e);
    e.type = HOST_EV_KEYDOWN;
    e.vk = 0x4Eu;
    e.scan = 0x31u;
    e.ch = 0x806Eu;
    e.frame = PDOS_EVF_N;
    CHECK(pdos_adapt_filter(&e, out, OUT_MAX) == 1 && out[0].type == HOST_EV_KEYDOWN && out[0].vk == 0x4Eu &&
              pdos_pend_active()->active && pdos_pend_active()->n == 1u &&
              pdos_pend_active()->step[0].pred == PDOS_PR_MZ_READY && pdos_pend_active()->step[0].arg == PDOS_MZ_TITLE &&
              pdos_pend_active()->action == pdos_adapt_actions() && pdos_pend_active()->armed_us == g_now,
          "the user's N in the pan (core in its intro): its press passes, one step waits for the ready title MenuZ, "
          "with the action's ordinal (%u) and its sync's time", (unsigned)pdos_adapt_actions());
    e.type = HOST_EV_KEYUP;
    CHECK(pdos_adapt_filter(&e, out, OUT_MAX) == 1 && out[0].type == HOST_EV_KEYUP, "its release passes (pairing)");
    pdos_pend_cancel(PDOS_PC_ACTION, g_now);
}

/* C.13.6 examples 4 and 6 on synthetic states (their rows are D5's and D6's) */
static void a_worked_synthetic(void)
{
    PdosStep s;
    a_setup();
    /* 4: a choice on the T4 setup page, the core still in Birth: [NONE] the key passed by the filter (the core's
     * Birth skip); [MZ_READY setup 0] item k's letter and Return */
    s = step(PDOS_PR_MZ_READY, PDOS_MZ_SETUP, 0, PDOS_A_LETTER, PDOS_A_RETURN, 3);
    st_set(K_D4, PDOS_CS_BIRTH, 0, 0, 0, -1);
    (void)pdos_pend_start(&s, 1, 11u, 100000u);
    CHECK(rel(100000u) == 0 && rel(200000u) == 0 && pdos_pend_active()->active,
          "example 4: the core still in Birth after its skip: waiting");
    st_set(K_D4, PDOS_CS_SETUP, 1, 0, PDOS_MZ_SETUP, -1);
    CHECK(rel(300000u) == 0 && pdos_pend_active()->active, "at the setup, its MenuZ entered: waiting");
    st_set(K_D4, PDOS_CS_SETUP, 1, 1, PDOS_MZ_SETUP, 0);
    CHECK(rel(400000u) == 4 && is_letter_return('C', 0x2Eu) && !pdos_pend_active()->active,
          "the setup MenuZ (step 0) in its key poll: item 3's letter C and Return");
    /* 6: the unit stack (P26): [NONE] a click on row r; [STACK_WOKEN r] Return */
    s = step(PDOS_PR_STACK_WOKEN, 2, 0, PDOS_A_RETURN, PDOS_A_NONE, 0);
    st_set(K_ALL, PDOS_CS_PLAY, 0, 0, 0, -1);
    (void)pdos_pend_start(&s, 1, 12u, 500000u);
    (void)rel(500000u);
    g_st.stack_row = 1;
    CHECK(rel(600000u) == 0 && pdos_pend_active()->active, "example 6: the stack list woken with another row: waiting");
    g_st.stack_row = 2;
    CHECK(rel(700000u) == 2 && is_return() && !pdos_pend_active()->active, "woken with row 2: Return");
}

/* ---- part B: the real sequencer -------------------------------------------------------------------------- */
static void probe(uint16_t id, int phase, uint32_t ra, uint64_t t)
{
    ObsProbe p = pdos_mkprobe(id, phase, ra, t);
    pdos_profile.on_probe(&p);
}

static void ticks(uint64_t from, uint64_t to)
{
    uint64_t t;
    for (t = from; t <= to; t += TICK) {
        pdos_profile.advance(t);
    }
    pdos_profile.advance(to);
}

static uint64_t at_s(double s)
{
    return T0 + (uint64_t)(s * 1000000.0);
}

static void seq_start(void)
{
    ObsEvent e = pdos_mkevent(OBS_DLG_CREATE, MOVIE, T0 + 200u);
    pdos_profile.reset();
    pdos_adapt_set_pend(pdos_pend_ops());
    pdos_pend_set_state(NULL);
    pdos_pend_set_log(log_fn, NULL);
    g_ln = 0;
    g_sel = -1;
    g_ax = 0u;
    probe(OBS_P_RunIntroAndTitleMenu, OBS_ENTER, RA_ANY, T_MENU);
    probe(OBS_P_CreateSequencePlayer, OBS_ENTER, RA_T0, T0);
    probe(OBS_P_GR_DialogOpen, OBS_ENTER, RA_MOVIE_DLG, T0 + 100u);
    e.u.create.tmpl = 148;
    pdos_profile.on_event(&e);
    g_ax = MOVIE;
    probe(OBS_P_GR_DialogOpen, OBS_EXIT, RA_MOVIE_DLG, T0 + 300u);
    g_ax = 0u;
}

static void core_title(uint64_t t, int ready, int sel)
{
    probe(OBS_P_GR_DialogOpen, OBS_ENTER, RA_TITLE_DLG, t);
    probe(OBS_P_GR_DialogOpen, OBS_EXIT, RA_TITLE_DLG, t + 1000u);
    if (ready) {
        probe(OBS_P_MenuZ, OBS_ENTER, RA_MZ_TITLE, t + 2000u);
        g_sel = sel;
        probe(OBS_P_IsKeyPending, OBS_ENTER, RA_KEYPOLL, t + 3000u);
    }
}

static HostEvent g_out[OUT_MAX];
static int g_n;

static int run(uint16_t type, uint16_t vk, uint16_t scan, uint16_t ch, int x, int y, uint16_t buttons, uint8_t frame)
{
    HostEvent e;
    memset(&e, 0, sizeof e);
    e.type = type;
    e.vk = vk;
    e.scan = scan;
    e.ch = ch;
    e.x = (int16_t)x;
    e.y = (int16_t)y;
    e.buttons = buttons;
    e.frame = frame;
    memset(g_out, 0, sizeof g_out);
    if (frame == PDOS_EVF_N || frame == PDOS_EVF_A || pdos_adapt_note(&e)) {
        g_n = pdos_adapt_filter(&e, g_out, OUT_MAX);
    } else {
        g_out[0] = e;                                /* frames 0, 3: the identity (input.c) */
        g_n = 1;
    }
    return g_n;
}

static int row_is(const char *id)
{
    const PdosAdaptRow *r = pdos_adapt_last_row();
    return r != NULL && strcmp(r->id, id) == 0;
}

static int row_y(const PdosMenuBox *b, int k)
{
    return b->y + 4 + (k + b->first_item) * b->h + b->h / 2;
}

/* example 1: N in the DOS pan with the core at its ready title: S and Return at once, nothing queued; the DOS
 * intro ends; the core's New Game, outro and Birth abandon the DOS dissolve with its finish (C.6.6) */
static void b_example1(void)
{
    seq_start();
    ticks(T0, at_s(29.0));
    core_title(at_s(29.0), 1, 0);
    ticks(at_s(29.0), at_s(30.0));
    g_now = at_s(30.0);
    CHECK(run(HOST_EV_KEYDOWN, 0x4Eu, 0x31u, 0x806Eu, 0, 0, 0u, PDOS_EVF_N) == 4 && row_is("I-intro/shortcut/core-title") &&
              g_out[0].vk == 'S' && g_out[2].vk == 0x0Du && !pdos_pend_active()->active && stats().starts == 0u,
          "example 1: N in the pan, the core at its ready title: S and Return released by the filter at once, "
          "nothing queued");
    CHECK(run(HOST_EV_KEYUP, 0x4Eu, 0x31u, 0u, 0, 0, 0u, PDOS_EVF_N) == 0 && rel(g_now) == 0,
          "the N release consumed; the sync's pending release gives nothing");
    ticks(at_s(30.0), at_s(30.5));
    g_ax = 0u;
    probe(OBS_P_MenuZ, OBS_EXIT, RA_MZ_TITLE, at_s(30.5));
    probe(OBS_P_SeekSequence, OBS_ENTER, RA_OUTRO, at_s(30.6));
    ticks(at_s(30.5), at_s(31.0));
    probe(OBS_P_SeekSequence, OBS_ENTER, RA_BIRTH, at_s(31.0));
    CHECK(pdos_seq_core()->scene == PDOS_CS_BIRTH && !pdos_tl_running(pdos_seq_intro()) && rel(at_s(31.0)) == 0,
          "the core chose New Game and started Birth: the DOS intro finished (C.6.6), nothing released");
}

/* example 2: N in the DOS pan with the core in its intro: the press passes (the core's skip); at the core's
 * ready title MenuZ, S and Return */
static void b_example2(void)
{
    seq_start();
    ticks(T0, at_s(5.0));
    g_now = at_s(5.0);
    CHECK(run(HOST_EV_KEYDOWN, 0x4Eu, 0x31u, 0x806Eu, 0, 0, 0u, PDOS_EVF_N) == 1 && g_out[0].vk == 0x4Eu &&
              g_out[0].frame == 0u && row_is("I-intro/shortcut/core-intro") && pdos_pend_active()->active &&
              pdos_pend_active()->step[0].pred == PDOS_PR_MZ_READY,
          "example 2: N in the pan, the core in its intro: its press passes (the skip), [MZ_READY title] waits");
    CHECK(rel(g_now) == 0, "the action's own sync: nothing more");
    CHECK(run(HOST_EV_KEYUP, 0x4Eu, 0x31u, 0u, 0, 0, 0u, PDOS_EVF_N) == 1 && g_out[0].type == HOST_EV_KEYUP,
          "its release passes");
    probe(OBS_P_SetGameCursor, OBS_ENTER, RA_SKIP, at_s(5.02));
    ticks(at_s(5.0), at_s(7.0));
    CHECK(rel(at_s(6.0)) == 0 && rel(at_s(7.0)) == 0 && pdos_pend_active()->active,
          "the core seeking to its title: nothing released, still waiting");
    core_title(at_s(8.5), 0, 0);
    CHECK(rel(at_s(8.6)) == 0 && pdos_pend_active()->active, "dialog 139 open, MenuZ not ready: nothing");
    probe(OBS_P_MenuZ, OBS_ENTER, RA_MZ_TITLE, at_s(8.7));
    g_sel = 0;
    probe(OBS_P_IsKeyPending, OBS_ENTER, RA_KEYPOLL, at_s(8.8));
    CHECK(rel(at_s(8.8)) == 4 && is_letter_return('S', 0x1Fu) && !pdos_pend_active()->active && stats().done == 1u,
          "MenuZ's key poll: S and Return released at that sync (C.13.2)");
}

/* example 3: Return on the DOS title box (T4: the core still in its intro after its skip) */
static void b_example3(void)
{
    const PdosMenuBox *b;
    seq_start();
    ticks(T0, at_s(70.0));
    g_now = at_s(70.0);
    b = pdos_seq_title_box();
    CHECK(b != NULL && pdos_seq_title_state() == PDOS_TB_SHOWN, "example 3: the DOS box shown, the core in its intro (T4)");
    if (b == NULL) {
        return;
    }
    CHECK(run(HOST_EV_KEYDOWN, 0x28u, 0x150u, 0u, 0, 0, 0u, PDOS_EVF_N) == 0 && b->sel == 1 &&
              run(HOST_EV_KEYUP, 0x28u, 0x150u, 0u, 0, 0, 0u, PDOS_EVF_N) == 0,
          "Down: the box's own row 1");
    CHECK(run(HOST_EV_KEYDOWN, 0x0Du, 0x1Cu, 0x800Du, 0, 0, 0u, PDOS_EVF_N) == 1 && g_out[0].vk == 0x0Du &&
              row_is("I-title/return-space/core-intro") && pdos_pend_active()->active &&
              pdos_pend_active()->step[0].pred == PDOS_PR_MZ_READY && pdos_pend_active()->step[0].act[0].arg == 1,
          "Return: passes (the core's skip); item 1's letter and Return wait for the ready title MenuZ");
    (void)rel(g_now);
    CHECK(run(HOST_EV_KEYUP, 0x0Du, 0x1Cu, 0u, 0, 0, 0u, PDOS_EVF_N) == 1, "its release passes");
    core_title(at_s(72.0), 1, 0);
    CHECK(rel(at_s(72.1)) == 4 && is_letter_return('L', 0x26u) && !pdos_pend_active()->active,
          "the core's ready title MenuZ (selection 0): L selects item 1, Return chooses it");
}

/* example 5: a title-box release on row 3 with the core's MenuZ ready: the click at once, Return at MZ_SEL 3 */
static void b_example5(void)
{
    const PdosMenuBox *b;
    seq_start();
    ticks(T0, at_s(70.0));
    core_title(at_s(70.2), 1, 0);
    g_now = at_s(70.5);
    b = pdos_seq_title_box();
    if (b == NULL) {
        CHECK(0, "example 5: no title box");
        return;
    }
    (void)run(HOST_EV_LBUTTONDOWN, 0u, 0u, 0u, b->x + 10, row_y(b, 3), 1u, PDOS_EVF_N);
    CHECK(run(HOST_EV_LBUTTONUP, 0u, 0u, 0u, b->x + 10, row_y(b, 3), 0u, PDOS_EVF_N) == 3 &&
              g_out[1].type == HOST_EV_LBUTTONDOWN && g_out[1].x == 1000 + PDOS_I5_C && g_out[1].y == 0x303 &&
              row_is("I-title/release/core-title") && pdos_pend_active()->active &&
              pdos_pend_active()->step[0].pred == PDOS_PR_MZ_SEL && pdos_pend_active()->step[0].arg == 3,
          "example 5: the release on row 3: a click on item 3's control now, [MZ_SEL 3] Return waits");
    CHECK(rel(g_now) == 0 && rel(g_now + 1000u) == 0 && pdos_pend_active()->active,
          "the click's sync and the next with the selection still 0: nothing");
    g_sel = 3;
    /* D4cF (R4): the step waits for PDOS_PEND_SEL_POLLS key polls after its arming, the selection 3 at the last */
    probe(OBS_P_IsKeyPending, OBS_ENTER, RA_KEYPOLL, g_now + 2000u);
    CHECK(rel(g_now + 2000u) == 0 && pdos_pend_active()->active,
          "D4cF (R4): the first key poll after the click reads selection 3: still waiting (the click may be queued)");
    probe(OBS_P_IsKeyPending, OBS_ENTER, RA_KEYPOLL, g_now + 3000u);
    probe(OBS_P_IsKeyPending, OBS_ENTER, RA_KEYPOLL, g_now + 4000u);
    CHECK(rel(g_now + 4000u) == 0 && pdos_pend_active()->active, "D4cF (R4): the third: still waiting");
    probe(OBS_P_IsKeyPending, OBS_ENTER, RA_KEYPOLL, g_now + 5000u);
    CHECK(rel(g_now + 5000u) == 2 && is_return() && !pdos_pend_active()->active,
          "MenuZ's fourth key poll since the click with selection 3: Return");
}

/* C.15.4 case 12: N in the pan (core in its intro), a profile switch, a Windows key before the release: the
 * note cancels the translation, nothing of it is released afterwards */
static void b_cancel_frames(void)
{
    seq_start();
    ticks(T0, at_s(5.0));
    g_now = at_s(5.0);
    (void)run(HOST_EV_KEYDOWN, 0x4Eu, 0x31u, 0x806Eu, 0, 0, 0u, PDOS_EVF_N);
    (void)rel(g_now);
    (void)run(HOST_EV_KEYUP, 0x4Eu, 0x31u, 0u, 0, 0, 0u, PDOS_EVF_N);
    CHECK(pdos_pend_active()->active, "case 12: the translation waits");
    probe(OBS_P_SetGameCursor, OBS_ENTER, RA_SKIP, at_s(5.02));
    ticks(at_s(5.0), at_s(7.0));
    g_now = at_s(7.0);
    CHECK(run(HOST_EV_KEYDOWN, 0x58u, 0x2Du, 0x8078u, 0, 0, 0u, PDOS_EVF_WINDOWS) == 1 && g_out[0].vk == 0x58u &&
              !pdos_pend_active()->active && cancels(PDOS_PC_ACTION) == 1u,
          "a key on the Windows profile (frame 0, after a switch): the identity, and the translation cancelled");
    (void)run(HOST_EV_KEYUP, 0x58u, 0x2Du, 0u, 0, 0, 0u, PDOS_EVF_WINDOWS);
    core_title(at_s(8.5), 1, 0);
    CHECK(rel(at_s(8.6)) == 0 && rel(at_s(9.0)) == 0 && stats().releases == 0u,
          "the core's ready title MenuZ later: nothing released (no S, Return)");
}

/* the limit with the real sequencer: the core never reaches its title MenuZ within 10 s */
static void b_timeout(void)
{
    seq_start();
    ticks(T0, at_s(5.0));
    g_now = at_s(5.0);
    (void)run(HOST_EV_KEYDOWN, 0x4Eu, 0x31u, 0x806Eu, 0, 0, 0u, PDOS_EVF_N);
    (void)rel(g_now);
    (void)run(HOST_EV_KEYUP, 0x4Eu, 0x31u, 0u, 0, 0, 0u, PDOS_EVF_N);
    ticks(at_s(5.0), at_s(15.0));
    CHECK(rel(at_s(15.0)) == 0 && pdos_pend_active()->active, "10 s after the action: still waiting");
    CHECK(rel(at_s(15.0) + 1u) == 0 && !pdos_pend_active()->active && cancels(PDOS_PC_TIMEOUT) == 1u,
          "just after: cancelled at the limit (P22)");
    core_title(at_s(16.0), 1, 0);
    CHECK(rel(at_s(16.1)) == 0, "the core's ready title MenuZ afterwards: the timeout produced no input");
}

int main(int argc, char **argv)
{
    char dos[1100];
    char full[1100];
    uint32_t r0;
    PdosAdaptHooks h;
    PdosSeqQ q;
    if (argc < 3) {
        printf("usage: test_pdos_pend <gamedata> <outdir>\n");
        return 2;
    }
    r0 = pdos_rand_calls();
    a_refusals();
    a_release();
    a_predicates();
    a_lost();
    a_timeout();
    a_resolve();
    a_cancel_action();
    a_i1();
    a_worked_synthetic();
    pdos_pend_set_state(NULL);
    snprintf(dos, sizeof dos, "%s\\..\\dosdata", argv[1]);
    if (_fullpath(full, dos, sizeof full) != NULL) {
        snprintf(dos, sizeof dos, "%s", full);
    }
    if (hh_set_dos_source(dos) != 0 || pdos_assets_open() != PDOS_OK) {
        CHECK(0, "the DOS copy %s does not open: %s", dos, pdos_assets_message());
        return pdos_check_finish("test_pdos_pend");
    }
    q.ret_ax = q_ax;
    q.menu_sel = q_sel;
    pdos_seq_set_query(&q);
    memset(&h, 0, sizeof h);
    h.now_us = h_now;                /* the scene, the view actions and the movie window: the defaults */
    h.menu = h_menu;
    h.point = h_point;
    pdos_adapt_set_hooks(&h);
    b_example1();
    b_example2();
    b_example3();
    b_example5();
    b_cancel_frames();
    b_timeout();
    CHECK(pdos_rand_calls() == r0, "P0: the pending translations never call the DOS generator (%u calls)",
          (unsigned)(pdos_rand_calls() - r0));
    pdos_pend_set_log(NULL, NULL);
    pdos_adapt_set_hooks(NULL);
    pdos_seq_set_query(NULL);
    pdos_profile.reset();
    pdos_assets_close();
    (void)hh_set_dos_source(NULL);
    return pdos_check_finish("test_pdos_pend");
}
