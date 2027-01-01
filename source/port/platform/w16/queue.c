/*
 * queue.c - the emulated message queue (see queue.h) and the USER calls on it: PeekMessage,
 * PostQuitMessage, DispatchMessage (timer procedures; window procedures through the window
 * manager hook), GetKeyboardState, SetKeyboardState and GetCursorPos.
 *
 * Rules (prompt 5.5; DESIGN.md 5, 6):
 * - Retrieval order: sent messages (synchronous, window manager), the quit flag, posted messages
 *   (the game imports no PostMessage: TranslateMessage's characters and w16_queue_post's
 *   messages, below), input, WM_PAINT
 *   (window manager hook), WM_TIMER.  Posted messages are kept at the front of the input array,
 *   in posting order, ahead of every input message (platform fact (inferred): Windows 3.1 returns
 *   the application queue's posted messages before the system queue's input).  WM_QUIT is
 *   retrieved first and only without a window filter (choice; Windows 3.1's position of WM_QUIT
 *   relative to posted messages is not observed here).
 * - Filters: uFilterFirst = uFilterLast = 0 admits every message, otherwise first <= msg <= last;
 *   a window filter admits the window and, through the window manager's hook, its descendants
 *   (Q7, decided: choice; until the window manager exists the hook compares the handles only).
 *   Input is searched in queue order; messages that do not match stay queued.
 * - WM_TIMER is synthesized when retrieved and only when the input queue is empty; its time is
 *   GetTickCount's value at retrieval, lParam the TIMERPROC (or 0).
 * - PeekMessage writes the 18-byte MSG only when it returns TRUE (Q8, prompt 5.5); a FALSE
 *   result charges W16_COST_PEEK_FALSE_US to the clock.  PM_NOYIELD is ignored (one task).
 * - An undispatched WM_PAINT (P47b; review finding 1 of P47-R2; FIDELITY F86, F80): WM_PAINT is
 *   synthesized from the window manager's update regions and stays retrievable until the window
 *   is painted, as in Windows 3.1, so a loop that passes another window's WM_PAINT to
 *   IsDialogMessage only (RunListBoxDialog 1098:1BEE, the game's other dialog loops) gets it again
 *   at every call.  A PeekMessage with PM_REMOVE that returns the WM_PAINT of the window whose
 *   WM_PAINT the previous such retrieval returned, while no update region has been validated or
 *   dropped since (w16_wnd_validations: BeginPaint, ValidateRect, DispatchMessage's and
 *   UpdateWindow's validation, a minimized or destroyed window's region) and the virtual clock,
 *   read when the call starts (before its own host synchronization), still shows the time at
 *   which that retrieval returned (nothing in between charged time or synchronized with the host:
 *   the caller only passed the message on), returns it again but counts as an idle poll: it
 *   charges W16_COST_PEEK_FALSE_US and is a wait point with the host input of a FALSE PeekMessage
 *   (host_sync.c), before the message is written.  Input taken there is returned by the next
 *   PeekMessage, ahead of the WM_PAINT.  Loops that pass a WM_PAINT on but poll something else
 *   between their PeekMessage calls are not idle by this rule and stay as they were: MenuZ's loop
 *   (1220:0AC0, its key pump's FALSE PeekMessage between) and the city screen's
 *   PumpCityScreenMessage (1030:9AED) get another window's WM_PAINT again and again (the Status
 *   window's, for example) in many base runs (seen with a P47b diagnostic build).  Choice;
 *   inference about Windows 3.1: such a loop spins with the WM_PAINT pending, real time passes,
 *   and keys and clicks, which the system queue collects meanwhile and which Windows 3.1
 *   retrieves before WM_PAINT, still reach the dialog; the window is painted once a loop
 *   dispatches its WM_PAINT
 *   (the game's main loop, after the dialog closes).  Without this rule the port's virtual clock
 *   stood still in such a loop (a TRUE PeekMessage costs nothing) and civ64 admitted no host input
 *   (F86), so the game hung (the host window resized while Find City or the Civilopedia's list
 *   is open, F110).
 * - A keyboard message (WM_KEYDOWN..0x108) queued without a window (script `hwnd 0`) goes to the
 *   window with the input focus when it is read, else to the active window (platform fact
 *   (inferred): Windows 3.1 gives keyboard input to the focus window; without one it posts
 *   WM_SYSKEY* messages to the active window): there WM_KEYDOWN / WM_KEYUP become WM_SYSKEYDOWN /
 *   WM_SYSKEYUP when retrieved (P4-5: an active minimized window has no focus; the message filter
 *   sees the posted number, choice).
 *   The window filter applies to that window.  Input queued with a window keeps it.
 * - Key states: retrieving (PM_REMOVE) a key or mouse-button message updates the emulated key
 *   state array (bit 0x80 down; bit 0x01 toggles on each press), which GetKeyboardState copies
 *   out and SetKeyboardState replaces (prompt 2.1: emulated state only, never the host's).
 * - GetKeyboardState and GetCursorPos charge W16_COST_POLL_US after their effect.
 * - Every PeekMessage first presents pending screen output (w16_present, throttled; prompt 5.5
 *   "Presentation": at the latest at the next PeekMessage).  Presenting only reads.
 * - TranslateMessage (Q6; FIDELITY F32) returns 1 for WM_KEYDOWN, WM_KEYUP, WM_SYSKEYDOWN and
 *   WM_SYSKEYUP and 0 for every other message (choice, phase 3a: ProcessKeyboardMessage, 1098:0330,
 *   maps translated WM_KEYDOWN arrow keys to digits, which works only when TranslateMessage reports
 *   key messages as translated).  A key down queued with its character (w16_queue_post_key: script
 *   `keydown <vk> <scan> <char>`, the host's translation in win64) is the pending translation from
 *   the moment it is retrieved with PM_REMOVE until the next key down is retrieved; when the game
 *   passes that message (same window, message and wParam) to TranslateMessage, the character is
 *   posted at once as WM_CHAR (WM_SYSCHAR for WM_SYSKEYDOWN) to the message's window with its
 *   lParam (platform fact (inferred): Windows 3.1's TranslateMessage posts the character message
 *   during the call, so the game's next PeekMessage returns it before any later input).  A key
 *   down that is never translated (consumed by TranslateAccelerator, say) posts no character.  A
 *   full queue drops the character (choice).  Script `char` lines and characters posted by the
 *   back end without a key down are ordinary input messages, as before.
 * - Mouse input posted without a window (P4-1) is raw input at a virtual-screen position.  Posting
 *   it records the MK_ state (buttons from the posted mouse messages, MK_SHIFT/MK_CONTROL from
 *   the posted VK_SHIFT/VK_CONTROL key messages) as its wParam, and its screen position as its
 *   lParam and pt (platform fact (inferred): Windows 3.1 takes the MK_ flags and the position
 *   from the moment of the input).  The window manager's routing hook routes it when the queue
 *   first examines it (in queue order, so double clicks are judged in input order): the window,
 *   the client or non-client message (WM_NCHITTEST) and its parameters; input over no window of
 *   the program is dropped.  It is not routed while the message filter excludes every number it
 *   could become (its client and non-client numbers and, for a button down, both double-click
 *   numbers).  A raw WM_MOUSEMOVE posted after a trailing move that came from raw input, routed
 *   or not, replaces it and is routed afresh (platform fact (inferred): Windows 3.1 coalesces
 *   mouse moves in the system queue).  Removing a routed mouse message runs the window manager's
 *   `taken` hook (WM_MOUSEACTIVATE and activation, WM_SETCURSOR) before the message is returned;
 *   an eaten message is dropped and the search starts again.  While the hook runs the entry is
 *   marked as being routed, with its nesting level (F15): a PeekMessage made meanwhile (a window
 *   procedure's WM_NCHITTEST) skips it, and input posted meanwhile (the harness posts at every API
 *   call) is kept; the routed message goes back into the entry of its own level, and the search
 *   starts again from the front (a message posted meanwhile comes first); a hook that removes the
 *   entry itself is a fault (VM_FAULT_INTERNAL).  Without hooks a raw message is returned with hwnd 0 and its screen position.
 * - System keys (P4-3; platform fact (inferred): Windows 3.1 posts WM_SYSKEYDOWN / WM_SYSKEYUP for
 *   F10 and for keys pressed while Alt is held, with lParam bit 29 (the context code) set while Alt
 *   is down): a WM_KEYDOWN or WM_KEYUP posted while the posted VK_MENU messages leave Alt down, or
 *   for VK_MENU or VK_F10 itself, is queued as WM_SYSKEYDOWN / WM_SYSKEYUP; bit 29 is set when Alt
 *   is down before the message or the key is VK_MENU.  While Ctrl is down (the posted VK_CONTROL
 *   messages) nothing is converted (choice: Ctrl+Alt combinations stay ordinary keys).
 * - w16_queue_post (the window manager's WM_COMMAND of a chosen menu item, P4-3) queues a message
 *   for a window as a posted message, ahead of the input.
 * - DispatchMessage of WM_TIMER with a TIMERPROC pushes (hwnd, WM_TIMER, id, dwTime) in pascal
 *   order and calls the procedure through dispatch with return address W16_RA_TIMERPROC;
 *   dwTime is GetTickCount's value (no cost).  A message without a window returns 0; a window
 *   message goes to the window manager hook.
 */
