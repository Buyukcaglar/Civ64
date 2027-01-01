/*
 * test_pdos_aspect.c - extension UX3 (the user's direction of 2026-10-16 about 10:21) and extension UX5 (the user's
 * direction of 2026-10-16 about 19:39: "4:3 shall be applied to DOS intro and DOS title screen also when selected"):
 * which DOS screens keep square pixels under "4:3 aspect ratio for 320 x 200 screens" (present/dos/pdos_seq.c
 * pdos_seq_square_scene, the DOS profile's square_only; present/present.c frame_aspect).  Since UX5 only DOS Birth
 * (its story, its end fade and black hold, to the setup page at the hand-over R:01A8:087C) is square; every other DOS
 * screen follows the option: the start-up's black, the credits, the panorama, the logo and title reveal and the title
 * box (which UX3 kept square), the title's branches (Customize World, the Hall of Fame, Load) and the box drawn again
 * after them in either graphics (D5P's square on the title picture superseded), Start a New Game's and Play on
 * EARTH's outro, the setup page, play and the end game's Hall of Fame.
 * Extension UX5b (the user's revision of 2026-10-17 about 07:00, item 3: "momentarily title screen is squashed to
 * square aspect and then switches to Birth scenes, this transition shall be seemless"): Birth is square from its first
 * picture (O7:1A59, copied under the black DAC after O7:1A39 faded the title to black), not from its start
 * (SeekSequence ra 11E0:01AA).  Around both of Birth's shape changes the content of every frame is checked against
 * its shape (`Content` below): page 0 still holding the screen Birth started over (the title box, Customize World's
 * screen) is the title, 4:3; any other non-black frame before the setup page is a Birth picture, square; the setup
 * page 4:3; a black frame (every pixel 0) either.  Flows: Start a New Game with the core's skip after the first
 * picture; Play on EARTH with the core's Birth end during the title's fade to black (C.8.8: the post-Birth fade fades
 * the title, never square); DOS Birth to its own end and its own post-Birth steps while the core is still in Birth
 * (D4b4's auto-continue case); Birth after Customize World and after a DOS-side return.
 * Then the same through the present layer at 1920x1080 under 4:3: the laid-out N frame 4x5 (pixel 6/5, 1280x1000 at
 * 320,40) at every tick of the intro and on the title box; through Birth's start and the title's fade 4:3, square 5x5
 * (1600x1000 at 160,40) from the tick of Birth's first picture (one VIEW show, on a black or Birth frame), 4:3 again
 * from the setup page, every 320x200 show's layout fitting its content; a switch of the option while the intro, the
 * title box or Birth's fade of the title is shown takes effect at once (one VIEW show, the whole client drawn again:
 * no bar or strip of the old layout left; the pointer at the new layout's factors); a switch of the graphics to
 * Windows and back during the title's fade and across the hand-over shows the DOS frame at its content's shape;
 * under the square option every screen square.
 *
 * The probes are synthetic (tests/pdos_obs.h, the call sites of test_pdos_seq.c); the pictures, CREDITS.TXT and
 * STORY.TXT are read at run time from build\dosdata through E's store (no DOS byte is held).
 * Usage: test_pdos_aspect <gamedata> <outdir>
 */
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../platform/w16/host.h"
#include "../present/dos/pdos_assets.h"
#include "../present/dos/pdos_birth.h"
#include "../present/dos/pdos_common.h"
#include "../present/dos/pdos_compose.h"
#include "../present/dos/pdos_draw.h"
#include "../present/dos/pdos_scn_custom.h"
#include "../present/dos/pdos_scn_fame.h"
#include "../present/dos/pdos_scn_setup.h"
#include "../present/dos/pdos_seq.h"
#include "../present/dos/pdos_tl.h"
#include "../present/present.h"
#include "../present/profile.h"
#include "headless/host_headless.h"
#include "pdos_check.h"
#include "pdos_obs.h"

/* the call sites (OBS_CALLSITES rows; as test_pdos_seq.c) */
#define RA_T0 0x11E000A5u            /* CreateSequencePlayer@11E0:00A0 */
#define RA_BSKIP 0x11E0094Eu         /* SetGameCursor@11E0:0949: the core's Birth skip */
#define RA_TITLE_DLG 0x11E006C5u     /* GR_DialogOpen@11E0:06C0: dialog 139 */
#define RA_MZ_TITLE 0x11E00729u      /* MenuZ@11E0:0724 */
#define RA_OUTRO 0x11E00889u         /* SeekSequence@11E0:0884 */
#define RA_BIRTH 0x11E001AAu         /* SeekSequence@11E0:01A5 */
#define RA_BWC 0x11E001B2u           /* BeginWorldCreation@11E0:01AD */
#define RA_BEND 0x11E001E8u          /* DestroySequencePlayer@11E0:01E3: the core's Birth ends */
#define RA_SETUP 0x11E0020Au         /* RunNewGameSetup@11E0:0205 */
#define RA_ANY 0x11E01234u           /* RunIntroAndTitleMenu's own caller (any) */
#define RA_LOAD 0x11E00807u          /* LoadGameFromFileDialog@11E0:0802 */
#define RA_CUSTOM 0x11E00826u        /* CustomizeWorldDialog@11E0:0821 */
#define RA_HOF 0x11E00847u           /* ShowHallOfFame@11E0:0842 */
#define RA_HOF_END 0x108006E5u       /* ShowHallOfFame@1080:06E2: the end of a game (row 105) */
#define RA_CUSTOM_DLG 0x11080290u    /* GR_DialogOpen@1108:028B: dialog 143 */
#define RA_LOAD_PLAY 0x11E00217u     /* GR_DialogClose@11E0:0212 */

#define T_MENU 1000000ull            /* RunIntroAndTitleMenu entry */
#define T0 2345678ull                /* CreateSequencePlayer ra 11E0:00A5 */
#define TICK 16667ull

/* the title's choices (MenuZ's result; the sequencer keeps it, the branches follow the core's probes) */
#define C_NEW 0
#define C_LOAD 1
#define C_EARTH 2
#define C_CUSTOM 3
#define C_FAME 4

/* ---- the emulation reads the sequencer and the scenes make (no emulation here) -------------------------- */
static uint16_t g_ax;                /* the result at an exit */
static int g_vis;                    /* extension D5P: the DOS profile visible at the title's returns */

static int q_vis(void)
{
    return g_vis;
}

static uint16_t q_ax(void)
{
    return g_ax;
}

static int q_sel(int *sel)
{
    *sel = -1;
    return 0;
}

static int q_custom(uint16_t dlg, PdosCustomCore *out)
{
    (void)dlg;
    out->sel[0] = 1;
    out->sel[1] = 1;
    out->sel[2] = 1;
    out->sel[3] = 1;
    return 1;
}

static int q_fame(PdosFameEntry out[PDOS_FAME_ENTRIES])
{
    memset(out, 0, sizeof(PdosFameEntry) * PDOS_FAME_ENTRIES);
    out[0].score = 10;
    return 1;
}

