/*
 * test_pdos_adapt.c - the DOS profile's filter stage of extension D4c1 (present/dos/pdos_adapt.c; prompt 5.6
 * I1..I6, T5; design docs/verify/ext-d1-draft-C.md C.12.1..C.12.6, C.15.2) against the real sequencer: the
 * DOS view at the sync (the default scene of pdos_adapt.c) driven by synthetic probes as test_pdos_seq does,
 * the view actions through pdos_seq_view_key / pdos_seq_title_view_row, the movie window from dialog 148's
 * probe.  Synthetic: the time, the core's MenuZ (its items' windows and letters), the points (I5 is
 * test_pdos_mouse's) and a recording pending-translation queue (D4c2 implements it).  Cases: a key and a
 * click in the pan with the core in its intro pass and end the DOS intro (T5, P25); with the core at its
 * title the key is consumed and still ends the DOS intro (I6); a shortcut with the core's title MenuZ ready
 * becomes the core item's letter and Return and preselects the DOS item (the T4 hold); the title box before
 * the core's MenuZ (T4: Up, Down, the edge, a hotkey and a drag move the box's own row; a release becomes
 * the movie click and two queued steps) and with it ready (Up passes, Space becomes Return, a hotkey the
 * core item's letter, a release a click and a queued Return); the chosen box; a Birth key and click; a
 * scene without a row; the DOS generator never called.  The pictures are read at run time from
 * build\dosdata through E's store (no DOS byte is held).  Usage: test_pdos_adapt <gamedata> <outdir>
 *
 * Extension D4cF (docs/verify/ext-d4c-review.md R1..R6, R8), with D4c2's pending translations (pdos_pend.c)
 * and pdos_pend_release at the syncs: a shortcut whose translation is cancelled by another key before the
 * core's title MenuZ is ready, or by the 10 s limit, leaves the DOS view no hold (the box, R1); held Down at
 * the box's last row and in T4 (R2); the user's direction on D4-3 (which settles R3): a lone Ctrl, Shift, Alt,
 * Caps Lock, Num Lock or Scroll Lock is no key in the DOS intro's pan, logo wait, reveal, hold and dissolve
 * and in the DOS Birth (no DOS key, no skip for the core, no cancellation), each ahead of X leaves X alone,
 * Shift then N in the pan is the shortcut, Alt then N an Alt key, the Windows profile still passes each, a
 * key held across a profile switch keeps its press's decision, a passed click while a consumed Shift is held
 * has no MK_SHIFT;
 * a release on the row the core has selected waits for the fourth key poll before Return (R4); the release
 * of a capture loss in a box drag chooses nothing (R5); a held OWN Return's repeats are consumed on frames 1
 * and 0, and the queued letter and Return wait for the user's release (R6); the release/core-intro row
 * against the real sequencer's states and the core's letter search with a repeated letter and a selection
 * other than 0 (R8).
 *
 * Extension D5P (c): the DOS title box has the five DOS items only (no added Quit row); q is no DOS item in
 * T4 (consumed, the row stays; the last row is reached with v); the core's Quit selected in the Windows
 * graphics leaves the box without a bar, where Return, Space and q are consumed (the DOS title has no quit
 * key) and Up and Down pass (test_d5p_quit).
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

/* the call sites (OBS_CALLSITES rows; as test_pdos_seq.c) */
#define RA_T0 0x11E000A5u            /* CreateSequencePlayer@11E0:00A0 */
#define RA_SKIP 0x11E008D7u          /* SetGameCursor@11E0:08D2: the core's intro skip */
#define RA_TITLE_DLG 0x11E006C5u     /* GR_DialogOpen@11E0:06C0: dialog 139 */
#define RA_MOVIE_DLG 0x11E00044u     /* GR_DialogOpen@11E0:003F: dialog 148, the movie window */
#define RA_MZ_TITLE 0x11E00729u      /* MenuZ@11E0:0724 */
#define RA_BIRTH 0x11E001AAu         /* SeekSequence@11E0:01A5 */
#define RA_ANY 0x11E01234u           /* RunIntroAndTitleMenu's own caller (any) */
#define RA_KEYPOLL 0x12200AA5u       /* IsKeyPending@1220:0AA0: MenuZ's key poll */
#define T_MENU 1000000ull
#define T0 2345678ull
#define TICK 16667ull
#define MOVIE 7u                     /* dialog 148's hwnd in these runs */

/* ---- the synthetic emulation reads --------------------------------------------------------------------- */
static uint64_t g_now;
static uint16_t g_ax;
static int g_sel = -1;               /* the core's g_menuSelection; -1 unreadable */
/* the core's title MenuZ items (synthetic letters; the core's item windows 0x300 + i; D4cF's R8 vector
 * repeats a letter for a while) */
static uint8_t g_first[6] = {'S', 'L', 'P', 'C', 'V', 'Q'};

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

/* ---- a recording pending-translation queue --------------------------------------------------------------- */
static PdosStep g_ps[PDOS_PEND_STEPS];
static int g_pn;
static int g_pstarts;
static int g_pcancels;

static int p_start(const PdosStep *s, int n, uint16_t row, uint64_t now_us)
{
    (void)row;
    (void)now_us;
    g_pstarts++;
    g_pn = n > PDOS_PEND_STEPS ? PDOS_PEND_STEPS : n;
    memcpy(g_ps, s, sizeof g_ps[0] * (size_t)g_pn);
    return 1;
}

static void p_cancel(int why, uint64_t now_us)
{
    (void)why;
    (void)now_us;
    g_pcancels++;
}

static const PdosPendOps g_rec = {p_start, p_cancel};

/* ---- the sequencer through the profile's callbacks ---------------------------------------------------- */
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

/* a fresh profile, RunIntroAndTitleMenu entered, the intro started at T0, the movie window (dialog 148) */
static void seq_start(void)
{
    ObsEvent e = pdos_mkevent(OBS_DLG_CREATE, MOVIE, T0 + 200u);
    pdos_profile.reset();
    g_sel = -1;
    g_ax = 0u;
    g_pn = 0;
    g_pstarts = 0;
    probe(OBS_P_RunIntroAndTitleMenu, OBS_ENTER, RA_ANY, T_MENU);
    probe(OBS_P_CreateSequencePlayer, OBS_ENTER, RA_T0, T0);
    probe(OBS_P_GR_DialogOpen, OBS_ENTER, RA_MOVIE_DLG, T0 + 100u);
    e.u.create.tmpl = 148;
    pdos_profile.on_event(&e);
    g_ax = MOVIE;                    /* GR_DialogOpen's result: the dialog's hwnd */
    probe(OBS_P_GR_DialogOpen, OBS_EXIT, RA_MOVIE_DLG, T0 + 300u);
    g_ax = 0u;
}

/* the core at its title (dialog 139) and, with ready set, its title MenuZ in its key poll with selection sel */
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

/* ---- host events on the N canvas (frame 1) ------------------------------------------------------------ */
static HostEvent g_out[PDOS_PEND_EVENTS + 8];
static int g_n;

static int run(uint16_t type, uint16_t vk, uint16_t scan, uint16_t ch, int x, int y, uint16_t buttons)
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
    e.frame = PDOS_EVF_N;
    memset(g_out, 0, sizeof g_out);
    g_n = pdos_adapt_filter(&e, g_out, PDOS_PEND_EVENTS + 8);
    return g_n;
}

static int kdown(uint16_t vk, uint16_t scan, uint16_t ch)
{
    return run(HOST_EV_KEYDOWN, vk, scan, ch, 0, 0, 0u);
}

static int kup(uint16_t vk, uint16_t scan)
{
    return run(HOST_EV_KEYUP, vk, scan, 0u, 0, 0, 0u);
}

static int row_is(const char *id)
{
    const PdosAdaptRow *r = pdos_adapt_last_row();
    return r != NULL && strcmp(r->id, id) == 0;
}

static int ev_is(int i, uint16_t type, uint16_t vk, uint16_t scan, uint16_t ch)
{
    return i < g_n && g_out[i].type == type && g_out[i].vk == vk && g_out[i].scan == scan && g_out[i].ch == ch &&
           g_out[i].frame == 0u;
}

