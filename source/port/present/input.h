/*
 * input.h - the two input stages of the presentation (extension prompt 5.6 I1, I2, I7, I8, 5.11;
 * DESIGN.md 12.2, 12.5; claude/port/docs/verify/ext-d1-draft-A.md 10, 12.4).  Portable C (prompt 1).
 *
 * The arrival stage (arrive.c, always compiled; RV1-13) runs when a back end receives a host event
 * (Win32: the window procedure; the harness's 7.8 mode: its host-form script lines).  It applies the
 * host chords (Alt+Enter: full screen; Ctrl+Shift+Backspace: the graphics profile) and the modifier
 * hold rule (S2's Alt rule, FIDELITY F101, extended to Ctrl and Shift by decision K3: a modifier
 * press is held back until the next key event shows whether it belongs to a chord; the MK_SHIFT and
 * MK_CONTROL bits of a held key are masked in mouse moves and releases, RV1-15), maps the mouse into
 * the visible frame with the outside-image press rule (5.7, F100), latches each button press's class
 * until its release (RV2-3), and stamps every event with HostEvent.frame (the frame its coordinates
 * belong to; K5).  It is pure: state in, events out; the back end pushes the events into its ring
 * and acts on the command and the capture request.
 *
 * The filter stage (input.c, under CIV_OBSERVER) runs at w16's input-taking sync points just before
 * posting (host_sync.c): frames 0 and 3 pass unchanged (I2), 1 and 2 go to area C's adapters, 4 to
 * area D's ring translation, and a later part of an action area C decided goes to C (C-11).  Area C's
 * adapters are dos/pdos_adapt.h's (extension D4c1: the DOS intro, title box and Birth rows, the pairing
 * rule; a frame without a row passes its keys), area D's is pmap_filter_ring (M).
 * Extension UX4 (docs/ext-UX4-record.md): the keypad's 0 is the zoom reset also as VK_INSERT (its own scan code
 * 0x52, not extended), and Windows' own Shift release before a keypad key (PiKey.fake) is held back until the
 * next event shows whether it serves that chord.
 * Neither stage changes emulated state: the arrival stage writes only its own state and the
 * back end's ring; the filter only returns events, which host_sync.c posts (O4).
 */
#ifndef CIV_PRESENT_INPUT_H
#define CIV_PRESENT_INPUT_H

#include <stdint.h>

#include "host.h"

/* HostEvent.frame (draft A 10.1) */
enum PiFrame {
    PI_FRAME_WINDOWS = 0,   /* the Windows virtual screen: virtual-screen points */
    PI_FRAME_N = 1,         /* the N canvas (320x200): N points, converted by area C (I5) */
    PI_FRAME_A = 2,         /* the A canvas: virtual-screen points (area B/C) */
    PI_FRAME_LAYER = 3,     /* a map-layer point (M) and the parts of a view press: passed as 0 */
    PI_FRAME_RING = 4,      /* a ring square (M): x = col, y = row; translated or consumed (D 12.2) */
    PI_FRAME_AMIGA = 5,     /* native Amiga layout; pamiga_input translates at the guarded sync */
    PI_FRAME_ATARI_ST = 6,  /* separate native Atari input owner */
    PI_FRAME_SNES = 7,      /* the SNES pages (256 x 224 points); psnes_input translates at the guarded sync */
    PI_FRAME_MODERN = 8     /* MODERN-16: Modern's startup screens (1280 x 800 points); pmst_input_* translate */
};

/* ---- the arrival stage (arrive.c) ---------------------------------------------------------------- */
enum { PI_ALT = 1, PI_CTRL = 2, PI_SHIFT = 4 };      /* PiKey.mods: the host's modifiers */
typedef struct PiKey {
    uint8_t down;           /* 1 a press, 0 a release */
    uint8_t repeat;         /* a press with the previous-state bit (the host's auto-repeat) */
    uint8_t mods;           /* PI_ALT (Win32: WM_SYSKEYDOWN with the context bit), PI_CTRL, PI_SHIFT */
    uint16_t vk, scan;      /* the virtual key (its low byte names it) and the scan code (+0x100) */
    uint16_t ch;            /* the host's Windows-1252 translation of a press, 0x8000 | char; 0 none */
    /* extension UX4 (begin): 1 when the host itself generated the keystroke (Win32: FAKE_KEYSTROKE, lParam bit
     * 25, as the Shift release Windows puts before a keypad key with Num Lock on and Shift down); the arrival
     * stage holds such a Shift release back until the next event (arrive.c); 0 for the player's keys and every
     * scripted line */
    uint8_t fake;
    /* extension UX4 (end) */
} PiKey;

/* the host commands (one per arrival at most); PI_CMD_CLOSE: Alt+F4, the host's exit (UX1) */
enum { PI_CMD_NONE = 0, PI_CMD_FULLSCREEN, PI_CMD_PROFILE, PI_CMD_ZOOM_IN, PI_CMD_ZOOM_OUT,
       PI_CMD_ZOOM_RESET, PI_CMD_CLOSE };
