/*
 * test_input.c - the presentation's two input stages (extension D3; ext-d1-draft-A.md 10.1, 10.2,
 * 13.4): the arrival stage (present/arrive.c) with S2's Alt rule moved there, the Alt, Ctrl and Shift
 * hold rule and the Ctrl+Shift+Backspace chord (decision K3), the masked MK bits of held keys
 * (RV1-15), the outside-image press rule (F100), the press latch with a stub map layer (RV2-3),
 * HostEvent.frame stamping (K5) and the wheel (I8); the filter stage (present/input.c, CIV_OBSERVER
 * only) by frame with stub dispatch entries, area C's note (C-11) and the release (I4); the player's
 * profile switch and its refusal cadence (RV1-8).  Extension D4c1 (C.15.2): area C's filter stage
 * (present/dos/pdos_adapt.c) on synthetic scenes through its hooks: every D4 row's events, the pairing
 * rule for pass, consume, 1:1, pairs and drag decisions with repeats, the note's cancels and its routing of
 * later parts across frames (a switch or a focus loss between press and release), the output bound, the
 * queued steps, and present/input.c's D4c1 defaults.  Extension D4c2: the default pending release is the
 * pending translations' (pdos_pend_release: a waiting step at the sync after its start), and a frame-0 key
 * press through the filter stage cancels it.  Extension D4cF: the capture loss's releases carry
 * PI_CH_CAPTURE_LOST (R5); the rows I-intro/modifier and I-birth/modifier (the user's direction on D4-3:
 * 38 rows).  Extension D5b (C.15.2's re-skinned menu-box rows): the I-menu rows on a synthetic re-skinned
 * box (PDOS_AS_RMENU) through the R hooks (pdos_r_hit's geometry on the box, the box's own highlight): 49
 * rows; the drag highlight follows the R hit, a disabled row and a row without a core item.  Extension D5c
 * (C.12.7): the I-setup rows on the synthetic box as a setup page (PDOS_AS_SETUP0..2 with a row map; D5cR: DOS's
 * rows only, the tribe page's core list with its rowless Custom., item 0) through the setup hooks (the page's own
 * row): 75 rows; Up and Down pass only where the core's wrapping move lands on the next row; D5cR: while the core's
 * selection is Custom. (PdosAdaptSc.bar_off) Up and Down click the next row's item and Return or Space click the
 * bar's item, then Return; a release where D5c's Go Back row was is outside the box.  Extension D5d (C.12.7):
 * the I-text rows on a name page (PDOS_AS_TEXT: Ins as Space then Left, the editing keys passed, a press as
 * Return, the rest consumed; the core's EDIT not ready consumes everything) and the I-wait rows on dialog 151
 * (PDOS_AS_WAIT: any key passed, a left press passed in class X at dialog 151's window, else the movie's):
 * 83 rows.  Extension D5e (C.12.7): the I-custom rows on the synthetic box as a Customize question
 * (PDOS_AS_CUSTOM with question 1, PDOS_AS_CUSTOM3 with question 3; the row map 4q + i, three items; D5eR: no Cancel
 * row) through the Customize hooks (dialog 143's controls, the view's next question): a choice clicks its Region
 * and moves the view on (after the fourth also Return), Up, Down and a hotkey only select, a right press or Alt+H
 * clicks the question's help region, Escape, a release below the items (where ruling 5's Cancel row was) and the
 * edges are consumed, the transition consumes everything; the help screen's I-wait rows (PDOS_AS_HELP: a key or a
 * left press as Return): 95 rows (D5cR and D5eR: 94).
 * Extension D5f (C.12.7): the I-wait rows on the Hall of Fame (PDOS_AS_FAME: any key passed, a left press passed
 * in class X at ShowHallOfFame's dialog 148, else the movie's, a modifier alone and the right button consumed):
 * 98 rows with D5cR (I-setup/goback and I-setup/release-disabled out, I-setup/bar-move and I-setup/bar-choose in)
 * and D5eR (I-custom/cancel out).
 * Extension D5K (the user's D5-6 report of 2026-10-16): the setup MenuZ without the keyboard focus (the unfocused
 * hook; after the Windows-only Go Back to the difficulty page): Up and Down click the item and press OK released off
 * it, Return and Space click OK, a step's letter and Return are the item's and OK's clicks, the release and repeats
 * are consumed; with the focus, in T4, on an edge, on the title box and on frame 0 (I2) nothing changes.
 * Extension D6f (C.12.8, C.15.4 case 13): the A canvas's rows on synthetic frame-2 scenes (the ascene hook):
 * I-play's F1..F10 as complete Ctrl+digit pairs (with Ctrl or Shift held they pass), Alt+V, Alt+G and Alt+Q through
 * the menu-path hook (with the user's Alt held by the core, else Alt around the first letter; no path: consumed),
 * I-menubar's points inside a synthetic drop-down (an item's centre, the popup's top-left, elsewhere the identity)
 * for presses, moves and releases, the bar press, I-menu on frame-2 points (the drag, the release's click, case 13:
 * a drag released on the map layer's frame 3 is outside every row), a re-skinned message box (a button row's
 * release clicks the button), dialog 145's Help (Alt+H and the right button click it), I-pass elsewhere: 115 rows.
 * Extension D7b (C.14.2): Intelligence's wait for INFO (PDOS_AS_REPORT_INFO, the I-report/info rows): keys pass,
 * either button passes at the class-P point of the DOS point in the report's dialog 148 (the DOS point handed to the
 * point hook; consumed without the window or outside it, no class-X fallback), a modifier alone is consumed: 123
 * rows.
 * Extension D7d (C.12.7 I-city): the DOS city screen (PDOS_AS_CITY) through a synthetic city hook: its key as its
 * character message alone (a letter, a digit, '#'), Escape's pair for the screen's exit, the key itself with its
 * release where the core's screen leaves on it too (Return, Escape, Q), a click at the class-W point of the hook's
 * logical point in the city window (consumed without the window), nothing for a DOS view action, the release
 * consumed, a cursor's repeats decided again, a modifier and a character consumed: 127 rows.
 * Extension D7o (a D7d follow-up, row 97): no host input opens the City menu over the DOS city screen: Alt alone
 * consumed, Alt+letter decided without its character (AL 0) and never passed itself, F10 decided as a key, a press
 * at the Windows bar's City item the DOS screen's press.
 * Extension D7f (C.12.8 I-menu, I-stack): the DOS list, production, buy and unit stack boxes (PDOS_AS_RLIST) through
 * synthetic rd hooks: a chosen list item as the pick's click and five pending steps ending in Return at LB_SEL k, the
 * buy question's MenuZ item as its click and Return at MZ_SEL k, a view key consumed, a stack row with one unit as
 * the row's click and Return at STACK_WOKEN, a press on a box consumed with its release choosing the row under it
 * (the right button's help flag passed), a release off the box the dialog's cancel (refused without FCE's dialog),
 * the repeats of Up and Down decided again, a modifier, a character and the not-ready box consumed: 153 rows.
 * Extension D7h (I-pedia): the DOS Civilopedia (PDOS_AS_PEDIA) through a synthetic pedia hook: an index entry as the
 * list pick's click and five pending steps ending in Return at LB_SEL k, MORE a view action, EXIT the list dialog's
 * cancel (refused without FCE's dialog), a page's key or button Return's pair, its Return and Space (on the focused
 * OK) passed with their repeats and releases, a terrain's first key the turn (a view action), the other releases and
 * repeats consumed, a modifier, a character and the not-ready Civilopedia consumed: 161 rows.
 * Extension D7g2 (I-wait/note-*): a note (PDOS_AS_NOTE): Return passed with its release, any other key or a left
 * press Return's pair (its repeat, character and release consumed), a modifier, a character and the right button
 * consumed: 166 rows.
 * Headless, no window, no original data.
 *
 * Usage: test_input <gamedata> <outdir>   (neither is read)
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../platform/w16/vm.h"
#include "../platform/w16/w16_obs.h"
#include "../present/dos/pdos_adapt.h"
#include "../present/dos/pdos_common.h"
#include "../present/dos/pdos_pend.h"
#include "../present/dos/pdos_rdlg.h"           /* extension D7f: PdosRdIn, PdosRdStep */
#include "../present/dos/pdos_reskin.h"
#include "../present/dos/pdos_scn_city.h"     /* extension D7d: PdosCityIn */
#include "../present/dos/pdos_scn_custom.h"
#include "../present/dos/pdos_scn_setup.h"
#include "../present/dos/pdos_seq.h"
#include "../present/dos/pdos_tl.h"
#include "../present/dos/pdos_ui.h"
#include "../present/frame.h"
#include "../present/input.h"
#include "../present/present.h"
#include "../present/psnes_profile.h"         /* MODERN-30: psnes_dialog_input */
#include "headless/host_headless.h"

static int g_checks;
static int g_fail;

#define CHECK(c, ...)                                                                              \
    do {                                                                                           \
        g_checks++;                                                                                \
        if (!(c)) {                                                                                \
            g_fail++;                                                                              \
            printf("FAIL line %d: ", __LINE__);                                                    \
            printf(__VA_ARGS__);                                                                   \
            printf("\n");                                                                          \
        }                                                                                          \
    } while (0)

/* virtual keys and MK_ flags (windows.h 3.1) */
enum { T_BACK = 0x08, T_TAB = 0x09, T_RETURN = 0x0D, T_SHIFT = 0x10, T_CONTROL = 0x11,
       T_MENU = 0x12 };
enum { T_MKL = 1, T_MKR = 2, T_MKS = 4, T_MKC = 8 };

static PiOut g_o;                         /* the last arrival's output */
static uint32_t g_view[1400 * 960];       /* the 640x480 frame at 2x2: image x 60..1339 */

/* the host x of logical x (the image starts at host x 60) */
static int32_t hxx(int32_t lx)
{
    return 60 + 2 * lx;
}

static void key(int down, unsigned vk, unsigned scan, unsigned mods, int repeat, unsigned ch)
{
    PiKey k;
    memset(&k, 0, sizeof k);
    k.down = (uint8_t)down;
    k.repeat = (uint8_t)repeat;
    k.mods = (uint8_t)mods;
    k.vk = (uint16_t)vk;
    k.scan = (uint16_t)scan;
    k.ch = (uint16_t)ch;
    pi_arrive_key(&k, &g_o);
}

static void mouse(uint16_t type, int32_t hx, int32_t hy, unsigned buttons)
{
    pi_arrive_mouse(type, hx, hy, (uint16_t)buttons, &g_o);
}

static int is_key(int i, uint16_t type, unsigned vk)
{
    return i < g_o.n && g_o.ev[i].type == type && g_o.ev[i].vk == vk;
}

static int is_mouse(int i, uint16_t type, int x, int y, unsigned buttons, unsigned frame)
{
    return i < g_o.n && g_o.ev[i].type == type && g_o.ev[i].x == x && g_o.ev[i].y == y &&
           g_o.ev[i].buttons == buttons && g_o.ev[i].frame == frame;
}

/* a test profile for the DOS slot: a 640x480 frame (so the view's mapping stays the Windows one)
 * and a chosen input frame */
static PresentFrame g_tf;
static uint8_t g_tframe = 2u;

static int tp_available(const char **reason)
{
    (void)reason;
    return 1;
}

static int tp_shows_core(void)
{
    return 0;
}

static const PresentFrame *tp_frame(PresentRect *damage)
{
    *damage = g_tf.damage;
    memset(&g_tf.damage, 0, sizeof g_tf.damage);
    return &g_tf;
}

static const PresentFrame *tp_peek(void)
{
    return &g_tf;
}

static int tp_cursor(PresentCursor *out, int *changed)
{
    (void)out;
    *changed = 0;
    return 0;
}

static uint8_t tp_input_frame(void)
{
    return g_tframe;
}

static const PresentProfile g_tp = {"test", tp_available, NULL, NULL, NULL, NULL, NULL,
                                    tp_shows_core, tp_frame, tp_peek, tp_cursor, NULL,
                                    tp_input_frame, NULL, NULL};   /* square_only: NULL (D7h side fix; found by D7g) */

static void setup(void)
{
    present_reset();                     /* the arrival stage's state too (10.1) */
    pi_set_layer(NULL);
    present_set_options(PRESENT_INTEGER, PRESENT_NEAREST, PRESENT_SQUARE);
    present_set_view(g_view, 1400, 960);
}

/* ---- S2's rules, moved (F101; review P5MT-2) -------------------------------------------------- */
static void alt_rule(void)
{
    setup();
    key(1, T_MENU, 0x38, PI_ALT, 0, 0);
    CHECK(g_o.n == 0 && g_o.cmd == PI_CMD_NONE, "an Alt press is held back");
    key(1, T_MENU, 0x38, PI_ALT, 1, 0);
    CHECK(g_o.n == 0, "and its auto-repeat");
    key(0, T_MENU, 0x38, 0, 0, 0);
    CHECK(g_o.n == 2 && is_key(0, HOST_EV_KEYDOWN, T_MENU) && g_o.ev[0].scan == 0x38 &&
              is_key(1, HOST_EV_KEYUP, T_MENU),
          "Alt alone: its press and release together (n %d)", g_o.n);
    /* Alt+Enter */
    key(1, T_MENU, 0x38, PI_ALT, 0, 0);
    key(1, T_RETURN, 0x1C, PI_ALT, 0, 0x800D);
    CHECK(g_o.n == 0 && g_o.cmd == PI_CMD_FULLSCREEN, "Alt+Enter: full screen, no event");
    key(1, T_RETURN, 0x1C, PI_ALT, 1, 0x800D);
    CHECK(g_o.n == 0 && g_o.cmd == PI_CMD_NONE, "its repeat: nothing");
    key(0, T_RETURN, 0x1C, 0, 0, 0);
    CHECK(g_o.n == 0, "its Enter release: nothing");
    key(0, T_MENU, 0x38, 0, 0, 0);
    CHECK(g_o.n == 0, "its Alt release: nothing (the menu bar does not open)");
    /* Alt+Enter, then Alt+F: the Alt press goes first */
    key(1, T_MENU, 0x38, PI_ALT, 0, 0);
    key(1, T_RETURN, 0x1C, PI_ALT, 0, 0x800D);
    key(1, 'F', 0x21, PI_ALT, 0, 0x8066);
    CHECK(g_o.n == 2 && is_key(0, HOST_EV_KEYDOWN, T_MENU) && is_key(1, HOST_EV_KEYDOWN, 'F') &&
              g_o.ev[1].ch == 0x8066,
          "Alt+Enter, then Alt+F: Alt, then F with its character");
    key(0, T_RETURN, 0x1C, 0, 0, 0);
    CHECK(g_o.n == 0, "the chord's Enter release: nothing");
    key(0, 'F', 0x21, 0, 0, 0);
    CHECK(g_o.n == 1 && is_key(0, HOST_EV_KEYUP, 'F'), "F's release");
    key(0, T_MENU, 0x38, 0, 0, 0);
    CHECK(g_o.n == 1 && is_key(0, HOST_EV_KEYUP, T_MENU), "Alt's release");
    /* Alt released before Enter: the chord key's repeats and release still belong to the chord */
    key(1, T_MENU, 0x38, PI_ALT, 0, 0);
    key(1, T_RETURN, 0x1C, PI_ALT, 0, 0x800D);
    key(0, T_MENU, 0x38, 0, 0, 0);
    key(1, T_RETURN, 0x1C, 0, 1, 0x800D);
    CHECK(g_o.n == 0 && g_o.cmd == PI_CMD_NONE, "Enter repeating after Alt's release: nothing");
    key(0, T_RETURN, 0x1C, 0, 0, 0);
    CHECK(g_o.n == 0, "and its release: nothing (no stuck key)");
    key(1, T_RETURN, 0x1C, 0, 0, 0x800D);
    CHECK(g_o.n == 1 && is_key(0, HOST_EV_KEYDOWN, T_RETURN), "a new Enter press is delivered");
    key(0, T_RETURN, 0x1C, 0, 0, 0);
    /* a mouse press delivers a held Alt first */
    key(1, T_MENU, 0x38, PI_ALT, 0, 0);
    mouse(HOST_EV_LBUTTONDOWN, hxx(10), 20, T_MKL);
    CHECK(g_o.n == 2 && is_key(0, HOST_EV_KEYDOWN, T_MENU) &&
              is_mouse(1, HOST_EV_LBUTTONDOWN, 10, 10, T_MKL, 0) && g_o.capture == PI_CAPTURE_TAKE,
          "Alt, then a press: Alt first; the capture taken");
    mouse(HOST_EV_LBUTTONUP, hxx(10), 20, 0);
    CHECK(g_o.n == 1 && g_o.capture == PI_CAPTURE_RELEASE, "the release; the capture released");
    key(0, T_MENU, 0x38, 0, 0, 0);
    CHECK(g_o.n == 1 && is_key(0, HOST_EV_KEYUP, T_MENU), "Alt's release");
    /* focus loss */
    key(1, T_MENU, 0x38, PI_ALT, 0, 0);
    pi_arrive_focus_lost(&g_o);
    CHECK(g_o.n == 0, "focus lost with a held-back Alt: nothing delivered");
    key(0, T_MENU, 0x38, 0, 0, 0);
    CHECK(g_o.n == 1 && is_key(0, HOST_EV_KEYUP, T_MENU),
          "a release of a key not delivered is delivered (S2)");
    key(1, T_MENU, 0x38, PI_ALT, 0, 0);
    key(1, T_SHIFT, 0x2A, PI_ALT | PI_SHIFT, 0, 0);
    CHECK(g_o.n == 2 && is_key(0, HOST_EV_KEYDOWN, T_MENU) && is_key(1, HOST_EV_KEYDOWN, T_SHIFT),
          "Shift while Alt is down: not held (Alt first, then Shift)");
    pi_arrive_focus_lost(&g_o);
    CHECK(g_o.n == 4 && is_key(0, HOST_EV_KEYDOWN, T_TAB) && g_o.ev[0].scan == 0x0F &&
              is_key(1, HOST_EV_KEYUP, T_TAB) && is_key(2, HOST_EV_KEYUP, T_SHIFT) &&
              g_o.ev[2].scan == 0x2A && is_key(3, HOST_EV_KEYUP, T_MENU) && g_o.ev[3].scan == 0x38,
          "focus lost with Alt down: Tab, then Tab, Shift and Alt released (n %d)", g_o.n);
    pi_arrive_focus_lost(&g_o);
    CHECK(g_o.n == 0, "focus lost again: nothing");
}

/* ---- the hold rule and the profile chord (decision K3; draft A 10.2) --------------------------- */
static void hold_rule(void)
{
    setup();
    key(1, T_CONTROL, 0x1D, PI_CTRL, 0, 0);
    CHECK(g_o.n == 0, "a Ctrl press is held back while Alt is up");
    key(1, T_CONTROL, 0x1D, PI_CTRL, 1, 0);
    CHECK(g_o.n == 0, "and its repeat");
    key(1, 'S', 0x1F, PI_CTRL, 0, 0x8013);
    CHECK(g_o.n == 2 && is_key(0, HOST_EV_KEYDOWN, T_CONTROL) && g_o.ev[0].scan == 0x1D &&
              is_key(1, HOST_EV_KEYDOWN, 'S') && g_o.ev[1].ch == 0x8013,
          "Ctrl+S: Ctrl, then S (the accelerator works)");
    key(0, 'S', 0x1F, 0, 0, 0);
    key(0, T_CONTROL, 0x1D, 0, 0, 0);
    CHECK(g_o.n == 1 && is_key(0, HOST_EV_KEYUP, T_CONTROL), "Ctrl's release");
    key(1, T_SHIFT, 0x2A, PI_SHIFT, 0, 0);
    CHECK(g_o.n == 0, "a Shift press is held back");
    key(1, 'A', 0x1E, PI_SHIFT, 0, 0x8041);
    CHECK(g_o.n == 2 && is_key(0, HOST_EV_KEYDOWN, T_SHIFT) && is_key(1, HOST_EV_KEYDOWN, 'A'),
          "Shift+A: Shift, then A");
    key(0, 'A', 0x1E, 0, 0, 0);
    key(0, T_SHIFT, 0x2A, 0, 0, 0);
    key(1, T_CONTROL, 0x1D, PI_CTRL, 0, 0);
    key(0, T_CONTROL, 0x1D, 0, 0, 0);
    CHECK(g_o.n == 2 && is_key(0, HOST_EV_KEYDOWN, T_CONTROL) && is_key(1, HOST_EV_KEYUP, T_CONTROL),
          "Ctrl released alone: its press and release together (a lone key still skips a movie)");
    /* the chord */
    key(1, T_CONTROL, 0x1D, PI_CTRL, 0, 0);
    key(1, T_SHIFT, 0x2A, PI_CTRL | PI_SHIFT, 0, 0);
    CHECK(g_o.n == 0, "Ctrl, then Shift: both held");
    key(1, T_BACK, 0x0E, PI_CTRL | PI_SHIFT, 0, 0x807F);
    CHECK(g_o.n == 0 && g_o.cmd == PI_CMD_PROFILE, "Ctrl+Shift+Backspace: the profile command");
    key(1, T_BACK, 0x0E, PI_CTRL | PI_SHIFT, 1, 0x807F);
    CHECK(g_o.n == 0 && g_o.cmd == PI_CMD_NONE, "its repeat: nothing");
    key(0, T_BACK, 0x0E, 0, 0, 0);
    CHECK(g_o.n == 0, "its Backspace release: nothing");
    key(0, T_SHIFT, 0x2A, 0, 0, 0);
    CHECK(g_o.n == 0, "the chord's Shift release: nothing");
    key(0, T_CONTROL, 0x1D, 0, 0, 0);
    CHECK(g_o.n == 0, "the chord's Ctrl release: nothing");
    /* the arrival's own key state suffices (the host's modifier state not given) */
    key(1, T_SHIFT, 0x2A, 0, 0, 0);
    key(1, T_CONTROL, 0x1D, 0, 0, 0);
    key(1, T_BACK, 0x0E, 0, 0, 0x807F);
    CHECK(g_o.n == 0 && g_o.cmd == PI_CMD_PROFILE, "Shift, Ctrl, Backspace: the chord");
    /* another key after the chord: the held presses first, in press order */
    key(1, 'X', 0x2D, PI_CTRL | PI_SHIFT, 0, 0x8018);
    CHECK(g_o.n == 3 && is_key(0, HOST_EV_KEYDOWN, T_SHIFT) && is_key(1, HOST_EV_KEYDOWN, T_CONTROL) &&
              is_key(2, HOST_EV_KEYDOWN, 'X'),
          "then X: Shift, Ctrl (press order), X (n %d)", g_o.n);
    key(0, T_BACK, 0x0E, 0, 0, 0);
    CHECK(g_o.n == 0, "the chord's Backspace release: nothing");
    key(0, 'X', 0x2D, 0, 0, 0);
    key(0, T_CONTROL, 0x1D, 0, 0, 0);
    CHECK(g_o.n == 1 && is_key(0, HOST_EV_KEYUP, T_CONTROL), "Ctrl's release, delivered now");
    key(0, T_SHIFT, 0x2A, 0, 0, 0);
    CHECK(g_o.n == 1 && is_key(0, HOST_EV_KEYUP, T_SHIFT), "Shift's release, delivered now");
    /* not the chord: Ctrl+Backspace, Alt+Ctrl+Shift+Backspace */
    key(1, T_CONTROL, 0x1D, PI_CTRL, 0, 0);
    key(1, T_BACK, 0x0E, PI_CTRL, 0, 0x807F);
    CHECK(g_o.n == 2 && is_key(0, HOST_EV_KEYDOWN, T_CONTROL) && is_key(1, HOST_EV_KEYDOWN, T_BACK) &&
              g_o.ev[1].ch == 0x807F && g_o.cmd == PI_CMD_NONE,
          "Ctrl+Backspace: delivered");
    key(0, T_BACK, 0x0E, 0, 0, 0);
    key(0, T_CONTROL, 0x1D, 0, 0, 0);
    key(1, T_MENU, 0x38, PI_ALT, 0, 0);
    key(1, T_CONTROL, 0x1D, PI_ALT | PI_CTRL, 0, 0);
    CHECK(g_o.n == 2 && is_key(0, HOST_EV_KEYDOWN, T_MENU) && is_key(1, HOST_EV_KEYDOWN, T_CONTROL),
          "Ctrl while Alt is down: not held (Alt first, then Ctrl)");
    key(1, T_SHIFT, 0x2A, PI_ALT | PI_CTRL | PI_SHIFT, 0, 0);
    key(1, T_BACK, 0x0E, PI_ALT | PI_CTRL | PI_SHIFT, 0, 0);
    CHECK(g_o.n == 1 && is_key(0, HOST_EV_KEYDOWN, T_BACK) && g_o.cmd == PI_CMD_NONE,
          "Alt+Ctrl+Shift+Backspace: not the chord, delivered");
    pi_arrive_focus_lost(&g_o);
    CHECK(g_o.n == 6 && is_key(0, HOST_EV_KEYDOWN, T_TAB) && is_key(1, HOST_EV_KEYUP, T_BACK) &&
              is_key(2, HOST_EV_KEYUP, T_TAB) && is_key(3, HOST_EV_KEYUP, T_SHIFT) &&
              is_key(4, HOST_EV_KEYUP, T_CONTROL) && is_key(5, HOST_EV_KEYUP, T_MENU),
          "focus lost: Tab, then Backspace, Tab, Shift, Ctrl and Alt released in key order (n %d)",
          g_o.n);
    /* a mouse press delivers held keys first and carries the host's bits */
    key(1, T_SHIFT, 0x2A, PI_SHIFT, 0, 0);
    mouse(HOST_EV_LBUTTONDOWN, hxx(20), 40, T_MKL | T_MKS);
    CHECK(g_o.n == 2 && is_key(0, HOST_EV_KEYDOWN, T_SHIFT) &&
              is_mouse(1, HOST_EV_LBUTTONDOWN, 20, 20, T_MKL | T_MKS, 0),
          "Shift, then a press: Shift first, the press with MK_SHIFT");
    mouse(HOST_EV_LBUTTONUP, hxx(20), 40, T_MKS);
    key(0, T_SHIFT, 0x2A, 0, 0, 0);
    /* RV1-15: the bit of a held key is masked in moves and releases */
    key(1, T_CONTROL, 0x1D, PI_CTRL, 0, 0);
    mouse(HOST_EV_MOUSEMOVE, hxx(5), 10, T_MKC);
    CHECK(g_o.n == 1 && is_mouse(0, HOST_EV_MOUSEMOVE, 5, 5, 0, 0),
          "Ctrl held: MK_CONTROL masked in a move (buttons %u)", g_o.n ? g_o.ev[0].buttons : 0u);
    key(1, T_SHIFT, 0x2A, PI_CTRL | PI_SHIFT, 0, 0);
    mouse(HOST_EV_MOUSEMOVE, hxx(6), 10, T_MKC | T_MKS);
    CHECK(g_o.n == 1 && g_o.ev[0].buttons == 0u, "Ctrl and Shift held: both masked");
    mouse(HOST_EV_LBUTTONDOWN, hxx(6), 10, T_MKL | T_MKC | T_MKS);
    CHECK(g_o.n == 3 && is_key(0, HOST_EV_KEYDOWN, T_CONTROL) && is_key(1, HOST_EV_KEYDOWN, T_SHIFT) &&
              is_mouse(2, HOST_EV_LBUTTONDOWN, 6, 5, T_MKL | T_MKC | T_MKS, 0),
          "the press: Ctrl and Shift first, the press with the host's bits");
    key(0, T_SHIFT, 0x2A, 0, 0, 0);
    key(1, T_SHIFT, 0x2A, PI_CTRL | PI_SHIFT, 0, 0);
    CHECK(g_o.n == 0, "Shift pressed again while Ctrl is delivered: held");
    mouse(HOST_EV_MOUSEMOVE, hxx(7), 10, T_MKL | T_MKC | T_MKS);
    CHECK(g_o.n == 1 && g_o.ev[0].buttons == (T_MKL | T_MKC),
          "a move while held: MK_SHIFT masked, MK_CONTROL kept (%u)", g_o.n ? g_o.ev[0].buttons : 0u);
    mouse(HOST_EV_LBUTTONUP, hxx(7), 10, T_MKC | T_MKS);
    CHECK(g_o.n == 1 && is_mouse(0, HOST_EV_LBUTTONUP, 7, 5, T_MKC, 0),
          "the release: MK_SHIFT masked (%u)", g_o.n ? g_o.ev[0].buttons : 0u);
    key(0, T_SHIFT, 0x2A, 0, 0, 0);
    CHECK(g_o.n == 2 && is_key(0, HOST_EV_KEYDOWN, T_SHIFT) && is_key(1, HOST_EV_KEYUP, T_SHIFT),
          "Shift released alone: press and release");
    key(0, T_CONTROL, 0x1D, 0, 0, 0);
    /* focus loss drops held keys */
    key(1, T_CONTROL, 0x1D, PI_CTRL, 0, 0);
    key(1, T_SHIFT, 0x2A, PI_CTRL | PI_SHIFT, 0, 0);
    pi_arrive_focus_lost(&g_o);
    CHECK(g_o.n == 0, "focus lost with Ctrl and Shift held: nothing delivered");
    key(1, 'Q', 0x10, 0, 0, 0x8071);
    CHECK(g_o.n == 1 && is_key(0, HOST_EV_KEYDOWN, 'Q'), "the dropped keys are not delivered later");
    key(0, 'Q', 0x10, 0, 0, 0);
    /* a held key released alone comes after the presses held before it (press order) */
    key(1, T_CONTROL, 0x1D, PI_CTRL, 0, 0);
    key(1, T_SHIFT, 0x2A, PI_CTRL | PI_SHIFT, 0, 0);
    key(0, T_SHIFT, 0x2A, PI_CTRL, 0, 0);
    CHECK(g_o.n == 3 && is_key(0, HOST_EV_KEYDOWN, T_CONTROL) && is_key(1, HOST_EV_KEYDOWN, T_SHIFT) &&
              is_key(2, HOST_EV_KEYUP, T_SHIFT),
          "Ctrl and Shift held, Shift released: Ctrl, Shift, Shift's release (n %d)", g_o.n);
    key(0, T_CONTROL, 0x1D, 0, 0, 0);
    CHECK(g_o.n == 1 && is_key(0, HOST_EV_KEYUP, T_CONTROL), "then Ctrl's release");
    /* Alt+Enter serves only the held Alt: a Shift held before it keeps its delivery (S2) */
    key(1, T_SHIFT, 0x2A, PI_SHIFT, 0, 0);
    key(1, T_MENU, 0x38, PI_ALT | PI_SHIFT, 0, 0);
    key(1, T_RETURN, 0x1C, PI_ALT | PI_SHIFT, 0, 0x800D);
    CHECK(g_o.n == 0 && g_o.cmd == PI_CMD_FULLSCREEN, "Shift, then Alt+Enter: full screen, no event");
    key(0, T_RETURN, 0x1C, PI_SHIFT, 0, 0);
    key(0, T_MENU, 0x38, PI_SHIFT, 0, 0);
    CHECK(g_o.n == 0, "the chord's Enter and Alt releases: nothing");
    key(0, T_SHIFT, 0x2A, 0, 0, 0);
    CHECK(g_o.n == 2 && is_key(0, HOST_EV_KEYDOWN, T_SHIFT) && is_key(1, HOST_EV_KEYUP, T_SHIFT),
          "the Shift held before it: its press and release delivered (n %d)", g_o.n);
    /* a Backspace already delivered down makes no chord: its release still reaches the game */
    key(1, T_BACK, 0x0E, 0, 0, 0x8008);
    key(1, T_CONTROL, 0x1D, PI_CTRL, 0, 0);
    key(1, T_SHIFT, 0x2A, PI_CTRL | PI_SHIFT, 0, 0);
    key(1, T_BACK, 0x0E, PI_CTRL | PI_SHIFT, 1, 0x807F);
    CHECK(g_o.n == 3 && is_key(0, HOST_EV_KEYDOWN, T_CONTROL) && is_key(1, HOST_EV_KEYDOWN, T_SHIFT) &&
              is_key(2, HOST_EV_KEYDOWN, T_BACK) && g_o.cmd == PI_CMD_NONE,
          "Backspace down, then Ctrl, Shift and its repeat: delivered, no chord (n %d)", g_o.n);
    key(0, T_BACK, 0x0E, PI_CTRL | PI_SHIFT, 0, 0);
    CHECK(g_o.n == 1 && is_key(0, HOST_EV_KEYUP, T_BACK), "its release is delivered");
    key(0, T_SHIFT, 0x2A, PI_CTRL, 0, 0);
    key(0, T_CONTROL, 0x1D, 0, 0, 0);
    CHECK(g_o.n == 1 && is_key(0, HOST_EV_KEYUP, T_CONTROL), "Shift's and Ctrl's releases");
}

/* ---- unit MACB2 (the user's report of 2026-10-23): a key combination the host took itself ---------------------
 * macOS's Shift+Command+Delete goes to the Mac's menu (the graphics switch) and never reaches the arrival stage; the
 * Shift held back for it must not reach the game at its release (a lone key ends the intro). */
static void host_shortcut(void)
{
    setup();
    key(1, T_SHIFT, 0x2A, PI_SHIFT, 0, 0);
    CHECK(g_o.n == 0, "MACB2: a Shift press is held back");
    pi_arrive_host_shortcut();
    key(0, T_SHIFT, 0x2A, 0, 0, 0);
    CHECK(g_o.n == 0, "MACB2: Shift released after the host's shortcut: nothing");
    key(1, T_CONTROL, 0x1D, PI_CTRL, 0, 0);
    key(1, T_SHIFT, 0x2A, PI_CTRL | PI_SHIFT, 0, 0);
    pi_arrive_host_shortcut();
    key(0, T_CONTROL, 0x1D, PI_SHIFT, 0, 0);
    key(0, T_SHIFT, 0x2A, 0, 0, 0);
    CHECK(g_o.n == 0, "MACB2: Ctrl and Shift released after it, Ctrl first: nothing");
    /* the next lone key is the game's again */
    key(1, T_SHIFT, 0x2A, PI_SHIFT, 0, 0);
    key(0, T_SHIFT, 0x2A, 0, 0, 0);
    CHECK(g_o.n == 2 && is_key(0, HOST_EV_KEYDOWN, T_SHIFT) && is_key(1, HOST_EV_KEYUP, T_SHIFT),
          "MACB2: a later lone Shift: its press and release (n %d)", g_o.n);
    /* a key already delivered down is unchanged: its release still reaches the game */
    key(1, T_SHIFT, 0x2A, PI_SHIFT, 0, 0);
    key(1, 'A', 0x1E, PI_SHIFT, 0, 0x8041);
    key(0, 'A', 0x1E, PI_SHIFT, 0, 0);
    pi_arrive_host_shortcut();
    key(0, T_SHIFT, 0x2A, 0, 0, 0);
    CHECK(g_o.n == 1 && is_key(0, HOST_EV_KEYUP, T_SHIFT), "MACB2: a Shift delivered before it: its release (n %d)",
          g_o.n);
    /* nothing held: no effect */
    pi_arrive_host_shortcut();
    key(1, 'B', 0x30, 0, 0, 0x8062);
    CHECK(g_o.n == 1 && is_key(0, HOST_EV_KEYDOWN, 'B'), "MACB2: with nothing held, the next key as before");
    key(0, 'B', 0x30, 0, 0, 0);
}

/* ---- extension UX4 (begin; the user's M-3 result of 2026-10-16): the keypad's 0 in the reset chord ---------
 * With Ctrl+Shift down the keypad's 0 arrives as VK_INSERT with its own scan code 0x52 (Num Lock off, or on with
 * Shift down); with Num Lock on Windows first releases Shift itself (PiKey.fake).  That release is held back
 * until the next event: dropped when the keypad's 0 makes the reset chord, else taken first (the events of before
 * UX4).  The gray Insert key (0x152) stays the game's.  Without the observer there is no zoom chord. */
enum { T_INSERT = 0x2D, T_HOME = 0x24 };

static void fkey(int down, unsigned vk, unsigned scan, unsigned mods)
{
    PiKey k;
    memset(&k, 0, sizeof k);
    k.down = (uint8_t)down;
    k.mods = (uint8_t)mods;
    k.vk = (uint16_t)vk;
    k.scan = (uint16_t)scan;
    k.fake = 1u;                          /* Windows' own keystroke */
    pi_arrive_key(&k, &g_o);
}

