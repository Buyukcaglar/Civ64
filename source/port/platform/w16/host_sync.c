/*
 * host_sync.c - Win32 mode (phase 5, P5-2): host input into the emulated queue and the emulated
 * clock against the host clock (DESIGN.md 6 item 5 and 5 "Win32 back end").
 *
 * The harness and the unit tests leave w16_host_timing at W16_TIMING_NONE: then nothing here
 * runs, the back end is never asked for input or time, and the clock stays purely virtual.
 *
 * Rules (choice, DESIGN.md 6 item 5):
 * - Sync points are the polls: PeekMessage (every call, the emulated modal loops included),
 *   GetTickCount, GetKeyboardState and GetCursorPos.  Each one first moves the host's pending
 *   input into the emulated queue (host_poll_event), in arrival order, with one exception for
 *   PeekMessage (choice, FIDELITY F86): a PeekMessage restricted to a message range (the game's
 *   key and mouse pumps, 1098:02D1 and 1098:03E3, and its flush loops) takes host input when it
 *   starts; a PeekMessage without a range takes it only when it ends finding nothing, so that
 *   input arriving while it waits is first offered to the game's next call, as in the original
 *   under OTVDM, where every key pressed at the title menu reached MenuZ's key pump
 *   (IsKeyPending, 11E8:02FB) and none its IsDialogMessage (1220:0ADA).
 * - --timing host (default): at a sync point an emulated clock behind the host clock (time since
 *   w16_host_start) is advanced to it; timers fall due as the clock passes them.
 * - Waits: PeekMessage returning FALSE, and a GetTickCount spin (at most W16_SPIN_STEPS statement
 *   markers since the previous clock query).  At a wait an emulated clock ahead of the host clock
 *   sleeps until the host clock catches up (both timings).  Nothing else sleeps: poll costs
 *   charged during CPU-bound work (world generation, AI turns) never slow it down (user
 *   direction 2026-10-09, STATUS.md).  At a sync point that is not a wait, an emulated clock
 *   ahead of the host clock moves the host origin instead, so that time is never slept off at
 *   the next wait (each wait sleeps only what that wait charged; review P5MT-11).
 * - --timing classic: as host, but the emulated clock is never moved forward to the host clock.
 * Key messages carry Win16 lParam layouts: repeat count 1, scan code (bits 16..23), extended
 * bit 24, previous key state bit 30 (from the keys this bridge has posted), transition bit 31 for
 * key up.  Keys and characters are posted without a window (hwnd 0): the queue gives them to the
 * focus window when they are read (queue.c; review P5MT-1).  While the emulated NumLock toggle is
 * set (WinMain forces it on, 1008:02E0) and neither Shift, Ctrl nor Alt is down, a keypad key
 * (scan 47..53 without the extended bit, '-' and '+' excepted) is VK_NUMPAD0..9 or VK_DECIMAL
 * with its digit or '.' character, whatever the host NumLock state (prompt 5.5 "Input"); with a
 * modifier the host's key passes unchanged (choice; review P5MT-3).  A key up takes the key the
 * same scan code's key down was posted as (review P5MT-4).  Mouse input is posted raw (hwnd 0,
 * virtual-screen position) for the window manager's routing.  HOST_EV_QUIT (the host window's
 * close box) posts WM_SYSCOMMAND SC_CLOSE to the active window, as Alt+F4 on it would (choice).
 * Input the emulated queue cannot take (full) is dropped, counted and logged once (P5MT-9).
 * Extension D3 (ext-d1-draft-A.md 10.1, 12.4): the host events come from the presentation's arrival
 * stage (present/arrive.c, stamped with HostEvent.frame); under CIV_OBSERVER each one goes through
 * the filter stage (present/input.c, inside the observer's guard) just before posting, and once per
 * input-taking sync area C's released translations follow (I4); nothing in the presentation posts
 * (O4).  W16_TIMING_SCRIPT (the harness's 7.8 mode) takes input the same way and skips the clock.
 * Extension FCE (docs/ext-FCE-record.md): a character the filter marked PI_CHAR_TO_DIALOG (input.h; the DOS
 * profile's Escape on some of the core's dialogs) is posted with the dialog named in its x as the window
 * (w16_dlg_post_char), not to the focus; refused, it is dropped.
 */