#include <stddef.h>
#include <string.h>

#include "civ_dispatch.h"
#include "clock.h"
#include "queue.h"
#include "w16_api.h"
#include "w16_int.h"
#include "w16_obs.h"

static W16Msg g_input[W16_INPUT_MAX];
static uint32_t g_ninput;
static uint8_t g_quit;
static int16_t g_quit_code;
static int16_t g_cur_x;
static int16_t g_cur_y;
static uint8_t g_keys[256];
static uint16_t g_xl_hwnd;                    /* the pending translation (rule above): window, */
static uint16_t g_xl_message;                 /* key-down message, wParam and 0x8000 | char */
static uint16_t g_xl_wparam;
static uint16_t g_xl;
static uint8_t g_async;                       /* MK_ state of posted input (rule above) */
static uint8_t g_alt;                         /* Alt down in the posted input (system keys) */
static int16_t g_route_level;                 /* routing calls in progress (rule above) */
static uint16_t g_paint_hwnd;                 /* the window of the last WM_PAINT removed, */
static uint32_t g_paint_valid;                /* w16_wnd_validations() then and the clock when */
static uint64_t g_paint_us;                   /* that PeekMessage returned (rule above) */
static int (*g_route)(W16Msg *m);
static int (*g_taken)(const W16Msg *m);