static int at_is(int i, uint16_t type, int x, int y)
{
    return i < g_n && g_out[i].type == type && g_out[i].x == x && g_out[i].y == y && g_out[i].frame == 0u;
}

/* the frame-1 point of the title box's row k (pdos_menubox_row's inverse, R:1D05:018A..019E) */
static int row_y(const PdosMenuBox *b, int k)
{
    return b->y + 4 + (k + b->first_item) * b->h + b->h / 2;
}

/* ---- tests ---------------------------------------------------------------------------------------------- */
#define VK_X 0x58u
#define SC_X 0x2Du
#define CH_X 0x8078u

/* T5 and P25: a key or a click in the pan with the core in its intro passes (the core's skip) and its DOS key
 * ends the DOS intro; without input the pan goes on */
static void test_intro_skip(void)
{
    uint64_t tk = at_s(10.0);
    seq_start();
    CHECK(pdos_seq_core()->movie_wnd == MOVIE, "the movie window: dialog 148's hwnd (%u)", pdos_seq_core()->movie_wnd);
    ticks(T0, at_s(11.0));
    CHECK(pdos_seq_intro()->wait_kind != PDOS_W_DISSOLVE, "without input the pan runs at 11 s");
    seq_start();
    ticks(T0, tk);
    g_now = tk;
    CHECK(kdown(VK_X, SC_X, CH_X) == 1 && ev_is(0, HOST_EV_KEYDOWN, VK_X, SC_X, CH_X) &&
              row_is("I-intro/key/core-intro") && pdos_seq_intro()->nkeys == 1u,
          "a key in the pan, the core in its intro: passed unchanged (frame 0); the DOS key pending (%d events)", g_n);
    CHECK(kdown(VK_X, SC_X, CH_X) == 1 && ev_is(0, HOST_EV_KEYDOWN, VK_X, SC_X, CH_X) && pdos_adapt_actions() == 1u,
          "its repeat follows the decision (passed), no new action");
    CHECK(kup(VK_X, SC_X) == 1 && ev_is(0, HOST_EV_KEYUP, VK_X, SC_X, 0u), "its release passed");
    ticks(tk, at_s(11.0));
    CHECK(pdos_seq_intro()->wait_kind == PDOS_W_DISSOLVE, "T5: the DOS intro ends (the dissolve at 11 s)");
    /* the click */
    seq_start();
    ticks(T0, tk);
    CHECK(run(HOST_EV_LBUTTONDOWN, 0u, 0u, 0u, 160, 100, 1u) == 2 && at_is(0, HOST_EV_MOUSEMOVE, 1000 + PDOS_I5_X, MOVIE) &&
              g_out[0].buttons == 0u && at_is(1, HOST_EV_LBUTTONDOWN, 1000 + PDOS_I5_X, MOVIE) && g_out[1].buttons == 1u &&
              row_is("I-intro/click/core-intro"),
          "P25: a left press: a move and the press at the movie window (class X), frame 0 (%d events)", g_n);
    CHECK(run(HOST_EV_MOUSEMOVE, 0u, 0u, 0u, 170, 110, 1u) == 0, "a move while held: the core never sees N moves");
    CHECK(run(HOST_EV_LBUTTONUP, 0u, 0u, 0u, 170, 110, 0u) == 1 && at_is(0, HOST_EV_LBUTTONUP, 1000 + PDOS_I5_X, MOVIE),
          "its release where the press went (the pairing rule)");
    ticks(tk, at_s(11.0));
    CHECK(pdos_seq_intro()->wait_kind == PDOS_W_DISSOLVE, "a click ends the DOS intro (P25, C.20-2)");
    g_now = at_s(11.0);
    CHECK(run(HOST_EV_RBUTTONDOWN, 0u, 0u, 0u, 160, 100, 2u) == 0 && row_is("I-intro/other") &&
              run(HOST_EV_RBUTTONUP, 0u, 0u, 0u, 160, 100, 0u) == 0,
          "a right press and its release: consumed");
}

/* I6: the core at its title, a key in the pan is consumed and still ends the DOS intro */
static void test_intro_core_title(void)
{
    uint64_t tk = at_s(10.0);
    seq_start();
    ticks(T0, at_s(9.0));
    core_title(at_s(9.0), 0, 0);
    ticks(at_s(9.0), tk);
    g_now = tk;
    CHECK(kdown(VK_X, SC_X, CH_X) == 0 && row_is("I-intro/key/core-title") && pdos_seq_intro()->nkeys == 1u,
          "the core at its title (dialog 139, MenuZ not ready): the key consumed, the DOS key pending");
    CHECK(kdown(VK_X, SC_X, CH_X) == 0 && kup(VK_X, SC_X) == 0, "its repeat and release consumed");
    ticks(tk, at_s(11.0));
    CHECK(pdos_seq_intro()->wait_kind == PDOS_W_DISSOLVE, "the DOS intro ends");
}

/* a shortcut with the core's title MenuZ ready: the core item's letter and Return at once; the DOS view
 * preselects the item (the T4 hold); then a key in the hold passes */
static void test_shortcut(void)
{
    uint64_t tk = at_s(40.0);
    seq_start();
    ticks(T0, at_s(39.0));
    core_title(at_s(39.0), 1, 0);
    ticks(at_s(39.0), tk);
    g_now = tk;
    CHECK(pdos_seq_core()->mz_ready && pdos_seq_core()->mz_sel == 0, "the core's title MenuZ ready, selection 0");
    CHECK(kdown(0x4Eu, 0x31u, 0x806Eu) == 4 && ev_is(0, HOST_EV_KEYDOWN, 'S', 0x1Fu, 0x8053u) &&
              ev_is(1, HOST_EV_KEYUP, 'S', 0x1Fu, 0u) && ev_is(2, HOST_EV_KEYDOWN, 0x0Du, 0x1Cu, 0x800Du) &&
              ev_is(3, HOST_EV_KEYUP, 0x0Du, 0x1Cu, 0u) && row_is("I-intro/shortcut/core-title") && g_pstarts == 0,
          "'n' in the pan: core item 0's letter (S) and Return, press and release each, nothing queued (%d events)", g_n);
    CHECK(kup(0x4Eu, 0x31u) == 0, "the user's key itself consumed: its release too");
    ticks(tk, at_s(45.0));
    CHECK(pdos_intro_at_title(pdos_seq_intro()) && pdos_intro_preselect(pdos_seq_intro()) == 0 &&
              pdos_seq_title_state() == PDOS_TB_HOLD,
          "the DOS view: title item 0 preselected, no box (the T4 hold)");
    g_now = at_s(45.0);
    CHECK(kdown(VK_X, SC_X, CH_X) == 1 && row_is("I-title/hold-key") && kup(VK_X, SC_X) == 1,
          "a key in the hold: passed (Windows-only), its release too");
    CHECK(run(HOST_EV_LBUTTONDOWN, 0u, 0u, 0u, 10, 10, 1u) == 0 && row_is("I-title/hold-press") &&
              run(HOST_EV_LBUTTONUP, 0u, 0u, 0u, 10, 10, 0u) == 0,
          "a press in the hold: consumed with its release");
}

