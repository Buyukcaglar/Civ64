/*
 * pdos_seq.h - the DOS profile's scene sequencer (extension D4b2b1; design docs/verify/ext-d1-draft-C.md
 * C.11.1..C.11.4, C.11.6; C.5.3, C.5.6, C.6.1, C.6.4, C.6.6).  The flow state of the core as far as the
 * DOS timelines need it, kept from the observer's probes and events (read only) and from B's scene stack
 * (pdos_scene_listen), and the live timelines it drives on the N machine pdos_mn():
 *
 *   - the intro (pdos_intro.h) starts at t0 = the probe CreateSequencePlayer 10B0:008A entry with ra
 *     11E0:00A5 (C.6.1, T1);
 *   - the DOS key of C.6.4: source 1 is the core's intro skip, the probe SetGameCursor 1098:096C entry with
 *     ra 11E0:08D7; source 2, a view action of the DOS filter stage (D4c), enters through pdos_seq_view_key;
 *   - the core leaving its title (MenuZ 1220:0156 exit with ra 11E0:0729) or starting Birth (SeekSequence
 *     10B0:005B entry with ra 11E0:01AA) while the intro runs: the intro is abandoned with finish (C.6.6);
 *   - every live timeline runs to an event's or probe's time before it is applied (C.5.3), and to the
 *     tick's time at every advance, whether the DOS profile is visible or not (C.5.6, the hidden-profile
 *     rule; present_tick advances every registered profile);
 *   - an unexpected core order abandons the running DOS sequence, lets the core-driven scene draw and
 *     counts PDOS_DIAG_SEQ (C.11.6); nothing asserts, nothing changes core state.
 *
 * The DOS view (D4b2b1).  From the intro's start until the core's next scene (Birth, the setup, play,
 * or RunIntroAndTitleMenu's exit) scene rows 1 (the intro), 25 (dialog 148, the movie window the core
 * opens at 11E0:003F, bound above row 1) and 2 (the title menu, dialog 139) are ready N rows
 * (pdos_scene_set_ready), so the N frame shows page 0 of pdos_mn(): the intro at the tick's time,
 * and after its hand-over the title box (below; D4b2b2), or the last DOS screen held after a preselection.
 * Rows of scenes with no DOS program yet are not ready: the profile presents the A frame (D4a).
 *
 * DOS Birth (extension D4b3; C.8, C.11.3).  The core's Birth start (SeekSequence 10B0:005B entry with ra
 * 11E0:01AA) finishes the intro (C.6.6) and starts DOS Birth (pdos_birth.h) at the probe's time, its t0
 * (T1), with DGROUP:D76A = the core's title choice 2 (Play on EARTH) and DGROUP:67FC = 0; the exit of
 * BeginWorldCreation sets 67FC and wakes the program (C.8.1, C.8.6); the core's Birth skip (SetGameCursor
 * entry with ra 11E0:094E) is a DOS key (C.8.4); the core's Birth end (DestroySequencePlayer entry with ra
 * 11E0:01E8) abandons a DOS Birth that has not reached its post-Birth steps and runs those steps on a
 * second timeline (C.8.8, sequence PDOS_SEQ_FX_FADE); a DOS Birth already in them continues (C.8.7, T4).
 * The Birth view: from Birth's start scene rows 9 (Birth), 3 and 5 (the world creation above it), 1, 25
 * and 2 (below it) and 21 (the setup dialog 144) are ready N rows, until the post-Birth steps have reached
 * the setup R:01A8:087C with the core at its setup or play (the setup page itself is D5c's, below), or an
 * unexpected order (C.11.6).
 *
 * Reads the emulation only through w16q_* (the MenuZ result, the movie dialog's handle) under
 * CIV_OBSERVER, inside the observer's guard; writes presentation memory only; posts nothing (the Birth
 * auto-continue of D4b4 below returns its two events to the filter stage, which host_sync.c posts: the
 * user's exception to I1/T3); draws no random number (P0).  Portable C (DESIGN.md 1).
 */
#ifndef PDOS_SEQ_H
#define PDOS_SEQ_H

#include <stdint.h>

#include "pdos_tl.h"

struct ObsEvent;
struct ObsProbe;
struct PdosMenuBox;

