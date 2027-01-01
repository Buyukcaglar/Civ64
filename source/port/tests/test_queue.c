/*
 * test_queue.c - the emulated clock, timers and message queue of platform/w16 (clock.c,
 * queue.c), phase 2.  Hand-written vectors follow DESIGN.md 6 and prompt 5.5:
 * - tick arithmetic (65536/1193182 s periods), GetTickCount = boot + floor(ticks * 54.925),
 *   every boot offset 0..32767 TickCount units giving that TickCount at time 0, poll costs;
 * - timers: interval rounding to whole ticks, ids of window-less timers (2, 4, ...), replace by
 *   (hwnd, id), one pending WM_TIMER per timer, KillTimer with a stale id;
 * - PeekMessage: retrieval order (quit, input, timer), filters (range, window; WM_QUIT only
 *   without a window filter), PM_NOREMOVE, the MSG written only when TRUE (Q8), the FALSE cost,
 *   WM_MOUSEMOVE coalescing, WM_TIMER only with an empty input queue, the key-state array;
 * - DispatchMessage of a timer procedure through dispatch (pascal pushes, return address
 *   0xFFF0:0003), of a window-less message and of a window message without a window manager;
 * - GetKeyboardState/SetKeyboardState/GetCursorPos;
 * - review 1 of phase 4 (F14): a raw move after a routed one replaces it and is routed afresh, the
 *   serialized RAW/ROUTED flags and hit code, the eaten restart, MK_CONTROL, a PeekMessage inside
 *   the routing hook (the entry skipped, input posted meanwhile kept), a double-click-only filter;
 * - review 2 of phase 4 (F15): a PeekMessage inside the routing hook that routes the next raw entry
 *   keeps the queue order, and a message posted meanwhile comes first;
 * - system keys (P4-3): key messages posted while Alt is down, and VK_MENU / VK_F10 themselves,
 *   queued as WM_SYSKEYDOWN / WM_SYSKEYUP with the context bit 29 while Alt is down, none while
 *   Ctrl is down, the Alt state in the state header, the translation of a converted key down
 *   (WM_SYSCHAR); w16_queue_post's message ahead of the input, after earlier posted messages;
 * - an undispatched WM_PAINT (P47b): the same window's WM_PAINT removed again with no update region
 *   validated and no time charged since is returned and charged as an idle poll; not for
 *   PM_NOREMOVE, not after another window's WM_PAINT, not after a FALSE PeekMessage or a poll
 *   cost between; input queued meanwhile comes first.
 *
 * Usage: test_queue <gamedata> <outdir>
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../core/gen/civ_dispatch.h"
#include "../platform/w16/clock.h"
#include "../platform/w16/ne.h"
#include "../platform/w16/queue.h"
#include "../platform/w16/vm.h"
#include "../platform/w16/w16_api.h"
#include "headless/host_headless.h"

static int g_checks;
static int g_fail;
static uint16_t g_sel;

#define CHECK(cond, ...)                                                                       \
    do {                                                                                      \
        g_checks++;                                                                           \
        if (!(cond)) {                                                                        \
            g_fail++;                                                                         \
            printf("FAIL line %d: ", __LINE__);                                               \
            printf(__VA_ARGS__);                                                              \
            printf("\n");                                                                     \
        }                                                                                     \
    } while (0)

#define MSGP VM_PTR(g_sel, 0x100u)

static uint16_t msg_hwnd(void) { return mem_rd16(MSGP); }
static uint16_t msg_message(void) { return mem_rd16(fp_add(MSGP, 2u)); }
static uint16_t msg_wparam(void) { return mem_rd16(fp_add(MSGP, 4u)); }
static uint32_t msg_lparam(void) { return mem_rd32(fp_add(MSGP, 6u)); }
static uint32_t msg_time(void) { return mem_rd32(fp_add(MSGP, 10u)); }

static void fill_msg(void)
{
    uint32_t i;
    for (i = 0u; i < 18u; i++) {
        mem_wr8(fp_add(MSGP, i), 0xEEu);
    }
}

static int msg_untouched(void)
{
    uint32_t i;
    for (i = 0u; i < 18u; i++) {
        if (mem_rd8(fp_add(MSGP, i)) != 0xEEu) {
            return 0;
        }
    }
    return 1;
}

static void fresh(uint32_t boot_ms)
{
    w16_clock_reset(boot_ms);
    w16_queue_reset();
    w16_queue_set_hooks(NULL, NULL, NULL);
    w16_queue_set_mouse_hooks(NULL, NULL);
}

/* ---- raw mouse input (P4-1): posting state, the routing and taken hooks ---------------------- */
static int g_routes;
static int g_route_drop;
static int g_takes;
static int g_eat_next;
static int g_post_on_eat;       /* the eaten message posts a WM_COMMAND (F14) */

static int fake_route(W16Msg *m)
{
    g_routes++;
    if (g_route_drop) {
        g_route_drop = 0;
        return 0;
    }
    m->hwnd = 0x0030u;
    if (m->x >= 100) {                          /* "non-client" right of x 100 */
        m->hit = 2;
        m->message = (uint16_t)(m->message - 0x160u);
        m->wParam = 2u;
    } else {
        m->hit = 1;
        m->lParam = ((uint32_t)(uint16_t)(m->y - 1) << 16) | (uint16_t)(m->x - 1);
    }
    return 1;
}

static int fake_taken(const W16Msg *m)
{
    (void)m;
    g_takes++;
    if (g_eat_next) {
        g_eat_next = 0;
        if (g_post_on_eat) {
            g_post_on_eat = 0;
            (void)w16_queue_post(0x0030u, 0x0111u, 7u, 0u);
        }
        return 1;
    }
    return 0;
}

