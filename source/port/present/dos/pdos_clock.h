/*
 * pdos_clock.h - the DOS clock model of area C (extension D4b1; design docs/verify/ext-d1-draft-C.md
 * C.4; docs/dos/TIMING.md 1..3).  The "ideal DOS machine" of rules M1..M12: a VGA frame of 17,024 PIT
 * clocks, the sound tick on six of every seven frames counted from the last tune start, full-palette
 * fade batches, cycling slots stepped by the frame routine, the dissolve's pixels per frame, and DOS
 * code that takes no time.  Every duration is an integer number of frames.
 *
 * Pure functions: no emulation, no clock source, no state.  The timeline engine (pdos_tl) maps
 * virtual time to frames with these and nothing else.  Portable C (DESIGN.md 1).
 *
 * Rules (C.4.1) and where they live here:
 *   M1  frame grid                        PdosGrid, pdos_frames_done, pdos_frame_us
 *   M2  DOS code takes no time            PDOS_DUR_CODE (0); the engine runs steps at frame instants
 *   M3  retrace waits / palette loads 0   PDOS_DUR_PAL_LOAD (0)
 *   M4  the session's first fade +1       pdos_fade_duration(steps, first)
 *   M5  fade weights, E = 256             pdos_fade_frames, pdos_fade_weight
 *   M6  cycling steps                     pdos_cycle_steps, pdos_cycle_rate
 *   M7  sound tick                        pdos_tick_frame, pdos_ticks_after
 *   M8  waits                             pdos_wait_end, pdos_tick_wait_end; key tests in pdos_tl
 *   M9  no catch-up (intro)               proven property; pdos_catchup_fires for the check
 *   M10 dissolve                          pdos_dissolve_rate, pdos_dissolve_frames
 *   M11 key flush 0                       PDOS_DUR_KEY_FLUSH (0)
 *   M12 Birth's step function per instant the engine's due wait (pdos_tl, PDOS_W_DUE)
 */
#ifndef PDOS_CLOCK_H
#define PDOS_CLOCK_H

#include <stdint.h>

/* ---- C.4.2 the frame grid (M1) ------------------------------------------------------------------- */
/* the PIT input clock in Hz (TIMING 1 "units": 1,193,182 clocks per second) */
#define PDOS_PIT_HZ 1193182u
/* P1: the VGA frame, PIT clocks.  P = the calibration R:0000:0276 (16 retrace periods summed and
 * halved, R:0000:02B5..02BC; stored at DGROUP:0050, programmed as the divisor at R:0000:0258 from
 * DGROUP:0046); 17,024 on VGA mode 13h is TIMING 2.2's inferred value (k = 4) */
#define PDOS_FRAME_CLK 17024u
/* OPT-GFX-EGA-07: the EGA frame, PIT clocks: 1,193,182 / 60 (an EGA in a 200-line mode refreshes at 60 Hz; the
 * profile's clock, dos-gfx-ega-record.md 4) */
#define PDOS_FRAME_CLK_EGA 19886u
/* OPT-GFX-PC98-03: the PC-98's frame, PIT clocks: the VSYNC interrupt's 56.42 Hz (INT 0Ah, 10C0:015F; the PC-98 audio's
 * PDOS_SND_PC98_FRAME; docs/pc98-graphics-record.md 4.2) */
#define PDOS_FRAME_CLK_P98 21147u
/* 2^40 us = 12.7 days: a grid saturates beyond it (d * PDOS_PIT_HZ < 2^64) */
#define PDOS_SPAN_MAX (1ull << 40)
/* frames are below 2^29 (k * the period * 10^6 < 2^64 at either period); a larger k saturates */
#define PDOS_FRAME_MAX ((1u << 29) - 1u)
/* "no frame": a wait that never ends by time, a slot that was never stopped, no tune started */
#define PDOS_NONE 0xFFFFFFFFu

typedef struct PdosGrid {
    uint64_t t0_us;                  /* the timeline's start event (C.5) */
} PdosGrid;