#include <string.h>

#include "clock.h"
#include "host.h"
#include "input.h"
#include "slots.h"
#include "queue.h"
#include "vm.h"
#include "w16_int.h"
#include "w16_obs.h"

/* Win16 message and command numbers (windows.h 3.1) */
#define HS_WM_LBUTTONDOWN 0x0201u
#define HS_WM_LBUTTONUP 0x0202u
#define HS_WM_RBUTTONDOWN 0x0204u
#define HS_WM_RBUTTONUP 0x0205u
#define HS_WM_SYSCOMMAND 0x0112u
#define HS_SC_CLOSE 0xF060u

int w16_host_timing;                 /* W16_TIMING_* */
static uint64_t g_origin;            /* host_now_us() when the emulated clock read 0 */
static uint64_t g_query_steps;       /* vm_steps at the previous clock query */
static uint8_t g_down[256];          /* keys down in the posted input (previous key state) */
static uint16_t g_vk_of[0x200];      /* by scan code (+0x100 extended): 1 + the posted key down */
static uint32_t g_dropped;           /* input the emulated queue could not take */
#if CIV_OBSERVER
void (*w16_host_input_sync_fn)(uint32_t n);
void (*w16_host_post_fn)(uint16_t msg, uint16_t wparam, uint32_t lparam, int16_t x, int16_t y,
                         uint8_t ch);
static uint32_t g_input_syncs;       /* input-taking syncs (w16-private, never core-visible) */
static uint64_t g_slept_us;          /* MODERN-18: host time slept off in the waits (never core-visible) */
#endif

void w16_host_start(int timing)
{
    w16_host_timing = timing;
    g_origin = host_now_us() - w16_clock_us();
    g_query_steps = vm_steps;
    memset(g_down, 0, sizeof g_down);
    memset(g_vk_of, 0, sizeof g_vk_of);
    g_dropped = 0u;
#if CIV_OBSERVER
    g_input_syncs = 0u;
#endif
}

uint32_t w16_host_dropped(void)
{
    return g_dropped;
}

#if CIV_OBSERVER
uint32_t w16_host_input_syncs(void)
{
    return g_input_syncs;
}

/* MODERN-18: the presentation's budget reads whether the core had time to spare (present.c budget_after) */
uint64_t w16q_host_slept_us(void)
{
    return g_slept_us;
}
#endif

/* a post's result (0, or -1: the queue is full); a posted message also goes to the core-input log's
 * hook (the 7.8 mode) */
static void posted(int r, uint16_t msg, uint16_t wparam, uint32_t lparam, int16_t x, int16_t y,
                   uint8_t ch)
{
    if (r < 0 && g_dropped++ == 0u) {
        host_log("host input dropped: the emulated input queue is full");
    }
#if CIV_OBSERVER
    if (r >= 0 && w16_host_post_fn != NULL) {
        w16_host_post_fn(msg, wparam, lparam, x, y, ch);
    }
#else
    (void)msg;
    (void)wparam;
    (void)lparam;
    (void)x;
    (void)y;
    (void)ch;
#endif
}

/* the keypad under the emulated NumLock: scan 0x47..0x53 -> digit (or 10 for '.'), -1 none */
static int keypad(const HostEvent *ev)
{
    static const int8_t digit[13] = {7, 8, 9, -1, 4, 5, 6, -1, 1, 2, 3, 0, 10};
    uint16_t s = ev->scan;
    if ((s & 0x100u) != 0u || s < 0x47u || s > 0x53u || (w16_queue_key(0x90u) & 1u) == 0u ||
        g_down[0x10] || g_down[0x11] || g_down[0x12]) {
        return -1;
    }
    return digit[s - 0x47u];
}

static uint32_t key_lparam(const HostEvent *ev, int up)
{
    uint32_t l = 1u | ((uint32_t)(ev->scan & 0xFFu) << 16);
    if ((ev->scan & 0x100u) != 0u) {
        l |= 1u << 24;
    }
    if (up || g_down[ev->vk & 0xFFu]) {
        l |= 1u << 30;
    }
    if (up) {
        l |= 1u << 31;
    }
    return l;
}

