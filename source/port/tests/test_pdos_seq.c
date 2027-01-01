/*
 * test_pdos_seq.c - the DOS profile's scene sequencer of extension D4b2b1 (present/dos/pdos_seq.c; design
 * docs/verify/ext-d1-draft-C.md C.11, C.5.3, C.5.6, C.6.1, C.6.4, C.6.6): the intro's start at the probe
 * CreateSequencePlayer ra 11E0:00A5 (t0), the core's intro skip (SetGameCursor ra 11E0:08D7, C.6.4
 * source 1) and the view-action entry (source 2), abandon with finish when the core leaves its title
 * (MenuZ exit ra 11E0:0729) or starts Birth (SeekSequence ra 11E0:01AA), events and probes after a tick at
 * the same microsecond, the C.11.6 robustness cases, the hidden-profile rule through the present layer,
 * the DOS view (scene rows 1, 25 and 2 ready while the intro shows and holds) and the profile's call order
 * (an exit probe's timelines reach its time first).  The reference is the intro timeline driven directly
 * (pdos_intro.h) on a machine of its own: equal step logs and equal machines (pages 0..3 and the DAC).
 * Extension D4b2b2: the menu box model (pdos_ui.h, draft B 4.4) on hand-written lines, and the title box
 * (C.7, C.6.6, C.11.5): at the hand-over, the core's selection, the view's row (T4), the choice, back to
 * the menu, the C.6.6 cases, the preselection hold, the pointer rule and the frame watch; the reference
 * draws the same box with the model on its own machine from lines cut from the store's TITLE_MENU here.
 * The step logs are compared without the title box's own steps (title_*), which the reference lacks.
 * Extension D4b3: DOS Birth through the sequencer (C.8.1, C.8.4, C.8.7, C.8.8, C.11.3, C.11.5, C.11.6): its
 * start at SeekSequence ra 11E0:01AA, the world's end, the core's skip, the core's Birth end before and
 * after the T4 hand-over, the Birth view and the pointer rule, against DOS Birth driven directly on a copy
 * of the screen the intro left.
 * Extension D5a: the setup steps (C.11.4, Open C-3 settled) from MenuZ's children, Go Back and
 * RunTextInputDialog, its EDIT control, the dialogs 143 / 144 / 148 / 151 from their creation, the title's
 * branches and back (C.11.3) and the C.11.6 cases of these states, from synthesized probes and events.
 * Extension D5d: dialog 151's DOS view (pdos_scn_init.c) starts at its open, a core point, with the border's
 * effect instance (B11, RV2-18) and ends at its destruction; C.15.1 item 7 for the sequencer as a whole: it calls
 * the DOS generator only through effect instances (pdos_fx_rand), never otherwise.
 * Extension D5e: the Customize view (pdos_scn_custom.c) holds rows 6 and 20 from CustomizeWorldDialog's entry,
 * starts its transition at dialog 143's open in the Customize scene (the pointer hidden), ends with the scene (the
 * title again, or the outro after OK); a dialog 143 out of its scene starts none.
 * Extension D5P: the title's returns made in the Windows graphics show the title picture again (the hand-over's page 0
 * and DAC, or LOGO.PIC's screen without a hand-over), those made in the DOS graphics keep R:01A8:0807; the box keeps 4:3
 * over a branch's screen; the box has DOS's five items, and the core's Quit selection highlights no row; the C.6.6
 * box (the core's choice before the hand-over) is laid out in the title font 1 (O2:0BC2), not the pan's font 5.
 * Extension UX5 (the user's direction of 2026-10-16 about 19:39): the title menu follows the 4:3 option whatever the
 * picture behind it (pdos_seq_square_scene 0 on the title picture too); only DOS Birth keeps square pixels.
 * Extension UX5b (the user's revision of 2026-10-17, item 3): Birth from its first picture (O7:1A59), not from its start.
 *
 * The probes are synthetic (tests/pdos_obs.h); the pictures and CREDITS.TXT are read at run time from
 * build\dosdata through E's store (no DOS byte is held).  Usage: test_pdos_seq <gamedata> <outdir>
 */
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../platform/w16/host.h"
#include "../present/dos/pdos_assets.h"
#include "../present/dos/pdos_birth.h"
#include "../present/dos/pdos_clock.h"
#include "../present/dos/pdos_common.h"
#include "../present/dos/pdos_compose.h"
#include "../present/dos/pdos_draw.h"
#include "../present/dos/pdos_fx.h"
#include "../present/dos/pdos_glyph.h"
#include "../present/dos/pdos_intro.h"
#include "../present/dos/pdos_mach.h"
#include "../present/dos/pdos_pal.h"
#include "../present/dos/pdos_rand.h"
#include "../present/dos/pdos_scene.h"
#include "../present/dos/pdos_scn_custom.h"
#include "../present/dos/pdos_scn_fame.h"
#include "../present/dos/pdos_scn_init.h"
#include "../present/dos/pdos_scn_setup.h"
#include "../present/dos/pdos_seq.h"
#include "../present/dos/pdos_tl.h"
#include "../present/dos/pdos_ui.h"
#include "../present/input.h"
#include "../present/present.h"
#include "../present/profile.h"
#include "headless/host_headless.h"
#include "pdos_check.h"
#include "pdos_obs.h"

/* the call sites (OBS_CALLSITES rows; ext-d1-draft-C.md C.11.2) */
#define RA_T0 0x11E000A5u            /* CreateSequencePlayer@11E0:00A0 */
#define RA_SKIP 0x11E008D7u          /* SetGameCursor@11E0:08D2: the core's intro skip */
#define RA_BSKIP 0x11E0094Eu         /* SetGameCursor@11E0:0949: the core's Birth skip */
#define RA_TITLE_DLG 0x11E006C5u     /* GR_DialogOpen@11E0:06C0: dialog 139 */
#define RA_MZ_TITLE 0x11E00729u      /* MenuZ@11E0:0724 */
#define RA_MZ_SETUP 0x10E80528u      /* MenuZ@10E8:0523 */
#define RA_OUTRO 0x11E00889u         /* SeekSequence@11E0:0884 */
#define RA_BIRTH 0x11E001AAu         /* SeekSequence@11E0:01A5 */
#define RA_SETUP 0x11E0020Au         /* RunNewGameSetup@11E0:0205 */
#define RA_ANY 0x11E01234u           /* RunIntroAndTitleMenu's own caller (any) */
#define RA_KEYPOLL 0x12200AA5u       /* IsKeyPending@1220:0AA0: MenuZ's key poll (D4b2b2) */
#define TB_X 100                     /* the title box's position (R:01A8:04A8, 04A4) */
#define TB_Y 140

#define T_MENU 1000000ull            /* RunIntroAndTitleMenu entry */
#define T0 2345678ull                /* CreateSequencePlayer ra 11E0:00A5 */
#define TICK 16667ull

static const PresentRect g_whole = {0, 0, 640, 480};

/* ---- the step logs ------------------------------------------------------------------------------------ */
#define LOG_MAX 8192
typedef struct Log {
    PdosLogStep s[LOG_MAX];
    int n;
    int over;
} Log;

static Log g_lseq;                   /* pdos_seq's timelines */
static Log g_lref;                   /* the reference */
static Log g_lb;                     /* a second sequencer run */

static void log_sink(void *ctx, const PdosLogStep *s)
{
    Log *l = (Log *)ctx;
    if (l->n < LOG_MAX) {
        l->s[l->n++] = *s;
    } else {
        l->over = 1;
    }
}

static int is_tb(const PdosLogStep *x)
{
    return strncmp(x->op, "title_", 6) == 0;     /* the title box's steps (D4b2b2) */
}

/* equal step lists, the title box's steps left out on both sides */
static int log_equal(const Log *a, const Log *b, int *at)
{
    int i = 0;
    int j = 0;
    if (a->over || b->over) {
        *at = -1;
        return 0;
    }
    for (;;) {
        while (i < a->n && is_tb(&a->s[i])) {
            i++;
        }
        while (j < b->n && is_tb(&b->s[j])) {
            j++;
        }
        if (i >= a->n || j >= b->n) {
            break;
        }
        {
            const PdosLogStep *x = &a->s[i];
            const PdosLogStep *y = &b->s[j];
            if (strcmp(x->op, y->op) != 0 || strcmp(x->dos, y->dos) != 0 || x->seq != y->seq ||
                x->frame != y->frame || x->us != y->us || x->arg != y->arg) {
                *at = i;
                return 0;
            }
        }
        i++;
        j++;
    }
    *at = i;
    return i >= a->n && j >= b->n;
}

static int find_op(const Log *l, const char *op, int nth)
{
    int i;
    for (i = 0; i < l->n; i++) {
        if (strcmp(l->s[i].op, op) == 0 && nth-- == 0) {
            return i;
        }
    }
    return -1;
}

static int count_op(const Log *l, const char *op)
{
    int i;
    int c = 0;
    for (i = 0; i < l->n; i++) {
        c += strcmp(l->s[i].op, op) == 0;
    }
    return c;
}

static int last_is(const Log *l, const char *op)
{
    return l->n > 0 && strcmp(l->s[l->n - 1].op, op) == 0;
}

/* ---- the emulation reads of the sequencer (pdos_seq_set_query) ---------------------------------------- */
static uint16_t g_ax;                /* the MenuZ result at its exit */
static int g_sel = -1;               /* g_menuSelection; -1: unreadable */

static uint16_t q_ax(void)
{
    return g_ax;
}

static int q_sel(int *sel)
{
    *sel = g_sel;
    return g_sel >= 0;
}

/* ---- machines ------------------------------------------------------------------------------------------ */
static PdosMach g_refm;
static PdosTl g_ref;
static PdosTlSession g_rses;
static PdosIntroCtx g_rctx;

static uint64_t hash_bytes(uint64_t h, const uint8_t *p, size_t n)
{
    size_t i;
    for (i = 0; i < n; i++) {
        h = (h ^ p[i]) * 0x100000001B3ull;
    }
    return h;
}

/* pages 0..3 (page 0 is the screen) and the DAC */
static uint64_t mach_hash(const PdosMach *m)
{
    uint64_t h = 0xCBF29CE484222325ull;
    int p;
    for (p = 0; p < PDOS_PAGES; p++) {
        const PdosSurf *s = &m->page[p];
        h = hash_bytes(h, s->px, (size_t)s->stride * (size_t)s->h);
    }
    return hash_bytes(h, &m->dac.v[0][0], sizeof m->dac.v);
}

static int page_equal(const PdosMach *m, int a, int b)
{
    const PdosSurf *x = &m->page[a];
    const PdosSurf *y = &m->page[b];
    return memcmp(x->px, y->px, (size_t)x->stride * (size_t)x->h) == 0;
}

/* the title box's lines cut here from the store's TITLE_MENU (the LF-terminated lines; extension D5P (c): no added
 * Quit row): an independent cut for the reference (no DOS byte is held in the source) */
static uint8_t g_rtext[256];
static const uint8_t *g_rline[16];
static int g_rn;
static int g_rdos_items;
static const char *g_outdir = ".";

static int ref_lines(void)
{
    uint32_t len = 0u;
    const uint8_t *t = pdos_table_str(PDOS_T_TITLE_MENU, 0u, &len);
    uint32_t i;
    uint32_t o = 0u;
    uint32_t a = 0u;
    g_rn = 0;
    g_rdos_items = 0;
    if (t == NULL) {
        return 0;
    }
    for (i = 0u; i < len && g_rn < 15; i++) {
        if (t[i] == 10u) {
            memcpy(g_rtext + o, t + a, i - a);
            g_rtext[o + (i - a)] = 0u;
            g_rline[g_rn++] = g_rtext + o;
            g_rdos_items += t[a] == 32u || t[a] == 95u;
            o += i - a + 1u;
            a = i + 1u;
        }
    }
    return g_rn > 0;
}

/* the title box drawn by the model on machine m (R:01A8:0494: at (100, 140) on the current port) */
static void ref_box(PdosMach *m, int row, PdosMenuBox *b)
{
    memset(b, 0, sizeof *b);
    (void)pdos_menubox_layout(b, m, m->cur, g_rline, g_rn, TB_X, TB_Y);
    pdos_menubox_draw(m, m->cur, b, g_rline);
    pdos_menubox_select(m->cur, b, row);
}

/* the reference: the intro driven directly on its own machine, set up as the profile's reset sets up
 * pdos_mn() (pdos_compose_reset, the page-2 art) */
static void ref_start(uint64_t t0)
{
    g_lref.n = 0;
    g_lref.over = 0;
    pdos_mach_reset(&g_refm);
    (void)pdos_page2_from_store(&g_refm);
    pdos_tl_session_init(&g_rses);
    pdos_intro_bind(&g_ref, &g_refm, &g_rses, &g_rctx);
    pdos_tl_set_log(&g_ref, log_sink, &g_lref);
    pdos_intro_start(&g_ref, t0);
}

/* ---- the sequencer through the profile's callbacks ---------------------------------------------------- */
static void probe(uint16_t id, int phase, uint32_t ra, uint64_t t)
{
    ObsProbe p = pdos_mkprobe(id, phase, ra, t);
    pdos_profile.on_probe(&p);
}

static void event(uint16_t type, uint64_t t)
{
    ObsEvent e = pdos_mkevent(type, 0, t);
    pdos_profile.on_event(&e);
}

static void ticks(uint64_t from, uint64_t to)
{
    uint64_t t;
    for (t = from; t <= to; t += TICK) {
        pdos_profile.advance(t);
    }
    pdos_profile.advance(to);
}

/* a fresh profile, the step log into `l`, RunIntroAndTitleMenu entered and the intro started at T0 */
static void seq_start(Log *l)
{
    pdos_profile.reset();
    l->n = 0;
    l->over = 0;
    pdos_seq_set_log(log_sink, l);
    probe(OBS_P_RunIntroAndTitleMenu, OBS_ENTER, RA_ANY, T_MENU);
    probe(OBS_P_CreateSequencePlayer, OBS_ENTER, RA_T0, T0);
}

static uint64_t at_s(double s)
{
    return T0 + (uint64_t)(s * 1000000.0);
}

/* ---- tests ---------------------------------------------------------------------------------------------- */
static void test_start(void)
{
    int at;
    uint64_t t;
    int bad = 0;
    pdos_profile.reset();
    g_lseq.n = 0;
    g_lseq.over = 0;
    pdos_seq_set_log(log_sink, &g_lseq);
    CHECK(pdos_seq_config_errors() == 0, "C.11.2: every call-site row resolves (%d unresolved)", pdos_seq_config_errors());
    CHECK(pdos_seq_intro()->state == PDOS_TL_IDLE && !pdos_seq_intro_view() && pdos_seq_core()->scene == PDOS_CS_BOOT &&
              pdos_seq_core()->title_choice == -1,
          "after the reset: the intro idle, no intro view, BOOT");
    probe(OBS_P_RunIntroAndTitleMenu, OBS_ENTER, RA_ANY, T_MENU);
    probe(OBS_P_CreateSequencePlayer, OBS_ENTER, 0x11E00123u, T_MENU + 10u);
    CHECK(pdos_seq_intro()->state == PDOS_TL_IDLE && g_lseq.n == 0,
          "CreateSequencePlayer from another call site starts nothing");
    pdos_compose_core_present(g_whole);
    CHECK(pdos_compose_kind() == PDOS_FRAME_A, "before t0 the profile presents the A frame (D4a)");
    probe(OBS_P_CreateSequencePlayer, OBS_ENTER, RA_T0, T0);
    CHECK(pdos_seq_intro()->state == PDOS_TL_RUN && pdos_seq_intro()->grid.t0_us == T0 &&
              pdos_seq_intro()->seq == PDOS_SEQ_INTRO,
          "C.6.1: the intro runs from t0 = the probe CreateSequencePlayer ra 11E0:00A5");
    CHECK(g_lseq.n > 0 && strcmp(g_lseq.s[0].op, "start") == 0 && g_lseq.s[0].us == T0 && g_lseq.s[0].frame == 0u &&
              g_lseq.s[0].seq == PDOS_SEQ_INTRO,
          "the step log starts with `start` at t0, frame 0, sequence 1");
    CHECK(pdos_seq_core()->scene == PDOS_CS_INTRO && pdos_seq_intro_view() && pdos_scene_is_ready(1) &&
              pdos_scene_is_ready(2),
          "INTRO; the intro view: scene rows 1 and 2 ready");
    CHECK(pdos_compose_kind() == PDOS_FRAME_N, "from t0 the DOS profile presents the N frame (page 0 of pdos_mn)");
    {
        /* the movie window: dialog 148 (scene row 25, bound to its window) stays above row 1 */
        ObsEvent e = pdos_mkevent(OBS_DLG_CREATE, 7, T0 + 200u);
        probe(OBS_P_GR_DialogOpen, OBS_ENTER, 0x11E00044u, T0 + 100u);
        e.u.create.tmpl = 148;
        pdos_profile.on_event(&e);
        probe(OBS_P_GR_DialogOpen, OBS_EXIT, 0x11E00044u, T0 + 300u);
        CHECK(pdos_scene_top() != NULL && pdos_scene_top()->row == 25 && pdos_scene_is_ready(25) &&
                  pdos_compose_kind() == PDOS_FRAME_N,
              "the movie window (row 25, dialog 148) on top: ready while the intro shows, the N frame stays");
    }
    ref_start(T0);
    for (t = T0; t <= at_s(30.0); t += TICK) {
        pdos_profile.advance(t);
        pdos_tl_run(&g_ref, t);
        if ((t - T0) % (TICK * 61u) == 0u) {
            bad += mach_hash(pdos_mn()) != mach_hash(&g_refm);
        }
    }
    CHECK(log_equal(&g_lseq, &g_lref, &at), "30 s of ticks: the step log equals the directly driven intro's "
                                            "(%d and %d steps, first difference %d)", g_lseq.n, g_lref.n, at);
    CHECK(bad == 0 && mach_hash(pdos_mn()) == mach_hash(&g_refm),
          "and pdos_mn() equals the reference machine at every sample (%d differ)", bad);
}