/* the title box: T4, then the core's MenuZ ready, then its choice */
static void test_box(void)
{
    const PdosMenuBox *b;
    uint64_t t = at_s(70.0);
    int last;
    int k;
    uint32_t pend0;
    seq_start();
    pdos_adapt_set_pend(NULL);
    ticks(T0, t);
    g_now = t;
    b = pdos_seq_title_box();
    CHECK(b != NULL && pdos_seq_title_state() == PDOS_TB_SHOWN && b->sel == 0 && b->nitems == 5 &&
              b->key[b->nitems - 1] == 'V' && memchr(b->key, 'Q', (size_t)b->nitems) == NULL &&
              (b->disabled & 0x0Fu) == 0u,
          "the box at the hand-over, row 0, the core in its intro (T4); the five DOS items, no Quit row (D5P)");
    if (b == NULL || b->nitems < 4) {
        return;
    }
    last = b->nitems - 1;
    CHECK(kdown(0x28u, 0x150u, 0u) == 0 && row_is("I-title/up-down/t4") && b->sel == 1 && kup(0x28u, 0x150u) == 0,
          "T4 Down: consumed; the box's own row moves to 1");
    CHECK(kdown(0x51u, 0x10u, 0x8071u) == 0 && row_is("I-title/key") && b->sel == 1 && kup(0x51u, 0x10u) == 0,
          "T4 q: no DOS item (D5P: no Quit row): consumed, the row stays (1)");
    CHECK(kdown(0x56u, 0x2Fu, 0x8076u) == 0 && row_is("I-title/hotkey/t4") && b->sel == last && kup(0x56u, 0x2Fu) == 0,
          "T4 hotkey v: consumed; the row moves to View Hall of Fame, the last row (%d)", last);
    CHECK(kdown(0x28u, 0x150u, 0u) == 0 && row_is("I-title/edge") && b->sel == last && kup(0x28u, 0x150u) == 0,
          "Down on the last row: consumed, no wrap (R:1D05:020B..0214)");
    CHECK(kdown(0x26u, 0x148u, 0u) == 0 && b->sel == last - 1 && kup(0x26u, 0x148u) == 0, "Up: one row up");
    CHECK(kdown(0x1Bu, 0x01u, 0x801Bu) == 0 && row_is("I-title/escape-alt-right") && kup(0x1Bu, 0x01u) == 0,
          "Escape: consumed");
    /* a drag: the press highlights, the moves follow, the release decides */
    CHECK(run(HOST_EV_LBUTTONDOWN, 0u, 0u, 0u, b->x + 10, row_y(b, 0), 1u) == 0 && row_is("I-title/press") &&
              b->sel == 0,
          "a press in row 0: consumed; the box's own row follows (0)");
    CHECK(run(HOST_EV_MOUSEMOVE, 0u, 0u, 0u, b->x + 10, row_y(b, 2), 1u) == 0 && b->sel == 2, "a move to row 2: 2");
    pend0 = pdos_diag_count(PDOS_DIAG_PEND);
    CHECK(run(HOST_EV_LBUTTONUP, 0u, 0u, 0u, b->x + 10, row_y(b, 2), 0u) == 0 &&
              row_is("I-title/release/core-intro") && pdos_diag_count(PDOS_DIAG_PEND) == pend0 + 1u,
          "the release in row 2 without pending translations (D4c1 alone): consumed whole, PDOS_DIAG_PEND");
    pdos_adapt_set_pend(&g_rec);
    (void)run(HOST_EV_LBUTTONDOWN, 0u, 0u, 0u, b->x + 10, row_y(b, 2), 1u);
    CHECK(run(HOST_EV_LBUTTONUP, 0u, 0u, 0u, b->x + 10, row_y(b, 2), 0u) == 3 &&
              at_is(0, HOST_EV_MOUSEMOVE, 1000 + PDOS_I5_X, MOVIE) && at_is(1, HOST_EV_LBUTTONDOWN, 1000 + PDOS_I5_X, MOVIE) &&
              at_is(2, HOST_EV_LBUTTONUP, 1000 + PDOS_I5_X, MOVIE),
          "with them: the click at the movie window now, the core's intro skip (%d events)", g_n);
    CHECK(g_pstarts == 1 && g_pn == 2 && g_ps[0].pred == PDOS_PR_MZ_READY && g_ps[0].arg == PDOS_MZ_TITLE &&
              g_ps[0].n == 1u && g_ps[0].act[0].kind == PDOS_A_CLICK && g_ps[0].act[0].arg == 2 &&
              g_ps[1].pred == PDOS_PR_MZ_SEL && g_ps[1].arg == 2 && g_ps[1].n == 1u && g_ps[1].act[0].kind == PDOS_A_RETURN,
          "and two queued steps: at the ready title MenuZ a click on item 2; at selection 2 Return");
    CHECK(run(HOST_EV_LBUTTONDOWN, 0u, 0u, 0u, 5, row_y(b, 1), 1u) == 0 && b->sel == 2 &&
              run(HOST_EV_LBUTTONUP, 0u, 0u, 0u, 5, row_y(b, 1), 0u) == 0 && row_is("I-title/release-outside"),
          "a press and release left of the box: consumed, the row stays");
    /* the core's title MenuZ ready: the box shows its selection */
    core_title(at_s(76.0), 1, 1);
    g_now = at_s(76.5);
    CHECK(pdos_seq_core()->mz_ready && b->sel == 1, "the core's MenuZ ready at selection 1: the box shows 1");
    CHECK(kdown(0x28u, 0x150u, 0u) == 1 && ev_is(0, HOST_EV_KEYDOWN, 0x28u, 0x150u, 0u) &&
              row_is("I-title/up-down/core-title") && kup(0x28u, 0x150u) == 1,
          "Down: passed (MenuZ moves its selection; the box follows its poll), its release too");
    CHECK(kdown(0x20u, 0x39u, 0x8020u) == 1 && ev_is(0, HOST_EV_KEYDOWN, 0x0Du, 0x1Cu, 0x800Du) &&
              row_is("I-title/space/core-title") && kdown(0x20u, 0x39u, 0x8020u) == 0 && kup(0x20u, 0x39u) == 1 &&
              ev_is(0, HOST_EV_KEYUP, 0x0Du, 0x1Cu, 0u),
          "Space: Return's press (1:1), its repeat consumed, its release Return's release");
    CHECK(kdown(0x0Du, 0x1Cu, 0x800Du) == 1 && ev_is(0, HOST_EV_KEYDOWN, 0x0Du, 0x1Cu, 0x800Du) &&
              row_is("I-title/return/core-title") && kup(0x0Du, 0x1Cu) == 1,
          "Return: passed");
    k = b->key[2] != PDOS_MENUBOX_NOKEY ? pdos_menubox_hotkey(b, b->sel, b->key[2] | 0x20) : -1;
    CHECK(k == 2 && kdown((uint16_t)(b->key[2] & 0x5Fu), 0u, (uint16_t)(0x8000u | (b->key[2] | 0x20u))) == 2 &&
              ev_is(0, HOST_EV_KEYDOWN, 'P', 0x19u, 0x8050u) && ev_is(1, HOST_EV_KEYUP, 'P', 0x19u, 0u) &&
              row_is("I-title/hotkey/core-title") && kup((uint16_t)(b->key[2] & 0x5Fu), 0u) == 0,
          "the hotkey of box item 2: core item 2's letter (P), press and release; it selects only (%d events)", g_n);
    g_pstarts = 0;
    (void)run(HOST_EV_LBUTTONDOWN, 0u, 0u, 0u, b->x + 10, row_y(b, 3), 1u);
    CHECK(run(HOST_EV_LBUTTONUP, 0u, 0u, 0u, b->x + 10, row_y(b, 3), 0u) == 3 &&
              at_is(0, HOST_EV_MOUSEMOVE, 1000 + PDOS_I5_C, 0x303) && at_is(1, HOST_EV_LBUTTONDOWN, 1000 + PDOS_I5_C, 0x303) &&
              at_is(2, HOST_EV_LBUTTONUP, 1000 + PDOS_I5_C, 0x303) && row_is("I-title/release/core-title") &&
              g_pstarts == 1 && g_pn == 1 && g_ps[0].pred == PDOS_PR_MZ_SEL && g_ps[0].arg == 3 &&
              g_ps[0].act[0].kind == PDOS_A_RETURN,
          "a drag released in row 3: a click on core item 3's control (class C) now, Return queued for selection 3");
    {
        HostEvent o[PDOS_PEND_EVENTS];
        PdosStep s;
        memset(&s, 0, sizeof s);
        s.n = 2u;
        s.act[0].kind = PDOS_A_CLICK;
        s.act[0].arg = 4;
        s.act[1].kind = PDOS_A_RETURN;
        CHECK(pdos_adapt_resolve(&s, o, PDOS_PEND_EVENTS) == 5 && o[1].type == HOST_EV_LBUTTONDOWN && o[1].y == 0x304 &&
                  o[3].type == HOST_EV_KEYDOWN && o[3].vk == 0x0Du && pdos_adapt_resolve(&s, o, 4) == -1,
              "pdos_adapt_resolve at a step's release: a click and Return (5 events); more than max: -1");
    }
    /* the core's choice */
    g_ax = 4u;
    probe(OBS_P_MenuZ, OBS_EXIT, RA_MZ_TITLE, at_s(77.0));
    g_now = at_s(77.5);
    CHECK(pdos_seq_title_state() == PDOS_TB_CHOSEN && kdown(VK_X, SC_X, CH_X) == 1 && row_is("I-title/chosen") &&
              kup(VK_X, SC_X) == 1,
          "the chosen box: a key passes");
    CHECK(run(HOST_EV_LBUTTONDOWN, 0u, 0u, 0u, 50, 50, 1u) == 2 && at_is(1, HOST_EV_LBUTTONDOWN, 1000 + PDOS_I5_X, MOVIE) &&
              run(HOST_EV_LBUTTONUP, 0u, 0u, 0u, 60, 60, 0u) == 1 && at_is(0, HOST_EV_LBUTTONUP, 1000 + PDOS_I5_X, MOVIE),
          "and a click at the movie window, its release there");
}

