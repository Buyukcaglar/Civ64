/*
 * clock.c - the emulated clock, GetTickCount and the timers SetTimer/KillTimer (see clock.h).
 *
 * Rules (DESIGN.md 6, prompt 5.5):
 * - ticks = floor(us * 1193182 / 65536000000): whole PIT periods (platform fact (inferred):
 *   Windows 3.1's timer runs off the 8254 PIT at 18.2 Hz); GetTickCount = boot_ms +
 *   floor(ticks * 54925 / 1000), modulo 2^32.  GetTickCount returns the value, then charges its
 *   poll cost (choice: the cost follows the call).  Like every clock query it first presents
 *   pending screen output (w16_present, throttled, read-only; prompt 5.5 "Presentation").
 * - SetTimer intervals are rounded up to whole ticks, at least one tick (platform fact
 *   (inferred), recorded rule of prompt 5.5); the first WM_TIMER is due `interval` ticks after
 *   the tick in which SetTimer ran, later ones `interval` ticks after the tick in which the
 *   previous one fell due.  A timer whose WM_TIMER is still pending does not queue another one;
 *   missed periods are skipped.
 * - SetTimer with a window: an existing timer with the same window and id is replaced (new
 *   interval, procedure and due tick, pending flag kept); the return value is the id
 *   (choice: a zero id still creates the timer and returns 0, which the game never does).
 *   SetTimer without a window: a new timer whose id follows the handle scheme (never 0, even:
 *   2, 4, 6 ... in creation order; choice, prompt 5.2 item 5).  A full table returns 0.
 * - KillTimer removes the timer and its pending WM_TIMER and returns TRUE; an unknown pair (the
 *   C1-clobbered id) returns FALSE and changes nothing.
 * Timer order: table slots in creation order (the first free slot); PeekMessage takes the
 * first pending one.
 */
#include <stddef.h>

#include "clock.h"
#include "w16_api.h"
#include "w16_int.h"
#include "w16_obs.h"

typedef struct Timer {
    uint8_t used;
    uint8_t pending;
    uint16_t hwnd;
    uint16_t id;
    vptr_t proc;
    uint32_t interval;      /* ticks */
    uint32_t due;           /* tick at which the next WM_TIMER falls due */
} Timer;

static uint64_t g_us;
static uint32_t g_boot_ms;
static Timer g_timers[W16_TIMER_MAX];
static uint16_t g_next_id = 2u;

static uint32_t ticks_at(uint64_t us)
{
    /* us * 1193182 fits in 64 bits for us < 2^43 (about 101 days of virtual time) */
    return (uint32_t)((us * 1193182u) / 65536000000u);
}

void w16_clock_reset(uint32_t boot_ms)
{
    uint32_t i;
    g_us = 0u;
    g_boot_ms = boot_ms;
    for (i = 0u; i < W16_TIMER_MAX; i++) {
        g_timers[i].used = 0u;
        g_timers[i].pending = 0u;
    }
    g_next_id = 2u;
}

uint32_t w16_boot_ms_from_units(uint16_t units)
{
    return ((uint32_t)units * 1000u + 59u) / 60u;
}

uint32_t w16_clock_boot_ms(void)
{
    return g_boot_ms;
}

uint64_t w16_clock_us(void)
{
    return g_us;
}

uint32_t w16_clock_ticks(void)
{
    return ticks_at(g_us);
}

uint32_t w16_clock_tick_count(void)
{
    uint64_t ms = ((uint64_t)ticks_at(g_us) * 54925u) / 1000u;
    return (uint32_t)(g_boot_ms + (uint32_t)(ms & 0xFFFFFFFFu));
}

void w16_clock_advance(uint64_t us)
{
    uint32_t before = ticks_at(g_us);
    uint32_t now;
    uint32_t i;
    W16_OBS_FORBID("clock advance");
    g_us += us;
    now = ticks_at(g_us);
    if (now == before) {
        return;
    }
    for (i = 0u; i < W16_TIMER_MAX; i++) {
        Timer *t = &g_timers[i];
        if (t->used && t->due <= now) {
            t->pending = 1u;
            /* the next due tick after `now`, skipping the missed periods */
            t->due += t->interval * ((now - t->due) / t->interval + 1u);
        }
    }
}

static uint32_t interval_ticks(uint16_t ms)
{
    /* ceil(ms / (65536000 / 1193182)) = ceil(ms * 1193182 / 65536000) */
    uint64_t n = ((uint64_t)ms * 1193182u + 65536000u - 1u) / 65536000u;
    return (n == 0u) ? 1u : (uint32_t)n;
}