/* the hidden-profile rule (C.5.6): through the present layer, the Windows profile visible, the DOS
 * profile's timeline advances at every tick */
static void test_hidden(void)
{
    int at;
    uint64_t t;
    present_reset();
    present_profile_register(PRESENT_PROFILE_DOS, &pdos_profile);
    g_lseq.n = 0;
    g_lseq.over = 0;
    pdos_seq_set_log(log_sink, &g_lseq);
    probe(OBS_P_RunIntroAndTitleMenu, OBS_ENTER, RA_ANY, T_MENU);
    probe(OBS_P_CreateSequencePlayer, OBS_ENTER, RA_T0, T0);
    ref_start(T0);
    for (t = T0; t <= at_s(12.0); t += TICK) {
        present_tick_at(t);
    }
    pdos_tl_run(&g_ref, t - TICK);
    CHECK(present_profile_visible() == PRESENT_PROFILE_WINDOWS && pdos_seq_intro()->now_us == t - TICK,
          "C.5.6: the hidden DOS profile's intro reached the last tick's time (%llu)",
          (unsigned long long)(pdos_seq_intro()->now_us - T0));
    CHECK(log_equal(&g_lseq, &g_lref, &at) && mach_hash(pdos_mn()) == mach_hash(&g_refm),
          "and equals the reference (first difference %d)", at);
    present_profile_register(PRESENT_PROFILE_DOS, NULL);
    present_reset();
}

/* C.6.4 source 1 and C.6.6 (the core leaves its title in the dissolve) */
static void test_skip_and_title_exit(void)
{
    int at;
    uint64_t tk = at_s(10.0);
    uint64_t td;
    uint64_t h;
    int n;
    seq_start(&g_lseq);
    ref_start(T0);
    ticks(T0, tk);
    probe(OBS_P_SetGameCursor, OBS_ENTER, RA_BSKIP, tk);
    CHECK(pdos_seq_intro()->nkeys == 0u && pdos_seq_intro()->state == PDOS_TL_RUN,
          "SetGameCursor ra 11E0:094E (the Birth skip) is no intro key");
    probe(OBS_P_SetGameCursor, OBS_ENTER, RA_SKIP, tk + 1u);
    pdos_tl_run(&g_ref, tk + 1u);
    pdos_tl_key(&g_ref, tk + 1u, PDOS_KEY_ANY);
    td = at_s(11.0);
    ticks(tk + 1u, td);
    pdos_tl_run(&g_ref, td);
    CHECK(log_equal(&g_lseq, &g_lref, &at) && mach_hash(pdos_mn()) == mach_hash(&g_refm),
          "C.6.4 source 1: the core's skip at 10 s acts as pdos_tl_key(PDOS_KEY_ANY) (first difference %d)", at);
    CHECK(count_op(&g_lseq, "loop_a_end") == 1 && count_op(&g_lseq, "loop_b_end") == 1 &&
              pdos_seq_intro()->wait_kind == PDOS_W_DISSOLVE && pdos_seq_intro()->state == PDOS_TL_RUN,
          "the pan ended and the dissolve runs at 11 s");
    probe(OBS_P_MenuZ, OBS_ENTER, RA_MZ_TITLE, td);
    CHECK(pdos_seq_core()->mz_active && pdos_seq_core()->mz_kind == PDOS_MZ_TITLE && pdos_seq_intro()->state == PDOS_TL_RUN,
          "MenuZ entry with ra 11E0:0729: the title kind; the intro continues");
    g_ax = 2u;
    probe(OBS_P_MenuZ, OBS_EXIT, RA_MZ_TITLE, td + 10u);
    n = find_op(&g_lseq, "finish", 0);
    CHECK(pdos_seq_intro()->state == PDOS_TL_ABANDONED && count_op(&g_lseq, "tail") == 1 &&
              count_op(&g_lseq, "show") == 1 && count_op(&g_lseq, "title") == 1 && n >= 0 &&
              n + 2 == g_lseq.n && last_is(&g_lseq, "title_box") && !pdos_seq_core()->mz_active,
          "C.6.6: the MenuZ exit with ra 11E0:0729 in the dissolve: abandon with finish (tail, show, title, "
          "finish), then the title box (D4b2b2)");
    CHECK(g_lseq.s[g_lseq.n - 1].arg == 2 && g_lseq.s[g_lseq.n - 1].us == td + 10u &&
              pdos_seq_title_state() == PDOS_TB_CHOSEN && pdos_seq_title_box() != NULL &&
              pdos_seq_title_box()->sel == 2,
          "C.6.6, C.7.2: the box shows the chosen row (2) at the finish instant; the choice made (CHOSEN)");
    {
        PdosMenuBox rb;
        pdos_tl_finish(&g_ref, td + 10u);
        ref_box(&g_refm, 2, &rb);
        CHECK(mach_hash(pdos_mn()) == mach_hash(&g_refm),
              "the dissolve completed at once and the box is drawn over the logo on black (equal to the "
              "reference finished and boxed by the model)");
    }
    CHECK(pdos_seq_intro_view() && pdos_compose_kind() == PDOS_FRAME_N,
          "the DOS view holds the box (the N frame) until the core's next scene");
    h = mach_hash(pdos_mn());
    n = g_lseq.n;
    ticks(td + 10u, at_s(20.0));
    CHECK(g_lseq.n == n && mach_hash(pdos_mn()) == h, "nothing changes afterwards (%d steps more)", g_lseq.n - n);
}

/* C.6.6: the title exit in the pan is a plain stop; a setup MenuZ exit finishes nothing */
static void test_title_exit_pan(void)
{
    uint64_t t = at_s(5.0);
    uint64_t h;
    seq_start(&g_lseq);
    ticks(T0, t);
    probe(OBS_P_MenuZ, OBS_EXIT, RA_MZ_SETUP, t);
    CHECK(pdos_seq_intro()->state == PDOS_TL_RUN, "a MenuZ exit with ra 10E8:0528 finishes nothing");
    g_ax = 1u;
    ref_start(T0);
    pdos_tl_run(&g_ref, t + 5u);
    probe(OBS_P_MenuZ, OBS_EXIT, RA_MZ_TITLE, t + 5u);
    CHECK(pdos_seq_intro()->state == PDOS_TL_ABANDONED && count_op(&g_lseq, "tail") == 0 &&
              count_op(&g_lseq, "title") == 0 && last_is(&g_lseq, "title_box") &&
              strcmp(g_lseq.s[g_lseq.n - 2].op, "finish") == 0,
          "the title exit in the pan: a plain stop (no tail, no show), then the title box (C.6.6)");
    {
        PdosMenuBox rb;
        const PdosMenuBox *b = pdos_seq_title_box();
        uint16_t pan_font = g_refm.cur->font;
        pdos_tl_finish(&g_ref, t + 5u);
        g_refm.cur->font = 1u;           /* extension D5P: R:01A8:0486 draws in font 1 (O2:0BBE..0BC2), not the pan's */
        ref_box(&g_refm, 1, &rb);
        CHECK(g_lseq.s[g_lseq.n - 1].arg == 1 && pdos_seq_title_state() == PDOS_TB_CHOSEN &&
                  mach_hash(pdos_mn()) == mach_hash(&g_refm),
              "C.6.6: the box with the chosen row (1) over the frozen pan (equal to the reference)");
        CHECK(pan_font != 1u && b != NULL && b->font == 1u && pdos_mn()->cur->font == 1u && b->h == rb.h &&
                  b->w == rb.w && b->right == rb.right && b->bottom == rb.bottom,
              "D5P: the C.6.6 box in the title font 1 (O2:0BC2), laid out as at the hand-over, not in the pan's "
              "font %u (the credits', O2:052C): h %d, w %d", (unsigned)pan_font, b != NULL ? (int)b->h : -1,
              b != NULL ? (int)b->w : -1);
    }
    h = mach_hash(pdos_mn());
    ticks(t + 5u, at_s(9.0));
    CHECK(mach_hash(pdos_mn()) == h && pdos_seq_intro_view(), "the pan and slot 1 stay frozen; the view holds it");
}

/* the last step of the intro's sequence is `op` (D4b3: Birth's steps follow it in the same log) */
static int last_intro_is(const char *op)
{
    int i;
    for (i = g_lseq.n - 1; i >= 0; i--) {
        if (g_lseq.s[i].seq == PDOS_SEQ_INTRO) {
            return strcmp(g_lseq.s[i].op, op) == 0;
        }
    }
    return 0;
}

/* C.6.6: Birth's start in the dissolve; the outro starts nothing */
static void test_birth_start(void)
{
    uint64_t tk = at_s(30.0);
    uint64_t td = at_s(31.0);
    seq_start(&g_lseq);
    ticks(T0, tk);
    probe(OBS_P_SetGameCursor, OBS_ENTER, RA_SKIP, tk);
    ticks(tk, td);
    probe(OBS_P_SeekSequence, OBS_ENTER, RA_OUTRO, td);
    CHECK(pdos_seq_intro()->state == PDOS_TL_RUN && pdos_seq_core()->scene == PDOS_CS_OUTRO && pdos_seq_intro_view(),
          "SeekSequence ra 11E0:0889 (the outro): OUTRO, the intro continues, the view holds");
    probe(OBS_P_SeekSequence, OBS_ENTER, RA_BIRTH, td + 5u);
    CHECK(pdos_seq_intro()->state == PDOS_TL_ABANDONED && count_op(&g_lseq, "tail") == 1 &&
              count_op(&g_lseq, "show") == 1 && last_intro_is("finish") && page_equal(pdos_mn(), 0, 1),
          "C.6.6: Birth's start (SeekSequence ra 11E0:01AA) in the dissolve: abandon with finish (the intro's last "
          "step; DOS Birth's steps follow), page 0 = page 1 (Birth's first dim draw is of the empty string)");
    pdos_compose_core_present(g_whole);
    CHECK(pdos_seq_core()->scene == PDOS_CS_BIRTH && !pdos_seq_intro_view() && pdos_seq_birth_view() &&
              pdos_scene_is_ready(9) && pdos_seq_birth()->state == PDOS_TL_RUN &&
              pdos_seq_birth()->grid.t0_us == td + 5u && pdos_compose_kind() == PDOS_FRAME_N,
          "BIRTH: the intro view ends; DOS Birth (D4b3) starts at the probe's time and its view shows: the N frame");
    /* Birth's start in the pan: a plain stop */
    seq_start(&g_lseq);
    ticks(T0, at_s(3.0));
    probe(OBS_P_SeekSequence, OBS_ENTER, RA_BIRTH, at_s(3.0));
    CHECK(pdos_seq_intro()->state == PDOS_TL_ABANDONED && count_op(&g_lseq, "tail") == 0 && !pdos_seq_intro_view(),
          "Birth's start in the pan: a plain stop, the view ends");
}

/* C.5.3: a tick at t, then an event and a probe at the same microsecond, against no tick there and
 * against the reference; at a column's key-test instant of loop A (a key there is seen by the next test)
 * and of loop B */
static void test_same_us(void)
{
    static const int cols[2] = {150, 100};
    int c;
    for (c = 0; c < 2; c++) {
        int at;
        PdosGrid g;
        uint32_t v = c == 0 ? (uint32_t)((21 * cols[c]) / 4) : (uint32_t)((21 * cols[c] + 6720) / 4);
        uint64_t ts;
        uint64_t h1;
        g.t0_us = T0;
        ts = pdos_frame_us(&g, pdos_tick_frame(v));
        /* A: ticks up to ts, then the event and the skip at ts */
        seq_start(&g_lseq);
        ticks(T0, ts);
        event(OBS_WND_SHOW, ts);
        probe(OBS_P_SetGameCursor, OBS_ENTER, RA_SKIP, ts);
        ticks(ts, at_s(62.0));
        h1 = mach_hash(pdos_mn());
        /* B: ticks up to ts - 1 only, then the skip at ts */
        seq_start(&g_lb);
        ticks(T0, ts - 1u);
        probe(OBS_P_SetGameCursor, OBS_ENTER, RA_SKIP, ts);
        ticks(ts, at_s(62.0));
        CHECK(log_equal(&g_lseq, &g_lb, &at) && mach_hash(pdos_mn()) == h1,
              "loop %c column %d: a tick, an event and the skip at one microsecond equal the skip alone "
              "(first difference %d)", c == 0 ? 'A' : 'B', cols[c], at);
        ref_start(T0);
        pdos_tl_run(&g_ref, ts);
        pdos_tl_key(&g_ref, ts, PDOS_KEY_ANY);
        pdos_tl_run(&g_ref, at_s(62.0));
        {
            PdosMenuBox rb;
            ref_box(&g_refm, 0, &rb);           /* the title box at the hand-over (D4b2b2) */
        }
        CHECK(log_equal(&g_lseq, &g_lref, &at) && mach_hash(&g_refm) == h1 && count_op(&g_lref, "title") == 1 &&
                  count_op(&g_lseq, "title_box") == 1,
              "and the reference with the key at that microsecond, boxed at the hand-over (first difference %d)", at);
    }
}

/* C.6.4 source 2 (the entry point for D4c's filter) */
static void test_view_key(void)
{
    seq_start(&g_lseq);
    ticks(T0, at_s(40.0));
    pdos_seq_view_key(at_s(40.0), 'n');
    ticks(at_s(40.0), at_s(45.0));
    CHECK(pdos_intro_at_title(pdos_seq_intro()) && pdos_intro_preselect(pdos_seq_intro()) == 0,
          "pdos_seq_view_key('n') in loop B: the hand-over with title item 0 preselected");
    CHECK(pdos_seq_title_state() == PDOS_TB_HOLD && count_op(&g_lseq, "title_box") == 0 && page_equal(pdos_mn(), 0, 1),
          "C.7.1 (T4 hold): with a preselection no box; the logo on black stays");
    pdos_seq_view_key(at_s(46.0), PDOS_KEY_ANY);
    CHECK(pdos_seq_intro()->nkeys == 0u && pdos_seq_intro()->state == PDOS_TL_DONE,
          "a view key after the program's end goes nowhere");
}

/* draft B 2.1 / C.3: an exit probe's timelines reach its time before the scene pops; the title dialog
 * keeps the N frame */
