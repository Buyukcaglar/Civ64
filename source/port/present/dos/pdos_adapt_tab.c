/*
 * pdos_adapt_tab.c - the DOS profile's adapter rows for extension D4 (I-intro, I-title, I-birth and the
 * frame-1 rows of the scenes without a row yet; design docs/verify/ext-d1-draft-C.md C.12.4..C.12.6, C.12.9;
 * extension D4c1) and extension D5b's I-menu rows for a core MenuZ's re-skinned menu box (C.12.5; draft B
 * 11.4) and extension D5c's I-setup rows for the DOS setup pages (C.12.7, C.13.6 example 4; pdos_scn_setup.h) and
 * extension D5d's I-text rows (the name pages) and I-wait rows (dialog 151; C.12.7, C.14.3; pdos_scn_init.h) and
 * extension D5e's I-custom rows (Customize World, dialog 143) and the help screen's I-wait rows (pdos_scn_custom.h)
 * and extension D6f's rows of the A canvas (frame 2: I-play, I-menubar, I-pass, I-menu on an A box and its message
 * boxes; C.12.8) and I-menu's help row (dialog 145), and extension D7f's I-menu list rows (the DOS list, production,
 * buy and unit stack boxes, I-stack's too, pdos_rdlg.h; the city-name entry takes I-text's rows), and extension D7h's
 * I-pedia rows (the DOS Civilopedia's index and entry pages, pdos_scn_pedia.h).
 * Data only: pdos_adapt.c takes the first row whose scene, core state and DOS-form action
 * match a user action on the N canvas (frame 1) or, since D6f, on the A canvas (frame 2).  gen/dos/adapters.py generates DOS-PROFILE.md 1.7.2 from
 * these rows and checks the document against them (ADAPT_OK).  The texts name DOS listing addresses
 * (R:, O2:, O7:) and the core's functions by name; Windows addresses stay in the comments (the document
 * is gen/obs_tables.py's input).  Portable C.
 */
#include <stddef.h>
#include <stdint.h>

#include "pdos_adapt.h"
#include "pdos_mouse.h"
#include "pdos_seq.h"

#define K PDOS_ARG_K
#define ROW(id, scene, core, action, decision, view, i5, q, dos, win, ev, rec)                              \
    {id, scene, core, action, decision, view, i5, q, (uint8_t)(sizeof(q) / sizeof((q)[0])), dos, win, ev, rec}

/* ---- the step sequences (C.12.6; I4 for every step after a waiting one) ---------------------------------- */
static const PdosStepT q_none[1] = {{PDOS_PR_NONE, 0, 0, {0}}};
/* the core's title item k chosen at once: its letter selects it, Return chooses (C.12.5: the letter and Return
 * travel through the same key queue in order, so one step) */
static const PdosStepT q_now_letter_return[1] = {{PDOS_PR_NONE, 0, 2, {PDOS_A_LETTER, PDOS_A_RETURN}}};
/* the user's key as the core's intro skip, then item k chosen when the title MenuZ is ready */
static const PdosStepT q_own_ready_letter_return[2] = {{PDOS_PR_NONE, 0, 1, {PDOS_A_OWN}},
                                                       {PDOS_PR_MZ_READY, PDOS_MZ_TITLE, 2,
                                                        {PDOS_A_LETTER, PDOS_A_RETURN}}};
/* item k chosen when the title MenuZ is ready (the user's key consumed) */
static const PdosStepT q_ready_letter_return[1] = {{PDOS_PR_MZ_READY, PDOS_MZ_TITLE, 2,
                                                    {PDOS_A_LETTER, PDOS_A_RETURN}}};
/* item k selected only (the DOS hotkey selects, R:1D05:01C8; the core's letter selects) */
static const PdosStepT q_now_letter[1] = {{PDOS_PR_NONE, 0, 1, {PDOS_A_LETTER}}};
/* a click on item k's control, then Return once the core's selection is k (C.12.5: a click is a mouse
 * message, which the key poll's ranged peek would let a following Return overtake) */
static const PdosStepT q_click_sel_return[2] = {{PDOS_PR_NONE, 0, 1, {PDOS_A_CLICK}},
                                                {PDOS_PR_MZ_SEL, K, 1, {PDOS_A_RETURN}}};
/* a click at the movie window as the core's intro skip, then the same at the ready title */
static const PdosStepT q_movie_ready_click_sel_return[3] = {{PDOS_PR_NONE, 0, 1, {PDOS_A_MOVIE}},
                                                            {PDOS_PR_MZ_READY, PDOS_MZ_TITLE, 1, {PDOS_A_CLICK}},
                                                            {PDOS_PR_MZ_SEL, K, 1, {PDOS_A_RETURN}}};
static const PdosStepT q_ready_click_sel_return[2] = {{PDOS_PR_MZ_READY, PDOS_MZ_TITLE, 1, {PDOS_A_CLICK}},
                                                      {PDOS_PR_MZ_SEL, K, 1, {PDOS_A_RETURN}}};
/* ---- extension D5c (I-setup; C.12.7) ---- */
/* item k selected by a click on its control (the core's letter search takes letters only: the competition's
 * digits) */
static const PdosStepT q_now_click[1] = {{PDOS_PR_NONE, 0, 1, {PDOS_A_CLICK}}};
/* T4 (C.13.6 example 4): the user's key as the core's Birth skip, then item k chosen when the setup MenuZ of step 0
 * is ready (the predicate's step argument is 0) */
static const PdosStepT q_own_ready_setup_letter_return[2] = {{PDOS_PR_NONE, 0, 1, {PDOS_A_OWN}},
                                                             {PDOS_PR_MZ_READY, PDOS_MZ_SETUP, 2,
                                                              {PDOS_A_LETTER, PDOS_A_RETURN}}};
/* T4: a click at the movie window as the core's Birth skip, then the same */
static const PdosStepT q_movie_ready_setup_letter_return[2] = {{PDOS_PR_NONE, 0, 1, {PDOS_A_MOVIE}},
                                                               {PDOS_PR_MZ_READY, PDOS_MZ_SETUP, 2,
                                                                {PDOS_A_LETTER, PDOS_A_RETURN}}};
/* the core at its setup before the difficulty MenuZ's input loop: item k chosen when it is ready */
static const PdosStepT q_ready_setup_letter_return[1] = {{PDOS_PR_MZ_READY, PDOS_MZ_SETUP, 2,
                                                          {PDOS_A_LETTER, PDOS_A_RETURN}}};

#define TB_KEYS (PDOS_AA_ESCAPE | PDOS_AA_ALTKEY | PDOS_AA_RPRESS | PDOS_AA_CHAR)
/* ---- extension D5d (I-text; C.12.7) ---- */
/* the DOS Ins (O23:0599..05D2: a space inserted at the caret, the caret kept): Space, then Left */
static const PdosStepT q_now_space_left[1] = {{PDOS_PR_NONE, 0, 2, {PDOS_A_SPACE, PDOS_A_LEFT}}};
/* the DOS mouse button accepts the field (O23:052E..0535): Return */
static const PdosStepT q_now_return[1] = {{PDOS_PR_NONE, 0, 1, {PDOS_A_RETURN}}};
/* extension D5e: dialog 143's Region k clicked at once (k = 4q + i; 4q + 3 the group's help region); after the fourth
 * question also Return, OK (the click and the key travel through the core's queue in order, so one step) */
static const PdosStepT q_now_region[1] = {{PDOS_PR_NONE, 0, 1, {PDOS_A_REGION}}};
static const PdosStepT q_now_region_return[1] = {{PDOS_PR_NONE, 0, 2, {PDOS_A_REGION, PDOS_A_RETURN}}};
/* ---- extension D6f (I-play, I-menu; C.12.8) ---- */
/* an accelerator's complete pair: Ctrl down, key k down and up, Ctrl up (k: '1'..'9', '0') */
static const PdosStepT q_now_ctrl[1] = {{PDOS_PR_NONE, 0, 1, {PDOS_A_CTRL}}};
/* command k's menu path (k < 10: the bar menu of the title whose commands are k's hundreds): its mnemonic letters,
 * the first with Alt */
static const PdosStepT q_now_menu[1] = {{PDOS_PR_NONE, 0, 1, {PDOS_A_MENU}}};
/* a click on window k's control rectangle (a message box's button, dialog 145's Help button) */
static const PdosStepT q_now_wnd[1] = {{PDOS_PR_NONE, 0, 1, {PDOS_A_WND}}};
/* extension D6fS-b: Return or Space on the deepest drop-down (its highlighted row's item; ruling 4's reopening), and
 * Escape (the menu loop ends) */
static const PdosStepT q_now_dchoose[1] = {{PDOS_PR_NONE, 0, 1, {PDOS_A_DCHOOSE}}};
static const PdosStepT q_now_dend[1] = {{PDOS_PR_NONE, 0, 1, {PDOS_A_DEND}}};

#define ALL_KEYS (PDOS_AA_KEY | PDOS_AA_CHAR)
#define PRESSES (PDOS_AA_LPRESS | PDOS_AA_RPRESS)
#define CHOICES (PDOS_AA_LREL_ROW | PDOS_AA_PORTRAIT | PDOS_AA_LREL_OUT)
#define CUSTOM_Q (PDOS_AS_CUSTOM | PDOS_AS_CUSTOM3)

