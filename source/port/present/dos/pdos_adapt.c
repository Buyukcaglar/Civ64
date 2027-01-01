/*
 * pdos_adapt.c - the DOS profile's filter stage (pdos_adapt.h; extension D4c1; design
 * docs/verify/ext-d1-draft-C.md C.12).  The pairing tables (C.12.2), the DOS-form key classes (C.12.3), the
 * row choice over pdos_adapt_tab.c, the decisions' events, the view actions and the step resolution
 * (C.12.5, C.12.6, C.14).  The steps that wait for a core state go to the pending translations (pdos_pend.h,
 * extension D4c2), the default queue.  The review fixes of extension D4cF (pdos_adapt.h: R2 box repeats, R5
 * the capture loss's release, R6 OWN repeats and pdos_adapt_key_down; the user's direction on D4-3, which
 * also settles R3, extended by the user to Alt and the lock keys: a Ctrl, Shift, Alt, Caps Lock, Num Lock or
 * Scroll Lock press on the N canvas is PDOS_AA_MOD, consumed in the DOS intro and Birth, and cancels
 * nothing) are marked "D4cF".  Extension D5K (the user's D5-6 report of 2026-10-16): while the core's setup MenuZ
 * has no keyboard focus, the mouse form of the keys it would ignore (pdos_adapt.h; key_mouse, the RETURN and LETTER
 * acts in pdos_adapt_resolve).  Reads the sequencer (pdos_seq.h) and the emulation through
 * w16q_* only
 * (under CIV_OBSERVER); writes presentation memory only; returns events, never posts (O4, I1); never draws a
 * random number and never reads g_randSeed (P0).  Portable C.
 * Extension D6f (pdos_adapt.h; C.12.8, C.15.4 case 13): frame 2's scenes (def_ascene), its point mapping inside the
 * DOS drop-downs (a_mapped), the acts CTRL, MENU and WND, I-menu on frame-2 points, dialog 145's Help, and a drag's
 * release decided at its press's frame.
 */
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "host.h"
#include "pdos_adapt.h"
#include "pdos_common.h"
#include "pdos_compose.h"
#include "pdos_fce.h"                  /* extension FCE */
#include "pdos_intro.h"
#include "pdos_mouse.h"
#include "pdos_pend.h"
#include "pdos_rdlg.h"                  /* extension D7f */
#include "pdos_reskin.h"
#include "pdos_scn_city.h"              /* extension D7d */
#include "pdos_scn_cityview.h"          /* extension D7e */
#include "pdos_scn_custom.h"
#include "pdos_scn_fame.h"
#include "pdos_scn_init.h"
#include "pdos_scn_news.h"                    /* extension D7i */
#include "pdos_scn_palace.h"                  /* extension D7j */
#include "pdos_scn_pedia.h"                   /* extension D7h */
#include "pdos_scn_space.h"                   /* extension D7l */
#include "pdos_scn_report.h"            /* extension D7a */
#include "pdos_scn_setup.h"
#include "pdos_seq.h"
#include "pdos_tl.h"
#include "pdos_ui.h"
#include "w16_obs.h"

/* virtual keys (windows.h 3.1), the produced Return (C.12.3) and MK_LBUTTON */
#define VK_BACK_ 0x08u
#define VK_RETURN_ 0x0Du
#define VK_SHIFT_ 0x10u
#define VK_CONTROL_ 0x11u
#define VK_MENU_ 0x12u
#define VK_CAPITAL_ 0x14u
#define VK_ESCAPE_ 0x1Bu
#define VK_SPACE_ 0x20u
#define VK_LEFT_ 0x25u
#define VK_UP_ 0x26u
#define VK_RIGHT_ 0x27u
#define VK_DOWN_ 0x28u
#define VK_INSERT_ 0x2Du
#define VK_DELETE_ 0x2Eu
#define VK_NUMLOCK_ 0x90u
#define VK_SCROLL_ 0x91u
#define SCAN_RETURN 0x1Cu
#define CH_RETURN 0x800Du
#define SCAN_SPACE 0x39u               /* extension D5d: I-text's Ins (C.12.7) */
#define CH_SPACE 0x8020u
#define SCAN_LEFT 0x14Bu               /* Left: scan 4Bh, extended */
#define CH_DEL 0x7Fu                   /* not a printable character (O23:063E..0649 take 20h..7Fh; Windows: Ctrl+Back) */
#define MK_LBUTTON_ 0x0001u
#define MK_SHIFT_ 0x0004u
#define MK_CONTROL_ 0x0008u
#define ID_OK_ 0x65u                   /* extension D5K: a MenuZ dialog's OK (GetDItem 65h, 1220:0609, 0786) */
/* extension D6f (C.12.8): the produced Ctrl and Alt (PC scan codes 1Dh, 38h), F1..F10, the digits' scan codes */
#define SCAN_CONTROL 0x1Du
#define SCAN_ALT 0x38u
#define VK_F1_ 0x70u
#define VK_F10_ 0x79u
#define VK_A_ 0x41u                    /* extension D6fS-b */
#define VK_C_ 0x43u
#define VK_G_ 0x47u
#define VK_H_ 0x48u
#define VK_O_ 0x4Fu                    /* extension D6fS-b */
#define VK_Q_ 0x51u
#define VK_V_ 0x56u
#define VK_W_ 0x57u                    /* extension D6fS-b */
#define CMD_SOUND 109                  /* MENU 128: Options > Sound (resources.md) */
#define CMD_QUIT 115                   /* File > Quit */
#define GROUP_FILE 1                   /* the File menu: commands 1xx (pdos_reskin_menu_path's title group) */
#define GROUP_ORDERS 3                 /* extension D6fS-b: Orders 3xx, Advisors 4xx, World 5xx, Civilopedia 6xx */
#define GROUP_ADVISORS 4
#define GROUP_WORLD 5
#define GROUP_PEDIA 6
#define MENU_LETTERS 4                 /* a menu path's letters: 8 events with the user's Alt, 6 + Alt's 2 without */

/* the core's MenuZ globals (civ_layout.h; read by MenuZSubclassWndProc 1220:13D4..1433) */
#define VA_MENU_SELECTION 0x12B0009Cu  /* g_menuSelection */
#define VA_MENU_DISABLED 0x12D824DAu   /* g_menuDisabledMask */
#define VA_MENU_COUNT 0x12D844FEu      /* g_menuItemCount */
#define VA_MENU_WINDOWS 0x1420B3E8u    /* g_menuItemWindows[]: the item controls' handles */

/* the PC keyboard's scan codes (set 1) of the letters a..z, for a produced letter's key (C.12.3) */
static const uint8_t g_letter_scan[26] = {0x1E, 0x30, 0x2E, 0x20, 0x12, 0x21, 0x22, 0x23, 0x17,
                                          0x24, 0x25, 0x26, 0x32, 0x31, 0x18, 0x19, 0x10, 0x13,
                                          0x1F, 0x14, 0x16, 0x2F, 0x11, 0x2D, 0x15, 0x2C};
/* extension D6f: the scan codes of the digits 0..9 (set 1: '1'..'9' 02h..0Ah, '0' 0Bh) */
static const uint8_t g_digit_scan[10] = {0x0B, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08, 0x09, 0x0A};

/* ---- the pairing tables (C.12.2) ----------------------------------------------------------------------- */
enum { FD_NONE = 0, FD_PASS, FD_CONSUME, FD_MAP, FD_PAIRS, FD_DRAG, FD_ELSEWHERE };
typedef struct Fd {
    uint8_t down;                    /* a press seen, its release not yet */
    uint8_t dec;                     /* FD_*: the press's decision */
    uint8_t frame;                   /* the press's frame */
    uint8_t has_pt;                  /* x, y hold a virtual-screen point */
    uint8_t rep;                     /* D4cF (R2): an Up or Down press a title-box row decided: its frame-1
                                        repeats are decided again (box_repeat) */
    uint8_t own;                     /* D4cF (R6): a key press that is a translation's OWN step: its repeats
                                        are consumed on every frame */
    int16_t x, y;                    /* FD_PASS: where the press was posted; FD_ELSEWHERE: the press's or last
                                        move's point (frames 0 and 3) */
    uint16_t vk2, scan2;             /* FD_MAP: the produced key */
} Fd;
static Fd g_key[256];
static Fd g_btn[2];                  /* left, right */

static PdosAdaptHooks g_h;
static PdosPendOps g_pend = {pdos_pend_start, pdos_pend_cancel};   /* D4c2's queue until a test sets another */
static PdosAdaptLogFn g_log;
static void *g_log_ctx;
static const PdosAdaptRow *g_last;
static uint32_t g_actions;

/* ---- the defaults of the hooks --------------------------------------------------------------------------- */
static uint64_t def_now(void)
{
#if CIV_OBSERVER
    return w16q_now_us();
#else
    return 0u;
#endif
}

static int title_ready(const PdosCore *c)
{
    return c->mz_active && c->mz_ready && c->mz_kind == PDOS_MZ_TITLE && c->mz_sel >= 0;
}

/* extension D5c (C.12.7): the setup page's scene: its step's bit, its box and row map; the core in its Birth
 * (T4), its setup MenuZ ready at the page's step, or neither */
static void setup_scene(const PdosCore *c, PdosAdaptSc *sc)
{
    int n = 0;
    int ncore = 0;
    const PdosMenuBox *b = pdos_ui_box(PDOS_BOX_SETUP);
    const int8_t *map = pdos_setup_row_items(&n, &ncore);
    int st = pdos_setup_step();
    if (pdos_setup_phase() == PDOS_SP_TEXT) {   /* extension D5d: a name page (I-text, C.12.7) */
        sc->scene = PDOS_AS_TEXT;
        sc->core = (uint8_t)(c->scene == PDOS_CS_SETUP && c->text_active && c->setup_step == st && c->edit_wnd != 0u &&
                                     c->edit_focus
                                 ? PDOS_AC_READY
                                 : PDOS_AC_WAIT);
        return;
    }
    if (b == NULL || map == NULL) {
        sc->scene = PDOS_AS_SRESULT;            /* a result screen: no box */
        return;
    }
    sc->scene = (uint16_t)(st == 0 ? PDOS_AS_SETUP0 : st == 1 ? PDOS_AS_SETUP1 : PDOS_AS_SETUP2);
    sc->box = b;
    sc->rmap = map;
    sc->nrmap = (int16_t)n;
    sc->ncore = (int16_t)ncore;
    sc->core = (uint8_t)(c->scene == PDOS_CS_BIRTH ? PDOS_AC_INTRO
                         : (c->mz_active && c->mz_ready && c->mz_kind == PDOS_MZ_SETUP && c->mz_sel >= 0 &&
                            c->setup_step == st)
                             ? PDOS_AC_READY
                             : PDOS_AC_WAIT);
    if (sc->core == PDOS_AC_READY) {            /* D5cR: the core's selection without a row (Custom., item 0) */
        int r;
        sc->bar_off = 1u;
        for (r = 0; r < n; r++) {
            if (map[r] == c->mz_sel) {
                sc->bar_off = 0u;
            }
        }
    }
}

/* extension D5e (C.12.7): the Customize question's scene: its bit (the fourth's own), its box and row map, the
 * question; the core READY while dialog 143 is open and its help dialog is not */
static void custom_scene(const PdosCore *c, PdosAdaptSc *sc)
{
    int n = 0;
    const int8_t *map = pdos_custom_rows(&n);
    int q = pdos_custom_q();
    sc->scene = q == PDOS_CUSTOM_QUESTIONS - 1 ? PDOS_AS_CUSTOM3 : PDOS_AS_CUSTOM;
    sc->box = pdos_custom_box();
    sc->rmap = sc->box != NULL ? map : NULL;
    sc->nrmap = (int16_t)(sc->box != NULL ? n : 0);
    sc->cq = (int8_t)q;
    sc->core = (uint8_t)(sc->box != NULL && c->scene == PDOS_CS_CUSTOM && c->dlg_custom != 0u &&
                                 pdos_custom_help_wnd() == 0u
                             ? PDOS_AC_READY
                             : PDOS_AC_WAIT);
}

/* ---- extension D7f: the scene of a box of pdos_rdlg.h on top of `canvas`: I-menu (PDOS_AS_RLIST) for the lists, the
 * buy question and the unit stack, I-text (PDOS_AS_TEXT) for the city-name entry; the core READY while the dialog is
 * active (the buy box: its MenuZ in its input loop; the entry: its EDIT focused).  1 when one is on top ---- */
static int rlist_scene(int canvas, PdosAdaptSc *sc)
{
    uint16_t dlg = 0u;
    int ready = 0;
    int kind = pdos_rdlg_top(canvas, &dlg, &ready);
    if (kind == PDOS_RL_NONE) {
        return 0;
    }
    /* extension D7g2: a note is I-wait, PDOS_AS_NOTE (its own rows: Return passes, any other key or a left press
       becomes Return, which closes the core's dialog 135) */
    sc->scene = kind == PDOS_RL_ENTRY ? PDOS_AS_TEXT : kind == PDOS_RL_NOTE ? PDOS_AS_NOTE : PDOS_AS_RLIST;
    sc->core = (uint8_t)(ready ? PDOS_AC_READY : PDOS_AC_WAIT);
    sc->r_hwnd = dlg;
    sc->box = (kind == PDOS_RL_ENTRY || kind == PDOS_RL_STACK || kind == PDOS_RL_NOTE) ? NULL : pdos_r_box(dlg);
    return 1;
}