static void test_order(void)
{
    uint64_t t = at_s(21.0);
    seq_start(&g_lseq);
    ticks(T0, at_s(20.0));
    probe(OBS_P_GR_DialogOpen, OBS_ENTER, RA_TITLE_DLG, t);
    CHECK(pdos_scene_top() != NULL && pdos_scene_top()->row == 2 && pdos_compose_kind() == PDOS_FRAME_N,
          "the core's title dialog (scene row 2) on top: the N frame stays");
    probe(OBS_P_GR_DialogOpen, OBS_EXIT, RA_TITLE_DLG, t + 700u);
    CHECK(pdos_seq_intro()->now_us == t + 700u && pdos_seq_core()->scene == PDOS_CS_TITLE &&
              pdos_seq_core()->t_scene_us == t + 700u,
          "the exit: the intro reached the probe's time; TITLE");
}

/* C.11.6 */
static void test_unexpected(void)
{
    uint32_t d0;
    pdos_profile.reset();
    pdos_seq_set_log(NULL, NULL);
    d0 = pdos_diag_count(PDOS_DIAG_SEQ);
    probe(OBS_P_RunIntroAndTitleMenu, OBS_ENTER, RA_ANY, T_MENU);
    probe(OBS_P_SetGameCursor, OBS_ENTER, RA_SKIP, T_MENU + 5u);
    CHECK(pdos_diag_count(PDOS_DIAG_SEQ) == d0 + 1u && pdos_seq_intro()->state == PDOS_TL_IDLE,
          "a core skip with no intro started: PDOS_DIAG_SEQ, nothing else");
    probe(OBS_P_CreateSequencePlayer, OBS_ENTER, RA_T0, T0);
    ticks(T0, at_s(2.0));
    probe(OBS_P_MenuZ, OBS_ENTER, 0x12201234u, at_s(2.0));
    CHECK(pdos_diag_count(PDOS_DIAG_SEQ) == d0 + 2u && pdos_seq_intro()->state == PDOS_TL_ABANDONED &&
              !pdos_seq_intro_view() && pdos_seq_core()->mz_kind == PDOS_MZ_OTHER,
          "a MenuZ of unknown kind during the core's intro: abandoned, the core-driven scene draws, PDOS_DIAG_SEQ");
    probe(OBS_P_CreateSequencePlayer, OBS_ENTER, RA_T0, at_s(3.0));
    CHECK(pdos_seq_intro()->state == PDOS_TL_RUN && pdos_seq_intro()->grid.t0_us == at_s(3.0) && pdos_seq_intro_view() &&
              pdos_diag_count(PDOS_DIAG_SEQ) == d0 + 2u,
          "a new start after an abandon: a new t0, no diagnostic");
    probe(OBS_P_CreateSequencePlayer, OBS_ENTER, RA_T0, at_s(4.0));
    CHECK(pdos_seq_intro()->state == PDOS_TL_RUN && pdos_seq_intro()->grid.t0_us == at_s(4.0) &&
              pdos_diag_count(PDOS_DIAG_SEQ) == d0 + 3u,
          "a second start while the intro runs: PDOS_DIAG_SEQ and a new t0");
    probe(OBS_P_RunIntroAndTitleMenu, OBS_EXIT, RA_ANY, at_s(5.0));
    CHECK(pdos_seq_intro()->state == PDOS_TL_ABANDONED && !pdos_seq_intro_view() &&
              pdos_diag_count(PDOS_DIAG_SEQ) == d0 + 4u && pdos_seq_core()->scene == PDOS_CS_PLAY,
          "RunIntroAndTitleMenu returns while the intro runs: abandoned, PDOS_DIAG_SEQ, the view ends");
    probe(OBS_P_RunIntroAndTitleMenu, OBS_ENTER, RA_ANY, at_s(6.0));
    probe(OBS_P_CreateSequencePlayer, OBS_ENTER, RA_T0, at_s(7.0));
    probe(OBS_P_RunNewGameSetup, OBS_ENTER, RA_SETUP, at_s(8.0));
    CHECK(pdos_seq_intro()->state == PDOS_TL_ABANDONED && !pdos_seq_intro_view() &&
              pdos_diag_count(PDOS_DIAG_SEQ) == d0 + 5u && pdos_seq_core()->scene == PDOS_CS_SETUP,
          "the setup entered while the intro runs: abandoned, PDOS_DIAG_SEQ, SETUP");
}

/* draft B 4.4: the menu box model on hand-written lines (a header, three items, one with '_') */
static void test_menubox_model(void)
{
    static const uint8_t l0[] = "Head";
    static const uint8_t l1[] = " Alpha";
    static const uint8_t l2[] = "_Beta";
    static const uint8_t l3[] = " Gamma";
    const uint8_t *lines[4];
    PdosMach m;
    PdosMenuBox b;
    PdosPort *p;
    int16_t h;
    int16_t w;
    int dis = -1;
    uint64_t h0;
    int i;
    lines[0] = l0;
    lines[1] = l1;
    lines[2] = l2;
    lines[3] = l3;
    pdos_mach_init(&m);
    pdos_mach_reset(&m);
    p = m.cur;
    p->font = 1u;
    h = pdos_line_height(1);
    if (h == 9) {
        h = 8;
    }
    w = 0;
    for (i = 0; i < 4; i++) {
        int16_t lw = pdos_text_width(p, lines[i]);
        w = lw > w ? lw : w;
    }
    memset(&b, 0, sizeof b);
    CHECK(pdos_menubox_layout(&b, &m, p, lines, 4, 100, 140) == 3 && b.nitems == 3 && b.first_item == 1 &&
              b.nlines == 4 && b.h == h && b.w == w && b.right == 100 + w + 8 && b.bottom == 140 + 4 * h + 6 &&
              b.framed && b.sel == -1,
          "B 4.4 layout: 3 items from line 1, h %d (FontLineHeight, 9 -> 8), W %d (the widest line), right x + W + 8, "
          "bottom y + 4h + 6, framed at an even y", (int)b.h, (int)b.w);
    CHECK(b.key[0] == 'A' && b.key[1] == 'B' && b.key[2] == 'G' && b.key[3] == PDOS_MENUBOX_NOKEY &&
              b.bar == 7u && b.bar2 == 22 && b.hdr == 15u,
          "the hotkeys are the bytes after ' ' or '_' (DGROUP:DC4A); bar 7, its pair 22, headers 15");
    b.h8 = 1u;
    (void)pdos_menubox_layout(&b, &m, p, lines, 4, 100, 180);
    CHECK(b.h == 8 && b.h8 == 1u && b.nlines == (192 - 180) / 8 && b.bottom == 180 + b.nlines * 8 + 6,
          "h8 sets h to 8 (RV2-11); the lines are clamped to (192 - y) / h (%d)", (int)b.nlines);
    b.h8 = 0u;
    pdos_put(&m.port[0], 100, 141, 15u, 0, NULL);
    (void)pdos_menubox_layout(&b, &m, p, lines, 4, 100, 141);
    CHECK(!b.framed && b.bar == 15u && b.bar2 == -1 && b.hdr == 3u,
          "an odd y: frameless, the bar is the screen pixel at (x, y) (G#14), no pair, headers 3 on a bar of 15");
    (void)pdos_menubox_layout(&b, &m, p, lines, 4, 100, 139);
    CHECK(!b.framed && b.bar == 7u && b.bar2 == 8, "y 139: bar 7 with the pair 8, and no box (odd y)");
    /* the row query */
    b.disabled = 2u;
    (void)pdos_menubox_layout(&b, &m, p, lines, 4, 100, 140);
    CHECK(pdos_menubox_row(&b, 110, (int16_t)(140 + 4 + h), &dis) == 0 && dis == 0 &&
              pdos_menubox_row(&b, 110, (int16_t)(140 + 4 + 2 * h), &dis) == 1 && dis == 1 &&
              pdos_menubox_row(&b, 110, (int16_t)(140 + 4 + 3 * h + h - 1), NULL) == 2,
          "the row query: trunc((my - y - 4) / h) - first_item; the disabled bit reported");
    CHECK(pdos_menubox_row(&b, 110, (int16_t)(140 + 4), NULL) == -1 &&
              pdos_menubox_row(&b, 110, (int16_t)(140 + 4 + 4 * h), NULL) == -1 &&
              pdos_menubox_row(&b, 99, (int16_t)(140 + 4 + h), NULL) == -1 &&
              pdos_menubox_row(&b, b.right, (int16_t)(140 + 4 + h), NULL) == 0 &&
              pdos_menubox_row(&b, (int16_t)(b.right + 1), (int16_t)(140 + 4 + h), NULL) == -1,
          "no row on the header, below the items, left of x or right of `right`");
    CHECK(pdos_menubox_hotkey(&b, -1, 'a') == 0 && pdos_menubox_hotkey(&b, 0, 'b') == 1 &&
              pdos_menubox_hotkey(&b, 1, 'B') == -1 && pdos_menubox_hotkey(&b, 0, 'A') == -1 &&
              pdos_menubox_hotkey(&b, 0, 'g' - 0x40) == 2 && pdos_menubox_hotkey(&b, -1, 'z') == -1,
          "the hotkey search: from the next item up, low 5 bits, no wrap (R:1D05:03FD..03E0)");
    /* drawing and the highlight's moves */
    b.disabled = 0u;
    pdos_mach_reset(&m);
    p = m.cur;
    p->font = 1u;
    (void)pdos_menubox_layout(&b, &m, p, lines, 4, 100, 140);
    pdos_fill_rect(p, 0, 0, 320, 200, 5u);
    pdos_menubox_draw(&m, p, &b, lines);
    CHECK(pdos_get(&m.port[0], b.right - 2, 140 + 3) == 7u && pdos_get(&m.port[0], 100, 140) == 0u &&
              pdos_get(&m.port[0], 110, 141) == 8u && pdos_get(&m.port[0], 101, 150) == 15u &&
              pdos_get(&m.port[0], b.right + 1, b.bottom + 1) == 8u &&
              pdos_get(&m.port[0], b.right + 2, b.bottom + 2) == 0u &&
              pdos_get(&m.port[0], b.right + 3, b.bottom + 3) == 5u,
          "the box: colour 7 inside, bevel 15/8, a black outline (R:1D05:096C), nothing outside");
    h0 = mach_hash(&m);
    pdos_menubox_select(p, &b, 1);
    CHECK(pdos_get(&m.port[0], b.right - 2, 140 + 4 + 2 * h + 1) == 11u &&
              pdos_get(&m.port[0], b.right - 2, 140 + 4 + h + 1) == 7u && b.sel == 1,
          "select(1): the row's bar colour becomes 11 (R:1D05:02C0..02EE)");
    pdos_menubox_select(p, &b, 2);
    CHECK(pdos_get(&m.port[0], b.right - 2, 140 + 4 + 2 * h + 1) == 7u &&
              pdos_get(&m.port[0], b.right - 2, 140 + 4 + 3 * h + 1) == 11u,
          "select(2): the old row back to the bar colour, the new one 11");
    pdos_menubox_select(p, &b, -1);
    CHECK(mach_hash(&m) == h0, "select(-1): the box as drawn (the recolouring is undone exactly)");
    pdos_mach_free(&m);
}

/* C.7: the title box through the profile's callbacks */
static void test_title_box(void)
{
    PdosMenuBox rb;
    const PdosMenuBox *b;
    uint64_t te = at_s(70.0);
    uint64_t h;
    int i;
    int j;
    int n;
    g_ax = 0u;
    g_sel = -1;
    seq_start(&g_lseq);
    ref_start(T0);
    CHECK(pdos_seq_pointer_hidden() == 1, "C.11.5: the pointer is hidden while the DOS intro runs");
    ticks(T0, te);
    pdos_tl_run(&g_ref, te);
    i = find_op(&g_lseq, "title_box", 0);
    j = find_op(&g_lref, "title", 0);
    CHECK(i >= 0 && j >= 0 && g_lseq.s[i].frame == 4766u && g_lseq.s[i].us == g_lref.s[j].us && g_lseq.s[i].arg == 0 &&
              g_lseq.s[i].seq == PDOS_SEQ_INTRO && count_op(&g_lseq, "title_box") == 1,
          "C.7.1 (T4): no preselection: the box at the hand-over (frame 4766, the `title` step's instant), row 0");
    ref_box(&g_refm, 0, &rb);
    b = pdos_seq_title_box();
    CHECK(b != NULL && memcmp(b, &rb, sizeof rb) == 0 && mach_hash(pdos_mn()) == mach_hash(&g_refm),
          "the box equals the model drawn on the reference from the store's TITLE_MENU (D5P: no Quit row)");
    CHECK(b != NULL && b->nitems == g_rdos_items && g_rn == g_rdos_items && b->x == TB_X && b->y == TB_Y &&
              b->framed && b->font == 1u && b->sel == 0,
          "C.7.1, C.7.3: the %d DOS items only (D5P: no added Quit row) at (100, 140), font 1, framed", g_rdos_items);
    CHECK(pdos_seq_title_state() == PDOS_TB_SHOWN && pdos_seq_pointer_hidden() == 0 && pdos_compose_kind() == PDOS_FRAME_N,
          "SHOWN; the pointer rule leaves B's table (C.11.5); the N frame");
    {
        /* <outdir>/title-box.bmp: the DOS view at the hand-over, for inspection (build output only) */
        char path[1200];
        uint8_t rgb[768];
        pdos_dac_to_rgb8(&pdos_mn()->dac, rgb);
        snprintf(path, sizeof path, "%s\\title-box.bmp", g_outdir);
        CHECK(hh_write_bmp(path, pdos_mn()->page[0].px, PDOS_SCR_W, PDOS_SCR_H, rgb) == 0, "title-box.bmp written");
    }
    h = mach_hash(pdos_mn());
    n = g_lseq.n;
    ticks(te, at_s(75.0));
    CHECK(g_lseq.n == n && mach_hash(pdos_mn()) == h, "the box stays without input (%d steps more)", g_lseq.n - n);
    CHECK(pdos_seq_title_view_row(at_s(75.0), 3) == 1 && b->sel == 3 && last_is(&g_lseq, "title_row") &&
              g_lseq.s[g_lseq.n - 1].arg == 3,
          "C.7.2 (T4): the view's own row moves (D4c's entry point): row 3");
    CHECK(pdos_seq_title_view_row(at_s(75.0), b->nitems) == 0 && pdos_seq_title_view_row(at_s(75.0), -1) == 0 &&
              b->sel == 3,
          "rows outside 0 .. nitems - 1 are refused");
    probe(OBS_P_MenuZ, OBS_ENTER, RA_MZ_TITLE, at_s(76.0));
    probe(OBS_P_IsKeyPending, OBS_ENTER, RA_KEYPOLL, at_s(76.05));
    CHECK(pdos_seq_core()->mz_ready && pdos_seq_core()->mz_sel == -1 && b->sel == 3,
          "MenuZ's key poll (IsKeyPending ra 1220:0AA5): ready; an unreadable selection changes nothing");
    g_sel = 2;
    probe(OBS_P_IsKeyPending, OBS_ENTER, RA_KEYPOLL, at_s(76.1));
    CHECK(pdos_seq_core()->mz_sel == 2 && b->sel == 2 && last_is(&g_lseq, "title_row") && g_lseq.s[g_lseq.n - 1].arg == 2,
          "C.7.2: the core's title MenuZ ready: the box shows the core's selection (2)");
    CHECK(pdos_seq_title_view_row(at_s(76.2), 4) == 0 && b->sel == 2,
          "a view row is refused while the core's selection rules");
    probe(OBS_P_IsKeyPending, OBS_ENTER, 0x12201111u, at_s(76.3));
    g_sel = 3;
    probe(OBS_P_IsKeyPending, OBS_ENTER, RA_KEYPOLL, at_s(76.4));
    CHECK(b->sel == 3, "the box follows each poll (3)");
    pdos_menubox_select(g_refm.cur, &rb, 3);
    CHECK(mach_hash(pdos_mn()) == mach_hash(&g_refm), "and equals the reference with the same highlight moves");
    g_ax = 4u;
    probe(OBS_P_MenuZ, OBS_EXIT, RA_MZ_TITLE, at_s(77.0));
    CHECK(pdos_seq_title_state() == PDOS_TB_CHOSEN && b->sel == 4 && pdos_seq_core()->title_choice == 4 &&
              last_is(&g_lseq, "title_chosen") && g_lseq.s[g_lseq.n - 1].arg == 4 && !pdos_seq_core()->mz_ready,
          "C.7.4: the core's choice (4): the chosen row, CHOSEN; the box stays");
    pdos_menubox_select(g_refm.cur, &rb, 4);
    h = mach_hash(pdos_mn());
    n = g_lseq.n;
    ticks(at_s(77.0), at_s(79.0));
    CHECK(h == mach_hash(&g_refm) && mach_hash(pdos_mn()) == h && g_lseq.n == n,
          "the omitted waits: nothing changes until the core's next scene");
    g_sel = -1;
    probe(OBS_P_GR_DialogOpen, OBS_ENTER, RA_TITLE_DLG, at_s(80.0));
    probe(OBS_P_GR_DialogOpen, OBS_EXIT, RA_TITLE_DLG, at_s(80.1));
    CHECK(pdos_seq_title_state() == PDOS_TB_SHOWN && b->sel == 0 && pdos_seq_core()->title_choice == -1 &&
              last_is(&g_lseq, "title_redraw") && g_lseq.s[g_lseq.n - 1].us == at_s(80.1),
          "C.7.4: dialog 139 again after a choice: the box drawn again (R:01A8:0807), row 0, SHOWN");
    ref_box(&g_refm, 0, &rb);
    CHECK(mach_hash(pdos_mn()) == mach_hash(&g_refm), "over the current DOS screen (equal to the reference)");
    probe(OBS_P_SeekSequence, OBS_ENTER, RA_BIRTH, at_s(85.0));
    CHECK(pdos_seq_title_state() == PDOS_TB_NONE && pdos_seq_title_box() == NULL && !pdos_seq_intro_view(),
          "Birth's start ends the view (D4b3's Birth follows)");
    /* T4 hold, then back to the menu: the box is drawn there */
    g_ax = 1u;
    seq_start(&g_lseq);
    ticks(T0, at_s(40.0));
    pdos_seq_view_key(at_s(40.0), 'L');
    ticks(at_s(40.0), at_s(45.0));
    probe(OBS_P_MenuZ, OBS_EXIT, RA_MZ_TITLE, at_s(45.0));
    CHECK(pdos_seq_title_state() == PDOS_TB_HOLD && count_op(&g_lseq, "title_box") == 0 && page_equal(pdos_mn(), 0, 1),
          "a preselection: no box, the logo on black held, also after the core's choice");
    probe(OBS_P_GR_DialogOpen, OBS_EXIT, RA_TITLE_DLG, at_s(50.0));
    CHECK(pdos_seq_title_state() == PDOS_TB_SHOWN && last_is(&g_lseq, "title_redraw"),
          "back to the menu after it (a failed load): the box is drawn (R:01A8:0807)");
}

