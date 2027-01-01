/*
 * pdos_scn_city.h - the DOS city screen (extension D7d; docs/verify/BRIEF-d7.md unit D7d, decision 4 and its accepted
 * alternative; design docs/verify/ext-d1-draft-B.md 6.3, 7.5, 9.2, 8.3; draft C C.9, C.12.7 I-city, C.12.8;
 * docs/dos/SCENES-PLAY.md 7.1; DOS-PROFILE.md rows 97, 25, 85, 90..93, 1.7.2 I-city).
 *
 * The DOS-layout renderer (ruling 4's alternative, accepted with conditions by E4's orchestrator): the core's
 * interactive city screen (ProcessCity 1030:0000 in mode 1, its dialog 148, CityScreenWndProc 1030:9C17) is shown as
 * the DOS city screen R:0D12:0045 drawn on page 0 of the N machine from the core's state, read through the query
 * (w16q_read) and the map module's hooks only:
 *   - why not the logical replay: the core composes its city screen in two ports with DrawTileToPortPixels 11A8:15CE,
 *     which writes the bitmap's raw bits with no probe and no GDI event, so most of the core's drawing is never
 *     observed (recorded as a deviation from ruling 4's adopted proposal);
 *   - condition 1: read-only.  No core call, no core random number, no emulation write; presentation memory only (P0);
 *   - condition 2: the renderer transcribes the DOS display computation from the core's state (the worked squares'
 *     yields R:0D12:6ABC, the shield bonuses R:0D12:1357.., the trade routes R:0D12:283B.., the happiness stages of the
 *     HAPPY rows R:0D12:2AF2..32DD); at every render of the session's city its totals are compared with the core's
 *     (g_cityYields food, g_cityShieldTotal, g_cityTrade, g_cityHappyCount, g_cityUnhappyCount): a difference is
 *     counted (PdosCityDiag.mismatch_*), and the counters must be 0 in every test run that shows the city screen (a
 *     failing check of test_pdos_city and of ext_adapt's d7d pair);
 *   - condition 3: the core's totals win at run time: every total the screen shows (the resources rows, the luxury,
 *     tax and science row, the deficits, the citizens, the food and production boxes, the pollution) is the core's
 *     value; the transcription only places the per-square icons and the intermediate HAPPY rows.
 *
 * The session (the interactive screen of one city):
 *   - it starts at ProcessCity's entry with mode 1 (the core's argument; R:0D12:0045's mode 1): the dialog-148 window
 *     created before GR_DialogOpen's exit at 1030:00F8 is the city window, and the two GR_PortOpen calls of
 *     1030:019B (g_cityScreenPort) and 1030:01C3 (g_cityOverlayPort) name the ports whose bitmaps (+1Ah at their
 *     exits) are the city's;
 *   - at its start the N machine takes the play palette (PDOS_PAL_KEEP: R:0D12:0045 changes no DAC entry) and page 0
 *     is filled black (R:0D12:04A2..04BA);
 *   - the shadow owner "city" (B 7.5) claims the window and the two port bitmaps at the logical resolution; every
 *     drawing event on them is absorbed (counted: the core's own composition is not shown) and every copy that ends in
 *     the window (CopyPortToWindow 10D0:0854) renders the whole DOS screen again from the live state into page 0;
 *   - dynamic readiness (pdos_city_sync, after every event and probe): rows 97 and 25 are ready only while the topmost
 *     non-R level of the scene stack is the session's (its ProcessCity row 97, or row 25 bound to the city window): a
 *     scene the core opens over it (the city view's dialog 148, rows 88 and 25) shows its own frame (the A frame until
 *     its renderer exists); a class-R box over it (the production list, the Buy and sale questions) leaves it shown;
 *   - the end: the window's destruction (GR_DialogClose) or the session's ProcessCity exit: rows restored, the exit
 *     kind named for the return trigger (pdos_fx.h: R:0238:1B44 after a VIEW, RENAME, the map cursor or the sale of
 *     the City Walls (building bit 7, seen as the bit's loss between two renders), [6B64] = 1; else none,
 *     R:0ADE:040B..0419's restore of the saved screen), the step `city_end` logged.
 * The CHANGE blink (TX, C.9): while the production must change (R:0D12:489E..498E), the face of the CHANGE button is
 * recoloured 9 -> 14 for 10 frames and 14 -> 9 for 10 frames (R:0D12:49EF / 4A16, R:0182:0134(10)), on its own grid
 * from the render that found the condition (M1); pdos_city_advance applies each phase (no core decision: the core
 * blinks its own label).  The DOS sub-modes' cursors ('a' the unit cell, 's' the sold row, 'p' the map square) blink
 * the same way (R:0D12:4FFF.., 522A.., 53D2..).
 *
 * Input (I-city, pdos_adapt.c PDOS_AS_CITY, PDOS_DEC_CITY; DOS-PROFILE.md 1.7.2): pdos_city_key / pdos_city_press
 * decide a DOS key or press on the N canvas (R:0D12:4A4E..5CCF): a core key, a click at a core logical point of the
 * city window, Escape (the DOS screen exits on every key and press it does not handle; the adapter passes the key
 * itself when the core's screen leaves on it too: Escape, Return, e, q), or a view action of the DOS screen (its
 * sub-modes and the MORE page, consumed: no core state changes).
 *
 * Reads only through the query (w16q_* under the observer, nothing without it); writes presentation memory only; no
 * random number (P0).  Portable C (DESIGN.md 1).
 */