/* D5P (c): the DOS title box has the five DOS items only (R:01A8:0494..04B5) and the DOS title no quit key
 * (R:01A8:04BB..050E; R:1D05:0031's keys).  The core's sixth item (Quit, 5) selected in the Windows graphics:
 * the box shows no bar; Return, Space and q are consumed (row I-title/key: no DOS item to choose, so the DOS
 * view never quits); Up and Down pass (MenuZ moves to item 4, or wraps to item 0) and the box follows */
static void test_d5p_quit(void)
{
    const PdosMenuBox *b;
    seq_start();
    pdos_adapt_set_pend(&g_rec);
    ticks(T0, at_s(70.0));
    core_title(at_s(76.0), 1, 5);
    g_now = at_s(76.5);
    b = pdos_seq_title_box();
    CHECK(b != NULL && b->nitems == 5 && pdos_seq_core()->mz_ready && pdos_seq_core()->mz_sel == 5 && b->sel < 0,
          "D5P: the core's selection on its Quit (5): the five-row box shows no bar (%d)", b != NULL ? b->sel : -9);
    if (b == NULL) {
        return;
    }
    CHECK(kdown(0x0Du, 0x1Cu, 0x800Du) == 0 && row_is("I-title/key") && kdown(0x0Du, 0x1Cu, 0x800Du) == 0 &&
              kup(0x0Du, 0x1Cu) == 0 && b->sel < 0,
          "D5P: Return with no bar: consumed (I-title/key), its repeat and release too; nothing chosen");
    CHECK(kdown(0x20u, 0x39u, 0x8020u) == 0 && row_is("I-title/key") && kup(0x20u, 0x39u) == 0,
          "D5P: Space with no bar: consumed, its release too");
    CHECK(kdown(0x51u, 0x10u, 0x8071u) == 0 && row_is("I-title/key") && kup(0x51u, 0x10u) == 0 && g_n == 0,
          "D5P: q: no DOS item: consumed (the DOS title has no quit key)");
    CHECK(kdown(0x26u, 0x148u, 0u) == 1 && ev_is(0, HOST_EV_KEYDOWN, 0x26u, 0x148u, 0u) &&
              row_is("I-title/up-down/core-title") && kup(0x26u, 0x148u) == 1,
          "D5P: Up with no bar: passed (MenuZ moves to item 4), its release too");
    g_sel = 4;
    probe(OBS_P_IsKeyPending, OBS_ENTER, RA_KEYPOLL, at_s(76.6));
    CHECK(b->sel == 4, "the box follows the core's poll: row 4 (View Hall of Fame), the bar back (%d)", b->sel);
    CHECK(kdown(0x0Du, 0x1Cu, 0x800Du) == 1 && ev_is(0, HOST_EV_KEYDOWN, 0x0Du, 0x1Cu, 0x800Du) &&
              row_is("I-title/return/core-title") && kup(0x0Du, 0x1Cu) == 1,
          "with the bar on a DOS row: Return passed as before");
    g_sel = 5;
    probe(OBS_P_IsKeyPending, OBS_ENTER, RA_KEYPOLL, at_s(76.7));
    CHECK(b->sel < 0 && kdown(0x28u, 0x150u, 0u) == 1 && ev_is(0, HOST_EV_KEYDOWN, 0x28u, 0x150u, 0u) &&
              row_is("I-title/up-down/core-title") && kup(0x28u, 0x150u) == 1,
          "D5P: Down with no bar: passed (MenuZ wraps to item 0)");
    g_sel = 0;
    probe(OBS_P_IsKeyPending, OBS_ENTER, RA_KEYPOLL, at_s(76.8));
    CHECK(b->sel == 0, "the box follows: row 0 (%d)", b->sel);
}

/* Birth: a key and a click pass (the core's Birth skip) and leave a DOS key pending */
static void test_birth(void)
{
    uint64_t tb = at_s(31.0);
    uint8_t n0;
    seq_start();
    ticks(T0, at_s(30.0));
    probe(OBS_P_SetGameCursor, OBS_ENTER, RA_SKIP, at_s(30.0));
    ticks(at_s(30.0), tb);
    probe(OBS_P_SeekSequence, OBS_ENTER, RA_BIRTH, tb);
    g_now = tb + 500000u;
    n0 = pdos_seq_birth()->nkeys;
    CHECK(pdos_seq_core()->scene == PDOS_CS_BIRTH && pdos_seq_birth_view(), "the core in Birth, the Birth view");
    CHECK(kdown(VK_X, SC_X, CH_X) == 1 && ev_is(0, HOST_EV_KEYDOWN, VK_X, SC_X, CH_X) && row_is("I-birth/key") &&
              pdos_seq_birth()->nkeys == (uint8_t)(n0 + 1u) && kup(VK_X, SC_X) == 1,
          "a key: passed (the core's Birth skip); a DOS key pending (C.8.4)");
    g_now += 1000u;
    CHECK(run(HOST_EV_LBUTTONDOWN, 0u, 0u, 0u, 1, 2, 1u) == 2 && at_is(1, HOST_EV_LBUTTONDOWN, 1000 + PDOS_I5_X, MOVIE) &&
              row_is("I-birth/click") && run(HOST_EV_LBUTTONUP, 0u, 0u, 0u, 1, 2, 0u) == 1,
          "a click: at the movie window, with its release");
    CHECK(run(HOST_EV_RBUTTONDOWN, 0u, 0u, 0u, 1, 2, 2u) == 0 && row_is("I-birth/other") &&
              run(HOST_EV_RBUTTONUP, 0u, 0u, 0u, 1, 2, 0u) == 0,
          "a right press: consumed with its release");
}

/* no D4 scene: a key passes, a press is consumed */
static void test_none(void)
{
    pdos_profile.reset();
    g_now = T0;
    CHECK(kdown(VK_X, SC_X, CH_X) == 1 && row_is("I-none/key") && kup(VK_X, SC_X) == 1,
          "no D4 scene (BOOT): a key passes");
    CHECK(run(HOST_EV_LBUTTONDOWN, 0u, 0u, 0u, 1, 2, 1u) == 0 && row_is("I-none/press") &&
              run(HOST_EV_LBUTTONUP, 0u, 0u, 0u, 1, 2, 0u) == 0,
          "a press: consumed with its release");
}

/* ---- extension D4cF: the review's vectors, with D4c2's pending translations ----------------------------- */
#define VK_SHIFT 0x10u
#define SC_SHIFT 0x2Au
#define VK_CTRL 0x11u
#define SC_CTRL 0x1Du
#define VK_N 0x4Eu
#define SC_N 0x31u
#define VK_RET 0x0Du
#define SC_RET 0x1Cu
#define CH_RET 0x800Du
#define VK_DOWN 0x28u
#define SC_DOWN 0x150u

static HostEvent g_rout[16];
static int g_rn;

/* the sync's pending release (present_input_release's default) */
static int rel(uint64_t t)
{
    memset(g_rout, 0, sizeof g_rout);
    g_rn = pdos_pend_release(g_rout, 16, t);
    return g_rn;
}

