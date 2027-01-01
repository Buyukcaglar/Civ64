/*
 * queue.h - the emulated message queue of the task (phase 2 skeleton; prompt 5.5 "Message queue
 * and modal loops", DESIGN.md 5).  Portable C.
 *
 * The game imports no PostMessage: its queue holds the window manager's posted messages (a menu's
 * WM_COMMAND, P4-3), input (fed by the back end, already converted
 * to Win16 messages for a window), the quit flag of PostQuitMessage, WM_PAINT (the window
 * manager's update regions, phase 4) and WM_TIMER (synthesized from the timers of clock.h).
 * Sent messages are delivered synchronously by the window manager (phase 4).
 *
 * Mouse input posted without a window (hwnd 0, phase 4 item P4-1) is raw input at a virtual-screen
 * position: its wParam is the MK_ state of the buttons and of Shift/Ctrl when it is posted, and
 * the window manager's routing hook gives it its window, message (client or non-client, single
 * or double click) and parameters when the queue first examines it (queue.c).
 */
#ifndef CIV_W16_QUEUE_H
#define CIV_W16_QUEUE_H

#include <stdint.h>

#include "vm.h"

/* Win16 message numbers used by the queue */
#define W16_WM_PAINT 0x000Fu
#define W16_WM_QUIT 0x0012u
#define W16_WM_KEYFIRST 0x0100u
#define W16_WM_KEYDOWN 0x0100u
#define W16_WM_KEYUP 0x0101u
#define W16_WM_CHAR 0x0102u
#define W16_WM_SYSKEYDOWN 0x0104u
#define W16_WM_SYSKEYUP 0x0105u
#define W16_WM_SYSCHAR 0x0106u
#define W16_WM_KEYLAST 0x0108u
#define W16_WM_TIMER 0x0113u
#define W16_WM_MOUSEMOVE 0x0200u
#define W16_WM_MOUSEFIRST 0x0200u
#define W16_WM_MOUSELAST 0x0209u
#define W16_WM_NCMOUSEMOVE 0x00A0u      /* non-client mouse messages: client number - 0x160 */
#define W16_WM_NCMOUSELAST 0x00A9u

#define W16_PM_REMOVE 0x0001u

/* return addresses of calls from w16 into core (DESIGN.md 3.4: 0xFFF0:kind; choice) */
#define W16_RA_WNDPROC 0xFFF00001u
#define W16_RA_DLGPROC 0xFFF00002u
#define W16_RA_TIMERPROC 0xFFF00003u
#define W16_RA_ENUMPROC 0xFFF00004u

#define W16_INPUT_MAX 120u      /* input queue entries (choice) */

/* W16Msg.mouse: a message as posted (keyboard, or mouse input posted for a window), raw mouse
 * input (hwnd 0, x/y on the screen, not yet routed), mouse input the routing hook has routed */
#define W16_MOUSE_PLAIN 0u
#define W16_MOUSE_RAW 1u
#define W16_MOUSE_ROUTED 2u
#define W16_MOUSE_ROUTING 3u    /* raw input while the routing hook runs (nested calls skip it;
                                   `hit` holds the routing call's nesting level meanwhile) */

/* a queued message (the 18-byte Win16 MSG's fields) */
typedef struct W16Msg {
    uint16_t hwnd;
    uint16_t message;
    uint16_t wParam;
    uint32_t lParam;
    uint32_t time;
    int16_t x, y;               /* pt, virtual-screen coordinates */
    uint16_t xlat;              /* key down: 0x8000 | the character TranslateMessage posts, else 0 */
    uint8_t posted;             /* 1: a posted message (kept ahead of the input), queue.c */
    uint8_t mouse;              /* W16_MOUSE_*: how a mouse message was targeted */
    int16_t hit;                /* W16_MOUSE_ROUTED: its hit-test code (WM_NCHITTEST) */
} W16Msg;

/* Empties the queue: input, quit flag, key states, cursor (0, 0).  The clock and the timers are
 * reset separately (w16_clock_reset). */
void w16_queue_reset(void);

