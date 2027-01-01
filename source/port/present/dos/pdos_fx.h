/*
 * pdos_fx.h - TX effects of the DOS N scenes after Birth (extension D5d; design docs/verify/ext-d1-draft-C.md C.9;
 * ext-d1-draft-B.md 9.3, Choice B11, RV2-18).  Created by D5d (D4b3 did not need it).
 *
 *   - The text-entry cursor's blink (SCENES 10.4; O23:04B9..0518): the cursor cell is recoloured 15 -> 11, the
 *     program waits 10 frames (R:0182:0134(10)), recolours it back and, when no key is waiting, waits 10 more;
 *     every key redraws the field and starts over with the cursor shown.  C.9: 10 frames on, 10 off, on the
 *     effect's own grid (M1) restarted at each OBS_FOCUS / OBS_EDIT event of the core's EDIT control.  The state
 *     at a time is a pure function of that time and the restart, so it never depends on when frames are taken.
 *   - The effect instances of the presentation-local generator (B 9.3, Choice B11): an instance's ordinal is the
 *     number of instances of that effect started before it since the profile's reset.  RV2-18: an instance is
 *     started (pdos_fx_start) only from on_event, on_probe or advance (the sequencer's steps), which run whether
 *     the profile is shown or not; frame(), peek(), the cursor and a profile switch never start one.
 *
 * Pure presentation: no emulation reads or writes, no clock (times are given), never g_randSeed.  Portable C.
 */
#ifndef PDOS_FX_H
#define PDOS_FX_H

#include <stdint.h>

#include "pdos_clock.h"
#include "pdos_mach.h"              /* extension D7a: PdosDac */
#include "pdos_rand.h"

/* ---- the text-entry cursor (C.9 "Text-entry cursor") ------------------------------------------------------- */
#define PDOS_FX_BLINK_ON 10          /* O23:04DE: mov ax, 0Ah; R:0182:0134 (the frames the cursor is shown) */
#define PDOS_FX_BLINK_OFF 10         /* O23:0514: mov ax, 0Ah; R:0182:0134 (the frames it is hidden) */

typedef struct PdosBlink {
    PdosGrid grid;                   /* the effect's own grid: t0 = the last restart */
    uint8_t started;
} PdosBlink;

/* the phase starts over at t_us with the cursor shown (a key, a caret move, the focus; the page's first draw) */
void pdos_blink_restart(PdosBlink *b, uint64_t t_us);
/* 1 when the cursor is shown at t_us: (frames run since the restart) mod 20 < 10; 0 before any restart */
int pdos_blink_on(const PdosBlink *b, uint64_t t_us);
/* the first virtual microsecond after t_us at which pdos_blink_on changes (PDOS_NONE before any restart) */
uint64_t pdos_blink_next(const PdosBlink *b, uint64_t t_us);

/* ---- effect instances and their generators (Choice B11) ----------------------------------------------------- */
#define PDOS_FX_EFFECTS 8            /* distinct effect names counted at once */
/* the profile's reset: every effect's count back to 0 */
void pdos_fx_reset(void);
/* a new instance of the named effect: its ordinal (0 for the first since the reset); RV2-18: called only from the
 * sequencer's steps (on_event, on_probe, advance) */
uint32_t pdos_fx_start(const char *effect);
/* the generator of instance `ordinal` of `effect`: pdos_srand(r, pdos_effect_seed(effect, ordinal)) */
void pdos_fx_rand(PdosRand *r, const char *effect, uint32_t ordinal);
/* the instances of `effect` started since the reset (tests) */
uint32_t pdos_fx_count(const char *effect);

