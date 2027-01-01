/*
 * user_syscmd.c - system commands of the Win16 emulation (phase 4, P4-5; portable C):
 * DefWindowProc's WM_SYSCOMMAND for SC_CLOSE, SC_MINIMIZE, SC_MAXIMIZE, SC_RESTORE, SC_MOVE and
 * SC_SIZE, the tracking of the minimize/maximize boxes, and the move/size loop with its outline.
 * The window states (minimized, maximized) and their drawing are user_wnd.c's (ShowWindow); the
 * system menu is user_menutrack.c's.
 *
 * Recorded rules (platform facts (inferred) from the Windows 3.1 SDK's description of
 * WM_SYSCOMMAND, WM_NCLBUTTONDOWN and the window states, not verified here; the outline's pixels,
 * the key steps and the points marked "choice" are choices, FIDELITY F78):
 *  - WM_SYSCOMMAND (wParam & 0xFFF0): SC_CLOSE sends WM_CLOSE; SC_MINIMIZE is ShowWindow(SW_MINIMIZE),
 *    SC_MAXIMIZE ShowWindow(SW_SHOWMAXIMIZED), SC_RESTORE ShowWindow(SW_RESTORE); SC_MOVE and SC_SIZE
 *    run the move/size loop inside the call.  SC_NEXTWINDOW, SC_PREVWINDOW, SC_TASKLIST and
 *    SC_ARRANGE do nothing (choice: there are no other applications or task list).
 *  - Box tracking (DefWindowProc's WM_NCLBUTTONDOWN on HTREDUCE / HTZOOM of a top-level window):
 *    the window is the capture while the left button is down; the box is drawn pressed while the
 *    pointer is on it; releasing the button on it sends WM_SYSCOMMAND(SC_MINIMIZE, or SC_RESTORE
 *    for a maximized window's maximize box, else SC_MAXIMIZE, the screen point of the release).
 *  - The move/size loop (top-level windows only, choice): SC_MOVE of a maximized window and SC_SIZE
 *    of a window without WS_THICKFRAME or that is minimized or maximized do nothing.  The low four
 *    bits of wParam give the mode: 0 the keyboard (the system menu), for SC_MOVE HTCAPTION (2) the
 *    mouse, for SC_SIZE 1..8 the mouse on the left, right, top, top-left, top-right, bottom,
 *    bottom-left or bottom-right border.  The window is the capture.  An outline of the window
 *    rectangle (SM_CXFRAME pixels wide, every other pixel inverted: index XOR 0xFF where x + y is
 *    even; choice) follows the pointer: moving offsets the rectangle, sizing moves the dragged
 *    edges with the width and height kept within the tracking sizes of WM_GETMINMAXINFO (sent once
 *    when the loop starts).  The mouse moves it from the point in lParam; the left button's
 *    release ends the loop.  The arrow keys move it by 8 pixels (choice); in keyboard SC_SIZE the
 *    first arrow chooses the edge it moves (Left: left, Right: right, Up: top, Down: bottom) and an
 *    arrow of the other direction then adds that edge (choice).  Return ends the loop, Escape
 *    cancels it; in keyboard mode a left-button press ends it and mouse moves are ignored
 *    (choice).  Other keys are taken without effect.  The loop reads every message with
 *    PeekMessage(PM_REMOVE) (one API step per iteration, as the menu loop); other messages are
 *    dispatched with the outline removed meanwhile; WM_QUIT is posted again and cancels the loop.
 *    At the end the outline is removed and, when the rectangle changed, MoveWindow(TRUE) applies
 *    it (WM_SIZE, WM_MOVE).
 */
#include <string.h>

#include "host.h"
#include "queue.h"
#include "vm.h"
#include "w16_api.h"
#include "w16_int.h"
#include "w16_obs.h"

#define WM_CLOSE 0x0010u
#define WM_KEYDOWN 0x0100u
#define WM_SYSKEYDOWN 0x0104u
#define WM_SYSCOMMAND 0x0112u
#define WM_MOUSEMOVE 0x0200u
#define WM_LBUTTONDOWN 0x0201u
#define WM_LBUTTONUP 0x0202u
#define WM_LBUTTONDBLCLK 0x0203u

#define SC_SIZE 0xF000u
#define SC_MOVE 0xF010u
#define SC_MINIMIZE 0xF020u
#define SC_MAXIMIZE 0xF030u
#define SC_CLOSE 0xF060u
#define SC_RESTORE 0xF120u