static Timer *find(uint16_t hwnd, uint16_t id)
{
    uint32_t i;
    for (i = 0u; i < W16_TIMER_MAX; i++) {
        if (g_timers[i].used && g_timers[i].hwnd == hwnd && g_timers[i].id == id) {
            return &g_timers[i];
        }
    }
    return NULL;
}

uint16_t w16_SetTimer(uint16_t hwnd, uint16_t idTimer, uint16_t uTimeout, vptr_t tmprc)
{
    Timer *t = NULL;
    uint32_t i;
    uint16_t id = idTimer;
    if (hwnd != 0u) {
        t = find(hwnd, idTimer);
    } else {
        id = g_next_id;
    }
    if (t == NULL) {
        for (i = 0u; i < W16_TIMER_MAX && t == NULL; i++) {
            if (!g_timers[i].used) {
                t = &g_timers[i];
                t->pending = 0u;
            }
        }
        if (t == NULL) {
            return 0u;
        }
        if (hwnd == 0u) {
            g_next_id = (uint16_t)(g_next_id + 2u);
            if (g_next_id == 0u) {
                g_next_id = 2u;
            }
        }
    }
    t->used = 1u;
    t->hwnd = hwnd;
    t->id = id;
    t->proc = tmprc;
    t->interval = interval_ticks(uTimeout);
    t->due = ticks_at(g_us) + t->interval;
    return id;
}

int16_t w16_KillTimer(uint16_t hwnd, uint16_t idTimer)
{
    Timer *t = find(hwnd, idTimer);
    if (t == NULL) {
        return 0;
    }
    t->used = 0u;
    t->pending = 0u;
    return 1;
}

void w16_timers_window_gone(uint16_t hwnd)
{
    uint32_t i;
    if (hwnd == 0u) {
        return;
    }
    for (i = 0; i < W16_TIMER_MAX; i++) {
        if (g_timers[i].used && g_timers[i].hwnd == hwnd) {
            g_timers[i].used = 0u;
            g_timers[i].pending = 0u;
        }
    }
}

uint32_t w16_GetTickCount(void)
{
    uint32_t v;
    w16_host_sync(W16_SYNC_CLOCK);       /* Win32 mode only (host_sync.c) */
    w16_present(0);
    W16_TICK();                          /* the time before the poll's cost (draft A 7.1) */
    v = w16_clock_tick_count();
    w16_clock_advance(W16_COST_POLL_US);
    return v;
}

int w16_timer_take(int any, uint16_t filter, int (*match)(uint16_t filter, uint16_t hwnd),
                   W16TimerMsg *out, int remove)
{
    uint32_t i;
    for (i = 0u; i < W16_TIMER_MAX; i++) {
        Timer *t = &g_timers[i];
        if (!t->used || !t->pending) {
            continue;
        }
        if (!any && !match(filter, t->hwnd)) {
            continue;
        }
        out->hwnd = t->hwnd;
        out->id = t->id;
        out->proc = t->proc;
        if (remove) {
            t->pending = 0u;
        }
        return 1;
    }
    return 0;
}

uint32_t w16_timer_count(void)
{
    uint32_t i;
    uint32_t n = 0u;
    for (i = 0u; i < W16_TIMER_MAX; i++) {
        n += g_timers[i].used;
    }
    return n;
}

static uint32_t put32(uint8_t *out, uint32_t pos, uint32_t max, uint32_t v)
{
    uint32_t k;
    for (k = 0u; k < 4u && pos < max; k++) {
        out[pos++] = (uint8_t)(v >> (8u * k));
    }
    return pos;
}

uint32_t w16_clock_serialize(uint8_t *out, uint32_t max)
{
    uint32_t pos = 0u;
    uint32_t i;
    pos = put32(out, pos, max, (uint32_t)(g_us & 0xFFFFFFFFu));
    pos = put32(out, pos, max, (uint32_t)(g_us >> 32));
    pos = put32(out, pos, max, g_boot_ms);
    pos = put32(out, pos, max, g_next_id);
    for (i = 0u; i < W16_TIMER_MAX; i++) {
        const Timer *t = &g_timers[i];
        pos = put32(out, pos, max, (uint32_t)t->used | ((uint32_t)t->pending << 8) |
                                   ((uint32_t)t->hwnd << 16));
        pos = put32(out, pos, max, t->used ? (uint32_t)t->id : 0u);
        pos = put32(out, pos, max, t->used ? t->proc : 0u);
        pos = put32(out, pos, max, t->used ? t->interval : 0u);
        pos = put32(out, pos, max, t->used ? t->due : 0u);
    }
    return pos;
}