static void post_event(const HostEvent *ev0)
{
    HostEvent k = *ev0;
    const HostEvent *ev = &k;
    uint16_t s = (uint16_t)(k.scan & 0x1FFu);
    if (k.type == HOST_EV_KEYDOWN) {
        int d = keypad(&k);
        if (d >= 0) {
            k.vk = (uint16_t)(d == 10 ? 0x6Eu : 0x60u + (unsigned)d);
            k.ch = (uint16_t)(0x8000u | (d == 10 ? '.' : '0' + d));
        }
        if (s != 0u) {
            g_vk_of[s] = (uint16_t)(1u + (k.vk & 0xFFu));
        }
    } else if (k.type == HOST_EV_KEYUP && s != 0u && g_vk_of[s] != 0u) {
        k.vk = (uint16_t)(g_vk_of[s] - 1u);
        g_vk_of[s] = 0u;
    }
    switch (ev->type) {
    case HOST_EV_KEYDOWN: {
        uint32_t l = key_lparam(ev, 0);
        if ((ev->ch & 0x8000u) != 0u && (ev->ch & 0xFFu) != 0u) {
            posted(w16_queue_post_key(0u, W16_WM_KEYDOWN, ev->vk, l, (uint8_t)(ev->ch & 0xFFu)),
                   W16_WM_KEYDOWN, ev->vk, l, 0, 0, (uint8_t)(ev->ch & 0xFFu));
        } else {
            posted(w16_queue_post_input(0u, W16_WM_KEYDOWN, ev->vk, l, 0, 0), W16_WM_KEYDOWN, ev->vk,
                   l, 0, 0, 0u);
        }
        g_down[ev->vk & 0xFFu] = 1u;
        break;
    }
    case HOST_EV_KEYUP: {
        uint32_t l = key_lparam(ev, 1);
        posted(w16_queue_post_input(0u, W16_WM_KEYUP, ev->vk, l, 0, 0), W16_WM_KEYUP, ev->vk, l, 0,
               0, 0u);
        g_down[ev->vk & 0xFFu] = 0u;
        break;
    }
    case HOST_EV_CHAR: {
        uint32_t l = 1u | ((uint32_t)(ev->scan & 0xFFu) << 16);
        /* extension FCE (begin): the DOS adapter's character for one dialog (input.h PI_CHAR_TO_DIALOG; the
         * window in x), posted with that window or not at all (w16_dlg_post_char's refusal) */
        if (ev->buttons == PI_CHAR_TO_DIALOG) {
            int r = w16_dlg_post_char((uint16_t)ev->x, (uint16_t)(ev->ch & 0xFFu), l);
            if (r <= 0) {
                posted(r, W16_WM_CHAR, (uint16_t)(ev->ch & 0xFFu), l, 0, 0, 0u);
            }
            break;
        }
        /* extension FCE (end) */
        posted(w16_queue_post_input(0u, W16_WM_CHAR, (uint16_t)(ev->ch & 0xFFu), l, 0, 0),
               W16_WM_CHAR, (uint16_t)(ev->ch & 0xFFu), l, 0, 0, 0u);
        break;
    }
    case HOST_EV_MOUSEMOVE:
    case HOST_EV_LBUTTONDOWN:
    case HOST_EV_LBUTTONUP:
    case HOST_EV_RBUTTONDOWN:
    case HOST_EV_RBUTTONUP: {
        uint16_t m = ev->type == HOST_EV_MOUSEMOVE     ? (uint16_t)W16_WM_MOUSEMOVE
                     : ev->type == HOST_EV_LBUTTONDOWN ? (uint16_t)HS_WM_LBUTTONDOWN
                     : ev->type == HOST_EV_LBUTTONUP   ? (uint16_t)HS_WM_LBUTTONUP
                     : ev->type == HOST_EV_RBUTTONDOWN ? (uint16_t)HS_WM_RBUTTONDOWN
                                                       : (uint16_t)HS_WM_RBUTTONUP;
        posted(w16_queue_post_input(0u, m, ev->buttons, 0u, ev->x, ev->y), m, ev->buttons, 0u,
               ev->x, ev->y, 0u);
        break;
    }
    case HOST_EV_QUIT: {
        uint16_t to = w16_wnd_active();
        if (to != 0u) {
            posted(w16_queue_post(to, HS_WM_SYSCOMMAND, HS_SC_CLOSE, 0u), HS_WM_SYSCOMMAND,
                   HS_SC_CLOSE, 0u, 0, 0, 0u);
        }
        break;
    }
    default:
        break;
    }
}