/* the window of a queued input message: see the rule above */
static uint16_t input_target(const W16Msg *m)
{
    uint16_t h;
    if (m->hwnd != 0u || m->message < W16_WM_KEYDOWN || m->message > 0x0108u) {
        return m->hwnd;
    }
    h = w16_wnd_focus();
    return h != 0u ? h : w16_wnd_active();
}

static int match_equal(uint16_t filter, uint16_t hwnd)
{
    return filter == hwnd;
}

static int no_paint(int any, uint16_t filter, uint16_t *hwnd)
{
    (void)any;
    (void)filter;
    (void)hwnd;
    return 0;
}

static int (*g_match)(uint16_t, uint16_t) = match_equal;
static int (*g_next_paint)(int, uint16_t, uint16_t *) = no_paint;
static int32_t (*g_call_wndproc)(const W16Msg *) = NULL;

void w16_queue_reset(void)
{
    uint32_t i;
    g_ninput = 0u;
    g_quit = 0u;
    g_quit_code = 0;
    g_cur_x = 0;
    g_cur_y = 0;
    for (i = 0u; i < 256u; i++) {
        g_keys[i] = 0u;
    }
    g_xl_hwnd = 0u;
    g_xl_message = 0u;
    g_xl_wparam = 0u;
    g_xl = 0u;
    g_async = 0u;
    g_alt = 0u;
    g_route_level = 0;
    g_paint_hwnd = 0u;
    g_paint_valid = 0u;
    g_paint_us = 0u;
}

void w16_queue_set_mouse_hooks(int (*route)(W16Msg *m), int (*taken)(const W16Msg *m))
{
    g_route = route;
    g_taken = taken;
}

void w16_queue_set_hooks(int (*match)(uint16_t filter, uint16_t hwnd),
                         int (*next_paint)(int any, uint16_t filter, uint16_t *hwnd),
                         int32_t (*call_wndproc)(const W16Msg *m))
{
    g_match = (match != NULL) ? match : match_equal;
    g_next_paint = (next_paint != NULL) ? next_paint : no_paint;
    g_call_wndproc = call_wndproc;
}

static int is_mouse(uint16_t message)
{
    return message >= W16_WM_MOUSEFIRST && message <= W16_WM_MOUSELAST;
}

/* the MK_ state after a posted message: MK_LBUTTON 1, MK_RBUTTON 2, MK_SHIFT 4, MK_CONTROL 8,
 * MK_MBUTTON 0x10 */
static void async_state(uint16_t message, uint16_t wParam)
{
    uint8_t bit = 0u;
    int down = 0;
    switch (message) {
    case 0x0201u: case 0x0203u: bit = 0x01u; down = 1; break;
    case 0x0202u: bit = 0x01u; break;
    case 0x0204u: case 0x0206u: bit = 0x02u; down = 1; break;
    case 0x0205u: bit = 0x02u; break;
    case 0x0207u: case 0x0209u: bit = 0x10u; down = 1; break;
    case 0x0208u: bit = 0x10u; break;
    case 0x0100u: case 0x0104u: case 0x0101u: case 0x0105u:
        if ((wParam & 0xFFu) == 0x10u) {
            bit = 0x04u;                      /* VK_SHIFT */
        } else if ((wParam & 0xFFu) == 0x11u) {
            bit = 0x08u;                      /* VK_CONTROL */
        }
        down = (message == 0x0100u || message == 0x0104u);
        break;
    default:
        return;
    }
    if (down) {
        g_async = (uint8_t)(g_async | bit);
    } else {
        g_async = (uint8_t)(g_async & ~bit);
    }
}

