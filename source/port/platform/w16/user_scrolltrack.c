/*
 * user_scrolltrack.c - tracking of the standard scroll bars of the Win16 emulation (phase 4, P4-4;
 * portable C): DefWindowProc's response to a click on a window's WS_VSCROLL / WS_HSCROLL bar, the
 * modal loop that follows the mouse while the button is down, and its WM_VSCROLL / WM_HSCROLL
 * messages.  The bars are drawn by user_wnd.c (P4-2), which also draws the pressed arrow and the
 * dragged thumb that this loop asks for.
 *
 * Recorded rules (platform facts (inferred) from the Windows 3.1 SDK's description of scroll bars
 * and WM_VSCROLL / WM_HSCROLL; the timing, the pixels and the points marked "choice" are choices,
 * FIDELITY F77):
 *  - Entry: DefWindowProc's WM_NCLBUTTONDOWN on HTVSCROLL / HTHSCROLL sends WM_SYSCOMMAND(SC_VSCROLL
 *    | HTVSCROLL / SC_HSCROLL | HTHSCROLL, the screen point) (choice of the low bits); WM_SYSCOMMAND
 *    SC_VSCROLL / SC_HSCROLL runs the loop inside the call.  The part under the point decides the
 *    mode: an arrow SB_LINEUP / SB_LINEDOWN (left / right for the horizontal bar), the track before
 *    or after the thumb SB_PAGEUP / SB_PAGEDOWN, the thumb a drag.  A point on no part does nothing.
 *  - The window is the capture during the loop (released at the end).  The loop reads every message
 *    with PeekMessage(PM_REMOVE) (one API step per iteration, as the menu loop); mouse messages are
 *    the bar's, any other message goes to TranslateMessage and DispatchMessage (choice: keys are
 *    not eaten); WM_QUIT ends the loop and is posted again; the loop ends when the window goes.
 *    It also ends, as at a release at the last point, when the window is no longer the capture or
 *    when no message is waiting and the posted input's left button is up (its release was removed
 *    by another PeekMessage, e.g. the game's FlushInputEvents) (F15, choice).  It does not start
 *    while another system modal loop runs (user_menutrack.c).
 *  - Arrows and the track: the code is sent at once (wParam the code, lParam 0: LOWORD unused,
 *    HIWORD 0 for a standard bar), then again after SCROLL_FIRST_MS and every SCROLL_REPEAT_MS
 *    measured with the tick count (GetTickCount's 54.925 ms steps: the first repeat 7 or 8 ticks
 *    after the click, then every 2 ticks) while the button stays down and the pointer stays on the arrow (for the track:
 *    on the same side of the thumb's current position, read again each time).  The pressed arrow is
 *    drawn sunken while the pointer is on it.
 *  - The thumb: it follows the pointer along the track (the grab offset kept, clamped to the track);
 *    the position is min + ((offset * (max - min)) + (track - 16) / 2) / (track - 16) (rounded,
 *    choice); each change sends SB_THUMBTRACK with the position in LOWORD(lParam), and the release
 *    SB_THUMBPOSITION with the last position.  The thumb is drawn where it is dragged (also while
 *    SB_THUMBPOSITION is sent, F15) and at the bar's own position after it, which changes only when
 *    the program calls SetScrollPos.  The range is the one read when the drag started (choice).  A
 *    held part of the track is not drawn pressed (choice).
 *  - The release sends SB_ENDSCROLL (8) last.
 */
#include <string.h>

#include "clock.h"
#include "queue.h"
#include "vm.h"
#include "w16_api.h"
#include "w16_int.h"

#define WM_KEYDOWN 0x0100u
#define WM_SYSKEYDOWN 0x0104u
#define WM_HSCROLL 0x0114u
#define WM_VSCROLL 0x0115u
#define WM_MOUSEMOVE 0x0200u
#define WM_LBUTTONUP 0x0202u

#define SB_LINEUP 0u
#define SB_LINEDOWN 1u
#define SB_PAGEUP 2u
#define SB_PAGEDOWN 3u
#define SB_THUMBPOSITION 4u
#define SB_THUMBTRACK 5u
#define SB_ENDSCROLL 8u

#define SCROLL_FIRST_MS 400u      /* choice, FIDELITY F77 */
#define SCROLL_REPEAT_MS 100u

#define THUMB 16                  /* the thumb's length (user_wnd.c) */

enum { PART_NONE = 0, PART_A1, PART_A2, PART_PAGE1, PART_PAGE2, PART_THUMB };

static int in_rect(const W16Rect *r, int x, int y)
{
    return x >= r->l && x < r->r && y >= r->t && y < r->b;
}

static int part_at(const W16ScrollParts *p, int x, int y)
{
    int c;
    if (in_rect(&p->a1, x, y)) {
        return PART_A1;
    }
    if (in_rect(&p->a2, x, y)) {
        return PART_A2;
    }
    if (!in_rect(&p->track, x, y)) {
        return PART_NONE;
    }
    if (in_rect(&p->thumb, x, y)) {
        return PART_THUMB;
    }
    c = p->vert ? y : x;
    return c < (p->vert ? p->thumb.t : p->thumb.l) ? PART_PAGE1 : PART_PAGE2;
}

static void send_scroll(uint16_t hwnd, int fnBar, uint16_t code, int16_t pos)
{
    (void)w16_send(hwnd, fnBar == 1 ? WM_VSCROLL : WM_HSCROLL, code, (uint32_t)(uint16_t)pos);
}

