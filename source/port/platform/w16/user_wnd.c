/*
 * user_wnd.c - the USER window manager of the Win16 emulation (portable C; prompt 5.5 "Window
 * model", "Messages", "Device contexts", "Message queue and modal loops"; DESIGN.md 3.5, 3.6):
 * window classes, the window tree and z-order, geometry, visible regions, invalidation and
 * painting, activation and focus, message sending, DefWindowProc and the queue's window hooks.
 *
 * Model A: every window is a rectangle of the 640x480 virtual screen.  Top-level windows are the
 * desktop window's children; z-order lists run from the topmost window down.
 *
 * Recorded rules (platform facts (inferred) from the Windows 3.1 SDK reference unless marked
 * choice; message traffic follows the SDK's descriptions, and messages the program's procedures
 * never handle are only sent where they have a default effect):
 *  - RegisterClass refuses a name that is already registered (names ignore case) and returns an
 *    atom 0xC000 + class index (choice).  The predefined classes are "#32770" (dialogs) and the
 *    standard controls (those not implemented fault); "#MsgBox" (user_msgbox.c, P4-6) is added at
 *    the first MessageBox, so the program's own class atoms do not depend on it (choice).
 *  - CreateWindow: CW_USEDEFAULT (0x8000) places an overlapped window at (0, 0) with size
 *    640 x 480 (choice).  Messages: WM_GETMINMAXINFO (overlapped windows and windows with
 *    WS_THICKFRAME; a sizing border clamps the size to the tracking limits), WM_NCCREATE, WM_NCCALCSIZE, WM_CREATE (CREATESTRUCT in the scratch
 *    selector; -1 destroys the window and fails), WM_SIZE, WM_MOVE, WM_PARENTNOTIFY to the
 *    parent of a child without WS_EX_NOPARENTNOTIFY, then the show sequence for WS_VISIBLE.
 *    MoveWindow sends WM_GETMINMAXINFO under the same conditions and limits the new size the
 *    same way (DefWindowProc's WM_WINDOWPOSCHANGING; the message itself is not sent).
 *  - Non-client geometry: WS_DLGFRAME without WS_BORDER (or WS_EX_DLGMODALFRAME, which the dialog
 *    manager sets for DS_MODALFRAME templates) has a frame of
 *    SM_CXDLGFRAME x SM_CYDLGFRAME; else WS_THICKFRAME a frame of SM_CXFRAME x SM_CYFRAME; else
 *    WS_BORDER a 1-pixel border.  WS_CAPTION adds SM_CYCAPTION - 1 below the top frame; a
 *    top-level window's menu adds SM_CYMENU; WS_VSCROLL/WS_HSCROLL take SM_CXVSCROLL - 1 /
 *    SM_CYHSCROLL - 1 (choice for the shared border pixels).  The frame appearance is drawn in
 *    Windows 3.1 colours (choice of the exact pixels, FIDELITY F26; P4-2): the caption's window
 *    text in the system font, centred between the system-menu box and the minimize/maximize
 *    boxes, or left-aligned and clipped when it is wider than that space (white on the active
 *    caption, black on the inactive one); the system-menu box (light
 *    grey, a white bar with a black outline and a dark grey shadow, a black separator); the boxes
 *    as raised buttons with black triangles; the menu bar white with a black line below, its
 *    items in black system-font text (grey for MF_GRAYED) with the '&' mnemonic underlined, item
 *    k at the left of the bar in order, each 8 pixels + text + 8 pixels wide (choice; no wrapping:
 *    items past the right edge are clipped); scroll bars with a black line next to the client
 *    area, raised arrow buttons with black triangles at both ends, a light grey track and a
 *    raised thumb at the position (the track less one thumb, scaled by (pos - min) / (max - min),
 *    truncated; at the track's start for an empty or reversed range; none when the track is
 *    shorter than a thumb); the box where two bars meet light
 *    grey.  SetScrollPos and SetScrollRange with the redraw flag repaint the bar.  DefWindowProc's
 *    WM_NCACTIVATE records its wParam as the frame state and redraws the frame; WM_NCPAINT draws
 *    the recorded state, which is inactive until the first WM_NCACTIVATE(TRUE).
 *  - Visible region: the window rectangle within its ancestors' client areas and the screen,
 *    less the open popup menus' overlays (P4-3), every higher top-level window, higher siblings of WS_CLIPSIBLINGS children and of
 *    their WS_CLIPSIBLINGS ancestors, and (for client drawing with WS_CLIPCHILDREN) the visible
 *    children.  A hidden window or a hidden ancestor gives an empty region.
 *  - Invalidation: showing a window invalidates (with erase) its client area and paints its
 *    frame; hiding, moving or destroying it invalidates (with erase) what it uncovered in the
 *    windows below and repaints the uncovered desktop with the desktop colour at once.
 *    MoveWindow with fRepaint FALSE updates the geometry only (choice: no bits are copied).
 *    Exposure (expose, expose_tree_rgn) ignores occlusion: every visible window whose rectangle
 *    meets the uncovered area is invalidated there, also where windows above it still cover it
 *    (choice; Windows 3.1 limits an update region to the visible region, inference).  The covered
 *    parts are painted under the windows above, which costs time but no pixels; P47b kept it
 *    (FIDELITY F80): clipping would not remove the hang it was examined for, since the windows
 *    the game screen's change moves or sizes need painting anyway (queue.c's undispatched-WM_PAINT
 *    rule does), and it would change the paints of many base runs.
 *  - WM_PAINT is retrieved for the first window with a non-empty update region in a pre-order
 *    walk of the z-order (parent before children, topmost first; choice).  BeginPaint sends
 *    WM_ERASEBKGND when the region was invalidated with erase (fErase = whether it returned 0),
 *    validates the region, clips the DC to it and returns rcPaint = its bounding box in client
 *    coordinates (empty: all zero).  DispatchMessage validates a region that the procedure
 *    left (choice: Windows 3.1 would retrieve WM_PAINT again).  A WM_PAINT that is retrieved and
 *    not dispatched stays retrievable (as in Windows 3.1); queue.c's undispatched-WM_PAINT rule
 *    (P47b) charges its repeated retrieval as an idle poll; w16_wnd_validations counts the
 *    validations and dropped regions it compares.
 *  - Frames painted over (RV4 P47-R2; port choice implementing the user's decision of 2026-10-11,
 *    FIDELITY F80): the paint DC of a window without WS_CLIPCHILDREN covers its descendants, so at
 *    its EndPaint every visible descendant (at any depth, also below a child with WS_CLIPCHILDREN)
 *    whose non-client area (its rectangle less its client area) meets the painted region is
 *    marked "frame needs painting".  The descendant's next BeginPaint sends WM_NCPAINT (wParam 1)
 *    first, before it takes the update region and sends WM_ERASEBKGND (a window that this
 *    WM_NCPAINT destroys gets 0 and a zeroed PAINTSTRUCT); DefWindowProc's WM_NCPAINT, which draws
 *    the whole frame (also the synchronous one of showing, moving and exposing a window), clears
 *    the mark.  The mark alone does not make the window retrieve WM_PAINT (choice: the
 *    descendants the parent painted over normally share its invalidation and paint next anyway).
 *    Consequence (P47b, review finding 7): a child's update region is limited to its client
 *    area, so a parent invalidation or exposure that meets only a child's border or bars marks
 *    the child but gives it no WM_PAINT; the parent's paint then covers that frame until the
 *    child paints for another reason (its next WM_PAINT, a show, a move, a bar change).
 *    Inference: Windows 3.1 keeps update regions that include the frame, so such a child would
 *    get WM_PAINT and its WM_NCPAINT; not reachable in the game's list dialogs, whose paints
 *    cover the whole client area and whose lists are invalidated with them.  Inference (review
 *    finding 8): Windows 3.1 sets a window's "frame needs painting" state when its non-client
 *    area is invalidated, and the synchronous paint of a show or move or the window's next
 *    BeginPaint serves it; a parent's later paint does not set it, so Windows 3.1 most likely
 *    left the list's frame under the dialog's snapshot as the port did before (whether it did is
 *    not known; not observed here).  Marking at the parent's EndPaint is the port's own rule,
 *    without a Windows 3.1 counterpart.  Effect: the list boxes of the game's list dialogs (Find
 *    City, the Civilopedia), over which ListDialogSubclassProc copies its client snapshot
 *    (1098:1DB9..1E25), show their border and, when the items need more than a page, their scroll
 *    bar once the opening paints are done.
 *  - Activation: showing a top-level window with an activating command, or SetFocus into it,
 *    activates it: WM_ACTIVATEAPP(TRUE) to every top-level window when the application was not
 *    active, WM_QUERYNEWPALETTE, WM_NCACTIVATE(TRUE), WM_ACTIVATE(WA_ACTIVE) and, unless the
 *    procedure moved the focus, focus to the window, or to a dialog's saved control (the one
 *    CreateDialog chose: Windows 3.1 set it before the dialog was shown, so it holds even when
 *    the procedure keeps WM_ACTIVATE from DefDlgProc, as MenuZ's title mode does; inferred,
 *    user observation 2026-10-10) (choice of the order where the SDK is silent).  Hiding or destroying the active window activates its owner, else the topmost
 *    visible top-level window, else nothing (WM_ACTIVATEAPP(FALSE)).  SetFocus into a minimized
 *    top-level window activates it, which clears the focus (an active icon receives system keys;
 *    also a focus that a WM_ACTIVATE handler set), and then gives it the focus, so keys reach it as
 *    WM_KEYDOWN (choice, F17; FIDELITY F78).
 *  - Disabling the focus window: EnableWindow(FALSE) on the window that has the focus takes the
 *    focus from it (WM_KILLFOCUS), as Windows 3.1 did (a disabled window takes no keyboard input).
 *    Windows 3.1 left no focus, so a dialog whose focused control was disabled received keys only
 *    as system keys; MenuZ's setup dialog lost the keyboard after a click on Go Back that returned
 *    to the first page (1220:07FC disables Go Back).  Accepted deviation (extension D5K2, the
 *    user's direction of 2026-10-16 11:12): when the window is inside a dialog of the dialog
 *    manager (user_dlg.c w16_dlg_focus_successor) that is visible and enabled, the focus goes to
 *    the dialog's default push button, else its first usable WS_TABSTOP control, else the dialog;
 *    every other window keeps Windows 3.1's rule (no focus).  Hiding a focused child already
 *    gives the focus to its top-level window (unchanged).
 *  - Mouse input (P4-1; queue.c routes raw input through hook_route and hook_mouse_taken): the
 *    window under a screen point is the topmost visible top-level window whose rectangle holds
 *    it, then, inside a client area, the topmost visible enabled child holding it, recursively (a
 *    disabled child passes the point to its parent, as WindowFromPoint skips disabled windows;
 *    platform fact (inferred)).  With the capture set, input goes to the capture window as client
 *    input without WM_NCHITTEST, WM_MOUSEACTIVATE or WM_SETCURSOR.  Otherwise WM_NCHITTEST
 *    (lParam: the screen point) gives the hit-test code; a point in a disabled top-level window
 *    goes to that window itself with HTERROR, without the message, and takes no part in double
 *    clicks.  HTTRANSPARENT is not modelled (no procedure of the program returns it; FIDELITY
 *    F75).  HTCLIENT gives the client message (lParam: client coordinates, wParam: the MK_
 *    state); any other code the non-client message (number - 0x160, wParam: the code, lParam:
 *    the screen point).  Input over no window of the program (the desktop) is dropped (choice:
 *    the desktop window is the system's, so the program never retrieves it).  A button down is a
 *    double click (number + 2) when the previous button down of the same button went to the same
 *    window with the same hit-test code at most GetDoubleClickTime (500 ms) earlier and inside the
 *    SM_CXDOUBLECLK x SM_CYDOUBLECLK rectangle centred on it (dx and dy from -2 up to 1, as a
 *    half-open RECT), in the client area only for a
 *    CS_DBLCLKS class (non-client double clicks for every class); the click after a double click
 *    starts a new pair (platform facts (inferred) from the SDK's description; the 500 ms and 4 x 4
 *    defaults are Windows 3.1's).  A routed message with HTERROR, when removed, sends
 *    WM_SETCURSOR(window, MAKELONG(HTERROR, client message number)) and is dropped (DefWindowProc
 *    beeps for a button down).  When a routed button down is removed outside the active
 *    top-level window and without the capture, WM_MOUSEACTIVATE(top-level window, MAKELONG(hit,
 *    client message number)) goes to the window; MA_ACTIVATE (1) or MA_ACTIVATEANDEAT (2) brings the top-level window,
 *    with the windows it owns (through chains of owners, in their order) above it, to the top of
 *    the z-order, exposes what that uncovers of each of them and their children (as hiding a
 *    window does: WM_NCPAINT, the synchronous erase, WM_PAINT later) and activates it; the
 *    *ANDEAT results drop the message.  Then, without the capture, WM_SETCURSOR(window,
 *    MAKELONG(hit, client message number)) goes to the window under the point.  The high words
 *    carry the client number for non-client clicks too.  DefWindowProc: WM_NCHITTEST from the frame geometry below (choice of
 *    the corner and box sizes: SM_CXSIZE x SM_CYSIZE); WM_MOUSEACTIVATE and WM_SETCURSOR go to a
 *    child's parent first, whose non-zero result is returned; WM_MOUSEACTIVATE then returns
 *    MA_ACTIVATE; WM_SETCURSOR sets the class cursor for HTCLIENT (TRUE), beeps for HTERROR with a
 *    button down (FALSE) and otherwise returns FALSE (the arrow and sizing cursors of the frame
 *    are not modelled).  WM_NCLBUTTONDOWN of a top-level window sends WM_SYSCOMMAND(code, lParam):
 *    on HTMENU SC_MOUSEMENU (P4-3), on HTSYSMENU SC_MOUSEMENU | HTSYSMENU (the system menu), on
 *    HTCAPTION SC_MOVE | HTCAPTION, on the sizing borders HTLEFT..HTBOTTOMRIGHT SC_SIZE + 1..8;
 *    on HTREDUCE / HTZOOM it tracks the box (user_syscmd.c) (P4-5); on HTVSCROLL / HTHSCROLL of
 *    any window it sends SC_VSCROLL | HTVSCROLL / SC_HSCROLL | HTHSCROLL (P4-4,
 *    user_scrolltrack.c).  WM_NCLBUTTONDBLCLK of a top-level window on HTCAPTION sends SC_RESTORE
 *    for a minimized or maximized window, SC_MAXIMIZE for a normal one with WS_MAXIMIZEBOX, and on
 *    HTSYSMENU SC_CLOSE (P4-5); on HTVSCROLL / HTHSCROLL of any window it acts as WM_NCLBUTTONDOWN
 *    (the second click of a quick pair scrolls again, F15).  WM_SYSCOMMAND goes to user_menutrack.c (menus and scroll bars)
 *    and from there to user_syscmd.c (the other commands).  A button down in a child window does not
 *    send WM_PARENTNOTIFY to its parents (choice: no window procedure of the program handles
 *    WM_PARENTNOTIFY, and DefWindowProc ignores it).
 *  - Menus (P4-3; user_menutrack.c has the menu loop and its rules): DefWindowProc passes
 *    WM_SYSKEYDOWN, WM_SYSKEYUP, WM_SYSCHAR and WM_SYSCOMMAND to user_menutrack.c.  An open popup
 *    menu is an overlay: its rectangles are taken out of every window's visible region and out of
 *    the desktop's repainting, as a topmost window would be.  The menu bar draws the item that the
 *    menu loop selects with COLOR_HIGHLIGHT (0,0,128) and white text (choice, FIDELITY F76).  While
 *    the system menu is selected, the system-menu box is drawn with a COLOR_HIGHLIGHT face (P4-5,
 *    choice).
 *  - Window states (P4-5; platform facts (inferred) from the SDK's description of ShowWindow,
 *    WM_SIZE and WM_SHOWWINDOW; positions, sizes and pixels are choices, FIDELITY F78): a
 *    top-level window is normal, minimized (WS_MINIMIZE) or maximized (WS_MAXIMIZE); a child
 *    window keeps its state.  ShowWindow SW_SHOWMINIMIZED, SW_MINIMIZE and SW_SHOWMINNOACTIVE
 *    minimize the window, SW_SHOWMAXIMIZED maximizes it, SW_SHOWNORMAL and SW_RESTORE restore a
 *    minimized window to its previous state (maximized when it was) and a maximized one to its
 *    normal rectangle, which is kept while it is minimized or maximized.  Minimizing: the visible
 *    WS_POPUP windows it owns get WM_SHOWWINDOW(FALSE, SW_PARENTCLOSING), whose DefWindowProc
 *    hides them, and WM_SHOWWINDOW(TRUE, SW_PARENTOPENING), which shows them without activation,
 *    when it leaves the minimized state; the focus leaves it; its update region is dropped; it
 *    becomes its icon, SM_CXICON x SM_CYICON (32 x 32) at the icon position it had before, else in
 *    the first slot of the bottom row that no other icon overlaps (slot k at x = 64k + 16,
 *    y = 420: SM_CXICONSPACING; choice), with no frame and the client area the whole icon; its
 *    children are not drawn, get no WM_PAINT and no mouse input.  With a class icon the window
 *    manager draws the icon (its AND mask over the desktop colour) and the window gets no WM_PAINT
 *    or WM_ERASEBKGND (choice: Windows 3.1 sends WM_PAINTICON and WM_ICONERASEBKGND, which no
 *    procedure of the program handles); without one the window paints its client area.  The
 *    icon's title (the window text in the system font, centred two pixels below the icon, at most
 *    128 pixels wide; white on the active caption colour while the window is active, else black
 *    on white; choice) is drawn on the desktop.  WM_NCHITTEST of a minimized window gives
 *    HTCAPTION.  Maximizing: WM_GETMINMAXINFO's ptMaxPosition and ptMaxSize (defaults: the screen
 *    with the sizing frame outside it), the size limited to the tracking sizes for a window with
 *    WS_THICKFRAME, as MoveWindow does; its maximize box shows the restore triangles.  Each state
 *    change applies the new rectangle as MoveWindow(TRUE) does, with WM_SIZE (SIZE_RESTORED 0,
 *    SIZE_MINIMIZED 1, SIZE_MAXIMIZED 2) even when the size stays the same, and WM_MOVE when the
 *    client origin moved.  SW_MINIMIZE then activates the owner or the topmost other visible
 *    top-level window (else none, WM_ACTIVATEAPP(FALSE)); SW_SHOWNORMAL, SW_SHOWMINIMIZED,
 *    SW_SHOWMAXIMIZED, SW_SHOW and SW_RESTORE activate the window, SW_SHOWNOACTIVATE, SW_MINIMIZE,
 *    SW_SHOWMINNOACTIVE and SW_SHOWNA do not.  Activating a minimized window does not give it the
 *    focus: keyboard input goes to it as system keys (queue.c).  MoveWindow does not limit a
 *    minimized window's size, remembers its position as the icon position and sends WM_SIZE with
 *    the window's state (0, 1 or 2).  CreateWindow with WS_MINIMIZE or WS_MAXIMIZE is not
 *    modelled (the program creates neither).
 *  - Window procedures are called through the dispatch table (DESIGN.md 3.5): a DLGPROC-class
 *    procedure's LONG result is (DX << 16) | AX.  Built-in procedures use code values
 *    0xFFF4:kind (choice), which no program code value can equal.
 */
#include <string.h>

#include "civ_dispatch.h"
#include "civ_layout.h"
#include "clock.h"
#include "handles.h"
#include "host.h"
#include "present.h"
#include "prov.h"
#include "queue.h"
#include "user.h"
#include "w16_api.h"
#include "w16_int.h"
#include "w16_obs.h"
#include "wl.h"

/* ---- constants ------------------------------------------------------------------------------ */
#define WS_OVERLAPPED 0x00000000u
#define WS_POPUP 0x80000000u
#define WS_CHILD 0x40000000u
#define WS_MINIMIZE 0x20000000u
#define WS_VISIBLE 0x10000000u
#define WS_DISABLED 0x08000000u
#define WS_CLIPSIBLINGS 0x04000000u
#define WS_CLIPCHILDREN 0x02000000u
#define WS_MAXIMIZE 0x01000000u
#define WS_CAPTION 0x00C00000u
#define WS_BORDER 0x00800000u
#define WS_DLGFRAME 0x00400000u
#define WS_VSCROLL 0x00200000u
#define WS_HSCROLL 0x00100000u
#define WS_SYSMENU 0x00080000u
#define WS_THICKFRAME 0x00040000u
#define WS_MINIMIZEBOX 0x00020000u
#define WS_MAXIMIZEBOX 0x00010000u

#define CS_DBLCLKS 0x0008u
#define CS_OWNDC 0x0020u
#define CW_USEDEFAULT ((int16_t)-32768)

#define WM_CREATE 0x0001u
#define WM_DESTROY 0x0002u
#define WM_MOVE 0x0003u
#define WM_SIZE 0x0005u
#define WM_ACTIVATE 0x0006u
#define WM_SETFOCUS 0x0007u
#define WM_KILLFOCUS 0x0008u
#define WM_ENABLE 0x000Au
#define WM_SETTEXT 0x000Cu
#define WM_GETTEXT 0x000Du
#define WM_GETTEXTLENGTH 0x000Eu
#define WM_PAINT 0x000Fu
#define WM_CLOSE 0x0010u
#define WM_ERASEBKGND 0x0014u
#define WM_SHOWWINDOW 0x0018u
#define WM_CTLCOLOR 0x0019u
#define WM_ACTIVATEAPP 0x001Cu
#define WM_SETCURSOR 0x0020u
#define WM_MOUSEACTIVATE 0x0021u
#define WM_GETMINMAXINFO 0x0024u
#define WM_SETFONT 0x0030u
#define WM_GETFONT 0x0031u
#define WM_NCCREATE 0x0081u
#define WM_NCDESTROY 0x0082u
#define WM_NCCALCSIZE 0x0083u
#define WM_NCPAINT 0x0085u
#define WM_NCACTIVATE 0x0086u
#define WM_NCHITTEST 0x0084u
#define WM_SYSKEYDOWN 0x0104u
#define WM_SYSKEYUP 0x0105u
#define WM_SYSCHAR 0x0106u
#define WM_SYSCOMMAND 0x0112u
#define WM_NCLBUTTONDOWN 0x00A1u
#define WM_NCLBUTTONDBLCLK 0x00A3u
#define SC_SIZE 0xF000u
#define SC_MOVE 0xF010u
#define SC_MAXIMIZE 0xF030u
#define SC_CLOSE 0xF060u
#define SC_RESTORE 0xF120u
#define SC_MOUSEMENU 0xF090u
#define SC_VSCROLL 0xF070u
#define SC_HSCROLL 0xF080u
#define WM_MOUSEMOVE 0x0200u
#define WM_LBUTTONDOWN 0x0201u
#define WM_RBUTTONDOWN 0x0204u
#define WM_MBUTTONDOWN 0x0207u
#define WM_PARENTNOTIFY 0x0210u
#define WM_QUERYNEWPALETTE 0x030Fu
#define WM_PALETTECHANGED 0x0311u

#define SM_CXVSCROLL 17
#define SM_CYHSCROLL 17
#define SM_CYCAPTION 20
#define SM_CXDLGFRAME 4
#define SM_CYDLGFRAME 4
#define SM_CYMENU 18
#define SM_CXFRAME 3
#define SM_CYFRAME 3
#define SM_CXSIZE 18
#define SM_CYSIZE 18
#define SM_CXDOUBLECLK 4
#define SM_CYDOUBLECLK 4
#define SM_CXICON 32
#define SM_CYICON 32
#define SM_CXICONSPACING 64
#define SM_CYICONSPACING 64
#define DBLCLK_MS 500u          /* GetDoubleClickTime's default (platform fact (inferred)) */

/* hit-test codes (WM_NCHITTEST) and WM_MOUSEACTIVATE results */
#define HTERROR (-2)
#define HTNOWHERE 0
#define HTCLIENT 1
#define HTCAPTION 2
#define HTSYSMENU 3
#define HTGROWBOX 4
#define HTMENU 5
#define HTHSCROLL 6
#define HTVSCROLL 7
#define HTREDUCE 8
#define HTZOOM 9
#define HTLEFT 10
#define HTRIGHT 11
#define HTTOP 12
#define HTTOPLEFT 13
#define HTTOPRIGHT 14
#define HTBOTTOM 15
#define HTBOTTOMLEFT 16
#define HTBOTTOMRIGHT 17
#define HTBORDER 18
#define MA_ACTIVATE 1
#define MA_ACTIVATEANDEAT 2
#define MA_NOACTIVATEANDEAT 4

/* ShowWindow commands, WM_SIZE types, WM_SHOWWINDOW status and the window states (P4-5) */
#define SW_HIDE 0
#define SW_SHOWNORMAL 1
#define SW_SHOWMINIMIZED 2
#define SW_SHOWMAXIMIZED 3
#define SW_SHOWNOACTIVATE 4
#define SW_MINIMIZE 6
#define SW_SHOWMINNOACTIVE 7
#define SW_SHOWNA 8
#define SW_RESTORE 9
#define SIZE_RESTORED 0u
#define SIZE_MINIMIZED 1u
#define SIZE_MAXIMIZED 2u
#define SW_PARENTCLOSING 1
#define SW_PARENTOPENING 3
enum { ST_NORMAL = 0, ST_MIN = 1, ST_MAX = 2 };

#define BUILTIN_SEL 0xFFF4u     /* not an image, dynamic, test (0xFF00..0xFFEF), return-address (0xFFF0) or WIN87EM (0xFFF8) selector */
enum { BI_NONE = 0, BI_DEFWND = 1, BI_DIALOG = 2, BI_DESKTOP = 3, BI_CONTROL = 4, BI_MSGBOX = 5 };

#define MAX_CLASSES 48
#define TASK_ID 0x1422u            /* the one task's id in WM_ACTIVATEAPP: its instance (choice) */

typedef struct WClass {
    int used;
    char name[40];
    uint16_t style;
    uint32_t proc;
    int16_t cls_extra, wnd_extra;
    uint16_t hinst, hicon, hcursor, hbr;
    vptr_t menu_name;
    int builtin;
} WClass;

typedef struct Wnd {
    uint16_t hwnd;
    int cls;
    uint32_t style;
    uint32_t exstyle;
    uint16_t parent;            /* WS_CHILD: parent; else the desktop */
    uint16_t owner;
    uint16_t id;
    uint16_t menu;
    uint32_t proc;
    uint16_t hinst;
    W16Rect wr;                 /* screen coordinates */
    W16Rect cr;
    uint8_t visible;            /* the window's own WS_VISIBLE */
    uint8_t disabled;
    uint8_t destroying;
    uint8_t painted_flag;       /* BeginPaint ran since the WM_PAINT was retrieved */
    uint8_t frame_on;           /* the frame is drawn active: DefWindowProc's WM_NCACTIVATE */
    uint8_t erase;              /* the update region still needs WM_ERASEBKGND */
    uint8_t erase_ps;           /* a synchronous erase returned 0: the next BeginPaint's fErase */
    uint8_t nc_pending;         /* the frame needs painting: the next BeginPaint sends WM_NCPAINT
                                   (a parent without WS_CLIPCHILDREN painted over it; RV4 P47-R2) */
    uint16_t cb_extra;
    uint8_t *extra;
    char *text;
    W16Rgn *upd;                /* update region (screen coordinates), NULL: empty */
    uint16_t own_dc;
    uint16_t child;             /* topmost child */
    uint16_t next;              /* next sibling below */
    uint16_t font;              /* WM_SETFONT of built-in windows */
    int16_t sb_min[2], sb_max[2], sb_pos[2];   /* SB_HORZ 0, SB_VERT 1 */
    int16_t sb_want[2];         /* DISPLAY-69 (F): the position a screen follow's range clamped (sb_held) */
    uint8_t sb_held[2];
    W16Rect normal;             /* the normal rectangle (screen) while minimized or maximized (P4-5) */
    W16Rect icon;               /* the icon's rectangle once it has been placed (icon_set) */
    uint8_t icon_set;
    uint8_t restore_max;        /* minimized from the maximized state */
    uint8_t owner_hid;          /* hidden by WM_SHOWWINDOW(FALSE, SW_PARENTCLOSING) */
    uint32_t serial;            /* OPT-DISPLAY-NATIVE-WINDOWS-01: the creation's number in the run (1, 2, ...): with the
                                   handle the window's identity for the presentation (W16qWnd.serial); never read by
                                   the emulation */
    uint8_t nf;                 /* NW-09d: frameless (nf_follow): the back end draws this top-level window's frame and
                                   caption as an OS window of its own, so here only its body counts */
    W16Rect nfi;                /* ... its body's insets from the window rectangle then (frame, caption) */
    W16Rect nfr;                /* ... its window rectangle at the last nf_follow */
} Wnd;

static WClass g_cls[MAX_CLASSES];
static Wnd *g_w[W16_HWND_COUNT];
static W16HandlePool g_pool;
static uint16_t g_desktop;
static uint32_t g_wnd_serial;            /* OPT-DISPLAY-NATIVE-WINDOWS-01: the last creation's serial (Wnd.serial) */
static uint16_t g_active;
static uint16_t g_focus;
static uint16_t g_capture;
static int g_app_active;
/* the last button down (double clicks, P4-1): message, window, hit-test code, time, position */
static uint16_t g_dbl_msg;
static uint16_t g_dbl_hwnd;
static int16_t g_dbl_hit;
static uint32_t g_dbl_time;
static int16_t g_dbl_x;
static int16_t g_dbl_y;
#define MAX_OVERLAYS 12
static W16Rect g_overlay[MAX_OVERLAYS];      /* open popup menus (P4-3; rule above) */
static int g_noverlay;
static uint16_t g_hilite_hwnd;               /* the window whose menu-bar item g_hilite is selected */
static int g_hilite;
static uint16_t g_sb_hwnd;                   /* the scroll bar being tracked (P4-4): window, bar, */
static int g_sb_bar;
static int g_sb_pressed;                     /* its pressed arrow (1, 2; 0 none) and */
static int g_sb_at;                          /* the dragged thumb's offset in the track (-1 none) */
static uint16_t g_box_hwnd;                  /* the window whose box g_box is pressed (P4-5): */
static int g_box;                            /* 1 minimize, 2 maximize */
static uint16_t g_sys_hwnd;                  /* the window whose system menu is selected (P4-5) */
static uint32_t g_validations;               /* update regions validated or dropped (P47b) */


/* ---- lookup -------------------------------------------------------------------------------- */

static Wnd *W(uint16_t h)
{
    if (!hpool_live(&g_pool, h)) {
        return NULL;
    }
    return g_w[(h - W16_HWND_FIRST) >> 1];
}

int w16_wnd_is_window(uint16_t hwnd)
{
    Wnd *w = W(hwnd);
    return w != NULL && !w->destroying;
}

static int name_eq(const char *a, const char *b)
{
    while (*a != '\0' && *b != '\0') {
        int ca = (unsigned char)*a;
        int cb = (unsigned char)*b;
        if (ca >= 'a' && ca <= 'z') {
            ca -= 32;
        }
        if (cb >= 'a' && cb <= 'z') {
            cb -= 32;
        }
        if (ca != cb) {
            return 0;
        }
        a++;
        b++;
    }
    return *a == *b;
}

static void read_str(vptr_t p, char *buf, uint32_t size)
{
    uint32_t i;
    for (i = 0; i + 1u < size; i++) {
        buf[i] = (char)mem_rd8(fp_add(p, i));
        if (buf[i] == '\0') {
            return;
        }
    }
    buf[i] = '\0';
}

static int find_class(const char *name)
{
    int i;
    for (i = 0; i < MAX_CLASSES; i++) {
        if (g_cls[i].used && name_eq(g_cls[i].name, name)) {
            return i;
        }
    }
    return -1;
}

static int is_top(const Wnd *w)
{
    return w->parent == g_desktop;
}

static uint16_t top_of(uint16_t h)
{
    Wnd *w = W(h);
    while (w != NULL && w->parent != g_desktop && w->parent != 0u) {
        h = w->parent;
        w = W(h);
    }
    return h;
}