/* C.12.1: the DOS view at the sync's instant (every live timeline run to it first) */
static void def_scene(uint64_t now_us, PdosAdaptSc *sc)
{
    const PdosCore *c;
    const PdosTl *in;
    int tb;
    pdos_seq_advance(now_us);
    c = pdos_seq_core();
    in = pdos_seq_intro();
    sc->scene = PDOS_AS_NONE;
    sc->box = NULL;
    sc->core = (uint8_t)(c->scene == PDOS_CS_INTRO ? PDOS_AC_INTRO
                         : title_ready(c)          ? PDOS_AC_READY
                                                   : PDOS_AC_WAIT);
    if (pdos_seq_intro_view() && pdos_tl_running(in)) {
        int ph = pdos_intro_phase(in);          /* OPT-GFX-PC98-03: DOS's program or the PC-98's */
        if (ph == PDOS_INTRO_PH_DISSOLVE) {
            sc->scene = PDOS_AS_DISSOLVE;       /* waiting in G#10 (O2:0B8B) */
        } else if (ph == PDOS_INTRO_PH_PAN) {
            sc->scene = PDOS_AS_PAN;            /* a key now is read at O2:09D7 (C.6.4) */
        } else {
            sc->scene = PDOS_AS_LATE;
        }
        return;
    }
    {
        uint16_t pd = 0u;
        int ps = pdos_pedia_state(&pd);         /* extension D7h: the DOS Civilopedia (I-pedia), over every box */
        if (ps != PDOS_PEDIA_S_OFF) {
            sc->scene = PDOS_AS_PEDIA;
            sc->r_hwnd = pd;
            sc->core = (uint8_t)(ps == PDOS_PEDIA_S_INDEX                             ? PDOS_AC_READY
                                 : ps == PDOS_PEDIA_S_PAGE || ps == PDOS_PEDIA_S_TURN ? PDOS_AC_INTRO
                                                                                  : PDOS_AC_WAIT);
            return;
        }
    }
    if (rlist_scene(PDOS_CV_N, sc)) {
        return;                                 /* extension D7f: a DOS list, entry, production, buy or stack box */
    }
    if (pdos_news_waits()) {                    /* extension D7i: the discovery, New Cabinet, the newspaper over an N
                                                   scene, the quiz but its answers (I-wait: any key, a left press at
                                                   class X; DOS: R:1459:0918 at R:0ADE:1994, O5:1D0B, O16:049F;
                                                   the newspaper's box R:1D05:0018 at O21:03F7); first: the quiz's
                                                   answers box stays drawn after them (O16:0442) */
        sc->scene = PDOS_AS_WAIT;
        sc->x_hwnd = pdos_news_wnd();
        return;
    }
    {
        uint16_t rh = 0u;
        const PdosMenuBox *rb = pdos_reskin_menu(&rh);    /* extension D5b: a re-skinned box on top (C.12.5) */
        if (rb != NULL) {
            sc->scene = PDOS_AS_RMENU;
            sc->box = rb;
            sc->r_hwnd = rh;
            sc->core = (uint8_t)(c->mz_active && c->mz_ready && c->mz_dlg == rh && c->mz_sel >= 0 ? PDOS_AC_READY
                                                                                                : PDOS_AC_WAIT);
            if (pdos_reskin_advice_box(rh)) {
                sc->core = PDOS_AC_ADVICE;      /* extension D7g: the recommendation (I-menu/advice) */
            }
            return;
        }
    }
    if (pdos_fame_shown()) {                    /* extension D5f: the Hall of Fame (I-wait, C.12.7 class X) */
        sc->scene = PDOS_AS_FAME;
        sc->x_hwnd = pdos_fame_wnd();
        return;
    }
    if (pdos_report_shown() && pdos_report_info_wait()) {   /* extension D7b: Intelligence's wait for INFO
                                                               (I-report/info, C.14.2 class P) */
        sc->scene = PDOS_AS_REPORT_INFO;
        sc->x_hwnd = pdos_report_wnd();
        return;
    }
    if (pdos_report_active()) {                 /* extension D7a: an O14 report (I-report, C.12.7 class X);
                                                   extension D7c: also a quiet one (no N frame) */
        sc->scene = PDOS_AS_REPORT;
        sc->x_hwnd = pdos_report_wnd();
        return;
    }
    if (pdos_palace_shown()) {                  /* extension D7j: the palace (I-palace: class W, X) */
        int ph = pdos_palace_phase();
        sc->scene = PDOS_AS_PALACE;
        sc->x_hwnd = pdos_palace_wnd();
        sc->core = (uint8_t)(ph == PDOS_PALACE_SELECT ? PDOS_AC_READY : ph == PDOS_PALACE_BUSY ? PDOS_AC_INTRO
                                                                                               : PDOS_AC_WAIT);
        return;
    }
    if (pdos_cityview_shown()) {                /* extension D7e: the city view, the founding, an animation (I-wait:
                                                   any key, a left press at class X; DOS: R:1459:0918, kbhit) */
        sc->scene = PDOS_AS_WAIT;
        sc->x_hwnd = pdos_cityview_wnd();
        return;
    }
    if (pdos_city_shown()) {                    /* extension D7d: the DOS city screen (I-city, C.12.7 class W) */
        sc->scene = PDOS_AS_CITY;
        sc->x_hwnd = pdos_city_wnd();
        return;
    }
    if (pdos_space_shown()) {                   /* extension D7l: the spaceship screen (I-space: clicks) */
        sc->scene = PDOS_AS_SPACE;
        sc->x_hwnd = pdos_space_wnd();
        sc->l_hwnd = pdos_space_launch_wnd();
        sc->core = (uint8_t)(pdos_space_waiting() ? PDOS_AC_READY : PDOS_AC_WAIT);
        return;
    }
    if (pdos_space_arrive_shown()) {            /* extension D7l2: the spaceship arrival (I-wait, C.12.7 class X: its
                                                   window, or the palace window for another civilization's ship) */
        sc->scene = PDOS_AS_WAIT;
        sc->x_hwnd = pdos_space_arrive_wnd();
        return;
    }
    switch (pdos_custom_phase()) {              /* extension D5e: Customize World (C.12.7 I-custom) */
    case PDOS_CU_FADE:
        sc->scene = PDOS_AS_CFADE;
        return;
    case PDOS_CU_HELP:
        sc->scene = PDOS_AS_HELP;
        return;
    case PDOS_CU_ASK:
        if (pdos_custom_help_wnd() != 0u) {
            sc->scene = PDOS_AS_HELP;           /* the core's note open without a DOS help screen (O4:0045: DOS asks
                                                   again at once): the next key or press closes it */
            return;
        }
        custom_scene(c, sc);
        return;
    default:
        break;
    }
    tb = pdos_seq_title_state();
    if (tb == PDOS_TB_SHOWN) {
        sc->scene = PDOS_AS_BOX;
        sc->box = pdos_seq_title_box();
    } else if (tb == PDOS_TB_CHOSEN) {
        sc->scene = PDOS_AS_CHOSEN;
        sc->box = pdos_seq_title_box();
    } else if (tb == PDOS_TB_HOLD) {
        sc->scene = PDOS_AS_HOLD;
    } else if (pdos_seq_setup_fade()) {
        sc->scene = PDOS_AS_SFADE;              /* extension D5c: the post-Birth fade (C.8.8, C.12.7) */
    } else if (pdos_init_shown()) {
        sc->scene = PDOS_AS_WAIT;               /* extension D5d: dialog 151 (I-wait, C.12.7, C.14.3 class X) */
        sc->x_hwnd = pdos_init_wnd();
    } else if (pdos_setup_shown()) {
        setup_scene(c, sc);                     /* extension D5c: the setup pages (C.12.7) */
    } else if (pdos_seq_birth_view() && c->scene == PDOS_CS_BIRTH) {
        sc->scene = PDOS_AS_BIRTH;
    }
    if (sc->scene == PDOS_AS_BOX && sc->box == NULL) {
        sc->scene = PDOS_AS_NONE;
    }
}

/* extension D6f (C.12.8): the A view at the sync's instant: the menu loop (I-menubar), a re-skinned box on top of the
 * A canvas (I-menu, the message box), the menu bar's window active (I-play), else I-pass */
static void def_ascene(uint64_t now_us, PdosAdaptSc *sc)
{
#if CIV_OBSERVER
    static W16qMenu ms;
    const PdosCore *c;
    uint16_t top;
    uint16_t bar = 0u;
    int kind = 0;
    pdos_seq_advance(now_us);
    c = pdos_seq_core();
    sc->scene = PDOS_AS_ANONE;
    sc->core = PDOS_AC_WAIT;
    if (w16q_menu_state(&ms)) {
        sc->scene = PDOS_AS_AMENU;              /* the drop-downs (pdos_reskin's) follow the loop */
        sc->box = pdos_reskin_drop_top(&sc->r_hwnd);   /* extension D6fS-b: the deepest, the DOS box in its loop */
        return;
    }
    if (rlist_scene(PDOS_CV_A, sc)) {
        return;                                 /* extension D7f: a D7f box on top of the A canvas */
    }
    top = pdos_r_top_on(PDOS_CV_A, &kind);
    if (top != 0u && (kind == PDOS_RK_MENU || kind == PDOS_RK_MSGBOX)) {
        sc->box = pdos_r_box(top);
        sc->r_hwnd = top;
        if (kind == PDOS_RK_MENU) {
            sc->scene = PDOS_AS_RMENU;          /* as def_scene's, on the A canvas */
            sc->core = (uint8_t)(c->mz_active && c->mz_ready && c->mz_dlg == top && c->mz_sel >= 0 ? PDOS_AC_READY
                                                                                                  : PDOS_AC_WAIT);
            if (pdos_reskin_advice_box(top)) {
                sc->core = PDOS_AC_ADVICE;      /* extension D7g: the recommendation (I-menu/advice) */
            }
        } else {
            sc->scene = PDOS_AS_AMSG;
        }
        if (sc->box == NULL) {
            sc->scene = PDOS_AS_ANONE;
        }
        return;
    }
    if (pdos_reskin_bar_shown(&bar) && bar != 0u && w16q_active() == bar) {
        sc->scene = PDOS_AS_PLAY;               /* the map window with the bar active: the play screen */
    }
#else
    (void)now_us;
    sc->scene = PDOS_AS_ANONE;
    sc->core = PDOS_AC_WAIT;
#endif
}

static int def_on_bar(int32_t x, int32_t y)
{
    int zone = pdos_reskin_bar_zone(x, y);     /* extension D6fS-b: the DOS zones; ORDERS without a unit -2 */
    return zone == -1 ? 0 : (zone == -2 ? 2 : 1);
}

static int def_menu(PdosAdaptMenu *m)
{
    memset(m, 0, sizeof *m);
#if CIV_OBSERVER
    {
        int ok = 1;
        int i;
        int n = (int)(int16_t)w16q_rd16((vptr_t)VA_MENU_COUNT, &ok);
        m->sel = (int)(int16_t)w16q_rd16((vptr_t)VA_MENU_SELECTION, &ok);
        m->disabled = w16q_rd16((vptr_t)VA_MENU_DISABLED, &ok);
        if (!ok || n <= 0) {
            return 0;
        }
        m->n = n > PDOS_ADAPT_ITEMS ? PDOS_ADAPT_ITEMS : n;
        for (i = 0; i < m->n; i++) {
            W16qWnd w;
            m->hwnd[i] = w16q_rd16((vptr_t)(VA_MENU_WINDOWS + 2u * (uint32_t)i), &ok);
            if (m->hwnd[i] != 0u && w16q_wnd(m->hwnd[i], &w)) {
                m->first[i] = (uint8_t)w.text[0];
            }
        }
        return ok;
    }
#else
    return 0;
#endif
}

static uint16_t def_movie(void)
{
    return pdos_seq_core()->movie_wnd;
}

static uint64_t h_now(void)
{
    return g_h.now_us != NULL ? g_h.now_us() : def_now();
}

static void h_scene(uint64_t now_us, PdosAdaptSc *sc)
{
    memset(sc, 0, sizeof *sc);
    if (g_h.scene != NULL) {
        g_h.scene(now_us, sc);
    } else {
        def_scene(now_us, sc);
    }
    sc->frame = PDOS_EVF_N;
}

/* extension D6f: frame 2's scene (the A canvas) */
static void h_ascene(uint64_t now_us, PdosAdaptSc *sc)
{
    memset(sc, 0, sizeof *sc);
    if (g_h.ascene != NULL) {
        g_h.ascene(now_us, sc);
    } else {
        def_ascene(now_us, sc);
    }
    sc->frame = PDOS_EVF_A;
}

/* the scene of an action on frame f (1 or 2) */
static void scene_of(int f, uint64_t now_us, PdosAdaptSc *sc)
{
    if (f == PDOS_EVF_A) {
        h_ascene(now_us, sc);
    } else {
        h_scene(now_us, sc);
    }
}

static int h_menu_mouse(int type, int held, int32_t x, int32_t y, int16_t *mx, int16_t *my, int *reopen)
{
    return g_h.menu_mouse != NULL ? g_h.menu_mouse(type, held, x, y, mx, my, reopen)
                                  : pdos_reskin_menu_mouse(type, held, x, y, mx, my, reopen);
}

/* extension D6fS-b */
static int h_menu_choice(int16_t *x, int16_t *y, int *reopen)
{
    return g_h.menu_choice != NULL ? g_h.menu_choice(x, y, reopen) : pdos_reskin_menu_choice(x, y, reopen);
}

static void h_reopen_hold(void)
{
    if (g_h.reopen_hold != NULL) {
        g_h.reopen_hold();
    } else {
        pdos_reskin_reopen_hold();
    }
}

static int h_orders(void)
{
    return g_h.orders != NULL ? g_h.orders() : pdos_reskin_orders_box();
}

static int h_menu_path(int cmd, uint8_t *letters, int max)
{
    return g_h.menu_path != NULL ? g_h.menu_path(cmd, letters, max) : pdos_reskin_menu_path(cmd, letters, max);
}

static uint16_t h_help_wnd(uint16_t box)
{
    return g_h.help_wnd != NULL ? g_h.help_wnd(box) : pdos_reskin_help_wnd(box);
}

static int h_on_bar(int32_t x, int32_t y)
{
    return g_h.on_bar != NULL ? g_h.on_bar(x, y) : def_on_bar(x, y);
}

static int h_esc_item(uint16_t box)
{
    return g_h.esc_item != NULL ? g_h.esc_item(box) : pdos_reskin_escape_item(box);
}

/* ---- extension D7d: the DOS city screen's decision (pdos_scn_city.h) ---- */
static void h_city(int press, unsigned vk, unsigned ch, int32_t x, int32_t y, uint64_t t_us, PdosCityIn *out)
{
    if (g_h.city != NULL) {
        memset(out, 0, sizeof *out);
        g_h.city(press, vk, ch, x, y, t_us, out);
    } else if (press == 0) {
        pdos_city_key(vk, ch, t_us, out);
    } else {
        pdos_city_press(press == 2, x, y, t_us, out);
    }
}
/* ---- end of extension D7d ---- */

/* ---- extension D7f: the DOS boxes' decisions, geometry and translation points (pdos_rdlg.h), or the hooks ---- */
static void h_rd_decide(int kind, int frame, unsigned vk, unsigned ch, int alt, int right, int32_t x, int32_t y,
                        uint16_t dlg, int row, PdosRdIn *out)
{
    memset(out, 0, sizeof *out);
    if (g_h.rd_decide != NULL) {
        g_h.rd_decide(kind, frame, vk, ch, alt, right, x, y, dlg, row, out);
    } else if (kind == 0) {
        pdos_rdlg_key(frame == PDOS_FRAME_A ? PDOS_CV_A : PDOS_CV_N, vk, ch, alt, out);
    } else if (kind == 1) {
        pdos_rdlg_press(frame, right, x, y, out);
    } else {
        pdos_rdlg_choose(dlg, row, right, out);
    }
}

static int h_rd_hit(int frame, uint16_t dlg, int32_t x, int32_t y, int *row, int *item)
{
    return g_h.rd_hit != NULL ? g_h.rd_hit(frame, dlg, x, y, row, item) : pdos_rdlg_hit(frame, dlg, x, y, row, item);
}