/* the position for a thumb `at` pixels into the track */
static int16_t thumb_pos(const W16ScrollParts *p, int at)
{
    int len = p->vert ? p->track.b - p->track.t : p->track.r - p->track.l;
    int32_t range = (int32_t)p->max - p->min;
    if (len <= THUMB || range <= 0) {
        return p->min;
    }
    return (int16_t)(p->min + ((int64_t)at * range + (len - THUMB) / 2) / (len - THUMB));
}

void w16_scroll_track(uint16_t hwnd, int fnBar, uint32_t lParam)
{
    W16ScrollParts p;
    int x = (int16_t)(lParam & 0xFFFFu);
    int y = (int16_t)(lParam >> 16);
    int part;
    int pressed = 0;
    int grab = 0;
    int at = 0;
    int len;
    int16_t pos = 0;
    uint16_t code = 0u;
    uint32_t next = 0u;
    int done = 0;
    uint32_t mark;
    vptr_t msg;
    if (!w16_wnd_scroll_bar(hwnd, fnBar, &p)) {
        return;
    }
    part = part_at(&p, x, y);
    if (part == PART_NONE || !w16_sys_loop_begin()) {
        return;
    }
    len = p.vert ? p.track.b - p.track.t : p.track.r - p.track.l;
    (void)w16_SetCapture(hwnd);
    if (part == PART_THUMB) {
        grab = (p.vert ? y - p.thumb.t : x - p.thumb.l);
        at = (p.vert ? p.thumb.t - p.track.t : p.thumb.l - p.track.l);
        pos = p.pos;
        w16_wnd_scroll_show(hwnd, fnBar, 0, at);
    } else {
        code = part == PART_A1 ? SB_LINEUP : part == PART_A2 ? SB_LINEDOWN :
               part == PART_PAGE1 ? SB_PAGEUP : SB_PAGEDOWN;
        if (part == PART_A1 || part == PART_A2) {
            pressed = part == PART_A1 ? 1 : 2;
            w16_wnd_scroll_show(hwnd, fnBar, pressed, -1);
        }
        send_scroll(hwnd, fnBar, code, 0);
        next = w16_clock_tick_count() + SCROLL_FIRST_MS;
    }
    mark = w16_scratch_mark();
    msg = w16_scratch_alloc(18u);
    while (!done && msg != 0u && w16_wnd_is_window(hwnd)) {
        uint16_t m;
        VM_API_STEP();
        if (!w16_PeekMessage(msg, 0u, 0u, 0u, W16_PM_REMOVE)) {
            if (w16_wnd_track_lost(hwnd, 1)) {
                done = 1;                     /* the release was taken elsewhere (rule above) */
            }
        } else {
            m = mem_rd16(fp_add(msg, 2u));
            if (m >= W16_WM_NCMOUSEMOVE && m <= W16_WM_NCMOUSELAST) {
                m = (uint16_t)(m + 0x160u);
            }
            if (m == W16_WM_QUIT) {
                w16_PostQuitMessage((int16_t)mem_rd16(fp_add(msg, 4u)));
                done = 1;
            } else if (m >= W16_WM_MOUSEFIRST && m <= W16_WM_MOUSELAST) {
                x = (int16_t)mem_rd16(fp_add(msg, 14u));
                y = (int16_t)mem_rd16(fp_add(msg, 16u));
                if (m == WM_LBUTTONUP) {
                    done = 1;
                } else if (m == WM_MOUSEMOVE && part == PART_THUMB) {
                    int16_t np;
                    at = (p.vert ? y - p.track.t : x - p.track.l) - grab;
                    if (at > len - THUMB) {
                        at = len - THUMB;
                    }
                    if (at < 0) {
                        at = 0;
                    }
                    w16_wnd_scroll_show(hwnd, fnBar, 0, at);
                    np = thumb_pos(&p, at);
                    if (np != pos) {
                        pos = np;
                        send_scroll(hwnd, fnBar, SB_THUMBTRACK, pos);
                    }
                } else if (m == WM_MOUSEMOVE && pressed != 0) {
                    int on = in_rect(pressed == 1 ? &p.a1 : &p.a2, x, y);
                    w16_wnd_scroll_show(hwnd, fnBar, on ? pressed : 0, -1);
                }
            } else {
                if (m == WM_KEYDOWN || m == WM_SYSKEYDOWN) {
                    (void)w16_TranslateMessage(msg);
                }
                (void)w16_DispatchMessage(msg);
            }
            if (!done && w16_wnd_is_window(hwnd) && w16_wnd_track_lost(hwnd, 0)) {
                done = 1;                     /* the capture is lost (rule above) */
            }
        }
        /* auto-repeat (rule above) */
        if (!done && part != PART_THUMB && w16_wnd_is_window(hwnd) &&
            (int32_t)(w16_clock_tick_count() - next) >= 0) {
            W16ScrollParts now;
            int still = 0;
            if (w16_wnd_scroll_bar(hwnd, fnBar, &now)) {
                still = part_at(&now, x, y) == part;
            }
            if (still) {
                send_scroll(hwnd, fnBar, code, 0);
            }
            next = w16_clock_tick_count() + SCROLL_REPEAT_MS;
        }
    }
    w16_scratch_release(mark);
    if (w16_wnd_is_window(hwnd) && part == PART_THUMB) {
        send_scroll(hwnd, fnBar, SB_THUMBPOSITION, pos);  /* drawn where dragged meanwhile */
    }
    if (w16_wnd_is_window(hwnd)) {
        w16_wnd_scroll_show(hwnd, fnBar, 0, -1);
        send_scroll(hwnd, fnBar, SB_ENDSCROLL, 0);
    } else {
        w16_wnd_scroll_show(0u, fnBar, 0, -1);
    }
    if (w16_wnd_capture() == hwnd) {
        w16_ReleaseCapture();
    }
    w16_sys_loop_end();
}