#define SW_SHOWMAXIMIZED 3
#define SW_MINIMIZE 6
#define SW_RESTORE 9

#define WS_CHILD 0x40000000u
#define WS_MINIMIZE 0x20000000u
#define WS_MAXIMIZE 0x01000000u
#define WS_THICKFRAME 0x00040000u

#define VK_RETURN 0x0Du
#define VK_ESCAPE 0x1Bu
#define VK_LEFT 0x25u
#define VK_UP 0x26u
#define VK_RIGHT 0x27u
#define VK_DOWN 0x28u

#define HTCAPTION 2u
#define KEY_STEP 8                /* choice, FIDELITY F78 */
#define OUTLINE 3                 /* SM_CXFRAME */

/* edges moved by the loop */
#define E_LEFT 1
#define E_RIGHT 2
#define E_TOP 4
#define E_BOTTOM 8
#define E_ALL 15

static int in_rect(const W16Rect *r, int x, int y)
{
    return x >= r->l && x < r->r && y >= r->t && y < r->b;
}

/* the band the screen shows now (extension M, ext-d1-draft-D.md 17 A-3a): every outline() call XORs
 * the same band on or off, so a toggle per call tracks it; read by w16q_sys_track only */
static W16Rect g_outline;
static int g_outline_on;

#if CIV_OBSERVER
int w16_sys_track_info(W16Rect *band_outer, int *width)
{
    if (!g_outline_on) {
        return 0;
    }
    *band_outer = g_outline;
    *width = OUTLINE;
    return 1;
}
#endif

/* invert every other pixel of the band between r and r shrunk by OUTLINE (rule above) */
static void outline(const W16Rect *r)
{
    uint8_t *scr = w16_screen();
    W16Rect screen = { 0, 0, W16_SCREEN_W, W16_SCREEN_H };
    W16Rect dirty;
    int y;
    g_outline = *r;
    g_outline_on = !g_outline_on;
    for (y = r->t; y < r->b; y++) {
        int x;
        int band = y < r->t + OUTLINE || y >= r->b - OUTLINE;
        if (y < 0 || y >= W16_SCREEN_H) {
            continue;
        }
        for (x = r->l; x < r->r; x++) {
            if (!band && x >= r->l + OUTLINE && x < r->r - OUTLINE) {
                x = r->r - OUTLINE - 1;           /* skip the inside */
                continue;
            }
            if (x >= 0 && x < W16_SCREEN_W && ((x + y) & 1) == 0) {
                scr[y * W16_SCREEN_W + x] ^= 0xFFu;
            }
        }
    }
    if (w16_rect_intersect(&dirty, r, &screen)) {
        w16_screen_dirty(&dirty);
#if CIV_OBSERVER
        {
            ObsDraw o;                        /* the move/size outline (inverted band) */
            w16_obs_draw_init(&o, OBS_OP_NC_PAINT, 0u, NULL, &dirty);
            o.rect = *r;
            W16_OBS_DRAW(&o);
        }
#endif
    }
}

/* NW-09e (docs/native-windows-record.md 15): the outline of a frameless window's loop is the back end's
 * (w16_native_track_fn, host.h): its Win16 rectangle (frame and caption scaled with the picture) is larger than the
 * window the player sees and drags, so nothing is drawn on the screen; the back end draws the visible frame moved or
 * sized as the rectangle is. Decided once when the loop starts (frameless changes only at the game's PeekMessage) */
void (*w16_native_track_fn)(uint16_t hwnd, int on, const int16_t r0[4], const int16_t cur[4]);

static void track_tell(uint16_t hwnd, int on, const W16Rect *r0, const W16Rect *cur)
{
    int16_t a[4];
    int16_t b[4];
    if (w16_native_track_fn == NULL) {
        return;
    }
    a[0] = r0->l;
    a[1] = r0->t;
    a[2] = r0->r;
    a[3] = r0->b;
    b[0] = cur->l;
    b[1] = cur->t;
    b[2] = cur->r;
    b[3] = cur->b;
    w16_native_track_fn(hwnd, on, a, b);
}

/* the loop's outline on (or off) at r: the inverted band, or for a frameless window nothing (the back end's) */
static void band(int quiet, const W16Rect *r)
{
    if (!quiet) {
        outline(r);
    }
}