/* whether the window and all its ancestors are visible and no ancestor is minimized (P4-5) */
static int shown(const Wnd *w)
{
    const Wnd *c = w;
    while (c != NULL && c->hwnd != g_desktop) {
        if (!c->visible || (c != w && (c->style & WS_MINIMIZE))) {
            return 0;
        }
        c = W(c->parent);
    }
    return 1;
}

static int state_of(const Wnd *w)
{
    return (w->style & WS_MINIMIZE) ? ST_MIN : (w->style & WS_MAXIMIZE) ? ST_MAX : ST_NORMAL;
}

/* a minimized window that the window manager draws: it has a class icon (P4-5) */
static int drawn_icon(const Wnd *w);

/* ---- procedures ---------------------------------------------------------------------------- */

int32_t w16_call_proc(uint32_t proc, uint32_t ra, uint16_t hwnd, uint16_t msg, uint16_t wParam,
                      uint32_t lParam)
{
    const DispEntry *e;
    uint16_t sp_before;
    int32_t r;
    if (VM_SEL(proc) == BUILTIN_SEL) {
        switch (VM_OFF(proc)) {
        case BI_DIALOG:
            return w16_dialog_proc(hwnd, msg, wParam, lParam);
        case BI_DESKTOP:
        case BI_DEFWND:
            return w16_DefWindowProc(hwnd, msg, wParam, (int32_t)lParam);
        case BI_CONTROL:
            return w16_control_proc(hwnd, msg, wParam, lParam);
        case BI_MSGBOX:
            return w16_msgbox_proc(hwnd, msg, wParam, lParam);        /* P4-6, user_msgbox.c */
        default:
            vm_fault(VM_FAULT_INTERNAL, proc, "unknown built-in procedure");
            return 0;
        }
    }
    e = disp_find(proc);
    if (e == NULL) {
        vm_fault(VM_FAULT_CALL, proc, "window procedure is not a known code pointer");
        return 0;
    }
    sp_before = cpu.sp;
    stk_push16(hwnd);
    stk_push16(msg);
    stk_push16(wParam);
    stk_push32(lParam);
    if (e->cls == DC_DLGPROC) {
        int16_t r16 = disp_call_DLGPROC(proc, ra, hwnd, msg, wParam, (int32_t)lParam);
        r = vm_s32(((uint32_t)cpu.dx << 16) | (uint16_t)r16);
    } else {
        r = disp_call_WNDPROC(proc, ra, hwnd, msg, wParam, (int32_t)lParam);
    }
    if (cpu.sp != sp_before) {
        vm_fault(VM_FAULT_STACK, proc, "window procedure did not pop its 10 argument bytes");
    }
    return r;
}

int32_t w16_send(uint16_t hwnd, uint16_t msg, uint16_t wParam, uint32_t lParam)
{
    Wnd *w = W(hwnd);
    if (w == NULL) {
        return 0;
    }
    return w16_call_proc(w->proc, W16_RA_WNDPROC, hwnd, msg, wParam, lParam);
}

/* ---- classes ----------------------------------------------------------------------------------- */

static int add_class(const char *name, uint16_t style, uint32_t proc, int16_t wnd_extra, int builtin)
{
    int i;
    for (i = 0; i < MAX_CLASSES; i++) {
        if (!g_cls[i].used) {
            memset(&g_cls[i], 0, sizeof g_cls[i]);
            g_cls[i].used = 1;
            strncpy(g_cls[i].name, name, sizeof g_cls[i].name - 1u);
            g_cls[i].style = style;
            g_cls[i].proc = proc;
            g_cls[i].wnd_extra = wnd_extra;
            g_cls[i].builtin = builtin;
            return i;
        }
    }
    return -1;
}

uint16_t w16_RegisterClass(vptr_t lpwc)
{
    char name[40];
    vptr_t pname = mem_rd32(fp_add(lpwc, 22u));
    int i;
    if (VM_SEL(pname) == 0u) {
        return 0;               /* integer atoms: the program registers names only */
    }
    read_str(pname, name, sizeof name);
    if (find_class(name) >= 0) {
        return 0;
    }
    i = add_class(name, mem_rd16(lpwc), mem_rd32(fp_add(lpwc, 2u)), mem_rds16(fp_add(lpwc, 8u)), BI_NONE);
    if (i < 0) {
        return 0;
    }
    g_cls[i].cls_extra = mem_rds16(fp_add(lpwc, 6u));
    g_cls[i].hinst = mem_rd16(fp_add(lpwc, 10u));
    g_cls[i].hicon = mem_rd16(fp_add(lpwc, 12u));
    g_cls[i].hcursor = mem_rd16(fp_add(lpwc, 14u));
    g_cls[i].hbr = mem_rd16(fp_add(lpwc, 16u));
    g_cls[i].menu_name = mem_rd32(fp_add(lpwc, 18u));
    return (uint16_t)(0xC000u + (uint16_t)i);
}

uint32_t w16_wnd_class_style(uint16_t hwnd)
{
    Wnd *w = W(hwnd);
    return w != NULL ? g_cls[w->cls].style : 0u;
}

uint16_t w16_wnd_class_brush(uint16_t hwnd)
{
    Wnd *w = W(hwnd);
    return w != NULL ? g_cls[w->cls].hbr : 0u;
}

uint16_t w16_wnd_own_dc(uint16_t hwnd)
{
    Wnd *w = W(hwnd);
    return w != NULL ? w->own_dc : 0u;
}

/* ---- geometry ------------------------------------------------------------------------------------ */

#define WS_EX_DLGMODALFRAME 0x00000001u

static int has_dlgframe(uint32_t style, uint32_t exstyle)
{
    return (exstyle & WS_EX_DLGMODALFRAME) != 0u || (style & (WS_DLGFRAME | WS_BORDER)) == WS_DLGFRAME;
}

/* frame width of a style: dialog frame, sizing frame, border or none */
static void frame_size(uint32_t style, uint32_t exstyle, int *bx, int *by)
{
    *bx = 0;
    *by = 0;
    if (has_dlgframe(style, exstyle)) {
        *bx = SM_CXDLGFRAME;
        *by = SM_CYDLGFRAME;
    } else if (style & WS_THICKFRAME) {
        *bx = SM_CXFRAME;
        *by = SM_CYFRAME;
    } else if (style & WS_BORDER) {
        *bx = 1;
        *by = 1;
    }
}

/* OPT-DISPLAY-NATIVE-MENU (host.h): the native menu shows the top-level windows' menus, so their bars are hidden */
static int g_native_bar;             /* applied */
static int g_native_want;            /* asked for by the back end */

/* OPT-DISPLAY-SYS75 (host.h, docs/system75-record.md): the Simulated Apple System 7 skin; the geometry stays
 * Windows 3.1's (the metrics, the parts and every hit test), only the chrome's pixels and its font change */
static int g_skin;                   /* applied */
static int g_skin_want;              /* asked for by the back end */

/* the chrome's face: Chicago under the skin, else the system font */
static int chrome_face(void)
{
    return g_skin ? W16_FONT_CHROME : w16_font_system_face();
}

/* the window shows its menu bar: a top-level window with a menu while the native menu does not show it */
static int bar_shown(const Wnd *w)
{
    return !(w->style & WS_CHILD) && w->menu != 0u && !g_native_bar;
}

/* non-client insets (left, top, right, bottom) of a window of this style */
static void nc_insets(uint32_t style, uint32_t exstyle, int menu, W16Rect *in)
{
    int bx;
    int by;
    frame_size(style, exstyle, &bx, &by);
    in->l = (int16_t)bx;
    in->r = (int16_t)bx;
    in->t = (int16_t)by;
    in->b = (int16_t)by;
    if ((style & WS_CAPTION) == WS_CAPTION) {
        in->t = (int16_t)(in->t + SM_CYCAPTION - 1);
    }
    if (!(style & WS_CHILD) && menu) {
        in->t = (int16_t)(in->t + SM_CYMENU);
    }
    if (style & WS_VSCROLL) {
        in->r = (int16_t)(in->r + SM_CXVSCROLL - 1);
    }
    if (style & WS_HSCROLL) {
        in->b = (int16_t)(in->b + SM_CYHSCROLL - 1);
    }
}

/* the client rectangle of the window rectangle (WM_NCCALCSIZE's default) */
static void calc_client(const Wnd *w, W16Rect *out)
{
    W16Rect in;
    W16Rect c = w->wr;
    if (w->style & WS_MINIMIZE) {
        *out = w->wr;                         /* an icon: no frame (P4-5) */
        return;
    }
    nc_insets(w->style, w->exstyle, bar_shown(w), &in);
    c.l = (int16_t)(c.l + in.l);
    c.t = (int16_t)(c.t + in.t);
    c.r = (int16_t)(c.r - in.r);
    c.b = (int16_t)(c.b - in.b);
    if (c.r < c.l) {
        c.r = c.l;
    }
    if (c.b < c.t) {
        c.b = c.t;
    }
    *out = c;
}

/* AdjustWindowRect: the window rectangle of a client rectangle (the dialog manager) */
void w16_wnd_adjust_rect(W16Rect *r, uint32_t style, uint32_t exstyle, int menu)
{
    W16Rect in;
    nc_insets(style, exstyle, menu, &in);
    r->l = (int16_t)(r->l - in.l);
    r->t = (int16_t)(r->t - in.t);
    r->r = (int16_t)(r->r + in.r);
    r->b = (int16_t)(r->b + in.b);
}

/* the client origin of the window's parent, in screen coordinates */
static void parent_origin(const Wnd *w, int32_t *x, int32_t *y)
{
    Wnd *p = W(w->parent);
    if ((w->style & WS_CHILD) && p != NULL) {
        *x = p->cr.l;
        *y = p->cr.t;
    } else {
        *x = 0;
        *y = 0;
    }
}

/* ---- NW-09d (docs/native-windows-record.md 15): frameless windows -------------------------------------------------
 * While the back end shows the CIVILIZATION window as its own (w16_native_map) and asks for it
 * (w16_native_frameless_fn), a top-level window whose frame and caption the back end draws as an OS window's (the OS
 * native windows: its title bar and border, sized for the screen, not scaled with the picture) is frameless here: only
 * its body (the window less its frame and caption) is drawn, hides the windows below and takes the mouse. Its frame
 * and caption rows show the windows below (the map) and a click there reaches them; the back end's own presses on a
 * frame part (its native caption or close button, given as the Win16 part's point) still reach the frame
 * (w16_native_part_token). Decided at the game's PeekMessage (nf_follow), never inside a w16 loop. */
int (*w16_native_frameless_fn)(uint16_t hwnd);
static int pt_in(const W16Rect *r, int x, int y);
static uint16_t g_nf_tok_h;              /* the back end's frame-part press: the window, its point and the mouse */
static int16_t g_nf_tok_x;               /* messages still to come there */
static int16_t g_nf_tok_y;
static int g_nf_tok_n;
static int g_nf_move;                    /* the message being routed is a move (it does not use the press) */

static void nf_body(const Wnd *w, W16Rect *b)
{
    b->l = (int16_t)(w->wr.l + w->nfi.l);
    b->t = (int16_t)(w->wr.t + w->nfi.t);
    b->r = (int16_t)(w->wr.r - w->nfi.r);
    b->b = (int16_t)(w->wr.b - w->nfi.b);
    if (b->r < b->l) {
        b->r = b->l;
    }
    if (b->b < b->t) {
        b->b = b->t;
    }
}

/* the rectangle window w hides of the windows below it */
static void nf_occludes(const Wnd *w, W16Rect *o)
{
    if (w->nf) {
        nf_body(w, o);
    } else {
        *o = w->wr;
    }
}

void w16_native_part_token(uint16_t hwnd, int16_t x, int16_t y, int n)
{
    g_nf_tok_h = hwnd;
    g_nf_tok_x = x;
    g_nf_tok_y = y;
    g_nf_tok_n = n;
}

int w16_native_frameless(uint16_t hwnd)
{
    const Wnd *w = W(hwnd);
    return w != NULL && w->nf != 0u;
}

/* the mouse at screen point (x, y) passes a frameless window w (outside its body, not the back end's part press) */
static int nf_passes(const Wnd *w, int x, int y)
{
    W16Rect body;
    if (!w->nf) {
        return 0;
    }
    nf_body(w, &body);
    if (pt_in(&body, x, y)) {
        return 0;
    }
    if (g_nf_tok_n > 0 && g_nf_tok_h == w->hwnd && x - g_nf_tok_x <= 2 && g_nf_tok_x - x <= 2 &&
        y - g_nf_tok_y <= 2 && g_nf_tok_y - y <= 2) {
        if (!g_nf_move) {
            g_nf_tok_n--;              /* a move there reaches the frame too, without using it */
        }
        return 0;
    }
    return 1;
}

/* the visible region of the window's rectangle `area` (screen coordinates) */
static void vis_region(const Wnd *w, const W16Rect *area, int clip_children, W16Rgn *out)
{
    W16Rect screen = { 0, 0, W16_SCREEN_W, W16_SCREEN_H };
    const Wnd *c;
    int k;
    rgn_set(out, area);
    rgn_and_rect(out, &screen);
    if (!shown(w)) {
        rgn_clear(out);
        return;
    }
    if (w->nf) {
        W16Rect body;
        nf_body(w, &body);
        rgn_and_rect(out, &body);      /* NW-09d: a frameless window draws nothing outside its body */
    }
    for (k = 0; k < g_noverlay; k++) {
        rgn_sub_rect(out, &g_overlay[k]);
    }
    /* ancestors' client areas */
    c = w;
    while (c->parent != g_desktop && c->parent != 0u) {
        const Wnd *p = W(c->parent);
        if (p == NULL) {
            break;
        }
        rgn_and_rect(out, &p->cr);
        c = p;
    }
    /* higher siblings at each level */
    c = w;
    while (c != NULL && c->hwnd != g_desktop) {
        const Wnd *p = W(c->parent);
        uint16_t s;
        int top = is_top(c);
        if (p == NULL) {
            break;
        }
        if (top || (c->style & WS_CLIPSIBLINGS)) {
            for (s = p->child; s != 0u && s != c->hwnd; s = W(s)->next) {
                const Wnd *sw = W(s);
                if (sw->visible) {
                    W16Rect o;
                    nf_occludes(sw, &o);   /* NW-09d: a frameless window's body only */
                    rgn_sub_rect(out, &o);
                }
            }
        }
        c = p;
    }
    if (clip_children) {
        uint16_t s;
        for (s = w->child; s != 0u; s = W(s)->next) {
            const Wnd *sw = W(s);
            if (sw->visible) {
                rgn_sub_rect(out, &sw->wr);
            }
        }
    }
}

int w16_wnd_client_vis(uint16_t hwnd, int32_t *ox, int32_t *oy, W16Rgn *vis)
{
    Wnd *w = W(hwnd);
    if (w == NULL) {
        return -1;
    }
    *ox = w->cr.l;
    *oy = w->cr.t;
    vis_region(w, &w->cr, (w->style & WS_CLIPCHILDREN) != 0u, vis);
    return 0;
}

/* ---- update regions ---------------------------------------------------------------------------- */

static void upd_add(Wnd *w, const W16Rect *screen_rect, int erase)
{
    W16Rect r;
    if (drawn_icon(w) || !w16_rect_intersect(&r, screen_rect, &w->cr)) {
        return;
    }
    if (w->upd == NULL) {
        w->upd = (W16Rgn *)host_alloc(sizeof *w->upd);
    }
    rgn_or_rect(w->upd, &r);
    if (erase) {
        w->erase = 1u;
    }
}

static void upd_clear(Wnd *w)
{
    if (w->upd != NULL) {
        rgn_clear(w->upd);
    }
    w->erase = 0u;
    w->erase_ps = 0u;
    g_validations++;
}

/* update regions validated or dropped so far (queue.c's undispatched-WM_PAINT rule, P47b) */
uint32_t w16_wnd_validations(void)
{
    return g_validations;
}

static int upd_empty(const Wnd *w)
{
    return w->upd == NULL || rgn_empty(w->upd);
}

/* SetWindowPos's synchronous erase (DoSyncPaint): a shown window whose update region still needs
 * erasing gets WM_ERASEBKGND at once, through a DC clipped to the update region; the region and
 * its WM_PAINT stay pending, and the next BeginPaint does not erase again (its fErase reports
 * whether WM_ERASEBKGND returned 0) */
static void sync_erase(uint16_t h)
{
    Wnd *w = W(h);
    uint16_t hdc;
    W16Dc *dc;
    int32_t r;
    if (w == NULL || !w->erase || upd_empty(w) || !shown(w)) {
        return;
    }
    hdc = w->own_dc != 0u ? w->own_dc : w16_dc_new_window(h, 0);
    dc = w16_dc(hdc);
    if (dc == NULL) {
        return;
    }
    if (dc->paint == NULL) {
        dc->paint = (W16Rgn *)host_alloc(sizeof *dc->paint);
    }
    rgn_copy(dc->paint, w->upd);
    dc->painting = 1u;
    w->erase = 0u;
    r = w16_send(h, WM_ERASEBKGND, hdc, 0u);
    dc = w16_dc(hdc);
    if (dc != NULL) {
        dc->painting = 0u;
        if (!dc->owndc) {
            w16_dc_free(hdc);
        }
    }
    w = W(h);
    if (w != NULL && !upd_empty(w)) {
        w->erase_ps = (uint8_t)(r == 0);
    }
}

/* ---- non-client painting (DefWindowProc WM_NCPAINT) ---------------------------------------- */

/* the non-client parts of a window (screen coordinates; empty rectangles when absent): `inner`
 * is the window rectangle less the frame, `cap` the caption rows (with the line below them), `sys`,
 * `min` and `max` the system-menu box and the minimize/maximize boxes in it, `bar` the menu bar,
 * `vbar`/`hbar` the standard scroll bars and `grow` the box where they meet */
typedef struct NcParts {
    W16Rect inner, cap, sys, min, max, bar, vbar, hbar, grow;
} NcParts;

static void nc_parts(const Wnd *w, NcParts *p)
{
    W16Rect none = { 0, 0, 0, 0 };
    int bx;
    int by;
    int16_t y;
    frame_size(w->style, w->exstyle, &bx, &by);
    p->inner = w->wr;
    p->inner.l = (int16_t)(p->inner.l + bx);
    p->inner.r = (int16_t)(p->inner.r - bx);
    p->inner.t = (int16_t)(p->inner.t + by);
    p->inner.b = (int16_t)(p->inner.b - by);
    p->cap = none;
    p->sys = none;
    p->min = none;
    p->max = none;
    p->bar = none;
    p->vbar = none;
    p->hbar = none;
    p->grow = none;
    if (w->style & WS_MINIMIZE) {
        p->inner = w->wr;                     /* an icon has no frame, caption, bar or boxes */
        return;
    }
    y = p->inner.t;
    if ((w->style & WS_CAPTION) == WS_CAPTION) {
        W16Rect box;
        p->cap = p->inner;
        p->cap.b = (int16_t)(y + SM_CYCAPTION - 1);
        y = p->cap.b;
        box = p->cap;
        box.b = (int16_t)(box.b - 1);                 /* above the line below the caption */
        if (w->style & WS_SYSMENU) {
            p->sys = box;
            p->sys.r = (int16_t)(box.l + SM_CXSIZE);
        }
        if (w->style & WS_MAXIMIZEBOX) {
            p->max = box;
            p->max.l = (int16_t)(box.r - SM_CXSIZE);
            box.r = p->max.l;
        }
        if (w->style & WS_MINIMIZEBOX) {
            p->min = box;
            p->min.l = (int16_t)(box.r - SM_CXSIZE);
        }
    }
    if (bar_shown(w)) {
        p->bar = p->inner;
        p->bar.t = y;
        p->bar.b = (int16_t)(y + SM_CYMENU);
    }
    if (w->style & WS_VSCROLL) {
        p->vbar.l = w->cr.r;
        p->vbar.r = p->inner.r;
        p->vbar.t = w->cr.t;
        p->vbar.b = w->cr.b;
    }
    if (w->style & WS_HSCROLL) {
        p->hbar.l = w->cr.l;
        p->hbar.r = w->cr.r;
        p->hbar.t = w->cr.b;
        p->hbar.b = p->inner.b;
    }
    if ((w->style & (WS_VSCROLL | WS_HSCROLL)) == (WS_VSCROLL | WS_HSCROLL)) {
        p->grow.l = w->cr.r;
        p->grow.r = p->inner.r;
        p->grow.t = w->cr.b;
        p->grow.b = p->inner.b;
    }
}


/* the OBS_DRAW event of the window manager's own drawing on the screen (draft A 3.3): hdc 0 */
#if CIV_OBSERVER
static void obs_screen_draw(uint16_t op, const W16Rect *changed, const W16Rect *rect)
{
    ObsDraw o;
    w16_obs_draw_init(&o, op, 0u, NULL, changed);
    o.rect = *rect;
    W16_OBS_DRAW(&o);
}
#define OBS_SCREEN_DRAW(op, changed, rect) obs_screen_draw((uint16_t)(op), (changed), (rect))
#else
#define OBS_SCREEN_DRAW(op, changed, rect) ((void)0)
#endif

/* MODERN-02a (docs/modern-provenance-design.md 4 "GDI", docs/modern-pack-format.md "chrome"; prov.h
 * "Chrome elements"): the window manager's drawing names the element it draws (nc_el, around the
 * drawing of a caption, a frame, a box, a bar, a scroll bar's part, an icon, the desktop, and the menu
 * loop's popups through w16_nc_element), and its direct screen fills then record CHROME(element, x, y)
 * with (x, y) inside the element's rectangle.  Outside a known element an index fill records
 * MATERIAL(v), and a dither (s7_dither) and an explicit-RGB fill (w16_nc_fill_rgb: the caller's colour
 * is not a material) NONE.  Chrome text records GLYPH through the font rasteriser (nc_text's target has
 * the screen's store) over the element's words.  The element is presentation state only: nothing the
 * core sees depends on it, and nothing is recorded while the switch is off. */
typedef struct NcEl {
    uint32_t el;                /* W16_CHROME_* (0: no element) */
    int32_t ox, oy;             /* the element's origin (screen) */
} NcEl;
static NcEl g_nc_el;

/* begin drawing element el whose rectangle starts at r (screen); returns the element it replaces */
static NcEl nc_el(uint32_t el, const W16Rect *r)
{
    NcEl old = g_nc_el;
    g_nc_el.el = el;
    g_nc_el.ox = r->l;
    g_nc_el.oy = r->t;
    return old;
}

static void nc_el_end(NcEl old)
{
    g_nc_el = old;
}

/* the provenance of a direct screen fill of p: the element's CHROME, else `word` */
static void nc_prov(const W16Rect *p, uint32_t word)
{
    if (!w16_prov_on) {
        return;
    }
    if (g_nc_el.el != W16_CHROME_NONE) {
        w16_prov_screen_chrome(p, g_nc_el.el, g_nc_el.ox, g_nc_el.oy);
    } else {
        w16_prov_screen_fill(p, word);
    }
}

static void nc_fill_w(const W16Rgn *vis, const W16Rect *r, uint8_t v, uint32_t word)
{
    uint8_t *scr = w16_screen();
    int i;
    for (i = 0; i < vis->n; i++) {
        W16Rect p;
        int32_t y;
        if (!w16_rect_intersect(&p, &vis->r[i], r)) {
            continue;
        }
        for (y = p.t; y < p.b; y++) {
            memset(scr + y * W16_SCREEN_W + p.l, v, (size_t)(p.r - p.l));
        }
        nc_prov(&p, word);
        w16_screen_dirty(&p);
        OBS_SCREEN_DRAW(OBS_OP_NC_PAINT, &p, r);
    }
}

static void nc_fill(const W16Rgn *vis, const W16Rect *r, uint8_t v)
{
    nc_fill_w(vis, r, v, w16_prov_material(v));
}

/* the current element's provenance over vis inside r without drawing: pixels an earlier fill drew that belong
 * to this element (a part drawn over a larger part's fill) */
static void nc_mark(const W16Rgn *vis, const W16Rect *r)
{
    int i;
    if (!w16_prov_on || g_nc_el.el == W16_CHROME_NONE) {
        return;
    }
    for (i = 0; i < vis->n; i++) {
        W16Rect p;
        if (w16_rect_intersect(&p, &vis->r[i], r)) {
            w16_prov_screen_chrome(&p, g_nc_el.el, g_nc_el.ox, g_nc_el.oy);
        }
    }
}

void w16_nc_element(uint32_t element, const W16Rect *r)
{
    W16Rect none = { 0, 0, 0, 0 };
    (void)nc_el(element, r != NULL ? r : &none);
}

static void nc_frame(const W16Rgn *vis, const W16Rect *r, int width, uint8_t v)
{
    W16Rect e;
    e = *r;
    e.b = (int16_t)(r->t + width);
    nc_fill(vis, &e, v);
    e = *r;
    e.t = (int16_t)(r->b - width);
    nc_fill(vis, &e, v);
    e = *r;
    e.r = (int16_t)(r->l + width);
    nc_fill(vis, &e, v);
    e = *r;
    e.l = (int16_t)(r->r - width);
    nc_fill(vis, &e, v);
}

/* the frame colours as explicit RGB values, matched to the static colours (Windows 3.1 default
 * scheme, platform fact (inferred); choice of the exact pixels, FIDELITY F26) */
#define RGB_BLACK 0x000000u
#define RGB_LTGRAY 0xC0C0C0u
#define RGB_DKBLUE 0x800000u      /* (0,0,128): COLOR_ACTIVECAPTION */
#define RGB_WHITE 0xFFFFFFu       /* COLOR_INACTIVECAPTION, COLOR_MENU, COLOR_BTNHIGHLIGHT */
#define RGB_DKGRAY 0x808080u      /* COLOR_BTNSHADOW, COLOR_GRAYTEXT */
#define RGB_HILITE 0x800000u      /* COLOR_HIGHLIGHT (0,0,128) */

/* ---- non-client drawing kit (P4-2) ---- */

static uint8_t phys_rgb(uint32_t rgb)
{
    return w16_color_phys(NULL, rgb);
}

static void nc_rect_w(const W16Rgn *vis, int l, int t, int r, int b, uint8_t v, uint32_t word)
{
    W16Rect e;
    if (r <= l || b <= t) {
        return;
    }
    e.l = (int16_t)l;
    e.t = (int16_t)t;
    e.r = (int16_t)r;
    e.b = (int16_t)b;
    nc_fill_w(vis, &e, v, word);
}

static void nc_rect(const W16Rgn *vis, int l, int t, int r, int b, uint8_t v)
{
    nc_rect_w(vis, l, t, r, b, v, w16_prov_material(v));
}

/* a raised button: light grey face, white top and left, dark grey bottom and right */
static void nc_button(const W16Rgn *vis, const W16Rect *r)
{
    nc_rect(vis, r->l, r->t, r->r, r->b, phys_rgb(RGB_LTGRAY));
    nc_rect(vis, r->l, r->t, r->r - 1, r->t + 1, phys_rgb(RGB_WHITE));
    nc_rect(vis, r->l, r->t, r->l + 1, r->b - 1, phys_rgb(RGB_WHITE));
    nc_rect(vis, r->l, r->b - 1, r->r, r->b, phys_rgb(RGB_DKGRAY));
    nc_rect(vis, r->r - 1, r->t, r->r, r->b, phys_rgb(RGB_DKGRAY));
}

/* a black triangle of `size` rows centred in r and clipped to it, pointing up (0), down (1), left
 * (2) or right (3) */
static void nc_triangle(const W16Rgn *vis, const W16Rect *r, int dir, int size)
{
    int cx = (r->l + r->r) / 2;
    int cy = (r->t + r->b) / 2;
    uint8_t black = phys_rgb(RGB_BLACK);
    W16Rgn *c = (W16Rgn *)host_alloc(sizeof *c);
    int i;
    rgn_copy(c, vis);
    rgn_and_rect(c, r);
    for (i = 0; i < size; i++) {
        int k = dir == 0 || dir == 2 ? i : size - 1 - i;     /* half-width of line i */
        int off = i - size / 2;
        if (dir <= 1) {
            nc_rect(c, cx - k, cy + off, cx + k + 1, cy + off + 1, black);
        } else {
            nc_rect(c, cx + off, cy - k, cx + off + 1, cy + k + 1, black);
        }
    }
    host_free(c);
}

/* a minimize / maximize box in r: raised, or pressed (flat face, dark grey top and left lines, the
 * glyph one pixel down and right; P4-5, choice); glyph 0 up, 1 down, 2 the restore triangles */
static void nc_box(const W16Rgn *vis, const W16Rect *r, int pressed, int glyph)
{
    W16Rgn *c = (W16Rgn *)host_alloc(sizeof *c);
    W16Rect m = *r;
    rgn_copy(c, vis);
    rgn_and_rect(c, r);
    if (pressed) {
        nc_rect(c, m.l, m.t, m.r, m.b, phys_rgb(RGB_LTGRAY));
        nc_rect(c, m.l, m.t, m.r, m.t + 1, phys_rgb(RGB_DKGRAY));
        nc_rect(c, m.l, m.t, m.l + 1, m.b, phys_rgb(RGB_DKGRAY));
        m.l++;
        m.t++;
        m.r++;
        m.b++;
    } else {
        nc_button(c, &m);
    }
    if (glyph == 2) {
        W16Rect up = m;
        W16Rect down = m;
        up.b = (int16_t)((m.t + m.b) / 2);
        down.t = up.b;
        nc_triangle(c, &up, 0, 3);
        nc_triangle(c, &down, 1, 3);
    } else {
        nc_triangle(c, &m, glyph, 4);
    }
    host_free(c);
}

/* text in the system font at (x, y) (screen), clipped to vis and `clip`; returns its width */
static int32_t nc_text(const W16Rgn *vis, const W16Rect *clip, int32_t x, int32_t y,
                       const char *str, int n, uint8_t fg)
{
    W16Target *t = (W16Target *)host_alloc(sizeof *t);
    W16Rect changed;
    int32_t width;
    memset(t, 0, sizeof *t);
    t->s.px = w16_screen();
    t->s.w = W16_SCREEN_W;
    t->s.h = W16_SCREEN_H;
    t->s.stride = W16_SCREEN_W;
    t->s.prov = w16_prov_screen_store();      /* MODERN-02a: GLYPH (NULL while the switch is off) */
    t->s.pstride = W16_SCREEN_W;
    t->screen = 1;
    rgn_copy(&t->clip, vis);
    rgn_and_rect(&t->clip, clip);
    width = w16_font_text(t, chrome_face(), x, y, (const uint8_t *)str, n, 0, fg, 0u, &changed);
    if (!w16_rect_empty(&changed)) {
        W16Rect d;
        if (w16_rect_intersect(&d, &changed, clip)) {
            w16_screen_dirty(&d);
            OBS_SCREEN_DRAW(OBS_OP_NC_PAINT, &d, clip);
        }
    }
    host_free(t);
    return width;
}

/* a menu item's display text: the text before a tab with '&' removed ("&&" gives '&'); *mn is the
 * index of the underlined character (-1: none) */
static int menu_display(const char *raw, char *out, int max, int *mn)
{
    int n = 0;
    int i;
    *mn = -1;
    for (i = 0; raw[i] != '\0' && raw[i] != '\t' && n + 1 < max; i++) {
        if (raw[i] == '&') {
            if (raw[i + 1] == '&') {
                out[n++] = '&';
                i++;
            } else if (raw[i + 1] != '\0' && raw[i + 1] != '\t' && *mn < 0) {
                *mn = n;
            }
            continue;
        }
        out[n++] = raw[i];
    }
    out[n] = '\0';
    return n;
}

#define MENU_PAD 8                 /* the menu bar's item margin (choice, FIDELITY F26) */

/* the bar item rectangles of a top-level window's menu (screen coordinates); returns the count */
static int menu_bar_rects(const Wnd *w, const W16Rect *bar, W16Rect *out, int max)
{
    int face = chrome_face();
    int x = bar->l;
    int k;
    for (k = 0; k < max; k++) {
        const char *raw = w16_menu_item_text(w->menu, (uint16_t)k, 0x0400u /* MF_BYPOSITION */);
        char disp[64];
        int mn;
        int n;
        int32_t tw;
        if (raw == NULL) {
            break;
        }
        n = menu_display(raw, disp, (int)sizeof disp, &mn);
        tw = w16_font_width(face, (const uint8_t *)disp, n);
        out[k].l = (int16_t)x;
        out[k].r = (int16_t)(x + MENU_PAD + tw + MENU_PAD);
        out[k].t = bar->t;
        out[k].b = (int16_t)(bar->b - 1);
        x = out[k].r;
    }
    return k;
}