/* C.11.1: the core's scene as the probes of C.11.2 show it */
typedef enum PdosCoreScene {
    PDOS_CS_BOOT = 0,                /* before RunIntroAndTitleMenu's intro movie */
    PDOS_CS_INTRO,                   /* CreateSequencePlayer ra 11E0:00A5 */
    PDOS_CS_TITLE,                   /* GR_DialogOpen exit ra 11E0:06C5 (dialog 139), and back from a branch */
    PDOS_CS_LOAD,                    /* LoadGameFromFileDialog ra 11E0:0807 */
    PDOS_CS_CUSTOM,                  /* CustomizeWorldDialog ra 11E0:0826 */
    PDOS_CS_HOF,                     /* ShowHallOfFame ra 11E0:0847 */
    PDOS_CS_OUTRO,                   /* SeekSequence ra 11E0:0889 (100000) */
    PDOS_CS_BIRTH,                   /* SeekSequence ra 11E0:01AA (1000) */
    PDOS_CS_SETUP,                   /* RunNewGameSetup ra 11E0:020A */
    PDOS_CS_PLAY                     /* RunNewGameSetup's exit, GR_DialogClose ra 11E0:0217, the menu's exit */
} PdosCoreScene;

/* PdosCore.mz_kind: the MenuZ call site */
enum { PDOS_MZ_NONE = 0, PDOS_MZ_TITLE, PDOS_MZ_SETUP, PDOS_MZ_OTHER };

typedef struct PdosCore {
    uint8_t scene;                   /* PdosCoreScene */
    uint8_t mz_active, mz_ready;     /* MenuZ entered; its input loop waiting (mz_ready: D4b2b2) */
    uint8_t mz_kind;                 /* PDOS_MZ_* of the MenuZ entered last */
    int8_t mz_sel;                   /* the selection (D4b2b2), -1 none */
    uint8_t mz_items;                /* the radios 500..520 the MenuZ entered last created (extension D5a) */
    uint16_t mz_dlg;                 /* its dialog's hwnd, 0 unknown (extension D5a) */
    uint8_t setup_step;              /* 0..4 (C.11.4; extension D5a) */
    uint8_t world_running, world_done;
    int8_t title_choice;             /* MenuZ's result at its exit with ra 11E0:0729, -1 none */
    uint16_t movie_wnd;              /* dialog 148's hwnd (GR_DialogOpen exit ra 11E0:0044), 0 none; extension
                                        D5a: the dialog created inside that call (OBS_DLG_CREATE, template 148) */
    uint64_t t_scene_us;             /* the probe time of the last scene change */
    uint32_t mz_polls;               /* D4cF (R4): MenuZ's key polls (IsKeyPending ra 1220:0AA5 entries while a
                                        MenuZ is active) since the reset; pdos_pend.c's MZ_SEL rule */
    /* ---- extension D5a (C.11.2..C.11.4, C.11.6; see "The setup and the title branches" below) ---- */
    int8_t mz_goback;                /* Go Back (control 102 of the MenuZ dialog) at the MenuZ's first key poll:
                                        1 enabled, 0 disabled, -1 unknown */
    int8_t setup_mz_result;          /* the setup MenuZ's result (AX) at its last exit (ra 10E8:0528), -1 none */
    uint8_t setup_mz_step;           /* that MenuZ's step */
    uint8_t text_active;             /* RunTextInputDialog (ra 10E8:056F) entered and not returned */
    int16_t text_result;             /* its result (AX) at its last exit: 1 OK, -1 Go Back; 0 none */
    int16_t branch_result;           /* AX at the last exit of LoadGameFromFileDialog (ra 11E0:0807: -1 cancelled)
                                        or CustomizeWorldDialog (ra 11E0:0826: 0 OK); 0 none */
    uint16_t dlg_custom;             /* dialog 143's hwnd (GR_DialogOpen exit ra 1108:0290), 0 none or gone */
    uint16_t dlg_setup;              /* dialog 144's hwnd (GR_DialogOpen exit ra 10E8:0067) */
    uint16_t dlg_intro_text;         /* dialog 151's hwnd (GR_DialogOpen exit ra 10E8:10BE) */
    uint16_t edit_wnd;               /* the EDIT control 450 (RunTextInputDialog's), 0 none or gone */
    uint8_t edit_focus;              /* 1 while it has the focus (OBS_FOCUS) */
    uint32_t edit_events;            /* OBS_FOCUS and OBS_EDIT events on it since the reset (C.9: the text-entry
                                        cursor's phase restarts at each) */
    uint64_t edit_t_us;              /* the time of the last of them */
    /* ---- end of extension D5a ---- */
    uint32_t setup_mz_exits;         /* extension D5c: the setup MenuZ exits (ra 10E8:0528) since the reset: a new
                                        setup_mz_result for pdos_scn_setup.h's result screens */
} PdosCore;