static void test_mouse_raw(void)
{
    uint8_t keys[256];
    fresh(1000u);
    /* without hooks: hwnd 0, the posting-time MK_ state, the screen position */
    (void)w16_queue_post_input(0u, 0x0100u, 0x10u, 0x002A0001u, 0, 0);      /* Shift down */
    (void)w16_queue_post_input(0u, 0x0201u, 0x7777u, 0x12345678u, 30, 40);  /* L down */
    (void)w16_queue_post_input(0u, W16_WM_MOUSEMOVE, 0u, 0u, 31, 41);
    (void)w16_queue_post_input(0u, W16_WM_MOUSEMOVE, 0u, 0u, 32, 42);
    (void)w16_queue_post_input(0u, 0x0202u, 0u, 0u, 32, 42);                 /* L up */
    CHECK(w16_queue_input_count() == 4u, "raw moves coalesce (%u)", w16_queue_input_count());
    CHECK(w16_PeekMessage(MSGP, 0u, 0u, 0u, W16_PM_REMOVE) == 1 && msg_message() == 0x0100u,
          "the Shift key first");
    CHECK(w16_PeekMessage(MSGP, 0u, 0u, 0u, W16_PM_REMOVE) == 1 && msg_message() == 0x0201u &&
          msg_hwnd() == 0u && msg_wparam() == 0x05u && msg_lparam() == 0x0028001Eu &&
          mem_rd16(fp_add(MSGP, 14u)) == 30u,
          "raw L down: hwnd 0, wParam MK_LBUTTON | MK_SHIFT (%04X), lParam the screen point",
          msg_wparam());
    CHECK(w16_PeekMessage(MSGP, 0u, 0u, 0u, W16_PM_REMOVE) == 1 && msg_wparam() == 0x05u &&
          msg_lparam() == 0x002A0020u, "the coalesced move: button still down, last position");
    CHECK(w16_PeekMessage(MSGP, 0u, 0u, 0u, W16_PM_REMOVE) == 1 && msg_message() == 0x0202u &&
          msg_wparam() == 0x04u, "L up: MK_LBUTTON cleared, Shift still down");
    /* with hooks: routed on first examination, filter pre-check, drop, eat, NC key state */
    fresh(1000u);
    g_routes = 0;
    g_takes = 0;
    g_route_drop = 0;
    g_eat_next = 0;
    w16_queue_set_mouse_hooks(fake_route, fake_taken);
    (void)w16_queue_post_input(0u, 0x0201u, 0u, 0u, 10, 20);
    (void)w16_queue_post_input(0u, 0x0100u, 0x41u, 0x001E0001u, 0, 0);
    CHECK(w16_PeekMessage(MSGP, 0u, W16_WM_KEYFIRST, W16_WM_KEYLAST, W16_PM_REMOVE) == 1 &&
          msg_message() == 0x0100u && g_routes == 0,
          "a key filter does not route raw mouse input (%d routes)", g_routes);
    CHECK(w16_PeekMessage(MSGP, 0x0031u, 0u, 0u, 0u) == 0 && g_routes == 1 &&
          w16_queue_input_count() == 1u, "a window filter routes it (to 0x0030: no match, kept)");
    CHECK(w16_PeekMessage(MSGP, 0u, 0u, 0u, W16_PM_REMOVE) == 1 && g_routes == 1 && g_takes == 1 &&
          msg_hwnd() == 0x0030u && msg_message() == 0x0201u && msg_lparam() == 0x00130009u,
          "routed once; removing it runs the taken hook; client lParam");
    (void)w16_queue_post_input(0u, 0x0201u, 0u, 0u, 5, 5);
    (void)w16_queue_post_input(0u, 0x0202u, 0u, 0u, 6, 6);
    g_route_drop = 1;
    CHECK(w16_PeekMessage(MSGP, 0u, 0u, 0u, W16_PM_REMOVE) == 1 && msg_message() == 0x0202u &&
          w16_queue_input_count() == 0u, "a dropped message is removed; the next one is returned");
    (void)w16_queue_post_input(0u, 0x0201u, 0u, 0u, 5, 5);
    (void)w16_queue_post_input(0u, 0x0202u, 0u, 0u, 6, 6);
    g_eat_next = 1;
    g_takes = 0;
    CHECK(w16_PeekMessage(MSGP, 0u, 0u, 0u, W16_PM_REMOVE) == 1 && msg_message() == 0x0202u &&
          g_takes == 2, "an eaten message is dropped and the search starts again");
    (void)w16_queue_post_input(0u, 0x0201u, 0u, 0u, 150, 5);
    CHECK(w16_PeekMessage(MSGP, 0u, 0x0200u, 0x0209u, W16_PM_REMOVE) == 0 && g_routes > 0 &&
          w16_queue_input_count() == 1u, "a client-range filter does not take a non-client message");
    CHECK(w16_PeekMessage(MSGP, 0u, 0u, 0u, W16_PM_REMOVE) == 1 && msg_message() == 0x00A1u &&
          msg_wparam() == 2u && msg_lparam() == 0x00050096u,
          "WM_NCLBUTTONDOWN: wParam the hit-test code, lParam the screen point");
    w16_GetKeyboardState(VM_PTR(g_sel, 0x200u));
    mem_read_bytes(VM_PTR(g_sel, 0x200u), keys, 256u);
    CHECK((keys[0x01] & 0x80u) != 0u, "a non-client button down sets VK_LBUTTON (%02X)", keys[0x01]);
    w16_queue_set_mouse_hooks(NULL, NULL);
}

/* ---- clock ------------------------------------------------------------------------------------ */
static void test_clock(void)
{
    uint32_t u;
    uint32_t bad = 0u;
    uint32_t i;
    fresh(1000u);
    CHECK(w16_clock_tick_count() == 1000u && w16_clock_ticks() == 0u, "time 0: boot offset");
    w16_clock_advance(54925u);
    CHECK(w16_clock_ticks() == 0u, "54925 us is just below one tick (54925.4 us)");
    w16_clock_advance(1u);
    CHECK(w16_clock_ticks() == 1u && w16_clock_tick_count() == 1054u, "one tick: +54 ms (%u)",
          w16_clock_tick_count());
    w16_clock_advance(54925u);
    CHECK(w16_clock_ticks() == 2u && w16_clock_tick_count() == 1109u, "two ticks: +109 ms (%u)",
          w16_clock_tick_count());
    /* 18.2 Hz: 1193182 / 65536 ticks per second */
    fresh(0u);
    w16_clock_advance(1000000u);
    CHECK(w16_clock_ticks() == 18u, "one second holds 18 ticks (%u)", w16_clock_ticks());
    w16_clock_advance(99000000u);
    CHECK(w16_clock_ticks() == 1820u && w16_clock_tick_count() == 99963u,
          "100 s: 1820 ticks, 99963 ms (%u, %u)", w16_clock_ticks(), w16_clock_tick_count());
    /* boot offsets: TickCount = GetTickCount * 60 / 1000 (1100:02E1) equals the drawn units */
    for (u = 0u; u < 32768u; u++) {
        uint32_t ms = w16_boot_ms_from_units((uint16_t)u);
        if ((uint32_t)(((uint64_t)ms * 60u) / 1000u) != u) {
            bad++;
        }
    }
    CHECK(bad == 0u, "boot offsets: %u of 32768 units do not give their TickCount", bad);
    /* GetTickCount: value first, then the 50 us cost */
    fresh(500u);
    CHECK(w16_GetTickCount() == 500u && w16_clock_us() == 50u, "GetTickCount costs 50 us after");
    for (i = 0u; i < 1098u; i++) {
        (void)w16_GetTickCount();
    }
    CHECK(w16_clock_us() == 54950u && w16_GetTickCount() == 554u, "1099 polls cross one tick");
    /* wrap of the 32-bit millisecond count */
    fresh(0xFFFFFFF0u);
    w16_clock_advance(60000u);
    CHECK(w16_clock_tick_count() == 0x00000026u, "GetTickCount wraps modulo 2^32 (%08X)",
          (unsigned)w16_clock_tick_count());
}