int w16_queue_post_input(uint16_t hwnd, uint16_t message, uint16_t wParam, uint32_t lParam,
                         int16_t x, int16_t y)
{
    W16Msg *m;
    uint8_t kind = W16_MOUSE_PLAIN;
    W16_OBS_FORBID("input posting");
    if ((message == W16_WM_KEYDOWN || message == W16_WM_KEYUP) && (g_async & 0x08u) == 0u) {
        uint8_t vk = (uint8_t)(wParam & 0xFFu);
        int alt_before = g_alt != 0u;
        if (vk == 0x12u) {                    /* VK_MENU */
            g_alt = (uint8_t)(message == W16_WM_KEYDOWN);
        }
        if (alt_before || vk == 0x12u || vk == 0x79u) {   /* VK_F10 */
            message = (uint16_t)(message + 4u);           /* WM_SYSKEYDOWN / WM_SYSKEYUP */
            if (alt_before || vk == 0x12u) {
                lParam |= 0x20000000u;
            }
        }
    } else if ((message == W16_WM_KEYDOWN || message == W16_WM_KEYUP) && (wParam & 0xFFu) == 0x12u) {
        g_alt = (uint8_t)(message == W16_WM_KEYDOWN);
    }
    async_state(message, wParam);
    if (is_mouse(message)) {
        g_cur_x = x;
        g_cur_y = y;
        if (hwnd == 0u) {
            kind = W16_MOUSE_RAW;
            wParam = g_async;
            lParam = ((uint32_t)(uint16_t)y << 16) | (uint16_t)x;
        }
    }
    if (message == W16_WM_MOUSEMOVE && g_ninput > 0u &&
        ((kind == W16_MOUSE_RAW &&
          ((g_input[g_ninput - 1u].mouse == W16_MOUSE_RAW &&
            g_input[g_ninput - 1u].message == W16_WM_MOUSEMOVE) ||
           (g_input[g_ninput - 1u].mouse == W16_MOUSE_ROUTED &&
            (g_input[g_ninput - 1u].message == W16_WM_MOUSEMOVE ||
             g_input[g_ninput - 1u].message == W16_WM_NCMOUSEMOVE)))) ||
         (kind == W16_MOUSE_PLAIN && g_input[g_ninput - 1u].mouse == W16_MOUSE_PLAIN &&
          g_input[g_ninput - 1u].message == W16_WM_MOUSEMOVE && g_input[g_ninput - 1u].hwnd == hwnd))) {
        m = &g_input[g_ninput - 1u];          /* coalesced into the last one (rule above) */
    } else {
        if (g_ninput >= W16_INPUT_MAX) {
            return -1;
        }
        m = &g_input[g_ninput++];
    }
    m->hwnd = hwnd;
    m->message = message;
    m->wParam = wParam;
    m->lParam = lParam;
    m->time = w16_clock_tick_count();
    m->x = g_cur_x;
    m->y = g_cur_y;
    m->xlat = 0u;
    m->posted = 0u;
    m->mouse = kind;
    m->hit = 0;
    return 0;
}

int w16_queue_post_key(uint16_t hwnd, uint16_t message, uint16_t wParam, uint32_t lParam,
                       uint8_t ch)
{
    if (w16_queue_post_input(hwnd, message, wParam, lParam, 0, 0) != 0) {
        return -1;
    }
    if (g_input[g_ninput - 1u].message == W16_WM_KEYDOWN ||
        g_input[g_ninput - 1u].message == W16_WM_SYSKEYDOWN) {
        g_input[g_ninput - 1u].xlat = (uint16_t)(0x8000u | ch);
    }
    return 0;
}

/* posts a message ahead of the input, after the messages posted before it (rule above) */
static void post_front(const W16Msg *pm)
{
    uint32_t at = 0u;
    uint32_t k;
    W16_OBS_FORBID("PostMessage");
    if (g_ninput >= W16_INPUT_MAX) {
        return;
    }
    while (at < g_ninput && g_input[at].posted) {
        at++;
    }
    for (k = g_ninput; k > at; k--) {
        g_input[k] = g_input[k - 1u];
    }
    g_input[at] = *pm;
    g_input[at].posted = 1u;
    g_ninput++;
}