/* PiOut.capture: the back end takes the mouse capture (a press), or releases it when it holds it
 * (a release with no button down) */
enum { PI_CAPTURE_NONE = 0, PI_CAPTURE_TAKE = 1, PI_CAPTURE_RELEASE = 2 };
/* the events of one arrival: at most 8 except at focus loss, which releases every key still down
 * (S2: a Tab first when Alt is down, then up to 256 keys) */
#define PI_OUT_MAX 264
typedef struct PiOut {
    HostEvent ev[PI_OUT_MAX];
    int n;
    int cmd;                /* PI_CMD_* */
    int cmd_steps;          /* PI_CMD_ZOOM_IN / _OUT: how many levels (the wheel's full notches) */
    uint8_t cmd_at;         /* the command has an anchor: */
    int32_t cmd_hx, cmd_hy; /* the wheel's host point (from M on) */
    uint8_t capture;        /* PI_CAPTURE_* */
} PiOut;

/* A key press or release (k->down).  Characters without a key down: pi_arrive_char. */
void pi_arrive_key(const PiKey *k, PiOut *o);
/* A character message without a key down (Win32 WM_CHAR / WM_SYSCHAR, already Windows-1252). */
void pi_arrive_char(uint16_t ch, uint16_t scan, PiOut *o);
/* A mouse event: type HOST_EV_MOUSEMOVE, _LBUTTONDOWN, _LBUTTONUP, _RBUTTONDOWN or _RBUTTONUP, at the
 * client point (hx, hy), buttons the host's MK_ flags (Win32: wParam). */
void pi_arrive_mouse(uint16_t type, int32_t hx, int32_t hy, uint16_t buttons, PiOut *o);
/* The mouse wheel (I8): never an event; from M on it zooms over the map (nothing in D3). */
void pi_arrive_wheel(int32_t hx, int32_t hy, int16_t delta, PiOut *o);
/* Extension LP: the host's "Mouse wheel zooms the map" item is off, so the wheel is not given to
 * pi_arrive_wheel: the deltas not yet a step are dropped (nothing is left to a later notch). */
void pi_arrive_wheel_clear(void);
/* The host window lost the keyboard focus: held modifiers are dropped (never delivered), delivered
 * keys are released (S2, with a Tab first while a delivered Alt is down).  The buttons stay down
 * until the capture goes (S2; pi_arrive_capture_lost). */
void pi_arrive_focus_lost(PiOut *o);
/* Read-only: a key whose down was delivered by arrival still awaits its up.
 * Held-back/chord-served keys are excluded; their ups may never be delivered.
 * KEYPAD-NAV: vk is the key as the filter stage saw it: a keypad key that pi_keypad_nav gave as its navigation key
 * is held as that navigation key, not as the host's key. */
int pi_arrive_key_held(unsigned vk);
/* KEYPAD-NAV (a player's report: the numeric keypad moves units on the map but does not move the highlight in the
 * menus, the setup lists, Diplomacy and the other popups, where only the dedicated arrow keys do).  The keypad's
 * navigation keys are the eight keys with the scan codes 47h..51h without the extended flag, less '-' (4Ah), 5 (4Ch)
 * and '+' (4Eh): 7 8 9 4 6 1 2 3, which a host gives as VK_NUMPAD1..9 with the digit's character (Windows with
 * Num Lock on; a Mac always) or as the navigation key without one (Windows with Num Lock off).  pi_keypad_nav
 * rewrites such a key event into the dedicated key's: the navigation virtual key (Home, Up, PgUp, Left, Right, End,
 * Down, PgDn), the scan code with the extended flag (+0x100) and no character, so that every consumer after it (each
 * graphics set's filter, the emulated Windows controls, menus and dialogs, the game) sees the dedicated key and
 * nothing else.
 * `nav` says whether the place that takes the keys now wants them so (0: the key stays the host's).  It is asked
 * for a press only: the press's repeats and its release follow the press whatever `nav` is then, so a posted press
 * always has its own release (a release is rewritten as its press was, also when it comes twice: a focus loss's
 * and the player's).  1 when the event was rewritten, else 0 (another key, or a keypad key that stays the host's).
 * Rewriting twice changes nothing (the rewritten scan code is no keypad's).
 * Each host key event passes it once, in arrival order, where host input is taken: host_sync.c's take_input for
 * the game's syncs (which knows whether a menu, a list or a menu box takes the keys, a text field has the focus or
 * the map takes the movement keys) and slots.c for the Save/Load slot screens' own loop.  State in, event out;
 * it never changes emulated state; it is compiled in every variant. */
int pi_keypad_nav(HostEvent *ev, int nav);
/* Unit MACB2 (the user's report of 2026-10-23: releasing Shift and Command after Shift+Command+Delete ended the
 * intro): the host took a key combination of its own that never reaches this stage (macOS: every key pressed with
 * Command, the Mac's menus and key equivalents such as Shift+Command+Delete, the graphics switch).  The modifier
 * presses held back serve it, as a chord's: neither they nor their releases reach the game.  Keys already delivered
 * stay as they are.  No event results. */