/* ---- KEYPAD-NAV (begin): the keypad's navigation keys in the menus, lists and menu boxes (input.h pi_keypad_nav) ---
 * A player's report: the keypad moved the units on the map but not the highlight of the setup lists, of Diplomacy's
 * choices and of the other popups; a keypad Enter after a keypad arrow that did nothing then confirmed the wrong
 * choice.  Cause: every graphics set's own menu code and the emulated Windows controls read the dedicated keys'
 * virtual keys (VK_PRIOR..VK_DOWN), and the keypad arrives as VK_NUMPAD1..9 with a digit's character (a Mac always;
 * Windows with Num Lock on).  The DOS game cleared Num Lock at its start (R:01A8:0033), so there the keypad was the
 * arrow keys everywhere; the Windows game sets it (1008:02E0), and its own menu box (MenuZ, 1220:1289) takes the
 * digits 8 and 2.
 * So a keypad navigation key is given as the dedicated key (pi_keypad_nav) before the filter stage, while one of
 * these takes the keys (pad_wanted; decided at the key's press):
 *   - the emulated menu loop (the menu bar and its pull-down menus; w16_sys_loop_active);
 *   - a message box ("#MsgBox": the arrows move between its buttons);
 *   - a dialog of the game that shows a list box ("LISTBOX": production, Find City, the Civilopedia's lists);
 *   - in a graphics set other than the Windows one (the key's frame is not PI_FRAME_WINDOWS: that set draws its own
 *     menu and its filter reads the arrows): a dialog of the game that shows a menu box (MenuZ's items, class
 *     "RanDoMRadio": the title menu, the setup lists, Diplomacy's choices, the advisers' and the city screen's
 *     popups) or Customize World's options ("Region").
 * Not then, the key as the host gave it:
 *   - a text field has the keyboard focus ("EDIT": the leader's, a city's or a file's name; the digits are typed);
 *   - Shift, Ctrl or Alt is down (as keypad() above);
 *   - the map (the game's "CIV" window and its panels) takes the keys: unit movement is as before;
 *   - the Windows graphics' own menu boxes and Customize World: the game reads the keypad's 8 and 2 itself there, as
 *     the original did (MenuZ 1220:1289 moves on the characters '8' and '2'; the game's key pump gives the dedicated
 *     arrows as those digits, ProcessKeyboardMessage 1098:02FA through TranslateNavKeyToDigit 1208:0000, while
 *     MenuZ's own WM_KEYDOWN path discards that digit, findings.md V20), and Customize World has no keys but Enter
 *     and Escape;
 *   - every other window of the game (the city screen, whose digits 1..9 are the specialists; the palace and the
 *     Intelligence report, whose digits choose; the screens a key ends): a digit would be lost there.
 * A deliberate difference from the Windows game in the list boxes, the message boxes and the menu loop, where it
 * gave the keypad's digit (a character for them, not a movement).  No game state is read or changed here. */
static int pad_class_shown(uint16_t hwnd, int own, int depth)
{
    uint16_t c;
    for (c = w16_wnd_first_child(hwnd); c != 0u; c = w16_wnd_next(c)) {
        if (!w16_wnd_visible(c)) {
            continue;
        }
        if (w16_wnd_class_is(c, "LISTBOX") ||
            (own && (w16_wnd_class_is(c, "RanDoMRadio") || w16_wnd_class_is(c, "Region")))) {
            return 1;
        }
        if (depth > 0 && pad_class_shown(c, own, depth - 1)) {
            return 1;
        }
    }
    return 0;
}

static int pad_wanted(const HostEvent *ev)
{
    uint16_t f;
    uint16_t a;
    if (g_down[0x10] || g_down[0x11] || g_down[0x12]) {
        return 0;
    }
    if (w16_sys_loop_active()) {
        return 1;
    }
    f = w16_wnd_focus();
    if (f != 0u && w16_wnd_class_is(f, "EDIT")) {
        return 0;
    }
    a = w16_wnd_active();
    if (a == 0u || w16_wnd_class_is(a, "CIV") || w16_wnd_class_is(a, "WdwSmMap") || w16_wnd_class_is(a, "WdwStatus")) {
        return 0;
    }
    return w16_wnd_class_is(a, "#MsgBox") || pad_class_shown(a, ev->frame != (uint8_t)PI_FRAME_WINDOWS, 2);
}
/* ---- KEYPAD-NAV (end) ------------------------------------------------------------------------------------- */