/* OPT-GFX-EGA-07: the run's frame period, PIT clocks: PDOS_FRAME_CLK until pdos_set_frame_clk.  The DOS profile sets it
 * at its reset from the run's driver, before any timeline starts (the grids hold only their start).  0 reads as
 * PDOS_FRAME_CLK. */
uint32_t pdos_frame_clk(void);
void pdos_set_frame_clk(uint32_t clk);

/* the number of frame routines that have run by t_us (0 before t0) */
static inline uint32_t pdos_frames_done(const PdosGrid *g, uint64_t t_us)
{
    uint64_t d = t_us > g->t0_us ? t_us - g->t0_us : 0u;
    if (d > PDOS_SPAN_MAX) {
        d = PDOS_SPAN_MAX;
    }
    return (uint32_t)(d * PDOS_PIT_HZ / ((uint64_t)pdos_frame_clk() * 1000000u));
}

/* the first virtual microsecond at which frame k has run (frame 0: t0) */
static inline uint64_t pdos_frame_us(const PdosGrid *g, uint32_t k)
{
    uint64_t n;
    if (k > PDOS_FRAME_MAX) {
        k = PDOS_FRAME_MAX;
    }
    n = (uint64_t)k * pdos_frame_clk() * 1000000u;
    return g->t0_us + (n + PDOS_PIT_HZ - 1u) / PDOS_PIT_HZ;
}

/* ---- M7 the sound tick (P2, P29) ----------------------------------------------------------------- */
/* The frame routine R:0000:0345 runs S#3 (R:0000:036C) except when the byte DGROUP:005E, decremented
 * at R:0000:035F, reaches 0: then it is reset to 7 (R:0000:0366) and the routine returns.  P29
 * Choice: the divider restarts at 7 with every tune start (S#1 clears the counter, TIMING 3.4). */
#define PDOS_SOUND_DIV 7u
/* OPT-GFX-PC98-03: the run's divider, PDOS_SOUND_DIV until this; 0: a tick every frame, the PC-98's (its sound driver
 * counts every VSYNC, docs/pc98-graphics-record.md 4.4).  The DOS profile sets it at its reset; 1 reads as
 * PDOS_SOUND_DIV. */
void pdos_set_sound_div(uint32_t div);
/* the frame (counted from the tune start) at which tick n arrives: n + (n - 1) / 6; 0 for n = 0 */
uint32_t pdos_tick_frame(uint32_t n);
/* the ticks counted after f frames from the tune start: f - f / 7 */
uint32_t pdos_ticks_after(uint32_t f);

/* ---- M8 waits ------------------------------------------------------------------------------------- */
/* wait(n) R:0182:0134 (R:0000:033E clears the frame counter, then R:0000:033A until it is not less
 * than n, signed compare at R:0182:0141..0144) called at the instant of frame a: returns at the
 * instant of frame a + n; n <= 0 at once (a) */
uint32_t pdos_wait_end(uint32_t a, int32_t n);
/* S#5 (R:0000:0A4E) polled until the tick is >= v, from the instant of frame a, with the tune started
 * at frame `tune` (PDOS_NONE: no tune, the counter stays 0): the frame of the instant the poll returns:
 * a when the tick is already >= v (v <= 0 included), else tune + pdos_tick_frame(v); PDOS_NONE when it
 * never returns (no tune and v > 0) */
uint32_t pdos_tick_wait_end(uint32_t a, uint32_t tune, int32_t v);

/* ---- M5 fades (P7) -------------------------------------------------------------------------------- */
/* frames of a fade: F = 6 * (low byte of steps) (R:0000:050C: mov ah, 6; mul ah) */
#define PDOS_FADE_FRAMES_PER_STEP 6u
/* entries written per frame: E = min(256, M / 14) (R:0000:051F..052D); P7 Choice E = 256, so every
 * frame writes the whole palette and the passes p = F (R:0000:0537..053D) */