/* menu text with its mnemonic underlined, starting at (x, y) */
static void nc_menu_text(const W16Rgn *vis, const W16Rect *clip, int32_t x, int32_t y,
                         const char *raw, uint8_t fg)
{
    int face = chrome_face();
    char disp[64];
    int mn;
    int n = menu_display(raw, disp, (int)sizeof disp, &mn);
    (void)nc_text(vis, clip, x, y, disp, n, fg);
    if (mn >= 0 && !g_skin) {                 /* System 7 menus underline no mnemonic */
        int32_t ux = x + w16_font_width(face, (const uint8_t *)disp, mn);
        int32_t uw = w16_font_width(face, (const uint8_t *)disp + mn, 1);
        int32_t uy = y + w16_font_ascent(face) + 1;
        W16Rgn *c = (W16Rgn *)host_alloc(sizeof *c);
        rgn_copy(c, vis);
        rgn_and_rect(c, clip);
        nc_rect(c, (int)ux, (int)uy, (int)(ux + uw), (int)uy + 1, fg);
        host_free(c);
    }
}

static void draw_menu_bar(const Wnd *w, const W16Rgn *vis, const W16Rect *bar)
{
    W16Rect items[48];
    int face = chrome_face();
    int n;
    int k;
    NcEl el = nc_el(W16_CHROME_MENUBAR, bar);           /* MODERN-02a */
    nc_rect(vis, bar->l, bar->t, bar->r, bar->b - 1, phys_rgb(RGB_WHITE));
    nc_rect(vis, bar->l, bar->b - 1, bar->r, bar->b, phys_rgb(RGB_BLACK));
    n = menu_bar_rects(w, bar, items, 48);
    for (k = 0; k < n; k++) {
        const char *raw = w16_menu_item_text(w->menu, (uint16_t)k, 0x0400u);
        int flags = w16_menu_item_flags(w->menu, (uint16_t)k, 0x0400u);
        int sel = g_hilite_hwnd == w->hwnd && g_hilite == k;
        uint8_t fg = phys_rgb((flags & 0x0001) ? RGB_DKGRAY : sel ? RGB_WHITE : RGB_BLACK); /* MF_GRAYED */
        W16Rect clip = items[k];
        int32_t y = items[k].t + ((items[k].b - items[k].t) - w16_font_height(face)) / 2;
        if (clip.r > bar->r) {
            clip.r = bar->r;
        }
        if (sel) {
            (void)nc_el(W16_CHROME_MENUBAR_HILITE, &clip);
            nc_rect(vis, clip.l, clip.t, clip.r, clip.b, phys_rgb(g_skin ? RGB_BLACK : RGB_HILITE));
        }
        nc_menu_text(vis, &clip, items[k].l + MENU_PAD, y, raw, fg);
        (void)nc_el(W16_CHROME_MENUBAR, bar);
    }
    nc_el_end(el);
}

/* the parts of a standard scroll bar (screen coordinates): the whole bar, the two arrow
 * buttons, the track between them and the thumb (empty when there is no room) */
typedef struct BarParts {
    W16Rect all, a1, a2, track, thumb;
    int vert;
} BarParts;

static void bar_parts(const Wnd *w, const NcParts *p, int fnBar, BarParts *b)
{
    int vert = fnBar == 1;
    W16Rect r = vert ? p->vbar : p->hbar;
    int len;
    int lo;
    int hi;
    memset(b, 0, sizeof *b);
    b->vert = vert;
    b->all = r;
    if (w16_rect_empty(&r)) {
        return;
    }
    /* the content after the black line next to the client area */
    if (vert) {
        r.l = (int16_t)(r.l + 1);
        lo = r.t;
        hi = r.b;
    } else {
        r.t = (int16_t)(r.t + 1);
        lo = r.l;
        hi = r.r;
    }
    b->a1 = r;
    b->a2 = r;
    b->track = r;
    if (vert) {
        b->a1.b = (int16_t)(lo + 15 < hi ? lo + 15 : hi);
        b->a2.t = (int16_t)(hi - 15 > lo ? hi - 15 : lo);
        b->track.t = (int16_t)(lo + 16);
        b->track.b = (int16_t)(hi - 16);
    } else {
        b->a1.r = (int16_t)(lo + 15 < hi ? lo + 15 : hi);
        b->a2.l = (int16_t)(hi - 15 > lo ? hi - 15 : lo);
        b->track.l = (int16_t)(lo + 16);
        b->track.r = (int16_t)(hi - 16);
    }
    len = vert ? b->track.b - b->track.t : b->track.r - b->track.l;
    if (len >= 16) {
        int32_t range = (int32_t)w->sb_max[fnBar] - w->sb_min[fnBar];
        int32_t at = range > 0 ? (int32_t)(((int64_t)(len - 16) * (w->sb_pos[fnBar] - w->sb_min[fnBar])) / range) : 0;
        if (g_sb_hwnd == w->hwnd && g_sb_bar == fnBar && g_sb_at >= 0) {
            at = g_sb_at < len - 16 ? g_sb_at : len - 16;     /* dragged (P4-4) */
        }
        b->thumb = b->track;
        if (vert) {
            b->thumb.t = (int16_t)(b->track.t + at);
            b->thumb.b = (int16_t)(b->thumb.t + 16);
        } else {
            b->thumb.l = (int16_t)(b->track.l + at);
            b->thumb.r = (int16_t)(b->thumb.l + 16);
        }
    } else {
        b->track.r = b->track.l;               /* no track and no thumb */
    }
}

/* ---- the System 7 skin's kit (OPT-DISPLAY-SYS75-03): the System 7 look in black, white and the static greys;
 * the pixels are choices after the documented look (docs/system75-record.md) ---- */

#define S7_BOX 11                  /* the close, zoom and collapse boxes, square */
#define S7_STRIPES 6               /* an active title bar's lines, every second row */
#define S7_GAP 6                   /* white beside the title */

/* the pattern rows ('#' set) at (x, y) in v: dir 0 as written, 1 upside down, 2 transposed (rows become columns),
 * 3 transposed and mirrored */
static void s7_glyph(const W16Rgn *vis, int x, int y, const char *const *rows, int nrows, int dir, uint8_t v)
{
    int i;
    for (i = 0; i < nrows; i++) {
        int ri = dir == 1 || dir == 3 ? nrows - 1 - i : i;
        int j;
        for (j = 0; rows[i][j] != '\0'; j++) {
            if (rows[i][j] != '#') {
                continue;
            }
            if (dir <= 1) {
                nc_rect(vis, x + j, y + ri, x + j + 1, y + ri + 1, v);
            } else {
                nc_rect(vis, x + ri, y + j, x + ri + 1, y + j + 1, v);
            }
        }
    }
}

/* a 50% dither of black and white in r, by the screen's own parity (it stays put when the window moves by one) */
static void s7_dither(const W16Rgn *vis, const W16Rect *r)
{
    uint8_t *scr = w16_screen();
    uint8_t black = phys_rgb(RGB_BLACK);
    uint8_t white = phys_rgb(RGB_WHITE);
    int i;
    for (i = 0; i < vis->n; i++) {
        W16Rect p;
        int32_t y;
        if (!w16_rect_intersect(&p, &vis->r[i], r)) {
            continue;
        }
        for (y = p.t; y < p.b; y++) {
            uint8_t *row = scr + y * W16_SCREEN_W;
            int32_t x;
            for (x = p.l; x < p.r; x++) {
                row[x] = ((x + y) & 1) != 0 ? black : white;
            }
        }
        nc_prov(&p, W16_PROV_NONE);           /* MODERN-02a: the element's, else a dither's NONE */
        w16_screen_dirty(&p);
        OBS_SCREEN_DRAW(OBS_OP_NC_PAINT, &p, r);
    }
}

/* the scroll arrow pointing up, outlined, and pressed (filled) */
static const char *const s7_arrow[8] = {
    "....#....", "...#.#...", "..#...#..", ".#.....#.", "###...###", "..#...#..", "..#...#..", "..#####.."
};
static const char *const s7_arrow_on[8] = {
    "....#....", "...###...", "..#####..", ".#######.", "#########", "..#####..", "..#####..", "..#####.."
};

/* the title bar's boxes: close (the system menu's box), zoom (maximize) and collapse (minimize; WindowShade's
 * role, a choice: System 7 draws no box for it) */
static const char *const s7_close[S7_BOX] = {
    "###########", "#.........#", "#.........#", "#.........#", "#.........#", "#.........#", "#.........#",
    "#.........#", "#.........#", "#.........#", "###########"
};
static const char *const s7_zoom[S7_BOX] = {
    "###########", "#.....#...#", "#.....#...#", "#.....#...#", "#.....#...#", "#.....#...#", "#######...#",
    "#.........#", "#.........#", "#.........#", "###########"
};
static const char *const s7_collapse[S7_BOX] = {
    "###########", "#.........#", "#.........#", "#.........#", "#.........#", "###########", "#.........#",
    "#.........#", "#.........#", "#.........#", "###########"
};

/* a title-bar box centred in r with a white column on each side; pressed: its inside black */
static void s7_box(const W16Rgn *vis, const W16Rect *r, const char *const *img, int pressed)
{
    int x0 = r->l + ((r->r - r->l) - S7_BOX) / 2;
    int y0 = r->t + ((r->b - r->t) - S7_BOX) / 2;
    uint8_t black = phys_rgb(RGB_BLACK);
    nc_rect(vis, x0 - 1, y0 - 1, x0 + S7_BOX + 1, y0 + S7_BOX + 1, phys_rgb(RGB_WHITE));
    s7_glyph(vis, x0, y0, img, S7_BOX, 0, black);
    if (pressed) {
        nc_rect(vis, x0 + 1, y0 + 1, x0 + S7_BOX - 1, y0 + S7_BOX - 1, black);
    }
}

/* the title bar: white with the line below; active: six lines across, broken by the boxes and the title, black
 * text; inactive: plain, no boxes, grey text */
static void s7_caption(const Wnd *w, const W16Rgn *vis, const NcParts *p, int active)
{
    W16Rect box = p->cap;
    W16Rect text = p->cap;
    uint8_t black = phys_rgb(RGB_BLACK);
    uint8_t white = phys_rgb(RGB_WHITE);
    int face = chrome_face();
    int n = (int)strlen(w->text != NULL ? w->text : "");
    int32_t tx = 0;
    int32_t tw = 0;
    NcEl el = nc_el(active ? W16_CHROME_CAPTION_ACTIVE : W16_CHROME_CAPTION_INACTIVE, &p->cap);   /* MODERN-02a */
    box.b = (int16_t)(box.b - 1);
    nc_rect(vis, box.l, box.t, box.r, box.b, white);
    nc_rect(vis, box.l, box.b, box.r, box.b + 1, black);
    text.b = box.b;
    if (!w16_rect_empty(&p->sys)) {
        text.l = p->sys.r;
    }
    if (!w16_rect_empty(&p->max)) {
        text.r = p->max.l;
    }
    if (!w16_rect_empty(&p->min)) {
        text.r = p->min.l;
    }
    if (n > 0 && text.r > text.l) {
        tw = w16_font_width(face, (const uint8_t *)w->text, n);
        tx = text.l + ((text.r - text.l) - tw) / 2;
        if (tx < text.l) {
            tx = text.l;
        }
    }
    if (active) {
        int y0 = box.t + ((box.b - box.t) - (2 * S7_STRIPES - 1)) / 2;
        int k;
        for (k = 0; k < S7_STRIPES; k++) {
            nc_rect(vis, box.l + 2, y0 + 2 * k, box.r - 2, y0 + 2 * k + 1, black);
        }
        if (n > 0 && text.r > text.l) {
            int32_t l = tx - S7_GAP > text.l ? tx - S7_GAP : text.l;
            int32_t r = tx + tw + S7_GAP < text.r ? tx + tw + S7_GAP : text.r;
            nc_rect(vis, (int)l, y0, (int)r, y0 + 2 * S7_STRIPES - 1, white);
        }
        /* MODERN-02a: each box its element over its rectangle (the stripes drawn there first) */
        if (!w16_rect_empty(&p->sys)) {
            (void)nc_el(g_sys_hwnd == w->hwnd ? W16_CHROME_SYSBOX_OPEN : W16_CHROME_SYSBOX, &p->sys);
            nc_mark(vis, &p->sys);
            s7_box(vis, &p->sys, s7_close, g_sys_hwnd == w->hwnd);
        }
        if (!w16_rect_empty(&p->max)) {
            int pr = g_box_hwnd == w->hwnd && g_box == 2;
            (void)nc_el((w->style & WS_MAXIMIZE) ? (pr ? W16_CHROME_RESTOREBOX_PRESSED : W16_CHROME_RESTOREBOX)
                                                 : (pr ? W16_CHROME_MAXBOX_PRESSED : W16_CHROME_MAXBOX),
                        &p->max);
            nc_mark(vis, &p->max);
            s7_box(vis, &p->max, s7_zoom, pr);
        }
        if (!w16_rect_empty(&p->min)) {
            int pr = g_box_hwnd == w->hwnd && g_box == 1;
            (void)nc_el(pr ? W16_CHROME_MINBOX_PRESSED : W16_CHROME_MINBOX, &p->min);
            nc_mark(vis, &p->min);
            s7_box(vis, &p->min, s7_collapse, pr);
        }
        (void)nc_el(active ? W16_CHROME_CAPTION_ACTIVE : W16_CHROME_CAPTION_INACTIVE, &p->cap);
    }
    if (n > 0 && text.r > text.l) {
        int32_t y = text.t + ((text.b - text.t) - w16_font_height(face)) / 2;
        (void)nc_text(vis, &text, tx, y, w->text, n, phys_rgb(active ? RGB_BLACK : RGB_DKGRAY));
    }
    nc_el_end(el);
}

/* a scroll bar: the same parts and lines; white arrow boxes with outlined arrows (filled while pressed), the track
 * dithered, a white thumb */
/* MODERN-02a: a scroll bar's chrome elements (prov.h): the track under the whole bar, arrow k (1 up or left,
 * 2 down or right), the thumb */
static uint32_t sb_el_arrow(int vert, int k, int pressed)
{
    if (vert) {
        return k == 1 ? (pressed ? W16_CHROME_VSCROLL_UP_PRESSED : W16_CHROME_VSCROLL_UP)
                      : (pressed ? W16_CHROME_VSCROLL_DOWN_PRESSED : W16_CHROME_VSCROLL_DOWN);
    }
    return k == 1 ? (pressed ? W16_CHROME_HSCROLL_LEFT_PRESSED : W16_CHROME_HSCROLL_LEFT)
                  : (pressed ? W16_CHROME_HSCROLL_RIGHT_PRESSED : W16_CHROME_HSCROLL_RIGHT);
}

static void s7_scroll_bar(const Wnd *w, const W16Rgn *vis, const BarParts *b, int fnBar)
{
    uint8_t black = phys_rgb(RGB_BLACK);
    uint8_t white = phys_rgb(RGB_WHITE);
    int k;
    (void)nc_el(b->vert ? W16_CHROME_VSCROLL_TRACK : W16_CHROME_HSCROLL_TRACK, &b->all);   /* MODERN-02a */
    nc_rect(vis, b->all.l, b->all.t, b->all.r, b->all.b, white);
    s7_dither(vis, &b->track);
    if (b->vert) {
        nc_rect(vis, b->all.l, b->all.t, b->all.l + 1, b->all.b, black);
        nc_rect(vis, b->a1.l, b->a1.b, b->a1.r, b->a1.b + 1, black);
        nc_rect(vis, b->a2.l, b->a2.t - 1, b->a2.r, b->a2.t, black);
    } else {
        nc_rect(vis, b->all.l, b->all.t, b->all.r, b->all.t + 1, black);
        nc_rect(vis, b->a1.r, b->a1.t, b->a1.r + 1, b->a1.b, black);
        nc_rect(vis, b->a2.l - 1, b->a2.t, b->a2.l, b->a2.b, black);
    }
    for (k = 1; k <= 2; k++) {
        const W16Rect *a = k == 1 ? &b->a1 : &b->a2;
        int dir = b->vert ? (k == 1 ? 0 : 1) : (k == 1 ? 2 : 3);
        int pressed = g_sb_hwnd == w->hwnd && g_sb_bar == fnBar && g_sb_pressed == k;
        int gw = b->vert ? 9 : 8;
        int gh = b->vert ? 8 : 9;
        (void)nc_el(sb_el_arrow(b->vert, k, pressed), a);   /* MODERN-02a: the arrow's box and glyph */
        nc_mark(vis, a);
        s7_glyph(vis, a->l + ((a->r - a->l) - gw) / 2, a->t + ((a->b - a->t) - gh) / 2, pressed ? s7_arrow_on : s7_arrow,
                 8, dir, black);
    }
    if (!w16_rect_empty(&b->thumb)) {
        const W16Rect *t = &b->thumb;
        (void)nc_el(b->vert ? W16_CHROME_VSCROLL_THUMB : W16_CHROME_HSCROLL_THUMB, t);
        nc_rect(vis, t->l, t->t, t->r, t->b, white);
        if (b->vert) {
            nc_rect(vis, t->l, t->t, t->r, t->t + 1, black);
            nc_rect(vis, t->l, t->b - 1, t->r, t->b, black);
        } else {
            nc_rect(vis, t->l, t->t, t->l + 1, t->b, black);
            nc_rect(vis, t->r - 1, t->t, t->r, t->b, black);
        }
    }
}

/* the box where the two bars meet: white inside the bars' lines; a sizable window's two squares (choice after
 * System 7's size box) */
static const char *const s7_size[10] = {
    "######....", "#....#....", "#....#....", "#....#####", "#....#...#", "######...#", "...#.....#", "...#.....#",
    "...#.....#", "...#######"
};

static void s7_grow(const Wnd *w, const W16Rgn *vis, const W16Rect *g)
{
    uint8_t black = phys_rgb(RGB_BLACK);
    NcEl el = nc_el(W16_CHROME_SIZEBOX, g);           /* MODERN-02a */
    nc_rect(vis, g->l, g->t, g->r, g->b, phys_rgb(RGB_WHITE));
    nc_rect(vis, g->l, g->t, g->l + 1, g->b, black);
    nc_rect(vis, g->l, g->t, g->r, g->t + 1, black);
    if (w->style & WS_THICKFRAME) {
        s7_glyph(vis, g->l + 3, g->t + 3, s7_size, 10, 0, black);
    }
    nc_el_end(el);
}

static void draw_scroll_bar(const Wnd *w, const W16Rgn *vis_in, const NcParts *p, int fnBar)
{
    BarParts b;
    uint8_t black = phys_rgb(RGB_BLACK);
    W16Rgn *vis;
    NcEl el;
    bar_parts(w, p, fnBar, &b);
    if (w16_rect_empty(&b.all)) {
        return;
    }
    vis = (W16Rgn *)host_alloc(sizeof *vis);          /* every part stays inside the bar */
    rgn_copy(vis, vis_in);
    rgn_and_rect(vis, &b.all);
    el = g_nc_el;                                     /* MODERN-02a: restored after the parts */
    if (g_skin) {
        s7_scroll_bar(w, vis, &b, fnBar);
        nc_el_end(el);
        host_free(vis);
        return;
    }
    (void)nc_el(b.vert ? W16_CHROME_VSCROLL_TRACK : W16_CHROME_HSCROLL_TRACK, &b.all);
    nc_rect(vis, b.all.l, b.all.t, b.all.r, b.all.b, phys_rgb(RGB_LTGRAY));
    if (b.vert) {
        nc_rect(vis, b.all.l, b.all.t, b.all.l + 1, b.all.b, black);
        nc_rect(vis, b.a1.l, b.a1.b, b.a1.r, b.a1.b + 1, black);
        nc_rect(vis, b.a2.l, b.a2.t - 1, b.a2.r, b.a2.t, black);
    } else {
        nc_rect(vis, b.all.l, b.all.t, b.all.r, b.all.t + 1, black);
        nc_rect(vis, b.a1.r, b.a1.t, b.a1.r + 1, b.a1.b, black);
        nc_rect(vis, b.a2.l - 1, b.a2.t, b.a2.l, b.a2.b, black);
    }
    {
        int k;
        for (k = 1; k <= 2; k++) {
            W16Rect a = k == 1 ? b.a1 : b.a2;
            int dir = b.vert ? (k == 1 ? 0 : 1) : (k == 1 ? 2 : 3);
            (void)nc_el(sb_el_arrow(b.vert, k, g_sb_hwnd == w->hwnd && g_sb_bar == fnBar && g_sb_pressed == k),
                        &a);
            if (g_sb_hwnd == w->hwnd && g_sb_bar == fnBar && g_sb_pressed == k) {
                /* pressed (P4-4, choice): flat face, dark grey top and left, the triangle one pixel
                 * down and right */
                nc_rect(vis, a.l, a.t, a.r, a.b, phys_rgb(RGB_LTGRAY));
                nc_rect(vis, a.l, a.t, a.r, a.t + 1, phys_rgb(RGB_DKGRAY));
                nc_rect(vis, a.l, a.t, a.l + 1, a.b, phys_rgb(RGB_DKGRAY));
                a.l++;
                a.t++;
                a.r++;
                a.b++;
                nc_triangle(vis, &a, dir, 4);
            } else {
                nc_button(vis, &a);
                nc_triangle(vis, &a, dir, 4);
            }
        }
    }
    if (!w16_rect_empty(&b.thumb)) {
        W16Rect in = b.thumb;
        (void)nc_el(b.vert ? W16_CHROME_VSCROLL_THUMB : W16_CHROME_HSCROLL_THUMB, &b.thumb);
        if (b.vert) {
            nc_rect(vis, in.l, in.t, in.r, in.t + 1, black);
            nc_rect(vis, in.l, in.b - 1, in.r, in.b, black);
            in.t = (int16_t)(in.t + 1);
            in.b = (int16_t)(in.b - 1);
        } else {
            nc_rect(vis, in.l, in.t, in.l + 1, in.b, black);
            nc_rect(vis, in.r - 1, in.t, in.r, in.b, black);
            in.l = (int16_t)(in.l + 1);
            in.r = (int16_t)(in.r - 1);
        }
        nc_button(vis, &in);
    }
    nc_el_end(el);
    host_free(vis);
}

static void draw_caption(const Wnd *w, const W16Rgn *vis, const NcParts *p, uint8_t caption,
                         int active)
{
    W16Rect box = p->cap;
    W16Rect text = p->cap;
    uint8_t black = phys_rgb(RGB_BLACK);
    int face = chrome_face();
    int n;
    int32_t tw;
    NcEl el;
    if (g_skin) {
        s7_caption(w, vis, p, active);
        return;
    }
    /* MODERN-02a: the caption element, its boxes their own (prov.h "Chrome elements") */
    el = nc_el(active ? W16_CHROME_CAPTION_ACTIVE : W16_CHROME_CAPTION_INACTIVE, &p->cap);
    box.b = (int16_t)(box.b - 1);
    nc_rect(vis, box.l, box.t, box.r, box.b, caption);
    nc_rect(vis, box.l, box.b, box.r, box.b + 1, black);
    text.b = box.b;
    if (!w16_rect_empty(&p->sys)) {
        W16Rect sys = p->sys;
        int cy = (sys.t + sys.b) / 2;
        int hi = g_sys_hwnd == w->hwnd;           /* its menu is selected (P4-5, choice) */
        (void)nc_el(hi ? W16_CHROME_SYSBOX_OPEN : W16_CHROME_SYSBOX, &sys);
        nc_rect(vis, sys.l, sys.t, sys.r - 1, sys.b, phys_rgb(hi ? RGB_HILITE : RGB_LTGRAY));
        nc_rect(vis, sys.r - 1, sys.t, sys.r, sys.b, black);
        nc_rect(vis, sys.l + 3, cy - 1, sys.r - 3, cy + 2, black);          /* the bar */
        nc_rect(vis, sys.l + 4, cy, sys.r - 4, cy + 1, phys_rgb(RGB_WHITE));
        nc_rect(vis, sys.l + 4, cy + 2, sys.r - 2, cy + 3, phys_rgb(RGB_DKGRAY));
        nc_rect(vis, sys.r - 3, cy, sys.r - 2, cy + 2, phys_rgb(RGB_DKGRAY));
        text.l = sys.r;
    }
    if (!w16_rect_empty(&p->max)) {
        W16Rect m = p->max;
        int pr = g_box_hwnd == w->hwnd && g_box == 2;
        (void)nc_el((w->style & WS_MAXIMIZE) ? (pr ? W16_CHROME_RESTOREBOX_PRESSED : W16_CHROME_RESTOREBOX)
                                             : (pr ? W16_CHROME_MAXBOX_PRESSED : W16_CHROME_MAXBOX),
                    &p->max);
        nc_rect(vis, m.l, m.t, m.l + 1, m.b, black);
        m.l = (int16_t)(m.l + 1);
        nc_box(vis, &m, pr, (w->style & WS_MAXIMIZE) ? 2 : 0);
        text.r = p->max.l;
    }
    if (!w16_rect_empty(&p->min)) {
        W16Rect m = p->min;
        int pr = g_box_hwnd == w->hwnd && g_box == 1;
        (void)nc_el(pr ? W16_CHROME_MINBOX_PRESSED : W16_CHROME_MINBOX, &p->min);
        nc_rect(vis, m.l, m.t, m.l + 1, m.b, black);
        m.l = (int16_t)(m.l + 1);
        nc_box(vis, &m, pr, 1);
        text.r = p->min.l;
    }
    (void)nc_el(active ? W16_CHROME_CAPTION_ACTIVE : W16_CHROME_CAPTION_INACTIVE, &p->cap);
    n = (int)strlen(w->text != NULL ? w->text : "");
    if (n > 0 && text.r > text.l) {
        int32_t x;
        int32_t y = text.t + ((text.b - text.t) - w16_font_height(face)) / 2;
        tw = w16_font_width(face, (const uint8_t *)w->text, n);
        x = text.l + ((text.r - text.l) - tw) / 2;
        if (x < text.l) {
            x = text.l;
        }
        (void)nc_text(vis, &text, x, y, w->text, n,
                      phys_rgb(active ? RGB_WHITE : RGB_BLACK));
    }
    nc_el_end(el);
}

static int drawn_icon(const Wnd *w)
{
    return (w->style & WS_MINIMIZE) != 0u && g_cls[w->cls].hicon != 0u;
}

/* the class icon over the desktop colour (rules in the header) */
static void draw_icon(const Wnd *w, const W16Rgn *vis)
{
    uint8_t desk = phys_rgb(W16_DESKTOP_RGB);
    uint32_t *rgb = (uint32_t *)host_alloc(sizeof *rgb * SM_CXICON * SM_CYICON);
    uint8_t *mask = (uint8_t *)host_alloc(SM_CXICON * SM_CYICON);
    int iw;
    int ih;
    NcEl el = nc_el(W16_CHROME_ICON, &w->wr);       /* MODERN-02a: the icon element, window origin */
    nc_rect(vis, w->wr.l, w->wr.t, w->wr.r, w->wr.b, desk);
    if (w16_icon_decode(g_cls[w->cls].hicon, rgb, mask, &iw, &ih)) {
        int x;
        int y;
        for (y = 0; y < ih; y++) {
            for (x = 0; x < iw; x++) {
                uint32_t c = rgb[y * SM_CXICON + x];
                uint8_t v;
                if (!mask[y * SM_CXICON + x]) {
                    v = phys_rgb(c);
                } else if (c == 0u) {
                    continue;                     /* transparent */
                } else {
                    v = (uint8_t)(desk ^ 0xFFu);  /* inverted (choice) */
                }
                nc_rect(vis, w->wr.l + x, w->wr.t + y, w->wr.l + x + 1, w->wr.t + y + 1, v);
            }
        }
    }
    host_free(mask);
    host_free(rgb);
    nc_el_end(el);
}

static void nc_paint(Wnd *w)
{
    W16Rgn *vis;
    W16Rect r = w->wr;
    NcParts p;
    int active = w->frame_on != 0u;     /* the last WM_NCACTIVATE's state, not g_active */
    uint8_t black = w16_color_phys(NULL, RGB_BLACK);
    uint8_t ltgray = w16_color_phys(NULL, RGB_LTGRAY);
    uint8_t caption = w16_color_phys(NULL, active ? RGB_DKBLUE : RGB_WHITE);
    NcEl el;
    if (!shown(w)) {
        return;
    }
    w->nc_pending = 0u;                 /* the whole frame is drawn now (RV4 P47-R2) */
    if (w->style & WS_MINIMIZE) {
        if (drawn_icon(w)) {
            vis = (W16Rgn *)host_alloc(sizeof *vis);
            vis_region(w, &w->wr, 0, vis);
            draw_icon(w, vis);
            host_free(vis);
        }
        return;
    }
    vis = (W16Rgn *)host_alloc(sizeof *vis);
    vis_region(w, &w->wr, 0, vis);
    rgn_sub_rect(vis, &w->cr);
    /* MODERN-02a: the frame element (window origin) for the frame and the uncovered rest; the caption, menu
     * bar and scroll bars set their own and come back to it */
    el = nc_el(active ? W16_CHROME_FRAME_ACTIVE : W16_CHROME_FRAME_INACTIVE, &w->wr);
    if (g_skin) {
        /* System 7 (choice): a dialog frame black, white and a black double line inside; a sizing frame black,
         * white, black; what the parts leave white */
        uint8_t white = w16_color_phys(NULL, RGB_WHITE);
        int bx;
        int by;
        frame_size(w->style, w->exstyle, &bx, &by);
        if (bx >= 2 && by >= 2) {
            nc_frame(vis, &r, 1, black);
            r.l++;
            r.t++;
            r.r--;
            r.b--;
            nc_frame(vis, &r, 1, white);
            r.l++;
            r.t++;
            r.r--;
            r.b--;
            nc_frame(vis, &r, bx - 2 < by - 2 ? bx - 2 : by - 2, black);
        } else if (bx == 1) {
            nc_frame(vis, &r, 1, black);
        }
        ltgray = white;
    } else if (has_dlgframe(w->style, w->exstyle)) {
        nc_frame(vis, &r, 1, black);
        r.l++;
        r.t++;
        r.r--;
        r.b--;
        nc_frame(vis, &r, SM_CXDLGFRAME - 2, caption);
        r.l = (int16_t)(r.l + SM_CXDLGFRAME - 2);
        r.t = (int16_t)(r.t + SM_CYDLGFRAME - 2);
        r.r = (int16_t)(r.r - (SM_CXDLGFRAME - 2));
        r.b = (int16_t)(r.b - (SM_CYDLGFRAME - 2));
        nc_frame(vis, &r, 1, black);
    } else if (w->style & WS_THICKFRAME) {
        nc_frame(vis, &r, 1, black);
        r.l++;
        r.t++;
        r.r--;
        r.b--;
        nc_frame(vis, &r, SM_CXFRAME - 2, ltgray);
        r.l = (int16_t)(r.l + SM_CXFRAME - 2);
        r.t = (int16_t)(r.t + SM_CYFRAME - 2);
        r.r = (int16_t)(r.r - (SM_CXFRAME - 2));
        r.b = (int16_t)(r.b - (SM_CYFRAME - 2));
        nc_frame(vis, &r, 1, black);
    } else if (w->style & WS_BORDER) {
        nc_frame(vis, &r, 1, black);
    }
    /* caption, menu bar and scroll bars: everything between the frame and the client area; what
     * none of them covers stays light grey */
    nc_parts(w, &p);
    {
        W16Rgn *rest = (W16Rgn *)host_alloc(sizeof *rest);
        int i;
        rgn_copy(rest, vis);
        rgn_and_rect(rest, &p.inner);
        rgn_sub_rect(rest, &p.cap);
        rgn_sub_rect(rest, &p.bar);
        rgn_sub_rect(rest, &p.vbar);
        rgn_sub_rect(rest, &p.hbar);
        for (i = 0; i < rest->n; i++) {
            nc_fill(vis, &rest->r[i], ltgray);
        }
        host_free(rest);
        /* MODERN-17: the light grey box where the two bars meet is the sizebox element (the System 7 skin draws
         * its own, s7_grow), not the frame's (a Modern frame's ring is open there, its classic grey showing) */
        if (!g_skin && !w16_rect_empty(&p.grow)) {
            NcEl ge = nc_el(W16_CHROME_SIZEBOX, &p.grow);
            nc_mark(vis, &p.grow);
            nc_el_end(ge);
        }
    }
    if (!w16_rect_empty(&p.cap)) {
        draw_caption(w, vis, &p, caption, active);
    }
    if (!w16_rect_empty(&p.bar)) {
        draw_menu_bar(w, vis, &p.bar);
    }
    draw_scroll_bar(w, vis, &p, 1);
    draw_scroll_bar(w, vis, &p, 0);
    if (g_skin && !w16_rect_empty(&p.grow)) {
        s7_grow(w, vis, &p.grow);
    }
    nc_el_end(el);
    host_free(vis);
}