static int16_t q_fame_slot(const struct ObsProbe *p)
{
    (void)p;
    return 2;
}

/* ---- the sequencer through the profile's callbacks, or the present layer's tick ------------------------- */
static int g_present;                /* 1: the profile is registered in the present layer, ticks through it */
static uint64_t g_t;                 /* the flow's clock */
static int g_opt43 = 1;              /* test_present: the present layer's 4:3 option */
static int g_lay_bad;                /* test_present: ticks whose layout was not the shape square_only and the option give */

static void probe(uint16_t id, int phase, uint32_t ra)
{
    ObsProbe p = pdos_mkprobe(id, phase, ra, ++g_t);
    pdos_profile.on_probe(&p);
}

static void event(uint16_t type, uint16_t hwnd, uint16_t tmpl)
{
    ObsEvent e = pdos_mkevent(type, hwnd, ++g_t);
    e.u.create.tmpl = tmpl;
    pdos_profile.on_event(&e);
}

/* test_present (1920x1080, integer): the N frame laid out square (5x5, 1600x1000 at 160,40) or 4:3 (pixel 6/5, 4x5,
 * 1280x1000 at 320,40) */
static int lay_is(int sq)
{
    const PresentLayout *L = present_view_layout();
    const PresentFrame *f = present_shown_frame();
    if (L == NULL || f == NULL || f->w != 320 || f->h != 200) {
        return 0;
    }
    if (sq) {
        return L->an == 1 && L->ad == 1 && L->kx == 5 && L->ky == 5 && L->sw == 1600 && L->sh == 1000 &&
               L->ox == 160 && L->oy == 40;
    }
    return L->an == 6 && L->ad == 5 && L->kx == 4 && L->ky == 5 && L->sw == 1280 && L->sh == 1000 && L->ox == 320 &&
           L->oy == 40;
}

static void advance(uint64_t t)
{
    if (g_present) {
        present_tick_at(t);
    } else {
        pdos_profile.advance(t);
    }
}

/* every tick to `to`; the number of ticks at which square_only differed from `want` (test_present: g_lay_bad counts
 * the ticks whose layout is not the one the option and `want` give) */
static int ticks_to(uint64_t to, int want)
{
    int bad = 0;
    uint64_t t;
    for (t = g_t + TICK; t < to; t += TICK) {
        advance(t);
        bad += pdos_profile.square_only() != want;
        if (g_present) {
            g_lay_bad += !lay_is(!g_opt43 || want);
        }
    }
    g_t = to > g_t ? to : g_t;
    advance(g_t);
    bad += pdos_profile.square_only() != want;
    if (g_present) {
        g_lay_bad += !lay_is(!g_opt43 || want);
    }
    return bad;
}

static uint64_t at_s(double s)
{
    return T0 + (uint64_t)(s * 1000000.0);
}

/* ---- extension UX5b (begin): the content of every frame around Birth's two shape changes ------------------------
 * The screen Birth starts over (page 0's rows above Birth's text strip when its probe comes: the title box, Customize
 * World's screen) is taken by cc_begin.  A DOS frame whose page 0 still holds it is the title (TITLE, 4:3 under the
 * option: O7:1A39 fades it to black before O7:1A59 copies the first picture); any other non-black frame before the
 * setup page is a Birth picture (BIRTH, square); the setup page (SETUP) follows the option; a black frame (every pixel
 * 0, the DAC black at the fades' ends) may have either shape.  Counted at every tick (the predicate square_only, the
 * profile's callbacks) or at every 320x200 show of the DOS frame (the shown layout, the present layer).  The step log
 * gives Birth's show_picture steps (O7:1A59). */
#define START_ROWS 160               /* page 0's rows 0..159: above the strip rows 160..167 (O7:194A, O7:198C) */
enum { K_BLACK = 0, K_TITLE, K_BIRTH, K_SETUP, K_KINDS };
static const char *const K_NAME[K_KINDS] = {"black", "title", "Birth", "setup"};

typedef struct Content {
    int on;
    int n[K_KINDS];                  /* the frames of each kind */
    int sq_black;                    /* black frames shown square */
    int bad;                         /* frames whose shape does not fit their content */
    uint64_t bad_us;                 /* the first one: its instant, content and shape */
    int bad_kind;
    int bad_sq;
    int changes;                     /* changes of the shape between consecutive frames */
    int last;                        /* the last frame's shape (-1: none yet) */
    uint64_t sq_us;                  /* the first square frame under the 4:3 option: its instant (0: none) and content */
    int sq_kind;
    int pics;                        /* Birth's show_picture steps (O7:1A59) since cc_begin */
    uint64_t pic_us;                 /* the first one's instant */
} Content;
static Content g_cc;
static uint8_t g_start_px[PDOS_SCR_W * START_ROWS];
static uint64_t g_now;               /* the instant of the tick (or the switch) being shown */

static void cc_log(void *ctx, const PdosLogStep *s)
{
    (void)ctx;
    if (g_cc.on && s->seq == PDOS_SEQ_BIRTH && strcmp(s->op, "show_picture") == 0 && g_cc.pics++ == 0) {
        g_cc.pic_us = s->us;
    }
}

/* just before Birth's probe: the screen it starts over, the counts cleared */
static void cc_begin(void)
{
    const PdosSurf *s = &pdos_mn()->page[0];
    int32_t r;
    memset(&g_cc, 0, sizeof g_cc);
    g_cc.on = 1;
    g_cc.last = -1;
    for (r = 0; r < START_ROWS; r++) {
        memcpy(g_start_px + (size_t)r * PDOS_SCR_W, s->px + (size_t)r * (size_t)s->stride, PDOS_SCR_W);
    }
}

static int on_start_screen(void)
{
    const PdosSurf *s = &pdos_mn()->page[0];
    int32_t r;
    for (r = 0; r < START_ROWS; r++) {
        if (memcmp(g_start_px + (size_t)r * PDOS_SCR_W, s->px + (size_t)r * (size_t)s->stride, PDOS_SCR_W) != 0) {
            return 0;
        }
    }
    return 1;
}

static int frame_black(const PresentFrame *f)
{
    size_t i;
    for (i = 0; i < (size_t)f->w * (size_t)f->h; i++) {
        if (f->px[i] != 0u) {
            return 0;
        }
    }
    return 1;
}

/* the DOS frame now has shape sq (1 square, 0 4:3, -1 neither): does it fit the frame's content? */
static void cc_frame(int sq)
{
    const PresentFrame *f = pdos_profile.peek();
    int k;
    int want;
    if (!g_cc.on || f == NULL || f->w != PDOS_SCR_W || f->h != PDOS_SCR_H) {
        return;
    }
    k = frame_black(f) ? K_BLACK : pdos_setup_shown() ? K_SETUP : on_start_screen() ? K_TITLE : K_BIRTH;
    g_cc.n[k]++;
    want = (!g_opt43 || k == K_BIRTH) ? 1 : 0;
    if (k == K_BLACK && sq >= 0) {
        want = sq;                                  /* black: either shape */
        g_cc.sq_black += sq;
    }
    if (sq != want && g_cc.bad++ == 0) {
        g_cc.bad_us = g_now;
        g_cc.bad_kind = k;
        g_cc.bad_sq = sq;
    }
    if (sq == 1 && g_opt43 && g_cc.sq_us == 0u) {
        g_cc.sq_us = g_now;
        g_cc.sq_kind = k;
    }
    if (g_cc.last >= 0 && sq != g_cc.last) {
        g_cc.changes++;
    }
    g_cc.last = sq;
}