int w16_queue_post(uint16_t hwnd, uint16_t message, uint16_t wParam, uint32_t lParam)
{
    W16Msg c;
    W16_OBS_FORBID("PostMessage");
    if (g_ninput >= W16_INPUT_MAX) {
        return -1;
    }
    c.hwnd = hwnd;
    c.message = message;
    c.wParam = wParam;
    c.lParam = lParam;
    c.time = w16_clock_tick_count();
    c.x = g_cur_x;
    c.y = g_cur_y;
    c.xlat = 0u;
    c.posted = 0u;
    c.mouse = W16_MOUSE_PLAIN;
    c.hit = 0;
    post_front(&c);
    return 0;
}

uint32_t w16_queue_input_count(void)
{
    return g_ninput;
}

uint8_t w16_queue_buttons(void)
{
    return g_async;
}

int w16_queue_quit_pending(void)
{
    return g_quit != 0u;
}

void w16_queue_cursor(int16_t *x, int16_t *y)
{
    *x = g_cur_x;
    *y = g_cur_y;
}

static int in_range(uint16_t message, uint16_t first, uint16_t last)
{
    if (first == 0u && last == 0u) {
        return 1;
    }
    return message >= first && message <= last;
}

/* whether a raw message could match the filter once routed (rule above) */
static int raw_admitted(uint16_t message, uint16_t first, uint16_t last)
{
    int down = message == 0x0201u || message == 0x0204u || message == 0x0207u;
    return in_range(message, first, last) || in_range((uint16_t)(message - 0x160u), first, last) ||
           (down && (in_range((uint16_t)(message + 2u), first, last) ||
                     in_range((uint16_t)(message + 2u - 0x160u), first, last)));
}

static void key_state(const W16Msg *m)
{
    uint16_t vk;
    int down;
    uint16_t message = m->message;
    W16_OBS_FORBID("key state");
    if (m->mouse == W16_MOUSE_ROUTED && message >= W16_WM_NCMOUSEMOVE && message <= W16_WM_NCMOUSELAST) {
        message = (uint16_t)(message + 0x160u);  /* a non-client button: its client number */
    }
    switch (message) {
    case 0x0100u:                             /* WM_KEYDOWN */
    case 0x0104u:                             /* WM_SYSKEYDOWN */
        vk = (uint16_t)(m->wParam & 0xFFu);
        down = 1;
        break;
    case 0x0101u:                             /* WM_KEYUP */
    case 0x0105u:                             /* WM_SYSKEYUP */
        vk = (uint16_t)(m->wParam & 0xFFu);
        down = 0;
        break;
    case 0x0201u:                             /* WM_LBUTTONDOWN, WM_LBUTTONDBLCLK */
    case 0x0203u:
        vk = 0x01u;
        down = 1;
        break;
    case 0x0202u:                             /* WM_LBUTTONUP */
        vk = 0x01u;
        down = 0;
        break;
    case 0x0204u:                             /* WM_RBUTTONDOWN, WM_RBUTTONDBLCLK */
    case 0x0206u:
        vk = 0x02u;
        down = 1;
        break;
    case 0x0205u:                             /* WM_RBUTTONUP */
        vk = 0x02u;
        down = 0;
        break;
    default:
        return;
    }
    if (down) {
        if ((g_keys[vk] & 0x80u) == 0u) {
            g_keys[vk] = (uint8_t)(g_keys[vk] ^ 0x01u);
        }
        g_keys[vk] = (uint8_t)(g_keys[vk] | 0x80u);
    } else {
        g_keys[vk] = (uint8_t)(g_keys[vk] & 0x7Fu);
    }
}

static void remove_input(uint32_t i)
{
    uint32_t k;
    for (k = i + 1u; k < g_ninput; k++) {
        g_input[k - 1u] = g_input[k];
    }
    g_ninput--;
}

static void write_msg(vptr_t p, const W16Msg *m)
{
    mem_wr16(p, m->hwnd);
    mem_wr16(fp_add(p, 2u), m->message);
    mem_wr16(fp_add(p, 4u), m->wParam);
    mem_wr32(fp_add(p, 6u), m->lParam);
    mem_wr32(fp_add(p, 10u), m->time);
    mem_wr16(fp_add(p, 14u), (uint16_t)m->x);
    mem_wr16(fp_add(p, 16u), (uint16_t)m->y);
}