/* ---- timers ----------------------------------------------------------------------------------- */
static int match_eq(uint16_t f, uint16_t h)
{
    return f == h;
}

static uint32_t ticks_until_pending(uint16_t hwnd)
{
    uint32_t n = 0u;
    W16TimerMsg t;
    while (n < 100u && !w16_timer_take(hwnd == 0u, hwnd, match_eq, &t, 0)) {
        uint32_t before = w16_clock_ticks();
        while (w16_clock_ticks() == before) {
            w16_clock_advance(1000u);
        }
        n++;
    }
    return n;
}

static void test_timers(void)
{
    W16TimerMsg t;
    uint16_t id;
    uint32_t i;
    fresh(0u);
    id = w16_SetTimer(0u, 0u, 5u, 0xFF000010u);
    CHECK(id == 2u, "first window-less timer id 2 (%u)", id);
    CHECK(w16_SetTimer(0u, 77u, 16u, 0u) == 4u, "second window-less timer id 4 (idTimer ignored)");
    CHECK(w16_SetTimer(0x0010u, 1u, 200u, 0u) == 1u, "window timer returns its id");
    CHECK(w16_SetTimer(0x0012u, 2u, 100u, 0u) == 2u, "window timer 2");
    CHECK(w16_timer_count() == 4u, "four timers");
    /* rounding: 5/16 ms -> 1 tick, 100 ms -> 2 ticks, 200 ms -> 4 ticks */
    fresh(0u);
    (void)w16_SetTimer(0x0010u, 1u, 5u, 0u);
    CHECK(ticks_until_pending(0x0010u) == 1u, "5 ms timer: due after 1 tick");
    fresh(0u);
    (void)w16_SetTimer(0x0010u, 1u, 55u, 0u);
    CHECK(ticks_until_pending(0x0010u) == 2u, "55 ms timer: 2 ticks (54.925 ms per tick)");
    fresh(0u);
    (void)w16_SetTimer(0x0010u, 1u, 100u, 0u);
    CHECK(ticks_until_pending(0x0010u) == 2u, "100 ms timer: 2 ticks");
    fresh(0u);
    (void)w16_SetTimer(0x0010u, 1u, 200u, 0u);
    CHECK(ticks_until_pending(0x0010u) == 4u, "200 ms timer: 4 ticks");
    fresh(0u);
    (void)w16_SetTimer(0x0010u, 1u, 0u, 0u);
    CHECK(ticks_until_pending(0x0010u) == 1u, "0 ms timer: 1 tick");
    /* one pending WM_TIMER however many periods pass */
    fresh(0u);
    (void)w16_SetTimer(0x0010u, 1u, 5u, 0u);
    w16_clock_advance(1000000u);
    CHECK(w16_timer_take(1, 0u, match_eq, &t, 1) && t.hwnd == 0x0010u && t.id == 1u,
          "pending after many periods");
    CHECK(!w16_timer_take(1, 0u, match_eq, &t, 1), "only one WM_TIMER for many periods");
    /* replace keeps the pending flag; KillTimer */
    w16_clock_advance(60000u);
    (void)w16_SetTimer(0x0010u, 1u, 1000u, 0xFF000020u);
    CHECK(w16_timer_count() == 1u, "SetTimer with the same (hwnd, id) replaces");
    CHECK(w16_timer_take(1, 0u, match_eq, &t, 0) && t.proc == 0xFF000020u,
          "replaced timer keeps its pending WM_TIMER, with the new procedure");
    CHECK(w16_KillTimer(0x0010u, 1u) == 1 && w16_timer_count() == 0u, "KillTimer");
    CHECK(!w16_timer_take(1, 0u, match_eq, &t, 0), "KillTimer drops the pending WM_TIMER");
    CHECK(w16_KillTimer(0x0010u, 1u) == 0, "KillTimer of a killed timer: FALSE");
    id = w16_SetTimer(0u, 0u, 16u, 0u);
    CHECK(w16_KillTimer(0u, 0x8D8Cu) == 0 && w16_timer_count() == 1u,
          "KillTimer with a clobbered id (C1): FALSE, nothing changes");
    CHECK(w16_KillTimer(0u, id) == 1, "KillTimer with the returned id");
    /* a full table */
    fresh(0u);
    for (i = 0u; i < W16_TIMER_MAX; i++) {
        (void)w16_SetTimer((uint16_t)(0x0100u + 2u * i), 1u, 100u, 0u);
    }
    CHECK(w16_SetTimer(0x0F00u, 1u, 100u, 0u) == 0u, "a full timer table returns 0");
}

/* ---- the queue -------------------------------------------------------------------------------- */
static uint16_t g_tp_hwnd;
static uint16_t g_tp_msg;
static uint16_t g_tp_id;
static uint32_t g_tp_time;
static uint32_t g_tp_ra;
static int g_tp_slots_ok;
static int g_tp_calls;

static int16_t timer_proc(uint32_t ra, uint16_t hwnd, uint16_t msg, uint16_t id, uint32_t time)
{
    /* pascal: hwnd highest, dwTime lowest; the procedure pops its 10 argument bytes */
    g_tp_slots_ok = mem_rd32(SS_PTR(cpu.sp)) == time && mem_rd16(SS_PTR((uint16_t)(cpu.sp + 4u))) == id &&
                    mem_rd16(SS_PTR((uint16_t)(cpu.sp + 6u))) == msg &&
                    mem_rd16(SS_PTR((uint16_t)(cpu.sp + 8u))) == hwnd;
    g_tp_hwnd = hwnd;
    g_tp_msg = msg;
    g_tp_id = id;
    g_tp_time = time;
    g_tp_ra = ra;
    g_tp_calls++;
    cpu.sp = (uint16_t)(cpu.sp + 10u);
    return 7;
}