/* one tick at t: the profile's callbacks (the predicate checked against the content), or the present layer (each
 * 320x200 show checked in count_show; the layout against the predicate while the DOS graphics are visible) */
static void cc_tick(uint64_t t)
{
    g_now = t;
    advance(t);
    if (!g_present) {
        cc_frame(pdos_profile.square_only());
    } else if (present_profile_visible() == PRESENT_PROFILE_DOS) {
        g_lay_bad += !lay_is(!g_opt43 || pdos_profile.square_only());
    }
}

static void cc_ticks_to(uint64_t to)
{
    uint64_t t;
    for (t = g_t + TICK; t < to; t += TICK) {
        cc_tick(t);
    }
    g_t = to > g_t ? to : g_t;
    cc_tick(g_t);
}

/* the counts of the flow `what` since cc_begin: no frame whose shape does not fit its content, `changes` changes, the
 * kinds named by `need` (bits 1 << K_*) seen and those of `none` not, the first square frame (if any) at or after
 * Birth's first picture and on a black or Birth frame; then off */
static void cc_end(const char *what, int changes, int need, int none)
{
    int k;
    int kinds_ok = 1;
    for (k = 0; k < K_KINDS; k++) {
        if (((need >> k) & 1) != 0 && g_cc.n[k] == 0) {
            kinds_ok = 0;
        }
        if (((none >> k) & 1) != 0 && g_cc.n[k] != 0) {
            kinds_ok = 0;
        }
    }
    CHECK(g_cc.bad == 0 && kinds_ok && g_cc.changes == changes &&
              (g_cc.sq_us == 0u || (g_cc.pics > 0 && g_cc.sq_us >= g_cc.pic_us &&
                                    (g_cc.sq_kind == K_BLACK || g_cc.sq_kind == K_BIRTH))),
          "%s: UX5b: every frame's shape fits its content (frames: %d black (%d square), %d title, %d Birth, %d setup; %d "
          "not fitting, the first at %llu us: %s shown %s); %d shape changes (want %d); Birth's first "
          "picture (O7:1A59) at %llu us (%d pictures), the first square frame at %llu us on a %s frame",
          what, g_cc.n[K_BLACK], g_cc.sq_black, g_cc.n[K_TITLE], g_cc.n[K_BIRTH], g_cc.n[K_SETUP], g_cc.bad,
          (unsigned long long)g_cc.bad_us, K_NAME[g_cc.bad_kind], g_cc.bad_sq == 1 ? "square" : g_cc.bad_sq == 0 ? "4:3" : "?",
          g_cc.changes, changes, (unsigned long long)g_cc.pic_us, g_cc.pics, (unsigned long long)g_cc.sq_us,
          K_NAME[g_cc.sq_kind]);
    g_cc.on = 0;
}
#define NEED(k) (1 << (k))
/* ---- extension UX5b (end) ---- */

/* GR_DialogOpen at ra creating dialog tmpl as hwnd */
static void dialog(uint32_t ra, uint16_t hwnd, uint16_t tmpl)
{
    probe(OBS_P_GR_DialogOpen, OBS_ENTER, ra);
    event(OBS_WND_CREATE, hwnd, 0u);
    event(OBS_DLG_CREATE, hwnd, tmpl);
    g_ax = 1u;                       /* the status in AL (1098:1604) */
    probe(OBS_P_GR_DialogOpen, OBS_EXIT, ra);
    g_ax = 0u;
}

static void title_choice(int c)
{
    probe(OBS_P_MenuZ, OBS_ENTER, RA_MZ_TITLE);
    g_ax = (uint16_t)c;
    probe(OBS_P_MenuZ, OBS_EXIT, RA_MZ_TITLE);
    g_ax = 0u;
}

/* a fresh profile, RunIntroAndTitleMenu, the intro from T0 to its title box at 75 s, dialog 139 open; extension UX5:
 * the whole start-up follows the option (square_only 0, checked at every tick) */
static void to_title(const char *what)
{
    int bad;
    if (!g_present) {
        pdos_profile.reset();
    }
    g_ax = 0u;
    g_t = T_MENU;
    CHECK(pdos_profile.square_only() == 0 && pdos_seq_core()->scene == PDOS_CS_BOOT,
          "%s: the reset (BOOT, the black before the intro): UX5: the option", what);
    probe(OBS_P_RunIntroAndTitleMenu, OBS_ENTER, RA_ANY);
    CHECK(pdos_profile.square_only() == 0, "%s: RunIntroAndTitleMenu (BOOT): the option", what);
    g_t = T0 - 1u;
    probe(OBS_P_CreateSequencePlayer, OBS_ENTER, RA_T0);
    CHECK(pdos_profile.square_only() == 0 && pdos_seq_core()->scene == PDOS_CS_INTRO && pdos_seq_intro_view(),
          "%s: the intro's start (CreateSequencePlayer ra 11E0:00A5): the option", what);
    bad = ticks_to(at_s(75.0), 0);
    CHECK(bad == 0 && pdos_seq_title_state() == PDOS_TB_SHOWN,
          "%s: the credits, the panorama, the logo and title reveal and the title box at every tick: the option (%d "
          "ticks not)", what, bad);
    dialog(RA_TITLE_DLG, 20u, 139u);
    CHECK(pdos_profile.square_only() == 0 && pdos_seq_core()->scene == PDOS_CS_TITLE,
          "%s: dialog 139 open (TITLE): the option", what);
}

/* extension UX5b: Birth's probe (cc_begin first): the screen it starts over is still shown, 4:3; with `pictured`, the
 * ticks to 1.5 s later reach its first picture: square from then on */
static void birth_probe(const char *what, int pictured)
{
    advance(g_t);                                   /* every timeline to now: the screen Birth starts over */
    cc_begin();
    probe(OBS_P_SeekSequence, OBS_ENTER, RA_BIRTH);
    CHECK(pdos_profile.square_only() == 0 && pdos_seq_birth_view() && pdos_seq_core()->scene == PDOS_CS_BIRTH,
          "%s: DOS Birth's start (SeekSequence ra 11E0:01AA): the screen it starts over still shown: the option (UX5b; "
          "UX5 had it square at once)", what);
    if (pictured) {
        cc_ticks_to(g_t + 1500000u);
        CHECK(pdos_profile.square_only() == 1 && g_cc.pics == 1,
              "%s: Birth's first picture (O7:1A59) within 1.5 s: square from then on (%d pictures)", what, g_cc.pics);
        cc_end(what, 1, NEED(K_TITLE) | NEED(K_BIRTH), NEED(K_SETUP));
    }
}