static void ux4_keypad(void)
{
    setup();
#if CIV_OBSERVER
    /* Num Lock off */
    key(1, T_CONTROL, 0x1D, PI_CTRL, 0, 0);
    key(1, T_SHIFT, 0x2A, PI_CTRL | PI_SHIFT, 0, 0);
    key(1, T_INSERT, 0x52, PI_CTRL | PI_SHIFT, 0, 0);
    CHECK(g_o.n == 0 && g_o.cmd == PI_CMD_ZOOM_RESET && g_o.cmd_steps == 1,
          "UX4: Ctrl+Shift+keypad 0 as VK_INSERT (scan 0x52): the zoom reset, no event");
    key(1, T_INSERT, 0x52, PI_CTRL | PI_SHIFT, 1, 0);
    CHECK(g_o.n == 0 && g_o.cmd == PI_CMD_NONE, "UX4: its repeat: nothing");
    key(0, T_INSERT, 0x52, PI_CTRL | PI_SHIFT, 0, 0);
    key(0, T_SHIFT, 0x2A, PI_CTRL, 0, 0);
    key(0, T_CONTROL, 0x1D, 0, 0, 0);
    CHECK(g_o.n == 0, "UX4: the chord's releases: nothing");
    /* Num Lock on: Windows releases Shift first; the host's Shift state is then up */
    key(1, T_CONTROL, 0x1D, PI_CTRL, 0, 0);
    key(1, T_SHIFT, 0x2A, PI_CTRL | PI_SHIFT, 0, 0);
    fkey(0, T_SHIFT, 0x2A, PI_CTRL);
    CHECK(g_o.n == 0 && g_o.cmd == PI_CMD_NONE, "UX4: Windows' own Shift release is held back");
    key(1, T_INSERT, 0x52, PI_CTRL, 0, 0);
    CHECK(g_o.n == 0 && g_o.cmd == PI_CMD_ZOOM_RESET,
          "UX4: then the keypad's 0: the release dropped, the reset, no event (n %d)", g_o.n);
    key(0, T_INSERT, 0x52, PI_CTRL, 0, 0);
    CHECK(g_o.n == 0, "UX4: its release: nothing");
    key(1, T_INSERT, 0x52, PI_CTRL, 0, 0);
    CHECK(g_o.n == 0 && g_o.cmd == PI_CMD_ZOOM_RESET, "UX4: the keypad's 0 again, Shift still held: the reset");
    key(0, T_INSERT, 0x52, PI_CTRL, 0, 0);
    key(0, T_SHIFT, 0x2A, PI_CTRL, 0, 0);
    CHECK(g_o.n == 0, "UX4: the player's own Shift release afterwards: nothing (the chord's)");
    key(0, T_CONTROL, 0x1D, 0, 0, 0);
    CHECK(g_o.n == 0, "UX4: and Ctrl's: nothing");
    key(1, 'A', 0x1E, 0, 0, 0x8061);
    CHECK(g_o.n == 1 && is_key(0, HOST_EV_KEYDOWN, 'A'), "UX4: then A alone: the state is clean");
    key(0, 'A', 0x1E, 0, 0, 0);
    /* Windows restores Shift (its own press) before another key while the player still holds it */
    key(1, T_CONTROL, 0x1D, PI_CTRL, 0, 0);
    key(1, T_SHIFT, 0x2A, PI_CTRL | PI_SHIFT, 0, 0);
    fkey(0, T_SHIFT, 0x2A, PI_CTRL);
    key(1, T_INSERT, 0x52, PI_CTRL, 0, 0);
    key(0, T_INSERT, 0x52, PI_CTRL, 0, 0);
    fkey(1, T_SHIFT, 0x2A, PI_CTRL | PI_SHIFT);
    CHECK(g_o.n == 0, "UX4: Windows' own Shift press after the chord: still held");
    key(1, 'X', 0x2D, PI_CTRL | PI_SHIFT, 0, 0x8018);
    CHECK(g_o.n == 3 && is_key(0, HOST_EV_KEYDOWN, T_CONTROL) && is_key(1, HOST_EV_KEYDOWN, T_SHIFT) &&
              is_key(2, HOST_EV_KEYDOWN, 'X'),
          "UX4: then X: Ctrl, Shift, X (as after Ctrl+Shift+Backspace)");
    key(0, 'X', 0x2D, PI_CTRL | PI_SHIFT, 0, 0);
    key(0, T_SHIFT, 0x2A, PI_CTRL, 0, 0);
    key(0, T_CONTROL, 0x1D, 0, 0, 0);
    setup();
    /* the gray Insert key (0x52 extended): no chord */
    key(1, T_CONTROL, 0x1D, PI_CTRL, 0, 0);
    key(1, T_SHIFT, 0x2A, PI_CTRL | PI_SHIFT, 0, 0);
    key(1, T_INSERT, 0x152, PI_CTRL | PI_SHIFT, 0, 0);
    CHECK(g_o.n == 3 && g_o.cmd == PI_CMD_NONE && is_key(0, HOST_EV_KEYDOWN, T_CONTROL) &&
              is_key(1, HOST_EV_KEYDOWN, T_SHIFT) && is_key(2, HOST_EV_KEYDOWN, T_INSERT) &&
              g_o.ev[2].scan == 0x152,
          "UX4: Ctrl+Shift+gray Insert (0x152): no chord, the keys reach the game");
    setup();
    /* Windows' Shift release before another keypad key (keypad 7, VK_HOME): taken first, as before UX4 */
    key(1, T_CONTROL, 0x1D, PI_CTRL, 0, 0);
    key(1, T_SHIFT, 0x2A, PI_CTRL | PI_SHIFT, 0, 0);
    fkey(0, T_SHIFT, 0x2A, PI_CTRL);
    key(1, T_HOME, 0x47, PI_CTRL, 0, 0);
    CHECK(g_o.n == 4 && g_o.cmd == PI_CMD_NONE && is_key(0, HOST_EV_KEYDOWN, T_CONTROL) &&
              is_key(1, HOST_EV_KEYDOWN, T_SHIFT) && is_key(2, HOST_EV_KEYUP, T_SHIFT) &&
              is_key(3, HOST_EV_KEYDOWN, T_HOME),
          "UX4: keypad 7 after Windows' Shift release: Ctrl, Shift, its release, Home (n %d)", g_o.n);
    setup();
    /* resolved by a mouse move or the focus loss: taken first, as before */
    key(1, T_CONTROL, 0x1D, PI_CTRL, 0, 0);
    key(1, T_SHIFT, 0x2A, PI_CTRL | PI_SHIFT, 0, 0);
    fkey(0, T_SHIFT, 0x2A, PI_CTRL);
    mouse(HOST_EV_MOUSEMOVE, hxx(10), 20, 0);
    CHECK(g_o.n == 4 && is_key(0, HOST_EV_KEYDOWN, T_CONTROL) && is_key(1, HOST_EV_KEYDOWN, T_SHIFT) &&
              is_key(2, HOST_EV_KEYUP, T_SHIFT) && g_o.ev[3].type == HOST_EV_MOUSEMOVE,
          "UX4: a mouse move after Windows' Shift release: the release first, then the move");
    setup();
    key(1, T_CONTROL, 0x1D, PI_CTRL, 0, 0);
    key(1, T_SHIFT, 0x2A, PI_CTRL | PI_SHIFT, 0, 0);
    fkey(0, T_SHIFT, 0x2A, PI_CTRL);
    pi_arrive_focus_lost(&g_o);
    CHECK(g_o.n == 4 && is_key(0, HOST_EV_KEYDOWN, T_CONTROL) && is_key(1, HOST_EV_KEYDOWN, T_SHIFT) &&
              is_key(2, HOST_EV_KEYUP, T_SHIFT) && is_key(3, HOST_EV_KEYUP, T_CONTROL),
          "UX4: the focus lost after it: the release first, then the delivered Ctrl released");
    setup();
    /* not held back: without Ctrl (no chord to serve), and a release the player made (no fake flag) */
    key(1, T_SHIFT, 0x2A, PI_SHIFT, 0, 0);
    fkey(0, T_SHIFT, 0x2A, 0);
    CHECK(g_o.n == 2 && is_key(0, HOST_EV_KEYDOWN, T_SHIFT) && is_key(1, HOST_EV_KEYUP, T_SHIFT),
          "UX4: Windows' Shift release without Ctrl: taken at once");
    setup();
    /* the main row's 0 */
    key(1, T_CONTROL, 0x1D, PI_CTRL, 0, 0);
    key(1, T_SHIFT, 0x2A, PI_CTRL | PI_SHIFT, 0, 0);
    key(1, '0', 0x0B, PI_CTRL | PI_SHIFT, 0, 0);
    CHECK(g_o.n == 0 && g_o.cmd == PI_CMD_ZOOM_RESET, "UX4: Ctrl+Shift+0 on the main row: the reset");
#else
    key(1, T_CONTROL, 0x1D, PI_CTRL, 0, 0);
    key(1, T_SHIFT, 0x2A, PI_CTRL | PI_SHIFT, 0, 0);
    fkey(0, T_SHIFT, 0x2A, PI_CTRL);
    CHECK(g_o.n == 3 && is_key(0, HOST_EV_KEYDOWN, T_CONTROL) && is_key(1, HOST_EV_KEYDOWN, T_SHIFT) &&
              is_key(2, HOST_EV_KEYUP, T_SHIFT),
          "UX4 (no observer): Windows' Shift release taken at once");
    key(1, T_INSERT, 0x52, PI_CTRL, 0, 0);
    CHECK(g_o.n == 1 && g_o.cmd == PI_CMD_NONE && is_key(0, HOST_EV_KEYDOWN, T_INSERT),
          "UX4 (no observer): the keypad's 0 reaches the game");
#endif
    setup();
}
/* ---- extension UX4 (end) ------------------------------------------------------------------------------------- */

/* ---- extension UX4b (begin; the user's choice of 2026-10-16 about 15:05 UTC: "Add Ctrl+Shift+Home") -----------
 * Home with Ctrl+Shift is the zoom reset, taken exactly as Ctrl+Shift+0: the gray Home key (scan 0x147) and the
 * keypad's 7 with Num Lock off (VK_HOME, 0x47).  With Num Lock on Windows first releases Shift (PiKey.fake); that
 * release is taken first, so Shift is up and the keypad's 7 makes no chord (the events of before).  Home without
 * Ctrl+Shift, with Alt, or already delivered down reaches the game.  Without the observer no zoom chord. */
static void ux4b_home(void)
{
    setup();
#if CIV_OBSERVER
    /* the gray Home key */
    key(1, T_CONTROL, 0x1D, PI_CTRL, 0, 0);
    key(1, T_SHIFT, 0x2A, PI_CTRL | PI_SHIFT, 0, 0);
    key(1, T_HOME, 0x147, PI_CTRL | PI_SHIFT, 0, 0);
    CHECK(g_o.n == 0 && g_o.cmd == PI_CMD_ZOOM_RESET && g_o.cmd_steps == 1,
          "UX4b: Ctrl+Shift+gray Home (scan 0x147): the zoom reset, no event");
    key(1, T_HOME, 0x147, PI_CTRL | PI_SHIFT, 1, 0);
    CHECK(g_o.n == 0 && g_o.cmd == PI_CMD_NONE, "UX4b: its repeat: nothing");
    key(0, T_HOME, 0x147, PI_CTRL | PI_SHIFT, 0, 0);
    key(0, T_SHIFT, 0x2A, PI_CTRL, 0, 0);
    key(0, T_CONTROL, 0x1D, 0, 0, 0);
    CHECK(g_o.n == 0, "UX4b: the chord's releases: nothing");
    /* the keypad's 7 with Num Lock off (Shift first, then Ctrl: either order) */
    key(1, T_SHIFT, 0x2A, PI_SHIFT, 0, 0);
    key(1, T_CONTROL, 0x1D, PI_CTRL | PI_SHIFT, 0, 0);
    key(1, T_HOME, 0x47, PI_CTRL | PI_SHIFT, 0, 0);
    CHECK(g_o.n == 0 && g_o.cmd == PI_CMD_ZOOM_RESET,
          "UX4b: Ctrl+Shift+keypad Home with Num Lock off (scan 0x47): the zoom reset, no event");
    key(0, T_HOME, 0x47, PI_CTRL | PI_SHIFT, 0, 0);
    key(0, T_CONTROL, 0x1D, PI_SHIFT, 0, 0);
    key(0, T_SHIFT, 0x2A, 0, 0, 0);
    CHECK(g_o.n == 0, "UX4b: its releases: nothing");
    key(1, 'A', 0x1E, 0, 0, 0x8061);
    CHECK(g_o.n == 1 && is_key(0, HOST_EV_KEYDOWN, 'A'), "UX4b: then A alone: the state is clean");
    key(0, 'A', 0x1E, 0, 0, 0);
    /* the keypad's 7 with Num Lock on: Windows' own Shift release first, taken first: no chord */
    key(1, T_CONTROL, 0x1D, PI_CTRL, 0, 0);
    key(1, T_SHIFT, 0x2A, PI_CTRL | PI_SHIFT, 0, 0);
    fkey(0, T_SHIFT, 0x2A, PI_CTRL);
    key(1, T_HOME, 0x47, PI_CTRL, 0, 0);
    CHECK(g_o.n == 4 && g_o.cmd == PI_CMD_NONE && is_key(0, HOST_EV_KEYDOWN, T_CONTROL) &&
              is_key(1, HOST_EV_KEYDOWN, T_SHIFT) && is_key(2, HOST_EV_KEYUP, T_SHIFT) &&
              is_key(3, HOST_EV_KEYDOWN, T_HOME),
          "UX4b: Ctrl+Shift+keypad 7 with Num Lock on: no reset; Ctrl, Shift, its release, Home (n %d)", g_o.n);
    setup();
    /* Home alone, Shift+Home, Ctrl+Home: the game's keys */
    key(1, T_HOME, 0x147, 0, 0, 0);
    CHECK(g_o.n == 1 && g_o.cmd == PI_CMD_NONE && is_key(0, HOST_EV_KEYDOWN, T_HOME) && g_o.ev[0].scan == 0x147,
          "UX4b: Home alone reaches the game");
    key(0, T_HOME, 0x147, 0, 0, 0);
    CHECK(g_o.n == 1 && is_key(0, HOST_EV_KEYUP, T_HOME), "UX4b: and its release");
    key(1, T_SHIFT, 0x2A, PI_SHIFT, 0, 0);
    key(1, T_HOME, 0x147, PI_SHIFT, 0, 0);
    CHECK(g_o.n == 2 && g_o.cmd == PI_CMD_NONE && is_key(0, HOST_EV_KEYDOWN, T_SHIFT) &&
              is_key(1, HOST_EV_KEYDOWN, T_HOME),
          "UX4b: Shift+Home: Shift, Home reach the game");
    key(0, T_HOME, 0x147, PI_SHIFT, 0, 0);
    key(0, T_SHIFT, 0x2A, 0, 0, 0);
    key(1, T_CONTROL, 0x1D, PI_CTRL, 0, 0);
    key(1, T_HOME, 0x47, PI_CTRL, 0, 0);
    CHECK(g_o.n == 2 && g_o.cmd == PI_CMD_NONE && is_key(0, HOST_EV_KEYDOWN, T_CONTROL) &&
              is_key(1, HOST_EV_KEYDOWN, T_HOME),
          "UX4b: Ctrl+keypad Home: Ctrl, Home reach the game");
    key(0, T_HOME, 0x47, PI_CTRL, 0, 0);
    key(0, T_CONTROL, 0x1D, 0, 0, 0);
    setup();
    /* with Alt down: no chord */
    key(1, T_MENU, 0x38, PI_ALT, 0, 0);
    key(1, T_CONTROL, 0x1D, PI_ALT | PI_CTRL, 0, 0);
    key(1, T_SHIFT, 0x2A, PI_ALT | PI_CTRL | PI_SHIFT, 0, 0);
    key(1, T_HOME, 0x147, PI_ALT | PI_CTRL | PI_SHIFT, 0, 0);
    CHECK(g_o.n == 1 && g_o.cmd == PI_CMD_NONE && is_key(0, HOST_EV_KEYDOWN, T_HOME),
          "UX4b: Alt+Ctrl+Shift+Home: no chord, Home reaches the game");
    setup();
    /* a Home already delivered down: its repeat with Ctrl+Shift is no chord (its release must reach the game) */
    key(1, T_HOME, 0x147, 0, 0, 0);
    key(1, T_CONTROL, 0x1D, PI_CTRL, 0, 0);
    key(1, T_SHIFT, 0x2A, PI_CTRL | PI_SHIFT, 0, 0);
    key(1, T_HOME, 0x147, PI_CTRL | PI_SHIFT, 1, 0);
    CHECK(g_o.n == 3 && g_o.cmd == PI_CMD_NONE && is_key(0, HOST_EV_KEYDOWN, T_CONTROL) &&
              is_key(1, HOST_EV_KEYDOWN, T_SHIFT) && is_key(2, HOST_EV_KEYDOWN, T_HOME),
          "UX4b: Home held before Ctrl+Shift: its repeat is no chord; Ctrl, Shift, Home reach the game");
    key(0, T_HOME, 0x147, PI_CTRL | PI_SHIFT, 0, 0);
    CHECK(g_o.n == 1 && is_key(0, HOST_EV_KEYUP, T_HOME), "UX4b: its release reaches the game");
#else
    key(1, T_CONTROL, 0x1D, PI_CTRL, 0, 0);
    key(1, T_SHIFT, 0x2A, PI_CTRL | PI_SHIFT, 0, 0);
    key(1, T_HOME, 0x147, PI_CTRL | PI_SHIFT, 0, 0);
    CHECK(g_o.n == 3 && g_o.cmd == PI_CMD_NONE && is_key(0, HOST_EV_KEYDOWN, T_CONTROL) &&
              is_key(1, HOST_EV_KEYDOWN, T_SHIFT) && is_key(2, HOST_EV_KEYDOWN, T_HOME),
          "UX4b (no observer): Ctrl+Shift+Home reaches the game");
#endif
    setup();
}
/* ---- extension UX4b (end) ------------------------------------------------------------------------------------ */

/* ---- KEYPAD-NAV (begin; a player's report: the keypad's arrows did nothing in the menus and popups) ------------
 * pi_keypad_nav (input.h) gives a keypad navigation key as the dedicated key where the taker of the keys wants it:
 * both host forms (the digit's key with its character; the navigation key with the keypad's scan code), decided at
 * the press, the repeats and the release as the press, nothing for the other keys, and pi_arrive_key_held by the key
 * the filter stage saw. */
static HostEvent kp_ev(uint16_t type, unsigned vk, unsigned scan, unsigned ch)
{
    HostEvent e;
    memset(&e, 0, sizeof e);
    e.type = type;
    e.vk = (uint16_t)vk;
    e.scan = (uint16_t)scan;
    e.ch = (uint16_t)ch;
    return e;
}

static int kp_is(const HostEvent *e, uint16_t type, unsigned vk, unsigned scan, unsigned ch)
{
    return e->type == type && e->vk == vk && e->scan == scan && e->ch == ch;
}

static void keypad_nav(void)
{
    /* the keypad's navigation keys: scan code, the host's digit key, the digit, the dedicated key */
    static const struct {
        uint8_t scan, vk, digit, nav;
    } k[8] = {{0x47, 0x67, '7', 0x24}, {0x48, 0x68, '8', 0x26}, {0x49, 0x69, '9', 0x21}, {0x4B, 0x64, '4', 0x25},
              {0x4D, 0x66, '6', 0x27}, {0x4F, 0x61, '1', 0x23}, {0x50, 0x62, '2', 0x28}, {0x51, 0x63, '3', 0x22}};
    /* keys that are never rewritten: the keypad's 5 0 . - +, its Enter and '/', the dedicated arrows, main-row
     * digits, a letter */
    static const struct {
        uint16_t vk, scan, ch;
    } other[12] = {{0x65, 0x4C, 0x8035}, {0x60, 0x52, 0x8030}, {0x6E, 0x53, 0x802E}, {0x6D, 0x4A, 0x802D},
                   {0x6B, 0x4E, 0x802B}, {0x0D, 0x11C, 0x800D}, {0x6F, 0x135, 0x802F}, {0x26, 0x148, 0},
                   {0x28, 0x150, 0}, {0x24, 0x147, 0}, {0x32, 0x03, 0x8032}, {0x41, 0x1E, 0x8061}};
    HostEvent e;
    int i;
    setup();
    for (i = 0; i < 8; i++) {
        /* the digit's key with its character (a Mac; Windows with Num Lock on) */
        e = kp_ev(HOST_EV_KEYDOWN, k[i].vk, k[i].scan, 0x8000u | k[i].digit);
        CHECK(pi_keypad_nav(&e, 1) == 1 && kp_is(&e, HOST_EV_KEYDOWN, k[i].nav, 0x100u | k[i].scan, 0),
              "KEYPAD-NAV: keypad %c wanted: the dedicated key %02X, extended, no character", k[i].digit, k[i].nav);
        CHECK(pi_keypad_nav(&e, 1) == 0 && kp_is(&e, HOST_EV_KEYDOWN, k[i].nav, 0x100u | k[i].scan, 0),
              "KEYPAD-NAV: keypad %c: rewriting twice changes nothing", k[i].digit);
        e = kp_ev(HOST_EV_KEYDOWN, k[i].vk, k[i].scan, 0x8000u | k[i].digit);
        CHECK(pi_keypad_nav(&e, 0) == 1 && kp_is(&e, HOST_EV_KEYDOWN, k[i].nav, 0x100u | k[i].scan, 0),
              "KEYPAD-NAV: keypad %c: a repeat follows its press, not the place it arrives at", k[i].digit);
        e = kp_ev(HOST_EV_KEYUP, k[i].vk, k[i].scan, 0);
        CHECK(pi_keypad_nav(&e, 0) == 1 && kp_is(&e, HOST_EV_KEYUP, k[i].nav, 0x100u | k[i].scan, 0),
              "KEYPAD-NAV: keypad %c: the release as its press", k[i].digit);
        e = kp_ev(HOST_EV_KEYUP, k[i].vk, k[i].scan, 0);
        CHECK(pi_keypad_nav(&e, 0) == 1 && kp_is(&e, HOST_EV_KEYUP, k[i].nav, 0x100u | k[i].scan, 0),
              "KEYPAD-NAV: keypad %c: a second release of that press too", k[i].digit);
        /* the navigation key with the keypad's scan code (Windows with Num Lock off) */
        e = kp_ev(HOST_EV_KEYDOWN, k[i].nav, k[i].scan, 0);
        CHECK(pi_keypad_nav(&e, 1) == 1 && kp_is(&e, HOST_EV_KEYDOWN, k[i].nav, 0x100u | k[i].scan, 0),
              "KEYPAD-NAV: keypad %c without Num Lock wanted: the dedicated key's scan code", k[i].digit);
        e = kp_ev(HOST_EV_KEYUP, k[i].nav, k[i].scan, 0);
        CHECK(pi_keypad_nav(&e, 1) == 1 && kp_is(&e, HOST_EV_KEYUP, k[i].nav, 0x100u | k[i].scan, 0),
              "KEYPAD-NAV: keypad %c without Num Lock: its release", k[i].digit);
        /* not wanted (the map, a text field): the host's key, also when the place changes under the held key */
        e = kp_ev(HOST_EV_KEYDOWN, k[i].vk, k[i].scan, 0x8000u | k[i].digit);
        CHECK(pi_keypad_nav(&e, 0) == 0 && kp_is(&e, HOST_EV_KEYDOWN, k[i].vk, k[i].scan, 0x8000u | k[i].digit),
              "KEYPAD-NAV: keypad %c not wanted: unchanged, with its character", k[i].digit);
        e = kp_ev(HOST_EV_KEYDOWN, k[i].vk, k[i].scan, 0x8000u | k[i].digit);
        CHECK(pi_keypad_nav(&e, 1) == 0 && kp_is(&e, HOST_EV_KEYDOWN, k[i].vk, k[i].scan, 0x8000u | k[i].digit),
              "KEYPAD-NAV: keypad %c: its repeat stays the host's when a menu opens under it", k[i].digit);
        e = kp_ev(HOST_EV_KEYUP, k[i].vk, k[i].scan, 0);
        CHECK(pi_keypad_nav(&e, 1) == 0 && kp_is(&e, HOST_EV_KEYUP, k[i].vk, k[i].scan, 0),
              "KEYPAD-NAV: keypad %c: and its release", k[i].digit);
        e = kp_ev(HOST_EV_KEYUP, k[i].vk, k[i].scan, 0);
        CHECK(pi_keypad_nav(&e, 1) == 0 && kp_is(&e, HOST_EV_KEYUP, k[i].vk, k[i].scan, 0),
              "KEYPAD-NAV: keypad %c: a release without a press after it: unchanged", k[i].digit);
    }
    for (i = 0; i < 12; i++) {
        e = kp_ev(HOST_EV_KEYDOWN, other[i].vk, other[i].scan, other[i].ch);
        CHECK(pi_keypad_nav(&e, 1) == 0 && kp_is(&e, HOST_EV_KEYDOWN, other[i].vk, other[i].scan, other[i].ch),
              "KEYPAD-NAV: key %02X scan %03X is no keypad navigation key: unchanged", (unsigned)other[i].vk,
              (unsigned)other[i].scan);
        e = kp_ev(HOST_EV_KEYUP, other[i].vk, other[i].scan, 0);
        CHECK(pi_keypad_nav(&e, 1) == 0 && kp_is(&e, HOST_EV_KEYUP, other[i].vk, other[i].scan, 0),
              "KEYPAD-NAV: key %02X scan %03X: its release unchanged", (unsigned)other[i].vk, (unsigned)other[i].scan);
    }
    e = kp_ev(HOST_EV_CHAR, 0, 0x50, 0x8032);
    CHECK(pi_keypad_nav(&e, 1) == 0 && kp_is(&e, HOST_EV_CHAR, 0, 0x50, 0x8032), "KEYPAD-NAV: a character event");
    e = kp_ev(HOST_EV_LBUTTONDOWN, 0, 0x50, 0);
    CHECK(pi_keypad_nav(&e, 1) == 0 && kp_is(&e, HOST_EV_LBUTTONDOWN, 0, 0x50, 0), "KEYPAD-NAV: a mouse event");
    CHECK(pi_keypad_nav(NULL, 1) == 0, "KEYPAD-NAV: no event");
    /* two keys at once, each by its own press */
    e = kp_ev(HOST_EV_KEYDOWN, 0x62, 0x50, 0x8032);
    (void)pi_keypad_nav(&e, 1);
    e = kp_ev(HOST_EV_KEYDOWN, 0x68, 0x48, 0x8038);
    CHECK(pi_keypad_nav(&e, 0) == 0 && e.vk == 0x68, "KEYPAD-NAV: keypad 8 not wanted while keypad 2 is held wanted");
    e = kp_ev(HOST_EV_KEYUP, 0x62, 0x50, 0);
    CHECK(pi_keypad_nav(&e, 0) == 1 && e.vk == 0x28, "KEYPAD-NAV: keypad 2's release is Down's");
    e = kp_ev(HOST_EV_KEYUP, 0x68, 0x48, 0);
    CHECK(pi_keypad_nav(&e, 1) == 0 && e.vk == 0x68, "KEYPAD-NAV: keypad 8's release is the host's");
    /* the reset forgets the presses */
    e = kp_ev(HOST_EV_KEYDOWN, 0x62, 0x50, 0x8032);
    (void)pi_keypad_nav(&e, 1);
    setup();
    e = kp_ev(HOST_EV_KEYUP, 0x62, 0x50, 0);
    CHECK(pi_keypad_nav(&e, 1) == 0 && e.vk == 0x62, "KEYPAD-NAV: after the reset a release is unchanged");
    /* pi_arrive_key_held: by the key the filter stage saw */
    key(1, 0x68, 0x48, 0, 0, 0x8038);
    CHECK(g_o.n == 1 && is_key(0, HOST_EV_KEYDOWN, 0x68) && pi_arrive_key_held(0x68) && !pi_arrive_key_held(0x26),
          "KEYPAD-NAV: keypad 8 arrived, not yet taken: held as the host's key");
    e = g_o.ev[0];
    CHECK(pi_keypad_nav(&e, 1) == 1 && pi_arrive_key_held(0x26) && !pi_arrive_key_held(0x68),
          "KEYPAD-NAV: taken as Up: held as Up, not as the keypad's 8");
    key(0, 0x68, 0x48, 0, 0, 0);
    e = g_o.ev[0];
    CHECK(g_o.n == 1 && pi_keypad_nav(&e, 0) == 1 && e.vk == 0x26 && !pi_arrive_key_held(0x26) &&
              !pi_arrive_key_held(0x68),
          "KEYPAD-NAV: released: Up's release, nothing held");
    key(1, 0x68, 0x48, 0, 0, 0x8038);
    e = g_o.ev[0];
    CHECK(pi_keypad_nav(&e, 0) == 0 && pi_arrive_key_held(0x68) && !pi_arrive_key_held(0x26),
          "KEYPAD-NAV: taken as the host's key (the map): held as the keypad's 8");
    key(0, 0x68, 0x48, 0, 0, 0);
    e = g_o.ev[0];
    (void)pi_keypad_nav(&e, 0);
    key(1, 0x26, 0x148, 0, 0, 0);
    CHECK(pi_arrive_key_held(0x26) && !pi_arrive_key_held(0x68), "KEYPAD-NAV: the dedicated Up is held as Up");
    key(0, 0x26, 0x148, 0, 0, 0);
    CHECK(!pi_arrive_key_held(0x26) && !pi_arrive_key_held(0x100), "KEYPAD-NAV: nothing held at the end");
    setup();
}
/* ---- KEYPAD-NAV (end) ------------------------------------------------------------------------------------- */

/* ---- the mouse: the outside-image rule (5.7, F100), capture loss, the wheel (I8) ------------------ */
static void mouse_rules(void)
{
    setup();
    mouse(HOST_EV_MOUSEMOVE, hxx(50), 60, 0);
    CHECK(g_o.n == 1 && is_mouse(0, HOST_EV_MOUSEMOVE, 50, 30, 0, 0) && g_o.capture == PI_CAPTURE_NONE,
          "a move at (%d,%d)", g_o.n ? g_o.ev[0].x : -1, g_o.n ? g_o.ev[0].y : -1);
    mouse(HOST_EV_LBUTTONDOWN, 10, 100, T_MKL);
    CHECK(g_o.n == 0 && g_o.capture == PI_CAPTURE_TAKE, "a press outside the image: not delivered");
    mouse(HOST_EV_MOUSEMOVE, hxx(1), 100, T_MKL);
    CHECK(g_o.n == 1 && g_o.ev[0].buttons == 0u, "its button is left out of a move's state");
    mouse(HOST_EV_LBUTTONUP, 10, 100, 0);
    CHECK(g_o.n == 0 && g_o.capture == PI_CAPTURE_RELEASE, "its release: not delivered");
    mouse(HOST_EV_LBUTTONDOWN, hxx(639), 3, T_MKL);
    CHECK(g_o.n == 1 && is_mouse(0, HOST_EV_LBUTTONDOWN, 639, 1, T_MKL, 0), "a press on the last column");
    mouse(HOST_EV_LBUTTONUP, 1395, 20, 0);
    CHECK(g_o.n == 1 && is_mouse(0, HOST_EV_LBUTTONUP, 639, 10, 0, 0),
          "its release outside: at the clamped point (%d,%d)", g_o.n ? g_o.ev[0].x : -1,
          g_o.n ? g_o.ev[0].y : -1);
    CHECK(g_o.n == 1 && g_o.ev[0].ch == 0u, "D4cF (R5): the user's own release carries no capture-loss mark");
    mouse(HOST_EV_LBUTTONDOWN, hxx(20), 60, T_MKL);
    mouse(HOST_EV_RBUTTONDOWN, 5, 60, T_MKL | T_MKR);
    CHECK(g_o.n == 0 && g_o.capture == PI_CAPTURE_TAKE, "a right press outside while left is down");
    mouse(HOST_EV_MOUSEMOVE, hxx(30), 80, T_MKL | T_MKR);
    CHECK(g_o.n == 1 && is_mouse(0, HOST_EV_MOUSEMOVE, 30, 40, T_MKL, 0),
          "a move: the left button only");
    pi_arrive_capture_lost(&g_o);
    CHECK(g_o.n == 1 && is_mouse(0, HOST_EV_LBUTTONUP, 30, 40, 0, 0),
          "capture lost: the left button released where the mouse was");
    CHECK(g_o.n == 1 && g_o.ev[0].ch == PI_CH_CAPTURE_LOST,
          "D4cF (R5): the capture loss's release is marked HostEvent.ch PI_CH_CAPTURE_LOST (no user release)");
    pi_arrive_capture_lost(&g_o);
    CHECK(g_o.n == 0, "capture lost again: nothing");
    mouse(HOST_EV_RBUTTONUP, 5, 60, 0);
    CHECK(g_o.n == 1 && g_o.ev[0].type == HOST_EV_RBUTTONUP,
          "after the capture loss the swallow is forgotten: a later release is delivered (S2)");
    pi_arrive_wheel(hxx(5), 10, 120, &g_o);
    CHECK(g_o.n == 0 && g_o.cmd == PI_CMD_NONE, "the wheel: nothing (I8; zoom from M on)");
}

/* ---- the press latch with a stub map layer (RV2-3; D 12.1) --------------------------------------- */
/* host x < 400: not in the layer; 400..799: the view (screen = host / 2), covered for y >= 800;
 * 800..999: the ring (col = (x - 800) / 10, row = y / 10); 1000 on: beyond the poles; the clamped
 * point of the ring and the poles is x 399 */
static void stub_layer(int32_t hx, int32_t hy, PiLayerPt *pt)
{
    if (hx < 400) {
        pt->kind = PI_LAYER_NONE;
    } else if (hx < 800) {
        pt->kind = hy >= 800 ? PI_LAYER_COVERED : PI_LAYER_VIEW;
        pt->sx = hx / 2;
        pt->sy = (hy >= 800 ? 799 : hy) / 2;
    } else if (hx < 1000) {
        pt->kind = PI_LAYER_RING;
        pt->col = (int16_t)((hx - 800) / 10);
        pt->row = (int16_t)(hy / 10);
        pt->sx = 399;
        pt->sy = hy / 2;
    } else {
        pt->kind = PI_LAYER_POLE;
        pt->sx = 399;
        pt->sy = hy / 2;
    }
}

static void latch(void)
{
    setup();
    pi_set_layer(stub_layer);
    /* a ring press: frame 4 with its square, whatever the pointer does */
    mouse(HOST_EV_LBUTTONDOWN, 850, 120, T_MKL);
    CHECK(g_o.n == 1 && is_mouse(0, HOST_EV_LBUTTONDOWN, 5, 12, T_MKL, PI_FRAME_RING),
          "a ring press: frame 4, its square");
    mouse(HOST_EV_MOUSEMOVE, 500, 300, T_MKL);
    CHECK(g_o.n == 1 && is_mouse(0, HOST_EV_MOUSEMOVE, 5, 12, T_MKL, PI_FRAME_RING),
          "a move over the view while held: frame 4, the press's square");
    mouse(HOST_EV_LBUTTONUP, 500, 300, 0);
    CHECK(g_o.n == 1 && is_mouse(0, HOST_EV_LBUTTONUP, 5, 12, 0, PI_FRAME_RING),
          "its release over the view: frame 4, the press's square");
    mouse(HOST_EV_LBUTTONDOWN, 850, 120, T_MKL);
    mouse(HOST_EV_LBUTTONUP, 1200, 10, 0);
    CHECK(g_o.n == 1 && is_mouse(0, HOST_EV_LBUTTONUP, 5, 12, 0, PI_FRAME_RING),
          "a ring press released beyond the poles: frame 4");
    mouse(HOST_EV_LBUTTONDOWN, 850, 120, T_MKL);
    mouse(HOST_EV_LBUTTONUP, 100, 100, 0);
    CHECK(g_o.n == 1 && is_mouse(0, HOST_EV_LBUTTONUP, 5, 12, 0, PI_FRAME_RING),
          "a ring press released outside the layer: frame 4");
    /* a view press: frame 3 at the clamped point, also over the ring and beyond the poles */
    mouse(HOST_EV_LBUTTONDOWN, 500, 200, T_MKL);
    CHECK(g_o.n == 1 && is_mouse(0, HOST_EV_LBUTTONDOWN, 250, 100, T_MKL, PI_FRAME_LAYER),
          "a view press: frame 3");
    mouse(HOST_EV_MOUSEMOVE, 900, 300, T_MKL);
    CHECK(g_o.n == 1 && is_mouse(0, HOST_EV_MOUSEMOVE, 399, 150, T_MKL, PI_FRAME_LAYER),
          "a move over the ring while held: frame 3 at the clamped point");
    mouse(HOST_EV_LBUTTONUP, 1200, 50, 0);
    CHECK(g_o.n == 1 && is_mouse(0, HOST_EV_LBUTTONUP, 399, 25, 0, PI_FRAME_LAYER),
          "its release beyond the poles: frame 3 at the clamped point");
    mouse(HOST_EV_LBUTTONDOWN, 500, 200, T_MKL);
    mouse(HOST_EV_LBUTTONUP, 900, 40, 0);
    CHECK(g_o.n == 1 && is_mouse(0, HOST_EV_LBUTTONUP, 399, 20, 0, PI_FRAME_LAYER),
          "a view press released on the ring: frame 3 at the clamped point");
    /* a press off the layer: never frame 3 or 4 */
    mouse(HOST_EV_LBUTTONDOWN, 100, 100, T_MKL);
    CHECK(g_o.n == 1 && is_mouse(0, HOST_EV_LBUTTONDOWN, 20, 50, T_MKL, 0), "a press off the layer");
    mouse(HOST_EV_MOUSEMOVE, 500, 200, T_MKL);
    CHECK(g_o.n == 1 && is_mouse(0, HOST_EV_MOUSEMOVE, 220, 100, T_MKL, 0),
          "moved across the view: the visible frame's mapping, frame 0");
    mouse(HOST_EV_LBUTTONUP, 900, 300, 0);
    CHECK(g_o.n == 1 && is_mouse(0, HOST_EV_LBUTTONUP, 420, 150, 0, 0),
          "released over the ring: frame 0");
    /* not delivered: a right press on the ring, a covered press */
    mouse(HOST_EV_RBUTTONDOWN, 850, 120, T_MKR);
    CHECK(g_o.n == 0 && g_o.capture == PI_CAPTURE_TAKE, "a right press on the ring: not delivered");
    mouse(HOST_EV_RBUTTONUP, 500, 100, 0);
    CHECK(g_o.n == 0, "nor its release");
    mouse(HOST_EV_LBUTTONDOWN, 500, 850, T_MKL);
    CHECK(g_o.n == 0, "a covered press: not delivered");
    mouse(HOST_EV_LBUTTONUP, 500, 850, 0);
    CHECK(g_o.n == 0, "nor its release");
    /* moves and releases with no press, classified on their own (D 12.1's table) */
    mouse(HOST_EV_MOUSEMOVE, 600, 100, 0);
    CHECK(g_o.n == 1 && is_mouse(0, HOST_EV_MOUSEMOVE, 300, 50, 0, PI_FRAME_LAYER), "a move over the view");
    mouse(HOST_EV_MOUSEMOVE, 950, 100, 0);
    CHECK(g_o.n == 1 && is_mouse(0, HOST_EV_MOUSEMOVE, 399, 50, 0, PI_FRAME_LAYER),
          "a move over the ring: clamped, frame 3");
    mouse(HOST_EV_LBUTTONUP, 950, 100, 0);
    CHECK(g_o.n == 0, "a release over the ring with no press: consumed");
    mouse(HOST_EV_MOUSEMOVE, 100, 100, 0);
    CHECK(g_o.n == 1 && is_mouse(0, HOST_EV_MOUSEMOVE, 20, 50, 0, 0), "a move off the layer: frame 0");
    /* both buttons: a move follows the button pressed first */
    mouse(HOST_EV_LBUTTONDOWN, 500, 200, T_MKL);
    mouse(HOST_EV_RBUTTONDOWN, 100, 100, T_MKL | T_MKR);
    CHECK(g_o.n == 1 && is_mouse(0, HOST_EV_RBUTTONDOWN, 20, 50, T_MKL | T_MKR, 0),
          "a right press off the layer while a view press is held");
    mouse(HOST_EV_MOUSEMOVE, 600, 300, T_MKL | T_MKR);
    CHECK(g_o.n == 1 && is_mouse(0, HOST_EV_MOUSEMOVE, 300, 150, T_MKL | T_MKR, PI_FRAME_LAYER),
          "a move follows the left (view) press: frame 3");
    mouse(HOST_EV_LBUTTONUP, 600, 300, T_MKR);
    CHECK(g_o.n == 1 && is_mouse(0, HOST_EV_LBUTTONUP, 300, 150, T_MKR, PI_FRAME_LAYER),
          "the left release: frame 3");
    mouse(HOST_EV_MOUSEMOVE, 600, 300, T_MKR);
    CHECK(g_o.n == 1 && is_mouse(0, HOST_EV_MOUSEMOVE, 270, 150, T_MKR, 0),
          "then a move follows the right press: frame 0");
    mouse(HOST_EV_RBUTTONUP, 600, 300, 0);
    CHECK(g_o.n == 1 && is_mouse(0, HOST_EV_RBUTTONUP, 270, 150, 0, 0), "the right release: frame 0");
    /* the capture lost during a ring press: a frame-4 release; focus loss leaves the buttons */
    mouse(HOST_EV_LBUTTONDOWN, 870, 60, T_MKL);
    mouse(HOST_EV_MOUSEMOVE, 300, 10, T_MKL);
    pi_arrive_focus_lost(&g_o);
    CHECK(g_o.n == 0, "focus lost during a ring press: the button stays down (S2)");
    pi_arrive_capture_lost(&g_o);
    CHECK(g_o.n == 1 && is_mouse(0, HOST_EV_LBUTTONUP, 7, 6, 0, PI_FRAME_RING),
          "capture lost during a ring press: a frame-4 release at its square");
    mouse(HOST_EV_LBUTTONUP, 300, 10, 0);
    CHECK(g_o.n == 1 && is_mouse(0, HOST_EV_LBUTTONUP, 120, 5, 0, 0),
          "the latch was cleared: a later release is classified on its own");
    pi_set_layer(NULL);
}