static void test_queue(void)
{
    int16_t x;
    int16_t y;
    uint16_t sp0;
    uint8_t keys[256];
    uint32_t i;
    fresh(2000u);
    /* FALSE: MSG untouched, 1 ms charged */
    fill_msg();
    CHECK(w16_PeekMessage(MSGP, 0u, 0u, 0u, W16_PM_REMOVE) == 0 && msg_untouched() &&
          w16_clock_us() == 1000u, "empty queue: FALSE, MSG untouched (Q8), 1000 us");
    /* input, coalescing, filters */
    (void)w16_queue_post_input(0x0020u, W16_WM_MOUSEMOVE, 0u, 0x00050004u, 4, 5);
    (void)w16_queue_post_input(0x0020u, W16_WM_MOUSEMOVE, 0u, 0x00070006u, 6, 7);
    (void)w16_queue_post_input(0x0020u, W16_WM_KEYDOWN, 0x41u, 0x001E0001u, 0, 0);
    (void)w16_queue_post_input(0x0020u, W16_WM_MOUSEMOVE, 0u, 0x00090008u, 8, 9);
    (void)w16_queue_post_input(0x0022u, W16_WM_MOUSEMOVE, 0u, 0x000B000Au, 10, 11);
    CHECK(w16_queue_input_count() == 4u, "two consecutive moves coalesce, others stay (%u)",
          w16_queue_input_count());
    w16_queue_cursor(&x, &y);
    CHECK(x == 10 && y == 11, "cursor follows mouse input");
    CHECK(w16_PeekMessage(MSGP, 0u, W16_WM_KEYFIRST, W16_WM_KEYLAST, 0u) == 1 &&
          msg_message() == W16_WM_KEYDOWN && msg_wparam() == 0x41u &&
          msg_lparam() == 0x001E0001u && msg_hwnd() == 0x0020u, "range filter skips mouse input");
    CHECK(w16_queue_input_count() == 4u, "PM_NOREMOVE leaves it queued");
    CHECK(w16_PeekMessage(MSGP, 0x0022u, 0u, 0u, W16_PM_REMOVE) == 1 && msg_hwnd() == 0x0022u &&
          msg_lparam() == 0x000B000Au, "window filter");
    CHECK(w16_PeekMessage(MSGP, 0u, 0u, 0u, W16_PM_REMOVE) == 1 && msg_message() == W16_WM_MOUSEMOVE &&
          msg_lparam() == 0x00070006u && mem_rd16(fp_add(MSGP, 14u)) == 6u &&
          mem_rd16(fp_add(MSGP, 16u)) == 7u && msg_time() == 2000u, "coalesced move, pt, time");
    CHECK(w16_PeekMessage(MSGP, 0u, 0u, 0u, W16_PM_REMOVE) == 1 && msg_message() == W16_WM_KEYDOWN,
          "then the key");
    w16_GetKeyboardState(VM_PTR(g_sel, 0x200u));
    mem_read_bytes(VM_PTR(g_sel, 0x200u), keys, 256u);
    CHECK(keys[0x41] == 0x81u, "retrieved WM_KEYDOWN: key 'A' down and toggled (%02X)", keys[0x41]);
    CHECK(w16_PeekMessage(MSGP, 0u, 0u, 0u, W16_PM_REMOVE) == 1 && msg_lparam() == 0x00090008u &&
          w16_queue_input_count() == 0u, "then the move that followed the key");
    (void)w16_queue_post_input(0x0020u, W16_WM_KEYUP, 0x41u, 0xC01E0001u, 0, 0);
    CHECK(w16_PeekMessage(MSGP, 0u, 0u, 0u, W16_PM_REMOVE) == 1 && msg_message() == W16_WM_KEYUP,
          "key up");
    w16_GetKeyboardState(VM_PTR(g_sel, 0x200u));
    CHECK(mem_rd8(VM_PTR(g_sel, 0x241u)) == 0x01u, "key up keeps the toggle bit");
    mem_wr8(VM_PTR(g_sel, 0x290u), 0x01u);      /* VK_NUMLOCK toggled on, as WinMain forces */
    w16_SetKeyboardState(VM_PTR(g_sel, 0x200u));
    w16_GetKeyboardState(VM_PTR(g_sel, 0x300u));
    CHECK(mem_rd8(VM_PTR(g_sel, 0x390u)) == 0x01u, "SetKeyboardState replaces the emulated state");
    /* timers wait for an empty input queue */
    fresh(0u);
    (void)w16_SetTimer(0u, 0u, 5u, 0xFF000010u);
    w16_clock_advance(60000u);
    (void)w16_queue_post_input(0x0020u, W16_WM_MOUSEMOVE, 0u, 0u, 1, 1);
    CHECK(w16_PeekMessage(MSGP, 0u, W16_WM_TIMER, W16_WM_TIMER, W16_PM_REMOVE) == 0,
          "no WM_TIMER while input is queued, even when filtered out");
    CHECK(w16_PeekMessage(MSGP, 0u, 0u, 0u, W16_PM_REMOVE) == 1 && msg_message() == W16_WM_MOUSEMOVE,
          "input first");
    CHECK(w16_PeekMessage(MSGP, 0u, 0u, 0u, W16_PM_REMOVE) == 1 && msg_message() == W16_WM_TIMER &&
          msg_hwnd() == 0u && msg_wparam() == 2u && msg_lparam() == 0xFF000010u &&
          msg_time() == w16_clock_tick_count(), "then WM_TIMER (id 2, lParam = procedure)");
    CHECK(w16_PeekMessage(MSGP, 0x0020u, 0u, 0u, W16_PM_REMOVE) == 0, "window filter: nothing");
    /* the quit flag */
    w16_PostQuitMessage(3);
    CHECK(w16_PeekMessage(MSGP, 0x0020u, 0u, 0u, 0u) == 0, "WM_QUIT not with a window filter");
    (void)w16_queue_post_input(0x0020u, W16_WM_KEYDOWN, 0x42u, 0u, 0, 0);
    CHECK(w16_PeekMessage(MSGP, 0u, 0u, 0u, W16_PM_REMOVE) == 1 && msg_message() == W16_WM_QUIT &&
          msg_wparam() == 3u && msg_hwnd() == 0u, "WM_QUIT before input, wParam = exit code");
    CHECK(!w16_queue_quit_pending() && w16_PeekMessage(MSGP, 0u, 0u, 0u, W16_PM_REMOVE) == 1 &&
          msg_message() == W16_WM_KEYDOWN, "then the input");
    /* DispatchMessage of a timer procedure */
    fresh(0u);
    disp_clear_test();
    CHECK(disp_register_test(0xFF000010u, DC_TIMERPROC, 10u, "timer_proc",
                             (DispFnGeneric)timer_proc) == 0, "register the timer procedure");
    (void)w16_SetTimer(0u, 0u, 5u, 0xFF000010u);
    w16_clock_advance(60000u);
    CHECK(w16_PeekMessage(MSGP, 0u, 0u, 0u, W16_PM_REMOVE) == 1, "WM_TIMER for the procedure");
    sp0 = cpu.sp;
    g_tp_calls = 0;
    CHECK(w16_DispatchMessage(MSGP) == 7 && g_tp_calls == 1 && g_tp_slots_ok &&
          g_tp_hwnd == 0u && g_tp_msg == W16_WM_TIMER && g_tp_id == 2u &&
          g_tp_time == w16_clock_tick_count() && g_tp_ra == W16_RA_TIMERPROC && cpu.sp == sp0,
          "DispatchMessage calls the TIMERPROC (pascal pushes, ra FFF0:0003, SP balanced)");
    mem_wr16(fp_add(MSGP, 2u), 0x0100u);
    CHECK(w16_DispatchMessage(MSGP) == 0, "a message without a window: 0");
    mem_wr16(MSGP, 0x0020u);
    {
        jmp_buf jb;
        int faults = hh_fault_count;
        hh_fault_jmp = &jb;
        if (setjmp(jb) == 0) {
            (void)w16_DispatchMessage(MSGP);
        }
        hh_fault_jmp = NULL;
        CHECK(hh_fault_count == faults + 1 && hh_fault_kind == VM_FAULT_INTERNAL,
              "DispatchMessage to a window faults until the window manager exists");
    }
    disp_clear_test();
    /* GetCursorPos */
    fresh(0u);
    (void)w16_queue_post_input(0x0020u, 0x0201u, 1u, 0u, 123, -4);
    w16_GetCursorPos(VM_PTR(g_sel, 0x80u));
    CHECK(mem_rd16(VM_PTR(g_sel, 0x80u)) == 123u && mem_rd16(VM_PTR(g_sel, 0x82u)) == 0xFFFCu &&
          w16_clock_us() == 50u, "GetCursorPos: the cursor, 50 us");
    /* overflow of the input queue */
    for (i = 0u; i < W16_INPUT_MAX + 5u; i++) {
        (void)w16_queue_post_input(0x0020u, W16_WM_KEYDOWN, 0x41u, 0u, 0, 0);
    }
    CHECK(w16_queue_input_count() == W16_INPUT_MAX, "input queue holds %u", W16_INPUT_MAX);
    {
        uint8_t buf[W16_QUEUE_STATE_BYTES + W16_CLOCK_STATE_BYTES];
        CHECK(w16_queue_serialize(buf, sizeof buf) == 16u + 256u + 20u * W16_INPUT_MAX,
              "queue state size");
        CHECK(w16_clock_serialize(buf, sizeof buf) == W16_CLOCK_STATE_BYTES, "clock state size");
    }
}