/* Start a New Game's outro from the title box, then DOS Birth to the setup page: 4:3 through Birth's fade of the title,
 * square from its first picture, 4:3 again from the setup page at the hand-over */
static void outro_birth_setup(const char *what)
{
    uint64_t tb = g_t + 5000000u;
    uint64_t tw = tb + 1700000u;
    uint64_t tk = tb + 61000000u;
    uint64_t te = tk + 300000u;
    uint64_t ts = te + 20000u;
    int bad;
    probe(OBS_P_SeekSequence, OBS_ENTER, RA_OUTRO);
    CHECK(pdos_profile.square_only() == 0 && pdos_seq_core()->scene == PDOS_CS_OUTRO,
          "%s: the outro (the menu box stays until Birth's first picture): the option", what);
    bad = ticks_to(tb - 1u, 0);
    CHECK(bad == 0, "%s: the outro: the option at every tick (%d ticks not)", what, bad);
    g_t = tb - 1u;
    birth_probe(what, 0);
    probe(OBS_P_BeginWorldCreation, OBS_ENTER, RA_BWC);
    cc_ticks_to(tw);
    probe(OBS_P_BeginWorldCreation, OBS_EXIT, RA_BWC);
    cc_ticks_to(tk);
    probe(OBS_P_SetGameCursor, OBS_ENTER, RA_BSKIP);
    cc_ticks_to(te);
    probe(OBS_P_DestroySequencePlayer, OBS_ENTER, RA_BEND);
    CHECK(pdos_profile.square_only() == 1 && g_cc.pics >= 1,
          "%s: DOS Birth's story, the world, the skip and the core's Birth end after its first picture: square (%d "
          "pictures)", what, g_cc.pics);
    g_t = ts - 1u;
    probe(OBS_P_RunNewGameSetup, OBS_ENTER, RA_SETUP);
    CHECK(pdos_profile.square_only() == 1 && pdos_seq_core()->scene == PDOS_CS_SETUP && pdos_seq_birth_view() &&
              !pdos_setup_shown(),
          "%s: the setup entered during Birth's end fade: still square (the fade and the black hold are Birth's)",
          what);
    cc_ticks_to(te + 1000000u);
    CHECK(pdos_profile.square_only() == 0 && pdos_setup_shown() && !pdos_seq_birth_view(),
          "%s: the setup page follows the option", what);
    cc_end(what, 2, NEED(K_TITLE) | NEED(K_BIRTH) | NEED(K_BLACK) | NEED(K_SETUP), 0);
}

/* ---- the predicate along the flows ---------------------------------------------------------------------- */
static void test_new_game(void)
{
    to_title("new game");
    title_choice(C_NEW);
    CHECK(pdos_profile.square_only() == 0 && pdos_seq_title_state() == PDOS_TB_CHOSEN,
          "new game: Start a New Game chosen, the box stays: the option (UX5; UX3 had it square)");
    outro_birth_setup("new game");
    probe(OBS_P_RunNewGameSetup, OBS_EXIT, RA_SETUP);
    CHECK(pdos_profile.square_only() == 0 && pdos_seq_core()->scene == PDOS_CS_PLAY, "new game: play follows the option");
    probe(OBS_P_ShowHallOfFame, OBS_ENTER, RA_HOF_END);
    CHECK(pdos_profile.square_only() == 0 && pdos_fame_shown() && !pdos_fame_title(),
          "new game: the end game's Hall of Fame (row 105) follows the option");
    probe(OBS_P_ShowHallOfFame, OBS_EXIT, RA_HOF_END);
    CHECK(pdos_profile.square_only() == 0, "new game: after it, play: the option");
}

/* extension UX5b: Play on EARTH (MAP.PIC into page 1 with its palette at O7:0049, page 0 kept), its world done at
 * 0.4 s, the core's skip and Birth end at 0.6 s while O7:1A39 fades the title to black: DOS Birth abandoned before
 * its first picture (C.8.8), the post-Birth fade fades the title, the setup page: never square */
static void test_earth(void)
{
    uint64_t tb;
    to_title("EARTH");
    title_choice(C_EARTH);
    probe(OBS_P_SeekSequence, OBS_ENTER, RA_OUTRO);
    CHECK(pdos_profile.square_only() == 0, "EARTH: Play on EARTH chosen, its outro: the option");
    g_t = at_s(80.0);
    tb = g_t + 1u;
    birth_probe("EARTH", 0);
    probe(OBS_P_BeginWorldCreation, OBS_ENTER, RA_BWC);
    cc_ticks_to(tb + 400000u);
    probe(OBS_P_BeginWorldCreation, OBS_EXIT, RA_BWC);
    cc_ticks_to(tb + 600000u);
    CHECK(g_cc.pics == 0 && pdos_profile.square_only() == 0 && on_start_screen() && pdos_seq_birth()->state == PDOS_TL_RUN,
          "EARTH: 0.6 s into Birth: MAP.PIC loaded into page 1, page 0 the title fading to black (O7:1A39), no picture "
          "yet: the option");
    probe(OBS_P_SetGameCursor, OBS_ENTER, RA_BSKIP);
    probe(OBS_P_DestroySequencePlayer, OBS_ENTER, RA_BEND);
    CHECK(pdos_seq_birth()->state == PDOS_TL_ABANDONED && pdos_seq_birth_post()->state != PDOS_TL_IDLE &&
              g_cc.pics == 0 && pdos_profile.square_only() == 0,
          "EARTH: the core's Birth end during the title's fade: DOS Birth abandoned before its first picture, the "
          "post-Birth timeline (C.8.8): the option");
    probe(OBS_P_RunNewGameSetup, OBS_ENTER, RA_SETUP);
    cc_ticks_to(tb + 2000000u);
    CHECK(pdos_setup_shown() && !pdos_seq_birth_view() && pdos_profile.square_only() == 0,
          "EARTH: the post-Birth fade of the title and the setup page: the option");
    cc_end("EARTH, the core's Birth end before the first picture", 0, NEED(K_TITLE) | NEED(K_SETUP), NEED(K_BIRTH));
    probe(OBS_P_RunNewGameSetup, OBS_EXIT, RA_SETUP);
    /* the same with the end after the first picture: square from it */
    to_title("EARTH (pictured)");
    title_choice(C_EARTH);
    probe(OBS_P_SeekSequence, OBS_ENTER, RA_OUTRO);
    g_t = at_s(80.0);
    birth_probe("EARTH (pictured)", 1);
}

/* extension UX5b (D4b4's case): DOS Birth to its own end (STORY.TXT's last line, wait(180), BUILDING NEW WORLD) and its
 * own post-Birth steps while the core is still in its Birth loop; the hand-over draws the setup page (4:3), then the
 * core's skip (the auto-continue's Escape) and its Birth end change nothing */