/* ---- HostEvent.frame (K5; draft A 10.1) ----------------------------------------------------------- */
static void stamping(void)
{
    int32_t lx = 0;
    int32_t ly = 0;
    setup();
    present_frame_init(&g_tf, 640, 480);
    present_profile_register(PRESENT_PROFILE_DOS, &g_tp);
    key(1, 'A', 0x1E, 0, 0, 0x8061);
    CHECK(g_o.n == 1 && g_o.ev[0].frame == PI_FRAME_WINDOWS, "a key under the Windows profile: frame 0");
    key(0, 'A', 0x1E, 0, 0, 0);
    g_tframe = 2u;
    CHECK(present_start_profile(PRESENT_PROFILE_DOS, NULL) == 0 && present_input_frame() == 2u,
          "the test profile visible: its input frame 2");
    key(1, 'A', 0x1E, 0, 0, 0x8061);
    CHECK(g_o.n == 1 && g_o.ev[0].frame == 2u, "a key: frame 2");
    pi_arrive_char(0x41u, 0x1Eu, &g_o);
    CHECK(g_o.n == 1 && g_o.ev[0].type == HOST_EV_CHAR && g_o.ev[0].ch == 0x41u &&
              g_o.ev[0].scan == 0x1Eu && g_o.ev[0].frame == 2u,
          "a character: frame 2");
    pi_arrive_quit(&g_o);
    CHECK(g_o.n == 1 && g_o.ev[0].type == HOST_EV_QUIT && g_o.ev[0].frame == 2u, "the close box: frame 2");
    (void)present_view_point(777, 333, &lx, &ly);
    mouse(HOST_EV_MOUSEMOVE, 777, 333, 0);
    CHECK(g_o.n == 1 && is_mouse(0, HOST_EV_MOUSEMOVE, (int)lx, (int)ly, 0, 2u),
          "a move: the visible frame's point, frame 2");
    g_tframe = 1u;
    pi_arrive_focus_lost(&g_o);
    /* since the four-profile density fixes a paired up keeps its delivered press's frame
       (docs/four-profile-density-fixes.md), also on the focus-loss path */
    CHECK(g_o.n == 1 && is_key(0, HOST_EV_KEYUP, 'A') && g_o.ev[0].frame == 2u,
          "focus loss's releases: the frame of their delivered press (2), not the visible one (1)");
    (void)present_start_profile(PRESENT_PROFILE_WINDOWS, NULL);
    key(1, 'B', 0x30, 0, 0, 0x8062);
    CHECK(g_o.n == 1 && g_o.ev[0].frame == 0u, "the Windows profile again: frame 0");
    key(0, 'B', 0x30, 0, 0, 0);
    present_profile_register(PRESENT_PROFILE_DOS, NULL);
    present_frame_free(&g_tf);
}

/* ---- area C's filter stage on synthetic scenes (extension D4c1; C.12.1..C.12.6, C.15.2) ----------------
 * pdos_adapt.h's hooks give the scene, the core's MenuZ, the movie window and the points; the view actions
 * and a pending-translation queue (D4c2's) are recorded.  Both builds (no emulation read). */
static PdosAdaptSc g_asc;
static PdosMenuBox g_abox;
static uint8_t g_afirst[4];               /* the core's MenuZ items' first characters */
static int g_amenu_ok;
static int g_apoint_ok;
static int g_avkey[8];
static int g_anvkey;
static int g_avrow[8];
static int g_anvrow;
static PdosStep g_aps[PDOS_PEND_STEPS];
static int g_apn;
static int g_aprow;
static int g_apstarts;
static int g_apcancels;
static int g_apaccept;
static int g_aheld[258];                  /* posted keys and buttons (256 left, 257 right) still down */
static int g_abad;                        /* a release without its press, a press twice, a frame not 0 */
static HostEvent g_aout[PI_MAX_OUT];
static int g_an;
static int g_arview[8];                   /* extension D5b: the re-skinned box's own highlight rows */
static int g_anrview;
static uint16_t g_arview_hwnd;
static int g_ardis_row;                   /* the box's disabled row for the R hits, -1 none */
static int g_asvrow[8];                   /* extension D5c: the setup page's own rows */
static int g_ansvrow;
/* extension D5c: the synthetic setup pages' row maps (the box's rows S, L, E, C; D5cR: every row a core item, the
   tribe page's rows items 1..4 with the core's Custom., item 0, rowless) */
static const int8_t g_amap01[4] = {0, 1, 2, 3};
static const int8_t g_amap2[4] = {1, 2, 3, 4};
static int g_abar_next;                   /* D5cR: the next ad_setup's PdosAdaptSc.bar_off */
static int g_aritem_none_row;             /* a row without a core item (an added Go Back row), -1 none */
/* extension D5e: the synthetic Customize questions' row maps (question 1 and question 3: items 4q + i; D5eR: three
   items, no Cancel row), the view's next-question calls and the core state of dialog 143's controls */
static const int8_t g_amapc1[3] = {4, 5, 6};
static const int8_t g_amapc3[3] = {12, 13, 14};
static int g_ancnext;
static int g_actl_ok;
static int g_aunfocus;                    /* extension D5K: the setup MenuZ without the keyboard focus */
/* extension D6f: frame 2's scene (ascene), the synthetic drop-down (x 300..399, y 100..159: rows of 10, rows 0..3
   the items 500 + row at y 600, below them no row), the menu paths, dialog 145's Help button.  Extension D6fS-b: the
   drop-down is the scene's box (the synthetic box's rows S, L, E, C as its DOS rows, its window 0x1D1); its DOS
   highlight set by the mouse (g_amm_cur, -9 untouched); a point on no item is the popup's corner (300, 100), a corner
   off the menus (999, 999); row 3 is an Options row (command 107), row 5 a row without a command; the bar y 0..19
   with the DOS zones x 0..59 (title at (30, 10)) and 60..119 (ORDERS, title at (90, 10), only with an active unit,
   g_aorders); Return or Space's choice (g_achoice: 1 the item at (503, 600), 2 the same as an Options row, 0 no
   command, -1 a disabled row) and the reopenings held (g_areopens) */
static PdosAdaptSc g_aasc;
static int g_adrop;
static int g_amm_cur;
static int g_aorders;
static int g_achoice;
static int g_areopens;
static int g_apath_ok;
static uint16_t g_ahelp;
static int g_ahelp_next;
static int g_aesc = -1;                 /* extension D6f (O1): the box's Escape item (pdos_reskin_escape_item), -1 none */
static int g_aesc_next = -1;

static uint64_t a_now(void)
{
    return 5000000u;
}

static void a_scene(uint64_t now_us, PdosAdaptSc *sc)
{
    (void)now_us;
    *sc = g_asc;
}

static void a_view_key(uint64_t t_us, int code)
{
    (void)t_us;
    if (g_anvkey < 8) {
        g_avkey[g_anvkey] = code;
    }
    g_anvkey++;
}

static int a_view_row(uint64_t t_us, int row)
{
    (void)t_us;
    if (g_anvrow < 8) {
        g_avrow[g_anvrow] = row;
    }
    g_anvrow++;
    return 1;
}

static int a_menu(PdosAdaptMenu *m)
{
    int i;
    if (!g_amenu_ok) {
        return 0;
    }
    m->n = 4;
    m->sel = 0;
    m->disabled = 0u;
    for (i = 0; i < 4; i++) {
        m->hwnd[i] = (uint16_t)(0x201 + i);
        m->first[i] = g_afirst[i];
    }
    return 1;
}

static uint16_t a_movie(void)
{
    return 0x148u;
}

/* x = 1000 + the class, y = the window */
static int32_t g_aplx = -1;                 /* extension D7b: the logical point a_point was given */
static int32_t g_aply = -1;

static int a_point(int cls, uint16_t hwnd, int32_t lx, int32_t ly, int16_t *sx, int16_t *sy)
{
    g_aplx = lx;                                /* extension D7b */
    g_aply = ly;
    if (!g_apoint_ok || hwnd == 0u) {
        return 0;
    }
    *sx = (int16_t)(1000 + cls);
    *sy = (int16_t)hwnd;
    return 1;
}

static int a_start(const PdosStep *s, int n, uint16_t row, uint64_t now_us)
{
    (void)now_us;
    g_apstarts++;
    if (!g_apaccept) {
        return 0;
    }
    g_apn = n > PDOS_PEND_STEPS ? PDOS_PEND_STEPS : n;
    memcpy(g_aps, s, sizeof g_aps[0] * (size_t)g_apn);
    g_aprow = row;
    return 1;
}

static void a_cancel(int why, uint64_t now_us)
{
    (void)now_us;
    if (why == PDOS_PC_ACTION) {
        g_apcancels++;
    }
}

/* extension D5b: pdos_r_hit's geometry on the synthetic box (its rows' controls 0x201 + row, the core's item k
 * = row k), and the box's own highlight */
static int a_r_hit(int frame, int32_t x, int32_t y, PdosRHit *out)
{
    int dis = 0;
    int row;
    memset(out, 0, sizeof *out);
    out->row = -1;
    out->item = -1;
    /* extension D6f: frame 2 (an A box) with the same synthetic geometry */
    if ((frame != PDOS_FRAME_N && frame != PDOS_FRAME_A) || x < g_abox.x || y < g_abox.y || x > g_abox.right + 2 ||
        y > g_abox.bottom + 2) {
        return 0;
    }
    out->hwnd = g_asc.r_hwnd;
    row = pdos_menubox_row(&g_abox, (int16_t)x, (int16_t)y, &dis);
    if (row >= 0) {
        out->row = (int16_t)row;
        out->disabled = (uint8_t)(dis || row == g_ardis_row);
        out->ctl = (uint16_t)(0x201 + row);
        out->item = (int16_t)(row == g_aritem_none_row ? -1 : row);
    }
    return 1;
}

static int a_r_view(uint16_t hwnd, int row)
{
    g_arview_hwnd = hwnd;
    if (g_anrview < 8) {
        g_arview[g_anrview] = row;
    }
    g_anrview++;
    return 1;
}

/* extension D5c: the setup page's own row, and its MenuZ dialog's Go Back button */
static int a_setup_view(uint64_t t_us, int row)
{
    (void)t_us;
    if (g_ansvrow < 8) {
        g_asvrow[g_ansvrow] = row;
    }
    g_ansvrow++;
    return 1;
}

static uint16_t a_goback(void)
{
    return 0x166u;
}

/* extension D5e: dialog 143's control id as the window 1000h + id; the view's next question counted */
static uint16_t a_custom_ctl(uint16_t id)
{
    return (uint16_t)(g_actl_ok ? 0x1000u + id : 0u);
}

static int a_custom_next(uint64_t t_us)
{
    (void)t_us;
    g_ancnext++;
    return 1;
}

/* extension D5K: the setup MenuZ dialog's OK as the window 165h at its class-C point (a_point's), off it at x 999 */
static int a_unfocused(int16_t *x, int16_t *y, int16_t *off_x)
{
    if (!g_aunfocus) {
        return 0;
    }
    *x = (int16_t)(1000 + PDOS_I5_C);
    *y = 0x165;
    *off_x = 999;
    return 1;
}

/* extension D6f: frame 2's synthetic scene and hooks */
static void a_ascene(uint64_t now_us, PdosAdaptSc *sc)
{
    (void)now_us;
    *sc = g_aasc;
}

static int a_menu_mouse(int type, int held, int32_t x, int32_t y, int16_t *mx, int16_t *my, int *reopen)
{
    int row;
    if (reopen != NULL) {
        *reopen = 0;
    }
    if (g_adrop && x >= 300 && x < 400 && y >= 100 && y < 160) {
        row = (int)((y - 100) / 10);
        *mx = 300;                              /* the popup's corner: on no item */
        *my = 100;
        if (type == PDOS_R_MM_PRESS || (type == PDOS_R_MM_MOVE && held)) {
            g_amm_cur = row;                    /* the DOS highlight */
            return 2;
        }
        if (type == PDOS_R_MM_RELEASE && row < 4) {
            *mx = (int16_t)(500 + row);
            *my = 600;
            if (row == 3 && reopen != NULL) {
                *reopen = 107;                  /* an Options row */
            }
            return 1;
        }
        if (type == PDOS_R_MM_RELEASE && row == 5) {
            *mx = 999;                          /* a row without a command: off the menus, the loop ends */
            *my = 999;
            return 3;
        }
        return 2;
    }
    if (y >= 0 && y < 20 && (g_adrop || type == PDOS_R_MM_PRESS)) {
        if (type == PDOS_R_MM_MOVE && !held) {
            *mx = 999;                          /* H2: a hover over the bar opens nothing */
            *my = 999;
            return 2;
        }
        if (x < 60 || (x < 120 && g_aorders)) {
            *mx = (int16_t)(x < 60 ? 30 : 90);  /* the zone's Windows title */
            *my = 10;
            return 1;
        }
        *mx = 999;
        *my = 999;
        return type == PDOS_R_MM_MOVE ? 2 : 3;
    }
    return 0;
}

static int a_menu_choice(int16_t *x, int16_t *y, int *reopen)
{
    *reopen = g_achoice == 2 ? 107 : 0;
    if (g_achoice >= 1) {
        *x = 503;
        *y = 600;
        return PDOS_R_MC_ITEM;
    }
    return g_achoice == 0 ? PDOS_R_MC_END : PDOS_R_MC_NONE;
}

static void a_reopen_hold(void)
{
    g_areopens++;
}

static int a_orders(void)
{
    return g_aorders;
}

static int a_menu_path(int cmd, uint8_t *letters, int max)
{
    const char *p = cmd == 109 ? "fou" : cmd == 115 ? "fq" : cmd == 1 ? "f" : cmd == 107 ? "fob"
                  : cmd == 3 ? "o" : cmd == 6 ? "p" : NULL;   /* extension D6fS-b: 107, Orders, Civilopedia */
    int n;
    if (!g_apath_ok || p == NULL || (n = (int)strlen(p)) > max) {
        return 0;
    }
    memcpy(letters, p, (size_t)n);
    return n;
}

static uint16_t a_help_wnd(uint16_t box)
{
    return box == g_asc.r_hwnd ? g_ahelp : 0u;
}

static int a_on_bar(int32_t x, int32_t y)
{
    return y >= 0 && y < 20 ? (x >= 60 && x < 120 && !g_aorders ? 2 : 1) : 0;   /* extension D6fS-b: 2 ORDERS dead */
}

static int a_esc_item(uint16_t box)
{
    return box == g_asc.r_hwnd ? g_aesc : -1;
}

/* extension D7d: a synthetic city screen's decision: keys by character ('b' and '5' keys, '#' for '3', 'a' and the
 * arrows a DOS cursor's view action with its repeats decided again, anything else the exit); the left press at
 * x < 100 a click at the logical point (x + 1, y + 2), elsewhere key 'c'; the right press the exit */
static int g_acity_calls;
static int g_acity_press = -1;
static unsigned g_acity_ch = 0xFFFFu;       /* extension D7o: the character the decision got */

static void a_city(int press, unsigned vk, unsigned ch, int32_t x, int32_t y, uint64_t t_us, PdosCityIn *out)
{
    unsigned c = ch & 0xFFu;
    (void)t_us;
    g_acity_calls++;
    g_acity_press = press;
    g_acity_ch = ch;                        /* extension D7o */
    if (press == 1) {
        if (x < 100) {
            out->act = (uint8_t)PDOS_CITY_CLICK;
            out->x = (int16_t)(x + 1);
            out->y = (int16_t)(y + 2);
        } else {
            out->act = (uint8_t)PDOS_CITY_KEY;
            out->key = (uint8_t)'c';
        }
        return;
    }
    if (press == 2) {
        out->act = (uint8_t)PDOS_CITY_EXIT;
        return;
    }
    if (c == 'b' || c == '5') {
        out->act = (uint8_t)PDOS_CITY_KEY;
        out->key = (uint8_t)c;
    } else if (c == '3') {
        out->act = (uint8_t)PDOS_CITY_KEY;
        out->key = (uint8_t)'#';
    } else if (c == 'a' || vk == 0x26u || vk == 0x28u) {
        out->act = (uint8_t)PDOS_CITY_NONE;
        out->rep = 1u;
    } else {
        out->act = (uint8_t)PDOS_CITY_EXIT;
    }
}

/* extension D7f: synthetic DOS boxes (pdos_rdlg.h): the key 'X' chooses list item 5 (Alt+'X' its help), Return the
 * buy question's MenuZ item 1, other keys are view actions; a left press at x < 50 the stack's row 0 with one unit,
 * at x >= 100 a box's drag, elsewhere nothing; a drag's release on a row the stack's end (Return), off the rows the
 * DOS -1.  The rows: x 100..199, y 150..199, row (y - 150) / 10; the pick a click at (200, 100 + k); the HELP button
 * at (50, 60), the stack's row r at (51, 60 + r) */
static int g_ard_calls;
static int g_ard_kind = -1;
static int g_ard_row = -9;
static int g_ard_right = -1;
static int g_ard_view = -9;

static void a_rd_decide(int kind, int frame, unsigned vk, unsigned ch, int alt, int right, int32_t x, int32_t y,
                        uint16_t dlg, int row, PdosRdIn *out)
{
    (void)frame;
    (void)ch;
    (void)y;
    g_ard_calls++;
    g_ard_kind = kind;
    g_ard_row = row;
    g_ard_right = right;
    out->dlg = dlg;
    if (kind == 0) {
        if ((vk & 0xFFu) == 'X') {
            out->act = (uint8_t)(alt ? PDOS_RDV_HELP : PDOS_RDV_PICK);
            out->k = 5;
        } else if ((vk & 0xFFu) == 0x0Du) {
            out->act = (uint8_t)PDOS_RDV_MZ;
            out->k = 1;
        }
        return;
    }
    if (kind == 1) {
        if (x < 50) {
            out->act = (uint8_t)PDOS_RDV_STACK1;
            out->k = 0;
        } else if (x >= 100) {
            out->act = (uint8_t)PDOS_RDV_DRAG;
        }
        return;
    }
    out->act = (uint8_t)(row >= 0 ? PDOS_RDV_RETURN : PDOS_RDV_ESCAPE);
}

static int a_rd_hit(int frame, uint16_t dlg, int32_t x, int32_t y, int *row, int *item)
{
    (void)frame;
    (void)dlg;
    *row = -1;
    *item = -1;
    if (x >= 100 && x < 200 && y >= 150 && y < 200) {
        *row = (int)((y - 150) / 10);
        *item = *row;
        return 1;
    }
    return 0;
}

static int a_rd_view_row(uint16_t dlg, int row)
{
    (void)dlg;
    g_ard_view = row;
    return 1;
}

/* extension D7h: a synthetic DOS Civilopedia: on the index (core READY) a key 'X' or a left press at x < 50 entry 5
 * (the core's list item 5 picked), a press at x >= 200 MORE (nothing for the core), the right button EXIT (the
 * dialog's cancel); on a page (core INTRO) 'L' the terrain's turn (nothing), Return and Space passed (the core's
 * continue: its WM_CHAR 0Dh, Space on the focused OK), any other key or button Return; a release nothing */
static int g_aped_calls;
static int g_aped_kind = -1;
static int g_aped_right = -1;

static void a_pedia(int kind, unsigned vk, int right, int32_t x, int32_t y, uint64_t t_us, PdosRdIn *out)
{
    (void)y;
    (void)t_us;
    g_aped_calls++;
    g_aped_kind = kind;
    g_aped_right = right;
    out->dlg = 0x130u;
    if (kind == 2) {
        return;
    }
    if (g_asc.core == PDOS_AC_INTRO) {
        if (kind == 0 && (vk & 0xFFu) == 'L') {
            return;                              /* the turn: DOS's page B */
        }
        if (kind == 0 && ((vk & 0xFFu) == 0x0Du || (vk & 0xFFu) == 0x20u)) {
            out->act = (uint8_t)PDOS_RDV_PASS;   /* Return, Space on the focused OK: the core's continue, passed */
            return;
        }
        out->act = (uint8_t)PDOS_RDV_RETURN;
        return;
    }
    if (kind == 0) {
        if ((vk & 0xFFu) == 'X') {
            out->act = (uint8_t)PDOS_RDV_PICK;
            out->k = 5;
        } else {
            out->act = (uint8_t)PDOS_RDV_ESCAPE;
        }
        return;
    }
    if (right) {
        out->act = (uint8_t)PDOS_RDV_ESCAPE;
    } else if (x < 50) {
        out->act = (uint8_t)PDOS_RDV_PICK;
        out->k = 5;
    }
}

static int a_rd_lb_pick(int k, PdosRdStep *out, int room)
{
    if (room < 5) {
        return -1;
    }
    memset(out, 0, 2u * sizeof out[0]);
    out[0].vk = 0x22u;                   /* two steps, their events made by the filter: Page Down, */
    out[0].scan = 0x151u;
    out[1].click = 1u;                   /* then a click at (200, 100 + k) */
    out[1].x = 200;
    out[1].y = (int16_t)(100 + k);
    return 2;
}

static int a_rd_point(int what, int row, int16_t *x, int16_t *y)
{
    *x = (int16_t)(50 + what);
    *y = (int16_t)(60 + row);
    return 1;
}

static const PdosAdaptHooks g_ahooks = {a_now, a_scene, a_view_key, a_view_row, a_menu, a_movie, a_point,
                                        a_r_hit, a_r_view, a_setup_view, a_goback, a_custom_ctl, a_custom_next,
                                        a_unfocused, a_ascene, a_menu_mouse, a_menu_path, a_help_wnd, a_on_bar,
                                        a_menu_choice, a_reopen_hold, a_orders, a_esc_item,
                                        a_city,    /* extension D7d: a_city */
                                        a_rd_decide, a_rd_hit, a_rd_view_row, a_rd_lb_pick,
                                        a_rd_point,    /* extension D7f */
                                        a_pedia};      /* extension D7h */
static const PdosPendOps g_apend = {a_start, a_cancel};

/* a fresh filter on a synthetic scene: the title box at (100, 140), rows of 8 below a header line (row k at
 * y 156 + 8 k), items S, L, E, C, its row bsel; the core's MenuZ items S, L, E, C at selection 0 */
static void ad_setup(uint64_t scene, uint8_t core, int bsel)       /* extension D7h: 64-bit scenes */
{
    pdos_adapt_reset();
    pdos_adapt_set_hooks(&g_ahooks);
    pdos_adapt_set_pend(&g_apend);
    g_amenu_ok = g_apoint_ok = g_apaccept = 1;
    g_anvkey = g_anvrow = g_apn = g_apstarts = g_apcancels = 0;
    g_aprow = -1;
    memset(g_aheld, 0, sizeof g_aheld);
    g_abad = 0;
    memcpy(g_afirst, "SLEC", 4);
    memset(&g_abox, 0, sizeof g_abox);
    g_abox.x = 100;
    g_abox.y = 140;
    g_abox.right = 200;
    g_abox.bottom = 190;
    g_abox.w = 90;
    g_abox.h = 8;
    g_abox.nlines = 5;
    g_abox.first_item = 1;
    g_abox.nitems = 4;
    g_abox.sel = (int8_t)bsel;
    memset(g_abox.key, PDOS_MENUBOX_NOKEY, sizeof g_abox.key);
    memcpy(g_abox.key, "SLEC", 4);
    g_asc.scene = scene;
    g_asc.core = core;
    g_asc.box = (scene & (PDOS_AS_BOX | PDOS_AS_CHOSEN | PDOS_AS_RMENU | PDOS_AS_SETUP | PDOS_AS_CUSTOM |
                          PDOS_AS_CUSTOM3 | PDOS_AS_AMENU)) != 0u   /* extension D6fS-b: the drop-down's DOS box */
                    ? &g_abox
                    : NULL;
    g_asc.r_hwnd = (uint16_t)(scene == PDOS_AS_RMENU ? 0x136u : scene == PDOS_AS_AMSG ? 0x1F0u : 0u);   /* D5b: the
                                                                         box's MenuZ dialog; D6f: a message box */
    if (scene == PDOS_AS_AMSG) {
        g_asc.box = &g_abox;                    /* D6f: the message box's rows (buttons 0x201 + row) */
    }
    if (scene == PDOS_AS_AMENU) {
        g_asc.r_hwnd = 0x1D1u;                  /* extension D6fS-b: the deepest drop-down element */
    }
    g_asc.x_hwnd = (uint16_t)(scene == PDOS_AS_WAIT ? 0x151u : 0u);    /* D5d: dialog 151 (I-wait's class X) */
    if (scene == PDOS_AS_FAME) {
        g_asc.x_hwnd = 0x1F8u;                  /* D5f: ShowHallOfFame's dialog 148 (I-wait's class X) */
    }
    if (scene == PDOS_AS_REPORT) {
        g_asc.x_hwnd = 0x2F8u;                  /* extension D7a: a report's dialog 148 (I-report's class X) */
    }
    if (scene == PDOS_AS_REPORT_INFO) {
        g_asc.x_hwnd = 0x2F8u;                  /* extension D7b: the Intelligence report's dialog 148 (class P) */
    }
    if (scene == PDOS_AS_PALACE) {
        g_asc.x_hwnd = 0x3F8u;                  /* extension D7j: the palace window (I-palace's classes W and X) */
    }
    if (scene == PDOS_AS_CITY) {
        g_asc.x_hwnd = 0x3F8u;                  /* extension D7d: the city window (dialog 148, class W) */
    }
    if (scene == PDOS_AS_SPACE) {
        g_asc.x_hwnd = 0x4F8u;                  /* extension D7l: the spaceship window (I-space's click) */
    }
    if (scene == PDOS_AS_RLIST) {
        g_asc.r_hwnd = 0x140u;                  /* extension D7f: the DOS box's core dialog (dialog 140) */
    }
    if (scene == PDOS_AS_PEDIA) {
        g_asc.r_hwnd = 0x130u;                  /* extension D7h: the Civilopedia's dialog 130 */
    }
    g_asc.l_hwnd = (uint16_t)(scene == PDOS_AS_SPACE && core == PDOS_AC_READY ? 0x4E7u : 0u);   /* extension D7l: the
                                                                         core's Launch button in its wait */
    /* D5c: a setup page's row map (S, L, E, C items 0..3; the tribe page's rows items 1..4, the core's Custom. item 0
       without a row: five core items); D5cR: no added row, none disabled */
    g_asc.rmap = (scene & PDOS_AS_SETUP) != 0u ? (scene == PDOS_AS_SETUP2 ? g_amap2 : g_amap01) : NULL;
    g_asc.nrmap = (int16_t)(g_asc.rmap != NULL ? 4 : 0);
    g_asc.ncore = (int16_t)(g_asc.rmap != NULL ? (scene == PDOS_AS_SETUP2 ? 5 : 4) : 0);
    g_asc.bar_off = (uint8_t)g_abar_next;
    g_abar_next = 0;
    g_asc.cq = -1;
    if ((scene & (PDOS_AS_CUSTOM | PDOS_AS_CUSTOM3)) != 0u) {      /* D5e: question 1 or the fourth */
        g_asc.rmap = scene == PDOS_AS_CUSTOM3 ? g_amapc3 : g_amapc1;
        g_asc.nrmap = 3;
        g_asc.ncore = 0;
        g_asc.cq = (int8_t)(scene == PDOS_AS_CUSTOM3 ? 3 : 1);
        g_abox.nlines = 4;                      /* D5eR: a header and DOS's three items */
        g_abox.nitems = 3;
    }
    g_ancnext = 0;
    g_actl_ok = 1;
    g_aunfocus = 0;
    g_ansvrow = 0;
    g_anrview = 0;
    g_arview_hwnd = 0u;
    g_ardis_row = -1;
    g_aritem_none_row = -1;
    /* extension D6f: frame 2's scene is the vector's for the A scenes and the re-skinned box (on either canvas),
       else none of them (I-pass) */
    g_aasc = g_asc;
    if ((scene & (PDOS_AS_PLAY | PDOS_AS_AMENU | PDOS_AS_AMSG | PDOS_AS_ANONE | PDOS_AS_RMENU)) == 0u) {
        memset(&g_aasc, 0, sizeof g_aasc);
        g_aasc.scene = PDOS_AS_ANONE;
        g_aasc.core = PDOS_AC_WAIT;
    }
    g_adrop = scene == PDOS_AS_AMENU;
    g_amm_cur = -9;                             /* extension D6fS-b */
    g_aorders = 1;
    g_achoice = 1;
    g_areopens = 0;
    g_apath_ok = 1;
    g_ahelp = (uint16_t)(g_ahelp_next ? 0x1C5u : 0u);
    g_ahelp_next = 0;
    g_aesc = g_aesc_next;
    g_aesc_next = -1;
}

static int ay(int k)
{
    return 156 + 8 * k;
}

/* the posted events' pairing (every posted press has a posted release) */
static void a_post(const HostEvent *o, int n, int filtered)
{
    int i;
    for (i = 0; i < n; i++) {
        int k;
        if (filtered && o[i].frame != 0u) {
            g_abad++;
        }
        switch (o[i].type) {
        case HOST_EV_KEYDOWN:
            g_aheld[o[i].vk & 0xFFu] = 1;           /* a repeat keeps it down */
            break;
        case HOST_EV_KEYUP:
            k = o[i].vk & 0xFF;
            g_abad += !g_aheld[k];
            g_aheld[k] = 0;
            break;
        case HOST_EV_LBUTTONDOWN:
        case HOST_EV_RBUTTONDOWN:
            k = o[i].type == HOST_EV_LBUTTONDOWN ? 256 : 257;
            g_abad += g_aheld[k];
            g_aheld[k] = 1;
            break;
        case HOST_EV_LBUTTONUP:
        case HOST_EV_RBUTTONUP:
            k = o[i].type == HOST_EV_LBUTTONUP ? 256 : 257;
            g_abad += !g_aheld[k];
            g_aheld[k] = 0;
            break;
        default:
            break;
        }
    }
}

static int a_balanced(void)
{
    int i;
    for (i = 0; i < 258; i++) {
        if (g_aheld[i]) {
            return 0;
        }
    }
    return g_abad == 0;
}

/* one host event through the dispatch of present/input.c with the DOS profile registered: frames 1 and 2 to
 * the filter, the others to the note and, when it routes them, the filter, else the identity (a ring
 * event's translation stands in as the identity here) */
static int a_send(uint16_t type, uint16_t vk, uint16_t scan, uint16_t ch, int x, int y, uint16_t buttons, uint8_t frame)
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
    memset(g_aout, 0, sizeof g_aout);
    if (frame == PDOS_EVF_N || frame == PDOS_EVF_A || pdos_adapt_note(&e)) {
        g_an = pdos_adapt_filter(&e, g_aout, PI_MAX_OUT);
        a_post(g_aout, g_an, 1);
    } else {
        g_aout[0] = e;
        g_an = 1;
        a_post(g_aout, 1, 0);
    }
    return g_an;
}

static int a_kd(uint16_t vk, uint16_t scan, uint16_t ch, uint8_t frame)
{
    return a_send(HOST_EV_KEYDOWN, vk, scan, ch, 0, 0, 0u, frame);
}

static int a_ku(uint16_t vk, uint16_t scan, uint8_t frame)
{
    return a_send(HOST_EV_KEYUP, vk, scan, 0u, 0, 0, 0u, frame);
}

static int a_row(const char *id)
{
    const PdosAdaptRow *r = pdos_adapt_last_row();
    return r != NULL && strcmp(r->id, id) == 0;
}

static int a_ev(int i, uint16_t type, uint16_t vk, uint16_t ch, int x, int y)
{
    return i < g_an && g_aout[i].type == type && g_aout[i].vk == vk && g_aout[i].ch == ch && g_aout[i].x == x &&
           g_aout[i].y == y;
}

