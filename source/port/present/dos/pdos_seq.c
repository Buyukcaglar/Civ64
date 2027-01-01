/*
 * pdos_seq.c - the DOS profile's scene sequencer (pdos_seq.h; extensions D4b2b1, D4b2b2, D4b3 (Birth);
 * design docs/verify/ext-d1-draft-C.md C.11, C.8).  Reads ObsProbe / ObsEvent by value and the emulation
 * through w16q_* only (the MenuZ result and the movie dialog's handle, under CIV_OBSERVER); writes presentation
 * memory only (the timelines on pdos_mn(), the scene rows' ready flags).  Portable C.
 */
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "host.h"
#include "observe.h"
#include "pdos_adapt.h"
#include "pdos_assets.h"
#include "pdos_birth.h"
#include "pdos_common.h"
#include "pdos_compose.h"
#include "pdos_draw.h"
#include "pdos_ega.h"                    /* OPT-GFX-EGA-03: the title picture's rows */
#include "pdos_fx.h"                     /* extension D7a: the return's steps */
#include "pdos_intro.h"
#include "pdos_pal.h"                    /* extension D5P: the title picture's DAC */
#include "pdos_pend.h"
#include "pdos_scene.h"
#include "pdos_scn_custom.h"
#include "pdos_scn_fame.h"
#include "pdos_scn_report.h"            /* extension D7a: the report's steps */
#include "pdos_scn_leader.h"            /* extension D7k: the leader screen's steps */
#include "pdos_scn_news.h"              /* extension D7i: the newspaper's, the discovery's, the quiz's steps */
#include "pdos_scn_palace.h"            /* extension D7j: the palace's steps */
#include "pdos_scn_city.h"              /* extension D7d: the city screen's steps */
#include "pdos_scn_cityview.h"          /* extension D7e: the city view's steps */
#include "pdos_scn_space.h"             /* extension D7l: the spaceship screen's steps */
#include "pdos_scn_pedia.h"             /* extension D7h: the Civilopedia's steps */
#include "pdos_scn_setup.h"
#include "pdos_seq.h"
#include "pdos_ui.h"
#include "w16_obs.h"

/* the DOS-PROFILE.md scene rows the intro shows on (rows of pdos_scene_tab.c) */
#define ROW_INTRO 1u                 /* the intro sequence: RunIntroAndTitleMenu 11E0:0000 */
#define ROW_TITLE 2u                 /* the title menu: dialog 139 over 148 (GR_DialogOpen ra 11E0:06C5) */
#define ROW_MOVIE 25u                /* dialog 148, the picture dialog: the intro movie's window (GR_DialogOpen
                                        ra 11E0:0044), bound to it and on the stack above row 1 from 11E0:003F */
/* the rows of the Birth view (D4b3) */
#define ROW_NEW_GAME 3u              /* Start a New Game: BeginWorldCreation ra 11E0:01B2, above row 9 */
#define ROW_EARTH 5u                 /* Play on EARTH: GenerateWorldMap ra 1108:0216, above row 9 */
#define ROW_BIRTH 9u                 /* the Birth sequence: SeekSequence ra 11E0:01AA .. DestroySequencePlayer
                                        ra 11E0:01E8 */
#define ROW_SETUP 21u                /* dialog 144, the setup pages (GR_DialogOpen ra 10E8:0067) */
/* DGROUP:D76A, EARTH (O7:003A): the title choice 2, Play on EARTH, for the core's MenuZ as for DGROUP:6B32
 * (R:01A8:04F6: cmp ax, 2 -> R:01A8:0795 -> O7:0012) */
#define TITLE_EARTH 2

/* ---- the call-site rows of C.11.2 that D4b2b1 uses (keys: OBS_P_* rows; ra: the full return address,
 * the instruction after the call; each pair is a row of OBS_CALLSITES[], resolved at reset) ---------- */
enum {
    SR_MOVIE_DLG = 0,                /* GR_DialogOpen exit: dialog 148, movie_wnd */
    SR_INTRO_T0,                     /* CreateSequencePlayer entry: INTRO, the intro's t0 (C.6.1) */
    SR_SKIP_INTRO,                   /* SetGameCursor entry: the core's intro skip (C.6.4 source 1) */
    SR_TITLE,                        /* GR_DialogOpen exit: dialog 139, TITLE */
    SR_MENUZ_TITLE,                  /* MenuZ: the title menu; its exit's AX is the choice */
    SR_MENUZ_SETUP,                  /* MenuZ: the setup pages (C.11.4) */
    SR_LOAD,                         /* LoadGameFromFileDialog */
    SR_CUSTOM,                       /* CustomizeWorldDialog (RV2-2) */
    SR_HOF,                          /* ShowHallOfFame */
    SR_OUTRO,                        /* SeekSequence entry (100000): OUTRO */
    SR_MOVIE_GONE,                   /* DestroySequencePlayer entry: the intro movie gone */
    SR_BIRTH,                        /* SeekSequence entry (1000): BIRTH, Birth's t0 */
    SR_BIRTH_END,                    /* DestroySequencePlayer entry: Birth ends */
    SR_SETUP,                        /* RunNewGameSetup (RV2-2): SETUP, its exit PLAY */
    SR_LOAD_PLAY,                    /* GR_DialogClose entry: the Load path ends in PLAY */
    SR_MZ_READY,                     /* IsKeyPending entry from MenuZ's input loop: mz_ready, mz_sel (D4b2b2) */
    SR_SKIP_BIRTH,                   /* SetGameCursor entry: the core's Birth skip (C.8.4; D4b3) */
    /* extension D5a (C.11.2's rows that D4 left) */
    SR_CUSTOM_DLG,                   /* GR_DialogOpen exit: dialog 143, Customize World (the fade's start, D5e) */
    SR_SETUP_DLG,                    /* GR_DialogOpen exit: dialog 144, the setup pages */
    SR_INIT_DLG,                     /* GR_DialogOpen exit: dialog 151, the introduction text */
    SR_TEXT,                         /* RunTextInputDialog entry, exit: the name pages (setup steps 3, 4) */
    SR_HOF_END,                      /* extension D5f: ShowHallOfFame at the end of a game (row 105) */
    SR_COUNT
};

typedef struct SeqRow {
    uint16_t key;
    uint32_t ra;
} SeqRow;

static const SeqRow g_rows[SR_COUNT] = {
    {OBS_P_GR_DialogOpen, 0x11E00044u},             /* call at 11E0:003F */
    {OBS_P_CreateSequencePlayer, 0x11E000A5u},      /* call at 11E0:00A0 */
    {OBS_P_SetGameCursor, 0x11E008D7u},             /* call at 11E0:08D2, after 11E0:08C8 set the skip flag */
    {OBS_P_GR_DialogOpen, 0x11E006C5u},             /* call at 11E0:06C0 */
    {OBS_P_MenuZ, 0x11E00729u},                     /* call at 11E0:0724 */
    {OBS_P_MenuZ, 0x10E80528u},                     /* call at 10E8:0523 */
    {OBS_P_LoadGameFromFileDialog, 0x11E00807u},    /* call at 11E0:0802 */
    {OBS_P_CustomizeWorldDialog, 0x11E00826u},      /* call at 11E0:0821 */
    {OBS_P_ShowHallOfFame, 0x11E00847u},            /* call at 11E0:0842 */
    {OBS_P_SeekSequence, 0x11E00889u},              /* call at 11E0:0884 */
    {OBS_P_DestroySequencePlayer, 0x11E00114u},     /* call at 11E0:010F */
    {OBS_P_SeekSequence, 0x11E001AAu},              /* call at 11E0:01A5 */
    {OBS_P_DestroySequencePlayer, 0x11E001E8u},     /* call at 11E0:01E3 */
    {OBS_P_RunNewGameSetup, 0x11E0020Au},           /* call at 11E0:0205 */
    {OBS_P_GR_DialogClose, 0x11E00217u},            /* call at 11E0:0212 */
    {OBS_P_IsKeyPending, 0x12200AA5u},              /* call at 1220:0AA0, after FlushInputEvents at 1220:0248 */
    {OBS_P_SetGameCursor, 0x11E0094Eu},             /* call at 11E0:0949, argument 132 (C.8.1) */
    /* extension D5a */
    {OBS_P_GR_DialogOpen, 0x11080290u},             /* call at 1108:028B (CustomizeWorldDialog; WI 10.7) */
    {OBS_P_GR_DialogOpen, 0x10E80067u},             /* call at 10E8:0062 (RunNewGameSetup) */
    {OBS_P_GR_DialogOpen, 0x10E810BEu},             /* call at 10E8:10B9 (RunNewGameSetup's intro screen) */
    {OBS_P_RunTextInputDialog, 0x10E8056Fu},        /* call at 10E8:056A (setup steps 3, 4) */
    {OBS_P_ShowHallOfFame, 0x108006E5u},            /* call at 1080:06E2 (extension D5f; its argument the slot) */
};

/* ---- extension D5a: the setup and the title branches (pdos_seq.h) ---------------------------------------- */
#define DLG_MOVIE 148u               /* the templates of C.11.2's dialogs (OBS_DLG_CREATE's tmpl) */
#define DLG_CUSTOM 143u
#define DLG_SETUP 144u
#define DLG_INIT 151u
#define ID_GOBACK 102u               /* dialog 144's Go Back (claude/src seg030_10E8 RunNewGameSetup header: OK 101,
                                        Go Back 102, text 103, option template 104); MenuZ's "Help" */
#define ID_MZ_STATIC 400u            /* MenuZ's title placeholder 'RanDomStatic' (1220:0156 header, step 6) */
#define ID_MZ_ITEM0 500u             /* its radios 500 + i (CreateWindow at 1220:09B0) */
#define ID_MZ_ITEMN 520u
#define ID_EDIT 450u                 /* RunTextInputDialog's EDIT (1220:16FD header) */
#define WS_DISABLED_ 0x08000000u     /* the window style bit (a control created disabled) */
#define SETUP_ITEMS_MAX 5            /* steps 0 and 1 have five items (10E8:01C9, 10E8:0280's menu); step 2 more */
#define GOBACK_MAX 8                 /* Go Back controls tracked at once (one per open dialog that has one) */
#define ROW_FAME 7u                  /* extension D5f: View Hall of Fame (the title's ShowHallOfFame) */
#define ROW_FAME_END 105u            /* ShowHallOfFame at the end of a game */
#define LOAD_FILL 7                  /* R:01A8:07D0: R:0000:0BFA(0, 0, 320, 200, 7) after a Load (SCENES 7.2) */