/* the frame watch (the harness's model goldens, C-9) */
static uint32_t g_wfr[4];
static uint64_t g_wus[4];
static uint64_t g_whash[4];
static int g_wstate[4];
static int g_wnum;

static void watch_cb(void *ctx, uint32_t f, uint64_t us)
{
    (void)ctx;
    if (g_wnum < 4) {
        g_wfr[g_wnum] = f;
        g_wus[g_wnum] = us;
        g_whash[g_wnum] = mach_hash(pdos_mn());
        g_wstate[g_wnum] = pdos_seq_title_state();
        g_wnum++;
    }
}

static void test_watch(void)
{
    static const uint32_t frames[3] = {4766u, 54u, 1952u};
    PdosGrid g;
    int k;
    int ok = 1;
    g.t0_us = T0;
    g_wnum = 0;
    g_ax = 0u;
    g_sel = -1;
    pdos_seq_set_watch(frames, 3, watch_cb, NULL);
    seq_start(&g_lseq);
    ticks(T0, at_s(70.0));
    pdos_seq_set_watch(NULL, 0, NULL, NULL);
    CHECK(g_wnum == 3 && g_wfr[0] == 54u && g_wfr[1] == 1952u && g_wfr[2] == 4766u,
          "the watch: once per frame, in order (%d calls)", g_wnum);
    for (k = 0; k < g_wnum && k < 2; k++) {
        ref_start(T0);
        pdos_tl_run(&g_ref, g_wus[k]);
        ok &= g_wus[k] == pdos_frame_us(&g, g_wfr[k]) && g_whash[k] == mach_hash(&g_refm);
    }
    CHECK(ok, "at t0 + pdos_frame_us(F), between the ticks, the machine equals the reference run to that instant");
    CHECK(g_wnum == 3 && g_wus[2] == pdos_frame_us(&g, 4766u) && g_wstate[2] == PDOS_TB_SHOWN,
          "at the hand-over's frame the title box is already drawn");
}

/* ---- DOS Birth through the sequencer (extension D4b3; C.8.1, C.8.4, C.8.7, C.8.8, C.11.3, C.11.5) ---------- */
#define RA_BWC 0x11E001B2u           /* BeginWorldCreation@11E0:01AD */
#define RA_BEND 0x11E001E8u          /* DestroySequencePlayer@11E0:01E3: the core's Birth ends */

/* the reference machine set to m's state (pages, ports, DAC, flags): Birth's reference starts on the
 * screen the intro left */
static void mach_copy(PdosMach *d, const PdosMach *s)
{
    int p;
    for (p = 0; p < PDOS_PAGES; p++) {
        ptrdiff_t k = s->port[p].s - &s->page[0];
        memcpy(d->page[p].px, s->page[p].px, (size_t)s->page[p].stride * (size_t)s->page[p].h);
        d->port[p] = s->port[p];
        d->port[p].s = (k >= 0 && k < PDOS_PAGES) ? &d->page[k] : &d->page[p];
    }
    d->cur = &d->port[s->cur - &s->port[0]];
    memcpy(&d->dac.v[0][0], &s->dac.v[0][0], sizeof d->dac.v);
    d->vga = s->vga;
    d->box_texture = s->box_texture;
    d->span_x = s->span_x;
}

/* the sequencer's Birth steps (sequences BIRTH and FX_FADE) against the reference's */
/* extension D5c: the setup pages' steps (pdos_scn_setup.h; logged as the Birth program's, R:01A8:087C onwards) are
 * the sequencer's own: the reference timelines have none */
static int setup_step(const char *op)
{
    return strncmp(op, "setup_", 6) == 0;
}

static int birth_log_equal(const Log *a, const Log *b, int *at)
{
    int i = 0;
    int j = 0;
    for (;;) {
        while (i < a->n && ((a->s[i].seq != PDOS_SEQ_BIRTH && a->s[i].seq != PDOS_SEQ_FX_FADE) || setup_step(a->s[i].op))) {
            i++;
        }
        if (i >= a->n || j >= b->n) {
            break;
        }
        if (strcmp(a->s[i].op, b->s[j].op) != 0 || a->s[i].seq != b->s[j].seq || a->s[i].frame != b->s[j].frame ||
            a->s[i].us != b->s[j].us || a->s[i].arg != b->s[j].arg) {
            *at = j;
            return 0;
        }
        i++;
        j++;
    }
    while (i < a->n && ((a->s[i].seq != PDOS_SEQ_BIRTH && a->s[i].seq != PDOS_SEQ_FX_FADE) || setup_step(a->s[i].op))) {
        i++;
    }
    *at = j;
    return !a->over && !b->over && i >= a->n && j >= b->n;
}

static PdosTl g_rb;                  /* the reference Birth and post-Birth timelines on g_refm */
static PdosTl g_rp;
static PdosBirthCtx g_rbc;

static void birth_ref_start(uint64_t tb, int earth)
{
    g_lref.n = 0;
    g_lref.over = 0;
    mach_copy(&g_refm, pdos_mn());
    pdos_tl_session_init(&g_rses);
    memset(&g_rbc, 0, sizeof g_rbc);
    g_rbc.earth = (uint8_t)earth;
    pdos_birth_bind(&g_rb, &g_refm, &g_rses, &g_rbc);
    pdos_tl_set_log(&g_rb, log_sink, &g_lref);
    pdos_birth_bind(&g_rp, &g_refm, &g_rses, &g_rbc);
    pdos_tl_set_log(&g_rp, log_sink, &g_lref);
    pdos_birth_start(&g_rb, tb);
}

/* the argument of the sequencer's last Birth `prepare` step (DGROUP:D76A), -1 none */
static int prepare_arg(void)
{
    int i;
    for (i = g_lseq.n - 1; i >= 0; i--) {
        if (strcmp(g_lseq.s[i].op, "prepare") == 0) {
            return (int)g_lseq.s[i].arg;
        }
    }
    return -1;
}

/* the core's title choice c at 75 s (after the intro's hand-over), then its Birth start at tb */
static void to_birth(int c, uint64_t tb)
{
    g_ax = (uint16_t)c;
    g_sel = -1;
    seq_start(&g_lseq);
    ticks(T0, at_s(75.0));
    probe(OBS_P_MenuZ, OBS_ENTER, RA_MZ_TITLE, at_s(75.0));
    probe(OBS_P_MenuZ, OBS_EXIT, RA_MZ_TITLE, at_s(75.0));
    ticks(at_s(75.0), tb);
    birth_ref_start(tb, c == 2);
    probe(OBS_P_SeekSequence, OBS_ENTER, RA_BIRTH, tb);
}

static void test_birth_seq(void)
{
    uint64_t tb = at_s(80.0);
    uint64_t tw = tb + 1700000u;
    uint64_t tk = tb + 61000000u;
    uint64_t te;
    uint64_t ts;
    uint32_t d0;
    int at = 0;
    const PdosTl *b;
    /* 1. the start (T1), the world, the core's skip, the core's Birth end: the post on its own timeline */
    to_birth(0, tb);
    b = pdos_seq_birth();
    pdos_compose_core_present(g_whole);
    CHECK(b->state == PDOS_TL_RUN && b->seq == PDOS_SEQ_BIRTH && b->grid.t0_us == tb && pdos_seq_birth_view() &&
              pdos_seq_pointer_hidden() && pdos_compose_kind() == PDOS_FRAME_N && prepare_arg() == 0,
          "C.8.1 (T1): DOS Birth from SeekSequence ra 11E0:01AA's time; the Birth view (N frame); the pointer hidden "
          "(C.11.5); not EARTH");
    probe(OBS_P_BeginWorldCreation, OBS_ENTER, RA_BWC, tb + 100u);
    ticks(tb, tw);
    probe(OBS_P_BeginWorldCreation, OBS_EXIT, RA_BWC, tw);
    pdos_tl_run(&g_rb, tw);
    g_rbc.world_done = 1u;
    pdos_tl_wake(&g_rb, tw);
    CHECK(pdos_seq_core()->world_done && b->state == PDOS_TL_RUN, "BeginWorldCreation's exit: DGROUP:67FC = 1 (C.8.1)");
    ticks(tw, tk);
    pdos_tl_run(&g_rb, tk);
    CHECK(birth_log_equal(&g_lseq, &g_lref, &at) && mach_hash(pdos_mn()) == mach_hash(&g_refm) &&
              count_op(&g_lseq, "event") > 10,
          "the Birth steps and the machine equal DOS Birth driven directly to 61 s (first difference %d)", at);
    probe(OBS_P_SetGameCursor, OBS_ENTER, RA_BSKIP, tk);
    pdos_tl_key(&g_rb, tk, PDOS_KEY_ANY);
    CHECK(b->nkeys == 1u, "C.8.4: the core's Birth skip (SetGameCursor ra 11E0:094E) is a pending DOS key");
    te = tk + 300000u;
    ticks(tk, te);
    pdos_tl_run(&g_rb, te);
    probe(OBS_P_DestroySequencePlayer, OBS_ENTER, RA_BEND, te);
    if (pdos_birth_in_post(&g_rb)) {
        pdos_tl_run(&g_rb, te);
    } else {
        pdos_tl_abandon(&g_rb, te);
        pdos_birth_post_start(&g_rp, te);
    }
    CHECK(pdos_seq_birth_view() && birth_log_equal(&g_lseq, &g_lref, &at) && mach_hash(pdos_mn()) == mach_hash(&g_refm) &&
              (pdos_birth_in_post(b) ||
               (b->state == PDOS_TL_ABANDONED && pdos_seq_birth_post()->state == PDOS_TL_RUN &&
                pdos_seq_birth_post()->seq == PDOS_SEQ_FX_FADE)),
          "C.8.7, C.8.8: the core's Birth end (DestroySequencePlayer ra 11E0:01E8): a DOS Birth still in its story is "
          "abandoned and the post-Birth steps run from that instant (%s; first difference %d)",
          pdos_birth_in_post(b) ? "DOS had already skipped" : "abandoned", at);
    ts = te + 20000u;
    probe(OBS_P_RunNewGameSetup, OBS_ENTER, RA_SETUP, ts);
    pdos_compose_core_present(g_whole);
    CHECK(pdos_seq_core()->scene == PDOS_CS_SETUP && pdos_seq_birth_view() && pdos_seq_pointer_hidden() &&
              pdos_scene_is_ready(21),
          "the setup entered during the post-Birth fade: the view stays until the fade's end; the pointer hidden");
    pdos_seq_view_key(ts + 10u, PDOS_KEY_ANY);
    CHECK(pdos_seq_birth_post()->nkeys == 0u && b->nkeys <= 1u, "C.8.8: a view key during the post-Birth fade is consumed");
    ticks(ts, te + 1000000u);
    pdos_tl_run(&g_rb, te + 1000000u);
    pdos_tl_run(&g_rp, te + 1000000u);
    CHECK(!pdos_seq_birth_view() && pdos_setup_shown() && pdos_scene_is_ready(9) && pdos_scene_is_ready(21) &&
              !pdos_seq_pointer_hidden() && (pdos_birth_at_setup(pdos_seq_birth_post()) || pdos_birth_at_setup(b)) &&
              birth_log_equal(&g_lseq, &g_lref, &at) && count_op(&g_lseq, "setup_page") == 1 &&
              pdos_setup_phase() == PDOS_SP_PAGE && pdos_setup_step() == 0,
          "after the fade (R:01A8:087C) with the core at its setup: the Birth view ends and the DOS setup page shows "
          "(extension D5c: SETUP_PAGE(0, row 0), the rows ready by the setup view), the pointer shows (R:01A8:0875); "
          "the Birth steps equal the reference (first difference %d)", at);

    /* 2. T4: the DOS story ends first, the world done: the post-Birth steps and the hand-over while the core is
     *    still in Birth; the core's Birth end then changes nothing */
    to_birth(2, tb);
    b = pdos_seq_birth();
    CHECK(prepare_arg() == 1,
          "the core's title choice 2: EARTH (DGROUP:D76A, O7:0049's MAP.PIC)");
    probe(OBS_P_BeginWorldCreation, OBS_ENTER, RA_BWC, tb + 100u);
    probe(OBS_P_BeginWorldCreation, OBS_EXIT, RA_BWC, tw);
    pdos_tl_run(&g_rb, tw);
    g_rbc.world_done = 1u;
    pdos_tl_wake(&g_rb, tw);
    te = tb + 200000000u;
    ticks(tw, te);
    pdos_tl_run(&g_rb, te);
    pdos_compose_core_present(g_whole);
    CHECK(pdos_birth_at_setup(b) && pdos_compose_kind() == PDOS_FRAME_N && !pdos_seq_pointer_hidden() &&
              birth_log_equal(&g_lseq, &g_lref, &at) && count_op(&g_lseq, "setup_page") == 1 && pdos_setup_shown() &&
              pdos_setup_phase() == PDOS_SP_PAGE && pdos_setup_step() == 0 && pdos_ui_box(PDOS_BOX_SETUP) != NULL &&
              pdos_ui_box(PDOS_BOX_SETUP)->sel == 0,
          "C.8.7 (T4): the story ended first: the post-Birth steps ran and the DOS difficulty page (extension D5c, "
          "row 0) shows while the core is in Birth (first difference %d)", at);
    probe(OBS_P_DestroySequencePlayer, OBS_ENTER, RA_BEND, te);
    CHECK(pdos_seq_birth_post()->state == PDOS_TL_IDLE && pdos_birth_at_setup(b) && pdos_setup_shown() &&
              count_op(&g_lseq, "setup_page") == 1,
          "C.8.8: the core's Birth end after the T4 hand-over: nothing happens");
    probe(OBS_P_RunNewGameSetup, OBS_ENTER, RA_SETUP, te + 20000u);
    pdos_compose_core_present(g_whole);
    CHECK(!pdos_seq_birth_view() && pdos_compose_kind() == PDOS_FRAME_N && pdos_setup_shown() &&
              count_op(&g_lseq, "setup_page") == 1,
          "the core at its setup: the Birth view ends; the DOS setup page stays (N frame; extension D5c)");

    /* 3. C.11.6 */
    d0 = pdos_diag_count(PDOS_DIAG_SEQ);
    to_birth(0, tb);
    probe(OBS_P_RunNewGameSetup, OBS_ENTER, RA_SETUP, tb + 5000000u);
    CHECK(pdos_seq_birth()->state == PDOS_TL_ABANDONED && !pdos_seq_birth_view() &&
              pdos_diag_count(PDOS_DIAG_SEQ) == d0 + 1u,
          "C.11.6: the setup entered while DOS Birth's story runs (no Birth end): abandoned, the view ends, "
          "PDOS_DIAG_SEQ");
    pdos_profile.reset();
    d0 = pdos_diag_count(PDOS_DIAG_SEQ);
    probe(OBS_P_SetGameCursor, OBS_ENTER, RA_BSKIP, at_s(1.0));
    probe(OBS_P_DestroySequencePlayer, OBS_ENTER, RA_BEND, at_s(1.1));
    CHECK(pdos_diag_count(PDOS_DIAG_SEQ) == d0 + 2u && pdos_seq_birth()->state == PDOS_TL_IDLE &&
              pdos_seq_birth_post()->state == PDOS_TL_IDLE,
          "a Birth skip or a Birth end with no Birth started: PDOS_DIAG_SEQ, nothing else");
}