/* every D4 row once, on the synthetic scene it names (C.15.2 "each D4 row produces its listed events") */
typedef struct AdVec {
    const char *id;
    uint64_t scene;                       /* extension D7h: 64 bits (PDOS_AS_PEDIA) */
    uint8_t core;
    int8_t bsel;
    char kind;                            /* K key, C character, L left press, R right press, D drag released */
    uint16_t vk, scan, ch;
    int16_t x, y;
    int8_t nout;                          /* events of the action */
    int8_t npend;                         /* steps handed to the pending translations */
} AdVec;
/* extension D6f: the A scenes' vectors are sent on frame 2 (the A canvas), the others on frame 1 (the N canvas) */
#define AD_ASCENES (PDOS_AS_PLAY | PDOS_AS_AMENU | PDOS_AS_AMSG | PDOS_AS_ANONE)
#define AK_X 0x58u, 0x2Du, 0x8078u
#define AK_N 0x4Eu, 0x31u, 0x806Eu
#define AK_L 0x4Cu, 0x26u, 0x806Cu
#define AK_E 0x45u, 0x12u, 0x8065u
#define AK_C 0x43u, 0x2Eu, 0x8063u
#define AK_ESC 0x1Bu, 0x01u, 0x801Bu
#define AK_UP 0x26u, 0x148u, 0u
#define AK_DOWN 0x28u, 0x150u, 0u
#define AK_RET 0x0Du, 0x1Cu, 0x800Du
#define AK_SPACE 0x20u, 0x39u, 0x8020u
#define AK_NONE 0u, 0u, 0u
#define AK_SHIFT 0x10u, 0x2Au, 0u
#define AK_CTRL 0x11u, 0x1Du, 0u
#define AK_INS 0x2Du, 0x152u, 0u                  /* extension D5d */
#define AK_DEL 0x2Eu, 0x153u, 0u
#define AK_LEFT 0x25u, 0x14Bu, 0u
#define AK_BACK 0x08u, 0x0Eu, 0x8008u
#define AK_F1 0x70u, 0x3Bu, 0u                    /* extension D6f */
#define AK_F10 0x79u, 0x44u, 0u
#define AK_V 0x56u, 0x2Fu, 0x8076u
#define AK_G 0x47u, 0x22u, 0x8067u
#define AK_Q 0x51u, 0x10u, 0x8071u
#define AK_H 0x48u, 0x23u, 0x8068u
#define AK_P 0x50u, 0x19u, 0x8070u                /* FB-134 */
static const AdVec g_advec[] = {
    {"I-intro/modifier", PDOS_AS_PAN, PDOS_AC_INTRO, -1, 'K', AK_SHIFT, 0, 0, 0, 0},   /* D4cF, D4-3 */
    {"I-intro/shortcut/core-intro", PDOS_AS_PAN, PDOS_AC_INTRO, -1, 'K', AK_N, 0, 0, 1, 1},
    {"I-intro/shortcut/core-title", PDOS_AS_PAN, PDOS_AC_READY, -1, 'K', AK_L, 0, 0, 4, 0},
    {"I-intro/shortcut/core-wait", PDOS_AS_PAN, PDOS_AC_WAIT, -1, 'K', AK_E, 0, 0, 0, 1},
    {"I-intro/key/core-intro", PDOS_AS_LATE, PDOS_AC_INTRO, -1, 'K', AK_X, 0, 0, 1, 0},
    {"I-intro/key/core-title", PDOS_AS_PAN, PDOS_AC_WAIT, -1, 'K', AK_X, 0, 0, 0, 0},
    {"I-intro/dissolve-key/core-intro", PDOS_AS_DISSOLVE, PDOS_AC_INTRO, -1, 'K', AK_N, 0, 0, 1, 0},
    {"I-intro/dissolve-key/core-title", PDOS_AS_DISSOLVE, PDOS_AC_READY, -1, 'K', AK_X, 0, 0, 0, 0},
    {"I-intro/click/core-intro", PDOS_AS_PAN, PDOS_AC_INTRO, -1, 'L', AK_NONE, 10, 10, 2, 0},
    {"I-intro/dissolve-click/core-intro", PDOS_AS_DISSOLVE, PDOS_AC_INTRO, -1, 'L', AK_NONE, 10, 10, 2, 0},
    {"I-intro/click/core-title", PDOS_AS_LATE, PDOS_AC_READY, -1, 'L', AK_NONE, 10, 10, 0, 0},
    {"I-intro/dissolve-click/core-title", PDOS_AS_DISSOLVE, PDOS_AC_WAIT, -1, 'L', AK_NONE, 10, 10, 0, 0},
    {"I-intro/other", PDOS_AS_PAN, PDOS_AC_INTRO, -1, 'R', AK_NONE, 10, 10, 0, 0},
    {"I-title/escape-alt-right", PDOS_AS_BOX, PDOS_AC_READY, 0, 'K', AK_ESC, 0, 0, 0, 0},
    {"I-title/edge", PDOS_AS_BOX, PDOS_AC_READY, 0, 'K', AK_UP, 0, 0, 0, 0},
    {"I-title/up-down/core-title", PDOS_AS_BOX, PDOS_AC_READY, 1, 'K', AK_DOWN, 0, 0, 1, 0},
    {"I-title/up-down/t4", PDOS_AS_BOX, PDOS_AC_INTRO, 1, 'K', AK_UP, 0, 0, 0, 0},
    {"I-title/return/core-title", PDOS_AS_BOX, PDOS_AC_READY, 0, 'K', AK_RET, 0, 0, 1, 0},
    {"I-title/space/core-title", PDOS_AS_BOX, PDOS_AC_READY, 0, 'K', AK_SPACE, 0, 0, 1, 0},
    {"I-title/return-space/core-intro", PDOS_AS_BOX, PDOS_AC_INTRO, 2, 'K', AK_RET, 0, 0, 1, 1},
    {"I-title/return-space/core-wait", PDOS_AS_BOX, PDOS_AC_WAIT, 2, 'K', AK_SPACE, 0, 0, 0, 1},
    {"I-title/hotkey/core-title", PDOS_AS_BOX, PDOS_AC_READY, 0, 'K', AK_E, 0, 0, 2, 0},
    {"I-title/hotkey/t4", PDOS_AS_BOX, PDOS_AC_WAIT, 0, 'K', AK_C, 0, 0, 0, 0},
    {"I-title/key", PDOS_AS_BOX, PDOS_AC_READY, 0, 'K', AK_X, 0, 0, 0, 0},
    {"I-title/press", PDOS_AS_BOX, PDOS_AC_READY, 0, 'L', AK_NONE, 120, 164, 0, 0},
    {"I-title/release/core-title", PDOS_AS_BOX, PDOS_AC_READY, 0, 'D', AK_NONE, 120, 172, 3, 1},
    {"I-title/release/core-intro", PDOS_AS_BOX, PDOS_AC_INTRO, 0, 'D', AK_NONE, 120, 172, 3, 2},
    {"I-title/release/core-wait", PDOS_AS_BOX, PDOS_AC_WAIT, 0, 'D', AK_NONE, 120, 172, 0, 2},
    {"I-title/release-outside", PDOS_AS_BOX, PDOS_AC_READY, 0, 'D', AK_NONE, 50, 172, 0, 0},
    {"I-title/chosen", PDOS_AS_CHOSEN, PDOS_AC_WAIT, 0, 'L', AK_NONE, 10, 10, 2, 0},
    {"I-title/hold-key", PDOS_AS_HOLD, PDOS_AC_WAIT, -1, 'C', 0u, 0u, 'z', 0, 0, 1, 0},
    {"I-title/hold-press", PDOS_AS_HOLD, PDOS_AC_READY, -1, 'R', AK_NONE, 10, 10, 0, 0},
    {"I-birth/modifier", PDOS_AS_BIRTH, PDOS_AC_INTRO, -1, 'K', AK_CTRL, 0, 0, 0, 0},  /* D4cF, D4-3 */
    {"I-birth/key", PDOS_AS_BIRTH, PDOS_AC_WAIT, -1, 'K', AK_X, 0, 0, 1, 0},
    {"I-birth/click", PDOS_AS_BIRTH, PDOS_AC_INTRO, -1, 'L', AK_NONE, 10, 10, 2, 0},
    {"I-birth/other", PDOS_AS_BIRTH, PDOS_AC_READY, -1, 'C', 0u, 0u, 'z', 0, 0, 0, 0},
    {"I-none/key", PDOS_AS_NONE, PDOS_AC_WAIT, -1, 'C', 0u, 0u, 'z', 0, 0, 1, 0},
    {"I-none/press", PDOS_AS_NONE, PDOS_AC_READY, -1, 'L', AK_NONE, 10, 10, 0, 0},
    /* extension D5b: the I-menu rows on the synthetic box as a re-skinned box (dialog 0x136) */
    {"I-menu/alt-right", PDOS_AS_RMENU, PDOS_AC_READY, 0, 'R', AK_NONE, 120, 164, 0, 0},
    {"I-menu/edge", PDOS_AS_RMENU, PDOS_AC_READY, 3, 'K', AK_DOWN, 0, 0, 0, 0},
    {"I-menu/up-down", PDOS_AS_RMENU, PDOS_AC_READY, 1, 'K', AK_UP, 0, 0, 1, 0},
    {"I-menu/escape-row", PDOS_AS_RMENU, PDOS_AC_READY, 1, 'K', AK_ESC, 0, 0, 3, 1},
    {"I-menu/return-escape", PDOS_AS_RMENU, PDOS_AC_READY, 0, 'K', AK_ESC, 0, 0, 1, 0},
    {"I-menu/space", PDOS_AS_RMENU, PDOS_AC_READY, 0, 'K', AK_SPACE, 0, 0, 1, 0},
    {"I-menu/hotkey", PDOS_AS_RMENU, PDOS_AC_READY, 0, 'K', AK_E, 0, 0, 2, 0},
    {"I-menu/key", PDOS_AS_RMENU, PDOS_AC_READY, 0, 'K', AK_X, 0, 0, 0, 0},
    {"I-menu/press", PDOS_AS_RMENU, PDOS_AC_READY, 0, 'L', AK_NONE, 120, 164, 0, 0},
    {"I-menu/release", PDOS_AS_RMENU, PDOS_AC_READY, 0, 'D', AK_NONE, 120, 172, 3, 1},
    {"I-menu/release-outside", PDOS_AS_RMENU, PDOS_AC_READY, 0, 'D', AK_NONE, 50, 172, 0, 0},
    {"I-menu/wait", PDOS_AS_RMENU, PDOS_AC_WAIT, 0, 'K', AK_RET, 0, 0, 1, 0},
    /* extension D5c: the I-setup rows on the synthetic box as a setup page (D5cR: no Go Back row; the bar-move and
       bar-choose vectors with bar_off, the core's selection the tribe page's Custom.) */
    {"I-setup/fade", PDOS_AS_SFADE, PDOS_AC_INTRO, -1, 'K', AK_X, 0, 0, 0, 0},
    {"I-setup/result", PDOS_AS_SRESULT, PDOS_AC_WAIT, -1, 'L', AK_NONE, 10, 10, 0, 0},
    {"I-setup/alt-right", PDOS_AS_SETUP0, PDOS_AC_READY, 0, 'R', AK_NONE, 120, 164, 0, 0},
    {"I-setup/edge", PDOS_AS_SETUP0, PDOS_AC_READY, 0, 'K', AK_UP, 0, 0, 0, 0},
    {"I-setup/up-down/core-ready", PDOS_AS_SETUP0, PDOS_AC_READY, 1, 'K', AK_UP, 0, 0, 1, 0},
    {"I-setup/up-down/t4", PDOS_AS_SETUP0, PDOS_AC_INTRO, 1, 'K', AK_DOWN, 0, 0, 0, 0},
    {"I-setup/bar-move/core-ready", PDOS_AS_SETUP2, PDOS_AC_READY, 1, 'K', AK_DOWN, 0, 0, 3, 0},
    {"I-setup/bar-choose/core-ready", PDOS_AS_SETUP2, PDOS_AC_READY, 1, 'K', AK_RET, 0, 0, 3, 1},
    {"I-setup/return/core-ready", PDOS_AS_SETUP0, PDOS_AC_READY, 0, 'K', AK_RET, 0, 0, 1, 0},
    {"I-setup/space/core-ready", PDOS_AS_SETUP1, PDOS_AC_READY, 2, 'K', AK_SPACE, 0, 0, 1, 0},
    {"I-setup/escape-difficulty", PDOS_AS_SETUP0, PDOS_AC_READY, 1, 'K', AK_ESC, 0, 0, 4, 0},
    {"I-setup/escape-competition", PDOS_AS_SETUP1, PDOS_AC_READY, 1, 'K', AK_ESC, 0, 0, 0, 0},
    {"I-setup/escape-tribe", PDOS_AS_SETUP2, PDOS_AC_READY, 1, 'K', AK_ESC, 0, 0, 3, 1},
    {"I-setup/hotkey/core-ready", PDOS_AS_SETUP0, PDOS_AC_READY, 0, 'K', AK_E, 0, 0, 3, 0},
    {"I-setup/choose/t4", PDOS_AS_SETUP0, PDOS_AC_INTRO, 1, 'K', AK_RET, 0, 0, 1, 1},
    {"I-setup/choose/core-wait", PDOS_AS_SETUP0, PDOS_AC_WAIT, 1, 'K', AK_SPACE, 0, 0, 0, 1},
    {"I-setup/hotkey/t4", PDOS_AS_SETUP0, PDOS_AC_INTRO, 0, 'K', AK_E, 0, 0, 0, 0},
    {"I-setup/key", PDOS_AS_SETUP2, PDOS_AC_READY, 0, 'K', AK_X, 0, 0, 0, 0},
    {"I-setup/press", PDOS_AS_SETUP0, PDOS_AC_READY, 0, 'L', AK_NONE, 120, 164, 0, 0},
    {"I-setup/release/core-ready", PDOS_AS_SETUP1, PDOS_AC_READY, 0, 'D', AK_NONE, 120, 172, 3, 1},
    {"I-setup/portrait/core-ready", PDOS_AS_SETUP0, PDOS_AC_READY, 0, 'D', AK_NONE, 50, 100, 4, 0},
    {"I-setup/outside-difficulty/core-ready", PDOS_AS_SETUP0, PDOS_AC_READY, 0, 'D', AK_NONE, 250, 100, 4, 0},
    {"I-setup/outside-tribe/core-ready", PDOS_AS_SETUP2, PDOS_AC_READY, 0, 'D', AK_NONE, 250, 100, 3, 1},
    {"I-setup/release/t4", PDOS_AS_SETUP0, PDOS_AC_INTRO, 0, 'D', AK_NONE, 120, 172, 3, 1},
    {"I-setup/release/core-wait", PDOS_AS_SETUP0, PDOS_AC_WAIT, 0, 'D', AK_NONE, 50, 100, 0, 1},
    {"I-setup/release-other", PDOS_AS_SETUP1, PDOS_AC_READY, 0, 'D', AK_NONE, 250, 100, 0, 0},
    /* extension D5d: the I-text rows on a name page, the I-wait rows on dialog 151 */
    {"I-text/ins/core-ready", PDOS_AS_TEXT, PDOS_AC_READY, -1, 'K', AK_INS, 0, 0, 4, 0},
    {"I-text/edit/core-ready", PDOS_AS_TEXT, PDOS_AC_READY, -1, 'K', AK_X, 0, 0, 1, 0},
    {"I-text/press/core-ready", PDOS_AS_TEXT, PDOS_AC_READY, -1, 'L', AK_NONE, 200, 110, 2, 0},
    {"I-text/other", PDOS_AS_TEXT, PDOS_AC_READY, -1, 'K', AK_UP, 0, 0, 0, 0},
    {"I-wait/mod", PDOS_AS_WAIT, PDOS_AC_READY, -1, 'K', AK_SHIFT, 0, 0, 0, 0},
    {"I-wait/key", PDOS_AS_WAIT, PDOS_AC_READY, -1, 'K', AK_X, 0, 0, 1, 0},
    {"I-wait/press", PDOS_AS_WAIT, PDOS_AC_READY, -1, 'L', AK_NONE, 10, 10, 2, 0},
    {"I-wait/right", PDOS_AS_WAIT, PDOS_AC_READY, -1, 'R', AK_NONE, 10, 10, 0, 0},
    /* extension D5e: the I-custom rows on the synthetic box as Customize question 1 (or the fourth), the help
       screen's I-wait rows */
    {"I-custom/fade", PDOS_AS_CFADE, PDOS_AC_WAIT, -1, 'K', AK_X, 0, 0, 0, 0},
    {"I-custom/help/core-ready", PDOS_AS_CUSTOM, PDOS_AC_READY, 1, 'R', AK_NONE, 120, 164, 3, 0},
    {"I-custom/choose/core-ready", PDOS_AS_CUSTOM, PDOS_AC_READY, 1, 'K', AK_RET, 0, 0, 3, 0},
    {"I-custom/choose-last/core-ready", PDOS_AS_CUSTOM3, PDOS_AC_READY, 0, 'D', AK_NONE, 120, 172, 5, 0},
    {"I-custom/select/core-ready", PDOS_AS_CUSTOM, PDOS_AC_READY, 1, 'K', AK_UP, 0, 0, 3, 0},
    {"I-custom/press", PDOS_AS_CUSTOM, PDOS_AC_READY, 1, 'L', AK_NONE, 120, 164, 0, 0},
    {"I-custom/other", PDOS_AS_CUSTOM, PDOS_AC_READY, 1, 'K', AK_ESC, 0, 0, 0, 0},
    {"I-wait/help-mod", PDOS_AS_HELP, PDOS_AC_WAIT, -1, 'K', AK_SHIFT, 0, 0, 0, 0},
    {"I-wait/help-key", PDOS_AS_HELP, PDOS_AC_WAIT, -1, 'K', AK_X, 0, 0, 2, 0},
    {"I-wait/help-press", PDOS_AS_HELP, PDOS_AC_WAIT, -1, 'L', AK_NONE, 10, 10, 2, 0},
    {"I-wait/help-other", PDOS_AS_HELP, PDOS_AC_WAIT, -1, 'R', AK_NONE, 10, 10, 0, 0},
    /* extension D7g2: the notes' I-wait rows */
    {"I-wait/note-mod", PDOS_AS_NOTE, PDOS_AC_WAIT, -1, 'K', AK_SHIFT, 0, 0, 0, 0},
    {"I-wait/note-return", PDOS_AS_NOTE, PDOS_AC_WAIT, -1, 'K', AK_RET, 0, 0, 1, 0},
    {"I-wait/note-key", PDOS_AS_NOTE, PDOS_AC_WAIT, -1, 'K', AK_X, 0, 0, 2, 0},
    {"I-wait/note-press", PDOS_AS_NOTE, PDOS_AC_WAIT, -1, 'L', AK_NONE, 10, 10, 2, 0},
    {"I-wait/note-other", PDOS_AS_NOTE, PDOS_AC_WAIT, -1, 'R', AK_NONE, 10, 10, 0, 0},
    /* extension D5f: the Hall of Fame's I-wait rows */
    {"I-wait/fame-mod", PDOS_AS_FAME, PDOS_AC_READY, -1, 'K', AK_SHIFT, 0, 0, 0, 0},
    {"I-wait/fame-key", PDOS_AS_FAME, PDOS_AC_WAIT, -1, 'K', AK_X, 0, 0, 1, 0},
    {"I-wait/fame-press", PDOS_AS_FAME, PDOS_AC_READY, -1, 'L', AK_NONE, 10, 10, 2, 0},
    {"I-wait/fame-right", PDOS_AS_FAME, PDOS_AC_READY, -1, 'R', AK_NONE, 10, 10, 0, 0},
    /* extension D6f: I-menu's help (dialog 145's Help button 0x1C5), the A canvas's rows on frame 2 ('A': with Alt
       held by the core, posted elsewhere) */
    {"I-menu/help", PDOS_AS_RMENU, PDOS_AC_READY, 0, 'R', AK_NONE, 120, 164, 3, 0},
    {"I-menu/msgbox-key", PDOS_AS_AMSG, PDOS_AC_WAIT, 0, 'K', AK_RET, 0, 0, 1, 0},
    {"I-menu/msgbox-press", PDOS_AS_AMSG, PDOS_AC_WAIT, 0, 'L', AK_NONE, 120, 164, 0, 0},
    {"I-menu/msgbox-release", PDOS_AS_AMSG, PDOS_AC_WAIT, 0, 'D', AK_NONE, 120, 172, 3, 0},
    {"I-menu/msgbox-other", PDOS_AS_AMSG, PDOS_AC_WAIT, 0, 'R', AK_NONE, 120, 164, 0, 0},
    /* extension D6fS-b: I-menubar on the drop-down's DOS box (the synthetic box), I-play's Alt rows */
    {"I-menubar/sound", PDOS_AS_AMENU, PDOS_AC_WAIT, -1, 'A', AK_V, 0, 0, 6, 0},
    {"I-menubar/dead", PDOS_AS_AMENU, PDOS_AC_WAIT, 0, 'A', AK_G, 0, 0, 0, 0},
    {"I-menubar/edge", PDOS_AS_AMENU, PDOS_AC_WAIT, 0, 'K', AK_UP, 0, 0, 0, 0},
    {"I-menubar/updown", PDOS_AS_AMENU, PDOS_AC_WAIT, 1, 'K', AK_DOWN, 0, 0, 0, 0},
    {"I-menubar/hotkey", PDOS_AS_AMENU, PDOS_AC_WAIT, 0, 'K', AK_E, 0, 0, 0, 0},
    {"I-menubar/choose", PDOS_AS_AMENU, PDOS_AC_WAIT, 1, 'K', AK_RET, 0, 0, 2, 0},
    {"I-menubar/escape", PDOS_AS_AMENU, PDOS_AC_WAIT, 1, 'K', AK_ESC, 0, 0, 2, 0},
    {"I-menubar/key", PDOS_AS_AMENU, PDOS_AC_WAIT, 1, 'K', AK_X, 0, 0, 0, 0},
    {"I-menubar/press", PDOS_AS_AMENU, PDOS_AC_WAIT, -1, 'L', AK_NONE, 310, 125, 1, 0},
    {"I-menubar/rpress", PDOS_AS_AMENU, PDOS_AC_WAIT, 1, 'R', AK_NONE, 310, 125, 0, 0},
    {"I-play/fkey", PDOS_AS_PLAY, PDOS_AC_WAIT, -1, 'K', AK_F1, 0, 0, 4, 0},
    {"I-play/sound", PDOS_AS_PLAY, PDOS_AC_WAIT, -1, 'A', AK_V, 0, 0, 6, 0},
    {"I-play/game", PDOS_AS_PLAY, PDOS_AC_WAIT, -1, 'A', AK_G, 0, 0, 2, 0},
    {"I-play/quit", PDOS_AS_PLAY, PDOS_AC_WAIT, -1, 'A', AK_Q, 0, 0, 4, 0},
    {"I-play/dead", PDOS_AS_PLAY, PDOS_AC_WAIT, -1, 'K', 0x12u, 0x38u, 0u, 0, 0, 0, 0},
    {"I-play/altkey", PDOS_AS_PLAY, PDOS_AC_WAIT, -1, 'A', AK_H, 0, 0, 0, 0},
    {"I-play/pollution", PDOS_AS_PLAY, PDOS_AC_WAIT, -1, 'K', AK_P, 0, 0, 1, 0},   /* FB-134 */
    {"I-play/key", PDOS_AS_PLAY, PDOS_AC_WAIT, -1, 'K', AK_X, 0, 0, 1, 0},
    {"I-menubar/title", PDOS_AS_PLAY, PDOS_AC_WAIT, -1, 'L', AK_NONE, 50, 10, 1, 0},
    {"I-play/press", PDOS_AS_PLAY, PDOS_AC_WAIT, -1, 'L', AK_NONE, 300, 300, 1, 0},
    {"I-pass/key", PDOS_AS_ANONE, PDOS_AC_WAIT, -1, 'K', AK_X, 0, 0, 1, 0},
    {"I-pass/press", PDOS_AS_ANONE, PDOS_AC_WAIT, -1, 'R', AK_NONE, 300, 300, 1, 0},
    /* extension D7a: an O14 report's I-report rows (its dialog 148, class X) */
    {"I-report/mod", PDOS_AS_REPORT, PDOS_AC_READY, -1, 'K', AK_SHIFT, 0, 0, 0, 0},
    {"I-report/key", PDOS_AS_REPORT, PDOS_AC_WAIT, -1, 'K', AK_X, 0, 0, 1, 0},
    {"I-report/press", PDOS_AS_REPORT, PDOS_AC_READY, -1, 'L', AK_NONE, 10, 10, 2, 0},
    {"I-report/right", PDOS_AS_REPORT, PDOS_AC_READY, -1, 'R', AK_NONE, 10, 10, 0, 0},
    /* extension D7b: Intelligence's wait for INFO, the I-report/info rows (its dialog 148, class P) */
    {"I-report/info-mod", PDOS_AS_REPORT_INFO, PDOS_AC_READY, -1, 'K', AK_SHIFT, 0, 0, 0, 0},
    {"I-report/info-key", PDOS_AS_REPORT_INFO, PDOS_AC_WAIT, -1, 'K', AK_X, 0, 0, 1, 0},
    {"I-report/info-press", PDOS_AS_REPORT_INFO, PDOS_AC_READY, -1, 'L', AK_NONE, 300, 52, 2, 0},
    {"I-report/info-press", PDOS_AS_REPORT_INFO, PDOS_AC_WAIT, -1, 'R', AK_NONE, 300, 76, 2, 0},
    /* extension D7j: the palace's I-palace rows (its dialog 148: class W in the selection waits, X in the others) */
    {"I-palace/mod", PDOS_AS_PALACE, PDOS_AC_READY, -1, 'K', AK_SHIFT, 0, 0, 0, 0},
    {"I-palace/busy", PDOS_AS_PALACE, PDOS_AC_INTRO, -1, 'K', AK_X, 0, 0, 0, 0},
    {"I-palace/key", PDOS_AS_PALACE, PDOS_AC_READY, -1, 'K', AK_ESC, 0, 0, 1, 0},
    {"I-palace/press", PDOS_AS_PALACE, PDOS_AC_READY, -1, 'L', AK_NONE, 100, 50, 2, 0},
    {"I-palace/right", PDOS_AS_PALACE, PDOS_AC_WAIT, -1, 'R', AK_NONE, 10, 10, 0, 0},
    {"I-palace/wait-key", PDOS_AS_PALACE, PDOS_AC_WAIT, -1, 'K', AK_X, 0, 0, 1, 0},
    {"I-palace/wait-press", PDOS_AS_PALACE, PDOS_AC_WAIT, -1, 'L', AK_NONE, 10, 10, 2, 0},
    /* extension D7d: the DOS city screen's I-city rows (the synthetic hook a_city; the city window, class W) */
    {"I-city/mod", PDOS_AS_CITY, PDOS_AC_WAIT, -1, 'K', AK_SHIFT, 0, 0, 0, 0},
    {"I-city/key", PDOS_AS_CITY, PDOS_AC_WAIT, -1, 'K', AK_X, 0, 0, 2, 0},
    {"I-city/press", PDOS_AS_CITY, PDOS_AC_WAIT, -1, 'L', AK_NONE, 10, 10, 3, 0},
    {"I-city/press", PDOS_AS_CITY, PDOS_AC_READY, -1, 'R', AK_NONE, 200, 10, 2, 0},
    {"I-city/char", PDOS_AS_CITY, PDOS_AC_WAIT, -1, 'C', 0u, 0u, 'z', 0, 0, 0, 0},
    /* extension D7l: the spaceship screen's I-space rows (a click on its window 0x4F8 or its Launch button 0x4E7) */
    {"I-space/mod", PDOS_AS_SPACE, PDOS_AC_READY, -1, 'K', AK_SHIFT, 0, 0, 0, 0},
    {"I-space/launch", PDOS_AS_SPACE, PDOS_AC_READY, -1, 'K', AK_L, 0, 0, 3, 0},
    {"I-space/launch", PDOS_AS_SPACE, PDOS_AC_READY, -1, 'L', AK_NONE, 243, 190, 3, 0},
    {"I-space/end", PDOS_AS_SPACE, PDOS_AC_READY, -1, 'K', AK_X, 0, 0, 3, 0},
    {"I-space/end", PDOS_AS_SPACE, PDOS_AC_READY, -1, 'L', AK_NONE, 242, 199, 3, 0},
    {"I-space/end", PDOS_AS_SPACE, PDOS_AC_READY, -1, 'R', AK_NONE, 100, 100, 3, 0},
    {"I-space/busy", PDOS_AS_SPACE, PDOS_AC_WAIT, -1, 'L', AK_NONE, 300, 195, 0, 0},
    /* extension D7f: the DOS boxes' I-menu list rows (the synthetic rd hooks) */
    {"I-menu/list-mod", PDOS_AS_RLIST, PDOS_AC_READY, -1, 'K', AK_SHIFT, 0, 0, 0, 0},
    {"I-menu/list-key", PDOS_AS_RLIST, PDOS_AC_READY, -1, 'K', AK_X, 0, 0, 5, 5},
    {"I-menu/list-key", PDOS_AS_RLIST, PDOS_AC_READY, -1, 'K', AK_RET, 0, 0, 3, 1},
    {"I-menu/list-key", PDOS_AS_RLIST, PDOS_AC_READY, -1, 'K', AK_UP, 0, 0, 0, 0},
    {"I-menu/list-press", PDOS_AS_RLIST, PDOS_AC_READY, -1, 'L', AK_NONE, 10, 10, 3, 1},
    {"I-menu/list-press", PDOS_AS_RLIST, PDOS_AC_READY, -1, 'L', AK_NONE, 120, 160, 0, 0},
    {"I-menu/list-release", PDOS_AS_RLIST, PDOS_AC_READY, -1, 'D', AK_NONE, 120, 175, 2, 0},
    {"I-menu/list-release", PDOS_AS_RLIST, PDOS_AC_READY, -1, 'D', AK_NONE, 300, 300, 0, 0},
    {"I-menu/list-char", PDOS_AS_RLIST, PDOS_AC_READY, -1, 'C', 0u, 0u, 'z', 0, 0, 0, 0},
    {"I-menu/list-other", PDOS_AS_RLIST, PDOS_AC_WAIT, -1, 'K', AK_X, 0, 0, 0, 0},
    /* extension D7g: the science advisor's recommendation (its dismissal the presentation's): every action consumed */
    {"I-menu/advice", PDOS_AS_RMENU, PDOS_AC_ADVICE, 0, 'K', AK_RET, 0, 0, 0, 0},
    {"I-menu/advice", PDOS_AS_RMENU, PDOS_AC_ADVICE, 0, 'K', AK_ESC, 0, 0, 0, 0},
    {"I-menu/advice", PDOS_AS_RMENU, PDOS_AC_ADVICE, 0, 'K', AK_SPACE, 0, 0, 0, 0},
    {"I-menu/advice", PDOS_AS_RMENU, PDOS_AC_ADVICE, 0, 'L', AK_NONE, 120, 164, 0, 0},
    {"I-menu/advice", PDOS_AS_RMENU, PDOS_AC_ADVICE, 0, 'R', AK_NONE, 120, 164, 0, 0},
    {"I-menu/advice", PDOS_AS_RMENU, PDOS_AC_ADVICE, 0, 'C', 0u, 0u, 'z', 0, 0, 0, 0},
    /* extension D7h: the DOS Civilopedia's I-pedia rows (the synthetic hook a_pedia) */
    {"I-pedia/mod", PDOS_AS_PEDIA, PDOS_AC_READY, -1, 'K', AK_SHIFT, 0, 0, 0, 0},
    {"I-pedia/index-key", PDOS_AS_PEDIA, PDOS_AC_READY, -1, 'K', AK_X, 0, 0, 5, 5},
    {"I-pedia/index-key", PDOS_AS_PEDIA, PDOS_AC_READY, -1, 'K', AK_ESC, 0, 0, 0, 0},
    {"I-pedia/index-press", PDOS_AS_PEDIA, PDOS_AC_READY, -1, 'L', AK_NONE, 10, 20, 5, 5},
    {"I-pedia/index-press", PDOS_AS_PEDIA, PDOS_AC_READY, -1, 'L', AK_NONE, 210, 4, 0, 0},
    {"I-pedia/page-key", PDOS_AS_PEDIA, PDOS_AC_INTRO, -1, 'K', AK_X, 0, 0, 2, 0},
    {"I-pedia/page-key", PDOS_AS_PEDIA, PDOS_AC_INTRO, -1, 'K', AK_L, 0, 0, 0, 0},
    {"I-pedia/page-key", PDOS_AS_PEDIA, PDOS_AC_INTRO, -1, 'K', AK_RET, 0, 0, 1, 0},
    {"I-pedia/page-key", PDOS_AS_PEDIA, PDOS_AC_INTRO, -1, 'K', AK_SPACE, 0, 0, 1, 0},
    {"I-pedia/page-press", PDOS_AS_PEDIA, PDOS_AC_INTRO, -1, 'L', AK_NONE, 100, 100, 2, 0},
    {"I-pedia/page-press", PDOS_AS_PEDIA, PDOS_AC_INTRO, -1, 'R', AK_NONE, 100, 100, 2, 0},
    {"I-pedia/char", PDOS_AS_PEDIA, PDOS_AC_INTRO, -1, 'C', 0u, 0u, 'z', 0, 0, 0, 0},
    {"I-pedia/other", PDOS_AS_PEDIA, PDOS_AC_WAIT, -1, 'K', AK_X, 0, 0, 0, 0},
};

static int a_step_events(const PdosStepT *s)
{
    int n = 0;
    int j;
    for (j = 0; j < s->n && j < PDOS_STEP_ACTS; j++) {
        n += s->act[j] == PDOS_A_OWN ? 1
             : (s->act[j] == PDOS_A_CLICK || s->act[j] == PDOS_A_MOVIE || s->act[j] == PDOS_A_BUTTON ||
                s->act[j] == PDOS_A_REGION || s->act[j] == PDOS_A_CANCEL || s->act[j] == PDOS_A_WND)
                 ? 3
             : s->act[j] == PDOS_A_CTRL ? 4                               /* extension D6f */
             : s->act[j] == PDOS_A_MENU ? 8                               /* at most: 4 letters, or 3 and Alt */
             : s->act[j] == PDOS_A_DCHOOSE ? 8               /* extension D6fS-b: a click and the reopening's 6 */
                                        : 2;
    }
    return n;
}

static void adapt_rows(void)
{
    int i;
    int j;
    int bad = 0;
    int covered = 0;
    int nv = (int)(sizeof g_advec / sizeof g_advec[0]);
    /* the table's bounds (C.12.1: at most PDOS_PEND_EVENTS events per host event and per step) */
    for (i = 0; i < pdos_adapt_nrows; i++) {
        const PdosAdaptRow *r = &pdos_adapt_rows[i];
        bad += r->nsteps > PDOS_PEND_STEPS || r->decision < PDOS_DEC_PASS || r->decision > PDOS_DEC_CHAR;   /* FB-134 */
        bad += r->decision == PDOS_DEC_CITY && (r->action & (PDOS_AA_LPRESS | PDOS_AA_RPRESS)) != 0u &&
               r->i5 != PDOS_I5_W;                                                         /* extension D7d */
        bad += r->decision == PDOS_DEC_STEPS ? r->nsteps == 0u : (r->nsteps != 1u || r->step[0].n != 0u);
        bad += r->decision == PDOS_DEC_PASS && (r->action & (PDOS_AA_LPRESS | PDOS_AA_RPRESS | PDOS_AA_ONBAR)) != 0u &&
               r->i5 != ((r->scene & (PDOS_AS_PLAY | PDOS_AS_AMENU | PDOS_AS_AMSG | PDOS_AS_ANONE)) != 0u ? PDOS_I5_A
                         : r->scene == PDOS_AS_REPORT_INFO ? PDOS_I5_P              /* extension D7b */
                                                                                                     : PDOS_I5_X) &&
               !(r->i5 == PDOS_I5_W && r->scene == PDOS_AS_PALACE);   /* extension D7j: the palace's class W */
        for (j = 0; j < r->nsteps; j++) {
            bad += r->step[j].n > PDOS_STEP_ACTS || a_step_events(&r->step[j]) > PDOS_PEND_EVENTS;
        }
        for (j = 0; j < i; j++) {
            bad += strcmp(pdos_adapt_rows[j].id, r->id) == 0;
        }
    }
    CHECK(pdos_adapt_nrows == 167 && bad == 0,
          "the adapter table: 167 rows (FB-134: I-play/pollution; D5b: 11 I-menu rows; D5c: 26 I-setup rows (D5cR: two out, two in); D5d: 4 I-text and 4 I-wait rows; D5e: 8 I-custom (D5eR: 7) and 4 I-wait rows; D5f: 4 I-wait rows; D6f: 18, I-menu's help, escape-row (O1) and 4 message-box rows, 4 I-menubar, 6 I-play and 2 I-pass rows; D7a: 4 I-report rows; D7b: 3 I-report/info rows; D7j: 7 I-palace rows; D7d: 4 I-city rows; D7l: 4 I-space rows; D6fS-b: 7 I-menubar and 2 I-play rows; D7f: 6 I-menu list rows; D7g: I-menu/advice; D7h: 7 I-pedia rows; D7g2: 5 I-wait note rows), unique ids, steps only for STEPS rows, at most %d steps of at most %d events, "
          "passed presses class X (frame 2's: class A; D7b: the INFO wait's class P; D7j: the palace's class W; D7d: the city screen's presses class W) (%d bad)", PDOS_PEND_STEPS, PDOS_PEND_EVENTS, bad);
    for (i = 0; i < nv; i++) {
        const AdVec *v = &g_advec[i];
        uint8_t f = (v->scene & AD_ASCENES) != 0u ? (uint8_t)PDOS_EVF_A : (uint8_t)PDOS_EVF_N;   /* extension D6f */
        int n;
        int ok;
        g_abar_next = strncmp(v->id, "I-setup/bar-", 12) == 0;   /* D5cR: the core's selection without a row */
        g_ahelp_next = strcmp(v->id, "I-menu/help") == 0;        /* D6f: dialog 145's Help button */
        g_aesc_next = strcmp(v->id, "I-menu/escape-row") == 0 ? 2 : -1;   /* D6f (O1): the box's Escape item */
        ad_setup(v->scene, v->core, v->bsel);
        if (v->kind == 'A') {
            (void)a_kd(0x12u, 0x38u, 0u, PDOS_EVF_WINDOWS);      /* D6f: the user's Alt, held by the core */
        }
        if (v->kind == 'K' || v->kind == 'A') {
            n = a_kd(v->vk, v->scan, v->ch, f);
        } else if (v->kind == 'C') {
            n = a_send(HOST_EV_CHAR, 0u, 0u, v->ch, 0, 0, 0u, f);
        } else if (v->kind == 'R') {
            n = a_send(HOST_EV_RBUTTONDOWN, 0u, 0u, 0u, v->x, v->y, 2u, f);
        } else if (v->kind == 'D') {
            (void)a_send(HOST_EV_LBUTTONDOWN, 0u, 0u, 0u, 120, ay(0), 1u, f);
            n = a_send(HOST_EV_LBUTTONUP, 0u, 0u, 0u, v->x, v->y, 0u, f);
        } else {
            n = a_send(HOST_EV_LBUTTONDOWN, 0u, 0u, 0u, v->x, v->y, 1u, f);
        }
        ok = a_row(v->id) && n == v->nout && g_apn == v->npend && (v->npend == 0 || g_apstarts == 1);
        if (v->kind == 'K' || v->kind == 'A') {
            (void)a_ku(v->vk, v->scan, f);
        } else if (v->kind == 'R') {
            (void)a_send(HOST_EV_RBUTTONUP, 0u, 0u, 0u, v->x, v->y, 0u, f);
        } else if (v->kind == 'L') {
            (void)a_send(HOST_EV_LBUTTONUP, 0u, 0u, 0u, v->x, v->y, 0u, f);
        }
        if (v->kind == 'A') {
            (void)a_ku(0x12u, 0x38u, PDOS_EVF_WINDOWS);
        }
        CHECK(ok && a_balanced(), "%s: %d events (%d expected), %d queued steps (%d), every posted press released, frame 0",
              v->id, n, v->nout, g_apn, v->npend);
        if (ok && v->npend > 0) {
            CHECK(g_aprow >= 0 && g_aprow < pdos_adapt_nrows && strcmp(pdos_adapt_rows[g_aprow].id, v->id) == 0,
                  "%s: the queue gets its row", v->id);
        }
    }
    for (i = 0; i < pdos_adapt_nrows; i++) {
        for (j = 0; j < nv; j++) {
            if (strcmp(g_advec[j].id, pdos_adapt_rows[i].id) == 0) {
                covered++;
                break;
            }
        }
    }
    CHECK(covered == pdos_adapt_nrows, "every row has its vector (%d of %d)", covered, pdos_adapt_nrows);
}