typedef struct GoBack {
    uint16_t hwnd, parent;
    uint8_t enabled;
} GoBack;

typedef struct SeqD5 {
    uint16_t dlg_hwnd, dlg_tmpl;     /* the dialog created since the last GR_DialogOpen entry, 0: none */
    uint8_t mz_polled;               /* the MenuZ entered last had its first key poll (its step identified) */
    uint8_t last_setup;              /* the last setup dialog to return: 0 none, 1 a setup MenuZ, 2 RunTextInputDialog */
    GoBack gb[GOBACK_MAX];
    int ngb;
    uint8_t movie_opening;           /* extension D5f: inside the movie dialog's GR_DialogOpen (ra 11E0:0044) */
    uint8_t load_fill;               /* extension D5f: SCENES 7.2's fill drawn after a Load (the pointer hidden) */
} SeqD5;
static SeqD5 g_d5;
/* ---- end of extension D5a (declarations) ---------------------------------------------------------------- */

/* ---- the title menu R:01A8:0486 (C.7; extension D4b2b2) ------------------------------------------------ */
#define TITLE_X 100                  /* R:01A8:04A8: mov ax, 64h (R:0238:0008's x) */
#define TITLE_Y 140                  /* R:01A8:04A4: mov ax, 8Ch (its y: even, so the box is framed) */
#define TITLE_Y_P98 120              /* OPT-GFX-PC98-03: the PC-98's OVL07 2510..251C: menu(35D1h, C8h, F0h), PC-98
                                        pixels (200, 240) over its LOGO.PIC (docs/pc98-graphics-record.md 4.3) */
#define TITLE_LINES 16
#define TITLE_TEXT 192
/* Extension D5P (c): no added Quit row.  The DOS title box has the five items of TITLE_MENU only (SCENES 6;
 * R:01A8:0494..04B5 draws DGROUP:1AE2 and nothing else), as the user's direction of 2026-10-16 requires (no row
 * the DOS game lacks); the core's sixth item, Quit, has no DOS row and no DOS key (R:1D05:0031's keys; DOS's -1
 * draws the box again, R:01A8:04BB..04C0) and is a Windows-only choice. */
/* g_menuSelection 12B0:009C (claude/docs/globals.md): the index of the checked MenuZ item (radio id -
 * 500), read at MenuZ's key poll (C.7.2's "core's selection") */
#define VA_MENU_SELECTION 0x12B0009Cu
#define MENU_ITEMS_MAX 21            /* ids 500..520 (C.11.1) */

typedef struct TitleBox {
    uint8_t state;                   /* PDOS_TB_* */
    uint8_t handled;                 /* the intro's hand-over was seen */
    int8_t view_row;                 /* the view's own row (C.7.2, T4): 0 at first */
    uint8_t pre_void;                /* D4cF (R1): the shortcut's translation was cancelled before the
                                        hand-over: no hold (DGROUP:6B32 taken as -1) */
    PdosMenuBox box;
    int nlines;
    const uint8_t *line[TITLE_LINES];
    uint8_t text[TITLE_TEXT];
} TitleBox;

static int16_t g_site[SR_COUNT];     /* the OBS_CALLSITES row, -1: compare the full return address */
static uint8_t g_ok[SR_COUNT];       /* 0: unresolved (a configuration error), never matches */
static int g_config_errors;

static PdosCore g_core;
static PdosTlSession g_ses;          /* the DOS run's session (fade colours, M4) */
static PdosTl g_intro;               /* the intro timeline (C.6) on pdos_mn() */
static PdosIntroCtx g_intro_ctx;     /* its logo sprite (about 25 KB) */
static uint8_t g_view;               /* the intro view: scene rows 1 and 2 ready */
static PdosLogFn g_log;
static void *g_log_ctx;
static TitleBox g_tb;
static uint64_t g_ho_us;             /* the intro's hand-over: its `title` step's instant and frame */
static uint32_t g_ho_frame;
static PdosSeqQ g_q;                 /* the emulation reads (tests replace them) */
static int (*g_bs_q)(void);          /* extension BS4: the Birth synchronisation's query (tests replace it) */
static int g_q_set;
static PdosTl g_birth;               /* DOS Birth (C.8) on pdos_mn() (D4b3) */
static PdosTl g_post;                /* the post-Birth transition after an abandoned Birth (C.8.8) */
static PdosBirthCtx g_bctx;          /* DGROUP:67FC and D76A as the core decides them (C.8.1) */
static uint8_t g_bview;              /* the Birth view: its scene rows ready */
static uint8_t g_handed;             /* extension D5c: this Birth's hand-over R:01A8:087C given to pdos_scn_setup */

/* a frame watch (the harness's model goldens, C-9): the intro's, and Birth's (D4b3) */
#define WATCH_MAX 16
typedef struct Watch {
    uint32_t f[WATCH_MAX];           /* ascending */
    int n;
    int next;
    PdosWatchFn fn;
    void *ctx;
} Watch;
static Watch g_watch;
static Watch g_bwatch;

/* the Birth auto-continue (extension D4b4; pdos_seq.h): the setting and hook kept across resets, the rest
 * per Birth */
typedef struct AutoCont {
    uint8_t on;                      /* the setting */
    uint8_t done;                    /* produced in this Birth, or left to the player's own press */
    uint8_t core_out;                /* the core's Birth skip or Birth end seen: it leaves Birth by itself */
    uint32_t presses;                /* the filter's key and left-button presses since the last reset */
    uint32_t presses0;               /* `presses` at Birth's start */
    uint32_t count;                  /* produced since the last reset */
    PdosAutoFn fn;
    void *ctx;
} AutoCont;
static AutoCont g_ac;
/* the player's skip key it gives (pdos_seq.h): VK_ESCAPE, scan code 01h, the host's character 1Bh */
#define AC_VK 0x1Bu
#define AC_SCAN 0x01u
#define AC_CH 0x801Bu

/* ---- extension UX5 (the user's direction of 2026-10-16 about 19:39; pdos_seq.h pdos_seq_square_scene) ----
 * UX3's g_ux3_branch (1 from a title branch's start until the title box was drawn again: the span in which the title's
 * branches followed the 4:3 option while the intro and the title box kept square pixels) is gone: under the option
 * only DOS Birth keeps square pixels, so no title-side state decides the shape. */

/* ---- extension D5P (begin; the user's reports of 2026-10-16 about 13:45 and 13:56; pdos_seq.h) ----
 * (a) the title picture: page 0 and the DAC at the intro's hand-over, the screen R:01A8:0486 draws its box over
 *     (O2's program leaves the logo on black: O2:0B65, O2:0B7B, O2:0BAB); a return to the title menu made in the
 *     Windows graphics draws the box over it again, not over the branch's screen;
 * (b) the picture behind the box: the title picture (or the intro's screen), or a branch's screen (a DOS-side return
 *     after the branch drew on page 0), logged as the step title_shape; D5P made the box's shape follow it (square,
 *     4:3); extension UX5: the shape is the 4:3 option's whatever the picture (pdos_seq_square_scene) */
#define TITLE_CUSTOM 3               /* R:01A8:04FE: cmp ax, 3 -> R:01A8:0591 (Customize World) */
#define TITLE_FONT 1                 /* O2:0BBE..0BC2: the screen port's font when O2's program returns to the title */
static uint8_t g_tp_px[PDOS_SCR_W * PDOS_SCR_H];
static PdosDac g_tp_dac;
static uint8_t g_tp_valid;           /* the hand-over was reached in this intro: g_tp_px, g_tp_dac hold it */
static uint8_t g_tb_on_title = 1u;   /* (b): the box sits on the title picture or the intro's screen (title_shape 1),
                                        0: on a branch's screen */
static uint32_t g_branch_gen;        /* (b): page 0's gen when the core made its title choice */
/* unit MACB1 (the user's report of 2026-10-22: the first Trade Advisor portrait after a load wrongly coloured): the
 * core's last title choice, kept through its branch (g_core.title_choice goes back to -1 there), as DGROUP:6B32 is when
 * R:01A8:014D reads it at the start of play; -1 before any */
static int8_t g_title_last = -1;
static int (*g_vis_q)(void);         /* tests: the DOS profile visible (NULL: pdos_profile_visible) */
/* ---- extension D5P (end) ---- */

/* ---- helpers ---------------------------------------------------------------------------------------- */
static int match(int row, const ObsProbe *p)
{
    if (p->id != g_rows[row].key || !g_ok[row]) {
        return 0;
    }
    if (g_site[row] >= 0) {
        return p->site == g_site[row];
    }
    return p->ra == g_rows[row].ra;
}

static void title_check(void);
static void birth_check(void);
static void setup_check(uint64_t t_us, int core_point);

/* every timeline to t: the intro (and the title box at its hand-over: R:01A8:0008 calls R:01A8:0486 at the
 * same instant), Birth, the post-Birth timeline, then the Birth view's end */
static void run_to(uint64_t t_us)
{
    pdos_tl_run(&g_intro, t_us);
    title_check();
    pdos_tl_run(&g_birth, t_us);
    pdos_tl_run(&g_post, t_us);
    pdos_custom_run(t_us);                          /* extension D5e: the Customize transition, then its first box */
    setup_check(t_us, 0);                           /* extension D5c: the hand-over's page before the view's end */
    birth_check();
}

/* the watch's next instant when it is <= t_us (its timeline started), else 0 */
static int watch_due(const Watch *w, const PdosTl *tl, uint64_t t_us, uint64_t *tw)
{
    if (w->fn == NULL || w->next >= w->n || tl->state == PDOS_TL_IDLE) {
        return 0;
    }
    *tw = pdos_frame_us(&tl->grid, w->f[w->next]);
    return *tw <= t_us;
}