/* ---- the Birth auto-continue (extension D4b4; the user's direction of 2026-10-15) ---------------------- */
static int g_ac_calls;
static uint64_t g_ac_us;

static void ac_hook(void *ctx, uint64_t us)
{
    (void)ctx;
    g_ac_calls++;
    g_ac_us = us;
}

/* DOS Birth from tb with the visible profile vis, the world done at tw */
static void ac_birth(int vis, uint64_t tb, uint64_t tw)
{
    to_birth(0, tb);
    (void)present_start_profile(vis, NULL);
    probe(OBS_P_BeginWorldCreation, OBS_ENTER, RA_BWC, tb + 100u);
    probe(OBS_P_BeginWorldCreation, OBS_EXIT, RA_BWC, tw);
}

/* extension BS4: the Birth synchronisation's query (pdos_seq_set_bs_query) */
static int q_bs_on(void)
{
    return 1;
}

static int q_bs_off(void)
{
    return 0;
}

static int ac_skip_pair(const HostEvent *o)
{
    return o[0].type == HOST_EV_KEYDOWN && o[0].vk == 0x1Bu && o[0].scan == 0x01u && o[0].ch == 0x801Bu &&
           o[0].frame == 0u && o[0].x == 0 && o[0].y == 0 && o[0].buttons == 0u && o[1].type == HOST_EV_KEYUP &&
           o[1].vk == 0x1Bu && o[1].scan == 0x01u && o[1].ch == 0u && o[1].frame == 0u;
}

static void test_autocontinue(void)
{
    uint64_t tb = at_s(80.0);
    uint64_t tw = tb + 1700000u;
    uint64_t tm = tb + 100000000u;   /* inside DOS Birth's story */
    uint64_t te = tb + 200000000u;   /* after its hand-over (test_birth_seq's case 2) */
    HostEvent out[PI_MAX_OUT];
    uint32_t d0;
    int i;
    int n;
    present_reset();
    present_profile_register(PRESENT_PROFILE_DOS, &pdos_profile);
    pdos_seq_set_autocontinue_hook(ac_hook, NULL);
    g_ac_calls = 0;
    CHECK(!pdos_seq_autocontinue_on(), "D4b4: the presentation's default: the Birth auto-continue off");

    /* 1. off: the DOS profile visible, DOS Birth's hand-over first: nothing */
    ac_birth(PRESENT_PROFILE_DOS, tb, tw);
    pdos_profile.advance(te);
    CHECK(pdos_birth_at_setup(pdos_seq_birth()) && pdos_seq_autocontinue_release(out, PI_MAX_OUT, te) == 0 &&
              pdos_seq_autocontinue_count() == 0u && g_ac_calls == 0,
          "D4b4 off: the DOS hand-over came first with the DOS profile visible: nothing");

    /* 2. on, the DOS profile visible: held until the hand-over, then once */
    pdos_seq_set_autocontinue(1);
    d0 = pdos_diag_count(PDOS_DIAG_AUTOCONTINUE);
    to_birth(0, tb);
    (void)present_start_profile(PRESENT_PROFILE_DOS, NULL);
    CHECK(pdos_seq_autocontinue_on(), "the setting is kept across pdos_seq_reset");
    probe(OBS_P_BeginWorldCreation, OBS_ENTER, RA_BWC, tb + 100u);
    CHECK(pdos_seq_autocontinue_release(out, PI_MAX_OUT, tb + 200u) == 0, "nothing while the world is created");
    probe(OBS_P_BeginWorldCreation, OBS_EXIT, RA_BWC, tw);
    pdos_profile.advance(tm);
    CHECK(pdos_seq_autocontinue_release(out, PI_MAX_OUT, tm) == 0 && !pdos_birth_at_setup(pdos_seq_birth()),
          "nothing while DOS Birth's story runs (the world done)");
    pdos_profile.advance(te);
    i = find_op(&g_lseq, "setup", 0);
    CHECK(i >= 0 && g_lseq.s[i].us <= te && pdos_birth_at_setup(pdos_seq_birth()) &&
              pdos_seq_core()->scene == PDOS_CS_BIRTH,
          "DOS Birth reached R:01A8:087C (at %.3f s) with the core still in Birth",
          i >= 0 ? (double)(g_lseq.s[i].us - tb) / 1e6 : -1.0);
    CHECK(pdos_seq_autocontinue_release(out, 1, te) == 0 && pdos_seq_autocontinue_count() == 0u,
          "no room for both events: held, nothing produced");
    memset(out, 0xA5, sizeof out);
    n = pdos_seq_autocontinue_release(out, PI_MAX_OUT, te);
    CHECK(n == 2 && ac_skip_pair(out) && pdos_seq_autocontinue_count() == 1u &&
              pdos_diag_count(PDOS_DIAG_AUTOCONTINUE) == d0 + 1u && g_ac_calls == 1 && g_ac_us == te,
          "at the next sync: one Escape press and release (vk 1Bh, scan 01h, ch 801Bh), counted, the hook told "
          "(%d events)", n);
    CHECK(pdos_seq_autocontinue_release(out, PI_MAX_OUT, te + TICK) == 0 && pdos_seq_autocontinue_count() == 1u,
          "only once in a Birth");
    probe(OBS_P_SetGameCursor, OBS_ENTER, RA_BSKIP, te + 300000u);
    probe(OBS_P_DestroySequencePlayer, OBS_ENTER, RA_BEND, te + 300000u);
    probe(OBS_P_RunNewGameSetup, OBS_ENTER, RA_SETUP, te + 300000u);
    CHECK(!pdos_seq_birth_view() && pdos_seq_autocontinue_release(out, PI_MAX_OUT, te + 400000u) == 0,
          "the core's skip, Birth end and setup follow: the Birth view ends, nothing more");

    /* 3. the Windows profile visible at the hand-over: nothing; a switch to DOS later (the core still in
     *    Birth): at the first sync after the switch's tick, through input.c's default pending release */
    ac_birth(PRESENT_PROFILE_WINDOWS, tb, tw);
    pdos_profile.advance(te);
    CHECK(pdos_birth_at_setup(pdos_seq_birth()) && pdos_seq_autocontinue_release(out, PI_MAX_OUT, te) == 0,
          "the Windows profile visible at DOS Birth's hand-over: nothing");
    (void)present_request_profile(PRESENT_PROFILE_DOS, NULL);
    CHECK(pdos_seq_autocontinue_release(out, PI_MAX_OUT, te + 10u) == 0,
          "a switch requested, not yet applied at a tick: nothing");
    present_tick_at(te + TICK);
#if CIV_OBSERVER
    present_input_set_dispatch(NULL);
    n = present_input_release(out, PI_MAX_OUT);
#else
    n = pdos_seq_autocontinue_release(out, PI_MAX_OUT, te + TICK);
#endif
    CHECK(present_profile_visible() == PRESENT_PROFILE_DOS && n == 2 && ac_skip_pair(out) &&
              pdos_seq_autocontinue_count() == 1u,
          "switched to DOS at the tick: the skip at the next sync (input.c's default pending release; %d events)", n);

    /* 4. the core's own skip seen before the sync: nothing */
    ac_birth(PRESENT_PROFILE_DOS, tb, tw);
    pdos_profile.advance(te);
    probe(OBS_P_SetGameCursor, OBS_ENTER, RA_BSKIP, te);
    CHECK(pdos_seq_autocontinue_release(out, PI_MAX_OUT, te) == 0 && pdos_seq_autocontinue_count() == 0u,
          "the core's Birth skip (SetGameCursor ra 11E0:094E) came first: nothing");

    /* 5. the core left Birth (its movie's end) while the Windows profile was visible, then a switch: nothing */
    ac_birth(PRESENT_PROFILE_WINDOWS, tb, tw);
    pdos_profile.advance(te);
    probe(OBS_P_DestroySequencePlayer, OBS_ENTER, RA_BEND, te);
    (void)present_start_profile(PRESENT_PROFILE_DOS, NULL);
    CHECK(pdos_seq_autocontinue_release(out, PI_MAX_OUT, te + TICK) == 0,
          "the core's Birth end (DestroySequencePlayer ra 11E0:01E8) came first: nothing after a switch to DOS");
    probe(OBS_P_RunNewGameSetup, OBS_ENTER, RA_SETUP, te + TICK);
    CHECK(pdos_seq_autocontinue_release(out, PI_MAX_OUT, te + 2u * TICK) == 0, "nor at the setup");

    /* 6. a press of the player's posted during Birth (through the filter stage, which notes it to the
     *    sequencer): the core's next poll takes it, nothing is added */
    ac_birth(PRESENT_PROFILE_DOS, tb, tw);
    pdos_profile.advance(te);
    {
        uint32_t p0 = pdos_seq_presses();
#if CIV_OBSERVER
        HostEvent k;
        HostEvent ko[PI_MAX_OUT];
        memset(&k, 0, sizeof k);
        k.type = HOST_EV_KEYDOWN;
        k.vk = 0x20u;
        k.scan = 0x39u;
        k.ch = 0x8020u;
        n = present_input_filter(&k, ko, PI_MAX_OUT);
#else
        pdos_seq_note_press();                      /* no filter stage under CIV_OBSERVER 0 */
        n = 1;
#endif
        CHECK(n == 1 && pdos_seq_presses() == p0 + 1u && pdos_seq_autocontinue_release(out, PI_MAX_OUT, te) == 0 &&
                  pdos_seq_autocontinue_release(out, PI_MAX_OUT, te + TICK) == 0 && pdos_seq_autocontinue_count() == 0u,
              "a key press of the player's posted since Birth's start (noted): nothing (its own skip)");
    }

    /* 7. extension BS4 (BRIEF-bs.md D7): the Birth synchronisation active: the skip at DOS Birth's hand-over
     *    whichever profile is visible, once; a switch changes nothing; the other conditions unchanged */
    CHECK(pdos_profile_bs_active() == 0,
          "BS4: the default query (present_birth_sync_active): 0 with no Birth synchronised");
    pdos_seq_set_bs_query(q_bs_on);
    ac_birth(PRESENT_PROFILE_WINDOWS, tb, tw);
    pdos_profile.advance(tm);
    CHECK(pdos_seq_autocontinue_release(out, PI_MAX_OUT, tm) == 0 && pdos_seq_autocontinue_count() == 0u,
          "BS active, the Windows profile visible: nothing while DOS Birth's story runs");
    pdos_profile.advance(te);
    d0 = pdos_diag_count(PDOS_DIAG_AUTOCONTINUE);
    g_ac_calls = 0;
    memset(out, 0xA5, sizeof out);
    n = pdos_seq_autocontinue_release(out, PI_MAX_OUT, te);
    CHECK(present_profile_visible() == PRESENT_PROFILE_WINDOWS && pdos_birth_at_setup(pdos_seq_birth()) && n == 2 &&
              ac_skip_pair(out) && pdos_seq_autocontinue_count() == 1u &&
              pdos_diag_count(PDOS_DIAG_AUTOCONTINUE) == d0 + 1u && g_ac_calls == 1 && g_ac_us == te,
          "BS active, the Windows profile visible at DOS Birth's hand-over: the same Escape pair at the next sync, "
          "counted, the hook told (%d events)", n);
    CHECK(pdos_seq_autocontinue_release(out, PI_MAX_OUT, te + TICK) == 0 && pdos_seq_autocontinue_count() == 1u,
          "BS active: only once in a Birth");
    (void)present_request_profile(PRESENT_PROFILE_DOS, NULL);
    present_tick_at(te + 2u * TICK);
    CHECK(present_profile_visible() == PRESENT_PROFILE_DOS &&
              pdos_seq_autocontinue_release(out, PI_MAX_OUT, te + 2u * TICK) == 0 &&
              pdos_seq_autocontinue_count() == 1u,
          "BS active: a switch to DOS after it produces nothing more");
    ac_birth(PRESENT_PROFILE_DOS, tb, tw);
    pdos_profile.advance(te);
    n = pdos_seq_autocontinue_release(out, PI_MAX_OUT, te);
    CHECK(n == 2 && ac_skip_pair(out) && pdos_seq_autocontinue_count() == 1u,
          "BS active, the DOS profile visible: as D4b4, once (%d events)", n);
    ac_birth(PRESENT_PROFILE_WINDOWS, tb, tw);
    pdos_profile.advance(tm);
    (void)present_request_profile(PRESENT_PROFILE_DOS, NULL);
    present_tick_at(tm + TICK);
    (void)present_request_profile(PRESENT_PROFILE_WINDOWS, NULL);
    present_tick_at(tm + 2u * TICK);
    pdos_profile.advance(te);
    n = pdos_seq_autocontinue_release(out, PI_MAX_OUT, te);
    CHECK(present_profile_visible() == PRESENT_PROFILE_WINDOWS && n == 2 && ac_skip_pair(out) &&
              pdos_seq_autocontinue_count() == 1u,
          "BS active, switched to DOS and back during the story: the skip at the hand-over all the same (%d events)",
          n);
    ac_birth(PRESENT_PROFILE_WINDOWS, tb, tw);
    pdos_profile.advance(te);
    probe(OBS_P_SetGameCursor, OBS_ENTER, RA_BSKIP, te);
    CHECK(pdos_seq_autocontinue_release(out, PI_MAX_OUT, te) == 0 && pdos_seq_autocontinue_count() == 0u,
          "BS active: the core's Birth skip came first: nothing");
    ac_birth(PRESENT_PROFILE_WINDOWS, tb, tw);
    pdos_profile.advance(te);
    CHECK(pdos_seq_autocontinue_release(out, 1, te) == 0 && pdos_seq_autocontinue_count() == 0u,
          "BS active: no room for both events: held, nothing produced");
    pdos_seq_set_bs_query(q_bs_off);
    ac_birth(PRESENT_PROFILE_WINDOWS, tb, tw);
    pdos_profile.advance(te);
    CHECK(pdos_seq_autocontinue_release(out, PI_MAX_OUT, te) == 0 && pdos_seq_autocontinue_count() == 0u,
          "BS not active, the Windows profile visible at the hand-over: nothing (D4b4)");
    pdos_seq_set_autocontinue(0);
    pdos_seq_set_bs_query(q_bs_on);
    ac_birth(PRESENT_PROFILE_WINDOWS, tb, tw);
    pdos_profile.advance(te);
    CHECK(pdos_seq_autocontinue_release(out, PI_MAX_OUT, te) == 0 && pdos_seq_autocontinue_count() == 0u,
          "BS active with the setting off: nothing");
    pdos_seq_set_bs_query(NULL);
    pdos_seq_set_autocontinue(0);
    pdos_seq_set_autocontinue_hook(NULL, NULL);
    (void)present_start_profile(PRESENT_PROFILE_WINDOWS, NULL);
    present_profile_register(PRESENT_PROFILE_DOS, NULL);
    present_reset();
}