/* TranslateMessage posts the character attached to a key down (queue.c, FIDELITY F32) */
static void test_translate(void)
{
    uint8_t st[W16_QUEUE_STATE_BYTES];
    fresh(0u);
    (void)w16_queue_post_key(0x0020u, W16_WM_KEYDOWN, 0x41u, 0x001E0001u, 0x61u);
    (void)w16_queue_post_input(0x0020u, W16_WM_MOUSEMOVE, 0u, 0x00030002u, 2, 3);
    (void)w16_queue_post_input(0x0020u, W16_WM_KEYUP, 0x41u, 0xC01E0001u, 0, 0);
    CHECK(w16_PeekMessage(MSGP, 0u, 0u, 0u, W16_PM_REMOVE) == 1 && msg_message() == W16_WM_KEYDOWN,
          "key down retrieved");
    CHECK(w16_queue_serialize(st, sizeof st) >= 16u && st[14] == 0x61u && (st[15] & 0x80u) != 0u &&
          st[10] == 0x20u && st[12] == 0x41u, "pending translation in the state header");
    CHECK(w16_queue_input_count() == 2u, "nothing posted before TranslateMessage");
    CHECK(w16_TranslateMessage(MSGP) == 1 && w16_queue_input_count() == 3u,
          "TranslateMessage posts one character");
    CHECK(w16_TranslateMessage(MSGP) == 1 && w16_queue_input_count() == 3u,
          "a second TranslateMessage of the same key down posts nothing");
    CHECK(w16_PeekMessage(MSGP, 0x0022u, 0u, 0u, W16_PM_REMOVE) == 0,
          "the character belongs to the key down's window");
    CHECK(w16_PeekMessage(MSGP, 0u, 0u, 0u, W16_PM_REMOVE) == 1 && msg_message() == W16_WM_CHAR &&
          msg_wparam() == 0x61u && msg_lparam() == 0x001E0001u && msg_hwnd() == 0x0020u,
          "WM_CHAR first, with the key down's lParam");
    CHECK(w16_PeekMessage(MSGP, 0u, 0u, 0u, W16_PM_REMOVE) == 1 &&
          msg_message() == W16_WM_MOUSEMOVE, "then the input queued after the key down");
    CHECK(w16_PeekMessage(MSGP, 0u, 0u, 0u, W16_PM_REMOVE) == 1 && msg_message() == W16_WM_KEYUP,
          "then the key up");
    /* a key down that is not translated posts nothing */
    (void)w16_queue_post_key(0x0020u, W16_WM_KEYDOWN, 0x42u, 0x00300001u, 0x62u);
    (void)w16_queue_post_input(0x0020u, W16_WM_KEYDOWN, 0x43u, 0x002E0001u, 0, 0);
    (void)w16_PeekMessage(MSGP, 0u, 0u, 0u, W16_PM_REMOVE);
    (void)w16_PeekMessage(MSGP, 0u, 0u, 0u, W16_PM_REMOVE);
    CHECK(msg_wparam() == 0x43u && w16_TranslateMessage(MSGP) == 1 && w16_queue_input_count() == 0u,
          "an untranslated key down's character is dropped; a key down without one posts nothing");
    /* a different MSG does not take the pending character */
    (void)w16_queue_post_key(0x0020u, W16_WM_KEYDOWN, 0x44u, 0x00200001u, 0x64u);
    (void)w16_PeekMessage(MSGP, 0u, 0u, 0u, W16_PM_REMOVE);
    mem_wr16(fp_add(MSGP, 4u), 0x45u);
    CHECK(w16_TranslateMessage(MSGP) == 1 && w16_queue_input_count() == 0u,
          "another wParam: nothing posted");
    /* WM_SYSKEYDOWN posts WM_SYSCHAR; posted characters keep their order ahead of input */
    fresh(0u);
    (void)w16_queue_post_key(0x0020u, W16_WM_SYSKEYDOWN, 0x46u, 0x20210001u, 0x66u);
    (void)w16_queue_post_key(0x0020u, W16_WM_KEYDOWN, 0x47u, 0x00220001u, 0x67u);
    (void)w16_queue_post_input(0x0020u, W16_WM_MOUSEMOVE, 0u, 0u, 1, 1);
    (void)w16_PeekMessage(MSGP, 0u, 0u, 0u, W16_PM_REMOVE);
    (void)w16_TranslateMessage(MSGP);
    (void)w16_PeekMessage(MSGP, 0u, W16_WM_KEYDOWN, W16_WM_KEYDOWN, W16_PM_REMOVE);
    (void)w16_TranslateMessage(MSGP);
    CHECK(w16_PeekMessage(MSGP, 0u, 0u, 0u, W16_PM_REMOVE) == 1 && msg_message() == W16_WM_SYSCHAR &&
          msg_wparam() == 0x66u && msg_lparam() == 0x20210001u, "WM_SYSCHAR for WM_SYSKEYDOWN");
    CHECK(w16_PeekMessage(MSGP, 0u, 0u, 0u, W16_PM_REMOVE) == 1 && msg_message() == W16_WM_CHAR &&
          msg_wparam() == 0x67u, "then the second posted character");
    CHECK(w16_PeekMessage(MSGP, 0u, 0u, 0u, W16_PM_REMOVE) == 1 &&
          msg_message() == W16_WM_MOUSEMOVE && w16_queue_input_count() == 0u, "then the input");
}

/* ---- system keys and the window manager's posted messages (P4-3) ----------------------------- */