const PdosAdaptRow pdos_adapt_rows[] = {
    /* ---- I-intro (C.6.2 steps 1..9; C.6.4; DOS-PROFILE row 1) ---- */
    ROW("I-intro/modifier", PDOS_AS_INTRO, PDOS_AC_ANY, PDOS_AA_MOD, PDOS_DEC_CONSUME, PDOS_AV_NONE,
        PDOS_I5_NONE, q_none,
        "a Ctrl, Shift, Alt, Caps Lock, Num Lock or Scroll Lock press, alone or just before another key, in "
        "the pan, the logo wait, the reveal, the hold or the dissolve: alone none is a key for kbhit "
        "(R:2045:2098), so nothing ends",
        "consumed with its repeats and release: no intro skip, and the core's key state never has it down; "
        "the key after it is decided on its own (after Alt an Alt key, no shortcut); a pending translation "
        "stays",
        "O2:04C1, O2:082A, O2:0AF6..0B19 (kbhit, R:2045:2098)",
        "the user's direction on D4-3 (Ctrl and Shift; Alt and the lock keys by a ruling the user accepted; "
        "D4cF); replaces C.20-7's skip key for the DOS profile; the Windows profile keeps it "
        "(F114)"),
    ROW("I-intro/shortcut/core-intro", PDOS_AS_PAN, PDOS_AC_INTRO, PDOS_AA_SHORTCUT, PDOS_DEC_STEPS,
        PDOS_AV_SHORTCUT, PDOS_I5_NONE, q_own_ready_letter_return,
        "N, L, E or C (either case) during the pan with no DOS key pending: read at O2:09D7 as title item "
        "k = 0, 1, 2, 3",
        "the key itself, the core's intro skip (its repeats consumed); then, when the core's title MenuZ is "
        "ready and the user has released any key it presses, core item k's letter and Return",
        "O2:04C1, O2:082A (the loops' key tests), O2:09D7..0A35; PumpMessagesCheckSkipInput (any WM_KEYDOWN), "
        "MenuZSubclassWndProc (a letter selects, WM_CHAR 0Dh chooses)",
        "only during the pan (C.20-4); a Shift before the letter is consumed (I-intro/modifier), so a capital "
        "is the shortcut too (D4cF)"),
    ROW("I-intro/shortcut/core-title", PDOS_AS_PAN, PDOS_AC_READY, PDOS_AA_SHORTCUT, PDOS_DEC_STEPS,
        PDOS_AV_SHORTCUT, PDOS_I5_NONE, q_now_letter_return,
        "N, L, E or C during the pan, the core waiting at its title",
        "core item k's letter and Return at once; the key itself is consumed (I6)",
        "O2:09D7..0A35; MenuZSubclassWndProc", "-"),
    ROW("I-intro/shortcut/core-wait", PDOS_AS_PAN, PDOS_AC_WAIT, PDOS_AA_SHORTCUT, PDOS_DEC_STEPS,
        PDOS_AV_SHORTCUT, PDOS_I5_NONE, q_ready_letter_return,
        "N, L, E or C during the pan, the core between its intro and its title's input loop",
        "the key consumed; core item k's letter and Return when the title MenuZ is ready",
        "O2:09D7..0A35; MenuZ flushes its input before its loop (FlushInputEvents)", "-"),
    ROW("I-intro/key/core-intro", PDOS_AS_PAN | PDOS_AS_LATE, PDOS_AC_INTRO, PDOS_AA_KEY, PDOS_DEC_PASS,
        PDOS_AV_KEY, PDOS_I5_NONE, q_none,
        "any other key in the pan, the logo wait, the reveal or the hold",
        "the key unchanged, the core's intro skip; the DOS key ends the DOS intro (T5)",
        "O2:04C1, O2:082A, O2:0AF6..0B19 (the hold's kbhit); PumpMessagesCheckSkipInput",
        "a lone Ctrl, Shift, Alt or lock key is no key here (I-intro/modifier, D4cF)"),
    ROW("I-intro/key/core-title", PDOS_AS_PAN | PDOS_AS_LATE, PDOS_AC_READY | PDOS_AC_WAIT, PDOS_AA_KEY,
        PDOS_DEC_CONSUME, PDOS_AV_KEY, PDOS_I5_NONE, q_none,
        "any other key in the pan, the logo wait, the reveal or the hold, the core at its title",
        "consumed: it ends the DOS intro but never reaches the core's MenuZ (I6)",
        "O2:04C1, O2:082A, O2:0AF6..0B19", "-"),
    ROW("I-intro/dissolve-key/core-intro", PDOS_AS_DISSOLVE, PDOS_AC_INTRO, PDOS_AA_KEY, PDOS_DEC_PASS,
        PDOS_AV_NONE, PDOS_I5_NONE, q_none,
        "any key during the dissolve (no key test in G#10, O2:0B8B; the title box flushes it, R:1D05:003E)",
        "the key unchanged, the core's intro skip", "O2:0B8B, R:1D05:003E; PumpMessagesCheckSkipInput", "-"),
    ROW("I-intro/dissolve-key/core-title", PDOS_AS_DISSOLVE, PDOS_AC_READY | PDOS_AC_WAIT, PDOS_AA_KEY,
        PDOS_DEC_CONSUME, PDOS_AV_NONE, PDOS_I5_NONE, q_none,
        "any key during the dissolve, the core at its title", "consumed (I6)", "O2:0B8B, R:1D05:003E", "-"),
    ROW("I-intro/click/core-intro", PDOS_AS_PAN | PDOS_AS_LATE, PDOS_AC_INTRO, PDOS_AA_LPRESS, PDOS_DEC_PASS,
        PDOS_AV_KEY, PDOS_I5_X, q_none,
        "a left press (the DOS intro reads no mouse, SCENES 4.4)",
        "the click (move and press, then its release) at the movie window: the core's intro skip; a DOS key "
        "ends the DOS intro",
        "PumpMessagesCheckSkipInput takes WM_LBUTTONDOWN",
        "Windows-only, pass: a click ends the DOS intro (P25, C.20-2; user check)"),
    ROW("I-intro/dissolve-click/core-intro", PDOS_AS_DISSOLVE, PDOS_AC_INTRO, PDOS_AA_LPRESS, PDOS_DEC_PASS,
        PDOS_AV_NONE, PDOS_I5_X, q_none,
        "a left press during the dissolve", "the click at the movie window: the core's intro skip",
        "PumpMessagesCheckSkipInput", "Windows-only, pass (P25)"),
    ROW("I-intro/click/core-title", PDOS_AS_PAN | PDOS_AS_LATE, PDOS_AC_READY | PDOS_AC_WAIT, PDOS_AA_LPRESS,
        PDOS_DEC_CONSUME, PDOS_AV_KEY, PDOS_I5_NONE, q_none,
        "a left press, the core at its title", "consumed, press and release (I6); a DOS key ends the DOS intro",
        "SCENES 4.4", "a click ends the DOS intro (P25, C.20-2)"),
    ROW("I-intro/dissolve-click/core-title", PDOS_AS_DISSOLVE, PDOS_AC_READY | PDOS_AC_WAIT, PDOS_AA_LPRESS,
        PDOS_DEC_CONSUME, PDOS_AV_NONE, PDOS_I5_NONE, q_none,
        "a left press during the dissolve, the core at its title", "consumed (I6)", "SCENES 4.4", "-"),
    ROW("I-intro/other", PDOS_AS_INTRO, PDOS_AC_ANY, PDOS_AA_RPRESS | PDOS_AA_CHAR, PDOS_DEC_CONSUME,
        PDOS_AV_NONE, PDOS_I5_NONE, q_none,
        "a right press, a character without a key press", "consumed",
        "the DOS intro reads keys only (R:1D05:0AC9)", "-"),

    /* ---- I-title (the DOS title box R:1D05:0031 at (100, 140); C.7, C.12.5) ---- */
    ROW("I-title/escape-alt-right", PDOS_AS_BOX, PDOS_AC_ANY, TB_KEYS, PDOS_DEC_CONSUME, PDOS_AV_NONE,
        PDOS_I5_NONE, q_none,
        "Escape (-1: R:1D05:0200 -> 0392), Alt+H (help: R:1D05:03E3 -> 0386), Alt+V (sound: R:1D05:03E8 -> "
        "039A) or another Alt key, the right button (help flag, R:1D05:0180..0187), a character",
        "consumed: the core's title has no cancel, help or sound toggle", "R:1D05:01E8..0208, 03E3..03F8", "-"),
    ROW("I-title/edge", PDOS_AS_BOX, PDOS_AC_ANY, PDOS_AA_EDGE, PDOS_DEC_CONSUME, PDOS_AV_NONE, PDOS_I5_NONE,
        q_none, "Up on the first row, Down on the last: the bar stays (R:1D05:0368..036E, 020B..0212)",
        "consumed (the core's MenuZ would wrap)", "R:1D05:0368..0374, 020B..0214",
        "no wrap, for held keys too (their repeats are decided again, D4cF): the listing, not C.12.6's wrap"),
    ROW("I-title/up-down/core-title", PDOS_AS_BOX, PDOS_AC_READY, PDOS_AA_UP | PDOS_AA_DOWN, PDOS_DEC_PASS,
        PDOS_AV_NONE, PDOS_I5_NONE, q_none,
        "Up or Down with a row to move to (R:1D05:0368..0374, 020B..0214); D5P: also while no row is highlighted "
        "(the core's Quit)",
        "the key unchanged: MenuZ moves its selection ('8', '2' through TranslateNavKeyToDigit); the box follows "
        "(from the core's Quit: item 4, or item 0 by MenuZ's wrap)",
        "R:1D05:03ED..03FA; MenuZSubclassWndProc", "-"),
    ROW("I-title/up-down/t4", PDOS_AS_BOX, PDOS_AC_INTRO | PDOS_AC_WAIT, PDOS_AA_UP | PDOS_AA_DOWN,
        PDOS_DEC_CONSUME, PDOS_AV_STEP, PDOS_I5_NONE, q_none,
        "Up or Down while the core is still before its title's input loop (T4)",
        "consumed; the box's own row moves (C.7.2), one row for each repeat too (D4cF)",
        "R:1D05:0368..0374, 020B..0214", "-"),
    ROW("I-title/return/core-title", PDOS_AS_BOX, PDOS_AC_READY, PDOS_AA_RETURN, PDOS_DEC_PASS, PDOS_AV_NONE,
        PDOS_I5_NONE, q_none, "Return: choose the row (R:1D05:01F8 -> 0377)",
        "the key unchanged: its WM_CHAR 0Dh chooses (MenuZSubclassWndProc)", "R:1D05:01F8..01FD, 0377..0383", "-"),
    ROW("I-title/space/core-title", PDOS_AS_BOX, PDOS_AC_READY, PDOS_AA_SPACE, PDOS_DEC_MAP, PDOS_AV_NONE,
        PDOS_I5_NONE, q_none, "Space: choose the row (R:1D05:01EB -> 0377)",
        "Return instead (press and release): MenuZ chooses on WM_CHAR 0Dh", "R:1D05:01EB..01F0, 0377..0383", "-"),
    ROW("I-title/return-space/core-intro", PDOS_AS_BOX, PDOS_AC_INTRO, PDOS_AA_RETURN | PDOS_AA_SPACE,
        PDOS_DEC_STEPS, PDOS_AV_NONE, PDOS_I5_NONE, q_own_ready_letter_return,
        "Return or Space on the box's own row k while the core is still in its intro (T4)",
        "the key itself, the core's intro skip (its repeats consumed, R:1D05:003E); then, when the title MenuZ "
        "is ready and the user has released any key it presses, core item k's letter and Return",
        "R:1D05:01EB..01FD; PumpMessagesCheckSkipInput, MenuZSubclassWndProc", "-"),
    ROW("I-title/return-space/core-wait", PDOS_AS_BOX, PDOS_AC_WAIT, PDOS_AA_RETURN | PDOS_AA_SPACE,
        PDOS_DEC_STEPS, PDOS_AV_NONE, PDOS_I5_NONE, q_ready_letter_return,
        "Return or Space on row k, the core at its title before MenuZ is ready",
        "the key consumed; core item k's letter and Return when the title MenuZ is ready",
        "R:1D05:01EB..01FD; MenuZSubclassWndProc", "-"),
    ROW("I-title/hotkey/core-title", PDOS_AS_BOX, PDOS_AC_READY, PDOS_AA_HOTKEY, PDOS_DEC_STEPS, PDOS_AV_NONE,
        PDOS_I5_NONE, q_now_letter,
        "a character whose low 5 bits match the hotkey of an item k after the bar's row (S, L, E, C, V; D5P: "
        "no Quit row, so no Q): the bar moves to k, nothing is chosen (R:1D05:03FD..03E0, 01C8)",
        "core item k's letter (press and release), which selects k without choosing it; consumed when the "
        "core's letter search from its selection would select another item",
        "R:1D05:03B8..0401; MenuZSubclassWndProc's letter search",
        "hotkeys select only (D4c1's decision; C.12.5 and C.12.6 said select and choose)"),
    ROW("I-title/hotkey/t4", PDOS_AS_BOX, PDOS_AC_INTRO | PDOS_AC_WAIT, PDOS_AA_HOTKEY, PDOS_DEC_CONSUME,
        PDOS_AV_ROW, PDOS_I5_NONE, q_none,
        "a hotkey while the core is still before its title's input loop (T4)",
        "consumed; the box's own row moves to the item (C.7.2)", "R:1D05:03FD..03E0, 01C8", "-"),
    ROW("I-title/key", PDOS_AS_BOX, PDOS_AC_ANY, PDOS_AA_KEY, PDOS_DEC_CONSUME, PDOS_AV_NONE, PDOS_I5_NONE,
        q_none, "any other key: no item found, nothing happens (R:1D05:03FD..03C1); D5P: also Q (no DOS item) and "
        "Return or Space while no row is highlighted (the core's Quit selected in the Windows graphics)", "consumed",
        "R:1D05:03B8..03C1",
        "D5P: the core's Quit is Windows-only (the DOS title has no quit key: R:01A8:04BB..050E)"),
    ROW("I-title/press", PDOS_AS_BOX, PDOS_AC_ANY, PDOS_AA_LPRESS, PDOS_DEC_DRAG, PDOS_AV_HIGHLIGHT, PDOS_I5_C,
        q_none,
        "a left press, and moves while it is held: the bar follows the row under the pointer, row "
        "trunc((my - y - 4) / h) - first item (R:1D05:016A..01B7)",
        "consumed; the box's own row follows while the core is before its title's input loop (T4); the "
        "release decides (a release made by a capture loss is outside every row, D4cF)",
        "R:1D05:016A..01D9 (DGROUP:DB3A, the button state)", "-"),
    ROW("I-title/release/core-title", PDOS_AS_BOX, PDOS_AC_READY, PDOS_AA_LREL_ROW, PDOS_DEC_STEPS,
        PDOS_AV_NONE, PDOS_I5_C, q_click_sel_return,
        "the release in an enabled row k: k is chosen (R:1D05:01CD..01D9)",
        "a click (move, press, release) on item k's control; then Return once the core's selection is k at "
        "its fourth key poll after the click (D4cF)",
        "R:1D05:01CD..01D9; MenuZ's RanDoMRadio item controls", "-"),
    ROW("I-title/release/core-intro", PDOS_AS_BOX, PDOS_AC_INTRO, PDOS_AA_LREL_ROW, PDOS_DEC_STEPS,
        PDOS_AV_NONE, PDOS_I5_C, q_movie_ready_click_sel_return,
        "the release in row k while the core is still in its intro (T4)",
        "a click at the movie window, the core's intro skip; when the title MenuZ is ready a click on item k's "
        "control; then Return once the selection is k",
        "R:1D05:01CD..01D9; PumpMessagesCheckSkipInput, MenuZ", "-"),
    ROW("I-title/release/core-wait", PDOS_AS_BOX, PDOS_AC_WAIT, PDOS_AA_LREL_ROW, PDOS_DEC_STEPS, PDOS_AV_NONE,
        PDOS_I5_C, q_ready_click_sel_return,
        "the release in row k, the core at its title before MenuZ is ready",
        "when the title MenuZ is ready a click on item k's control; then Return once the selection is k",
        "R:1D05:01CD..01D9; MenuZ", "-"),
    ROW("I-title/release-outside", PDOS_AS_BOX, PDOS_AC_ANY, PDOS_AA_LREL_OUT, PDOS_DEC_CONSUME, PDOS_AV_NONE,
        PDOS_I5_NONE, q_none,
        "the release outside the rows or on a disabled row (DOS: -1, or no choice; R:1D05:01B2, 01C5)",
        "consumed: the core's title has no cancel", "R:1D05:01A1..01CB", "-"),
    ROW("I-title/chosen", PDOS_AS_CHOSEN, PDOS_AC_ANY, ALL_KEYS | PRESSES, PDOS_DEC_PASS, PDOS_AV_NONE,
        PDOS_I5_X, q_none,
        "any input after the core's choice (the box shows the chosen row, R:01A8:04B8)",
        "unchanged; a click at the movie window (the core's outro and Birth start flush their input)",
        "R:01A8:04B8; FlushInputEvents before Birth", "-"),
    ROW("I-title/hold-key", PDOS_AS_HOLD, PDOS_AC_ANY, ALL_KEYS, PDOS_DEC_PASS, PDOS_AV_NONE, PDOS_I5_NONE,
        q_none, "a key after an intro shortcut (no box: the logo on black, R:01A8:04BB; once the shortcut's "
        "translation is cancelled the box is drawn, R:01A8:04BB..04C0 -> 0494, D4cF)",
        "the key unchanged, to the core's title", "R:01A8:04BB",
        "Windows-only, pass: there is no DOS box to act on"),
    ROW("I-title/hold-press", PDOS_AS_HOLD, PDOS_AC_ANY, PRESSES, PDOS_DEC_CONSUME, PDOS_AV_NONE, PDOS_I5_NONE,
        q_none, "a press after an intro shortcut", "consumed: no DOS region", "R:01A8:04BB", "-"),

    /* ---- I-birth (C.8; DOS-PROFILE row 9) ---- */
    ROW("I-birth/modifier", PDOS_AS_BIRTH, PDOS_AC_ANY, PDOS_AA_MOD, PDOS_DEC_CONSUME, PDOS_AV_NONE,
        PDOS_I5_NONE, q_none,
        "a Ctrl, Shift, Alt, Caps Lock, Num Lock or Scroll Lock press, alone or just before another key: "
        "alone none is a key for kbhit (O7:1912, R:2045:2098), so no DOS key is pending",
        "consumed with its repeats and release: no Birth skip, and the core's key state never has it down; the "
        "key after it is decided on its own",
        "O7:1912 (kbhit, R:2045:2098)",
        "the user's direction on D4-3 (Ctrl and Shift; Alt and the lock keys by a ruling the user accepted; "
        "D4cF); replaces C.20-7's skip key for the DOS profile; the Windows profile keeps it "
        "(F114)"),
    ROW("I-birth/key", PDOS_AS_BIRTH, PDOS_AC_ANY, PDOS_AA_KEY, PDOS_DEC_PASS, PDOS_AV_KEY, PDOS_I5_NONE, q_none,
        "any key (the DOS story takes it once the world is done, O7:1912, DGROUP:67FC)",
        "the key unchanged: the core's Birth skip, which waits for the world; a DOS key is pending",
        "O7:1912; PumpMessagesCheckSkipInput",
        "a lone Ctrl, Shift, Alt or lock key is no key here (I-birth/modifier, D4cF)"),
    ROW("I-birth/click", PDOS_AS_BIRTH, PDOS_AC_ANY, PDOS_AA_LPRESS, PDOS_DEC_PASS, PDOS_AV_KEY, PDOS_I5_X,
        q_none, "a left press (the DOS story reads no mouse)",
        "the click at the movie window: the core's Birth skip; a DOS key is pending",
        "PumpMessagesCheckSkipInput takes WM_LBUTTONDOWN", "Windows-only, pass (P25)"),
    ROW("I-birth/other", PDOS_AS_BIRTH, PDOS_AC_ANY, PDOS_AA_RPRESS | PDOS_AA_CHAR, PDOS_DEC_CONSUME,
        PDOS_AV_NONE, PDOS_I5_NONE, q_none, "a right press, a character without a key press", "consumed",
        "O7:1912 reads keys only", "-"),

    /* ---- I-setup, extension D5c: the DOS setup pages (SCENES 9.1..9.3; the frameless box at (160, 35) over
     *      DIFFS.PIC, pdos_scn_setup.h; C.12.7, C.13.6 example 4; DOS-PROFILE row 21) ---- */
    ROW("I-setup/fade", PDOS_AS_SFADE, PDOS_AC_ANY, ALL_KEYS | PRESSES, PDOS_DEC_CONSUME, PDOS_AV_NONE,
        PDOS_I5_NONE, q_none,
        "any key or press during the post-Birth fade to the setup (R:01A8:0840, 30 frames, no key test; the setup "
        "box flushes the keys, R:1D05:003E)",
        "consumed with its repeats and release (no Birth skip of the core during the fade)",
        "R:01A8:0840..087C, R:1D05:003E", "C.8.8, C.12.7: consume during the post-Birth fade"),
    ROW("I-setup/result", PDOS_AS_SRESULT, PDOS_AC_ANY, ALL_KEYS | PRESSES, PDOS_DEC_CONSUME, PDOS_AV_NONE,
        PDOS_I5_NONE, q_none,
        "any key or press on a result screen (the portrait, the portraits' stack, the tribe's name): the DOS "
        "program goes on to its next box, which flushes them (R:1D05:003E)",
        "consumed: the core's next page follows", "O5:00A8..0129, O5:0198..021B, O5:04B7..0645", "-"),
    ROW("I-setup/alt-right", PDOS_AS_SETUP, PDOS_AC_ANY, PDOS_AA_ALTKEY | PDOS_AA_RPRESS | PDOS_AA_CHAR,
        PDOS_DEC_CONSUME, PDOS_AV_NONE, PDOS_I5_NONE, q_none,
        "Alt+H or the right button (help, R:1D05:0180..0187, 03E3 -> 0386), Alt+V (sound, R:1D05:03E8 -> 039A) or "
        "another Alt key, a character",
        "consumed: the core's setup pages have no help or sound toggle", "R:1D05:0180..0187, 03E3..03F8", "-"),
    ROW("I-setup/edge", PDOS_AS_SETUP, PDOS_AC_ANY, PDOS_AA_EDGE, PDOS_DEC_CONSUME, PDOS_AV_NONE, PDOS_I5_NONE,
        q_none,
        "Up on the first row or Down on the last row: the bar stays (R:1D05:0368..036E, 020B..0212)",
        "consumed: also when the core's move (MenuZ wraps) would not land on the box's next row",
        "R:1D05:0368..0374, 020B..0214",
        "repeats are decided again; D5cR: the box has DOS's rows only (no Go Back or Custom. row)"),
    ROW("I-setup/bar-move/core-ready", PDOS_AS_SETUP2, PDOS_AC_READY, PDOS_AA_BAR_MOVE, PDOS_DEC_STEPS, PDOS_AV_NONE,
        PDOS_I5_C, q_now_click,
        "Up or Down to the next row while the core's selection is its Custom. (item 0, no DOS row: the core's "
        "preselection), the bar on its own row (R:1D05:0368..0374, 020B..0214)",
        "a click on the next row's core item k (row + 1), which selects k without choosing it; the box follows",
        "R:1D05:03ED..03FA; MenuZ's RanDoMRadio item controls",
        "the user's direction of 2026-10-16 (D5cR): no Custom. row, so the bar is never on the core's Custom."),
    ROW("I-setup/up-down/core-ready", PDOS_AS_SETUP, PDOS_AC_READY, PDOS_AA_UP | PDOS_AA_DOWN, PDOS_DEC_PASS,
        PDOS_AV_NONE, PDOS_I5_NONE, q_none, "Up or Down to the next row (R:1D05:0368..0374, 020B..0214)",
        "the key unchanged: MenuZ moves its selection to the row's item; the box follows at its next key poll",
        "R:1D05:03ED..03FA; MenuZSubclassWndProc", "-"),
    ROW("I-setup/up-down/t4", PDOS_AS_SETUP0, PDOS_AC_INTRO | PDOS_AC_WAIT, PDOS_AA_UP | PDOS_AA_DOWN,
        PDOS_DEC_CONSUME, PDOS_AV_STEP, PDOS_I5_NONE, q_none,
        "Up or Down on the difficulty page while the core is still in its Birth (T4) or before the setup MenuZ's "
        "input loop",
        "consumed; the box's own row moves, one row for each repeat too", "R:1D05:0368..0374, 020B..0214",
        "C.12.7 T4 mode"),
    ROW("I-setup/bar-choose/core-ready", PDOS_AS_SETUP2, PDOS_AC_READY, PDOS_AA_BAR_CHOOSE, PDOS_DEC_STEPS,
        PDOS_AV_NONE, PDOS_I5_C, q_click_sel_return,
        "Return or Space on the bar's row k while the core's selection is its Custom. (item 0, no DOS row): the "
        "tribe of row k is chosen (R:1D05:01EB..01FD -> 0377)",
        "a click on core item k + 1's control, then Return once the core's selection is k + 1 (never the core's "
        "Custom.)",
        "R:1D05:01EB..01FD, 0377..0383; MenuZ's RanDoMRadio item controls",
        "D5cR: the core's Go Back has no DOS form (the user's rule of 2026-10-16: Windows-only; the DOS setup "
        "pages have no key for it)"),
    ROW("I-setup/return/core-ready", PDOS_AS_SETUP, PDOS_AC_READY, PDOS_AA_RETURN, PDOS_DEC_PASS, PDOS_AV_NONE,
        PDOS_I5_NONE, q_none, "Return: choose the row (R:1D05:01F8 -> 0377)",
        "the key unchanged: its WM_CHAR 0Dh chooses the core's selection, the box's row (MenuZSubclassWndProc)",
        "R:1D05:01F8..01FD, 0377..0383", "-"),
    ROW("I-setup/space/core-ready", PDOS_AS_SETUP, PDOS_AC_READY, PDOS_AA_SPACE, PDOS_DEC_MAP, PDOS_AV_NONE,
        PDOS_I5_NONE, q_none, "Space: choose the row (R:1D05:01EB -> 0377)",
        "Return instead (press and release): MenuZ chooses on WM_CHAR 0Dh", "R:1D05:01EB..01F0, 0377..0383", "-"),
    ROW("I-setup/escape-difficulty", PDOS_AS_SETUP0, PDOS_AC_READY, PDOS_AA_ESCAPE, PDOS_DEC_STEPS, PDOS_AV_NONE,
        PDOS_I5_NONE, q_now_letter_return,
        "Escape on the difficulty page: -1 (R:1D05:0200 -> 0392), taken as level 0 (O5:009B..00A2): Chieftain",
        "core item 0's letter and Return at once", "O5:009B..00A2; MenuZSubclassWndProc's letter search",
        "C.12.7: Escape keeps its DOS meaning"),
    ROW("I-setup/escape-competition", PDOS_AS_SETUP1, PDOS_AC_ANY, PDOS_AA_ESCAPE, PDOS_DEC_CONSUME, PDOS_AV_NONE,
        PDOS_I5_NONE, q_none, "Escape on the competition page: -1, the question is asked again (O5:0193..0196)",
        "consumed", "O5:0190..0196", "C.12.7"),
    ROW("I-setup/escape-tribe", PDOS_AS_SETUP2, PDOS_AC_READY, PDOS_AA_ESCAPE, PDOS_DEC_STEPS, PDOS_AV_NONE,
        PDOS_I5_C, q_click_sel_return,
        "Escape on the tribe page: -1, a random tribe and its name entry (O5:05BA..05CE, O23:0173; D5d)",
        "the core's \"Custom.\" (item 0): a click on its control, then Return once the core's selection is 0",
        "O5:03D3..0400; RunNewGameSetup step 2's item 0",
        "D5cR: Custom. has no row; Escape and the outside release are its only DOS paths, as in DOS"),
    ROW("I-setup/hotkey/core-ready", PDOS_AS_SETUP, PDOS_AC_READY, PDOS_AA_HOTKEY, PDOS_DEC_STEPS, PDOS_AV_NONE,
        PDOS_I5_C, q_now_click,
        "a character whose low 5 bits match the hotkey of an item row k after the bar's row: the bar moves to k, "
        "nothing is chosen (R:1D05:03FD..03E0, 01C8)",
        "a click on core item k's control, which selects k without choosing it (the core's letter search takes "
        "letters only, the competition's rows begin with digits)",
        "R:1D05:03B8..0401; MenuZ's RanDoMRadio item controls", "hotkeys select only, as I-title/hotkey"),
    ROW("I-setup/choose/t4", PDOS_AS_SETUP0, PDOS_AC_INTRO, PDOS_AA_RETURN | PDOS_AA_SPACE | PDOS_AA_ESCAPE,
        PDOS_DEC_STEPS, PDOS_AV_NONE, PDOS_I5_NONE, q_own_ready_setup_letter_return,
        "Return or Space on the box's own row k, or Escape (level 0), on the T4 difficulty page (C.8.7) while the "
        "core is still in its Birth",
        "the key itself, the core's Birth skip (its repeats consumed); then, when the core's setup MenuZ of step 0 "
        "is ready and the user has released any key it presses, core item k's letter and Return",
        "R:1D05:01EB..0208; PumpMessagesCheckSkipInput, MenuZSubclassWndProc", "C.13.6 example 4"),
    ROW("I-setup/choose/core-wait", PDOS_AS_SETUP0, PDOS_AC_WAIT, PDOS_AA_RETURN | PDOS_AA_SPACE | PDOS_AA_ESCAPE,
        PDOS_DEC_STEPS, PDOS_AV_NONE, PDOS_I5_NONE, q_ready_setup_letter_return,
        "Return or Space on row k, or Escape (level 0), on the difficulty page with the core at its setup before "
        "the MenuZ's input loop",
        "the key consumed; core item k's letter and Return when the setup MenuZ of step 0 is ready",
        "R:1D05:01EB..0208; MenuZSubclassWndProc", "-"),
    ROW("I-setup/hotkey/t4", PDOS_AS_SETUP0, PDOS_AC_INTRO | PDOS_AC_WAIT, PDOS_AA_HOTKEY, PDOS_DEC_CONSUME,
        PDOS_AV_ROW, PDOS_I5_NONE, q_none, "a hotkey on the T4 page or before the setup MenuZ's input loop",
        "consumed; the box's own row moves to the item", "R:1D05:03FD..03E0, 01C8", "-"),
    ROW("I-setup/key", PDOS_AS_SETUP, PDOS_AC_ANY, PDOS_AA_KEY, PDOS_DEC_CONSUME, PDOS_AV_NONE, PDOS_I5_NONE,
        q_none,
        "any other key: no item found, nothing happens (R:1D05:03FD..03C1; a lone Ctrl, Shift, Alt or lock key "
        "too); any key on the competition or tribe page while the core's MenuZ is not in its input loop",
        "consumed", "R:1D05:03B8..03C1", "-"),
    ROW("I-setup/press", PDOS_AS_SETUP, PDOS_AC_ANY, PDOS_AA_LPRESS, PDOS_DEC_DRAG, PDOS_AV_HIGHLIGHT, PDOS_I5_C,
        q_none,
        "a left press, and moves while it is held: the bar follows the row under the pointer (R:1D05:016A..01B7)",
        "consumed; the box's own row follows while the core's setup MenuZ is not in its input loop; the release "
        "decides", "R:1D05:016A..01D9", "-"),
    ROW("I-setup/release/core-ready", PDOS_AS_SETUP, PDOS_AC_READY, PDOS_AA_LREL_ROW, PDOS_DEC_STEPS, PDOS_AV_NONE,
        PDOS_I5_C, q_click_sel_return,
        "the release in an enabled item row: its item k is chosen (R:1D05:01CD..01D9; the tribe page's row k is "
        "core item k + 1)",
        "a click (move, press, release) on core item k's control; then Return once the core's selection is k",
        "R:1D05:01CD..01D9; MenuZ's RanDoMRadio item controls", "the core's Custom. (item 0) has no row (D5cR)"),
    ROW("I-setup/portrait/core-ready", PDOS_AS_SETUP0, PDOS_AC_READY, PDOS_AA_PORTRAIT, PDOS_DEC_STEPS,
        PDOS_AV_NONE, PDOS_I5_NONE, q_now_letter_return,
        "the release left of x 135 on the difficulty page: the level k = clamp((y - 12) / 35, 0, 4) of the "
        "portraits (O5:0061..0098; SCENES 9.1)",
        "core item k's letter and Return at once", "O5:0061..0098; MenuZSubclassWndProc's letter search",
        "C.12.7: the portraits' rule translated to an item"),
    ROW("I-setup/outside-difficulty/core-ready", PDOS_AS_SETUP0, PDOS_AC_READY, PDOS_AA_LREL_OUT, PDOS_DEC_STEPS,
        PDOS_AV_NONE, PDOS_I5_NONE, q_now_letter_return,
        "the release elsewhere outside the box (or on its header) on the difficulty page: -1 (R:1D05:01B2), taken "
        "as level 0 (O5:009B..00A2)",
        "core item 0's letter and Return at once", "R:1D05:01A1..01B2, O5:009B..00A2", "-"),
    ROW("I-setup/outside-tribe/core-ready", PDOS_AS_SETUP2, PDOS_AC_READY, PDOS_AA_LREL_OUT, PDOS_DEC_STEPS,
        PDOS_AV_NONE, PDOS_I5_C, q_click_sel_return,
        "the release outside the box on the tribe page: -1, as Escape (O5:05BA..05CE)",
        "the core's Custom. (item 0): a click on its control, then Return once the selection is 0",
        "R:1D05:01A1..01B2; RunNewGameSetup step 2's item 0", "D5cR: as Escape"),
    ROW("I-setup/release/t4", PDOS_AS_SETUP0, PDOS_AC_INTRO, CHOICES, PDOS_DEC_STEPS, PDOS_AV_NONE, PDOS_I5_X,
        q_movie_ready_setup_letter_return,
        "the release choosing level k on the T4 page (a row, a portrait, outside the box: 0), the core still in "
        "its Birth",
        "a click at the movie window, the core's Birth skip; then core item k's letter and Return when the setup "
        "MenuZ of step 0 is ready",
        "R:1D05:01A1..01D9, O5:0061..00A2; PumpMessagesCheckSkipInput, MenuZ", "C.13.6 example 4, for a release"),
    ROW("I-setup/release/core-wait", PDOS_AS_SETUP0, PDOS_AC_WAIT, CHOICES, PDOS_DEC_STEPS, PDOS_AV_NONE,
        PDOS_I5_NONE, q_ready_setup_letter_return,
        "the release choosing level k on the difficulty page with the core before the setup MenuZ's input loop",
        "core item k's letter and Return when the setup MenuZ of step 0 is ready",
        "R:1D05:01A1..01D9, O5:0061..00A2; MenuZ", "-"),
    ROW("I-setup/release-other", PDOS_AS_SETUP, PDOS_AC_ANY, CHOICES | PDOS_AA_LREL_DIS, PDOS_DEC_CONSUME,
        PDOS_AV_NONE, PDOS_I5_NONE, q_none,
        "the release outside the box on the competition page (-1: asked again, O5:0193..0196); a release on the "
        "competition or tribe page while the core's MenuZ is not in its input loop; a release on a disabled row "
        "(no choice, R:1D05:01C5)",
        "consumed", "R:1D05:01A1..01CB",
        "D5cR: no setup row is disabled (D5c's disabled Go Back row is gone), so D5c's I-setup/release-disabled "
        "row is folded in here"),

    /* ---- I-text, extension D5d: the DOS name pages (SCENES 9.4, 9.5, 10.4: the field O23:0414, its keys
     *      O23:052E..0682; pdos_scn_setup.h; C.12.7; DOS-PROFILE row 21, setup steps 3 and 4).  Extension D7f: the
     *      text entry O23:0000 over the city screen (dialog 137's EDIT; pdos_rdlg.h; DOS-PROFILE row 15) takes the
     *      same rows ---- */
    ROW("I-text/ins/core-ready", PDOS_AS_TEXT, PDOS_AC_READY, PDOS_AA_INS, PDOS_DEC_STEPS, PDOS_AV_NONE,
        PDOS_I5_NONE, q_now_space_left,
        "Ins: a space inserted at the cursor, the cursor kept (O23:0599..05D2)",
        "Space (press, character, release), then Left (press, release): the core's EDIT inserts the space and "
        "moves its caret back", "O23:0599..05D2; RunTextInputDialog's EDIT control 450",
        "C.12.7; the EDIT's selection (the core selects its whole text first) is replaced by the space, where DOS "
        "inserts"),
    ROW("I-text/edit/core-ready", PDOS_AS_TEXT, PDOS_AC_READY,
        PDOS_AA_EDIT | PDOS_AA_RETURN | PDOS_AA_ESCAPE | PDOS_AA_CHAR, PDOS_DEC_PASS, PDOS_AV_NONE, PDOS_I5_NONE,
        q_none,
        "a printable key (20h..7Fh: the first one clears the field, O23:064B..0669; then it is written at the "
        "cursor), Left, Right, Del, Backspace, Return (accepts) or Escape (accepts, cancelled), O23:0555..0682",
        "the key unchanged, to the core's EDIT (every character the core accepts, prompt 5.10; the core's select-all "
        "makes the first character replace the text)", "O23:0525..0697; RunTextInputDialog's EDIT control 450",
        "C.12.7"),
    ROW("I-text/press/core-ready", PDOS_AS_TEXT, PDOS_AC_READY, PDOS_AA_LPRESS, PDOS_DEC_STEPS, PDOS_AV_NONE,
        PDOS_I5_NONE, q_now_return,
        "a mouse button: the field is accepted as with Return (O23:04B2, O23:052E..0535)",
        "Return (press and release); the press's release is consumed", "O23:04B2..04B7, O23:052E..0562",
        "C.12.7: a left press becomes Return"),
    ROW("I-text/other", PDOS_AS_TEXT, PDOS_AC_ANY, ALL_KEYS | PRESSES, PDOS_DEC_CONSUME, PDOS_AV_NONE, PDOS_I5_NONE,
        q_none,
        "any other key (Up, Down, Home, End, Tab, the function keys, Alt keys; a modifier alone is no key for "
        "kbhit, R:2045:2098), the right button; every key and press while the core's EDIT has not the focus or "
        "its text page has returned",
        "consumed", "O23:0555..0682 (no branch takes them)", "-"),

    /* ---- I-wait, extension D5d: dialog 151's introduction text (SCENES 9.6: O5:07BD -> R:1459:0918, any key or
     *      mouse button; pdos_scn_init.h; C.12.7, C.14.3 class X; DOS-PROFILE row 27); extension D7l2: the spaceship
     *      arrival (SCENES-PLAY 7.16: O2:0BD7 -> R:1459:0918 at O2:146C; pdos_scn_space.h; DOS-PROFILE row 130) ---- */
    ROW("I-wait/mod", PDOS_AS_WAIT, PDOS_AC_ANY, PDOS_AA_MOD, PDOS_DEC_CONSUME, PDOS_AV_NONE, PDOS_I5_NONE, q_none,
        "Ctrl, Shift, Alt or a lock key alone: no key for kbhit (R:2045:2098)", "consumed",
        "R:1459:0929, R:2045:2098", "D4cF, D4-3"),
    ROW("I-wait/key", PDOS_AS_WAIT, PDOS_AC_ANY, ALL_KEYS, PDOS_DEC_PASS, PDOS_AV_NONE, PDOS_I5_NONE, q_none,
        "any key: the wait ends (R:1459:0929..0947)",
        "the key unchanged: the core's WaitForKeyOrClick ends (the arrival: its second loop's IsKeyPending as well)",
        "R:1459:0918..0947; RunNewGameSetup's and ShowSpaceshipArrival's WaitForKeyOrClick", "C.12.7"),
    ROW("I-wait/press", PDOS_AS_WAIT, PDOS_AC_ANY, PDOS_AA_LPRESS, PDOS_DEC_PASS, PDOS_AV_NONE, PDOS_I5_X, q_none,
        "a mouse button: the wait ends (R:1459:0922, [DB3A])",
        "the press (and its release) at the I5 point when it lies in the scene's window (dialog 151's; the "
        "arrival's, or its palace window), else at the window's centre (class X: the core takes the click "
        "whatever its position)",
        "R:1459:0922..0947; WaitForKeyOrClick (SetCapture on dialog 151); the arrival's PollMouseClick and "
        "WaitForKeyOrClick", "C.12.7, C.14.3"),
    ROW("I-wait/right", PDOS_AS_WAIT, PDOS_AC_ANY, PDOS_AA_RPRESS, PDOS_DEC_CONSUME, PDOS_AV_NONE, PDOS_I5_NONE,
        q_none, "the right button (DOS: any button, [DB3A], ends the wait as well)",
        "consumed: C.12.7 passes the left press only", "R:1459:0922", "-"),

    /* ---- I-custom, extension D5e: Customize World (SCENES 7.4: R:01A8:0591..0792, four frameless boxes
     *      R:0238:0008 over CUSTOM.PIC; pdos_scn_custom.h; C.12.7; DOS-PROFILE rows 6, 20; ruling 5's Cancel row
     *      reversed by the user, D5eR) ---- */
    ROW("I-custom/fade", PDOS_AS_CFADE, PDOS_AC_ANY, ALL_KEYS | PRESSES, PDOS_DEC_CONSUME, PDOS_AV_NONE,
        PDOS_I5_NONE, q_none,
        "any key or button during the transition (the fade to black, R:01A8:05B6, 30 frames; no key test; the first "
        "box flushes the keys, R:1D05:003E)",
        "consumed with its repeats and release", "R:01A8:0591..0619, R:1D05:003E", "C.9, C.12.7: consume during the fade"),
    ROW("I-custom/help/core-ready", CUSTOM_Q, PDOS_AC_READY, PDOS_AA_HELP, PDOS_DEC_STEPS, PDOS_AV_NONE, PDOS_I5_C,
        q_now_region,
        "the right button or Alt+H on question q: the help flag (R:1D05:0180..0187, 03E3 -> 0386), the help screen "
        "O4:0000 for the question's topic, then the question again",
        "a click on dialog 143's help region of group q (control 0x326 + 4q): the core's ShowHelpNote for that "
        "group", "R:01A8:065F..0678 (and 06BC, 0719, 0776); CustomizeWorldWndProc's press and release on a Region",
        "C.12.7, Open C-4: the group's fourth Region control is its help request"),
    ROW("I-custom/choose/core-ready", PDOS_AS_CUSTOM, PDOS_AC_READY,
        PDOS_AA_RETURN | PDOS_AA_SPACE | PDOS_AA_LREL_ROW, PDOS_DEC_STEPS, PDOS_AV_CUSTOM, PDOS_I5_C, q_now_region,
        "Return or Space on the highlighted item, or the release of a drag in item k's row, on question q < 3: the "
        "choice (R:1D05:0392; [7EF6..7EFA]), then the next question",
        "a click on dialog 143's Region of group q item k (control 0x323 + 4q + k): the core's selection; the view "
        "asks the next question", "R:01A8:0657, 06B4, 0711; CustomizeWorldWndProc's press and release",
        "C.12.7: the view's question moves on with each DOS choice"),
    ROW("I-custom/choose-last/core-ready", PDOS_AS_CUSTOM3, PDOS_AC_READY,
        PDOS_AA_RETURN | PDOS_AA_SPACE | PDOS_AA_LREL_ROW, PDOS_DEC_STEPS, PDOS_AV_CUSTOM, PDOS_I5_C,
        q_now_region_return,
        "the choice on the fourth question (R:01A8:076E: [7EFC]); Birth follows (R:01A8:078E -> 052E)",
        "a click on the Region of group 3 item k, then Return (press and release): the core's OK",
        "R:01A8:076E..0792; CustomizeWorldWndProc's Return (WM_CHAR 0Dh -> command 0x65)",
        "C.12.7: after the fourth choice, OK"),
    ROW("I-custom/select/core-ready", CUSTOM_Q, PDOS_AC_READY, PDOS_AA_UP | PDOS_AA_DOWN | PDOS_AA_HOTKEY,
        PDOS_DEC_STEPS, PDOS_AV_NONE, PDOS_I5_C, q_now_region,
        "Up or Down with an item to move to, or a hotkey (the item's letter): the highlight moves "
        "(R:1D05:0368..0374, 020B..0214, 03FD..03E0)",
        "a click on the Region of group q of that item: the core's selection, which the highlight shows; the "
        "question stays", "R:1D05:0238..0332; CustomizeWorldWndProc's press and release",
        "C.12.7: the highlight is the core's selection (no view row of its own)"),
    ROW("I-custom/press", CUSTOM_Q, PDOS_AC_ANY, PDOS_AA_LPRESS, PDOS_DEC_DRAG, PDOS_AV_NONE, PDOS_I5_NONE, q_none,
        "a left press on a Customize box: the drag (R:1D05:018A); its release decides", "consumed; the release decides",
        "R:1D05:018A..01C5", "the highlight does not follow the drag (the core's selection only)"),
    ROW("I-custom/other", CUSTOM_Q, PDOS_AC_ANY, ALL_KEYS | PRESSES | CHOICES | PDOS_AA_HELP,
        PDOS_DEC_CONSUME, PDOS_AV_NONE, PDOS_I5_NONE, q_none,
        "Escape and the release outside the box (-1: the question asked again, R:01A8:065A, 06B7, 0714, 0771), the "
        "box's edges, any other key or button; every key and press while dialog 143 is not open, its help dialog is "
        "or every question is answered",
        "consumed", "R:01A8:065A..065D, R:1D05:0200 -> 0392",
        "C.12.7: Escape consumed (DOS asks again); D5eR: the core's Cancel (button 0x66) is Windows-only"),

    /* ---- I-wait, extension D5e: the DOS help screen over Customize (SCENES 10.3: O4:0096 -> R:1459:0918, any key or
     *      mouse button; pdos_scn_custom.h; DOS-PROFILE row 116; ruling 9) ---- */
    ROW("I-wait/help-mod", PDOS_AS_HELP, PDOS_AC_ANY, PDOS_AA_MOD, PDOS_DEC_CONSUME, PDOS_AV_NONE, PDOS_I5_NONE, q_none,
        "Ctrl, Shift, Alt or a lock key alone: no key for kbhit (R:2045:2098)", "consumed",
        "R:1459:0929, R:2045:2098", "D4cF, D4-3"),
    ROW("I-wait/help-key", PDOS_AS_HELP, PDOS_AC_ANY, PDOS_AA_KEY, PDOS_DEC_STEPS, PDOS_AV_NONE, PDOS_I5_NONE,
        q_now_return, "any key: the help screen ends (R:1459:0929..0947; O4:009B restores the screen)",
        "Return (press and release): the core's help dialog 135 closes (ShowTextNoteDialog ends on Return)",
        "O4:0096..00A0; ShowTextNoteDialog's Return", "C.12.7: the help's wait"),
    ROW("I-wait/help-press", PDOS_AS_HELP, PDOS_AC_ANY, PDOS_AA_LPRESS, PDOS_DEC_STEPS, PDOS_AV_NONE, PDOS_I5_NONE,
        q_now_return, "a mouse button: the help screen ends (R:1459:0922, [DB3A])",
        "Return (press and release); the press's release is consumed", "O4:0096..00A0; R:1459:0922",
        "C.12.7: a left press becomes Return"),
    ROW("I-wait/help-other", PDOS_AS_HELP, PDOS_AC_ANY, PDOS_AA_RPRESS | PDOS_AA_CHAR, PDOS_DEC_CONSUME, PDOS_AV_NONE,
        PDOS_I5_NONE, q_none,
        "the right button (DOS: any button ends the wait as well), a character without a key press",
        "consumed: C.12.7 passes the left press only", "R:1459:0922", "-"),

    /* ---- I-wait, extension D7g2: the notes (SCENES-PLAY 7.18: O4:0396 and O4:0465 -> R:1459:0918, any key or mouse
     *      button; pdos_rdlg.h's notes; DOS-PROFILE rows 13, 117, 118; the orchestrator's ruling of 2026-10-18) ---- */
    ROW("I-wait/note-mod", PDOS_AS_NOTE, PDOS_AC_ANY, PDOS_AA_MOD, PDOS_DEC_CONSUME, PDOS_AV_NONE, PDOS_I5_NONE, q_none,
        "Ctrl, Shift, Alt or a lock key alone: no key for kbhit (R:2045:2098)", "consumed",
        "R:1459:0929, R:2045:2098", "D4cF, D4-3"),
    ROW("I-wait/note-return", PDOS_AS_NOTE, PDOS_AC_ANY, PDOS_AA_RETURN, PDOS_DEC_PASS, PDOS_AV_NONE, PDOS_I5_NONE,
        q_none, "Return: the note ends (R:1459:0929..0947; O4:039B, O4:046A restore the screen)",
        "passed as typed with its release: the core's note (dialog 135) closes on its WM_CHAR 0Dh",
        "O4:0396, O4:0465; ShowTextNoteDialog's Return", "C.12.7: the note's wait"),
    ROW("I-wait/note-key", PDOS_AS_NOTE, PDOS_AC_ANY, PDOS_AA_KEY, PDOS_DEC_STEPS, PDOS_AV_NONE, PDOS_I5_NONE,
        q_now_return, "any other key: the note ends (R:1459:0929..0947)",
        "Return (press and release) at the key's instant; the key's release consumed",
        "O4:0396, O4:0465; ShowTextNoteDialog's Return", "C.12.7: the note's wait"),
    ROW("I-wait/note-press", PDOS_AS_NOTE, PDOS_AC_ANY, PDOS_AA_LPRESS, PDOS_DEC_STEPS, PDOS_AV_NONE, PDOS_I5_NONE,
        q_now_return, "a mouse button: the note ends (R:1459:0922, [DB3A])",
        "Return (press and release); the press's release consumed", "O4:0396, O4:0465; R:1459:0922",
        "C.12.7: a left press becomes Return"),
    ROW("I-wait/note-other", PDOS_AS_NOTE, PDOS_AC_ANY, PDOS_AA_RPRESS | PDOS_AA_CHAR, PDOS_DEC_CONSUME, PDOS_AV_NONE,
        PDOS_I5_NONE, q_none,
        "the right button (DOS: any button ends the wait as well), a character without a key press",
        "consumed: as the help screen's, the left press only", "R:1459:0922", "-"),

    /* ---- I-wait, extension D5f: the Hall of Fame (SCENES 7.5: O3:01AD -> R:1459:0918, any key or mouse button;
     *      pdos_scn_fame.h; C.12.7, C.14.3 class X; DOS-PROFILE rows 7, 105) ---- */
    ROW("I-wait/fame-mod", PDOS_AS_FAME, PDOS_AC_ANY, PDOS_AA_MOD, PDOS_DEC_CONSUME, PDOS_AV_NONE, PDOS_I5_NONE, q_none,
        "Ctrl, Shift, Alt or a lock key alone: no key for kbhit (R:2045:2098)", "consumed",
        "R:1459:0929, R:2045:2098", "D4cF, D4-3"),
    ROW("I-wait/fame-key", PDOS_AS_FAME, PDOS_AC_ANY, ALL_KEYS, PDOS_DEC_PASS, PDOS_AV_NONE, PDOS_I5_NONE, q_none,
        "any key: the Hall of Fame's wait ends (O3:01AD, R:1459:0929..0947)",
        "the key unchanged: ShowHallOfFame's WaitForKeyOrClick ends",
        "O3:01AD, R:1459:0918..0947; ShowHallOfFame's WaitForKeyOrClick", "C.12.7"),
    ROW("I-wait/fame-press", PDOS_AS_FAME, PDOS_AC_ANY, PDOS_AA_LPRESS, PDOS_DEC_PASS, PDOS_AV_NONE, PDOS_I5_X, q_none,
        "a mouse button: the wait ends (R:1459:0922, [DB3A])",
        "the press (and its release) at the I5 point when it lies in ShowHallOfFame's dialog 148, else at the "
        "window's centre (class X: the core takes the click whatever its position)",
        "O3:01AD, R:1459:0922..0947; ShowHallOfFame's WaitForKeyOrClick", "C.12.7, C.14.3"),
    ROW("I-wait/fame-right", PDOS_AS_FAME, PDOS_AC_ANY, PDOS_AA_RPRESS, PDOS_DEC_CONSUME, PDOS_AV_NONE, PDOS_I5_NONE,
        q_none, "the right button (DOS: any button, [DB3A], ends the wait as well)",
        "consumed: C.12.7 passes the left press only", "R:1459:0922", "-"),

    /* ---- I-report, extension D7a: the O14 reports of pdos_scn_report's table (SCENES-PLAY 7.14: O14:013B ->
     *      R:1459:0918, any key or mouse button; City Status's page waits the same; pdos_scn_report.h; C.12.7, C.14.3
     *      class X; DOS-PROFILE rows 67, 98) ---- */
    ROW("I-report/mod", PDOS_AS_REPORT, PDOS_AC_ANY, PDOS_AA_MOD, PDOS_DEC_CONSUME, PDOS_AV_NONE, PDOS_I5_NONE, q_none,
        "Ctrl, Shift, Alt or a lock key alone: no key for kbhit (R:2045:2098)", "consumed",
        "R:1459:0929, R:2045:2098", "D4cF, D4-3"),
    ROW("I-report/key", PDOS_AS_REPORT, PDOS_AC_ANY, ALL_KEYS, PDOS_DEC_PASS, PDOS_AV_NONE, PDOS_I5_NONE, q_none,
        "any key: the report's wait ends (O14:013B, a page's wait; R:1459:0929..0947)",
        "the key unchanged: the report's WaitForKeyOrClick ends (ShowCityStatus's page, CloseReportScreen's close)",
        "O14:013B, R:1459:0918..0947; CloseReportScreen's WaitForKeyOrClick", "C.12.7"),
    ROW("I-report/press", PDOS_AS_REPORT, PDOS_AC_ANY, PDOS_AA_LPRESS, PDOS_DEC_PASS, PDOS_AV_NONE, PDOS_I5_X, q_none,
        "a mouse button: the wait ends (R:1459:0922, [DB3A])",
        "the press (and its release) at the I5 point when it lies in the report's dialog 148, else at the window's "
        "centre (class X: the core takes the click whatever its position)",
        "O14:013B, R:1459:0922..0947; CloseReportScreen's WaitForKeyOrClick", "C.12.7, C.14.3"),
    ROW("I-report/right", PDOS_AS_REPORT, PDOS_AC_ANY, PDOS_AA_RPRESS, PDOS_DEC_CONSUME, PDOS_AV_NONE, PDOS_I5_NONE,
        q_none, "the right button (DOS: any button, [DB3A], ends the wait as well)",
        "consumed: C.12.7 passes the left press only", "R:1459:0922", "-"),

    /* ---- I-report/info, extension D7b: Intelligence's wait for INFO (SCENES-PLAY 7.14: O14:1079..10D9, any key or
     *      button; the core's ShowIntelligenceAdvisor polls PollMouseClick 1108:0000 at 1018:1641 and reads the key or
     *      the click itself; pdos_scn_report.h pdos_report_info_wait; C.14.2 class P; DOS-PROFILE row 69) ---- */
    ROW("I-report/info-mod", PDOS_AS_REPORT_INFO, PDOS_AC_ANY, PDOS_AA_MOD, PDOS_DEC_CONSUME, PDOS_AV_NONE,
        PDOS_I5_NONE, q_none, "Ctrl, Shift, Alt or a lock key alone: no key for kbhit (R:2045:2098)", "consumed",
        "R:2045:2098", "D4cF, D4-3"),
    ROW("I-report/info-key", PDOS_AS_REPORT_INFO, PDOS_AC_ANY, ALL_KEYS, PDOS_DEC_PASS, PDOS_AV_NONE, PDOS_I5_NONE,
        q_none, "a key: '1'..'7' open that row's dossier (O14:10A9..10B1), any other key ends the report",
        "the key unchanged: ShowIntelligenceAdvisor reads it after PollMouseClick ('1'..'7' a dossier, any other "
        "key closes)", "O14:1079..10B1; ShowIntelligenceAdvisor's IsKeyPending and GetQueuedKey", "C.12.7"),
    ROW("I-report/info-press", PDOS_AS_REPORT_INFO, PDOS_AC_ANY, PDOS_AA_LPRESS | PDOS_AA_RPRESS, PDOS_DEC_PASS,
        PDOS_AV_NONE, PDOS_I5_P, q_none,
        "a mouse button ([DB3A]): at x > 0x119 the row (y - 0x1C) / 0x18 opens its dossier (O14:1083..10D9), "
        "elsewhere the report ends",
        "the press (and its release) at the DOS point in the report's dialog 148 (class P: PollMouseClick takes "
        "either button and stores the point (d * 10) / 16, which gives back the DOS point; the core tests it as "
        "DOS does)", "O14:1083..10D9, [DB3A]; ShowIntelligenceAdvisor's PollMouseClick",
        "C.14.2 (BRIEF-d7 D7b: the 7.8 pair)"),

    /* ---- I-palace, extension D7j: the DOS palace (SCENES-PLAY 7.8; pdos_scn_palace.h; DOS-PROFILE rows 104, 124):
     *      "ready" is the improvement's prompt with its two selection waits (O17:022C..02EA, O17:06C3..0708), "in its
     *      intro" a choice's drawing or the reveal (DOS reads no input, then flushes it), "not ready" an any-key wait
     *      (after the reveal and the view's, R:1459:0918).  No row shows a Go Back or Cancel choice: DOS has
     *      none. ---- */
    ROW("I-palace/mod", PDOS_AS_PALACE, PDOS_AC_ANY, PDOS_AA_MOD, PDOS_DEC_CONSUME, PDOS_AV_NONE, PDOS_I5_NONE, q_none,
        "Ctrl, Shift, Alt or a lock key alone: no key for the palace's waits (R:1D05:0AC9, R:1459:0929)", "consumed",
        "R:1459:0929, R:2045:2098", "D4cF, D4-3"),
    ROW("I-palace/busy", PDOS_AS_PALACE, PDOS_AC_INTRO, ALL_KEYS | PRESSES, PDOS_DEC_CONSUME, PDOS_AV_NONE,
        PDOS_I5_NONE, q_none,
        "a key or button while a choice is drawn (O17:030E..06BE, O17:070A..075D) or during the reveal (O17:0780): "
        "DOS reads none and flushes them before its next wait (R:0403:4545 at O17:06BE, R:1459:0918)",
        "consumed: the DOS view takes no input there",
        "O17:06BE, O17:0788, R:0403:4545, R:1459:0918", "C.12.7"),
    ROW("I-palace/key", PDOS_AS_PALACE, PDOS_AC_READY, ALL_KEYS, PDOS_DEC_PASS, PDOS_AV_NONE, PDOS_I5_NONE, q_none,
        "a key in a selection wait: 1..7 a section, a..c a garden (O17:02A9..02C9, R:1D05:0AC9), then 1..3 a style "
        "(O17:06FA..0708); Escape and other keys choose nothing and the wait goes on",
        "the key unchanged: RunPalaceImprovement's WaitForKeyOrClick returns it and the core reads the same choice",
        "O17:02A9..02C9, O17:06FA..0708; RunPalaceImprovement's two waits",
        "C.12.7; DOS takes no tolower (A..C choose nothing there, O17:02A9..02B5); the core's reading of them "
        "decides (pass)"),
    ROW("I-palace/press", PDOS_AS_PALACE, PDOS_AC_READY, PDOS_AA_LPRESS, PDOS_DEC_PASS, PDOS_AV_NONE, PDOS_I5_W,
        q_none,
        "a left press in a selection wait: above y 9Ah the section under (x + 12) / 48 + 1, below it the garden "
        "x / 6Bh + 9 (O17:024F..0292); then the style x / 6Bh (O17:06E6..06EF)",
        "the press (and its release) at the I5 point in the palace's dialog 148: WaitForKeyOrClick's own logical "
        "point, from which the core computes the same section or style",
        "O17:024F..0292, O17:06E6..06EF; RunPalaceImprovement's click reads", "C.12.7, C.14.3"),
    ROW("I-palace/right", PDOS_AS_PALACE, PDOS_AC_READY | PDOS_AC_WAIT, PDOS_AA_RPRESS, PDOS_DEC_CONSUME,
        PDOS_AV_NONE, PDOS_I5_NONE, q_none,
        "the right button (DOS: any button is a press, [DB3A])",
        "consumed: C.12.7 passes the left press only", "R:1459:0922", "-"),
    ROW("I-palace/wait-key", PDOS_AS_PALACE, PDOS_AC_WAIT, ALL_KEYS, PDOS_DEC_PASS, PDOS_AV_NONE, PDOS_I5_NONE,
        q_none,
        "any key: the wait after the reveal (O17:078D) or the palace view's (R:0403:080D) ends (R:1459:0929..0947)",
        "the key unchanged: the core's wait ends and the palace closes",
        "O17:078D, R:0403:080D, R:1459:0918..0947; OpenPalaceView's wait", "C.12.7"),
    ROW("I-palace/wait-press", PDOS_AS_PALACE, PDOS_AC_WAIT, PDOS_AA_LPRESS, PDOS_DEC_PASS, PDOS_AV_NONE, PDOS_I5_X,
        q_none,
        "a mouse button: the wait ends (R:1459:0922, [DB3A])",
        "the press (and its release) at the I5 point when it lies in the palace's dialog 148, else at the window's "
        "centre (class X: the core takes the click whatever its position)",
        "O17:078D, R:0403:080D, R:1459:0922..0947; OpenPalaceView's wait", "C.12.7, C.14.3"),
    /* ---- I-city, extension D7d: the DOS city screen (SCENES-PLAY 7.1: R:0D12:0045's input R:0D12:4A4E..5CCF; the
     *      core's ProcessCity 1030:0000 reads CityScreenWndProc 1030:9C17's keys (WM_CHAR) and clicks ((d * 10) >> 4,
     *      C.14.2 class W); pdos_scn_city.h pdos_city_key, pdos_city_press; DOS-PROFILE rows 97, 25) ---- */
    ROW("I-city/mod", PDOS_AS_CITY, PDOS_AC_ANY, PDOS_AA_MOD, PDOS_DEC_CONSUME, PDOS_AV_NONE, PDOS_I5_NONE, q_none,
        "Ctrl, Shift, Alt or a lock key alone: no key for kbhit (R:2045:2098)", "consumed", "R:2045:2098",
        "D4cF, D4-3"),
    ROW("I-city/key", PDOS_AS_CITY, PDOS_AC_ANY, PDOS_AA_KEY, PDOS_DEC_CITY, PDOS_AV_NONE, PDOS_I5_NONE, q_none,
        "a key: 'A' Auto, b c i h m v r and '1'..'9' their actions, 'a' 's' 'p' the unit, sale and map cursors (their "
        "arrows, Return, Space, Esc), 'M' the next list page; any other key leaves the screen (R:0D12:56C8), "
        "a key with Alt held too (its scan code, AL 0: R:1D05:03E3; extension D7o)",
        "the same action's character alone (WM_CHAR; 'A' as 'a'; a key down would meet the accelerators, H among "
        "them), the cursors' Return or Space as the click on the unit, the list row or the map square, '#' where DOS "
        "redisplays only; where DOS leaves, the key itself with its release when the core leaves on it too (Esc, "
        "Return, e, q) and Alt is not held, else Escape (a key with Alt held is decided without its character, never "
        "passed itself); the cursors and the page are the DOS screen's own (consumed)",
        "R:0D12:4A4E..5CCF; CityScreenWndProc (WM_CHAR), ProcessCity's key loop", "C.12.7"),
    ROW("I-city/press", PDOS_AS_CITY, PDOS_AC_ANY, PRESSES, PDOS_DEC_CITY, PDOS_AV_NONE, PDOS_I5_W, q_none,
        "a mouse button ([DB3A]): the right one on CHANGE Auto, else it leaves; the left one on BUY, CHANGE, a tab, "
        "RENAME, MORE, a building (its sale), the citizens, a present unit, a map square; elsewhere it leaves",
        "the action's character, or a left click (move, press, release) at the class-W point of the core's own spot "
        "in the city window (the list row, the citizens, the units' cell, the map square), or Escape; the release "
        "consumed",
        "R:0D12:4A4E..5CCF, [DB3A], [DB3C], [DB3E]; CityScreenWndProc (WM_LBUTTONDOWN, WM_LBUTTONUP)",
        "C.12.7, C.14.2"),
    ROW("I-city/char", PDOS_AS_CITY, PDOS_AC_ANY, PDOS_AA_CHAR, PDOS_DEC_CONSUME, PDOS_AV_NONE, PDOS_I5_NONE,
        q_none, "no DOS counterpart (the key press decides)", "consumed", "-", "C.12.7"),

    /* ---- I-menu's list rows and I-stack, extension D7f: the DOS boxes of pdos_rdlg.h (DOS-PROFILE rows 12, 17, 87,
     *      18; scene PDOS_AS_RLIST; one decision, pdos_rdlg_key / _press / _choose, for every box): the production menu
     *      R:0ADE:0421 over the city screen, Find City's list (P16), the buy question R:0D12:4CDF and the unit stack
     *      popup R:0866:1F69, each a box of the DOS menu R:1D05:0031 (the stack: its own loop R:0866:20F5..2256).  The
     *      bar is the DOS view's (ruling H2); the core's list or MenuZ is set only by a choice.  "Ready" is the
     *      dialog active (the buy question: its MenuZ in its input loop).  No row shows a Go Back or Cancel choice:
     *      DOS's -1 (Escape, a release off the box) is the dialog's own cancel (FCE). ---- */
    ROW("I-menu/list-mod", PDOS_AS_RLIST, PDOS_AC_ANY, PDOS_AA_MOD, PDOS_DEC_CONSUME, PDOS_AV_NONE, PDOS_I5_NONE, q_none,
        "Ctrl, Shift, Alt or a lock key alone: no key for kbhit (R:2045:2098)", "consumed", "R:2045:2098",
        "D4cF, D4-3"),
    ROW("I-menu/list-key", PDOS_AS_RLIST, PDOS_AC_READY, PDOS_AA_KEY, PDOS_DEC_RLIST, PDOS_AV_NONE,
        PDOS_I5_NONE, q_none,
        "a menu box's key (R:1D05:01DB..03FD): Up and Down move the bar (no wrap), a letter moves it to the next row "
        "whose hotkey matches, Return or Space choose its row, Alt+H chooses it with the help flag (the production "
        "menu: its Civilopedia entry, O8:062A), Escape is -1; a production menu's \"more...\" row shows the other page "
        "(R:0ADE:1474..1489); the stack popup: any key ends it (R:0866:2104..210D, a mouse present)",
        "the bar and the page are the DOS box's own (consumed); a chosen list item: the keys and clicks that make it "
        "the core's list selection, then Return (the HELP button for help); the buy question's item: its MenuZ item's "
        "click and Return; -1: the dialog's cancel (FCE's Escape); the stack: Return (OK)",
        "R:1D05:01DB..03FD, R:0ADE:1460..14E0, R:0D12:4E26..4E37, R:0866:20F5..2256; ChooseCityProduction's and "
        "ShowFindCityDialog's lists (LISTBOX keys and clicks), MenuZSubclassWndProc, UnitStackDialogSubclassProc",
        "C.12.8 I-menu, I-stack; P16, P26"),
    ROW("I-menu/list-press", PDOS_AS_RLIST, PDOS_AC_READY, PRESSES, PDOS_DEC_RLIST, PDOS_AV_NONE, PDOS_I5_NONE,
        q_none,
        "a mouse button on a menu box: the bar follows the held button over the rows, none off them, and the release "
        "chooses (R:1D05:014D..0233, the right button with the help flag); the stack popup: the left button on row r "
        "wakes that unit (R:0866:21C6..2259: the popup stays for more than one unit), any other button ends it",
        "a menu box: consumed, the release decides; the stack: a click on the core's row r (y 5 + 33 r + 16 in the "
        "dialog), with one unit then Return once the core has woken it; another press: Return",
        "R:1D05:014D..0233, R:0866:21B7..2259; UnitStackDialogSubclassProc (WM_LBUTTONDOWN, WM_LBUTTONUP: "
        "(y - 5) / 33)",
        "C.12.5, C.12.8 I-stack; P26 settled by the listing: one choice ends the popup only for one unit"),
    ROW("I-menu/list-release", PDOS_AS_RLIST, PDOS_AC_READY, PDOS_AA_LREL_ROW | PDOS_AA_LREL_OUT, PDOS_DEC_RLIST,
        PDOS_AV_NONE, PDOS_I5_NONE, q_none,
        "the release of a held button on a row (its choice) or off the box (-1, R:1D05:0340..0346)",
        "as the key's choice of that row; -1: the dialog's cancel (FCE's Escape), the buy question's \"No\"",
        "R:1D05:0337..0346", "C.12.5"),
    ROW("I-menu/list-char", PDOS_AS_RLIST, PDOS_AC_ANY, PDOS_AA_CHAR, PDOS_DEC_CONSUME, PDOS_AV_NONE, PDOS_I5_NONE, q_none,
        "no DOS counterpart (the key press decides)", "consumed", "-", "C.12.8"),
    ROW("I-menu/list-other", PDOS_AS_RLIST, PDOS_AC_ANY, ALL_KEYS | PRESSES | CHOICES, PDOS_DEC_CONSUME, PDOS_AV_NONE,
        PDOS_I5_NONE, q_none,
        "a key, press or release while the core's dialog is not active (its creation, a box over it)",
        "consumed", "-", "C.12.8"),

    /* ---- I-pedia, extension D7h: the DOS Civilopedia (SCENES-PLAY 7.13; pdos_scn_pedia.h; DOS-PROFILE rows 11,
     *      79..84, 99; scene PDOS_AS_PEDIA, before every other N scene; one decision, pdos_pedia_decide): the index
     *      O8:0000 in DOS's mouse mode (O8:0402..0492: a mouse present, so no G#3 cursor, H2) while the core's list
     *      dialog (dialog 130) is active ("MenuZ ready"), an entry page O8:062A while the core waits in
     *      RunPediaModalLoop ("in its intro"), else "MenuZ not ready" (the dialog's creation, ShowCivilopediaEntry
     *      before its page).  No row shows a Go Back or Cancel choice: EXIT is DOS's own label, its -2 the dialog's
     *      own cancel (FCE). ---- */
    ROW("I-pedia/mod", PDOS_AS_PEDIA, PDOS_AC_ANY, PDOS_AA_MOD, PDOS_DEC_CONSUME, PDOS_AV_NONE, PDOS_I5_NONE, q_none,
        "Ctrl, Shift, Alt or a lock key alone: no key for kbhit (R:2045:2098) or the page's wait (R:1459:0929)",
        "consumed", "R:2045:2098, R:1459:0929", "D4cF, D4-3"),
    ROW("I-pedia/index-key", PDOS_AS_PEDIA, PDOS_AC_READY, PDOS_AA_KEY, PDOS_DEC_PEDIA, PDOS_AV_NONE, PDOS_I5_NONE,
        q_none,
        "any key on the index with a mouse: EXIT (O8:0474..048F; arrows, m and x move the G#3 cursor only without a "
        "mouse, O8:049A..04F2)",
        "the list dialog's cancel (FCE's Escape): ShowCivilopediaSection ends",
        "O8:0402..04F2, O8:003C..0053; ShowCivilopediaSection's RunListBoxDialog",
        "C.12.7; ruling H2 (DOS's mouse mode, as the unit stack popup's)"),
    ROW("I-pedia/index-press", PDOS_AS_PEDIA, PDOS_AC_READY, PRESSES, PDOS_DEC_PEDIA, PDOS_AV_NONE, PDOS_I5_NONE,
        q_none,
        "a mouse button ([DB3A]) at (x, y): column (x - 10) / width and row (y - 16) / 7 name entry 26 column + row, "
        "whose O8:062A(item, category) opens; above y 16 MORE in column 0 (the complete index: its next 78 entries, "
        "O8:0025..0037), EXIT elsewhere; the right button EXIT; a place without an entry draws the index again",
        "an entry: the core's list item of the same (category, item) (decision 10's pairing) made the list box's "
        "selection by its keys and clicks, then Return; MORE: the DOS index's own next page (consumed); EXIT: the "
        "list dialog's cancel (FCE's Escape); the release consumed",
        "O8:0402..05EB, O8:0603; OnCivilopediaListSelect's sections and positions (g_pediaSectionIds, "
        "g_pediaSectionEnds, g_pediaItemsCopy), RunListBoxDialog",
        "C.12.7; BRIEF-d7 decision 10 (the pairing by evidence)"),
    ROW("I-pedia/page-key", PDOS_AS_PEDIA, PDOS_AC_INTRO, PDOS_AA_KEY, PDOS_DEC_PEDIA, PDOS_AV_NONE, PDOS_I5_NONE,
        q_none,
        "any key: the page's wait ends (R:1459:0918..0947; page A's at O8:0878, page B's at O8:16A0); a terrain with "
        "page A: its page B first (O8:087D)",
        "Return, and Space while the page's OK (101) has the focus, passed with their releases (they are "
        "RunPediaModalLoop's continue already: WM_CHAR 0Dh, the OK's command 65h); another key Return, pressed and "
        "released; a terrain's first key: DOS's page B drawn (the core waits once there), consumed",
        "R:1459:0918, O8:0878..087D, O8:16A0; RunPediaModalLoop (its WM_CHAR 0Dh test), dialog 130's OK 101",
        "C.12.7 (the Windows graphics' own keys passed, as I-city's)"),
    ROW("I-pedia/page-press", PDOS_AS_PEDIA, PDOS_AC_INTRO, PRESSES, PDOS_DEC_PEDIA, PDOS_AV_NONE, PDOS_I5_NONE,
        q_none,
        "a mouse button: the page's wait ends (R:1459:0922, [DB3A]); a terrain with page A: its page B first",
        "as the key: Return, or DOS's page B; the release consumed", "R:1459:0922, O8:0878; RunPediaModalLoop",
        "C.12.7 (both buttons: DOS's wait takes either)"),
    ROW("I-pedia/char", PDOS_AS_PEDIA, PDOS_AC_ANY, PDOS_AA_CHAR, PDOS_DEC_CONSUME, PDOS_AV_NONE, PDOS_I5_NONE, q_none,
        "no DOS counterpart (the key press decides)", "consumed", "-", "C.12.7"),
    ROW("I-pedia/other", PDOS_AS_PEDIA, PDOS_AC_WAIT, ALL_KEYS | PRESSES | CHOICES, PDOS_DEC_CONSUME, PDOS_AV_NONE,
        PDOS_I5_NONE, q_none,
        "a key, press or release while the core's list dialog is not active (its creation after an entry) or before an "
        "entry's page",
        "consumed", "-", "C.12.7"),

    /* ---- I-space, extension D7l: the DOS spaceship screen (SCENES-PLAY 7.16; pdos_scn_space.h; DOS-PROFILE rows 78,
     *      102): "ready" is the core's wait for a key or a click (EvaluateAndShowSpaceship with frames < 0, from its
     *      first copy of the port), "not ready" the rest of the screen's life.  The core ends its wait only at a
     *      character or a left click in its window, and asks the launch question at its Launch button; DOS ends the
     *      screen at any key or button and asks the question at 'l' or a button in the LAUNCH corner.  No row shows a
     *      Go Back or Cancel choice: DOS has none. ---- */
    ROW("I-space/mod", PDOS_AS_SPACE, PDOS_AC_ANY, PDOS_AA_MOD, PDOS_DEC_CONSUME, PDOS_AV_NONE, PDOS_I5_NONE, q_none,
        "Ctrl, Shift, Alt or a lock key alone: no key for the screen's wait (kbhit R:2045:2098 at O18:0B25)",
        "consumed", "O18:0B25, R:2045:2098", "D4cF, D4-3"),
    ROW("I-space/launch", PDOS_AS_SPACE, PDOS_AC_READY, PDOS_AA_HOTKEY, PDOS_DEC_STEPS, PDOS_AV_NONE, PDOS_I5_NONE,
        q_now_wnd,
        "with the LAUNCH label (the human's ship, frames < 0, the launch allowed: O18:0A94..0AA6): the key 'l' (6Ch "
        "only) or either button ([DB3A]) at x > F2h and y >= BEh: the launch question (O18:0B6C..0BE9; not asked "
        "when the ship is already launched, O18:0B89..0B96)",
        "a click on the core's Launch button (control 999): its WM_COMMAND ends the wait with the launch question "
        "(asked under the same conditions)",
        "O18:0B6C..0BE9; EvaluateAndShowSpaceship's Launch button and SpaceshipWndProc's WM_COMMAND",
        "C.12.7; ruling 4: the LAUNCH label at DOS's place, its input translated (BRIEF-d7)"),
    ROW("I-space/end", PDOS_AS_SPACE, PDOS_AC_READY, ALL_KEYS | PRESSES, PDOS_DEC_STEPS, PDOS_AV_NONE, PDOS_I5_NONE,
        q_now_wnd,
        "any other key (Alt keys and keys without a character too) or either button: the screen ends (O18:0B25..0B4C, "
        "O18:0BFC)",
        "a click in the spaceship window: its press and release end the wait (a character would too, but a key "
        "without one, an Alt key and the right button do not)",
        "O18:0AF3..0B4C, O18:0BFC; SpaceshipWndProc's WM_LBUTTONDOWN and WM_LBUTTONUP", "C.12.7"),
    ROW("I-space/busy", PDOS_AS_SPACE, PDOS_AC_WAIT, ALL_KEYS | PRESSES, PDOS_DEC_CONSUME, PDOS_AV_NONE, PDOS_I5_NONE,
        q_none,
        "a key or button while the screen is drawn, or in a showing with frames > 0 (which DOS ends at a key or "
        "button, O18:0B25..0B38)",
        "consumed: the core reads no input there and flushes it (its timed showing cannot be cut short)",
        "O18:0B25..0B38; EvaluateAndShowSpaceship's FlushInputEvents and DelayTimerTicks",
        "C.12.7; difference: the timed showing runs its full time"),

    /* ---- I-menu, extension D5b: a core MenuZ's re-skinned menu box on top of the N canvas (B 11.2, the boxes
     *      of ShowTextDialog's dialogs 136 and 145; C.12.5, C.12.8; DOS-PROFILE rows 14, 22) ---- */
    ROW("I-menu/help", PDOS_AS_RMENU, PDOS_AC_READY, PDOS_AA_HELP, PDOS_DEC_STEPS, PDOS_AV_NONE, PDOS_I5_C,
        q_now_wnd,
        "Alt+H or the right button on a box with help (the help flag, R:1D05:0180..0187, 03E3 -> 0386; the caller "
        "then shows the topic's help screen, SCENES 10.1, 10.3)",
        "a click (move, press, release) on the Help button of the box's dialog 145 (control 102, enabled and shown): "
        "the core's help for the box",
        "R:1D05:0180..0187, 03E3..0386; ShowTextDialog's dialog 145 and its Help button",
        "C.12.8 I-menu: help is the Help button of dialog 145 (extension D6f; on both canvases)"),
    ROW("I-menu/alt-right", PDOS_AS_RMENU, PDOS_AC_ANY, PDOS_AA_ALTKEY | PDOS_AA_RPRESS | PDOS_AA_CHAR,
        PDOS_DEC_CONSUME, PDOS_AV_NONE, PDOS_I5_NONE, q_none,
        "Alt+H or the right button without a Help button (the help flag, R:1D05:0180..0187, 03E3 -> 0386), Alt+V "
        "(sound, R:1D05:03E8 -> 039A) or another Alt key, a character",
        "consumed: the box's dialog has no Help button; command 109 has no posted path while MenuZ's loop runs "
        "(it takes its dialog's keys only, so no Alt key opens the menu bar)",
        "R:1D05:0180..0187, 03E3..03F8",
        "D5b: help and the sound toggle not offered on a re-skinned box; D6f: help offered where dialog 145 has its "
        "Help button (I-menu/help), the sound toggle not (a deviation from C.12.8's outline, recorded)"),
    ROW("I-menu/edge", PDOS_AS_RMENU, PDOS_AC_READY, PDOS_AA_EDGE, PDOS_DEC_CONSUME, PDOS_AV_NONE, PDOS_I5_NONE,
        q_none, "Up on the first row, Down on the last: the bar stays (R:1D05:0368..036E, 020B..0212)",
        "consumed (the core's MenuZ would wrap)", "R:1D05:0368..0374, 020B..0214",
        "no wrap, as I-title/edge (its repeats are decided again)"),
    ROW("I-menu/up-down", PDOS_AS_RMENU, PDOS_AC_READY, PDOS_AA_UP | PDOS_AA_DOWN, PDOS_DEC_PASS, PDOS_AV_NONE,
        PDOS_I5_NONE, q_none, "Up or Down with a row to move to (R:1D05:0368..0374, 020B..0214)",
        "the key unchanged: MenuZ moves its selection; the box follows at its next key poll",
        "R:1D05:03ED..03FA; MenuZSubclassWndProc", "-"),
    ROW("I-menu/escape-row", PDOS_AS_RMENU, PDOS_AC_READY, PDOS_AA_ESC_ROW, PDOS_DEC_STEPS, PDOS_AV_NONE, PDOS_I5_C,
        q_click_sel_return,
        "Escape on the tax or luxuries rate menu, the revolution question or the quit question (GAME > Quit, Alt+Q "
        "and Retire's): -1 (R:1D05:0200 -> 0392), which the caller treats as no change (R:0403:3696, R:0403:378A: the "
        "rates kept; R:0403:3567: no revolution; R:0403:38DA: no quit, no retirement); extension D7g: on the "
        "research choice -1, which the caller makes 0, its first advance (R:0ADE:1C8A..1C90)",
        "a click (move, press, release) on the control of the core item whose choice changes the same nothing (the "
        "rates: the row selected at the opening, the current rate; revolution, quit and retire: that row, never item "
        "1; the research choice: item 0, the first advance), then Return once the core's selection is that item",
        "R:1D05:0200..0208, R:0403:3696, R:0403:378A, R:0403:3567, R:0403:38DA, R:0ADE:1C8A..1C90; ShowTextDialog's "
        "callers",
        "O1 (the orchestrator's direction of 2026-10-16): box by box, only where the equivalence is proven "
        "(pdos_reskin_escape_item)"),
    ROW("I-menu/return-escape", PDOS_AS_RMENU, PDOS_AC_READY, PDOS_AA_RETURN | PDOS_AA_ESCAPE, PDOS_DEC_PASS,
        PDOS_AV_NONE, PDOS_I5_NONE, q_none,
        "Return: choose the row (R:1D05:01F8 -> 0377); Escape: -1 (R:1D05:0200 -> 0392)",
        "the key unchanged: WM_CHAR 0Dh chooses; Escape is the core's own (its dialog's cancel where it has "
        "one; dialogs 136 and 145 have none: the box stays)",
        "R:1D05:01F8..0208, 0377..0392; MenuZSubclassWndProc",
        "the user's rule of 2026-10-16: no Go Back or Cancel row; Escape is that button's DOS form; O1: where the "
        "caller's -1 is proven to be a core item's choice, I-menu/escape-row; the other boxes' -1 is D7's (per "
        "scene)"),
    ROW("I-menu/space", PDOS_AS_RMENU, PDOS_AC_READY, PDOS_AA_SPACE, PDOS_DEC_MAP, PDOS_AV_NONE, PDOS_I5_NONE,
        q_none, "Space: choose the row (R:1D05:01EB -> 0377)",
        "Return instead (press and release): MenuZ chooses on WM_CHAR 0Dh", "R:1D05:01EB..01F0, 0377..0383", "-"),
    ROW("I-menu/hotkey", PDOS_AS_RMENU, PDOS_AC_READY, PDOS_AA_HOTKEY, PDOS_DEC_STEPS, PDOS_AV_NONE,
        PDOS_I5_NONE, q_now_letter,
        "a character whose low 5 bits match the hotkey (the first letter) of a row k after the bar's row: the "
        "bar moves to k, nothing is chosen (R:1D05:03FD..03E0, 01C8)",
        "core item k's letter (press and release), which selects k; consumed when the core's letter search "
        "from its selection would select another item",
        "R:1D05:03B8..0401; MenuZSubclassWndProc's letter search", "hotkeys select only, as I-title/hotkey"),
    ROW("I-menu/key", PDOS_AS_RMENU, PDOS_AC_READY, PDOS_AA_KEY, PDOS_DEC_CONSUME, PDOS_AV_NONE, PDOS_I5_NONE,
        q_none, "any other key: no item found, nothing happens (R:1D05:03FD..03C1)", "consumed",
        "R:1D05:03B8..03C1", "-"),
    ROW("I-menu/press", PDOS_AS_RMENU, PDOS_AC_ANY, PDOS_AA_LPRESS, PDOS_DEC_DRAG, PDOS_AV_HIGHLIGHT, PDOS_I5_C,
        q_none,
        "a left press, and moves while it is held: the bar follows the row under the pointer (R:1D05:016A..01B7)",
        "consumed; the box's own highlight follows (the R element's hit geometry); the release decides",
        "R:1D05:016A..01D9", "-"),
    ROW("I-menu/release", PDOS_AS_RMENU, PDOS_AC_READY, PDOS_AA_LREL_ROW, PDOS_DEC_STEPS, PDOS_AV_NONE, PDOS_I5_C,
        q_click_sel_return,
        "the release in an enabled row k: k is chosen (R:1D05:01CD..01D9)",
        "a click (move, press, release) on item k's control; then Return once the core's selection is k",
        "R:1D05:01CD..01D9; MenuZ's RanDoMRadio item controls",
        "every row is a core item (the user's rule of 2026-10-16: no added Go Back or Cancel row)"),
    ROW("I-menu/release-outside", PDOS_AS_RMENU, PDOS_AC_ANY, PDOS_AA_LREL_OUT | PDOS_AA_LREL_ROW, PDOS_DEC_CONSUME,
        PDOS_AV_NONE, PDOS_I5_NONE, q_none,
        "the release outside the rows or on a disabled row (DOS: -1, or no choice; R:1D05:01B2, 01C5); a row's "
        "release while the box's MenuZ is not in its input loop",
        "consumed", "R:1D05:01A1..01CB", "-"),
    ROW("I-menu/wait", PDOS_AS_RMENU, PDOS_AC_INTRO | PDOS_AC_WAIT, PDOS_AA_KEY, PDOS_DEC_PASS, PDOS_AV_NONE,
        PDOS_I5_NONE, q_none, "a key while the box's MenuZ is not in its input loop (before its first key poll, "
        "or after it returned while its dialog is still shown)",
        "the key unchanged, to the core", "-", "Windows-only, pass"),

    /* ---- I-menu, extension D7g: the science advisor's recommendation (DOS-PROFILE row 22; docs/ext-D7g-record.md;
     *      the orchestrator's ruling of 2026-10-17 15:46): DOS draws it and goes on to the research choice at once
     *      (DGROUP:DB38 = 1: R:1D05:013A returns without a wait), so no action of the user's ends it; the
     *      presentation gives the core's box its Windows dismissal itself (pdos_reskin_advice_release). ---- */
    ROW("I-menu/advice", PDOS_AS_RMENU, PDOS_AC_ADVICE, ALL_KEYS | PRESSES | CHOICES, PDOS_DEC_CONSUME, PDOS_AV_NONE,
        PDOS_I5_NONE, q_none,
        "no input: the recommendation does not wait (R:0ADE:1B11..1B31, DGROUP:DB38 = 1, R:1D05:013A); the research "
        "choice follows at once and takes the next key or click",
        "consumed: the presentation gives the core's box the dismissal a Windows player gives it (Return, pressed "
        "and released, once, at a sync with the box's MenuZ in its input loop), so one choice ends both boxes",
        "R:0ADE:1B11..1B31, R:1D05:013A; CompleteResearch's recommendation (ShowTextDialog, dialog 136)",
        "the orchestrator's ruling of 2026-10-17 15:46 on the user's report (\"Your implementation does indeed "
        "display next advance advisor, but in Windows version logic, this should be adapted to DOS version "
        "logic.\")"),

    /* ---- I-menu, extension D6f: a re-skinned message box on top of the A canvas (draft B 11.2 B4, 11.3; the
     *      #MsgBox drawn as a DOS menu box at 2x over its window; C.12.8) ---- */
    ROW("I-menu/msgbox-key", PDOS_AS_AMSG, PDOS_AC_ANY, ALL_KEYS, PDOS_DEC_PASS, PDOS_AV_NONE, PDOS_I5_NONE, q_none,
        "a key on the box: Return or Space choose the highlighted row, Escape returns -1, Up and Down move "
        "(R:1D05:01EB..0208, 0368..0374)",
        "the key unchanged: the message box's own keys (Return and Space on the focused button, which the box's "
        "highlight follows; Escape its IDCANCEL; Tab and the arrows; a button's mnemonic)",
        "R:1D05:01EB..0208, 0368..0374; the w16 message box (user_msgbox.c)",
        "Windows-only, pass; the user's rule of 2026-10-16: the box has no Cancel row, Escape is the box's own"),
    ROW("I-menu/msgbox-press", PDOS_AS_AMSG, PDOS_AC_ANY, PDOS_AA_LPRESS, PDOS_DEC_DRAG, PDOS_AV_HIGHLIGHT, PDOS_I5_C,
        q_none,
        "a left press, and moves while it is held: the bar follows the row under the pointer (R:1D05:016A..01B7)",
        "consumed; the box's own highlight follows (frame-2 hit geometry); the release decides",
        "R:1D05:016A..01D9", "-"),
    ROW("I-menu/msgbox-release", PDOS_AS_AMSG, PDOS_AC_ANY, PDOS_AA_LREL_ROW, PDOS_DEC_STEPS, PDOS_AV_NONE, PDOS_I5_C,
        q_now_wnd, "the release in button row k: k is chosen (R:1D05:01CD..01D9)",
        "a click (move, press, release) on that button's control: the message box ends with its id",
        "R:1D05:01CD..01D9; the w16 message box's buttons", "-"),
    ROW("I-menu/msgbox-other", PDOS_AS_AMSG, PDOS_AC_ANY, PDOS_AA_RPRESS | PDOS_AA_LREL_OUT, PDOS_DEC_CONSUME,
        PDOS_AV_NONE, PDOS_I5_NONE, q_none,
        "the right button (the help flag, R:1D05:0180), the release outside the rows (-1, R:1D05:01B2) or after a "
        "press on another canvas",
        "consumed (Escape is the box's -1: I-menu/msgbox-key)", "R:1D05:0180..01CB", "-"),

    /* ---- I-menubar, extension D6f: the w16 menu loop with the DOS drop-downs on the A canvas (draft B 11.2, P24;
     *      SCENES 10.2: R:1C84; C.12.8; DOS-PROFILE row 121) ---- */
    ROW("I-menubar/sound", PDOS_AS_AMENU, PDOS_AC_ANY, PDOS_AA_SOUND, PDOS_DEC_STEPS, PDOS_AV_NONE, PDOS_I5_NONE,
        q_now_menu,
        "Alt+V in a drop-down: the sound toggle (a menu box's R:1D05:03E8 -> 039A)",
        "command 109 (Options, Sound) through its menu path, read from the menu at the press: the user's Alt ends "
        "the menu loop first, then the mnemonics of File, Options and Sound",
        "R:1D05:03E8..039A; the w16 menu loop (Alt ends it; WM_SYSCHAR opens a title's menu)", "C.12.8"),
    /* extension D6fS-b (the orchestrator's rulings H2 and M2): the deepest drop-down is the DOS menu box R:1D05:0000 in
     * its loop; its highlight is the DOS one (R:1D05:0238..0332 draws it whenever cur != prev) */
    ROW("I-menubar/dead", PDOS_AS_AMENU, PDOS_AC_ANY, PDOS_AA_DEAD | PDOS_AA_ALTKEY, PDOS_DEC_CONSUME, PDOS_AV_NONE,
        PDOS_I5_NONE, q_none,
        "Alt alone or with a key other than V in a menu box: nothing (the hotkey search finds no row, R:1D05:03FD); "
        "Alt+H the highlighted row chosen with the help flag (R:1D05:0386), its caller then shows that row's help",
        "consumed with its release: the menu loop never sees Alt (its Alt would end the loop or switch it to the bar); "
        "the rows' help has no Windows menu form",
        "R:1D05:03E3..03FD, 0386..038F; the w16 menu loop (VK_MENU ends it)",
        "extension D6fS-b (Alt+H's help on a row: a recorded deviation)"),
    ROW("I-menubar/edge", PDOS_AS_AMENU, PDOS_AC_ANY, PDOS_AA_EDGE, PDOS_DEC_CONSUME, PDOS_AV_NONE, PDOS_I5_NONE, q_none,
        "Up on the first row or with none highlighted, Down on the last: nothing (no wrap, R:1D05:0368..0371, "
        "020B..0214)",
        "consumed", "R:1D05:0368..0371, 020B..0214", "extension D6fS-b"),
    ROW("I-menubar/updown", PDOS_AS_AMENU, PDOS_AC_ANY, PDOS_AA_UP | PDOS_AA_DOWN, PDOS_DEC_CONSUME, PDOS_AV_STEP,
        PDOS_I5_NONE, q_none,
        "Up or Down: the highlight one row up or down, disabled rows included (R:1D05:0368, 020B; from none Down "
        "goes to row 0)",
        "consumed: the drop-down's DOS highlight moves (the view, pdos_reskin_view_row); the menu loop's own "
        "selection is never shown",
        "R:1D05:0368..0374, 020B..0217, 0238..0332", "extension D6fS-b (ruling H2)"),
    ROW("I-menubar/hotkey", PDOS_AS_AMENU, PDOS_AC_ANY, PDOS_AA_HOTKEY, PDOS_DEC_CONSUME, PDOS_AV_ROW, PDOS_I5_NONE,
        q_none,
        "a row's hotkey (the character after its leading space): the next row with it below the highlight is "
        "highlighted, nothing chosen (R:1D05:03FD, 03B8..03E0: no wrap)",
        "consumed: the DOS highlight moves to that row", "R:1D05:03FD, 03B8..03E0, 01C8",
        "extension D6fS-b (ruling H2)"),
    ROW("I-menubar/choose", PDOS_AS_AMENU, PDOS_AC_ANY, PDOS_AA_RETURN | PDOS_AA_SPACE, PDOS_DEC_STEPS, PDOS_AV_NONE,
        PDOS_I5_NONE, q_now_dchoose,
        "Return or Space: the highlighted row is chosen unless disabled (R:1D05:0377); none highlighted: -1, the "
        "menu ends (R:1D05:0337)",
        "a left press and release at the Windows item of the highlighted row (the item map); a row without a "
        "command (the blank rows, View Replay) or none highlighted: Alt down and up, the loop ends; a disabled row "
        "or a grayed item: nothing; an Options row: then Alt+the File letter and the Options letter (the popup "
        "opened again, ruling 4)",
        "R:1D05:01EB..0208, 0337..0392; R:1C84:013B..0199 (Options again); the w16 menu loop",
        "extension D6fS-b (rulings H2, 4)"),
    ROW("I-menubar/escape", PDOS_AS_AMENU, PDOS_AC_ANY, PDOS_AA_ESCAPE, PDOS_DEC_STEPS, PDOS_AV_NONE, PDOS_I5_NONE,
        q_now_dend,
        "Escape: -1, the menu ends (R:1D05:0392; in the Options box GAME ends too, R:1C84:0168)",
        "Alt down and up: the w16 menu loop ends (no command)", "R:1D05:0392; the w16 menu loop (VK_MENU)",
        "extension D6fS-b"),
    ROW("I-menubar/key", PDOS_AS_AMENU, PDOS_AC_ANY, ALL_KEYS, PDOS_DEC_CONSUME, PDOS_AV_NONE, PDOS_I5_NONE, q_none,
        "any other key in a menu box: nothing (Left, Right, Home, End, F10 and the characters without a row)",
        "consumed: the menu loop's own keys (the arrows' bar moves, Home, End, mnemonics) are Windows-only",
        "R:1D05:01EB..03FD", "extension D6fS-b (the user's DOS rule of 2026-10-16)"),
    ROW("I-menubar/press", PDOS_AS_AMENU, PDOS_AC_ANY, PDOS_AA_LPRESS, PDOS_DEC_PASS, PDOS_AV_NONE, PDOS_I5_A, q_none,
        "a press while a menu box is open: on the box a row highlighted (a disabled row keeps the last, the header "
        "none), the release there chooses it; on another box, the bar or elsewhere the menu ends at the release "
        "(R:1D05:016A..01D9)",
        "the press, its moves and its release through pdos_reskin_menu_mouse: on the deepest drop-down the DOS "
        "highlight and a point on no item, the release at its row's Windows item (an Options row: its popup opened "
        "again); on a lower drop-down or a hidden popup a corner off the menus (the loop ends); on the bar the "
        "Windows title of the DOS zone (x / 60, the 184 boundary); a move without the button does nothing",
        "R:1D05:016A..01D9, R:1C84:0019..002E; the w16 menu loop's mouse rules",
        "extension D6fS-b (ruling M2: the w16 loop's click model; DOS's quick click closing the menu and its idiv "
        "row 0 under the bar's y 5..7 are recorded deviations)"),
    ROW("I-menubar/rpress", PDOS_AS_AMENU, PDOS_AC_ANY, PDOS_AA_RPRESS, PDOS_DEC_CONSUME, PDOS_AV_NONE, PDOS_I5_NONE,
        q_none,
        "the right button in a menu box: as the left with the help flag (R:1D05:0180..0187): the row chosen at "
        "the release, its caller then shows that row's help",
        "consumed with its release: the rows' help has no Windows menu form", "R:1D05:0177..01D9",
        "extension D6fS-b (a recorded deviation)"),

    /* ---- I-play, extension D6f: the play screen on the A canvas (SCENES-PLAY 6.3: the keys R:0403:0676..0846 and
     *      R:0403:3ABD..3C40; C.12.8, C.12.9; DOS-PROFILE rows 121 onwards) ---- */
    ROW("I-play/fkey", PDOS_AS_PLAY, PDOS_AC_ANY, PDOS_AA_FKEY, PDOS_DEC_STEPS, PDOS_AV_NONE, PDOS_I5_NONE, q_now_ctrl,
        "F1..F10 (scan codes 3Bh..44h, R:0403:3B8A..3BFF): the reports (SCENES-PLAY 7.14)",
        "Ctrl+1..Ctrl+9, Ctrl+0 as a complete pair (Ctrl down, the digit down and up, Ctrl up): the accelerators of "
        "commands 401..406 and 501..504 (ACCELERATOR 128); the F key's release and repeats consumed",
        "R:0403:3B8A..3BFF; the core's accelerators (TranslateAccelerator)",
        "C.12.8 I-play; with Alt, Ctrl or Shift held an F key passes; F10 is not the Windows menu key here"),
    ROW("I-play/sound", PDOS_AS_PLAY, PDOS_AC_ANY, PDOS_AA_SOUND, PDOS_DEC_STEPS, PDOS_AV_NONE, PDOS_I5_NONE, q_now_menu,
        "Alt+V (2F00h, R:0403:3B9F -> 384E): the sound toggle, then its Sounds ON or OFF box",
        "command 109 (Options, Sound) through its menu path: the mnemonics of File, Options and Sound, the first "
        "with Alt (the user's held Alt serves), read from the menu at the press",
        "R:0403:384E..3898; the w16 menu loop (WM_SYSCHAR opens a title's menu, a mnemonic with one match acts)",
        "C.12.8 I-play; consumed when the path is missing or ambiguous (diag)"),
    ROW("I-play/game", PDOS_AS_PLAY, PDOS_AC_ANY, PDOS_AA_GAME, PDOS_DEC_STEPS, PDOS_AV_NONE, PDOS_I5_NONE, q_now_menu,
        "Alt+G, Alt+O, Alt+A, Alt+W, Alt+C (2200h, 1800h, 1E00h, 1100h, 2E00h; R:0403:3B72..3BB4 -> R:1C84:0000): "
        "the GAME, ORDERS, ADVISORS, WORLD and CIVILOPEDIA menus, row 0 highlighted (R:1D05:006F)",
        "the File, Orders, Advisors, World or Civilopedia menu opened by its title's mnemonic with Alt (the menu "
        "loop in its keyboard mode); its drop-down is the DOS menu with row 0 highlighted (ruling H2)",
        "R:0403:3A3B..3A4D, R:1C84:0000; the w16 menu loop",
        "OPEN L3 (D6f): DOS-only keys with core counterparts; extension D6fS-b: O, A, W and C"),
    ROW("I-play/quit", PDOS_AS_PLAY, PDOS_AC_ANY, PDOS_AA_QUIT, PDOS_DEC_STEPS, PDOS_AV_NONE, PDOS_I5_NONE, q_now_menu,
        "Alt+Q (1000h, R:0403:3B22 -> 38B6): quit, asked first (\"Are you sure you want to Quit?\")",
        "command 115 (File, Quit) through its menu path: the mnemonics of File and Quit, the first with Alt",
        "R:0403:38B6..38DA; the core's File, Quit",
        "OPEN L3 (D6f): a DOS-only key with a core counterpart (no Windows title has Q); the menu path, not "
        "Ctrl+Q, because the user's Alt is down"),
    ROW("I-play/dead", PDOS_AS_PLAY, PDOS_AC_ANY, PDOS_AA_DEAD, PDOS_DEC_CONSUME, PDOS_AV_NONE, PDOS_I5_NONE, q_none,
        "Alt alone (no menu key in DOS), Alt+O or a press on ORDERS without an active unit (R:1C84:01E0..01F0: no "
        "box)",
        "consumed with its release: the menu bar's keyboard mode and a grayed Orders menu are Windows-only",
        "R:0403:3ABD..3C40, R:1C84:01E0..01F0", "extension D6fS-b"),
    ROW("I-play/altkey", PDOS_AS_PLAY, PDOS_AC_ANY, PDOS_AA_ALTKEY, PDOS_DEC_CONSUME, PDOS_AV_NONE, PDOS_I5_NONE,
        q_none,
        "any other Alt key (R:0403:3ABD..3C40; Alt+H's help screens, R:0403:3ABD -> 389B)",
        "consumed: the other Windows titles' mnemonics and Alt keys are Windows-only (Alt+F4 is the host's)",
        "R:0403:3ABD..3C40",
        "extension D6fS-b (the user's DOS rule of 2026-10-16); Alt+H, Alt+R and Alt+M not compared (OPEN L3)"),
    ROW("I-play/pollution", PDOS_AS_PLAY, PDOS_AC_ANY, PDOS_AA_HOTKEY, PDOS_DEC_CHAR, PDOS_AV_NONE, PDOS_I5_NONE,
        q_none,
        "'p' (without Ctrl or Alt): the order 'p', Clean up Pollution for Settlers on a polluted square, as the DOS "
        "ORDERS box shows its key (R:1C84:023D..05B6); 'P' (Shift) is Pillage",
        "the character 'p' alone (WM_CHAR: EnqueueKey, the core's order 'p' in MoveCivUnits, as command 306's K "
        "posts it through PostOrderMenuKey); a key down would meet the accelerators, where P is Pillage (311); its "
        "repeats and release consumed",
        "R:1C84:023D..05B6; ACCELERATORS 128; PostOrderMenuKey; MoveCivUnits' order switch",
        "FB-134 (a player's report, 2026-11-25): 'P' with Shift or Caps Lock passes (Pillage)"),
    ROW("I-play/key", PDOS_AS_PLAY, PDOS_AC_ANY, ALL_KEYS, PDOS_DEC_PASS, PDOS_AV_NONE, PDOS_I5_NONE, q_none,
        "any other key on the play screen (R:0403:3ABD..3C40; the shared keys reach the same functions, CORR 8)",
        "the key unchanged: the Windows layout's keys and accelerators",
        "R:0403:3ABD..3C40; the core's key handlers and ACCELERATOR 128",
        "Windows-only, pass (C.12.9): S, t, ? and / not compared (OPEN L3); extension D6fS-b: the Alt keys are "
        "the rows above"),
    ROW("I-menubar/title", PDOS_AS_PLAY, PDOS_AC_ANY, PDOS_AA_ONBAR, PDOS_DEC_PASS, PDOS_AV_NONE, PDOS_I5_A, q_none,
        "a press on the menu bar (y < 8: R:0403:0676.., the menu under x / 60, R:1C84:0019..002E; the menu box "
        "with no row highlighted while the button is down)",
        "the press at the Windows title of the DOS zone under it (pdos_reskin_menu_mouse: the DOS bar is drawn at "
        "the DOS titles' places at 2x, extension D6fS-b), so it opens that menu",
        "R:1C84:0019..002E; the w16 menu loop (WM_NCLBUTTONDOWN on the bar)",
        "extension D6fS-b: the DOS x / 60 hit test with the ADVISORS / WORLD boundary at 184 (ruling 3; D6f's "
        "identity at the Windows extents replaced)"),
    ROW("I-play/press", PDOS_AS_PLAY, PDOS_AC_ANY, PRESSES, PDOS_DEC_PASS, PDOS_AV_NONE, PDOS_I5_A, q_none,
        "a press elsewhere on the play screen (the map, the minimap, the status panel: R:0403:0676..0846)",
        "the press unchanged at its virtual-screen point (the Windows layout); a drag from a DOS menu-box row "
        "never reaches here (the box's I-menu rows decide it, C.15.4 case 13)",
        "R:0403:0676..0846; the core's windows", "Windows-only, pass (C.12.9)"),

    /* ---- I-pass, extension D6f: frame 2 elsewhere (another window active, a dialog in the Windows layout) ---- */
    ROW("I-pass/key", PDOS_AS_ANONE, PDOS_AC_ANY, ALL_KEYS, PDOS_DEC_PASS, PDOS_AV_NONE, PDOS_I5_NONE, q_none,
        "a key on the A canvas outside the play screen", "unchanged", "C.12.1 (I2)", "Windows-only, pass"),
    ROW("I-pass/press", PDOS_AS_ANONE, PDOS_AC_ANY, PRESSES, PDOS_DEC_PASS, PDOS_AV_NONE, PDOS_I5_A, q_none,
        "a press on the A canvas outside the play screen", "unchanged at its virtual-screen point", "C.12.1 (I2)",
        "Windows-only, pass"),

    /* ---- frame 1 without a D4 scene (the N scenes of D5..D7 bring their rows; C.12.1 "D3") ---- */
    ROW("I-none/key", PDOS_AS_NONE, PDOS_AC_ANY, ALL_KEYS, PDOS_DEC_PASS, PDOS_AV_NONE, PDOS_I5_NONE, q_none,
        "a key or character in an N scene without a row", "unchanged", "C.12.1", "Windows-only, pass"),
    ROW("I-none/press", PDOS_AS_NONE, PDOS_AC_ANY, PRESSES, PDOS_DEC_CONSUME, PDOS_AV_NONE, PDOS_I5_NONE, q_none,
        "a press in an N scene without a row", "consumed: an N point has no target without a row (C.14.1)",
        "C.14.1", "-"),
};

const int pdos_adapt_nrows = (int)(sizeof pdos_adapt_rows / sizeof pdos_adapt_rows[0]);