/* ---- the DOS profile's calls (pdos_profile.c, draft B 2.1, C.3) ------------------------------------- */
/* the profile's reset: the timelines idle and bound to pdos_mn(), the core state BOOT, the call-site
 * rows resolved (an unresolved one is a configuration error: PDOS_DIAG_SEQ, the row never matches), the
 * scene-stack listener registered.  The step log sink is kept. */
void pdos_seq_reset(void);
/* unit MACB1: the core's last title choice (0 New Game, 1 Load a Saved Game, 2 EARTH, 3 Customize World, ...;
 * DGROUP:6B32's values), -1 before any; a later choice replaces it */
int pdos_seq_title_last(void);
void pdos_seq_on_event(const struct ObsEvent *e);
void pdos_seq_on_probe(const struct ObsProbe *p);
/* every live timeline runs to now_us (C.5.3); at every tick, visible or not (C.5.6) */
void pdos_seq_advance(uint64_t now_us);

/* C.6.4 source 2: a DOS key from a view action of the DOS filter stage (D4c): PDOS_KEY_ANY or a
 * shortcut letter ('N', 'L', 'E', 'C', either case).  The live timelines run to t_us first; the key goes
 * to the intro while its program runs, else to DOS Birth while its program runs before its post-Birth
 * steps (C.8.4), else nothing (the post-Birth fade consumes it, C.8.8). */
void pdos_seq_view_key(uint64_t t_us, int code);

/* the step log of every timeline (the headless harness's timeline.log, C.15.3); NULL: none.  Kept
 * across pdos_seq_reset. */
void pdos_seq_set_log(PdosLogFn fn, void *ctx);

/* ---- the title box (C.7, C.6.6; draft B 4.4, 11.5; extension D4b2b2) ----------------------------------
 * At the intro's hand-over (R:01A8:0486 follows O2:0000 at the same instant) the DOS view draws the title
 * box R:01A8:0494 on pdos_mn(): the menu box model (pdos_ui.h) of the registry string TITLE_MENU
 * (DGROUP:1AE2, read from the store at run time; extension D5P (c): its five DOS items only, no added Quit row),
 * at (100, 140) in the current port's font, whether or not the core is still in its intro (T4).  With a shortcut
 * preselection no box is drawn: the logo on black stays (T4 hold), unless the shortcut's translation is
 * cancelled (D4cF: pdos_seq_pend_cancelled below).  The highlighted row (C.7.2) is the
 * core's selection while its title MenuZ is ready (g_menuSelection 12B0:009C read at MenuZ's key poll,
 * IsKeyPending ra 1220:0AA5), else the view's own row (0 at first, moved by pdos_seq_title_view_row).
 * The core's title choice (MenuZ exit ra 11E0:0729) shows the chosen row and the box stays until the
 * core's next scene (C.7.4; the confirmation wait, the phrase boundary and the tune stop are omitted);
 * while the DOS intro still runs the choice finishes it first (C.6.6).  When the core opens dialog 139
 * again after a choice (back from Load, Customize or the Hall of Fame) the box is drawn again over the
 * current DOS screen (C.7.4, R:01A8:0807).  Each change is a step of sequence 1 in the step log:
 * title_box, title_row, title_chosen, title_redraw (arg: the row or the choice).
 * Extension D5P (the user's reports of 2026-10-16 about 13:45 and 13:56):
 *   (a) at the hand-over the screen under the box (page 0: the logo on black, and the DAC) is kept as the title
 *       picture.  A return to the title menu made in the Windows graphics (Customize World's Cancel, which has no
 *       DOS form; otherwise the DOS profile not visible when the core opens dialog 139 again: the Load's host
 *       chooser cancelled, the Hall of Fame closed) puts the title picture back before the box is drawn (step
 *       title_picture, arg 1; arg 0: without a hand-over in this intro, C.6.6, the screen O2's program leaves for
 *       the title is composed from LOGO.PIC), so the DOS view shows the title menu as it first appeared.  A return
 *       made in the DOS graphics keeps R:01A8:0807's redraw over the branch's screen.
 *   (b) the step title_shape precedes each title_redraw: arg 1 the box on the title picture (or the intro's screen),
 *       0 over a screen the branch drew (page 0 changed since the choice: the Hall of Fame, the DOS Load screen).  D5P
 *       made the box's shape follow it (square, 4:3); extension UX5 supersedes that: the title menu follows the 4:3
 *       option whatever the picture behind it (pdos_seq_square_scene 0).
 *   (c) the core's Quit (its item 5) has no DOS row: while the core's selection is Quit no row is highlighted
 *       (title_row arg -1); the adapters (pdos_adapt.c) then consume Return and Space and pass Up and Down.
 *   The C.6.6 box (the core's choice before the hand-over, over the pan or the logo) is laid out in the screen port's
 *   title font 1, as O2's program leaves it for R:01A8:0486 (O2:0BBE..0BC2), not in the credits' font 5. */