/* repaint one standard scroll bar (SetScrollPos / SetScrollRange with the redraw flag) */
static void nc_paint_bar(Wnd *w, int fnBar)
{
    W16Rgn *vis;
    NcParts p;
    if (!shown(w)) {
        return;
    }
    vis = (W16Rgn *)host_alloc(sizeof *vis);
    vis_region(w, &w->wr, 0, vis);
    rgn_sub_rect(vis, &w->cr);
    nc_parts(w, &p);
    draw_scroll_bar(w, vis, &p, fnBar);
    host_free(vis);
}

/* ---- the desktop ------------------------------------------------------------------------------- */

/* an icon's title rectangle for the window rectangle wr (rules in the header) */
static void icon_title_at(const Wnd *w, const W16Rect *wr, W16Rect *out)
{
    int face = chrome_face();
    const char *t = w->text != NULL ? w->text : "";
    int32_t width = w16_font_width(face, (const uint8_t *)t, (int)strlen(t)) + 4;
    int32_t cx = (wr->l + wr->r) / 2;
    if (width > 2 * SM_CXICONSPACING) {
        width = 2 * SM_CXICONSPACING;
    }
    out->l = (int16_t)(cx - width / 2);
    out->r = (int16_t)(out->l + width);
    out->t = (int16_t)(wr->b + 2);
    out->b = (int16_t)(out->t + w16_font_height(face) + 2);
}

/* the title of icon w where region g (the uncovered desktop) and `cut` meet */
static void draw_icon_title(const Wnd *w, const W16Rgn *g, const W16Rect *cut)
{
    W16Rect tr;
    W16Rect c;
    W16Rect screen = { 0, 0, W16_SCREEN_W, W16_SCREEN_H };
    int active = w->frame_on != 0u;
    const char *t = w->text != NULL ? w->text : "";
    if (!w16_rect_intersect(&c, cut, &screen)) {
        return;
    }
    icon_title_at(w, &w->wr, &tr);
    {
        NcEl el = nc_el(active ? W16_CHROME_ICONTITLE_ACTIVE : W16_CHROME_ICONTITLE_INACTIVE, &tr);  /* MODERN-02a */
        nc_rect(g, c.l, c.t, c.r, c.b, phys_rgb(active ? (g_skin ? RGB_BLACK : RGB_DKBLUE) : RGB_WHITE));
        (void)nc_text(g, &c, tr.l + 2, tr.t + 1, t, (int)strlen(t), phys_rgb(active ? RGB_WHITE : RGB_BLACK));
        nc_el_end(el);
    }
}

/* repaint the parts of `area` (screen) that no visible top-level window covers, with the titles of
 * the icons there (P4-5) */
static void desktop_expose(const W16Rect *area)
{
    W16Rgn *g = (W16Rgn *)host_alloc(sizeof *g);
    uint16_t s;
    Wnd *d = W(g_desktop);
    uint8_t desktop = w16_color_phys(NULL, W16_DESKTOP_RGB);
    int i;
    rgn_set(g, area);
    for (s = d->child; s != 0u; s = W(s)->next) {
        if (W(s)->visible) {
            rgn_sub_rect(g, &W(s)->wr);
        }
    }
    for (i = 0; i < g_noverlay; i++) {
        rgn_sub_rect(g, &g_overlay[i]);
    }
    for (i = 0; i < g->n; i++) {
        uint8_t *scr = w16_screen();
        W16Rect p;
        W16Rect screen = { 0, 0, W16_SCREEN_W, W16_SCREEN_H };
        int32_t y;
        if (!w16_rect_intersect(&p, &g->r[i], &screen)) {
            continue;
        }
        for (y = p.t; y < p.b; y++) {
            memset(scr + y * W16_SCREEN_W + p.l, (int)desktop, (size_t)(p.r - p.l));
        }
        if (w16_prov_on) {                    /* MODERN-02a: the desktop element, screen origin */
            w16_prov_screen_chrome(&p, W16_CHROME_DESKTOP, 0, 0);
        }
        w16_screen_dirty(&p);
        OBS_SCREEN_DRAW(OBS_OP_EXPOSE, &p, area);
    }
    for (s = d->child; s != 0u; s = W(s)->next) {
        const Wnd *iw = W(s);
        W16Rect tr;
        W16Rect cut;
        if (!iw->visible || !(iw->style & WS_MINIMIZE)) {
            continue;
        }
        icon_title_at(iw, &iw->wr, &tr);
        if (w16_rect_intersect(&cut, &tr, area)) {
            draw_icon_title(iw, g, &cut);
        }
    }
    host_free(g);
}

/* repaint an icon's title area (its title, or the desktop when the window is no longer an icon) */
static void title_expose(const Wnd *w, const W16Rect *wr)
{
    W16Rect tr;
    icon_title_at(w, wr, &tr);
    desktop_expose(&tr);
}

/* invalidate (with erase) the parts of region `g` (screen) that the window `h` and its children,
 * other than the subtree of `skip`, show: their update regions, WM_NCPAINT when a rectangle of `g`
 * reaches beyond the client area (or misses it), and the synchronous erase */
static void expose_tree_rgn(uint16_t h, const W16Rgn *g, uint16_t skip)
{
    Wnd *w = W(h);
    uint16_t s;
    int any = 0;
    int nc = 0;
    int i;
    if (w == NULL || h == skip || !w->visible) {
        return;
    }
    for (i = 0; i < g->n; i++) {
        W16Rect r;
        if (!w16_rect_intersect(&r, &g->r[i], &w->wr)) {
            continue;
        }
        any = 1;
        upd_add(w, &g->r[i], 1);
        if (!w16_rect_intersect(&r, &g->r[i], &w->cr) || r.l != w->wr.l || r.t != w->wr.t ||
            r.r != w->wr.r || r.b != w->wr.b || drawn_icon(w)) {
            nc = 1;
        }
    }
    if (!any) {
        return;
    }
    if (nc) {
        (void)w16_send(h, WM_NCPAINT, 1u, 0u);
    }
    sync_erase(h);
    w = W(h);
    if (w == NULL || (w->style & WS_MINIMIZE)) {
        return;
    }
    s = w->child;
    while (s != 0u) {
        uint16_t nx = W(s)->next;             /* read first: a procedure may destroy s (F15) */
        expose_tree_rgn(s, g, skip);
        if (W(h) == NULL || nx == 0u || W(nx) == NULL || W(nx)->parent != h) {
            break;
        }
        s = nx;
    }
}

/* invalidate (with erase) the parts of `area` that windows other than the subtree of `skip`
 * show, and repaint the uncovered desktop; frames are repainted */
static void expose_tree(uint16_t h, const W16Rect *area, uint16_t skip)
{
    W16Rgn *g = (W16Rgn *)host_alloc(sizeof *g);
    rgn_set(g, area);
    expose_tree_rgn(h, g, skip);
    host_free(g);
}

static void expose(const W16Rect *area, uint16_t skip)
{
    Wnd *d = W(g_desktop);
    uint16_t s;
    desktop_expose(area);
    s = d->child;
    while (s != 0u) {
        uint16_t nx = W(s)->next;             /* read first (as expose_tree_rgn, F15) */
        expose_tree(s, area, skip);
        if (nx == 0u || W(nx) == NULL || W(nx)->parent != g_desktop) {
            break;
        }
        s = nx;
    }
}

/* ---- z-order ------------------------------------------------------------------------------------- */

static void unlink(Wnd *w)
{
    Wnd *p = W(w->parent);
    uint16_t *link;
    if (p == NULL) {
        return;
    }
    link = &p->child;
    while (*link != 0u) {
        if (*link == w->hwnd) {
            *link = w->next;
            w->next = 0u;
            return;
        }
        link = &W(*link)->next;
    }
}

/* insert at the top of its parent's list (top-level owned windows above their owner) */
static void link_top(Wnd *w)
{
    Wnd *p = W(w->parent);
    w->next = p->child;
    p->child = w->hwnd;
    W16_OBS_ZORDER(w->hwnd, 0u);
}

/* children are appended at the bottom (creation order, first child topmost: choice) */
static void link_bottom(Wnd *w)
{
    Wnd *p = W(w->parent);
    uint16_t *link = &p->child;
    uint16_t after = 0u;
    while (*link != 0u) {
        after = *link;
        link = &W(*link)->next;
    }
    *link = w->hwnd;
    w->next = 0u;
    W16_OBS_ZORDER(w->hwnd, after);
    (void)after;
}

/* ---- activation and focus ------------------------------------------------------------------- */

static void set_focus_raw(uint16_t h)
{
    uint16_t old = g_focus;
    W16_OBS_FORBID("focus change");
    if (old == h) {
        return;
    }
    g_focus = h;
    W16_OBS_WND(OBS_FOCUS, h, old);
    if (old != 0u && W(old) != NULL && !W(old)->destroying) {
        (void)w16_send(old, WM_KILLFOCUS, h, 0u);
    }
    if (h != 0u && g_focus == h && W(h) != NULL) {
        (void)w16_send(h, WM_SETFOCUS, old, 0u);
    }
}

/* the activation trace in the host log: "w16: activate HHHH (was HHHH) text" */
static void log_activate(uint16_t h, uint16_t old)
{
    static const char hexd[] = "0123456789ABCDEF";
    const char *head = "w16: activate ";
    const char *mid = " (was ";
    char msg[96];
    uint32_t n = 0;
    uint32_t k;
    for (k = 0; head[k] != '\0'; k++) {
        msg[n++] = head[k];
    }
    for (k = 0; k < 4u; k++) {
        msg[n++] = hexd[(h >> (12u - 4u * k)) & 15u];
    }
    for (k = 0; mid[k] != '\0'; k++) {
        msg[n++] = mid[k];
    }
    for (k = 0; k < 4u; k++) {
        msg[n++] = hexd[(old >> (12u - 4u * k)) & 15u];
    }
    msg[n++] = ')';
    if (h != 0u && W(h) != NULL) {
        /* the window rectangle, decimal */
        const int16_t v[4] = { W(h)->wr.l, W(h)->wr.t, W(h)->wr.r, W(h)->wr.b };
        msg[n++] = ' ';
        for (k = 0; k < 4u; k++) {
            char num[8];
            int nd = 0;
            uint32_t a = v[k] < 0 ? (uint32_t)(-(int32_t)v[k]) : (uint32_t)v[k];
            if (v[k] < 0) {
                msg[n++] = '-';
            }
            do {
                num[nd++] = (char)('0' + a % 10u);
                a /= 10u;
            } while (a != 0u && nd < 6);
            while (nd > 0) {
                msg[n++] = num[--nd];
            }
            msg[n++] = k < 3u ? ',' : ' ';
        }
    }
    if (h != 0u && W(h) != NULL && W(h)->text != NULL) {
        const char *t = W(h)->text;
        msg[n++] = ' ';
        for (k = 0; t[k] != '\0' && n + 1u < sizeof msg; k++) {
            msg[n++] = t[k];
        }
    }
    msg[n] = '\0';
    host_log(msg);
}

static void activate(uint16_t h)
{
    Wnd *d = W(g_desktop);
    uint16_t old = g_active;
    uint16_t s;
    if (h == old) {
        return;
    }
    log_activate(h, old);
    if (old != 0u && W(old) != NULL && !W(old)->destroying) {
        (void)w16_send(old, WM_NCACTIVATE, 0u, 0u);
        (void)w16_send(old, WM_ACTIVATE, 0u, (uint32_t)h);
    }
    g_active = h;
    W16_OBS_WND(OBS_WND_ACTIVATE, h, old);
    if (h == 0u) {
        if (g_app_active) {
            g_app_active = 0;
            for (s = d->child; s != 0u; s = W(s)->next) {
                (void)w16_send(s, WM_ACTIVATEAPP, 0u, TASK_ID);
            }
        }
        set_focus_raw(0u);
        return;
    }
    if (!g_app_active) {
        g_app_active = 1;
        for (s = d->child; s != 0u; s = W(s)->next) {
            (void)w16_send(s, WM_ACTIVATEAPP, 1u, TASK_ID);
        }
    }
    (void)w16_send(h, WM_QUERYNEWPALETTE, 0u, 0u);
    (void)w16_send(h, WM_NCACTIVATE, 1u, 0u);
    (void)w16_send(h, WM_ACTIVATE, 1u, (uint32_t)old);
    if (g_active == h && W(h) != NULL && (W(h)->style & WS_MINIMIZE)) {
        if (g_focus != 0u) {
            set_focus_raw(0u);                /* an active icon takes system keys (F16) */
        }
    } else if (g_active == h && W(h) != NULL && (g_focus == 0u || top_of(g_focus) != h)) {
        uint16_t f = w16_dlg_saved_focus(h);   /* a dialog's saved control (user_dlg.c) */
        set_focus_raw(f != 0u ? f : h);
    }
}

/* after the active window disappears: its owner, else the topmost visible top-level window */
static void activate_next(uint16_t gone)
{
    Wnd *g = W(gone);
    Wnd *d = W(g_desktop);
    uint16_t s;
    if (g != NULL && g->owner != 0u && W(g->owner) != NULL && W(g->owner)->visible &&
        !W(g->owner)->destroying) {
        activate(g->owner);
        return;
    }
    for (s = d->child; s != 0u; s = W(s)->next) {
        if (s != gone && W(s)->visible && !W(s)->destroying) {
            activate(s);
            return;
        }
    }
    activate(0u);
}

uint16_t w16_SetFocus(uint16_t hwnd)
{
    uint16_t old = g_focus;
    if (hwnd != 0u) {
        uint16_t top;
        if (!w16_wnd_is_window(hwnd)) {
            return 0;
        }
        top = top_of(hwnd);
        if (top != g_active) {
            activate(top);
        }
    }
    set_focus_raw(hwnd);
    return old;
}

uint16_t w16_SetCapture(uint16_t hwnd)
{
    uint16_t old = g_capture;
    W16_OBS_FORBID("SetCapture");
    g_capture = hwnd;
    return old;
}

void w16_ReleaseCapture(void)
{
    W16_OBS_FORBID("ReleaseCapture");
    g_capture = 0u;
}

uint16_t w16_wnd_capture(void)
{
    return g_capture;
}

int w16_wnd_track_lost(uint16_t hwnd, int idle)
{
    return g_capture != hwnd || (idle && (w16_queue_buttons() & 0x01u) == 0u);
}

void w16_wnd_msgbox_class(void)
{
    int i;
    if (find_class("#MsgBox") >= 0) {
        return;
    }
    i = add_class("#MsgBox", 0x0008u /* CS_DBLCLKS */, VM_PTR(BUILTIN_SEL, BI_MSGBOX), 0, BI_MSGBOX);
    if (i >= 0) {
        g_cls[i].hbr = 6u;                    /* COLOR_WINDOW + 1 */
    }
}

uint16_t w16_wnd_top_level(uint16_t hwnd)
{
    return W(hwnd) != NULL ? top_of(hwnd) : 0u;
}

/* ---- creation -------------------------------------------------------------------------------- */

static uint16_t wnd_new(Wnd **out)
{
    uint16_t h = hpool_alloc(&g_pool);
    Wnd *w;
    if (h == 0u) {
        *out = NULL;
        return 0;
    }
    w = (Wnd *)host_alloc(sizeof *w);
    w->hwnd = h;
    w->serial = ++g_wnd_serial;       /* a recycled handle is a new identity for the presentation */
    w->sb_max[0] = 100;               /* standard scroll bars: range 0..100, position 0 */
    w->sb_max[1] = 100;
    g_w[(h - W16_HWND_FIRST) >> 1] = w;
    *out = w;
    return h;
}

static void wnd_free(Wnd *w)
{
    uint16_t h = w->hwnd;
    if (w->own_dc != 0u) {
        w16_dc_free(w->own_dc);
    }
    host_free(w->extra);
    host_free(w->text);
    host_free(w->upd);
    host_free(w);
    g_w[(h - W16_HWND_FIRST) >> 1] = NULL;
    (void)hpool_free(&g_pool, h);
    g_validations++;                          /* its update region dropped (P47b) */
}

static void set_text(Wnd *w, const char *s)
{
    size_t n = strlen(s);
    host_free(w->text);
    w->text = (char *)host_alloc(n + 1u);
    memcpy(w->text, s, n + 1u);
}

static void show_sequence(Wnd *w, int16_t cmd);

/* NW-16 widened (FIDELITY F362; the user's decision of 2026-11-25, "widen"): WdwStatusProc answers WM_GETMINMAXINFO
 * (1218:0049..00E1) with its track limits (1218:05D6: 0x8C, .., 0xA0, 0x149) plus ONE frame, so ptMaxTrackSize.x is
 * 0xA0 + SM_CXFRAME = 163 while WdwStatusOpen opens the window 0xA0 + 2 x SM_CXFRAME = 166 wide (1218:04E2): the
 * first move or size of Status (w16's loops end in MoveWindow, which applies the limit) made it 3 pixels narrower than
 * the World Map (whose limit 0xA1 + 2 frames keeps 166).  Under civ64's switch w16_fit_layout that one answer is taken
 * as the limit plus two frames (166), so a moved or sized Status keeps the World Map's width in every play style; the
 * game's other limits and every other window's answer are unchanged, and the harness (switch off) keeps the
 * original's 163.  Called with the procedure's answer after each WM_GETMINMAXINFO. */
static void status_track_wide(uint16_t h, int16_t *maxx)
{
    const Wnd *w = W(h);
    if (w16_fit_layout && w != NULL && w->cls >= 0 && *maxx == 0xA0 + SM_CXFRAME &&
        name_eq(g_cls[w->cls].name, "WdwStatus")) {
        *maxx = (int16_t)(0xA0 + 2 * SM_CXFRAME);
    }
}


uint16_t w16_create_window(uint32_t exstyle, const char *cls_name, vptr_t lpszClassName,
                           vptr_t lpszWindowName, uint32_t dwStyle, int16_t x, int16_t y,
                           int16_t nWidth, int16_t nHeight, uint16_t hwndParent, uint16_t hmenu,
                           uint16_t hinst, vptr_t lpvParam)
{
    int ci = find_class(cls_name);
    Wnd *w;
    Wnd *p;
    uint16_t h;
    uint32_t mark;
    vptr_t cs;
    int32_t px;
    int32_t py;
    int32_t r;
    char text[256];
    W16Rect obs_before;                       /* the rectangle before the WM_GETMINMAXINFO clamp */
    if (ci < 0) {
        return 0;
    }
    if (g_cls[ci].builtin == BI_CONTROL && !w16_ctl_class_supported(g_cls[ci].name, dwStyle)) {
        static char what[96];
        size_t k = strlen("standard control not implemented yet (phase 4): ");
        memcpy(what, "standard control not implemented yet (phase 4): ", k);
        strncpy(what + k, g_cls[ci].name, sizeof what - k - 1u);
        vm_fault(VM_FAULT_INTERNAL, 0u, what);
        return 0;
    }
    if ((dwStyle & WS_CHILD) && W(hwndParent) == NULL) {
        return 0;
    }
    h = wnd_new(&w);
    if (h == 0u) {
        return 0;
    }
    w->cls = ci;
    w->style = dwStyle;
    w->exstyle = exstyle;
    w->proc = g_cls[ci].proc;
    w->hinst = hinst;
    if (dwStyle & WS_CHILD) {
        w->parent = hwndParent;
        w->id = hmenu;
    } else {
        w->parent = g_desktop;
        w->owner = hwndParent != 0u ? top_of(hwndParent) : 0u;
        w->menu = hmenu;
    }
    if (dwStyle & WS_DISABLED) {
        w->disabled = 1u;
    }
    w->cb_extra = g_cls[ci].wnd_extra > 0 ? (uint16_t)g_cls[ci].wnd_extra : 0u;
    w->extra = (uint8_t *)host_alloc((size_t)w->cb_extra + 1u);
    text[0] = '\0';
    if (lpszWindowName != 0u) {
        read_str(lpszWindowName, text, sizeof text);
    }
    set_text(w, text);
    if (x == CW_USEDEFAULT && !(dwStyle & WS_CHILD)) {
        x = 0;
        y = 0;
        if (nWidth == CW_USEDEFAULT) {
            nWidth = W16_SCREEN_W;
            nHeight = W16_SCREEN_H;
        }
    }
    parent_origin(w, &px, &py);
    w->wr.l = (int16_t)(px + x);
    w->wr.t = (int16_t)(py + y);
    w->wr.r = (int16_t)(px + x + nWidth);
    w->wr.b = (int16_t)(py + y + nHeight);
    /* the menu of a top-level window: the class menu when none is given */
    if (!(dwStyle & WS_CHILD) && hmenu == 0u && g_cls[ci].menu_name != 0u) {
        w16_menu_attach(h, g_cls[ci].menu_name, &w->menu);
    }
    calc_client(w, &w->cr);
    if (g_cls[ci].style & CS_OWNDC) {
        w->own_dc = w16_dc_new_window(h, 1);
    }
    p = W(w->parent);
    W16_OBS_CREATE(OBS_WND_CREATE, h, w->style, w->exstyle, w->parent, w->id, 0u, 0u);
    if (dwStyle & WS_CHILD) {
        link_bottom(w);
    } else {
        link_top(w);
    }
    (void)p;
    mark = w16_scratch_mark();
    /* WM_GETMINMAXINFO for overlapped windows and windows with a sizing border (choice) */
    if ((dwStyle & WS_THICKFRAME) != 0u || (dwStyle & (WS_POPUP | WS_CHILD)) == 0u) {
        vptr_t mmi = w16_scratch_alloc(20u);
        int16_t minx;
        int16_t miny;
        int16_t maxx;
        int16_t maxy;
        if (mmi != 0u) {
            mem_wr16(fp_add(mmi, 4u), W16_SCREEN_W + 2 * SM_CXFRAME);     /* ptMaxSize */
            mem_wr16(fp_add(mmi, 6u), W16_SCREEN_H + 2 * SM_CYFRAME);
            mem_wr16(fp_add(mmi, 8u), (uint16_t)-SM_CXFRAME);           /* ptMaxPosition */
            mem_wr16(fp_add(mmi, 10u), (uint16_t)-SM_CYFRAME);
            mem_wr16(fp_add(mmi, 12u), 100u);                           /* ptMinTrackSize */
            mem_wr16(fp_add(mmi, 14u), 28u);
            mem_wr16(fp_add(mmi, 16u), W16_SCREEN_W + 2 * SM_CXFRAME);    /* ptMaxTrackSize */
            mem_wr16(fp_add(mmi, 18u), W16_SCREEN_H + 2 * SM_CYFRAME);
            (void)w16_send(h, WM_GETMINMAXINFO, 0u, mmi);
            w = W(h);
            if (w == NULL) {
                w16_scratch_release(mark);
                return 0;
            }
            minx = mem_rds16(fp_add(mmi, 12u));
            miny = mem_rds16(fp_add(mmi, 14u));
            maxx = mem_rds16(fp_add(mmi, 16u));
            maxy = mem_rds16(fp_add(mmi, 18u));
            status_track_wide(h, &maxx);      /* F362 */
            if ((dwStyle & WS_THICKFRAME) != 0u) {
                int16_t ww = (int16_t)(w->wr.r - w->wr.l);
                int16_t hh = (int16_t)(w->wr.b - w->wr.t);
                if (ww < minx) {
                    ww = minx;
                }
                if (hh < miny) {
                    hh = miny;
                }
                if (ww > maxx) {
                    ww = maxx;
                }
                if (hh > maxy) {
                    hh = maxy;
                }
                obs_before = w->wr;
                w->wr.r = (int16_t)(w->wr.l + ww);
                w->wr.b = (int16_t)(w->wr.t + hh);
                calc_client(w, &w->cr);
                if (obs_before.r != w->wr.r || obs_before.b != w->wr.b) {
                    W16_OBS_RECT(h, &obs_before, &w->wr);
                }
            }
        }
    }
    cs = w16_scratch_alloc(34u);
    if (cs != 0u) {
        mem_wr32(cs, lpvParam);
        mem_wr16(fp_add(cs, 4u), hinst);
        mem_wr16(fp_add(cs, 6u), hmenu);
        mem_wr16(fp_add(cs, 8u), hwndParent);
        mem_wr16(fp_add(cs, 10u), (uint16_t)nHeight);
        mem_wr16(fp_add(cs, 12u), (uint16_t)nWidth);
        mem_wr16(fp_add(cs, 14u), (uint16_t)y);
        mem_wr16(fp_add(cs, 16u), (uint16_t)x);
        mem_wr32(fp_add(cs, 18u), dwStyle);
        mem_wr32(fp_add(cs, 22u), lpszWindowName);
        mem_wr32(fp_add(cs, 26u), lpszClassName);
        mem_wr32(fp_add(cs, 30u), exstyle);
    }
    r = w16_send(h, WM_NCCREATE, 0u, cs);
    if (r == 0 || W(h) == NULL) {
        w16_scratch_release(mark);
        if (W(h) != NULL) {
            (void)w16_DestroyWindow(h);
        }
        return 0;
    }
    (void)w16_send(h, WM_NCCALCSIZE, 0u, 0u);
    r = w16_send(h, WM_CREATE, 0u, cs);
    w16_scratch_release(mark);
    if (r == -1 || W(h) == NULL) {
        if (W(h) != NULL) {
            (void)w16_DestroyWindow(h);
        }
        return 0;
    }
    w = W(h);
    {
        int32_t ox;
        int32_t oy;
        parent_origin(w, &ox, &oy);
        (void)w16_send(h, WM_SIZE, 0u, ((uint32_t)(uint16_t)(w->cr.b - w->cr.t) << 16) |
                                         (uint16_t)(w->cr.r - w->cr.l));
        w = W(h);
        if (w == NULL) {
            return 0;
        }
        (void)w16_send(h, WM_MOVE, 0u, ((uint32_t)(uint16_t)(w->cr.t - oy) << 16) |
                                         (uint16_t)(w->cr.l - ox));
    }
    w = W(h);
    if (w == NULL) {
        return 0;
    }
    if ((dwStyle & WS_CHILD) && !(exstyle & 0x00000004u)) {
        (void)w16_send(w->parent, WM_PARENTNOTIFY, WM_CREATE, ((uint32_t)w->id << 16) | h);
    }
    w = W(h);
    if (w != NULL && (dwStyle & WS_VISIBLE)) {
        show_sequence(w, 1);
    }
    return W(h) != NULL ? h : 0u;
}

/* ---- the start-up window layout (port adaptation, FIDELITY F103) ------------------------------
 * The user's requirement of 2026-10-10: "at the very start of the first game everything must fit
 * the real estate area. Player may override later", with the layout of their screenshot
 * 02_required_layout as the default.  WinMain reads civ.prf over the preferences (LoadPreferences
 * 1008:0B4A, _lread at 1008:0B97; DS:17B2, all zero but the options when there is no civ.prf),
 * then opens the map window (WdwMapOpen 1208:0AF1), the World Map (WdwSmMapOpen 1210:025B) and
 * the Status window (WdwStatusOpen 1218:0386); each creates its window, then takes its rectangle
 * from the preferences when that is at least its smallest size, else computes its own default
 * from the desktop.  A civ.prf written on a larger screen (the user's, by the original under OTVDM on a
 * 2560x1600 desktop: map 168,0..814,486, Status 0,1239..168,1600) therefore placed the map partly
 * and the Status window wholly off the 640x480 screen.  When one of these three windows is
 * created, the three rectangles in the preferences are checked together: unless every one lies
 * within the screen and has its opener's smallest size, all three are replaced by the default
 * layout below, so the openers take it.  The layout is the screenshot's (measured at scale 3:
 * World Map 0,0..163,127, Status 0,126..163,458, map 162,0..640,480) with the left column
 * widened to 166 at the user's choice: 2 x SM_CXFRAME + 160, the width WdwSmMapOpen and
 * WdwStatusOpen compute for a 640x480 desktop, whose 160-pixel client holds the World Map's
 * 80-square map at scale 2 and the Status window's 160-pixel background exactly; the map window
 * overlaps the column's right frame by one pixel, as in the screenshot.  A layout that fits, such as the one civ64 itself writes
 * to civ.prf at exit after the player's moves, is kept.  Only with the switch w16_fit_layout
 * (w16_int.h): civ64 sets it; the harness and the tests keep the original's placement unless
 * asked (`--fit-layout 1`), so their scenarios and references stay those of the original. */
int w16_fit_layout;

/* F105 (w16_int.h): the screen size civ.prf's layout was written on (0: 640x480), the host's
 * record of it, and this run's state */
int16_t w16_layout_screen_w;
int16_t w16_layout_screen_h;
void (*w16_layout_saved)(int w, int h);
static int g_game_screen_asked;      /* host_game_screen was asked in this run */
static int g_layout_followed;        /* the preferences followed the screen in this run */
static int g_game_began;             /* F110: the game's map window was created in this run */

static const struct {
    uint16_t of;        /* offset in the preferences (core/gen/civ_layout.h) */
    int16_t min_w;      /* the opener's smallest width and height (from 1208:0B86, 1210:02DE, */
    int16_t min_h;      /* 1218:040A) */
    int16_t l, t, r, b; /* the default layout (below); r, b 0: the screen's right, bottom edge */
} g_layout[3] = {
    {OF_Preferences_mapWindowRect, 0xA0, 0xA0, 165, 0, 0, 0},
    {OF_Preferences_worldMapWindowRect, 0x50, 0x32, 0, 0, 166, 127},
    {OF_Preferences_statusWindowRect, 0x8C, 0x57, 0, 126, 166, 458},
};

/* F105: a layout written on another screen size follows this screen, once per run, before the
 * first admission: the map window's right and bottom edges that lay on the old screen's right and
 * bottom edges move to this screen's; the World Map and the Status window (fixed contents) move
 * by the difference when their right or bottom edge lay there.  The admission then checks the
 * result as before. */
static void layout_follow(void)
{
    int ow = w16_layout_screen_w > 0 ? w16_layout_screen_w : W16_SCREEN_BASE_W;
    int oh = w16_layout_screen_h > 0 ? w16_layout_screen_h : W16_SCREEN_BASE_H;
    int dw;
    int dh;
    int i;
    if (!vm_verr(VM_SEL(VA_g_preferences))) {
        return;
    }
    if (w16_layout_screen_w <= 0 || w16_layout_screen_h <= 0) {
        /* MODERN-28 (X2): no screen remembered for this layout (a civ64.cfg without layout_screen beside a civ.prf
         * that civ64 wrote on a larger screen, 847x497 for example): the screen was at least as large as the
         * rectangles reach, so their extent stands for it (the map window of a default or filled layout ends on
         * the screen's right and bottom edges); a layout inside 640x480, as the original game writes it, is
         * unchanged */
        for (i = 0; i < 3; i++) {
            vptr_t p = fp_add(VA_g_preferences, g_layout[i].of);
            int32_t r = (int16_t)mem_rd16(fp_add(p, OF_RECT_right));
            int32_t b = (int16_t)mem_rd16(fp_add(p, OF_RECT_bottom));
            if (r > ow && r <= W16_SCREEN_MAX_W) {
                ow = (int)r;
            }
            if (b > oh && b <= W16_SCREEN_MAX_H) {
                oh = (int)b;
            }
        }
    }
    dw = W16_SCREEN_W - ow;
    dh = W16_SCREEN_H - oh;
    if (dw == 0 && dh == 0) {
        return;
    }
    for (i = 0; i < 3; i++) {
        vptr_t p = fp_add(VA_g_preferences, g_layout[i].of);
        int32_t l = (int16_t)mem_rd16(fp_add(p, OF_RECT_left));
        int32_t t = (int16_t)mem_rd16(fp_add(p, OF_RECT_top));
        int32_t r = (int16_t)mem_rd16(fp_add(p, OF_RECT_right));
        int32_t b = (int16_t)mem_rd16(fp_add(p, OF_RECT_bottom));
        if (r == ow) {
            l += i == 0 ? 0 : dw;
            r += dw;
        }
        if (b == oh) {
            t += i == 0 ? 0 : dh;
            b += dh;
        }
        mem_wr16(fp_add(p, OF_RECT_left), (uint16_t)l);
        mem_wr16(fp_add(p, OF_RECT_top), (uint16_t)t);
        mem_wr16(fp_add(p, OF_RECT_right), (uint16_t)r);
        mem_wr16(fp_add(p, OF_RECT_bottom), (uint16_t)b);
    }
}