static void h_rd_view_row(uint16_t dlg, int row)
{
    if (g_h.rd_view_row != NULL) {
        (void)g_h.rd_view_row(dlg, row);
    } else {
        (void)pdos_rdlg_view_row(dlg, row);
    }
}

static int h_rd_lb_pick(int k, PdosRdStep *out, int room)
{
    return g_h.rd_lb_pick != NULL ? g_h.rd_lb_pick(k, out, room) : pdos_rdlg_lb_pick(k, out, room);
}

static int h_rd_point(int what, int row, int16_t *x, int16_t *y)
{
    if (g_h.rd_point != NULL) {
        return g_h.rd_point(what, row, x, y);
    }
    return what == 0 ? pdos_rdlg_help_point(x, y) : pdos_rdlg_stack_point(row, x, y);
}
/* ---- end of extension D7f ---- */

/* ---- extension D7h: the DOS Civilopedia's decision (pdos_scn_pedia.h), or the hook ---- */
static void h_pedia(int kind, unsigned vk, int right, int32_t x, int32_t y, uint64_t t_us, PdosRdIn *out)
{
    memset(out, 0, sizeof *out);
    if (g_h.pedia != NULL) {
        g_h.pedia(kind, vk, right, x, y, t_us, out);
    } else {
        pdos_pedia_decide(kind, vk, right, x, y, t_us, out);
    }
}

static void h_view_key(uint64_t t_us, int code)
{
    if (g_h.view_key != NULL) {
        g_h.view_key(t_us, code);
    } else {
        pdos_seq_view_key(t_us, code);
    }
}

static void h_view_row(uint64_t t_us, int row)
{
    if (g_h.view_row != NULL) {
        (void)g_h.view_row(t_us, row);
    } else {
        (void)pdos_seq_title_view_row(t_us, row);
    }
}

/* extension D5b: the R elements' hit geometry (B 11.4) and the re-skinned box's own highlight (C.12.5) */
static int h_r_hit(int frame, int32_t x, int32_t y, PdosRHit *out)
{
    int k = frame == PDOS_EVF_A ? PDOS_FRAME_A : PDOS_FRAME_N;   /* extension D6f: frame 2's hit geometry */
    return g_h.r_hit != NULL ? g_h.r_hit(k, x, y, out) : pdos_r_hit(k, x, y, out);
}

static void h_r_view(uint16_t hwnd, int row)
{
    if (g_h.r_view_row != NULL) {
        (void)g_h.r_view_row(hwnd, row);
    } else {
        (void)pdos_reskin_view_row(hwnd, row);
    }
}

/* extension D5c: the setup page's own row (C.12.7) and its MenuZ dialog's Go Back */
static void h_setup_view(uint64_t t_us, int row)
{
    if (g_h.setup_view_row != NULL) {
        (void)g_h.setup_view_row(t_us, row);
    } else {
        (void)pdos_seq_setup_view_row(t_us, row);
    }
}

static uint16_t h_goback(void)
{
    return g_h.goback != NULL ? g_h.goback() : pdos_setup_goback_wnd();
}

/* extension D5e: dialog 143's control and the Customize view's next question (the timelines to t first) */
static uint16_t h_custom_ctl(uint16_t id)
{
    return g_h.custom_ctl != NULL ? g_h.custom_ctl(id) : pdos_custom_ctl(id);
}

static void h_custom_next(uint64_t t_us)
{
    if (g_h.custom_next != NULL) {
        (void)g_h.custom_next(t_us);
    } else {
        pdos_seq_advance(t_us);
        (void)pdos_custom_next(t_us);
    }
}

static int is_custom(const PdosAdaptSc *sc)
{
    return (sc->scene & (PDOS_AS_CUSTOM | PDOS_AS_CUSTOM3)) != 0u;
}

/* extension D5P (c): the DOS title box shows no row: the core's selection is its Quit item (selected in the Windows
 * graphics), which has no DOS row (pdos_seq.h): Return and Space choose nothing, Up and Down let the core's MenuZ
 * move to a DOS item */
static int title_nobar(const PdosAdaptSc *sc)
{
    return sc->scene == PDOS_AS_BOX && sc->box != NULL && sc->box->sel < 0;
}

static int is_setup(const PdosAdaptSc *sc)
{
    return (sc->scene & PDOS_AS_SETUP) != 0u;
}

/* the core's item of a box row: the row itself except on a setup page (its row map) */
static int map_row(const PdosAdaptSc *sc, int row)
{
    if (sc->rmap == NULL) {
        return row;
    }
    return (row >= 0 && row < sc->nrmap) ? sc->rmap[row] : -1;
}

/* the row under a frame-1 point of the scene's box (-1: none, or disabled): the title box's model row, or
 * for a re-skinned box (D5b) pdos_r_hit's row on that box; *item gets the core's item (the title's row is its
 * item) */
static int box_row_at(const PdosAdaptSc *sc, int16_t x, int16_t y, int *item)
{
    int dis = 0;
    int row = -1;
    *item = -1;
    if (sc->scene == PDOS_AS_RLIST) {
        int it = -1;                                  /* extension D7f: the DOS box's row (pdos_rdlg_hit) */
        if (h_rd_hit(sc->frame == PDOS_EVF_A ? PDOS_FRAME_A : PDOS_FRAME_N, sc->r_hwnd, x, y, &row, &it)) {
            *item = it;
            return row;
        }
        return -1;
    }
    if (sc->scene == PDOS_AS_RMENU || sc->scene == PDOS_AS_AMSG) {
        PdosRHit hit;                                 /* extension D6f: on the scene's canvas; a message box's row */
        if (h_r_hit(sc->frame, x, y, &hit) && hit.hwnd == sc->r_hwnd && hit.row >= 0 && !hit.disabled) {
            row = hit.row;
            *item = sc->scene == PDOS_AS_AMSG ? (int)hit.ctl : hit.item;   /* AMSG: the button's window */
        }
    } else if ((sc->scene == PDOS_AS_BOX || is_setup(sc)) && sc->box != NULL) {
        row = pdos_menubox_row(sc->box, x, y, &dis);  /* R:1D05:018A..01B7 */
        if (row < 0 || dis) {
            row = -1;
        }
        *item = map_row(sc, row);                     /* D5c: the setup page's row map */
    }
    return row;
}

/* the view highlight of the scene's box: the title box's (pdos_seq) or the re-skinned box's own (D5b) */
static void h_box_view(const PdosAdaptSc *sc, uint64_t now_us, int row)
{
    if (sc->scene == PDOS_AS_RLIST) {
        h_rd_view_row(sc->r_hwnd, row);               /* extension D7f: the DOS box's own bar */
        return;
    }
    if (sc->scene == PDOS_AS_RMENU || sc->scene == PDOS_AS_AMSG || sc->scene == PDOS_AS_AMENU) {
        h_r_view(sc->r_hwnd, row);                    /* extension D6fS-b: the deepest drop-down's (ruling H2) */
    } else if (is_setup(sc)) {
        h_setup_view(now_us, row);                    /* extension D5c */
    } else {
        h_view_row(now_us, row);
    }
}

static int h_menu(PdosAdaptMenu *m)
{
    if (g_h.menu != NULL) {
        memset(m, 0, sizeof *m);
        return g_h.menu(m);
    }
    return def_menu(m);
}

static uint16_t h_movie(void)
{
    return g_h.movie != NULL ? g_h.movie() : def_movie();
}

static int h_point(int cls, uint16_t hwnd, int32_t lx, int32_t ly, int16_t *sx, int16_t *sy)
{
    return g_h.point != NULL ? g_h.point(cls, hwnd, lx, ly, sx, sy) : pdos_mouse_point(cls, hwnd, lx, ly, sx, sy);
}

/* extension D5K: the core's setup MenuZ in its input loop without the keyboard focus, its dialog's OK point and an x
 * outside the OK's window at that y (left of it, else right of it) */
static int def_unfocused(int16_t *x, int16_t *y, int16_t *off_x)
{
#if CIV_OBSERVER
    const PdosCore *c = pdos_seq_core();
    uint16_t h;
    if (w16q_focus() != 0u || !c->mz_active || !c->mz_ready || c->mz_kind != PDOS_MZ_SETUP || c->mz_dlg == 0u) {
        return 0;
    }
    for (h = w16q_wnd_first(c->mz_dlg); h != 0u; h = w16q_wnd_next(h)) {
        W16qWnd w;
        if (w16q_wnd(h, &w) && w.id == ID_OK_) {
            if (!w.enabled || !w.shown || !h_point(PDOS_I5_C, h, 0, 0, x, y)) {
                return 0;
            }
            *off_x = (int16_t)(w.wr.l > 0 ? w.wr.l - 1 : w.wr.r);
            return 1;
        }
    }
    return 0;
#else
    (void)x;
    (void)y;
    (void)off_x;
    return 0;
#endif
}

static int h_unfocused(int16_t *x, int16_t *y, int16_t *off_x)
{
    return g_h.unfocused != NULL ? g_h.unfocused(x, y, off_x) : def_unfocused(x, y, off_x);
}

void pdos_adapt_set_hooks(const PdosAdaptHooks *h)
{
    if (h != NULL) {
        g_h = *h;
    } else {
        memset(&g_h, 0, sizeof g_h);
    }
}

void pdos_adapt_set_pend(const PdosPendOps *ops)
{
    if (ops != NULL) {
        g_pend = *ops;
    } else {
        memset(&g_pend, 0, sizeof g_pend);
    }
}

void pdos_adapt_set_log(PdosAdaptLogFn fn, void *ctx)
{
    g_log = fn;
    g_log_ctx = ctx;
}

const PdosAdaptRow *pdos_adapt_last_row(void)
{
    return g_last;
}

uint32_t pdos_adapt_actions(void)
{
    return g_actions;
}

void pdos_adapt_reset(void)
{
    memset(g_key, 0, sizeof g_key);
    memset(g_btn, 0, sizeof g_btn);
    g_last = NULL;
    g_actions = 0u;
}

int pdos_adapt_key_down(unsigned vk)
{
    const Fd *f = &g_key[vk & 0xFFu];
    int i;
    if (f->down && (f->dec == FD_PASS || f->dec == FD_ELSEWHERE)) {
        return 1;                                 /* the user's press reached the core */
    }
    for (i = 0; i < 256; i++) {
        if (g_key[i].down && g_key[i].dec == FD_MAP && g_key[i].vk2 == (vk & 0xFFu)) {
            return 1;                             /* Space held: the core holds Return (C.12.3) */
        }
    }
    return 0;
}

int pdos_adapt_held_press(const HostEvent *ev, int n)
{
    int i;
    for (i = 0; i < n; i++) {
        if (ev[i].type == HOST_EV_KEYDOWN && pdos_adapt_key_down(ev[i].vk)) {
            return 1;
        }
    }
    return 0;
}

/* C.13.4: another user action cancels the active translation, on any frame */
static void cancel_pending(uint64_t now_us)
{
    if (g_pend.cancel != NULL) {
        g_pend.cancel(PDOS_PC_ACTION, now_us);
    }
}

/* ---- events -------------------------------------------------------------------------------------------- */
static HostEvent mk(uint16_t type, uint16_t vk, uint16_t scan, uint16_t ch, int16_t x, int16_t y, uint16_t b)
{
    HostEvent e;
    memset(&e, 0, sizeof e);
    e.type = type;
    e.vk = vk;
    e.scan = scan;
    e.ch = ch;
    e.x = x;
    e.y = y;
    e.buttons = b;
    e.frame = PDOS_EVF_WINDOWS;
    return e;
}

/* D4cF (the user's direction on D4-3): Ctrl, Shift, Alt, Caps Lock, Num Lock, Scroll Lock: alone none
 * stores a key in the BIOS keyboard buffer (PC fact), so the DOS kbhit (R:2045:2098) never sees them */
static int no_dos_key(unsigned vk)
{
    return vk == VK_SHIFT_ || vk == VK_CONTROL_ || vk == VK_MENU_ || vk == VK_CAPITAL_ || vk == VK_NUMLOCK_ ||
           vk == VK_SCROLL_;
}

/* D4cF (D4-3): a Ctrl or Shift press the filter consumed never reached the core, so the MK_ bits of the
 * mouse events it passes say that key is up, as the core's key state (GetKeyboardState) does */
static uint16_t seen_bits(uint16_t b)
{
    if (g_key[VK_SHIFT_].down && g_key[VK_SHIFT_].dec == FD_CONSUME) {
        b = (uint16_t)(b & ~MK_SHIFT_);
    }
    if (g_key[VK_CONTROL_].down && g_key[VK_CONTROL_].dec == FD_CONSUME) {
        b = (uint16_t)(b & ~MK_CONTROL_);
    }
    return b;
}

static HostEvent as_windows(const HostEvent *ev)
{
    HostEvent e = *ev;
    e.frame = PDOS_EVF_WINDOWS;
    e.buttons = seen_bits(e.buttons);
    return e;
}

/* extension D6f (I-menubar, C.12.8): a frame-2 mouse event as posted.  Extension D6fS-b (rulings M2 and H2): a
 * left-button event (a press, a release, a move with the button held or not) goes through pdos_reskin_menu_mouse (the
 * deepest drop-down's DOS highlight and the point the w16 menu loop gets: a row's Windows item, a point on no item,
 * a corner off the menus, the Windows title of a bar zone); a right-button event and every other point are the
 * identity.  *reopen (may be NULL): an Options row's command chosen by the release */
static HostEvent a_mapped(const HostEvent *ev, int *reopen)
{
    HostEvent e = as_windows(ev);
    int16_t x = 0;
    int16_t y = 0;
    int type = -1;
    int held = 0;
    int ro = 0;
    if (ev->type == HOST_EV_LBUTTONDOWN) {
        type = PDOS_R_MM_PRESS;
        held = 1;
    } else if (ev->type == HOST_EV_LBUTTONUP) {
        type = PDOS_R_MM_RELEASE;
    } else if (ev->type == HOST_EV_MOUSEMOVE) {
        type = PDOS_R_MM_MOVE;
        held = g_btn[0].down;
    }
    if (ev->frame == PDOS_EVF_A && type >= 0 && h_menu_mouse(type, held, ev->x, ev->y, &x, &y, &ro) != 0) {
        e.x = x;
        e.y = y;
    }
    if (reopen != NULL) {
        *reopen = ro;
    }
    return e;
}

/* extension D6fS-b (ruling 4): after an Options row's choice, the keys that open its popup again: the path to command
 * cmd but its last letter (File's letter with Alt, then Options'), as put_menu writes them; then the drop-downs are
 * held until it is open (pdos_reskin_reopen_hold).  -1: no path (the menu just closes, recorded fallback) */