static int next_is(uint16_t message, uint16_t wp, uint32_t lp)
{
    return w16_PeekMessage(MSGP, 0u, 0u, 0u, W16_PM_REMOVE) == 1 && msg_message() == message &&
           msg_wparam() == wp && msg_lparam() == lp;
}

static void test_syskeys(void)
{
    uint8_t st[W16_QUEUE_STATE_BYTES];
    fresh(0u);
    (void)w16_queue_post_input(0x20u, W16_WM_KEYDOWN, 0x12u, 0x00380001u, 0, 0);   /* Alt */
    CHECK(w16_queue_serialize(st, sizeof st) >= 16u && (st[15] & 0x40u) != 0u,
          "Alt down in the state header");
    (void)w16_queue_post_key(0x20u, W16_WM_KEYDOWN, 0x46u, 0x00210001u, 0x66u);    /* F */
    (void)w16_queue_post_input(0x20u, W16_WM_KEYUP, 0x46u, 0xC0210001u, 0, 0);
    (void)w16_queue_post_input(0x20u, W16_WM_KEYUP, 0x12u, 0xC0380001u, 0, 0);
    CHECK(w16_queue_serialize(st, sizeof st) >= 16u && (st[15] & 0x40u) == 0u,
          "Alt up in the state header");
    (void)w16_queue_post_input(0x20u, W16_WM_KEYDOWN, 0x41u, 0x001E0001u, 0, 0);   /* A */
    (void)w16_queue_post_input(0x20u, W16_WM_KEYDOWN, 0x79u, 0x00440001u, 0, 0);   /* F10 */
    (void)w16_queue_post_input(0x20u, W16_WM_KEYUP, 0x79u, 0xC0440001u, 0, 0);
    CHECK(next_is(W16_WM_SYSKEYDOWN, 0x12u, 0x20380001u), "Alt down: WM_SYSKEYDOWN, bit 29");
    CHECK(next_is(W16_WM_SYSKEYDOWN, 0x46u, 0x20210001u) && w16_TranslateMessage(MSGP) == 1,
          "F with Alt down: WM_SYSKEYDOWN, bit 29");
    CHECK(next_is(W16_WM_SYSCHAR, 0x66u, 0x20210001u), "its translation is WM_SYSCHAR");
    CHECK(next_is(W16_WM_SYSKEYUP, 0x46u, 0xE0210001u), "F up: WM_SYSKEYUP, bit 29");
    CHECK(next_is(W16_WM_SYSKEYUP, 0x12u, 0xE0380001u), "Alt up: WM_SYSKEYUP, bit 29");
    CHECK(next_is(W16_WM_KEYDOWN, 0x41u, 0x001E0001u), "A after Alt up: WM_KEYDOWN");
    CHECK(next_is(W16_WM_SYSKEYDOWN, 0x79u, 0x00440001u) && next_is(W16_WM_SYSKEYUP, 0x79u, 0xC0440001u),
          "F10 alone: WM_SYSKEYDOWN / WM_SYSKEYUP without bit 29");
    CHECK((w16_queue_key(0x12u) & 0x80u) == 0u && (w16_queue_key(0x79u) & 0x80u) == 0u,
          "the key states follow the system key messages");
    /* with Ctrl down nothing is converted; Alt's state is still followed */
    (void)w16_queue_post_input(0x20u, W16_WM_KEYDOWN, 0x11u, 0x001D0001u, 0, 0);   /* Ctrl */
    (void)w16_queue_post_input(0x20u, W16_WM_KEYDOWN, 0x12u, 0x00380001u, 0, 0);   /* Alt */
    (void)w16_queue_post_input(0x20u, W16_WM_KEYDOWN, 0x53u, 0x001F0001u, 0, 0);   /* S */
    (void)w16_queue_post_input(0x20u, W16_WM_KEYUP, 0x11u, 0xC01D0001u, 0, 0);
    (void)w16_queue_post_input(0x20u, W16_WM_KEYDOWN, 0x53u, 0x001F0001u, 0, 0);
    CHECK(next_is(W16_WM_KEYDOWN, 0x11u, 0x001D0001u) && next_is(W16_WM_KEYDOWN, 0x12u, 0x00380001u) &&
              next_is(W16_WM_KEYDOWN, 0x53u, 0x001F0001u) && next_is(W16_WM_KEYUP, 0x11u, 0xC01D0001u),
          "Ctrl down: Alt and S stay WM_KEYDOWN");
    CHECK(next_is(W16_WM_SYSKEYDOWN, 0x53u, 0x201F0001u), "Ctrl up, Alt still down: S is a system key");
    /* w16_queue_post: ahead of the input, after the messages posted before it */
    fresh(0u);
    (void)w16_queue_post_key(0x20u, W16_WM_KEYDOWN, 0x41u, 0x001E0001u, 0x61u);
    (void)w16_queue_post_input(0x20u, W16_WM_KEYUP, 0x41u, 0xC01E0001u, 0, 0);
    (void)w16_PeekMessage(MSGP, 0u, 0u, 0u, W16_PM_REMOVE);
    (void)w16_TranslateMessage(MSGP);
    CHECK(w16_queue_post(0x30u, 0x0111u, 101u, 0u) == 0 && w16_queue_input_count() == 3u,
          "w16_queue_post queues the message");
    CHECK(next_is(W16_WM_CHAR, 0x61u, 0x001E0001u), "the earlier posted character first");
    CHECK(next_is(0x0111u, 101u, 0u) && msg_hwnd() == 0x30u, "then the posted WM_COMMAND, for its window");
    CHECK(next_is(W16_WM_KEYUP, 0x41u, 0xC01E0001u), "then the input");
}

/* ---- review 1 of phase 4 (F14): coalescing after routing, nested routing, double-click filters,
 * the serialized flags ------------------------------------------------------------------------ */
static int g_nested_peek;        /* the nested PeekMessage's result in nested_route */
static uint16_t g_nested_msg;
static int g_route_dbl;          /* fake routes give the double-click number */

static int nested_route(W16Msg *m)
{
    g_routes++;
    g_nested_peek = w16_PeekMessage(VM_PTR(g_sel, 0x140u), 0u, 0u, 0u, 0u);
    g_nested_msg = mem_rd16(VM_PTR(g_sel, 0x142u));
    (void)w16_queue_post_input(0x0030u, 0x0100u, 0x42u, 0x00300001u, 0, 0);  /* posted meanwhile */
    m->hwnd = 0x0030u;
    m->hit = 1;
    return 1;
}

static int dbl_route(W16Msg *m)
{
    g_routes++;
    m->hwnd = 0x0030u;
    m->hit = 1;
    if (g_route_dbl && m->message == 0x0201u) {
        m->message = 0x0203u;
    }
    return 1;
}

static int g_order_depth;