enum { PDOS_TB_NONE = 0, PDOS_TB_SHOWN, PDOS_TB_CHOSEN, PDOS_TB_HOLD };
int pdos_seq_title_state(void);               /* PDOS_TB_*: NONE while the intro view is off */
/* the box's model while it is drawn (SHOWN or CHOSEN), else NULL: for D4c's filter (pdos_menubox_row on
 * frame-1 points, pdos_menubox_hotkey, the rows' texts) */
const struct PdosMenuBox *pdos_seq_title_box(void);
/* D4c's view actions in the box (Up/Down, a drag; C.7.2, C.12.6 I-title T4 column): the view's own row
 * becomes `row` (0 .. nitems - 1) while the box is SHOWN and the core's title MenuZ is not ready; the
 * live timelines run to t_us first.  1 when the highlight was set, 0 otherwise. */
int pdos_seq_title_view_row(uint64_t t_us, int row);

/* C.11.5: 1 while a DOS intro or Birth timeline runs (Birth's program until its pointer show R:01A8:0875,
 * or the post-Birth timeline of C.8.8): the pointer is hidden whatever the Windows cursor; the profile
 * passes it to pdos_cursor_set_hidden_rule */
int pdos_seq_pointer_hidden(void);
/* extension D5f: 1 inside the intro movie dialog's GR_DialogOpen (ra 11E0:0044): its window (template 148) is the
   DOS view's, claimed by the owner of pdos_scn_setup (the core's movie, title backdrop and Birth frames there are
   replaced by the DOS screens) */
int pdos_seq_movie_opening(void);

/* The emulation reads of the sequencer (default: w16q_ret_ax and w16q_rd16 of g_menuSelection under
 * CIV_OBSERVER); tests replace them (NULL: the defaults) */
typedef struct PdosSeqQ {
    uint16_t (*ret_ax)(void);        /* AX at an exit probe (the MenuZ result) */
    int (*menu_sel)(int *sel);       /* g_menuSelection 12B0:009C: 1 with *sel, 0 when unreadable */
} PdosSeqQ;
void pdos_seq_set_query(const PdosSeqQ *q);

/* The frame watch (the harness's model goldens, C-9): after the intro starts, fn(ctx, F, t0 + pdos_frame_us(F))
 * is called once for each of the n frames (at most 16, any order), with every timeline at that instant and
 * the title box's hand-over applied; the frames are kept across resets; n = 0 or NULL: none. */
typedef void (*PdosWatchFn)(void *ctx, uint32_t frame, uint64_t us);
void pdos_seq_set_watch(const uint32_t *frames, int n, PdosWatchFn fn, void *ctx);
/* the same for DOS Birth (D4b3): frames of Birth's grid (t0 = its SeekSequence probe), from each Birth
 * start; the post-Birth timeline of C.8.8 is run to the instant too */
void pdos_seq_set_birth_watch(const uint32_t *frames, int n, PdosWatchFn fn, void *ctx);