static void adapt_pairing(void)
{
    uint32_t d0;
    /* pass: the press, its repeats and release unchanged, frame 0; the DOS key */
    ad_setup(PDOS_AS_PAN, PDOS_AC_INTRO, -1);
    CHECK(a_kd(AK_X, PDOS_EVF_N) == 1 && a_ev(0, HOST_EV_KEYDOWN, 0x58u, 0x8078u, 0, 0) && g_aout[0].scan == 0x2Du &&
              g_anvkey == 1 && g_avkey[0] == PDOS_KEY_ANY,
          "pass: the key unchanged (frame 0); the view's DOS key (PDOS_KEY_ANY)");
    CHECK(a_kd(AK_X, PDOS_EVF_N) == 1 && pdos_adapt_actions() == 1u && g_anvkey == 1 && a_ku(0x58u, 0x2Du, PDOS_EVF_N) == 1 &&
              a_balanced(),
          "its repeat follows (no new action, no second DOS key); its release passed");
    /* consume */
    ad_setup(PDOS_AS_PAN, PDOS_AC_READY, -1);
    CHECK(a_kd(AK_X, PDOS_EVF_N) == 0 && g_anvkey == 1 && a_kd(AK_X, PDOS_EVF_N) == 0 && a_ku(0x58u, 0x2Du, PDOS_EVF_N) == 0 &&
              a_balanced(),
          "consume: press, repeat and release consumed; the view action done once");
    /* 1:1 */
    ad_setup(PDOS_AS_BOX, PDOS_AC_READY, 0);
    CHECK(a_kd(AK_SPACE, PDOS_EVF_N) == 1 && a_ev(0, HOST_EV_KEYDOWN, 0x0Du, 0x800Du, 0, 0) && g_aout[0].scan == 0x1Cu &&
              a_kd(AK_SPACE, PDOS_EVF_N) == 0 && a_ku(0x20u, 0x39u, PDOS_EVF_N) == 1 &&
              a_ev(0, HOST_EV_KEYUP, 0x0Du, 0u, 0, 0) && a_balanced(),
          "1:1: Space's press Return's press, its repeat consumed, its release Return's release");
    /* pairs */
    ad_setup(PDOS_AS_BOX, PDOS_AC_READY, 0);
    CHECK(a_kd(AK_E, PDOS_EVF_N) == 2 && a_ev(0, HOST_EV_KEYDOWN, 'E', 0x8045u, 0, 0) && g_aout[0].scan == 0x12u &&
              a_ev(1, HOST_EV_KEYUP, 'E', 0u, 0, 0) && a_kd(AK_E, PDOS_EVF_N) == 0 && a_ku(0x45u, 0x12u, PDOS_EVF_N) == 0 &&
              a_balanced(),
          "pairs: the hotkey e as core item 2's letter E, press and release; the user's repeat and release consumed");
    g_afirst[1] = 'E';
    d0 = pdos_diag_count(PDOS_DIAG_ADAPT);
    CHECK(a_kd(AK_E, PDOS_EVF_N) == 0 && pdos_diag_count(PDOS_DIAG_ADAPT) == d0 + 1u && a_ku(0x45u, 0x12u, PDOS_EVF_N) == 0,
          "the core's letter search from its selection would select item 1 first: consumed, PDOS_DIAG_ADAPT");
    g_afirst[1] = 'L';
    g_amenu_ok = 0;
    CHECK(a_kd(AK_E, PDOS_EVF_N) == 0 && pdos_diag_count(PDOS_DIAG_ADAPT) == d0 + 2u && a_ku(0x45u, 0x12u, PDOS_EVF_N) == 0 &&
              a_balanced(),
          "the core's MenuZ unreadable: consumed, PDOS_DIAG_ADAPT");
    /* a drag: the press consumed, the moves highlight, the release decides */
    ad_setup(PDOS_AS_BOX, PDOS_AC_READY, 0);
    CHECK(a_send(HOST_EV_LBUTTONDOWN, 0u, 0u, 0u, 120, ay(1), 1u, PDOS_EVF_N) == 0 && g_anvrow == 1 && g_avrow[0] == 1 &&
              a_send(HOST_EV_MOUSEMOVE, 0u, 0u, 0u, 120, ay(3), 1u, PDOS_EVF_N) == 0 && g_anvrow == 2 && g_avrow[1] == 3,
          "drag: the press and a move consumed; the view's row follows (1, 3)");
    CHECK(a_send(HOST_EV_LBUTTONUP, 0u, 0u, 0u, 120, ay(3), 0u, PDOS_EVF_N) == 3 &&
              a_ev(0, HOST_EV_MOUSEMOVE, 0u, 0u, 1000 + PDOS_I5_C, 0x204) && g_aout[0].buttons == 0u &&
              a_ev(1, HOST_EV_LBUTTONDOWN, 0u, 0u, 1000 + PDOS_I5_C, 0x204) && g_aout[1].buttons == 1u &&
              a_ev(2, HOST_EV_LBUTTONUP, 0u, 0u, 1000 + PDOS_I5_C, 0x204) && g_apn == 1 &&
              g_aps[0].pred == PDOS_PR_MZ_SEL && g_aps[0].arg == 3 && g_aps[0].act[0].kind == PDOS_A_RETURN && a_balanced(),
          "the release in row 3: a click on core item 3's control now (class C), Return queued for selection 3");
    ad_setup(PDOS_AS_BOX, PDOS_AC_READY, 0);
    g_abox.disabled = 0x4u;
    (void)a_send(HOST_EV_LBUTTONDOWN, 0u, 0u, 0u, 120, ay(2), 1u, PDOS_EVF_N);
    CHECK(g_anvrow == 0 && a_send(HOST_EV_LBUTTONUP, 0u, 0u, 0u, 120, ay(2), 0u, PDOS_EVF_N) == 0 &&
              a_row("I-title/release-outside") && a_balanced(),
          "a disabled row: no highlight; its release consumed as outside (R:1D05:01B7..01C5)");
    /* a passed click whose point has no target: consumed with its release */
    ad_setup(PDOS_AS_PAN, PDOS_AC_INTRO, -1);
    g_apoint_ok = 0;
    d0 = pdos_diag_count(PDOS_DIAG_ADAPT);
    CHECK(a_send(HOST_EV_LBUTTONDOWN, 0u, 0u, 0u, 5, 5, 1u, PDOS_EVF_N) == 0 && pdos_diag_count(PDOS_DIAG_ADAPT) == d0 + 1u &&
              g_anvkey == 0 && a_send(HOST_EV_LBUTTONUP, 0u, 0u, 0u, 5, 5, 0u, PDOS_EVF_N) == 0 && a_balanced(),
          "a click with no movie point: consumed with its release, no view action, PDOS_DIAG_ADAPT");
    /* steps with the user's own press first; no queue or a refusing one: the action consumed whole */
    ad_setup(PDOS_AS_PAN, PDOS_AC_INTRO, -1);
    CHECK(a_kd(AK_N, PDOS_EVF_N) == 1 && a_ev(0, HOST_EV_KEYDOWN, 0x4Eu, 0x806Eu, 0, 0) && g_apn == 1 &&
              g_aps[0].pred == PDOS_PR_MZ_READY && g_aps[0].arg == PDOS_MZ_TITLE && g_aps[0].n == 2u &&
              g_aps[0].act[0].kind == PDOS_A_LETTER && g_aps[0].act[0].arg == 0 && g_aps[0].act[1].kind == PDOS_A_RETURN &&
              g_anvkey == 1 && g_avkey[0] == 'n',
          "steps: n in the pan, the core in its intro: the key itself now, item 0's letter and Return queued for the "
          "ready title MenuZ; the DOS key n");
    CHECK(a_ku(0x4Eu, 0x31u, PDOS_EVF_N) == 1 && a_balanced(), "the user's own press passed: its release too");
    ad_setup(PDOS_AS_PAN, PDOS_AC_INTRO, -1);
    g_apaccept = 0;
    d0 = pdos_diag_count(PDOS_DIAG_PEND);
    CHECK(a_kd(AK_N, PDOS_EVF_N) == 0 && g_apstarts == 1 && pdos_diag_count(PDOS_DIAG_PEND) == d0 + 1u && g_anvkey == 0 &&
              a_ku(0x4Eu, 0x31u, PDOS_EVF_N) == 0 && a_balanced(),
          "a refusing queue: the action consumed whole (its own press too, no view action), PDOS_DIAG_PEND");
    ad_setup(PDOS_AS_PAN, PDOS_AC_INTRO, -1);
    pdos_adapt_set_pend(NULL);
    CHECK(a_kd(AK_N, PDOS_EVF_N) == 0 && pdos_diag_count(PDOS_DIAG_PEND) == d0 + 2u && a_ku(0x4Eu, 0x31u, PDOS_EVF_N) == 0,
          "no queue (D4c1 alone): the same");
    /* the bound: nothing partial */
    ad_setup(PDOS_AS_PAN, PDOS_AC_READY, -1);
    {
        HostEvent e;
        HostEvent o[4];
        memset(&e, 0, sizeof e);
        e.type = HOST_EV_KEYDOWN;
        e.vk = 0x4Cu;
        e.scan = 0x26u;
        e.ch = 0x806Cu;
        e.frame = PDOS_EVF_N;
        d0 = pdos_diag_count(PDOS_DIAG_PEND);
        CHECK(pdos_adapt_filter(&e, o, 3) == 0 && pdos_diag_count(PDOS_DIAG_PEND) == d0 + 1u,
              "a translation of 4 events with room for 3: nothing, PDOS_DIAG_PEND (C.12.1)");
        e.type = HOST_EV_KEYUP;
        CHECK(pdos_adapt_filter(&e, o, 3) == 0 && pdos_adapt_filter(&e, o, 0) == 0, "its release consumed; no room: nothing");
        e.type = HOST_EV_KEYDOWN;
        CHECK(pdos_adapt_filter(&e, o, 4) == 4, "with room for 4: the letter and Return");
    }
    /* Alt held (posted elsewhere): a letter is an Alt key, consumed by the box */
    ad_setup(PDOS_AS_BOX, PDOS_AC_READY, 0);
    CHECK(a_kd(0x12u, 0x38u, 0u, PDOS_EVF_WINDOWS) == 1 && a_kd(AK_E, PDOS_EVF_N) == 0 && a_row("I-title/escape-alt-right") &&
              a_ku(0x45u, 0x12u, PDOS_EVF_N) == 0 && a_ku(0x12u, 0x38u, PDOS_EVF_WINDOWS) == 1 && a_balanced(),
          "Alt+E in the box: an Alt key (R:1D05:03E3), consumed");
}

/* the note (C-11, C.13.4) and the pairing rule across frames (C.12.2) */
static void adapt_frames(void)
{
    uint32_t d0;
    ad_setup(PDOS_AS_NONE, PDOS_AC_WAIT, -1);
    CHECK(a_kd(0x41u, 0x1Eu, 0x8061u, PDOS_EVF_WINDOWS) == 1 && g_aout[0].frame == 0u && g_aout[0].vk == 0x41u &&
              g_aout[0].ch == 0x8061u && g_apcancels == 1,
          "the note: a frame-0 key press is a user action (the pending translation cancelled), the identity");
    CHECK(a_kd(0x41u, 0x1Eu, 0x8061u, PDOS_EVF_WINDOWS) == 1 && a_ku(0x41u, 0x1Eu, PDOS_EVF_WINDOWS) == 1 && g_apcancels == 1,
          "its repeat and release: no cancel");
    CHECK(a_send(HOST_EV_CHAR, 0u, 0u, 'q', 0, 0, 0u, PDOS_EVF_WINDOWS) == 1 && g_apcancels == 2, "a character: cancels");
    CHECK(a_send(HOST_EV_LBUTTONDOWN, 0u, 0u, 0u, 300, 200, 1u, PDOS_EVF_LAYER) == 1 && g_apcancels == 3 &&
              a_send(HOST_EV_MOUSEMOVE, 0u, 0u, 0u, 310, 210, 1u, PDOS_EVF_LAYER) == 1 &&
              a_send(HOST_EV_LBUTTONUP, 0u, 0u, 0u, 310, 210, 0u, PDOS_EVF_LAYER) == 1 && g_apcancels == 3,
          "a frame-3 left press cancels; its move and release do not; all the identity");
    CHECK(a_send(HOST_EV_RBUTTONDOWN, 0u, 0u, 0u, 3, 4, 2u, PDOS_EVF_RING) == 1 && g_apcancels == 4 &&
              a_send(HOST_EV_RBUTTONUP, 0u, 0u, 0u, 3, 4, 0u, PDOS_EVF_RING) == 1 && g_apcancels == 4,
          "a frame-4 (ring) press cancels, its release does not");
    CHECK(a_kd(AK_X, PDOS_EVF_N) == 1 && g_apcancels == 5 && a_kd(AK_X, PDOS_EVF_N) == 1 && g_apcancels == 5 &&
              a_ku(0x58u, 0x2Du, PDOS_EVF_N) == 1 && a_balanced(),
          "a frame-1 key press cancels (its repeat does not)");
    /* a press decided elsewhere, released on frame 1: the recorded point */
    ad_setup(PDOS_AS_NONE, PDOS_AC_WAIT, -1);
    (void)a_send(HOST_EV_LBUTTONDOWN, 0u, 0u, 0u, 300, 200, 1u, PDOS_EVF_WINDOWS);
    (void)a_send(HOST_EV_MOUSEMOVE, 0u, 0u, 0u, 310, 210, 1u, PDOS_EVF_WINDOWS);
    CHECK(a_send(HOST_EV_LBUTTONUP, 0u, 0u, 0u, 5, 5, 0u, PDOS_EVF_N) == 1 && a_ev(0, HOST_EV_LBUTTONUP, 0u, 0u, 310, 210) &&
              g_aout[0].frame == 0u && a_balanced(),
          "a frame-0 press released on frame 1 (a switch between): released at the last frame-0 point");
    (void)a_kd(0x41u, 0x1Eu, 0x8061u, PDOS_EVF_WINDOWS);
    CHECK(a_ku(0x41u, 0x1Eu, PDOS_EVF_N) == 1 && g_aout[0].type == HOST_EV_KEYUP && a_balanced(),
          "a frame-0 key press released on frame 1: the release passed");
    d0 = pdos_diag_count(PDOS_DIAG_PAIR);
    (void)a_send(HOST_EV_LBUTTONDOWN, 0u, 0u, 0u, 3, 4, 1u, PDOS_EVF_RING);
    CHECK(a_send(HOST_EV_LBUTTONUP, 0u, 0u, 0u, 5, 5, 0u, PDOS_EVF_N) == 0 && pdos_diag_count(PDOS_DIAG_PAIR) == d0 + 1u,
          "a ring press (no point) released on frame 1: consumed, PDOS_DIAG_PAIR (C.12.2's defensive rule)");
    CHECK(a_send(HOST_EV_LBUTTONUP, 0u, 0u, 0u, 5, 5, 0u, PDOS_EVF_N) == 0 && pdos_diag_count(PDOS_DIAG_PAIR) == d0 + 2u &&
              a_send(HOST_EV_LBUTTONUP, 0u, 0u, 0u, 5, 5, 0u, PDOS_EVF_WINDOWS) == 1,
          "an unseen release on frame 1: consumed, PDOS_DIAG_PAIR; on frame 0 the identity");
    /* a press decided here, its later parts on another frame (a switch or a focus loss between) */
    ad_setup(PDOS_AS_NONE, PDOS_AC_READY, -1);
    CHECK(a_send(HOST_EV_LBUTTONDOWN, 0u, 0u, 0u, 5, 5, 1u, PDOS_EVF_N) == 0 &&
              a_send(HOST_EV_MOUSEMOVE, 0u, 0u, 0u, 300, 200, 1u, PDOS_EVF_WINDOWS) == 0 &&
              a_send(HOST_EV_LBUTTONUP, 0u, 0u, 0u, 300, 200, 0u, PDOS_EVF_WINDOWS) == 0 && a_balanced(),
          "a frame-1 press consumed, its move and release on frame 0: routed by the note, consumed");
    ad_setup(PDOS_AS_PAN, PDOS_AC_READY, -1);
    CHECK(a_kd(AK_X, PDOS_EVF_N) == 0 && a_kd(AK_X, PDOS_EVF_WINDOWS) == 0 && a_ku(0x58u, 0x2Du, PDOS_EVF_WINDOWS) == 0 &&
              a_balanced(),
          "a consumed key's repeat and release on frame 0 (a focus loss's release too): consumed");
    ad_setup(PDOS_AS_BOX, PDOS_AC_READY, 0);
    CHECK(a_kd(AK_SPACE, PDOS_EVF_N) == 1 && a_ku(0x20u, 0x39u, PDOS_EVF_WINDOWS) == 1 &&
              a_ev(0, HOST_EV_KEYUP, 0x0Du, 0u, 0, 0) && a_balanced(),
          "Space as Return on frame 1, released on frame 0: Return's release");
    ad_setup(PDOS_AS_BOX, PDOS_AC_READY, 0);
    CHECK(a_send(HOST_EV_LBUTTONDOWN, 0u, 0u, 0u, 120, ay(1), 1u, PDOS_EVF_N) == 0 &&
              a_send(HOST_EV_MOUSEMOVE, 0u, 0u, 0u, 300, 300, 1u, PDOS_EVF_LAYER) == 0 &&
              a_send(HOST_EV_LBUTTONUP, 0u, 0u, 0u, 300, 300, 0u, PDOS_EVF_LAYER) == 0 && a_row("I-title/release-outside") &&
              g_apstarts == 0 && a_balanced(),
          "a box drag released on frame 3: outside every DOS row, consumed");
    ad_setup(PDOS_AS_PAN, PDOS_AC_INTRO, -1);
    CHECK(a_send(HOST_EV_LBUTTONDOWN, 0u, 0u, 0u, 5, 5, 1u, PDOS_EVF_N) == 2 &&
              a_send(HOST_EV_LBUTTONUP, 0u, 0u, 0u, 77, 88, 0u, PDOS_EVF_WINDOWS) == 1 &&
              a_ev(0, HOST_EV_LBUTTONUP, 0u, 0u, 77, 88) && a_balanced(),
          "a passed frame-1 click released on frame 0: the identity (its own point)");
    ad_setup(PDOS_AS_BOX, PDOS_AC_READY, 0);
    CHECK(a_send(HOST_EV_LBUTTONDOWN, 0u, 0u, 0u, 400, 300, 1u, PDOS_EVF_A) == 1 &&
              a_ev(0, HOST_EV_LBUTTONDOWN, 0u, 0u, 400, 300) && g_aout[0].frame == 0u && a_row("I-pass/press") &&
              a_send(HOST_EV_LBUTTONUP, 0u, 0u, 0u, 401, 301, 0u, PDOS_EVF_A) == 1 &&
              a_ev(0, HOST_EV_LBUTTONUP, 0u, 0u, 401, 301) && a_balanced(),
          "frame 2 (the A canvas, a virtual-screen point): passed as frame 0 (D6f: I-pass/press, the frame-2 scene's "
          "row, not the title box's)");
    CHECK(a_send(HOST_EV_QUIT, 0u, 0u, 0u, 0, 0, 0u, PDOS_EVF_N) == 1 && g_aout[0].type == HOST_EV_QUIT,
          "the close box (HOST_EV_QUIT): unchanged");
}

/* extension D5b (C.12.5, C.15.2): the re-skinned box's drag and release through the R hit geometry */
static void adapt_rmenu(void)
{
    int n;
    ad_setup(PDOS_AS_RMENU, PDOS_AC_READY, 0);
    (void)a_send(HOST_EV_LBUTTONDOWN, 0u, 0u, 0u, 120, ay(1), 1u, PDOS_EVF_N);
    (void)a_send(HOST_EV_MOUSEMOVE, 0u, 0u, 0u, 120, ay(2), 1u, PDOS_EVF_N);
    CHECK(a_row("I-menu/press") && g_anrview == 2 && g_arview[0] == 1 && g_arview[1] == 2 && g_arview_hwnd == 0x136u &&
              g_anvrow == 0,
          "I-menu: the press and a move highlight the box's own rows 1 and 2 (the box's window; not the title's view)");
    g_ardis_row = 3;
    (void)a_send(HOST_EV_MOUSEMOVE, 0u, 0u, 0u, 120, ay(3), 1u, PDOS_EVF_N);
    n = a_send(HOST_EV_LBUTTONUP, 0u, 0u, 0u, 120, ay(3), 0u, PDOS_EVF_N);
    CHECK(g_anrview == 2 && n == 0 && a_row("I-menu/release-outside") && g_apn == 0,
          "I-menu: a disabled row keeps the highlight; its release is outside the rows (consumed)");
    ad_setup(PDOS_AS_RMENU, PDOS_AC_READY, 0);
    g_aritem_none_row = 3;
    (void)a_send(HOST_EV_LBUTTONDOWN, 0u, 0u, 0u, 120, ay(3), 1u, PDOS_EVF_N);
    n = a_send(HOST_EV_LBUTTONUP, 0u, 0u, 0u, 120, ay(3), 0u, PDOS_EVF_N);
    CHECK(n == 0 && a_row("I-menu/release-outside") && g_apn == 0 && a_balanced(),
          "I-menu: the release on a row without a core item is consumed (the re-skin adds no Go Back or Cancel row "
          "since the user's rule of 2026-10-16)");
    ad_setup(PDOS_AS_RMENU, PDOS_AC_WAIT, 0);
    (void)a_send(HOST_EV_LBUTTONDOWN, 0u, 0u, 0u, 120, ay(2), 1u, PDOS_EVF_N);
    n = a_send(HOST_EV_LBUTTONUP, 0u, 0u, 0u, 120, ay(2), 0u, PDOS_EVF_N);
    CHECK(n == 0 && a_row("I-menu/release-outside") && g_apn == 0,
          "I-menu: a row's release while the box's MenuZ is not ready is consumed");
}

/* the click (move, press, release) at the synthetic MenuZ's item k control 0x201 + k, from out[i] */
static int a_item_click(int i, int k)
{
    return a_ev(i, HOST_EV_MOUSEMOVE, 0u, 0u, 1000 + PDOS_I5_C, 0x201 + k) &&
           a_ev(i + 1, HOST_EV_LBUTTONDOWN, 0u, 0u, 1000 + PDOS_I5_C, 0x201 + k) &&
           a_ev(i + 2, HOST_EV_LBUTTONUP, 0u, 0u, 1000 + PDOS_I5_C, 0x201 + k);
}

/* extension D5c (C.12.7): the setup page's moves and its own row; D5cR: the bar's own moves and choice while the
 * core's selection is the tribe page's Custom., no Go Back row */
static void adapt_setup(void)
{
    int n;
    /* T4: Down on the difficulty page moves the page's own row */
    ad_setup(PDOS_AS_SETUP0, PDOS_AC_INTRO, 1);
    n = a_kd(AK_DOWN, PDOS_EVF_N);
    CHECK(n == 0 && a_row("I-setup/up-down/t4") && g_ansvrow == 1 && g_asvrow[0] == 2 && g_anvrow == 0,
          "I-setup T4: Down consumed, the page's own row 2 (not the title's view)");
    (void)a_ku(0x28u, 0x150u, PDOS_EVF_N);
    /* the tribe page (rows: items 1..4; the core's Custom., item 0, without a row) with the core ready on a row */
    ad_setup(PDOS_AS_SETUP2, PDOS_AC_READY, 1);
    n = a_kd(AK_DOWN, PDOS_EVF_N);
    CHECK(n == 1 && a_row("I-setup/up-down/core-ready"), "I-setup tribe: Down from item 2 to item 3 passes");
    (void)a_ku(0x28u, 0x150u, PDOS_EVF_N);
    ad_setup(PDOS_AS_SETUP2, PDOS_AC_READY, 3);
    n = a_kd(AK_DOWN, PDOS_EVF_N);
    CHECK(n == 0 && a_row("I-setup/edge"), "I-setup tribe: Down from the last row is an edge (consumed; D5cR: no row "
                                           "below)");
    (void)a_ku(0x28u, 0x150u, PDOS_EVF_N);
    ad_setup(PDOS_AS_SETUP2, PDOS_AC_READY, 0);
    n = a_kd(AK_UP, PDOS_EVF_N);
    CHECK(n == 0 && a_row("I-setup/edge"), "I-setup tribe: Up from the first row (the core would wrap to Custom.)");
    (void)a_ku(0x26u, 0x148u, PDOS_EVF_N);
    ad_setup(PDOS_AS_SETUP2, PDOS_AC_READY, 1);
    n = a_kd(AK_UP, PDOS_EVF_N);
    CHECK(n == 1 && a_row("I-setup/up-down/core-ready"), "I-setup tribe: Up from item 2 to item 1 passes");
    (void)a_ku(0x26u, 0x148u, PDOS_EVF_N);
    ad_setup(PDOS_AS_SETUP2, PDOS_AC_READY, 1);
    n = a_kd(AK_RET, PDOS_EVF_N);
    CHECK(n == 1 && a_row("I-setup/return/core-ready"), "I-setup tribe: Return on the core's own row passes");
    (void)a_ku(0x0Du, 0x1Cu, PDOS_EVF_N);
    /* D5cR: the core's selection is Custom. (no row; bar_off): the bar is the box's own */
    g_abar_next = 1;
    ad_setup(PDOS_AS_SETUP2, PDOS_AC_READY, 0);
    n = a_kd(AK_DOWN, PDOS_EVF_N);
    CHECK(n == 3 && a_row("I-setup/bar-move/core-ready") && a_item_click(0, 2) && g_apn == 0,
          "I-setup tribe, the core on Custom.: Down from row 0 clicks row 1's item 2 (selects, no choice)");
    (void)a_ku(0x28u, 0x150u, PDOS_EVF_N);
    CHECK(a_balanced(), "its release consumed, the click's press released");
    g_abar_next = 1;
    ad_setup(PDOS_AS_SETUP2, PDOS_AC_READY, 0);
    n = a_kd(AK_UP, PDOS_EVF_N);
    CHECK(n == 0 && a_row("I-setup/edge"), "the core on Custom.: Up from row 0 is an edge (never Custom.)");
    (void)a_ku(0x26u, 0x148u, PDOS_EVF_N);
    g_abar_next = 1;
    ad_setup(PDOS_AS_SETUP2, PDOS_AC_READY, 3);
    n = a_kd(AK_DOWN, PDOS_EVF_N);
    CHECK(n == 0 && a_row("I-setup/edge"), "the core on Custom.: Down from the last row is an edge");
    (void)a_ku(0x28u, 0x150u, PDOS_EVF_N);
    g_abar_next = 1;
    ad_setup(PDOS_AS_SETUP2, PDOS_AC_READY, 2);
    n = a_kd(AK_RET, PDOS_EVF_N);
    CHECK(n == 3 && a_row("I-setup/bar-choose/core-ready") && a_item_click(0, 3) && g_apn == 1 &&
              g_aps[0].pred == PDOS_PR_MZ_SEL && g_aps[0].arg == 3,
          "the core on Custom.: Return on row 2 clicks item 3, then Return once the core's selection is 3 (never "
          "the core's Custom.)");
    (void)a_ku(0x0Du, 0x1Cu, PDOS_EVF_N);
    g_abar_next = 1;
    ad_setup(PDOS_AS_SETUP2, PDOS_AC_READY, 1);
    n = a_kd(AK_SPACE, PDOS_EVF_N);
    CHECK(n == 3 && a_row("I-setup/bar-choose/core-ready") && a_item_click(0, 2) && g_apn == 1,
          "the core on Custom.: Space on row 1 clicks item 2, then Return");
    (void)a_ku(0x20u, 0x39u, PDOS_EVF_N);
    g_abar_next = 1;
    ad_setup(PDOS_AS_SETUP2, PDOS_AC_READY, 1);
    n = a_kd(AK_ESC, PDOS_EVF_N);
    CHECK(n == 3 && a_row("I-setup/escape-tribe") && a_item_click(0, 0) && g_apn == 1 && g_aps[0].arg == 0,
          "Escape on the tribe page: the core's Custom. (item 0), the only key form for it (D5cR, as DOS)");
    (void)a_ku(0x1Bu, 0x01u, PDOS_EVF_N);
    g_abar_next = 1;
    ad_setup(PDOS_AS_SETUP2, PDOS_AC_READY, 0);
    n = a_kd(AK_E, PDOS_EVF_N);
    CHECK(n == 3 && a_row("I-setup/hotkey/core-ready") && a_item_click(0, 3),
          "the core on Custom.: a hotkey (row 2's E) clicks item 3 (selects)");
    (void)a_ku(0x45u, 0x12u, PDOS_EVF_N);
    /* D5cR: where D5c's Go Back row was (below the last row): outside the box */
    ad_setup(PDOS_AS_SETUP1, PDOS_AC_READY, 0);
    (void)a_send(HOST_EV_LBUTTONDOWN, 0u, 0u, 0u, 120, ay(0), 1u, PDOS_EVF_N);
    n = a_send(HOST_EV_LBUTTONUP, 0u, 0u, 0u, 120, ay(4), 0u, PDOS_EVF_N);
    CHECK(n == 0 && a_row("I-setup/release-other") && g_apn == 0 && a_balanced(),
          "D5cR: a release below the competition page's rows is outside the box (asked again; no Go Back button)");
    ad_setup(PDOS_AS_SETUP2, PDOS_AC_READY, 0);
    (void)a_send(HOST_EV_LBUTTONDOWN, 0u, 0u, 0u, 120, ay(0), 1u, PDOS_EVF_N);
    n = a_send(HOST_EV_LBUTTONUP, 0u, 0u, 0u, 120, ay(4), 0u, PDOS_EVF_N);
    CHECK(n == 3 && a_row("I-setup/outside-tribe/core-ready") && a_item_click(0, 0) && g_apn == 1 && a_balanced(),
          "D5cR: a release below the tribe rows (where D5c's Custom. row was) is outside: the core's Custom.");
    /* the drag's highlight follows the page's own row (D5cR: every row an item, none disabled) */
    ad_setup(PDOS_AS_SETUP0, PDOS_AC_WAIT, 0);
    (void)a_send(HOST_EV_LBUTTONDOWN, 0u, 0u, 0u, 120, ay(0), 1u, PDOS_EVF_N);
    (void)a_send(HOST_EV_MOUSEMOVE, 0u, 0u, 0u, 120, ay(2), 1u, PDOS_EVF_N);
    CHECK(g_ansvrow >= 1 && g_asvrow[g_ansvrow - 1 < 8 ? g_ansvrow - 1 : 7] == 2, "I-setup: the drag highlights row 2");
    (void)a_send(HOST_EV_MOUSEMOVE, 0u, 0u, 0u, 120, ay(3), 1u, PDOS_EVF_N);
    CHECK(g_asvrow[g_ansvrow - 1 < 8 ? g_ansvrow - 1 : 7] == 3, "and row 3 (no disabled row since D5cR)");
    n = a_send(HOST_EV_LBUTTONUP, 0u, 0u, 0u, 120, ay(3), 0u, PDOS_EVF_N);
    CHECK(n == 0 && a_row("I-setup/release/core-wait") && g_apn == 1 && a_balanced(),
          "its release there chooses level 3 once the core's setup MenuZ is ready");
}

/* extension D5K: OK's click from out[i], and its press released off it */
static int a_ok_click(int i)
{
    return a_ev(i, HOST_EV_MOUSEMOVE, 0u, 0u, 1000 + PDOS_I5_C, 0x165) &&
           a_ev(i + 1, HOST_EV_LBUTTONDOWN, 0u, 0u, 1000 + PDOS_I5_C, 0x165) &&
           a_ev(i + 2, HOST_EV_LBUTTONUP, 0u, 0u, 1000 + PDOS_I5_C, 0x165);
}

static int a_ok_off(int i)
{
    return a_ev(i, HOST_EV_MOUSEMOVE, 0u, 0u, 1000 + PDOS_I5_C, 0x165) &&
           a_ev(i + 1, HOST_EV_LBUTTONDOWN, 0u, 0u, 1000 + PDOS_I5_C, 0x165) &&
           a_ev(i + 2, HOST_EV_MOUSEMOVE, 0u, 0u, 999, 0x165) && g_aout[i + 2].buttons == 1u &&
           a_ev(i + 3, HOST_EV_LBUTTONUP, 0u, 0u, 999, 0x165);
}

/* extension D5K (the user's D5-6 report of 2026-10-16): the core's setup MenuZ without the keyboard focus (after the
 * Windows-only Go Back to the difficulty page, 1220:07FC): the keys' mouse form on the N canvas; unchanged with the
 * focus, in T4, on an edge, on the title box and on frame 0 (I2) */
static void adapt_unfocused(void)
{
    int n;
    HostEvent o[PDOS_PEND_EVENTS];
    ad_setup(PDOS_AS_SETUP0, PDOS_AC_READY, 1);
    g_aunfocus = 1;
    n = a_kd(AK_DOWN, PDOS_EVF_N);
    CHECK(n == 7 && a_row("I-setup/up-down/core-ready") && a_item_click(0, 2) && a_ok_off(3) && g_apn == 0,
          "D5K: Down without the focus clicks item 2 (the core's move), then presses OK and releases off it");
    n = a_kd(AK_DOWN, PDOS_EVF_N);
    CHECK(n == 0, "D5K: its repeat is consumed (a complete click was posted)");
    n = a_ku(0x28u, 0x150u, PDOS_EVF_N);
    CHECK(n == 0 && a_balanced(), "D5K: its release is consumed; every posted press released");
    ad_setup(PDOS_AS_SETUP1, PDOS_AC_READY, 2);
    g_aunfocus = 1;
    n = a_kd(AK_UP, PDOS_EVF_N);
    CHECK(n == 7 && a_item_click(0, 1) && a_ok_off(3), "D5K: Up on the competition page clicks item 1, then OK off");
    (void)a_ku(0x26u, 0x148u, PDOS_EVF_N);
    ad_setup(PDOS_AS_SETUP0, PDOS_AC_READY, 1);
    g_aunfocus = 1;
    n = a_kd(AK_RET, PDOS_EVF_N);
    CHECK(n == 3 && a_row("I-setup/return/core-ready") && a_ok_click(0),
          "D5K: Return without the focus clicks OK (Return's WM_COMMAND 65h, 1220:13BC)");
    n = a_ku(0x0Du, 0x1Cu, PDOS_EVF_N);
    CHECK(n == 0 && a_balanced(), "D5K: Return's release is consumed");
    ad_setup(PDOS_AS_SETUP2, PDOS_AC_READY, 1);
    g_aunfocus = 1;
    n = a_kd(AK_SPACE, PDOS_EVF_N);
    CHECK(n == 3 && a_row("I-setup/space/core-ready") && a_ok_click(0), "D5K: Space (Return) without the focus clicks OK");
    n = a_ku(0x20u, 0x39u, PDOS_EVF_N);
    CHECK(n == 0 && a_balanced(), "D5K: Space's release is consumed (no mapped Return release)");
    ad_setup(PDOS_AS_SETUP0, PDOS_AC_READY, 2);
    g_aunfocus = 1;
    n = a_kd(AK_ESC, PDOS_EVF_N);
    CHECK(n == 6 && a_row("I-setup/escape-difficulty") && a_item_click(0, 0) && a_ok_click(3) && g_apn == 0,
          "D5K: Escape on the difficulty page (C, Return) without the focus: item 0's click, then OK's click");
    (void)a_ku(0x1Bu, 0x01u, PDOS_EVF_N);
    CHECK(a_balanced(), "D5K: Escape's posted clicks are complete");
    ad_setup(PDOS_AS_SETUP0, PDOS_AC_READY, 0);
    g_aunfocus = 1;
    (void)a_send(HOST_EV_LBUTTONDOWN, 0u, 0u, 0u, 120, ay(2), 1u, PDOS_EVF_N);
    n = a_send(HOST_EV_LBUTTONUP, 0u, 0u, 0u, 120, ay(2), 0u, PDOS_EVF_N);
    CHECK(n == 3 && a_row("I-setup/release/core-ready") && a_item_click(0, 2) && g_apn == 1 &&
              g_aps[0].pred == PDOS_PR_MZ_SEL && g_aps[0].arg == 2 && a_balanced(),
          "D5K: a release in row 2 without the focus clicks item 2 and queues Return for selection 2");
    n = pdos_adapt_resolve(&g_aps[0], o, PDOS_PEND_EVENTS);
    CHECK(n == 3 && o[0].type == HOST_EV_MOUSEMOVE && o[1].type == HOST_EV_LBUTTONDOWN &&
              o[2].type == HOST_EV_LBUTTONUP && o[1].x == 1000 + PDOS_I5_C && o[1].y == 0x165 && o[2].x == o[1].x &&
              o[2].y == o[1].y,
          "D5K: the queued Return released without the focus is OK's click");
    g_aunfocus = 0;
    n = pdos_adapt_resolve(&g_aps[0], o, PDOS_PEND_EVENTS);
    CHECK(n == 2 && o[0].type == HOST_EV_KEYDOWN && o[0].vk == 0x0Du && o[1].type == HOST_EV_KEYUP,
          "D5K: with the focus back it is Return again");
    ad_setup(PDOS_AS_SETUP0, PDOS_AC_READY, 1);
    n = a_kd(AK_DOWN, PDOS_EVF_N);
    CHECK(n == 1 && g_aout[0].type == HOST_EV_KEYDOWN && g_aout[0].vk == 0x28u,
          "D5K: with the focus Down passes as before");
    (void)a_ku(0x28u, 0x150u, PDOS_EVF_N);
    CHECK(a_balanced(), "D5K: and its release passes");
    ad_setup(PDOS_AS_SETUP0, PDOS_AC_INTRO, 1);
    g_aunfocus = 1;
    n = a_kd(AK_DOWN, PDOS_EVF_N);
    CHECK(n == 0 && a_row("I-setup/up-down/t4"), "D5K: T4 (the core in its Birth): Down only moves the page's row");
    (void)a_ku(0x28u, 0x150u, PDOS_EVF_N);
    ad_setup(PDOS_AS_SETUP0, PDOS_AC_READY, 0);
    g_aunfocus = 1;
    n = a_kd(AK_UP, PDOS_EVF_N);
    CHECK(n == 0 && a_row("I-setup/edge"), "D5K: an edge is consumed as before");
    (void)a_ku(0x26u, 0x148u, PDOS_EVF_N);
    ad_setup(PDOS_AS_BOX, PDOS_AC_READY, 1);
    g_aunfocus = 1;
    n = a_kd(AK_DOWN, PDOS_EVF_N);
    CHECK(n == 1 && g_aout[0].type == HOST_EV_KEYDOWN && a_row("I-title/up-down/core-title"),
          "D5K: the title box's keys are no setup page's (passed as before)");
    (void)a_ku(0x28u, 0x150u, PDOS_EVF_N);
    ad_setup(PDOS_AS_SETUP0, PDOS_AC_READY, 1);
    g_aunfocus = 1;
    n = a_kd(AK_DOWN, PDOS_EVF_WINDOWS);
    CHECK(n == 1 && g_aout[0].type == HOST_EV_KEYDOWN && g_aout[0].vk == 0x28u && g_aout[0].frame == 0u,
          "D5K: a frame-0 key (the Windows profile) is the identity whatever the focus (I2)");
    n = a_ku(0x28u, 0x150u, PDOS_EVF_WINDOWS);
    CHECK(n == 1 && a_balanced(), "D5K: and its release");
    g_aunfocus = 0;
}