static void layout_admit(void)
{
    int i;
    int fits = 1;
    if (!vm_verr(VM_SEL(VA_g_preferences))) {
        return;                               /* no game data segment (unit tests) */
    }
    if (!g_layout_followed) {
        g_layout_followed = 1;
        layout_follow();
    }
    for (i = 0; i < 3; i++) {
        vptr_t p = fp_add(VA_g_preferences, g_layout[i].of);
        int32_t l = (int16_t)mem_rd16(fp_add(p, OF_RECT_left));
        int32_t t = (int16_t)mem_rd16(fp_add(p, OF_RECT_top));
        int32_t r = (int16_t)mem_rd16(fp_add(p, OF_RECT_right));
        int32_t b = (int16_t)mem_rd16(fp_add(p, OF_RECT_bottom));
        if (l < 0 || t < 0 || r > W16_SCREEN_W || b > W16_SCREEN_H || r - l < g_layout[i].min_w ||
            b - t < g_layout[i].min_h) {
            fits = 0;
        }
        /* PARITY-WM, FIDELITY F361 (the user's reports of 2026-11-24: a black line right of the Status panel, a
         * black band below it, black rows around the World Map's picture; the user's decision of 2026-11-25, "fix",
         * superseding MODERN-28 X2's kept followed layout for such a file): the Status window is never larger here than the default
         * layout's 166 x 332: the game opens it 0xA0 + 2 x SM_CXFRAME wide (1218:04E2) and its tracking limit
         * (1218:05D6, WM_GETMINMAXINFO 1218:0049) is 0x149 + SM_CYFRAME high.  A larger one was written under other
         * window metrics (the original under OTVDM, 4-pixel frames and a higher caption: Status 168 x 361, World Map
         * 168 x 132), so its clients are larger than what the game paints in them (160 x 329 at most; the World
         * Map's 160 x 100 picture): not a layout of this system, and since MODERN-28's follow it would fit the
         * screen.  The default layout, as for one that does not fit. */
        if (i == 2 && (r - l > g_layout[2].r - g_layout[2].l || b - t > g_layout[2].b - g_layout[2].t)) {
            fits = 0;
        }
    }
    if (fits) {
        /* F362 (NW-16 widened): a Status window of the old limit's width (0xA0 + SM_CXFRAME = 163, what the first move
         * of Status left in civ.prf before F362) beside a World Map of the game's own width (0xA0 + 2 x SM_CXFRAME =
         * 166) takes the World Map's width, its left edge kept, when that stays on the screen */
        vptr_t ps = fp_add(VA_g_preferences, g_layout[2].of);
        vptr_t pw = fp_add(VA_g_preferences, g_layout[1].of);
        int32_t sl = (int16_t)mem_rd16(fp_add(ps, OF_RECT_left));
        int32_t sw = (int16_t)mem_rd16(fp_add(ps, OF_RECT_right)) - sl;
        int32_t ww = (int16_t)mem_rd16(fp_add(pw, OF_RECT_right)) - (int16_t)mem_rd16(fp_add(pw, OF_RECT_left));
        if (sw == 0xA0 + SM_CXFRAME && ww == 0xA0 + 2 * SM_CXFRAME && sl + ww <= W16_SCREEN_W) {
            mem_wr16(fp_add(ps, OF_RECT_right), (uint16_t)(sl + ww));
        }
        {
            /* DISPLAY-69 (F359 amended): windowless 1:1 put the map window's left edge at the column's client width
             * less its frame (160 - SM_CXFRAME = 157 beside the 166-wide World Map and Status), so its client's first
             * columns lay under their right frames, and civ.prf kept that rectangle at exit; every later session then
             * showed them (a classic strip at the Modern map's left at zoom 0, a black block at the bar's left,
             * columns taking no click). Only that signature (top 0, World Map and Status at the screen's left edge,
             * the map's left edge = the column's width - 2 x SM_CXFRAME - SM_CXFRAME) is repaired: the left edge on
             * the column's right frame, as the default layout's (165); right and bottom kept, and only while the map
             * keeps the opener's smallest width.  A layout the player made otherwise is kept (the original honours
             * civ.prf). */
            vptr_t pm = fp_add(VA_g_preferences, g_layout[0].of);
            int32_t ml = (int16_t)mem_rd16(fp_add(pm, OF_RECT_left));
            int32_t mt = (int16_t)mem_rd16(fp_add(pm, OF_RECT_top));
            int32_t mr = (int16_t)mem_rd16(fp_add(pm, OF_RECT_right));
            int32_t wml = (int16_t)mem_rd16(fp_add(pw, OF_RECT_left));
            int32_t col = (int16_t)mem_rd16(fp_add(pw, OF_RECT_right));
            int32_t sr = (int16_t)mem_rd16(fp_add(ps, OF_RECT_right));
            if (sr > col) {
                col = sr;
            }
            if (mt == 0 && wml == 0 && sl == 0 && ml == col - 3 * SM_CXFRAME && mr - (col - 1) >= g_layout[0].min_w) {
                mem_wr16(fp_add(pm, OF_RECT_left), (uint16_t)(col - 1));
            }
        }
        return;
    }
    for (i = 0; i < 3; i++) {
        vptr_t p = fp_add(VA_g_preferences, g_layout[i].of);
        mem_wr16(fp_add(p, OF_RECT_left), (uint16_t)g_layout[i].l);
        mem_wr16(fp_add(p, OF_RECT_top), (uint16_t)g_layout[i].t);
        mem_wr16(fp_add(p, OF_RECT_right), (uint16_t)(g_layout[i].r != 0 ? g_layout[i].r : W16_SCREEN_W));
        mem_wr16(fp_add(p, OF_RECT_bottom), (uint16_t)(g_layout[i].b != 0 ? g_layout[i].b : W16_SCREEN_H));
    }
}

/* F103, the other half ("Player may override later"): SavePreferences (1008:0BBF) copies each
 * window's recorded rectangle into the preferences and writes them to civ.prf, but the game
 * records the map's and the Status window's rectangles only on WM_MOVE (1208:0236, 1218:014B;
 * the World Map's likewise), so a size the player changes without a move was not saved (the
 * user's report of 2026-10-10: the map came back at 162,0..623,353 after it had been sized to
 * 162,0..640,480).  Under the switch, just before the 26 bytes of the preferences are written
 * (kernel_file.c _lwrite), the three rectangles are those of the windows themselves (the
 * normal rectangle of a minimized or maximized one); a window that does not exist keeps the
 * game's rectangle. */
static void map_normal_now(const Wnd *w, W16Rect *nr);

void w16_layout_on_write(vptr_t buf, uint16_t n)
{
    static const char *const cls[3] = {"CIV", "WdwSmMap", "WdwStatus"};
    int i;
    if (!w16_fit_layout || buf != VA_g_preferences || n != SZ_g_preferences ||
        !vm_verr(VM_SEL(VA_g_preferences))) {
        return;
    }
    for (i = 0; i < 3; i++) {
        uint16_t h;
        for (h = W(g_desktop)->child; h != 0u; h = W(h)->next) {
            const Wnd *w = W(h);
            if (!w->destroying && w->cls >= 0 && name_eq(g_cls[w->cls].name, cls[i])) {
                const W16Rect *r = (w->style & (WS_MINIMIZE | WS_MAXIMIZE)) ? &w->normal : &w->wr;
                W16Rect kept;
                vptr_t p = fp_add(VA_g_preferences, g_layout[i].of);
                if (i == 0 && h == w16_native_map()) {
                    map_normal_now(w, &kept);     /* NATIVE-WINDOWS-08: the rectangle before the fill */
                    r = &kept;
                }
                mem_wr16(fp_add(p, OF_RECT_left), (uint16_t)r->l);
                mem_wr16(fp_add(p, OF_RECT_top), (uint16_t)r->t);
                mem_wr16(fp_add(p, OF_RECT_right), (uint16_t)r->r);
                mem_wr16(fp_add(p, OF_RECT_bottom), (uint16_t)r->b);
                break;
            }
        }
    }
    w16_layout_screen_w = (int16_t)W16_SCREEN_W;   /* F105: the size this layout belongs to */
    w16_layout_screen_h = (int16_t)W16_SCREEN_H;
    if (w16_layout_saved != NULL) {
        w16_layout_saved(W16_SCREEN_W, W16_SCREEN_H);
    }
}

/* ---- civ64's game screen (FIDELITY F105; w16_int.h; DESIGN.md 12.4) ---------------------------
 * The user's requirement of 2026-10-10: the title, intro, Birth and setup screens keep 640x480
 * (4:3); the game takes the host client's size when it begins.  The screen buffer takes the new
 * size (gdi_pal.c: the rows keep their pixels), the desktop window becomes the screen and the
 * uncovered desktop is painted; nothing is sent to the game (Windows 3.1 has no display-change
 * message).  The game reads the desktop through GetDesktopRect (1098:0BAC) when it places its
 * windows and centres ports and dialogs. */
void w16_set_screen_size(int w, int h)
{
    Wnd *d = W(g_desktop);
    W16Rect all;
    w = w < W16_SCREEN_BASE_W ? W16_SCREEN_BASE_W : (w > W16_SCREEN_MAX_W ? W16_SCREEN_MAX_W : w);
    h = h < W16_SCREEN_BASE_H ? W16_SCREEN_BASE_H : (h > W16_SCREEN_MAX_H ? W16_SCREEN_MAX_H : h);
    if (d == NULL || (w == W16_SCREEN_W && h == W16_SCREEN_H)) {
        return;
    }
    w16_screen_resize(w, h, w16_color_phys(NULL, W16_DESKTOP_RGB));
    d->wr.l = 0;
    d->wr.t = 0;
    d->wr.r = (int16_t)w;
    d->wr.b = (int16_t)h;
    d->cr = d->wr;
    all = d->wr;
    W16_OBS_SCREEN(w, h);
    desktop_expose(&all);
    if (w16_trace_fn != NULL) {
        w16_trace_fn("screen", (uint32_t)w, (uint32_t)h, "game screen (F105)");
    }
}

uint16_t w16_CreateWindow(vptr_t lpszClassName, vptr_t lpszWindowName, uint32_t dwStyle, int16_t x,
                          int16_t y, int16_t nWidth, int16_t nHeight, uint16_t hwndParent,
                          uint16_t hmenu, uint16_t hinst, vptr_t lpvParam)
{
    char name[40];
    if (VM_SEL(lpszClassName) == 0u) {
        return 0;
    }
    read_str(lpszClassName, name, sizeof name);
    if ((dwStyle & WS_CHILD) == 0u && !g_game_screen_asked && name_eq(name, "CIV")) {
        int32_t gw = 0;
        int32_t gh = 0;
        g_game_screen_asked = 1;              /* F105: WdwMapOpen, once per run */
        g_game_began = 1;                     /* F110: from now on the screen follows the host */
        if (host_game_screen(&gw, &gh)) {
            w16_set_screen_size((int)gw, (int)gh);
        }
    }
    if (w16_fit_layout && (dwStyle & WS_CHILD) == 0u &&
        (name_eq(name, "CIV") || name_eq(name, "WdwSmMap") || name_eq(name, "WdwStatus"))) {
        layout_admit();                       /* F103: before the opener reads the preferences */
    }
    return w16_create_window(0u, name, lpszClassName, lpszWindowName, dwStyle, x, y, nWidth,
                             nHeight, hwndParent, hmenu, hinst, lpvParam);
}

/* ---- showing and hiding ------------------------------------------------------------------------ */

static void invalidate_tree(Wnd *w)
{
    uint16_t s;
    uint16_t h;
    if (!w->visible) {
        return;
    }
    h = w->hwnd;
    upd_add(w, &w->cr, 1);
    (void)w16_send(h, WM_NCPAINT, 1u, 0u);
    sync_erase(h);
    w = W(h);
    if (w == NULL || (w->style & WS_MINIMIZE)) {
        return;
    }
    s = w->child;
    while (s != 0u) {
        uint16_t nx = W(s)->next;             /* read first, as expose_tree_rgn (F16) */
        invalidate_tree(W(s));
        if (W(h) == NULL || nx == 0u || W(nx) == NULL || W(nx)->parent != h) {
            break;
        }
        s = nx;
    }
}

/* whether a ShowWindow command activates a top-level window (rules in the header) */
static int activating(int16_t cmd)
{
    return cmd != SW_SHOWNOACTIVATE && cmd != SW_MINIMIZE && cmd != SW_SHOWMINNOACTIVE && cmd != SW_SHOWNA;
}

static void show_sequence(Wnd *w, int16_t cmd)
{
    uint16_t h = w->hwnd;
    (void)w16_send(h, WM_SHOWWINDOW, 1u, 0u);
    w = W(h);
    if (w == NULL) {
        return;
    }
    w->visible = 1u;
    w->style |= WS_VISIBLE;
    W16_OBS_WND(OBS_WND_SHOW, h, 0u);
    if (shown(w)) {
        invalidate_tree(w);
        w = W(h);
        if (w != NULL && (w->style & WS_MINIMIZE)) {
            title_expose(w, &w->wr);
        }
    }
    if (W(h) != NULL && is_top(W(h)) && activating(cmd)) {
        activate(h);
    }
}

static void hide_sequence(Wnd *w)
{
    uint16_t h = w->hwnd;
    W16Rect old = w->wr;
    int was_shown = shown(w);
    (void)w16_send(h, WM_SHOWWINDOW, 0u, 0u);
    w = W(h);
    if (w == NULL) {
        return;
    }
    w->visible = 0u;
    w->style &= ~WS_VISIBLE;
    W16_OBS_WND(OBS_WND_HIDE, h, 0u);
    if (was_shown) {
        expose(&old, h);
        w = W(h);
        if (w == NULL) {
            return;                           /* destroyed meanwhile (F16) */
        }
        if (w->style & WS_MINIMIZE) {
            title_expose(w, &old);
        }
    }
    if (g_focus != 0u && (g_focus == h || w16_IsChild(h, g_focus))) {
        set_focus_raw(is_top(w) ? 0u : top_of(h));
    }
    if (h == g_active) {
        activate_next(h);
    }
}

static void set_state(uint16_t h, int target);

int16_t w16_ShowWindow(uint16_t hwnd, int16_t nCmdShow)
{
    Wnd *w = W(hwnd);
    int16_t was;
    int target = -1;
    if (w == NULL) {
        return 0;
    }
    was = (int16_t)(w->visible != 0u);
    if (nCmdShow == SW_HIDE) {
        if (was) {
            hide_sequence(w);
        }
        return was;
    }
    if (is_top(w)) {                          /* the window states (P4-5) */
        switch (nCmdShow) {
        case SW_SHOWMINIMIZED:
        case SW_MINIMIZE:
        case SW_SHOWMINNOACTIVE:
            target = ST_MIN;
            break;
        case SW_SHOWMAXIMIZED:
            target = ST_MAX;
            break;
        case SW_SHOWNORMAL:
        case SW_RESTORE:
            target = state_of(w) == ST_MIN ? (w->restore_max ? ST_MAX : ST_NORMAL) : ST_NORMAL;
            break;
        default:
            break;
        }
    }
    if (target >= 0 && target != state_of(w)) {
        set_state(hwnd, target);
        w = W(hwnd);
        if (w == NULL) {
            return was;
        }
    }
    if (!w->visible) {
        show_sequence(w, nCmdShow);
    } else if (is_top(w) && activating(nCmdShow)) {
        activate(hwnd);
    }
    if (nCmdShow == SW_MINIMIZE && hwnd == g_active && W(hwnd) != NULL) {
        activate_next(hwnd);
    }
    return was;
}

/* ---- destruction ----------------------------------------------------------------------------- */

static void destroy_tree(uint16_t h)
{
    Wnd *w = W(h);
    uint16_t s;
    if (w == NULL) {
        return;
    }
    w->destroying = 1u;
    (void)w16_send(h, WM_DESTROY, 0u, 0u);
    /* each child not yet being destroyed, found again after every send: a handler may destroy
     * a sibling or an ancestor (F17, review 4 F16-R1) */
    for (;;) {
        w = W(h);
        if (w == NULL) {
            return;
        }
        for (s = w->child; s != 0u && W(s) != NULL && W(s)->destroying; s = W(s)->next) {
        }
        if (s == 0u || W(s) == NULL) {
            break;
        }
        destroy_tree(s);
    }
    (void)w16_send(h, WM_NCDESTROY, 0u, 0u);
}

static void free_tree(uint16_t h)
{
    Wnd *w = W(h);
    uint16_t s;
    if (w == NULL) {
        return;
    }
    s = w->child;
    while (s != 0u) {
        uint16_t n = W(s)->next;
        free_tree(s);
        s = n;
    }
    if (g_focus == h) {
        g_focus = 0u;
        W16_OBS_WND(OBS_FOCUS, 0u, h);
    }
    if (g_capture == h) {
        g_capture = 0u;
    }
    W16_OBS_WND(OBS_WND_DESTROY, h, 0u);      /* the record still exists */
    w16_timers_window_gone(h);
    {
        /* a top-level window's menu goes with it (user_menu.c) */
        uint16_t menu = (w->style & WS_CHILD) ? 0u : w->menu;
        wnd_free(w);
        if (menu != 0u) {
            w16_menu_window_gone(menu);
        }
    }
    w16_dlg_window_gone(h);
    w16_ctl_window_gone(h);
}

int16_t w16_DestroyWindow(uint16_t hwnd)
{
    Wnd *w = W(hwnd);
    Wnd *d = W(g_desktop);
    uint16_t s;
    if (w == NULL || hwnd == g_desktop || w->destroying) {
        return 0;
    }
    /* owned popups first */
    if (is_top(w)) {
        int again = 1;
        while (again) {
            again = 0;
            for (s = d->child; s != 0u; s = W(s)->next) {
                if (W(s)->owner == hwnd && !W(s)->destroying) {
                    (void)w16_DestroyWindow(s);
                    again = 1;
                    break;
                }
            }
        }
    }
    w = W(hwnd);
    if (w == NULL) {
        return 1;
    }
    if (w->visible) {
        hide_sequence(w);
        w = W(hwnd);
        if (w == NULL) {
            return 1;
        }
    }
    if ((w->style & WS_CHILD) && !(w->exstyle & 0x00000004u)) {
        (void)w16_send(w->parent, WM_PARENTNOTIFY, WM_DESTROY, ((uint32_t)w->id << 16) | hwnd);
    }
    destroy_tree(hwnd);
    w = W(hwnd);
    if (w == NULL) {
        return 1;
    }
    unlink(w);
    free_tree(hwnd);
    if (g_active == hwnd) {
        g_active = 0u;
        W16_OBS_WND(OBS_WND_ACTIVATE, 0u, hwnd);
        activate_next(hwnd);
    }
    return 1;
}

/* ---- geometry API ------------------------------------------------------------------------------- */

void w16_GetWindowRect(uint16_t hwnd, vptr_t lprc)
{
    Wnd *w = W(hwnd);
    if (w != NULL) {
        w16_rect_write(lprc, &w->wr);
    }
}

void w16_GetClientRect(uint16_t hwnd, vptr_t lprc)
{
    Wnd *w = W(hwnd);
    W16Rect r;
    if (w == NULL) {
        return;
    }
    r.l = 0;
    r.t = 0;
    r.r = (int16_t)(w->cr.r - w->cr.l);
    r.b = (int16_t)(w->cr.b - w->cr.t);
    w16_rect_write(lprc, &r);
}

void w16_ScreenToClient(uint16_t hwnd, vptr_t lppt)
{
    Wnd *w = W(hwnd);
    if (w == NULL) {
        return;
    }
    mem_wr16(lppt, (uint16_t)(mem_rds16(lppt) - w->cr.l));
    mem_wr16(fp_add(lppt, 2u), (uint16_t)(mem_rds16(fp_add(lppt, 2u)) - w->cr.t));
}

static void move_children(Wnd *w, int dx, int dy)
{
    uint16_t s;
    for (s = w->child; s != 0u; s = W(s)->next) {
        Wnd *c = W(s);
        c->wr.l = (int16_t)(c->wr.l + dx);
        c->wr.r = (int16_t)(c->wr.r + dx);
        c->wr.t = (int16_t)(c->wr.t + dy);
        c->wr.b = (int16_t)(c->wr.b + dy);
        c->cr.l = (int16_t)(c->cr.l + dx);
        c->cr.r = (int16_t)(c->cr.r + dx);
        c->cr.t = (int16_t)(c->cr.t + dy);
        c->cr.b = (int16_t)(c->cr.b + dy);
        if (c->upd != NULL) {
            rgn_offset(c->upd, dx, dy);
        }
        move_children(c, dx, dy);
    }
}

/* WM_GETMINMAXINFO with CreateWindow's default values; the MINMAXINFO points the procedure left in
 * v[0..7] (ptMaxSize, ptMaxPosition, ptMinTrackSize, ptMaxTrackSize).  Returns 0 when the procedure
 * destroyed the window. */
static int send_minmax_all(uint16_t h, int16_t v[8])
{
    uint32_t mark = w16_scratch_mark();
    vptr_t mmi = w16_scratch_alloc(20u);
    int k;
    v[0] = W16_SCREEN_W + 2 * SM_CXFRAME;
    v[1] = W16_SCREEN_H + 2 * SM_CYFRAME;
    v[2] = -SM_CXFRAME;
    v[3] = -SM_CYFRAME;
    v[4] = 100;
    v[5] = 28;
    v[6] = W16_SCREEN_W + 2 * SM_CXFRAME;
    v[7] = W16_SCREEN_H + 2 * SM_CYFRAME;
    if (mmi != 0u) {
        for (k = 0; k < 8; k++) {
            mem_wr16(fp_add(mmi, 4u + 2u * (uint32_t)k), (uint16_t)v[k]);
        }
        (void)w16_send(h, WM_GETMINMAXINFO, 0u, mmi);
        for (k = 0; k < 8; k++) {
            v[k] = mem_rds16(fp_add(mmi, 4u + 2u * (uint32_t)k));
        }
        status_track_wide(h, &v[6]);          /* F362 */
    }
    w16_scratch_release(mark);
    return W(h) != NULL;
}

/* WM_GETMINMAXINFO with CreateWindow's default values; the tracking limits the procedure left in
 * *minx..*maxy.  Returns 0 when the procedure destroyed the window. */
static int send_minmax(uint16_t h, int16_t *minx, int16_t *miny, int16_t *maxx, int16_t *maxy)
{
    uint32_t mark = w16_scratch_mark();
    vptr_t mmi = w16_scratch_alloc(20u);
    *minx = 100;
    *miny = 28;
    *maxx = W16_SCREEN_W + 2 * SM_CXFRAME;
    *maxy = W16_SCREEN_H + 2 * SM_CYFRAME;
    if (mmi != 0u) {
        mem_wr16(fp_add(mmi, 4u), W16_SCREEN_W + 2 * SM_CXFRAME);     /* ptMaxSize */
        mem_wr16(fp_add(mmi, 6u), W16_SCREEN_H + 2 * SM_CYFRAME);
        mem_wr16(fp_add(mmi, 8u), (uint16_t)-SM_CXFRAME);           /* ptMaxPosition */
        mem_wr16(fp_add(mmi, 10u), (uint16_t)-SM_CYFRAME);
        mem_wr16(fp_add(mmi, 12u), 100u);                           /* ptMinTrackSize */
        mem_wr16(fp_add(mmi, 14u), 28u);
        mem_wr16(fp_add(mmi, 16u), W16_SCREEN_W + 2 * SM_CXFRAME);    /* ptMaxTrackSize */
        mem_wr16(fp_add(mmi, 18u), W16_SCREEN_H + 2 * SM_CYFRAME);
        (void)w16_send(h, WM_GETMINMAXINFO, 0u, mmi);
        *minx = mem_rds16(fp_add(mmi, 12u));
        *miny = mem_rds16(fp_add(mmi, 14u));
        *maxx = mem_rds16(fp_add(mmi, 16u));
        *maxy = mem_rds16(fp_add(mmi, 18u));
        status_track_wide(h, maxx);           /* F362 */
    }
    w16_scratch_release(mark);
    return W(h) != NULL;
}

/* apply a new window rectangle (screen coordinates): the client area, the children and the update
 * region follow; with `repaint` what the window uncovered is exposed and the window repainted
 * (REPAINT_FRAME: the window repainted only, nothing exposed: its rectangle stays and only its
 * frame changed, RV4 P47-R2); the titles of an icon before (was_icon) and after are repainted on
 * the desktop; WM_SIZE(size_wp) when the client size changed or `force_size`, then WM_MOVE when the
 * client origin moved (MoveWindow and the window states, P4-5) */
#define REPAINT_FRAME 2
static void set_rect(uint16_t hwnd, const W16Rect *nr, uint16_t size_wp, int force_size, int repaint,
                     int was_icon)
{
    Wnd *w = W(hwnd);
    W16Rect old = w->wr;
    W16Rect oldc = w->cr;
    W16Rect ot;
    int32_t px;
    int32_t py;
    int dx;
    int dy;
    int was_shown;
    W16Rgn *old_visible = NULL;
    /* A background window's move/resize exposes only pixels it previously
       owned. In particular, one-shot text in a higher dialog must not be
       erased merely because the map beneath it follows the host viewport. */
    if (repaint && repaint != REPAINT_FRAME && shown(w)) {
        old_visible = (W16Rgn *)host_alloc(sizeof *old_visible);
        vis_region(w, &old, 0, old_visible);
    }
    if (was_icon) {
        icon_title_at(w, &old, &ot);
    }
    w->wr = *nr;
    calc_client(w, &w->cr);
    dx = w->cr.l - oldc.l;
    dy = w->cr.t - oldc.t;
    if (dx != 0 || dy != 0) {
        move_children(w, dx, dy);
        if (w->upd != NULL) {
            rgn_offset(w->upd, dx, dy);
        }
    }
    W16_OBS_RECT(hwnd, &old, &w->wr);
    was_shown = shown(w);
    if (repaint && was_shown) {
        if (repaint != REPAINT_FRAME) {
            int i;
            if (old_visible != NULL)for (i = 0; i < old_visible->n; i++)expose(&old_visible->r[i], hwnd);
        }
        if (W(hwnd) != NULL) {
            invalidate_tree(W(hwnd));         /* unless destroyed meanwhile (F16) */
        }
    }
    host_free(old_visible);
    w = W(hwnd);
    if (w == NULL) {
        return;
    }
    if (was_icon && was_shown) {
        desktop_expose(&ot);
    }
    if ((w->style & WS_MINIMIZE) && shown(w)) {
        title_expose(w, &w->wr);
    }
    if (force_size || w->cr.r - w->cr.l != oldc.r - oldc.l || w->cr.b - w->cr.t != oldc.b - oldc.t) {
        (void)w16_send(hwnd, WM_SIZE, size_wp, ((uint32_t)(uint16_t)(w->cr.b - w->cr.t) << 16) |
                                                (uint16_t)(w->cr.r - w->cr.l));
        w = W(hwnd);
    }
    if (w != NULL && (dx != 0 || dy != 0)) {
        parent_origin(w, &px, &py);
        (void)w16_send(hwnd, WM_MOVE, 0u, ((uint32_t)(uint16_t)(w->cr.t - py) << 16) |
                                          (uint16_t)(w->cr.l - px));
    }
}

int16_t w16_MoveWindow(uint16_t hwnd, int16_t nLeft, int16_t nTop, int16_t nWidth, int16_t nHeight,
                       int16_t fRepaint)
{
    Wnd *w = W(hwnd);
    W16Rect nr;
    int32_t px;
    int32_t py;
    int st;
    if (w == NULL || hwnd == g_desktop) {
        return 0;
    }
    /* MoveWindow is SetWindowPos without SWP_NOSIZE, whose WM_WINDOWPOSCHANGING DefWindowProc
     * handles for an overlapped window or one with a sizing border: WM_GETMINMAXINFO, and the new
     * size limited to the tracking sizes (platform fact (inferred) from the SDK's description of
     * WM_WINDOWPOSCHANGING).  As in CreateWindow, only a sizing border limits the size (choice).
     * WM_WINDOWPOSCHANGING and WM_WINDOWPOSCHANGED themselves are not sent: no procedure of the
     * game handles them (choice).  WdwMapOpen's MoveWindow (1208:0C58) comes before its window
     * data exists, so the map window's own limits are not yet in force there: with a civ.prf
     * map rectangle larger than the screen the window is limited to the screen plus its frame.
     * A minimized window's size is not limited (P4-5; rules in the header). */
    if (((w->style & WS_THICKFRAME) != 0u || (w->style & (WS_POPUP | WS_CHILD)) == 0u) &&
        !(w->style & WS_MINIMIZE)) {
        int16_t minx;
        int16_t miny;
        int16_t maxx;
        int16_t maxy;
        if (!send_minmax(hwnd, &minx, &miny, &maxx, &maxy)) {
            return 1;
        }
        w = W(hwnd);
        if (w->style & WS_THICKFRAME) {
            if (nWidth < minx) {
                nWidth = minx;
            }
            if (nHeight < miny) {
                nHeight = miny;
            }
            if (nWidth > maxx) {
                nWidth = maxx;
            }
            if (nHeight > maxy) {
                nHeight = maxy;
            }
        }
    }
    parent_origin(w, &px, &py);
    nr.l = (int16_t)(px + nLeft);
    nr.t = (int16_t)(py + nTop);
    nr.r = (int16_t)(px + nLeft + nWidth);
    nr.b = (int16_t)(py + nTop + nHeight);
    /* Port adaptation (FIDELITY F96; the user's report of 2026-10-10): a top-level window placed
     * wholly outside the 640x480 screen is moved inside it as far as its size allows, keeping its
     * size.  civ.prf rectangles saved on a larger screen (the original under OTVDM on a 2560x1600
     * desktop: the Status window at 0,1239..168,1600; WdwStatusOpen 1218:043F takes them unchecked)
     * would otherwise leave the window unreachable; Windows 3.1 left it there.  The game learns the
     * position through WM_MOVE as for any other move. */
    if ((w->style & (WS_CHILD | WS_MINIMIZE)) == 0u &&
        (nr.r <= 0 || nr.b <= 0 || nr.l >= W16_SCREEN_W || nr.t >= W16_SCREEN_H)) {
        int32_t wd = (int32_t)nr.r - nr.l;
        int32_t ht = (int32_t)nr.b - nr.t;
        int32_t l = nr.l;
        int32_t t = nr.t;
        if (l + wd > W16_SCREEN_W) {
            l = W16_SCREEN_W - wd;
        }
        if (t + ht > W16_SCREEN_H) {
            t = W16_SCREEN_H - ht;
        }
        l = l < 0 ? 0 : l;
        t = t < 0 ? 0 : t;
        nr.l = (int16_t)l;
        nr.t = (int16_t)t;
        nr.r = (int16_t)(l + wd);
        nr.b = (int16_t)(t + ht);
    }
    st = state_of(w);
    set_rect(hwnd, &nr, st == ST_MIN ? SIZE_MINIMIZED : st == ST_MAX ? SIZE_MAXIMIZED : SIZE_RESTORED, 0,
             fRepaint != 0, st == ST_MIN);
    w = W(hwnd);
    if (w != NULL && (w->style & WS_MINIMIZE)) {
        w->icon = w->wr;                      /* the icon position (P4-5) */
        w->icon_set = 1u;
    }
    return 1;
}

/* ---- the window states (P4-5; rules in the header) ------------------------------------------- */