/* ---- extension D5a: the setup and the title branches (C.11.2, C.11.3, C.11.4, C.11.6) ------------------ */
#define RA_LOAD 0x11E00807u          /* LoadGameFromFileDialog@11E0:0802 */
#define RA_CUSTOM 0x11E00826u        /* CustomizeWorldDialog@11E0:0821 */
#define RA_HOF 0x11E00847u           /* ShowHallOfFame@11E0:0842 */
#define RA_CUSTOM_DLG 0x11080290u    /* GR_DialogOpen@1108:028B: dialog 143 */
#define RA_SETUP_DLG 0x10E80067u     /* GR_DialogOpen@10E8:0062: dialog 144 */
#define RA_INIT_DLG 0x10E810BEu      /* GR_DialogOpen@10E8:10B9: dialog 151 */
#define RA_TEXT 0x10E8056Fu          /* RunTextInputDialog@10E8:056A */
#define RA_MOVIE 0x11E00044u         /* GR_DialogOpen@11E0:003F: dialog 148 */
#define RA_LOAD_PLAY 0x11E00217u     /* GR_DialogClose@11E0:0212 */
#define WS_DIS 0x08000000u

static uint64_t g_d5t;

static void d5_ev(uint16_t type, uint16_t hwnd, ObsEvent *e)
{
    *e = pdos_mkevent(type, hwnd, ++g_d5t);
}

static void d5_create(uint16_t hwnd, uint16_t parent, uint16_t id, uint32_t style)
{
    ObsEvent e;
    d5_ev(OBS_WND_CREATE, hwnd, &e);
    e.u.create.parent = parent;
    e.u.create.id = id;
    e.u.create.style = style;
    pdos_profile.on_event(&e);
}

static void d5_dlg(uint16_t hwnd, uint16_t tmpl)
{
    ObsEvent e;
    d5_create(hwnd, 0u, 0u, 0u);
    d5_ev(OBS_DLG_CREATE, hwnd, &e);
    e.u.create.tmpl = tmpl;
    pdos_profile.on_event(&e);
}

static void d5_destroy(uint16_t hwnd)
{
    ObsEvent e;
    d5_ev(OBS_WND_DESTROY, hwnd, &e);
    pdos_profile.on_event(&e);
}

static void d5_enable(uint16_t hwnd, uint16_t state)
{
    ObsEvent e;
    d5_ev(OBS_WND_ENABLE, hwnd, &e);
    e.u.ctl.state = state;
    pdos_profile.on_event(&e);
}

static void d5_focus(uint16_t hwnd, uint16_t prev)
{
    ObsEvent e;
    d5_ev(OBS_FOCUS, hwnd, &e);
    e.u.act.other = prev;
    pdos_profile.on_event(&e);
}

static void d5_edit(uint16_t hwnd)
{
    ObsEvent e;
    d5_ev(OBS_EDIT, hwnd, &e);
    pdos_profile.on_event(&e);
}

static void d5_probe(uint16_t id, int phase, uint32_t ra)
{
    probe(id, phase, ra, ++g_d5t);
}

/* GR_DialogOpen at ra creating dialog tmpl as hwnd (tmpl 0: none created) */
static void d5_dialog(uint32_t ra, uint16_t hwnd, uint16_t tmpl)
{
    d5_probe(OBS_P_GR_DialogOpen, OBS_ENTER, ra);
    if (tmpl != 0u) {
        d5_dlg(hwnd, tmpl);
    }
    g_ax = 1u;                       /* the status in AL (1098:1604) */
    d5_probe(OBS_P_GR_DialogOpen, OBS_EXIT, ra);
    g_ax = 0u;
}

/* a setup MenuZ (ra 10E8:0528) in dialog `dlg`: `items` radios, Go Back created disabled or not (gb -1: none),
 * its first key poll; returns with the MenuZ still active */
static void d5_setup_menuz(uint16_t dlg, int items, int gb)
{
    int i;
    d5_probe(OBS_P_MenuZ, OBS_ENTER, RA_MZ_SETUP);
    d5_dlg(dlg, 136u);
    if (gb >= 0) {
        d5_create((uint16_t)(dlg + 1u), dlg, 102u, gb ? 0u : WS_DIS);
    }
    d5_create((uint16_t)(dlg + 2u), dlg, 400u, 0u);
    for (i = 0; i < items; i++) {
        d5_create((uint16_t)(dlg + 3u + (uint16_t)i), dlg, (uint16_t)(500 + i), 0u);
    }
    g_sel = 0;
    d5_probe(OBS_P_IsKeyPending, OBS_ENTER, RA_KEYPOLL);
    g_sel = -1;
}

static void d5_setup_menuz_exit(uint16_t dlg, int items, uint16_t ax)
{
    int i;
    g_ax = ax;
    d5_probe(OBS_P_MenuZ, OBS_EXIT, RA_MZ_SETUP);
    g_ax = 0u;
    for (i = 0; i < items + 3; i++) {
        d5_destroy((uint16_t)(dlg + (uint16_t)items + 2u - (uint16_t)i));
    }
}

static void d5_text(uint16_t edit, uint16_t ax, int typed)
{
    d5_probe(OBS_P_RunTextInputDialog, OBS_ENTER, RA_TEXT);
    d5_dlg((uint16_t)(edit - 1u), 137u);
    d5_create(edit, (uint16_t)(edit - 1u), 450u, 0u);
    d5_focus(edit, 0u);
    if (typed) {
        d5_edit(edit);
    }
    g_ax = ax;
    d5_probe(OBS_P_RunTextInputDialog, OBS_EXIT, RA_TEXT);
    g_ax = 0u;
    d5_destroy(edit);
    d5_destroy((uint16_t)(edit - 1u));
}

static void d5_fresh(void)
{
    pdos_profile.reset();
    pdos_seq_set_log(NULL, NULL);
    g_ax = 0u;
    g_sel = -1;
    g_d5t = T_MENU;
    d5_probe(OBS_P_RunIntroAndTitleMenu, OBS_ENTER, RA_ANY);
}

static void d5_to_title(void)
{
    d5_fresh();
    d5_dialog(RA_TITLE_DLG, 20u, 139u);
}

/* C.11.4 with Open C-3 settled: the setup steps from the probes and the MenuZ children */
/* extension D5d: the generator calls made by effect instances (dialog 151's border), and the core state dialog
 * 151's view reads (no emulation here) */
static uint32_t g_fx_calls;

static int seq_init_q(PdosInitCore *out)
{
    out->human = 1;
    out->difficulty = 0;
    memcpy(out->leader, "Ldr", 4);
    memcpy(out->plural, "Plr", 4);
    out->adv[0] = 1u;
    return 1;
}

static void test_d5a_setup(void)
{
    const PdosCore *c = pdos_seq_core();
    uint32_t d0;
    d5_fresh();
    d0 = pdos_diag_count(PDOS_DIAG_SEQ);
    CHECK(c->mz_goback == -1 && c->setup_mz_result == -1 && c->text_result == 0 && c->dlg_setup == 0u,
          "D5a: the reset state");
    d5_probe(OBS_P_RunNewGameSetup, OBS_ENTER, RA_SETUP);
    CHECK(c->scene == PDOS_CS_SETUP, "D5a: RunNewGameSetup: SETUP");
    d5_dialog(RA_SETUP_DLG, 100u, 144u);
    CHECK(c->dlg_setup == 100u, "D5a: dialog 144's window from its creation inside GR_DialogOpen (%u)", c->dlg_setup);
    /* step 0: five radios, Go Back disabled */
    d5_setup_menuz(110u, 5, 0);
    CHECK(c->mz_kind == PDOS_MZ_SETUP && c->mz_ready && c->mz_dlg == 110u && c->mz_items == 5u && c->mz_goback == 0 &&
              c->setup_step == 0u,
          "D5a: five radios and Go Back disabled: step 0 (dlg %u, items %u, goback %d, step %u)", c->mz_dlg,
          c->mz_items, c->mz_goback, c->setup_step);
    d5_setup_menuz_exit(110u, 5, 2u);
    CHECK(!c->mz_active && c->setup_mz_result == 2 && c->setup_mz_step == 0u && c->mz_dlg == 0u,
          "D5a: its exit: the result and its step kept, its dialog gone");
    /* step 1: Go Back created disabled, then enabled by MenuZ (1220:07FC/080E) */
    d5_probe(OBS_P_MenuZ, OBS_ENTER, RA_MZ_SETUP);
    d5_dlg(120u, 136u);
    d5_create(121u, 120u, 102u, WS_DIS);
    d5_enable(121u, 1u);
    d5_create(122u, 120u, 400u, 0u);
    {
        int i;
        for (i = 0; i < 5; i++) {
            d5_create((uint16_t)(123 + i), 120u, (uint16_t)(500 + i), 0u);
        }
    }
    d5_probe(OBS_P_IsKeyPending, OBS_ENTER, RA_KEYPOLL);
    CHECK(c->mz_goback == 1 && c->setup_step == 1u, "D5a: Go Back enabled: step 1 (goback %d, step %u)", c->mz_goback,
          c->setup_step);
    d5_enable(121u, 0u);
    d5_probe(OBS_P_IsKeyPending, OBS_ENTER, RA_KEYPOLL);
    CHECK(c->setup_step == 1u, "D5a: only the first key poll identifies the step");
    d5_setup_menuz_exit(120u, 5, 1u);
    /* step 2: the tribe list (Custom. and two names per civilization), Go Back enabled */
    d5_setup_menuz(130u, 15, 1);
    CHECK(c->mz_items == 15u && c->setup_step == 2u, "D5a: more than five radios: step 2 (%u, %u)", c->mz_items,
          c->setup_step);
    d5_setup_menuz_exit(130u, 15, 0u);
    /* step 3 after Custom. (0), with the EDIT control 450 */
    d5_probe(OBS_P_RunTextInputDialog, OBS_ENTER, RA_TEXT);
    CHECK(c->text_active && c->setup_step == 3u, "D5a: RunTextInputDialog after Custom.: step 3 (%u)", c->setup_step);
    d5_dlg(160u, 137u);
    d5_create(161u, 160u, 450u, 0u);
    CHECK(c->edit_wnd == 161u && !c->edit_focus, "D5a: the EDIT control 450");
    d5_focus(161u, 0u);
    CHECK(c->edit_focus && c->edit_events == 1u && c->edit_t_us == g_d5t, "D5a: its focus (OBS_FOCUS)");
    d5_edit(161u);
    d5_edit(9u);
    CHECK(c->edit_events == 2u && c->edit_t_us == g_d5t - 1u, "D5a: its changes (OBS_EDIT), not another window's");
    d5_focus(160u, 161u);
    CHECK(!c->edit_focus && c->edit_events == 3u, "D5a: the focus leaves it");
    g_ax = 1u;
    d5_probe(OBS_P_RunTextInputDialog, OBS_EXIT, RA_TEXT);
    g_ax = 0u;
    CHECK(!c->text_active && c->text_result == 1, "D5a: its exit: OK (1)");
    d5_destroy(161u);
    d5_destroy(160u);
    CHECK(c->edit_wnd == 0u && !c->edit_focus, "D5a: the EDIT control gone");
    /* step 4 next, then Go Back (-1) */
    d5_probe(OBS_P_RunTextInputDialog, OBS_ENTER, RA_TEXT);
    CHECK(c->setup_step == 4u, "D5a: the next name page: step 4 (%u)", c->setup_step);
    g_ax = 0xFFFFu;
    d5_probe(OBS_P_RunTextInputDialog, OBS_EXIT, RA_TEXT);
    g_ax = 0u;
    CHECK(c->text_result == -1, "D5a: Go Back (-1)");
    /* back to the tribe list, a civilization chosen (not Custom.): step 3 is skipped */
    d5_setup_menuz(130u, 15, 1);
    d5_setup_menuz_exit(130u, 15, 4u);
    d5_text(171u, 1u, 1);
    CHECK(c->setup_step == 4u && c->text_result == 1, "D5a: a civilization chosen: step 4 directly (%u)", c->setup_step);
    /* Go Back from step 4 to the tribe list and Custom. again: step 3 again */
    d5_setup_menuz(130u, 15, 1);
    d5_setup_menuz_exit(130u, 15, 0u);
    d5_text(181u, 1u, 0);
    CHECK(c->setup_step == 3u, "D5a: Custom. again: step 3 (%u)", c->setup_step);
    /* dialog 151, the introduction text (extension D5d: its DOS view from the open, a core point; the border
       drawn with the effect instance's own generator, B11) */
    {
        uint32_t f0 = pdos_fx_count("border");
        uint32_t rf = pdos_rand_calls();
        pdos_init_set_query(seq_init_q);
        d5_dialog(RA_INIT_DLG, 190u, 151u);
        rf = pdos_rand_calls() - rf;
        g_fx_calls += rf;
        CHECK(c->dlg_intro_text == 190u, "D5a: dialog 151's window (%u)", c->dlg_intro_text);
        CHECK(pdos_init_shown() && pdos_init_wnd() == 190u && pdos_fx_count("border") == f0 + 1u && rf > 0u,
              "D5d: dialog 151's view started at its open (the border's instance %u, %u generator calls)", f0,
              (unsigned)rf);
        pdos_init_set_query(NULL);
    }
    d5_destroy(190u);
    CHECK(!pdos_init_shown() && pdos_init_wnd() == 0u, "D5d: dialog 151's view ended at its destruction");
    d5_destroy(100u);
    CHECK(c->dlg_intro_text == 0u && c->dlg_setup == 0u, "D5a: the dialogs forgotten at their destruction");
    CHECK(pdos_diag_count(PDOS_DIAG_SEQ) == d0, "D5a: no unexpected order in the setup (%u)",
          (unsigned)(pdos_diag_count(PDOS_DIAG_SEQ) - d0));
    d5_probe(OBS_P_RunNewGameSetup, OBS_EXIT, RA_SETUP);
    CHECK(c->scene == PDOS_CS_PLAY, "D5a: RunNewGameSetup's exit: PLAY");
}

/* extension D5e: the core state dialog 143's view reads (no emulation here) */
static int seq_custom_q(uint16_t dlg, PdosCustomCore *out)
{
    (void)dlg;
    out->sel[0] = 1;
    out->sel[1] = 1;
    out->sel[2] = 1;
    out->sel[3] = 1;
    return 1;
}

/* extension D5f: the Hall of Fame's entries (pdos_scn_fame.h's test query: six empty entries, read) */
static int seq_fame_q(PdosFameEntry out[PDOS_FAME_ENTRIES])
{
    memset(out, 0, sizeof(PdosFameEntry) * PDOS_FAME_ENTRIES);
    out[0].score = 10;
    return 1;
}

static int16_t seq_fame_slot(const struct ObsProbe *p)
{
    (void)p;
    return 2;
}

static uint8_t cur_px(int16_t x, int16_t y)
{
    return pdos_get_pixel(pdos_mn()->cur->s, x, y);
}