/* extension D5d: the name pages (I-text) and dialog 151 (I-wait) */
static void adapt_text_wait(void)
{
    int n;
    static const struct {
        uint16_t vk, scan, ch;
        const char *id;
    } keys[] = {{AK_LEFT, "I-text/edit/core-ready"}, {0x27u, 0x14Du, 0u, "I-text/edit/core-ready"},
                {AK_DEL, "I-text/edit/core-ready"}, {AK_BACK, "I-text/edit/core-ready"},
                {AK_RET, "I-text/edit/core-ready"}, {AK_ESC, "I-text/edit/core-ready"},
                {AK_E, "I-text/edit/core-ready"}, {AK_SPACE, "I-text/edit/core-ready"},
                {AK_DOWN, "I-text/other"}, {0x24u, 0x147u, 0u, "I-text/other"}, {0x09u, 0x0Fu, 0x8009u, "I-text/other"},
                {0x70u, 0x3Bu, 0u, "I-text/other"}};
    size_t i;
    /* Ins: Space (its character) and Left, now */
    ad_setup(PDOS_AS_TEXT, PDOS_AC_READY, -1);
    n = a_kd(AK_INS, PDOS_EVF_N);
    CHECK(n == 4 && a_row("I-text/ins/core-ready") && a_ev(0, HOST_EV_KEYDOWN, 0x20u, 0x8020u, 0, 0) &&
              a_ev(1, HOST_EV_KEYUP, 0x20u, 0u, 0, 0) && a_ev(2, HOST_EV_KEYDOWN, 0x25u, 0u, 0, 0) &&
              a_ev(3, HOST_EV_KEYUP, 0x25u, 0u, 0, 0) && g_aout[0].scan == 0x39u && g_aout[2].scan == 0x14Bu,
          "I-text: Ins posts Space (with its character) and Left (O23:0599..05D2)");
    (void)a_ku(0x2Du, 0x152u, PDOS_EVF_N);
    CHECK(a_balanced(), "its release consumed, every posted key released");
    /* the editing keys pass unchanged, the others are consumed */
    for (i = 0; i < sizeof keys / sizeof keys[0]; i++) {
        int want = strcmp(keys[i].id, "I-text/other") != 0;
        ad_setup(PDOS_AS_TEXT, PDOS_AC_READY, -1);
        n = a_kd(keys[i].vk, keys[i].scan, keys[i].ch, PDOS_EVF_N);
        CHECK(n == want && a_row(keys[i].id) && (!want || a_ev(0, HOST_EV_KEYDOWN, keys[i].vk, keys[i].ch, 0, 0)),
              "I-text: key %02Xh: %s (%d events)", (unsigned)keys[i].vk, keys[i].id, n);
        (void)a_ku(keys[i].vk, keys[i].scan, PDOS_EVF_N);
        CHECK(a_balanced(), "I-text: key %02Xh released", (unsigned)keys[i].vk);
    }
    /* the core's EDIT not ready (its text page returned, or no focus): every key consumed */
    ad_setup(PDOS_AS_TEXT, PDOS_AC_WAIT, -1);
    n = a_kd(AK_X, PDOS_EVF_N);
    CHECK(n == 0 && a_row("I-text/other"), "I-text: a printable key while the core's EDIT is not ready: consumed");
    (void)a_ku(0x58u, 0x2Du, PDOS_EVF_N);
    ad_setup(PDOS_AS_TEXT, PDOS_AC_WAIT, -1);
    n = a_send(HOST_EV_LBUTTONDOWN, 0u, 0u, 0u, 200, 110, 1u, PDOS_EVF_N);
    CHECK(n == 0 && a_row("I-text/other"), "I-text: a press while it is not ready: consumed");
    (void)a_send(HOST_EV_LBUTTONUP, 0u, 0u, 0u, 200, 110, 0u, PDOS_EVF_N);
    /* a press accepts the field: Return, its release consumed */
    ad_setup(PDOS_AS_TEXT, PDOS_AC_READY, -1);
    n = a_send(HOST_EV_LBUTTONDOWN, 0u, 0u, 0u, 200, 110, 1u, PDOS_EVF_N);
    CHECK(n == 2 && a_row("I-text/press/core-ready") && a_ev(0, HOST_EV_KEYDOWN, 0x0Du, 0x800Du, 0, 0) &&
              a_ev(1, HOST_EV_KEYUP, 0x0Du, 0u, 0, 0),
          "I-text: a left press posts Return (O23:04B2)");
    n = a_send(HOST_EV_LBUTTONUP, 0u, 0u, 0u, 200, 110, 0u, PDOS_EVF_N);
    CHECK(n == 0 && a_balanced(), "its release consumed");
    /* dialog 151: a press in class X at its window (I5: x 1000 + class, y the window) */
    ad_setup(PDOS_AS_WAIT, PDOS_AC_READY, -1);
    n = a_send(HOST_EV_LBUTTONDOWN, 0u, 0u, 0u, 10, 10, 1u, PDOS_EVF_N);
    CHECK(n == 2 && a_row("I-wait/press") && a_ev(0, HOST_EV_MOUSEMOVE, 0u, 0u, 1000 + PDOS_I5_X, 0x151) &&
              a_ev(1, HOST_EV_LBUTTONDOWN, 0u, 0u, 1000 + PDOS_I5_X, 0x151),
          "I-wait: the press passed at dialog 151's window (class X)");
    n = a_send(HOST_EV_LBUTTONUP, 0u, 0u, 0u, 10, 10, 0u, PDOS_EVF_N);
    CHECK(n == 1 && g_aout[0].type == HOST_EV_LBUTTONUP && a_balanced(), "its release passed too");
    ad_setup(PDOS_AS_WAIT, PDOS_AC_READY, -1);
    g_asc.x_hwnd = 0u;
    n = a_send(HOST_EV_LBUTTONDOWN, 0u, 0u, 0u, 10, 10, 1u, PDOS_EVF_N);
    CHECK(n == 2 && a_ev(1, HOST_EV_LBUTTONDOWN, 0u, 0u, 1000 + PDOS_I5_X, 0x148),
          "I-wait without dialog 151's window: the movie's (the scene's fallback)");
    (void)a_send(HOST_EV_LBUTTONUP, 0u, 0u, 0u, 10, 10, 0u, PDOS_EVF_N);
    ad_setup(PDOS_AS_WAIT, PDOS_AC_WAIT, -1);
    n = a_kd(AK_RET, PDOS_EVF_N);
    CHECK(n == 1 && a_row("I-wait/key") && a_ev(0, HOST_EV_KEYDOWN, 0x0Du, 0x800Du, 0, 0),
          "I-wait: a key passed whatever the core's state (R:1459:0918)");
    (void)a_ku(0x0Du, 0x1Cu, PDOS_EVF_N);
    CHECK(a_balanced(), "I-wait: its release passed");
}

/* extension D5e: a click's three events at dialog 143's control id (I5 class C: x 1000 + class, y 1000h + id) */
static int a_click_at(int i, uint16_t id)
{
    int y = 0x1000 + id;
    return a_ev(i, HOST_EV_MOUSEMOVE, 0u, 0u, 1000 + PDOS_I5_C, y) &&
           a_ev(i + 1, HOST_EV_LBUTTONDOWN, 0u, 0u, 1000 + PDOS_I5_C, y) &&
           a_ev(i + 2, HOST_EV_LBUTTONUP, 0u, 0u, 1000 + PDOS_I5_C, y);
}

/* extension D5e: Customize World (I-custom) and its help screen (I-wait) */
static void adapt_custom(void)
{
    int n;
    /* a choice on question 1: the Region of group 1 item k (0x323 + 4 + k), then the view's next question */
    ad_setup(PDOS_AS_CUSTOM, PDOS_AC_READY, 2);
    n = a_kd(AK_SPACE, PDOS_EVF_N);
    CHECK(n == 3 && a_row("I-custom/choose/core-ready") && a_click_at(0, 0x323u + 6u) && g_ancnext == 1,
          "I-custom: Space on item 2 of question 1 clicks Region 0x329 and asks the next question");
    (void)a_ku(0x20u, 0x39u, PDOS_EVF_N);
    CHECK(a_balanced(), "its release consumed, every posted press released");
    ad_setup(PDOS_AS_CUSTOM, PDOS_AC_READY, 0);
    (void)a_send(HOST_EV_LBUTTONDOWN, 0u, 0u, 0u, 120, ay(0), 1u, PDOS_EVF_N);
    CHECK(a_row("I-custom/press") && g_an == 0, "I-custom: a left press is a drag (consumed)");
    n = a_send(HOST_EV_LBUTTONUP, 0u, 0u, 0u, 120, ay(1), 0u, PDOS_EVF_N);
    CHECK(n == 3 && a_row("I-custom/choose/core-ready") && a_click_at(0, 0x323u + 5u) && g_ancnext == 1 &&
              a_balanced(),
          "its release in item 1's row clicks Region 0x328 and asks the next question");
    /* the fourth question: the click, then Return (OK) */
    ad_setup(PDOS_AS_CUSTOM3, PDOS_AC_READY, 1);
    n = a_kd(AK_RET, PDOS_EVF_N);
    CHECK(n == 5 && a_row("I-custom/choose-last/core-ready") && a_click_at(0, 0x323u + 13u) &&
              a_ev(3, HOST_EV_KEYDOWN, 0x0Du, 0x800Du, 0, 0) && a_ev(4, HOST_EV_KEYUP, 0x0Du, 0u, 0, 0) &&
              g_ancnext == 1,
          "I-custom: Return on the fourth question clicks Region 0x330, then Return (the core's OK)");
    (void)a_ku(0x0Du, 0x1Cu, PDOS_EVF_N);
    CHECK(a_balanced(), "its release consumed");
    /* Up, Down and a hotkey select without the next question; the edges are consumed */
    ad_setup(PDOS_AS_CUSTOM, PDOS_AC_READY, 1);
    n = a_kd(AK_DOWN, PDOS_EVF_N);
    CHECK(n == 3 && a_row("I-custom/select/core-ready") && a_click_at(0, 0x323u + 6u) && g_ancnext == 0,
          "I-custom: Down from item 1 clicks item 2's Region; the question stays");
    (void)a_ku(0x28u, 0x150u, PDOS_EVF_N);
    ad_setup(PDOS_AS_CUSTOM, PDOS_AC_READY, 2);
    n = a_kd(AK_DOWN, PDOS_EVF_N);
    CHECK(n == 0 && a_row("I-custom/other"), "I-custom: Down on the last item: consumed (D5eR: no row below)");
    (void)a_ku(0x28u, 0x150u, PDOS_EVF_N);
    ad_setup(PDOS_AS_CUSTOM, PDOS_AC_READY, 0);
    n = a_kd(AK_UP, PDOS_EVF_N);
    CHECK(n == 0 && a_row("I-custom/other"), "I-custom: Up on the first item: consumed (no wrap)");
    (void)a_ku(0x26u, 0x148u, PDOS_EVF_N);
    ad_setup(PDOS_AS_CUSTOM, PDOS_AC_READY, 0);
    n = a_kd(AK_L, PDOS_EVF_N);
    CHECK(n == 3 && a_row("I-custom/select/core-ready") && a_click_at(0, 0x323u + 5u) && g_ancnext == 0,
          "I-custom: the hotkey L selects item 1 (Region 0x328), not chosen");
    (void)a_ku(0x4Cu, 0x26u, PDOS_EVF_N);
    ad_setup(PDOS_AS_CUSTOM, PDOS_AC_READY, 0);
    n = a_kd(AK_C, PDOS_EVF_N);
    CHECK(n == 0 && a_row("I-custom/other"), "I-custom: a letter without an item (C): consumed (D5eR: no Cancel row)");
    (void)a_ku(0x43u, 0x2Eu, PDOS_EVF_N);
    /* help: the right button or Alt+H clicks the question's help region 0x326 + 4q */
    ad_setup(PDOS_AS_CUSTOM, PDOS_AC_READY, 1);
    n = a_send(HOST_EV_RBUTTONDOWN, 0u, 0u, 0u, 120, 164, 2u, PDOS_EVF_N);
    CHECK(n == 3 && a_row("I-custom/help/core-ready") && a_click_at(0, 0x326u + 4u) && g_ancnext == 0,
          "I-custom: the right button clicks question 1's help region 0x32A");
    n = a_send(HOST_EV_RBUTTONUP, 0u, 0u, 0u, 120, 164, 0u, PDOS_EVF_N);
    CHECK(n == 0 && a_balanced(), "its release consumed");
    ad_setup(PDOS_AS_CUSTOM3, PDOS_AC_READY, 1);
    (void)a_kd(0x12u, 0x38u, 0u, PDOS_EVF_N);
    n = a_kd(0x48u, 0x23u, 0u, PDOS_EVF_N);
    CHECK(n == 3 && a_row("I-custom/help/core-ready") && a_click_at(0, 0x326u + 12u),
          "I-custom: Alt+H clicks the fourth question's help region 0x332");
    (void)a_ku(0x48u, 0x23u, PDOS_EVF_N);
    (void)a_ku(0x12u, 0x38u, PDOS_EVF_N);
    CHECK(a_balanced(), "Alt and H released");
    ad_setup(PDOS_AS_CUSTOM, PDOS_AC_READY, 1);
    (void)a_kd(0x12u, 0x38u, 0u, PDOS_EVF_N);
    n = a_kd(0x56u, 0x2Fu, 0u, PDOS_EVF_N);
    CHECK(n == 0 && a_row("I-custom/other"), "I-custom: another Alt key (Alt+V): consumed");
    (void)a_ku(0x56u, 0x2Fu, PDOS_EVF_N);
    (void)a_ku(0x12u, 0x38u, PDOS_EVF_N);
    /* D5eR: where ruling 5's Cancel row was, outside the box, Escape: consumed (the core's Cancel is Windows-only) */
    ad_setup(PDOS_AS_CUSTOM, PDOS_AC_READY, 1);
    (void)a_send(HOST_EV_LBUTTONDOWN, 0u, 0u, 0u, 120, ay(0), 1u, PDOS_EVF_N);
    n = a_send(HOST_EV_LBUTTONUP, 0u, 0u, 0u, 120, ay(3), 0u, PDOS_EVF_N);
    CHECK(n == 0 && a_row("I-custom/other") && g_ancnext == 0 && a_balanced(),
          "I-custom: the release below the three items (D5e's Cancel row) is outside: consumed, no button 0x66");
    ad_setup(PDOS_AS_CUSTOM, PDOS_AC_READY, 1);
    (void)a_send(HOST_EV_LBUTTONDOWN, 0u, 0u, 0u, 120, ay(0), 1u, PDOS_EVF_N);
    n = a_send(HOST_EV_LBUTTONUP, 0u, 0u, 0u, 50, ay(1), 0u, PDOS_EVF_N);
    CHECK(n == 0 && a_row("I-custom/other") && a_balanced(), "I-custom: the release outside the box: consumed (asked again)");
    ad_setup(PDOS_AS_CUSTOM, PDOS_AC_READY, 1);
    n = a_kd(AK_ESC, PDOS_EVF_N);
    CHECK(n == 0 && a_row("I-custom/other"), "I-custom: Escape consumed (DOS asks again)");
    (void)a_ku(0x1Bu, 0x01u, PDOS_EVF_N);
    /* the core not ready (dialog 143 not open, or its help dialog open), the control unknown */
    ad_setup(PDOS_AS_CUSTOM, PDOS_AC_WAIT, 1);
    n = a_kd(AK_RET, PDOS_EVF_N);
    CHECK(n == 0 && a_row("I-custom/other") && g_ancnext == 0, "I-custom: Return while the core is not ready: consumed");
    (void)a_ku(0x0Du, 0x1Cu, PDOS_EVF_N);
    ad_setup(PDOS_AS_CUSTOM, PDOS_AC_READY, 1);
    g_actl_ok = 0;
    n = a_kd(AK_RET, PDOS_EVF_N);
    CHECK(n == 0 && g_ancnext == 0, "I-custom: no Region window: the choice consumed whole, the question stays");
    (void)a_ku(0x0Du, 0x1Cu, PDOS_EVF_N);
    /* the transition consumes keys, characters and presses */
    ad_setup(PDOS_AS_CFADE, PDOS_AC_WAIT, -1);
    n = a_send(HOST_EV_LBUTTONDOWN, 0u, 0u, 0u, 120, 164, 1u, PDOS_EVF_N);
    CHECK(n == 0 && a_row("I-custom/fade"), "I-custom: a press during the transition: consumed");
    (void)a_send(HOST_EV_LBUTTONUP, 0u, 0u, 0u, 120, 164, 0u, PDOS_EVF_N);
    n = a_send(HOST_EV_CHAR, 0u, 0u, 0x8078u, 0, 0, 0u, PDOS_EVF_N);
    CHECK(n == 0 && a_balanced(), "a character during the transition: consumed");
    /* the help screen: a key or a left press becomes Return once; repeats, characters and releases consumed */
    ad_setup(PDOS_AS_HELP, PDOS_AC_WAIT, -1);
    n = a_kd(AK_X, PDOS_EVF_N);
    CHECK(n == 2 && a_row("I-wait/help-key") && a_ev(0, HOST_EV_KEYDOWN, 0x0Du, 0x800Du, 0, 0) &&
              a_ev(1, HOST_EV_KEYUP, 0x0Du, 0u, 0, 0),
          "I-wait: a key on the help screen posts Return (the core's help dialog 135 closes)");
    n = a_kd(AK_X, PDOS_EVF_N);
    CHECK(n == 0, "its repeat consumed (no second Return)");
    n = a_send(HOST_EV_CHAR, 0u, 0u, 0x8078u, 0, 0, 0u, PDOS_EVF_N);
    CHECK(n == 0 && a_row("I-wait/help-other"), "its character consumed");
    (void)a_ku(0x58u, 0x2Du, PDOS_EVF_N);
    CHECK(a_balanced(), "its release consumed");
    ad_setup(PDOS_AS_HELP, PDOS_AC_WAIT, -1);
    n = a_send(HOST_EV_LBUTTONDOWN, 0u, 0u, 0u, 10, 10, 1u, PDOS_EVF_N);
    CHECK(n == 2 && a_row("I-wait/help-press") && a_ev(0, HOST_EV_KEYDOWN, 0x0Du, 0x800Du, 0, 0),
          "I-wait: a left press on the help screen posts Return");
    n = a_send(HOST_EV_LBUTTONUP, 0u, 0u, 0u, 10, 10, 0u, PDOS_EVF_N);
    CHECK(n == 0 && a_balanced(), "its release consumed");
    /* extension D7g2: a note: Return passed with its release; another key or a left press becomes Return once */
    ad_setup(PDOS_AS_NOTE, PDOS_AC_WAIT, -1);
    n = a_kd(AK_RET, PDOS_EVF_N);
    CHECK(n == 1 && a_row("I-wait/note-return") && a_ev(0, HOST_EV_KEYDOWN, 0x0Du, 0x800Du, 0, 0),
          "I-wait: Return on a note passed as typed (the core's dialog 135 closes on it)");
    n = a_ku(0x0Du, 0x1Cu, PDOS_EVF_N);
    CHECK(n == 1 && a_ev(0, HOST_EV_KEYUP, 0x0Du, 0u, 0, 0) && a_balanced(), "its release passed");
    ad_setup(PDOS_AS_NOTE, PDOS_AC_WAIT, -1);
    n = a_kd(AK_SHIFT, PDOS_EVF_N);
    CHECK(n == 0 && a_row("I-wait/note-mod"), "I-wait: Shift alone on a note consumed");
    (void)a_ku(0x10u, 0x2Au, PDOS_EVF_N);
    n = a_kd(AK_X, PDOS_EVF_N);
    CHECK(n == 2 && a_row("I-wait/note-key") && a_ev(0, HOST_EV_KEYDOWN, 0x0Du, 0x800Du, 0, 0) &&
              a_ev(1, HOST_EV_KEYUP, 0x0Du, 0u, 0, 0),
          "I-wait: another key on a note posts Return, pressed and released");
    n = a_kd(AK_X, PDOS_EVF_N);
    CHECK(n == 0, "its repeat consumed (no second Return)");
    n = a_send(HOST_EV_CHAR, 0u, 0u, 0x8078u, 0, 0, 0u, PDOS_EVF_N);
    CHECK(n == 0 && a_row("I-wait/note-other"), "its character consumed");
    n = a_ku(0x58u, 0x2Du, PDOS_EVF_N);
    CHECK(n == 0 && a_balanced(), "its release consumed");
    ad_setup(PDOS_AS_NOTE, PDOS_AC_WAIT, -1);
    n = a_send(HOST_EV_LBUTTONDOWN, 0u, 0u, 0u, 10, 10, 1u, PDOS_EVF_N);
    CHECK(n == 2 && a_row("I-wait/note-press") && a_ev(0, HOST_EV_KEYDOWN, 0x0Du, 0x800Du, 0, 0),
          "I-wait: a left press on a note posts Return");
    n = a_send(HOST_EV_LBUTTONUP, 0u, 0u, 0u, 10, 10, 0u, PDOS_EVF_N);
    CHECK(n == 0 && a_balanced(), "its release consumed");
    ad_setup(PDOS_AS_NOTE, PDOS_AC_WAIT, -1);
    n = a_send(HOST_EV_RBUTTONDOWN, 0u, 0u, 0u, 10, 10, 2u, PDOS_EVF_N);
    CHECK(n == 0 && a_row("I-wait/note-other"), "I-wait: the right button on a note consumed");
    n = a_send(HOST_EV_RBUTTONUP, 0u, 0u, 0u, 10, 10, 0u, PDOS_EVF_N);
    CHECK(n == 0 && a_balanced(), "its release consumed");
}

/* extension D5f: the Hall of Fame (I-wait, C.12.7 class X): keys and a left press pass, the right button consumed */
static void adapt_fame(void)
{
    int n;
    ad_setup(PDOS_AS_FAME, PDOS_AC_READY, -1);
    n = a_send(HOST_EV_LBUTTONDOWN, 0u, 0u, 0u, 10, 10, 1u, PDOS_EVF_N);
    CHECK(n == 2 && a_row("I-wait/fame-press") && a_ev(0, HOST_EV_MOUSEMOVE, 0u, 0u, 1000 + PDOS_I5_X, 0x1F8) &&
              a_ev(1, HOST_EV_LBUTTONDOWN, 0u, 0u, 1000 + PDOS_I5_X, 0x1F8),
          "I-wait: the press passed at ShowHallOfFame's dialog 148 (class X)");
    n = a_send(HOST_EV_LBUTTONUP, 0u, 0u, 0u, 10, 10, 0u, PDOS_EVF_N);
    CHECK(n == 1 && g_aout[0].type == HOST_EV_LBUTTONUP && a_balanced(), "its release passed too");
    ad_setup(PDOS_AS_FAME, PDOS_AC_READY, -1);
    g_asc.x_hwnd = 0u;
    n = a_send(HOST_EV_LBUTTONDOWN, 0u, 0u, 0u, 10, 10, 1u, PDOS_EVF_N);
    CHECK(n == 2 && a_ev(1, HOST_EV_LBUTTONDOWN, 0u, 0u, 1000 + PDOS_I5_X, 0x148),
          "I-wait without the Hall of Fame's dialog's window: the movie's (the scene's fallback)");
    (void)a_send(HOST_EV_LBUTTONUP, 0u, 0u, 0u, 10, 10, 0u, PDOS_EVF_N);
    ad_setup(PDOS_AS_FAME, PDOS_AC_WAIT, -1);
    n = a_kd(AK_RET, PDOS_EVF_N);
    CHECK(n == 1 && a_row("I-wait/fame-key") && a_ev(0, HOST_EV_KEYDOWN, 0x0Du, 0x800Du, 0, 0),
          "I-wait: a key on the Hall of Fame passed whatever the core's state (O3:01AD, R:1459:0918)");
    (void)a_ku(0x0Du, 0x1Cu, PDOS_EVF_N);
    CHECK(a_balanced(), "I-wait: its release passed");
    ad_setup(PDOS_AS_FAME, PDOS_AC_READY, -1);
    n = a_send(HOST_EV_RBUTTONDOWN, 0u, 0u, 0u, 10, 10, 2u, PDOS_EVF_N);
    CHECK(n == 0 && a_row("I-wait/fame-right"), "I-wait: the right button consumed");
    n = a_send(HOST_EV_RBUTTONUP, 0u, 0u, 0u, 10, 10, 0u, PDOS_EVF_N);
    CHECK(n == 0 && a_balanced(), "its release consumed");
}

/* extension D7b: Intelligence's wait for INFO (PDOS_AS_REPORT_INFO; C.14.2 class P, the 7.8 pair's DOS form) */
static void adapt_report_info(void)
{
    int n;
    ad_setup(PDOS_AS_REPORT_INFO, PDOS_AC_READY, -1);
    n = a_send(HOST_EV_LBUTTONDOWN, 0u, 0u, 0u, 300, 52, 1u, PDOS_EVF_N);
    CHECK(n == 2 && a_row("I-report/info-press") && g_aplx == 300 && g_aply == 52 &&
              a_ev(0, HOST_EV_MOUSEMOVE, 0u, 0u, 1000 + PDOS_I5_P, 0x2F8) && g_aout[0].buttons == 0u &&
              a_ev(1, HOST_EV_LBUTTONDOWN, 0u, 0u, 1000 + PDOS_I5_P, 0x2F8) && g_aout[1].buttons == 1u,
          "I-report/info: the press passed at the class-P point of the DOS point (300, 52) in the report's dialog 148");
    n = a_send(HOST_EV_LBUTTONUP, 0u, 0u, 0u, 300, 52, 0u, PDOS_EVF_N);
    CHECK(n == 1 && a_ev(0, HOST_EV_LBUTTONUP, 0u, 0u, 1000 + PDOS_I5_P, 0x2F8) && a_balanced(),
          "its release passed at the press's point");
    ad_setup(PDOS_AS_REPORT_INFO, PDOS_AC_WAIT, -1);
    n = a_send(HOST_EV_RBUTTONDOWN, 0u, 0u, 0u, 290, 100, 2u, PDOS_EVF_N);
    CHECK(n == 2 && a_row("I-report/info-press") && g_aplx == 290 && g_aply == 100 &&
              a_ev(1, HOST_EV_RBUTTONDOWN, 0u, 0u, 1000 + PDOS_I5_P, 0x2F8),
          "I-report/info: the right button passed too (DOS: any button, [DB3A]; PollMouseClick takes either)");
    n = a_send(HOST_EV_RBUTTONUP, 0u, 0u, 0u, 290, 100, 0u, PDOS_EVF_N);
    CHECK(n == 1 && g_aout[0].type == HOST_EV_RBUTTONUP && a_balanced(), "its release passed");
    ad_setup(PDOS_AS_REPORT_INFO, PDOS_AC_READY, -1);
    g_asc.x_hwnd = 0u;
    n = a_send(HOST_EV_LBUTTONDOWN, 0u, 0u, 0u, 300, 52, 1u, PDOS_EVF_N);
    CHECK(n == 0 && a_row("I-report/info-press"), "I-report/info without the report's window: consumed (class P has "
          "no fallback window)");
    n = a_send(HOST_EV_LBUTTONUP, 0u, 0u, 0u, 300, 52, 0u, PDOS_EVF_N);
    CHECK(n == 0 && a_balanced(), "its release consumed");
    ad_setup(PDOS_AS_REPORT_INFO, PDOS_AC_READY, -1);
    g_apoint_ok = 0;
    n = a_send(HOST_EV_LBUTTONDOWN, 0u, 0u, 0u, 319, 199, 1u, PDOS_EVF_N);
    CHECK(n == 0, "I-report/info: a DOS point outside the window's visible region: consumed (C.14.1)");
    (void)a_send(HOST_EV_LBUTTONUP, 0u, 0u, 0u, 319, 199, 0u, PDOS_EVF_N);
    CHECK(a_balanced(), "its release consumed");
    ad_setup(PDOS_AS_REPORT_INFO, PDOS_AC_WAIT, -1);
    n = a_kd(0x33u, 0x04u, 0x8033u, PDOS_EVF_N);
    CHECK(n == 1 && a_row("I-report/info-key") && a_ev(0, HOST_EV_KEYDOWN, 0x33u, 0x8033u, 0, 0),
          "I-report/info: '3' passed (a dossier in both: O14:10A9..10B1, ShowIntelligenceAdvisor's key)");
    (void)a_ku(0x33u, 0x04u, PDOS_EVF_N);
    CHECK(a_balanced(), "its release passed");
    ad_setup(PDOS_AS_REPORT, PDOS_AC_READY, -1);
    n = a_send(HOST_EV_LBUTTONDOWN, 0u, 0u, 0u, 300, 52, 1u, PDOS_EVF_N);
    CHECK(n == 2 && a_row("I-report/press") && a_ev(1, HOST_EV_LBUTTONDOWN, 0u, 0u, 1000 + PDOS_I5_X, 0x2F8),
          "outside the INFO wait the report's press stays class X (I-report/press)");
    (void)a_send(HOST_EV_LBUTTONUP, 0u, 0u, 0u, 300, 52, 0u, PDOS_EVF_N);
    CHECK(a_balanced(), "its release passed");
}

/* extension D7l: the spaceship screen (PDOS_AS_SPACE): DOS's launch actions a click on the Launch button, every other
 * key or button a click in the window (O18:0AF3..0BFC) */
/* extension D7f: the DOS boxes (PDOS_AS_RLIST) through the synthetic rd hooks (C.12.8 I-menu, I-stack) */
static void adapt_rlist(void)
{
    int n;
    ad_setup(PDOS_AS_RLIST, PDOS_AC_READY, -1);
    g_ard_calls = 0;
    n = a_kd(AK_X, PDOS_EVF_N);
    CHECK(n == 5 && a_row("I-menu/list-key") && g_ard_calls == 1 && g_ard_kind == 0 &&
              a_ev(0, HOST_EV_KEYDOWN, 0x22u, 0u, 0, 0) && g_aout[0].scan == 0x151u &&
              a_ev(1, HOST_EV_KEYUP, 0x22u, 0u, 0, 0) && g_aout[1].scan == 0x151u &&
              a_ev(2, HOST_EV_MOUSEMOVE, 0u, 0u, 200, 105) && a_ev(3, HOST_EV_LBUTTONDOWN, 0u, 0u, 200, 105) &&
              a_ev(4, HOST_EV_LBUTTONUP, 0u, 0u, 200, 105) && g_apn == 5 && g_aps[0].pred == PDOS_PR_LB_DONE &&
              g_aps[0].act[0].kind == PDOS_A_LBPICK && g_aps[4].pred == PDOS_PR_LB_SEL && g_aps[4].arg == 5 &&
              g_aps[4].act[0].kind == PDOS_A_RETURN,
          "a chosen list item: the pick's steps as events now (a key's press and release, a click's move, press and "
          "release; the list box's live state), four more picks until the last one "
          "holds (LB_DONE), then Return when item k is selected (LB_SEL k)");
    CHECK(a_ku(0x58u, 0x2Du, PDOS_EVF_N) == 0 && a_balanced(), "the key's release consumed; every posted press released");
    ad_setup(PDOS_AS_RLIST, PDOS_AC_READY, -1);
    (void)a_kd(0x12u, 0x38u, 0u, PDOS_EVF_N);
    n = a_kd(AK_X, PDOS_EVF_N);
    CHECK(n == 5 && g_apn == 5 && g_aps[4].pred == PDOS_PR_LB_SEL && g_aps[4].act[0].kind == PDOS_A_LBHELP,
          "with Alt held: the item's help (its selection, then the HELP button; R:1D05:0386, O8:062A)");
    (void)a_ku(0x58u, 0x2Du, PDOS_EVF_N);
    (void)a_ku(0x12u, 0x38u, PDOS_EVF_N);
    ad_setup(PDOS_AS_RLIST, PDOS_AC_READY, -1);
    n = a_kd(AK_RET, PDOS_EVF_N);
    CHECK(n == 3 && a_ev(1, HOST_EV_LBUTTONDOWN, 0u, 0u, 1000 + PDOS_I5_C, 0x202) && g_apn == 1 &&
              g_aps[0].pred == PDOS_PR_MZ_SEL && g_aps[0].arg == 1 && g_aps[0].act[0].kind == PDOS_A_RETURN,
          "the buy question's item: a click on the core's MenuZ item 1, then Return at MZ_SEL 1 (as I-menu)");
    (void)a_ku(0x0Du, 0x1Cu, PDOS_EVF_N);
    ad_setup(PDOS_AS_RLIST, PDOS_AC_READY, -1);
    CHECK(a_kd(AK_UP, PDOS_EVF_N) == 0 && a_kd(AK_UP, PDOS_EVF_N) == 0 && g_ard_calls >= 2 &&
              a_ku(0x26u, 0x148u, PDOS_EVF_N) == 0 && a_balanced(),
          "Up: the DOS bar's view action, its repeat decided again (R:1D05:0368), nothing for the core");
    ad_setup(PDOS_AS_RLIST, PDOS_AC_READY, -1);
    n = a_send(HOST_EV_LBUTTONDOWN, 0u, 0u, 0u, 10, 10, 1u, PDOS_EVF_N);
    CHECK(n == 3 && a_row("I-menu/list-press") && a_ev(0, HOST_EV_MOUSEMOVE, 0u, 0u, 51, 60) &&
              a_ev(1, HOST_EV_LBUTTONDOWN, 0u, 0u, 51, 60) && a_ev(2, HOST_EV_LBUTTONUP, 0u, 0u, 51, 60) &&
              g_apn == 1 && g_aps[0].pred == PDOS_PR_STACK_WOKEN && g_aps[0].arg == 0 &&
              g_aps[0].act[0].kind == PDOS_A_RETURN,
          "the stack popup's row with one unit: a click on the core's row 0, then Return once it is woken");
    CHECK(a_send(HOST_EV_LBUTTONUP, 0u, 0u, 0u, 10, 10, 0u, PDOS_EVF_N) == 0 && a_balanced(),
          "the press's own release consumed");
    ad_setup(PDOS_AS_RLIST, PDOS_AC_READY, -1);
    g_ard_view = -9;
    n = a_send(HOST_EV_RBUTTONDOWN, 0u, 0u, 0u, 120, 160, 2u, PDOS_EVF_N);
    CHECK(n == 0 && a_row("I-menu/list-press") && g_ard_kind == 1 && g_ard_right == 1,
          "a right press on a box: consumed, the release decides (R:1D05:016A..0187)");
    (void)a_send(HOST_EV_MOUSEMOVE, 0u, 0u, 0u, 130, 185, 2u, PDOS_EVF_N);
    CHECK(g_ard_view == 3, "the held button over row 3: the DOS bar follows it (%d)", g_ard_view);
    (void)a_send(HOST_EV_MOUSEMOVE, 0u, 0u, 0u, 300, 185, 2u, PDOS_EVF_N);
    CHECK(g_ard_view == -1, "off the rows: no bar (R:1D05:0233) (%d)", g_ard_view);
    n = a_send(HOST_EV_RBUTTONUP, 0u, 0u, 0u, 130, 172, 0u, PDOS_EVF_N);
    CHECK(n == 2 && a_row("I-menu/list-release") && g_ard_kind == 2 && g_ard_row == 2 && g_ard_right == 1 &&
              a_ev(0, HOST_EV_KEYDOWN, 0x0Du, 0x800Du, 0, 0) && a_balanced(),
          "its release on row 2: the row chosen with the right button's help flag (here the hook's Return)");
    ad_setup(PDOS_AS_RLIST, PDOS_AC_READY, -1);
    (void)a_send(HOST_EV_LBUTTONDOWN, 0u, 0u, 0u, 120, 160, 1u, PDOS_EVF_N);
    n = a_send(HOST_EV_LBUTTONUP, 0u, 0u, 0u, 120, 160, 0u, PDOS_EVF_A);
    CHECK(n == 0 && g_ard_kind == 1 && a_balanced(),
          "a release on another frame chooses nothing: the DOS box keeps waiting (no decision)");
    ad_setup(PDOS_AS_RLIST, PDOS_AC_WAIT, -1);
    g_ard_calls = 0;
    CHECK(a_kd(AK_X, PDOS_EVF_N) == 0 && a_row("I-menu/list-other") && g_ard_calls == 0,
          "the core's dialog not active: consumed, not decided");
    (void)a_ku(0x58u, 0x2Du, PDOS_EVF_N);
}