/* the visible WS_POPUP windows that h owns, hidden (show 0) or shown again (show 1) */
static void owned_popups(uint16_t h, int show)
{
    Wnd *d = W(g_desktop);
    uint16_t list[W16_HWND_COUNT];
    uint32_t n = 0;
    uint32_t k;
    uint16_t s;
    for (s = d->child; s != 0u && n < W16_HWND_COUNT; s = W(s)->next) {
        Wnd *o = W(s);
        if (o->owner == h && (o->style & WS_POPUP) && !o->destroying &&
            (show ? o->owner_hid != 0u : o->visible != 0u)) {
            list[n++] = s;
        }
    }
    for (k = 0; k < n; k++) {
        Wnd *o = W(list[k]);
        if (o == NULL) {
            continue;
        }
        if (show) {
            o->owner_hid = 0u;
            (void)w16_send(list[k], WM_SHOWWINDOW, 1u, SW_PARENTOPENING);
        } else {
            (void)w16_send(list[k], WM_SHOWWINDOW, 0u, SW_PARENTCLOSING);
            o = W(list[k]);
            if (o != NULL && !o->visible) {
                o->owner_hid = 1u;
            }
        }
    }
}

/* the icon's rectangle: its earlier position, else the first slot that no other icon overlaps */
static void icon_place(const Wnd *w, W16Rect *r)
{
    Wnd *d = W(g_desktop);
    int k;
    if (w->icon_set) {
        *r = w->icon;
        return;
    }
    for (k = 0; k < W16_SCREEN_W / SM_CXICONSPACING; k++) {
        uint16_t s;
        int used = 0;
        r->l = (int16_t)(k * SM_CXICONSPACING + (SM_CXICONSPACING - SM_CXICON) / 2);
        r->t = (int16_t)(W16_SCREEN_H - SM_CYICONSPACING + 4);
        r->r = (int16_t)(r->l + SM_CXICON);
        r->b = (int16_t)(r->t + SM_CYICON);
        for (s = d->child; s != 0u; s = W(s)->next) {
            const Wnd *o = W(s);
            W16Rect x;
            if (o != w && o->visible && (o->style & WS_MINIMIZE) && w16_rect_intersect(&x, &o->wr, r)) {
                used = 1;
            }
        }
        if (!used) {
            return;
        }
    }                                         /* every slot used: the last one (choice) */
}

/* the maximized rectangle (rules in the header); 0 when the procedure destroyed the window */
static int max_rect(uint16_t h, W16Rect *r)
{
    int16_t v[8];
    int32_t cx;
    int32_t cy;
    if (!send_minmax_all(h, v)) {
        return 0;
    }
    cx = v[0];
    cy = v[1];
    if (W(h)->style & WS_THICKFRAME) {
        cx = cx < v[4] ? v[4] : cx > v[6] ? v[6] : cx;
        cy = cy < v[5] ? v[5] : cy > v[7] ? v[7] : cy;
    }
    r->l = v[2];
    r->t = v[3];
    r->r = (int16_t)(v[2] + cx);
    r->b = (int16_t)(v[3] + cy);
    return 1;
}

static void set_state(uint16_t h, int target)
{
    Wnd *w = W(h);
    int from = state_of(w);
    W16Rect nr;
    uint16_t size_wp;
    if (from == ST_NORMAL) {
        w->normal = w->wr;
    }
    if (target == ST_MIN) {
        w->restore_max = (uint8_t)(from == ST_MAX);
        owned_popups(h, 0);
        if (g_focus != 0u && (g_focus == h || w16_IsChild(h, g_focus))) {
            set_focus_raw(0u);
        }
        w = W(h);
        if (w == NULL) {
            return;
        }
        icon_place(w, &nr);
        upd_clear(w);
        w->style = (w->style & ~WS_MAXIMIZE) | WS_MINIMIZE;
        w->icon = nr;
        w->icon_set = 1u;
        size_wp = SIZE_MINIMIZED;
    } else if (target == ST_MAX) {
        if (!max_rect(h, &nr)) {
            return;
        }
        w = W(h);
        w->style = (w->style & ~WS_MINIMIZE) | WS_MAXIMIZE;
        size_wp = SIZE_MAXIMIZED;
    } else {
        nr = w->normal;
        w->style &= ~(WS_MINIMIZE | WS_MAXIMIZE);
        size_wp = SIZE_RESTORED;
    }
    set_rect(h, &nr, size_wp, 1, 1, from == ST_MIN);
    if (from == ST_MIN && target != ST_MIN && W(h) != NULL) {
        owned_popups(h, 1);
        if (g_active == h && g_focus == 0u && W(h) != NULL) {
            set_focus_raw(h);                 /* the focus comes back with the window */
        }
    }
}

/* ---- civ64's game screen follows the host window (FIDELITY F110; w16_int.h) ----------------------
 * The user's direction of 2026-10-11: once the game has begun, enlarging or shrinking the host
 * window enlarges or shrinks the game screen at once, so that the game's windows can be rearranged
 * and sized as the player likes.  The scale stays the game start's (present_game_screen_follow).
 * It happens at the game's own PeekMessage calls without a message range (its main and dialog
 * loops, which dispatch the player's own moves and sizes; not its key and mouse pumps), outside the
 * window manager's menu, scroll-bar and move/size loops: at an application's message loop, as
 * Windows 3.1 delivered the Task List's Tile and Cascade (choice).  The top-level visible windows
 * then follow, by the window states' set_rect or MoveWindow, so that the game learns their sizes and
 * positions through WM_SIZE and WM_MOVE as for the player's moves:
 * - a maximized window is maximized again on the new screen;
 * - an icon on the bottom row stays on it;
 * - a normal window's right or bottom edge that lay on the old screen's edge stays on the edge:
 *   the map window (class CIV) by its size, any other window by its position (F105's rule);
 * - a window that lay inside the old screen is kept inside the new one, moved and, with a sizing
 *   border, sized; one that ends wholly outside is moved inside (F96).
 * What the screen gained is exposed. */
static int same_rect(const W16Rect *a, const W16Rect *b)
{
    return a->l == b->l && a->t == b->t && a->r == b->r && a->b == b->b;
}

/* move r inside the screen; with `sizable` also narrower or lower when it is larger */
static void keep_inside(W16Rect *r, int sizable)
{
    int32_t l = r->l;
    int32_t t = r->t;
    int32_t rr = r->r;
    int32_t b = r->b;
    if (rr > W16_SCREEN_W) {
        l -= rr - W16_SCREEN_W;
        rr = W16_SCREEN_W;
    }
    if (l < 0) {
        rr = sizable ? rr : rr - l;
        l = 0;
    }
    if (b > W16_SCREEN_H) {
        t -= b - W16_SCREEN_H;
        b = W16_SCREEN_H;
    }
    if (t < 0) {
        b = sizable ? b : b - t;
        t = 0;
    }
    r->l = (int16_t)l;
    r->t = (int16_t)t;
    r->r = (int16_t)rr;
    r->b = (int16_t)b;
}

static int windowless_one_fill(void)
{
#if CIV_OBSERVER
    /* The underlying game geometry is shared by all profiles. Prepare it
       during native play too, so a later Windows/DOS switch cannot reveal
       an old, smaller windowless canvas before the next application poll. */
    return present_one_to_one_active() && present_windowless();
#else
    return 0;
#endif
}

static int windowless_map_left(const Wnd *map)
{
    int left = map->wr.l;
#if CIV_OBSERVER
    int32_t edge;
    /* DISPLAY-69 (F359 amended): the client begins right of the World Map / Status column's windows (the map window's
       left frame on their right frame, as F103's default layout), never under them: F359 put it at the canvas's
       map origin (the column's client width) taken as a screen x, six columns under the column's right frames.
       The presentation's wait (pwl_core_geometry_pending) uses the same rule (pwl_map_left_of). */
    if (pwl_core_map_left(&edge)) {
        left = edge;
    } else if (pwl_geo_active()) {
        left = pwl_map_left_of(pwl_scene(), pwl_arr());
    } else {
        uint16_t h;
        int column = 0;
        Wnd *desktop = W(g_desktop);
        for (h = desktop ? desktop->child : 0u; h != 0u;) {
            const Wnd *w = W(h);
            if (!w) break;
            h = w->next;
            if (w->destroying || !w->visible || (w->style & WS_MINIMIZE) || w->cls < 0) continue;
            /* the column's windows left of the map's centre: their right edges (the column need not start at 0) */
            if ((name_eq(g_cls[w->cls].name, "WdwSmMap") || name_eq(g_cls[w->cls].name, "WdwStatus")) &&
                (int32_t)w->wr.l + w->wr.r < (int32_t)map->wr.l + map->wr.r) {
                if (w->wr.r > column) column = w->wr.r;
            }
        }
        left = column > 0 ? column - 1 : 0;
    }
#endif
    if (left < 0) left = 0;
    if (left > W16_SCREEN_W - 160) left = W16_SCREEN_W - 160;
    return left;
}

static Wnd *map_filled(void);
static void map_fill_rect(const Wnd *w, W16Rect *nr);
static void map_fill_screen(int ow, int oh);

static void follow_window(uint16_t h, int ow, int oh, int fill_map)
{
    Wnd *w = W(h);
    W16Rect nr;
    int dw = W16_SCREEN_W - ow;
    int dh = W16_SCREEN_H - oh;
    if (w == NULL || w->parent != g_desktop || w->destroying || !w->visible) {
        return;
    }
    if (w == map_filled() && !(w->style & WS_MINIMIZE)) {
        map_fill_rect(w, &nr);                /* NATIVE-WINDOWS-08: the filled map window fills the new screen */
        if (!same_rect(&nr, &w->wr)) {
            set_rect(h, &nr, SIZE_RESTORED, 0, 1, 0);
        }
        return;
    }
    nr = w->wr;
    if (w->style & WS_MAXIMIZE) {
        if (max_rect(h, &nr) && W(h) != NULL && !same_rect(&nr, &W(h)->wr)) {
            set_rect(h, &nr, SIZE_MAXIMIZED, 0, 1, 0);
        }
        return;
    }
    if (w->style & WS_MINIMIZE) {
        if (nr.t == oh - SM_CYICONSPACING + 4) {
            nr.t = (int16_t)(nr.t + dh);      /* the icon row follows the bottom */
            nr.b = (int16_t)(nr.b + dh);
        }
        keep_inside(&nr, 0);
        if (!same_rect(&nr, &w->wr)) {
            w->icon = nr;
            set_rect(h, &nr, SIZE_MINIMIZED, 0, 1, 1);
        }
        return;
    }
    if (fill_map && w->cls >= 0 && name_eq(g_cls[w->cls].name, "CIV")) {
        nr.l = (int16_t)windowless_map_left(w);
        nr.t = 0;
        nr.r = (int16_t)W16_SCREEN_W;
        nr.b = (int16_t)W16_SCREEN_H;
        if (!same_rect(&nr, &w->wr))
            (void)w16_MoveWindow(h, nr.l, nr.t, (int16_t)(nr.r - nr.l), (int16_t)(nr.b - nr.t), 1);
        return;
    }
    {
        int stretch = w->cls >= 0 && name_eq(g_cls[w->cls].name, "CIV");
        int inside = nr.l >= 0 && nr.t >= 0 && nr.r <= ow && nr.b <= oh;
        int outside;
        /* NATIVE-WINDOWS-09 (docs/native-windows-record.md 15): while the map window fills the screen, a window snapped
         * to the host's inner right or bottom edge has its native frame's visible border on that edge and its Win16
         * frame (SM_CXFRAME wide) partly beyond it: such an edge counts as on the screen's edge, so the docked window
         * keeps its place at that edge when the host grows or shrinks */
        int slack = !stretch && map_filled() != NULL && (w->style & WS_CAPTION) == WS_CAPTION ? SM_CXFRAME : 0;
        if (nr.r == ow || (nr.r > ow && nr.r <= ow + slack)) {
            nr.l = (int16_t)(nr.l + (stretch ? 0 : dw));
            nr.r = (int16_t)(nr.r + dw);
        }
        if (nr.b == oh || (nr.b > oh && nr.b <= oh + slack)) {
            nr.t = (int16_t)(nr.t + (stretch ? 0 : dh));
            nr.b = (int16_t)(nr.b + dh);
        }
        if (inside) {
            keep_inside(&nr, (w->style & WS_THICKFRAME) != 0u);
        }
        outside = nr.r <= 0 || nr.b <= 0 || nr.l >= W16_SCREEN_W || nr.t >= W16_SCREEN_H;
        if (!same_rect(&nr, &w->wr) || outside) {
            (void)w16_MoveWindow(h, nr.l, nr.t, (int16_t)(nr.r - nr.l), (int16_t)(nr.b - nr.t), 1);
        }
    }
}

/* DISPLAY-69 (F; the user's report of 2026-11-25 via the DISPLAY-69 probes): a screen follow's resizes (1:1's game
 * screen, F357/F359) can make a window so large that the game's own WM_SIZE range (the map's vertical one,
 * UpdateMapViewMetrics 1208:1117: 0 .. 1600 - client height) clamps the position, as Windows 3.1 does, and a later
 * follow back does not restore it: after 1:1 on and off the map's thumb stayed at the bottom with the view unchanged
 * (the game sets the position only when the view moves).  While a follow runs, a position its range lowered is held
 * (sb_want) and given back, as far as a later range admits it, by a later range of a follow; a program's
 * SetScrollPos or a range outside a follow ends the hold (Windows 3.1's rule again).  The bars of the followed windows
 * are painted at the follow's end (the frame was painted before WM_SIZE gave the new range).  The original's screens
 * never held such a window, so the game's own behaviour on them is unchanged (**choice**, presentation of F357) */
static int g_in_follow;
static int has_bar(const Wnd *w, int16_t fnBar);

void w16_screen_follow(void)
{
    uint16_t list[64];
    int n = 0;
    int i;
    int ow = W16_SCREEN_W;
    int oh = W16_SCREEN_H;
    int fill_map = windowless_one_fill();
    int32_t gw = 0;
    int32_t gh = 0;
    uint16_t s;
    Wnd *d = W(g_desktop);
    if (!g_game_began || d == NULL || w16_sys_loop_active() || !host_game_screen_follow(&gw, &gh)) {
        return;
    }
    gw = gw < W16_SCREEN_BASE_W ? W16_SCREEN_BASE_W : (gw > W16_SCREEN_MAX_W ? W16_SCREEN_MAX_W : gw);
    gh = gh < W16_SCREEN_BASE_H ? W16_SCREEN_BASE_H : (gh > W16_SCREEN_MAX_H ? W16_SCREEN_MAX_H : gh);
    if (gw == ow && gh == oh && !fill_map) {
        return;
    }
    w16_set_screen_size((int)gw, (int)gh);
    if (map_filled() != NULL) {
        map_fill_screen(ow, oh);
    }
    /* the windows first: their procedures may create and destroy windows meanwhile (F15) */
    for (s = d->child; s != 0u && n < (int)(sizeof list / sizeof list[0]); s = W(s)->next) {
        list[n++] = s;
    }
    g_in_follow = 1;
    for (i = 0; i < n; i++) {
        Wnd *w = W(list[i]);
        if (w != NULL && (gw != ow || gh != oh ||
            (w->cls >= 0 && name_eq(g_cls[w->cls].name, "CIV")))) {
            follow_window(list[i], ow, oh, fill_map);
        }
    }
    g_in_follow = 0;
    for (i = 0; i < n; i++) {
        Wnd *w = W(list[i]);
        int b;
        for (b = 0; w != NULL && b < 2; b++) {
            if (has_bar(w, (int16_t)b)) {
                nc_paint_bar(w, b);             /* DISPLAY-69 (F): the thumb of the final range and position */
            }
        }
    }
    if (gw > ow) {
        W16Rect g = {(int16_t)ow, 0, (int16_t)gw, (int16_t)gh};
        expose(&g, 0u);
    }
    if (gh > oh) {
        W16Rect g = {0, (int16_t)oh, (int16_t)gw, (int16_t)gh};
        expose(&g, 0u);
    }
    if (w16_trace_fn != NULL && (gw != ow || gh != oh)) {
        w16_trace_fn("screen", (uint32_t)gw, (uint32_t)gh, "game screen follows the host (F110)");
    }
}

/* OPT-DISPLAY-NATIVE-MENU (host.h): the back end's request, applied at the game's next PeekMessage without a range
 * (as the game screen follows the host, F110), outside w16's menu, scroll, move and size loops and while no window
 * holds the capture: each shown top-level window with a menu gets its frame again, as SetMenu changes it in
 * Windows 3.1: the client grows by the bar (or shrinks), WM_SIZE and WM_MOVE, the whole window drawn again */
void w16_native_menu_want(int on)
{
    g_native_want = on != 0;
}

void w16_native_menu_follow(void)
{
    uint16_t list[64];
    int n = 0;
    int i;
    uint16_t s;
    Wnd *d = W(g_desktop);
    if (g_native_want == g_native_bar || d == NULL || w16_sys_loop_active() || g_capture != 0u) {
        return;
    }
    g_native_bar = g_native_want;
    for (s = d->child; s != 0u && n < (int)(sizeof list / sizeof list[0]); s = W(s)->next) {
        list[n++] = s;
    }
    for (i = 0; i < n; i++) {
        Wnd *w = W(list[i]);
        if (w != NULL && w->menu != 0u && !(w->style & (WS_CHILD | WS_MINIMIZE)) && !w->destroying) {
            W16Rect wr = w->wr;
            set_rect(list[i], &wr, (w->style & WS_MAXIMIZE) ? SIZE_MAXIMIZED : SIZE_RESTORED, 0, 1, 0);
        }
    }
    if (w16_trace_fn != NULL) {
        w16_trace_fn("menu", (uint32_t)g_native_bar, 0u, "the native menu shows the menu bars (OPT-DISPLAY-NATIVE-MENU)");
    }
}

int w16_native_menu_shown(void)
{
    return g_native_bar;
}

/* OPT-DISPLAY-SYS75 (host.h): the back end's request for the skin, applied as the native menu's (at the game's next
 * PeekMessage without a range, outside the loops and the capture): the desktop and every frame drawn again, and
 * the client areas of the built-in controls (they draw their faces in the skin); the game's own client areas keep
 * their pixels, as nothing of their geometry changes */
void w16_skin_want(int on)
{
    g_skin_want = on != 0;
}

static void skin_redraw(uint16_t h)
{
    Wnd *w = W(h);
    uint16_t s;
    if (w == NULL || !w->visible) {
        return;
    }
    (void)w16_send(h, WM_NCPAINT, 1u, 0u);
    w = W(h);
    if (w == NULL) {
        return;
    }
    if (g_cls[w->cls].builtin == BI_CONTROL) {
        upd_add(w, &w->cr, 1);
    }
    if (w->style & WS_MINIMIZE) {
        return;
    }
    s = w->child;
    while (s != 0u) {
        uint16_t nx = W(s)->next;             /* read first (as expose_tree_rgn, F15) */
        skin_redraw(s);
        if (W(h) == NULL || nx == 0u || W(nx) == NULL || W(nx)->parent != h) {
            break;
        }
        s = nx;
    }
}

void w16_skin_follow(void)
{
    W16Rect screen = { 0, 0, W16_SCREEN_W, W16_SCREEN_H };
    Wnd *d = W(g_desktop);
    uint16_t s;
    if (g_skin_want == g_skin || d == NULL || w16_sys_loop_active() || g_capture != 0u) {
        return;
    }
    g_skin = g_skin_want;
    desktop_expose(&screen);                  /* the icons' titles */
    s = d->child;
    while (s != 0u) {
        uint16_t nx = W(s)->next;
        skin_redraw(s);
        if (nx == 0u || W(nx) == NULL || W(nx)->parent != g_desktop) {
            break;
        }
        s = nx;
    }
    if (w16_trace_fn != NULL) {
        w16_trace_fn("skin", (uint32_t)g_skin, 0u, "the System 7 skin (OPT-DISPLAY-SYS75)");
    }
}

int w16_skin(void)
{
    return g_skin;
}

int w16_chrome_face(void)
{
    return chrome_face();
}

uint16_t w16_native_menu(uint16_t *hmenu, uint32_t *gen)
{
    uint16_t s;
    Wnd *d = W(g_desktop);
    *hmenu = 0u;
    *gen = w16_menu_generation();
    if (!g_native_bar || d == NULL) {
        return 0u;
    }
    for (s = d->child; s != 0u; s = W(s)->next) {
        Wnd *w = W(s);
        if (w == NULL) {
            break;
        }
        if (w->menu != 0u && !(w->style & WS_CHILD) && !w->destroying && shown(w)) {
            *hmenu = w->menu;
            return s;
        }
    }
    return 0u;
}

int w16_native_menu_click(void)
{
    uint16_t hmenu;
    uint32_t gen;
    uint16_t owner = w16_native_menu(&hmenu, &gen);
    Wnd *w = W(owner);
    if (w == NULL || (w->style & WS_DISABLED) || w16_sys_loop_active()) {
        return 0;                              /* no owner; a disabled window takes no click (a modal dialog) */
    }
    return w16_queue_post(owner, WM_SYSCOMMAND, (uint16_t)(SC_MOUSEMENU | HTMENU), 0u) == 0;
}

/* OPT-DISPLAY-NATIVE-WINDOWS-08 (host.h): the CIVILIZATION window fills the screen with its client, its frame,
 * caption and scroll bars outside it, as the back end's host window shows them natively.  Applied at the game's next
 * PeekMessage without a range, after the native menu, outside the loops and the capture; the rectangle is placed as
 * set_rect places it (WM_SIZE, WM_MOVE), past WM_GETMINMAXINFO's limits, which a window larger than the screen
 * needs.  The window's normal rectangle is kept and given back when the back end no longer asks for it. */
static int has_bar(const Wnd *w, int16_t fnBar);

static int g_map_want;               /* asked for by the back end */
static uint16_t g_map_fill;          /* the filled window, 0: none */
static uint32_t g_map_serial;        /* its Wnd.serial (the handle may be used again) */
static W16Rect g_map_normal;         /* its rectangle before the fill */
static int g_map_sw;                 /* the screen's size then (the edges on it follow the screen) */
static int g_map_sh;
static int g_map_none;               /* MODERN-18: the last search found no CIV window (traced once) */

static Wnd *map_filled(void)
{
    Wnd *w = W(g_map_fill);
    if (w == NULL || w->serial != g_map_serial || w->destroying) {
        g_map_fill = 0u;
        return NULL;
    }
    return w;
}

/* the window's rectangle whose client is the screen */
static void map_fill_rect(const Wnd *w, W16Rect *nr)
{
    W16Rect in;
    nc_insets(w->style, w->exstyle, bar_shown(w), &in);
    nr->l = (int16_t)-in.l;
    nr->t = (int16_t)-in.t;
    nr->r = (int16_t)(W16_SCREEN_W + in.r);
    nr->b = (int16_t)(W16_SCREEN_H + in.b);
}

/* the normal rectangle for the current screen: an edge on the screen's edge then follows it (F105's rule), and it
 * stays inside the screen */
static void map_normal_now(const Wnd *w, W16Rect *nr)
{
    *nr = g_map_normal;
    if (nr->r == g_map_sw) {
        nr->r = (int16_t)W16_SCREEN_W;
    }
    if (nr->b == g_map_sh) {
        nr->b = (int16_t)W16_SCREEN_H;
    }
    keep_inside(nr, (w->style & WS_THICKFRAME) != 0u);
}

void w16_native_map_want(int on)
{
    g_map_want = on != 0;
}

/* NW-09d: the windows under frameless window w's frame and caption (its rectangle less its body) painted again: a
 * move or size of the window copied or left pixels there that its frame no longer covers */
static void nf_expose_ring(const Wnd *w, uint16_t s)
{
    W16Rgn *g = (W16Rgn *)host_alloc(sizeof *g);
    W16Rect body;
    int i;
    nf_body(w, &body);
    rgn_set(g, &w->wr);
    rgn_sub_rect(g, &body);
    for (i = 0; i < g->n; i++) {
        expose(&g->r[i], s);
    }
    host_free(g);
}

/* NW-09d: the frameless windows now (the back end's answer at this PeekMessage); a window becoming frameless shows
 * the windows below in its frame and caption rows (exposed), one no longer frameless draws its frame again */
static void nf_follow(void)
{
    Wnd *d = W(g_desktop);
    uint16_t s;
    int on;
    if (d == NULL || w16_sys_loop_active() || g_capture != 0u) {
        return;
    }
    on = map_filled() != NULL && w16_native_frameless_fn != NULL;
    for (s = d->child; s != 0u;) {
        Wnd *w = W(s);
        uint16_t nx;
        uint8_t nf;
        if (w == NULL) {
            break;
        }
        nx = w->next;
        nf = (uint8_t)(on && s != g_map_fill && !w->destroying && w->visible && !(w->style & WS_MINIMIZE) &&
                       w16_native_frameless_fn(s) ? 1 : 0);
        if (nf) {
            NcParts p;
            W16Rect body;
            nc_parts(w, &p);
            body = p.inner;
            if (!w16_rect_empty(&p.cap)) {
                body.t = p.cap.b;
            }
            w->nfi.l = (int16_t)(body.l - w->wr.l);
            w->nfi.t = (int16_t)(body.t - w->wr.t);
            w->nfi.r = (int16_t)(w->wr.r - body.r);
            w->nfi.b = (int16_t)(w->wr.b - body.b);
        }
        if (nf && w->nf && (w->nfr.l != w->wr.l || w->nfr.t != w->wr.t || w->nfr.r != w->wr.r ||
                            w->nfr.b != w->wr.b)) {
            nf_expose_ring(w, s);       /* moved or sized: what lies under its frame and caption painted again */
        }
        w->nfr = w->wr;
        if (nf != w->nf) {
            W16Rect area = w->wr;
            w->nf = nf;
            if (w16_trace_fn != NULL) {
                w16_trace_fn("frameless", (uint32_t)nf, (uint32_t)s, "the back end draws its frame (NW-09d)");
            }
            if (nf) {
                expose(&area, s);       /* the windows below show through its frame and caption */
            } else {
                (void)w16_send(s, WM_NCPAINT, 1u, 0u);   /* its frame again */
            }
        }
        if (nx == 0u || W(nx) == NULL || W(nx)->parent != g_desktop) {
            break;
        }
        s = nx;
    }
}

static void map_follow(void);

void w16_native_map_follow(void)
{
    map_follow();
    nf_follow();                      /* NW-09d */
}

static void map_follow(void)
{
    Wnd *d = W(g_desktop);
    Wnd *w;
    W16Rect nr;
    uint16_t s;
    {
        /* MODERN-18: the trace (CIV64_NW_TRACE) names what keeps the map window from following the back end's want:
         * a system loop, or the capture (b: its window); only while the map window is wanted or filled, so a run
         * without OS Native windows has no such event (the base trace, events.log, stays the G-1 baseline's) */
        static int last_block = -1;
        int block = d == NULL ? 1 : w16_sys_loop_active() ? 2 : g_capture != 0u ? 3 : 0;
        if (!g_map_want && g_map_fill == 0u) {
            last_block = -1;
        } else {
            if (block != last_block && w16_trace_fn != NULL) {
                w16_trace_fn("mapblock", (uint32_t)block, (uint32_t)g_capture,
                             block == 0 ? "the map window follows the want again"
                             : block == 2 ? "a system loop: the map window waits (NATIVE-WINDOWS-08)"
                                          : "the capture: the map window waits (NATIVE-WINDOWS-08)");
            }
            last_block = block;
        }
    }
    if (d == NULL || w16_sys_loop_active() || g_capture != 0u) {
        return;
    }
    w = map_filled();
    if (!g_map_want) {
        if (w != NULL) {
            uint16_t h = g_map_fill;
            g_map_fill = 0u;
            map_normal_now(w, &nr);
            if (!(w->style & WS_MINIMIZE)) {
                (void)w16_MoveWindow(h, nr.l, nr.t, (int16_t)(nr.r - nr.l), (int16_t)(nr.b - nr.t), 1);
            }
            if (w16_trace_fn != NULL) {
                w16_trace_fn("mapfill", 0u, (uint32_t)h, "the map window back in its rectangle (NATIVE-WINDOWS-08)");
            }
        }
        return;
    }
    if (w != NULL && (w->style & WS_MINIMIZE)) {
        return;                               /* minimized meanwhile: it keeps its icon until restored */
    }
    if (w == NULL) {
        for (s = d->child; s != 0u; s = W(s)->next) {
            Wnd *c = W(s);
            if (c == NULL) {
                break;
            }
            if (!c->destroying && c->cls >= 0 && name_eq(g_cls[c->cls].name, "CIV") && c->visible &&
                !(c->style & WS_MINIMIZE)) {
                w = c;
                break;
            }
        }
        if (w == NULL) {
            if (w16_trace_fn != NULL && !g_map_none) {
                w16_trace_fn("mapfill", 2u, 0u, "no shown CIV window to fill (NATIVE-WINDOWS-08)");
            }
            g_map_none = 1;                   /* MODERN-18: traced once until one is found */
            return;
        }
        g_map_none = 0;
        g_map_fill = s;
        g_map_serial = w->serial;
        g_map_normal = (w->style & WS_MAXIMIZE) ? w->normal : w->wr;
        g_map_sw = W16_SCREEN_W;
        g_map_sh = W16_SCREEN_H;
        w->style &= ~WS_MAXIMIZE;             /* the fill is a restored rectangle */
        if (w16_trace_fn != NULL) {
            w16_trace_fn("mapfill", 1u, (uint32_t)s, "the map window fills the screen (NATIVE-WINDOWS-08)");
        }
    }
    map_fill_rect(w, &nr);
    if (!same_rect(&nr, &w->wr)) {
        set_rect(g_map_fill, &nr, SIZE_RESTORED, 0, 1, 0);
    }
}

uint16_t w16_native_map(void)
{
    return map_filled() != NULL ? g_map_fill : 0u;
}

static int hook_next_paint(int any, uint16_t filter, uint16_t *hwnd);

/* MODERN-26 (host.h w16_layout_pending): the game's screen does not follow the host yet. The frame last presented
 * (fw x fh) is not the screen's size, the screen is not the size the host asks (w16_screen_follow at the next
 * PeekMessage, F110), the map window is wanted to fill the screen (NATIVE-WINDOWS-08) and does not yet (map_follow
 * at that PeekMessage), or a shown window has not painted what the move or size exposed (its WM_PAINT pending);
 * MODERN-35: or the native menu's want is not applied yet (w16_native_menu_follow at that PeekMessage). 0 before the
 * game began, and while a system loop or the capture keeps them from following (those wait for the player's input).
 * Reads only. */
int w16_layout_pending(int32_t fw, int32_t fh)
{
    int32_t gw = 0;
    int32_t gh = 0;
    Wnd *d = W(g_desktop);
    Wnd *w;
    W16Rect nr;
    uint16_t s;
    if (!g_game_began || d == NULL || w16_sys_loop_active()) {
        return 0;
    }
    if (fw != W16_SCREEN_W || fh != W16_SCREEN_H) {
        return 1;
    }
    if (host_game_screen_follow(&gw, &gh)) {
        gw = gw < W16_SCREEN_BASE_W ? W16_SCREEN_BASE_W : (gw > W16_SCREEN_MAX_W ? W16_SCREEN_MAX_W : gw);
        gh = gh < W16_SCREEN_BASE_H ? W16_SCREEN_BASE_H : (gh > W16_SCREEN_MAX_H ? W16_SCREEN_MAX_H : gh);
        if (gw != W16_SCREEN_W || gh != W16_SCREEN_H) {
            return 1;
        }
    }
    if (hook_next_paint(1, 0u, &s)) {
        return 1;                             /* the game paints the new layout still */
    }
    if (g_native_want != g_native_bar && g_capture == 0u) {
        return 1;                             /* MODERN-35: the menu bars come or go at that PeekMessage
                                                 (w16_native_menu_follow): the windows with menus change their frames,
                                                 and the back end's native bar then takes the stage's client */
    }
    if (!g_map_want || g_capture != 0u) {
        return 0;
    }
    w = map_filled();
    if (w != NULL) {
        if (w->style & WS_MINIMIZE) {
            return 0;
        }
        map_fill_rect(w, &nr);
        return !same_rect(&nr, &w->wr);
    }
    for (s = d->child; s != 0u; s = W(s)->next) {   /* map_follow's candidate: the first shown CIV window */
        const Wnd *c = W(s);
        if (c == NULL) {
            break;
        }
        if (!c->destroying && c->cls >= 0 && name_eq(g_cls[c->cls].name, "CIV") && c->visible &&
            !(c->style & WS_MINIMIZE)) {
            return 1;
        }
    }
    return 0;
}