/* the rectangle r0 with `edges` moved by (dx, dy), sizes kept within the limits */
static W16Rect moved(const W16Rect *r0, int edges, int dx, int dy, const int lim[4])
{
    W16Rect r = *r0;
    if (edges == E_ALL) {
        r.l = (int16_t)(r.l + dx);
        r.r = (int16_t)(r.r + dx);
        r.t = (int16_t)(r.t + dy);
        r.b = (int16_t)(r.b + dy);
        return r;
    }
    if (edges & E_LEFT) {
        int w = r0->r - (r0->l + dx);
        w = w < lim[0] ? lim[0] : w > lim[2] ? lim[2] : w;
        r.l = (int16_t)(r0->r - w);
    }
    if (edges & E_RIGHT) {
        int w = (r0->r + dx) - r0->l;
        w = w < lim[0] ? lim[0] : w > lim[2] ? lim[2] : w;
        r.r = (int16_t)(r0->l + w);
    }
    if (edges & E_TOP) {
        int h = r0->b - (r0->t + dy);
        h = h < lim[1] ? lim[1] : h > lim[3] ? lim[3] : h;
        r.t = (int16_t)(r0->b - h);
    }
    if (edges & E_BOTTOM) {
        int h = (r0->b + dy) - r0->t;
        h = h < lim[1] ? lim[1] : h > lim[3] ? lim[3] : h;
        r.b = (int16_t)(r0->t + h);
    }
    return r;
}

static int same(const W16Rect *a, const W16Rect *b)
{
    return a->l == b->l && a->t == b->t && a->r == b->r && a->b == b->b;
}