/* extension D7h (I-pedia): the DOS Civilopedia's decisions through the synthetic hook */
static void adapt_pedia(void)
{
    int n;
    uint32_t d0;
    ad_setup(PDOS_AS_PEDIA, PDOS_AC_READY, -1);
    g_aped_calls = 0;
    n = a_kd(AK_X, PDOS_EVF_N);
    CHECK(n == 5 && a_row("I-pedia/index-key") && g_aped_calls == 1 && g_aped_kind == 0 &&
              a_ev(0, HOST_EV_KEYDOWN, 0x22u, 0u, 0, 0) && a_ev(2, HOST_EV_MOUSEMOVE, 0u, 0u, 200, 105) &&
              g_apn == 5 && g_aps[4].pred == PDOS_PR_LB_SEL && g_aps[4].arg == 5 &&
              g_aps[4].act[0].kind == PDOS_A_RETURN,
          "I-pedia: an index entry: the core's list item 5 picked (the list box's keys and clicks, then Return at "
          "LB_SEL 5; O8:0603's O8:062A)");
    CHECK(a_kd(AK_X, PDOS_EVF_N) == 0 && g_aped_calls == 1 && a_ku(0x58u, 0x2Du, PDOS_EVF_N) == 0 && a_balanced(),
          "its repeat consumed, not decided again; its release consumed");
    ad_setup(PDOS_AS_PEDIA, PDOS_AC_READY, -1);
    d0 = pdos_diag_count(PDOS_DIAG_ADAPT);
    n = a_kd(AK_ESC, PDOS_EVF_N);
    CHECK(n == 0 && a_row("I-pedia/index-key") && pdos_diag_count(PDOS_DIAG_ADAPT) == d0 + 1u,
          "EXIT (any other key): the list dialog's cancel, refused without FCE's dialog (PDOS_DIAG_ADAPT)");
    (void)a_ku(0x1Bu, 0x01u, PDOS_EVF_N);
    ad_setup(PDOS_AS_PEDIA, PDOS_AC_READY, -1);
    n = a_send(HOST_EV_LBUTTONDOWN, 0u, 0u, 0u, 210, 4, 1u, PDOS_EVF_N);
    CHECK(n == 0 && a_row("I-pedia/index-press") && g_aped_kind == 1 && g_aped_right == 0 && g_apn == 0,
          "MORE (a press the hook names nothing for the core): consumed, a DOS view action");
    CHECK(a_send(HOST_EV_LBUTTONUP, 0u, 0u, 0u, 210, 4, 0u, PDOS_EVF_N) == 0 && g_aped_kind == 1 && a_balanced(),
          "its release consumed, not decided (the press decided)");
    ad_setup(PDOS_AS_PEDIA, PDOS_AC_INTRO, -1);
    n = a_kd(AK_X, PDOS_EVF_N);
    CHECK(n == 2 && a_row("I-pedia/page-key") && a_ev(0, HOST_EV_KEYDOWN, 0x0Du, 0x800Du, 0, 0) &&
              a_ev(1, HOST_EV_KEYUP, 0x0Du, 0u, 0, 0) && g_apn == 0,
          "a page's key: Return's press and release (RunPediaModalLoop's continue; R:1459:0918)");
    CHECK(a_ku(0x58u, 0x2Du, PDOS_EVF_N) == 0 && a_balanced(), "the key's release consumed");
    n = a_kd(AK_L, PDOS_EVF_N);
    CHECK(n == 0 && a_row("I-pedia/page-key") && g_apn == 0,
          "a terrain's first key: the turn (DOS's page B, a view action), nothing for the core");
    (void)a_ku(0x4Cu, 0x26u, PDOS_EVF_N);
    n = a_kd(AK_RET, PDOS_EVF_N);
    CHECK(n == 1 && a_row("I-pedia/page-key") && a_ev(0, HOST_EV_KEYDOWN, 0x0Du, 0x800Du, 0, 0) && g_apn == 0 &&
              a_kd(AK_RET, PDOS_EVF_N) == 1 && a_ev(0, HOST_EV_KEYDOWN, 0x0Du, 0x800Du, 0, 0),
          "a page's Return: passed itself (RunPediaModalLoop's WM_CHAR 0Dh), its repeat passed too");
    CHECK(a_ku(0x0Du, 0x1Cu, PDOS_EVF_N) == 1 && a_ev(0, HOST_EV_KEYUP, 0x0Du, 0u, 0, 0) && a_balanced(),
          "its release passed");
    n = a_kd(AK_SPACE, PDOS_EVF_N);
    CHECK(n == 1 && a_row("I-pedia/page-key") && a_ev(0, HOST_EV_KEYDOWN, 0x20u, 0x8020u, 0, 0) &&
              a_ku(0x20u, 0x39u, PDOS_EVF_N) == 1 && a_ev(0, HOST_EV_KEYUP, 0x20u, 0u, 0, 0) && a_balanced(),
          "Space on the page's focused OK: passed with its release (the OK's BN_CLICKED, command 65h)");
    n = a_send(HOST_EV_RBUTTONDOWN, 0u, 0u, 0u, 100, 100, 2u, PDOS_EVF_N);
    CHECK(n == 2 && a_row("I-pedia/page-press") && g_aped_right == 1 && a_ev(0, HOST_EV_KEYDOWN, 0x0Du, 0x800Du, 0, 0),
          "a page's right button: Return too (DOS's wait takes either button, [DB3A])");
    CHECK(a_send(HOST_EV_RBUTTONUP, 0u, 0u, 0u, 100, 100, 0u, PDOS_EVF_N) == 0 && a_balanced(),
          "its release consumed");
    ad_setup(PDOS_AS_PEDIA, PDOS_AC_WAIT, -1);
    g_aped_calls = 0;
    CHECK(a_kd(AK_X, PDOS_EVF_N) == 0 && a_row("I-pedia/other") && g_aped_calls == 0,
          "the Civilopedia not ready (the list dialog's creation, an entry before its page): consumed, not decided");
    (void)a_ku(0x58u, 0x2Du, PDOS_EVF_N);
}

static void adapt_space(void)
{
    int n;
    ad_setup(PDOS_AS_SPACE, PDOS_AC_READY, -1);
    n = a_kd(AK_L, PDOS_EVF_N);
    CHECK(n == 3 && a_row("I-space/launch") && a_ev(1, HOST_EV_LBUTTONDOWN, 0u, 0u, 1000 + PDOS_I5_C, 0x4E7) &&
              a_ev(2, HOST_EV_LBUTTONUP, 0u, 0u, 1000 + PDOS_I5_C, 0x4E7),
          "I-space: 'l' with the Launch button: a click on it (O18:0B83: the launch question)");
    CHECK(a_kd(AK_L, PDOS_EVF_N) == 0 && a_ku(0x4Cu, 0x26u, PDOS_EVF_N) == 0 && a_balanced(),
          "its repeat and release consumed");
    n = a_kd(0x4Cu, 0x26u, 0x804Cu, PDOS_EVF_N);
    CHECK(n == 3 && a_row("I-space/end") && a_ev(1, HOST_EV_LBUTTONDOWN, 0u, 0u, 1000 + PDOS_I5_C, 0x4F8),
          "'L' (4Ch, not DOS's 6Ch): a click in the window (the screen ends)");
    (void)a_ku(0x4Cu, 0x26u, PDOS_EVF_N);
    n = a_kd(AK_F1, PDOS_EVF_N);
    CHECK(n == 3 && a_row("I-space/end") && a_ev(1, HOST_EV_LBUTTONDOWN, 0u, 0u, 1000 + PDOS_I5_C, 0x4F8),
          "F1 (no character: the core would read nothing): a click in the window, as DOS ends at any key");
    (void)a_ku(0x70u, 0x3Bu, PDOS_EVF_N);
    n = a_send(HOST_EV_LBUTTONDOWN, 0u, 0u, 0u, 243, 190, 1u, PDOS_EVF_N);
    CHECK(n == 3 && a_row("I-space/launch") && a_ev(1, HOST_EV_LBUTTONDOWN, 0u, 0u, 1000 + PDOS_I5_C, 0x4E7),
          "a press at (243, 190), the LAUNCH corner's first pixel (x > F2h, y >= BEh): a click on the Launch button");
    CHECK(a_send(HOST_EV_LBUTTONUP, 0u, 0u, 0u, 243, 190, 0u, PDOS_EVF_N) == 0 && a_balanced(), "its release consumed");
    n = a_send(HOST_EV_RBUTTONDOWN, 0u, 0u, 0u, 319, 199, 2u, PDOS_EVF_N);
    CHECK(n == 3 && a_row("I-space/launch") && a_ev(1, HOST_EV_LBUTTONDOWN, 0u, 0u, 1000 + PDOS_I5_C, 0x4E7),
          "the right button there too (DOS: any button, [DB3A])");
    CHECK(a_send(HOST_EV_RBUTTONUP, 0u, 0u, 0u, 319, 199, 0u, PDOS_EVF_N) == 0 && a_balanced(), "its release consumed");
    n = a_send(HOST_EV_LBUTTONDOWN, 0u, 0u, 0u, 300, 189, 1u, PDOS_EVF_N);
    CHECK(n == 3 && a_row("I-space/end") && a_ev(1, HOST_EV_LBUTTONDOWN, 0u, 0u, 1000 + PDOS_I5_C, 0x4F8),
          "a press at (300, 189) (above BEh; the Windows button's place there): a click in the window, not on the "
          "button");
    (void)a_send(HOST_EV_LBUTTONUP, 0u, 0u, 0u, 300, 189, 0u, PDOS_EVF_N);
    ad_setup(PDOS_AS_SPACE, PDOS_AC_READY, -1);
    g_asc.l_hwnd = 0u;
    n = a_kd(AK_L, PDOS_EVF_N);
    CHECK(n == 3 && a_row("I-space/end") && a_ev(1, HOST_EV_LBUTTONDOWN, 0u, 0u, 1000 + PDOS_I5_C, 0x4F8),
          "without a Launch button (no LAUNCH label) 'l' ends the screen");
    (void)a_ku(0x4Cu, 0x26u, PDOS_EVF_N);
    n = a_send(HOST_EV_LBUTTONDOWN, 0u, 0u, 0u, 300, 195, 1u, PDOS_EVF_N);
    CHECK(n == 3 && a_row("I-space/end") && a_ev(1, HOST_EV_LBUTTONDOWN, 0u, 0u, 1000 + PDOS_I5_C, 0x4F8),
          "and so does a press in the LAUNCH corner");
    (void)a_send(HOST_EV_LBUTTONUP, 0u, 0u, 0u, 300, 195, 0u, PDOS_EVF_N);
    ad_setup(PDOS_AS_SPACE, PDOS_AC_READY, -1);
    g_asc.x_hwnd = 0u;
    n = a_kd(AK_X, PDOS_EVF_N);
    CHECK(n == 0 && a_row("I-space/end"), "without the spaceship window: consumed (no window to click)");
    (void)a_ku(0x58u, 0x2Du, PDOS_EVF_N);
    ad_setup(PDOS_AS_SPACE, PDOS_AC_WAIT, -1);
    n = a_kd(AK_L, PDOS_EVF_N);
    CHECK(n == 0 && a_row("I-space/busy") && a_ku(0x4Cu, 0x26u, PDOS_EVF_N) == 0 && a_balanced(),
          "outside the core's wait (the drawing, a timed showing): 'l' consumed");
}

/* the event out[i]: its type, key, scan code and character */
static int a_key_is(int i, uint16_t type, uint16_t vk, uint16_t scan, uint16_t ch)
{
    return i < g_an && g_aout[i].type == type && g_aout[i].vk == vk && g_aout[i].scan == scan && g_aout[i].ch == ch &&
           g_aout[i].frame == 0u;
}

/* extension D7d (C.12.7 I-city): the DOS city screen's decisions through the synthetic hook a_city */
static void adapt_city(void)
{
    int n;
    ad_setup(PDOS_AS_CITY, PDOS_AC_WAIT, -1);
    g_acity_calls = 0;
    n = a_kd(0x42u, 0x30u, 0x8062u, PDOS_EVF_N);
    CHECK(n == 1 && a_row("I-city/key") && g_acity_calls == 1 && g_acity_press == 0 &&
              a_key_is(0, HOST_EV_CHAR, 0u, 0u, 0x8062u),
          "I-city: 'b' as the core's 'b', its character message alone (no key down for the accelerators)");
    n = a_ku(0x42u, 0x30u, PDOS_EVF_N);
    CHECK(n == 0 && a_balanced(), "its release consumed");
    n = a_kd(0x35u, 0x06u, 0x8035u, PDOS_EVF_N);
    CHECK(n == 1 && a_key_is(0, HOST_EV_CHAR, 0u, 0u, 0x8035u), "'5' as the digit's character");
    (void)a_ku(0x35u, 0x06u, PDOS_EVF_N);
    n = a_kd(0x33u, 0x04u, 0x8033u, PDOS_EVF_N);
    CHECK(n == 1 && a_key_is(0, HOST_EV_CHAR, 0u, 0u, 0x8023u), "'#' (the core's full recompute) as the character 23h");
    (void)a_ku(0x33u, 0x04u, PDOS_EVF_N);
    n = a_kd(AK_X, PDOS_EVF_N);
    CHECK(n == 2 && a_key_is(0, HOST_EV_KEYDOWN, 0x1Bu, 0x01u, 0x801Bu) && a_key_is(1, HOST_EV_KEYUP, 0x1Bu, 0x01u, 0u),
          "a key the DOS screen leaves on: Escape's pair to the core");
    (void)a_ku(0x58u, 0x2Du, PDOS_EVF_N);
    CHECK(a_balanced(), "balanced");
    /* keys both city screens leave on (1030:6847..685D, lowered at 1030:58D4): the key itself, its release passed */
    n = a_kd(AK_RET, PDOS_EVF_N);
    CHECK(n == 1 && a_row("I-city/key") && a_key_is(0, HOST_EV_KEYDOWN, 0x0Du, 0x1Cu, 0x800Du),
          "Return, which the core's city screen leaves on too: passed itself");
    n = a_ku(0x0Du, 0x1Cu, PDOS_EVF_N);
    CHECK(n == 1 && a_key_is(0, HOST_EV_KEYUP, 0x0Du, 0x1Cu, 0u) && a_balanced(), "its release passed");
    n = a_kd(AK_ESC, PDOS_EVF_N);
    CHECK(n == 1 && a_key_is(0, HOST_EV_KEYDOWN, 0x1Bu, 0x01u, 0x801Bu) && a_ku(0x1Bu, 0x01u, PDOS_EVF_N) == 1 &&
              a_balanced(),
          "Escape passed itself, its release passed");
    n = a_kd(0x51u, 0x10u, 0x8051u, PDOS_EVF_N);
    CHECK(n == 1 && a_key_is(0, HOST_EV_KEYDOWN, 0x51u, 0x10u, 0x8051u) && a_ku(0x51u, 0x10u, PDOS_EVF_N) == 1 &&
              a_balanced(),
          "'Q' (the core lowers it to q) passed itself, its release passed");
    /* a DOS cursor: nothing for the core, its repeats decided again */
    g_acity_calls = 0;
    n = a_kd(0x41u, 0x1Eu, 0x8061u, PDOS_EVF_N);
    CHECK(n == 0 && a_row("I-city/key") && g_acity_calls == 1, "'a': the DOS cursor, nothing for the core");
    (void)a_ku(0x41u, 0x1Eu, PDOS_EVF_N);
    n = a_kd(AK_DOWN, PDOS_EVF_N);
    CHECK(n == 0 && g_acity_calls == 2, "Down in the cursor: decided");
    n = a_kd(AK_DOWN, PDOS_EVF_N);
    CHECK(n == 0 && g_acity_calls == 3, "its repeat decided again (the BIOS typematic)");
    n = a_ku(0x28u, 0x150u, PDOS_EVF_N);
    CHECK(n == 0 && a_balanced(), "its release consumed");
    n = a_kd(AK_SHIFT, PDOS_EVF_N);
    CHECK(n == 0 && a_row("I-city/mod") && g_acity_calls == 3, "Shift alone: consumed, not decided");
    (void)a_ku(0x10u, 0x2Au, PDOS_EVF_N);
    n = a_kd(0x42u, 0x30u, 0x8062u, PDOS_EVF_N);
    CHECK(n == 1 && g_acity_calls == 4, "'b' once");
    n = a_kd(0x42u, 0x30u, 0x8062u, PDOS_EVF_N);
    CHECK(n == 0 && g_acity_calls == 4, "a key's repeat outside a cursor: consumed, not decided");
    (void)a_ku(0x42u, 0x30u, PDOS_EVF_N);
    /* presses */
    n = a_send(HOST_EV_LBUTTONDOWN, 0u, 0u, 0u, 40, 50, 1u, PDOS_EVF_N);
    CHECK(n == 3 && a_row("I-city/press") && g_acity_press == 1 && g_aplx == 41 && g_aply == 52 &&
              a_ev(0, HOST_EV_MOUSEMOVE, 0u, 0u, 1000 + PDOS_I5_W, 0x3F8) &&
              a_ev(1, HOST_EV_LBUTTONDOWN, 0u, 0u, 1000 + PDOS_I5_W, 0x3F8) && g_aout[1].buttons == 1u &&
              a_ev(2, HOST_EV_LBUTTONUP, 0u, 0u, 1000 + PDOS_I5_W, 0x3F8),
          "I-city: a click at the class-W point of the hook's logical point (41, 52) in the city window");
    n = a_send(HOST_EV_LBUTTONUP, 0u, 0u, 0u, 40, 50, 0u, PDOS_EVF_N);
    CHECK(n == 0 && a_balanced(), "the user's release consumed");
    n = a_send(HOST_EV_LBUTTONDOWN, 0u, 0u, 0u, 200, 50, 1u, PDOS_EVF_N);
    CHECK(n == 1 && a_key_is(0, HOST_EV_CHAR, 0u, 0u, 0x8063u), "a press as the character 'c' (CHANGE)");
    (void)a_send(HOST_EV_LBUTTONUP, 0u, 0u, 0u, 200, 50, 0u, PDOS_EVF_N);
    n = a_send(HOST_EV_RBUTTONDOWN, 0u, 0u, 0u, 10, 10, 2u, PDOS_EVF_N);
    CHECK(n == 2 && g_acity_press == 2 && a_key_is(0, HOST_EV_KEYDOWN, 0x1Bu, 0x01u, 0x801Bu),
          "the right button: the hook's exit, Escape");
    n = a_send(HOST_EV_RBUTTONUP, 0u, 0u, 0u, 10, 10, 0u, PDOS_EVF_N);
    CHECK(n == 0 && a_balanced(), "its release consumed");
    ad_setup(PDOS_AS_CITY, PDOS_AC_WAIT, -1);
    g_asc.x_hwnd = 0u;
    n = a_send(HOST_EV_LBUTTONDOWN, 0u, 0u, 0u, 40, 50, 1u, PDOS_EVF_N);
    CHECK(n == 0 && a_row("I-city/press"), "a click without the city window: consumed");
    (void)a_send(HOST_EV_LBUTTONUP, 0u, 0u, 0u, 40, 50, 0u, PDOS_EVF_N);
    CHECK(a_balanced(), "its release consumed");
    ad_setup(PDOS_AS_CITY, PDOS_AC_WAIT, -1);
    n = a_send(HOST_EV_CHAR, 0u, 0u, 0x8078u, 0, 0, 0u, PDOS_EVF_N);
    CHECK(n == 0 && a_row("I-city/char"), "a character alone: consumed");
    /* extension D7o (a D7d follow-up, row 97): no host input opens the City menu over the DOS city screen.  Alt alone
       is consumed; Alt+letter reads as its scan code with AL 0 (R:1D05:03E3): the decision gets no character and the
       screen leaves through Escape's pair, never the letter nor the key itself (Alt+C would be the City menu's
       mnemonic, Q a key the core leaves on); F10, the Windows menu key, is decided as any other key (here the exit);
       a press at the Windows menu bar's City item (549, 30) is the DOS screen's press, never passed to the bar */
    ad_setup(PDOS_AS_CITY, PDOS_AC_WAIT, -1);
    g_acity_calls = 0;
    n = a_kd(0x12u, 0x38u, 0u, PDOS_EVF_N);
    CHECK(n == 0 && a_row("I-city/mod") && g_acity_calls == 0, "I-city (D7o): Alt alone consumed, not decided");
    n = a_kd(AK_C, PDOS_EVF_N);
    CHECK(n == 2 && a_row("I-city/key") && g_acity_calls == 1 && g_acity_ch == 0u &&
              a_key_is(0, HOST_EV_KEYDOWN, 0x1Bu, 0x01u, 0x801Bu) && a_key_is(1, HOST_EV_KEYUP, 0x1Bu, 0x01u, 0u),
          "Alt+C: decided without its character (AL 0), the exit's Escape pair; never 'c' nor Alt+C");
    n = a_ku(0x43u, 0x2Eu, PDOS_EVF_N);
    CHECK(n == 0, "its release consumed");
    n = a_kd(AK_Q, PDOS_EVF_N);
    CHECK(n == 2 && g_acity_calls == 2 && g_acity_ch == 0u && a_key_is(0, HOST_EV_KEYDOWN, 0x1Bu, 0x01u, 0x801Bu),
          "Alt+Q: Escape's pair, not passed itself");
    (void)a_ku(0x51u, 0x10u, PDOS_EVF_N);
    n = a_ku(0x12u, 0x38u, PDOS_EVF_N);
    CHECK(n == 0 && a_balanced(), "Alt's release consumed; balanced");
    n = a_kd(AK_F10, PDOS_EVF_N);
    CHECK(n == 2 && a_row("I-city/key") && g_acity_calls == 3 &&
              a_key_is(0, HOST_EV_KEYDOWN, 0x1Bu, 0x01u, 0x801Bu) && a_key_is(1, HOST_EV_KEYUP, 0x1Bu, 0x01u, 0u),
          "F10 (the Windows menu key): decided as a key, the exit's Escape pair, never F10");
    (void)a_ku(0x79u, 0x44u, PDOS_EVF_N);
    n = a_send(HOST_EV_LBUTTONDOWN, 0u, 0u, 0u, 549, 30, 1u, PDOS_EVF_N);
    CHECK(n == 1 && a_row("I-city/press") && g_acity_press == 1 && a_key_is(0, HOST_EV_CHAR, 0u, 0u, 0x8063u),
          "a press at the Windows bar's City item (549, 30): the DOS screen's press (the hook's 'c'), not the bar's");
    (void)a_send(HOST_EV_LBUTTONUP, 0u, 0u, 0u, 549, 30, 0u, PDOS_EVF_N);
    CHECK(a_balanced(), "balanced");
    n = a_kd(AK_C, PDOS_EVF_N);
    CHECK(n == 2 && g_acity_ch == 0x8063u, "C without Alt: decided with its character again (the hook's exit)");
    (void)a_ku(0x43u, 0x2Eu, PDOS_EVF_N);
}

