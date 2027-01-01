/*
 * pdos_ublink.h - the DOS blink's own clock (extension DBL; docs/ext-DBL-record.md).  The user's revision items of
 * 2026-10-17 (about 07:00 UTC) "DOS units blinks at slightly faster rate" and "End of turn blinks at slightly faster
 * rate", clarified at about 07:50 UTC: "I meant 'the real DOS game blinks faster'".
 *
 * The DOS game blinks the active unit (its square on the map and its small-map pixel) and "End of Turn" in
 * R:0866:0AD6(civ, unit, cx, cy), called from the main loop R:0403:0655 before the key read (DOS listing;
 * docs/dos/SCENES-PLAY.md 6.1):
 *   phase A  R:0866:0B75..0C12: the square without the unit (R:1AEA:03BA), the small-map pixel in colour 15
 *            (R:1AEA:17FF), or for unit 80h "End of Turn" at (4, 124) in colour 7 (R:0182:005C); then
 *            wait(n) R:0182:0134 with n = 1 when a key is waiting (kbhit R:2045:2098), else 10 (R:0866:0C00..0C12);
 *   phase B  R:0866:0C1A..0CD0: the unit (R:1AEA:0E29), the pixel in colour 1 (ocean, R:1AEA:134A = 0Ah) or 2, or
 *            "End of Turn" in colour 0; the same wait (R:0866:0CBE..0CD0);
 *   then R:01A8:0223 polls the mouse and the loop ends when a key is waiting or DGROUP:DB3A (a mouse button) is not 0
 *   (R:0866:0CD8..0CED), else it starts again with phase A (jmp R:0866:0B75).
 * wait(n) counts frame routines R:0000:0345 (TIMING.md 3.3), and the drawing between the waits takes no time on the
 * DOS clock model (pdos_clock.h M2): 10 frames a phase, a cycle of 20 frames, 285.35 ms at the VGA frame of 17,024
 * PIT clocks (70.086 Hz, M1).  The loop always ends after a phase B.
 *
 * In the DOS graphics the core still decides what blinks and when: BlinkActiveUnitUntilInput 11C0:0EC2's entry starts
 * the blink with the core's civ and unit, its end stops it (the core's own blink, TickCount() % 60, a second with half
 * shown, stays the Windows graphics').  This clock decides the phase: phase A from the start for 10 frames on its own
 * grid (M1, t0 = the start), then phase B for 10 frames, and so on.  The 1-frame phases of a waiting key are not
 * modelled: the core ends its loop at the key at once, and the end shows phase B, as the DOS loop ends.  While the
 * core's loop is held in a modal loop of the host (a menu tracked, a window moved or sized: the DOS game opens its
 * menus only after the blink loop, which ended with phase B) phase B holds; when it ends the grid starts again at that
 * time with phase A (the DOS main loop calls the blink again after a menu).
 *
 * Pure: times are given, no emulation read, no random number, nothing the core sees (P0).  Portable C (DESIGN.md 1).
 */
#ifndef PDOS_UBLINK_H
#define PDOS_UBLINK_H

#include <stdint.h>

#include "pdos_clock.h"

#define PDOS_UB_PHASE_FRAMES 10u      /* R:0866:0C0E and 0CCC: mov ax, 0Ah; wait at 0C12 and 0CD0 */
#define PDOS_UB_EOT 0x80              /* unit 80h: "End of Turn" (R:0866:0B7A, 0C1F; 11C0:0F6D) */

enum PdosUbPhase { PDOS_UB_NONE = 0, PDOS_UB_A = 1, PDOS_UB_B = 2 };

typedef struct PdosUb {
    uint8_t active;                   /* between the start and the stop */
    uint8_t held;                     /* phase B held by a modal loop of the host */
    uint8_t phase;                    /* enum PdosUbPhase */
    int16_t civ, unit;                /* BlinkActiveUnitUntilInput's arguments; unit 80h: "End of Turn" */
    int16_t x, y;                     /* the unit's square (unit below 80h) */
    PdosGrid grid;                    /* t0: the start, or the end of the last hold */
    uint32_t gen;                     /* bumped at the start, every change of phase and the stop */
} PdosUb;

/* the phase on a grid at t_us: A for frames 0..9, B for 10..19 of every 20 (a time before t0: A) */
int pdos_ub_phase_at(const PdosGrid *g, uint64_t t_us);
/* the first virtual microsecond after t_us at which the phase of the grid changes */
uint64_t pdos_ub_next(const PdosGrid *g, uint64_t t_us);

void pdos_ub_reset(void);                                    /* none, the generation kept */
void pdos_ub_start(int civ, int unit, int x, int y, uint64_t t_us);   /* phase A from t_us */
void pdos_ub_stop(void);                                     /* none */
/* the phase at t_us; held 1 while the core's loop is held by a modal loop of the host.  1 when the phase changed */
int pdos_ub_update(uint64_t t_us, int held);
const PdosUb *pdos_ub(void);

#endif /* PDOS_UBLINK_H */