static int put_reopen(HostEvent *out, int n, int max, int cmd)
{
    uint8_t letters[MENU_LETTERS];
    int k = h_menu_path(cmd, letters, MENU_LETTERS);
    int i;
    if (k < 2 || k > MENU_LETTERS || n < 0 || n + 2 * (k - 1) + 2 > max) {
        return -1;
    }
    for (i = 0; i < k - 1; i++) {
        int c = letters[i];
        uint16_t vk;
        uint16_t scan;
        if (c < 'a' || c > 'z') {
            return -1;
        }
        vk = (uint16_t)('A' + (c - 'a'));
        scan = g_letter_scan[c - 'a'];
        if (i == 0) {
            out[n++] = mk(HOST_EV_KEYDOWN, VK_MENU_, SCAN_ALT, 0u, 0, 0, 0u);
        }
        out[n++] = mk(HOST_EV_KEYDOWN, vk, scan, (uint16_t)(0x8000u | (unsigned)c), 0, 0, 0u);
        out[n++] = mk(HOST_EV_KEYUP, vk, scan, 0u, 0, 0, 0u);
        if (i == 0) {
            out[n++] = mk(HOST_EV_KEYUP, VK_MENU_, SCAN_ALT, 0u, 0, 0, 0u);
        }
    }
    h_reopen_hold();
    return n;
}

static int put_key(HostEvent *out, int n, int max, uint16_t vk, uint16_t scan, uint16_t ch)
{
    if (n < 0 || n + 2 > max) {
        return -1;
    }
    out[n] = mk(HOST_EV_KEYDOWN, vk, scan, ch, 0, 0, 0u);
    out[n + 1] = mk(HOST_EV_KEYUP, vk, scan, 0u, 0, 0, 0u);
    return n + 2;
}

/* extension D6fS-b: Alt down and up: the w16 menu loop ends at Alt's press (user_menutrack.c key: VK_MENU) */
static int put_alt(HostEvent *out, int n, int max)
{
    if (n < 0 || n + 2 > max) {
        return -1;
    }
    out[n] = mk(HOST_EV_KEYDOWN, VK_MENU_, SCAN_ALT, 0u, 0, 0, 0u);
    out[n + 1] = mk(HOST_EV_KEYUP, VK_MENU_, SCAN_ALT, 0u, 0, 0, 0u);
    return n + 2;
}

static int put_click(HostEvent *out, int n, int max, int16_t x, int16_t y)
{
    if (n < 0 || n + 3 > max) {
        return -1;
    }
    out[n] = mk(HOST_EV_MOUSEMOVE, 0u, 0u, 0u, x, y, 0u);
    out[n + 1] = mk(HOST_EV_LBUTTONDOWN, 0u, 0u, 0u, x, y, MK_LBUTTON_);
    out[n + 2] = mk(HOST_EV_LBUTTONUP, 0u, 0u, 0u, x, y, 0u);
    return n + 3;
}

static int lower(int c)
{
    return (c >= 'A' && c <= 'Z') ? c + ('a' - 'A') : c;
}

/* extension D6f (C.12.8): an accelerator's complete pair, Ctrl+key (a digit or a letter; no character: the
 * accelerator takes the key down, TranslateAccelerator, and Ctrl+digit has no translation) */
static int put_ctrl(HostEvent *out, int n, int max, int key)
{
    uint16_t vk = (uint16_t)key;
    uint16_t scan;
    if (key >= '0' && key <= '9') {
        scan = g_digit_scan[key - '0'];
    } else if (key >= 'A' && key <= 'Z') {
        scan = g_letter_scan[key - 'A'];
    } else {
        return -1;
    }
    if (n < 0 || n + 4 > max) {
        return -1;
    }
    out[n] = mk(HOST_EV_KEYDOWN, VK_CONTROL_, SCAN_CONTROL, 0u, 0, 0, 0u);
    out[n + 1] = mk(HOST_EV_KEYDOWN, vk, scan, 0u, 0, 0, 0u);
    out[n + 2] = mk(HOST_EV_KEYUP, vk, scan, 0u, 0, 0, 0u);
    out[n + 3] = mk(HOST_EV_KEYUP, VK_CONTROL_, SCAN_CONTROL, 0u, 0, 0, 0u);
    return n + 4;
}

/* extension D6f (C.12.8): the menu path of command cmd (or the bar menu of title group cmd): the letters' presses
 * with their characters (TranslateMessage's WM_SYSCHAR opens the bar menu, then each WM_CHAR is a mnemonic of the
 * loop, user_menutrack.c), the first with Alt.  The user's Alt held by the core (pdos_adapt_key_down) serves; else
 * Alt is pressed before the first letter and released after it (the loop ignores the release).  -1: no path */
static int put_menu(HostEvent *out, int n, int max, int cmd)
{
    uint8_t letters[MENU_LETTERS];
    int alt = !pdos_adapt_key_down(VK_MENU_);
    int k = h_menu_path(cmd, letters, MENU_LETTERS);
    int i;
    if (k <= 0 || k > MENU_LETTERS || n < 0 || n + 2 * k + (alt ? 2 : 0) > max) {
        return -1;
    }
    for (i = 0; i < k; i++) {
        int c = letters[i];
        uint16_t vk;
        uint16_t scan;
        if (c < 'a' || c > 'z') {
            return -1;
        }
        vk = (uint16_t)('A' + (c - 'a'));
        scan = g_letter_scan[c - 'a'];
        if (i == 0 && alt) {
            out[n++] = mk(HOST_EV_KEYDOWN, VK_MENU_, SCAN_ALT, 0u, 0, 0, 0u);
        }
        out[n++] = mk(HOST_EV_KEYDOWN, vk, scan, (uint16_t)(0x8000u | (unsigned)c), 0, 0, 0u);
        out[n++] = mk(HOST_EV_KEYUP, vk, scan, 0u, 0, 0, 0u);
        if (i == 0 && alt) {
            out[n++] = mk(HOST_EV_KEYUP, VK_MENU_, SCAN_ALT, 0u, 0, 0, 0u);
        }
    }
    return n;
}

static int item_disabled(const PdosAdaptMenu *m, int j)
{
    /* 1 << j as MenuZSubclassWndProc's 16-bit shift: items from 16 on have no bit */
    return j < 16 && ((m->disabled >> j) & 1u) != 0u;
}

/* PDOS_A_LETTER: core item k's letter, when MenuZSubclassWndProc's letter search (1220:13F6..145D: from the
 * selection + 1, wrapping, skipping empty and disabled items, comparing tolower of the first character)
 * selects item k; 0 with the key, -1 otherwise */
static int item_letter(const PdosAdaptMenu *m, int k, uint16_t *vk, uint16_t *scan, uint16_t *ch)
{
    int c;
    int i;
    int j;
    if (k < 0 || k >= m->n || m->hwnd[k] == 0u || item_disabled(m, k)) {
        return -1;
    }
    c = lower(m->first[k]);
    if (c < 'a' || c > 'z') {
        return -1;                              /* the core searches letters only (1220:13EB) */
    }
    j = m->sel;
    for (i = 0; i < m->n; i++) {
        j++;
        if (j >= m->n) {
            j = 0;
        }
        if (m->hwnd[j] != 0u && !item_disabled(m, j) && lower(m->first[j]) == c) {
            break;
        }
    }
    if (i == m->n || j != k) {
        return -1;                              /* another item first: the letter would select it */
    }
    *vk = (uint16_t)('A' + (c - 'a'));
    *scan = g_letter_scan[c - 'a'];
    *ch = (uint16_t)(0x8000u | m->first[k]);    /* C.12.3: the item's first character */
    return 0;
}

int pdos_adapt_resolve(const PdosStep *s, HostEvent *out, int max)
{
    PdosAdaptMenu m;
    int have = 0;
    int n = 0;
    int i;
    memset(&m, 0, sizeof m);
    if (s->n > PDOS_STEP_ACTS) {
        return -1;
    }
    for (i = 0; i < s->n && n >= 0; i++) {
        const PdosAct *a = &s->act[i];
        uint16_t vk = 0u;
        uint16_t scan = 0u;
        uint16_t ch = 0u;
        int16_t x = 0;
        int16_t y = 0;
        int16_t ox = 0;
        if ((a->kind == PDOS_A_LETTER || a->kind == PDOS_A_CLICK) && !have) {
            if (!h_menu(&m)) {
                return -1;
            }
            have = 1;
        }
        switch (a->kind) {
        case PDOS_A_OWN:
            if (n + 1 > max) {
                return -1;
            }
            out[n++] = as_windows(&a->ev);
            break;
        case PDOS_A_RETURN:
            if (h_unfocused(&x, &y, &ox)) {
                n = put_click(out, n, max, x, y);   /* extension D5K: no focus: OK's click (1220:13BC..13CC) */
                break;
            }
            n = put_key(out, n, max, VK_RETURN_, SCAN_RETURN, CH_RETURN);
            break;
        case PDOS_A_LETTER:
            if (item_letter(&m, a->arg, &vk, &scan, &ch) != 0) {
                return -1;
            }
            if (!h_unfocused(&x, &y, &ox)) {
                n = put_key(out, n, max, vk, scan, ch);
                break;
            }
            if (!h_point(PDOS_I5_C, m.hwnd[a->arg], 0, 0, &x, &y)) {
                return -1;                      /* extension D5K, no focus: the click on the item the letter selects */
            }
            n = put_click(out, n, max, x, y);
            break;
        case PDOS_A_CLICK:
            if (a->arg < 0 || a->arg >= m.n || m.hwnd[a->arg] == 0u ||
                !h_point(PDOS_I5_C, m.hwnd[a->arg], 0, 0, &x, &y)) {
                return -1;
            }
            n = put_click(out, n, max, x, y);
            break;
        case PDOS_A_MOVIE:
            if (!h_point(PDOS_I5_X, h_movie(), 0, 0, &x, &y)) {
                return -1;
            }
            n = put_click(out, n, max, x, y);
            break;
        case PDOS_A_BUTTON:                     /* extension D5c: the setup MenuZ dialog's Go Back (button 102) */
            if (!h_point(PDOS_I5_C, h_goback(), 0, 0, &x, &y)) {
                return -1;
            }
            n = put_click(out, n, max, x, y);
            break;
        case PDOS_A_SPACE:                      /* extension D5d: I-text's Ins */
            n = put_key(out, n, max, VK_SPACE_, SCAN_SPACE, CH_SPACE);
            break;
        case PDOS_A_LEFT:
            n = put_key(out, n, max, VK_LEFT_, SCAN_LEFT, 0u);
            break;
        case PDOS_A_REGION:                     /* extension D5e: dialog 143's Region 0x323 + k (help: 4q + 3) */
            if (a->arg < 0 || a->arg > 4 * PDOS_CUSTOM_QUESTIONS - 1 ||
                !h_point(PDOS_I5_C, h_custom_ctl((uint16_t)(PDOS_CUSTOM_REGION + (unsigned)a->arg)), 0, 0, &x, &y)) {
                return -1;
            }
            n = put_click(out, n, max, x, y);
            break;
        case PDOS_A_CANCEL:                     /* extension D5e: dialog 143's Cancel */
            if (!h_point(PDOS_I5_C, h_custom_ctl(PDOS_CUSTOM_CANCEL), 0, 0, &x, &y)) {
                return -1;
            }
            n = put_click(out, n, max, x, y);
            break;
        case PDOS_A_CTRL:                       /* extension D6f: Ctrl+key, a complete pair */
            n = put_ctrl(out, n, max, a->arg);
            break;
        case PDOS_A_MENU:                       /* extension D6f: a command's menu path */
            n = put_menu(out, n, max, a->arg);
            break;
        case PDOS_A_WND:                        /* extension D6f: a click on window arg (a button) */
            if (a->arg <= 0 || !h_point(PDOS_I5_C, (uint16_t)a->arg, 0, 0, &x, &y)) {
                return -1;
            }
            n = put_click(out, n, max, x, y);
            break;
        case PDOS_A_LBPICK: {                   /* extension D7f: the list box toward item arg (pdos_rdlg_lb_pick) */
            PdosRdStep st[PDOS_RD_STEPS];
            int m2;
            int q;
            if (n < 0) {
                return -1;
            }
            m2 = h_rd_lb_pick(a->arg, st, max - n);
            if (m2 < 0 || m2 > PDOS_RD_STEPS) {
                return -1;
            }
            for (q = 0; q < m2; q++) {          /* the steps' events (the filter stage makes them, I1) */
                n = st[q].click ? put_click(out, n, max, st[q].x, st[q].y)
                                : put_key(out, n, max, st[q].vk, st[q].scan, 0u);
            }
            if (n < 0) {
                return -1;
            }
            break;
        }
        case PDOS_A_LBHELP:                     /* extension D7f: dialog 140's HELP 103 */
            if (!h_rd_point(0, 0, &x, &y)) {
                return -1;
            }
            n = put_click(out, n, max, x, y);
            break;
        case PDOS_A_STACKROW:                   /* extension D7f: the unit stack dialog's row arg */
            if (!h_rd_point(1, a->arg, &x, &y)) {
                return -1;
            }
            n = put_click(out, n, max, x, y);
            break;
        case PDOS_A_DCHOOSE: {                  /* extension D6fS-b: Return or Space on the deepest drop-down */
            int ro = 0;
            int r = h_menu_choice(&x, &y, &ro);
            if (r == PDOS_R_MC_ITEM) {
                if (n < 0 || n + 2 > max) {
                    return -1;
                }
                out[n++] = mk(HOST_EV_LBUTTONDOWN, 0u, 0u, 0u, x, y, MK_LBUTTON_);   /* the loop's press and */
                out[n++] = mk(HOST_EV_LBUTTONUP, 0u, 0u, 0u, x, y, 0u);             /* release on the item */
                if (ro != 0) {
                    int k = put_reopen(out, n, max, ro);   /* ruling 4: the Options popup again */
                    n = k > 0 ? k : n;
                }
            } else if (r == PDOS_R_MC_END) {
                n = put_alt(out, n, max);       /* R:1D05:0337: -1, or a row that does nothing: the menu ends */
            }
            break;
        }
        case PDOS_A_DEND:                       /* extension D6fS-b: Escape (R:1D05:0392: -1): the menu ends */
            n = put_alt(out, n, max);
            break;
        default:
            return -1;
        }
    }
    return n;
}

/* ---- the DOS-form action of a press (C.12.3, C.12.5) ------------------------------------------------------ */
typedef struct Act {
    uint32_t bits;                   /* PDOS_AA_* */
    int k_short;                     /* SHORTCUT: the title item 0..3 */
    int k_hot;                       /* HOTKEY: the item the box's search finds */
    int k_rel;                       /* LREL_ROW: the row */
    int right;                       /* extension D7f: a release of the right button (DOS's help flag, R:1D05:0187) */
} Act;