static int rev_is(int i, uint16_t type, uint16_t vk)
{
    return i < g_rn && g_rout[i].type == type && g_rout[i].vk == vk && g_rout[i].frame == 0u;
}

/* an event of any frame as input.c dispatches it: frames 1 and 2 to the filter, the others through the note */
static int run_f(uint16_t type, uint16_t vk, uint16_t scan, uint16_t ch, uint8_t frame)
{
    HostEvent e;
    memset(&e, 0, sizeof e);
    e.type = type;
    e.vk = vk;
    e.scan = scan;
    e.ch = ch;
    e.frame = frame;
    memset(g_out, 0, sizeof g_out);
    if (frame == PDOS_EVF_N || frame == PDOS_EVF_A || pdos_adapt_note(&e)) {
        g_n = pdos_adapt_filter(&e, g_out, PDOS_PEND_EVENTS + 8);
    } else {
        g_out[0] = e;
        g_n = 1;
    }
    return g_n;
}

static void poll_at(uint64_t t)
{
    probe(OBS_P_IsKeyPending, OBS_ENTER, RA_KEYPOLL, t);
}

/* a fresh run with the real queue */
static void real_start(void)
{
    pdos_adapt_set_pend(pdos_pend_ops());
    pdos_pend_set_state(NULL);
    seq_start();
}

/* R1: N in the pan with the core in its intro, then another key before the core's title MenuZ is ready:
 * the translation is cancelled, so the DOS view does not hold at the hand-over: the title box (DGROUP:6B32
 * taken as -1, R:01A8:04BB..04C0); after the hand-over a cancellation draws the box at once; the limit too */
static void test_r1(void)
{
    /* the cancellation before the hand-over */
    real_start();
    ticks(T0, at_s(5.0));
    g_now = at_s(5.0);
    CHECK(kdown(VK_N, SC_N, 0x806Eu) == 1 && row_is("I-intro/shortcut/core-intro") && pdos_pend_active()->active,
          "R1: n in the pan, the core in its intro: passed (its skip), letter and Return wait");
    (void)rel(g_now);
    (void)kup(VK_N, SC_N);
    probe(OBS_P_SetGameCursor, OBS_ENTER, RA_SKIP, at_s(5.02));
    ticks(at_s(5.0), at_s(5.5));
    g_now = at_s(5.5);
    CHECK(pdos_seq_title_state() != PDOS_TB_HOLD && pdos_intro_preselect(pdos_seq_intro()) == 0,
          "R1: the DOS intro has the preselection 0, not yet at its hand-over (%d)", pdos_seq_title_state());
    (void)kdown(VK_X, SC_X, CH_X);
    (void)kup(VK_X, SC_X);
    CHECK(!pdos_pend_active()->active, "R1: another key before the core's MenuZ is ready: the translation cancelled");
    ticks(at_s(5.5), at_s(12.0));
    CHECK(pdos_intro_at_title(pdos_seq_intro()) && pdos_seq_title_state() == PDOS_TB_SHOWN &&
              pdos_seq_title_box() != NULL,
          "R1: at the hand-over the box, not the hold (state %d)", pdos_seq_title_state());
    core_title(at_s(12.0), 1, 0);
    CHECK(rel(at_s(12.1)) == 0 && pdos_seq_title_box() != NULL && pdos_seq_title_box()->sel == 0,
          "R1: the core's ready title MenuZ: nothing released, the box shows its selection 0");
    /* the cancellation after the hand-over: the box at once, the key decided on it */
    real_start();
    ticks(T0, at_s(5.0));
    g_now = at_s(5.0);
    (void)kdown(VK_N, SC_N, 0x806Eu);
    (void)rel(g_now);
    (void)kup(VK_N, SC_N);
    probe(OBS_P_SetGameCursor, OBS_ENTER, RA_SKIP, at_s(5.02));
    ticks(at_s(5.0), at_s(12.0));
    g_now = at_s(12.0);
    CHECK(pdos_seq_title_state() == PDOS_TB_HOLD && pdos_pend_active()->active,
          "R1: the hand-over with the translation still waiting: the hold");
    CHECK(kdown(VK_X, SC_X, CH_X) == 0 && row_is("I-title/key") && pdos_seq_title_state() == PDOS_TB_SHOWN &&
              !pdos_pend_active()->active && kup(VK_X, SC_X) == 0,
          "R1: a key in the hold cancels the translation: the box at once, the key consumed on it (%d)",
          pdos_seq_title_state());
    /* the limit */
    real_start();
    ticks(T0, at_s(5.0));
    g_now = at_s(5.0);
    (void)kdown(VK_N, SC_N, 0x806Eu);
    (void)rel(g_now);
    (void)kup(VK_N, SC_N);
    probe(OBS_P_SetGameCursor, OBS_ENTER, RA_SKIP, at_s(5.02));
    ticks(at_s(5.0), at_s(15.0));
    CHECK(rel(at_s(15.0)) == 0 && pdos_pend_active()->active && pdos_seq_title_state() == PDOS_TB_HOLD,
          "R1: 10 s after the action: still waiting, the hold");
    CHECK(rel(at_s(15.0) + 1u) == 0 && !pdos_pend_active()->active && pdos_seq_title_state() == PDOS_TB_SHOWN,
          "R1: cancelled at the limit (P22): the box (%d)", pdos_seq_title_state());
}

/* R2: a held Down's repeats at the box's last row (the core ready) and in T4 */
static void test_r2(void)
{
    const PdosMenuBox *b;
    int last;
    int i;
    real_start();
    ticks(T0, at_s(70.0));
    g_now = at_s(70.0);
    b = pdos_seq_title_box();
    if (b == NULL || b->nitems < 4) {
        CHECK(0, "R2: no title box");
        return;
    }
    last = b->nitems - 1;
    CHECK(kdown(VK_DOWN, SC_DOWN, 0u) == 0 && b->sel == 1 && row_is("I-title/up-down/t4"), "R2: T4 Down: row 1");
    CHECK(kdown(VK_DOWN, SC_DOWN, 0u) == 0 && b->sel == 2 && pdos_adapt_actions() == 1u,
          "R2: its repeat in T4: consumed, the box's own row moves to 2 (no new action)");
    for (i = 0; i < 16 && b->sel < last; i++) {
        (void)kdown(VK_DOWN, SC_DOWN, 0u);
    }
    CHECK(kdown(VK_DOWN, SC_DOWN, 0u) == 0 && b->sel == last && kup(VK_DOWN, SC_DOWN) == 0,
          "R2: repeats stop at the last row (no wrap); the release consumed");
    /* the core ready, the bar one row above the last (a fresh run) */
    real_start();
    ticks(T0, at_s(70.0));
    core_title(at_s(71.0), 1, last - 1);
    g_now = at_s(71.5);
    b = pdos_seq_title_box();
    if (b == NULL) {
        CHECK(0, "R2: no title box with the core ready");
        return;
    }
    CHECK(b->sel == last - 1 && kdown(VK_DOWN, SC_DOWN, 0u) == 1 && row_is("I-title/up-down/core-title"),
          "R2: the core ready at row %d: Down passed", last - 1);
    g_sel = last;
    poll_at(at_s(71.6));
    g_now = at_s(71.7);
    CHECK(b->sel == last && kdown(VK_DOWN, SC_DOWN, 0u) == 0,
          "R2: the core's selection at the last row: the repeat consumed (MenuZ would wrap)");
    CHECK(kup(VK_DOWN, SC_DOWN) == 1 && g_out[0].type == HOST_EV_KEYUP, "R2: the passed press's release passes");
}

/* the first instant after `from` (50 ms steps, to 120 s) at which the running DOS intro waits at `pc`, else 0 */
static uint64_t until_pc(uint64_t from, int pc)
{
    uint64_t t;
    for (t = from; t <= at_s(120.0); t += 50000u) {
        ticks(t, t + 50000u);
        if ((int)pdos_seq_intro()->pc == pc && pdos_tl_running(pdos_seq_intro())) {
            return t + 50000u;
        }
    }
    return 0u;
}

/* the keys no DOS kbhit sees alone: the user's direction on D4-3 (Ctrl and Shift; Alt and the lock keys by
 * the orchestrator's ruling, which the user accepted) */
