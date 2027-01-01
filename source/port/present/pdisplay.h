/*
 * pdisplay.h - the display axes of the Options' Display page (OPT-DISPLAY-MODEL-01..03, docs/display-model-record.md).
 *
 * Three axes, each independent of the others:
 *  - the play style: Windowed or Windowless play;
 *  - the windowed subtype: Simulated Windows 3.1, Simulated Apple System 7 or OS native windows; it is remembered
 *    while windowless play shows and returns with Windowed;
 *  - the OS native game menu, on or off; it does not depend on native windows.
 * Each axis has the player's choice (the intent, what the settings hold) and the one in effect. An axis this build
 * cannot show (System 7, native windows and the native menu have no adapter yet; windowless play needs the
 * observer) keeps its intent and falls back in effect: Windowed, Windows 3.1, no native menu.
 *
 * Settings: play_style (windowed, windowless), window_presentation (win31, system75, native) and native_game_menu
 * (0, 1). Builds before them wrote windowless only ("1" on), so an absent play_style reads the old key. A value not
 * understood reads as absent and stays in the file: a key is written only after the player's choice in the run.
 *
 * A change goes through one transition: the axes in effect for the new intent, prepared, published, and the old
 * presentation retired, in that order. It waits while the mouse is held by a game window or one of the emulated
 * menu, scroll, move or size loops (all of them take the emulated capture, as does the game while it waits for a
 * key or click), and takes effect at the first boundary after (pdisplay_boundary). A refused preparation keeps the
 * presentation in effect and the intent before the request; nothing is replayed to the game.
 *
 * Pure C, no host: the Windows and the macOS hosts share it.
 */
#ifndef PDISPLAY_H
#define PDISPLAY_H

#include <wchar.h>

enum { PDISPLAY_WINDOWED = 0, PDISPLAY_WINDOWLESS = 1, PDISPLAY_STYLES = 2 };
enum { PDISPLAY_WIN31 = 0, PDISPLAY_SYSTEM75 = 1, PDISPLAY_NATIVE = 2, PDISPLAY_SUBTYPES = 3 };

/* What this build and run can show, beside Windowed with Windows 3.1, which is always there. */
enum { PDISPLAY_CAN_WINDOWLESS = 1, PDISPLAY_CAN_SYSTEM75 = 2, PDISPLAY_CAN_NATIVE = 4, PDISPLAY_CAN_MENU = 8 };

typedef struct PDisplayAxes {
    int style;                         /* PDISPLAY_WINDOWED or PDISPLAY_WINDOWLESS */
    int subtype;                       /* PDISPLAY_WIN31, PDISPLAY_SYSTEM75 or PDISPLAY_NATIVE */
    int menu;                          /* 1: the OS native game menu */
} PDisplayAxes;

/* The settings' values, wide as the settings: L"windowed", L"windowless"; L"win31", L"system75", L"native". NULL
 * outside the ranges. */
const wchar_t *pdisplay_style_key(int style);
const wchar_t *pdisplay_subtype_key(int subtype);
/* The axis value of a key (exact, lower case), or -1 for NULL or an unknown value. */
int pdisplay_style_of(const wchar_t *key);
int pdisplay_subtype_of(const wchar_t *key);

/* The player's choice from the settings (NULL for an absent key): play_style, else the old windowless ("1"
 * Windowless, else Windowed); window_presentation, else Windows 3.1; native_game_menu "1" on, else off. Returns the
 * keys present but not understood (PDISPLAY_BAD_*); each reads as absent. */
enum { PDISPLAY_BAD_STYLE = 1, PDISPLAY_BAD_SUBTYPE = 2, PDISPLAY_BAD_MENU = 4 };
int pdisplay_intent(const wchar_t *play_style, const wchar_t *windowless, const wchar_t *window_presentation,
                    const wchar_t *native_game_menu, PDisplayAxes *out);