void pi_arrive_host_shortcut(void);
/* The mouse capture went elsewhere: the buttons still down are released with their latched class.
 * Extension D4cF (review R5): each such release carries HostEvent.ch PI_CH_CAPTURE_LOST (the user released
 * nothing; area C's DOS title-box drag then chooses no row).  A mouse event's ch is otherwise 0, and
 * host_sync.c never posts a mouse event's ch. */
#define PI_CH_CAPTURE_LOST 0x0001u
void pi_arrive_capture_lost(PiOut *o);
/* The host window's close box (HOST_EV_QUIT). */
void pi_arrive_quit(PiOut *o);
/* Forgets every held key, chord, button, latch and position (present_reset; a new host window). */
void pi_reset(void);

/* The map layer's point classification (area D, pmap_layer_point, from M on; D 12.1).  NULL (the
 * default; D3): no layer, so only presses off the layer occur (today's behaviour).  The function
 * fills sx, sy with the virtual-screen point (in the view, or the clamped nearest point: the
 * nearest point of the view, then the nearest visible client point) for every kind, which the
 * parts of a held view press use, and col, row for a ring square. */
enum { PI_LAYER_GONE = -1,  /* no layer drawn (M): the visible frame's mapping applies to every
                               part, those of a held view press too */
       PI_LAYER_NONE = 0,   /* not in the layer: the visible frame's mapping applies */
       PI_LAYER_VIEW,       /* in the view, client pixel visible */
       PI_LAYER_COVERED,    /* in the view, client pixel covered by a window */
       PI_LAYER_RING,       /* a ring square (level -1) */
       PI_LAYER_POLE };     /* beyond the poles */
typedef struct PiLayerPt {
    int kind;               /* PI_LAYER_* */
    int32_t sx, sy;
    int16_t col, row;
} PiLayerPt;
typedef void (*PiLayerFn)(int32_t hx, int32_t hy, PiLayerPt *pt);
void pi_set_layer(PiLayerFn fn);

/* ---- the filter stage (input.c; CIV_OBSERVER only) ----------------------------------------------- */
#define PI_MAX_OUT 16       /* events one host event may become at the sync (C.21 A-3) */
/* Extension FCE (docs/ext-FCE-record.md): a HOST_EV_CHAR whose buttons are PI_CHAR_TO_DIALOG is for one dialog,
 * the window handle in its x: host_sync.c posts the character as input for that dialog itself through
 * w16_dlg_post_char (user_dlg.c), which refuses a dialog with an IDCANCEL control, a hidden or disabled one.
 * Only area C's DOS adapter makes it (pdos_fce.h: Escape on the core's list and modal dialogs whose DOS screen
 * leaves with Escape); the arrival stage's characters have buttons 0. */
#define PI_CHAR_TO_DIALOG 0x0001u
/* One host event at the sync point, by its stamped frame (draft A 10.1, C.12.1): 0..max events to
 * post.  An unknown frame is consumed and counted (present_input_unknown). */
int present_input_filter(const HostEvent *ev, HostEvent *out, int max);
/* Once per input-taking sync, after that sync's host events: area C's released pending
 * translations (I4; pdos_pend_release); 0 when the DOS profile is not registered. */
int present_input_release(HostEvent *out, int max);
uint32_t present_input_unknown(void);
/* Extension D4b4: present_input_filter notes every key press (HOST_EV_KEYDOWN) and left-button press
 * (HOST_EV_LBUTTONDOWN) it returns for posting to the DOS sequencer (pdos_seq_note_press): the core's
 * movie skip input (PumpMessagesCheckSkipInput 11E0:0973, 11E0:0986), which the Birth auto-continue
 * leaves to the player when one came (pdos_seq.h). */
/* The entries of areas C and D the filter calls (C.12.1, D 12.2).  Tests install their own; NULL
 * restores the defaults: area C's pdos_adapt_note and pdos_adapt_filter (D4c1), its pending
 * translations as the pending release (D4c2: pdos_pend_release, which calls D4b4's Birth
 * auto-continue pdos_seq_autocontinue_release in turn) and, from M on, pmap_filter_ring for the
 * ring. */
typedef struct PiDispatch {
    int (*adapt_note)(const HostEvent *ev);                       /* pdos_adapt_note */
    int (*adapt_filter)(const HostEvent *ev, HostEvent *out, int max);   /* pdos_adapt_filter */
    int (*pend_release)(HostEvent *out, int max, uint64_t now_us);       /* pdos_pend_release */
    int (*filter_ring)(const HostEvent *ev, HostEvent *out, int max);    /* pmap_filter_ring */
} PiDispatch;
void present_input_set_dispatch(const PiDispatch *d);

#endif /* CIV_PRESENT_INPUT_H */