static void test_own_end(void)
{
    uint64_t tb;
    uint64_t t;
    const char *what = "own end";
    to_title(what);
    title_choice(C_NEW);
    probe(OBS_P_SeekSequence, OBS_ENTER, RA_OUTRO);
    g_t = at_s(80.0);
    tb = g_t + 1u;
    birth_probe(what, 0);
    probe(OBS_P_BeginWorldCreation, OBS_ENTER, RA_BWC);
    cc_ticks_to(tb + 1000000u);
    probe(OBS_P_BeginWorldCreation, OBS_EXIT, RA_BWC);
    for (t = g_t + TICK; t < tb + 400000000u && !pdos_setup_shown(); t += TICK) {
        cc_tick(t);
        g_t = t;
    }
    CHECK(pdos_setup_shown() && pdos_birth_at_setup(pdos_seq_birth()) && pdos_seq_birth()->state == PDOS_TL_DONE &&
              pdos_seq_core()->scene == PDOS_CS_BIRTH && pdos_profile.square_only() == 0,
          "%s: DOS Birth's story and its post-Birth steps (R:01A8:0840..087C) ran to the hand-over with the core still "
          "in Birth (%llu us): the setup page, the option", what, (unsigned long long)(g_t - tb));
    cc_ticks_to(g_t + 500000u);
    probe(OBS_P_SetGameCursor, OBS_ENTER, RA_BSKIP);
    probe(OBS_P_DestroySequencePlayer, OBS_ENTER, RA_BEND);
    probe(OBS_P_RunNewGameSetup, OBS_ENTER, RA_SETUP);
    cc_ticks_to(g_t + 500000u);
    CHECK(pdos_setup_shown() && !pdos_seq_birth_view() && pdos_profile.square_only() == 0,
          "%s: the core's skip and Birth end after the hand-over: the setup page, the option", what);
    cc_end(what, 2, NEED(K_TITLE) | NEED(K_BIRTH) | NEED(K_BLACK) | NEED(K_SETUP), 0);
    probe(OBS_P_RunNewGameSetup, OBS_EXIT, RA_SETUP);
}

/* the title's branches and returns made in the Windows graphics (D5P (a): the title picture again): UX5, the option
 * throughout, with no switch at a branch's start or at the box's redraw */
static void test_branches(void)
{
    int bad;
    g_vis = 0;
    to_title("branches");
    title_choice(C_FAME);
    CHECK(pdos_profile.square_only() == 0, "branches: View Hall of Fame chosen, the box: the option");
    probe(OBS_P_ShowHallOfFame, OBS_ENTER, RA_HOF);
    CHECK(pdos_profile.square_only() == 0 && pdos_fame_shown() && pdos_fame_title(),
          "branches: ShowHallOfFame's entry (ra 11E0:0847, the screen drawn): the option");
    event(OBS_WND_CREATE, 40u, 0u);
    event(OBS_DLG_CREATE, 40u, 148u);
    bad = ticks_to(g_t + 2000000u, 0);
    probe(OBS_P_ShowHallOfFame, OBS_EXIT, RA_HOF);
    event(OBS_WND_DESTROY, 40u, 0u);
    bad += ticks_to(g_t + 100000u, 0);
    dialog(RA_TITLE_DLG, 21u, 139u);
    CHECK(bad == 0 && pdos_profile.square_only() == 0 && pdos_seq_title_state() == PDOS_TB_SHOWN,
          "branches: the Hall of Fame, its exit, dialog 139 again with the title picture and the box (Windows-side "
          "return): the option (UX5; D5P had the title picture square; %d ticks not)", bad);
    title_choice(C_CUSTOM);
    probe(OBS_P_CustomizeWorldDialog, OBS_ENTER, RA_CUSTOM);
    bad = ticks_to(g_t + 200000u, 0);
    dialog(RA_CUSTOM_DLG, 30u, 143u);
    CHECK(bad == 0 && pdos_profile.square_only() == 0 && pdos_custom_phase() == PDOS_CU_FADE,
          "branches: CustomizeWorldDialog's entry and dialog 143's open (the transition R:01A8:0591): the option, no "
          "switch (%d ticks not)", bad);
    bad = ticks_to(g_t + 3000000u, 0);
    event(OBS_WND_DESTROY, 30u, 0u);
    g_ax = 1u;
    probe(OBS_P_CustomizeWorldDialog, OBS_EXIT, RA_CUSTOM);
    g_ax = 0u;
    dialog(RA_TITLE_DLG, 22u, 139u);
    CHECK(bad == 0 && pdos_profile.square_only() == 0 && pdos_seq_core()->scene == PDOS_CS_TITLE,
          "branches: Customize cancelled, the box drawn again: the option (%d ticks not)", bad);
    title_choice(C_LOAD);
    probe(OBS_P_LoadGameFromFileDialog, OBS_ENTER, RA_LOAD);
    CHECK(pdos_profile.square_only() == 0 && pdos_seq_core()->scene == PDOS_CS_LOAD,
          "branches: LoadGameFromFileDialog's entry (its screens): the option");
    g_ax = 0xFFFFu;
    probe(OBS_P_LoadGameFromFileDialog, OBS_EXIT, RA_LOAD);
    g_ax = 0u;
    dialog(RA_TITLE_DLG, 23u, 139u);
    CHECK(pdos_profile.square_only() == 0, "branches: Load cancelled, the box drawn again: the option");
    /* Customize confirmed: its screen through the outro, then Birth: 4:3 over Customize's screen, square from its
     * first picture (UX5b) */
    title_choice(C_CUSTOM);
    probe(OBS_P_CustomizeWorldDialog, OBS_ENTER, RA_CUSTOM);
    dialog(RA_CUSTOM_DLG, 31u, 143u);
    event(OBS_WND_DESTROY, 31u, 0u);
    g_ax = 0u;
    probe(OBS_P_CustomizeWorldDialog, OBS_EXIT, RA_CUSTOM);
    CHECK(pdos_profile.square_only() == 0 && pdos_seq_core()->scene == PDOS_CS_CUSTOM,
          "branches: Customize OK: the option");
    probe(OBS_P_SeekSequence, OBS_ENTER, RA_OUTRO);
    CHECK(pdos_profile.square_only() == 0 && pdos_seq_core()->scene == PDOS_CS_OUTRO,
          "branches: the outro after Customize (its screen stays): the option");
    birth_probe("branches: Birth after Customize", 1);
    /* a game loaded: the fill and play follow the option */
    to_title("load");
    title_choice(C_LOAD);
    probe(OBS_P_LoadGameFromFileDialog, OBS_ENTER, RA_LOAD);
    g_ax = 0u;
    probe(OBS_P_LoadGameFromFileDialog, OBS_EXIT, RA_LOAD);
    CHECK(pdos_profile.square_only() == 0 && pdos_seq_core()->scene == PDOS_CS_LOAD,
          "load: a game read (the colour-7 fill, R:01A8:07E4): the option");
    probe(OBS_P_GR_DialogClose, OBS_ENTER, RA_LOAD_PLAY);
    CHECK(pdos_profile.square_only() == 0 && pdos_seq_core()->scene == PDOS_CS_PLAY, "load: play: the option");
    /* the reset: a new run's start-up follows the option too */
    pdos_profile.reset();
    CHECK(pdos_profile.square_only() == 0, "the reset after a branch (BOOT): the option (UX5; UX3 had it square)");
}