#ifndef PDOS_SCN_CITY_H
#define PDOS_SCN_CITY_H

#include <stdint.h>

#include "frame.h"
#include "pdos_mach.h"
#include "pdos_shapes.h"

struct ObsEvent;
struct ObsProbe;
struct PdosLogStep;
struct PdosShadow;

/* ---- the queries, injectable for tests ------------------------------------------------------------------------- */
typedef struct PdosCityQ {
    uint32_t (*read)(uint32_t vptr, void *dst, uint32_t n);     /* emulated memory: the bytes copied */
    const PdosShape *(*shape)(int family, int index);           /* the DOS shapes (pdos_shape), NULL none */
    /* a string of a registered DOS table (pdos_table_str): its bytes (not terminated) and length, NULL none */
    const uint8_t *(*str)(int table, uint32_t i, uint32_t *len);
    /* a registered DOS table's bytes (pdos_table), NULL none */
    const uint8_t *(*tab)(int table, uint32_t *len);
} PdosCityQ;
void pdos_city_set_query(const PdosCityQ *q);       /* NULL: the default; members left NULL keep the default */

/* ---- the map module's hooks (present/map/pmap_dos.c registers them at its reset; tests inject their own) ---------
 * Every hook reads the live state (pmap_src_live) at the call; x is wrapped by the hook, y may be off the map. */
typedef struct PdosCityMap {
    int (*terrain)(int x, int y);                   /* GetTerrainType 1110:16C0 (R:1AEA:134A); -1 off the map */
    int (*real)(int x, int y);                      /* GetTileImprovements 1110:199B (R:1AEA:1585): 1 city, 2
                                                       irrigation, 4 mine, 8 road, 10h railroad, 20h fortress, 40h
                                                       pollution */
    int (*special)(int x, int y);                   /* HasSpecialResource 1110:1C72 (R:1AEA:1836): 1 or 0 */
    int (*body)(int x, int y);                      /* GetBodyId 1110:1D99 (R:1AEA:1942: page 2 (x, y + 50)) */
    int (*unit_civ)(int x, int y);                  /* GetTileUnitCiv 1110:18CE (R:1AEA:14E0): -1 none */
    int (*unit_at)(int x, int y, int *civ);         /* FindUnitAtTile 1110:180E (R:1AEA:1458), -1 none */
    int (*seen)(int x, int y);                      /* g_tileVisibility[x * 50 + y] (13E8:000A), 0 off the map */
    /* R:1AEA:03BA(x, y): the square's layers at k = 1, its top-left at (dx, dy) of dst, clipped to clip */
    void (*square)(int x, int y, PdosSurf *dst, int32_t dx, int32_t dy, const PresentRect *clip);
    /* R:1AEA:11D4(x, y): the square, then its top unit (R:1AEA:1458, R:1AEA:0E29) */
    void (*square_unit)(int x, int y, PdosSurf *dst, int32_t dx, int32_t dy, const PresentRect *clip);
    /* R:1AEA:0FB3(civ, unit, x, y): the unit's shape and marks at (dx, dy) */
    void (*unit)(int civ, int unit, PdosSurf *dst, int32_t dx, int32_t dy, const PresentRect *clip);
} PdosCityMap;
void pdos_city_set_map(const PdosCityMap *m);       /* NULL: none (the map squares and units are not drawn) */

/* ---- the run (pdos_profile.c) ---------------------------------------------------------------------------------- */
/* forgets the session and the counters; registers the shadow owner "city" (the map hooks and the log are kept) */
void pdos_city_reset(void);
/* before the shadow engine's (the city window's creation and destruction) */
void pdos_city_on_event(const struct ObsEvent *e);
/* entries after the scene stack's push (the session's start, the ports); exits before its pop */
void pdos_city_on_probe(const struct ObsProbe *p);
/* after every event and probe: rows 97 and 25 ready only while the session's level is the topmost non-R level */
void pdos_city_sync(uint64_t t_us);
/* every tick: the CHANGE blink's and the sub-modes' cursor phases */
void pdos_city_advance(uint64_t now_us);
/* 1 while the session's screen shows on page 0 (its rows ready) */
int pdos_city_shown(void);
/* the city window while the session runs, 0 none */
uint16_t pdos_city_wnd(void);
/* 1 while a DOS cursor sub-mode runs on the shown screen (R:0D12:5000, 522B, 53D3 hide the pointer) */
int pdos_city_pointer_hidden(void);
/* 1 for a shadow of the owner "city" (the replay draws nothing there: pdos_replay.c decide) */
int pdos_city_owns(struct PdosShadow *s);
/* the step log (the sequencer's timeline.log sink): "city" (arg the city; dos R:0D12:0045), "city_draw" (arg the
 * renders so far; dos R:0D12:0483), "city_end" (arg the exit kind; dos R:0D12:5CC2) */