/* Input from the back end, already converted (target window, Win16 wParam/lParam layouts).
 * Stamps time = GetTickCount's value and pt = the cursor position (for mouse messages `x`/`y`
 * are the new cursor position).  A mouse message with hwnd 0 is raw input at (x, y) on the
 * virtual screen: wParam and lParam are replaced by the posting-time MK_ state and the screen
 * position, and the routing hook routes it later.  A WM_MOUSEMOVE replaces a WM_MOUSEMOVE at the
 * end of the queue when both are raw input (the earlier one raw again, or already routed as a
 * client or non-client move: the replacement is routed afresh), or both are for the same window.  Returns 0,
 * or -1 when the input queue is full (the message is dropped). */
int w16_queue_post_input(uint16_t hwnd, uint16_t message, uint16_t wParam, uint32_t lParam,
                         int16_t x, int16_t y);

/* WM_KEYDOWN / WM_KEYUP posted while Alt is down (the posted VK_MENU key messages), or for VK_MENU
 * and VK_F10, are queued as WM_SYSKEYDOWN / WM_SYSKEYUP (queue.c, P4-3), unless Ctrl is down. */

/* A key press with its translation: as w16_queue_post_input for WM_KEYDOWN or WM_SYSKEYDOWN, plus
 * the character `ch` that TranslateMessage posts when the game translates this key down (queue.c;
 * the back end supplies the character in place of the keyboard driver's ToAscii).  Any other
 * message is posted without a translation. */
int w16_queue_post_key(uint16_t hwnd, uint16_t message, uint16_t wParam, uint32_t lParam,
                       uint8_t ch);

/* Window-manager hooks (phase 4): whether `hwnd` is `filter` or one of its descendants (Q7;
 * default: equality only), the next window with a non-empty update region that matches the
 * filter (default: none), and the window procedure call of DispatchMessage (default: none, so
 * dispatching a window message faults until phase 4).  NULL restores the default.  PeekMessage
 * applies its undispatched-WM_PAINT rule (queue.c, P47b) to the window the paint hook returns,
 * comparing the window manager's w16_wnd_validations count. */
void w16_queue_set_hooks(int (*match)(uint16_t filter, uint16_t hwnd),
                         int (*next_paint)(int any, uint16_t filter, uint16_t *hwnd),
                         int32_t (*call_wndproc)(const W16Msg *m));

/* Mouse hooks of the window manager (P4-1; NULL restores the default, under which raw mouse input
 * is returned with hwnd 0 and its screen coordinates).  `route` turns a raw message into a routed
 * one (window, message, wParam, lParam, hit) and returns 1, or returns 0 when no window of the
 * program receives it (the message is dropped); `taken` runs when a routed mouse message is
 * removed (WM_MOUSEACTIVATE, activation, WM_SETCURSOR) and returns 1 when the message is eaten. */
void w16_queue_set_mouse_hooks(int (*route)(W16Msg *m), int (*taken)(const W16Msg *m));

/* A message posted for a window by the window manager (the WM_COMMAND of a chosen menu item, P4-3):
 * queued ahead of the input after the messages posted before it.  Returns 0, or -1 when the queue
 * is full (the message is dropped). */
int w16_queue_post(uint16_t hwnd, uint16_t message, uint16_t wParam, uint32_t lParam);

uint32_t w16_queue_input_count(void);
/* the MK_ state of the posted input (MK_LBUTTON 1, MK_RBUTTON 2, MK_SHIFT 4, MK_CONTROL 8,
 * MK_MBUTTON 0x10): the buttons and keys down after the last posted input message (F15) */
uint8_t w16_queue_buttons(void);
uint8_t w16_queue_key(uint8_t vk);        /* emulated key state: 0x80 down, 0x01 toggled */
int w16_queue_quit_pending(void);
void w16_queue_cursor(int16_t *x, int16_t *y);

/* Serialized queue state (snapshots): returns the bytes written, at most `max`. */
#define W16_QUEUE_STATE_BYTES (16u + 256u + 20u * W16_INPUT_MAX)
uint32_t w16_queue_serialize(uint8_t *out, uint32_t max);

#endif /* CIV_W16_QUEUE_H */