/* C.5.3: every live timeline reaches t before anything at t is applied (an older time is ignored); the
 * frame watches see each of their instants on the way, the earliest first */
static void run_all(uint64_t t_us)
{
    for (;;) {
        uint64_t ti = 0u;
        uint64_t tb = 0u;
        int wi = watch_due(&g_watch, &g_intro, t_us, &ti);
        int wb = watch_due(&g_bwatch, &g_birth, t_us, &tb);
        Watch *w;
        uint64_t tw;
        if (!wi && !wb) {
            break;
        }
        if (wi && (!wb || ti <= tb)) {
            w = &g_watch;
            tw = ti;
        } else {
            w = &g_bwatch;
            tw = tb;
        }
        run_to(tw);
        w->fn(w->ctx, w->f[w->next], tw);
        w->next++;
    }
    run_to(t_us);
}

static void set_scene(uint8_t s, uint64_t t_us)
{
    g_core.scene = s;
    g_core.t_scene_us = t_us;
}

/* the ready N rows: 1, 25 and 2 while the intro view is on; those and 9, 3, 5 and 21 while the Birth
 * view is on (Birth's row 9 with the world creation's 3 or 5 above it; after the core's Birth end the
 * rows below it and the setup dialog's 21, while the post-Birth steps show); extension D5c: the same while
 * the setup view is shown (pdos_setup_shown: the page from the hand-over until the core's play) */
static void rows_apply(void)
{
    static const uint16_t rows[7] = {ROW_INTRO, ROW_MOVIE, ROW_TITLE, ROW_BIRTH, ROW_NEW_GAME, ROW_EARTH,
                                     ROW_SETUP};
    int i;
    for (i = 0; i < 7; i++) {
        pdos_scene_set_ready(rows[i], (i < 3 && g_view) || g_bview || pdos_setup_shown() ||
                                          (rows[i] == ROW_MOVIE && pdos_fame_shown()));
    }
    /* extension D5f: the Hall of Fame's rows (and its dialog 148, row 25 above them) while its screen shows */
    pdos_scene_set_ready(ROW_FAME, pdos_fame_title());
    pdos_scene_set_ready(ROW_FAME_END, pdos_fame_shown() && !pdos_fame_title());
}

/* the intro view on or off */
static void set_view(int on)
{
    if ((on != 0) == (g_view != 0)) {
        return;
    }
    g_view = (uint8_t)(on != 0);
    rows_apply();
    if (g_view) {
        pdos_compose_note_n_drawn();
    }
}

/* the Birth view on or off (D4b3) */
static void set_bview(int on)
{
    if ((on != 0) == (g_bview != 0)) {
        return;
    }
    g_bview = (uint8_t)(on != 0);
    rows_apply();
    if (g_bview) {
        pdos_compose_note_n_drawn();
    }
}

/* DOS Birth runs before its post-Birth steps (the O7:05A0 loop not left) */
static int birth_story(void)
{
    return pdos_tl_running(&g_birth) && !pdos_birth_in_post(&g_birth);
}

/* C.11.6: an unexpected core order: the running DOS sequence is abandoned and the core-driven scene
 * draws (the A frame) */
static void unexpected(uint64_t t_us)
{
    pdos_diag_note(PDOS_DIAG_SEQ);
    pdos_tl_abandon(&g_intro, t_us);
    pdos_intro_settle(&g_intro);                    /* OPT-GFX-EGA-03 */
    pdos_tl_abandon(&g_birth, t_us);
    pdos_tl_abandon(&g_post, t_us);
    pdos_setup_abandon();                           /* extension D5c: the setup view ends too */
    pdos_custom_abandon(t_us);                      /* extension D5e: and the Customize view */
    pdos_fame_close(t_us);                          /* extension D5f: and the Hall of Fame's */
    set_view(0);
    set_bview(0);
    rows_apply();
}

/* the intro's step log: the hand-over's instant is kept for the title box, then the sink's */
static void seq_log(void *ctx, const PdosLogStep *s)
{
    (void)ctx;
    if (s->seq == PDOS_SEQ_INTRO && strcmp(s->op, "title") == 0) {
        g_ho_us = s->us;                            /* R:01A8:0486 follows at this instant */
        g_ho_frame = s->frame;
    }
    if (g_log != NULL) {
        g_log(g_log_ctx, s);
    }
}

static void title_reset(void)
{
    memset(&g_tb, 0, sizeof g_tb);
    g_tb.state = PDOS_TB_NONE;
    g_ho_us = 0u;
    g_ho_frame = 0u;
    g_tp_valid = 0u;                                /* extension D5P: no title picture yet in this intro */
    g_tb_on_title = 1u;
    g_branch_gen = 0u;
}

/* C.6.1 (T1) */
static void intro_start(uint64_t t0_us)
{
    if (pdos_tl_running(&g_intro)) {
        pdos_diag_note(PDOS_DIAG_SEQ);              /* C.11.6: a second start while the intro runs */
    }
    pdos_tl_abandon(&g_intro, t0_us);               /* a done timeline keeps cycling: stop it first */
    pdos_intro_bind(&g_intro, pdos_mn(), &g_ses, &g_intro_ctx);
    pdos_tl_set_log(&g_intro, seq_log, NULL);
    title_reset();
    g_watch.next = 0;
    pdos_intro_start(&g_intro, t0_us);
    set_view(1);
}

/* C.6.6: the core left the title or started Birth: abandon with finish (only the dissolve is a tail) */
static void intro_finish(uint64_t t_us)
{
    pdos_tl_finish(&g_intro, t_us);                 /* nothing for an idle or abandoned timeline */
    pdos_intro_settle(&g_intro);                    /* OPT-GFX-EGA-03: on EGA, page 0 shown and drawn on */
}

/* the core's next scene after the title or Birth (the setup, play): the intro view ends; the Birth view
 * ends once the post-Birth steps are done (birth_check) */
static void next_scene(uint64_t t_us)
{
    if (pdos_tl_running(&g_intro) || birth_story()) {
        unexpected(t_us);                           /* only Birth's start finishes a running intro; only the
                                                       core's Birth end leaves DOS Birth's story */
    }
    set_view(0);
    birth_check();
}

/* ---- DOS Birth (C.8; extension D4b3) ------------------------------------------------------------------ */
/* C.8.1 (T1): Birth's t0 is the core's SeekSequence probe; DGROUP:67FC = 0 (O7:0034), D76A = EARTH */
static void birth_start(uint64_t t0_us)
{
    if (pdos_tl_running(&g_birth) || pdos_tl_running(&g_post)) {
        pdos_diag_note(PDOS_DIAG_SEQ);              /* C.11.6: a second start while Birth runs */
    }
    pdos_tl_abandon(&g_birth, t0_us);
    pdos_tl_abandon(&g_post, t0_us);
    memset(&g_bctx, 0, sizeof g_bctx);
    g_bctx.earth = (uint8_t)(g_core.title_choice == TITLE_EARTH);
    g_core.world_running = 0u;
    g_core.world_done = 0u;
    pdos_birth_bind(&g_birth, pdos_mn(), &g_ses, &g_bctx);
    pdos_tl_set_log(&g_birth, seq_log, NULL);
    pdos_birth_bind(&g_post, pdos_mn(), &g_ses, &g_bctx);
    pdos_tl_set_log(&g_post, seq_log, NULL);
    g_bwatch.next = 0;
    g_handed = 0u;                                  /* extension D5c: a new Birth, a new hand-over */
    pdos_setup_abandon();
    set_bview(1);
    pdos_birth_start(&g_birth, t0_us);
    g_ac.done = 0u;                                 /* D4b4: a new Birth, nothing given yet */
    g_ac.core_out = 0u;
    g_ac.presses0 = g_ac.presses;
}

/* C.8.4: a DOS key for Birth's story (the core's Birth skip, or a view action); the post-Birth steps
 * consume it (C.8.8) */
static void birth_key(uint64_t t_us, int code)
{
    if (birth_story()) {
        pdos_tl_key(&g_birth, t_us, code);
    }
}

/* C.8.6: the core's world creation returned: DGROUP:67FC = 1 (O7:059A), the program is called again */
static void birth_world_done(uint64_t t_us)
{
    g_bctx.world_done = 1u;
    pdos_tl_wake(&g_birth, t_us);
}

/* C.8.7, C.8.8: the core's Birth ends (DestroySequencePlayer ra 11E0:01E8).  A DOS Birth still in its
 * story is abandoned and the post-Birth steps run on their own timeline from t; a DOS Birth already in
 * them continues (the T4 next screen); an abandoned one (C.11.6) stays */
static void birth_end(uint64_t t_us)
{
    if (g_birth.state == PDOS_TL_IDLE) {
        pdos_diag_note(PDOS_DIAG_SEQ);              /* C.11.6: Birth's end without its start */
        return;
    }
    if (g_birth.state == PDOS_TL_ABANDONED || pdos_birth_in_post(&g_birth) || g_post.state != PDOS_TL_IDLE) {
        return;
    }
    pdos_tl_abandon(&g_birth, t_us);
    pdos_birth_post_start(&g_post, t_us);
}

/* the Birth view ends when the post-Birth steps have reached the setup (R:01A8:087C) and the core is at
 * its setup or in play: the setup page is the core's scene (D5c: pdos_scn_setup keeps the rows ready) */
static void birth_check(void)
{
    if (g_bview && (pdos_birth_at_setup(&g_birth) || pdos_birth_at_setup(&g_post)) &&
        (g_core.scene == PDOS_CS_SETUP || g_core.scene == PDOS_CS_PLAY)) {
        set_bview(0);
    }
}

/* ---- the emulation reads (w16q_* under CIV_OBSERVER, inside the observer's guard; P0) ----------------- */
static uint16_t def_ret_ax(void)
{
#if CIV_OBSERVER
    return w16q_ret_ax();
#else
    return 0u;
#endif
}