static void movesize(uint16_t hwnd, uint16_t sc, unsigned low, uint32_t lParam)
{
    static const int wmsz[9] = { 0, E_LEFT, E_RIGHT, E_TOP, E_TOP | E_LEFT, E_TOP | E_RIGHT, E_BOTTOM,
                                 E_BOTTOM | E_LEFT, E_BOTTOM | E_RIGHT };
    uint32_t style = w16_wnd_style(hwnd);
    W16Rect r0;
    W16Rect cur;
    int lim[4] = { 0, 0, 0x7FFF, 0x7FFF };
    int keyboard = low == 0u;
    int edges;
    int x0 = (int16_t)(lParam & 0xFFFFu);
    int y0 = (int16_t)(lParam >> 16);
    int dx = 0;
    int dy = 0;
    int kx = 0;                               /* the arrow keys' offset */
    int ky = 0;
    int done = 0;
    int accept = 0;
    int drawn;
    int quiet;
    uint32_t mark;
    vptr_t msg;
    if ((style & WS_CHILD) != 0u || !w16_wnd_window_rect(hwnd, &r0)) {
        return;
    }
    if (sc == SC_MOVE) {
        if (style & WS_MAXIMIZE) {
            return;
        }
        edges = E_ALL;
    } else {
        int16_t mm[4];
        if (!(style & WS_THICKFRAME) || (style & (WS_MINIMIZE | WS_MAXIMIZE)) || low > 8u) {
            return;
        }
        if (!w16_wnd_track_limits(hwnd, &mm[0], &mm[1], &mm[2], &mm[3])) {
            return;
        }
        lim[0] = mm[0];
        lim[1] = mm[1];
        lim[2] = mm[2] < mm[0] ? mm[0] : mm[2];
        lim[3] = mm[3] < mm[1] ? mm[1] : mm[3];
        edges = wmsz[low];
    }
    if (!w16_sys_loop_begin()) {
        return;                               /* one loop at a time (F15) */
    }
    (void)w16_SetCapture(hwnd);
    cur = r0;
    g_outline_on = 0;                         /* a loop starts with no band shown (A-3a) */
    quiet = w16_native_track_fn != NULL && w16_native_frameless(hwnd);   /* NW-09e */
    band(quiet, &cur);
    drawn = 1;
    if (quiet) {
        track_tell(hwnd, 1, &r0, &cur);
    }
    W16_OBS_MENU(OBS_SYS_TRACK, hwnd, 0u, 0u, 1, &cur);
    mark = w16_scratch_mark();
    msg = w16_scratch_alloc(18u);
    while (!done && msg != 0u && w16_wnd_is_window(hwnd)) {
        uint16_t m;
        uint16_t wp;
        int x;
        int y;
        W16Rect next;
        VM_API_STEP();
        if (!w16_PeekMessage(msg, 0u, 0u, 0u, W16_PM_REMOVE)) {
            if (!keyboard && w16_wnd_track_lost(hwnd, 1)) {
                done = accept = 1;            /* the release was taken elsewhere (F15) */
            } else if (keyboard && w16_wnd_track_lost(hwnd, 0)) {
                done = 1;                     /* the capture is lost */
            }
            continue;
        }
        m = mem_rd16(fp_add(msg, 2u));
        wp = mem_rd16(fp_add(msg, 4u));
        x = (int16_t)mem_rd16(fp_add(msg, 14u));
        y = (int16_t)mem_rd16(fp_add(msg, 16u));
        if (m >= W16_WM_NCMOUSEMOVE && m <= W16_WM_NCMOUSELAST) {
            m = (uint16_t)(m + 0x160u);
        }
        if (m == W16_WM_QUIT) {
            w16_PostQuitMessage((int16_t)wp);
            done = 1;
        } else if (m >= W16_WM_MOUSEFIRST && m <= W16_WM_MOUSELAST) {
            if (keyboard) {
                if (m == WM_LBUTTONDOWN || m == WM_LBUTTONDBLCLK) {
                    done = accept = 1;
                }
            } else if (m == WM_LBUTTONUP) {
                done = accept = 1;
            } else if (m == WM_MOUSEMOVE) {
                dx = x - x0;
                dy = y - y0;
            }
        } else if (m == WM_KEYDOWN || m == WM_SYSKEYDOWN) {
            switch (wp & 0xFFu) {
            case VK_RETURN:
                done = accept = 1;
                break;
            case VK_ESCAPE:
                done = 1;
                break;
            case VK_LEFT:
            case VK_RIGHT:
            case VK_UP:
            case VK_DOWN: {
                int horiz = (wp & 0xFFu) == VK_LEFT || (wp & 0xFFu) == VK_RIGHT;
                int sign = (wp & 0xFFu) == VK_LEFT || (wp & 0xFFu) == VK_UP ? -1 : 1;
                if (keyboard && sc == SC_SIZE &&
                    (horiz ? (edges & (E_LEFT | E_RIGHT)) == 0 : (edges & (E_TOP | E_BOTTOM)) == 0)) {
                    edges |= horiz ? (sign < 0 ? E_LEFT : E_RIGHT) : (sign < 0 ? E_TOP : E_BOTTOM);
                } else if (horiz) {
                    kx += sign * KEY_STEP;
                } else {
                    ky += sign * KEY_STEP;
                }
                break;
            }
            default:
                break;
            }
        } else if (m < W16_WM_KEYFIRST || m > W16_WM_KEYLAST) {
            band(quiet, &cur);                /* removed while others draw (rule above) */
            drawn = 0;
            (void)w16_DispatchMessage(msg);
            if (!w16_wnd_is_window(hwnd)) {
                break;
            }
            band(quiet, &cur);
            drawn = 1;
            if (w16_wnd_track_lost(hwnd, 0)) {
                done = 1;                     /* the capture is lost: as a release (mouse) */
                accept = !keyboard;
            }
        }
        next = moved(&r0, edges, dx + kx, dy + ky, lim);
        if (!done && !same(&next, &cur) && w16_wnd_is_window(hwnd)) {
            band(quiet, &cur);
            cur = next;
            band(quiet, &cur);
            if (quiet) {
                track_tell(hwnd, 1, &r0, &cur);
            }
        }
    }
    w16_scratch_release(mark);
    if (drawn) {
        band(quiet, &cur);
    }
    if (quiet) {
        track_tell(hwnd, 0, &r0, &cur);       /* NW-09e: the back end's outline off before the window moves */
    }
    W16_OBS_MENU(OBS_SYS_TRACK, hwnd, 0u, 0u, 0, &cur);
    if (w16_wnd_capture() == hwnd) {
        w16_ReleaseCapture();
    }
    g_outline_on = 0;                         /* the loop is over: no band (A-3a) */
    w16_sys_loop_end();
    if (accept && w16_wnd_is_window(hwnd) && !same(&cur, &r0)) {
        (void)w16_MoveWindow(hwnd, cur.l, cur.t, (int16_t)(cur.r - cur.l), (int16_t)(cur.b - cur.t), 1);
    }
}