void pdos_city_set_log(void (*fn)(void *ctx, const struct PdosLogStep *s), void *ctx);

/* ---- input (I-city; pdos_adapt.c) --------------------------------------------------------------------------------
 * A DOS action on the N canvas while the city screen shows (pdos_city_shown): what the core gets. */
enum PdosCityAct {
    PDOS_CITY_NONE = 0,              /* consumed: a DOS view action (done here) or nothing the core has */
    PDOS_CITY_KEY,                   /* the core key `key` (its character message alone, pdos_adapt.c) */
    PDOS_CITY_CLICK,                 /* a left click at the core's logical point (x, y) of the city window */
    PDOS_CITY_EXIT                   /* the DOS screen ends: Escape to the core (or the key itself, pdos_adapt.c) */
};
typedef struct PdosCityIn {
    uint8_t act;                     /* PdosCityAct */
    uint8_t key;                     /* PDOS_CITY_KEY: the character as the core reads it (lower case, '1'..'9', '#') */
    int16_t x, y;                    /* PDOS_CITY_CLICK: the core's logical point (CityScreenWndProc's * 10 >> 4) */
    uint8_t rep;                     /* a key: 1 while a DOS cursor runs after it (its repeats are decided again) */
} PdosCityIn;
/* a key press: vk and its character (0 none); a press: right 0 or 1 at the N point (x, y).  The DOS screen's own
 * state (its sub-modes, the list page) changes here; the result says what the core gets.  t_us the action's time. */
void pdos_city_key(unsigned vk, unsigned ch, uint64_t t_us, PdosCityIn *out);
void pdos_city_press(int right, int32_t x, int32_t y, uint64_t t_us, PdosCityIn *out);

/* ---- counters (presentation-diag.log `city`) -------------------------------------------------------------------- */
typedef struct PdosCityDiag {
    uint32_t sessions;               /* screens started (ProcessCity mode 1) */
    uint32_t ends;                   /* ended (window destroyed or ProcessCity's exit) */
    uint32_t renders;                /* whole-screen renders (copies into the window, view actions, a re-show) */
    uint32_t draws;                  /* the core's drawing events on the city's surfaces, absorbed */
    uint32_t copies;                 /* copies touching the city's surfaces */
    uint32_t blinks;                 /* blink phases applied (CHANGE and the sub-modes' cursors) */
    uint32_t checks;                 /* renders whose totals were compared with the core's (condition 2) */
    uint32_t mismatch_food, mismatch_shields, mismatch_trade, mismatch_happy, mismatch_unhappy;
    uint32_t no_state;               /* renders refused: the core's city state unreadable */
    uint32_t stale;                  /* renders of another city's computation (g_currentCity), not compared */
    uint32_t keys, presses, views;   /* I-city: keys and presses decided, DOS view actions */
    uint32_t refused;                /* sales refused: the Windows list scrolled or its row out of its 12 rows */
} PdosCityDiag;
const PdosCityDiag *pdos_city_diag(void);
/* "city sessions .. ends .. renders .. ... mismatch_food .. ..." */
const char *pdos_city_diag_line(void);

/* ---- pure parts (tests) ------------------------------------------------------------------------------------------ */
/* the DOS production box's K (R:0D12:3D54..3D82): Clamp((cost - 1) / 10 + 1, (stored - 1) / 100 + 1, 99) */
int pdos_city_box_k(int cost, int stored);
/* the yield icons' spacing of R:0D12:692D (699D..69B6): 8 for a total <= 4, 5 for <= 6, else 3 */
int pdos_city_icon_step(int total);
/* the citizens' pitch of R:0D12:6ED4: width / size when 7 * size > width, else 7 */
int pdos_city_pitch(int size, int width);
/* the logical point of the core's 5x5 map cell (dx, dy) (CityScreenWndProc's grid 1030:656A: x 133.., y 27..) */
void pdos_city_map_point(int dx, int dy, int16_t *x, int16_t *y);
/* the logical point of the core's units-panel cell n (1030:63D1) and of its list row r (1030:6160) */
void pdos_city_unit_point(int n, int16_t *x, int16_t *y);
void pdos_city_list_point(int r, int16_t *x, int16_t *y);

#endif /* PDOS_SCN_CITY_H */