/* extension D5P: the returns made in the DOS graphics (the box over the branch's own screen) and from the title
 * picture with nothing drawn: UX5, the option whatever the picture behind the box; Birth square from its first
 * picture (UX5b) */
static void test_dos_returns(void)
{
    int bad;
    g_vis = 1;
    to_title("dos-returns");
    title_choice(C_FAME);
    probe(OBS_P_ShowHallOfFame, OBS_ENTER, RA_HOF);
    event(OBS_WND_CREATE, 40u, 0u);
    event(OBS_DLG_CREATE, 40u, 148u);
    probe(OBS_P_ShowHallOfFame, OBS_EXIT, RA_HOF);
    event(OBS_WND_DESTROY, 40u, 0u);
    dialog(RA_TITLE_DLG, 21u, 139u);
    bad = ticks_to(g_t + 500000u, 0);
    CHECK(bad == 0 && pdos_profile.square_only() == 0 && pdos_seq_title_state() == PDOS_TB_SHOWN,
          "dos-returns: the Hall of Fame left in the DOS graphics: the box over its screen: the option (%d ticks not)",
          bad);
    title_choice(C_LOAD);
    probe(OBS_P_LoadGameFromFileDialog, OBS_ENTER, RA_LOAD);
    g_ax = 0xFFFFu;
    probe(OBS_P_LoadGameFromFileDialog, OBS_EXIT, RA_LOAD);
    g_ax = 0u;
    dialog(RA_TITLE_DLG, 22u, 139u);
    CHECK(pdos_profile.square_only() == 0, "dos-returns: then a Load cancelled with nothing drawn: the option");
    title_choice(C_NEW);
    CHECK(pdos_profile.square_only() == 0, "dos-returns: Start a New Game chosen over the Hall of Fame: the option");
    probe(OBS_P_SeekSequence, OBS_ENTER, RA_OUTRO);
    CHECK(pdos_profile.square_only() == 0, "dos-returns: its outro: the option");
    g_t = at_s(80.0);
    birth_probe("dos-returns: Birth over the Hall of Fame's screen", 1);
    /* Load from the title picture with nothing drawn: the option (D5P and UX3 had it square) */
    to_title("dos-load");
    title_choice(C_LOAD);
    probe(OBS_P_LoadGameFromFileDialog, OBS_ENTER, RA_LOAD);
    g_ax = 0xFFFFu;
    probe(OBS_P_LoadGameFromFileDialog, OBS_EXIT, RA_LOAD);
    g_ax = 0u;
    dialog(RA_TITLE_DLG, 21u, 139u);
    CHECK(pdos_profile.square_only() == 0,
          "dos-load: cancelled with nothing drawn: the box on the title picture: the option (UX5)");
    /* Load with its screen drawn (the DOS slot screen stands in), left in the DOS graphics */
    title_choice(C_LOAD);
    probe(OBS_P_LoadGameFromFileDialog, OBS_ENTER, RA_LOAD);
    pdos_fill_rect(pdos_mn()->cur, 0, 0, 320, 200, 15u);
    g_ax = 0xFFFFu;
    probe(OBS_P_LoadGameFromFileDialog, OBS_EXIT, RA_LOAD);
    g_ax = 0u;
    dialog(RA_TITLE_DLG, 22u, 139u);
    CHECK(pdos_profile.square_only() == 0, "dos-load: the slot screen left with Escape: the box over it, the option");
    /* the same left in the Windows graphics (SL's switch to the host chooser): the title picture, the option */
    title_choice(C_LOAD);
    probe(OBS_P_LoadGameFromFileDialog, OBS_ENTER, RA_LOAD);
    pdos_fill_rect(pdos_mn()->cur, 0, 0, 320, 200, 15u);
    g_vis = 0;
    g_ax = 0xFFFFu;
    probe(OBS_P_LoadGameFromFileDialog, OBS_EXIT, RA_LOAD);
    g_ax = 0u;
    dialog(RA_TITLE_DLG, 23u, 139u);
    CHECK(pdos_profile.square_only() == 0,
          "dos-load: cancelled in the Windows graphics: the title picture: the option (UX5; D5P had it square)");
    g_vis = 1;
}

/* ---- through the present layer: 1920x1080, integer -------------------------------------------------------------- */
static uint32_t g_view[1920 * 1080];
static int g_views;                  /* VIEW shows (hh_show_fn) */

/* every show: VIEW shows counted; extension UX5b: each 320x200 show of the DOS frame checked against its content */
static void count_show(uint32_t index, const char *sha, int32_t w, int32_t h)
{
    (void)index;
    (void)sha;
    if (present_show_reason() == PRESENT_SHOW_VIEW) {
        g_views++;
    }
    if (w == PDOS_SCR_W && h == PDOS_SCR_H && present_profile_visible() == PRESENT_PROFILE_DOS) {
        cc_frame(lay_is(1) ? 1 : lay_is(0) ? 0 : -1);
    }
}

/* the player's switch of the 4:3 item (the host's hw_set_presentation -> present_set_options): at once, before any
 * tick, one VIEW show with the whole client drawn again (a sentinel in every view pixel before: none left, so no bar
 * or strip of the old layout stays), the layout `sq`, and the pointer at that layout's factors (4x4 square, 3x4 4:3;
 * scale.c present_pointer_factors_of) */
static void toggle(int four_three, int sq, const char *what)
{
    size_t i;
    uint32_t left = 0u;
    int v = g_views;
    int kx = 0;
    int ky = 0;
    for (i = 0; i < sizeof g_view / sizeof g_view[0]; i++) {
        g_view[i] = 0x00ABCDEFu;
    }
    g_opt43 = four_three;            /* before the show (count_show's content check reads it) */
    g_now = g_t;
    present_set_options(PRESENT_INTEGER, PRESENT_NEAREST, four_three ? PRESENT_ASPECT_4_3 : PRESENT_SQUARE);
    for (i = 0; i < sizeof g_view / sizeof g_view[0]; i++) {
        left += g_view[i] == 0x00ABCDEFu;
    }
    present_pointer_factors(&kx, &ky);
    CHECK(g_views == v + 1 && left == 0u && lay_is(sq) && kx == (sq ? 4 : 3) && ky == 4,
          "present: %s: the option %s at once: one VIEW show (%d), the whole client drawn (%u pixels left), %s, the "
          "pointer at %dx%d", what, four_three ? "4:3" : "square", g_views - v, (unsigned)left,
          sq ? "square 5x5 at 160,40" : "4:3 4x5 at 320,40", kx, ky);
}

/* extension UX5b: the player's switch of the graphics to profile p (a request applied at the next tick, as the chord's);
 * into the DOS graphics: one VIEW show at that tick, laid out `sq` */