/* extension D5c: Up or Down on a setup page passes only when the core's move (MenuZ wraps over its ncore items)
 * lands on the item of the box's next row; the box's edges are consumed */
static int setup_move(const PdosAdaptSc *sc, int up)
{
    const PdosMenuBox *b = sc->box;
    int cur = map_row(sc, b->sel);
    int to = b->sel + (up ? -1 : 1);
    int want;
    if (b->sel < 0 || to < 0 || to >= b->nitems || cur < 0 || sc->ncore <= 0) {
        return 0;
    }
    want = map_row(sc, to);
    return want >= 0 && want == (cur + (up ? sc->ncore - 1 : 1)) % sc->ncore;
}

static void key_act(const HostEvent *ev, const PdosAdaptSc *sc, Act *a)
{
    unsigned vk = ev->vk & 0xFFu;
    int ch = (ev->ch & 0x8000u) != 0u ? (int)(ev->ch & 0xFFu) : -1;
    const PdosMenuBox *b = sc->box;
    a->bits = PDOS_AA_KEY;
    if (no_dos_key(vk)) {
        a->bits |= PDOS_AA_MOD;                 /* D4cF (D4-3): no key for kbhit (R:2045:2098) */
    }
    if (vk == VK_MENU_ && ev->frame == PDOS_EVF_A && (sc->scene == PDOS_AS_PLAY || sc->scene == PDOS_AS_AMENU)) {
        a->bits |= PDOS_AA_DEAD;                /* extension D6fS-b: DOS has no menu key (R:0403:3ABD..3C40) */
    }
    if (vk != VK_MENU_ && g_key[VK_MENU_].down) {
        a->bits |= PDOS_AA_ALTKEY;              /* Alt+letter reads as a scan code, AL 0 (R:1D05:03E3) */
        if (is_custom(sc) && vk == VK_H_) {
            a->bits |= PDOS_AA_HELP;            /* extension D5e: Alt+H, the help flag (R:1D05:03E3 -> 0386) */
        }
        if (sc->scene == PDOS_AS_RMENU && vk == VK_H_ && (a->k_rel = (int)h_help_wnd(sc->r_hwnd)) != 0) {
            a->bits |= PDOS_AA_HELP;            /* extension D6f: dialog 145's Help button (C.12.8 I-menu) */
        }
        if (!g_key[VK_CONTROL_].down) {         /* extension D6f: the DOS play keys (R:0403:3ABD..3BAF) */
            if (vk == VK_V_) {
                a->bits |= PDOS_AA_SOUND;       /* 2F00h -> R:0403:384E; a menu box's R:1D05:03E8 */
                a->k_rel = CMD_SOUND;
            } else if (vk == VK_G_) {
                a->bits |= PDOS_AA_GAME;        /* 2200h -> R:0403:3A3B: R:1C84:0000 menu 0 */
                a->k_rel = GROUP_FILE;
            } else if (vk == VK_O_ && !h_orders()) {
                a->bits |= PDOS_AA_DEAD;        /* extension D6fS-b: no active unit, no ORDERS box (R:1C84:01E0) */
            } else if (vk == VK_O_ || vk == VK_A_ || vk == VK_W_ || vk == VK_C_) {
                /* extension D6fS-b: 1800h, 1E00h, 1100h, 2E00h -> R:1C84:0000 menus 1..4 (R:0403:3B97..3BB4) */
                a->bits |= PDOS_AA_GAME;
                a->k_rel = vk == VK_O_ ? GROUP_ORDERS : vk == VK_A_ ? GROUP_ADVISORS : vk == VK_W_ ? GROUP_WORLD
                                                                                                  : GROUP_PEDIA;
            } else if (vk == VK_Q_) {
                a->bits |= PDOS_AA_QUIT;        /* 1000h -> R:0403:38B6 */
                a->k_rel = CMD_QUIT;
            }
        }
        return;
    }
    if (sc->scene == PDOS_AS_SPACE && sc->l_hwnd != 0u && pdos_space_launch_key(ch)) {
        a->bits |= PDOS_AA_HOTKEY;              /* extension D7l: 'l' with the LAUNCH label (O18:0B83; the screen's
                                                   own sub-decision, no box) */
    }
    if ((sc->scene & PDOS_AS_PLAY) != 0u && ch == 'p' && !g_key[VK_CONTROL_].down) {
        /* FB-134: the DOS ORDERS box shows Clean up Pollution's key as 'p' and Pillage's as 'P' (R:1C84:023D..05B6);
           the Windows key P without a modifier is the accelerator of Pillage (311; ACCELERATORS 128), so 'p' goes to
           the core as its character alone: the order 'p' (11F0:10E9), as the Windows K's command 306 posts it */
        a->bits |= PDOS_AA_HOTKEY;
    }
    if (vk >= VK_F1_ && vk <= VK_F10_ && !g_key[VK_CONTROL_].down && !g_key[VK_SHIFT_].down) {
        a->bits |= PDOS_AA_FKEY;                /* extension D6f: 3B00h..4400h, R:0403:3B8A..3BFF */
        a->k_rel = vk == VK_F10_ ? '0' : (int)('1' + (vk - VK_F1_));
    }
    if (sc->scene == PDOS_AS_TEXT) {            /* extension D5d: O23:0555..0682 */
        if (vk == VK_INSERT_) {
            a->bits |= PDOS_AA_INS;
        } else if (vk == VK_LEFT_ || vk == VK_RIGHT_ || vk == VK_DELETE_ || vk == VK_BACK_ ||
                   (ch >= 0x20 && ch != (int)CH_DEL)) {
            a->bits |= PDOS_AA_EDIT;
        }
    }
    switch (lower(ch)) {                        /* O2:09F1..0A4C: N, L, E, C either case */
    case 'n':
        a->k_short = 0;
        break;
    case 'l':
        a->k_short = 1;
        break;
    case 'e':
        a->k_short = 2;
        break;
    case 'c':
        a->k_short = 3;
        break;
    default:
        break;
    }
    if (a->k_short >= 0) {
        a->bits |= PDOS_AA_SHORTCUT;
    }
    if (vk == VK_ESCAPE_) {
        a->bits |= PDOS_AA_ESCAPE;
        if (sc->scene == PDOS_AS_RMENU && sc->r_hwnd != 0u && (a->k_rel = h_esc_item(sc->r_hwnd)) >= 0) {
            a->bits |= PDOS_AA_ESC_ROW;          /* extension D6f (O1): the caller's -1 as a core item's choice */
        }
    } else if (vk == VK_RETURN_) {
        a->bits |= title_nobar(sc) ? 0u : PDOS_AA_RETURN;   /* extension D5P (c): no row, nothing chosen */
    } else if (vk == VK_SPACE_) {
        a->bits |= title_nobar(sc) ? 0u : PDOS_AA_SPACE;
    } else if (title_nobar(sc) && (vk == VK_UP_ || vk == VK_DOWN_)) {
        a->bits |= vk == VK_UP_ ? PDOS_AA_UP : PDOS_AA_DOWN;   /* extension D5P (c): from the core's Quit the core's
                                                                   MenuZ moves to item 4 or wraps to item 0 */
    } else if (b != NULL && is_custom(sc) && (vk == VK_UP_ || vk == VK_DOWN_)) {
        /* extension D5e: the highlight is the core's selection: Up and Down select the item above or below (the
           box does not wrap; D5eR: DOS's three items only) */
        int to = b->sel + (vk == VK_UP_ ? -1 : 1);
        a->bits |= (b->sel >= 0 && to >= 0 && to < PDOS_CUSTOM_ITEMS) ? (vk == VK_UP_ ? PDOS_AA_UP : PDOS_AA_DOWN)
                                                                       : PDOS_AA_EDGE;
    } else if (b != NULL && sc->rmap != NULL && sc->bar_off && (vk == VK_UP_ || vk == VK_DOWN_)) {
        /* D5cR: the core's selection has no row (Custom.): the bar's next row is selected by a click on its item */
        int to = b->sel + (vk == VK_UP_ ? -1 : 1);
        if (b->sel >= 0 && to >= 0 && to < b->nitems && map_row(sc, to) >= 0) {
            a->bits |= PDOS_AA_BAR_MOVE;
            a->k_rel = map_row(sc, to);
        } else {
            a->bits |= PDOS_AA_EDGE;
        }
    } else if (b != NULL && sc->rmap != NULL && (vk == VK_UP_ || vk == VK_DOWN_)) {
        a->bits |= setup_move(sc, vk == VK_UP_) ? (vk == VK_UP_ ? PDOS_AA_UP : PDOS_AA_DOWN) : PDOS_AA_EDGE;
    } else if (b != NULL && vk == VK_UP_) {
        a->bits |= b->sel > 0 ? PDOS_AA_UP : PDOS_AA_EDGE;              /* R:1D05:0368..0371 */
    } else if (b != NULL && vk == VK_DOWN_) {
        a->bits |= b->sel < b->nitems - 1 ? PDOS_AA_DOWN : PDOS_AA_EDGE; /* R:1D05:020B..0214 */
    } else if (b != NULL && ch >= 0) {
        a->k_hot = pdos_menubox_hotkey(b, b->sel, ch);                  /* R:1D05:03FD..03E0 */
        if (a->k_hot >= 0 && map_row(sc, a->k_hot) >= 0) {             /* D5c: a row with a core item */
            a->bits |= PDOS_AA_HOTKEY;
        }
    }
    if (b != NULL && sc->rmap != NULL && sc->bar_off && (a->bits & (PDOS_AA_RETURN | PDOS_AA_SPACE)) != 0u &&
        map_row(sc, b->sel) >= 0) {
        a->bits |= PDOS_AA_BAR_CHOOSE;          /* D5cR: the bar's row, not the core's selection (Custom.) */
    }
}

static const PdosAdaptRow *find_row(const PdosAdaptSc *sc, uint32_t bits)
{
    int i;
    for (i = 0; i < pdos_adapt_nrows; i++) {
        const PdosAdaptRow *r = &pdos_adapt_rows[i];
        if ((r->scene & sc->scene) != 0 && (r->core & sc->core) != 0 && (r->action & bits) != 0u) {
            return r;
        }
    }
    return NULL;
}

static int row_k(const PdosAdaptRow *r, const Act *a, const PdosAdaptSc *sc)
{
    if ((r->scene & sc->scene & PDOS_AS_SPACE) != 0u) {
        /* extension D7l: the window clicked: the Launch button for DOS's launch actions, else the spaceship window */
        return (int)((r->action & a->bits & PDOS_AA_HOTKEY) != 0u ? sc->l_hwnd : sc->x_hwnd);
    }
    if ((r->action & a->bits & PDOS_AA_HELP) != 0u) {
        /* extension D5e: the question's help region 0x326 + 4q; D6f: dialog 145's Help button's window */
        return is_custom(sc) ? 4 * sc->cq + 3 : a->k_rel;
    }
    if ((r->action & a->bits & (PDOS_AA_FKEY | PDOS_AA_SOUND | PDOS_AA_GAME | PDOS_AA_QUIT)) != 0u) {
        return a->k_rel;                         /* extension D6f: the key, the command or the title group */
    }
    if (is_custom(sc) && sc->box != NULL && (r->action & a->bits & (PDOS_AA_UP | PDOS_AA_DOWN)) != 0u) {
        return map_row(sc, sc->box->sel + ((a->bits & PDOS_AA_UP) != 0u ? -1 : 1));   /* D5e: the item selected */
    }
    if ((r->action & a->bits & PDOS_AA_SHORTCUT) != 0u) {
        return a->k_short;
    }
    if ((r->action & a->bits & PDOS_AA_HOTKEY) != 0u) {
        return map_row(sc, a->k_hot);
    }
    if ((r->action & a->bits & (PDOS_AA_LREL_ROW | PDOS_AA_PORTRAIT | PDOS_AA_BAR_MOVE | PDOS_AA_ESC_ROW)) != 0u) {
        return a->k_rel;                         /* D5cR: BAR_MOVE's row item; D6f (O1): Escape's item */
    }
    if ((r->action & a->bits & (PDOS_AA_ESCAPE | PDOS_AA_LREL_OUT)) != 0u) {
        return 0;                                /* D5c: the setup's DOS -1 (Chieftain; the core's "Custom.") */
    }
    return sc->box != NULL ? map_row(sc, sc->box->sel) : -1;  /* Return, Space (D5cR: BAR_CHOOSE): the box's row */
}

static void row_log(uint64_t now_us, const PdosAdaptRow *r, int decision, int n)
{
    if (g_log != NULL) {
        g_log(g_log_ctx, now_us, r, decision, n);
    }
}

/* the row's steps for item k, the first one released here when it waits for nothing (C.13.2); the others to
 * the pending translations.  The events, or -1: the action is consumed whole (C.13.4).  Extension D7f: the steps q
 * (nq of them) for the row r: its own, or a DOS box's translation (q_rd_*) */
static int run_q(const PdosAdaptRow *r, const PdosStepT *q, int nq, int k, const HostEvent *own, uint64_t now_us,
                 HostEvent *out, int max, int *owned)
{
    PdosStep st[PDOS_PEND_STEPS];
    HostEvent first[PDOS_STEP_ACTS * 3];          /* D4cF: a step's most (4 clicks), so more than 8 is told */
    int ns = nq;
    int n = 0;
    int from = 0;
    int i;
    int j;
    memset(st, 0, sizeof st);
    *owned = 0;
    if (ns > PDOS_PEND_STEPS) {
        pdos_diag_note(PDOS_DIAG_ADAPT);        /* D4cF: a row the structure cannot hold (adapters.py
                                                   refuses it): consumed whole, never clamped */
        return -1;
    }
    for (i = 0; i < ns; i++) {
        if (q[i].n > PDOS_STEP_ACTS) {
            pdos_diag_note(PDOS_DIAG_ADAPT);
            return -1;
        }
        st[i].pred = q[i].pred;
        st[i].arg = q[i].arg == PDOS_ARG_K ? (int16_t)k : q[i].arg;
        st[i].n = q[i].n;
        for (j = 0; j < st[i].n; j++) {
            st[i].act[j].kind = q[i].act[j];
            st[i].act[j].arg = (int16_t)k;
            if (st[i].act[j].kind == PDOS_A_OWN) {
                st[i].act[j].ev = *own;
                *owned = 1;
            }
        }
    }
    if (ns > 0 && st[0].pred == PDOS_PR_NONE) {
        n = pdos_adapt_resolve(&st[0], first, (int)(sizeof first / sizeof first[0]));
        if (n < 0) {
            pdos_diag_note(PDOS_DIAG_ADAPT);    /* no item, window or point now */
            return -1;
        }
        if (n > PDOS_PEND_EVENTS || n > max) {
            pdos_diag_note(PDOS_DIAG_PEND);     /* C.12.1: more than a step holds, or no room: nothing
                                                   partial */
            return -1;
        }
        from = 1;
    }
    if (ns > from) {
        if (g_pend.start == NULL || !g_pend.start(&st[from], ns - from, (uint16_t)(r - pdos_adapt_rows), now_us)) {
            pdos_diag_note(PDOS_DIAG_PEND);     /* no pending translations (a test's NULL), or refused */
            return -1;
        }
    }
    for (i = 0; i < n; i++) {
        out[i] = first[i];
    }
    return n;
}