static int def_menu_sel(int *sel)
{
#if CIV_OBSERVER
    int ok = 1;
    uint16_t v = w16q_rd16((vptr_t)VA_MENU_SELECTION, &ok);
    *sel = (int)(int16_t)v;
    return ok;
#else
    *sel = -1;
    return 0;
#endif
}

static uint16_t ret_ax(void)
{
    return (g_q_set && g_q.ret_ax != NULL) ? g_q.ret_ax() : def_ret_ax();
}

static int menu_sel(int *sel)
{
    return (g_q_set && g_q.menu_sel != NULL) ? g_q.menu_sel(sel) : def_menu_sel(sel);
}

/* ---- the title box (C.7; draft B 4.4, 11.5) --------------------------------------------------------- */
static uint32_t frame_of(uint64_t t_us)
{
    return pdos_frames_done(&g_intro.grid, t_us);
}

static void tb_log(const char *op, const char *dos, uint32_t frame, uint64_t us, int32_t arg)
{
    PdosLogStep s;
    s.op = op;
    s.dos = dos;
    s.seq = (uint8_t)PDOS_SEQ_INTRO;                /* R:01A8:0008 continues the intro's DOS run */
    s.frame = frame;
    s.us = us;
    s.arg = arg;
    if (g_log != NULL) {
        g_log(g_log_ctx, &s);
    }
}

/* the box's text at activation (C.7.1, C.7.3): the registry string TITLE_MENU (DGROUP:1AE2, read from the
 * store at run time) cut at its line feeds (extension D5P (c): DOS's five items only, no added Quit row); a
 * last segment without a line feed is dropped, as R:1D05:0475 neither counts nor draws it
 * (R:1D05:05D5..05DB).  0 when the store holds no such string. */
static int title_lines(void)
{
    uint32_t len = 0u;
    const uint8_t *t = pdos_table_str(PDOS_T_TITLE_MENU, 0u, &len);
    uint32_t i;
    uint32_t o = 0u;
    uint32_t start = 0u;
    g_tb.nlines = 0;
    if (t == NULL) {
        return 0;
    }
    for (i = 0u; i < len; i++) {
        if (t[i] == (uint8_t)'\n') {
            uint32_t n = i - start;
            if (g_tb.nlines >= TITLE_LINES || o + n + 1u > sizeof g_tb.text) {
                break;
            }
            memcpy(g_tb.text + o, t + start, n);
            g_tb.text[o + n] = 0u;
            g_tb.line[g_tb.nlines++] = g_tb.text + o;
            o += n + 1u;
            start = i + 1u;
        }
    }
    return g_tb.nlines > 0;                         /* D5P: no line, no box (counted by tb_show) */
}

static int core_title_ready(void)
{
    return g_core.mz_active && g_core.mz_kind == PDOS_MZ_TITLE && g_core.mz_ready && g_core.mz_sel >= 0;
}

/* C.7.2: the core's selection when its title MenuZ is ready, else the view's own row */
static int tb_row(void)
{
    return core_title_ready() ? g_core.mz_sel : g_tb.view_row;
}

/* R:01A8:0494..04B0: R:0238:0008(text, 100, 140) -> R:1D05:0018 -> R:1D05:0031 on the current port: the
 * layout and drawing of R:1D05:0475 over the current screen, then the highlight's first draw
 * (R:1D05:0238 with [bp-2] = -1).  The keys flushed by R:1D05:003E are the intro timeline's queue, which
 * nothing reads after its hand-over. */
static void tb_show(int row, uint8_t state, const char *op, const char *dos, uint32_t frame, uint64_t us)
{
    PdosMach *m = pdos_mn();
    if (!title_lines()) {
        pdos_diag_note(PDOS_DIAG_SEQ);              /* no TITLE_MENU in the store: no box */
        return;
    }
    g_tb.box.h8 = 0u;                               /* DGROUP:3936 is FFFFh at the title (B 4.4, RV2-11) */
    g_tb.box.disabled = 0u;                         /* DGROUP:B276: no title item is disabled */
    g_tb.box.p98 = (uint8_t)(m->p98 ? PDOS_P98W_TITLE : 0u);   /* OPT-GFX-PC98-05: the PC-98's routine and words */
    (void)pdos_menubox_layout(&g_tb.box, m, m->cur, g_tb.line, g_tb.nlines, TITLE_X, m->p98 ? TITLE_Y_P98 : TITLE_Y);
    pdos_menubox_draw(m, m->cur, &g_tb.box, g_tb.line);
    if (row < 0 || row >= g_tb.box.nitems) {
        row = -1;
    }
    pdos_menubox_select(m->cur, &g_tb.box, row);
    if (state == PDOS_TB_CHOSEN) {
        pdos_menubox_confirm(m, m->cur, &g_tb.box, row, 0);   /* OPT-GFX-EGA-03: R:1D05:034E, EGA only */
    }
    g_tb.state = state;
    pdos_compose_note_n_drawn();
    tb_log(op, dos, frame, us, row);
}

/* the highlight moves (R:1D05:0238..0332) */
static void tb_select(int row, const char *op, const char *dos, uint64_t t_us)
{
    PdosMach *m = pdos_mn();
    if (row < 0 || row >= g_tb.box.nitems || row == g_tb.box.sel) {
        return;
    }
    pdos_menubox_select(m->cur, &g_tb.box, row);
    tb_log(op, dos, frame_of(t_us), t_us, row);
}

/* ---- extension D5P (pdos_seq.h; the declarations above) ------------------------------------------------- */
/* (a) the title picture taken at the intro's hand-over, before the box is drawn over it (R:01A8:0486 follows O2's
 * program at the same instant): page 0 (the logo on black, O2:0BAB) and the DAC (LOGO.PIC's palette as the logo's
 * cycle left it, O2:0B2D..0B48) */
static void tp_capture(void)
{
    PdosMach *m = pdos_mn();
    const PdosSurf *s = &m->page[0];
    int32_t r;
    g_tp_valid = 0u;
    if (s->px == NULL || s->w != PDOS_SCR_W || s->h != PDOS_SCR_H) {
        return;
    }
    for (r = 0; r < PDOS_SCR_H; r++) {
        memcpy(g_tp_px + (size_t)r * PDOS_SCR_W, s->px + (size_t)r * (size_t)s->stride, PDOS_SCR_W);
    }
    g_tp_dac = m->dac;
    g_tp_valid = 1u;
}

/* (a) the title picture on page 0 again: the hand-over's (arg 1), or, when the core's choice finished the intro
 * before its hand-over (C.6.6), the screen O2's program leaves for the title menu (arg 0): black (O2:0B65) with
 * LOGO.PIC's rows 64..143 (the logo grabbed at O2:023E, drawn at O2:0B7B, copied to the screen at O2:0BAB) and
 * LOGO.PIC's palette (O2:02BE); a store without a 320 x 200 LOGO.PIC leaves the black (PDOS_DIAG_FILE).  The screen
 * port's font is the title's (O2:0BC2), so the box is laid out as at the hand-over. */
static void tp_restore(uint64_t t_us)
{
    PdosMach *m = pdos_mn();
    PdosSurf *s = &m->page[0];
    int32_t r;
    int how = 1;
    if (s->px == NULL || s->w != PDOS_SCR_W || s->h != PDOS_SCR_H) {
        pdos_diag_note(PDOS_DIAG_SEQ);
        return;
    }
    if (g_tp_valid) {
        for (r = 0; r < PDOS_SCR_H; r++) {
            memcpy(s->px + (size_t)r * (size_t)s->stride, g_tp_px + (size_t)r * PDOS_SCR_W, PDOS_SCR_W);
        }
        pdos_dac_copy_range(&m->dac, &g_tp_dac, 0, 255);
    } else {
        const PdosPic *pic = pdos_pic(PDOS_F_LOGO_PIC);
        how = 0;
        for (r = 0; r < PDOS_SCR_H; r++) {
            memset(s->px + (size_t)r * (size_t)s->stride, 0, PDOS_SCR_W);
        }
        if (pic != NULL && pic->px != NULL && pic->w == PDOS_SCR_W && pic->h == PDOS_SCR_H) {
            pdos_ega_chunks(m, pic);                /* OPT-GFX-EGA-03: on EGA the rows go through LOGO's E0 table */
            for (r = PDOS_INTRO_LOGO_Y; r < PDOS_INTRO_LOGO_Y + PDOS_INTRO_LOGO_H; r++) {
                if (m->vga == 0u) {
                    pdos_write_row(s, 0, (int16_t)r, pic->px + (size_t)r * PDOS_SCR_W, PDOS_SCR_W);
                } else {
                    memcpy(s->px + (size_t)r * (size_t)s->stride, pic->px + (size_t)r * PDOS_SCR_W, PDOS_SCR_W);
                }
            }
            if (m->vga != 0u) {
                pdos_dac_load_m0(&m->dac, pic);
            }
        } else {
            pdos_diag_note(PDOS_DIAG_FILE);
        }
    }
    pdos_surf_dirty(s, 0, 0, PDOS_SCR_W, PDOS_SCR_H);
    m->cur->font = TITLE_FONT;
    pdos_compose_note_n_drawn();
    tb_log("title_picture", "O2:0BAB", frame_of(t_us), t_us, how);
}

static int vis_dos(void)
{
    return g_vis_q != NULL ? g_vis_q() : pdos_profile_visible();
}

/* (a) a return to the title menu made in the Windows graphics: Customize World's always (its Cancel has no DOS form,
 * D5eR: DOS asks the question again, R:01A8:065A, 06B7, 0714, 0771), any other when the DOS graphics are not the
 * visible ones at the core's return (the Load's host chooser is modal and shown only with the Windows graphics; the
 * Hall of Fame's key or click reaches the core within a tick of its arrival) */
static int windows_side(void)
{
    return g_core.title_choice == TITLE_CUSTOM || !vis_dos();
}

void pdos_seq_set_vis_query(int (*fn)(void))
{
    g_vis_q = fn;
}
/* ---- end of extension D5P (helpers) --------------------------------------------------------------------------- */