static void gswitch(int p, int sq, const char *what)
{
    int v = g_views;
    CHECK(present_request_profile(p, NULL) == 0, "present: %s: the switch to %s requested", what,
          p == PRESENT_PROFILE_DOS ? "DOS" : "Windows");
    g_t += TICK;
    cc_tick(g_t);
    if (p == PRESENT_PROFILE_DOS) {
        CHECK(present_profile_visible() == PRESENT_PROFILE_DOS && g_views == v + 1 && lay_is(sq),
              "present: %s: back in the DOS graphics: one VIEW show (%d), %s", what, g_views - v,
              sq ? "square 5x5 at 160,40" : "4:3 4x5 at 320,40");
    } else {
        CHECK(present_profile_visible() == PRESENT_PROFILE_WINDOWS, "present: %s: the Windows graphics visible", what);
    }
}

static void test_present(void)
{
    int bad;
    present_reset();
    present_profile_register(PRESENT_PROFILE_DOS, &pdos_profile);   /* resets the profile */
    g_present = 1;
    g_opt43 = 1;
    g_lay_bad = 0;
    hh_show_fn = count_show;
    present_set_options(PRESENT_INTEGER, PRESENT_NEAREST, PRESENT_ASPECT_4_3);
    present_set_view(g_view, 1920, 1080);
    CHECK(present_start_profile(PRESENT_PROFILE_DOS, NULL) == 0, "present: the DOS profile visible");
    CHECK(lay_is(0), "present: the start-up's black (BOOT) at 1920x1080 under 4:3: pixel 6/5, 4x5, 1280x1000 at 320,40");
    /* the intro under 4:3 with the switches of the item: the credits, the panorama, the logo */
    g_ax = 0u;
    g_t = T_MENU;
    probe(OBS_P_RunIntroAndTitleMenu, OBS_ENTER, RA_ANY);
    g_t = T0 - 1u;
    probe(OBS_P_CreateSequencePlayer, OBS_ENTER, RA_T0);
    bad = ticks_to(at_s(10.0), 0);
    CHECK(bad == 0 && g_lay_bad == 0 && pdos_seq_intro_view(),
          "present: the intro's black and credits to 10 s: 4:3 at every tick (%d, %d ticks not)", bad, g_lay_bad);
    toggle(0, 1, "the credits");
    g_lay_bad = 0;
    bad = ticks_to(at_s(12.0), 0);
    CHECK(bad == 0 && g_lay_bad == 0, "present: the credits under the square option: square at every tick (%d)",
          g_lay_bad);
    toggle(1, 0, "the credits");
    g_lay_bad = 0;
    bad = ticks_to(at_s(40.0), 0);
    CHECK(bad == 0 && g_lay_bad == 0, "present: to the panorama (40 s): 4:3 at every tick (%d)", g_lay_bad);
    toggle(0, 1, "the panorama");
    toggle(1, 0, "the panorama");
    g_lay_bad = 0;
    bad = ticks_to(at_s(60.0), 0);
    CHECK(bad == 0 && g_lay_bad == 0, "present: to the logo (60 s): 4:3 at every tick (%d)", g_lay_bad);
    toggle(0, 1, "the logo");
    toggle(1, 0, "the logo");
    g_lay_bad = 0;
    bad = ticks_to(at_s(75.0), 0);
    CHECK(bad == 0 && g_lay_bad == 0 && pdos_seq_title_state() == PDOS_TB_SHOWN,
          "present: the title reveal and the title box: 4:3 at every tick (%d)", g_lay_bad);
    dialog(RA_TITLE_DLG, 20u, 139u);
    (void)ticks_to(g_t + TICK, 0);
    CHECK(lay_is(0), "present: the title box (dialog 139 open) at 1920x1080 under 4:3: 4x5 at 320,40 (UX3 had 5x5)");
    toggle(0, 1, "the title box");
    toggle(1, 0, "the title box");
    /* the Hall of Fame and the box drawn again over it: 4:3, no switch */
    title_choice(C_FAME);
    probe(OBS_P_ShowHallOfFame, OBS_ENTER, RA_HOF);
    g_lay_bad = 0;
    (void)ticks_to(g_t + TICK, 0);
    probe(OBS_P_ShowHallOfFame, OBS_EXIT, RA_HOF);
    (void)ticks_to(g_t + TICK, 0);
    dialog(RA_TITLE_DLG, 21u, 139u);
    {
        int v = g_views;
        (void)ticks_to(g_t + 3u * TICK, 0);
        CHECK(g_lay_bad == 0 && lay_is(0) && g_views == v,
              "present: the Hall of Fame and the box drawn again over it: 4:3 throughout, no VIEW show (%d, %d)",
              g_lay_bad, g_views - v);
    }
    /* Start a New Game: the outro 4:3; extension UX5b: Birth's start and the fade of the title 4:3, square under the 4:3
     * option from the tick of Birth's first picture, the setup page 4:3 again; every 320x200 show fits its content */
    title_choice(C_NEW);
    g_lay_bad = 0;
    {
        uint64_t tb = g_t + 5000000u;
        uint64_t t;
        int v;
        probe(OBS_P_SeekSequence, OBS_ENTER, RA_OUTRO);
        (void)ticks_to(tb - 1u, 0);
        CHECK(g_lay_bad == 0 && lay_is(0), "present: the outro: 4:3 (%d)", g_lay_bad);
        g_t = tb - 1u;
        cc_begin();
        probe(OBS_P_SeekSequence, OBS_ENTER, RA_BIRTH);
        v = g_views;
        cc_ticks_to(g_t + TICK);
        CHECK(lay_is(0) && g_views == v && g_lay_bad == 0 && g_cc.pics == 0,
              "present: DOS Birth's start under 4:3: the title still 4:3 at the next tick, no VIEW show (UX5b; UX5 made it "
              "square here; %d)", g_views - v);
        probe(OBS_P_BeginWorldCreation, OBS_ENTER, RA_BWC);
        cc_ticks_to(g_t + 300000u);
        CHECK(g_cc.pics == 0 && lay_is(0) && g_lay_bad == 0 && g_cc.n[K_TITLE] > 0,
              "present: 0.3 s into Birth, the title fading (O7:1A39), no picture yet: 4:3 (%d title shows)",
              g_cc.n[K_TITLE]);
        toggle(0, 1, "Birth's fade of the title");
        toggle(1, 0, "Birth's fade of the title");
        gswitch(PRESENT_PROFILE_WINDOWS, 0, "Birth's fade of the title");
        cc_ticks_to(g_t + 100000u);
        gswitch(PRESENT_PROFILE_DOS, 0, "Birth's fade of the title");
        /* to the first picture: square at its tick, one VIEW show (the relayout) */
        v = g_views;
        for (t = g_t + TICK; g_cc.pics == 0 && t < g_t + 2000000u; t += TICK) {
            if (g_views != v) {
                break;                              /* a VIEW show before the picture: reported below */
            }
            cc_tick(t);
        }
        g_t = t - TICK;
        CHECK(g_cc.pics == 1 && lay_is(1) && g_views == v + 1 && g_cc.sq_us == g_t && g_cc.pic_us <= g_t &&
                  g_t - g_cc.pic_us < TICK && (g_cc.sq_kind == K_BLACK || g_cc.sq_kind == K_BIRTH),
              "present: square 5x5 at 160,40 from the first tick at or after Birth's first picture (O7:1A59 at %llu us, "
              "the tick at %llu us, the first square show at %llu us), one VIEW show (%d), on a %s frame",
              (unsigned long long)g_cc.pic_us, (unsigned long long)g_t, (unsigned long long)g_cc.sq_us, g_views - v,
              K_NAME[g_cc.sq_kind]);
        cc_ticks_to(g_t + 1000000u);
        toggle(0, 1, "Birth");
        toggle(1, 1, "Birth (square_only)");
        gswitch(PRESENT_PROFILE_WINDOWS, 1, "Birth");
        gswitch(PRESENT_PROFILE_DOS, 1, "Birth");
        probe(OBS_P_BeginWorldCreation, OBS_EXIT, RA_BWC);
        CHECK(g_lay_bad == 0, "present: Birth: square at every tick under either option (%d)", g_lay_bad);
        cc_ticks_to(tb + 20000000u);
        probe(OBS_P_SetGameCursor, OBS_ENTER, RA_BSKIP);
        cc_ticks_to(g_t + 300000u);
        probe(OBS_P_DestroySequencePlayer, OBS_ENTER, RA_BEND);
        g_t += 20000u;
        probe(OBS_P_RunNewGameSetup, OBS_ENTER, RA_SETUP);
        cc_ticks_to(g_t + 200000u);
        CHECK(!pdos_setup_shown() && lay_is(1), "present: Birth's end fade (R:01A8:0840): square");
        /* a switch of the graphics across the hand-over: the setup page 4:3 when the DOS graphics come back */
        gswitch(PRESENT_PROFILE_WINDOWS, 1, "the hand-over");
        cc_ticks_to(g_t + 600000u);
        gswitch(PRESENT_PROFILE_DOS, 0, "the hand-over");
        CHECK(pdos_setup_shown(), "present: the hand-over came while the Windows graphics were shown: the setup page");
        cc_ticks_to(g_t + 300000u);
        CHECK(g_lay_bad == 0 && pdos_setup_shown() && lay_is(0),
              "present: the end fade square, the setup page 4:3 again (4x5 at 320,40; %d ticks not)", g_lay_bad);
        cc_end("present", g_cc.changes, NEED(K_TITLE) | NEED(K_BIRTH) | NEED(K_BLACK) | NEED(K_SETUP), 0);
    }
    /* the square option: every screen square, from the start-up */
    present_reset();
    present_profile_register(PRESENT_PROFILE_DOS, &pdos_profile);
    g_opt43 = 0;
    g_lay_bad = 0;
    present_set_options(PRESENT_INTEGER, PRESENT_NEAREST, PRESENT_SQUARE);
    present_set_view(g_view, 1920, 1080);
    CHECK(present_start_profile(PRESENT_PROFILE_DOS, NULL) == 0 && lay_is(1),
          "present: the square option: the start-up square");
    to_title("present-square");
    title_choice(C_FAME);
    probe(OBS_P_ShowHallOfFame, OBS_ENTER, RA_HOF);
    (void)ticks_to(g_t + TICK, 0);
    CHECK(g_lay_bad == 0 && lay_is(1),
          "present: the square option: the intro, the title box and the Hall of Fame square at every tick (%d)",
          g_lay_bad);
    /* extension UX5b: and Birth (the title's fade, the pictures, the setup page) square throughout: no change */
    probe(OBS_P_ShowHallOfFame, OBS_EXIT, RA_HOF);
    dialog(RA_TITLE_DLG, 21u, 139u);
    title_choice(C_NEW);
    probe(OBS_P_SeekSequence, OBS_ENTER, RA_OUTRO);
    (void)ticks_to(g_t + 1000000u, 1);
    {
        uint64_t tb = g_t + 1u;
        cc_begin();
        probe(OBS_P_SeekSequence, OBS_ENTER, RA_BIRTH);
        probe(OBS_P_BeginWorldCreation, OBS_ENTER, RA_BWC);
        cc_ticks_to(tb + 1700000u);
        probe(OBS_P_BeginWorldCreation, OBS_EXIT, RA_BWC);
        cc_ticks_to(tb + 5000000u);
        probe(OBS_P_SetGameCursor, OBS_ENTER, RA_BSKIP);
        probe(OBS_P_DestroySequencePlayer, OBS_ENTER, RA_BEND);
        probe(OBS_P_RunNewGameSetup, OBS_ENTER, RA_SETUP);
        cc_ticks_to(g_t + 1000000u);
        CHECK(g_lay_bad == 0 && pdos_setup_shown() && lay_is(1),
              "present: the square option: Birth and the setup page square at every tick (%d)", g_lay_bad);
        cc_end("present: the square option", 0, NEED(K_TITLE) | NEED(K_BIRTH) | NEED(K_SETUP), 0);
    }
    hh_show_fn = NULL;
    g_present = 0;
    g_opt43 = 1;
    present_reset();
}