/* ---- the Birth auto-continue (extension D4b4; the user's direction of 2026-10-15 about 10:00 UTC) ----------
 * The one exception to I1/T3 (no time-driven input), replacing T4's hold after DOS Birth: when DOS Birth has
 * reached its hand-over R:01A8:087C (pdos_birth_at_setup: the end of the file, wait(180) and the post-Birth
 * fade, or the DOS skip) while the core is still in its skip-able Birth (scene BIRTH, the world done:
 * BeginWorldCreation's exit ra 11E0:01B2; neither the core's skip, SetGameCursor ra 11E0:094E, nor its Birth
 * end, DestroySequencePlayer ra 11E0:01E8, seen), and the DOS profile is visible or the Birth synchronisation
 * follows this Birth (extension BS4, docs/verify/BRIEF-bs.md D7: pdos_profile_bs_active), the presentation gives the
 * core its Birth skip once: a player's Escape press and release (HOST_EV_KEYDOWN vk 1Bh scan 01h ch 801Bh,
 * HOST_EV_KEYUP vk 1Bh scan 01h), both returned by one call of pdos_seq_autocontinue_release at an
 * input-taking sync (the filter stage's pending release, present_input_release; host_sync.c posts them, O4).
 * The core's PumpMessagesCheckSkipInput 11E0:095F removes both and the WM_CHAR its TranslateMessage makes
 * in one call (docs/ext-D4b4-record.md has the proof).  With the Windows profile visible and no Birth
 * synchronisation nothing is produced; a switch to DOS later (the core still in Birth) produces it at the first
 * sync after the switch's tick.  With the synchronisation the visible profile does not matter (both views reach
 * their end at the DOS hand-over), and a switch changes nothing.
 * Not produced when the setting is off, after the core left Birth, or when a key or left-button press of
 * the player's has been posted since Birth's start (pdos_seq_note_press: the core's own poll takes that
 * one as its skip).  The setting is kept across pdos_seq_reset: off by default (the harness's runs, the unit
 * tests), on in civ64 (civ64_present_defaults) and with the harness's --birth-continue 1. */
struct HostEvent;
void pdos_seq_set_autocontinue(int on);
int pdos_seq_autocontinue_on(void);
/* the filter stage (input.c) notes every key press (HOST_EV_KEYDOWN) and left-button press
 * (HOST_EV_LBUTTONDOWN) it returns for posting: the core's movie skip input (PumpMessagesCheckSkipInput
 * 11E0:0973, 11E0:0986); pdos_seq_presses: the notes since the last reset */
void pdos_seq_note_press(void);
uint32_t pdos_seq_presses(void);
/* 1 while the DOS profile is the visible one (pdos_profile.c, the profile's bridge to the present layer:
 * present_profile_visible) */
int pdos_profile_visible(void);
/* 1 while the Amiga or the Atari ST profile is the visible one: their own owners take the start-up's input
 * (pdos_profile.c's bridge to the present layer: present_profile_visible) */
int pdos_profile_native_visible(void);
/* extension BS4 (BRIEF-bs.md D7): 1 while the Birth synchronisation follows a Birth (pdos_profile.c's bridge to
 * the present layer: present_birth_sync_active; 0 without it, under CIV_OBSERVER 0 and without DOS data) */
int pdos_profile_bs_active(void);
/* tests: that query replaced (NULL: pdos_profile_bs_active); kept across resets */
void pdos_seq_set_bs_query(int (*fn)(void));
/* extension D5P: tests: the visible-profile query of the title's returns replaced (1: the DOS profile visible; NULL:
 * pdos_profile_visible); kept across resets */
void pdos_seq_set_vis_query(int (*fn)(void));
/* the filter stage's pending release (a PiDispatch.pend_release; input.c's default, which D4c2's
 * pdos_pend_release calls in turn): 2 events when the skip is due and max >= 2, else 0 */
int pdos_seq_autocontinue_release(struct HostEvent *out, int max, uint64_t now_us);
/* the produced skips since the last reset (also the presentation diagnostic PDOS_DIAG_AUTOCONTINUE) */
uint32_t pdos_seq_autocontinue_count(void);
/* called once per produced skip, before its events are posted (the harness's coreinput.log line); NULL:
 * none; kept across resets */