/* the intro's hand-over (C.6 to C.7): the box unless a shortcut preselected an item (T4 hold: the logo on
 * black stays, SCENES 6); with the core's choice already made (C.6.6) the box shows the chosen row */
static void title_check(void)
{
    if (g_tb.handled || !g_view || !pdos_intro_at_title(&g_intro)) {
        return;
    }
    g_tb.handled = 1u;
    tp_capture();                                   /* extension D5P (a): the title picture, before the box */
    if (pdos_intro_preselect(&g_intro) >= 0 && !g_tb.pre_void) {   /* D4cF (R1): pre_void */
        g_tb.state = PDOS_TB_HOLD;                  /* R:01A8:04BB: DGROUP:6B32 != -1, no box */
        return;
    }
    if (g_core.title_choice >= 0) {
        tb_show(g_core.title_choice, PDOS_TB_CHOSEN, "title_box", "R:01A8:0494", g_ho_frame, g_ho_us);
    } else {
        tb_show(tb_row(), PDOS_TB_SHOWN, "title_box", "R:01A8:0494", g_ho_frame, g_ho_us);
    }
}

/* the core's title MenuZ polls its keys: the box follows the core's selection (C.7.2); extension D5P (c): the core's
 * Quit (its item 5, selected in the Windows graphics) has no DOS row: no row is highlighted (arg -1) */
static void title_follow(uint64_t t_us)
{
    if (g_view && g_tb.state == PDOS_TB_SHOWN && core_title_ready()) {
        if (g_core.mz_sel >= g_tb.box.nitems) {
            if (g_tb.box.sel >= 0) {
                pdos_menubox_select(pdos_mn()->cur, &g_tb.box, -1);
                tb_log("title_row", "R:1D05:0238", frame_of(t_us), t_us, -1);
            }
        } else {
            tb_select(g_core.mz_sel, "title_row", "R:1D05:0238", t_us);
        }
    }
}

/* the core's title choice (MenuZ exit ra 11E0:0729; C.6.6, C.7.4): the box shows the chosen row and
 * stays (the confirmation wait(20), the phrase boundary and the tune stop are omitted) */
static void title_chosen(uint64_t t_us)
{
    int c = g_core.title_choice;
    if (!g_view) {
        return;
    }
    if (g_tb.state == PDOS_TB_SHOWN) {
        if (c >= 0 && c < g_tb.box.nitems) {
            tb_select(c, "title_row", "R:1D05:0238", t_us);
            if (pdos_mn()->vga == 0u || g_tb.box.p98 != 0u) {   /* OPT-GFX-PC98-05: the PC-98 flashes always */
                pdos_menubox_confirm(pdos_mn(), pdos_mn()->cur, &g_tb.box, c, 0);   /* OPT-GFX-EGA-03: R:1D05:034E */
                pdos_compose_note_n_drawn();
            }
        }
        g_tb.state = PDOS_TB_CHOSEN;
        tb_log("title_chosen", "R:01A8:04B8", frame_of(t_us), t_us, c);
    } else if (g_tb.state == PDOS_TB_NONE && !g_tb.handled && g_intro.state == PDOS_TL_ABANDONED) {
        /* C.6.6: the finish stopped the intro before its hand-over (the pan or the logo): the box with
         * the chosen row over the current DOS screen; extension D5P: in the screen port's title font, as O2's
         * program leaves it for R:01A8:0486 (O2:0BBE..0BC2), not the credits' font 5 (O2:052C) the pan still has */
        g_tb.handled = 1u;
        pdos_mn()->cur->font = TITLE_FONT;
        tb_show(c, PDOS_TB_CHOSEN, "title_box", "R:01A8:0494", frame_of(t_us), t_us);
    }
    g_branch_gen = pdos_mn()->page[0].gen;          /* extension D5P (b): what the branch draws comes after this */
}

/* C.7.4, back to the menu: the core opens dialog 139 again after a choice (Load cancelled, the Hall of
 * Fame closed, Customize cancelled): the box is drawn again over the current DOS screen, as R:01A8:0807
 * does.  Extension D5P: (a) a return made in the Windows graphics (windows_side) draws the title picture first, so
 * the DOS view shows the title menu as it first appeared; a return made in the DOS graphics keeps R:01A8:0807's
 * redraw over the branch's screen; (b) title_shape logs the picture behind the box: 0 over a screen the branch drew
 * (page 0 changed since the choice), 1 on the title picture, else as before (extension UX5: the box's shape is the
 * 4:3 option's either way) */
static void title_again(uint64_t t_us)
{
    if (!g_view || g_core.title_choice < 0 ||
        (g_tb.state != PDOS_TB_CHOSEN && g_tb.state != PDOS_TB_HOLD)) {
        return;
    }
    if (windows_side()) {
        tp_restore(t_us);                           /* D5P (a) */
        g_tb_on_title = 1u;
    } else if (pdos_mn()->page[0].gen != g_branch_gen) {
        g_tb_on_title = 0u;                         /* D5P (b): the branch's screen behind the box */
    }
    tb_log("title_shape", "-", frame_of(t_us), t_us, g_tb_on_title);
    g_core.title_choice = -1;
    g_tb.view_row = 0;
    tb_show(tb_row(), PDOS_TB_SHOWN, "title_redraw", "R:01A8:0807", frame_of(t_us), t_us);
}

/* extension D5f (SCENES 7.2): a Load that read a game: R:01A8:07CC hides the pointer and R:01A8:07D0..07E4 fills
 * the screen with colour 7; the screen holds until the core's play (the next scene) */
static void load_fill(uint64_t t_us)
{
    PdosMach *m = pdos_mn();
    pdos_fill_rect(m->cur, 0, 0, PDOS_SCR_W, PDOS_SCR_H, LOAD_FILL);
    g_d5.load_fill = 1u;
    pdos_compose_note_n_drawn();
    tb_log("load_fill", "R:01A8:07E4", frame_of(t_us), t_us, LOAD_FILL);
}

/* ---- extension D4cF (review R1; pdos_seq.h) ---------------------------------------------------------- */
/* a pending translation was cancelled without the core's choice: a preselection is void (R:01A8:04BB..04C0
 * takes DGROUP:6B32 = -1 back to the box R:01A8:0494) */
void pdos_seq_pend_cancelled(uint64_t t_us)
{
    if (!g_view) {
        return;
    }
    run_all(t_us);                                  /* C.5.3: the steps at t first (a hand-over among them) */
    if (!g_view || g_core.title_choice >= 0) {
        return;
    }
    if (g_tb.state == PDOS_TB_HOLD) {
        tb_show(tb_row(), PDOS_TB_SHOWN, "title_box", "R:01A8:0494", frame_of(t_us), t_us);
    } else if (!g_tb.handled && pdos_intro_preselect(&g_intro) >= 0) {
        g_tb.pre_void = 1u;                         /* title_check draws the box at the hand-over */
    }
}
/* ---- extension D5a: the setup and the title branches (C.11.2..C.11.4, C.11.6; pdos_seq.h) ----------------- */
static void d5_reset(void)
{
    memset(&g_d5, 0, sizeof g_d5);
    g_core.mz_goback = -1;
    g_core.setup_mz_result = -1;
}

/* the window of the dialog GR_DialogOpen created in this call (its exit at a C.11.2 call site): the template
 * must be tmpl, else 0 and counted (a dialog of another template there is not in the listing; the window is
 * only unknown, so nothing is abandoned) */
static uint16_t dlg_opened(uint16_t tmpl)
{
    if (g_d5.dlg_hwnd == 0u || g_d5.dlg_tmpl != tmpl) {
        pdos_diag_note(PDOS_DIAG_SEQ);
        return 0u;
    }
    return g_d5.dlg_hwnd;
}

static GoBack *goback_find(uint16_t hwnd)
{
    int i;
    for (i = 0; i < g_d5.ngb; i++) {
        if (g_d5.gb[i].hwnd == hwnd) {
            return &g_d5.gb[i];
        }
    }
    return NULL;
}

static void goback_forget(uint16_t hwnd)
{
    GoBack *g = goback_find(hwnd);
    if (g != NULL) {
        *g = g_d5.gb[--g_d5.ngb];
    }
}

/* the OBS_* window events of C.11.2 (pdos_seq_on_event): the dialogs, the MenuZ children, Go Back, EDIT 450 */
static void d5_on_event(const ObsEvent *e)
{
    uint16_t id;
    uint16_t parent;
    switch (e->type) {
    case OBS_DLG_CREATE:
        g_d5.dlg_hwnd = e->hwnd;
        g_d5.dlg_tmpl = e->u.create.tmpl;
        break;
    case OBS_WND_CREATE:
        id = e->u.create.id;
        parent = e->u.create.parent;
        goback_forget(e->hwnd);                     /* a recycled handle */
        if (id == ID_GOBACK && parent != 0u) {
            GoBack *g = g_d5.ngb < GOBACK_MAX ? &g_d5.gb[g_d5.ngb++] : &g_d5.gb[GOBACK_MAX - 1];
            g->hwnd = e->hwnd;
            g->parent = parent;
            g->enabled = (uint8_t)((e->u.create.style & WS_DISABLED_) == 0u);
        }
        if (g_core.mz_active && parent != 0u && (id == ID_MZ_STATIC || (id >= ID_MZ_ITEM0 && id <= ID_MZ_ITEMN))) {
            if (g_core.mz_dlg == 0u) {
                g_core.mz_dlg = parent;             /* the MenuZ dialog: its children's parent */
            }
            if (parent == g_core.mz_dlg && id >= ID_MZ_ITEM0 && g_core.mz_items < 255u) {
                g_core.mz_items++;
            }
        }
        if (id == ID_EDIT) {
            g_core.edit_wnd = e->hwnd;
            g_core.edit_focus = 0u;
        }
        break;
    case OBS_WND_ENABLE: {
        GoBack *g = goback_find(e->hwnd);
        if (g != NULL) {
            g->enabled = (uint8_t)(e->u.ctl.state != 0u);
        }
        break;
    }
    case OBS_FOCUS:
        if (g_core.edit_wnd != 0u && (e->hwnd == g_core.edit_wnd || e->u.act.other == g_core.edit_wnd)) {
            g_core.edit_focus = (uint8_t)(e->hwnd == g_core.edit_wnd);
            g_core.edit_events++;
            g_core.edit_t_us = e->t_us;
        }
        break;
    case OBS_EDIT:
        if (e->hwnd != 0u && e->hwnd == g_core.edit_wnd) {
            g_core.edit_events++;
            g_core.edit_t_us = e->t_us;
        }
        break;
    case OBS_WND_DESTROY:
        goback_forget(e->hwnd);
        if (e->hwnd == 0u) {
            break;
        }
        if (e->hwnd == g_core.mz_dlg) {
            g_core.mz_dlg = 0u;
        }
        if (e->hwnd == g_core.dlg_custom) {
            g_core.dlg_custom = 0u;
        }
        if (e->hwnd == g_core.dlg_setup) {
            g_core.dlg_setup = 0u;
        }
        if (e->hwnd == g_core.dlg_intro_text) {
            g_core.dlg_intro_text = 0u;
        }
        if (e->hwnd == g_core.edit_wnd) {
            g_core.edit_wnd = 0u;
            g_core.edit_focus = 0u;
        }
        break;
    default:
        break;
    }
}