int16_t w16_PeekMessage(vptr_t lpmsg, uint16_t hwnd, uint16_t uFilterFirst, uint16_t uFilterLast,
                        uint16_t fuRemove)
{
    W16Msg m;
    W16TimerMsg t;
    uint16_t paint_hwnd;
    uint32_t i;
    int any = (hwnd == 0u);
    int remove = (fuRemove & W16_PM_REMOVE) != 0u;
    int ranged = (uFilterFirst != 0u || uFilterLast != 0u);
    uint64_t entry_us = w16_clock_us();        /* before this call's host synchronization */
    memset(&m, 0, sizeof m);
    /* Win32 mode only: host input and clock (host_sync.c); host input enters here only for a
     * PeekMessage restricted to a message range, and at the end (nothing found) only for one
     * without (choice, FIDELITY F86) */
    w16_host_sync(ranged ? W16_SYNC_POLL : (W16_SYNC_POLL | W16_SYNC_NO_INPUT));
    if (!ranged) {
        w16_screen_follow();                   /* F110: civ64's game screen follows the host */
        w16_native_menu_follow();              /* OPT-DISPLAY-NATIVE-MENU: the bars hidden or shown again */
        w16_skin_follow();                     /* OPT-DISPLAY-SYS75: the chrome drawn in the skin asked for */
        w16_native_map_follow();               /* NATIVE-WINDOWS-08: the map window fills the screen */
    }
    w16_present(0);
    W16_TICK();
    /* the quit flag (no window) */
    if (g_quit && any && in_range(W16_WM_QUIT, uFilterFirst, uFilterLast)) {
        m.hwnd = 0u;
        m.message = W16_WM_QUIT;
        m.wParam = (uint16_t)g_quit_code;
        m.lParam = 0u;
        m.time = w16_clock_tick_count();
        m.x = g_cur_x;
        m.y = g_cur_y;
        if (remove) {
            g_quit = 0u;
        }
        write_msg(lpmsg, &m);
        return 1;
    }
    /* input, in queue order (raw mouse input routed when first examined) */
    i = 0u;
    while (i < g_ninput) {
        uint16_t target;
        if (g_input[i].mouse == W16_MOUSE_ROUTING) {
            i++;                              /* being routed by an outer call (rule above) */
            continue;
        }
        if (g_input[i].mouse == W16_MOUSE_RAW && g_route != NULL) {
            W16Msg r;
            uint32_t j;
            int routed;
            if (!raw_admitted(g_input[i].message, uFilterFirst, uFilterLast)) {
                i++;
                continue;
            }
            r = g_input[i];
            g_input[i].mouse = W16_MOUSE_ROUTING;
            g_input[i].hit = ++g_route_level;           /* its level while routed (rule above) */
            routed = g_route(&r);
            for (j = 0u; j < g_ninput && !(g_input[j].mouse == W16_MOUSE_ROUTING &&
                                            g_input[j].hit == g_route_level); j++) {
            }
            g_route_level--;
            if (j == g_ninput) {
                vm_fault(VM_FAULT_INTERNAL, (uint32_t)r.hwnd,
                         "a mouse message left the input queue while it was routed");
                return 0;
            }
            if (!routed) {
                remove_input(j);
            } else {
                r.mouse = W16_MOUSE_ROUTED;
                g_input[j] = r;
            }
            i = 0u;                           /* search again from the front (rule above) */
            continue;
        }
        target = input_target(&g_input[i]);
        if ((any || g_match(hwnd, target)) &&
            in_range(g_input[i].message, uFilterFirst, uFilterLast)) {
            m = g_input[i];
            m.hwnd = target;
            if (g_input[i].hwnd == 0u && w16_wnd_focus() == 0u && target != 0u &&
                (m.message == W16_WM_KEYDOWN || m.message == W16_WM_KEYUP)) {
                m.message = (uint16_t)(m.message + 4u);           /* no focus (rule above) */
            }
            if (remove) {
                remove_input(i);
                if (m.mouse == W16_MOUSE_ROUTED && g_taken != NULL && g_taken(&m)) {
                    i = 0u;                   /* eaten: search again (rule above) */
                    continue;
                }
                key_state(&m);
                if (m.message == W16_WM_KEYDOWN || m.message == W16_WM_SYSKEYDOWN) {
                    g_xl_hwnd = m.hwnd;
                    g_xl_message = m.message;
                    g_xl_wparam = m.wParam;
                    g_xl = m.xlat;
                }
            }
            write_msg(lpmsg, &m);
            return 1;
        }
        i++;
    }
    /* WM_PAINT (the window manager's update regions; it validates on BeginPaint) */
    if (in_range(W16_WM_PAINT, uFilterFirst, uFilterLast) && g_next_paint(any, hwnd, &paint_hwnd)) {
        if (remove) {
            uint32_t valid = w16_wnd_validations();
            int again = (paint_hwnd == g_paint_hwnd && valid == g_paint_valid &&
                         entry_us == g_paint_us);
            g_paint_hwnd = paint_hwnd;
            g_paint_valid = valid;
            if (again) {                      /* undispatched: an idle poll (rule above) */
                w16_clock_advance(W16_COST_PEEK_FALSE_US);
                w16_host_sync(ranged ? (W16_SYNC_WAIT | W16_SYNC_NO_INPUT) : W16_SYNC_WAIT);
            }
            g_paint_us = w16_clock_us();
        }
        m.hwnd = paint_hwnd;
        m.message = W16_WM_PAINT;
        m.wParam = 0u;
        m.lParam = 0u;
        m.time = w16_clock_tick_count();
        m.x = g_cur_x;
        m.y = g_cur_y;
        write_msg(lpmsg, &m);
        return 1;
    }
    /* WM_TIMER, only when no input is queued */
    if (g_ninput == 0u && in_range(W16_WM_TIMER, uFilterFirst, uFilterLast) &&
        w16_timer_take(any, hwnd, g_match, &t, remove)) {
        m.hwnd = t.hwnd;
        m.message = W16_WM_TIMER;
        m.wParam = t.id;
        m.lParam = t.proc;
        m.time = w16_clock_tick_count();
        m.x = g_cur_x;
        m.y = g_cur_y;
        write_msg(lpmsg, &m);
        return 1;
    }
    w16_clock_advance(W16_COST_PEEK_FALSE_US);
    w16_host_sync(ranged ? (W16_SYNC_WAIT | W16_SYNC_NO_INPUT) : W16_SYNC_WAIT);
    return 0;
}