static int run_steps(const PdosAdaptRow *r, int k, const HostEvent *own, uint64_t now_us, HostEvent *out,
                     int max, int *owned)
{
    return run_q(r, r->step, r->nsteps, k, own, now_us, out, max, owned);
}

static void view(const PdosAdaptRow *r, const Act *a, const PdosAdaptSc *sc, const HostEvent *ev, uint64_t now_us)
{
    int row;
    int dis = 0;
    switch (r->view) {
    case PDOS_AV_KEY:
        h_view_key(now_us, PDOS_KEY_ANY);
        break;
    case PDOS_AV_SHORTCUT:
        h_view_key(now_us, (int)(ev->ch & 0xFFu));
        break;
    case PDOS_AV_STEP:
        if (sc->box != NULL) {
            h_box_view(sc, now_us, sc->box->sel + ((a->bits & PDOS_AA_UP) != 0u ? -1 : 1));
        }
        break;
    case PDOS_AV_ROW:
        h_box_view(sc, now_us, a->k_hot);
        break;
    case PDOS_AV_CUSTOM:
        h_custom_next(now_us);                    /* extension D5e: the DOS choice made, the next question */
        break;
    case PDOS_AV_HIGHLIGHT:
        if (sc->box != NULL && ev->frame == sc->frame) {   /* extension D6f: frame 2's box too */
            row = box_row_at(sc, ev->x, ev->y, &dis);
            if (row >= 0) {
                h_box_view(sc, now_us, row);
            }
        }
        break;
    default:
        break;
    }
}

/* extension D5K: the mouse form of a key press that a READY setup MenuZ without the keyboard focus would ignore
 * (pdos_adapt.h).  Return passed, or Space mapped to Return: OK's click (Return's WM_COMMAND 65h, 1220:13BC..13CC; the
 * BUTTON takes the focus).  Up or Down passed: the click on the item the core's move selects (setup_move checked that
 * it is the box's next row), then a left press on OK released off it, which gives OK the focus and chooses nothing
 * (no BN_CLICKED for a release outside the button, user_ctl.c), so the core takes keys again in both profiles.  The
 * events, or -1 when the key has no mouse form here (the key as before) */
static int key_mouse(const HostEvent *ev, int dec, const PdosAdaptSc *sc, HostEvent *out, int max)
{
    unsigned vk = ev->vk & 0xFFu;
    int16_t x = 0;
    int16_t y = 0;
    int16_t ox = 0;
    int n;
    PdosStep st;
    if (ev->type != HOST_EV_KEYDOWN || !is_setup(sc) || sc->core != PDOS_AC_READY || sc->box == NULL ||
        !h_unfocused(&x, &y, &ox)) {
        return -1;
    }
    if (dec == PDOS_DEC_MAP || (dec == PDOS_DEC_PASS && vk == VK_RETURN_)) {
        return put_click(out, 0, max, x, y);
    }
    if (dec != PDOS_DEC_PASS || (vk != VK_UP_ && vk != VK_DOWN_) || max < 3 + 4) {
        return -1;
    }
    memset(&st, 0, sizeof st);
    st.pred = PDOS_PR_NONE;
    st.n = 1u;
    st.act[0].kind = PDOS_A_CLICK;
    st.act[0].arg = (int16_t)map_row(sc, sc->box->sel + (vk == VK_UP_ ? -1 : 1));
    n = pdos_adapt_resolve(&st, out, max - 4);
    if (n < 0) {
        return -1;
    }
    out[n] = mk(HOST_EV_MOUSEMOVE, 0u, 0u, 0u, x, y, 0u);
    out[n + 1] = mk(HOST_EV_LBUTTONDOWN, 0u, 0u, 0u, x, y, MK_LBUTTON_);
    out[n + 2] = mk(HOST_EV_MOUSEMOVE, 0u, 0u, 0u, ox, y, MK_LBUTTON_);
    out[n + 3] = mk(HOST_EV_LBUTTONUP, 0u, 0u, 0u, ox, y, 0u);
    return n + 4;
}

/* ---- extension D7d (C.12.7 I-city): the core's events of the city screen's decision of a key press or a press (the
 * key's character message alone, a complete click at the class-W point of a logical point in the city window, or
 * Escape's complete pair); -1: nothing, or not possible.  *rep: the key's repeats are decided again (a DOS cursor runs).  pass (NULL: never): set to 1, with
 * nothing produced, when the DOS screen leaves on a key the core's city screen also leaves on (its character,
 * lowered: Escape, Return, e or q; 1030:58D4 tolower, 1030:6847..685D), so the key itself goes to the core with its
 * own release; any other key the DOS screen leaves on becomes Escape's pair ---- */
#define SCAN_ESCAPE 0x01u
#define CH_ESCAPE 0x801Bu
static int city_leaves(const HostEvent *ev)
{
    int c = (ev->ch & 0x8000u) != 0u ? (int)(ev->ch & 0xFFu) : -1;
    c = lower(c);
    return ev->type == HOST_EV_KEYDOWN && (c == 0x1B || c == 0x0D || c == 'e' || c == 'q');
}

static int city_out(const HostEvent *ev, uint64_t now_us, const PdosAdaptSc *sc, HostEvent *out, int max, int *rep,
                    int *pass)
{
    PdosCityIn in;
    int press = ev->type == HOST_EV_LBUTTONDOWN ? 1 : (ev->type == HOST_EV_RBUTTONDOWN ? 2 : 0);
    int c;
    int16_t x = 0;
    int16_t y = 0;
    /* extension D7o (a D7d follow-up, row 97): a key with Alt held reads as its scan code with AL 0 (R:1D05:03E3),
       which ProcessCity's DOS key test does not take as a letter: the decision gets no character, so the letter is
       not acted on and the main screen leaves (R:0D12:56C8); such a key is never passed itself (Escape's pair is
       produced), so no Alt+letter reaches the core's menu bar over the DOS city screen */
    int alt = press == 0 && (ev->vk & 0xFFu) != VK_MENU_ && g_key[VK_MENU_].down;
    memset(&in, 0, sizeof in);
    if (pass != NULL) {
        *pass = 0;
    }
    h_city(press, ev->vk & 0xFFu, alt ? 0u : ev->ch, ev->x, ev->y, now_us, &in);
    *rep = press == 0 && in.rep != 0u;
    switch (in.act) {
    case PDOS_CITY_KEY:
        /* a character message alone: ProcessKeyboardMessage 1098:02D1 queues a WM_CHAR (EnqueueKey) for
           ProcessCity's key loop; a key down would meet the accelerators first (ACCELERATORS 128: H, D, J, K, N
           and P without a modifier are commands), so 'h' would never reach the city screen */
        c = in.key;
        if ((c >= 'a' && c <= 'z') || (c >= '1' && c <= '9') || c == '#') {
            if (max < 1) {
                return -1;
            }
            out[0] = mk(HOST_EV_CHAR, 0u, 0u, (uint16_t)(0x8000u | (unsigned)c), 0, 0, 0u);
            return 1;
        }
        pdos_diag_note(PDOS_DIAG_ADAPT);
        return -1;
    case PDOS_CITY_CLICK:
        if (sc->x_hwnd == 0u || !h_point(PDOS_I5_W, sc->x_hwnd, in.x, in.y, &x, &y)) {
            pdos_diag_note(PDOS_DIAG_ADAPT);
            return -1;
        }
        return put_click(out, 0, max, x, y);
    case PDOS_CITY_EXIT:
        if (pass != NULL && press == 0 && !alt && city_leaves(ev)) {   /* extension D7o: never with Alt */
            *pass = 1;                            /* the key itself, with its own release */
            return 0;
        }
        return put_key(out, 0, max, VK_ESCAPE_, SCAN_ESCAPE, CH_ESCAPE);
    default:
        return -1;                                /* a DOS view action, or nothing */
    }
}
/* ---- end of extension D7d ---- */

/* ---- extension D7f (C.12.8 I-menu, I-stack; pdos_rdlg.h): the translations of a DOS box's choice.  A list item k:
 * the keys and clicks that make it the list box's selection (each step from the list's live state, the next one once
 * the previous ones were taken), then Return (the dialog's default OK, or LBN_DBLCLK's equal) or the HELP button; the
 * buy question's core MenuZ item k: its click, then Return when it is selected (as I-menu); the stack's row k: its
 * click (then, one unit, Return once the core has woken it: DOS's popup ends); Return alone ---- */
static const PdosStepT q_rd_pick[6] = {{PDOS_PR_NONE, 0, 1, {PDOS_A_LBPICK}},
                                       {PDOS_PR_LB_DONE, 0, 1, {PDOS_A_LBPICK}},
                                       {PDOS_PR_LB_DONE, 0, 1, {PDOS_A_LBPICK}},
                                       {PDOS_PR_LB_DONE, 0, 1, {PDOS_A_LBPICK}},
                                       {PDOS_PR_LB_DONE, 0, 1, {PDOS_A_LBPICK}},
                                       {PDOS_PR_LB_SEL, PDOS_ARG_K, 1, {PDOS_A_RETURN}}};
static const PdosStepT q_rd_help[6] = {{PDOS_PR_NONE, 0, 1, {PDOS_A_LBPICK}},
                                       {PDOS_PR_LB_DONE, 0, 1, {PDOS_A_LBPICK}},
                                       {PDOS_PR_LB_DONE, 0, 1, {PDOS_A_LBPICK}},
                                       {PDOS_PR_LB_DONE, 0, 1, {PDOS_A_LBPICK}},
                                       {PDOS_PR_LB_DONE, 0, 1, {PDOS_A_LBPICK}},
                                       {PDOS_PR_LB_SEL, PDOS_ARG_K, 1, {PDOS_A_LBHELP}}};
static const PdosStepT q_rd_mz[2] = {{PDOS_PR_NONE, 0, 1, {PDOS_A_CLICK}},
                                     {PDOS_PR_MZ_SEL, PDOS_ARG_K, 1, {PDOS_A_RETURN}}};
static const PdosStepT q_rd_return[1] = {{PDOS_PR_NONE, 0, 1, {PDOS_A_RETURN}}};
static const PdosStepT q_rd_stack[1] = {{PDOS_PR_NONE, 0, 1, {PDOS_A_STACKROW}}};
static const PdosStepT q_rd_stack1[2] = {{PDOS_PR_NONE, 0, 1, {PDOS_A_STACKROW}},
                                         {PDOS_PR_STACK_WOKEN, PDOS_ARG_K, 1, {PDOS_A_RETURN}}};

/* the events of a DOS box's decision `in` (row r): the translation's first step, the rest pending; the DOS -1 of a
 * list (Escape, a release outside) the dialog's own cancel character as FCE sends it (pdos_fce.h); 0 for a view
 * action; -1 refused */
static int rlist_out(const PdosRdIn *in, const PdosAdaptRow *r, const HostEvent *ev, uint64_t now_us,
                     HostEvent *out, int max, int *owned)
{
    uint16_t dlg;
    *owned = 0;
    switch (in->act) {
    case PDOS_RDV_PICK:
        return run_q(r, q_rd_pick, 6, in->k, ev, now_us, out, max, owned);
    case PDOS_RDV_HELP:
        return run_q(r, q_rd_help, 6, in->k, ev, now_us, out, max, owned);
    case PDOS_RDV_MZ:
        return run_q(r, q_rd_mz, 2, in->k, ev, now_us, out, max, owned);
    case PDOS_RDV_RETURN:
        return run_q(r, q_rd_return, 1, in->k, ev, now_us, out, max, owned);
    case PDOS_RDV_STACK:
        return run_q(r, q_rd_stack, 1, in->k, ev, now_us, out, max, owned);
    case PDOS_RDV_STACK1:
        return run_q(r, q_rd_stack1, 2, in->k, ev, now_us, out, max, owned);
    case PDOS_RDV_ESCAPE:
        dlg = pdos_fce_dialog();
        if (dlg == 0u || dlg != in->dlg || max < 1) {
            pdos_diag_note(PDOS_DIAG_ADAPT);
            return -1;
        }
        out[0] = mk(HOST_EV_CHAR, 0u, SCAN_ESCAPE, 0x1Bu, (int16_t)dlg, 0, PDOS_CHAR_TO_DIALOG);
        return 1;
    default:
        return 0;                                 /* a view action (the bar, the page), or nothing */
    }
}

/* the DOS box's decision of a key press, a press or a drag's release (a: its release's row) */
static void rlist_in(const HostEvent *ev, const Act *a, const PdosAdaptSc *sc, PdosRdIn *in)
{
    int frame = sc->frame == PDOS_EVF_A ? PDOS_FRAME_A : PDOS_FRAME_N;
    if (ev->type == HOST_EV_KEYDOWN) {
        h_rd_decide(0, frame, ev->vk & 0xFFu, ev->ch, g_key[VK_MENU_].down, 0, 0, 0, sc->r_hwnd, -1, in);
    } else if (ev->type == HOST_EV_LBUTTONDOWN || ev->type == HOST_EV_RBUTTONDOWN) {
        h_rd_decide(1, frame, 0u, 0u, 0, ev->type == HOST_EV_RBUTTONDOWN, ev->x, ev->y, sc->r_hwnd, -1, in);
    } else {
        h_rd_decide(2, frame, 0u, 0u, 0, a->right, 0, 0, sc->r_hwnd, (a->bits & PDOS_AA_LREL_ROW) != 0u ? a->k_rel : -1,
                    in);
    }
}
/* ---- end of extension D7f ---- */

/* one user action on frame 1 (a key press, a character, a press) or a drag's release: the row's decision.
 * fd: the press's pairing entry (NULL for a character or a release). */