/* the first routing peeks (routing the next raw entry, nested) and posts a WM_COMMAND (F15) */
static int order_route(W16Msg *m)
{
    g_routes++;
    if (g_order_depth == 0) {
        g_order_depth++;
        (void)w16_PeekMessage(VM_PTR(g_sel, 0x140u), 0u, 0u, 0u, 0u);
        (void)w16_queue_post(0x0030u, 0x0111u, 7u, 0u);
        g_order_depth--;
    }
    m->hwnd = 0x0030u;
    m->hit = 1;
    return 1;
}

static void test_mouse_review2(void)
{
    fresh(1000u);
    g_routes = 0;
    g_order_depth = 0;
    w16_queue_set_mouse_hooks(order_route, NULL);
    (void)w16_queue_post_input(0u, 0x0201u, 0u, 0u, 10, 10);
    (void)w16_queue_post_input(0u, 0x0202u, 0u, 0u, 10, 10);
    CHECK(w16_PeekMessage(MSGP, 0u, 0u, 0u, W16_PM_REMOVE) == 1 && msg_message() == 0x0111u,
          "the message posted during the routing comes first");
    CHECK(w16_PeekMessage(MSGP, 0u, 0u, 0u, W16_PM_REMOVE) == 1 && msg_message() == 0x0201u &&
              w16_PeekMessage(MSGP, 0u, 0u, 0u, W16_PM_REMOVE) == 1 && msg_message() == 0x0202u &&
              g_routes == 2,
          "then the down and the up in their order (the nested routing kept its own entry)");
    CHECK(w16_PeekMessage(MSGP, 0u, 0u, 0u, W16_PM_REMOVE) == 0, "nothing else");
    w16_queue_set_mouse_hooks(NULL, NULL);
}

static void test_mouse_review1(void)
{
    uint8_t st[W16_QUEUE_STATE_BYTES];
    uint32_t n;
    /* D3: a raw move after a routed one replaces it and is routed afresh */
    fresh(1000u);
    g_routes = 0;
    g_takes = 0;
    g_route_drop = 0;
    g_eat_next = 0;
    w16_queue_set_mouse_hooks(fake_route, fake_taken);
    (void)w16_queue_post_input(0u, W16_WM_MOUSEMOVE, 0u, 0u, 10, 10);
    CHECK(w16_PeekMessage(MSGP, 0x0031u, 0u, 0u, W16_PM_REMOVE) == 0 && g_routes == 1 &&
              w16_queue_input_count() == 1u, "a move routed for another window stays queued");
    n = w16_queue_serialize(st, sizeof st);
    CHECK(n == 16u + 256u + 20u && (st[272 + 19] & 0x06u) == 0x04u && st[272 + 18] == 1u,
          "the serialized entry: routed flag, hit-test code 1");
    (void)w16_queue_post_input(0u, W16_WM_MOUSEMOVE, 0u, 0u, 20, 20);
    (void)w16_queue_post_input(0u, W16_WM_MOUSEMOVE, 0u, 0u, 150, 5);
    n = w16_queue_serialize(st, sizeof st);
    CHECK(w16_queue_input_count() == 1u && (st[272 + 19] & 0x06u) == 0x02u,
          "later raw moves replace it (one entry, raw again: %u)", w16_queue_input_count());
    CHECK(w16_PeekMessage(MSGP, 0u, 0u, 0u, W16_PM_REMOVE) == 1 && g_routes == 2 &&
              msg_message() == 0x00A0u && msg_lparam() == 0x00050096u,
          "routed afresh at the last position (a non-client move)");
    /* the eaten restart: a message posted while the eaten one is taken is found, because the
     * search starts again from the front (a move for another window stays ahead of the click) */
    (void)w16_queue_post_input(0x0099u, W16_WM_MOUSEMOVE, 0u, 0u, 1, 1);
    (void)w16_queue_post_input(0u, 0x0201u, 0u, 0u, 5, 5);
    (void)w16_queue_post_input(0u, 0x0202u, 0u, 0u, 6, 6);
    g_eat_next = 1;
    g_post_on_eat = 1;
    g_takes = 0;
    CHECK(w16_PeekMessage(MSGP, 0x0030u, 0u, 0u, W16_PM_REMOVE) == 1 && msg_message() == 0x0111u &&
              g_takes == 1, "eaten: the search restarts and finds the message posted meanwhile");
    CHECK(w16_PeekMessage(MSGP, 0x0030u, 0u, 0u, W16_PM_REMOVE) == 1 && msg_message() == 0x0202u &&
              w16_PeekMessage(MSGP, 0u, 0u, 0u, W16_PM_REMOVE) == 1 && msg_hwnd() == 0x0099u &&
              w16_queue_input_count() == 0u, "then the up; the other window's move stayed queued");
    /* MK_CONTROL in the posting-time state and the header */
    (void)w16_queue_post_input(0u, 0x0100u, 0x11u, 0x001D0001u, 0, 0);
    (void)w16_queue_post_input(0u, 0x0201u, 0u, 0u, 5, 5);
    n = w16_queue_serialize(st, sizeof st);
    CHECK(st[1] == 0x09u, "header byte 1: MK_LBUTTON | MK_CONTROL (%02X)", st[1]);
    (void)w16_PeekMessage(MSGP, 0u, 0u, 0u, W16_PM_REMOVE);
    CHECK(w16_PeekMessage(MSGP, 0u, 0u, 0u, W16_PM_REMOVE) == 1 && msg_wparam() == 0x09u,
          "the click's wParam has MK_CONTROL");
    (void)w16_queue_post_input(0u, 0x0202u, 0u, 0u, 5, 5);
    (void)w16_queue_post_input(0u, 0x0101u, 0x11u, 0xC01D0001u, 0, 0);
    (void)w16_PeekMessage(MSGP, 0u, 0u, 0u, W16_PM_REMOVE);
    (void)w16_PeekMessage(MSGP, 0u, 0u, 0u, W16_PM_REMOVE);
    /* R3: a PeekMessage inside the routing hook skips the entry; input posted meanwhile is kept */
    fresh(1000u);
    g_routes = 0;
    w16_queue_set_mouse_hooks(nested_route, NULL);
    (void)w16_queue_post_input(0u, 0x0201u, 0u, 0u, 10, 10);
    (void)w16_queue_post_input(0x0030u, 0x0100u, 0x41u, 0x001E0001u, 0, 0);
    CHECK(w16_PeekMessage(MSGP, 0u, 0u, 0u, W16_PM_REMOVE) == 1 && msg_message() == 0x0201u &&
              msg_hwnd() == 0x0030u && g_routes == 1,
          "the routed click is returned (one routing)");
    CHECK(g_nested_peek == 1 && g_nested_msg == 0x0100u,
          "the nested PeekMessage skipped the entry being routed and saw the key");
    CHECK(w16_PeekMessage(MSGP, 0u, 0u, 0u, W16_PM_REMOVE) == 1 && msg_wparam() == 0x41u &&
              w16_PeekMessage(MSGP, 0u, 0u, 0u, W16_PM_REMOVE) == 1 && msg_wparam() == 0x42u,
          "then the key, then the key posted during the routing");
    /* R5: a filter of only the double-click number routes a button down */
    fresh(1000u);
    g_routes = 0;
    g_route_dbl = 1;
    w16_queue_set_mouse_hooks(dbl_route, NULL);
    (void)w16_queue_post_input(0u, 0x0201u, 0u, 0u, 10, 10);
    CHECK(w16_PeekMessage(MSGP, 0u, 0x0203u, 0x0203u, W16_PM_REMOVE) == 1 && msg_message() == 0x0203u,
          "a WM_LBUTTONDBLCLK-only filter routes and takes the down that becomes one");
    g_route_dbl = 0;
    w16_queue_set_mouse_hooks(NULL, NULL);
}