int main(int argc, char **argv)
{
    char dos[1100];
    char full[1100];
    if (argc < 3) {
        printf("usage: test_pdos_aspect <gamedata> <outdir>\n");
        return 2;
    }
    snprintf(dos, sizeof dos, "%s\\..\\dosdata", argv[1]);
    if (_fullpath(full, dos, sizeof full) != NULL) {
        snprintf(dos, sizeof dos, "%s", full);
    }
    if (hh_set_dos_source(dos) != 0 || pdos_assets_open() != PDOS_OK) {
        CHECK(0, "the DOS copy %s does not open: %s", dos, pdos_assets_message());
        return pdos_check_finish("test_pdos_aspect");
    }
    {
        PdosSeqQ q;
        q.ret_ax = q_ax;
        q.menu_sel = q_sel;
        pdos_seq_set_query(&q);
    }
    pdos_custom_set_query(q_custom);
    pdos_fame_set_query(q_fame);
    pdos_fame_set_slot_query(q_fame_slot);
    pdos_seq_set_vis_query(q_vis);   /* extension D5P */
    pdos_seq_set_log(cc_log, NULL);  /* extension UX5b: Birth's show_picture steps */
    g_vis = 1;
    test_new_game();
    test_earth();
    test_own_end();
    test_branches();
    test_dos_returns();
    pdos_seq_set_vis_query(NULL);    /* test_present: the present layer's own visible profile (DOS) */
    test_present();
    pdos_seq_set_log(NULL, NULL);
    pdos_fame_set_slot_query(NULL);
    pdos_fame_set_query(NULL);
    pdos_custom_set_query(NULL);
    pdos_seq_set_query(NULL);
    pdos_profile.reset();
    pdos_assets_close();
    (void)hh_set_dos_source(NULL);
    return pdos_check_finish("test_pdos_aspect");
}