static const struct {
    uint16_t vk, scan;
    const char *name;
} g_mods[] = {{VK_SHIFT, SC_SHIFT, "Shift"},   {VK_CTRL, SC_CTRL, "Ctrl"},     {0x12u, 0x38u, "Alt"},
              {0x14u, 0x3Au, "Caps Lock"},     {0x90u, 0x45u, "Num Lock"},     {0x91u, 0x46u, "Scroll Lock"}};
#define NMODS ((int)(sizeof g_mods / sizeof g_mods[0]))

/* a lone key of g_mods on the N canvas: press, repeat and release consumed, row `id`, no DOS key (intro or
 * Birth), the core never holds it */
static int lone(uint16_t vk, uint16_t scan, const char *id)
{
    uint8_t k0 = pdos_seq_intro()->nkeys;
    uint8_t b0 = pdos_seq_birth()->nkeys;
    int ok = kdown(vk, scan, 0u) == 0 && row_is(id) && !pdos_adapt_key_down(vk) && kdown(vk, scan, 0u) == 0;
    return ok && kup(vk, scan) == 0 && pdos_seq_intro()->nkeys == k0 && pdos_seq_birth()->nkeys == b0;
}

/* lone() for every key of g_mods: -1, or the index of the first that fails */
static int lone_all(const char *id)
{
    int i;
    for (i = 0; i < NMODS; i++) {
        if (!lone(g_mods[i].vk, g_mods[i].scan, id)) {
            return i;
        }
    }
    return -1;
}

/* the DOS Birth view with the core in Birth (as test_birth), the real queue */
static void birth_start(uint64_t tb)
{
    real_start();
    ticks(T0, at_s(30.0));
    probe(OBS_P_SetGameCursor, OBS_ENTER, RA_SKIP, at_s(30.0));
    ticks(at_s(30.0), tb);
    probe(OBS_P_SeekSequence, OBS_ENTER, RA_BIRTH, tb);
    g_now = tb + 500000u;
}

/* D4-3 (the user's direction, D4cF; settles R3; Alt and the lock keys by a ruling the user accepted): with the
 * DOS profile visible none of Ctrl, Shift, Alt, Caps Lock, Num Lock, Scroll Lock alone is a key in the DOS intro
 * and the DOS Birth (rows I-intro/modifier, I-birth/modifier): consumed with its repeats and release, no DOS
 * key, no skip for the core, no cancellation; ahead of another key it is consumed and the key decided on its
 * own (Shift+N in the pan is the N shortcut, Alt+N an Alt key); the Windows profile (frame 0) passes them as
 * before (F114); a key held across a profile switch keeps its press's decision; a click passed while a
 * consumed Shift is held has no MK_SHIFT */