/* ---- an undispatched WM_PAINT (P47b, queue.c's rule; review finding 1 of P47-R2) ------------- */
static uint16_t g_fake_paint;                   /* the window with an update region (0: none) */

static int fake_next_paint(int any, uint16_t filter, uint16_t *hwnd)
{
    (void)any;
    (void)filter;
    if (g_fake_paint == 0u) {
        return 0;
    }
    *hwnd = g_fake_paint;
    return 1;
}

static void test_paint_again(void)
{
    uint64_t t;
    fresh(0u);
    w16_queue_set_hooks(NULL, fake_next_paint, NULL);
    g_fake_paint = 0x0040u;
    t = w16_clock_us();
    CHECK(w16_PeekMessage(MSGP, 0u, 0u, 0u, W16_PM_REMOVE) == 1 && msg_message() == W16_WM_PAINT &&
              msg_hwnd() == 0x0040u && w16_clock_us() == t,
          "P47b: a window's WM_PAINT is returned at no cost");
    CHECK(w16_PeekMessage(MSGP, 0u, 0u, 0u, W16_PM_REMOVE) == 1 && msg_message() == W16_WM_PAINT &&
              msg_hwnd() == 0x0040u && w16_clock_us() == t + W16_COST_PEEK_FALSE_US,
          "P47b: the same WM_PAINT again, no update region validated since: returned, and charged "
          "as an idle poll (%llu us)", (unsigned long long)(w16_clock_us() - t));
    CHECK(w16_PeekMessage(MSGP, 0u, 0u, 0u, W16_PM_REMOVE) == 1 && msg_message() == W16_WM_PAINT &&
              w16_clock_us() == t + 2u * W16_COST_PEEK_FALSE_US,
          "P47b: and at every further call");
    t = w16_clock_us();
    CHECK(w16_PeekMessage(MSGP, 0u, 0u, 0u, 0u) == 1 && msg_message() == W16_WM_PAINT &&
              w16_PeekMessage(MSGP, 0u, 0u, 0u, 0u) == 1 && w16_clock_us() == t,
          "P47b: PM_NOREMOVE is never an idle poll");
    (void)w16_queue_post_input(0x0040u, W16_WM_KEYDOWN, 0x0Du, 0x001C0001u, 0, 0);
    CHECK(w16_PeekMessage(MSGP, 0u, 0u, 0u, W16_PM_REMOVE) == 1 && msg_message() == W16_WM_KEYDOWN &&
              w16_clock_us() == t,
          "P47b: input queued meanwhile comes first, at no cost");
    CHECK(w16_PeekMessage(MSGP, 0u, 0u, 0u, W16_PM_REMOVE) == 1 && msg_message() == W16_WM_PAINT &&
              w16_clock_us() == t + W16_COST_PEEK_FALSE_US,
          "P47b: then the WM_PAINT again, still idle");
    g_fake_paint = 0x0042u;
    t = w16_clock_us();
    CHECK(w16_PeekMessage(MSGP, 0u, 0u, 0u, W16_PM_REMOVE) == 1 && msg_hwnd() == 0x0042u &&
              w16_clock_us() == t,
          "P47b: another window's WM_PAINT: no cost");
    g_fake_paint = 0x0040u;
    CHECK(w16_PeekMessage(MSGP, 0u, 0u, 0u, W16_PM_REMOVE) == 1 && msg_hwnd() == 0x0040u &&
              w16_clock_us() == t,
          "P47b: the first window's again, after another one's: no cost");
    CHECK(w16_PeekMessage(MSGP, 0u, W16_WM_PAINT, W16_WM_PAINT, W16_PM_REMOVE) == 1 &&
              msg_hwnd() == 0x0040u && w16_clock_us() == t + W16_COST_PEEK_FALSE_US,
          "P47b: a range holding WM_PAINT: the same rule");
    /* a loop that polls something else between (MenuZ's key pump: a FALSE ranged PeekMessage,
     * 1 ms) is not idle by the rule: the WM_PAINT comes again at no cost, as before P47b */
    CHECK(w16_PeekMessage(MSGP, 0u, W16_WM_KEYFIRST, W16_WM_KEYLAST, W16_PM_REMOVE) == 0, "P47b: the "
          "key pump finds nothing");
    t = w16_clock_us();
    CHECK(w16_PeekMessage(MSGP, 0u, 0u, 0u, W16_PM_REMOVE) == 1 && msg_hwnd() == 0x0040u &&
              w16_clock_us() == t,
          "P47b: time charged since the last retrieval: the same WM_PAINT again at no cost");
    w16_clock_advance(W16_COST_POLL_US);         /* a GetTickCount poll between */
    t = w16_clock_us();
    CHECK(w16_PeekMessage(MSGP, 0u, 0u, 0u, W16_PM_REMOVE) == 1 && msg_hwnd() == 0x0040u &&
              w16_clock_us() == t,
          "P47b: likewise after a poll cost");
    g_fake_paint = 0u;
    w16_queue_set_hooks(NULL, NULL, NULL);
}

int main(int argc, char **argv)
{
    static NeFile ne;
    char path[1024];
    uint8_t *data;
    uint32_t size;
    uint16_t h;
    if (argc < 3) {
        fprintf(stderr, "usage: test_queue <gamedata> <outdir>\n");
        return 2;
    }
    snprintf(path, sizeof path, "%s/civ.exe", argv[1]);
    if (hh_read_file(path, &data, &size) != 0) {
        printf("FAIL: cannot read %s\n", path);
        return 1;
    }
    vm_init();
    if (ne_parse(&ne, data, size) != 0 || ne_load(&ne) != 0) {
        printf("FAIL: NE load\n");
        free(data);
        return 1;
    }
    free(data);
    g_sel = vm_block_alloc(0x400u, 0x40u, &h);
    test_clock();
    test_timers();
    test_queue();
    test_mouse_raw();
    test_translate();
    test_syskeys();
    test_mouse_review1();
    test_mouse_review2();
    test_paint_again();
    vm_shutdown();
    printf("test_queue: %s (%d checks, %d failures)\n", g_fail ? "FAIL" : "PASS", g_checks, g_fail);
    return g_fail ? 1 : 0;
}