typedef void (*PdosAutoFn)(void *ctx, uint64_t us);
void pdos_seq_set_autocontinue_hook(PdosAutoFn fn, void *ctx);

/* ---- extension D4cF (docs/verify/ext-d4c-review.md R1) -------------------------------------------------
 * The pending translations (pdos_pend.c) call this whenever they cancel a waiting translation (another
 * user action, the limit, a lost state, an overflow): that translation has not given the core its choice.
 * While the core has made no title choice, a DOS intro shortcut's preselection is then void, and the DOS
 * view takes DGROUP:6B32 as -1, the loop R:01A8:04BB..04C0 back to the title box R:01A8:0494: the box is
 * drawn (title_box; the core's selection while its title MenuZ is ready, else the view's own row) at once
 * when the view holds after the hand-over (PDOS_TB_HOLD), else at the hand-over.  The live timelines run to
 * t_us first; nothing while the intro view is off. */
void pdos_seq_pend_cancelled(uint64_t t_us);
/* ---- extension D5a: the setup and the title branches (C.11.2, C.11.3, C.11.4, C.11.6) -------------------
 * Kept in PdosCore from the probes and events of C.11.2 (read only):
 *   - the dialogs: each GR_DialogOpen 1098:124F exit at a row's call site takes the window of the dialog
 *     created inside that call (OBS_DLG_CREATE with the expected template; GR_DialogOpen returns only its
 *     status in AL, 1098:1604): 148 (ra 11E0:0044, movie_wnd), 143 (ra 1108:0290), 144 (ra 10E8:0067), 151
 *     (ra 10E8:10BE); each is forgotten at its OBS_WND_DESTROY;
 *   - the MenuZ children (OBS_WND_CREATE while a MenuZ runs): the MenuZ dialog (mz_dlg, the parent of its
 *     first static 400 or radio 500..520, 1220:0156 header step 6) and its radios (mz_items); Go Back, the
 *     control 102 of a dialog, from its creation style and OBS_WND_ENABLE (MenuZ 1220:07B6..080E enables or
 *     disables it); the selection stays g_menuSelection read at the key poll (D4b2b2: the core emits no
 *     OBS_CTL_CHECK);
 *   - the EDIT control 450 (OBS_WND_CREATE with that id; RunTextInputDialog 1220:16FD creates it and gives
 *     it the focus), its focus (OBS_FOCUS) and its changes (OBS_EDIT);
 *   - C.11.3: Load's exit returns to TITLE only when cancelled (AX -1, 11E0:0808); Customize's only when not
 *     OK (AX != 0, 11E0:0829); the Hall of Fame's always; otherwise the core goes on to its outro and then
 *     Birth (Customize) or play (Load, GR_DialogClose ra 11E0:0217);
 *   - C.11.4 (Open C-3 settled against RunNewGameSetup 10E8:0000): setup_step is identified at a setup
 *     MenuZ's first key poll (IsKeyPending ra 1220:0AA5; its items and Go Back exist by then, 1220:09B0 and
 *     1220:07FC/080E before 1220:0AA0): more than five radios is step 2 (the tribe list: "Custom." and two
 *     names per civilization, at least 7; steps 0 and 1 have 5); otherwise Go Back disabled is step 0
 *     (g_dialogMenuMode -1 at 10E8:01F1), enabled step 1 (mode 1 at 10E8:0280; step 2's at 10E8:0376).  At
 *     RunTextInputDialog's entry (ra 10E8:056F): step 3 when the last setup dialog was the step-2 MenuZ that
 *     returned 0 (Custom: no skip at 10E8:092E), else step 4 (step 3 is skipped going back, 10E8:05E3).
 *     An unknown Go Back keeps the step and counts PDOS_DIAG_SEQ;
 *   - C.11.6: a setup MenuZ, RunTextInputDialog or dialog 144 / 151 outside SETUP, dialog 143 outside
 *     CUSTOM, or a title branch outside TITLE is an unexpected order (the running DOS sequence abandoned,
 *     PDOS_DIAG_SEQ); no dialog or one of another template at one of the call sites above only counts
 *     PDOS_DIAG_SEQ and leaves that window unknown (0), since nothing of the flow depends on it.
 * Nothing is drawn for these scenes here (D5b..D5f; the setup pages are pdos_scn_setup.h's, below). */