/* ---- extension D7a: the return to the map (docs/verify/BRIEF-d7.md decision 3, ruling 3; draft C C.9 "Fade in";
 * TIMING 5.8; PALETTE.md R:0238:1B44, R:0238:1BEB) ---------------------------------------------------------------
 * DOS leaves a full-screen scene in one of three ways: R:0238:1B44 (the map slots stopped, a fade to black in 5 steps,
 * the map redrawn, then R:0238:1BEB), R:0238:1BEB alone (the city view: the play palette loaded and faded in from the
 * DAC the scene left, 5 steps at R:0238:1C86, the slots restarted after it without a capture, R:0238:1C8E) or no
 * fade (the O14 reports: O14:013B restores the saved screen, R:0866:25D7).  In civ64 the core has left the scene when
 * the A frame returns (D6e's trigger, RestoreMapAfterDialog's entry), so (ruling 3) only the fade-in is shown, on the
 * A canvas's play-palette layers, from that trigger; the fade-out of R:0238:1B44 is abandoned (the core left first,
 * C.9; the start is black, where that fade would have ended) and recorded as a difference; input passes.
 *   - An N renderer names its scene's exit kind when the scene ends (pdos_fx_exit_set); the trigger takes it.
 *   - The fade: TX on its own grid from the trigger's instant (M1); R:0000:04AA's 5 steps are 30 frames (M5), frame
 *     j (1..30) weighs pdos_fade_weight(j, 30) from the start to the target (the play palette the trigger set, D6e's
 *     pdos_play_back); not the session's first fade (M4: that was the intro's).  While it runs the map slots do not
 *     step (R:0238:1BFC stops them, R:0238:1C8E restarts them after the fade without a capture, OPEN L12): the
 *     caller holds pdos_play_cycle back (pdos_fx_return_active).
 *   - Abandonment (C.9): an N scene shown before the fade's end, or a new trigger, completes it at once (the target),
 *     since the play palette would otherwise stay dark; counted and logged.
 * Pure: the DACs are the caller's (pdos_ma()->dac and the N machine's), times are given. */
enum PdosExitKind {
    PDOS_EXIT_NONE = 0,              /* no fade: the scene restores the map (O14:013B, R:0866:25D7) */
    PDOS_EXIT_1B44 = 1,              /* R:0238:1B44: the play palette faded in from black */
    PDOS_EXIT_1BEB = 2               /* R:0238:1BEB alone: faded in from the scene's DAC */
};
#define PDOS_FX_RETURN_STEPS 5       /* R:0238:1C7F..1C86: R:0000:04AA(5, DGROUP:C5BE) */

/* the scene that ends names its exit kind (PDOS_EXIT_*); the last one named before the trigger counts */
void pdos_fx_exit_set(int kind);
/* the kind named and not yet taken by a trigger, -1 for none */
int pdos_fx_exit_pending(void);
/* the trigger at t_us: the pending kind is taken.  PDOS_EXIT_1B44 starts the fade from black, PDOS_EXIT_1BEB from
 * scene_dac (NULL: from *dac), to *dac as it is now (the target): *dac takes the start at once.  PDOS_EXIT_NONE and
 * no pending kind change nothing.  A fade still running is abandoned first.  Returns the kind taken, -1 for none. */
int pdos_fx_return(PdosDac *dac, const PdosDac *scene_dac, uint64_t t_us);
/* the fade at t_us: *dac takes the weight of the last frame run (written only when the weight changed); at its last
 * frame the target exactly, and the fade ends.  1 while it runs after the call. */
int pdos_fx_return_run(PdosDac *dac, uint64_t t_us);
/* abandonment: *dac takes the target at once, the fade ends (nothing when none runs) */
void pdos_fx_return_abandon(PdosDac *dac, uint64_t t_us);
int pdos_fx_return_active(void);
/* the first instant at which the running fade has written its target (its frame 30), 0 when none runs */
uint64_t pdos_fx_return_end_us(void);
/* counters since the reset: kinds taken by triggers (none, 1B44, 1BEB), fades ended, fades abandoned */
typedef struct PdosFxReturnDiag {
    uint32_t taken[3];
    uint32_t ended;
    uint32_t abandoned;
} PdosFxReturnDiag;
const PdosFxReturnDiag *pdos_fx_return_diag(void);
/* the step log (the sequencer's timeline.log sink, pdos_seq.c; NULL: none): ops "return" (arg the kind; dos
 * R:0866:25D7, R:0238:1B44 or R:0238:1BEB), "return_fade_end" and "return_fade_abandon" (arg the frames run), sequence
 * PDOS_SEQ_FX_FADE, frame 0 for the trigger and the fade's frame for its end.  Kept across pdos_fx_reset. */
struct PdosLogStep;
void pdos_fx_set_log(void (*fn)(void *ctx, const struct PdosLogStep *s), void *ctx);
/* ---- end of extension D7a ---- */

#endif /* PDOS_FX_H */