/* The axes in effect for an intent: each axis this build cannot show falls back. Returns the axes that fell back
 * (PDISPLAY_WHY_*). The subtype in effect is the remembered one also while windowless play shows. */
enum { PDISPLAY_WHY_STYLE = 1, PDISPLAY_WHY_SUBTYPE = 2, PDISPLAY_WHY_MENU = 4 };
int pdisplay_effective(const PDisplayAxes *intent, unsigned caps, PDisplayAxes *out);

int pdisplay_equal(const PDisplayAxes *a, const PDisplayAxes *b);

/* ---- the transition (OPT-DISPLAY-MODEL-02) ---- */

/* Why a change waits: the emulated capture is held. */
enum { PDISPLAY_BUSY_CAPTURE = 1 };

enum { PDISPLAY_UNCHANGED = 0, PDISPLAY_APPLIED = 1, PDISPLAY_DEFERRED = 2, PDISPLAY_REFUSED = 3 };

/* The presentation's part, any of them NULL: prepare stages the candidate (0 ready, else refused; nothing shown has
 * changed), publish makes it the one shown, retire frees what only the old one used. */
typedef struct PDisplayOps {
    int (*prepare)(void *ctx, const PDisplayAxes *from, const PDisplayAxes *to);
    void (*publish)(void *ctx, const PDisplayAxes *from, const PDisplayAxes *to);
    void (*retire)(void *ctx, const PDisplayAxes *from, const PDisplayAxes *to);
    void *ctx;
} PDisplayOps;

typedef struct PDisplayState {
    PDisplayAxes intent;               /* the player's choice */
    PDisplayAxes effective;            /* in effect */
    PDisplayAxes pending;              /* the axes waiting for a boundary, while has_pending */
    PDisplayAxes prior;                /* the intent before the waiting request: restored when it is refused */
    int has_pending;
    unsigned caps;
} PDisplayState;

/* The start: intent and the axes in effect for it, nothing waiting. The host shows the axes in effect itself. */
void pdisplay_init(PDisplayState *s, const PDisplayAxes *intent, unsigned caps);

/* The player's choice: the intent is want; the axes in effect for it are published now, or wait while busy is not
 * 0 (a newer request replaces a waiting one; one back to the axes in effect drops it). Returns PDISPLAY_*: UNCHANGED
 * when the axes in effect stay (the intent may still change), REFUSED with the intent and axes as before. */
int pdisplay_request(PDisplayState *s, const PDisplayAxes *want, unsigned busy, const PDisplayOps *ops);

/* A boundary: a waiting change is published when busy is 0. Returns PDISPLAY_UNCHANGED (nothing waits),
 * PDISPLAY_DEFERRED (still waiting), PDISPLAY_APPLIED or PDISPLAY_REFUSED (the intent of before the request back). */
int pdisplay_boundary(PDisplayState *s, unsigned busy, const PDisplayOps *ops);

/* OPT-DISPLAY-NATIVE-WINDOWS-02: a capability lost during the run (an adapter that failed, such as the native windows'
 * bridge when a host window cannot be made): the state's caps lose `lost`; the axes in effect for the intent fall
 * back at once (published, then retired; no prepare: the fallback, Windowed, Windows 3.1 or no native menu, needs
 * nothing staged, and it is never refused), and a waiting change is recomputed with the caps left. The intent stays
 * (remembered, as for an axis the build lacks). Returns the PDISPLAY_WHY_* axes that fell back now, 0 when nothing in
 * effect changed. */
int pdisplay_withdraw(PDisplayState *s, unsigned lost, const PDisplayOps *ops);

/* OPT-DISPLAY-NATIVE-WINDOWS-06: capabilities given back (the player tries a withdrawn adapter again): the caps gain
 * `caps`; nothing in effect changes until the next request (pdisplay_request) publishes the intent's axes. Returns the
 * caps now. */
unsigned pdisplay_admit(PDisplayState *s, unsigned caps);

#endif