static int decide(const HostEvent *ev, const Act *a, const PdosAdaptSc *sc, uint64_t now_us, Fd *fd,
                  HostEvent *out, int max)
{
    const PdosAdaptRow *r = find_row(sc, a->bits);
    int dec = r != NULL ? r->decision : PDOS_DEC_CONSUME;
    int n = 0;
    int owned = 0;
    int16_t x = 0;
    int16_t y = 0;
    g_last = r;
    if (fd != NULL) {
        fd->dec = FD_CONSUME;
    }
    switch (dec) {
    case PDOS_DEC_PASS:
        if ((ev->type == HOST_EV_LBUTTONDOWN || ev->type == HOST_EV_RBUTTONDOWN) && ev->frame == PDOS_EVF_A) {
            /* extension D6f: a frame-2 point is a virtual-screen point (class A; inside a drop-down, its item) */
            HostEvent e;
            if (r == NULL || r->i5 != PDOS_I5_A) {
                pdos_diag_note(PDOS_DIAG_ADAPT);
                dec = PDOS_DEC_CONSUME;
                break;
            }
            e = a_mapped(ev, NULL);
            out[0] = e;
            n = 1;
            if (fd != NULL) {
                fd->dec = FD_PASS;
                fd->has_pt = 1u;
                fd->x = e.x;
                fd->y = e.y;
            }
        } else if (ev->type == HOST_EV_LBUTTONDOWN || ev->type == HOST_EV_RBUTTONDOWN) {
            /* a frame-1 point: the row's class (X: the movie window, or the scene's, D5d: dialog 151; C.14.3;
               extension D7b: P, the scene's window at ceil(16L/10), C.14.2; extension D7j: W, WaitForKeyOrClick's point
               in the scene's window, the palace's) */
            if (r == NULL ||
                (r->i5 != PDOS_I5_X && ((r->i5 != PDOS_I5_P && r->i5 != PDOS_I5_W) || sc->x_hwnd == 0u)) ||
                !h_point(r->i5, sc->x_hwnd != 0u ? sc->x_hwnd : h_movie(), ev->x, ev->y, &x, &y)) {
                pdos_diag_note(PDOS_DIAG_ADAPT);
                dec = PDOS_DEC_CONSUME;
                break;
            }
            if (max < 2) {
                pdos_diag_note(PDOS_DIAG_PEND);
                dec = PDOS_DEC_CONSUME;
                break;
            }
            out[0] = mk(HOST_EV_MOUSEMOVE, 0u, 0u, 0u, x, y,
                        (uint16_t)(seen_bits(ev->buttons) & 0xFFFCu));
            out[1] = mk(ev->type, 0u, 0u, 0u, x, y, seen_bits(ev->buttons));
            n = 2;
            if (fd != NULL) {
                fd->dec = FD_PASS;
                fd->has_pt = 1u;
                fd->x = x;
                fd->y = y;
            }
        } else {
            if (fd != NULL && (n = key_mouse(ev, dec, sc, out, max)) >= 0) {
                fd->dec = FD_PAIRS;               /* extension D5K: its mouse form; the release consumed */
                break;
            }
            out[0] = as_windows(ev);
            n = 1;
            if (fd != NULL) {
                fd->dec = FD_PASS;
            }
        }
        break;
    case PDOS_DEC_MAP:
        if (fd != NULL && (n = key_mouse(ev, dec, sc, out, max)) >= 0) {
            fd->dec = FD_PAIRS;                   /* extension D5K: OK's click; the release consumed */
            break;
        }
        out[0] = mk(HOST_EV_KEYDOWN, VK_RETURN_, SCAN_RETURN, CH_RETURN, 0, 0, 0u);  /* Space -> Return */
        n = 1;
        if (fd != NULL) {
            fd->dec = FD_MAP;
            fd->vk2 = VK_RETURN_;
            fd->scan2 = SCAN_RETURN;
        }
        break;
    case PDOS_DEC_STEPS:
        n = run_steps(r, row_k(r, a, sc), ev, now_us, out, max, &owned);
        if (n < 0) {
            n = 0;
            dec = PDOS_DEC_CONSUME;                /* refused: the whole action consumed (C.13.4) */
            break;
        }
        if (fd != NULL) {
            fd->dec = (uint8_t)(owned ? FD_PASS : FD_PAIRS);
            fd->own = (uint8_t)(owned && ev->type == HOST_EV_KEYDOWN);   /* D4cF (R6) */
        }
        break;
    case PDOS_DEC_DRAG:
        if (fd != NULL) {
            fd->dec = FD_DRAG;
        }
        break;
    case PDOS_DEC_CITY: {                         /* extension D7d (I-city): the release consumed */
        int rep = 0;
        int pass = 0;
        n = fd != NULL ? city_out(ev, now_us, sc, out, max, &rep, &pass) : -1;
        if (n < 0) {
            n = 0;                                /* a DOS view action, or nothing for the core */
        }
        if (pass && max >= 1) {
            out[0] = as_windows(ev);              /* a key both screens leave on: passed, its release passed */
            n = 1;
            fd->dec = FD_PASS;
            break;
        }
        if (fd != NULL) {
            fd->dec = FD_PAIRS;
            fd->rep = (uint8_t)(rep != 0 && ev->type == HOST_EV_KEYDOWN);
        }
        break;
    }
    case PDOS_DEC_RLIST: {                        /* extension D7f (I-menu list rows, I-stack) */
        PdosRdIn in;
        unsigned vk = ev->vk & 0xFFu;
        rlist_in(ev, a, sc, &in);
        n = rlist_out(&in, r, ev, now_us, out, max, &owned);
        if (n < 0) {
            n = 0;
            dec = PDOS_DEC_CONSUME;               /* refused: the whole action consumed (C.13.4) */
        }
        if (fd != NULL) {
            fd->dec = (uint8_t)(in.act == PDOS_RDV_DRAG ? FD_DRAG : FD_PAIRS);
            /* the bar's typematic: Up and Down decided again at each repeat (R:1D05:0368, 020B) */
            fd->rep = (uint8_t)(ev->type == HOST_EV_KEYDOWN && in.act == PDOS_RDV_NONE &&
                                (vk == VK_UP_ || vk == VK_DOWN_));
        }
        break;
    }
    case PDOS_DEC_CHAR:                           /* FB-134 (I-play/pollution): the character alone */
        if (ev->type != HOST_EV_KEYDOWN || (ev->ch & 0x8000u) == 0u || max < 1) {
            pdos_diag_note(PDOS_DIAG_ADAPT);
            dec = PDOS_DEC_CONSUME;
            break;
        }
        out[0] = mk(HOST_EV_CHAR, 0u, 0u, (uint16_t)(0x8000u | (ev->ch & 0xFFu)), 0, 0, 0u);
        n = 1;
        if (fd != NULL) {
            fd->dec = FD_PAIRS;                   /* its repeats and release consumed */
        }
        break;
    case PDOS_DEC_PEDIA: {                        /* extension D7h (I-pedia): the release consumed */
        PdosRdIn in;
        if (ev->type == HOST_EV_KEYDOWN) {
            h_pedia(0, ev->vk & 0xFFu, 0, 0, 0, now_us, &in);
        } else if (ev->type == HOST_EV_LBUTTONDOWN || ev->type == HOST_EV_RBUTTONDOWN) {
            h_pedia(1, 0u, ev->type == HOST_EV_RBUTTONDOWN, ev->x, ev->y, now_us, &in);
        } else {
            h_pedia(2, 0u, a->right, 0, 0, now_us, &in);
        }
        if (in.act == PDOS_RDV_PASS && ev->type == HOST_EV_KEYDOWN && max >= 1) {
            /* a page's Return, or Space on its focused OK: the core's own continue, passed as the Windows graphics
               take it (its release passes too) */
            out[0] = as_windows(ev);
            if (fd != NULL) {
                fd->dec = FD_PASS;
            }
            n = 1;
            break;
        }
        n = rlist_out(&in, r, ev, now_us, out, max, &owned);
        if (n < 0) {
            n = 0;
            dec = PDOS_DEC_CONSUME;               /* refused: the whole action consumed (C.13.4) */
        }
        if (fd != NULL) {
            fd->dec = FD_PAIRS;
        }
        break;
    }
    default:
        break;
    }
    if (fd != NULL && ev->type == HOST_EV_KEYDOWN && r != NULL &&
        (r->scene & (PDOS_AS_BOX | PDOS_AS_RMENU | PDOS_AS_SETUP | PDOS_AS_CUSTOM | PDOS_AS_CUSTOM3 |
                     PDOS_AS_AMENU)) != 0 &&
        (r->action & (PDOS_AA_UP | PDOS_AA_DOWN | PDOS_AA_EDGE)) != 0u) {
        fd->rep = 1u;                             /* D4cF (R2): its repeats are decided again */
    }
    if (r != NULL && (dec == r->decision)) {
        view(r, a, sc, ev, now_us);               /* the view action of an action not refused */
    }
    row_log(now_us, r, dec, n);
    return n;
}

/* ---- the parts of an action (the pairing rule, C.12.2) ----------------------------------------------------- */
static int fd_routed(const Fd *f)
{
    /* D4cF (R6): an OWN press's later parts too, so its repeats are consumed on every frame */
    return f->down && (f->own || (f->dec != FD_NONE && f->dec != FD_PASS && f->dec != FD_ELSEWHERE));
}

static int one(const HostEvent *e, HostEvent *out, int max)
{
    if (max < 1) {
        return 0;
    }
    out[0] = *e;
    return 1;
}

/* D4cF (R2): a frame-1 repeat of an Up or Down press a title-box row decided, decided again at its moment
 * (the box's row may have reached an edge, R:1D05:0368..0374, 020B..0214): passed only when the press was
 * passed and the row now passes it; a T4 row moves the box's own row one step (PDOS_AV_STEP), as the DOS
 * box does for each typematic key.  No cancellation, no user action, no log line: a repeat is no action. */
static int box_repeat(const HostEvent *ev, const Fd *f, HostEvent *out, int max)
{
    uint64_t now_us = h_now();
    const PdosAdaptRow *r;
    PdosAdaptSc sc;
    Act a;
    scene_of(ev->frame, now_us, &sc);            /* extension D6f: an A box's repeats too */
    memset(&a, 0, sizeof a);
    a.k_short = a.k_hot = a.k_rel = -1;
    key_act(ev, &sc, &a);
    r = find_row(&sc, a.bits);
    if (r != NULL && r->decision == PDOS_DEC_CITY) {   /* extension D7d: a DOS cursor's typematic, decided again */
        int rep = 0;
        int n = city_out(ev, now_us, &sc, out, max, &rep, NULL);   /* a repeat is never passed */
        return n < 0 ? 0 : n;
    }
    if (r != NULL && r->decision == PDOS_DEC_RLIST && ((ev->vk & 0xFFu) == VK_UP_ || (ev->vk & 0xFFu) == VK_DOWN_)) {
        PdosRdIn in;                              /* extension D7f: the DOS bar's typematic (a view action only) */
        rlist_in(ev, &a, &sc, &in);
        return 0;
    }
    if (r != NULL && r->view == PDOS_AV_STEP && (a.bits & (PDOS_AA_UP | PDOS_AA_DOWN)) != 0u) {
        view(r, &a, &sc, ev, now_us);
    }
    if (f->dec == FD_PASS && r != NULL && r->decision == PDOS_DEC_PASS) {
        HostEvent e = as_windows(ev);
        return one(&e, out, max);
    }
    return 0;                                     /* at the edge, in T4, or its press consumed */
}

/* a key press: a repeat follows its press's decision; a new press is decided */
static int key_down(const HostEvent *ev, HostEvent *out, int max)
{
    unsigned vk = ev->vk & 0xFFu;
    Fd *f = &g_key[vk];
    uint64_t now_us;
    PdosAdaptSc sc;
    Act a;
    if (f->down) {                                /* a repeat: the press's decision */
        if (f->own) {
            return 0;                             /* D4cF (R6): an OWN press's repeats, as R:1D05:003E */
        }
        if (f->rep && ev->frame == f->frame && (ev->frame == PDOS_EVF_N || ev->frame == PDOS_EVF_A)) {
            return box_repeat(ev, f, out, max);   /* D4cF (R2); extension D6f: on its press's canvas */
        }
        if (f->dec == FD_PASS || f->dec == FD_ELSEWHERE || f->dec == FD_NONE) {
            HostEvent e = as_windows(ev);
            return one(&e, out, max);
        }
        return 0;                                 /* consumed, also for a 1:1 translation */
    }
    now_us = h_now();
    if (ev->frame != PDOS_EVF_N || !no_dos_key(vk)) {
        cancel_pending(now_us);                   /* D4cF (D4-3): a modifier or lock key on the N canvas is
                                                     no DOS key (kbhit, R:2045:2098): it cancels nothing */
    }
    g_actions++;
    memset(f, 0, sizeof *f);
    f->down = 1u;
    f->frame = ev->frame;
    /* extension FCE (begin): Escape without Alt or Ctrl on a core dialog whose DOS screen leaves with Escape
     * (pdos_fce_dialog) becomes that dialog's own cancel character: 1Bh marked PDOS_CHAR_TO_DIALOG with the
     * dialog's window in x, the press's scan (pdos_fce.h); its repeats are consumed (as an OWN press's, R6) and
     * its release is the core's, as a key's release after its press closed a dialog (pdos_fce.h) */
    if (vk == VK_ESCAPE_ && !g_key[VK_MENU_].down && !g_key[VK_CONTROL_].down && max >= 1) {
        uint16_t dlg = pdos_fce_dialog();
        if (dlg != 0u) {
            out[0] = mk(HOST_EV_CHAR, 0u, ev->scan, 0x1Bu, (int16_t)dlg, 0, PDOS_CHAR_TO_DIALOG);
            f->dec = FD_PASS;
            f->own = 1u;
            g_last = NULL;
            return 1;
        }
    }
    /* extension FCE (end) */
    if (ev->frame != PDOS_EVF_N && ev->frame != PDOS_EVF_A) {   /* a routed part's frame: no row */
        HostEvent e = as_windows(ev);
        f->dec = FD_PASS;
        g_last = NULL;
        return one(&e, out, max);
    }
    scene_of(ev->frame, now_us, &sc);           /* extension D6f: frame 2 has its rows (I-play, I-menubar, ...) */
    memset(&a, 0, sizeof a);
    a.k_short = a.k_hot = a.k_rel = -1;
    key_act(ev, &sc, &a);
    return decide(ev, &a, &sc, now_us, f, out, max);
}

static int key_up(const HostEvent *ev, HostEvent *out, int max)
{
    Fd *f = &g_key[ev->vk & 0xFFu];
    Fd d = *f;
    HostEvent e;
    memset(f, 0, sizeof *f);
    if (!d.down || d.dec == FD_PASS || d.dec == FD_ELSEWHERE || d.dec == FD_NONE) {
        e = as_windows(ev);                       /* a release with its press passed (or unseen) */
        return one(&e, out, max);
    }
    if (d.dec == FD_MAP) {
        e = mk(HOST_EV_KEYUP, d.vk2, d.scan2, 0u, 0, 0, 0u);
        return one(&e, out, max);
    }
    return 0;                                     /* consumed, pairs, drag */
}