/* the screen changed size: the normal rectangle's edges on the old screen's edges follow it */
static void map_fill_screen(int ow, int oh)
{
    if (g_map_normal.r == ow && g_map_sw == ow) {
        g_map_normal.r = (int16_t)W16_SCREEN_W;
    }
    if (g_map_normal.b == oh && g_map_sh == oh) {
        g_map_normal.b = (int16_t)W16_SCREEN_H;
    }
    g_map_sw = W16_SCREEN_W;
    g_map_sh = W16_SCREEN_H;
}

/* The native scroll bars' input: what the window's own scroll bar would send (user_scrolltrack.c), posted to it */
int w16_native_scroll(int vert, uint16_t code, int16_t pos)
{
    Wnd *w = map_filled();
    if (w == NULL || (w->style & WS_DISABLED) || w->disabled || w16_sys_loop_active() ||
        !has_bar(w, (int16_t)(vert ? 1 : 0))) {     /* SB_VERT 1, SB_HORZ 0 */
        return 0;
    }
    /* WM_VSCROLL 0x115 or WM_HSCROLL 0x114: the code, the position in the low word, no control */
    return w16_queue_post(g_map_fill, (uint16_t)(vert ? 0x0115u : 0x0114u), code, (uint32_t)(uint16_t)pos) == 0;
}

int w16_native_scroll_info(int vert, int16_t *min, int16_t *max, int16_t *pos, int16_t *page)
{
    Wnd *w = map_filled();
    int bar = vert ? 1 : 0;                   /* SB_VERT 1, SB_HORZ 0 */
    if (w == NULL || !has_bar(w, (int16_t)bar)) {
        return 0;
    }
    *min = w->sb_min[bar];
    *max = w->sb_max[bar];
    *pos = w->sb_pos[bar];
    *page = (int16_t)(vert ? w->cr.b - w->cr.t : w->cr.r - w->cr.l);
    return 1;
}

/* the visible descendants of a window share its invalidation (their part of the rectangle) */
static void invalidate_children(const Wnd *w, const W16Rect *r, int erase)
{
    uint16_t s = w->child;
    while (s != 0u) {
        Wnd *c = W(s);
        if (c == NULL) {
            break;
        }
        if (c->visible) {
            upd_add(c, r, erase);
            invalidate_children(c, r, erase);
        }
        s = c->next;
    }
}

/* InvalidateRect: the rectangle joins the window's update region and, unless the window has
 * WS_CLIPCHILDREN, its visible descendants' (**platform fact (inferred)**: Windows invalidates the
 * children of a parent without WS_CLIPCHILDREN too, which is how a dialog's controls repaint when
 * the dialog is invalidated; FIDELITY F97).  MenuZ relies on it: it moves the OK and Go Back
 * buttons without repainting (1220:0768, 07B1) and then invalidates the menu window (1220:0A9B),
 * so the buttons of Level of Competition and Pick your tribe appear only through this rule (the
 * user's report of 2026-10-10). */
void w16_InvalidateRect(uint16_t hwnd, vptr_t lprc, int16_t fErase)
{
    Wnd *w;
    W16Rect r;
    if (hwnd == 0u) {
        /* NULL: the whole screen (every window), Windows 3.1 */
        W16Rect all = { 0, 0, W16_SCREEN_W, W16_SCREEN_H };
        expose(&all, 0u);
        return;
    }
    w = W(hwnd);
    if (w == NULL) {
        return;
    }
    if (lprc == 0u) {
        r = w->cr;
    } else {
        w16_rect_read(lprc, &r);
        r.l = (int16_t)(r.l + w->cr.l);
        r.r = (int16_t)(r.r + w->cr.l);
        r.t = (int16_t)(r.t + w->cr.t);
        r.b = (int16_t)(r.b + w->cr.t);
    }
    upd_add(w, &r, fErase != 0);
    if ((w->style & WS_CLIPCHILDREN) == 0u) {
        invalidate_children(w, &r, fErase != 0);
    }
}

void w16_ValidateRect(uint16_t hwnd, vptr_t lprc)
{
    Wnd *w = W(hwnd);
    W16Rect r;
    if (w == NULL || w->upd == NULL) {
        return;
    }
    if (lprc == 0u) {
        upd_clear(w);
        return;
    }
    w16_rect_read(lprc, &r);
    r.l = (int16_t)(r.l + w->cr.l);
    r.r = (int16_t)(r.r + w->cr.l);
    r.t = (int16_t)(r.t + w->cr.t);
    r.b = (int16_t)(r.b + w->cr.t);
    rgn_sub_rect(w->upd, &r);
    if (rgn_empty(w->upd)) {
        w->erase = 0u;
    }
    g_validations++;
}

/* ---- frames painted over by a parent (RV4 P47-R2; rule in the header) ------------------------- */

/* whether region g (screen) meets the window's non-client area: its rectangle less its client area */
static int nc_meets(const Wnd *w, const W16Rgn *g)
{
    int i;
    for (i = 0; i < g->n; i++) {
        W16Rect r;
        if (w16_rect_intersect(&r, &g->r[i], &w->wr) &&
            (r.l < w->cr.l || r.t < w->cr.t || r.r > w->cr.r || r.b > w->cr.b)) {
            return 1;
        }
    }
    return 0;
}

/* the visible descendants of w whose frames meet the region g that w has just painted: their
 * frames need painting (w's paint DC, without WS_CLIPCHILDREN, covered them) */
static void mark_frames(const Wnd *w, const W16Rgn *g)
{
    uint16_t s;
    if (w->style & WS_MINIMIZE) {
        return;                               /* children of an icon are not drawn (P4-5) */
    }
    for (s = w->child; s != 0u; s = W(s)->next) {
        Wnd *c = W(s);
        if (!c->visible) {
            continue;
        }
        if (nc_meets(c, g)) {
            c->nc_pending = 1u;
        }
        mark_frames(c, g);
    }
}

uint16_t w16_BeginPaint(uint16_t hwnd, vptr_t lpps)
{
    Wnd *w = W(hwnd);
    uint16_t hdc;
    W16Dc *dc;
    W16Rect b;
    int erase;
    int16_t f_erase = 0;
    if (w == NULL) {
        return 0;
    }
    if (w->nc_pending) {
        /* the frame first, as Windows' BeginPaint does for a frame that needs painting (RV4
         * P47-R2; rule in the header) */
        w->nc_pending = 0u;
        (void)w16_send(hwnd, WM_NCPAINT, 1u, 0u);
        w = W(hwnd);
        if (w == NULL) {
            mem_fill(lpps, 0u, 32u);          /* destroyed meanwhile: EndPaint finds no DC */
            return 0;
        }
    }
    hdc = w->own_dc != 0u ? w->own_dc : w16_dc_new_window(hwnd, 0);
    dc = w16_dc(hdc);
    if (dc == NULL) {
        return 0;
    }
    if (dc->paint == NULL) {
        dc->paint = (W16Rgn *)host_alloc(sizeof *dc->paint);
    }
    if (w->upd != NULL) {
        rgn_copy(dc->paint, w->upd);
    } else {
        rgn_clear(dc->paint);
    }
    dc->painting = 1u;
    erase = w->erase;
    f_erase = (int16_t)w->erase_ps;
    upd_clear(w);
    w->painted_flag = 1u;
    if (erase) {
        f_erase = (int16_t)(w16_send(hwnd, WM_ERASEBKGND, hdc, 0u) == 0);
    }
    w = W(hwnd);
    rgn_bounds(dc->paint, &b);
    if (!rgn_empty(dc->paint) && w != NULL) {
        b.l = (int16_t)(b.l - w->cr.l);
        b.r = (int16_t)(b.r - w->cr.l);
        b.t = (int16_t)(b.t - w->cr.t);
        b.b = (int16_t)(b.b - w->cr.t);
    }
    mem_fill(lpps, 0u, 32u);
    mem_wr16(lpps, hdc);
    mem_wr16(fp_add(lpps, 2u), (uint16_t)f_erase);
    w16_rect_write(fp_add(lpps, 4u), &b);
    return hdc;
}

void w16_EndPaint(uint16_t hwnd, vptr_t lpps)
{
    uint16_t hdc = mem_rd16(lpps);
    W16Dc *dc = w16_dc(hdc);
    Wnd *w;
    (void)hwnd;
    if (dc == NULL) {
        return;
    }
    w = dc->kind == DCK_WINDOW ? W(dc->hwnd) : NULL;
    if (dc->painting && dc->paint != NULL && w != NULL && (w->style & WS_CLIPCHILDREN) == 0u &&
        shown(w)) {
        mark_frames(w, dc->paint);            /* RV4 P47-R2 (rule in the header) */
    }
    dc->painting = 0u;
    if (!dc->owndc) {
        w16_dc_free(hdc);
    }
}

void w16_UpdateWindow(uint16_t hwnd)
{
    Wnd *w = W(hwnd);
    if (w == NULL || upd_empty(w) || !shown(w)) {
        return;
    }
    w->painted_flag = 0u;
    (void)w16_send(hwnd, WM_PAINT, 0u, 0u);
    w = W(hwnd);
    if (w != NULL && !w->painted_flag && !upd_empty(w)) {
        upd_clear(w);
    }
}

/* ---- window data --------------------------------------------------------------------------------- */

uint16_t w16_GetWindowWord(uint16_t hwnd, int16_t nOffset)
{
    Wnd *w = W(hwnd);
    if (w == NULL) {
        return 0;
    }
    if (nOffset >= 0) {
        if ((uint32_t)nOffset + 2u > w->cb_extra) {
            return 0;
        }
        return (uint16_t)(w->extra[nOffset] | (w->extra[nOffset + 1] << 8));
    }
    switch (nOffset) {
    case -6: return w->hinst;                       /* GWW_HINSTANCE */
    case -8: return (w->style & WS_CHILD) ? w->parent : w->owner;   /* GWW_HWNDPARENT */
    case -12: return w->id;                         /* GWW_ID */
    default: return 0;
    }
}

uint16_t w16_SetWindowWord(uint16_t hwnd, int16_t nOffset, uint16_t nVal)
{
    Wnd *w = W(hwnd);
    uint16_t old;
    if (w == NULL) {
        return 0;
    }
    if (nOffset >= 0) {
        if ((uint32_t)nOffset + 2u > w->cb_extra) {
            return 0;
        }
        old = (uint16_t)(w->extra[nOffset] | (w->extra[nOffset + 1] << 8));
        w->extra[nOffset] = (uint8_t)(nVal & 0xFFu);
        w->extra[nOffset + 1] = (uint8_t)(nVal >> 8);
        return old;
    }
    switch (nOffset) {
    case -12:
        old = w->id;
        w->id = nVal;
        return old;
    case -6:
        old = w->hinst;
        w->hinst = nVal;
        return old;
    default:
        return 0;
    }
}

uint32_t w16_wnd_get_long(uint16_t hwnd, int16_t nOffset)
{
    Wnd *w = W(hwnd);
    if (w == NULL) {
        return 0u;
    }
    if (nOffset >= 0) {
        if ((uint32_t)nOffset + 4u > w->cb_extra) {
            return 0u;
        }
        return (uint32_t)w->extra[nOffset] | ((uint32_t)w->extra[nOffset + 1] << 8) |
               ((uint32_t)w->extra[nOffset + 2] << 16) | ((uint32_t)w->extra[nOffset + 3] << 24);
    }
    switch (nOffset) {
    case -4: return w->proc;
    case -16: return w->style;
    case -20: return w->exstyle;
    default: return 0u;
    }
}

int32_t w16_SetWindowLong(uint16_t hwnd, int16_t nOffset, int32_t nVal)
{
    Wnd *w = W(hwnd);
    uint32_t old;
    uint32_t v = (uint32_t)nVal;
    if (w == NULL) {
        return 0;
    }
    old = w16_wnd_get_long(hwnd, nOffset);
    if (nOffset >= 0) {
        if ((uint32_t)nOffset + 4u > w->cb_extra) {
            return 0;
        }
        w->extra[nOffset] = (uint8_t)(v & 0xFFu);
        w->extra[nOffset + 1] = (uint8_t)((v >> 8) & 0xFFu);
        w->extra[nOffset + 2] = (uint8_t)((v >> 16) & 0xFFu);
        w->extra[nOffset + 3] = (uint8_t)(v >> 24);
        return vm_s32(old);
    }
    switch (nOffset) {
    case -4:
        w->proc = v;
        break;
    case -16:
        w->style = v;
        break;
    case -20:
        w->exstyle = v;
        break;
    default:
        return 0;
    }
    return vm_s32(old);
}

uint16_t w16_GetParent(uint16_t hwnd)
{
    Wnd *w = W(hwnd);
    if (w == NULL) {
        return 0;
    }
    return (w->style & WS_CHILD) ? w->parent : w->owner;
}

int16_t w16_IsChild(uint16_t hwndParent, uint16_t hwnd)
{
    Wnd *w = W(hwnd);
    while (w != NULL && (w->style & WS_CHILD)) {
        if (w->parent == hwndParent) {
            return 1;
        }
        w = W(w->parent);
    }
    return 0;
}

uint16_t w16_GetDesktopWindow(void)
{
    return g_desktop;
}

int16_t w16_EnableWindow(uint16_t hwnd, int16_t fEnable)
{
    Wnd *w = W(hwnd);
    int16_t was_disabled;
    if (w == NULL) {
        return 0;
    }
    was_disabled = (int16_t)(w->disabled != 0u);
    if ((fEnable != 0) == !w->disabled) {
        return was_disabled;
    }
    w->disabled = (uint8_t)(fEnable == 0);
    if (fEnable) {
        w->style &= ~WS_DISABLED;
    } else {
        w->style |= WS_DISABLED;
    }
    W16_OBS_WND(OBS_WND_ENABLE, hwnd, fEnable != 0 ? 1u : 0u);
    if (!fEnable && g_focus == hwnd) {
        set_focus_raw(w16_dlg_focus_successor(hwnd));   /* extension D5K2: 0 outside a dialog */
    }
    (void)w16_send(hwnd, WM_ENABLE, (uint16_t)(fEnable != 0), 0u);
    return was_disabled;
}

int16_t w16_IsWindowEnabled(uint16_t hwnd)
{
    Wnd *w = W(hwnd);
    return (int16_t)(w != NULL && !w->disabled);
}

int16_t w16_GetDlgCtrlID(uint16_t hwnd)
{
    Wnd *w = W(hwnd);
    return w != NULL ? (int16_t)w->id : 0;
}

uint16_t w16_GetDlgItem(uint16_t hwndDlg, int16_t idControl)
{
    Wnd *d = W(hwndDlg);
    uint16_t s;
    if (d == NULL) {
        return 0;
    }
    for (s = d->child; s != 0u; s = W(s)->next) {
        if (W(s)->id == (uint16_t)idControl) {
            return s;
        }
    }
    return 0;
}

uint16_t w16_wnd_first_child(uint16_t hwnd)
{
    Wnd *w = W(hwnd);
    return w != NULL ? w->child : 0u;
}

uint16_t w16_wnd_next(uint16_t hwnd)
{
    Wnd *w = W(hwnd);
    return w != NULL ? w->next : 0u;
}

uint32_t w16_wnd_style(uint16_t hwnd)
{
    Wnd *w = W(hwnd);
    return w != NULL ? w->style : 0u;
}

uint16_t w16_wnd_focus(void)
{
    return g_focus;
}

uint16_t w16_wnd_active(void)
{
    return g_active;
}

const char *w16_wnd_text(uint16_t hwnd)
{
    Wnd *w = W(hwnd);
    return (w != NULL && w->text != NULL) ? w->text : "";
}

void w16_wnd_set_text(uint16_t hwnd, const char *s)
{
    Wnd *w = W(hwnd);
    if (w != NULL) {
        set_text(w, s);
        W16_OBS_WND(OBS_WND_TEXT, hwnd, 0u);
    }
}

uint16_t w16_wnd_font(uint16_t hwnd)
{
    Wnd *w = W(hwnd);
    return w != NULL ? w->font : 0u;
}

void w16_wnd_client_size(uint16_t hwnd, int32_t *cx, int32_t *cy)
{
    Wnd *w = W(hwnd);
    *cx = w != NULL ? w->cr.r - w->cr.l : 0;
    *cy = w != NULL ? w->cr.b - w->cr.t : 0;
}

int w16_wnd_visible(uint16_t hwnd)
{
    Wnd *w = W(hwnd);
    return w != NULL && w->visible != 0u;
}

int w16_wnd_class_is(uint16_t hwnd, const char *name)
{
    Wnd *w = W(hwnd);
    return w != NULL && name_eq(g_cls[w->cls].name, name);
}

void w16_wnd_client_origin(uint16_t hwnd, int32_t *x, int32_t *y)
{
    Wnd *w = W(hwnd);
    *x = w != NULL ? w->cr.l : 0;
    *y = w != NULL ? w->cr.t : 0;
}

/* USER handles for menus (user_menu.c): HWND and HMENU share the USER pool (DESIGN.md 3.6) */
uint16_t w16_user_handle_new(void)
{
    return hpool_alloc(&g_pool);
}

void w16_user_handle_free(uint16_t h)
{
    (void)hpool_free(&g_pool, h);
}

/* DrawMenuBar: the frame and menu bar of a visible window, at once */
void w16_wnd_nc_redraw(uint16_t hwnd)
{
    Wnd *w = W(hwnd);
    if (w != NULL) {                  /* nc_paint clips to the visible region */
        nc_paint(w);
    }
}

/* ---- services of the menu loop (P4-3, user_menutrack.c) ------------------------------------- */

int w16_wnd_menu_bar(uint16_t hwnd, W16Rect *bar, W16Rect *items, int max)
{
    Wnd *w = W(hwnd);
    NcParts p;
    if (w == NULL || !shown(w)) {
        return 0;
    }
    nc_parts(w, &p);
    if (w16_rect_empty(&p.bar)) {
        return 0;
    }
    *bar = p.bar;
    return menu_bar_rects(w, &p.bar, items, max);
}

void w16_wnd_menu_hilite(uint16_t hwnd, int index)
{
    uint16_t old = g_hilite_hwnd;
    Wnd *w;
    g_hilite_hwnd = index >= 0 ? hwnd : 0u;
    g_hilite = index;
    w = W(hwnd != 0u ? hwnd : old);
    if (w != NULL && shown(w)) {
        W16Rgn *vis = (W16Rgn *)host_alloc(sizeof *vis);
        NcParts p;
        nc_parts(w, &p);
        if (!w16_rect_empty(&p.bar)) {
            vis_region(w, &p.bar, 0, vis);
            draw_menu_bar(w, vis, &p.bar);
        }
        host_free(vis);
    }
}

void w16_wnd_set_overlays(const W16Rect *r, int n)
{
    int k;
    g_noverlay = 0;
    for (k = 0; k < n && k < MAX_OVERLAYS; k++) {
        if (!w16_rect_empty(&r[k])) {
            g_overlay[g_noverlay++] = r[k];
        }
    }
}

void w16_wnd_expose(const W16Rect *area)
{
    expose(area, 0u);
}

/* ---- services of the system commands and the system menu (P4-5, user_syscmd.c, user_menutrack.c) */

int w16_wnd_window_rect(uint16_t hwnd, W16Rect *out)
{
    Wnd *w = W(hwnd);
    if (w == NULL) {
        return 0;
    }
    *out = w->wr;
    return 1;
}

int w16_wnd_track_limits(uint16_t hwnd, int16_t *minx, int16_t *miny, int16_t *maxx, int16_t *maxy)
{
    return W(hwnd) != NULL && send_minmax(hwnd, minx, miny, maxx, maxy);
}

int w16_wnd_box_rect(uint16_t hwnd, int which, W16Rect *out)
{
    Wnd *w = W(hwnd);
    NcParts p;
    if (w == NULL || !shown(w)) {
        return 0;
    }
    nc_parts(w, &p);
    *out = which == 1 ? p.min : p.max;
    return !w16_rect_empty(out);
}

void w16_wnd_box_show(uint16_t hwnd, int which, int pressed)
{
    g_box_hwnd = pressed ? hwnd : 0u;
    g_box = which;
    if (W(hwnd) != NULL) {
        nc_paint(W(hwnd));
    }
}

int w16_wnd_sys_box(uint16_t hwnd, W16Rect *box, int *dlgframe)
{
    Wnd *w = W(hwnd);
    NcParts p;
    if (w == NULL || !is_top(w) || !(w->style & WS_SYSMENU) || !shown(w)) {
        return 0;
    }
    *dlgframe = has_dlgframe(w->style, w->exstyle);
    if (w->style & WS_MINIMIZE) {
        *box = w->wr;                         /* an icon */
        return 1;
    }
    nc_parts(w, &p);
    *box = p.sys;
    return !w16_rect_empty(box);
}

void w16_wnd_sys_hilite(uint16_t hwnd, int on)
{
    uint16_t old = g_sys_hwnd;
    g_sys_hwnd = on ? hwnd : 0u;
    if (old != g_sys_hwnd && old != 0u && W(old) != NULL) {
        nc_paint(W(old));
    }
    if (g_sys_hwnd != 0u && g_sys_hwnd != old && W(g_sys_hwnd) != NULL) {
        nc_paint(W(g_sys_hwnd));
    }
}

/* ---- services of the scroll-bar loop (P4-4, user_scrolltrack.c) --------------------------------- */

#define SB_HORZ 0
#define SB_VERT 1

static int has_bar(const Wnd *w, int16_t fnBar);

int w16_wnd_scroll_bar(uint16_t hwnd, int fnBar, W16ScrollParts *out)
{
    Wnd *w = W(hwnd);
    NcParts p;
    BarParts b;
    if (w == NULL || !shown(w) || (fnBar != SB_HORZ && fnBar != SB_VERT) || !has_bar(w, (int16_t)fnBar)) {
        return 0;
    }
    nc_parts(w, &p);
    bar_parts(w, &p, fnBar, &b);
    if (w16_rect_empty(&b.all)) {
        return 0;
    }
    out->a1 = b.a1;
    out->a2 = b.a2;
    out->track = b.track;
    out->thumb = b.thumb;
    out->vert = b.vert;
    out->min = w->sb_min[fnBar];
    out->max = w->sb_max[fnBar];
    out->pos = w->sb_pos[fnBar];
    return 1;
}

void w16_wnd_scroll_show(uint16_t hwnd, int fnBar, int pressed, int at)
{
    g_sb_hwnd = (pressed != 0 || at >= 0) ? hwnd : 0u;
    g_sb_bar = fnBar;
    g_sb_pressed = pressed;
    g_sb_at = at;
    if (W(hwnd) != NULL) {
        nc_paint_bar(W(hwnd), fnBar);
    }
}

void w16_nc_fill_rgb(const W16Rgn *vis, int l, int t, int r, int b, uint32_t rgb)
{
    nc_rect_w(vis, l, t, r, b, phys_rgb(rgb), W16_PROV_NONE);   /* MODERN-02a: an RGB, NONE */
}

int32_t w16_nc_text_rgb(const W16Rgn *vis, const W16Rect *clip, int32_t x, int32_t y, const char *str,
                        int n, uint32_t rgb)
{
    return nc_text(vis, clip, x, y, str, n, phys_rgb(rgb));
}

int w16_menu_display(const char *raw, char *out, int max, int *mn)
{
    return menu_display(raw, out, max, mn);
}

void w16_nc_menu_text_rgb(const W16Rgn *vis, const W16Rect *clip, int32_t x, int32_t y, const char *raw,
                          uint32_t rgb)
{
    nc_menu_text(vis, clip, x, y, raw, phys_rgb(rgb));
}

uint16_t w16_GetMenu(uint16_t hwnd)
{
    Wnd *w = W(hwnd);
    return (w != NULL && !(w->style & WS_CHILD)) ? w->menu : 0u;
}

/* ---- standard scroll bars -------------------------------------------------------------------- */
/*
 * The SB_HORZ / SB_VERT bars of a WS_HSCROLL / WS_VSCROLL window: a range and a position
 * (platform facts (inferred) from the Windows 3.1 SDK's description):
 *  - a window's standard bars start with the range 0..100 and the position 0;
 *  - SetScrollRange sets the range and moves the position into it; SetScrollPos moves nPos into
 *    the range, stores it and returns the previous position; GetScrollRange writes the minimum
 *    and the maximum (int) through the two far pointers, both 0 for a window without that bar;
 *  - a range with equal ends hides a standard bar, and a non-empty range on a window without the
 *    bar shows it (P4-7): the WS_HSCROLL / WS_VSCROLL bit changes, the client area is calculated
 *    again and the window repainted: its frame at once (WM_NCPAINT), its client area and its
 *    children invalidated with the synchronous erase, WM_SIZE when the client size changes
 *    (choice: WM_NCCALCSIZE is not sent, as elsewhere); the range is stored either way.  Nothing
 *    is exposed in the parent or in the windows below: the window's rectangle stays (RV4 P47-R2;
 *    inference: Windows 3.1 redraws the changed frame only; before, the port repainted as by
 *    MoveWindow to the same rectangle, which invalidated the windows below the list's dialog too,
 *    and RunListBoxDialog's loop, which passes every message to IsDialogMessage only (1098:1BEE),
 *    then retrieved the map window's WM_PAINT for ever when Find City's list needed its bar; the
 *    class of hang, any other window's WM_PAINT in that loop, is closed by queue.c's
 *    undispatched-WM_PAINT rule, P47b).
 *    The game's own ranges are on the map window, which has both bars, and never
 *    empty (0..2560, 0..1600 and 0..1600 less the client height: 1208:0D89, 1208:0DA1,
 *    1208:1138); the list boxes (user_listbox.c) hide theirs when every item fits.
 * SB_CTL (scroll-bar controls) faults: the game creates none.  The bars are drawn with their range
 * and position (nc_paint, P4-2), and fRedraw repaints the bar at once; clicking and dragging the
 * bars (WM_HSCROLL / WM_VSCROLL from DefWindowProc's scroll-bar tracking) is user_scrolltrack.c's
 * (P4-4).
 */
static Wnd *scroll_bar(uint16_t hwnd, int16_t fnBar)
{
    Wnd *w = W(hwnd);
    if (fnBar != SB_HORZ && fnBar != SB_VERT) {
        vm_fault(VM_FAULT_INTERNAL, (uint16_t)fnBar, "scroll bars: SB_CTL is not implemented");
        return NULL;
    }
    return w;
}

static int has_bar(const Wnd *w, int16_t fnBar)
{
    return (w->style & (fnBar == SB_HORZ ? WS_HSCROLL : WS_VSCROLL)) != 0u;
}

void w16_SetScrollRange(uint16_t hwnd, int16_t fnBar, int16_t nMin, int16_t nMax, int16_t fRedraw)
{
    Wnd *w = scroll_bar(hwnd, fnBar);
    if (w == NULL) {
        return;
    }
    w->sb_min[fnBar] = nMin;
    w->sb_max[fnBar] = nMax;
    if (g_in_follow && w->sb_held[fnBar]) {
        /* DISPLAY-69 (F): the position a follow's range lowered, as far as this range admits it */
        int16_t want = w->sb_want[fnBar];
        w->sb_pos[fnBar] = want < nMax ? want : nMax;
        w->sb_held[fnBar] = want > nMax;
    } else if (!g_in_follow) {
        w->sb_held[fnBar] = 0u;
    }
    if (w->sb_pos[fnBar] > nMax) {
        if (g_in_follow && !w->sb_held[fnBar]) {
            w->sb_want[fnBar] = w->sb_pos[fnBar];   /* DISPLAY-69 (F): held for a later follow */
            w->sb_held[fnBar] = 1u;
        }
        w->sb_pos[fnBar] = nMax;
    }
    if (w->sb_pos[fnBar] < nMin) {
        w->sb_pos[fnBar] = nMin;
    }
    if ((nMin == nMax) == (has_bar(w, fnBar) != 0)) {
        W16Rect wr = w->wr;                   /* hide or show it (rule above) */
        uint32_t bit = fnBar == SB_HORZ ? WS_HSCROLL : WS_VSCROLL;
        w->style = nMin == nMax ? (w->style & ~bit) : (w->style | bit);
        set_rect(hwnd, &wr, (w->style & WS_MAXIMIZE) ? 2u : 0u, 0, REPAINT_FRAME, 0);
        return;
    }
    if (fRedraw && has_bar(w, fnBar)) {
        nc_paint_bar(w, fnBar);
    }
}

int16_t w16_SetScrollPos(uint16_t hwnd, int16_t fnBar, int16_t nPos, int16_t fRepaint)
{
    Wnd *w = scroll_bar(hwnd, fnBar);
    int16_t old;
    if (w == NULL || !has_bar(w, fnBar)) {
        return 0;
    }
    old = w->sb_pos[fnBar];
    w->sb_held[fnBar] = 0u;                     /* DISPLAY-69 (F): the program's position */
    if (nPos > w->sb_max[fnBar]) {
        nPos = w->sb_max[fnBar];
    }
    if (nPos < w->sb_min[fnBar]) {
        nPos = w->sb_min[fnBar];
    }
    w->sb_pos[fnBar] = nPos;
    if (fRepaint) {
        nc_paint_bar(w, fnBar);
    }
    return old;
}

void w16_GetScrollRange(uint16_t hwnd, int16_t fnBar, vptr_t lpnMinPos, vptr_t lpnMaxPos)
{
    Wnd *w = scroll_bar(hwnd, fnBar);
    int has = w != NULL && has_bar(w, fnBar);
    if (lpnMinPos != 0u) {
        mem_wr16(lpnMinPos, has ? (uint16_t)w->sb_min[fnBar] : 0u);
    }
    if (lpnMaxPos != 0u) {
        mem_wr16(lpnMaxPos, has ? (uint16_t)w->sb_max[fnBar] : 0u);
    }
}

void w16_SetWindowText(uint16_t hwnd, vptr_t lpsz)
{
    if (W(hwnd) != NULL) {
        (void)w16_send(hwnd, WM_SETTEXT, 0u, lpsz);
    }
}

int16_t w16_GetWindowText(uint16_t hwnd, vptr_t lpsz, int16_t cbMax)
{
    if (W(hwnd) == NULL || cbMax <= 0) {
        return 0;
    }
    return (int16_t)w16_send(hwnd, WM_GETTEXT, (uint16_t)cbMax, lpsz);
}

/* ---- messages ------------------------------------------------------------------------------------- */

int32_t w16_SendMessage(uint16_t hwnd, uint16_t uMsg, uint16_t wParam, int32_t lParam)
{
    if (hwnd == 0xFFFFu) {
        /* HWND_BROADCAST: the emulated top-level windows only (prompt 5.5) */
        Wnd *d = W(g_desktop);
        uint16_t s = d->child;
        while (s != 0u) {
            uint16_t n = W(s)->next;
            (void)w16_send(s, uMsg, wParam, (uint32_t)lParam);
            if (W(s) == NULL) {
                break;
            }
            s = n;
        }
        return 0;
    }
    if (W(hwnd) == NULL) {
        return 0;
    }
    return w16_send(hwnd, uMsg, wParam, (uint32_t)lParam);
}

void w16_user_palette_changed(uint16_t hwnd)
{
    Wnd *d = W(g_desktop);
    uint16_t s;
    if (d == NULL) {
        return;
    }
    s = d->child;
    while (s != 0u) {
        uint16_t n = W(s)->next;
        (void)w16_send(s, WM_PALETTECHANGED, hwnd, 0u);
        if (W(s) == NULL) {
            break;
        }
        s = n;
    }
}

/* ---- mouse input (P4-1; rules in the header) -------------------------------------------------- */

static int pt_in(const W16Rect *r, int x, int y)
{
    return x >= r->l && x < r->r && y >= r->t && y < r->b;
}