#define PDOS_FADE_E 256u
uint32_t pdos_fade_frames(int steps);
/* the weight of fade frame j (1..frames): min(65,535, j * floor(65,536 / (frames - 1))).  The step is
 * R:0000:053E..0546 (0x10000 / (p - 1)), the first batch's weight is the step (R:0000:0549, prepared at
 * R:0000:054C and written by the first frame's R:0000:0631), and each full pass adds the step with
 * saturation at FFFFh (R:0000:061B..0624).  j = 0: 0; j > frames: the last weight.  frames <= 1 cannot
 * occur (frames is 6 * steps; the DOS division would fault) and gives 65,535. */
uint16_t pdos_fade_weight(uint32_t j, uint32_t frames);
/* M4: frames from the call to the return of R:0000:04AA / 04D4: F, plus 1 for the first fade of a DOS
 * session (the measurement R:0000:0573 runs with interrupts off from R:0000:0580 to the sti at
 * R:0000:05B3; one frame routine runs there before R:0000:054F stores F, so it carries no fade step;
 * later fades find DGROUP:0066 set at R:0000:0512..0517) */
uint32_t pdos_fade_duration(int steps, int first);

/* ---- M6 cycling ----------------------------------------------------------------------------------- */
/* the stored rate: the low byte of the argument (R:0000:03E6..03E9; 300 is stored as 44) */
uint8_t pdos_cycle_rate(int rate);
/* the steps a slot started (R:0000:03FA: countdown := rate, R:0000:0422..0425) at the instant of frame
 * `start` has made by frame f, stopped (R:0000:042B: countdown := 0) at the instant of frame `stop`
 * (PDOS_NONE: running): R:0000:044A decrements the countdown each frame and steps when it reaches 0
 * (R:0000:0466..046E), so the steps fall on frames start + rate * i, i >= 1, up to min(f, stop).
 * rate 0 never steps (the slot stays stopped). */
uint32_t pdos_cycle_steps(uint32_t start, uint32_t stop, uint8_t rate, uint32_t f);

/* ---- M10 the dissolve G#10 ------------------------------------------------------------------------ */
/* G:0000:06EF: 2260h = 8,800 divided by the duration argument c */
#define PDOS_DISSOLVE_NUM 8800u
#define PDOS_DISSOLVE_PIXELS 64000u
/* pixels per frame: max(1, floor(8,800 / c)) (G:0000:06EF..06FD); c = 0 (G:0000:06ED jcxz: no delay):
 * the whole page */
uint32_t pdos_dissolve_rate(uint16_t c);
/* frames: ceil(64,000 / rate) (c = 20: 440 a frame, 146 frames); c = 0: 0 (no delay; M2) */
uint32_t pdos_dissolve_frames(uint16_t c);

/* ---- M9 no catch-up -------------------------------------------------------------------------------- */
/* The intro's catch-up (O2:0476 loop A, O2:07D0 loop B) increments an even column whose target
 * floor((21x + b) / 4) is below the tick at the column's test.  On M2 the tick at that test equals the
 * previous column's target (its wait returned on it), and consecutive targets differ by 5 or 6, so it
 * never fires.  This returns 1 when it would fire for column x (> 0) of a loop with base b (0 or 6,720,
 * O2:0476, O2:07D0); test_timeline checks 0 for every column. */
int pdos_catchup_fires(uint32_t x, uint32_t b);

/* ---- C.4.3 primitive durations on the model --------------------------------------------------------- */
#define PDOS_DUR_CODE 0u               /* M2: drawing, loads, text, computation */
#define PDOS_DUR_PAL_LOAD 0u           /* M3: G#26..G#28 and the retrace waits (G:0000:01A1, R:0000:0554) */
#define PDOS_DUR_KEY_FLUSH 0u          /* M11: R:0403:4545 */
#define PDOS_DUR_MENU_CONFIRM 20u      /* R:1D05:043D..0441: wait(14h) after a confirmed menu choice */
#define PDOS_DUR_TEXT_CURSOR 10u       /* O23:04DE..04E2 and O23:0514..0518: wait(0Ah) on, wait(0Ah) off */

#endif /* PDOS_CLOCK_H */