void w16_PostQuitMessage(int16_t nExitCode)
{
    g_quit = 1u;
    g_quit_code = nExitCode;
}

int32_t w16_DispatchMessage(vptr_t lpmsg)
{
    W16Msg m;
    memset(&m, 0, sizeof m);
    m.hwnd = mem_rd16(lpmsg);
    m.message = mem_rd16(fp_add(lpmsg, 2u));
    m.wParam = mem_rd16(fp_add(lpmsg, 4u));
    m.lParam = mem_rd32(fp_add(lpmsg, 6u));
    m.time = mem_rd32(fp_add(lpmsg, 10u));
    m.x = (int16_t)mem_rd16(fp_add(lpmsg, 14u));
    m.y = (int16_t)mem_rd16(fp_add(lpmsg, 16u));
    if (m.message == W16_WM_TIMER && m.lParam != 0u) {
        uint16_t sp_before = cpu.sp;
        uint32_t now = w16_clock_tick_count();
        int16_t r;
        stk_push16(m.hwnd);                   /* pascal: the first argument first */
        stk_push16(W16_WM_TIMER);
        stk_push16(m.wParam);
        stk_push32(now);
        r = disp_call_TIMERPROC(m.lParam, W16_RA_TIMERPROC, m.hwnd, W16_WM_TIMER, m.wParam, now);
        if (cpu.sp != sp_before) {
            vm_fault(VM_FAULT_STACK, m.lParam, "timer procedure did not pop its 10 argument bytes");
        }
        return (int32_t)r;
    }
    if (m.hwnd == 0u) {
        return 0;
    }
    if (g_call_wndproc == NULL) {
        vm_fault(VM_FAULT_INTERNAL, (uint32_t)m.hwnd,
                 "DispatchMessage to a window: the window manager is not implemented yet (phase 4)");
        return 0;
    }
    return g_call_wndproc(&m);
}

void w16_GetKeyboardState(vptr_t lpbKeyState)
{
    w16_host_sync(W16_SYNC_POLL);
    mem_write_bytes(lpbKeyState, g_keys, 256u);
    w16_clock_advance(W16_COST_POLL_US);
}

void w16_SetKeyboardState(vptr_t lpbKeyState)
{
    W16_OBS_FORBID("key state");
    mem_read_bytes(lpbKeyState, g_keys, 256u);
}

int16_t w16_TranslateMessage(vptr_t lpmsg)
{
    uint16_t message = mem_rd16(fp_add(lpmsg, 2u));
    if (g_xl != 0u && message == g_xl_message && mem_rd16(lpmsg) == g_xl_hwnd &&
        mem_rd16(fp_add(lpmsg, 4u)) == g_xl_wparam) {
        W16Msg c;
        c.hwnd = g_xl_hwnd;
        c.message = (message == W16_WM_SYSKEYDOWN) ? W16_WM_SYSCHAR : W16_WM_CHAR;
        c.wParam = (uint16_t)(g_xl & 0xFFu);
        c.lParam = mem_rd32(fp_add(lpmsg, 6u));
        c.time = w16_clock_tick_count();
        c.x = g_cur_x;
        c.y = g_cur_y;
        c.xlat = 0u;
        c.posted = 0u;
        c.mouse = W16_MOUSE_PLAIN;
        c.hit = 0;
        g_xl = 0u;
        post_front(&c);
    }
    return (int16_t)(message == 0x0100u || message == 0x0101u || message == 0x0104u ||
                     message == 0x0105u);
}