/* C.11.3: the title's branches and back */
static void test_d5a_branches(void)
{
    const PdosCore *c = pdos_seq_core();
    uint32_t d0;
    pdos_custom_set_query(seq_custom_q);
    pdos_fame_set_query(seq_fame_q);
    d5_to_title();
    d0 = pdos_diag_count(PDOS_DIAG_SEQ);
    CHECK(c->scene == PDOS_CS_TITLE, "D5a: at the title");
    pdos_fill_rect(pdos_mn()->cur, 0, 0, PDOS_SCR_W, PDOS_SCR_H, 9u);   /* the title's screen stands in */
    /* Load cancelled: back to the title */
    d5_probe(OBS_P_LoadGameFromFileDialog, OBS_ENTER, RA_LOAD);
    CHECK(c->scene == PDOS_CS_LOAD, "D5a: LOAD");
    g_ax = 0xFFFFu;
    d5_probe(OBS_P_LoadGameFromFileDialog, OBS_EXIT, RA_LOAD);
    CHECK(c->scene == PDOS_CS_TITLE && c->branch_result == -1, "D5a: Load cancelled (-1): TITLE");
    CHECK(cur_px(0, 199) == 9u && !pdos_seq_pointer_hidden(),
          "D5f: Load cancelled: no fill (the title box again, R:01A8:07C0), the pointer shown");
    d5_dialog(RA_TITLE_DLG, 21u, 139u);
    /* Customize not confirmed: dialog 143, back to the title */
    d5_probe(OBS_P_CustomizeWorldDialog, OBS_ENTER, RA_CUSTOM);
    CHECK(c->scene == PDOS_CS_CUSTOM, "D5a: CUSTOM");
    CHECK(pdos_custom_phase() == PDOS_CU_WAIT && pdos_scene_is_ready(6u) && pdos_scene_is_ready(20u) &&
              !pdos_seq_pointer_hidden(),
          "D5e: CustomizeWorldDialog entered: rows 6 and 20 ready, the title's screen kept (no transition yet)");
    d5_dialog(RA_CUSTOM_DLG, 30u, 143u);
    CHECK(c->dlg_custom == 30u, "D5a: dialog 143's window (%u)", c->dlg_custom);
    CHECK(pdos_custom_phase() == PDOS_CU_FADE && pdos_seq_pointer_hidden() && pdos_scene_is_ready(6u) &&
              pdos_scene_is_ready(20u),
          "D5e: dialog 143's view started at its open (the transition, the pointer hidden, rows 6 and 20 ready)");
    d5_destroy(30u);
    CHECK(c->dlg_custom == 0u, "D5a: forgotten at its destruction");
    CHECK(pdos_custom_phase() == PDOS_CU_DONE, "D5e: the view done at the dialog's destruction");
    g_ax = 1u;
    d5_probe(OBS_P_CustomizeWorldDialog, OBS_EXIT, RA_CUSTOM);
    CHECK(c->scene == PDOS_CS_TITLE && c->branch_result == 1, "D5a: Customize not OK (1): TITLE");
    CHECK(pdos_custom_phase() == PDOS_CU_NONE && !pdos_scene_is_ready(20u) && !pdos_seq_pointer_hidden(),
          "D5e: the title again: the view ended");
    d5_dialog(RA_TITLE_DLG, 22u, 139u);
    /* the Hall of Fame: always back */
    d5_probe(OBS_P_ShowHallOfFame, OBS_ENTER, RA_HOF);
    CHECK(c->scene == PDOS_CS_HOF, "D5a: HOF");
    CHECK(pdos_fame_shown() && pdos_fame_title() && pdos_fame_slot() == -1 && pdos_seq_pointer_hidden() &&
              pdos_scene_is_ready(7u) && pdos_scene_is_ready(25u) && !pdos_scene_is_ready(105u) &&
              cur_px(0, 199) == PDOS_FAME_SCREEN && cur_px(80, 32) == PDOS_FAME_RULE_COLOUR,
          "D5f: ShowHallOfFame from the title: O3:00D7(-1) drawn, rows 7 and 25 ready, the pointer hidden");
    d5_dlg(40u, 148u);
    CHECK(pdos_fame_wnd() == 40u, "D5f: its dialog 148 the view's window (%u)", pdos_fame_wnd());
    d5_probe(OBS_P_ShowHallOfFame, OBS_EXIT, RA_HOF);
    CHECK(c->scene == PDOS_CS_TITLE, "D5a: the Hall of Fame's exit: TITLE");
    CHECK(!pdos_fame_shown() && pdos_fame_wnd() == 0u && !pdos_scene_is_ready(7u) && !pdos_seq_pointer_hidden() &&
              cur_px(0, 199) == PDOS_FAME_SCREEN,
          "D5f: its exit: the view ended, the screen kept (the title box drawn over it again, R:01A8:0807)");
    d5_destroy(40u);
    d5_dialog(RA_TITLE_DLG, 23u, 139u);
    /* Customize confirmed (0): the core goes on (its outro, then Birth) */
    d5_probe(OBS_P_CustomizeWorldDialog, OBS_ENTER, RA_CUSTOM);
    d5_dialog(RA_CUSTOM_DLG, 31u, 143u);
    g_ax = 0u;
    d5_probe(OBS_P_CustomizeWorldDialog, OBS_EXIT, RA_CUSTOM);
    CHECK(c->scene == PDOS_CS_CUSTOM && c->branch_result == 0, "D5a: Customize OK (0): not back at the title");
    CHECK(pdos_custom_phase() != PDOS_CU_NONE, "D5e: Customize OK: the view stays to the core's next scene");
    d5_probe(OBS_P_SeekSequence, OBS_ENTER, RA_OUTRO);
    CHECK(c->scene == PDOS_CS_OUTRO, "D5a: then the outro");
    CHECK(pdos_custom_phase() == PDOS_CU_NONE, "D5e: the outro: the view ended");
    CHECK(pdos_diag_count(PDOS_DIAG_SEQ) == d0, "D5a: no unexpected order (%u)",
          (unsigned)(pdos_diag_count(PDOS_DIAG_SEQ) - d0));
    /* Load chosen: the core plays (GR_DialogClose ra 11E0:0217) */
    d5_to_title();
    d0 = pdos_diag_count(PDOS_DIAG_SEQ);
    d5_probe(OBS_P_LoadGameFromFileDialog, OBS_ENTER, RA_LOAD);
    g_ax = 0u;
    d5_probe(OBS_P_LoadGameFromFileDialog, OBS_EXIT, RA_LOAD);
    CHECK(c->scene == PDOS_CS_LOAD && c->branch_result == 0, "D5a: a game loaded: not back at the title");
    CHECK(cur_px(0, 0) == 7u && cur_px(319, 199) == 7u && pdos_seq_pointer_hidden(),
          "D5f: a game loaded: SCENES 7.2's fill in colour 7 (R:01A8:07D0), the pointer hidden");
    d5_probe(OBS_P_GR_DialogClose, OBS_ENTER, RA_LOAD_PLAY);
    CHECK(c->scene == PDOS_CS_PLAY && pdos_diag_count(PDOS_DIAG_SEQ) == d0, "D5a: then PLAY");
    CHECK(!pdos_seq_pointer_hidden() && cur_px(0, 0) == 7u, "D5f: PLAY: the pointer the game's again");
    /* extension D5f: ShowHallOfFame at the end of a game (call site 1080:06E2, row 105): the slot's entry */
    pdos_fame_set_slot_query(seq_fame_slot);
    d0 = pdos_diag_count(PDOS_DIAG_SEQ);
    probe(OBS_P_ShowHallOfFame, OBS_ENTER, 0x108006E5u, ++g_d5t);
    CHECK(pdos_fame_shown() && !pdos_fame_title() && pdos_fame_slot() == 2 && pdos_scene_is_ready(105u) &&
              !pdos_scene_is_ready(7u) && !pdos_fame_pointer_hidden() && cur_px(0, 199) == PDOS_FAME_SCREEN &&
              pdos_diag_count(PDOS_DIAG_SEQ) == d0,
          "D5f: the end game's ShowHallOfFame: row 105 ready, slot 2, the pointer left as it is");
    probe(OBS_P_ShowHallOfFame, OBS_EXIT, 0x108006E5u, ++g_d5t);
    CHECK(!pdos_fame_shown() && !pdos_scene_is_ready(105u) && c->scene == PDOS_CS_PLAY,
          "D5f: its exit: the view ended, the scene unchanged");
    pdos_fame_set_slot_query(NULL);
    pdos_fame_set_query(NULL);
    pdos_custom_set_query(NULL);
}

/* C.11.6 for the states of D5a */
static void test_d5a_unexpected(void)
{
    const PdosCore *c = pdos_seq_core();
    uint32_t d0;
    /* a setup MenuZ while the DOS intro runs: abandoned */
    d5_fresh();
    d0 = pdos_diag_count(PDOS_DIAG_SEQ);
    probe(OBS_P_CreateSequencePlayer, OBS_ENTER, RA_T0, T0);
    g_d5t = T0;
    d5_probe(OBS_P_MenuZ, OBS_ENTER, RA_MZ_SETUP);
    CHECK(pdos_diag_count(PDOS_DIAG_SEQ) == d0 + 1u && pdos_seq_intro()->state == PDOS_TL_ABANDONED &&
              c->mz_kind == PDOS_MZ_SETUP,
          "D5a: a setup MenuZ outside SETUP: abandoned, PDOS_DIAG_SEQ");
    /* a title branch outside TITLE */
    d5_fresh();
    d0 = pdos_diag_count(PDOS_DIAG_SEQ);
    d5_probe(OBS_P_LoadGameFromFileDialog, OBS_ENTER, RA_LOAD);
    CHECK(pdos_diag_count(PDOS_DIAG_SEQ) == d0 + 1u && c->scene == PDOS_CS_LOAD, "D5a: Load outside TITLE: PDOS_DIAG_SEQ");
    d5_fresh();
    d0 = pdos_diag_count(PDOS_DIAG_SEQ);
    d5_probe(OBS_P_ShowHallOfFame, OBS_ENTER, RA_HOF);
    d5_probe(OBS_P_CustomizeWorldDialog, OBS_ENTER, RA_CUSTOM);
    CHECK(pdos_diag_count(PDOS_DIAG_SEQ) == d0 + 2u, "D5a: the Hall of Fame and Customize outside TITLE: counted");
    /* RunTextInputDialog and dialogs 144 / 151 outside SETUP, dialog 143 outside CUSTOM */
    d5_to_title();
    d0 = pdos_diag_count(PDOS_DIAG_SEQ);
    d5_probe(OBS_P_RunTextInputDialog, OBS_ENTER, RA_TEXT);
    d5_dialog(RA_SETUP_DLG, 40u, 144u);
    d5_dialog(RA_INIT_DLG, 41u, 151u);
    d5_dialog(RA_CUSTOM_DLG, 42u, 143u);
    CHECK(pdos_diag_count(PDOS_DIAG_SEQ) == d0 + 4u, "D5a: four out of their scene (%u)",
          (unsigned)(pdos_diag_count(PDOS_DIAG_SEQ) - d0));
    CHECK(pdos_custom_phase() == PDOS_CU_NONE, "D5e: dialog 143 out of its scene: no Customize view");
    /* no dialog, or one of another template, at a call site: counted, the window unknown, nothing abandoned */
    d5_fresh();
    probe(OBS_P_CreateSequencePlayer, OBS_ENTER, RA_T0, T0);
    g_d5t = T0;
    d0 = pdos_diag_count(PDOS_DIAG_SEQ);
    d5_dialog(RA_MOVIE, 50u, 139u);
    CHECK(pdos_diag_count(PDOS_DIAG_SEQ) == d0 + 1u && c->movie_wnd == 0u && pdos_seq_intro()->state == PDOS_TL_RUN,
          "D5a: dialog 139 at the movie's call site: counted, movie_wnd 0, the intro runs on");
    d5_dialog(RA_MOVIE, 51u, 0u);
    CHECK(pdos_diag_count(PDOS_DIAG_SEQ) == d0 + 2u && c->movie_wnd == 0u, "D5a: no dialog created: counted");
    d5_dialog(RA_MOVIE, 52u, 148u);
    CHECK(pdos_diag_count(PDOS_DIAG_SEQ) == d0 + 2u && c->movie_wnd == 52u, "D5a: dialog 148: its window (%u)",
          c->movie_wnd);
    CHECK(!pdos_seq_movie_opening(), "D5f: after its GR_DialogOpen: not opening");
    d5_probe(OBS_P_GR_DialogOpen, OBS_ENTER, RA_MOVIE);
    CHECK(pdos_seq_movie_opening(), "D5f: inside the movie's GR_DialogOpen (ra 11E0:0044): opening");
    g_ax = 1u;
    d5_probe(OBS_P_GR_DialogOpen, OBS_EXIT, RA_MOVIE);
    g_ax = 0u;
    CHECK(!pdos_seq_movie_opening(), "D5f: and not after it");
    /* a setup MenuZ without a known Go Back: the step stays, counted */
    d5_fresh();
    d5_probe(OBS_P_RunNewGameSetup, OBS_ENTER, RA_SETUP);
    d0 = pdos_diag_count(PDOS_DIAG_SEQ);
    d5_setup_menuz(200u, 5, 1);
    d5_setup_menuz_exit(200u, 5, 0u);
    d5_setup_menuz(210u, 5, -1);
    CHECK(c->setup_step == 1u && c->mz_goback == -1 && pdos_diag_count(PDOS_DIAG_SEQ) == d0 + 1u,
          "D5a: no Go Back known: the step stays (%u), counted", c->setup_step);
    d5_setup_menuz_exit(210u, 5, 0u);
}
/* ---- end of extension D5a ---- */

/* ---- extension D5P (the user's reports of 2026-10-16 about 13:45 and 13:56; pdos_seq.h) ----------------------------
 * (a) a return to the title menu made in the Windows graphics shows the title picture under the box again (the
 * hand-over's page 0 and DAC, or LOGO.PIC's screen without a hand-over); a DOS-side return keeps R:01A8:0807's redraw
 * over the branch's screen; (b) the box over a branch's screen keeps 4:3 to Birth; (c) five DOS rows, no Quit row; the
 * core's Quit selected: no row highlighted.  Extension UX5: the box on the title picture follows the 4:3 option too
 * (D5P had it square); title_shape still names the picture behind the box (1 the title picture, 0 a branch's screen) */
static int g_vis = 1;                /* the DOS profile visible at the title's returns (pdos_seq_set_vis_query) */
static uint8_t g_ho_px[PDOS_SCR_W * PDOS_SCR_H];
static PdosDac g_ho_dac;

static int q_vis(void)
{
    return g_vis;
}

static void p0_copy(uint8_t *dst, PdosDac *dac)
{
    const PdosSurf *s = &pdos_mn()->page[0];
    int32_t r;
    for (r = 0; r < PDOS_SCR_H; r++) {
        memcpy(dst + (size_t)r * PDOS_SCR_W, s->px + (size_t)r * (size_t)s->stride, PDOS_SCR_W);
    }
    if (dac != NULL) {
        *dac = pdos_mn()->dac;
    }
}

/* page 0 equal to px (outside_box: only the pixels outside the title box's rectangle compared) */
static int p0_equal(const uint8_t *px, int outside_box)
{
    const PdosSurf *s = &pdos_mn()->page[0];
    const PdosMenuBox *b = pdos_seq_title_box();
    int32_t x;
    int32_t y;
    for (y = 0; y < PDOS_SCR_H; y++) {
        for (x = 0; x < PDOS_SCR_W; x++) {
            if (outside_box && b != NULL && x >= b->x && x <= b->right + 2 && y >= b->y && y <= b->bottom + 2) {
                continue;
            }
            if (s->px[(size_t)y * (size_t)s->stride + (size_t)x] != px[(size_t)y * PDOS_SCR_W + (size_t)x]) {
                return 0;
            }
        }
    }
    return 1;
}

static int dac_equal(const PdosDac *a, const PdosDac *b)
{
    return memcmp(a->v, b->v, sizeof a->v) == 0;
}

static uint64_t g_pt;                /* the vectors' clock (after the hand-over) */

static void p_probe(uint16_t id, int phase, uint32_t ra)
{
    g_pt += 50000u;
    probe(id, phase, ra, g_pt);
}

static void p_event(uint16_t type, uint16_t hwnd, uint16_t tmpl)
{
    ObsEvent e;
    g_pt += 1000u;
    e = pdos_mkevent(type, hwnd, g_pt);
    if (type == OBS_DLG_CREATE || type == OBS_WND_CREATE) {
        e.u.create.tmpl = tmpl;
    }
    pdos_profile.on_event(&e);
}