/* The host's pending input into the emulated queue, in arrival order.  Under CIV_OBSERVER each event
 * goes through the filter stage first, inside the observer's guard (a guard that cannot be entered,
 * which no caller allows, posts the event unchanged); then area C's released translations follow
 * once per input-taking sync, after that sync's own events (draft A 10.1, I4). */
static void take_input(void)
{
    HostEvent ev;
#if CIV_OBSERVER
    HostEvent out[PI_MAX_OUT];
    int n;
    int i;
    g_input_syncs++;
    if (w16_host_input_sync_fn != NULL) {
        w16_host_input_sync_fn(g_input_syncs);   /* the 7.8 mode's `sync <n>` lines (12.4) */
    }
    /* Physical releases already observed by a synchronous native chooser
     * precede later host arrivals. Keep ordinary deferred actions below the
     * poll loop, as before; only the borrowed slot releases drain here. */
    for (;;) {
        do {
            n = 0;
            if (W16_OBS_GUARD_BEGIN(W16_OBS_IN_OTHER, W16_OBS_OTHER_INPUT)) {
                n = present_slots_release(out, PI_MAX_OUT);
                W16_OBS_GUARD_END();
            }
            for (i = 0; i < n; i++) post_event(&out[i]);
        } while (n > 0);
        if (!host_poll_event(&ev)) break;
        (void)pi_keypad_nav(&ev, ev.type == HOST_EV_KEYDOWN && pad_wanted(&ev));   /* KEYPAD-NAV */
        n = 1;
        out[0] = ev;
        if (W16_OBS_GUARD_BEGIN(W16_OBS_IN_OTHER, W16_OBS_OTHER_INPUT)) {
            n = present_input_filter(&ev, out, PI_MAX_OUT);
            W16_OBS_GUARD_END();
        }
        for (i = 0; i < n; i++) {
            post_event(&out[i]);
        }
    }
    n = 0;
    if (W16_OBS_GUARD_BEGIN(W16_OBS_IN_OTHER, W16_OBS_OTHER_INPUT)) {
        n = present_input_release(out, PI_MAX_OUT);
        W16_OBS_GUARD_END();
    }
    for (i = 0; i < n; i++) {
        post_event(&out[i]);
    }
#else
    while (host_poll_event(&ev)) {
        (void)pi_keypad_nav(&ev, ev.type == HOST_EV_KEYDOWN && pad_wanted(&ev));   /* KEYPAD-NAV */
        post_event(&ev);
    }
#endif
}

void w16_host_sync(int kind)
{
    uint64_t real;
    uint64_t v;
    if (w16_host_timing == W16_TIMING_NONE) {
        return;
    }
    if ((kind & W16_SYNC_NO_INPUT) == 0) {
        take_input();
    }
#if CIV_OBSERVER
    if (w16_host_timing == W16_TIMING_SCRIPT) {
        return;                                /* 7.8: no host time, no sleep (draft A 12.4) */
    }
#endif
    kind &= ~W16_SYNC_NO_INPUT;
    if (kind == W16_SYNC_CLOCK) {
        kind = (vm_steps - g_query_steps <= W16_SPIN_STEPS) ? W16_SYNC_WAIT : W16_SYNC_POLL;
        g_query_steps = vm_steps;
    }
    real = host_now_us() - g_origin;
    v = w16_clock_us();
    if (kind != W16_SYNC_WAIT && v > real) {
        g_origin -= v - real;                  /* poll costs of CPU-bound work: never slept off */
        real = v;
    }
    if (w16_host_timing == W16_TIMING_HOST && real > v) {
        w16_clock_advance(real - v);
        v = real;
    }
    if (kind == W16_SYNC_WAIT && v > real) {
#if CIV_OBSERVER
        g_slept_us += v - real;              /* MODERN-18 */
#endif
        host_sleep_until_us(g_origin + v);
    }
}
