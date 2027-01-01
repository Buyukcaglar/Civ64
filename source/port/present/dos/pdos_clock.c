/*
 * pdos_clock.c - the DOS clock model (extension D4b1; design docs/verify/ext-d1-draft-C.md C.4;
 * docs/dos/TIMING.md 2.5, 3.3..3.7).  See pdos_clock.h for the rules and their listing addresses.
 * Pure functions.  Portable C (DESIGN.md 1).
 */
#include "pdos_clock.h"

/* ---- OPT-GFX-EGA-07: the run's frame period -------------------------------------------------------------------- */
static uint32_t g_frame_clk = PDOS_FRAME_CLK;

uint32_t pdos_frame_clk(void)
{
    return g_frame_clk;
}

void pdos_set_frame_clk(uint32_t clk)
{
    g_frame_clk = clk != 0u ? clk : PDOS_FRAME_CLK;
}

/* ---- M7 ------------------------------------------------------------------------------------------- */
static uint32_t g_sound_div = PDOS_SOUND_DIV;     /* OPT-GFX-PC98-03: 0, a tick every frame */

void pdos_set_sound_div(uint32_t div)
{
    g_sound_div = div == 0u || div >= 2u ? div : PDOS_SOUND_DIV;
}

uint32_t pdos_tick_frame(uint32_t n)
{
    if (g_sound_div == 0u) {
        return n;
    }
    /* ticks fall on frames 1..6, 8..13, ...: tick n on frame n + (n - 1) / 6 */
    return n == 0u ? 0u : n + (n - 1u) / (g_sound_div - 1u);
}

uint32_t pdos_ticks_after(uint32_t f)
{
    return g_sound_div == 0u ? f : f - f / g_sound_div;
}

/* ---- M8 ------------------------------------------------------------------------------------------- */
uint32_t pdos_wait_end(uint32_t a, int32_t n)
{
    uint64_t e;
    if (a == PDOS_NONE) {
        return PDOS_NONE;
    }
    if (n <= 0) {                              /* R:0182:0141..0144: 0 >= n at the first read */
        return a;
    }
    e = (uint64_t)a + (uint64_t)n;
    return e > PDOS_FRAME_MAX ? PDOS_FRAME_MAX : (uint32_t)e;
}

uint32_t pdos_tick_wait_end(uint32_t a, uint32_t tune, int32_t v)
{
    uint64_t e;
    if (v <= 0) {                              /* the counter is never below 0 */
        return a;
    }
    if (tune == PDOS_NONE) {                   /* no S#1 in this timeline: the counter stays 0 */
        return PDOS_NONE;
    }
    e = (uint64_t)tune + pdos_tick_frame((uint32_t)v);
    if (e <= a) {                              /* already reached: the first poll returns */
        return a;
    }
    return e > PDOS_FRAME_MAX ? PDOS_FRAME_MAX : (uint32_t)e;
}

/* ---- M5, M4 --------------------------------------------------------------------------------------- */
uint32_t pdos_fade_frames(int steps)
{
    return PDOS_FADE_FRAMES_PER_STEP * (uint32_t)((unsigned)steps & 0xFFu);
}

uint16_t pdos_fade_weight(uint32_t j, uint32_t frames)
{
    uint32_t step;
    uint64_t t;
    if (j == 0u) {
        return 0u;
    }
    if (frames <= 1u) {
        return 0xFFFFu;
    }
    if (j > frames) {
        j = frames;
    }
    /* p = floor(E * F / 256) = F with E = 256 (R:0000:0537..053D); step = 0x10000 / (p - 1) */
    step = 0x10000u / (frames - 1u);
    t = (uint64_t)j * step;
    return t >= 0xFFFFu ? (uint16_t)0xFFFFu : (uint16_t)t;
}

uint32_t pdos_fade_duration(int steps, int first)
{
    return pdos_fade_frames(steps) + (first ? 1u : 0u);
}

/* ---- M6 ------------------------------------------------------------------------------------------- */
uint8_t pdos_cycle_rate(int rate)
{
    return (uint8_t)((unsigned)rate & 0xFFu);
}

uint32_t pdos_cycle_steps(uint32_t start, uint32_t stop, uint8_t rate, uint32_t f)
{
    uint32_t e = f < stop ? f : stop;
    if (rate == 0u || start == PDOS_NONE || e <= start) {
        return 0u;
    }
    return (e - start) / rate;
}

/* ---- M10 ------------------------------------------------------------------------------------------ */
uint32_t pdos_dissolve_rate(uint16_t c)
{
    uint32_t n;
    if (c == 0u) {
        return PDOS_DISSOLVE_PIXELS;
    }
    n = PDOS_DISSOLVE_NUM / c;
    return n == 0u ? 1u : n;
}

uint32_t pdos_dissolve_frames(uint16_t c)
{
    uint32_t n;
    if (c == 0u) {
        return 0u;
    }
    n = pdos_dissolve_rate(c);
    return (PDOS_DISSOLVE_PIXELS + n - 1u) / n;
}

/* ---- M9 ------------------------------------------------------------------------------------------- */
int pdos_catchup_fires(uint32_t x, uint32_t b)
{
    uint32_t target = (21u * x + b) / 4u;      /* O2:0476 / O2:07D0: floor((21x + b) / 4) */
    uint32_t tick;                             /* M2: the previous column's target */
    if ((x & 1u) != 0u) {
        return 0;                              /* only an even column is incremented */
    }
    if (x > 0u) {
        tick = (21u * (x - 1u) + b) / 4u;
    } else if (b > 0u) {
        tick = (21u * 319u) / 4u;              /* loop B's column 0 follows loop A's column 319 */
    } else {
        tick = 0u;                             /* loop A's column 0 at the tune start */
    }
    return target < tick;
}