/* dialog 139 opened (again): GR_DialogOpen ra 11E0:06C5 */
static void p_title_dlg(void)
{
    p_probe(OBS_P_GR_DialogOpen, OBS_ENTER, RA_TITLE_DLG);
    p_probe(OBS_P_GR_DialogOpen, OBS_EXIT, RA_TITLE_DLG);
}

/* the core's title MenuZ entered and ready with selection sel */
static void p_menuz(int sel)
{
    p_probe(OBS_P_MenuZ, OBS_ENTER, RA_MZ_TITLE);
    g_sel = sel;
    p_probe(OBS_P_IsKeyPending, OBS_ENTER, RA_KEYPOLL);
}

static void p_choose(int c)
{
    g_ax = (uint16_t)c;
    p_probe(OBS_P_MenuZ, OBS_EXIT, RA_MZ_TITLE);
    g_ax = 0u;
}

/* a fresh run to the box at the hand-over (row 0), dialog 139 open, the core's title MenuZ ready with selection 0 */
static void p_title(void)
{
    g_sel = -1;
    g_ax = 0u;
    seq_start(&g_lseq);
    ticks(T0, at_s(70.0));
    g_pt = at_s(70.0);
    p_title_dlg();
    p_menuz(0);
}

static int p_after(const char *op, int nth_from_end, int32_t *arg)
{
    int i;
    int k = 0;
    for (i = g_lseq.n - 1; i >= 0; i--) {
        if (strcmp(g_lseq.s[i].op, op) == 0) {
            if (k++ == nth_from_end) {
                if (arg != NULL) {
                    *arg = g_lseq.s[i].arg;
                }
                return i;
            }
        }
    }
    return -1;
}

/* the Hall of Fame from the title: chosen (4), O3:00D7(-1) drawn, closed */
static void p_fame(void)
{
    p_choose(4);
    p_probe(OBS_P_ShowHallOfFame, OBS_ENTER, RA_HOF);
    p_event(OBS_WND_CREATE, 40u, 0u);
    p_event(OBS_DLG_CREATE, 40u, 148u);
    p_probe(OBS_P_ShowHallOfFame, OBS_EXIT, RA_HOF);
    p_event(OBS_WND_DESTROY, 40u, 0u);
}

static void test_d5p(void)
{
    const PdosMenuBox *b;
    int32_t arg = -9;
    int32_t arg2 = -9;
    int n;
    pdos_fame_set_query(seq_fame_q);
    pdos_custom_set_query(seq_custom_q);
    /* (c) the box: the five DOS items, no Quit */
    g_vis = 1;
    p_title();
    b = pdos_seq_title_box();
    CHECK(b != NULL && b->nitems == g_rdos_items && b->nitems == 5 && b->sel == 0 &&
              memchr(b->key, 'Q', (size_t)b->nitems) == NULL && pdos_seq_square_scene() == 0,
          "D5P (c): the title box has the five DOS items (DGROUP:1AE2), no Quit row and no Q hotkey; UX5: the option");
    p0_copy(g_ho_px, &g_ho_dac);
    g_sel = 5;
    p_probe(OBS_P_IsKeyPending, OBS_ENTER, RA_KEYPOLL);
    CHECK(b != NULL && b->sel == -1 && p_after("title_row", 0, &arg) >= 0 && arg == -1,
          "D5P (c): the core's selection is its Quit (5, a Windows-only item): no row highlighted (title_row -1)");
    g_sel = 4;
    p_probe(OBS_P_IsKeyPending, OBS_ENTER, RA_KEYPOLL);
    CHECK(b != NULL && b->sel == 4, "D5P (c): the core's selection back on a DOS item (4): its row");
    g_sel = 0;
    p_probe(OBS_P_IsKeyPending, OBS_ENTER, RA_KEYPOLL);
    CHECK(b != NULL && b->sel == 0 && p0_equal(g_ho_px, 0), "D5P (c): row 0 again: the screen as at the hand-over");

    /* (a) the Hall of Fame closed in the Windows graphics: the title picture, then the box; UX5: the option */
    g_vis = 0;
    p_fame();
    CHECK(pdos_get_pixel(&pdos_mn()->page[0], 0, 199) == PDOS_FAME_SCREEN,
          "D5P (a): the Hall of Fame's screen drawn and kept at its exit");
    n = g_lseq.n;
    p_title_dlg();
    CHECK(p_after("title_picture", 0, &arg) == n && arg == 1 && p_after("title_shape", 0, &arg2) == n + 1 &&
              arg2 == 1 && last_is(&g_lseq, "title_redraw") && pdos_seq_title_state() == PDOS_TB_SHOWN,
          "D5P (a): back in the Windows graphics: title_picture (1: the hand-over's), title_shape 1, title_redraw");
    CHECK(p0_equal(g_ho_px, 0) && dac_equal(&pdos_mn()->dac, &g_ho_dac),
          "D5P (a): page 0 and the DAC equal the title menu as at the hand-over (the box with row 0)");
    CHECK(pdos_seq_square_scene() == 0, "D5P (a), UX5: on the title picture: the option (D5P's square superseded)");

    /* (a), (b) the Hall of Fame left in the DOS graphics: R:01A8:0807 over its screen, 4:3 kept to Birth */
    p_menuz(0);
    g_vis = 1;
    p_fame();
    n = g_lseq.n;
    p_title_dlg();
    CHECK(p_after("title_picture", 0, NULL) < n && p_after("title_shape", 0, &arg2) == n && arg2 == 0 &&
              last_is(&g_lseq, "title_redraw") && pdos_get_pixel(&pdos_mn()->page[0], 0, 199) == PDOS_FAME_SCREEN &&
              !p0_equal(g_ho_px, 1),
          "D5P (a): back in the DOS graphics: no title picture, the box over the Hall of Fame (R:01A8:0807, unchanged)");
    CHECK(pdos_seq_square_scene() == 0, "D5P (b): the box over the Hall of Fame's screen keeps 4:3");
    p_menuz(1);
    p_choose(1);
    p_probe(OBS_P_LoadGameFromFileDialog, OBS_ENTER, RA_LOAD);
    g_ax = 0xFFFFu;
    p_probe(OBS_P_LoadGameFromFileDialog, OBS_EXIT, RA_LOAD);
    g_ax = 0u;
    n = g_lseq.n;
    p_title_dlg();
    CHECK(p_after("title_shape", 0, &arg2) == n && arg2 == 0 && pdos_seq_square_scene() == 0 &&
              pdos_get_pixel(&pdos_mn()->page[0], 0, 199) == PDOS_FAME_SCREEN,
          "D5P (b): a Load cancelled in the DOS graphics with nothing drawn: the box over the same screen, 4:3 kept");
    p_menuz(0);
    p_choose(0);
    CHECK(pdos_seq_square_scene() == 0, "D5P (b): Start a New Game chosen over that screen: 4:3");
    p_probe(OBS_P_SeekSequence, OBS_ENTER, RA_OUTRO);
    CHECK(pdos_seq_square_scene() == 0, "D5P (b): its outro: 4:3");
    p_probe(OBS_P_SeekSequence, OBS_ENTER, RA_BIRTH);
    CHECK(pdos_seq_square_scene() == 0 && pdos_seq_birth_view(),
          "D5P (b), UX5b: Birth's start: the screen it starts over still shown: 4:3 (UX5 had it square at once)");
    n = g_lseq.n;
    ticks(g_pt, g_pt + 1500000u);
    g_pt += 1500000u;
    CHECK(pdos_seq_square_scene() == 1 && pdos_seq_birth_view() && p_after("show_picture", 0, NULL) >= n,
          "D5P (b), UX5b: Birth from its first picture (O7:1A59): square (UX3, kept by UX5)");

    /* (a) Customize World cancelled: always the title picture (its Cancel has no DOS form), even with DOS visible */
    g_vis = 1;
    p_title();
    p_choose(3);
    p_probe(OBS_P_CustomizeWorldDialog, OBS_ENTER, RA_CUSTOM);
    p_probe(OBS_P_GR_DialogOpen, OBS_ENTER, RA_CUSTOM_DLG);
    p_event(OBS_WND_CREATE, 30u, 0u);
    p_event(OBS_DLG_CREATE, 30u, 143u);
    g_ax = 1u;
    p_probe(OBS_P_GR_DialogOpen, OBS_EXIT, RA_CUSTOM_DLG);
    g_ax = 0u;
    ticks(g_pt, g_pt + 2000000u);
    g_pt += 2000000u;
    CHECK(pdos_custom_phase() == PDOS_CU_ASK && !p0_equal(g_ho_px, 1) && !dac_equal(&pdos_mn()->dac, &g_ho_dac),
          "D5P (a): the Customize screen and its first question (CUSTOM.PIC and its palette)");
    p_event(OBS_WND_DESTROY, 30u, 0u);
    g_ax = 1u;
    p_probe(OBS_P_CustomizeWorldDialog, OBS_EXIT, RA_CUSTOM);
    g_ax = 0u;
    n = g_lseq.n;
    p_title_dlg();
    CHECK(p_after("title_picture", 0, &arg) == n && arg == 1 && p0_equal(g_ho_px, 0) &&
              dac_equal(&pdos_mn()->dac, &g_ho_dac) && pdos_seq_square_scene() == 0,
          "D5P (a): Customize cancelled (DOS visible: a core-form Cancel): the title menu as at the hand-over; UX5: the "
          "option");

    /* (a) Load: a screen drawn on page 0 (the DOS slot screen), then the Windows chooser cancelled (SL's switch) */
    p_menuz(1);
    p_choose(1);
    p_probe(OBS_P_LoadGameFromFileDialog, OBS_ENTER, RA_LOAD);
    pdos_fill_rect(pdos_mn()->cur, 0, 0, PDOS_SCR_W, PDOS_SCR_H, 15u);   /* the slot screen stands in */
    g_vis = 0;
    g_ax = 0xFFFFu;
    p_probe(OBS_P_LoadGameFromFileDialog, OBS_EXIT, RA_LOAD);
    g_ax = 0u;
    n = g_lseq.n;
    p_title_dlg();
    CHECK(p_after("title_picture", 0, &arg) == n && arg == 1 && p0_equal(g_ho_px, 0) && pdos_seq_square_scene() == 0,
          "D5P (a): Load cancelled in the Windows graphics after the DOS slot screen: the title picture; UX5: the option");
    /* the same in the DOS graphics (SL's Escape): R:01A8:07C0 -> 0807 over the slot screen, 4:3 */
    p_menuz(1);
    p_choose(1);
    g_vis = 1;
    p_probe(OBS_P_LoadGameFromFileDialog, OBS_ENTER, RA_LOAD);
    pdos_fill_rect(pdos_mn()->cur, 0, 0, PDOS_SCR_W, PDOS_SCR_H, 15u);
    g_ax = 0xFFFFu;
    p_probe(OBS_P_LoadGameFromFileDialog, OBS_EXIT, RA_LOAD);
    g_ax = 0u;
    n = g_lseq.n;
    p_title_dlg();
    CHECK(p_after("title_picture", 0, NULL) < n && p_after("title_shape", 0, &arg2) == n && arg2 == 0 &&
              pdos_get_pixel(&pdos_mn()->page[0], 0, 199) == 15u && pdos_seq_square_scene() == 0,
          "D5P (a), (b): Load cancelled in the DOS graphics (Escape on the slot screen): the box over it, 4:3 (unchanged)");
    /* nothing drawn (the harness's cancelled chooser) in the DOS graphics, from the title picture: title_shape 1 */
    p_title();
    p_choose(1);
    p_probe(OBS_P_LoadGameFromFileDialog, OBS_ENTER, RA_LOAD);
    g_ax = 0xFFFFu;
    p_probe(OBS_P_LoadGameFromFileDialog, OBS_EXIT, RA_LOAD);
    g_ax = 0u;
    p_title_dlg();
    CHECK(p_after("title_shape", 0, &arg2) >= 0 && arg2 == 1 && p0_equal(g_ho_px, 0) && pdos_seq_square_scene() == 0,
          "D5P (b): Load cancelled with nothing drawn: the box on the title picture (title_shape 1); UX5: the option");

    /* (a) without a hand-over: the core's choice in the DOS pan (C.6.6), the Hall of Fame closed in the Windows
     * graphics: the title screen composed from LOGO.PIC (pixels as the hand-over's; LOGO.PIC's own palette) */
    {
        PdosDac logo;
        const PdosPic *pic = pdos_pic(PDOS_F_LOGO_PIC);
        g_vis = 0;
        g_sel = -1;
        seq_start(&g_lseq);
        ticks(T0, at_s(10.0));
        g_pt = at_s(10.0);
        p_title_dlg();
        p_menuz(0);
        p_fame();
        CHECK(count_op(&g_lseq, "title_box") == 1 && pdos_seq_intro()->state == PDOS_TL_ABANDONED,
              "D5P (a): the choice in the pan: the intro abandoned, the box over the pan (C.6.6)");
        n = g_lseq.n;
        p_title_dlg();
        memset(&logo, 0, sizeof logo);
        if (pic != NULL) {
            pdos_dac_load_m0(&logo, pic);
        }
        CHECK(pic != NULL && p_after("title_picture", 0, &arg) == n && arg == 0 && pdos_seq_square_scene() == 0,
              "D5P (a): no hand-over: title_picture 0 (composed); UX5: the option");
        CHECK(p0_equal(g_ho_px, 0), "D5P (a): the composed title screen (black, LOGO.PIC's rows 64..143) with the box "
                                    "equals the hand-over's pixels");
        CHECK(dac_equal(&pdos_mn()->dac, &logo), "D5P (a): its DAC is LOGO.PIC's palette");
    }
    g_vis = 1;
    g_sel = -1;
    pdos_custom_set_query(NULL);
    pdos_fame_set_query(NULL);
}
/* ---- end of extension D5P ---- */

int main(int argc, char **argv)
{
    char dos[1100];
    char full[1100];
    uint32_t r0;
    if (argc < 3) {
        printf("usage: test_pdos_seq <gamedata> <outdir>\n");
        return 2;
    }
    snprintf(dos, sizeof dos, "%s\\..\\dosdata", argv[1]);
    if (_fullpath(full, dos, sizeof full) != NULL) {
        snprintf(dos, sizeof dos, "%s", full);
    }
    if (hh_set_dos_source(dos) != 0 || pdos_assets_open() != PDOS_OK) {
        CHECK(0, "the DOS copy %s does not open: %s", dos, pdos_assets_message());
        return pdos_check_finish("test_pdos_seq");
    }
    g_outdir = argv[2];
    pdos_mach_init(&g_refm);
    {
        PdosSeqQ q;
        q.ret_ax = q_ax;
        q.menu_sel = q_sel;
        pdos_seq_set_query(&q);
    }
    pdos_seq_set_vis_query(q_vis);      /* extension D5P: the DOS profile visible unless a vector says otherwise */
    CHECK(ref_lines(), "the store's TITLE_MENU cuts into lines");
    r0 = pdos_rand_calls();
    test_start();
    test_hidden();
    test_skip_and_title_exit();
    test_title_exit_pan();
    test_birth_start();
    test_same_us();
    test_view_key();
    test_order();
    test_unexpected();
    test_menubox_model();
    test_title_box();
    test_watch();
    test_birth_seq();
    test_autocontinue();
    test_d5a_setup();                   /* extension D5a */
    test_d5a_branches();
    test_d5a_unexpected();
    test_d5p();                         /* extension D5P */
    CHECK(pdos_rand_calls() - r0 == g_fx_calls,
          "C.15.1 item 7: the sequencer calls the DOS generator only through effect instances (B11, extension D5d: "
          "dialog 151's border; %u calls, %u of them by instances)", (unsigned)(pdos_rand_calls() - r0),
          (unsigned)g_fx_calls);
    pdos_seq_set_log(NULL, NULL);
    pdos_seq_set_query(NULL);
    pdos_seq_set_vis_query(NULL);
    pdos_profile.reset();
    pdos_mach_free(&g_refm);
    pdos_assets_close();
    (void)hh_set_dos_source(NULL);
    return pdos_check_finish("test_pdos_seq");
}