/* C.11.4 at a setup MenuZ's first key poll: the radios and Go Back of its dialog name the step */
static void setup_mz_step(void)
{
    int i;
    int gb = -1;
    for (i = 0; i < g_d5.ngb; i++) {
        if (g_core.mz_dlg != 0u && g_d5.gb[i].parent == g_core.mz_dlg) {
            gb = g_d5.gb[i].enabled;
        }
    }
    g_core.mz_goback = (int8_t)gb;
    if (g_core.mz_items > SETUP_ITEMS_MAX) {
        g_core.setup_step = 2u;                     /* the tribe list (10E8:0358..0389) */
    } else if (gb == 0) {
        g_core.setup_step = 0u;                     /* g_dialogMenuMode -1 (10E8:01F1): Go Back disabled */
    } else if (gb == 1) {
        g_core.setup_step = 1u;                     /* mode 1 (10E8:0280): Go Back enabled */
    } else {
        pdos_diag_note(PDOS_DIAG_SEQ);              /* no Go Back known: the step stays */
    }
}

/* C.11.4 at RunTextInputDialog's entry: step 3 only right after the tribe list's "Custom." */
static void setup_text_step(void)
{
    g_core.setup_step = (uint8_t)((g_d5.last_setup == 1u && g_core.setup_mz_step == 2u &&
                                   g_core.setup_mz_result == 0) ? 3u : 4u);
}

/* C.11.6 for the states of D5a: an order the listing excludes abandons the running DOS sequence */
static int d5_expect(uint8_t scene, uint64_t t_us)
{
    if (g_core.scene != scene) {
        unexpected(t_us);
        return 0;
    }
    return 1;
}
/* ---- end of extension D5a (helpers) -------------------------------------------------------------------- */

/* ---- extension D5c: the setup pages (pdos_scn_setup.h; pdos_seq.h) ----------------------------------------------- */
/* the setup pages' step lines: sequence PDOS_SEQ_BIRTH (R:01A8:087C continues Birth's DOS program), Birth's frame */
static void setup_log(const char *op, const char *dos, int32_t arg, uint64_t t_us)
{
    PdosLogStep s;
    s.op = op;
    s.dos = dos;
    s.seq = (uint8_t)PDOS_SEQ_BIRTH;
    s.frame = pdos_frames_done(&g_birth.grid, t_us);
    s.us = t_us;
    s.arg = arg;
    if (g_log != NULL) {
        g_log(g_log_ctx, &s);
    }
}

/* the hand-over R:01A8:087C once per Birth (at its step's instant), then the page follows the core; the ready rows
 * follow the setup view */
static void setup_check(uint64_t t_us, int core_point)
{
    int was = pdos_setup_shown();
    if (!g_handed) {
        const PdosTl *tl = pdos_birth_at_setup(&g_birth) ? &g_birth : pdos_birth_at_setup(&g_post) ? &g_post : NULL;
        if (tl != NULL) {
            g_handed = 1u;
            pdos_setup_handover(&g_core, pdos_frame_us(&tl->grid, tl->v.birth.f_setup));
        }
    }
    pdos_custom_sync(&g_core, t_us, core_point);   /* extension D5e: the Customize view follows dialog 143 */
    pdos_setup_sync(&g_core, t_us, core_point);
    if (pdos_setup_shown() != was) {
        rows_apply();
    }
}

int pdos_seq_setup_fade(void)
{
    return (g_bview && pdos_birth_in_post(&g_birth) && !pdos_birth_at_setup(&g_birth) &&
            g_birth.state != PDOS_TL_ABANDONED) ||
           (pdos_tl_running(&g_post) && !pdos_birth_at_setup(&g_post));
}

int pdos_seq_setup_view_row(uint64_t t_us, int row)
{
    run_all(t_us);
    return pdos_setup_view_row(row, t_us);
}
/* ---- end of extension D5c ---------------------------------------------------------------------------------------- */

/* ---- B's scene stack (pdos_scene_listen) ---------------------------------------------------------- */
static void scene_changed(const PdosSceneRow *r, int entered, uint64_t t_us)
{
    if (!entered && r->row == ROW_INTRO) {          /* RunIntroAndTitleMenu returned (or its row went) */
        next_scene(t_us);
    }
}

/* ---- the DOS profile's calls ----------------------------------------------------------------------- */
int pdos_seq_title_last(void)
{
    return g_title_last;
}

void pdos_seq_reset(void)
{
    int i;
    memset(&g_core, 0, sizeof g_core);
    g_core.mz_sel = -1;
    g_core.title_choice = -1;
    g_title_last = -1;                              /* unit MACB1 */
    d5_reset();                                     /* extension D5a */
    g_view = 0u;
    g_bview = 0u;
    g_handed = 0u;                                  /* extension D5c */
    pdos_setup_abandon();
    pdos_setup_set_log(setup_log);
    rows_apply();
    pdos_tl_session_init(&g_ses);
    pdos_custom_set_log(seq_log, NULL);             /* extension D5e: its timeline on the DOS session */
    pdos_custom_reset(&g_ses);
    pdos_fame_reset();                              /* extension D5f */
    pdos_fame_set_log(seq_log, NULL);
    pdos_report_set_log(seq_log, NULL);             /* extension D7a: the O14 frame's and the return's steps */
    pdos_palace_set_log(seq_log, NULL);             /* extension D7j: the palace's steps and its reveal */
    pdos_leader_set_log(seq_log, NULL);             /* extension D7k: the leader screen's steps */
    pdos_city_set_log(seq_log, NULL);               /* extension D7d: the city screen's steps */
    pdos_space_set_log(seq_log, NULL);              /* extension D7l: the spaceship screen and its slots */
    pdos_cityview_set_log(seq_log, NULL);           /* extension D7e: the city view, the founding, the animations */
    pdos_pedia_set_log(seq_log, NULL);              /* extension D7h: the Civilopedia's index, pages, picks, ends */
    pdos_news_set_log(seq_log, NULL);               /* extension D7i: the newspaper, the discovery's fade, the quiz */
    pdos_fx_set_log(seq_log, NULL);
    pdos_intro_bind(&g_intro, pdos_mn(), &g_ses, &g_intro_ctx);
    pdos_tl_set_log(&g_intro, seq_log, NULL);
    memset(&g_bctx, 0, sizeof g_bctx);
    pdos_birth_bind(&g_birth, pdos_mn(), &g_ses, &g_bctx);
    pdos_tl_set_log(&g_birth, seq_log, NULL);
    pdos_birth_bind(&g_post, pdos_mn(), &g_ses, &g_bctx);
    pdos_tl_set_log(&g_post, seq_log, NULL);
    title_reset();
    g_watch.next = 0;
    g_bwatch.next = 0;
    g_ac.done = 0u;                                 /* D4b4: the setting and the hook stay */
    g_ac.core_out = 0u;
    g_ac.presses = 0u;
    g_ac.presses0 = 0u;
    g_ac.count = 0u;
    g_config_errors = 0;
    for (i = 0; i < SR_COUNT; i++) {
        g_site[i] = -1;
        g_ok[i] = 1u;
#if CIV_OBSERVER
        g_site[i] = (int16_t)obs_callsite(OBS_PROBES[g_rows[i].key].addr, g_rows[i].ra);
        if (g_site[i] < 0) {
            g_ok[i] = 0u;                           /* C.11.2, RV2-4: an unresolved pair */
            g_config_errors++;
            pdos_diag_note(PDOS_DIAG_SEQ);
        }
#endif
    }
    pdos_scene_listen(scene_changed);
    pdos_adapt_reset();                             /* C.11.1: the filter's pairing tables (D4c1) */
    pdos_pend_reset();                              /* C.13: no pending translation (D4c2) */
}

void pdos_seq_on_event(const ObsEvent *e)
{
    run_all(e->t_us);
    if (e->type == OBS_WND_DESTROY && e->hwnd != 0u && e->hwnd == g_core.movie_wnd) {
        g_core.movie_wnd = 0u;
    }
    d5_on_event(e);                                 /* extension D5a: C.11.2's window events */
    pdos_custom_on_event(e);                        /* extension D5e: dialog 135 (the help) during Customize */
    pdos_fame_on_event(e);                          /* extension D5f: ShowHallOfFame's dialog 148 */
    setup_check(e->t_us, 1);                        /* extension D5c: the setup page follows */
}

