/*
 * clock.h - the emulated clock and the timers (phase 2; DESIGN.md 6 "Time model", prompt 5.5
 * "Timers and the clock", prompt 7).  Portable C.
 *
 * One virtual clock in microseconds since the virtual "Windows start".  It advances only through
 * w16_clock_advance: the fixed poll costs below, and waits inside emulated modal loops.  Timer
 * ticks are whole 65536/1193182 s periods of the virtual clock (the 18.2 Hz PIT, platform fact
 * (inferred)); GetTickCount = boot offset + floor(ticks * 54.925) ms.
 */
#ifndef CIV_W16_CLOCK_H
#define CIV_W16_CLOCK_H

#include <stdint.h>

#include "vm.h"

/* poll costs (DESIGN.md 6 item 3; choice, fidelity entry "CPU-speed-dependent draw counts") */
#define W16_COST_PEEK_FALSE_US 1000u   /* PeekMessage returning FALSE */
#define W16_COST_POLL_US 50u           /* GetTickCount, GetKeyboardState, GetCursorPos */

#define W16_TIMER_MAX 16u              /* timer table size (choice) */

/* Resets the clock to the virtual Windows start (time 0) with GetTickCount's boot offset in
 * milliseconds, and removes every timer. */
void w16_clock_reset(uint32_t boot_ms);
/* The boot offset that makes TickCount (1100:02E1, GetTickCount * 60 / 1000) equal `units` at
 * time 0; play draws units uniformly from [0, 32768) (DESIGN.md 6 item 1). */
uint32_t w16_boot_ms_from_units(uint16_t units);
uint32_t w16_clock_boot_ms(void);
uint64_t w16_clock_us(void);           /* virtual microseconds since the start */
uint32_t w16_clock_ticks(void);        /* whole timer ticks since the start */
uint32_t w16_clock_tick_count(void);   /* GetTickCount's value now, without the poll cost */
/* Moves the clock on by `us`; timers are checked for every tick boundary crossed. */
void w16_clock_advance(uint64_t us);

/* A timer whose WM_TIMER is due: what PeekMessage synthesizes. */
typedef struct W16TimerMsg {
    uint16_t hwnd;
    uint16_t id;
    vptr_t proc;            /* TIMERPROC code value, or 0 */
} W16TimerMsg;

/* The first pending timer (table order) whose window matches the filter (any window when
 * `any`, else `match(filter, hwnd)`); clears its pending flag when `remove`.  Returns 1 if one
 * was found. */
int w16_timer_take(int any, uint16_t filter, int (*match)(uint16_t filter, uint16_t hwnd),
                   W16TimerMsg *out, int remove);
/* Number of active timers (snapshots and tests). */
uint32_t w16_timer_count(void);
/* DestroyWindow: removes the window's timers and their pending WM_TIMER (platform fact
 * (inferred): Windows 3.1 destroys a window's timers with the window). */
void w16_timers_window_gone(uint16_t hwnd);

/* Serialized clock and timer state (snapshots): returns the byte count written, at most `max`
 * (the full state needs 16 + 20 * W16_TIMER_MAX bytes). */
#define W16_CLOCK_STATE_BYTES (16u + 20u * W16_TIMER_MAX)
uint32_t w16_clock_serialize(uint8_t *out, uint32_t max);

#endif /* CIV_W16_CLOCK_H */