uint8_t w16_queue_key(uint8_t vk)
{
    return g_keys[vk];
}

void w16_GetCursorPos(vptr_t lppt)
{
    w16_host_sync(W16_SYNC_POLL);
    mem_wr16(lppt, (uint16_t)g_cur_x);
    mem_wr16(fp_add(lppt, 2u), (uint16_t)g_cur_y);
    w16_clock_advance(W16_COST_POLL_US);
}

uint32_t w16_queue_serialize(uint8_t *out, uint32_t max)
{
    uint32_t pos = 0u;
    uint32_t i;
    uint8_t hdr[16];
    hdr[0] = g_quit;
    hdr[1] = g_async;                         /* MK_ state of posted input */
    hdr[2] = (uint8_t)((uint16_t)g_quit_code & 0xFFu);
    hdr[3] = (uint8_t)((uint16_t)g_quit_code >> 8);
    hdr[4] = (uint8_t)((uint16_t)g_cur_x & 0xFFu);
    hdr[5] = (uint8_t)((uint16_t)g_cur_x >> 8);
    hdr[6] = (uint8_t)((uint16_t)g_cur_y & 0xFFu);
    hdr[7] = (uint8_t)((uint16_t)g_cur_y >> 8);
    hdr[8] = (uint8_t)(g_ninput & 0xFFu);
    hdr[9] = (uint8_t)(g_ninput >> 8);
    hdr[10] = (uint8_t)(g_xl_hwnd & 0xFFu);
    hdr[11] = (uint8_t)(g_xl_hwnd >> 8);
    hdr[12] = (uint8_t)(g_xl_wparam & 0xFFu);
    hdr[13] = (uint8_t)(g_xl_wparam >> 8);
    hdr[14] = (uint8_t)(g_xl & 0xFFu);        /* the character */
    hdr[15] = (uint8_t)((g_xl != 0u ? 0x80u : 0u) | (g_alt != 0u ? 0x40u : 0u) |
                        (g_xl_message == W16_WM_SYSKEYDOWN ? 0x04u : 0u));
    for (i = 0u; i < 16u && pos < max; i++) {
        out[pos++] = hdr[i];
    }
    for (i = 0u; i < 256u && pos < max; i++) {
        out[pos++] = g_keys[i];
    }
    for (i = 0u; i < g_ninput; i++) {
        const W16Msg *m = &g_input[i];
        uint8_t e[20];
        uint32_t k;
        e[0] = (uint8_t)(m->hwnd & 0xFFu);
        e[1] = (uint8_t)(m->hwnd >> 8);
        e[2] = (uint8_t)(m->message & 0xFFu);
        e[3] = (uint8_t)(m->message >> 8);
        e[4] = (uint8_t)(m->wParam & 0xFFu);
        e[5] = (uint8_t)(m->wParam >> 8);
        for (k = 0u; k < 4u; k++) {
            e[6u + k] = (uint8_t)(m->lParam >> (8u * k));
            e[10u + k] = (uint8_t)(m->time >> (8u * k));
        }
        e[14] = (uint8_t)((uint16_t)m->x & 0xFFu);
        e[15] = (uint8_t)((uint16_t)m->x >> 8);
        e[16] = (uint8_t)((uint16_t)m->y & 0xFFu);
        e[17] = (uint8_t)((uint16_t)m->y >> 8);
        /* the character of a key down, or the hit-test code of routed mouse input */
        e[18] = (uint8_t)(m->mouse == W16_MOUSE_ROUTED ? (uint8_t)(uint16_t)m->hit : (m->xlat & 0xFFu));
        e[19] = (uint8_t)((m->xlat != 0u ? 0x80u : 0u) | (m->posted ? 0x01u : 0u) |
                          (m->mouse == W16_MOUSE_RAW ? 0x02u : 0u) |
                          (m->mouse == W16_MOUSE_ROUTED ? 0x04u : 0u) |
                          (m->mouse == W16_MOUSE_ROUTING ? 0x08u : 0u));
        for (k = 0u; k < 20u && pos < max; k++) {
            out[pos++] = e[k];
        }
    }
    return pos;
}