static void test_d43(void)
{
    static const struct {
        int pc;
        const char *name;
    } late[] = {{PDOS_INTRO_PC_O2_0A53, "the logo wait"}, {PDOS_INTRO_PC_O2_0AE8, "the reveal"},
                {PDOS_INTRO_PC_O2_0B1B, "the hold"}};
    uint64_t t;
    uint64_t tb = at_s(31.0);
    uint8_t n0;
    int i;
    int f;
    /* the pan: each key alone, then ahead of X */
    for (i = 0; i < NMODS; i++) {
        real_start();
        ticks(T0, at_s(5.0));
        g_now = at_s(5.0);
        CHECK(lone(g_mods[i].vk, g_mods[i].scan, "I-intro/modifier") && pdos_adapt_actions() == 1u,
              "D4-3: %s alone in the pan: press, repeat and release consumed, no DOS key", g_mods[i].name);
        CHECK(kdown(g_mods[i].vk, g_mods[i].scan, 0u) == 0 && kdown(VK_X, SC_X, CH_X) == 1 &&
                  ev_is(0, HOST_EV_KEYDOWN, VK_X, SC_X, CH_X) && row_is("I-intro/key/core-intro") &&
                  pdos_seq_intro()->nkeys == 1u && kup(VK_X, SC_X) == 1 && kup(g_mods[i].vk, g_mods[i].scan) == 0,
              "D4-3: %s then X in the pan: the %s consumed with its release, X passed (the skip), a DOS key",
              g_mods[i].name, g_mods[i].name);
    }
    real_start();
    ticks(T0, at_s(5.0));
    g_now = at_s(5.0);
    f = lone_all("I-intro/modifier");
    CHECK(f < 0, "D4-3: all six alone in the pan (%s)", f < 0 ? "-" : g_mods[f].name);
    ticks(at_s(5.0), at_s(11.0));
    CHECK(pdos_seq_intro()->wait_kind != PDOS_W_DISSOLVE && pdos_seq_intro()->nkeys == 0u,
          "D4-3: the pan goes on (no dissolve at 11 s)");
    /* Shift then N: the N shortcut; a lone Ctrl then cancels nothing */
    real_start();
    ticks(T0, at_s(5.0));
    g_now = at_s(5.0);
    CHECK(kdown(VK_SHIFT, SC_SHIFT, 0u) == 0 && row_is("I-intro/modifier") &&
              kdown(VK_N, SC_N, 0x804Eu) == 1 && ev_is(0, HOST_EV_KEYDOWN, VK_N, SC_N, 0x804Eu) &&
              row_is("I-intro/shortcut/core-intro") && pdos_pend_active()->active,
          "D4-3: Shift consumed, then N (a capital): the shortcut, the key itself passed (%d events)", g_n);
    (void)rel(g_now);
    CHECK(kup(VK_N, SC_N) == 1 && kup(VK_SHIFT, SC_SHIFT) == 0, "D4-3: N's release passes, the Shift's is consumed");
    f = lone_all("I-intro/modifier");
    CHECK(f < 0 && pdos_pend_active()->active,
          "D4-3: each alone with the shortcut's translation waiting: consumed, the translation stays (%s)",
          f < 0 ? "-" : g_mods[f].name);
    ticks(at_s(5.0), at_s(12.0));
    CHECK(pdos_intro_preselect(pdos_seq_intro()) == 0, "D4-3: the DOS intro preselects item 0");
    /* Alt then N: an Alt key (the BIOS gives Alt+N no character, so O2:09F1..0A4C reads no N): the skip */
    real_start();
    ticks(T0, at_s(5.0));
    g_now = at_s(5.0);
    CHECK(kdown(0x12u, 0x38u, 0u) == 0 && kdown(VK_N, SC_N, 0x806Eu) == 1 && row_is("I-intro/key/core-intro") &&
              !pdos_pend_active()->active && pdos_seq_intro()->nkeys == 1u && kup(VK_N, SC_N) == 1 &&
              kup(0x12u, 0x38u) == 0,
          "D4-3: Alt then N in the pan: the Alt consumed, N passed as a key (no shortcut), a DOS key");
    /* the logo wait, the reveal, the hold: each alone changes nothing; X still skips */
    for (i = 0; i < (int)(sizeof late / sizeof late[0]); i++) {
        real_start();
        t = until_pc(T0, late[i].pc);
        if (t == 0u) {
            CHECK(0, "D4-3: the DOS intro never waits in %s", late[i].name);
            continue;
        }
        g_now = t;
        f = lone_all("I-intro/modifier");
        CHECK(f < 0, "D4-3: each alone in %s (%.2f s): consumed, no DOS key (%s)", late[i].name,
              (double)(t - T0) / 1e6, f < 0 ? "-" : g_mods[f].name);
        if (late[i].pc == PDOS_INTRO_PC_O2_0B1B) {
            ticks(t, t + 200000u);
            g_now = t + 200000u;
            CHECK((int)pdos_seq_intro()->pc == PDOS_INTRO_PC_O2_0B1B, "D4-3: the hold goes on");
        }
        CHECK(kdown(VK_X, SC_X, CH_X) == 1 && row_is("I-intro/key/core-intro") && pdos_seq_intro()->nkeys == 1u &&
                  kup(VK_X, SC_X) == 1,
              "D4-3: X in %s: passed, a DOS key", late[i].name);
    }
    /* the dissolve */
    real_start();
    t = until_pc(T0, PDOS_INTRO_PC_O2_0B90);
    g_now = t;
    f = t != 0u ? lone_all("I-intro/modifier") : 0;
    CHECK(t != 0u && f < 0 && kdown(VK_X, SC_X, CH_X) == 1 && row_is("I-intro/dissolve-key/core-intro") &&
              kup(VK_X, SC_X) == 1,
          "D4-3: the dissolve: each alone consumed (%s); X passed (the core's skip)", f < 0 ? "-" : g_mods[f].name);
    /* Birth: each alone, then each ahead of X */
    birth_start(tb);
    n0 = pdos_seq_birth()->nkeys;
    f = lone_all("I-birth/modifier");
    CHECK(pdos_seq_birth_view() && f < 0 && pdos_seq_birth()->nkeys == n0,
          "D4-3: each alone in Birth: consumed, no DOS key pending (%s)", f < 0 ? "-" : g_mods[f].name);
    for (i = 0; i < NMODS; i++) {
        n0 = pdos_seq_birth()->nkeys;
        CHECK(kdown(g_mods[i].vk, g_mods[i].scan, 0u) == 0 && row_is("I-birth/modifier") &&
                  kdown(VK_X, SC_X, CH_X) == 1 && row_is("I-birth/key") &&
                  pdos_seq_birth()->nkeys == (uint8_t)(n0 + 1u) && kup(VK_X, SC_X) == 1 &&
                  kup(g_mods[i].vk, g_mods[i].scan) == 0,
              "D4-3: %s then X in Birth: X passed (the core's Birth skip), a DOS key pending", g_mods[i].name);
    }
    /* the Windows profile (frame 0) in Birth: each alone and ahead of X reaches the core */
    g_now += 1000u;
    for (i = 0; i < NMODS; i++) {
        CHECK(run_f(HOST_EV_KEYDOWN, g_mods[i].vk, g_mods[i].scan, 0u, PDOS_EVF_WINDOWS) == 1 &&
                  g_out[0].vk == g_mods[i].vk &&
                  run_f(HOST_EV_KEYUP, g_mods[i].vk, g_mods[i].scan, 0u, PDOS_EVF_WINDOWS) == 1 &&
                  g_out[0].type == HOST_EV_KEYUP,
              "D4-3: the Windows profile in Birth: %s alone, press and release reach the core (F114)", g_mods[i].name);
    }
    /* the Windows profile in the pan: each alone and ahead of X; then a key held across a switch */
    real_start();
    ticks(T0, at_s(5.0));
    g_now = at_s(5.0);
    for (i = 0; i < NMODS; i++) {
        CHECK(run_f(HOST_EV_KEYDOWN, g_mods[i].vk, g_mods[i].scan, 0u, PDOS_EVF_WINDOWS) == 1 &&
                  g_out[0].vk == g_mods[i].vk &&
                  run_f(HOST_EV_KEYUP, g_mods[i].vk, g_mods[i].scan, 0u, PDOS_EVF_WINDOWS) == 1 &&
                  g_out[0].type == HOST_EV_KEYUP &&
                  run_f(HOST_EV_KEYDOWN, g_mods[i].vk, g_mods[i].scan, 0u, PDOS_EVF_WINDOWS) == 1 &&
                  run_f(HOST_EV_KEYDOWN, VK_X, SC_X, CH_X, PDOS_EVF_WINDOWS) == 1 && g_out[0].vk == VK_X &&
                  run_f(HOST_EV_KEYUP, VK_X, SC_X, 0u, PDOS_EVF_WINDOWS) == 1 &&
                  run_f(HOST_EV_KEYUP, g_mods[i].vk, g_mods[i].scan, 0u, PDOS_EVF_WINDOWS) == 1,
              "D4-3: the Windows profile in the pan: %s alone and ahead of X reach the core (F114)", g_mods[i].name);
    }
    for (i = 0; i < NMODS; i++) {
        CHECK(kdown(g_mods[i].vk, g_mods[i].scan, 0u) == 0 &&
                  run_f(HOST_EV_KEYDOWN, g_mods[i].vk, g_mods[i].scan, 0u, PDOS_EVF_WINDOWS) == 0 &&
                  run_f(HOST_EV_KEYUP, g_mods[i].vk, g_mods[i].scan, 0u, PDOS_EVF_WINDOWS) == 0,
              "D4-3: %s pressed with the DOS profile, its repeat and release after the switch to Windows: "
              "consumed", g_mods[i].name);
        CHECK(run_f(HOST_EV_KEYDOWN, g_mods[i].vk, g_mods[i].scan, 0u, PDOS_EVF_WINDOWS) == 1 &&
                  kdown(g_mods[i].vk, g_mods[i].scan, 0u) == 1 && kup(g_mods[i].vk, g_mods[i].scan) == 1 &&
                  g_out[0].type == HOST_EV_KEYUP,
              "D4-3: %s pressed with the Windows profile, its repeat and release after the switch to DOS: "
              "passed", g_mods[i].name);
    }
    CHECK(pdos_seq_intro()->nkeys == 0u, "D4-3: no DOS key from any of them");
    /* a click while a consumed Shift is held: MK_SHIFT cleared */
    CHECK(kdown(VK_SHIFT, SC_SHIFT, 0u) == 0 && run(HOST_EV_LBUTTONDOWN, 0u, 0u, 0u, 160, 100, 0x0005u) == 2 &&
              g_out[0].buttons == 0u && g_out[1].buttons == 0x0001u &&
              run(HOST_EV_LBUTTONUP, 0u, 0u, 0u, 160, 100, 0x0004u) == 1 && g_out[0].buttons == 0u &&
              kup(VK_SHIFT, SC_SHIFT) == 0,
          "D4-3: a click while the consumed Shift is held: passed without MK_SHIFT (the core's Shift is up)");
}

/* R4: a release on the row the core has selected: the click now, Return only at the fourth key poll */
static void test_r4(void)
{
    const PdosMenuBox *b;
    int i;
    real_start();
    ticks(T0, at_s(70.0));
    core_title(at_s(70.2), 1, 1);
    g_now = at_s(70.5);
    b = pdos_seq_title_box();
    if (b == NULL) {
        CHECK(0, "R4: no title box");
        return;
    }
    (void)run(HOST_EV_LBUTTONDOWN, 0u, 0u, 0u, b->x + 10, row_y(b, 1), 1u);
    CHECK(run(HOST_EV_LBUTTONUP, 0u, 0u, 0u, b->x + 10, row_y(b, 1), 0u) == 3 &&
              at_is(1, HOST_EV_LBUTTONDOWN, 1000 + PDOS_I5_C, 0x301) && row_is("I-title/release/core-title") &&
              pdos_pend_active()->active && pdos_pend_active()->step[0].pred == PDOS_PR_MZ_SEL,
          "R4: a release on row 1, the core's selection 1: the click on item 1 now, Return waits");
    CHECK(rel(g_now) == 0, "R4: the click's own sync: nothing");
    for (i = 1; i <= 3; i++) {
        poll_at(g_now + 1000u * (uint64_t)i);
        CHECK(rel(g_now + 1000u * (uint64_t)i) == 0 && pdos_pend_active()->active,
              "R4: key poll %d after the click with the selection 1: still waiting", i);
    }
    poll_at(g_now + 4000u);
    CHECK(rel(g_now + 4000u) == 2 && rev_is(0, HOST_EV_KEYDOWN, VK_RET) && rev_is(1, HOST_EV_KEYUP, VK_RET),
          "R4: the fourth: Return");
}

/* R5: a box drag whose release is the arrival stage's capture loss (HostEvent.ch PDOS_CH_LOST) */
static void test_r5(void)
{
    const PdosMenuBox *b;
    real_start();
    ticks(T0, at_s(70.0));
    core_title(at_s(70.2), 1, 0);
    g_now = at_s(70.5);
    b = pdos_seq_title_box();
    if (b == NULL) {
        CHECK(0, "R5: no title box");
        return;
    }
    (void)run(HOST_EV_LBUTTONDOWN, 0u, 0u, 0u, b->x + 10, row_y(b, 0), 1u);
    (void)run(HOST_EV_MOUSEMOVE, 0u, 0u, 0u, b->x + 10, row_y(b, 2), 1u);
    CHECK(run(HOST_EV_LBUTTONUP, 0u, 0u, (uint16_t)PDOS_CH_LOST, b->x + 10, row_y(b, 2), 0u) == 0 &&
              row_is("I-title/release-outside") && !pdos_pend_active()->active,
          "R5: the capture loss's release over row 2: outside every row, nothing chosen");
    (void)run(HOST_EV_LBUTTONDOWN, 0u, 0u, 0u, b->x + 10, row_y(b, 2), 1u);
    CHECK(run(HOST_EV_LBUTTONUP, 0u, 0u, 0u, b->x + 10, row_y(b, 2), 0u) == 3 && row_is("I-title/release/core-title"),
          "R5: the user's own release there chooses row 2");
}