static void on_enter(const ObsProbe *p)
{
    uint64_t t = p->t_us;
    if (p->id == OBS_P_GR_DialogOpen) {             /* extension D5a: the dialog of this call comes next */
        g_d5.dlg_hwnd = 0u;
        g_d5.dlg_tmpl = 0u;
        g_d5.movie_opening = (uint8_t)match(SR_MOVIE_DLG, p);   /* extension D5f: its window is the view's */
    }
    if (p->id == OBS_P_RunIntroAndTitleMenu) {
        set_scene(PDOS_CS_BOOT, t);
    } else if (match(SR_INTRO_T0, p)) {
        set_scene(PDOS_CS_INTRO, t);
        intro_start(t);
    } else if (match(SR_SKIP_INTRO, p)) {
        if (g_intro.state == PDOS_TL_IDLE) {
            pdos_diag_note(PDOS_DIAG_SEQ);          /* a skip with no intro started */
        } else {
            pdos_tl_key(&g_intro, t, PDOS_KEY_ANY); /* C.6.4 source 1; nothing once the program ended */
        }
    } else if (p->id == OBS_P_MenuZ) {
        g_core.mz_active = 1u;
        g_core.mz_ready = 0u;
        g_core.mz_sel = -1;
        g_core.mz_items = 0u;                       /* extension D5a: its children follow (C.11.2) */
        g_core.mz_dlg = 0u;
        g_core.mz_goback = -1;
        g_d5.mz_polled = 0u;
        g_core.mz_kind = (uint8_t)(match(SR_MENUZ_TITLE, p)   ? PDOS_MZ_TITLE
                                   : match(SR_MENUZ_SETUP, p) ? PDOS_MZ_SETUP
                                                              : PDOS_MZ_OTHER);
        if (g_core.mz_kind == PDOS_MZ_OTHER && ((g_core.scene == PDOS_CS_INTRO && pdos_tl_running(&g_intro)) ||
                                                 (g_core.scene == PDOS_CS_BIRTH && birth_story()))) {
            unexpected(t);                          /* C.11.6's example: a MenuZ of unknown kind in the intro
                                                       (or in Birth's story) */
        }
        if (g_core.mz_kind == PDOS_MZ_SETUP) {
            (void)d5_expect(PDOS_CS_SETUP, t);      /* extension D5a, C.11.6: only inside RunNewGameSetup */
        }
    } else if (match(SR_LOAD, p)) {
        (void)d5_expect(PDOS_CS_TITLE, t);          /* extension D5a, C.11.6: a branch of the title only */
        set_scene(PDOS_CS_LOAD, t);
    } else if (match(SR_CUSTOM, p)) {
        int in_title = d5_expect(PDOS_CS_TITLE, t);
        set_scene(PDOS_CS_CUSTOM, t);
        if (in_title) {
            pdos_custom_enter(t);                   /* extension D5e: the title's screen stays to the transition */
        }
    } else if (match(SR_HOF, p)) {
        int in_title = d5_expect(PDOS_CS_TITLE, t);
        set_scene(PDOS_CS_HOF, t);
        if (in_title) {
            pdos_fame_open(-1, 1, t);               /* extension D5f: O3:00D7(-1) (R:01A8:07F7) */
            rows_apply();
        }
    } else if (match(SR_HOF_END, p)) {
        pdos_fame_open(pdos_fame_arg_slot(p), 0, t);    /* extension D5f: row 105, the new entry's slot */
        rows_apply();
    } else if (match(SR_OUTRO, p)) {
        set_scene(PDOS_CS_OUTRO, t);                /* nothing new in the DOS view (C.11.3) */
    } else if (match(SR_BIRTH, p)) {
        set_scene(PDOS_CS_BIRTH, t);
        intro_finish(t);                            /* C.6.6 */
        set_view(0);
        birth_start(t);                             /* C.8.1 (T1): DOS Birth from the probe's time */
    } else if (match(SR_SKIP_BIRTH, p)) {
        g_ac.core_out = 1u;                         /* D4b4: the core skips by itself */
        if (g_birth.state == PDOS_TL_IDLE) {
            pdos_diag_note(PDOS_DIAG_SEQ);          /* a Birth skip with no Birth started */
        } else {
            birth_key(t, PDOS_KEY_ANY);             /* C.8.4: a DOS key becomes pending */
        }
    } else if (p->id == OBS_P_BeginWorldCreation) {
        g_core.world_running = 1u;
    } else if (match(SR_BIRTH_END, p)) {
        g_ac.core_out = 1u;                         /* D4b4: the core left its Birth loop */
        birth_end(t);                               /* C.8.7, C.8.8 */
    } else if (match(SR_SETUP, p)) {
        set_scene(PDOS_CS_SETUP, t);
        next_scene(t);
    } else if (match(SR_LOAD_PLAY, p)) {
        set_scene(PDOS_CS_PLAY, t);
        next_scene(t);
    } else if (match(SR_MZ_READY, p)) {
        if (g_core.mz_active) {                     /* MenuZ's input loop (C.11.2): ready, its selection */
            int sel = -1;
            g_core.mz_polls++;                      /* D4cF (R4): pdos_pend.c's MZ_SEL rule */
            g_core.mz_ready = 1u;
            if (menu_sel(&sel) && sel >= 0 && sel < MENU_ITEMS_MAX) {
                g_core.mz_sel = (int8_t)sel;
            }
            if (g_core.mz_kind == PDOS_MZ_TITLE) {
                title_follow(t);
            }
            if (!g_d5.mz_polled && g_core.mz_kind == PDOS_MZ_SETUP) {
                setup_mz_step();                    /* extension D5a: C.11.4 at the first key poll */
            }
            g_d5.mz_polled = 1u;
        }
    } else if (match(SR_TEXT, p)) {                 /* extension D5a: the name pages (C.11.4) */
        (void)d5_expect(PDOS_CS_SETUP, t);
        g_core.text_active = 1u;
        setup_text_step();
    }
    /* SR_MOVIE_GONE: nothing for the intro */
}

static void on_exit(const ObsProbe *p)
{
    uint64_t t = p->t_us;
    if (p->id == OBS_P_GR_DialogOpen) {
        OBS_AT_EXIT(OBS_P_GR_DialogOpen);
        g_d5.movie_opening = 0u;                    /* extension D5f */
        if (match(SR_MOVIE_DLG, p)) {
            g_core.movie_wnd = dlg_opened(DLG_MOVIE);   /* extension D5a: AX holds only the status (1098:1604) */
        } else if (match(SR_TITLE, p)) {
            set_scene(PDOS_CS_TITLE, t);
            title_again(t);                         /* C.7.4: back to the menu */
        } else if (match(SR_CUSTOM_DLG, p)) {       /* extension D5a: dialog 143 (the fade starts here, D5e) */
            int in_scene = d5_expect(PDOS_CS_CUSTOM, t);
            g_core.dlg_custom = dlg_opened(DLG_CUSTOM);
            if (in_scene) {
                pdos_custom_open(&g_core, t);       /* extension D5e: the transition starts (C.7.4, C.9); none for a
                                                       dialog 143 out of its scene (counted above) */
            }
        } else if (match(SR_SETUP_DLG, p)) {        /* dialog 144, the setup pages */
            (void)d5_expect(PDOS_CS_SETUP, t);
            g_core.dlg_setup = dlg_opened(DLG_SETUP);
        } else if (match(SR_INIT_DLG, p)) {         /* dialog 151, the introduction text */
            (void)d5_expect(PDOS_CS_SETUP, t);
            g_core.dlg_intro_text = dlg_opened(DLG_INIT);
        }
    } else if (p->id == OBS_P_MenuZ) {
        OBS_AT_EXIT(OBS_P_MenuZ);
        g_core.mz_active = 0u;
        g_core.mz_ready = 0u;
        if (match(SR_MENUZ_TITLE, p)) {
            g_core.title_choice = (int8_t)(int16_t)ret_ax();
            g_title_last = g_core.title_choice;    /* unit MACB1 */
            intro_finish(t);                        /* C.6.6: the core left the title */
            title_check();                          /* a finish in the dissolve reaches the hand-over */
            title_chosen(t);                        /* C.7.4: the box with the chosen row stays */
        } else if (match(SR_MENUZ_SETUP, p) && g_core.scene == PDOS_CS_SETUP) {
            g_core.setup_mz_result = (int8_t)(int16_t)ret_ax();   /* extension D5a: g_menuSelection (1220:0C2A) */
            g_core.setup_mz_step = g_core.setup_step;
            g_core.setup_mz_exits++;                /* extension D5c: the result screens */
            g_d5.last_setup = 1u;
        }
    } else if (p->id == OBS_P_LoadGameFromFileDialog || p->id == OBS_P_CustomizeWorldDialog ||
               p->id == OBS_P_ShowHallOfFame) {
        OBS_AT_EXIT(OBS_P_LoadGameFromFileDialog);
        OBS_AT_EXIT(OBS_P_CustomizeWorldDialog);
        OBS_AT_EXIT(OBS_P_ShowHallOfFame);
        /* extension D5a (C.11.3): back at the title only when Load was cancelled (AX -1, 11E0:0808) or
         * Customize not confirmed (AX != 0, 11E0:0829), and after the Hall of Fame; otherwise the core goes on
         * to its outro, then Birth (Customize) or play (Load: GR_DialogClose ra 11E0:0217) */
        if (match(SR_LOAD, p)) {
            g_core.branch_result = (int16_t)ret_ax();
            if (g_core.branch_result == -1) {
                set_scene(PDOS_CS_TITLE, t);
            } else {
                load_fill(t);                       /* extension D5f: SCENES 7.2 */
            }
        } else if (match(SR_CUSTOM, p)) {
            g_core.branch_result = (int16_t)ret_ax();
            if (g_core.branch_result != 0) {
                set_scene(PDOS_CS_TITLE, t);
            }
        } else if (match(SR_HOF, p)) {
            set_scene(PDOS_CS_TITLE, t);
        }
        if (p->id == OBS_P_ShowHallOfFame && pdos_fame_shown()) {
            pdos_fame_close(t);                     /* extension D5f: the screen stays (R:01A8:0807 draws the box
                                                       over it when the title comes back) */
            rows_apply();
        }
    } else if (p->id == OBS_P_BeginWorldCreation) {
        OBS_AT_EXIT(OBS_P_BeginWorldCreation);
        g_core.world_running = 0u;
        g_core.world_done = 1u;
        birth_world_done(t);                        /* C.8.1, C.8.6: DGROUP:67FC = 1 */
    } else if (p->id == OBS_P_RunNewGameSetup) {
        OBS_AT_EXIT(OBS_P_RunNewGameSetup);
        if (match(SR_SETUP, p)) {
            set_scene(PDOS_CS_PLAY, t);
            birth_check();
        }
    } else if (p->id == OBS_P_RunTextInputDialog) {   /* extension D5a: a name page returned */
        OBS_AT_EXIT(OBS_P_RunTextInputDialog);
        if (match(SR_TEXT, p)) {
            g_core.text_active = 0u;
            g_core.text_result = (int16_t)ret_ax();  /* 1 OK, -1 Go Back (1220:1928) */
            g_d5.last_setup = 2u;
        }
    } else if (p->id == OBS_P_RunIntroAndTitleMenu) {
        OBS_AT_EXIT(OBS_P_RunIntroAndTitleMenu);
        set_scene(PDOS_CS_PLAY, t);
        next_scene(t);
    }
}