static int character(const HostEvent *ev, HostEvent *out, int max)
{
    uint64_t now_us = h_now();
    PdosAdaptSc sc;
    Act a;
    cancel_pending(now_us);
    g_actions++;
    if (ev->frame != PDOS_EVF_N && ev->frame != PDOS_EVF_A) {
        HostEvent e = as_windows(ev);
        g_last = NULL;
        return one(&e, out, max);
    }
    scene_of(ev->frame, now_us, &sc);           /* extension D6f */
    memset(&a, 0, sizeof a);
    a.k_short = a.k_hot = a.k_rel = -1;
    a.bits = PDOS_AA_CHAR;
    return decide(ev, &a, &sc, now_us, NULL, out, max);
}

static int button_down(const HostEvent *ev, HostEvent *out, int max)
{
    int b = ev->type == HOST_EV_LBUTTONDOWN ? 0 : 1;
    Fd *f = &g_btn[b];
    uint64_t now_us;
    PdosAdaptSc sc;
    Act a;
    if (f->down && (f->dec == FD_CONSUME || f->dec == FD_PAIRS || f->dec == FD_DRAG)) {
        return 0;                                 /* a second press of a held button: its press's decision */
    }
    now_us = h_now();
    cancel_pending(now_us);
    g_actions++;
    memset(f, 0, sizeof *f);
    f->down = 1u;
    f->frame = ev->frame;
    if (ev->frame != PDOS_EVF_N && ev->frame != PDOS_EVF_A) {   /* a routed part's frame: no row */
        HostEvent e = as_windows(ev);
        f->dec = FD_PASS;
        f->has_pt = 1u;
        f->x = ev->x;
        f->y = ev->y;
        g_last = NULL;
        return one(&e, out, max);
    }
    scene_of(ev->frame, now_us, &sc);           /* extension D6f: frame 2's rows */
    memset(&a, 0, sizeof a);
    a.k_short = a.k_hot = a.k_rel = -1;
    a.bits = b == 0 ? PDOS_AA_LPRESS : PDOS_AA_RPRESS;
    if (b == 1 && is_custom(&sc)) {
        a.bits |= PDOS_AA_HELP;                 /* extension D5e: the right button, the help flag (R:1D05:0180) */
    }
    if (b == 1 && sc.scene == PDOS_AS_RMENU && (a.k_rel = (int)h_help_wnd(sc.r_hwnd)) != 0) {
        a.bits |= PDOS_AA_HELP;                 /* extension D6f: dialog 145's Help (R:1D05:0180..0187) */
    }
    if (sc.scene == PDOS_AS_PLAY) {
        int z = h_on_bar(ev->x, ev->y);
        if (z != 0) {
            /* extension D6f: I-menubar (R:0403:0676.., y < 8); extension D6fS-b: ORDERS without a unit, no box */
            a.bits |= z == 2 ? PDOS_AA_DEAD : PDOS_AA_ONBAR;
        }
    }
    if (sc.scene == PDOS_AS_SPACE && sc.l_hwnd != 0u && pdos_space_launch_hit(ev->x, ev->y)) {
        a.bits |= PDOS_AA_HOTKEY;               /* extension D7l: either button ([DB3A]) at x > F2h, y >= BEh with the
                                                   LAUNCH label (O18:0B6C..0B81; the screen's own sub-decision) */
    }
    return decide(ev, &a, &sc, now_us, f, out, max);
}

/* extension D5c (C.12.7): a drag's release on a setup page: a disabled row chooses nothing (R:1D05:01C5; D5cR: no
 * disabled row), an item row is its core item (D5cR: no Go Back row); elsewhere, on the difficulty page left of
 * x 135, the
 * portrait's level (O5:0061..0098: R:1DC4:007C((y - 12) / 35, 0, 4), the division an idiv); else outside the box
 * (the DOS -1) */
static void setup_release(const PdosAdaptSc *sc, const HostEvent *ev, Act *a)
{
    int dis = 0;
    int row = pdos_menubox_row(sc->box, ev->x, ev->y, &dis);
    int item = row >= 0 ? map_row(sc, row) : -1;
    if (row >= 0 && dis) {
        a->bits = PDOS_AA_LREL_DIS;
    } else if (row >= 0 && item >= 0) {
        a->k_rel = item;
        a->bits = PDOS_AA_LREL_ROW;
    } else if ((sc->scene & PDOS_AS_SETUP0) != 0u && ev->x < PDOS_SETUP_MOUSE_X) {
        int k = ((int)ev->y - 12) / 35;
        a->k_rel = k < 0 ? 0 : (k > 4 ? 4 : k);
        a->bits = PDOS_AA_PORTRAIT;
    }
}

/* extension D5e (C.12.7): a drag's release on a Customize box: an item row is its Region (4q + i); elsewhere is
 * outside the items (the DOS -1: the question asked again).  D5eR: the box has no Cancel row */
static void custom_release(const PdosAdaptSc *sc, const HostEvent *ev, Act *a)
{
    int dis = 0;
    int row = pdos_menubox_row(sc->box, ev->x, ev->y, &dis);
    int item = row >= 0 ? map_row(sc, row) : -1;
    if (row >= 0 && item >= 0) {                  /* D5eR: no Cancel row (the core's Cancel is Windows-only) */
        a->k_rel = item;
        a->bits = PDOS_AA_LREL_ROW;
    }
}

static int button_up(const HostEvent *ev, HostEvent *out, int max)
{
    int b = ev->type == HOST_EV_LBUTTONUP ? 0 : 1;
    Fd d = g_btn[b];
    HostEvent e;
    int ro = 0;                                   /* extension D6fS-b */
    int n;
    int k;
    memset(&g_btn[b], 0, sizeof g_btn[b]);
    if (!d.down || d.dec == FD_NONE) {
        if (ev->frame == PDOS_EVF_N) {
            pdos_diag_note(PDOS_DIAG_PAIR);       /* an N point with no press to follow */
            return 0;
        }
        e = a_mapped(ev, &ro);                    /* extension D6f */
        n = one(&e, out, max);
        if (ro != 0 && n == 1 && (k = put_reopen(out, n, max, ro)) > 0) {
            n = k;                                /* extension D6fS-b (ruling 4) */
        }
        return n;
    }
    switch (d.dec) {
    case FD_PASS:
    case FD_ELSEWHERE:
        e = a_mapped(ev, &ro);                    /* extension D6f: frame 2's drop-down points */
        if (ev->frame == PDOS_EVF_N || ev->frame == PDOS_EVF_RING) {
            if (!d.has_pt) {
                pdos_diag_note(PDOS_DIAG_PAIR);   /* C.12.2's defensive rule (a ring press has no point) */
                return 0;
            }
            e.x = d.x;                            /* where the press went (C.12.2) */
            e.y = d.y;
            ro = 0;
        }
        n = one(&e, out, max);
        if (ro != 0 && n == 1 && (k = put_reopen(out, n, max, ro)) > 0) {
            n = k;                                /* extension D6fS-b: an Options row's popup opened again */
        }
        return n;
    case FD_DRAG: {
        uint64_t now_us = h_now();
        PdosAdaptSc sc;
        Act a;
        int item = -1;
        /* extension D6f: decided at the press's canvas; a release with another frame (the map layer's, C.15.4 case
           13) is outside every DOS row */
        int same = b == 0 && ev->frame == d.frame && ev->ch != PDOS_CH_LOST;
        scene_of(d.frame == PDOS_EVF_A ? PDOS_EVF_A : PDOS_EVF_N, now_us, &sc);
        memset(&a, 0, sizeof a);
        a.k_short = a.k_hot = a.k_rel = -1;
        a.bits = PDOS_AA_LREL_OUT;                /* frames other than the press's: outside every DOS row (C.12.2);
                                                     a capture loss's release: no user release (D4cF, R5) */
        if (sc.scene == PDOS_AS_RLIST) {
            /* extension D7f: either button (R:1D05:016A..01D9: the right one sets the help flag); a capture loss or a
               release on another frame chooses nothing (no row: consumed), as the DOS box keeps waiting */
            int row = -1;
            a.right = b == 1;
            if (ev->frame != d.frame || ev->ch == PDOS_CH_LOST) {
                a.bits = 0u;
            } else if ((row = box_row_at(&sc, ev->x, ev->y, &item)) >= 0) {
                a.k_rel = row;
                a.bits = PDOS_AA_LREL_ROW;
            }
        } else if (same && ev->frame == PDOS_EVF_N && is_custom(&sc) && sc.box != NULL) {
            custom_release(&sc, ev, &a);          /* extension D5e (C.12.7) */
        } else if (same && ev->frame == PDOS_EVF_N && is_setup(&sc) && sc.box != NULL) {
            setup_release(&sc, ev, &a);           /* extension D5c (C.12.7) */
        } else if (same && (sc.scene == PDOS_AS_BOX || sc.scene == PDOS_AS_RMENU || sc.scene == PDOS_AS_AMSG) &&
                   sc.box != NULL) {
            /* R:1D05:018A..01B7; a re-skinned box (D5b): pdos_r_hit's row, and its core item (every row has one
               since the user's rule of 2026-10-16: no added Go Back or Cancel row) */
            if (box_row_at(&sc, ev->x, ev->y, &item) >= 0 && item >= 0) {
                a.k_rel = item;
                a.bits = PDOS_AA_LREL_ROW;
            }
        }
        return decide(ev, &a, &sc, now_us, NULL, out, max);
    }
    default:
        return 0;                                 /* consumed, pairs */
    }
}

static int move(const HostEvent *ev, HostEvent *out, int max)
{
    Fd *f = g_btn[0].down ? &g_btn[0] : (g_btn[1].down ? &g_btn[1] : NULL);
    HostEvent e = as_windows(ev);
    if (f == NULL || f->dec == FD_PASS || f->dec == FD_ELSEWHERE || f->dec == FD_NONE) {
        /* frame 2: a virtual-screen point (D6f: a drop-down's row goes to its item); frame 1: an N point, which the
           core never sees moving */
        e = a_mapped(ev, NULL);
        return ev->frame == PDOS_EVF_N ? 0 : one(&e, out, max);
    }
    if (f->dec == FD_DRAG && ev->frame == f->frame && (ev->frame == PDOS_EVF_N || ev->frame == PDOS_EVF_A)) {
        uint64_t now_us = h_now();
        PdosAdaptSc sc;
        int item = -1;
        int row;
        scene_of(ev->frame, now_us, &sc);        /* extension D6f: an A box's drag too */
        if (sc.scene == PDOS_AS_RLIST) {
            h_box_view(&sc, now_us, box_row_at(&sc, ev->x, ev->y, &item));   /* extension D7f: none off the rows
                                                                                 (R:1D05:0233) */
        } else if ((sc.scene == PDOS_AS_BOX || sc.scene == PDOS_AS_RMENU || sc.scene == PDOS_AS_AMSG || is_setup(&sc)) &&
            sc.box != NULL) {
            row = box_row_at(&sc, ev->x, ev->y, &item);   /* the drag's highlight (C.12.5) */
            if (row >= 0) {
                h_box_view(&sc, now_us, row);
            }
        }
    }
    return 0;
}

int pdos_adapt_filter(const HostEvent *ev, HostEvent *out, int max)
{
    int n;
    HostEvent half;
    if (max < 1) {
        return 0;
    }
    if (ev->frame == PDOS_EVF_N && pdos_compose_n_scale() == 2) {
        half = *ev;                               /* OPT-GFX-PC98-03: a point of the 640 x 400 N frame, in DOS pixels */
        half.x = (int16_t)(ev->x >= 0 ? ev->x / 2 : (ev->x - 1) / 2);
        half.y = (int16_t)(ev->y >= 0 ? ev->y / 2 : (ev->y - 1) / 2);
        ev = &half;
    }
    switch (ev->type) {
    case HOST_EV_KEYDOWN:
        n = key_down(ev, out, max);
        break;
    case HOST_EV_KEYUP:
        n = key_up(ev, out, max);
        break;
    case HOST_EV_CHAR:
        n = character(ev, out, max);
        break;
    case HOST_EV_LBUTTONDOWN:
    case HOST_EV_RBUTTONDOWN:
        n = button_down(ev, out, max);
        break;
    case HOST_EV_LBUTTONUP:
    case HOST_EV_RBUTTONUP:
        n = button_up(ev, out, max);
        break;
    case HOST_EV_MOUSEMOVE:
        n = move(ev, out, max);
        break;
    default: {
        HostEvent e = as_windows(ev);             /* the close box and anything else: unchanged */
        n = one(&e, out, max);
        break;
    }
    }
    return n < 0 ? 0 : (n > max ? max : n);
}

int pdos_adapt_note(const HostEvent *ev)
{
    Fd *f;
    int b;
    switch (ev->type) {
    case HOST_EV_KEYDOWN:
        f = &g_key[ev->vk & 0xFFu];
        if (f->down) {
            return fd_routed(f);                  /* a repeat follows its press */
        }
        cancel_pending(h_now());                  /* a user action on frame 0, 3 or 4 (C.13.4) */
        memset(f, 0, sizeof *f);
        f->down = 1u;
        f->dec = FD_ELSEWHERE;
        f->frame = ev->frame;
        return 0;
    case HOST_EV_KEYUP:
        f = &g_key[ev->vk & 0xFFu];
        if (fd_routed(f)) {
            return 1;                             /* the filter applies the press's decision */
        }
        memset(f, 0, sizeof *f);
        return 0;
    case HOST_EV_CHAR:
        cancel_pending(h_now());
        return 0;
    case HOST_EV_LBUTTONDOWN:
    case HOST_EV_RBUTTONDOWN:
        b = ev->type == HOST_EV_LBUTTONDOWN ? 0 : 1;
        f = &g_btn[b];
        if (fd_routed(f)) {
            return 1;
        }
        cancel_pending(h_now());
        memset(f, 0, sizeof *f);
        f->down = 1u;
        f->dec = FD_ELSEWHERE;
        f->frame = ev->frame;
        if (ev->frame != PDOS_EVF_RING) {       /* a ring press has no point (C.12.2) */
            f->has_pt = 1u;
            f->x = ev->x;
            f->y = ev->y;
        }
        return 0;
    case HOST_EV_LBUTTONUP:
    case HOST_EV_RBUTTONUP:
        b = ev->type == HOST_EV_LBUTTONUP ? 0 : 1;
        f = &g_btn[b];
        if (fd_routed(f)) {
            return 1;
        }
        memset(f, 0, sizeof *f);
        return 0;
    case HOST_EV_MOUSEMOVE:
        f = g_btn[0].down ? &g_btn[0] : (g_btn[1].down ? &g_btn[1] : NULL);
        if (f == NULL) {
            return 0;
        }
        if (fd_routed(f)) {
            return 1;
        }
        if (f->dec == FD_ELSEWHERE && f->has_pt && ev->frame != PDOS_EVF_RING) {
            f->x = ev->x;                         /* the last move's point (C.12.2) */
            f->y = ev->y;
        }
        return 0;
    default:
        return 0;
    }
}