/* extension D6f (C.12.8, C.15.4 case 13): the A canvas's rows */
static void adapt_aframe(void)
{
    uint32_t d0;
    int n;
    /* I-play: F1 and F10 as Ctrl+1 and Ctrl+0, complete pairs; the F key's repeat and release consumed */
    ad_setup(PDOS_AS_PLAY, PDOS_AC_WAIT, -1);
    n = a_kd(AK_F1, PDOS_EVF_A);
    CHECK(n == 4 && a_row("I-play/fkey") && a_key_is(0, HOST_EV_KEYDOWN, 0x11u, 0x1Du, 0u) &&
              a_key_is(1, HOST_EV_KEYDOWN, 0x31u, 0x02u, 0u) && a_key_is(2, HOST_EV_KEYUP, 0x31u, 0x02u, 0u) &&
              a_key_is(3, HOST_EV_KEYUP, 0x11u, 0x1Du, 0u),
          "I-play: F1 -> Ctrl down, 1 down and up (scan 02h, no character), Ctrl up (command 401's accelerator)");
    CHECK(a_kd(AK_F1, PDOS_EVF_A) == 0 && a_ku(0x70u, 0x3Bu, PDOS_EVF_A) == 0 && a_balanced(),
          "its repeat and release consumed; every produced key released");
    n = a_kd(AK_F10, PDOS_EVF_A);
    CHECK(n == 4 && a_key_is(1, HOST_EV_KEYDOWN, 0x30u, 0x0Bu, 0u) && a_ku(0x79u, 0x44u, PDOS_EVF_A) == 0 && a_balanced(),
          "F10 -> Ctrl+0 (scan 0Bh; command 504)");
    CHECK(a_kd(AK_CTRL, PDOS_EVF_A) == 1 && a_row("I-play/key") && a_kd(AK_F1, PDOS_EVF_A) == 1 &&
              a_key_is(0, HOST_EV_KEYDOWN, 0x70u, 0x3Bu, 0u) && a_ku(0x70u, 0x3Bu, PDOS_EVF_A) == 1 &&
              a_ku(0x11u, 0x1Du, PDOS_EVF_A) == 1 && a_balanced(),
          "Ctrl held (passed, the core holds it): Ctrl+F1 passes (no DOS F key)");
    CHECK(a_kd(AK_SHIFT, PDOS_EVF_A) == 1 && a_kd(AK_F1, PDOS_EVF_A) == 1 && a_row("I-play/key") &&
              a_ku(0x70u, 0x3Bu, PDOS_EVF_A) == 1 && a_ku(0x10u, 0x2Au, PDOS_EVF_A) == 1 && a_balanced(),
          "Shift+F1 passes too");
    /* FB-134: 'p' is the DOS ORDERS box's Clean up Pollution: the character alone (no key down for the accelerator
       of Pillage, P); 'P' (Shift) and Ctrl+P pass */
    ad_setup(PDOS_AS_PLAY, PDOS_AC_WAIT, -1);
    n = a_kd(AK_P, PDOS_EVF_A);
    CHECK(n == 1 && a_row("I-play/pollution") && a_key_is(0, HOST_EV_CHAR, 0u, 0u, 0x8070u),
          "I-play: p -> the character 'p' alone (the order 'p', Clean up Pollution), no key down");
    CHECK(a_kd(AK_P, PDOS_EVF_A) == 0 && a_ku(0x50u, 0x19u, PDOS_EVF_A) == 0 && a_balanced(),
          "its repeat and release consumed");
    CHECK(a_kd(AK_SHIFT, PDOS_EVF_A) == 1 && a_kd(0x50u, 0x19u, 0x8050u, PDOS_EVF_A) == 1 && a_row("I-play/key") &&
              a_key_is(0, HOST_EV_KEYDOWN, 0x50u, 0x19u, 0x8050u) && a_ku(0x50u, 0x19u, PDOS_EVF_A) == 1 &&
              a_ku(0x10u, 0x2Au, PDOS_EVF_A) == 1 && a_balanced(),
          "Shift+P passes ('P', Pillage)");
    CHECK(a_kd(AK_CTRL, PDOS_EVF_A) == 1 && a_kd(0x50u, 0x19u, 0x8010u, PDOS_EVF_A) == 1 && a_row("I-play/key") &&
              a_ku(0x50u, 0x19u, PDOS_EVF_A) == 1 && a_ku(0x11u, 0x1Du, PDOS_EVF_A) == 1 && a_balanced(),
          "Ctrl+P passes (Spaceships' accelerator)");
    CHECK(a_kd(AK_CTRL, PDOS_EVF_A) == 1 && a_kd(AK_P, PDOS_EVF_A) == 1 && a_row("I-play/key") &&
              a_ku(0x50u, 0x19u, PDOS_EVF_A) == 1 && a_ku(0x11u, 0x1Du, PDOS_EVF_A) == 1 && a_balanced(),
          "Ctrl held with a 'p' character passes too");
    /* extension D6fS-b: a lone Alt on the A canvas is consumed (DOS has no menu key); Alt+V with the user's Alt held
       by the core (pressed elsewhere, passed): F, O, U with their characters */
    ad_setup(PDOS_AS_PLAY, PDOS_AC_WAIT, -1);
    CHECK(a_kd(0x12u, 0x38u, 0u, PDOS_EVF_A) == 0 && a_row("I-play/dead") && a_ku(0x12u, 0x38u, PDOS_EVF_A) == 0 &&
              a_balanced(),
          "I-play: a lone Alt on the A canvas consumed with its release (no DOS menu key, extension D6fS-b)");
    CHECK(a_kd(0x12u, 0x38u, 0u, PDOS_EVF_WINDOWS) == 1, "the user's Alt elsewhere passes (the core holds it)");
    n = a_kd(AK_V, PDOS_EVF_A);
    CHECK(n == 6 && a_row("I-play/sound") && a_key_is(0, HOST_EV_KEYDOWN, 'F', 0x21u, 0x8066u) &&
              a_key_is(1, HOST_EV_KEYUP, 'F', 0x21u, 0u) && a_key_is(2, HOST_EV_KEYDOWN, 'O', 0x18u, 0x806Fu) &&
              a_key_is(3, HOST_EV_KEYUP, 'O', 0x18u, 0u) && a_key_is(4, HOST_EV_KEYDOWN, 'U', 0x16u, 0x8075u) &&
              a_key_is(5, HOST_EV_KEYUP, 'U', 0x16u, 0u),
          "Alt+V with the core holding Alt: F, O and U (press with the character, release): command 109's path");
    CHECK(a_ku(0x56u, 0x2Fu, PDOS_EVF_A) == 0 && a_ku(0x12u, 0x38u, PDOS_EVF_WINDOWS) == 1 && a_balanced(),
          "V's release consumed, Alt's passed");
    /* the user's Alt consumed elsewhere (the core does not hold it): Alt around the first letter */
    ad_setup(PDOS_AS_PLAY, PDOS_AC_WAIT, -1);
    g_asc.scene = PDOS_AS_PAN;                    /* frame 1: the DOS intro's I-intro/modifier consumes Alt */
    g_asc.core = PDOS_AC_INTRO;
    CHECK(a_kd(0x12u, 0x38u, 0u, PDOS_EVF_N) == 0 && a_row("I-intro/modifier"), "Alt consumed on frame 1");
    n = a_kd(AK_Q, PDOS_EVF_A);
    CHECK(n == 6 && a_row("I-play/quit") && a_key_is(0, HOST_EV_KEYDOWN, 0x12u, 0x38u, 0u) &&
              a_key_is(1, HOST_EV_KEYDOWN, 'F', 0x21u, 0x8066u) && a_key_is(2, HOST_EV_KEYUP, 'F', 0x21u, 0u) &&
              a_key_is(3, HOST_EV_KEYUP, 0x12u, 0x38u, 0u) && a_key_is(4, HOST_EV_KEYDOWN, 'Q', 0x10u, 0x8071u) &&
              a_key_is(5, HOST_EV_KEYUP, 'Q', 0x10u, 0u),
          "Alt+Q without the core's Alt: Alt down, F, Alt up, then Q (command 115's path)");
    CHECK(a_ku(0x51u, 0x10u, PDOS_EVF_A) == 0 && a_ku(0x12u, 0x38u, PDOS_EVF_N) == 0 && a_balanced(),
          "Q's release and the consumed Alt's release consumed");
    /* no path (a grayed command, an ambiguous letter): consumed with PDOS_DIAG_ADAPT */
    ad_setup(PDOS_AS_PLAY, PDOS_AC_WAIT, -1);
    g_apath_ok = 0;
    d0 = pdos_diag_count(PDOS_DIAG_ADAPT);
    (void)a_kd(0x12u, 0x38u, 0u, PDOS_EVF_A);
    CHECK(a_kd(AK_G, PDOS_EVF_A) == 0 && pdos_diag_count(PDOS_DIAG_ADAPT) == d0 + 1u &&
              a_ku(0x47u, 0x22u, PDOS_EVF_A) == 0 && a_ku(0x12u, 0x38u, PDOS_EVF_A) == 0 && a_balanced(),
          "Alt+G without a menu path: consumed, PDOS_DIAG_ADAPT (the lone Alt consumed too, extension D6fS-b)");
    /* extension D6fS-b: Alt+C, Alt+O (R:0403:3B97..3BB4) open the Civilopedia and Orders menus; Alt+O without an
       active unit and every other Alt key are consumed */
    ad_setup(PDOS_AS_PLAY, PDOS_AC_WAIT, -1);
    (void)a_kd(0x12u, 0x38u, 0u, PDOS_EVF_A);
    n = a_kd(AK_C, PDOS_EVF_A);
    CHECK(n == 4 && a_row("I-play/game") && a_key_is(0, HOST_EV_KEYDOWN, 0x12u, 0x38u, 0u) &&
              a_key_is(1, HOST_EV_KEYDOWN, 'P', 0x19u, 0x8070u) && a_key_is(2, HOST_EV_KEYUP, 'P', 0x19u, 0u) &&
              a_key_is(3, HOST_EV_KEYUP, 0x12u, 0x38u, 0u),
          "Alt+C: the Civilopedia menu by its title's letter with Alt (DOS's CIVILOPEDIA, extension D6fS-b)");
    CHECK(a_ku(0x43u, 0x2Eu, PDOS_EVF_A) == 0, "C's release consumed");
    n = a_kd(0x4Fu, 0x18u, 0x806Fu, PDOS_EVF_A);
    CHECK(n == 4 && a_row("I-play/game") && a_key_is(1, HOST_EV_KEYDOWN, 'O', 0x18u, 0x806Fu) &&
              a_ku(0x4Fu, 0x18u, PDOS_EVF_A) == 0,
          "Alt+O with an active unit: the Orders menu");
    g_aorders = 0;
    CHECK(a_kd(0x4Fu, 0x18u, 0x806Fu, PDOS_EVF_A) == 0 && a_row("I-play/dead") && a_ku(0x4Fu, 0x18u, PDOS_EVF_A) == 0,
          "Alt+O without an active unit: consumed (R:1C84:01E0..01F0, no box)");
    CHECK(a_kd(AK_H, PDOS_EVF_A) == 0 && a_row("I-play/altkey") && a_ku(0x48u, 0x23u, PDOS_EVF_A) == 0 &&
              a_ku(0x12u, 0x38u, PDOS_EVF_A) == 0 && a_balanced(),
          "Alt+H: consumed (no Windows Help menu in the DOS graphics); the releases consumed");
    /* I-menubar (extension D6fS-b, rulings M2 and H2): the mouse of the drop-down's DOS box in the menu loop */
    ad_setup(PDOS_AS_AMENU, PDOS_AC_WAIT, 0);
    CHECK(a_send(HOST_EV_MOUSEMOVE, 0u, 0u, 0u, 310, 112, 0u, PDOS_EVF_A) == 1 &&
              a_ev(0, HOST_EV_MOUSEMOVE, 0u, 0u, 300, 100) && g_amm_cur == -9,
          "I-menubar: a move over row 1 without the button: a point on no item, no DOS highlight (H2)");
    n = a_send(HOST_EV_LBUTTONDOWN, 0u, 0u, 0u, 310, 125, 1u, PDOS_EVF_A);
    CHECK(n == 1 && a_row("I-menubar/press") && a_ev(0, HOST_EV_LBUTTONDOWN, 0u, 0u, 300, 100) &&
              g_aout[0].buttons == 1u && g_amm_cur == 2,
          "a press on row 2: its DOS highlight; the loop's press on no item");
    CHECK(a_send(HOST_EV_MOUSEMOVE, 0u, 0u, 0u, 320, 139, 1u, PDOS_EVF_A) == 1 &&
              a_ev(0, HOST_EV_MOUSEMOVE, 0u, 0u, 300, 100) && g_amm_cur == 3,
          "a held move to row 3: the DOS highlight follows");
    n = a_send(HOST_EV_LBUTTONUP, 0u, 0u, 0u, 320, 129, 0u, PDOS_EVF_A);
    CHECK(n == 1 && a_ev(0, HOST_EV_LBUTTONUP, 0u, 0u, 502, 600) && g_areopens == 0 && a_balanced(),
          "the release on row 2: at item 2's centre (the Windows menu chooses it)");
    (void)a_send(HOST_EV_LBUTTONDOWN, 0u, 0u, 0u, 310, 135, 1u, PDOS_EVF_A);
    n = a_send(HOST_EV_LBUTTONUP, 0u, 0u, 0u, 310, 135, 0u, PDOS_EVF_A);
    CHECK(n == 7 && a_ev(0, HOST_EV_LBUTTONUP, 0u, 0u, 503, 600) && a_key_is(1, HOST_EV_KEYDOWN, 0x12u, 0x38u, 0u) &&
              a_key_is(2, HOST_EV_KEYDOWN, 'F', 0x21u, 0x8066u) && a_key_is(3, HOST_EV_KEYUP, 'F', 0x21u, 0u) &&
              a_key_is(4, HOST_EV_KEYUP, 0x12u, 0x38u, 0u) && a_key_is(5, HOST_EV_KEYDOWN, 'O', 0x18u, 0x806Fu) &&
              a_key_is(6, HOST_EV_KEYUP, 'O', 0x18u, 0u) && g_areopens == 1 && a_balanced(),
          "the release on an Options row: its item, then Alt+F and O: the popup opened again (ruling 4), held");
    (void)a_send(HOST_EV_LBUTTONDOWN, 0u, 0u, 0u, 310, 155, 1u, PDOS_EVF_A);
    CHECK(a_send(HOST_EV_LBUTTONUP, 0u, 0u, 0u, 310, 155, 0u, PDOS_EVF_A) == 1 &&
              a_ev(0, HOST_EV_LBUTTONUP, 0u, 0u, 999, 999) && a_balanced(),
          "the release on a row without a command: off the menus (the loop ends)");
    CHECK(a_send(HOST_EV_MOUSEMOVE, 0u, 0u, 0u, 40, 8, 0u, PDOS_EVF_A) == 1 &&
              a_ev(0, HOST_EV_MOUSEMOVE, 0u, 0u, 999, 999),
          "a hover over the bar while the loop runs: off the menus (no title opens, H2)");
    CHECK(a_send(HOST_EV_LBUTTONDOWN, 0u, 0u, 0u, 40, 8, 1u, PDOS_EVF_A) == 1 &&
              a_ev(0, HOST_EV_LBUTTONDOWN, 0u, 0u, 30, 10) &&
              a_send(HOST_EV_LBUTTONUP, 0u, 0u, 0u, 100, 8, 0u, PDOS_EVF_A) == 1 &&
              a_ev(0, HOST_EV_LBUTTONUP, 0u, 0u, 90, 10) && a_balanced(),
          "a press and a release on the bar: the Windows titles of the DOS zones (x / 60)");
    CHECK(a_send(HOST_EV_LBUTTONDOWN, 0u, 0u, 0u, 50, 300, 1u, PDOS_EVF_A) == 1 &&
              a_ev(0, HOST_EV_LBUTTONDOWN, 0u, 0u, 50, 300) &&
              a_send(HOST_EV_LBUTTONUP, 0u, 0u, 0u, 50, 300, 0u, PDOS_EVF_A) == 1 && a_balanced(),
          "a press and a release elsewhere: unchanged (the loop ends)");
    /* the keys: Up and Down move the DOS highlight, a hotkey selects, Return or Space choose, Escape ends */
    ad_setup(PDOS_AS_AMENU, PDOS_AC_WAIT, 0);
    CHECK(a_kd(AK_UP, PDOS_EVF_A) == 0 && a_row("I-menubar/edge") && g_anrview == 0 &&
              a_ku(0x26u, 0x148u, PDOS_EVF_A) == 0,
          "Up on row 0: nothing (no wrap, R:1D05:0368..0371)");
    CHECK(a_kd(AK_DOWN, PDOS_EVF_A) == 0 && a_row("I-menubar/updown") && g_anrview == 1 && g_arview[0] == 1 &&
              g_arview_hwnd == 0x1D1u && a_ku(0x28u, 0x150u, PDOS_EVF_A) == 0,
          "Down: the drop-down's DOS highlight on row 1 (ruling H2), consumed");
    CHECK(a_kd(AK_E, PDOS_EVF_A) == 0 && a_row("I-menubar/hotkey") && g_anrview == 2 && g_arview[1] == 2 &&
              a_ku(0x45u, 0x12u, PDOS_EVF_A) == 0,
          "e: the row with that hotkey highlighted, nothing chosen");
    g_abox.sel = -1;
    CHECK(a_kd(AK_DOWN, PDOS_EVF_A) == 0 && g_anrview == 3 && g_arview[2] == 0 && a_ku(0x28u, 0x150u, PDOS_EVF_A) == 0,
          "Down with none highlighted: row 0 (R:1D05:020B..0214)");
    g_abox.sel = 1;
    n = a_kd(AK_RET, PDOS_EVF_A);
    CHECK(n == 2 && a_row("I-menubar/choose") && a_ev(0, HOST_EV_LBUTTONDOWN, 0u, 0u, 503, 600) &&
              g_aout[0].buttons == 1u && a_ev(1, HOST_EV_LBUTTONUP, 0u, 0u, 503, 600) &&
              a_ku(0x0Du, 0x1Cu, PDOS_EVF_A) == 0 && a_balanced(),
          "Return: a press and release at the highlighted row's Windows item; its release consumed");
    g_achoice = 2;
    n = a_kd(AK_SPACE, PDOS_EVF_A);
    CHECK(n == 8 && a_row("I-menubar/choose") && a_ev(1, HOST_EV_LBUTTONUP, 0u, 0u, 503, 600) &&
              a_key_is(2, HOST_EV_KEYDOWN, 0x12u, 0x38u, 0u) && a_key_is(6, HOST_EV_KEYDOWN, 'O', 0x18u, 0x806Fu) &&
              g_areopens == 1 && a_ku(0x20u, 0x39u, PDOS_EVF_A) == 0 && a_balanced(),
          "Space on an Options row: its item, then the popup opened again (ruling 4)");
    g_achoice = 0;
    n = a_kd(AK_RET, PDOS_EVF_A);
    CHECK(n == 2 && a_key_is(0, HOST_EV_KEYDOWN, 0x12u, 0x38u, 0u) && a_key_is(1, HOST_EV_KEYUP, 0x12u, 0x38u, 0u) &&
              a_ku(0x0Du, 0x1Cu, PDOS_EVF_A) == 0 && a_balanced(),
          "Return on a row without a command or with none highlighted: Alt down and up (the menu ends, R:1D05:0337)");
    g_achoice = -1;
    CHECK(a_kd(AK_RET, PDOS_EVF_A) == 0 && a_row("I-menubar/choose") && a_ku(0x0Du, 0x1Cu, PDOS_EVF_A) == 0,
          "Return on a disabled row: nothing (R:1D05:0377)");
    n = a_kd(AK_ESC, PDOS_EVF_A);
    CHECK(n == 2 && a_row("I-menubar/escape") && a_key_is(0, HOST_EV_KEYDOWN, 0x12u, 0x38u, 0u) &&
              a_key_is(1, HOST_EV_KEYUP, 0x12u, 0x38u, 0u) && a_ku(0x1Bu, 0x01u, PDOS_EVF_A) == 0 && a_balanced(),
          "Escape: Alt down and up (the menu ends, R:1D05:0392)");
    CHECK(a_kd(0x25u, 0x14Bu, 0u, PDOS_EVF_A) == 0 && a_row("I-menubar/key") && a_ku(0x25u, 0x14Bu, PDOS_EVF_A) == 0 &&
              a_kd(0x12u, 0x38u, 0u, PDOS_EVF_A) == 0 && a_row("I-menubar/dead") &&
              a_kd(AK_G, PDOS_EVF_A) == 0 && a_row("I-menubar/dead") && a_ku(0x47u, 0x22u, PDOS_EVF_A) == 0 &&
              a_ku(0x12u, 0x38u, PDOS_EVF_A) == 0 && a_balanced(),
          "Left (the loop's bar move), a lone Alt and Alt+G in a drop-down: consumed");
    CHECK(a_send(HOST_EV_RBUTTONDOWN, 0u, 0u, 0u, 310, 125, 2u, PDOS_EVF_A) == 0 && a_row("I-menubar/rpress") &&
              a_send(HOST_EV_RBUTTONUP, 0u, 0u, 0u, 310, 125, 0u, PDOS_EVF_A) == 0 && a_balanced(),
          "the right button in a drop-down: consumed with its release (DOS's help flag)");
    /* I-menubar/title: a press on the bar out of the loop opens the menu of its DOS zone; ORDERS without a unit none */
    ad_setup(PDOS_AS_PLAY, PDOS_AC_WAIT, -1);
    CHECK(a_send(HOST_EV_MOUSEMOVE, 0u, 0u, 0u, 90, 8, 0u, PDOS_EVF_A) == 1 &&
              a_ev(0, HOST_EV_MOUSEMOVE, 0u, 0u, 90, 8),
          "I-play: a hover over the bar unchanged (no menu loop)");
    n = a_send(HOST_EV_LBUTTONDOWN, 0u, 0u, 0u, 100, 8, 1u, PDOS_EVF_A);
    CHECK(n == 1 && a_row("I-menubar/title") && a_ev(0, HOST_EV_LBUTTONDOWN, 0u, 0u, 90, 10) &&
              a_send(HOST_EV_LBUTTONUP, 0u, 0u, 0u, 100, 8, 0u, PDOS_EVF_A) == 1 && a_balanced(),
          "a press on the ORDERS zone with an active unit: at the Orders title");
    g_aorders = 0;
    CHECK(a_send(HOST_EV_LBUTTONDOWN, 0u, 0u, 0u, 100, 8, 1u, PDOS_EVF_A) == 0 && a_row("I-play/dead") &&
              a_send(HOST_EV_LBUTTONUP, 0u, 0u, 0u, 100, 8, 0u, PDOS_EVF_A) == 0 && a_balanced(),
          "without an active unit: the press consumed with its release (R:1C84:01E0..01F0)");
    /* I-menu on frame 2 (an A box) and case 13 */
    ad_setup(PDOS_AS_RMENU, PDOS_AC_READY, 0);
    CHECK(a_send(HOST_EV_LBUTTONDOWN, 0u, 0u, 0u, 120, ay(1), 1u, PDOS_EVF_A) == 0 && a_row("I-menu/press") &&
              g_anrview == 1 && g_arview[0] == 1 &&
              a_send(HOST_EV_MOUSEMOVE, 0u, 0u, 0u, 120, ay(2), 1u, PDOS_EVF_A) == 0 && g_anrview == 2 && g_arview[1] == 2,
          "I-menu on frame 2: the press and a move highlight the A box's rows (frame-2 hit geometry)");
    n = a_send(HOST_EV_LBUTTONUP, 0u, 0u, 0u, 120, ay(2), 0u, PDOS_EVF_A);
    CHECK(n == 3 && a_row("I-menu/release") && a_ev(1, HOST_EV_LBUTTONDOWN, 0u, 0u, 1000 + PDOS_I5_C, 0x203) &&
              g_apn == 1 && g_aps[0].pred == PDOS_PR_MZ_SEL && g_aps[0].arg == 2 && a_balanced(),
          "its release in row 2: a click on core item 2's control, Return queued");
    ad_setup(PDOS_AS_RMENU, PDOS_AC_READY, 0);
    (void)a_send(HOST_EV_LBUTTONDOWN, 0u, 0u, 0u, 120, ay(1), 1u, PDOS_EVF_A);
    CHECK(a_send(HOST_EV_MOUSEMOVE, 0u, 0u, 0u, 120, ay(2), 1u, PDOS_EVF_LAYER) == 0 &&
              a_send(HOST_EV_LBUTTONUP, 0u, 0u, 0u, 120, ay(2), 0u, PDOS_EVF_LAYER) == 0 &&
              a_row("I-menu/release-outside") && g_apn == 0 && g_apstarts == 0 && a_balanced(),
          "case 13 (C.15.4): a drag from an A box's row released over the map layer (frame 3): no click, consumed");
    ad_setup(PDOS_AS_RMENU, PDOS_AC_READY, 0);
    (void)a_send(HOST_EV_LBUTTONDOWN, 0u, 0u, 0u, 120, ay(1), 1u, PDOS_EVF_N);
    CHECK(a_send(HOST_EV_LBUTTONUP, 0u, 0u, 0u, 120, ay(1), 0u, PDOS_EVF_A) == 0 && a_row("I-menu/release-outside") &&
              a_balanced(),
          "an N box's drag released on frame 2 (a switch between): outside every row");
    /* the message box: a button row's release clicks the button */
    ad_setup(PDOS_AS_AMSG, PDOS_AC_WAIT, 0);
    (void)a_send(HOST_EV_LBUTTONDOWN, 0u, 0u, 0u, 120, ay(3), 1u, PDOS_EVF_A);
    CHECK(g_anrview == 1 && g_arview[0] == 3 && g_arview_hwnd == 0x1F0u, "I-menu: a message box's drag highlight");
    n = a_send(HOST_EV_LBUTTONUP, 0u, 0u, 0u, 120, ay(1), 0u, PDOS_EVF_A);
    CHECK(n == 3 && a_row("I-menu/msgbox-release") && a_ev(0, HOST_EV_MOUSEMOVE, 0u, 0u, 1000 + PDOS_I5_C, 0x202) &&
              a_ev(1, HOST_EV_LBUTTONDOWN, 0u, 0u, 1000 + PDOS_I5_C, 0x202) &&
              a_ev(2, HOST_EV_LBUTTONUP, 0u, 0u, 1000 + PDOS_I5_C, 0x202) && g_apn == 0 && a_balanced(),
          "the release in row 1: a click on button 0x202 (its control rectangle)");
    ad_setup(PDOS_AS_AMSG, PDOS_AC_WAIT, 0);
    (void)a_send(HOST_EV_LBUTTONDOWN, 0u, 0u, 0u, 120, ay(1), 1u, PDOS_EVF_A);
    CHECK(a_send(HOST_EV_LBUTTONUP, 0u, 0u, 0u, 20, 20, 0u, PDOS_EVF_A) == 0 && a_row("I-menu/msgbox-other") &&
              a_kd(AK_ESC, PDOS_EVF_A) == 1 && a_row("I-menu/msgbox-key") && a_ku(0x1Bu, 0x01u, PDOS_EVF_A) == 1 &&
              a_balanced(),
          "the release outside: consumed; Escape passes (the box's own: no Cancel row)");
    /* dialog 145's Help: Alt+H and the right button click it; without it they are consumed */
    g_ahelp_next = 1;
    ad_setup(PDOS_AS_RMENU, PDOS_AC_READY, 0);
    (void)a_kd(0x12u, 0x38u, 0u, PDOS_EVF_WINDOWS);
    n = a_kd(AK_H, PDOS_EVF_A);
    CHECK(n == 3 && a_row("I-menu/help") && a_ev(1, HOST_EV_LBUTTONDOWN, 0u, 0u, 1000 + PDOS_I5_C, 0x1C5),
          "I-menu: Alt+H on a box of dialog 145 (frame 2): a click on its Help button");
    CHECK(a_ku(0x48u, 0x23u, PDOS_EVF_A) == 0 && a_ku(0x12u, 0x38u, PDOS_EVF_WINDOWS) == 1 && a_balanced(),
          "its releases");
    ad_setup(PDOS_AS_RMENU, PDOS_AC_READY, 0);
    (void)a_kd(0x12u, 0x38u, 0u, PDOS_EVF_WINDOWS);
    CHECK(a_kd(AK_H, PDOS_EVF_N) == 0 && a_row("I-menu/alt-right") && a_ku(0x48u, 0x23u, PDOS_EVF_N) == 0 &&
              a_kd(AK_V, PDOS_EVF_N) == 0 && a_row("I-menu/alt-right") && a_ku(0x56u, 0x2Fu, PDOS_EVF_N) == 0 &&
              a_ku(0x12u, 0x38u, PDOS_EVF_WINDOWS) == 1 && a_balanced(),
          "without a Help button Alt+H is consumed; Alt+V on a MenuZ box consumed (no posted path to command 109)");
    /* O1 (the orchestrator's direction of 2026-10-16): Escape on a box whose caller's -1 is a core item's choice */
    g_aesc_next = 3;                    /* a rate menu opened on row 3 (the current rate), the bar moved to row 1 */
    ad_setup(PDOS_AS_RMENU, PDOS_AC_READY, 1);
    n = a_kd(AK_ESC, PDOS_EVF_A);
    CHECK(n == 3 && a_row("I-menu/escape-row") && a_item_click(0, 3) && g_apn == 1 &&
              g_aps[0].pred == PDOS_PR_MZ_SEL && g_aps[0].arg == 3 && a_ku(0x1Bu, 0x01u, PDOS_EVF_A) == 0 &&
              a_balanced(),
          "I-menu/escape-row (O1): Escape clicks core item 3 (the row selected at the opening), Return queued once "
          "the core's selection is 3; its release consumed");
    g_aesc_next = 0;
    ad_setup(PDOS_AS_RMENU, PDOS_AC_READY, 1);
    n = a_kd(AK_ESC, PDOS_EVF_N);
    CHECK(n == 3 && a_row("I-menu/escape-row") && a_item_click(0, 0) && g_apn == 1 && g_aps[0].arg == 0 &&
              a_ku(0x1Bu, 0x01u, PDOS_EVF_N) == 0 && a_balanced(),
          "the same on the N canvas: item 0 (revolution or quit: never item 1)");
    ad_setup(PDOS_AS_RMENU, PDOS_AC_READY, 1);
    CHECK(a_kd(AK_ESC, PDOS_EVF_A) == 1 && a_row("I-menu/return-escape") && g_apn == 0 &&
              a_ku(0x1Bu, 0x01u, PDOS_EVF_A) == 1 && a_balanced(),
          "a box without a proven equivalence: Escape passes (I-menu/return-escape)");
    g_aesc_next = 2;
    ad_setup(PDOS_AS_RMENU, PDOS_AC_WAIT, 1);
    CHECK(a_kd(AK_ESC, PDOS_EVF_A) == 1 && a_row("I-menu/wait") && g_apn == 0 && a_ku(0x1Bu, 0x01u, PDOS_EVF_A) == 1 &&
              a_balanced(),
          "while the box's MenuZ is not in its input loop: the key passes (I-menu/wait)");
    g_aesc_next = 2;
    ad_setup(PDOS_AS_RMENU, PDOS_AC_READY, 1);
    (void)a_kd(0x12u, 0x38u, 0u, PDOS_EVF_WINDOWS);
    CHECK(a_kd(AK_ESC, PDOS_EVF_A) == 0 && a_row("I-menu/alt-right") && a_ku(0x1Bu, 0x01u, PDOS_EVF_A) == 0 &&
              a_ku(0x12u, 0x38u, PDOS_EVF_WINDOWS) == 1 && a_balanced(),
          "Alt+Escape: an Alt key on the box, consumed (not the caller's -1)");
    /* the pure rule (pdos_reskin.h) */
    CHECK(pdos_r_escape_item(PDOS_R_ESC_RATE, 4) == 4 && pdos_r_escape_item(PDOS_R_ESC_RATE, 0) == 0 &&
              pdos_r_escape_item(PDOS_R_ESC_RATE, -1) == -1 && pdos_r_escape_item(PDOS_R_ESC_NOT1, 0) == 0 &&
              pdos_r_escape_item(PDOS_R_ESC_NOT1, 1) == 0 && pdos_r_escape_item(PDOS_R_ESC_NOT1, -1) == 0 &&
              pdos_r_escape_item(PDOS_R_ESC_NOT1, 2) == 2 && pdos_r_escape_item(PDOS_R_ESC_NONE, 0) == -1,
          "pdos_r_escape_item: RATE the opening row (-1 unknown), NOT1 the opening row unless item 1 or unknown (then "
          "item 0), NONE -1");
}

static void adapt_filter(void)
{
    adapt_rows();
    adapt_aframe();                     /* extension D6f */
    adapt_rmenu();
    adapt_setup();
    adapt_unfocused();                  /* extension D5K */
    adapt_text_wait();
    adapt_custom();
    adapt_fame();                       /* extension D5f */
    adapt_report_info();                /* extension D7b */
    adapt_city();                       /* extension D7d */
    adapt_space();                      /* extension D7l */
    adapt_rlist();                      /* extension D7f */
    adapt_pedia();                      /* extension D7h */
    adapt_pairing();
    adapt_frames();
    pdos_adapt_set_hooks(NULL);
    pdos_adapt_set_pend(NULL);
    pdos_adapt_reset();
}

/* ---- the filter stage (draft A 10.1; CIV_OBSERVER only) ------------------------------------------ */
#if CIV_OBSERVER
static int g_n_note;
static int g_n_adapt;
static int g_n_ring;
static int g_n_rel;
static int g_note_ret;
static int g_rel_one;

static int d_note(const HostEvent *ev)
{
    (void)ev;
    g_n_note++;
    return g_note_ret;
}

static int d_adapt(const HostEvent *ev, HostEvent *out, int max)
{
    g_n_adapt++;
    if (max < 1) {
        return 0;
    }
    out[0] = *ev;
    out[0].x = (int16_t)(ev->x + 1000);
    return 1;
}

static int d_rel(HostEvent *out, int max, uint64_t now_us)
{
    (void)now_us;
    g_n_rel++;
    if (!g_rel_one || max < 1) {
        return 0;
    }
    memset(&out[0], 0, sizeof out[0]);
    out[0].type = HOST_EV_CHAR;
    out[0].ch = 'z';
    return 1;
}

static int d_ring(const HostEvent *ev, HostEvent *out, int max)
{
    g_n_ring++;
    if (max < 1) {
        return 0;
    }
    out[0] = *ev;
    out[0].y = (int16_t)(ev->y + 2000);
    return 1;
}

static HostEvent ev_of(uint16_t type, uint8_t frame)
{
    HostEvent e;
    memset(&e, 0, sizeof e);
    e.type = type;
    e.vk = 0x41u;
    e.scan = 0x1Eu;
    e.ch = 0x8061u;
    e.x = 12;
    e.y = 34;
    e.buttons = 1u;
    e.frame = frame;
    return e;
}

static int same(const HostEvent *a, const HostEvent *b)
{
    return a->type == b->type && a->vk == b->vk && a->scan == b->scan && a->ch == b->ch &&
           a->x == b->x && a->y == b->y && a->buttons == b->buttons && a->frame == b->frame;
}

/* the same event as frame 0 (area C's filter stage returns Windows-form events) */
static int same0(const HostEvent *a, const HostEvent *b)
{
    HostEvent c = *b;
    c.frame = 0u;
    return same(a, &c);
}

/* D4c2: a state source for the pending translations (the core's MenuZ in its key poll at selection 1) */
static void pend_state(PdosPendState *s)
{
    s->known = (1u << PDOS_PR_NONE) | (1u << PDOS_PR_MZ_READY) | (1u << PDOS_PR_MZ_SEL);
    s->scene = PDOS_CS_TITLE;
    s->mz_active = 1u;
    s->mz_ready = 1u;
    s->mz_kind = PDOS_MZ_TITLE;
    s->mz_sel = 1;
}

/* MODERN-30: a hidden profile never takes the visible graphics' presses.  The SNES profile's view follows the core
 * while it is hidden (O6); its message box over the core's dialogs took every press inside a MenuZ box of the Windows
 * and Modern graphics but on a core button (the user's report of 2026-11-06: a click on an option did nothing) */
static void snes_hidden(void)
{
    static const uint16_t types[4] = {HOST_EV_LBUTTONDOWN, HOST_EV_RBUTTONDOWN, HOST_EV_LBUTTONUP,
                                      HOST_EV_RBUTTONUP};
    static const uint8_t frames[3] = {PI_FRAME_WINDOWS, PI_FRAME_LAYER, PI_FRAME_MODERN};
    HostEvent e;
    int k, f, v;
    for (f = 0; f < 3; f++) {
        for (k = 0; k < 4; k++) {
            int up = k >= 2;
            memset(&e, 0, sizeof e);
            e.type = types[k];
            e.frame = frames[f];
            e.x = 575;
            e.y = 374;
            CHECK(psnes_dialog_input(0, PSNES_VIEW_PLAY, &e) == up,
                  "the hidden SNES graphics: a %s of frame %d is %s (MODERN-30)\n", up ? "release" : "press",
                  (int)frames[f], up ? "looked at (it ends a taken press)" : "the visible graphics' own");
            CHECK(psnes_dialog_input(1, PSNES_VIEW_PLAY, &e) == 1,
                  "the SNES graphics shown: their box over the core's dialog takes a %s of frame %d\n",
                  up ? "release" : "press", (int)frames[f]);
        }
    }
    memset(&e, 0, sizeof e);
    e.type = HOST_EV_LBUTTONDOWN;
    e.frame = PI_FRAME_SNES;
    CHECK(psnes_dialog_input(1, PSNES_VIEW_PLAY, &e) == 0, "the SNES pages' own frame: not the box's\n");
    e.frame = PI_FRAME_WINDOWS;
    for (v = PSNES_VIEW_CORE; v <= PSNES_VIEW_ENDING; v++) {
        if (v != PSNES_VIEW_PLAY) {
            CHECK(psnes_dialog_input(1, v, &e) == 0 && psnes_dialog_input(0, v, &e) == 0,
                  "view %d: no box over the core's dialog\n", v);
        }
    }
}

static void filter(void)
{
    static const PiDispatch d = {d_note, d_adapt, d_rel, d_ring};
    HostEvent out[PI_MAX_OUT];
    HostEvent e;
    uint16_t t;
    int ok = 1;
    int n;
    uint32_t p0;
    setup();
    present_input_set_dispatch(&d);
    g_n_note = g_n_adapt = g_n_ring = g_n_rel = 0;
    g_note_ret = 0;
    g_rel_one = 0;
    p0 = pdos_seq_presses();
    for (t = HOST_EV_KEYDOWN; t <= HOST_EV_QUIT; t++) {
        uint8_t f;
        for (f = 0u; f <= 3u; f = (uint8_t)(f + 3u)) {
            e = ev_of(t, f);
            n = present_input_filter(&e, out, PI_MAX_OUT);
            ok = ok && n == 1 && same(&out[0], &e);
        }
    }
    CHECK(ok && g_n_note == 0 && g_n_adapt == 0 && g_n_ring == 0,
          "frames 0 and 3: the identity for every event kind (I2); no note without the DOS profile");
    CHECK(pdos_seq_presses() - p0 == 4u,
          "D4b4: the key and left-button presses returned for posting are noted to the DOS sequencer "
          "(pdos_seq_note_press; 2 kinds x 2 frames: %u)",
          (unsigned)(pdos_seq_presses() - p0));
    e = ev_of(HOST_EV_LBUTTONDOWN, 1u);
    n = present_input_filter(&e, out, PI_MAX_OUT);
    CHECK(n == 1 && out[0].x == 1012 && g_n_adapt == 1, "frame 1: area C's adapter");
    e = ev_of(HOST_EV_KEYDOWN, 2u);
    n = present_input_filter(&e, out, PI_MAX_OUT);
    CHECK(n == 1 && out[0].x == 1012 && g_n_adapt == 2, "frame 2: area C's adapter");
    e = ev_of(HOST_EV_LBUTTONUP, 4u);
    n = present_input_filter(&e, out, PI_MAX_OUT);
    CHECK(n == 1 && out[0].y == 2034 && g_n_ring == 1, "frame 4: area D's ring translation");
    CHECK(pdos_seq_presses() - p0 == 6u, "the adapter's returned presses are noted too");
    e = ev_of(HOST_EV_KEYDOWN, 9u);  /* past PI_FRAME_MODERN (MODERN-16) */
    n = present_input_filter(&e, out, PI_MAX_OUT);
    CHECK(n == 0 && present_input_unknown() == 1u && pdos_seq_presses() - p0 == 6u,
          "an unknown frame: consumed and counted (no press noted)");
    CHECK(present_input_filter(&e, out, 0) == 0, "no room: nothing");
    CHECK(present_input_release(out, PI_MAX_OUT) == 0 && g_n_rel == 0,
          "the release (I4): nothing without the DOS profile");
    /* the DOS profile registered: area C's note for frames 0, 3 and 4 (C-11, RV2-5) */
    present_frame_init(&g_tf, 640, 480);
    present_profile_register(PRESENT_PROFILE_DOS, &g_tp);
    g_n_note = g_n_adapt = g_n_ring = 0;
    e = ev_of(HOST_EV_KEYUP, 0u);
    n = present_input_filter(&e, out, PI_MAX_OUT);
    CHECK(n == 1 && same(&out[0], &e) && g_n_note == 1, "frame 0: the note, then the identity");
    e = ev_of(HOST_EV_MOUSEMOVE, 3u);
    n = present_input_filter(&e, out, PI_MAX_OUT);
    CHECK(n == 1 && same(&out[0], &e) && g_n_note == 2, "frame 3: the note, then the identity");
    e = ev_of(HOST_EV_LBUTTONDOWN, 4u);
    n = present_input_filter(&e, out, PI_MAX_OUT);
    CHECK(n == 1 && out[0].y == 2034 && g_n_note == 3 && g_n_ring == 1,
          "frame 4: the note, then the ring translation");
    e = ev_of(HOST_EV_KEYDOWN, 1u);
    n = present_input_filter(&e, out, PI_MAX_OUT);
    CHECK(n == 1 && g_n_note == 3 && g_n_adapt == 1, "frames 1 and 2: the adapter, no note");
    g_note_ret = 1;
    e = ev_of(HOST_EV_KEYUP, 0u);
    n = present_input_filter(&e, out, PI_MAX_OUT);
    CHECK(n == 1 && out[0].x == 1012 && g_n_adapt == 2,
          "a later part of an action C decided (the note 1): to the adapter, not the identity");
    e = ev_of(HOST_EV_LBUTTONUP, 4u);
    n = present_input_filter(&e, out, PI_MAX_OUT);
    CHECK(n == 1 && out[0].x == 1012 && g_n_ring == 1 && g_n_adapt == 3,
          "and on frame 4: to the adapter, not the ring");
    g_note_ret = 0;
    g_rel_one = 1;
    n = present_input_release(out, PI_MAX_OUT);
    CHECK(n == 1 && out[0].type == HOST_EV_CHAR && out[0].ch == 'z' && g_n_rel == 1,
          "the release with the DOS profile: area C's pending translations");
    /* the defaults (extension D4c1 replaced D3's stubs): area C's filter stage, here on a synthetic scene
     * without a D4 row (pdos_adapt.h's hooks) */
    present_input_set_dispatch(NULL);
    ad_setup(PDOS_AS_NONE, PDOS_AC_READY, -1);
    e = ev_of(HOST_EV_KEYDOWN, 2u);
    n = present_input_filter(&e, out, PI_MAX_OUT);
    CHECK(n == 1 && same0(&out[0], &e) && pdos_adapt_last_row() != NULL &&
              strcmp(pdos_adapt_last_row()->id, "I-pass/key") == 0,
          "the default adapter (D4c1) passes frame 2 as frame 0 (extension D6f: the A canvas's I-pass/key outside "
          "play; C.12.1)");
    e = ev_of(HOST_EV_KEYUP, 2u);
    n = present_input_filter(&e, out, PI_MAX_OUT);
    CHECK(n == 1 && same0(&out[0], &e), "and its release");
    e = ev_of(HOST_EV_KEYDOWN, 1u);
    n = present_input_filter(&e, out, PI_MAX_OUT);
    CHECK(n == 1 && same0(&out[0], &e) && pdos_adapt_last_row() != NULL &&
              strcmp(pdos_adapt_last_row()->id, "I-none/key") == 0,
          "frame 1 in an N scene without a D4 row: passed as frame 0 (I-none/key)");
    e = ev_of(HOST_EV_KEYUP, 1u);
    n = present_input_filter(&e, out, PI_MAX_OUT);
    CHECK(n == 1 && same0(&out[0], &e), "and its release");
    p0 = pdos_seq_presses();
    e = ev_of(HOST_EV_LBUTTONDOWN, 1u);
    CHECK(present_input_filter(&e, out, PI_MAX_OUT) == 0 && pdos_seq_presses() == p0,
          "a frame-1 press there: consumed (I-none/press), no press noted");
    e = ev_of(HOST_EV_LBUTTONUP, 0u);
    CHECK(present_input_filter(&e, out, PI_MAX_OUT) == 0,
          "its release on frame 0 (a switch or a focus loss between): the note routes it, consumed (C-11)");
    e = ev_of(HOST_EV_LBUTTONDOWN, 4u);
    CHECK(present_input_filter(&e, out, PI_MAX_OUT) == 0,
          "the default ring translation (M: pmap_filter_ring) consumes without a small map");
    e = ev_of(HOST_EV_LBUTTONUP, 4u);
    (void)present_input_filter(&e, out, PI_MAX_OUT);
    e = ev_of(HOST_EV_KEYDOWN, 0u);
    n = present_input_filter(&e, out, PI_MAX_OUT);
    CHECK(n == 1 && same(&out[0], &e) && present_input_release(out, PI_MAX_OUT) == 0,
          "the note answers 0 for a press decided elsewhere (the identity); no translation pending: the "
          "release gives nothing (the default release, D4b4's Birth auto-continue, off)");
    e = ev_of(HOST_EV_KEYUP, 0u);
    (void)present_input_filter(&e, out, PI_MAX_OUT);
    /* extension D4c2: the default pending release is area C's pending translations (pdos_pend_release, which
     * calls D4b4's auto-continue in turn), and a frame-0 user action reaching the note cancels them (C.13.4) */
    {
        PdosStep st;
        uint64_t now = w16q_now_us();
        memset(&st, 0, sizeof st);
        st.pred = PDOS_PR_MZ_SEL;
        st.arg = 1;
        st.n = 1u;
        st.act[0].kind = PDOS_A_RETURN;
        pdos_adapt_set_pend(pdos_pend_ops());
        pdos_pend_reset();
        pdos_pend_set_state(pend_state);
        CHECK(pdos_pend_start(&st, 1, 0u, now) == 1 && present_input_release(out, PI_MAX_OUT) == 0 &&
                  present_input_release(out, PI_MAX_OUT) == 2 && out[0].type == HOST_EV_KEYDOWN && out[0].vk == 0x0Du &&
                  out[0].frame == 0u && out[1].type == HOST_EV_KEYUP && !pdos_pend_active()->active,
              "D4c2: the default release gives a waiting step at the sync after its start (I4, C.13.2), frame 0");
        CHECK(present_input_release(out, PI_MAX_OUT) == 0, "and nothing afterwards (the auto-continue off)");
        (void)pdos_pend_start(&st, 1, 0u, now);
        e = ev_of(HOST_EV_KEYDOWN, 0u);
        n = present_input_filter(&e, out, PI_MAX_OUT);
        CHECK(n == 1 && same(&out[0], &e) && !pdos_pend_active()->active && present_input_release(out, PI_MAX_OUT) == 0,
              "a frame-0 key press through the filter stage: the identity, and the note cancels the waiting step "
              "(C.13.4); nothing released");
        e = ev_of(HOST_EV_KEYUP, 0u);
        (void)present_input_filter(&e, out, PI_MAX_OUT);
        pdos_pend_set_state(NULL);
        pdos_pend_reset();
    }
    pdos_adapt_set_hooks(NULL);
    pdos_adapt_set_pend(NULL);
    pdos_adapt_reset();
    present_profile_register(PRESENT_PROFILE_DOS, NULL);
    present_frame_free(&g_tf);
}
#endif

/* ---- the player's switch and the refusal cadence (draft A 10.2, 11; RV1-8) ------------------------ */
static void cadence(void)
{
    uint32_t m0;
    uint32_t b0;
    setup();
    m0 = hh_message_count;
    b0 = hh_beep_count;
    CHECK(present_player_profile(PRESENT_PROFILE_TOGGLE) == -1 && hh_message_count == m0 + 1u &&
              hh_beep_count == b0 && present_player_refusals() == 1u,
          "the run's first refusal: one message");
#if CIV_OBSERVER
    CHECK(strstr(hh_last_message, "choose Graphics > \"Locate DOS files\x85\" in the window menu; the "
                                  "DOS graphics become available the next time civ64 starts.") != NULL,
          "its text: the store's message and the Locate hint (HM: the Graphics submenu) (%s)", hh_last_message);
#else
    CHECK(strcmp(hh_last_message, "The DOS graphics are not in this build.") == 0,
          "its text under CIV_OBSERVER 0 (%s)", hh_last_message);
#endif
    CHECK(present_player_profile(PRESENT_PROFILE_TOGGLE) == -1 && hh_message_count == m0 + 1u &&
              hh_beep_count == b0 + 1u,
          "a later refusal: a beep");
    CHECK(present_player_profile(PRESENT_PROFILE_DOS) == -1 && hh_message_count == m0 + 1u &&
              hh_beep_count == b0 + 2u,
          "the menu's DOS item refused: a beep");
    CHECK(present_player_profile(PRESENT_PROFILE_WINDOWS) == 1 && present_profile_pending() == -1,
          "the Windows profile already: nothing");
    setup();
    CHECK(present_player_refusals() == 0u, "a new run (present_reset): the cadence starts again");
    CHECK(present_player_profile(PRESENT_PROFILE_TOGGLE) == -1 && hh_message_count == m0 + 2u,
          "its first refusal: a message again");
#if CIV_OBSERVER
    present_set_dos_located(1);           /* extension HM: a Locate recorded the DOS files in this run */
    setup();
    CHECK(present_player_profile(PRESENT_PROFILE_DOS) == -1 && hh_message_count == m0 + 3u &&
              strstr(hh_last_message, "The DOS files you located are used from the next start: restart civ64 "
                                      "to use the DOS graphics.") != NULL &&
              strstr(hh_last_message, "Locate DOS files") == NULL,
          "HM: the DOS files located in this run: the first refusal says to restart civ64 (%s)", hh_last_message);
    present_set_dos_located(0);
    present_set_locate_hint(" To use them, choose \"Options\x85\".");   /* the Windows back end's */
    setup();
    CHECK(present_player_profile(PRESENT_PROFILE_DOS) == -1 && hh_message_count == m0 + 4u &&
              strstr(hh_last_message, " To use them, choose \"Options\x85\".") != NULL &&
              strstr(hh_last_message, "Locate DOS files") == NULL,
          "the back end's hint replaces the window menu's (%s)", hh_last_message);
    present_set_locate_hint(NULL);
#endif
    /* accepted switches */
    present_frame_init(&g_tf, 640, 480);
    present_profile_register(PRESENT_PROFILE_DOS, &g_tp);
    m0 = hh_message_count;
    b0 = hh_beep_count;
    CHECK(present_player_profile(PRESENT_PROFILE_TOGGLE) == 0 &&
              present_profile_pending() == PRESENT_PROFILE_DOS &&
              present_profile_visible() == PRESENT_PROFILE_WINDOWS,
          "the chord: a request for the DOS profile, applied at the next tick");
    CHECK(present_player_profile(PRESENT_PROFILE_TOGGLE) == 0 && present_profile_pending() == -1 &&
              present_profile_visible() == PRESENT_PROFILE_WINDOWS,
          "again before the tick: the request withdrawn");
    CHECK(present_player_profile(PRESENT_PROFILE_DOS) == 0 &&
              present_profile_pending() == PRESENT_PROFILE_DOS &&
              present_player_profile(PRESENT_PROFILE_DOS) == 1,
          "the menu's DOS item: requested; again: nothing");
    present_tick_at(1000000u);
    CHECK(present_profile_visible() == PRESENT_PROFILE_DOS && present_profile_pending() == -1 &&
              present_player_profile(PRESENT_PROFILE_DOS) == 1,
          "the tick switched; the DOS item now: nothing");
    CHECK(present_player_profile(PRESENT_PROFILE_TOGGLE) == 0 &&
              present_profile_pending() == PRESENT_PROFILE_WINDOWS && hh_message_count == m0 &&
              hh_beep_count == b0,
          "the chord: back to Windows requested; no message or beep for accepted switches");
    present_profile_register(PRESENT_PROFILE_DOS, NULL);
    present_frame_free(&g_tf);
    present_reset();
}

int main(int argc, char **argv)
{
    (void)argv;
    if (argc < 3) {
        fprintf(stderr, "usage: test_input <gamedata> <outdir>\n");
        return 2;
    }
    alt_rule();
    hold_rule();
    host_shortcut();
    ux4_keypad();                         /* extension UX4 */
    ux4b_home();                          /* extension UX4b */
    keypad_nav();                         /* KEYPAD-NAV */
    mouse_rules();
    latch();
    stamping();
#if CIV_OBSERVER
    filter();
    snes_hidden();                        /* MODERN-30 */
#endif
    adapt_filter();
    cadence();
    present_reset();
    printf("test_input: %s (%d checks, %d failures)\n", g_fail ? "FAIL" : "PASS", g_checks, g_fail);
    return g_fail ? 1 : 0;
}