void pdos_seq_on_probe(const ObsProbe *p)
{
    run_all(p->t_us);                               /* C.5.3: the steps at t come first */
    if (p->phase == OBS_ENTER) {
        on_enter(p);
    } else {
        on_exit(p);
    }
    setup_check(p->t_us, 1);                        /* extension D5c: the setup page follows the core's flow */
}

void pdos_seq_advance(uint64_t now_us)
{
    run_all(now_us);
}

void pdos_seq_view_key(uint64_t t_us, int code)
{
    run_all(t_us);
    if (pdos_tl_running(&g_intro)) {
        pdos_tl_key(&g_intro, t_us, code);
    } else {
        birth_key(t_us, code);                      /* C.8.4; consumed by the post-Birth steps (C.8.8) */
    }
}

void pdos_seq_set_log(PdosLogFn fn, void *ctx)
{
    g_log = fn;
    g_log_ctx = ctx;
    pdos_tl_set_log(&g_intro, seq_log, NULL);
    pdos_tl_set_log(&g_birth, seq_log, NULL);
    pdos_tl_set_log(&g_post, seq_log, NULL);
    pdos_custom_set_log(seq_log, NULL);             /* extension D5e */
    pdos_fame_set_log(seq_log, NULL);               /* extension D5f */
    pdos_report_set_log(seq_log, NULL);             /* extension D7a */
    pdos_palace_set_log(seq_log, NULL);             /* extension D7j */
    pdos_leader_set_log(seq_log, NULL);             /* extension D7k */
    pdos_city_set_log(seq_log, NULL);               /* extension D7d */
    pdos_space_set_log(seq_log, NULL);              /* extension D7l */
    pdos_cityview_set_log(seq_log, NULL);           /* extension D7e */
    pdos_pedia_set_log(seq_log, NULL);              /* extension D7h */
    pdos_fx_set_log(seq_log, NULL);
}

void pdos_seq_set_query(const PdosSeqQ *q)
{
    g_q_set = q != NULL;
    if (q != NULL) {
        g_q = *q;
    } else {
        memset(&g_q, 0, sizeof g_q);
    }
}

static void watch_set(Watch *w, const uint32_t *frames, int n, PdosWatchFn fn, void *ctx)
{
    int i;
    w->n = 0;
    w->next = 0;
    w->fn = NULL;
    w->ctx = NULL;
    if (frames == NULL || fn == NULL || n <= 0) {
        return;
    }
    for (i = 0; i < n && w->n < WATCH_MAX; i++) {   /* kept in ascending order */
        int k = w->n++;
        while (k > 0 && w->f[k - 1] > frames[i]) {
            w->f[k] = w->f[k - 1];
            k--;
        }
        w->f[k] = frames[i];
    }
    w->fn = fn;
    w->ctx = ctx;
}

void pdos_seq_set_watch(const uint32_t *frames, int n, PdosWatchFn fn, void *ctx)
{
    watch_set(&g_watch, frames, n, fn, ctx);
}

void pdos_seq_set_birth_watch(const uint32_t *frames, int n, PdosWatchFn fn, void *ctx)
{
    watch_set(&g_bwatch, frames, n, fn, ctx);
}

/* ---- the Birth auto-continue (extension D4b4; pdos_seq.h) --------------------------------------------- */
void pdos_seq_set_autocontinue(int on)
{
    g_ac.on = (uint8_t)(on != 0);
}

int pdos_seq_autocontinue_on(void)
{
    return g_ac.on;
}

void pdos_seq_set_autocontinue_hook(PdosAutoFn fn, void *ctx)
{
    g_ac.fn = fn;
    g_ac.ctx = ctx;
}

uint32_t pdos_seq_autocontinue_count(void)
{
    return g_ac.count;
}

void pdos_seq_set_bs_query(int (*fn)(void))
{
    g_bs_q = fn;
}

/* extension BS4 (BRIEF-bs.md D7): the Birth synchronisation follows this Birth */
static int bs_active(void)
{
    return g_bs_q != NULL ? g_bs_q() : pdos_profile_bs_active();
}

void pdos_seq_note_press(void)
{
    g_ac.presses++;
}

uint32_t pdos_seq_presses(void)
{
    return g_ac.presses;
}

/* the core still in the Birth loop that its skip leaves (11E0:01BD..01DB): its scene BIRTH, the world done
 * (the loop starts after BeginWorldCreation returns at 11E0:01B2), and neither its skip (SetGameCursor ra
 * 11E0:094E) nor its Birth end (DestroySequencePlayer ra 11E0:01E8) seen */
static int core_skippable(void)
{
    return g_core.scene == PDOS_CS_BIRTH && g_core.world_done && !g_ac.core_out;
}

int pdos_seq_autocontinue_release(HostEvent *out, int max, uint64_t now_us)
{
    if (pdos_profile_native_visible()) return 0;
    if (!g_ac.on || g_ac.done || max < 2 || !core_skippable() || !pdos_birth_at_setup(&g_birth) ||
        !(pdos_profile_visible() || bs_active())) {
        return 0;                                   /* not (yet) due, or the Windows profile visible without BS */
    }
    g_ac.done = 1u;
    if (g_ac.presses != g_ac.presses0) {
        return 0;                                   /* the player's own press reaches the core's next poll */
    }
    memset(out, 0, 2u * sizeof *out);
    out[0].type = HOST_EV_KEYDOWN;                  /* the frame stays 0: a Windows-form event to post */
    out[0].vk = AC_VK;
    out[0].scan = AC_SCAN;
    out[0].ch = AC_CH;
    out[1].type = HOST_EV_KEYUP;
    out[1].vk = AC_VK;
    out[1].scan = AC_SCAN;
    g_ac.count++;
    pdos_diag_note(PDOS_DIAG_AUTOCONTINUE);
    if (g_ac.fn != NULL) {
        g_ac.fn(g_ac.ctx, now_us);
    }
    return 2;
}

int pdos_seq_pointer_hidden(void)
{
    /* C.11.5: a live DOS intro or Birth hides the pointer (R:01A8:0511 hides it before O7:0012; Birth's
     * program shows it at R:01A8:0875 and ends) */
    return pdos_tl_running(&g_intro) || pdos_tl_running(&g_birth) || pdos_tl_running(&g_post) ||
           pdos_custom_pointer_hidden() ||        /* extension D5e: R:01A8:0268 .. 0250, O4:0047 .. 00A0 */
           pdos_fame_pointer_hidden() ||          /* extension D5f: R:01A8:07EF .. 0804 */
           (g_d5.load_fill && g_core.scene != PDOS_CS_PLAY);   /* R:01A8:07CC until the game's own pointer */
}

int pdos_seq_movie_opening(void)                    /* extension D5f */
{
    return g_d5.movie_opening;
}

int pdos_seq_title_state(void)
{
    return g_view ? (int)g_tb.state : PDOS_TB_NONE;
}

const PdosMenuBox *pdos_seq_title_box(void)
{
    return (g_view && (g_tb.state == PDOS_TB_SHOWN || g_tb.state == PDOS_TB_CHOSEN)) ? &g_tb.box : NULL;
}

int pdos_seq_title_view_row(uint64_t t_us, int row)
{
    run_all(t_us);
    if (!g_view || g_tb.state != PDOS_TB_SHOWN || row < 0 || row >= g_tb.box.nitems || core_title_ready()) {
        return 0;                                   /* C.7.2: the core's selection rules once it is ready */
    }
    g_tb.view_row = (int8_t)row;
    tb_select(row, "title_row", "R:1D05:0238", t_us);
    return 1;
}

const PdosCore *pdos_seq_core(void)
{
    return &g_core;
}

const PdosTl *pdos_seq_intro(void)
{
    return &g_intro;
}

int pdos_seq_intro_view(void)
{
    return g_view;
}

const PdosTl *pdos_seq_birth(void)
{
    return &g_birth;
}

const PdosTl *pdos_seq_birth_post(void)
{
    return &g_post;
}

/* ---- extension UX3 (begin; pdos_seq.h); extension UX5: DOS Birth only; extension UX5b: from its first picture ----
 * Birth's start (SeekSequence ra 11E0:01AA, birth_start) turns the Birth view on while page 0 still shows the title
 * (or Customize World's screen): DOS fades that screen to black (O7:1A39) before O7:1A59 copies the first picture
 * under the black DAC.  So the square shape starts at that copy, on a black frame (pdos_birth_pictured; g_birth's,
 * kept when the core's Birth end abandons it, C.8.8), never on the fading title; a Birth abandoned before its first
 * picture (the post-Birth fade then fades the title) keeps the option throughout. */
int pdos_seq_square_scene(void)
{
    return g_bview && pdos_birth_pictured(&g_birth) && !pdos_setup_shown();   /* to the setup page */
}
/* ---- extension UX3 (end) ---- */

int pdos_seq_birth_view(void)
{
    return g_bview;
}

int pdos_seq_config_errors(void)
{
    return g_config_errors;
}