/* R6: Return on the T4 box held through the core's arrival at its ready title MenuZ */
static void test_r6(void)
{
    const PdosMenuBox *b;
    real_start();
    ticks(T0, at_s(70.0));
    g_now = at_s(70.0);
    b = pdos_seq_title_box();
    if (b == NULL) {
        CHECK(0, "R6: no title box");
        return;
    }
    (void)kdown(VK_DOWN, SC_DOWN, 0u);
    (void)kup(VK_DOWN, SC_DOWN);
    CHECK(kdown(VK_RET, SC_RET, CH_RET) == 1 && g_out[0].vk == VK_RET && row_is("I-title/return-space/core-intro") &&
              pdos_pend_active()->active && pdos_adapt_key_down(VK_RET),
          "R6: T4 Return on row 1: passed (the core's skip), L and Return wait; the core holds Return");
    (void)rel(g_now);
    CHECK(kdown(VK_RET, SC_RET, CH_RET) == 0 && run_f(HOST_EV_KEYDOWN, VK_RET, SC_RET, CH_RET, PDOS_EVF_WINDOWS) == 0 &&
              pdos_pend_active()->active,
          "R6: its repeats consumed, on frame 1 and on frame 0 (no new action)");
    core_title(at_s(71.0), 1, 0);
    CHECK(rel(at_s(71.1)) == 0 && pdos_pend_active()->active,
          "R6: the ready title MenuZ while the user still holds Return: the step waits");
    CHECK(kup(VK_RET, SC_RET) == 1 && g_out[0].type == HOST_EV_KEYUP && !pdos_adapt_key_down(VK_RET),
          "R6: the user's release passes");
    CHECK(rel(at_s(71.2)) == 4 && rev_is(0, HOST_EV_KEYDOWN, 'L') && rev_is(2, HOST_EV_KEYDOWN, VK_RET),
          "R6: then L and Return (%d events)", g_rn);
}

/* R8: the release/core-intro row against the real sequencer: the movie click, the click on item 2 at the
 * ready title MenuZ, Return once the selection is 2 at the fourth poll */
static void test_r8_release_intro(void)
{
    const PdosMenuBox *b;
    real_start();
    ticks(T0, at_s(70.0));
    g_now = at_s(70.0);
    b = pdos_seq_title_box();
    if (b == NULL) {
        CHECK(0, "R8: no title box");
        return;
    }
    (void)run(HOST_EV_LBUTTONDOWN, 0u, 0u, 0u, b->x + 10, row_y(b, 2), 1u);
    CHECK(run(HOST_EV_LBUTTONUP, 0u, 0u, 0u, b->x + 10, row_y(b, 2), 0u) == 3 &&
              at_is(1, HOST_EV_LBUTTONDOWN, 1000 + PDOS_I5_X, MOVIE) && row_is("I-title/release/core-intro") &&
              pdos_pend_active()->active && pdos_pend_active()->n == 2u,
          "R8: T4 release on row 2: the movie click now, two steps wait");
    (void)rel(g_now);
    probe(OBS_P_SetGameCursor, OBS_ENTER, RA_SKIP, at_s(70.02));
    CHECK(rel(at_s(70.5)) == 0, "R8: the core between its skip and its title: nothing");
    core_title(at_s(71.0), 1, 0);
    CHECK(rel(at_s(71.1)) == 3 && rev_is(1, HOST_EV_LBUTTONDOWN, 0u) && g_rout[1].x == 1000 + PDOS_I5_C &&
              g_rout[1].y == 0x302,
          "R8: the ready title MenuZ: the click on item 2's control (class C)");
    g_sel = 2;
    poll_at(at_s(71.2));
    poll_at(at_s(71.3));
    poll_at(at_s(71.4));
    CHECK(rel(at_s(71.4)) == 0, "R8: the selection 2 at the third poll: waiting");
    poll_at(at_s(71.5));
    CHECK(rel(at_s(71.5)) == 2 && rev_is(0, HOST_EV_KEYDOWN, VK_RET) && !pdos_pend_active()->active,
          "R8: the fourth: Return; the translation done");
}

/* R8: the core's letter search (1220:13F6..145D) from the selection + 1, wrapping, with a repeated letter */
static void test_r8_letters(void)
{
    HostEvent o[PDOS_PEND_EVENTS];
    PdosStep s;
    memset(&s, 0, sizeof s);
    s.n = 1u;
    s.act[0].kind = PDOS_A_LETTER;
    g_first[2] = 'S';                    /* items 0 and 2 both S */
    g_sel = 1;
    s.act[0].arg = 2;
    CHECK(pdos_adapt_resolve(&s, o, PDOS_PEND_EVENTS) == 2 && o[0].vk == 'S', "R8: selection 1: S selects item 2");
    s.act[0].arg = 0;
    CHECK(pdos_adapt_resolve(&s, o, PDOS_PEND_EVENTS) == -1, "R8: selection 1: S cannot select item 0 (item 2 first)");
    g_sel = 2;
    CHECK(pdos_adapt_resolve(&s, o, PDOS_PEND_EVENTS) == 2, "R8: selection 2: S selects item 0 (wrapping)");
    s.act[0].arg = 2;
    CHECK(pdos_adapt_resolve(&s, o, PDOS_PEND_EVENTS) == -1, "R8: selection 2: S cannot select item 2 (item 0 first)");
    g_first[2] = 'P';
    g_sel = -1;
}

int main(int argc, char **argv)
{
    char dos[1100];
    char full[1100];
    uint32_t r0;
    PdosAdaptHooks h;
    PdosSeqQ q;
    if (argc < 3) {
        printf("usage: test_pdos_adapt <gamedata> <outdir>\n");
        return 2;
    }
    snprintf(dos, sizeof dos, "%s\\..\\dosdata", argv[1]);
    if (_fullpath(full, dos, sizeof full) != NULL) {
        snprintf(dos, sizeof dos, "%s", full);
    }
    if (hh_set_dos_source(dos) != 0 || pdos_assets_open() != PDOS_OK) {
        CHECK(0, "the DOS copy %s does not open: %s", dos, pdos_assets_message());
        return pdos_check_finish("test_pdos_adapt");
    }
    q.ret_ax = q_ax;
    q.menu_sel = q_sel;
    pdos_seq_set_query(&q);
    memset(&h, 0, sizeof h);
    h.now_us = h_now;                /* the scene, the view actions and the movie window: the defaults */
    h.menu = h_menu;
    h.point = h_point;
    pdos_adapt_set_hooks(&h);
    pdos_adapt_set_pend(&g_rec);
    r0 = pdos_rand_calls();
    test_intro_skip();
    test_intro_core_title();
    test_shortcut();
    test_box();
    test_d5p_quit();                 /* D5P (c) */
    test_birth();
    test_none();
    test_r1();                       /* extension D4cF: the real queue from here */
    test_r2();
    test_d43();
    test_r4();
    test_r5();
    test_r6();
    test_r8_release_intro();
    test_r8_letters();
    CHECK(pdos_rand_calls() == r0, "P0: the filter stage never calls the DOS generator (%u calls)",
          (unsigned)(pdos_rand_calls() - r0));
    pdos_adapt_set_pend(NULL);
    pdos_adapt_set_hooks(NULL);
    pdos_seq_set_query(NULL);
    pdos_profile.reset();
    pdos_assets_close();
    (void)hh_set_dos_source(NULL);
    return pdos_check_finish("test_pdos_adapt");
}