void w16_syscmd_reset(void)
{
    g_outline_on = 0;
    memset(&g_outline, 0, sizeof g_outline);
}

void w16_syscmd(uint16_t hwnd, uint16_t wParam, uint32_t lParam)
{
    uint16_t sc = (uint16_t)(wParam & 0xFFF0u);
    switch (sc) {
    case SC_CLOSE:
        (void)w16_send(hwnd, WM_CLOSE, 0u, 0u);
        break;
    case SC_MINIMIZE:
        (void)w16_ShowWindow(hwnd, SW_MINIMIZE);
        break;
    case SC_MAXIMIZE:
        (void)w16_ShowWindow(hwnd, SW_SHOWMAXIMIZED);
        break;
    case SC_RESTORE:
        (void)w16_ShowWindow(hwnd, SW_RESTORE);
        break;
    case SC_MOVE:
    case SC_SIZE:
        movesize(hwnd, sc, wParam & 0x000Fu, lParam);
        break;
    default:
        break;
    }
}

/* ---- the minimize / maximize boxes ----------------------------------------------------------- */

void w16_syscmd_box(uint16_t hwnd, int which, uint32_t lParam)
{
    W16Rect box;
    int x = (int16_t)(lParam & 0xFFFFu);
    int y = (int16_t)(lParam >> 16);
    int on;
    int done = 0;
    uint32_t up = lParam;
    uint32_t mark;
    vptr_t msg;
    if (!w16_wnd_box_rect(hwnd, which, &box) || !in_rect(&box, x, y) || !w16_sys_loop_begin()) {
        return;
    }
    (void)w16_SetCapture(hwnd);
    on = 1;
    w16_wnd_box_show(hwnd, which, 1);
    mark = w16_scratch_mark();
    msg = w16_scratch_alloc(18u);
    while (!done && msg != 0u && w16_wnd_is_window(hwnd)) {
        uint16_t m;
        VM_API_STEP();
        if (!w16_PeekMessage(msg, 0u, 0u, 0u, W16_PM_REMOVE)) {
            if (w16_wnd_track_lost(hwnd, 1)) {
                done = 1;                     /* as a release at the last point (F15) */
            }
            continue;
        }
        m = mem_rd16(fp_add(msg, 2u));
        if (m >= W16_WM_NCMOUSEMOVE && m <= W16_WM_NCMOUSELAST) {
            m = (uint16_t)(m + 0x160u);
        }
        if (m == W16_WM_QUIT) {
            w16_PostQuitMessage((int16_t)mem_rd16(fp_add(msg, 4u)));
            on = 0;
            done = 1;
        } else if (m >= W16_WM_MOUSEFIRST && m <= W16_WM_MOUSELAST) {
            int now;
            x = (int16_t)mem_rd16(fp_add(msg, 14u));
            y = (int16_t)mem_rd16(fp_add(msg, 16u));
            now = in_rect(&box, x, y);
            if (m == WM_LBUTTONUP) {
                on = now;
                up = ((uint32_t)(uint16_t)y << 16) | (uint16_t)x;
                done = 1;
            } else if (m == WM_MOUSEMOVE && now != on) {
                on = now;
                w16_wnd_box_show(hwnd, which, on);
            }
        } else {
            if (m == WM_KEYDOWN || m == WM_SYSKEYDOWN) {
                (void)w16_TranslateMessage(msg);
            }
            (void)w16_DispatchMessage(msg);
            if (w16_wnd_is_window(hwnd) && w16_wnd_track_lost(hwnd, 0)) {
                done = 1;                     /* the capture is lost */
            }
        }
    }
    w16_scratch_release(mark);
    w16_wnd_box_show(w16_wnd_is_window(hwnd) ? hwnd : 0u, which, 0);
    if (w16_wnd_capture() == hwnd) {
        w16_ReleaseCapture();
    }
    w16_sys_loop_end();
    if (on && w16_wnd_is_window(hwnd)) {
        uint16_t sc = which == 1 ? SC_MINIMIZE :
                      (w16_wnd_style(hwnd) & WS_MAXIMIZE) ? SC_RESTORE : SC_MAXIMIZE;
        (void)w16_send(hwnd, WM_SYSCOMMAND, sc, up);
    }
}