/* ---- extension D5c: the setup pages (pdos_scn_setup.h; draft C C.8.7, C.8.8, C.12.7) ------------------------------
 * At the post-Birth steps' hand-over R:01A8:087C (pdos_birth_at_setup of DOS Birth or of the post-Birth timeline,
 * once per Birth) the sequencer calls pdos_setup_handover (the T4 difficulty page, C.8.7), and pdos_setup_sync after
 * every timeline run and at the end of every probe and event (the core's setup MenuZ takes the page over; its exits
 * draw the result screens).  While pdos_setup_shown, scene row 21 and the Birth view's rows are ready N rows (so the
 * page shows from the hand-over, before the core's dialog 144 exists, until the core's play), except during the
 * core's name pages (D5d).  An unexpected order (C.11.6) or a new Birth ends the setup view.  The step log (the
 * harness's timeline.log) gets the page's lines as sequence PDOS_SEQ_BIRTH steps (R:01A8:087C continues Birth's
 * DOS program): setup_page, setup_row, setup_result, setup_goback (pdos_scn_setup.h). */
/* 1 while the DOS post-Birth fade runs (Birth's post steps or the post-Birth timeline before the hand-over
 * R:01A8:087C): C.12.7's "during the post-Birth fade: consume" */
int pdos_seq_setup_fade(void);
/* the setup page's own row (T4, C.12.7; the adapters' view action): every live timeline to t_us first; 1 when moved */
int pdos_seq_setup_view_row(uint64_t t_us, int row);

/* ---- extension UX3 (begin; the user's direction of 2026-10-16 about 10:21); extension UX5 (the user's direction of
 * 2026-10-16 about 19:39: "4:3 shall be applied to DOS intro and DOS title screen also when selected") ----
 * 1 while the DOS view shows a screen that keeps square pixels under the "4:3 aspect ratio for 320 x 200
 * screens" option (profile.h square_only, present.c): DOS Birth only (its story, its end fade and the black hold,
 * until the setup page is shown at the hand-over R:01A8:087C).  Extension UX5b (the user's revision of 2026-10-17
 * about 07:00, item 3: "momentarily title screen is squashed to square aspect ... this transition shall be
 * seemless"): from Birth's first picture, O7:1A59 (pdos_birth_pictured), not from its start (SeekSequence ra
 * 11E0:01AA): until then page 0 still shows the title, which O7:1A39 fades to black, so the shape changes on that
 * black frame; a Birth that the core's Birth end abandons before its first picture (C.8.8: the post-Birth fade
 * fades the title) is never square; at the setup page the shape changes after the end fade's black.  0 for
 * every other scene, which follows the option: since UX5 the start-up sequence too (BOOT: the black before the
 * intro; the intro's credits, panorama and logo/title reveal; a held logo, PDOS_TB_HOLD) and the title menu (the
 * box after the intro, after a return from a title branch in either graphics, its chosen row through Start a New
 * Game's or Play on EARTH's outro), which UX3 kept square; the title's branches (Customize World, the Hall of Fame,
 * Load); the setup and name pages and the introduction text; play and everything after it; and any scene added
 * later.  A change of the option shows at once (present_set_options lays the frame out again).
 * Reads presentation state only (P0). */
int pdos_seq_square_scene(void);
/* ---- extension UX3 (end) ---- */

/* ---- state (tests, D4b2b2) ---------------------------------------------------------------------------- */
const PdosCore *pdos_seq_core(void);
const PdosTl *pdos_seq_intro(void);
/* 1 while the DOS view shows the intro and holds its last screen (scene rows 1, 25 and 2 ready) */
int pdos_seq_intro_view(void);
/* DOS Birth (D4b3): its timeline, the post-Birth timeline of C.8.8 (idle unless Birth was abandoned
 * before its post-Birth steps), and 1 while the Birth view is on (rows 9, 3, 5, 1, 25, 2 and 21 ready) */
const PdosTl *pdos_seq_birth(void);
const PdosTl *pdos_seq_birth_post(void);
int pdos_seq_birth_view(void);
/* the call-site rows that did not resolve at the last reset (0 with the observer's tables) */
int pdos_seq_config_errors(void);

#endif /* PDOS_SEQ_H */