/* DefWindowProc's WM_NCHITTEST at screen point (x, y) */
static int16_t hit_test(const Wnd *w, int x, int y)
{
    NcParts p;
    if (!pt_in(&w->wr, x, y)) {
        return HTNOWHERE;
    }
    if (w->style & WS_MINIMIZE) {
        return HTCAPTION;                     /* an icon (P4-5) */
    }
    if (pt_in(&w->cr, x, y)) {
        return HTCLIENT;
    }
    nc_parts(w, &p);
    if (pt_in(&p.inner, x, y)) {
        if (pt_in(&p.grow, x, y)) {
            return HTGROWBOX;
        }
        if (pt_in(&p.vbar, x, y)) {
            return HTVSCROLL;
        }
        if (pt_in(&p.hbar, x, y)) {
            return HTHSCROLL;
        }
        if (pt_in(&p.bar, x, y)) {
            return HTMENU;
        }
        if (pt_in(&p.sys, x, y)) {
            return HTSYSMENU;
        }
        if (pt_in(&p.min, x, y)) {
            return HTREDUCE;
        }
        if (pt_in(&p.max, x, y)) {
            return HTZOOM;
        }
        if (pt_in(&p.cap, x, y)) {
            return HTCAPTION;
        }
        return HTNOWHERE;
    }
    if ((w->style & WS_THICKFRAME) && !has_dlgframe(w->style, w->exstyle)) {
        int left = x < w->wr.l + SM_CXSIZE;
        int right = x >= w->wr.r - SM_CXSIZE;
        int top = y < w->wr.t + SM_CYSIZE;
        int bottom = y >= w->wr.b - SM_CYSIZE;
        if (y < p.inner.t) {
            return (int16_t)(left ? HTTOPLEFT : right ? HTTOPRIGHT : HTTOP);
        }
        if (y >= p.inner.b) {
            return (int16_t)(left ? HTBOTTOMLEFT : right ? HTBOTTOMRIGHT : HTBOTTOM);
        }
        if (x < p.inner.l) {
            return (int16_t)(top ? HTTOPLEFT : bottom ? HTBOTTOMLEFT : HTLEFT);
        }
        return (int16_t)(top ? HTTOPRIGHT : bottom ? HTBOTTOMRIGHT : HTRIGHT);
    }
    return HTBORDER;
}

/* the window receiving mouse input at screen point (x, y), or 0 (the desktop) */
static uint16_t child_at(uint16_t h, int x, int y)
{
    Wnd *w = W(h);
    uint16_t s;
    if (!pt_in(&w->cr, x, y) || (w->style & WS_MINIMIZE)) {
        return h;
    }
    for (s = w->child; s != 0u; s = W(s)->next) {
        Wnd *c = W(s);
        if (c->visible && !c->destroying && !c->disabled && pt_in(&c->wr, x, y)) {
            return child_at(s, x, y);
        }
    }
    return h;
}

static uint16_t window_at(int x, int y)
{
    Wnd *d = W(g_desktop);
    uint16_t s;
    for (s = d->child; s != 0u; s = W(s)->next) {
        Wnd *w = W(s);
        if (w->visible && !w->destroying && pt_in(&w->wr, x, y) && !nf_passes(w, x, y)) {   /* NW-09d */
            return child_at(s, x, y);
        }
    }
    return 0u;
}

static int is_button_down(uint16_t client_msg)
{
    return client_msg == WM_LBUTTONDOWN || client_msg == WM_RBUTTONDOWN ||
           client_msg == WM_MBUTTONDOWN;
}

/* queue hook: route raw mouse input (m->message is a client number, m->x/y the screen point) */
static int hook_route(W16Msg *m)
{
    uint16_t h;
    int16_t hit;
    Wnd *w;
    if (g_capture != 0u && W(g_capture) != NULL && !W(g_capture)->destroying) {
        h = g_capture;
        hit = HTCLIENT;
    } else {
        g_nf_move = m->message == WM_MOUSEMOVE;   /* NW-09d */
        h = window_at(m->x, m->y);
        if (h == 0u) {
            return 0;
        }
        if (W(top_of(h))->disabled) {
            h = top_of(h);
            hit = HTERROR;
        } else {
            hit = (int16_t)w16_send(h, WM_NCHITTEST, 0u,
                                    ((uint32_t)(uint16_t)m->y << 16) | (uint16_t)m->x);
        }
    }
    w = W(h);
    if (w == NULL || w->destroying) {
        return 0;
    }
    m->hwnd = h;
    m->hit = hit;
    if (is_button_down(m->message) && hit != HTERROR) {
        int dx = m->x - g_dbl_x;
        int dy = m->y - g_dbl_y;
        int dbl = g_dbl_msg == m->message && g_dbl_hwnd == h && g_dbl_hit == hit &&
                  m->time - g_dbl_time <= DBLCLK_MS && dx < SM_CXDOUBLECLK / 2 &&
                  -dx <= SM_CXDOUBLECLK / 2 && dy < SM_CYDOUBLECLK / 2 && -dy <= SM_CYDOUBLECLK / 2;
        if (dbl) {
            g_dbl_msg = 0u;                       /* the next click starts a new pair */
            if (hit != HTCLIENT || (g_cls[w->cls].style & CS_DBLCLKS)) {
                m->message = (uint16_t)(m->message + 2u);
            }
        } else {
            g_dbl_msg = m->message;
            g_dbl_hwnd = h;
            g_dbl_hit = hit;
            g_dbl_time = m->time;
            g_dbl_x = m->x;
            g_dbl_y = m->y;
        }
    }
    if (hit == HTCLIENT) {
        m->lParam = ((uint32_t)(uint16_t)(int16_t)(m->y - w->cr.t) << 16) |
                    (uint16_t)(int16_t)(m->x - w->cr.l);
    } else {
        m->message = (uint16_t)(m->message - 0x160u);
        m->wParam = (uint16_t)hit;
        m->lParam = ((uint32_t)(uint16_t)m->y << 16) | (uint16_t)m->x;
    }
    return 1;
}

/* whether top-level window s is owned by h through its chain of owners */
static int owned_by(uint16_t s, uint16_t h)
{
    int k;
    for (k = 0; k < (int)W16_HWND_COUNT && s != 0u && W(s) != NULL; k++) {
        s = W(s)->owner;
        if (s == h) {
            return 1;
        }
    }
    return 0;
}

/* bring a top-level window to the top of the z-order with the windows it owns (through chains of
 * owners) above it in their order, and expose what that uncovers of each, children included */
static void raise_top(uint16_t h)
{
    Wnd *d = W(g_desktop);
    uint16_t *moved;
    W16Rgn *before;
    int n = 0;
    int k;
    uint16_t s;
    for (s = d->child; s != 0u; s = W(s)->next) {
        n += s != h && owned_by(s, h);
    }
    moved = (uint16_t *)host_alloc(sizeof *moved * (size_t)(n + 1));
    before = (W16Rgn *)host_alloc(sizeof *before * (size_t)(n + 1));
    moved[0] = h;
    n = 0;
    for (s = d->child; s != 0u; s = W(s)->next) {
        if (s != h && owned_by(s, h)) {
            moved[++n] = s;                       /* topmost first */
        }
    }
    for (k = 0; k <= n; k++) {
        vis_region(W(moved[k]), &W(moved[k])->wr, 0, &before[k]);
    }
    unlink(W(h));
    link_top(W(h));
    for (k = n; k >= 1; k--) {                   /* the bottommost owned window first */
        unlink(W(moved[k]));
        link_top(W(moved[k]));
    }
    for (k = 0; k <= n; k++) {
        Wnd *w = W(moved[k]);
        W16Rgn *now = (W16Rgn *)host_alloc(sizeof *now);
        int i;
        if (w != NULL) {
            vis_region(w, &w->wr, 0, now);
            for (i = 0; i < before[k].n; i++) {
                rgn_sub_rect(now, &before[k].r[i]);
            }
            if (!rgn_empty(now)) {
                expose_tree_rgn(moved[k], now, 0u);
            }
        }
        host_free(now);
    }
    host_free(before);
    host_free(moved);
}

/* queue hook: a routed mouse message is removed; returns 1 when it is eaten */
static int hook_mouse_taken(const W16Msg *m)
{
    uint16_t client_msg = m->message;
    uint32_t info;
    int eat = 0;
    if (client_msg >= 0x00A0u && client_msg <= 0x00A9u) {
        client_msg = (uint16_t)(client_msg + 0x160u);
    }
    info = ((uint32_t)client_msg << 16) | (uint16_t)m->hit;
    if (W(m->hwnd) == NULL || W(m->hwnd)->destroying) {
        return 1;
    }
    if (m->hit == HTERROR) {
        (void)w16_send(m->hwnd, WM_SETCURSOR, m->hwnd, info);
        return 1;
    }
    if (g_capture == 0u && (is_button_down(client_msg) || is_button_down((uint16_t)(client_msg - 2u)))) {
        uint16_t top = top_of(m->hwnd);
        if (top != g_active && top != 0u) {
            int32_t r = w16_send(m->hwnd, WM_MOUSEACTIVATE, top, info);
            if ((r == MA_ACTIVATE || r == MA_ACTIVATEANDEAT) && W(top) != NULL && !W(top)->destroying) {
                raise_top(top);
                activate(top);
            }
            eat = (r == MA_ACTIVATEANDEAT || r == MA_NOACTIVATEANDEAT);
        }
    }
    if (g_capture == 0u && W(m->hwnd) != NULL && !W(m->hwnd)->destroying) {
        (void)w16_send(m->hwnd, WM_SETCURSOR, m->hwnd, info);
    }
    return eat || W(m->hwnd) == NULL;
}

/* the class brush of WM_ERASEBKGND: a brush handle, or COLOR_* + 1 (system colours) */
static uint16_t class_brush(uint16_t hbr)
{
    if (hbr != 0u && hbr <= 21u) {
        /* COLOR_xxx + 1: the Windows 3.1 default colours (choice: as stock brushes) */
        switch (hbr - 1u) {
        case 1: /* COLOR_BACKGROUND */
        case 15: /* COLOR_BTNFACE */
            return w16_stock(W16_LTGRAY_BRUSH);
        case 5: /* COLOR_WINDOW */
            return w16_stock(W16_WHITE_BRUSH);
        default:
            return w16_stock(W16_WHITE_BRUSH);
        }
    }
    return hbr;
}

int32_t w16_DefWindowProc(uint16_t hwnd, uint16_t uMsg, uint16_t wParam, int32_t lParam)
{
    Wnd *w = W(hwnd);
    if (w == NULL) {
        return 0;
    }
    switch (uMsg) {
    case WM_NCCREATE: {
        vptr_t cs = (vptr_t)lParam;
        if (cs != 0u) {
            vptr_t name = mem_rd32(fp_add(cs, 22u));
            char text[256];
            text[0] = '\0';
            if (name != 0u) {
                read_str(name, text, sizeof text);
            }
            set_text(w, text);
            W16_OBS_WND(OBS_WND_TEXT, hwnd, 0u);
        }
        return 1;
    }
    case WM_NCCALCSIZE:
        calc_client(w, &w->cr);
        return 0;
    case WM_NCPAINT:
        nc_paint(w);
        return 0;
    case WM_NCACTIVATE:
        /* record the state and redraw the frame with it (WM_NCPAINT draws the recorded state); an
         * icon's title shows the state (P4-5) */
        w->frame_on = (uint8_t)(wParam != 0u);
        nc_paint(w);
        if ((w->style & WS_MINIMIZE) && shown(w)) {
            title_expose(w, &w->wr);
        }
        return 1;
    case WM_SHOWWINDOW:
        /* an owned popup hidden or shown again with its owner's minimizing (P4-5) */
        if ((w->style & WS_POPUP) && w->owner != 0u) {
            if (lParam == SW_PARENTCLOSING && wParam == 0u && w->visible) {
                (void)w16_ShowWindow(hwnd, SW_HIDE);
            } else if (lParam == SW_PARENTOPENING && wParam != 0u && !w->visible) {
                (void)w16_ShowWindow(hwnd, SW_SHOWNOACTIVATE);
            }
        }
        return 0;
    case WM_ERASEBKGND: {
        uint16_t br = class_brush(g_cls[w->cls].hbr);
        vptr_t rc;
        uint32_t mark;
        if (br == 0u) {
            return 0;
        }
        mark = w16_scratch_mark();
        rc = w16_scratch_alloc(8u);
        if (rc != 0u) {
            W16Rect r;
            r.l = 0;
            r.t = 0;
            r.r = (int16_t)(w->cr.r - w->cr.l);
            r.b = (int16_t)(w->cr.b - w->cr.t);
            w16_rect_write(rc, &r);
            (void)w16_FillRect(wParam, rc, br);
        }
        w16_scratch_release(mark);
        return 1;
    }
    case WM_PAINT: {
        uint32_t mark = w16_scratch_mark();
        vptr_t ps = w16_scratch_alloc(32u);
        if (ps != 0u) {
            (void)w16_BeginPaint(hwnd, ps);
            w16_EndPaint(hwnd, ps);
        }
        w16_scratch_release(mark);
        return 0;
    }
    case WM_CLOSE:
        (void)w16_DestroyWindow(hwnd);
        return 0;
    case WM_SETTEXT: {
        char text[256];
        text[0] = '\0';
        if ((vptr_t)lParam != 0u) {
            read_str((vptr_t)lParam, text, sizeof text);
        }
        set_text(w, text);
        W16_OBS_WND(OBS_WND_TEXT, hwnd, 0u);
        if (w->visible && (w->style & WS_CAPTION) == WS_CAPTION) {
            nc_paint(w);
        }
        return 1;
    }
    case WM_GETTEXT: {
        uint32_t n = (uint32_t)strlen(w->text);
        if (wParam == 0u) {
            return 0;
        }
        if (n > (uint32_t)wParam - 1u) {
            n = (uint32_t)wParam - 1u;
        }
        mem_write_bytes((vptr_t)lParam, w->text, n);
        mem_wr8(fp_add((vptr_t)lParam, n), 0u);
        return (int32_t)n;
    }
    case WM_GETTEXTLENGTH:
        return (int32_t)strlen(w->text);
    case WM_NCHITTEST:
        return hit_test(w, (int16_t)(lParam & 0xFFFF), (int16_t)((uint32_t)lParam >> 16));
    case WM_MOUSEACTIVATE:
        if ((w->style & WS_CHILD) && W(w->parent) != NULL) {
            int32_t r = w16_send(w->parent, WM_MOUSEACTIVATE, wParam, (uint32_t)lParam);
            if (r != 0) {
                return r;
            }
        }
        return MA_ACTIVATE;
    case WM_SETCURSOR: {
        int16_t hit = (int16_t)(lParam & 0xFFFF);
        if ((w->style & WS_CHILD) && W(w->parent) != NULL &&
            w16_send(w->parent, WM_SETCURSOR, wParam, (uint32_t)lParam) != 0) {
            return 1;
        }
        if (hit == HTERROR) {
            if (is_button_down((uint16_t)((uint32_t)lParam >> 16))) {
                w16_MessageBeep(0u);
            }
            return 0;
        }
        if (hit == HTCLIENT && g_cls[w->cls].hcursor != 0u) {
            (void)w16_SetCursor(g_cls[w->cls].hcursor);
            return 1;
        }
        return 0;
    }
    case WM_SYSKEYDOWN:
    case WM_SYSKEYUP:
    case WM_SYSCHAR:
        return w16_menu_sys_key(hwnd, uMsg, wParam, (uint32_t)lParam);
    case WM_SYSCOMMAND:
        return w16_menu_syscommand(hwnd, wParam, (uint32_t)lParam);
    case WM_NCLBUTTONDOWN:
        if (!(w->style & WS_CHILD) && (int16_t)wParam >= HTCAPTION && (int16_t)wParam <= HTBOTTOMRIGHT &&
            (int16_t)wParam != HTGROWBOX && (int16_t)wParam != HTHSCROLL && (int16_t)wParam != HTVSCROLL) {
            switch ((int16_t)wParam) {
            case HTMENU:
                (void)w16_send(hwnd, WM_SYSCOMMAND, SC_MOUSEMENU, (uint32_t)lParam);
                break;
            case HTSYSMENU:                   /* P4-5 */
                (void)w16_send(hwnd, WM_SYSCOMMAND, (uint16_t)(SC_MOUSEMENU | HTSYSMENU), (uint32_t)lParam);
                break;
            case HTCAPTION:
                (void)w16_send(hwnd, WM_SYSCOMMAND, (uint16_t)(SC_MOVE | HTCAPTION), (uint32_t)lParam);
                break;
            case HTREDUCE:
            case HTZOOM:
                w16_syscmd_box(hwnd, (int16_t)wParam == HTREDUCE ? 1 : 2, (uint32_t)lParam);
                break;
            default:                          /* HTLEFT..HTBOTTOMRIGHT */
                (void)w16_send(hwnd, WM_SYSCOMMAND, (uint16_t)(SC_SIZE + ((int16_t)wParam - HTLEFT + 1)),
                               (uint32_t)lParam);
                break;
            }
        } else if ((int16_t)wParam == HTVSCROLL) {
            (void)w16_send(hwnd, WM_SYSCOMMAND, (uint16_t)(SC_VSCROLL | HTVSCROLL), (uint32_t)lParam);
        } else if ((int16_t)wParam == HTHSCROLL) {
            (void)w16_send(hwnd, WM_SYSCOMMAND, (uint16_t)(SC_HSCROLL | HTHSCROLL), (uint32_t)lParam);
        }
        return 0;
    case WM_NCLBUTTONDBLCLK:                  /* P4-5 */
        if (!(w->style & WS_CHILD) && (int16_t)wParam == HTCAPTION) {
            if (w->style & (WS_MINIMIZE | WS_MAXIMIZE)) {
                (void)w16_send(hwnd, WM_SYSCOMMAND, SC_RESTORE, (uint32_t)lParam);
            } else if (w->style & WS_MAXIMIZEBOX) {
                (void)w16_send(hwnd, WM_SYSCOMMAND, SC_MAXIMIZE, (uint32_t)lParam);
            }
        } else if (!(w->style & WS_CHILD) && (int16_t)wParam == HTSYSMENU) {
            (void)w16_send(hwnd, WM_SYSCOMMAND, SC_CLOSE, (uint32_t)lParam);
        } else if ((int16_t)wParam == HTVSCROLL) {      /* a click again (rule above, F15) */
            (void)w16_send(hwnd, WM_SYSCOMMAND, (uint16_t)(SC_VSCROLL | HTVSCROLL), (uint32_t)lParam);
        } else if ((int16_t)wParam == HTHSCROLL) {
            (void)w16_send(hwnd, WM_SYSCOMMAND, (uint16_t)(SC_HSCROLL | HTHSCROLL), (uint32_t)lParam);
        }
        return 0;
    case WM_CTLCOLOR: {
        /* default control colours: black text on a white background */
        (void)w16_SetBkColor(wParam, 0x00FFFFFFu);
        (void)w16_SetTextColor(wParam, 0x00000000u);
        return (int32_t)w16_stock(W16_WHITE_BRUSH);
    }
    case WM_SETFONT:
        w->font = wParam;
        return 0;
    case WM_GETFONT:
        return (int32_t)w->font;
    case 0x0011: /* WM_QUERYENDSESSION */
    case 0x0013: /* WM_QUERYOPEN */
        return 1;
    default:
        return 0;
    }
}

/* ---- queue hooks --------------------------------------------------------------------------------- */

static int hook_match(uint16_t filter, uint16_t hwnd)
{
    return hwnd == filter || w16_IsChild(filter, hwnd);
}

static int paint_walk(uint16_t h, int any, uint16_t filter, uint16_t *out)
{
    Wnd *w = W(h);
    uint16_t s;
    if (w == NULL || !w->visible) {
        return 0;
    }
    if (!upd_empty(w) && (any || hook_match(filter, h))) {
        *out = h;
        return 1;
    }
    if (w->style & WS_MINIMIZE) {
        return 0;                             /* children of an icon are not drawn (P4-5) */
    }
    for (s = w->child; s != 0u; s = W(s)->next) {
        if (paint_walk(s, any, filter, out)) {
            return 1;
        }
    }
    return 0;
}

static int hook_next_paint(int any, uint16_t filter, uint16_t *hwnd)
{
    Wnd *d = W(g_desktop);
    uint16_t s;
    if (d == NULL) {
        return 0;
    }
    for (s = d->child; s != 0u; s = W(s)->next) {
        if (paint_walk(s, any, filter, hwnd)) {
            return 1;
        }
    }
    return 0;
}

static int32_t hook_call(const W16Msg *m)
{
    Wnd *w = W(m->hwnd);
    int32_t r;
    if (w == NULL) {
        return 0;
    }
    if (m->message == WM_PAINT) {
        w->painted_flag = 0u;
    }
    r = w16_call_proc(w->proc, W16_RA_WNDPROC, m->hwnd, m->message, m->wParam, m->lParam);
    if (m->message == WM_PAINT) {
        w = W(m->hwnd);
        if (w != NULL && !w->painted_flag && !upd_empty(w)) {
            host_log("w16: WM_PAINT left its update region; validated (choice)");
            upd_clear(w);
        }
    }
    return r;
}

/* ---- reset ---------------------------------------------------------------------------------------- */

void w16_user_reset(void)
{
    uint32_t i;
    Wnd *d;
    w16_syscmd_reset();                       /* extension M, A-3a: no band from an aborted loop */
    for (i = 0; i < W16_HWND_COUNT; i++) {
        if (g_w[i] != NULL) {
            host_free(g_w[i]->extra);
            host_free(g_w[i]->text);
            host_free(g_w[i]->upd);
            host_free(g_w[i]);
            g_w[i] = NULL;
        }
    }
    memset(g_cls, 0, sizeof g_cls);
    w16_dlg_reset();
    w16_ctl_reset();
    w16_menu_reset();
    w16_user_misc_reset();
    w16_user_cursor_reset();
    hpool_init(&g_pool, (uint16_t)W16_HWND_FIRST, (uint16_t)W16_HWND_COUNT);
    g_wnd_serial = 0u;
    g_active = 0u;
    g_focus = 0u;
    g_capture = 0u;
    g_game_screen_asked = 0;
    g_layout_followed = 0;
    g_game_began = 0;
    g_map_fill = 0u;                          /* NATIVE-WINDOWS-08: the back end's want stays */
    g_app_active = 0;
    g_dbl_msg = 0u;
    g_noverlay = 0;
    g_hilite_hwnd = 0u;
    g_hilite = -1;
    g_sb_hwnd = 0u;
    g_sb_pressed = 0;
    g_sb_at = -1;
    g_box_hwnd = 0u;
    g_box = 0;
    g_sys_hwnd = 0u;
    g_validations++;                          /* every region dropped: no WM_PAINT repeats one */
    w16_menu_track_reset();
    w16_msgbox_reset();
    /* predefined classes ("#MsgBox" is added at the first MessageBox, P4-6) */
    (void)add_class("#32770", 0x0008u /* CS_DBLCLKS */, VM_PTR(BUILTIN_SEL, BI_DIALOG), 30, BI_DIALOG);
    (void)add_class("BUTTON", 0x000Bu, VM_PTR(BUILTIN_SEL, BI_CONTROL), 0, BI_CONTROL);
    (void)add_class("EDIT", 0x0008u, VM_PTR(BUILTIN_SEL, BI_CONTROL), 0, BI_CONTROL);
    (void)add_class("STATIC", 0x0000u, VM_PTR(BUILTIN_SEL, BI_CONTROL), 0, BI_CONTROL);
    (void)add_class("LISTBOX", 0x0008u, VM_PTR(BUILTIN_SEL, BI_CONTROL), 0, BI_CONTROL);
    (void)add_class("SCROLLBAR", 0x0008u, VM_PTR(BUILTIN_SEL, BI_CONTROL), 0, BI_CONTROL);
    (void)add_class("COMBOBOX", 0x0008u, VM_PTR(BUILTIN_SEL, BI_CONTROL), 0, BI_CONTROL);
    /* the desktop window: the first USER handle (DESIGN.md 3.6) */
    g_desktop = wnd_new(&d);
    d->cls = add_class("#32769", 0u, VM_PTR(BUILTIN_SEL, BI_DESKTOP), 0, BI_DESKTOP);
    d->style = WS_POPUP | WS_VISIBLE | WS_CLIPCHILDREN;
    d->proc = VM_PTR(BUILTIN_SEL, BI_DESKTOP);
    d->visible = 1u;
    d->wr.l = 0;
    d->wr.t = 0;
    d->wr.r = W16_SCREEN_W;
    d->wr.b = W16_SCREEN_H;
    d->cr = d->wr;
    d->extra = (uint8_t *)host_alloc(1u);
    set_text(d, "");
    w16_queue_set_hooks(hook_match, hook_next_paint, hook_call);
    w16_queue_set_mouse_hooks(hook_route, hook_mouse_taken);
}

#if CIV_OBSERVER
/* ---- read-only accessors for the observer's queries (w16_obs.c w16q_wnd*, draft A 5.2) ---------
 * None changes a record or sends a message; an invalid handle gives the failure value. */
int w16_wnd_info(uint16_t h, W16qWnd *out)
{
    const Wnd *w = W(h);
    size_t n;
    memset(out, 0, sizeof *out);
    if (w == NULL) {
        return 0;
    }
    out->hwnd = h;
    n = strlen(g_cls[w->cls].name);
    if (n > sizeof out->cls - 1u) {
        n = sizeof out->cls - 1u;
    }
    memcpy(out->cls, g_cls[w->cls].name, n);
    out->style = w->style;
    out->exstyle = w->exstyle;
    out->id = w->id;
    out->parent = w->parent;
    out->owner = w->owner;
    out->menu = (w->style & WS_CHILD) ? 0u : w->menu;
    out->wr = w->wr;
    out->cr = w->cr;
    out->visible = w->visible;
    out->shown = (uint8_t)(shown(w) != 0);
    out->enabled = (uint8_t)(w->disabled == 0u);
    out->serial = w->serial;                  /* OPT-DISPLAY-NATIVE-WINDOWS-01 */
    {
        NcParts p;
        nc_parts(w, &p);
        out->body = p.inner;                  /* the window less its frame ... */
        if (!w16_rect_empty(&p.cap)) {
            out->body.t = p.cap.b;            /* ... and less its caption (with the line below it) */
        }
        out->cap = p.cap;                     /* OPT-DISPLAY-NATIVE-WINDOWS-05: the caption and its boxes */
        out->sys = p.sys;
        out->min = p.min;
        out->max = p.max;
        out->inner = p.inner;
    }
    out->frameless = (uint8_t)(w->nf != 0u);  /* NW-09d (MODERN-18) */
    if (w->text != NULL) {
        n = strlen(w->text);
        if (n > sizeof out->text - 1u) {
            n = sizeof out->text - 1u;
        }
        memcpy(out->text, w->text, n);
    }
    return 1;
}

/* A window being destroyed has an empty region: free_tree frees the children before the window
 * and emits OBS_WND_DESTROY (and OBS_FOCUS) in between, so its child list may name records
 * already freed, which vis_region would follow (ext-D3-probe-verification.md, review finding 2).
 * The emulation's own w16_wnd_client_vis is unchanged: no core code runs inside free_tree. */
int w16_wnd_vis(uint16_t h, W16Rgn *out)
{
    const Wnd *w = W(h);
    if (w == NULL) {
        return -1;
    }
    if (w->destroying) {
        rgn_clear(out);
        return 0;
    }
    vis_region(w, &w->wr, 0, out);
    return 0;
}

int w16_wnd_client_vis_obs(uint16_t h, int32_t *cx, int32_t *cy, W16Rgn *out)
{
    const Wnd *w = W(h);
    if (w == NULL) {
        return -1;
    }
    if (w->destroying) {
        *cx = w->cr.l;
        *cy = w->cr.t;
        rgn_clear(out);
        return 0;
    }
    return w16_wnd_client_vis(h, cx, cy, out);
}

uint16_t w16_wnd_desktop(void)
{
    return g_desktop;
}

/* ---- extension D6fS-a (docs/ext-D6fS-a-record.md): the DOS graphics' hidden windows ------------------------------
 * Read only, as the accessors above: vis_region's walk without the popups' overlays and without the windows named in
 * skip (each with its descendants: a skipped window is never subtracted as a higher sibling or a child), and the
 * update regions meeting a rectangle.  A record a walk reaches that no longer exists ends that walk (free_tree's
 * window between a child's release and its parent's, above). */
static int obs_skipped(uint16_t h, const uint16_t *skip, int nskip)
{
    int i;
    for (i = 0; i < nskip; i++) {
        if (skip[i] != 0u && skip[i] == h) {
            return 1;
        }
    }
    return 0;
}

static void obs_vis_skip(const Wnd *w, const W16Rect *area, int clip_children, const uint16_t *skip, int nskip,
                         W16Rgn *out)
{
    W16Rect screen = { 0, 0, W16_SCREEN_W, W16_SCREEN_H };
    const Wnd *c;
    rgn_set(out, area);
    rgn_and_rect(out, &screen);
    if (!shown(w)) {
        rgn_clear(out);
        return;
    }
    /* NW-09d: a frameless window's own frame stays in this region (the back end's frame parts are anchored there and its
     * presses reach them, w16_native_part_token); only the windows above it hide part of it */
    /* ancestors' client areas (no overlay: the popups are the hidden ones) */
    c = w;
    while (c->parent != g_desktop && c->parent != 0u) {
        const Wnd *p = W(c->parent);
        if (p == NULL) {
            break;
        }
        rgn_and_rect(out, &p->cr);
        c = p;
    }
    /* higher siblings at each level, the skipped ones left out */
    c = w;
    while (c != NULL && c->hwnd != g_desktop) {
        const Wnd *p = W(c->parent);
        uint16_t s;
        int top = is_top(c);
        if (p == NULL) {
            break;
        }
        if (top || (c->style & WS_CLIPSIBLINGS)) {
            for (s = p->child; s != 0u && s != c->hwnd;) {
                const Wnd *sw = W(s);
                if (sw == NULL) {
                    break;
                }
                if (sw->visible && !obs_skipped(s, skip, nskip)) {
                    W16Rect o;
                    nf_occludes(sw, &o);   /* NW-09d */
                    rgn_sub_rect(out, &o);
                }
                s = sw->next;
            }
        }
        c = p;
    }
    if (clip_children) {
        uint16_t s;
        for (s = w->child; s != 0u;) {
            const Wnd *sw = W(s);
            if (sw == NULL) {
                break;
            }
            if (sw->visible && !obs_skipped(s, skip, nskip)) {
                rgn_sub_rect(out, &sw->wr);
            }
            s = sw->next;
        }
    }
}

int w16_wnd_vis_skip(uint16_t h, int client, const uint16_t *skip, int nskip, int32_t *cx, int32_t *cy, W16Rgn *out)
{
    const Wnd *w = W(h);
    if (w == NULL) {
        return -1;
    }
    *cx = client ? w->cr.l : w->wr.l;
    *cy = client ? w->cr.t : w->wr.t;
    if (w->destroying) {
        rgn_clear(out);
        return 0;
    }
    if (client) {
        obs_vis_skip(w, &w->cr, (w->style & WS_CLIPCHILDREN) != 0u, skip, nskip < 0 ? 0 : nskip, out);
    } else {
        obs_vis_skip(w, &w->wr, 0, skip, nskip < 0 ? 0 : nskip, out);
    }
    return 0;
}

/* as paint_walk (queue hooks), any window: a shown window with an update region whose rectangle meets r */
static int obs_upd_walk(uint16_t h, const W16Rect *r, int depth)
{
    const Wnd *w = W(h);
    uint16_t s;
    if (w == NULL || !w->visible || depth > 32) {
        return 0;
    }
    if (!w->destroying && !upd_empty(w) && w->wr.l < r->r && r->l < w->wr.r && w->wr.t < r->b && r->t < w->wr.b) {
        return 1;
    }
    if (w->style & WS_MINIMIZE) {
        return 0;                             /* children of an icon get no WM_PAINT (paint_walk) */
    }
    for (s = w->child; s != 0u;) {
        const Wnd *c = W(s);
        if (c == NULL) {
            break;
        }
        if (obs_upd_walk(s, r, depth + 1)) {
            return 1;
        }
        s = c->next;
    }
    return 0;
}

int w16_wnd_upd_pending(const W16Rect *r)
{
    const Wnd *d = W(g_desktop);
    uint16_t s;
    if (d == NULL || r->r <= r->l || r->b <= r->t) {
        return 0;
    }
    for (s = d->child; s != 0u;) {
        const Wnd *c = W(s);
        if (c == NULL) {
            break;
        }
        if (obs_upd_walk(s, r, 0)) {
            return 1;
        }
        s = c->next;
    }
    return 0;
}
/* ---- end of extension D6fS-a ---- */
#endif
