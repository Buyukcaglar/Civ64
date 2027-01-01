/*
 * test_user.c - the USER window manager of the Win16 emulation (platform/w16 user_wnd.c, with
 * user_misc.c's system metrics and user_dlg.c's base units), phase 3a.  Hand-written vectors
 * follow the recorded rules in user_wnd.c's header, prompt 5.5 ("Window model", "Virtual screen
 * geometry, device caps and metrics", "Messages") and DESIGN.md 3.5/3.6.  A host test procedure
 * registered through dispatch (disp_register_test, class WNDPROC) logs every message, pops its
 * 10 argument bytes and passes everything except WM_CREATE to DefWindowProc:
 * - RegisterClass: atoms 0xC000 + class index, a name registered twice (any case) and integer
 *   atom names refused;
 * - CreateWindow: WM_GETMINMAXINFO (overlapped or sizing-border windows only), WM_NCCREATE,
 *   WM_NCCALCSIZE, WM_CREATE, WM_SIZE, WM_MOVE in that order, the CREATESTRUCT, the window text,
 *   the minimum tracking size, CW_USEDEFAULT, WM_PARENTNOTIFY and the show sequence of a
 *   WS_VISIBLE child, a WM_CREATE result of -1 destroying the window;
 * - non-client geometry from GetSystemMetrics (the values the emulated non-client areas share,
 *   prompt 5.5): sizing frame, border, caption, dialog frame, WS_EX_DLGMODALFRAME;
 * - showing and activation in the recorded order (WM_SHOWWINDOW, WM_NCPAINT, WM_ACTIVATEAPP,
 *   WM_QUERYNEWPALETTE, WM_NCACTIVATE, WM_ACTIVATE, WM_KILLFOCUS/WM_SETFOCUS), hiding the active
 *   window activating the next one, and the frame colours: active caption (0,0,128), inactive
 *   white, black border (FIDELITY F26, the state of DefWindowProc's WM_NCACTIVATE), the desktop
 *   colour where a hidden window was (FIDELITY F24);
 * - painting: InvalidateRect, WM_PAINT retrieval, BeginPaint's WM_ERASEBKGND, fErase and
 *   rcPaint, the update region validated;
 * - z-order: a higher top-level window is excluded from a lower window's visible region;
 * - DestroyWindow: WM_DESTROY parent first, WM_NCDESTROY after the children;
 * - window words, the desktop window, system metrics and dialog base units;
 * - menus and accelerators (phase 3b): the game's MENU 128 (eight popups, a nested popup,
 *   separators, MF_END not kept), the menu bar's SM_CYMENU rows, EnableMenuItem /
 *   CheckMenuItem / ModifyMenu by command and by position with their results, Ctrl+S from
 *   ACCELERATOR 128 as WM_COMMAND(101, MAKELONG(0, 1)) after WM_INITMENU and WM_INITMENUPOPUP
 *   (Q5), and no message at all for a grayed item, the
 *   menu destroyed with its window;
 * - standard scroll bars (phase 3b): the client area without them, the default range 0..100,
 *   SetScrollRange / SetScrollPos (clamped, previous position) / GetScrollRange (0, 0 for a
 *   window without the bar);
 * - MoveWindow: WM_GETMINMAXINFO and the minimum / maximum tracking sizes of a window with a
 *   sizing border, none for a popup without one; a top-level window placed wholly off the
 *   screen moved onto it, keeping its size (FIDELITY F96);
 * - the start-up window layout (FIDELITY F103, switch w16_fit_layout): creating the map, World
 *   Map or Status window replaces the preferences' three rectangles by the default layout
 *   unless all fit the screen, and civ.prf gets the windows' own rectangles at SavePreferences's
 *   _lwrite; nothing without the switch;
 * - the About box's template (FIDELITY F104, the same switch): DIALOG 129's client 610 x 240,
 *   606 x 238 with the switch;
 * - the game screen (FIDELITY F105): the switch at the first CIV window, metrics, desktop, limits,
 *   the layout following another screen size and the record of the layout's screen;
 * - civ64's black desktop (FIDELITY F107);
 * - mouse input (phase 4, P4-1): DefWindowProc's WM_NCHITTEST for every part of a sizing
 *   window with caption boxes and scroll bars and for a dialog frame; raw input routed by screen
 *   position (client and non-client messages and parameters, a disabled child passing the point
 *   to its parent, the desktop dropping it, the capture); a click in an inactive window
 *   (WM_NCHITTEST, WM_MOUSEACTIVATE, activation, WM_SETCURSOR in that order; the window raised
 *   and its uncovered client area invalidated); MA_NOACTIVATEANDEAT; a disabled top-level window
 *   (HTERROR, the message dropped); double clicks (CS_DBLCLKS client areas, every non-client
 *   area; time, distance, a third click starting a new pair);
 * - non-client drawing (P4-2, FIDELITY F26 pixel choices): the caption text (white on the active
 *   caption, black on the inactive one), the system-menu box, the minimize/maximize boxes and
 *   their triangles; the menu bar (white, black line below, item text, the mnemonic underline,
 *   grayed text after EnableMenuItem and DrawMenuBar); scroll-bar arrows and the thumb moved by
 *   SetScrollPos with the redraw flag;
 * - scroll-bar tracking (P4-4, user_scrolltrack.c's rules; FIDELITY F77): a click on the bar
 *   (WM_SYSCOMMAND SC_VSCROLL | HTVSCROLL), a held arrow (SB_LINEDOWN at once and repeated, drawn
 *   pressed, SB_ENDSCROLL on the release), the track (SB_PAGEDOWN), the thumb dragged
 *   (SB_THUMBTRACK, SB_THUMBPOSITION with the rounded position), the horizontal bar's left arrow;
 * - review 2 of phase 4 (F15): a quick second click on an arrow (WM_NCLBUTTONDBLCLK) scrolls again;
 *   the scroll loop ends when another PeekMessage took its release; Alt during a held arrow does not
 *   start the menu loop; a command item of the menu bar chosen by Return and by a click;
 * - MessageBox (P4-6, user_msgbox.c's rules; FIDELITY F79): Return on the default button (also
 *   MB_DEFBUTTON2), Escape (OK alone; nothing for Yes/No), a mnemonic, Tab, a click, Space,
 *   Alt+F4, the owner disabled while open and enabled after, the focus given back, the box centred,
 *   the question and hand icons, no owner, a long word broken, WM_QUIT (the question and hand boxes
 *   are written to <outdir> as msgbox-question.bmp and msgbox-hand.bmp for viewing);
 * - list boxes, statics and DIBs (P4-7; user_listbox.c's rules, FIDELITY F80): LB_ADDSTRING,
 *   LB_GETCOUNT, the vertical bar hidden while every item fits and shown with its range after,
 *   LB_SETCURSEL scrolling, LB_GETTEXT, LB_GETITEMRECT, Down with LBN_SELCHANGE, a letter, a double
 *   click with LBN_DBLCLK, WM_CTLCOLOR(CTLCOLOR_LISTBOX), the selection's highlight; LBS_SORT and
 *   LBS_MULTICOLUMN with the horizontal bar; an SS_CENTER static; CreateDIBitmap of an 8-bit DIB;
 * - RV4 P47-R2 (the user's decision of 2026-10-11; user_wnd.c "Frames painted over"): a parent
 *   without WS_CLIPCHILDREN whose WM_PAINT fills its whole client area over its children (the
 *   effect of ListDialogSubclassProc's snapshot): afterwards a list with more items than a page
 *   shows its vertical bar (arrows, thumb) and border pixel for pixel as before, a list whose items
 *   fit only its border, a hidden and shown list and a multicolumn list shown under the parent's
 *   paint (the Civilopedia) their border and horizontal bar; a bordered child gets WM_NCPAINT
 *   from its BeginPaint before WM_ERASEBKGND, not when the parent painted away from its frame or
 *   inside its client area only, and not under a parent with WS_CLIPCHILDREN;
 * - review 4 of phase 4 (F17): a click on the partly visible last column of a multicolumn list
 *   selects its item; a list box destroyed by its parent's WM_CTLCOLOR during LB_DELETESTRING;
 *   a WM_DESTROY handler that destroys the next sibling;
 * - review 3 of phase 4 (F16): a click on an icon activates it and leaves no focus; a
 *   system-modal box owned by the desktop disables the program's top-level windows and gives the
 *   focus back;
 * - system commands (P4-5, user_syscmd.c's and user_wnd.c's rules; FIDELITY F78): caption double
 *   clicks (maximize, restore), the minimize box (the icon, its title, the owned popup hidden, no
 *   active window), an active icon's keys as system keys, restoring from the icon, caption and
 *   corner drags (with the minimum tracking size), Escape, Alt+Space with the system menu's
 *   messages and states and a keyboard move, Alt+F4, a double click on the system-menu box;
 * - review 1 of phase 4 (F14): a click raising a top-level window exposes its children; windows
 *   owned through a chain stay above it in order; MA_ACTIVATEANDEAT; a disabled top-level window
 *   with a child takes HTERROR itself, without double clicks; the half-open double-click
 *   rectangle; HTMENU;
 * - menu tracking (P4-3, user_menutrack.c's rules; FIDELITY F76 pixel choices): Alt pressed and
 *   released alone (WM_SYSCOMMAND SC_KEYMENU, WM_INITMENU, the first bar item highlighted), Right,
 *   Down (WM_INITMENUPOPUP, the popup below its item, its first item selected), Down past a
 *   separator, Return (WM_MENUSELECT for each selection and at the end, the popup exposed, the bar
 *   redrawn, WM_COMMAND(id, 0) posted); the popup kept out of the window's visible region; Alt+F
 *   and a mnemonic in the popup; a grayed item chosen (no command) and Escape twice; a cascade
 *   opened by its mnemonic (WM_INITMENUPOPUP with its position); a click on a bar item (SC_MOUSEMENU,
 *   the popup open without a selection), release (the popup stays), a move and a click on an item
 *   (MF_MOUSESELECT); a click outside ending the menu without a command (the click eaten).
 * - extension D5K2 (the user's direction of 2026-10-16 11:12, user_wnd.c's and user_dlg.c's rule):
 *   EnableWindow(FALSE) on a dialog's focused control (DIALOG 144, the setup dialog, and 145) gives
 *   the focus to the default push button (the template's BS_DEFPUSHBUTTON, one set by DM_SETDEFID;
 *   not the disabled control itself, not a disabled one), else the first usable tab stop, else the
 *   dialog; it does not move for an enabled control, a control without the focus, re-enabling, a
 *   disabled dialog, a child of a window that is no dialog or a focused top-level window (Windows
 *   3.1's rule: no focus, WM_KILLFOCUS(0)).
 * - extension FCE (docs/ext-FCE-record.md, user_dlg.c w16_dlg_post_char): on DIALOG 131 with the focus on its list,
 *   IsDialogMessage turns an Escape key press into WM_COMMAND IDCANCEL (2) and no character (Windows 3.1, the
 *   original's path); the helper posts WM_CHAR 1Bh as input for the dialog itself, which IsDialogMessage dispatches
 *   to the dialog's procedure; refused (nothing posted) with a control 2, for a disabled, hidden or destroyed
 *   dialog, a control, a window that is no dialog of the manager, no window and an invalid handle.
 * - OPT-DISPLAY-NATIVE-MENU (host.h, docs/native-menu-record.md): the back end's request applied at the next
 *   PeekMessage without a range, not while a window holds the capture: the window's bar hidden (the client
 *   grows by SM_CYMENU, WM_SIZE), its menu and generation offered, the items read (flags, command, popup handle,
 *   text, truncated), the generation changed by a real change only; the keyboard's SC_KEYMENU and a click on the
 *   native bar (posted as WM_SYSCOMMAND SC_MOUSEMENU | HTMENU, none to a disabled window) run the back end's loop
 *   where w16's would: WM_INITMENU, w16's system loop and the capture meanwhile, its idle step dispatching a posted
 *   message and dropping queued input, the bars' change waiting; after it the capture released,
 *   WM_MENUSELECT(0, 0xFFFF), the command posted once as WM_COMMAND(id, 0), nothing for a grayed item, no item or
 *   none; the window destroyed during the loop ends it; the bar back when asked, the keyboard w16's again.
 *
 * Usage: test_user <gamedata> <outdir>
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../core/gen/civ_dispatch.h"
#include "../core/gen/civ_layout.h"
#include "../platform/w16/clock.h"
#include "../platform/w16/ne.h"
#include "../platform/w16/queue.h"
#include "../platform/w16/vm.h"
#include "../platform/w16/w16_api.h"
#include "../platform/w16/w16_int.h"
#include "headless/host_headless.h"
#include "../platform/w16/prov.h"
#include "../platform/w16/w16_obs.h"     /* OPT-DISPLAY-NATIVE-WINDOWS: the query and the guard */
#include "../present/pnwin.h"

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

#define BUF(off) VM_PTR(g_sel, (uint16_t)(off))

/* Win16 messages and styles (SDK values) */
#define M_CREATE 0x0001u
#define M_DESTROY 0x0002u
#define M_MOVE 0x0003u
#define M_SIZE 0x0005u
#define M_ACTIVATE 0x0006u
#define M_SETFOCUS 0x0007u
#define M_KILLFOCUS 0x0008u
#define M_PAINT 0x000Fu
#define M_ERASEBKGND 0x0014u
#define M_SHOWWINDOW 0x0018u
#define M_ACTIVATEAPP 0x001Cu
#define M_GETMINMAXINFO 0x0024u
#define M_NCCREATE 0x0081u
#define M_NCDESTROY 0x0082u
#define M_NCCALCSIZE 0x0083u
#define M_NCPAINT 0x0085u
#define M_NCACTIVATE 0x0086u
#define M_PARENTNOTIFY 0x0210u
#define M_QUERYNEWPALETTE 0x030Fu

#define S_POPUP 0x80000000u
#define S_CHILD 0x40000000u
#define S_VISIBLE 0x10000000u
#define S_CAPTION 0x00C00000u
#define S_BORDER 0x00800000u
#define S_DLGFRAME 0x00400000u
#define S_THICKFRAME 0x00040000u

#define SM_CXSCREEN 0
#define SM_CYSCREEN 1
#define SM_CYCAPTION 4
#define SM_CXDLGFRAME 7
#define SM_CYDLGFRAME 8
#define SM_CXFRAME 32
#define SM_CYFRAME 33
#define SM_CXMINTRACK 34
#define SM_CYMINTRACK 35

#define PROC_CODE 0xFF000040u
#define DLG_CODE 0xFF000044u        /* test_dlgproc (DLGPROC class) */
#define HINST 0x1422u
#define TASK 0x1422u                /* WM_ACTIVATEAPP's task id: the instance (choice) */
#define PARAM 0x12345678u

#define CLS_OFF 0x40u
#define TITLE_OFF 0x60u
#define WC_OFF 0x80u
#define RECT_OFF 0xC0u
#define PT_OFF 0xD0u
#define MSG_OFF 0xE0u
#define PS_OFF 0x100u
#define TEXT_OFF 0x140u

/* ---- the test window procedure -------------------------------------------------------------- */

typedef struct Ev {
    uint16_t hwnd, msg, wp;
    uint32_t lp;
} Ev;

#define EV_MAX 256
static Ev g_ev[EV_MAX];
static int g_nev;
static int32_t g_create_ret;
static uint8_t g_cs[34];
static uint32_t g_ctl_bk;                   /* non-zero: WM_CTLCOLOR also sets this background */
static uint8_t g_dis[26];                   /* the last WM_DRAWITEM's DRAWITEMSTRUCT */
static uint32_t g_dis_bk;                   /* and its DC's background colour at that time */
static int32_t g_mouseact_ret;              /* non-zero: the WM_MOUSEACTIVATE result */
static int g_mm_on;                         /* 1: WM_GETMINMAXINFO's tracking sizes are g_mm (test_status_limit) */
static int16_t g_mm[4];                     /* ptMinTrackSize x, y, ptMaxTrackSize x, y */
static uint8_t g_snap[W16_SCREEN_BASE_W * W16_SCREEN_BASE_H]; /* the screen at WM_MENUSELECT(g_snap_id) */
static uint16_t g_snap_id;
static int g_snap_px;                       /* a screen point that the open popup covers */
static int g_snap_py;
static int g_snap_hidden;                   /* 1: the window's visible region excluded it */
static W16Rgn g_snap_vis;
static int g_stuck;                         /* the menu-loop watchdog timer fired */
static uint16_t g_size_range;               /* DISPLAY-69 (F): this window's WM_SIZE sets its vertical range */
static int g_snap_vscroll;                  /* 1: snapshot the screen at the next WM_VSCROLL */
static int g_up_x;                          /* where timer 11 releases the left button */
static void mb_probe(uint16_t owner);       /* timer 12: an open message box (test_msgbox) */
static int g_up_y;
static uint16_t g_kill_on_destroy;          /* F17: WM_DESTROY of this window destroys g_kill */
static int g_defdlg;                        /* D5K2: CIVDIALOG windows' messages to DefDlgProc */
static uint16_t g_kill_on_ctlcolor;         /* F17: WM_CTLCOLOR for this control destroys it */
static uint16_t g_kill;
static uint16_t g_kill_on_ncpaint;          /* P47b: WM_NCPAINT of this window destroys it */
/* RV4 P47-R2 (test_p47r2): WM_PAINT of g_fill_paint fills its whole client area with g_fill_brush
 * over its children (ListDialogSubclassProc's snapshot); after its EndPaint g_fill_nc counts the
 * pixels of g_fill_probe's non-client area that hold g_fill_v */
#define FILL_PS_OFF 0x380u
#define FILL_RC_OFF 0x3A0u
static uint16_t g_fill_paint;
static uint16_t g_fill_brush;
static uint8_t g_fill_v;
static uint16_t g_fill_probe;
static int g_fill_nc;
static int nc_count(uint16_t h, uint8_t v);

/* a dialog procedure that handles nothing (FALSE: the dialog manager's default) */
static int16_t test_dlgproc(uint32_t ra, uint16_t hwnd, uint16_t msg, uint16_t wp, int32_t lp)
{
    (void)ra;
    (void)hwnd;
    (void)msg;
    (void)wp;
    (void)lp;
    cpu.sp = (uint16_t)(cpu.sp + 10u);         /* pascal (D5K2: DefDlgProc calls it) */
    return 0;
}

static int32_t test_wndproc(uint32_t ra, uint16_t hwnd, uint16_t msg, uint16_t wp, int32_t lp)
{
    int32_t r;
    (void)ra;
    if (g_nev < EV_MAX) {
        g_ev[g_nev].hwnd = hwnd;
        g_ev[g_nev].msg = msg;
        g_ev[g_nev].wp = wp;
        g_ev[g_nev].lp = (uint32_t)lp;
        g_nev++;
    }
    if (msg == M_SIZE && hwnd != 0u && hwnd == g_size_range) {
        /* DISPLAY-69 (F): as the game's UpdateMapViewMetrics (1208:1117): 0 .. 1600 - client height, no redraw */
        w16_SetScrollRange(hwnd, 1, 0, (int16_t)(1600 - (int)((uint32_t)lp >> 16)), 0);
    }
    if (msg == M_CREATE) {
        if (lp != 0) {
            mem_read_bytes((vptr_t)lp, g_cs, 34u);
        }
        r = g_create_ret;
    } else if (msg == 0x002Bu) {              /* WM_DRAWITEM */
        mem_read_bytes((vptr_t)lp, g_dis, 26u);
        g_dis_bk = w16_GetBkColor((uint16_t)(g_dis[12] | (g_dis[13] << 8)));
        r = 1;
    } else if (msg == 0x011Fu && g_snap_id != 0u && wp == g_snap_id) {   /* WM_MENUSELECT */
        int32_t ox;
        int32_t oy;
        memcpy(g_snap, w16_screen(), sizeof g_snap);
        g_snap_hidden = w16_wnd_client_vis(hwnd, &ox, &oy, &g_snap_vis) == 0 &&
                        !rgn_has_point(&g_snap_vis, g_snap_px, g_snap_py);
        r = w16_DefWindowProc(hwnd, msg, wp, lp);
    } else if (msg == 0x0115u && g_snap_vscroll == 1) {   /* WM_VSCROLL (test_scroll_track) */
        memcpy(g_snap, w16_screen(), sizeof g_snap);
        g_snap_vscroll = 2;
        r = w16_DefWindowProc(hwnd, msg, wp, lp);
    } else if (msg == 0x0113u && wp == 11u) {     /* release the held button (test_scroll_track) */
        (void)w16_queue_post_input(0u, 0x0202u, 0u, 0u, (int16_t)g_up_x, (int16_t)g_up_y);
        (void)w16_KillTimer(hwnd, 11u);
        r = 0;
    } else if (msg == 0x0113u && wp == 12u) {     /* probe an open message box (test_msgbox) */
        (void)w16_KillTimer(hwnd, 12u);
        mb_probe(hwnd);
        r = 0;
    } else if (msg == 0x0113u && wp == 13u) {     /* the message-box watchdog (test_msgbox) */
        (void)w16_KillTimer(hwnd, 13u);
        w16_PostQuitMessage(99);
        r = 0;
    } else if (msg == 0x0113u && wp == 9u) {      /* the menu-loop watchdog (test_menu_track) */
        int k;
        g_stuck = 1;
        for (k = 0; k < 4; k++) {
            (void)w16_queue_post_input(0u, 0x0100u, 0x1Bu, 0x00010001u, 0, 0);
            (void)w16_queue_post_input(0u, 0x0101u, 0x1Bu, 0xC0010001u, 0, 0);
        }
        r = 0;
    } else if (msg == 0x0002u && g_kill_on_destroy != 0u && hwnd == g_kill_on_destroy) {
        g_kill_on_destroy = 0u;                   /* WM_DESTROY: destroy another window (F17) */
        (void)w16_DestroyWindow(g_kill);
        r = 0;
    } else if (msg == M_NCPAINT && g_kill_on_ncpaint != 0u && hwnd == g_kill_on_ncpaint) {
        g_kill_on_ncpaint = 0u;                   /* WM_NCPAINT: destroy the window itself (P47b) */
        (void)w16_DestroyWindow(hwnd);
        r = 0;
    } else if (msg == 0x0019u && g_kill_on_ctlcolor != 0u && (uint16_t)lp == g_kill_on_ctlcolor) {
        g_kill_on_ctlcolor = 0u;                  /* WM_CTLCOLOR: destroy the control (F17) */
        (void)w16_DestroyWindow((uint16_t)lp);
        r = 0;
    } else if (msg == 0x0021u && g_mouseact_ret != 0) {   /* WM_MOUSEACTIVATE */
        r = g_mouseact_ret;
    } else if (msg == 0x0024u && g_mm_on && lp != 0) {   /* WM_GETMINMAXINFO as WdwStatusProc's (test_status_limit) */
        int k;
        for (k = 0; k < 4; k++) {
            mem_wr16(fp_add((vptr_t)lp, 12u + 2u * (uint32_t)k), (uint16_t)g_mm[k]);
        }
        r = 0;
    } else if (msg == 0x0019u && g_ctl_bk != 0u) {   /* WM_CTLCOLOR */
        r = w16_DefWindowProc(hwnd, msg, wp, lp);
        (void)w16_SetBkColor(wp, g_ctl_bk);
    } else if (msg == M_PAINT && g_fill_paint != 0u && hwnd == g_fill_paint) {   /* RV4 P47-R2 */
        uint16_t hdc = w16_BeginPaint(hwnd, BUF(FILL_PS_OFF));
        w16_GetClientRect(hwnd, BUF(FILL_RC_OFF));
        (void)w16_FillRect(hdc, BUF(FILL_RC_OFF), g_fill_brush);
        w16_EndPaint(hwnd, BUF(FILL_PS_OFF));
        if (g_fill_probe != 0u) {
            g_fill_nc = nc_count(g_fill_probe, g_fill_v);
        }
        r = 0;
    } else if (g_defdlg && w16_wnd_class_is(hwnd, "CIVDIALOG")) {   /* D5K2: as CivDialogProc (1098:1838) */
        r = w16_DefDlgProc(hwnd, msg, wp, lp);
    } else {
        r = w16_DefWindowProc(hwnd, msg, wp, lp);
    }
    cpu.sp = (uint16_t)(cpu.sp + 10u);         /* pascal: the procedure pops its arguments */
    return r;
}

/* the logged messages of one window (all windows: 0) from event `from` on equal want[0..n) */
static int seq_is(uint16_t hwnd, int from, const uint16_t *want, int n)
{
    int k = 0;
    int i;
    for (i = from; i < g_nev; i++) {
        if (hwnd != 0u && g_ev[i].hwnd != hwnd) {
            continue;
        }
        if (k >= n || g_ev[i].msg != want[k]) {
            return 0;
        }
        k++;
    }
    return k == n;
}

static const Ev *find_ev(uint16_t hwnd, uint16_t msg, int from)
{
    int i;
    for (i = from; i < g_nev; i++) {
        if (g_ev[i].hwnd == hwnd && g_ev[i].msg == msg) {
            return &g_ev[i];
        }
    }
    return NULL;
}

static int ev_index(uint16_t hwnd, uint16_t msg, int from);

static void put_str(uint32_t off, const char *s)
{
    mem_write_bytes(BUF(off), s, (uint32_t)strlen(s) + 1u);
}

static uint16_t reg_class(const char *name, uint16_t hbr, int16_t wnd_extra)
{
    vptr_t wc = BUF(WC_OFF);
    put_str(CLS_OFF, name);
    mem_fill(wc, 0u, 26u);
    mem_wr32(fp_add(wc, 2u), PROC_CODE);
    mem_wr16(fp_add(wc, 8u), (uint16_t)wnd_extra);
    mem_wr16(fp_add(wc, 10u), HINST);
    mem_wr16(fp_add(wc, 16u), hbr);
    mem_wr32(fp_add(wc, 22u), BUF(CLS_OFF));
    return w16_RegisterClass(wc);
}

static void fresh(void)
{
    w16_clock_reset(0u);
    w16_queue_reset();
    w16_reset();
    g_nev = 0;
    g_create_ret = 0;
    g_ctl_bk = 0u;
    g_mouseact_ret = 0;
    g_mm_on = 0;
    put_str(TITLE_OFF, "Title");
    (void)reg_class("TestWnd", 0u, 4);
}

static uint16_t create(uint32_t style, int x, int y, int w, int h, uint16_t parent, uint16_t id)
{
    put_str(CLS_OFF, "TestWnd");
    return w16_CreateWindow(BUF(CLS_OFF), BUF(TITLE_OFF), style, (int16_t)x, (int16_t)y, (int16_t)w,
                            (int16_t)h, parent, id, HINST, PARAM);
}

static W16Rect rd_rect(vptr_t p)
{
    W16Rect r;
    w16_rect_read(p, &r);
    return r;
}

static int rect_is(const W16Rect *r, int l, int t, int rr, int b)
{
    return r->l == l && r->t == t && r->r == rr && r->b == b;
}

static uint32_t mklong(int lo, int hi)
{
    return ((uint32_t)(uint16_t)(int16_t)hi << 16) | (uint16_t)(int16_t)lo;
}

static uint8_t screen_at(int x, int y)
{
    return w16_screen()[y * W16_SCREEN_W + x];
}

/* ---- classes ------------------------------------------------------------------------------------- */

static void test_classes(void)
{
    uint16_t a;
    vptr_t wc = BUF(WC_OFF);
    fresh();
    a = reg_class("First", 0u, 0);
    CHECK(a >= 0xC000u, "RegisterClass returns an atom 0xC000 + index (%04X)", (unsigned)a);
    CHECK(reg_class("FIRST", 0u, 0) == 0u && reg_class("testwnd", 0u, 0) == 0u,
          "a registered name is refused in any case");
    CHECK(reg_class("Second", 0u, 0) == (uint16_t)(a + 1u), "the next class takes the next index");
    mem_wr32(fp_add(wc, 22u), 0x00000123u);
    CHECK(w16_RegisterClass(wc) == 0u, "an integer atom class name is refused");
}

/* ---- creation and geometry ---------------------------------------------------------------------- */

static void test_create(void)
{
    static const uint16_t seq_overlapped[] = { M_GETMINMAXINFO, M_NCCREATE, M_NCCALCSIZE, M_CREATE,
                                               M_SIZE, M_MOVE };
    static const uint16_t seq_popup[] = { M_NCCREATE, M_NCCALCSIZE, M_CREATE, M_SIZE, M_MOVE };
    int bx = w16_GetSystemMetrics(SM_CXFRAME);
    int by = w16_GetSystemMetrics(SM_CYFRAME);
    int cap = w16_GetSystemMetrics(SM_CYCAPTION) - 1;
    int cw = 200 - 2 * bx;
    int ch = 100 - 2 * by - cap;
    uint16_t h;
    const Ev *e;
    W16Rect r;
    char text[16];
    fresh();
    h = create(S_CAPTION | S_THICKFRAME, 10, 20, 200, 100, 0u, 0u);
    CHECK(h != 0u && seq_is(0u, 0, seq_overlapped, 6),
          "overlapped window: GETMINMAXINFO, NCCREATE, NCCALCSIZE, CREATE, SIZE, MOVE only (%d)",
          g_nev);
    e = find_ev(h, M_SIZE, 0);
    CHECK(e != NULL && e->lp == mklong(cw, ch),
          "WM_SIZE gives the client size from SM_CXFRAME/SM_CYFRAME/SM_CYCAPTION (%08X)",
          e != NULL ? (unsigned)e->lp : 0u);
    e = find_ev(h, M_MOVE, 0);
    CHECK(e != NULL && e->lp == mklong(10 + bx, 20 + by + cap), "WM_MOVE gives the client origin");
    CHECK(g_cs[0] == 0x78u && g_cs[1] == 0x56u && g_cs[2] == 0x34u && g_cs[3] == 0x12u &&
              (g_cs[4] | (g_cs[5] << 8)) == HINST && (g_cs[8] | (g_cs[9] << 8)) == 0 &&
              (g_cs[10] | (g_cs[11] << 8)) == 100 && (g_cs[12] | (g_cs[13] << 8)) == 200 &&
              (g_cs[14] | (g_cs[15] << 8)) == 20 && (g_cs[16] | (g_cs[17] << 8)) == 10 &&
              ((uint32_t)g_cs[18] | ((uint32_t)g_cs[19] << 8) | ((uint32_t)g_cs[20] << 16) |
               ((uint32_t)g_cs[21] << 24)) == (S_CAPTION | S_THICKFRAME) &&
              ((uint32_t)g_cs[22] | ((uint32_t)g_cs[23] << 8) | ((uint32_t)g_cs[24] << 16) |
               ((uint32_t)g_cs[25] << 24)) == BUF(TITLE_OFF) &&
              ((uint32_t)g_cs[26] | ((uint32_t)g_cs[27] << 8) | ((uint32_t)g_cs[28] << 16) |
               ((uint32_t)g_cs[29] << 24)) == BUF(CLS_OFF),
          "CREATESTRUCT: params, instance, parent, cy, cx, y, x, style, name, class");
    CHECK(w16_GetWindowText(h, BUF(TEXT_OFF), 16) == 5, "the window text is set at WM_NCCREATE");
    mem_read_bytes(BUF(TEXT_OFF), text, 6u);
    CHECK(memcmp(text, "Title", 6u) == 0, "GetWindowText copies the text");
    w16_GetWindowRect(h, BUF(RECT_OFF));
    r = rd_rect(BUF(RECT_OFF));
    CHECK(rect_is(&r, 10, 20, 210, 120), "GetWindowRect");
    w16_GetClientRect(h, BUF(RECT_OFF));
    r = rd_rect(BUF(RECT_OFF));
    CHECK(rect_is(&r, 0, 0, cw, ch), "GetClientRect");
    mem_wr16(BUF(PT_OFF), (uint16_t)(10 + bx));
    mem_wr16(BUF(PT_OFF + 2u), (uint16_t)(20 + by + cap));
    w16_ScreenToClient(h, BUF(PT_OFF));
    CHECK(mem_rd16(BUF(PT_OFF)) == 0u && mem_rd16(BUF(PT_OFF + 2u)) == 0u,
          "ScreenToClient of the client origin is (0, 0)");
    CHECK(!w16_wnd_visible(h) && w16_wnd_active() == 0u && w16_wnd_focus() == 0u,
          "a window without WS_VISIBLE is neither shown nor activated");

    /* a sizing border clamps to the minimum tracking size */
    g_nev = 0;
    h = create(S_POPUP | S_THICKFRAME, 0, 0, 50, 10, 0u, 0u);
    w16_GetWindowRect(h, BUF(RECT_OFF));
    r = rd_rect(BUF(RECT_OFF));
    CHECK(rect_is(&r, 0, 0, w16_GetSystemMetrics(SM_CXMINTRACK), w16_GetSystemMetrics(SM_CYMINTRACK)) &&
              find_ev(h, M_GETMINMAXINFO, 0) != NULL,
          "WS_THICKFRAME: WM_GETMINMAXINFO and the minimum tracking size");
    /* CW_USEDEFAULT */
    h = create(0u, -32768, 0, -32768, 0, 0u, 0u);
    w16_GetWindowRect(h, BUF(RECT_OFF));
    r = rd_rect(BUF(RECT_OFF));
    CHECK(rect_is(&r, 0, 0, 640, 480), "CW_USEDEFAULT: (0, 0) and 640 x 480");
    /* a popup with a border: no WM_GETMINMAXINFO, 1-pixel insets */
    g_nev = 0;
    h = create(S_POPUP | S_BORDER, 5, 5, 50, 40, 0u, 0u);
    w16_GetClientRect(h, BUF(RECT_OFF));
    r = rd_rect(BUF(RECT_OFF));
    CHECK(seq_is(0u, 0, seq_popup, 5) && rect_is(&r, 0, 0, 48, 38),
          "popup with WS_BORDER: no WM_GETMINMAXINFO; 1-pixel border");
    /* AdjustWindowRect: dialog frame; WS_EX_DLGMODALFRAME with a caption */
    {
        int dx = w16_GetSystemMetrics(SM_CXDLGFRAME);
        int dy = w16_GetSystemMetrics(SM_CYDLGFRAME);
        r = (W16Rect){ 0, 0, 100, 50 };
        w16_wnd_adjust_rect(&r, S_POPUP | S_DLGFRAME, 0u, 0);
        CHECK(rect_is(&r, -dx, -dy, 100 + dx, 50 + dy), "WS_DLGFRAME: a dialog frame");
        r = (W16Rect){ 0, 0, 100, 50 };
        w16_wnd_adjust_rect(&r, S_POPUP | S_CAPTION, 0x00000001u, 0);
        CHECK(rect_is(&r, -dx, -dy - cap, 100 + dx, 50 + dy),
              "WS_EX_DLGMODALFRAME with a caption: dialog frame plus caption");
        r = (W16Rect){ 0, 0, 100, 50 };
        w16_wnd_adjust_rect(&r, S_POPUP | S_CAPTION, 0u, 0);
        CHECK(rect_is(&r, -1, -1 - cap, 101, 51), "WS_CAPTION alone: a border plus caption");
    }
    /* WM_CREATE returning -1 destroys the window */
    g_nev = 0;
    g_create_ret = -1;
    h = create(S_POPUP, 0, 0, 10, 10, 0u, 0u);
    g_create_ret = 0;
    {
        static const uint16_t seq_fail[] = { M_NCCREATE, M_NCCALCSIZE, M_CREATE, M_DESTROY,
                                             M_NCDESTROY };
        uint16_t gone = g_nev > 0 ? g_ev[0].hwnd : 0u;
        CHECK(h == 0u && seq_is(0u, 0, seq_fail, 5) && !w16_wnd_is_window(gone),
              "WM_CREATE -1: CreateWindow returns 0 after WM_DESTROY and WM_NCDESTROY");
    }
}

static void test_child(void)
{
    static const uint16_t seq_child[] = { M_NCCREATE, M_NCCALCSIZE, M_CREATE, M_SIZE, M_MOVE,
                                          M_SHOWWINDOW };
    uint16_t p;
    uint16_t c;
    const Ev *e;
    int i;
    int notify_at = -1;
    int show_at = -1;
    W16Rect r;
    int bx;
    int cap;
    fresh();
    p = create(S_CAPTION, 50, 60, 200, 150, 0u, 0u);
    g_nev = 0;
    c = create(S_CHILD | S_VISIBLE, 5, 6, 30, 20, p, 77u);
    CHECK(c != 0u && seq_is(c, 0, seq_child, 6),
          "child: NCCREATE, NCCALCSIZE, CREATE, SIZE, MOVE, SHOWWINDOW (hidden parent: no "
          "WM_NCPAINT, no activation)");
    e = find_ev(p, M_PARENTNOTIFY, 0);
    for (i = 0; i < g_nev; i++) {
        if (g_ev[i].hwnd == p && g_ev[i].msg == M_PARENTNOTIFY) {
            notify_at = i;
        }
        if (g_ev[i].hwnd == c && g_ev[i].msg == M_SHOWWINDOW) {
            show_at = i;
        }
    }
    CHECK(e != NULL && e->wp == M_CREATE && e->lp == mklong(c, 77) && notify_at >= 0 &&
              notify_at < show_at,
          "WM_PARENTNOTIFY(WM_CREATE, MAKELONG(child, id)) before the show sequence");
    e = find_ev(c, M_MOVE, 0);
    CHECK(e != NULL && e->lp == mklong(5, 6), "a child's WM_MOVE is relative to the parent's client");
    bx = 1;
    cap = w16_GetSystemMetrics(SM_CYCAPTION) - 1;
    w16_GetWindowRect(c, BUF(RECT_OFF));
    r = rd_rect(BUF(RECT_OFF));
    CHECK(rect_is(&r, 50 + bx + 5, 60 + bx + cap + 6, 50 + bx + 35, 60 + bx + cap + 26),
          "the child's window rectangle in screen coordinates");
    CHECK(w16_GetParent(c) == p && w16_IsChild(p, c) == 1 && w16_IsChild(c, p) == 0 &&
              w16_GetDlgCtrlID(c) == 77,
          "GetParent, IsChild, GetDlgCtrlID");
    /* destruction order: WM_DESTROY parent first, WM_NCDESTROY after the children */
    g_nev = 0;
    {
        static const uint16_t seq_d[] = { M_DESTROY, M_DESTROY, M_NCDESTROY, M_NCDESTROY };
        CHECK(w16_DestroyWindow(p) == 1 && seq_is(0u, 0, seq_d, 4) && g_ev[0].hwnd == p &&
                  g_ev[1].hwnd == c && g_ev[2].hwnd == c && g_ev[3].hwnd == p,
              "DestroyWindow: parent WM_DESTROY, child WM_DESTROY, child WM_NCDESTROY, parent "
              "WM_NCDESTROY (%d events)", g_nev);
    }
    CHECK(!w16_wnd_is_window(p) && !w16_wnd_is_window(c) && w16_DestroyWindow(p) == 0,
          "both handles are gone; a second DestroyWindow fails");
}

/* ---- showing, activation and frames ------------------------------------------------------------ */

static void test_activation(void)
{
    static const uint16_t seq_a[] = { M_SHOWWINDOW, M_NCPAINT, M_ERASEBKGND, M_ACTIVATEAPP,
                                      M_QUERYNEWPALETTE, M_NCACTIVATE, M_ACTIVATE, M_SETFOCUS };
    static const uint16_t seq_ab[] = { M_SHOWWINDOW, M_NCPAINT, M_ERASEBKGND, M_NCACTIVATE,
                                       M_ACTIVATE, M_QUERYNEWPALETTE, M_NCACTIVATE, M_ACTIVATE,
                                       M_KILLFOCUS, M_SETFOCUS };
    static const uint16_t seq_hide[] = { M_SHOWWINDOW, M_KILLFOCUS, M_NCACTIVATE, M_ACTIVATE,
                                         M_QUERYNEWPALETTE, M_NCACTIVATE, M_ACTIVATE, M_SETFOCUS };
    uint16_t a;
    uint16_t b;
    uint8_t black;
    uint8_t blue;
    uint8_t white;
    uint8_t desk;
    const Ev *e;
    fresh();
    black = w16_color_phys(NULL, 0x000000u);
    blue = w16_color_phys(NULL, 0x800000u);
    white = w16_color_phys(NULL, 0xFFFFFFu);
    desk = w16_color_phys(NULL, W16_DESKTOP_RGB);
    a = create(S_CAPTION, 20, 30, 200, 100, 0u, 0u);
    b = create(S_CAPTION, 300, 30, 200, 100, 0u, 0u);
    g_nev = 0;
    CHECK(w16_ShowWindow(a, 1) == 0, "ShowWindow returns the previous visibility (hidden)");
    CHECK(seq_is(a, 0, seq_a, 8), "show: SHOWWINDOW, NCPAINT, ERASEBKGND (synchronous erase, "
          "FIDELITY F36), ACTIVATEAPP, QUERYNEWPALETTE, NCACTIVATE, ACTIVATE, SETFOCUS");
    e = find_ev(b, M_ACTIVATEAPP, 0);
    CHECK(e != NULL && e->wp == 1u && e->lp == TASK && find_ev(a, M_ACTIVATEAPP, 0)->lp == TASK,
          "WM_ACTIVATEAPP(TRUE, task) goes to every top-level window, hidden ones too");
    e = find_ev(a, M_ACTIVATE, 0);
    CHECK(e != NULL && e->wp == 1u && e->lp == 0u && find_ev(a, M_NCACTIVATE, 0)->wp == 1u,
          "WM_NCACTIVATE(TRUE), WM_ACTIVATE(WA_ACTIVE, previous 0)");
    CHECK(w16_wnd_active() == a && w16_wnd_focus() == a, "the shown window is active and focused");
    CHECK(screen_at(20, 30) == black && screen_at(30, 40) == blue && screen_at(120, 49) == black,
          "active frame: black border, caption (0,0,128), black line below the caption (%u %u %u)",
          (unsigned)screen_at(20, 30), (unsigned)screen_at(30, 40), (unsigned)screen_at(120, 49));

    g_nev = 0;
    (void)w16_ShowWindow(b, 1);
    CHECK(seq_is(0u, 0, seq_ab, 10) && g_ev[0].hwnd == b && g_ev[1].hwnd == b &&
              g_ev[2].hwnd == b && g_ev[3].hwnd == a && g_ev[4].hwnd == a && g_ev[5].hwnd == b &&
              g_ev[8].hwnd == a && g_ev[9].hwnd == b,
          "second window: its show and erase, the old window's NCACTIVATE/ACTIVATE(FALSE), its "
          "activation, KILLFOCUS to the old, SETFOCUS to the new (%d events)", g_nev);
    CHECK(g_ev[3].wp == 0u && g_ev[4].wp == 0u && g_ev[4].lp == b && g_ev[7].lp == a &&
              g_ev[8].wp == b && g_ev[9].wp == a,
          "deactivation and focus parameters");
    CHECK(screen_at(30, 40) == white && screen_at(310, 40) == blue,
          "the deactivated window's caption is white, the active one's (0,0,128) (%u %u)",
          (unsigned)screen_at(30, 40), (unsigned)screen_at(310, 40));

    g_nev = 0;
    CHECK(w16_ShowWindow(b, 0) == 1, "hiding returns the previous visibility (shown)");
    CHECK(seq_is(0u, 0, seq_hide, 8) && g_ev[0].hwnd == b && g_ev[1].hwnd == b &&
              g_ev[2].hwnd == b && g_ev[3].hwnd == b && g_ev[4].hwnd == a && g_ev[7].hwnd == a,
          "hiding the active window: its SHOWWINDOW(FALSE) and KILLFOCUS, then the next window "
          "is activated and focused (%d events)", g_nev);
    CHECK(w16_wnd_active() == a && w16_wnd_focus() == a && screen_at(30, 40) == blue &&
              screen_at(400, 80) == desk,
          "the remaining window is active again; the uncovered desktop is repainted");
    g_nev = 0;
    CHECK(w16_ShowWindow(a, 0) == 1 && w16_wnd_active() == 0u && w16_wnd_focus() == 0u,
          "hiding the last window deactivates the application");
    e = find_ev(a, M_ACTIVATEAPP, 0);
    CHECK(e != NULL && e->wp == 0u && screen_at(30, 40) == desk,
          "WM_ACTIVATEAPP(FALSE); the desktop where the window was");
}

/* ---- painting and visible regions ---------------------------------------------------------------- */

static void test_paint(void)
{
    uint16_t a;
    uint16_t b;
    uint16_t hdc;
    const Ev *e;
    W16Rect r;
    int32_t ox;
    int32_t oy;
    static W16Rgn vis;
    fresh();
    a = create(S_CAPTION | S_VISIBLE, 20, 30, 200, 100, 0u, 0u);
    w16_ValidateRect(a, 0u);
    g_nev = 0;
    {
        vptr_t rc = BUF(RECT_OFF);
        mem_wr16(rc, 10u);
        mem_wr16(fp_add(rc, 2u), 10u);
        mem_wr16(fp_add(rc, 4u), 30u);
        mem_wr16(fp_add(rc, 6u), 20u);
        w16_InvalidateRect(a, rc, 1);
    }
    CHECK(w16_PeekMessage(BUF(MSG_OFF), 0u, 0u, 0u, 1u) == 1 &&
              mem_rd16(BUF(MSG_OFF)) == a && mem_rd16(BUF(MSG_OFF + 2u)) == M_PAINT,
          "an invalid window yields WM_PAINT");
    hdc = w16_BeginPaint(a, BUF(PS_OFF));
    e = find_ev(a, M_ERASEBKGND, 0);
    r = rd_rect(BUF(PS_OFF + 4u));
    CHECK(hdc != 0u && mem_rd16(BUF(PS_OFF)) == hdc && e != NULL && e->wp == hdc,
          "BeginPaint returns the DC in the PAINTSTRUCT and sends WM_ERASEBKGND(hdc)");
    CHECK(mem_rd16(BUF(PS_OFF + 2u)) == 1u,
          "fErase TRUE when WM_ERASEBKGND returned 0 (no class brush)");
    CHECK(rect_is(&r, 10, 10, 30, 20), "rcPaint is the invalid rectangle in client coordinates");
    w16_EndPaint(a, BUF(PS_OFF));
    CHECK(w16_PeekMessage(BUF(MSG_OFF), 0u, 0u, 0u, 0u) == 0, "BeginPaint validated the window");

    /* a higher top-level window is excluded from a lower one's visible region */
    b = create(S_CAPTION | S_VISIBLE, 100, 60, 200, 100, 0u, 0u);
    CHECK(w16_wnd_client_vis(a, &ox, &oy, &vis) == 0 && !rgn_has_point(&vis, 150, 100) &&
              rgn_has_point(&vis, 50, 100) && ox == 21 &&
              oy == 30 + 1 + w16_GetSystemMetrics(SM_CYCAPTION) - 1,
          "the lower window's client region excludes the higher window");
    CHECK(w16_wnd_client_vis(b, &ox, &oy, &vis) == 0 && rgn_has_point(&vis, 150, 100),
          "the higher window's client region is whole");
    (void)w16_DestroyWindow(b);
    CHECK(w16_wnd_client_vis(a, &ox, &oy, &vis) == 0 && rgn_has_point(&vis, 150, 100),
          "destroying the higher window gives the area back");
}

/* ---- window data, the desktop, metrics ---------------------------------------------------------- */

static void test_misc(void)
{
    uint16_t a;
    uint16_t d;
    W16Rect r;
    fresh();
    a = create(S_POPUP, 0, 0, 10, 10, 0u, 0u);
    CHECK(w16_SetWindowWord(a, 0, 0x1234u) == 0u && w16_GetWindowWord(a, 0) == 0x1234u &&
              w16_SetWindowWord(a, 2, 0xBEEFu) == 0u && w16_GetWindowWord(a, 2) == 0xBEEFu &&
              w16_SetWindowWord(a, 0, 0x5678u) == 0x1234u,
          "window words of the class's 4 extra bytes; SetWindowWord returns the old word");
    d = w16_GetDesktopWindow();
    w16_GetWindowRect(d, BUF(RECT_OFF));
    r = rd_rect(BUF(RECT_OFF));
    CHECK(d != 0u && rect_is(&r, 0, 0, 640, 480) && w16_GetParent(a) == 0u,
          "the desktop window covers the 640 x 480 virtual screen");
    CHECK(w16_GetSystemMetrics(SM_CXSCREEN) == 640 && w16_GetSystemMetrics(SM_CYSCREEN) == 480 &&
              w16_GetSystemMetrics(-1) == 0 && w16_GetSystemMetrics(43) == 0,
          "SM_CXSCREEN/SM_CYSCREEN; indexes outside the table give 0");
    CHECK(w16_GetDialogBaseUnits() == 0x00100008u, "dialog base units (8, 16)");
}

/* ---- menus and accelerators (user_menu.c, user_misc.c; the game's MENU and ACCELERATOR 128) -- */

static void test_menus(void)
{
    vptr_t wc = BUF(WC_OFF);
    uint16_t a;
    uint16_t b;
    uint16_t hm;
    uint16_t haccl;
    const char *s;
    int n0;
    W16Rect r;
    fresh();
    put_str(CLS_OFF, "MenuWnd");
    mem_fill(wc, 0u, 26u);
    mem_wr32(fp_add(wc, 2u), PROC_CODE);
    mem_wr16(fp_add(wc, 10u), HINST);
    mem_wr32(fp_add(wc, 18u), VM_PTR(0u, 128u));           /* lpszMenuName MAKEINTRESOURCE(128) */
    mem_wr32(fp_add(wc, 22u), BUF(CLS_OFF));
    CHECK(w16_RegisterClass(wc) != 0u, "RegisterClass with the class menu 128");
    put_str(CLS_OFF, "MenuWnd");
    a = w16_CreateWindow(BUF(CLS_OFF), BUF(TITLE_OFF), S_POPUP, 0, 0, 400, 300, 0u, 0u, HINST, PARAM);
    hm = w16_GetMenu(a);
    CHECK(a != 0u && hm != 0u && hm != a, "a top-level window of the class gets a menu: %04X %04X",
          a, hm);
    w16_GetClientRect(a, BUF(RECT_OFF));
    r = rd_rect(BUF(RECT_OFF));
    CHECK(rect_is(&r, 0, 0, 400, 300 - 18), "the menu bar takes SM_CYMENU (18) rows: %d %d %d %d",
          r.l, r.t, r.r, r.b);
    b = create(S_POPUP, 0, 0, 40, 30, 0u, 0u);
    CHECK(w16_GetMenu(b) == 0u, "the test class has no menu");
    /* the template: 8 top-level popups, nested popups, separators */
    s = w16_menu_item_text(hm, 0u, 0x400u);
    CHECK(s != NULL && strcmp(s, "&File") == 0 && (w16_menu_item_flags(hm, 0u, 0x400u) & 0x10),
          "position 0 is the File popup");
    s = w16_menu_item_text(hm, 7u, 0x400u);
    CHECK(s != NULL && strcmp(s, "&Help") == 0 && w16_menu_item_text(hm, 8u, 0x400u) == NULL,
          "eight top-level items, Help last (MF_END not kept): %s", s ? s : "-");
    s = w16_menu_item_text(hm, 101u, 0u);
    CHECK(s != NULL && strcmp(s, "&Save Game\tCtrl+S") == 0, "command 101 is Save Game");
    s = w16_menu_item_text(hm, 112u, 0u);
    CHECK(s != NULL && strcmp(s, "&Palace") == 0, "command 112 in the nested Options popup");
    s = w16_menu_item_text(hm, 803u, 0u);
    CHECK(s != NULL && strcmp(s, "&About") == 0, "the last item of the last popup");
    /* EnableMenuItem / CheckMenuItem / ModifyMenu */
    CHECK(w16_EnableMenuItem(hm, 101u, 0x0001u) == 0, "Save Game was enabled");
    CHECK(w16_EnableMenuItem(hm, 101u, 0x0000u) == 0x0001, "the previous state MF_GRAYED");
    CHECK(w16_EnableMenuItem(hm, 999u, 0x0001u) == -1, "no item 999: -1");
    CHECK(w16_EnableMenuItem(hm, 1u, 0x0401u) == 0 && (w16_menu_item_flags(hm, 1u, 0x400u) & 1),
          "MF_BYPOSITION grays the Edit popup's item");
    CHECK(w16_CheckMenuItem(hm, 105u, 0x0008u) == 0 && w16_CheckMenuItem(hm, 105u, 0u) == 0x0008,
          "CheckMenuItem returns the previous MF_CHECKED");
    put_str(TEXT_OFF, "Show &Units\tT");
    CHECK(w16_ModifyMenu(hm, 316u, 0u, 316u, BUF(TEXT_OFF)) == 1, "ModifyMenu by command");
    s = w16_menu_item_text(hm, 316u, 0u);
    CHECK(s != NULL && strcmp(s, "Show &Units\tT") == 0, "the new text: %s", s ? s : "-");
    CHECK(w16_ModifyMenu(hm, 999u, 0u, 999u, BUF(TEXT_OFF)) == 0, "ModifyMenu of no item: FALSE");
    /* accelerators: Ctrl+S is WM_COMMAND(101, MAKELONG(0, 1)); not while Save Game is grayed */
    haccl = w16_LoadAccelerators(HINST, VM_PTR(0u, 128u));
    CHECK(haccl != 0u, "LoadAccelerators 128");
    (void)w16_queue_post_input(a, 0x0100u, 0x11u, 0x001D0001u, 0, 0);    /* Ctrl down */
    (void)w16_PeekMessage(BUF(MSG_OFF), 0u, 0u, 0u, 1u);
    mem_wr16(BUF(MSG_OFF), a);
    mem_wr16(BUF(MSG_OFF + 2u), 0x0100u);
    mem_wr16(BUF(MSG_OFF + 4u), 0x53u);                                  /* 'S' */
    mem_wr32(BUF(MSG_OFF + 6u), 0x001F0001u);
    n0 = g_nev;
    CHECK(w16_TranslateAccelerator(a, haccl, BUF(MSG_OFF)) == 1, "Ctrl+S is translated");
    {
        const Ev *e = find_ev(a, 0x0111u, n0);
        int ic = ev_index(a, 0x0116u, n0);
        int ip = ev_index(a, 0x0117u, n0);
        int ix = ev_index(a, 0x0111u, n0);
        CHECK(e != NULL && e->wp == 101u && e->lp == 0x00010000u, "WM_COMMAND(101, 0x10000)");
        CHECK(ic >= 0 && ip > ic && ix > ip && g_ev[ic].wp == hm &&
                  g_ev[ip].wp == (uint16_t)w16_menu_item_id(hm, 0u) && g_ev[ip].lp == 0u,
              "Q5: WM_INITMENU(menu), WM_INITMENUPOPUP(File, MAKELONG(0, 0)), then WM_COMMAND");
    }
    (void)w16_EnableMenuItem(hm, 101u, 0x0001u);
    n0 = g_nev;
    CHECK(w16_TranslateAccelerator(a, haccl, BUF(MSG_OFF)) == 1 && find_ev(a, 0x0111u, n0) == NULL &&
              find_ev(a, 0x0116u, n0) == NULL && find_ev(a, 0x0117u, n0) == NULL,
          "a grayed item: the key is taken, no WM_COMMAND, no WM_INITMENU (Q5)");
    /* DestroyWindow destroys the menu and its popups */
    CHECK(w16_DestroyWindow(a) == 1 && w16_menu_item_text(hm, 0u, 0x400u) == NULL &&
              w16_EnableMenuItem(hm, 101u, 0u) == -1,
          "the menu goes with its window");
}

/* standard scroll bars: the map window's calls (1208:0D89..0DCD, 1208:1138, 1208:219D) */
static void test_scroll_bars(void)
{
    uint16_t a;
    uint16_t b;
    W16Rect r;
    fresh();
    a = create(S_POPUP | 0x00300000u, 0, 0, 400, 300, 0u, 0u);      /* WS_HSCROLL | WS_VSCROLL */
    b = create(S_POPUP, 0, 0, 40, 30, 0u, 0u);
    w16_GetClientRect(a, BUF(RECT_OFF));
    r = rd_rect(BUF(RECT_OFF));
    CHECK(rect_is(&r, 0, 0, 400 - 16, 300 - 16), "the bars take SM_CXVSCROLL - 1 / SM_CYHSCROLL - 1: "
          "%d %d %d %d", r.l, r.t, r.r, r.b);
    w16_GetScrollRange(a, 1, BUF(PT_OFF), BUF(PT_OFF + 2u));
    CHECK(mem_rd16(BUF(PT_OFF)) == 0u && mem_rd16(BUF(PT_OFF + 2u)) == 100u, "default range 0..100");
    w16_SetScrollRange(a, 0, 0, 0xA00, 0);
    w16_SetScrollRange(a, 1, 0, 0x640, 0);
    CHECK(w16_SetScrollPos(a, 0, 0x500, 0) == 0, "SetScrollPos returns the previous position 0");
    CHECK(w16_SetScrollPos(a, 1, 0x320, 0) == 0 && w16_SetScrollPos(a, 1, 0x700, 1) == 0x320,
          "the previous position 0x320");
    CHECK(w16_SetScrollPos(a, 1, -5, 1) == 0x640, "0x700 was clamped to the maximum 0x640");
    CHECK(w16_SetScrollPos(a, 1, 0x40, 1) == 0, "-5 was clamped to the minimum 0");
    w16_SetScrollRange(a, 1, 0, 0x3B, 0);
    CHECK(w16_SetScrollPos(a, 1, 0x10, 0) == 0x3B, "a smaller range moves the position into it");
    w16_GetScrollRange(a, 1, BUF(PT_OFF), BUF(PT_OFF + 2u));
    CHECK(mem_rd16(BUF(PT_OFF)) == 0u && mem_rd16(BUF(PT_OFF + 2u)) == 0x3Bu,
          "GetScrollRange 0..0x3B: %u %u", mem_rd16(BUF(PT_OFF)), mem_rd16(BUF(PT_OFF + 2u)));
    w16_GetScrollRange(a, 0, BUF(PT_OFF), BUF(PT_OFF + 2u));
    CHECK(mem_rd16(BUF(PT_OFF + 2u)) == 0xA00u, "the horizontal range is separate");
    mem_wr16(BUF(PT_OFF), 7u);
    mem_wr16(BUF(PT_OFF + 2u), 7u);
    w16_GetScrollRange(b, 1, BUF(PT_OFF), BUF(PT_OFF + 2u));
    CHECK(mem_rd16(BUF(PT_OFF)) == 0u && mem_rd16(BUF(PT_OFF + 2u)) == 0u,
          "a window without the bar: 0, 0");
    CHECK(w16_SetScrollPos(b, 1, 5, 0) == 0, "SetScrollPos on a window without the bar: 0");
}

/* MoveWindow: WM_GETMINMAXINFO and the tracking limits (WdwMapOpen's MoveWindow 1208:0C58 with
 * the civ.prf map rectangle 2392 x 1600) */
static void test_move_limits(void)
{
    uint16_t a;
    uint16_t b;
    int n0;
    W16Rect r;
    fresh();
    a = create(0x00CF0000u | 0x00300000u, 0, 0, 600, 400, 0u, 0u);    /* the map window's style */
    b = create(S_POPUP | S_CAPTION, 0, 0, 100, 100, 0u, 0u);
    n0 = g_nev;
    CHECK(w16_MoveWindow(a, 168, 0, 2392, 1600, 1) == 1, "MoveWindow");
    CHECK(find_ev(a, 0x0024u, n0) != NULL, "WM_GETMINMAXINFO is sent");
    w16_GetWindowRect(a, BUF(RECT_OFF));
    r = rd_rect(BUF(RECT_OFF));
    CHECK(rect_is(&r, 168, 0, 168 + 640 + 6, 480 + 6),
          "the sizing border limits the size to the screen plus two frames: %d %d %d %d",
          r.l, r.t, r.r, r.b);
    CHECK(w16_MoveWindow(a, 0, 0, 20, 10, 1) == 1, "MoveWindow smaller than the minimum");
    w16_GetWindowRect(a, BUF(RECT_OFF));
    r = rd_rect(BUF(RECT_OFF));
    CHECK(rect_is(&r, 0, 0, 100, 28), "the minimum tracking size 100 x 28: %d %d %d %d",
          r.l, r.t, r.r, r.b);
    n0 = g_nev;
    CHECK(w16_MoveWindow(b, 10, 10, 2000, 2000, 1) == 1, "MoveWindow of a popup");
    w16_GetWindowRect(b, BUF(RECT_OFF));
    r = rd_rect(BUF(RECT_OFF));
    CHECK(find_ev(b, 0x0024u, n0) == NULL && rect_is(&r, 10, 10, 2010, 2010),
          "a popup without a sizing border: no WM_GETMINMAXINFO, no limit: %d %d %d %d",
          r.l, r.t, r.r, r.b);
    CHECK(w16_MoveWindow(b, 300, 1000, 100, 100, 1) == 1, "MoveWindow wholly below the screen");
    w16_GetWindowRect(b, BUF(RECT_OFF));
    r = rd_rect(BUF(RECT_OFF));
    CHECK(rect_is(&r, 300, 380, 400, 480), "F96 for a popup: moved onto the screen: %d %d %d %d",
          r.l, r.t, r.r, r.b);
}

/* F96: WdwStatusOpen's MoveWindow (1218:050A) with the user's civ.prf Status rectangle
 * 0,1239..168,1600, wholly below the screen */
static void test_move_offscreen(void)
{
    uint16_t s;
    W16Rect r;
    fresh();
    s = create(0x80CC0000u, 20, 60, 40, 100, 0u, 0u);   /* the Status window's style (1218:03D1) */
    CHECK(w16_MoveWindow(s, 0, 1239, 168, 361, 1) == 1, "MoveWindow below the screen");
    w16_GetWindowRect(s, BUF(RECT_OFF));
    r = rd_rect(BUF(RECT_OFF));
    CHECK(rect_is(&r, 0, 119, 168, 480), "F96: moved onto the screen keeping its size: %d %d %d %d",
          r.l, r.t, r.r, r.b);
}

/* F103: the start-up window layout.  With the switch w16_fit_layout (civ64's), creating a
 * top-level window of class CIV, WdwSmMap or WdwStatus replaces the three window rectangles of
 * the preferences (DS:17B2) by the default layout unless every one fits the 640x480 screen with
 * its opener's smallest size.  Run last: it defines DGROUP. */
static void wr_prefs(const int16_t *v)
{
    int i;
    for (i = 0; i < 12; i++) {
        mem_wr16(fp_add(VA_g_preferences, 2u * (uint32_t)i), (uint16_t)v[i]);
    }
}

static int prefs_are(const int16_t *v)
{
    int i;
    for (i = 0; i < 12; i++) {
        if ((int16_t)mem_rd16(fp_add(VA_g_preferences, 2u * (uint32_t)i)) != v[i]) {
            return 0;
        }
    }
    return 1;
}

static uint16_t create_layout_wnd(const char *cls, uint32_t style, uint16_t parent)
{
    put_str(CLS_OFF, cls);
    return w16_CreateWindow(BUF(CLS_OFF), BUF(TITLE_OFF), style, 0, 0, 40, 40, parent, 0u, HINST,
                            PARAM);
}

static void test_layout(void)
{
    /* the user's civ.prf (the original under OTVDM, 2560x1600): map, World Map, Status */
    static const int16_t otvdm[12] = {168, 0, 814, 486, 0, 0, 168, 132, 0, 1239, 168, 1600};
    static const int16_t dflt[12] = {165, 0, 640, 480, 0, 0, 166, 127, 0, 126, 166, 458};
    /* the civ.prf civ64 wrote at exit after the user's own arrangement */
    static const int16_t player[12] = {162, 0, 623, 353, 0, 0, 163, 127, 0, 126, 163, 458};
    static const int16_t none[12] = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
    static const int16_t narrow[12] = {165, 0, 640, 480, 0, 0, 166, 127, 0, 126, 139, 458};
    /* PARITY-WM: the OTVDM layout after MODERN-28's follow to 640x480 (it fits the screen), and the default layout
     * with the Status window one row higher than the game's own limit, one column wider than it opens it */
    static const int16_t otvdm_fit[12] = {168, 0, 640, 480, 0, 0, 168, 132, 0, 119, 168, 480};
    static const int16_t high[12] = {165, 0, 640, 480, 0, 0, 166, 127, 0, 126, 166, 459};
    static const int16_t wide[12] = {165, 0, 640, 480, 0, 0, 166, 127, 0, 126, 167, 458};
    /* F362: a Status window of NW-16's width 163 (at the default place, moved, and at the screen's right edge) */
    static const int16_t s163[12] = {165, 0, 640, 480, 0, 0, 166, 127, 0, 126, 163, 458};
    static const int16_t s163r[12] = {165, 0, 640, 480, 0, 0, 166, 127, 300, 100, 463, 400};
    static const int16_t s163r_wide[12] = {165, 0, 640, 480, 0, 0, 166, 127, 300, 100, 466, 400};
    static const int16_t s163edge[12] = {165, 0, 640, 480, 0, 0, 166, 127, 476, 100, 639, 400};
    /* DISPLAY-69 (F359 amended): the map rectangle windowless 1:1 wrote (left 157, its client under the column's
     * right frames), with a 163-wide Status too; the same map one column further right (not the signature), at a
     * top of 10, and one a repair would leave narrower than the opener's smallest width */
    static const int16_t f359[12] = {157, 0, 640, 480, 0, 0, 166, 127, 0, 126, 166, 458};
    static const int16_t f359s[12] = {157, 0, 640, 480, 0, 0, 166, 127, 0, 126, 163, 458};
    static const int16_t f359x[12] = {158, 0, 640, 480, 0, 0, 166, 127, 0, 126, 166, 458};
    static const int16_t f359t[12] = {157, 10, 640, 480, 0, 0, 166, 127, 0, 126, 166, 458};
    static const int16_t f359n[12] = {157, 0, 320, 480, 0, 0, 166, 127, 0, 126, 166, 458};
    uint16_t m;
    uint16_t sm;
    uint16_t st;
    fresh();
    if (!vm_verr((uint16_t)VM_SEL_DGROUP)) {
        CHECK(vm_define_segment((uint16_t)VM_SEL_DGROUP, VM_SEG_DATA, NULL, 0u, VM_DGROUP_SIZE) == 0,
              "DGROUP defined");
    }
    (void)reg_class("CIV", 0u, 4);
    (void)reg_class("WdwSmMap", 0u, 4);
    (void)reg_class("WdwStatus", 0u, 4);
    mem_wr16(fp_add(VA_g_preferences, OF_Preferences_gameOptions), 250u);
    wr_prefs(otvdm);
    w16_fit_layout = 0;
    CHECK(create_layout_wnd("CIV", 0x02FF0000u, 0u) != 0u && prefs_are(otvdm),
          "without the switch (the harness's default): the preferences are not touched");
    w16_fit_layout = 1;                                /* as civ64 sets it */
    m = create_layout_wnd("CIV", 0x02FF0000u, 0u);           /* WdwMapOpen 1208:0B4E */
    CHECK(m != 0u && prefs_are(dflt), "a civ.prf written on a larger screen: the default layout");
    CHECK(mem_rd16(fp_add(VA_g_preferences, OF_Preferences_gameOptions)) == 250u,
          "the options are kept");
    wr_prefs(player);
    CHECK(create_layout_wnd("WdwStatus", 0x80CC0000u, m) != 0u && prefs_are(player),
          "a layout that fits the screen is kept (the player's)");
    wr_prefs(none);
    CHECK(create_layout_wnd("wdwsmmap", 0x80CC0000u, m) != 0u && prefs_are(dflt),
          "no civ.prf (all zero): the default layout; the class name in any case");
    wr_prefs(narrow);
    CHECK(create_layout_wnd("CIV", 0x02FF0000u, 0u) != 0u && prefs_are(dflt),
          "a Status window below WdwStatusOpen's smallest width 0x8C: the default layout");
    wr_prefs(otvdm_fit);
    CHECK(create_layout_wnd("CIV", 0x02FF0000u, 0u) != 0u && prefs_are(dflt),
          "a Status window of other window metrics (168 x 361) on a screen it fits: the default layout");
    wr_prefs(high);
    CHECK(create_layout_wnd("CIV", 0x02FF0000u, 0u) != 0u && prefs_are(dflt),
          "a Status window higher than the game's own limit (0x149 + SM_CYFRAME): the default layout");
    wr_prefs(wide);
    CHECK(create_layout_wnd("WdwStatus", 0x80CC0000u, m) != 0u && prefs_are(dflt),
          "a Status window wider than the game opens it (0xA0 + 2 SM_CXFRAME): the default layout");
    wr_prefs(dflt);
    CHECK(create_layout_wnd("CIV", 0x02FF0000u, 0u) != 0u && prefs_are(dflt), "the default layout itself is kept");
    /* F362 (NW-16 widened): a Status window 163 wide (the old limit's, what a move left in civ.prf) beside a World
     * Map 166 wide takes 166, its left edge kept; not when that leaves the screen, nor beside a World Map of
     * another width (the player's layout above) */
    wr_prefs(s163);
    CHECK(create_layout_wnd("CIV", 0x02FF0000u, 0u) != 0u && prefs_are(dflt),
          "F362: a Status window 163 wide beside a World Map 166 wide: 166");
    wr_prefs(s163r);
    CHECK(create_layout_wnd("WdwStatus", 0x80CC0000u, m) != 0u && prefs_are(s163r_wide),
          "F362: the same at another place: 166, the left edge kept");
    wr_prefs(s163edge);
    CHECK(create_layout_wnd("CIV", 0x02FF0000u, 0u) != 0u && prefs_are(s163edge),
          "F362: 166 would leave the screen: 163 kept");
    /* DISPLAY-69 (F359 amended): windowless 1:1's map rectangle (left 157) takes the column's right frame (165),
     * also after F362 widened Status; nothing else is repaired */
    wr_prefs(f359);
    CHECK(create_layout_wnd("CIV", 0x02FF0000u, 0u) != 0u && prefs_are(dflt),
          "DISPLAY-69: the map at 157 (its client under the column): 165, right and bottom kept");
    wr_prefs(f359s);
    CHECK(create_layout_wnd("WdwStatus", 0x80CC0000u, m) != 0u && prefs_are(dflt),
          "DISPLAY-69: the map at 157 beside a 163-wide Status: Status 166 (F362), the map 165");
    wr_prefs(f359x);
    CHECK(create_layout_wnd("CIV", 0x02FF0000u, 0u) != 0u && prefs_are(f359x),
          "DISPLAY-69: a map at 158 (not F359's rectangle): kept");
    wr_prefs(f359t);
    CHECK(create_layout_wnd("CIV", 0x02FF0000u, 0u) != 0u && prefs_are(f359t),
          "DISPLAY-69: a map at 157 below the top: kept");
    wr_prefs(f359n);
    CHECK(create_layout_wnd("CIV", 0x02FF0000u, 0u) != 0u && prefs_are(f359n),
          "DISPLAY-69: a map at 157 the repair would leave narrower than 0xA0: kept");
    wr_prefs(otvdm);
    CHECK(create_layout_wnd("TestWnd", 0x80CC0000u, m) != 0u && prefs_are(otvdm),
          "another class: the preferences are not read");
    CHECK(create_layout_wnd("CIV", 0x40000000u, m) != 0u && prefs_are(otvdm),
          "a child window of class CIV: the preferences are not read");
    /* SavePreferences's _lwrite (1008:0D36): the rectangles written are the windows' own, here
     * the map sized to the screen's edge without a move, which the game does not record */
    fresh();
    (void)reg_class("CIV", 0u, 4);
    (void)reg_class("WdwSmMap", 0u, 4);
    (void)reg_class("WdwStatus", 0u, 4);
    wr_prefs(player);
    m = create_layout_wnd("CIV", 0x02FF0000u, 0u);
    sm = create_layout_wnd("WdwSmMap", 0x80CC0000u, m);
    st = create_layout_wnd("WdwStatus", 0x80CC0000u, m);
    CHECK(m != 0u && sm != 0u && st != 0u && prefs_are(player), "the player's layout is kept");
    (void)w16_MoveWindow(m, 165, 0, 475, 480, 1);
    (void)w16_MoveWindow(sm, 0, 0, 166, 127, 1);
    (void)w16_MoveWindow(st, 0, 126, 166, 332, 1);
    w16_layout_on_write(VA_g_preferences, 0x19u);
    w16_layout_on_write(fp_add(VA_g_preferences, 2u), 0x1Au);
    CHECK(prefs_are(player), "another count or buffer: the preferences are not changed");
    w16_layout_on_write(VA_g_preferences, 0x1Au);
    CHECK(prefs_are(dflt), "the 26 bytes of the preferences: the windows' own rectangles");
    w16_fit_layout = 0;
    wr_prefs(player);
    w16_layout_on_write(VA_g_preferences, 0x1Au);
    CHECK(prefs_are(player), "without the switch: the game's rectangles are written");
}

/* F105: civ64's game screen (DESIGN.md 12.4).  The first top-level window of class CIV
 * (WdwMapOpen) asks host_game_screen once per run (the headless host: hh_game_w x hh_game_h) and
 * the screen takes that size; the desktop window, the metrics and the uncovered desktop follow;
 * under w16_fit_layout a layout written on another screen size follows the new one */
static int g_saved_w;
static int g_saved_h;

static void saved_hook(int w, int h)
{
    g_saved_w = w;
    g_saved_h = h;
}

static void layout_setup(void)
{
    fresh();
    if (!vm_verr((uint16_t)VM_SEL_DGROUP)) {
        CHECK(vm_define_segment((uint16_t)VM_SEL_DGROUP, VM_SEG_DATA, NULL, 0u, VM_DGROUP_SIZE) == 0,
              "DGROUP defined");
    }
    (void)reg_class("CIV", 0u, 4);
    (void)reg_class("WdwSmMap", 0u, 4);
    (void)reg_class("WdwStatus", 0u, 4);
}

static void test_game_screen(void)
{
    /* the map's right and bottom edges, the World Map at the top right, Status at the bottom left */
    static const int16_t moved[12] = {200, 0, 640, 480, 474, 0, 640, 127, 0, 353, 166, 480};
    static const int16_t moved960[12] = {200, 0, 960, 540, 794, 0, 960, 127, 0, 413, 166, 540};
    static const int16_t dflt960[12] = {165, 0, 960, 540, 0, 0, 166, 127, 0, 126, 166, 458};
    static const int16_t dflt1200[12] = {165, 0, 1200, 700, 0, 0, 166, 127, 0, 126, 166, 458};
    static const int16_t dflt847[12] = {165, 0, 847, 497, 0, 0, 166, 127, 0, 126, 166, 458};
    static const int16_t dflt2543[12] = {165, 0, 2543, 1492, 0, 0, 166, 127, 0, 126, 166, 458};
    static const int16_t dflt640[12] = {165, 0, 640, 480, 0, 0, 166, 127, 0, 126, 166, 458};
    static const int16_t none[12] = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
    uint8_t desk;
    uint16_t m;
    W16Rect r;
    layout_setup();
    desk = screen_at(639, 479);
    w16_fit_layout = 1;
    w16_layout_screen_w = 0;
    w16_layout_screen_h = 0;
    hh_game_w = 960;
    hh_game_h = 540;
    wr_prefs(moved);
    CHECK(create_layout_wnd("TestWnd", 0x80CC0000u, 0u) != 0u && W16_SCREEN_W == 640 &&
              W16_SCREEN_H == 480 && prefs_are(moved),
          "another class: the screen stays 640x480 and the preferences are not read");
    m = create_layout_wnd("civ", 0x02FF0000u, 0u);
    CHECK(m != 0u && W16_SCREEN_W == 960 && W16_SCREEN_H == 540,
          "the first CIV window (any case): the screen takes the host's 960x540 (%dx%d)",
          W16_SCREEN_W, W16_SCREEN_H);
    CHECK(w16_GetSystemMetrics(SM_CXSCREEN) == 960 && w16_GetSystemMetrics(SM_CYSCREEN) == 540 &&
              w16_GetSystemMetrics(16) == 960 && w16_GetSystemMetrics(17) == 520,
          "SM_CXSCREEN, SM_CYSCREEN, SM_CXFULLSCREEN, SM_CYFULLSCREEN follow the screen");
    w16_GetWindowRect(w16_GetDesktopWindow(), BUF(RECT_OFF));
    r = rd_rect(BUF(RECT_OFF));
    CHECK(rect_is(&r, 0, 0, 960, 540), "the desktop window is the screen");
    CHECK(screen_at(959, 539) == desk && screen_at(700, 10) == desk && screen_at(639, 479) == desk,
          "the new area is uncovered desktop, the old rows kept");
    CHECK(prefs_are(moved960),
          "a layout written at 640x480 follows 960x540: map edges, World Map and Status moved");
    hh_game_w = 1200;
    hh_game_h = 700;
    wr_prefs(none);
    CHECK(create_layout_wnd("CIV", 0x02FF0000u, 0u) != 0u && W16_SCREEN_W == 960 &&
              prefs_are(dflt960),
          "a second CIV window: no second switch; no civ.prf: the default layout of 960x540");
    g_saved_w = 0;
    g_saved_h = 0;
    w16_layout_saved = saved_hook;
    w16_layout_on_write(VA_g_preferences, 0x1Au);
    CHECK(g_saved_w == 960 && g_saved_h == 540 && w16_layout_screen_w == 960 &&
              w16_layout_screen_h == 540,
          "civ.prf written: its screen 960x540 is recorded and reported");
    w16_layout_saved = NULL;
    /* the next run: a 1200x700 screen; the layout written on 960x540 follows */
    layout_setup();
    CHECK(W16_SCREEN_W == 640 && W16_SCREEN_H == 480 && w16_GetSystemMetrics(SM_CXSCREEN) == 640,
          "a reset returns to 640x480");
    wr_prefs(dflt960);
    CHECK(create_layout_wnd("CIV", 0x02FF0000u, 0u) != 0u && W16_SCREEN_W == 1200 &&
              W16_SCREEN_H == 700 && prefs_are(dflt1200),
          "a default layout written on 960x540 follows a 1200x700 screen");
    /* MODERN-28 (X2): no layout_screen remembered beside a civ.prf civ64 wrote on 847x497 (integer scale, the window
     * maximized at 2560 x 1600 with the native bars): its extent stands for that screen, so a 1:1 start on 2543x1492
     * follows (it kept the 847x497 frame); a layout inside 640x480 without the key is unchanged (above: moved960) */
    layout_setup();
    w16_layout_screen_w = 0;
    w16_layout_screen_h = 0;
    hh_game_w = 2543;
    hh_game_h = 1492;
    wr_prefs(dflt847);
    CHECK(create_layout_wnd("CIV", 0x02FF0000u, 0u) != 0u && W16_SCREEN_W == 2543 && W16_SCREEN_H == 1492 &&
              prefs_are(dflt2543),
          "MODERN-28: no layout_screen, a layout written on 847x497: its extent follows 2543x1492");
    layout_setup();
    w16_layout_screen_w = 0;
    w16_layout_screen_h = 0;
    hh_game_w = 640;
    hh_game_h = 480;
    wr_prefs(dflt847);
    CHECK(create_layout_wnd("CIV", 0x02FF0000u, 0u) != 0u && W16_SCREEN_W == 640 && prefs_are(dflt640),
          "MODERN-28: no layout_screen, a layout written on 847x497 on a 640x480 screen: the map ends on its edges");
    /* the limits */
    layout_setup();
    hh_game_w = 5000;
    hh_game_h = 5000;
    (void)create_layout_wnd("CIV", 0x02FF0000u, 0u);
    CHECK(W16_SCREEN_W == W16_SCREEN_MAX_W && W16_SCREEN_H == W16_SCREEN_MAX_H &&
              screen_at(2725, 1599) == desk,
          "a size above the largest: 2726x1600 (%dx%d)", W16_SCREEN_W, W16_SCREEN_H);
    layout_setup();
    hh_game_w = 0;
    hh_game_h = 0;
    w16_layout_screen_w = 0;
    w16_layout_screen_h = 0;
    wr_prefs(moved);
    (void)create_layout_wnd("CIV", 0x02FF0000u, 0u);
    CHECK(W16_SCREEN_W == 640 && W16_SCREEN_H == 480 && prefs_are(moved),
          "no game screen from the host (the harness's default): 640x480, the layout kept");
    layout_setup();
    w16_fit_layout = 0;
    hh_game_w = 960;
    hh_game_h = 540;
    wr_prefs(moved);
    (void)create_layout_wnd("CIV", 0x02FF0000u, 0u);
    CHECK(W16_SCREEN_W == 960 && prefs_are(moved),
          "without w16_fit_layout: the screen switches, the preferences are not touched");
    hh_game_w = 0;
    hh_game_h = 0;
    w16_layout_screen_w = 0;
    w16_layout_screen_h = 0;
    fresh();
}

static void pump(void);

/* F110: from the game's map window on, the screen follows the host (hh_game_w x hh_game_h, as a
 * player sizes the window) at PeekMessage calls without a message range outside the system modal
 * loops; the map window's edges on the screen's edges follow, other windows stay inside, a
 * maximized window is maximized again, what the screen gains is repainted */
/* DISPLAY-69 (F): a window whose WM_SIZE sets its vertical range (the game's map) through a follow to a screen that
 * makes its client almost 1600 high (1:1's) and back: its position, clamped by the large window's range, is given
 * back by the follow back, and the bar's thumb is drawn there; a program's SetScrollPos in between wins */
static void test_follow_scroll(void)
{
    static const int16_t none[12] = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
    W16ScrollParts sp;
    uint16_t m;
    int k;
    layout_setup();
    w16_fit_layout = 1;
    w16_layout_screen_w = 0;
    w16_layout_screen_h = 0;
    hh_game_view = 0;
    hh_game_w = 960;
    hh_game_h = 540;
    wr_prefs(none);
    m = create_layout_wnd("CIV", 0x02FF0000u, 0u);
    (void)w16_MoveWindow(m, 165, 0, 960 - 165, 540, 1);
    (void)w16_ShowWindow(m, 1);
    pump();
    g_size_range = m;
    (void)w16_MoveWindow(m, 165, 0, 960 - 165, 540, 1);
    (void)w16_MoveWindow(m, 165, 0, 960 - 165, 540 - 1, 1);   /* a WM_SIZE: the game's range */
    (void)w16_MoveWindow(m, 165, 0, 960 - 165, 540, 1);
    pump();
    (void)w16_SetScrollPos(m, 1, 600, 1);
    CHECK(w16_wnd_scroll_bar(m, 1, &sp) == 1 && sp.pos == 600 && sp.max > 600,
          "follow scroll: the map's vertical position 600 of %d", sp.max);
    for (k = 0; k < 2; k++) {
        hh_game_w = 2560;
        hh_game_h = 1600;
        pump();
        CHECK(W16_SCREEN_W == 2560 && w16_wnd_scroll_bar(m, 1, &sp) == 1 && sp.max < 600 && sp.pos == sp.max,
              "follow scroll %d: the large screen's range clamps the position (%d of %d)", k, sp.pos, sp.max);
        if (k == 1) {
            (void)w16_SetScrollPos(m, 1, 0, 1);  /* the program's own position while large */
        }
        hh_game_w = 960;
        hh_game_h = 540;
        pump();
        CHECK(W16_SCREEN_W == 960 && w16_wnd_scroll_bar(m, 1, &sp) == 1 && sp.pos == (k == 0 ? 600 : 0) &&
                  sp.thumb.t - sp.track.t ==
                      (int)(((int32_t)(sp.track.b - sp.track.t) - (sp.thumb.b - sp.thumb.t)) * sp.pos / sp.max),
              "follow scroll %d: back, the position %s (%d of %d), its thumb drawn there (%d in the track)", k,
              k == 0 ? "given back" : "the program's", sp.pos, sp.max, sp.thumb.t - sp.track.t);
        if (k == 0) {
            (void)w16_SetScrollPos(m, 1, 600, 1);
        }
    }
    g_size_range = 0u;
    hh_game_w = 0;
    hh_game_h = 0;
    w16_fit_layout = 0;
    fresh();
}

static void test_screen_follow(void)
{
    static const int16_t none[12] = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
    uint16_t m;
    uint16_t sm;
    uint16_t st;
    uint16_t p;
    uint16_t q;
    uint16_t x;
    uint16_t z;
    int fx;
    uint8_t desk;
    W16Rect r;
    layout_setup();
    desk = screen_at(0, 0);
    w16_fit_layout = 1;
    w16_layout_screen_w = 0;
    w16_layout_screen_h = 0;
    hh_game_view = 0;
    hh_game_w = 960;
    hh_game_h = 540;
    wr_prefs(none);
    w16_screen_follow();
    pump();
    CHECK(W16_SCREEN_W == 640 && W16_SCREEN_H == 480, "before the game's map window: no follow");
    m = create_layout_wnd("CIV", 0x02FF0000u, 0u);
    sm = create_layout_wnd("WdwSmMap", 0x80CC0000u, m);
    st = create_layout_wnd("WdwStatus", 0x80CC0000u, m);
    (void)w16_MoveWindow(m, 165, 0, 960 - 165, 540, 1);
    (void)w16_MoveWindow(sm, 0, 0, 166, 127, 1);
    (void)w16_MoveWindow(st, 0, 126, 166, 332, 1);
    (void)w16_ShowWindow(m, 1);
    (void)w16_ShowWindow(sm, 1);
    (void)w16_ShowWindow(st, 1);
    p = create(S_POPUP | S_CAPTION | S_VISIBLE, 700, 300, 200, 200, 0u, 0u);
    q = create(S_POPUP | S_CAPTION | S_VISIBLE, 850, 100, 200, 100, 0u, 0u);
    x = create(S_CAPTION | S_THICKFRAME | 0x00010000u | S_VISIBLE, 10, 10, 300, 200, 0u, 0u);
    (void)w16_ShowWindow(x, 3);               /* SW_SHOWMAXIMIZED */
    pump();
    CHECK(W16_SCREEN_W == 960 && W16_SCREEN_H == 540 && m != 0u && sm != 0u && st != 0u &&
              p != 0u && q != 0u && x != 0u,
          "the game began at 960x540");
    fx = w16_GetSystemMetrics(SM_CXFRAME);
    hh_game_w = 1280;
    hh_game_h = 720;
    pump();
    CHECK(W16_SCREEN_W == 1280 && W16_SCREEN_H == 720 && w16_GetSystemMetrics(SM_CXSCREEN) == 1280,
          "the host grew: the screen follows at the next PeekMessage (%dx%d)", W16_SCREEN_W,
          W16_SCREEN_H);
    w16_GetWindowRect(m, BUF(RECT_OFF));
    r = rd_rect(BUF(RECT_OFF));
    CHECK(rect_is(&r, 165, 0, 1280, 720), "the map window's edges follow (%d,%d..%d,%d)", r.l, r.t,
          r.r, r.b);
    w16_GetWindowRect(sm, BUF(RECT_OFF));
    r = rd_rect(BUF(RECT_OFF));
    CHECK(rect_is(&r, 0, 0, 166, 127), "the World Map stays");
    w16_GetWindowRect(st, BUF(RECT_OFF));
    r = rd_rect(BUF(RECT_OFF));
    CHECK(rect_is(&r, 0, 126, 166, 458), "the Status window stays");
    w16_GetWindowRect(p, BUF(RECT_OFF));
    r = rd_rect(BUF(RECT_OFF));
    CHECK(rect_is(&r, 700, 300, 900, 500), "a window inside stays");
    w16_GetWindowRect(q, BUF(RECT_OFF));
    r = rd_rect(BUF(RECT_OFF));
    CHECK(rect_is(&r, 850, 100, 1050, 200), "a window across the old edge stays");
    w16_GetWindowRect(x, BUF(RECT_OFF));
    r = rd_rect(BUF(RECT_OFF));
    CHECK(rect_is(&r, -fx, -w16_GetSystemMetrics(SM_CYFRAME), 1280 + fx, 720 + w16_GetSystemMetrics(SM_CYFRAME)),
          "a maximized window is maximized on the new screen (%d,%d..%d,%d)", r.l, r.t, r.r, r.b);
    (void)w16_ShowWindow(x, 1);               /* restored, out of the way */
    (void)w16_DestroyWindow(x);
    pump();
    hh_game_w = 800;
    hh_game_h = 600;
    pump();
    w16_GetWindowRect(m, BUF(RECT_OFF));
    r = rd_rect(BUF(RECT_OFF));
    CHECK(W16_SCREEN_W == 800 && W16_SCREEN_H == 600 && rect_is(&r, 165, 0, 800, 600),
          "the host shrank: 800x600, the map window's edges follow (%d,%d..%d,%d)", r.l, r.t, r.r,
          r.b);
    w16_GetWindowRect(p, BUF(RECT_OFF));
    r = rd_rect(BUF(RECT_OFF));
    CHECK(rect_is(&r, 600, 300, 800, 500), "a window inside the old screen is moved inside (%d..%d)",
          r.l, r.r);
    w16_GetWindowRect(q, BUF(RECT_OFF));
    r = rd_rect(BUF(RECT_OFF));
    CHECK(rect_is(&r, 600, 100, 800, 200), "likewise the one that now lay inside");
    /* not at a ranged PeekMessage (the game's key and mouse pumps), nor in a system modal loop */
    hh_game_w = 1000;
    (void)w16_PeekMessage(BUF(MSG_OFF), 0u, 0x0100u, 0x0109u, 0u);
    CHECK(W16_SCREEN_W == 800, "a ranged PeekMessage: no follow");
    CHECK(w16_sys_loop_begin() == 1, "a system modal loop begins");
    pump();
    CHECK(W16_SCREEN_W == 800, "in a system modal loop: no follow");
    w16_sys_loop_end();
    pump();
    CHECK(W16_SCREEN_W == 1000 && W16_SCREEN_H == 600, "after it: 1000x600");
    /* what the screen gains is repainted: a caption cut at 950 comes back at 1200 */
    z = create(S_POPUP | S_CAPTION | S_VISIBLE, 900, 10, 200, 50, 0u, 0u);
    pump();
    CHECK(z != 0u && screen_at(990, 12) != desk, "a window across the edge, its caption drawn");
    hh_game_w = 950;
    pump();
    CHECK(W16_SCREEN_W == 950, "950 wide");
    hh_game_w = 1200;
    pump();
    w16_GetWindowRect(z, BUF(RECT_OFF));
    r = rd_rect(BUF(RECT_OFF));
    CHECK(W16_SCREEN_W == 1200 && rect_is(&r, 900, 10, 1100, 60) && screen_at(1050, 12) != desk,
          "1200 wide: the window's part beyond 950 is repainted");
    hh_game_w = 0;
    hh_game_h = 0;
    w16_fit_layout = 0;
    fresh();
    CHECK(W16_SCREEN_W == 640, "a reset: 640x480, no follow until the next game's map window");
}

/* F107: civ64's black desktop (w16_desktop_rgb, set before w16_reset): the screen starts black, an
 * uncovered desktop and a new game screen area are black; the recorded grey otherwise (F24) */
static void test_black_desktop(void)
{
    uint8_t black = 0u;
    uint8_t grey = 0u;
    uint16_t a;
    fresh();
    grey = screen_at(0, 0);
    CHECK(grey == w16_color_phys(NULL, 0xC0C0C0u), "the default desktop: (192,192,192)");
    w16_desktop_rgb = 0x000000u;
    fresh();
    black = w16_color_phys(NULL, 0x000000u);
    CHECK(screen_at(0, 0) == black && screen_at(639, 479) == black, "civ64's desktop starts black");
    a = create(S_CAPTION | S_VISIBLE, 20, 30, 200, 100, 0u, 0u);
    pump();
    CHECK(screen_at(100, 80) != black || screen_at(25, 35) != black, "a window covers the desktop");
    (void)w16_DestroyWindow(a);
    pump();
    CHECK(screen_at(100, 80) == black && screen_at(25, 35) == black && screen_at(219, 129) == black,
          "the uncovered desktop is black");
    hh_game_w = 800;
    hh_game_h = 600;
    put_str(CLS_OFF, "CIV");
    (void)reg_class("CIV", 0u, 4);
    (void)create_layout_wnd("CIV", 0x02FF0000u, 0u);
    CHECK(W16_SCREEN_W == 800 && screen_at(799, 599) == black && screen_at(700, 100) == black,
          "the game screen's new area is black");
    hh_game_w = 0;
    hh_game_h = 0;
    w16_desktop_rgb = 0xC0C0C0u;
    fresh();
    CHECK(screen_at(0, 0) == grey, "back to the recorded grey");
}

/* F104: the About box's template (DIALOG 129 of civ.exe: CIVDIALOG, 305 x 120 dialog units, no
 * controls) gives a 610 x 240 client at base units 8 x 16; with the switch w16_fit_layout (civ64's)
 * it is read as 303 x 119, so that GR_DialogOpen's conversion leaves a 299 x 115 client */
static void test_about_template(void)
{
    uint16_t h;
    W16Rect r;
    fresh();
    (void)reg_class("CIVDIALOG", 0u, 0x1E);
    w16_fit_layout = 0;
    h = w16_CreateDialog(HINST, (vptr_t)129u, 0u, DLG_CODE);
    w16_GetClientRect(h, BUF(RECT_OFF));
    r = rd_rect(BUF(RECT_OFF));
    CHECK(h != 0u && rect_is(&r, 0, 0, 610, 240), "DIALOG 129 without the switch: client %d x %d",
          r.r, r.b);
    (void)w16_DestroyWindow(h);
    w16_fit_layout = 1;
    h = w16_CreateDialog(HINST, (vptr_t)129u, 0u, DLG_CODE);
    w16_GetClientRect(h, BUF(RECT_OFF));
    r = rd_rect(BUF(RECT_OFF));
    CHECK(h != 0u && rect_is(&r, 0, 0, 606, 238), "DIALOG 129 with the switch (F104): client %d x %d",
          r.r, r.b);
    (void)w16_DestroyWindow(h);
    w16_fit_layout = 0;
}

/* extension D5K2 (the user's direction of 2026-10-16 11:12): a dialog keeps the focus when its focused control is
 * disabled (user_wnd.c w16_EnableWindow, user_dlg.c w16_dlg_focus_successor); DIALOG 144 is the setup dialog of the
 * report (OK 101 and Go Back 102: BS_PUSHBUTTON, WS_TABSTOP; 103 and 104 RandomUser, no tab stop), DIALOG 145 has a
 * BS_DEFPUSHBUTTON OK 101 and a Help 102 */
#define D5K2_DM_GETDEFID 0x0400u
#define D5K2_DM_SETDEFID 0x0401u
static void test_d5k2_focus(void)
{
    uint16_t dlg;
    uint16_t ok;
    uint16_t back;
    uint16_t ru;
    uint16_t a;
    uint16_t ch;
    const Ev *e;
    fresh();
    g_defdlg = 1;
    (void)reg_class("CIVDIALOG", 0u, 0x1E);
    (void)reg_class("RandomUser", 0u, 0);
    dlg = w16_CreateDialog(HINST, (vptr_t)144u, 0u, DLG_CODE);
    ok = w16_GetDlgItem(dlg, 101);
    back = w16_GetDlgItem(dlg, 102);
    ru = w16_GetDlgItem(dlg, 103);
    (void)w16_ShowWindow(dlg, 1);
    CHECK(dlg != 0u && ok != 0u && back != 0u && ru != 0u && w16_wnd_focus() == ok &&
              w16_SendMessage(dlg, D5K2_DM_GETDEFID, 0u, 0) == 0,
          "D5K2: DIALOG 144 shown, the focus on OK (its first tab stop), no default button (%04X %04X)", dlg,
          w16_wnd_focus());
    /* the report: Go Back has the focus (a click) and is disabled (1220:07FC) */
    (void)w16_SetFocus(back);
    (void)w16_EnableWindow(back, 0);
    CHECK(w16_wnd_focus() == ok && !w16_IsWindowEnabled(back),
          "D5K2: disabling the focused Go Back gives the focus to OK, the first usable tab stop (focus %04X)",
          w16_wnd_focus());
    (void)w16_EnableWindow(back, 1);
    CHECK(w16_wnd_focus() == ok, "D5K2: enabling Go Back again leaves the focus on OK");
    (void)w16_EnableWindow(back, 0);
    CHECK(w16_wnd_focus() == ok, "D5K2: disabling a control without the focus leaves it on OK");
    (void)w16_EnableWindow(back, 1);
    /* a default push button set by DM_SETDEFID: RandomUser 103 (usable, no tab stop) */
    (void)w16_SendMessage(dlg, D5K2_DM_SETDEFID, 103u, 0);
    (void)w16_SetFocus(back);
    (void)w16_EnableWindow(back, 0);
    CHECK(w16_wnd_focus() == ru, "D5K2: with a default button (DM_SETDEFID 103) it takes the focus, not the "
          "first tab stop (focus %04X)", w16_wnd_focus());
    (void)w16_EnableWindow(back, 1);
    /* the default button is the disabled control itself: the first usable tab stop */
    (void)w16_SendMessage(dlg, D5K2_DM_SETDEFID, 102u, 0);
    (void)w16_SetFocus(back);
    (void)w16_EnableWindow(back, 0);
    CHECK(w16_wnd_focus() == ok, "D5K2: the disabled default button itself: the first usable tab stop (focus "
          "%04X)", w16_wnd_focus());
    (void)w16_EnableWindow(back, 1);
    /* a disabled default button: the first usable tab stop */
    (void)w16_SendMessage(dlg, D5K2_DM_SETDEFID, 103u, 0);
    (void)w16_EnableWindow(ru, 0);
    (void)w16_SetFocus(back);
    (void)w16_EnableWindow(back, 0);
    CHECK(w16_wnd_focus() == ok, "D5K2: a disabled default button is passed over: the first usable tab stop "
          "(focus %04X)", w16_wnd_focus());
    /* no usable tab stop and no usable default button: the dialog itself */
    (void)w16_EnableWindow(ok, 0);
    CHECK(w16_wnd_focus() == dlg, "D5K2: OK disabled with Go Back disabled too: the dialog itself (focus %04X)",
          w16_wnd_focus());
    (void)w16_EnableWindow(ok, 1);
    (void)w16_EnableWindow(back, 1);
    (void)w16_EnableWindow(ru, 1);
    /* a disabled dialog keeps Windows 3.1's rule */
    (void)w16_SetFocus(back);
    (void)w16_EnableWindow(dlg, 0);
    (void)w16_EnableWindow(back, 0);
    CHECK(w16_wnd_focus() == 0u, "D5K2: inside a disabled dialog no focus, as Windows 3.1 (focus %04X)",
          w16_wnd_focus());
    (void)w16_EnableWindow(dlg, 1);
    (void)w16_DestroyWindow(dlg);
    /* DIALOG 145: the template's BS_DEFPUSHBUTTON OK takes the focus from Help */
    dlg = w16_CreateDialog(HINST, (vptr_t)145u, 0u, DLG_CODE);
    ok = w16_GetDlgItem(dlg, 101);
    back = w16_GetDlgItem(dlg, 102);
    (void)w16_ShowWindow(dlg, 1);
    (void)w16_SetFocus(back);
    (void)w16_EnableWindow(back, 0);
    CHECK(dlg != 0u && w16_SendMessage(dlg, D5K2_DM_GETDEFID, 0u, 0) == (int32_t)(((uint32_t)0x534Bu << 16) | 101u) &&
              w16_wnd_focus() == ok,
          "D5K2: DIALOG 145's default button OK takes the focus from the disabled Help (focus %04X)",
          w16_wnd_focus());
    (void)w16_DestroyWindow(dlg);
    /* no dialog: a focused child, a focused top-level window (Windows 3.1's rule, WM_KILLFOCUS(0)) */
    a = create(S_CAPTION | S_VISIBLE, 20, 30, 200, 100, 0u, 0u);
    ch = create(S_CHILD | S_VISIBLE, 10, 10, 50, 30, a, 7u);
    (void)w16_SetFocus(ch);
    g_nev = 0;
    (void)w16_EnableWindow(ch, 0);
    e = find_ev(ch, M_KILLFOCUS, 0);
    CHECK(w16_wnd_focus() == 0u && e != NULL && e->wp == 0u,
          "D5K2: a disabled focused child of a window that is no dialog: no focus, WM_KILLFOCUS(0)");
    (void)w16_SetFocus(a);
    (void)w16_EnableWindow(a, 0);
    CHECK(w16_wnd_focus() == 0u, "D5K2: a disabled focused top-level window: no focus");
    (void)w16_EnableWindow(a, 1);
    (void)w16_DestroyWindow(a);
    g_defdlg = 0;
}

/* ---- standard controls (phase 3b): BS_OWNERDRAW, EDIT, STATIC -------------------------------------- */

static uint16_t create_ctl(const char *cls, const char *text, uint32_t style, int x, int y, int w,
                           int h, uint16_t parent, uint16_t id)
{
    put_str(CLS_OFF, cls);
    put_str(TEXT_OFF, text);
    return w16_CreateWindow(BUF(CLS_OFF), BUF(TEXT_OFF), style, (int16_t)x, (int16_t)y, (int16_t)w,
                            (int16_t)h, parent, id, HINST, 0u);
}

/* index of the first event of `hwnd` with message `msg` from `from` on, else -1 */
static int ev_index(uint16_t hwnd, uint16_t msg, int from)
{
    int i;
    for (i = from; i < g_nev; i++) {
        if (g_ev[i].hwnd == hwnd && g_ev[i].msg == msg) {
            return i;
        }
    }
    return -1;
}

static int edit_text_is(uint16_t ed, const char *want)
{
    char got[40];
    int16_t n = w16_GetWindowText(ed, BUF(0x1C0u), 40);
    mem_read_bytes(BUF(0x1C0u), got, 40u);
    got[39] = '\0';
    return n == (int16_t)strlen(want) && strcmp(got, want) == 0;
}

static void type_char(uint16_t ed, char c)
{
    (void)w16_SendMessage(ed, 0x0102u, (uint16_t)(uint8_t)c, 1);
}

static void test_controls(void)
{
    uint16_t p;
    uint16_t ob;
    uint16_t ed;
    uint16_t st;
    int ic;
    int id;
    int i;
    int maxtext;
    fresh();
    p = create(S_CAPTION, 20, 30, 300, 200, 0u, 0u);
    (void)w16_ShowWindow(p, 1);
    /* BS_OWNERDRAW: WM_CTLCOLOR(CTLCOLOR_BTN) first, then WM_DRAWITEM (FIDELITY F35) */
    ob = create_ctl("BUTTON", "", 0x5000000Bu, 10, 10, 35, 19, p, 0x96u);
    CHECK(ob != 0u, "an owner-draw button is created");
    g_nev = 0;
    g_ctl_bk = 0x00C0C0C0u;
    w16_InvalidateRect(ob, 0u, 1);
    w16_UpdateWindow(ob);
    ic = ev_index(p, 0x0019u, 0);
    id = ev_index(p, 0x002Bu, 0);
    CHECK(ic >= 0 && id > ic && g_ev[ic].lp == (((uint32_t)3u << 16) | ob),
          "owner draw: WM_CTLCOLOR(hdc, MAKELONG(button, CTLCOLOR_BTN)) to the parent before "
          "WM_DRAWITEM (%d %d)", ic, id);
    CHECK(id >= 0 && g_ev[id].wp == 0u && g_dis[0] == 4u && g_dis[2] == 0x96u && g_dis[6] == 1u &&
              g_dis[8] == 0u && (g_dis[10] | (g_dis[11] << 8)) == ob && g_dis[18] == 35u &&
              g_dis[20] == 19u,
          "WM_DRAWITEM(0, DRAWITEMSTRUCT): ODT_BUTTON, id, ODA_DRAWENTIRE, state 0, the "
          "button, rcItem 0,0,35,19");
    CHECK(g_dis_bk == 0x00C0C0C0u, "the DC keeps the background colour the parent set (%06X)",
          (unsigned)g_dis_bk);
    g_ctl_bk = 0u;
    /* EDIT: notifications, typing, selection, limit */
    ed = create_ctl("EDIT", "Caesar", 0x50810000u, 10, 40, 120, 16, p, 450u);
    CHECK(ed != 0u && w16_SendMessage(ed, 0x0087u, 0u, 0) == 0x89 && edit_text_is(ed, "Caesar"),
          "EDIT: created with its text; WM_GETDLGCODE 0x89");
    g_nev = 0;
    (void)w16_SetFocus(ed);
    i = ev_index(p, 0x0111u, 0);
    CHECK(i >= 0 && g_ev[i].wp == 450u && g_ev[i].lp == (((uint32_t)0x100u << 16) | ed),
          "EN_SETFOCUS to the parent");
    (void)w16_SendMessage(ed, 0x0401u, 0u, (int32_t)0xFFFF0000u);   /* EM_SETSEL(0, -1) */
    CHECK(w16_SendMessage(ed, 0x0400u, 0u, 0) == (int32_t)0x00060000, "EM_SETSEL(0, -1) selects all");
    g_nev = 0;
    type_char(ed, 'A');
    i = ev_index(p, 0x0111u, 0);
    CHECK(edit_text_is(ed, "A") && i >= 0 && (g_ev[i].lp >> 16) == 0x400u &&
              ev_index(p, 0x0111u, i + 1) > i && (g_ev[ev_index(p, 0x0111u, i + 1)].lp >> 16) == 0x300u,
          "typing replaces the selection; EN_UPDATE then EN_CHANGE");
    type_char(ed, 'b');
    type_char(ed, '\b');
    type_char(ed, 0x07);
    CHECK(edit_text_is(ed, "A") && w16_SendMessage(ed, 0x0400u, 0u, 0) == 0x00010001,
          "Backspace deletes before the caret; other control characters are ignored");
    (void)w16_SendMessage(ed, 0x0415u, 3u, 0);                      /* EM_LIMITTEXT(3) */
    g_nev = 0;
    type_char(ed, 'c');
    type_char(ed, 'd');
    type_char(ed, 'e');
    maxtext = 0;
    for (i = 0; i < g_nev; i++) {
        if (g_ev[i].hwnd == p && g_ev[i].msg == 0x0111u && (g_ev[i].lp >> 16) == 0x501u) {
            maxtext++;
        }
    }
    CHECK(edit_text_is(ed, "Acd") && maxtext == 1, "EM_LIMITTEXT: the fourth character is refused "
          "with one EN_MAXTEXT (%d)", maxtext);
    /* STATIC: WM_CTLCOLOR(CTLCOLOR_STATIC) when painting */
    st = create_ctl("STATIC", "Hello", 0x50000000u, 10, 70, 120, 16, p, 104u);
    g_nev = 0;
    w16_InvalidateRect(st, 0u, 1);
    w16_UpdateWindow(st);
    i = ev_index(p, 0x0019u, 0);
    CHECK(st != 0u && i >= 0 && g_ev[i].lp == (((uint32_t)6u << 16) | st) &&
              w16_SendMessage(st, 0x0087u, 0u, 0) == 0x100,
          "STATIC: WM_CTLCOLOR(hdc, MAKELONG(static, CTLCOLOR_STATIC)); WM_GETDLGCODE 0x100");
}

/* ---- mouse input (P4-1) -------------------------------------------------------------------------- */

#define M_SETCURSOR 0x0020u
#define M_MOUSEACTIVATE 0x0021u
#define M_NCHITTEST 0x0084u
#define M_NCLBUTTONDOWN 0x00A1u
#define M_NCLBUTTONDBLCLK 0x00A3u
#define M_MOUSEMOVE 0x0200u
#define M_LBUTTONDOWN 0x0201u
#define M_LBUTTONUP 0x0202u
#define M_LBUTTONDBLCLK 0x0203u
#define S_SYSMENU 0x00080000u
#define S_MINBOX 0x00020000u
#define S_MAXBOX 0x00010000u
#define S_SCROLLS 0x00300000u

static int16_t hit_at(uint16_t h, int x, int y)
{
    return (int16_t)w16_SendMessage(h, M_NCHITTEST, 0u, (int32_t)mklong(x, y));
}

/* dispatch every pending WM_PAINT (BeginPaint/EndPaint through DefWindowProc) */
static void drain_paint(void)
{
    int k;
    for (k = 0; k < 64 && w16_PeekMessage(BUF(MSG_OFF), 0u, M_PAINT, M_PAINT, 1u); k++) {
        (void)w16_DispatchMessage(BUF(MSG_OFF));
    }
}

static int peek(uint16_t first, uint16_t last)
{
    return w16_PeekMessage(BUF(MSG_OFF), 0u, first, last, 1u);
}

static uint16_t mhwnd(void)
{
    return mem_rd16(BUF(MSG_OFF));
}

static uint16_t mmsg(void)
{
    return mem_rd16(BUF(MSG_OFF + 2u));
}

static uint16_t mwp(void)
{
    return mem_rd16(BUF(MSG_OFF + 4u));
}

static uint32_t mlp(void)
{
    return mem_rd32(BUF(MSG_OFF + 6u));
}

static void click(uint16_t msg, int x, int y)
{
    (void)w16_queue_post_input(0u, msg, 0u, 0u, (int16_t)x, (int16_t)y);
}

static void test_mouse(void)
{
    vptr_t wc = BUF(WC_OFF);
    uint32_t big = S_CAPTION | S_SYSMENU | S_THICKFRAME | S_MINBOX | S_MAXBOX | S_SCROLLS;
    uint16_t a;
    uint16_t b;
    uint16_t c;
    uint16_t d;
    uint16_t ch;
    int i0;
    int i1;
    int i2;
    int i3;
    W16Rect r;
    fresh();
    /* WM_NCHITTEST: window (20,30)-(320,230), frame 3, caption rows 33..51 and the line 51,
     * client (23,52)-(301,211), scroll bars 16 wide, boxes 18 wide */
    a = create(big, 20, 30, 300, 200, 0u, 0u);
    w16_GetClientRect(a, BUF(RECT_OFF));
    r = rd_rect(BUF(RECT_OFF));
    CHECK(rect_is(&r, 0, 0, 278, 159), "client size with caption, frame and both scroll bars "
          "(%d,%d,%d,%d)", r.l, r.t, r.r, r.b);
    CHECK(hit_at(a, 100, 100) == 1 && hit_at(a, 150, 40) == 2 && hit_at(a, 30, 40) == 3 &&
              hit_at(a, 310, 40) == 9 && hit_at(a, 290, 40) == 8 && hit_at(a, 280, 40) == 2,
          "client HTCLIENT; caption HTCAPTION; system box HTSYSMENU; maximize HTZOOM, minimize "
          "HTREDUCE, left of it HTCAPTION (%d %d %d %d %d %d)", hit_at(a, 100, 100),
          hit_at(a, 150, 40), hit_at(a, 30, 40), hit_at(a, 310, 40), hit_at(a, 290, 40),
          hit_at(a, 280, 40));
    CHECK(hit_at(a, 308, 100) == 7 && hit_at(a, 100, 220) == 6 && hit_at(a, 308, 220) == 4,
          "HTVSCROLL, HTHSCROLL, HTGROWBOX where they meet");
    CHECK(hit_at(a, 21, 31) == 13 && hit_at(a, 21, 100) == 10 && hit_at(a, 318, 100) == 11 &&
              hit_at(a, 150, 31) == 12 && hit_at(a, 150, 229) == 15 && hit_at(a, 318, 228) == 17 &&
              hit_at(a, 21, 228) == 16 && hit_at(a, 318, 31) == 14 && hit_at(a, 30, 31) == 13,
          "sizing frame: edges and corners (corner zones SM_CXSIZE x SM_CYSIZE)");
    CHECK(hit_at(a, 10, 10) == 0, "outside: HTNOWHERE");
    b = create(S_POPUP | S_DLGFRAME, 400, 300, 100, 80, 0u, 0u);
    CHECK(hit_at(b, 401, 301) == 18 && hit_at(b, 450, 340) == 1, "dialog frame: HTBORDER");
    /* routing: a click in the inactive, lower window a */
    fresh();
    a = create(big, 20, 30, 300, 200, 0u, 0u);
    b = create(S_CAPTION, 200, 100, 200, 150, 0u, 0u);
    (void)w16_ShowWindow(a, 1);
    (void)w16_ShowWindow(b, 1);
    drain_paint();
    g_nev = 0;
    click(M_LBUTTONDOWN, 100, 100);
    CHECK(peek(0u, 0u) == 1 && mhwnd() == a && mmsg() == M_LBUTTONDOWN && mwp() == 1u &&
              mlp() == mklong(77, 48),
          "raw click: WM_LBUTTONDOWN to the window under it, MK_LBUTTON, client coordinates "
          "(%04X %04X %04X %08X)", mhwnd(), mmsg(), mwp(), (unsigned)mlp());
    i0 = ev_index(a, M_NCHITTEST, 0);
    i1 = ev_index(a, M_MOUSEACTIVATE, 0);
    i2 = ev_index(a, M_ACTIVATE, 0);
    i3 = ev_index(a, M_SETCURSOR, 0);
    CHECK(i0 >= 0 && i0 < i1 && i1 < i2 && i2 < i3 && g_ev[i0].lp == mklong(100, 100) &&
              g_ev[i1].wp == a && g_ev[i1].lp == mklong(1, M_LBUTTONDOWN) && g_ev[i3].wp == a &&
              g_ev[i3].lp == mklong(1, M_LBUTTONDOWN),
          "WM_NCHITTEST(screen point), WM_MOUSEACTIVATE(top, MAKELONG(HTCLIENT, msg)), activation, "
          "WM_SETCURSOR(window, MAKELONG(HTCLIENT, msg)) (%d %d %d %d)", i0, i1, i2, i3);
    CHECK(w16_wnd_active() == a && w16_wnd_focus() == a, "the clicked window is active");
    CHECK(w16_PeekMessage(BUF(MSG_OFF), 0u, M_PAINT, M_PAINT, 0u) == 1 && mhwnd() == a,
          "raised: the client area b covered is invalidated");
    drain_paint();
    click(M_MOUSEMOVE, 250, 150);
    CHECK(peek(0u, 0u) == 1 && mhwnd() == a && mmsg() == M_MOUSEMOVE,
          "a is above b now: the overlap goes to a");
    g_nev = 0;
    click(M_LBUTTONDOWN, 150, 40);
    CHECK(peek(0u, 0u) == 1 && mhwnd() == a && mmsg() == M_NCLBUTTONDOWN && mwp() == 2u &&
              mlp() == mklong(150, 40) && ev_index(a, M_MOUSEACTIVATE, 0) < 0 &&
              ev_index(a, M_SETCURSOR, 0) >= 0,
          "caption: WM_NCLBUTTONDOWN(HTCAPTION, screen point); no WM_MOUSEACTIVATE when active");
    click(M_LBUTTONUP, 150, 40);
    (void)peek(0u, 0u);
    click(M_LBUTTONDOWN, 151, 41);
    CHECK(peek(0u, 0u) == 1 && mmsg() == M_NCLBUTTONDBLCLK,
          "a second caption click: WM_NCLBUTTONDBLCLK without CS_DBLCLKS");
    click(M_LBUTTONDOWN, 100, 100);
    click(M_LBUTTONDOWN, 100, 100);
    CHECK(peek(0u, 0u) == 1 && mmsg() == M_LBUTTONDOWN && peek(0u, 0u) == 1 &&
              mmsg() == M_LBUTTONDOWN, "client clicks without CS_DBLCLKS: two WM_LBUTTONDOWN");
    /* the desktop, the capture, a disabled child, a disabled top-level window */
    click(M_MOUSEMOVE, 630, 470);
    CHECK(peek(0u, 0u) == 0 && w16_queue_input_count() == 0u, "over the desktop: dropped");
    g_nev = 0;
    (void)w16_SetCapture(a);
    click(M_MOUSEMOVE, 500, 400);
    CHECK(peek(0u, 0u) == 1 && mhwnd() == a && mmsg() == M_MOUSEMOVE &&
              mlp() == mklong(477, 348) && ev_index(a, M_NCHITTEST, 0) < 0 &&
              ev_index(a, M_SETCURSOR, 0) < 0,
          "capture: client message to the capture window, no WM_NCHITTEST or WM_SETCURSOR");
    w16_ReleaseCapture();
    ch = create(S_CHILD | S_VISIBLE, 10, 10, 50, 30, a, 7u);
    (void)w16_EnableWindow(ch, 0);
    click(M_LBUTTONDOWN, 40, 70);
    CHECK(peek(0u, 0u) == 1 && mhwnd() == a && mlp() == mklong(17, 18),
          "a disabled child passes the point to its parent (%04X)", mhwnd());
    (void)w16_EnableWindow(ch, 1);
    click(M_LBUTTONDOWN, 40, 70);
    CHECK(peek(0u, 0u) == 1 && mhwnd() == ch && mlp() == mklong(7, 8), "an enabled child gets it");
    (void)w16_EnableWindow(b, 0);
    drain_paint();
    g_nev = 0;
    click(M_LBUTTONDOWN, 380, 200);
    i1 = peek(0x00A0u, 0x0209u);
    i0 = ev_index(b, M_SETCURSOR, 0);
    CHECK(i1 == 0 && w16_queue_input_count() == 0u && ev_index(b, M_NCHITTEST, 0) < 0 &&
              i0 >= 0 && g_ev[i0].lp == mklong(-2, M_LBUTTONDOWN),
          "disabled top-level window: WM_SETCURSOR(HTERROR), the message dropped");
    (void)w16_EnableWindow(b, 1);
    /* MA_NOACTIVATEANDEAT: no activation, the message eaten */
    g_mouseact_ret = 4;
    click(M_LBUTTONDOWN, 380, 200);
    CHECK(peek(0x00A0u, 0x0209u) == 0 && w16_queue_input_count() == 0u && w16_wnd_active() == a,
          "MA_NOACTIVATEANDEAT: eaten, not activated");
    g_mouseact_ret = 0;
    /* double clicks in a CS_DBLCLKS client area */
    put_str(CLS_OFF, "DblWnd");
    mem_fill(wc, 0u, 26u);
    mem_wr16(wc, 0x0008u);                                 /* CS_DBLCLKS */
    mem_wr32(fp_add(wc, 2u), PROC_CODE);
    mem_wr16(fp_add(wc, 10u), HINST);
    mem_wr32(fp_add(wc, 22u), BUF(CLS_OFF));
    CHECK(w16_RegisterClass(wc) != 0u, "RegisterClass CS_DBLCLKS");
    put_str(CLS_OFF, "DblWnd");
    c = w16_CreateWindow(BUF(CLS_OFF), BUF(TITLE_OFF), S_POPUP | S_VISIBLE, 0, 300, 100, 100, 0u,
                         0u, HINST, PARAM);
    click(M_LBUTTONDOWN, 50, 350);
    click(M_LBUTTONUP, 50, 350);
    click(M_LBUTTONDOWN, 51, 348);
    click(M_LBUTTONDOWN, 51, 348);
    CHECK(peek(0u, 0u) == 1 && mhwnd() == c && mmsg() == M_LBUTTONDOWN && peek(0u, 0u) == 1 &&
              peek(0u, 0u) == 1 && mmsg() == M_LBUTTONDBLCLK && mwp() == 1u && peek(0u, 0u) == 1 &&
              mmsg() == M_LBUTTONDOWN,
          "CS_DBLCLKS: down, up, WM_LBUTTONDBLCLK inside the 4 x 4 rectangle (dx 1, dy -2), then a "
          "new pair");
    click(M_LBUTTONDOWN, 20, 320);                         /* far from the last down */
    click(M_LBUTTONDOWN, 50, 350);
    click(M_LBUTTONDOWN, 52, 350);
    CHECK(peek(0u, 0u) == 1 && peek(0u, 0u) == 1 && peek(0u, 0u) == 1 && mmsg() == M_LBUTTONDOWN,
          "dx 2: outside the half-open rectangle, no double click");
    click(M_LBUTTONDOWN, 10, 310);                         /* far from the last down */
    click(M_LBUTTONDOWN, 50, 350);
    click(M_LBUTTONDOWN, 53, 350);
    CHECK(peek(0u, 0u) == 1 && peek(0u, 0u) == 1 && mmsg() == M_LBUTTONDOWN && peek(0u, 0u) == 1 &&
              mmsg() == M_LBUTTONDOWN, "3 pixels apart: no double click");
    click(M_LBUTTONDOWN, 50, 350);
    w16_clock_advance(600000u);
    click(M_LBUTTONDOWN, 50, 350);
    CHECK(peek(0u, 0u) == 1 && peek(0u, 0u) == 1 && mmsg() == M_LBUTTONDOWN,
          "600 ms apart: no double click");
    d = create(S_POPUP | S_VISIBLE, 500, 0, 100, 100, 0u, 0u);
    click(M_LBUTTONDOWN, 550, 50);
    CHECK(peek(0u, 0u) == 1 && mhwnd() == d, "a new window takes the next click");
    click(M_LBUTTONDOWN, 550, 50);
    CHECK(peek(0u, 0u) == 1 && mmsg() == M_LBUTTONDOWN, "not a double click there (no CS_DBLCLKS)");
}

/* ---- review 1 of phase 4 (F14): raising with children and owner chains, a disabled top-level
 * window with a child, MA_ACTIVATEANDEAT ----------------------------------------------------------- */
static void test_raise_review1(void)
{
    uint16_t a;
    uint16_t c;
    uint16_t d1;
    uint16_t d2;
    uint16_t b;
    uint16_t desk;
    int n0;
    int i0;
    int i1;
    fresh();
    /* A (with child C under the later window B), D1 owned by A, D2 owned by D1, B on top */
    a = create(S_POPUP | S_BORDER | S_VISIBLE, 0, 0, 300, 200, 0u, 0u);
    c = create(S_CHILD | S_VISIBLE, 200, 100, 80, 80, a, 5u);
    d1 = create(S_POPUP | S_BORDER | S_VISIBLE, 20, 250, 60, 60, a, 0u);
    d2 = create(S_POPUP | S_BORDER | S_VISIBLE, 100, 250, 60, 60, d1, 0u);
    b = create(S_POPUP | S_BORDER | S_VISIBLE, 150, 50, 300, 300, 0u, 0u);
    drain_paint();
    desk = w16_GetDesktopWindow();
    CHECK(w16_wnd_active() == b && w16_wnd_first_child(desk) == b, "B active and topmost");
    n0 = g_nev;
    click(M_LBUTTONDOWN, 20, 20);                          /* A, outside B */
    CHECK(peek(0u, 0u) == 1 && mhwnd() == a && w16_wnd_active() == a, "the click activates A");
    CHECK(w16_wnd_first_child(desk) == d2 && w16_wnd_next(d2) == d1 && w16_wnd_next(d1) == a &&
              w16_wnd_next(a) == b,
          "A raised with D1 and D2 (owned through D1) above it, in their order");
    CHECK(ev_index(c, M_NCPAINT, n0) >= 0 || ev_index(c, M_ERASEBKGND, n0) >= 0,
          "the child C that B covered is exposed at once (WM_NCPAINT / WM_ERASEBKGND)");
    drain_paint();
    CHECK(ev_index(c, M_PAINT, n0) >= 0, "and C gets its WM_PAINT");
    /* MA_ACTIVATEANDEAT: activated and raised, the message eaten */
    g_mouseact_ret = 2;
    click(M_LBUTTONDOWN, 400, 300);                        /* B, outside A */
    CHECK(peek(0x00A0u, 0x0209u) == 0 && w16_queue_input_count() == 0u && w16_wnd_active() == b &&
              w16_wnd_first_child(desk) == b, "MA_ACTIVATEANDEAT: activated and raised, eaten");
    g_mouseact_ret = 0;
    /* R1: a disabled top-level window with a child takes HTERROR itself */
    (void)w16_EnableWindow(a, 1);
    click(M_LBUTTONDOWN, 20, 20);
    (void)peek(0u, 0u);
    (void)w16_EnableWindow(a, 0);
    drain_paint();
    n0 = g_nev;
    click(M_LBUTTONDOWN, 210, 110);                        /* over C, in disabled A */
    i1 = peek(0x00A0u, 0x0209u);                           /* routes and drops it */
    i0 = ev_index(a, M_SETCURSOR, n0);
    CHECK(i1 == 0 && i0 >= 0 && g_ev[i0].lp == mklong(-2, M_LBUTTONDOWN) &&
              ev_index(c, M_SETCURSOR, n0) < 0 && ev_index(c, M_NCHITTEST, n0) < 0,
          "the disabled A gets WM_SETCURSOR(HTERROR); its child C gets nothing");
    click(M_LBUTTONDOWN, 210, 110);
    i1 = peek(0x00A0u, 0x0209u);
    i0 = ev_index(a, M_SETCURSOR, i0 + 1);
    CHECK(i1 == 0 && i0 >= 0 && g_ev[i0].lp == mklong(-2, M_LBUTTONDOWN),
          "a second click there is no double click (HTERROR takes no part)");
    (void)w16_EnableWindow(a, 1);
}

/* ---- non-client drawing (P4-2) ------------------------------------------------------------------- */

static int count_px(int l, int t, int r, int b, uint8_t v)
{
    int n = 0;
    int x;
    int y;
    for (y = t; y < b; y++) {
        for (x = l; x < r; x++) {
            n += screen_at(x, y) == v;
        }
    }
    return n;
}

static void test_nc_drawing(void)
{
    vptr_t wc = BUF(WC_OFF);
    uint8_t black;
    uint8_t white;
    uint8_t ltgray;
    uint8_t dkgray;
    uint8_t blue;
    uint16_t a;
    uint16_t b;
    uint16_t m;
    uint16_t hm;
    int face;
    int wf;
    int asc;
    int wi;
    fresh();
    black = w16_color_phys(NULL, 0x000000u);
    white = w16_color_phys(NULL, 0xFFFFFFu);
    ltgray = w16_color_phys(NULL, 0xC0C0C0u);
    dkgray = w16_color_phys(NULL, 0x808080u);
    blue = w16_color_phys(NULL, 0x800000u);
    face = w16_font_system_face();
    /* caption: window (20,30)-(320,130), border 1, caption rows 31..48, line 49; system box
     * x 21..38 with its separator at 38, minimize box 283..300, maximize box 301..318 */
    a = create(S_CAPTION | S_SYSMENU | S_MINBOX | S_MAXBOX | S_VISIBLE, 20, 30, 300, 100, 0u, 0u);
    CHECK(w16_wnd_active() == a && count_px(39, 31, 283, 49, white) > 20 &&
              screen_at(45, 40) == blue && screen_at(275, 40) == blue,
          "active caption: white text centred between the boxes (%d white pixels)",
          count_px(39, 31, 283, 49, white));
    CHECK(screen_at(22, 32) == ltgray && screen_at(38, 40) == black && screen_at(24, 39) == black &&
              screen_at(25, 40) == white && screen_at(25, 42) == dkgray,
          "system-menu box: light grey, black separator, the white bar with outline and shadow "
          "(%u %u %u %u %u)", screen_at(22, 32), screen_at(38, 40), screen_at(24, 39),
          screen_at(25, 40), screen_at(25, 42));
    CHECK(screen_at(301, 40) == black && screen_at(303, 31) == white && screen_at(318, 40) == dkgray &&
              screen_at(310, 38) == black && screen_at(307, 41) == black && screen_at(313, 41) == black,
          "maximize box: separator, raised face, up triangle");
    CHECK(screen_at(283, 40) == black && screen_at(289, 38) == black && screen_at(295, 38) == black &&
              screen_at(292, 41) == black && screen_at(290, 41) == ltgray,
          "minimize box: down triangle");
    b = create(S_CAPTION | S_VISIBLE, 400, 300, 200, 100, 0u, 0u);
    CHECK(w16_wnd_active() == b && count_px(39, 31, 283, 49, black) > 20 && screen_at(45, 40) == white,
          "inactive caption: black text on white");
    /* the menu bar: MENU 128 on a popup without a frame, bar rows 0..16 white, line 17 */
    fresh();
    black = w16_color_phys(NULL, 0x000000u);
    white = w16_color_phys(NULL, 0xFFFFFFu);
    dkgray = w16_color_phys(NULL, 0x808080u);
    face = w16_font_system_face();
    put_str(CLS_OFF, "MenuWnd");
    mem_fill(wc, 0u, 26u);
    mem_wr32(fp_add(wc, 2u), PROC_CODE);
    mem_wr16(fp_add(wc, 10u), HINST);
    mem_wr32(fp_add(wc, 18u), VM_PTR(0u, 128u));
    mem_wr32(fp_add(wc, 22u), BUF(CLS_OFF));
    (void)w16_RegisterClass(wc);
    put_str(CLS_OFF, "MenuWnd");
    m = w16_CreateWindow(BUF(CLS_OFF), BUF(TITLE_OFF), S_POPUP | S_VISIBLE, 0, 0, 400, 300, 0u, 0u,
                         HINST, PARAM);
    hm = w16_GetMenu(m);
    wf = (int)w16_font_width(face, (const uint8_t *)"F", 1);
    wi = (int)w16_font_width(face, (const uint8_t *)"File", 4);
    asc = w16_font_ascent(face);
    CHECK(screen_at(2, 1) == white && screen_at(200, 17) == black,
          "menu bar: white, a black line in its last row");
    CHECK(count_px(8, 0, 8 + wi, 16, black) > 10 && count_px(0, 0, 8, 17, black) == 0,
          "\"&File\": black text 8 pixels from the left");
    CHECK(count_px(8, asc + 1, 8 + wf, asc + 2, black) == wf &&
              count_px(8 + wf, asc + 1, 8 + wi, asc + 2, black) == 0,
          "the mnemonic F is underlined at the ascent + 1 (%d of %d)",
          count_px(8, asc + 1, 8 + wf, asc + 2, black), wf);
    (void)w16_EnableMenuItem(hm, 1u, 0x0401u);
    w16_DrawMenuBar(m);
    CHECK(count_px(8 + wi + 16, 0, 8 + wi + 16 + 30, 16, dkgray) > 5,
          "a grayed bar item is drawn in grey after DrawMenuBar");
    /* scroll bars: (0,0)-(400,300), client (0,0)-(384,284); vertical bar x 384..399: line at 384,
     * up arrow rows 0..14 and its line 15, track 16..267, down arrow line 268 */
    fresh();
    black = w16_color_phys(NULL, 0x000000u);
    ltgray = w16_color_phys(NULL, 0xC0C0C0u);
    a = create(S_POPUP | S_VISIBLE | S_SCROLLS, 0, 0, 400, 300, 0u, 0u);
    CHECK(screen_at(384, 100) == black && screen_at(392, 15) == black && screen_at(392, 268) == black &&
              screen_at(392, 5) == black && screen_at(392, 16) == black && screen_at(392, 31) == black &&
              screen_at(392, 100) == ltgray,
          "vertical bar: line, arrows with triangles, the thumb at the top for position 0");
    CHECK(w16_SetScrollPos(a, 1, 100, 1) == 0 && screen_at(392, 16) == ltgray &&
              screen_at(392, 252) == black && screen_at(392, 267) == black,
          "SetScrollPos(100, redraw): the thumb at the bottom of the track (%u %u %u)",
          screen_at(392, 16), screen_at(392, 252), screen_at(392, 267));
    CHECK(screen_at(100, 284) == black && screen_at(5, 292) == black && screen_at(392, 292) == ltgray,
          "horizontal bar: line, left arrow triangle; the box where the bars meet is light grey");
}

/* ---- menu tracking (P4-3) ------------------------------------------------------------------------- */

#define M_COMMAND 0x0111u
#define M_SYSCOMMAND 0x0112u
#define M_INITMENU 0x0116u
#define M_INITMENUPOPUP 0x0117u
#define M_MENUSELECT 0x011Fu

/* the game's loop: PeekMessage, TranslateMessage, DispatchMessage while messages remain */
static void pump(void)
{
    int k;
    for (k = 0; k < 400 && w16_PeekMessage(BUF(MSG_OFF), 0u, 0u, 0u, 1u); k++) {
        (void)w16_TranslateMessage(BUF(MSG_OFF));
        (void)w16_DispatchMessage(BUF(MSG_OFF));
    }
}

/* a key press for the focus window: down (with its character when ch >= 0) and up */
static void tap(uint16_t vk, int ch)
{
    if (ch >= 0) {
        (void)w16_queue_post_key(0u, 0x0100u, vk, 0x00000001u, (uint8_t)ch);
    } else {
        (void)w16_queue_post_input(0u, 0x0100u, vk, 0x00000001u, 0, 0);
    }
    (void)w16_queue_post_input(0u, 0x0101u, vk, 0xC0000001u, 0, 0);
}

static void alt(int down)
{
    (void)w16_queue_post_input(0u, down ? 0x0100u : 0x0101u, 0x12u, down ? 0x00380001u : 0xC0380001u,
                               0, 0);
}

static int snap_at(int x, int y)
{
    return g_snap[y * W16_SCREEN_W + x];
}

static int ev_count(uint16_t hwnd, uint16_t msg, int from)
{
    int n = 0;
    int i;
    for (i = from; i < g_nev; i++) {
        n += g_ev[i].hwnd == hwnd && g_ev[i].msg == msg;
    }
    return n;
}

static void test_menu_track(void)
{
    vptr_t wc = BUF(WC_OFF);
    uint16_t a;
    uint16_t hm;
    uint16_t hfile;
    uint16_t hedit;
    uint16_t hopt;
    uint8_t navy;
    uint8_t white;
    uint8_t black;
    int face;
    int ih;
    int file_r;
    int edit_l;
    int edit_r;
    int ey;
    int n0;
    int i;
    const Ev *e;
    fresh();
    navy = w16_color_phys(NULL, 0x800000u);
    white = w16_color_phys(NULL, 0xFFFFFFu);
    black = w16_color_phys(NULL, 0x000000u);
    face = w16_font_system_face();
    ih = w16_font_height(face) + 2;
    put_str(CLS_OFF, "MenuWnd");
    mem_fill(wc, 0u, 26u);
    mem_wr32(fp_add(wc, 2u), PROC_CODE);
    mem_wr16(fp_add(wc, 10u), HINST);
    mem_wr16(fp_add(wc, 16u), 6u);                        /* COLOR_WINDOW + 1: white */
    mem_wr32(fp_add(wc, 18u), VM_PTR(0u, 128u));
    mem_wr32(fp_add(wc, 22u), BUF(CLS_OFF));
    (void)w16_RegisterClass(wc);
    put_str(CLS_OFF, "MenuWnd");
    a = w16_CreateWindow(BUF(CLS_OFF), BUF(TITLE_OFF), S_POPUP | S_VISIBLE, 0, 0, 600, 400, 0u, 0u,
                         HINST, PARAM);
    hm = w16_GetMenu(a);
    hfile = (uint16_t)w16_menu_item_id(hm, 0u);
    hedit = (uint16_t)w16_menu_item_id(hm, 1u);
    hopt = (uint16_t)w16_menu_item_id(hfile, 5u);
    pump();
    (void)w16_SetTimer(a, 9u, 2000u, 0u);                 /* watchdog: Escapes after 2 s idle */
    /* bar items: "&File" 0..file_r, "&Edit" edit_l..edit_r (8 + text + 8, user_wnd.c) */
    file_r = 8 + (int)w16_font_width(face, (const uint8_t *)"File", 4) + 8;
    edit_l = file_r;
    edit_r = edit_l + 8 + (int)w16_font_width(face, (const uint8_t *)"Edit", 4) + 8;
    /* Edit's popup: frame top 17 (the bar's last row), Undo 18.., the separator, Cut, Copy */
    ey = 18 + ih + 8;                                      /* Cut's top */
    CHECK(hit_at(a, edit_l + 10, 8) == 5 && hit_at(a, edit_r - 1, 8) == 5 && hit_at(a, 5, 17) == 5 &&
              hit_at(a, 5, 18) == 1,
          "WM_NCHITTEST: HTMENU on the bar (rows 0..17), HTCLIENT below");
    CHECK(hfile != 0u && hedit != 0u && hopt != 0u && w16_wnd_focus() == a,
          "the menu window has the focus; popup handles %04X %04X %04X", hfile, hedit, hopt);
    /* Alt, Right, Down, Down, Return */
    n0 = g_nev;
    g_snap_id = 202u;
    g_snap_px = edit_l + 4;
    g_snap_py = ey + 2;
    alt(1);
    alt(0);
    tap(0x27u, -1);
    tap(0x28u, -1);
    tap(0x28u, -1);
    tap(0x0Du, 0x0D);
    pump();
    e = find_ev(a, M_SYSCOMMAND, n0);
    CHECK(e != NULL && e->wp == 0xF100u && e->lp == 0u, "Alt alone: WM_SYSCOMMAND(SC_KEYMENU, 0)");
    e = find_ev(a, M_INITMENU, n0);
    CHECK(e != NULL && e->wp == hm, "WM_INITMENU(the menu)");
    i = ev_index(a, M_MENUSELECT, n0);
    CHECK(i >= 0 && g_ev[i].wp == hfile && g_ev[i].lp == (((uint32_t)hm << 16) | 0x0090u),
          "the first bar item selected: WM_MENUSELECT(File popup, MAKELONG(MF_POPUP|MF_HILITE, menu))");
    i = ev_index(a, M_MENUSELECT, i + 1);
    CHECK(i >= 0 && g_ev[i].wp == hedit, "Right: Edit selected");
    e = find_ev(a, M_INITMENUPOPUP, n0);
    CHECK(e != NULL && e->wp == hedit && e->lp == 1u, "Down: WM_INITMENUPOPUP(Edit, MAKELONG(1, 0))");
    i = ev_index(a, M_MENUSELECT, i + 1);
    CHECK(i >= 0 && g_ev[i].wp == 201u && g_ev[i].lp == (((uint32_t)hedit << 16) | 0x0080u),
          "its first item Undo selected");
    i = ev_index(a, M_MENUSELECT, i + 1);
    CHECK(i >= 0 && g_ev[i].wp == 202u, "Down: the separator skipped, Cut selected");
    CHECK(snap_at(edit_l + 2, 2) == navy && snap_at(2, 2) == white,
          "the selected bar item is highlighted (%u)", (unsigned)snap_at(edit_l + 2, 2));
    CHECK(snap_at(edit_l, 30) == black && snap_at(edit_l + 3, ey + 2) == navy &&
              snap_at(edit_l + 3, 18 + 2) == white && snap_at(edit_l + 5, 18 + ih + 3) == black,
          "the popup: black border, Cut highlighted, Undo white, the separator line");
    CHECK(g_snap_hidden, "the open popup is not in the window's visible region");
    i = ev_index(a, M_MENUSELECT, i + 1);
    CHECK(i >= 0 && g_ev[i].wp == 0u && g_ev[i].lp == 0x0000FFFFu, "the end: WM_MENUSELECT(0, 0xFFFF)");
    e = find_ev(a, M_COMMAND, n0);
    CHECK(e != NULL && e->wp == 202u && e->lp == 0u && ev_index(a, M_COMMAND, n0) > i,
          "Return: WM_COMMAND(202, 0) after the menu closed");
    CHECK(ev_count(a, M_COMMAND, n0) == 1 && find_ev(a, 0x0102u, n0) == NULL,
          "one command, no WM_CHAR left behind");
    CHECK(screen_at(edit_l + 3, ey + 2) == white && screen_at(edit_l + 2, 2) == white,
          "the popup's area exposed (erased white), the bar item no longer highlighted");
    CHECK(!g_stuck, "the loop ended by itself");
    /* Alt+F, then Q in the popup */
    n0 = g_nev;
    alt(1);
    tap(0x46u, 0x66);
    alt(0);
    tap(0x51u, 0x71);
    pump();
    e = find_ev(a, M_SYSCOMMAND, n0);
    CHECK(e != NULL && e->wp == 0xF100u && e->lp == 0x66u, "Alt+F: WM_SYSCOMMAND(SC_KEYMENU, 'f')");
    e = find_ev(a, M_INITMENUPOPUP, n0);
    CHECK(e != NULL && e->wp == hfile && e->lp == 0u, "the File popup opens");
    e = find_ev(a, M_COMMAND, n0);
    CHECK(e != NULL && e->wp == 115u && ev_count(a, M_COMMAND, n0) == 1 && !g_stuck,
          "Q, the only match: WM_COMMAND(115, 0)");
    /* a grayed item: chosen by its mnemonic, nothing; Escape twice ends the menu */
    (void)w16_EnableMenuItem(hm, 115u, 0x0001u);
    n0 = g_nev;
    alt(1);
    tap(0x46u, 0x66);
    alt(0);
    tap(0x51u, 0x71);
    tap(0x1Bu, 0x1B);
    tap(0x1Bu, 0x1B);
    pump();
    CHECK(find_ev(a, M_COMMAND, n0) == NULL && !g_stuck, "a grayed item gives no command");
    {
        int seen = 0;
        int k;
        for (k = n0; k < g_nev; k++) {
            seen |= g_ev[k].msg == M_MENUSELECT && g_ev[k].wp == 115u &&
                    (g_ev[k].lp & 0xFFFFu) == 0x0081u;
        }
        CHECK(seen, "the grayed Quit was selected (MF_GRAYED | MF_HILITE)");
    }
    (void)w16_EnableMenuItem(hm, 115u, 0u);
    /* the cascade: Alt+F, O opens Options (position 5), A chooses Auto Save */
    n0 = g_nev;
    alt(1);
    tap(0x46u, 0x66);
    alt(0);
    tap(0x4Fu, 0x6F);
    tap(0x41u, 0x61);
    pump();
    {
        int k;
        int seen = 0;
        for (k = n0; k < g_nev; k++) {
            seen |= g_ev[k].msg == M_INITMENUPOPUP && g_ev[k].wp == hopt && g_ev[k].lp == 5u;
        }
        CHECK(seen, "O: WM_INITMENUPOPUP(Options, MAKELONG(5, 0))");
    }
    e = find_ev(a, M_COMMAND, n0);
    CHECK(e != NULL && e->wp == 106u && !g_stuck, "A in the cascade: WM_COMMAND(106, 0)");
    /* the mouse: press and release on Edit, move to Copy, click it */
    n0 = g_nev;
    click(0x0201u, edit_l + 10, 8);
    click(0x0202u, edit_l + 10, 8);
    click(0x0200u, edit_l + 20, ey + ih + ih / 2);
    click(0x0201u, edit_l + 20, ey + ih + ih / 2);
    click(0x0202u, edit_l + 20, ey + ih + ih / 2);
    pump();
    e = find_ev(a, M_SYSCOMMAND, n0);
    CHECK(e != NULL && e->wp == 0xF090u && e->lp == mklong(edit_l + 10, 8),
          "a click on Edit: WM_SYSCOMMAND(SC_MOUSEMENU, the screen point)");
    i = ev_index(a, M_MENUSELECT, n0);
    CHECK(i >= 0 && g_ev[i].wp == hedit && (g_ev[i].lp & 0x8000u) != 0u,
          "Edit selected with MF_MOUSESELECT");
    i = ev_index(a, M_MENUSELECT, i + 1);
    CHECK(i >= 0 && g_ev[i].wp == 203u, "no popup item until the move; then Copy");
    e = find_ev(a, M_COMMAND, n0);
    CHECK(e != NULL && e->wp == 203u && ev_count(a, M_COMMAND, n0) == 1 && !g_stuck,
          "the click on Copy: WM_COMMAND(203, 0)");
    CHECK(find_ev(a, 0x0201u, n0) == NULL && find_ev(a, 0x0202u, n0) == NULL,
          "the menu's clicks never reach the window procedure");
    /* a click outside ends the menu: no command, the click eaten */
    n0 = g_nev;
    click(0x0201u, 10, 8);
    click(0x0202u, 10, 8);
    click(0x0201u, 500, 350);
    pump();
    CHECK(find_ev(a, M_INITMENUPOPUP, n0) != NULL && find_ev(a, M_COMMAND, n0) == NULL &&
              find_ev(a, 0x0201u, n0) == NULL && !g_stuck,
          "a click outside: the menu ends, no command, the click eaten");
    click(0x0202u, 500, 350);
    pump();
    CHECK(find_ev(a, 0x0202u, n0) != NULL, "the release after it goes to the window (no capture)");
    (void)w16_KillTimer(a, 9u);
    g_snap_id = 0u;
}

/* ---- scroll-bar tracking (P4-4) ------------------------------------------------------------------- */

static int ev_codes(uint16_t hwnd, uint16_t msg, int from, uint16_t *codes, int max)
{
    int n = 0;
    int i;
    for (i = from; i < g_nev && n < max; i++) {
        if (g_ev[i].hwnd == hwnd && g_ev[i].msg == msg) {
            codes[n++] = g_ev[i].wp;
        }
    }
    return n;
}

static void test_scroll_track(void)
{
    uint16_t a;
    uint16_t codes[64];
    uint8_t white;
    uint8_t dkgray;
    int n0;
    int n;
    int k;
    int ok;
    const Ev *e;
    fresh();
    white = w16_color_phys(NULL, 0xFFFFFFu);
    dkgray = w16_color_phys(NULL, 0x808080u);
    /* (0,0)-(400,300) with both bars: vertical bar x 384..399, its up arrow rows 0..14, track
     * 16..267, down arrow 269..283; the thumb (16 rows) at the top for position 0 */
    a = create(S_POPUP | S_VISIBLE | S_SCROLLS, 0, 0, 400, 300, 0u, 0u);
    pump();
    /* the down arrow held for about a second: SB_LINEDOWN at once, after 400 ms and every 100 ms */
    n0 = g_nev;
    g_snap_vscroll = 1;
    g_up_x = 392;
    g_up_y = 276;
    (void)w16_SetTimer(a, 11u, 1000u, 0u);               /* its WM_TIMER posts the release */
    click(M_LBUTTONDOWN, 392, 276);
    pump();
    e = find_ev(a, M_SYSCOMMAND, n0);
    CHECK(e != NULL && e->wp == 0xF077u && e->lp == mklong(392, 276),
          "a click on the vertical bar: WM_SYSCOMMAND(SC_VSCROLL | HTVSCROLL, the screen point)");
    n = ev_codes(a, 0x0115u, n0, codes, 64);
    ok = n >= 6 && n <= 12 && codes[n - 1] == 8u;
    for (k = 0; k + 1 < n; k++) {
        ok = ok && codes[k] == 1u;
    }
    CHECK(ok, "held down arrow: %d WM_VSCROLL, SB_LINEDOWN repeated, SB_ENDSCROLL last", n);
    CHECK(g_snap[269 * W16_SCREEN_W + 385] == dkgray && screen_at(385, 269) == white,
          "the arrow is drawn pressed while held (%u), raised after",
          (unsigned)g_snap[269 * W16_SCREEN_W + 385]);
    CHECK(find_ev(a, M_LBUTTONDOWN, n0) == NULL && find_ev(a, M_LBUTTONUP, n0) == NULL,
          "the bar's clicks never reach the window procedure");
    /* F15 (RV2 P44-D1): a quick second click on the arrow is a WM_NCLBUTTONDBLCLK that scrolls again */
    n0 = g_nev;
    click(M_LBUTTONDOWN, 392, 276);
    click(M_LBUTTONUP, 392, 276);
    click(M_LBUTTONDOWN, 392, 276);
    click(M_LBUTTONUP, 392, 276);
    pump();
    n = ev_codes(a, 0x0115u, n0, codes, 64);
    CHECK(find_ev(a, M_NCLBUTTONDBLCLK, n0) != NULL && n == 4 && codes[0] == 1u && codes[1] == 8u &&
              codes[2] == 1u && codes[3] == 8u,
          "a quick second click (WM_NCLBUTTONDBLCLK) scrolls again: %d WM_VSCROLL", n);
    /* F15 (RV2 P44-R1): the release taken by another PeekMessage (as the game's FlushInputEvents)
     * ends the loop; timer 11 is only a watchdog that would release the button */
    n0 = g_nev;
    g_up_x = 200;
    g_up_y = 150;
    (void)w16_SetTimer(a, 11u, 3000u, 0u);
    click(M_LBUTTONDOWN, 392, 276);
    click(M_LBUTTONUP, 200, 150);
    k = w16_PeekMessage(BUF(MSG_OFF), 0u, M_MOUSEMOVE, 0x0209u, 1u);
    CHECK(k == 1 && mem_rd16(BUF(MSG_OFF + 2u)) == M_LBUTTONUP,
          "a filtered PeekMessage took the client release (%d)", k);
    pump();
    (void)w16_KillTimer(a, 11u);
    n = ev_codes(a, 0x0115u, n0, codes, 64);
    CHECK(n == 2 && codes[0] == 1u && codes[1] == 8u && w16_wnd_capture() == 0u,
          "the loop ends without its release: SB_LINEDOWN, SB_ENDSCROLL (%d), the capture released", n);
    /* the track below the thumb: SB_PAGEDOWN, then SB_ENDSCROLL on the release */
    n0 = g_nev;
    click(M_LBUTTONDOWN, 392, 200);
    click(M_LBUTTONUP, 392, 200);
    pump();
    n = ev_codes(a, 0x0115u, n0, codes, 64);
    CHECK(n == 2 && codes[0] == 3u && codes[1] == 8u, "track: SB_PAGEDOWN, SB_ENDSCROLL (%d)", n);
    /* the thumb dragged 100 rows: position (100 * 100 + 118) / 236 = 42 */
    n0 = g_nev;
    click(M_LBUTTONDOWN, 392, 20);
    click(M_MOUSEMOVE, 392, 120);
    click(M_LBUTTONUP, 392, 120);
    pump();
    n = 0;
    for (k = n0; k < g_nev; k++) {
        if (g_ev[k].hwnd == a && g_ev[k].msg == 0x0115u) {
            uint16_t want[3] = { 5u, 4u, 8u };
            uint32_t lp[3] = { 42u, 42u, 0u };
            n += n < 3 && g_ev[k].wp == want[n] && g_ev[k].lp == lp[n];
        }
    }
    CHECK(n == 3 && ev_codes(a, 0x0115u, n0, codes, 64) == 3,
          "thumb: SB_THUMBTRACK(42), SB_THUMBPOSITION(42), SB_ENDSCROLL");
    CHECK(screen_at(392, 16) == w16_color_phys(NULL, 0u),
          "the thumb drawn back at the bar's position (the program did not call SetScrollPos)");
    /* the horizontal bar's left arrow: WM_HSCROLL SB_LINEUP */
    n0 = g_nev;
    click(M_LBUTTONDOWN, 5, 292);
    click(M_LBUTTONUP, 5, 292);
    pump();
    e = find_ev(a, M_SYSCOMMAND, n0);
    n = ev_codes(a, 0x0114u, n0, codes, 64);
    CHECK(e != NULL && e->wp == 0xF086u && n == 2 && codes[0] == 0u && codes[1] == 8u,
          "horizontal: SC_HSCROLL | HTHSCROLL, SB_LINEUP, SB_ENDSCROLL");
    g_snap_vscroll = 0;
    /* F15 (RV2 P44-R1(b), P4-3 R2): Alt pressed and released during a held arrow of a window with a
     * system menu asks for the menu loop (SC_KEYMENU), which does not start while the scroll loop
     * runs; the release still ends the scroll loop */
    {
        W16ScrollParts sp;
        uint16_t b = create(S_POPUP | S_VISIBLE | S_CAPTION | S_SYSMENU | S_SCROLLS, 0, 0, 400, 300, 0u, 0u);
        int keymenu = 0;
        pump();
        CHECK(w16_wnd_scroll_bar(b, 1, &sp), "the second window's vertical bar");
        g_up_x = (sp.a2.l + sp.a2.r) / 2;
        g_up_y = (sp.a2.t + sp.a2.b) / 2;
        n0 = g_nev;
        (void)w16_SetTimer(b, 11u, 1000u, 0u);
        click(M_LBUTTONDOWN, g_up_x, g_up_y);
        alt(1);
        alt(0);
        pump();
        for (k = n0; k < g_nev; k++) {
            keymenu += g_ev[k].hwnd == b && g_ev[k].msg == M_SYSCOMMAND && g_ev[k].wp == 0xF100u;
        }
        n = ev_codes(b, 0x0115u, n0, codes, 64);
        ok = n >= 6 && codes[n - 1] == 8u;
        for (k = 0; k + 1 < n; k++) {
            ok = ok && codes[k] == 1u;
        }
        CHECK(keymenu == 1 && find_ev(b, M_INITMENU, n0) == NULL && ok && w16_wnd_capture() == 0u,
              "Alt during the scroll loop: SC_KEYMENU (%d) without a menu loop; %d WM_VSCROLL", keymenu, n);
    }
}

/* F15 (RV2 P4-3 R1): a command item of the menu bar (MENU 128's Edit made one with ModifyMenu) */
static void test_bar_command(void)
{
    vptr_t wc = BUF(WC_OFF);
    uint16_t a;
    uint16_t hm;
    int face;
    int edit_l;
    int n0;
    const Ev *e;
    fresh();
    g_stuck = 0;
    face = w16_font_system_face();
    put_str(CLS_OFF, "MenuWnd");
    mem_fill(wc, 0u, 26u);
    mem_wr32(fp_add(wc, 2u), PROC_CODE);
    mem_wr16(fp_add(wc, 10u), HINST);
    mem_wr16(fp_add(wc, 16u), 6u);
    mem_wr32(fp_add(wc, 18u), VM_PTR(0u, 128u));
    mem_wr32(fp_add(wc, 22u), BUF(CLS_OFF));
    (void)w16_RegisterClass(wc);
    put_str(CLS_OFF, "MenuWnd");
    a = w16_CreateWindow(BUF(CLS_OFF), BUF(TITLE_OFF), S_POPUP | S_VISIBLE, 0, 0, 600, 400, 0u, 0u,
                         HINST, PARAM);
    hm = w16_GetMenu(a);
    put_str(CLS_OFF, "&Edit");
    CHECK(w16_ModifyMenu(hm, 1u, 0x0400u, 300u, BUF(CLS_OFF)) == 1,
          "the bar's Edit made a command item (id 300)");
    w16_DrawMenuBar(a);
    pump();
    (void)w16_SetTimer(a, 9u, 2000u, 0u);                 /* watchdog: Escapes after 2 s idle */
    edit_l = 8 + (int)w16_font_width(face, (const uint8_t *)"File", 4) + 8;
    n0 = g_nev;
    alt(1);
    alt(0);
    tap(0x27u, -1);
    tap(0x0Du, 0x0D);
    pump();
    e = find_ev(a, M_COMMAND, n0);
    CHECK(e != NULL && e->wp == 300u && find_ev(a, M_INITMENUPOPUP, n0) == NULL,
          "Alt, Right, Return on the bar's command item: WM_COMMAND(300), no popup");
    n0 = g_nev;
    click(M_LBUTTONDOWN, edit_l + 10, 8);
    click(M_LBUTTONUP, edit_l + 10, 8);
    pump();
    e = find_ev(a, M_COMMAND, n0);
    CHECK(e != NULL && e->wp == 300u, "a click on the bar's command item: WM_COMMAND(300)");
    (void)w16_KillTimer(a, 9u);
    CHECK(!g_stuck, "no menu loop needed the watchdog");
}

/* ---- system commands and window states (P4-5) ---------------------------------------------------- */

static uint16_t create_cls(const char *cls, uint32_t style, int x, int y, int w, int h, uint16_t parent)
{
    put_str(CLS_OFF, cls);
    return w16_CreateWindow(BUF(CLS_OFF), BUF(TITLE_OFF), style, (int16_t)x, (int16_t)y, (int16_t)w,
                            (int16_t)h, parent, 0u, HINST, PARAM);
}

static int wrect_is(uint16_t hwnd, int l, int t, int r, int b)
{
    W16Rect wr;
    return w16_wnd_window_rect(hwnd, &wr) && wr.l == l && wr.t == t && wr.r == r && wr.b == b;
}

/* NW-16 (docs/native-windows-record.md 13): the Status window's width after a corner drag. WdwStatusOpen (1218:0386)
 * opens it 0xA0 + 2 * SM_CXFRAME = 166 wide (MoveWindow 1218:050A, before its window data exists, so no limit yet);
 * its WM_GETMINMAXINFO (WdwStatusProc 1218:0049) then gives ptMaxTrackSize.x = trackLimits.right 0xA0 + g_cxFrame =
 * 163 (one frame, not two) and ptMaxTrackSize.y 0x149 + g_cyFrame. A drag of the bottom-right corner by (+60, -100)
 * therefore follows the height exactly and gives the width 163: 3 pixels narrower than it was, as Windows 3.1's size
 * loop clamps to the tracking sizes. The same window without that limit takes the full +60. The native frame
 * (game_windows.inc) delivers the same press and drag to this loop, so it ends the same way: the original's limit,
 * not a frame metric of the native window. */
static void test_status_limit(void)
{
    uint32_t status = S_POPUP | S_CAPTION | S_SYSMENU | S_THICKFRAME | S_VISIBLE;   /* 0x80CC0000 | WS_VISIBLE */
    uint16_t a;
    W16Rect r;
    W16Rect r2;
    memset(&r, 0, sizeof r);
    fresh();
    a = create(status, 0, 148, 0xA0 + 2 * 3, 330, 0u, 0u);
    pump();
    CHECK(a != 0u && w16_wnd_window_rect(a, &r) && r.r - r.l == 166, "Status opened 166 wide (0xA0 + 2 SM_CXFRAME)");
    g_mm_on = 1;                       /* its window data now exists: WdwStatusProc's limits */
    g_mm[0] = 0x8C + 3;
    g_mm[1] = (int16_t)(18 + 3 + 0x57 + 3);
    g_mm[2] = 0xA0 + 3;
    g_mm[3] = 0x149 + 3;
    w16_clock_advance(1000000u);
    click(M_LBUTTONDOWN, r.r - 1, r.b - 1);
    click(M_MOUSEMOVE, r.r - 1 + 30, r.b - 1 - 50);
    click(M_MOUSEMOVE, r.r - 1 + 60, r.b - 1 - 100);
    click(M_LBUTTONUP, r.r - 1 + 60, r.b - 1 - 100);
    pump();
    CHECK(w16_wnd_window_rect(a, &r2) && r2.l == r.l && r2.t == r.t && r2.b == r.b - 100 && r2.r - r2.l == 163,
          "the corner dragged by (+60, -100): the height follows (-100), the width is the game's maximum 163 "
          "(%d %d %d %d)", r2.l, r2.t, r2.r, r2.b);
    g_mm_on = 0;
    w16_clock_advance(1000000u);
    click(M_LBUTTONDOWN, r2.r - 1, r2.b - 1);
    click(M_MOUSEMOVE, r2.r - 1 + 60, r2.b - 1 + 20);
    click(M_LBUTTONUP, r2.r - 1 + 60, r2.b - 1 + 20);
    pump();
    CHECK(w16_wnd_window_rect(a, &r) && r.r == r2.r + 60 && r.b == r2.b + 20,
          "without that limit the same drag follows both ways (%d %d %d %d)", r.l, r.t, r.r, r.b);
    (void)w16_DestroyWindow(a);
    /* F362 (NW-16 widened, the user's decision of 2026-11-25): under civ64's switch w16_fit_layout the Status
     * window's (class WdwStatus) answer 0xA0 + SM_CXFRAME is taken as 0xA0 + 2 SM_CXFRAME: the same drag and a move
     * keep it 166 wide; another class with the same answer, and the switch off, keep the original's 163 */
    fresh();
    (void)reg_class("WdwStatus", 0u, 4);
    w16_fit_layout = 1;
    a = create_cls("WdwStatus", status, 0, 148, 0xA0 + 2 * 3, 330, 0u);
    pump();
    CHECK(a != 0u && w16_wnd_window_rect(a, &r) && r.r - r.l == 166, "F362: WdwStatus opened 166 wide");
    g_mm_on = 1;
    g_mm[0] = 0x8C + 3;
    g_mm[1] = (int16_t)(18 + 3 + 0x57 + 3);
    g_mm[2] = 0xA0 + 3;
    g_mm[3] = 0x149 + 3;
    {
        int16_t mm[4] = {0, 0, 0, 0};
        CHECK(w16_wnd_track_limits(a, &mm[0], &mm[1], &mm[2], &mm[3]) && mm[2] == 166 && mm[3] == 0x149 + 3 &&
                  mm[0] == 0x8C + 3, "F362: the track limits 166 wide, the others the game's (%d %d %d %d)", mm[0],
              mm[1], mm[2], mm[3]);
    }
    w16_clock_advance(1000000u);
    click(M_LBUTTONDOWN, r.r - 1, r.b - 1);
    click(M_MOUSEMOVE, r.r - 1 + 30, r.b - 1 - 50);
    click(M_MOUSEMOVE, r.r - 1 + 60, r.b - 1 - 100);
    click(M_LBUTTONUP, r.r - 1 + 60, r.b - 1 - 100);
    pump();
    CHECK(w16_wnd_window_rect(a, &r2) && r2.l == r.l && r2.t == r.t && r2.b == r.b - 100 && r2.r - r2.l == 166,
          "F362: the corner dragged by (+60, -100): the height follows, the width stays 166 (%d %d %d %d)", r2.l, r2.t,
          r2.r, r2.b);
    (void)w16_MoveWindow(a, 20, 100, 166, 300, 1);
    CHECK(wrect_is(a, 20, 100, 186, 400), "F362: MoveWindow of Status keeps 166 (its final MoveWindow after a move)");
    (void)w16_MoveWindow(a, 20, 100, 200, 300, 1);
    CHECK(wrect_is(a, 20, 100, 186, 400), "F362: wider than 166 is still limited, to 166");
    (void)w16_DestroyWindow(a);
    a = create(status, 0, 148, 0xA0 + 2 * 3, 330, 0u, 0u);
    pump();
    (void)w16_MoveWindow(a, 20, 100, 166, 300, 1);
    CHECK(wrect_is(a, 20, 100, 183, 400), "F362: another class with the same answer: 163 (the original's)");
    (void)w16_DestroyWindow(a);
    w16_fit_layout = 0;
    a = create_cls("WdwStatus", status, 0, 148, 0xA0 + 2 * 3, 330, 0u);
    pump();
    (void)w16_MoveWindow(a, 20, 100, 166, 300, 1);
    CHECK(wrect_is(a, 20, 100, 183, 400), "F362: WdwStatus without the switch (the harness): 163 (the original's)");
    (void)w16_DestroyWindow(a);
    g_mm_on = 0;
}

static void test_sys_commands(void)
{
    vptr_t wc = BUF(WC_OFF);
    uint32_t big = S_CAPTION | S_SYSMENU | S_THICKFRAME | S_MINBOX | S_MAXBOX | S_VISIBLE;
    uint16_t a;
    uint16_t b;
    uint16_t c;
    uint16_t sysmenu;
    uint16_t hicon;
    uint8_t desk;
    int n0;
    int k;
    int any;
    const Ev *e;
    fresh();
    hicon = w16_LoadIcon(HINST, VM_PTR(0u, 128u));
    put_str(CLS_OFF, "IconWnd");
    mem_fill(wc, 0u, 26u);
    mem_wr32(fp_add(wc, 2u), PROC_CODE);
    mem_wr16(fp_add(wc, 10u), HINST);
    mem_wr16(fp_add(wc, 12u), hicon);
    mem_wr32(fp_add(wc, 22u), BUF(CLS_OFF));
    (void)w16_RegisterClass(wc);
    desk = w16_color_phys(NULL, W16_DESKTOP_RGB);
    /* a: (100,50)-(400,300), caption rows 53..71, boxes: system 103..120, minimize 361..378,
     * maximize 379..396; b: a popup it owns */
    a = create_cls("IconWnd", big, 100, 50, 300, 250, 0u);
    b = create(S_POPUP | S_CAPTION | S_VISIBLE, 450, 20, 100, 60, a, 0u);
    pump();
    /* a double click on the caption maximizes, a second one restores */
    n0 = g_nev;
    click(M_LBUTTONDOWN, 250, 60);
    click(M_LBUTTONUP, 250, 60);
    click(M_LBUTTONDOWN, 250, 60);
    click(M_LBUTTONUP, 250, 60);
    pump();
    e = find_ev(a, M_SIZE, n0);
    CHECK(e != NULL && e->wp == 2u && wrect_is(a, -3, -3, 643, 483) && (w16_wnd_style(a) & 0x01000000u),
          "caption double click: SC_MAXIMIZE, the screen with the frame outside, WM_SIZE(SIZE_MAXIMIZED)");
    w16_clock_advance(1000000u);
    n0 = g_nev;
    click(M_LBUTTONDOWN, 250, 10);
    click(M_LBUTTONUP, 250, 10);
    click(M_LBUTTONDOWN, 250, 10);
    click(M_LBUTTONUP, 250, 10);
    pump();
    e = find_ev(a, M_SIZE, n0);
    CHECK(e != NULL && e->wp == 0u && wrect_is(a, 100, 50, 400, 300) && !(w16_wnd_style(a) & 0x01000000u),
          "a second caption double click: SC_RESTORE, the normal rectangle, WM_SIZE(SIZE_RESTORED)");
    /* the minimize box: the icon in slot 0, the owned popup hidden, activation gone */
    w16_clock_advance(1000000u);
    n0 = g_nev;
    click(M_LBUTTONDOWN, 370, 62);
    click(M_LBUTTONUP, 370, 62);
    pump();
    e = find_ev(a, M_SYSCOMMAND, n0);
    CHECK(e != NULL && e->wp == 0xF020u && e->lp == mklong(370, 62), "minimize box: WM_SYSCOMMAND(SC_MINIMIZE, point)");
    e = find_ev(a, M_SIZE, n0);
    CHECK(e != NULL && e->wp == 1u && e->lp == mklong(32, 32) && wrect_is(a, 16, 420, 48, 452) &&
              (w16_wnd_style(a) & 0x20000000u),
          "minimized: the 32 x 32 icon at (16,420), WM_SIZE(SIZE_MINIMIZED, 32 x 32)");
    e = find_ev(b, M_SHOWWINDOW, n0);
    CHECK(e != NULL && e->wp == 0u && e->lp == 1u && !w16_wnd_visible(b),
          "the owned popup: WM_SHOWWINDOW(FALSE, SW_PARENTCLOSING), hidden");
    CHECK(w16_wnd_active() == 0u && w16_wnd_focus() == 0u, "SW_MINIMIZE: no active window, no focus");
    any = 0;
    for (k = 0; k < 32 * 32; k++) {
        any |= screen_at(16 + k % 32, 420 + k / 32) != desk;
    }
    CHECK(any, "the class icon is drawn");
    CHECK(screen_at(32, 454) == w16_color_phys(NULL, 0xFFFFFFu), "the inactive icon's title: white");
    /* a click on the icon activates it without the focus; keys come as system keys */
    w16_clock_advance(1000000u);
    click(M_LBUTTONDOWN, 40, 440);
    click(M_LBUTTONUP, 40, 440);
    pump();
    n0 = g_nev;
    tap(0x41u, -1);
    pump();
    e = find_ev(a, 0x0104u, n0);
    CHECK(w16_wnd_active() == a && w16_wnd_focus() == 0u && e != NULL && e->wp == 0x41u &&
              find_ev(a, 0x0100u, n0) == NULL,
          "an active icon has no focus: WM_SYSKEYDOWN instead of WM_KEYDOWN");
    CHECK(screen_at(32, 454) == w16_color_phys(NULL, 0x800000u), "the active icon's title: the caption colour");
    /* a double click on the icon restores it and its popup */
    w16_clock_advance(1000000u);
    n0 = g_nev;
    click(M_LBUTTONDOWN, 30, 430);
    click(M_LBUTTONUP, 30, 430);
    click(M_LBUTTONDOWN, 30, 430);
    click(M_LBUTTONUP, 30, 430);
    pump();
    e = find_ev(b, M_SHOWWINDOW, n0);
    CHECK(wrect_is(a, 100, 50, 400, 300) && !(w16_wnd_style(a) & 0x20000000u) && e != NULL && e->wp == 1u &&
              e->lp == 3u && w16_wnd_visible(b) && w16_wnd_focus() == a,
          "icon double click: SC_RESTORE, the popup shown (SW_PARENTOPENING), the focus back");
    CHECK(screen_at(32, 430) == desk && screen_at(32, 454) == desk, "the icon and its title are gone");
    /* a caption drag moves the window */
    w16_clock_advance(1000000u);
    n0 = g_nev;
    click(M_LBUTTONDOWN, 250, 60);
    click(M_MOUSEMOVE, 280, 80);
    click(M_MOUSEMOVE, 300, 100);
    click(M_LBUTTONUP, 300, 100);
    pump();
    e = find_ev(a, M_SYSCOMMAND, n0);
    CHECK(e != NULL && e->wp == 0xF012u && wrect_is(a, 150, 90, 450, 340) && find_ev(a, M_MOVE, n0) != NULL,
          "caption drag: SC_MOVE | HTCAPTION, moved by (50, 40), WM_MOVE");
    /* a corner drag sizes it, within the tracking sizes */
    w16_clock_advance(1000000u);
    n0 = g_nev;
    click(M_LBUTTONDOWN, 449, 339);
    click(M_MOUSEMOVE, 400, 200);
    click(M_LBUTTONUP, 400, 200);
    pump();
    e = find_ev(a, M_SYSCOMMAND, n0);
    CHECK(e != NULL && e->wp == 0xF008u && wrect_is(a, 150, 90, 401, 201) && find_ev(a, M_SIZE, n0) != NULL,
          "bottom-right drag: SC_SIZE + 8, the corner follows the pointer, WM_SIZE");
    w16_clock_advance(1000000u);
    click(M_LBUTTONDOWN, 400, 200);
    click(M_MOUSEMOVE, 160, 95);
    click(M_LBUTTONUP, 160, 95);
    pump();
    CHECK(wrect_is(a, 150, 90, 250, 118), "sizing stops at the minimum tracking size (100 x 28)");
    /* Escape cancels a drag */
    w16_clock_advance(1000000u);
    click(M_LBUTTONDOWN, 200, 100);
    click(M_MOUSEMOVE, 300, 300);
    tap(0x1Bu, -1);
    click(M_LBUTTONUP, 300, 300);
    pump();
    CHECK(wrect_is(a, 150, 90, 250, 118), "Escape cancels the move");
    /* Alt+Space, M, Right, Right, Down, Return: the system menu and a keyboard move */
    n0 = g_nev;
    alt(1);
    tap(0x20u, ' ');
    alt(0);
    tap(0x4Du, 'm');
    tap(0x27u, -1);
    tap(0x27u, -1);
    tap(0x28u, -1);
    tap(0x0Du, -1);
    pump();
    e = find_ev(a, M_INITMENU, n0);
    sysmenu = e != NULL ? e->wp : 0u;
    CHECK(sysmenu != 0u && (w16_menu_item_flags(sysmenu, 0u, 0x0400u) & 1) &&
              !(w16_menu_item_flags(sysmenu, 1u, 0x0400u) & 1) && w16_menu_count(sysmenu) == 9,
          "Alt+Space: WM_INITMENU(the system menu); Restore grayed, Move enabled, nine items");
    e = find_ev(a, M_INITMENUPOPUP, n0);
    CHECK(e != NULL && e->wp == sysmenu && e->lp == 0x00010000u, "WM_INITMENUPOPUP(system menu, MAKELONG(0, TRUE))");
    e = find_ev(a, M_MENUSELECT, n0);
    CHECK(e != NULL && (e->lp & 0x2000u) && (e->lp >> 16) == sysmenu, "WM_MENUSELECT with MF_SYSMENU");
    e = NULL;
    for (k = n0; k < g_nev; k++) {
        if (g_ev[k].hwnd == a && g_ev[k].msg == M_SYSCOMMAND && g_ev[k].wp == 0xF010u) {
            e = &g_ev[k];
        }
    }
    CHECK(e != NULL && e->wp == 0xF010u && e->lp == 0u && wrect_is(a, 166, 98, 266, 126),
          "M: WM_SYSCOMMAND(SC_MOVE, 0) posted; the keys move the window by (16, 8)");
    /* Alt+F4 closes the window (WM_CLOSE: DefWindowProc destroys it and its popup) */
    n0 = g_nev;
    alt(1);
    tap(0x73u, -1);
    alt(0);
    pump();
    e = find_ev(a, M_SYSCOMMAND, n0);
    CHECK(e != NULL && e->wp == 0xF060u && !w16_wnd_is_window(a) && !w16_wnd_is_window(b),
          "Alt+F4: WM_SYSCOMMAND(SC_CLOSE), WM_CLOSE destroys the window");
    /* two clicks on the system-menu box close a window */
    c = create(big, 100, 50, 300, 250, 0u, 0u);
    pump();
    w16_clock_advance(1000000u);
    n0 = g_nev;
    click(M_LBUTTONDOWN, 110, 60);
    click(M_LBUTTONUP, 110, 60);
    click(M_LBUTTONDOWN, 110, 60);
    click(M_LBUTTONUP, 110, 60);
    pump();
    e = find_ev(c, M_SYSCOMMAND, n0);
    CHECK(e != NULL && e->wp == 0xF093u && !w16_wnd_is_window(c),
          "a double click on the system-menu box: SC_MOUSEMENU | HTSYSMENU, then SC_CLOSE");
}

/* ---- MessageBox (P4-6) ---------------------------------------------------------------------------- */

#define MBT_OFF 0x300u                      /* the caption (TEXT_OFF holds the text) */

static uint16_t g_mb_tw;                    /* the window whose timers probe the box */
static int g_mb_click;                      /* the probe clicks the focused button */
static int g_mb_altf4;                      /* the probe presses Alt+F4 */
static const uint16_t *g_mb_keys;           /* vk, character (0xFFFF: none) pairs the probe taps */
static int g_mb_nkeys;
static int g_mb_enabled;                    /* what the probe saw: the timer window enabled, */
static uint16_t g_mb_box;                   /* the active window, */
static int g_mb_focus_id;                   /* the focus's control id, */
static int32_t g_mb_ox;                     /* the box's client origin and window rectangle */
static int32_t g_mb_oy;
static W16Rect g_mb_wr;
static const char *g_mb_dump;               /* the probe's screen as <outdir>/<this> (BMP), NULL: none */
static const char *g_outdir;

static void mb_probe(uint16_t owner)
{
    W16Rect br;
    int k;
    g_mb_enabled = w16_IsWindowEnabled(owner) != 0;
    g_mb_box = w16_wnd_active();
    g_mb_focus_id = w16_wnd_focus() != 0u ? w16_GetDlgCtrlID(w16_wnd_focus()) : 0;
    (void)w16_wnd_window_rect(g_mb_box, &g_mb_wr);
    w16_wnd_client_origin(g_mb_box, &g_mb_ox, &g_mb_oy);
    memcpy(g_snap, w16_screen(), sizeof g_snap);
    if (g_mb_dump != NULL && g_outdir != NULL) {
        char path[1024];
        snprintf(path, sizeof path, "%s/%s", g_outdir, g_mb_dump);
        (void)hh_write_bmp(path, g_snap, W16_SCREEN_BASE_W, W16_SCREEN_BASE_H, w16_system_rgb());
        g_mb_dump = NULL;
    }
    if (g_mb_click && w16_wnd_window_rect(w16_wnd_focus(), &br)) {
        click(M_LBUTTONDOWN, (br.l + br.r) / 2, (br.t + br.b) / 2);
        click(M_LBUTTONUP, (br.l + br.r) / 2, (br.t + br.b) / 2);
    }
    if (g_mb_altf4) {
        alt(1);
        tap(0x73u, -1);                       /* VK_F4 */
        alt(0);
    }
    for (k = 0; k + 1 < g_mb_nkeys; k += 2) {
        tap(g_mb_keys[k], g_mb_keys[k + 1] == 0xFFFFu ? -1 : (int)g_mb_keys[k + 1]);
    }
}

/* MessageBox with the probe after 200 ms and a WM_QUIT watchdog after 5 s (result -99) */
static int16_t mb_run(uint16_t parent, const char *text, const char *title, uint16_t style,
                      const uint16_t *keys, int nkeys, int click_it, int altf4)
{
    int16_t r;
    put_str(TEXT_OFF, text);
    if (title != NULL) {
        put_str(MBT_OFF, title);
    }
    g_mb_keys = keys;
    g_mb_nkeys = nkeys;
    g_mb_click = click_it;
    g_mb_altf4 = altf4;
    g_mb_enabled = -1;
    g_mb_box = 0u;
    g_mb_focus_id = -1;
    (void)w16_SetTimer(g_mb_tw, 12u, 200u, 0u);
    (void)w16_SetTimer(g_mb_tw, 13u, 5000u, 0u);
    r = w16_MessageBox(parent, BUF(TEXT_OFF), title != NULL ? BUF(MBT_OFF) : 0u, style);
    (void)w16_KillTimer(g_mb_tw, 12u);
    (void)w16_KillTimer(g_mb_tw, 13u);
    if (w16_queue_quit_pending()) {
        (void)w16_PeekMessage(BUF(MSG_OFF), 0u, W16_WM_QUIT, W16_WM_QUIT, 1u);
        r = -99;
    }
    return r;
}

static void test_msgbox(void)
{
    static const uint16_t k_ret[2] = { 0x0Du, 0x0Du };
    static const uint16_t k_esc_y[4] = { 0x1Bu, 0x1Bu, 0x59u, 0x79u };
    static const uint16_t k_esc[2] = { 0x1Bu, 0x1Bu };
    static const uint16_t k_tab_ret[4] = { 0x09u, 0x09u, 0x0Du, 0x0Du };
    static const uint16_t k_space[2] = { 0x20u, 0x20u };
    char longtext[121];
    uint8_t black;
    uint8_t white;
    uint8_t red;
    uint16_t a;
    uint16_t c;
    int16_t r;
    int k;
    fresh();
    black = w16_color_phys(NULL, 0x000000u);
    white = w16_color_phys(NULL, 0xFFFFFFu);
    red = w16_color_phys(NULL, 0x0000FFu);
    a = create(S_POPUP | S_VISIBLE | S_CAPTION | S_SYSMENU, 50, 50, 300, 200, 0u, 0u);
    c = create(S_CHILD | S_VISIBLE, 10, 10, 50, 30, a, 7u);
    pump();
    (void)w16_SetFocus(c);
    g_mb_tw = a;
    g_mb_dump = "msgbox-question.bmp";
    r = mb_run(c, "Save the game?\nIt is turn 10.", "Civilization", 0x0023u, k_ret, 2, 0, 0);
    CHECK(r == 6, "YESNOCANCEL | ICONQUESTION, Return: IDYES (%d)", r);
    CHECK(g_mb_box != 0u && g_mb_box != a && g_mb_enabled == 0 && g_mb_focus_id == 6,
          "while open: the box active, the child's top-level owner disabled, the focus on Yes "
          "(%04X %d %d)", g_mb_box, g_mb_enabled, g_mb_focus_id);
    CHECK(abs((g_mb_wr.l + g_mb_wr.r) - W16_SCREEN_W) <= 1 && abs((g_mb_wr.t + g_mb_wr.b) - W16_SCREEN_H) <= 1,
          "the box centred on the screen (%d,%d,%d,%d)", g_mb_wr.l, g_mb_wr.t, g_mb_wr.r, g_mb_wr.b);
    CHECK(snap_at(g_mb_ox + 16, g_mb_oy + 16) == black && snap_at(g_mb_ox + 18, g_mb_oy + 18) == white &&
              snap_at(g_mb_ox + 8, g_mb_oy + 8) == white,
          "the question icon's black frame and white face on the white client area");
    CHECK(w16_IsWindowEnabled(a) && !w16_wnd_is_window(g_mb_box) && w16_wnd_focus() == c,
          "after: the owner enabled, the box destroyed, the focus back on the child");
    r = mb_run(a, "Delete the city?", "Civilization", 0x0104u, k_ret, 2, 0, 0);
    CHECK(r == 7 && g_mb_focus_id == 7, "YESNO | DEFBUTTON2, Return: IDNO (%d, focus %d)", r, g_mb_focus_id);
    r = mb_run(a, "Delete the city?", "Civilization", 0x0004u, k_esc_y, 4, 0, 0);
    CHECK(r == 6, "YESNO: Escape does nothing, 'y' chooses IDYES (%d)", r);
    g_mb_dump = "msgbox-hand.bmp";
    r = mb_run(a, "Disk error", NULL, 0x0010u, k_esc, 2, 0, 0);
    CHECK(r == 1 && snap_at(g_mb_ox + 18, g_mb_oy + 18) == red,
          "OK | ICONHAND without a caption: Escape gives IDOK (%d); a red icon face", r);
    r = mb_run(a, "Continue?", "Civilization", 0x0001u, k_tab_ret, 4, 0, 0);
    CHECK(r == 2, "OKCANCEL: Tab, Return: IDCANCEL (%d)", r);
    r = mb_run(a, "Insert the disk.", "Civilization", 0x0005u, NULL, 0, 1, 0);
    CHECK(r == 4, "RETRYCANCEL: a click on the focused Retry: IDRETRY (%d)", r);
    r = mb_run(a, "Read error.", "Civilization", 0x0202u, k_space, 2, 0, 0);
    CHECK(r == 5 && g_mb_focus_id == 5, "ABORTRETRYIGNORE | DEFBUTTON3, Space: IDIGNORE (%d)", r);
    r = mb_run(a, "Continue?", "Civilization", 0x0001u, NULL, 0, 0, 1);
    CHECK(r == 2, "OKCANCEL: Alt+F4 closes with IDCANCEL (%d)", r);
    r = mb_run(0u, "No owner.", "Civilization", 0x0000u, k_ret, 2, 0, 0);
    CHECK(r == 1 && g_mb_enabled == 1, "no owner: IDOK, the other windows stay enabled (%d %d)", r,
          g_mb_enabled);
    memset(longtext, 'W', 120u);
    longtext[120] = '\0';
    r = mb_run(a, longtext, "Civilization", 0x0000u, k_ret, 2, 0, 0);
    CHECK(r == 1 && g_mb_wr.r - g_mb_wr.l >= 400 && g_mb_wr.r - g_mb_wr.l <= 450,
          "a long word is broken: the box %d pixels wide", g_mb_wr.r - g_mb_wr.l);
    w16_PostQuitMessage(3);
    put_str(TEXT_OFF, "Quit?");
    r = w16_MessageBox(a, BUF(TEXT_OFF), 0u, 0x0000u);
    k = w16_queue_quit_pending();
    (void)w16_PeekMessage(BUF(MSG_OFF), 0u, W16_WM_QUIT, W16_WM_QUIT, 1u);
    CHECK(r == 2 && k && mem_rd16(BUF(MSG_OFF + 4u)) == 3u && w16_IsWindowEnabled(a),
          "WM_QUIT: IDCANCEL, the quit message posted again, the owner enabled (%d)", r);
}

/* ---- list boxes, statics, DIBs (P4-7) ----------------------------------------------------------- */

static uint16_t lb_create(uint32_t style, int x, int y, int w, int h, uint16_t parent, uint16_t id)
{
    put_str(CLS_OFF, "LISTBOX");
    return w16_CreateWindow(BUF(CLS_OFF), BUF(TITLE_OFF), style, (int16_t)x, (int16_t)y, (int16_t)w,
                            (int16_t)h, parent, id, HINST, PARAM);
}

static int32_t lb_add(uint16_t lb, const char *text)
{
    put_str(TEXT_OFF, text);
    return w16_send(lb, 0x0401u, 0u, BUF(TEXT_OFF));
}

static const Ev *find_notify(uint16_t parent, uint16_t id, uint16_t code, int from)
{
    int k;
    for (k = from; k < g_nev; k++) {
        if (g_ev[k].hwnd == parent && g_ev[k].msg == M_COMMAND && g_ev[k].wp == id &&
            (g_ev[k].lp >> 16) == code) {
            return &g_ev[k];
        }
    }
    return NULL;
}

static void test_listbox(void)
{
    static const char *const names[10] = { "Athens", "Babylon", "Carthage", "Delhi", "Egypt",
                                           "Figaro", "Gaul", "Hellas", "Kyoto", "Lima" };
    uint16_t a;
    uint16_t lb;
    uint16_t mc;
    uint16_t st;
    uint16_t hbm;
    int32_t ox;
    int32_t oy;
    int ih = w16_font_height(w16_font_system_face());
    int rows;
    int n0;
    int k;
    int ok;
    int32_t r;
    char text[16];
    W16Rect ir;
    fresh();
    a = create(S_POPUP | S_VISIBLE, 0, 0, 400, 300, 0u, 0u);
    lb = lb_create(0x50A00001u, 10, 10, 150, 98, a, 103u);  /* WS_BORDER | WS_VSCROLL | LBS_NOTIFY */
    pump();
    CHECK(lb != 0u && (w16_wnd_style(lb) & 0x00200000u) == 0u, "an empty list box: created, its "
          "vertical bar hidden (%04X)", lb);
    ok = 1;
    for (k = 0; k < 3; k++) {
        ok = ok && lb_add(lb, names[k]) == k;
    }
    CHECK(ok && w16_send(lb, 0x040Cu, 0u, 0u) == 3 && (w16_wnd_style(lb) & 0x00200000u) == 0u,
          "three items appended (LB_ADDSTRING returns the index), LB_GETCOUNT 3, the bar still hidden");
    for (k = 3; k < 10; k++) {
        (void)lb_add(lb, names[k]);
    }
    rows = (98 - 2) / ih;
    w16_GetScrollRange(lb, 1, BUF(PT_OFF), BUF(PT_OFF + 2u));
    CHECK((w16_wnd_style(lb) & 0x00200000u) != 0u && mem_rd16(BUF(PT_OFF)) == 0u &&
              mem_rd16(BUF(PT_OFF + 2u)) == (uint16_t)(10 - rows),
          "ten items: the vertical bar shown with the range 0..%d (%u)", 10 - rows,
          (unsigned)mem_rd16(BUF(PT_OFF + 2u)));
    r = w16_send(lb, 0x0407u, 8u, 0u);
    CHECK(r == 8 && w16_send(lb, 0x0409u, 0u, 0u) == 8 && w16_send(lb, 0x040Fu, 0u, 0u) == 9 - rows,
          "LB_SETCURSEL 8 scrolls it into view (top %d)", (int)w16_send(lb, 0x040Fu, 0u, 0u));
    r = w16_send(lb, 0x040Au, 8u, BUF(TEXT_OFF));
    mem_read_bytes(BUF(TEXT_OFF), text, 6u);
    CHECK(r == 5 && memcmp(text, "Kyoto", 6u) == 0, "LB_GETTEXT 8: \"Kyoto\" (%d)", (int)r);
    CHECK(w16_send(lb, 0x0419u, 8u, BUF(RECT_OFF)) == 1, "LB_GETITEMRECT 8");
    ir = rd_rect(BUF(RECT_OFF));
    CHECK(ir.l == 0 && ir.t == (rows - 1) * ih && ir.b == rows * ih,
          "item 8's rectangle: the last visible row (%d,%d,%d,%d)", ir.l, ir.t, ir.r, ir.b);
    w16_wnd_client_origin(lb, &ox, &oy);
    CHECK(screen_at((int)ox + 1, (int)oy + ir.t + 1) == w16_color_phys(NULL, 0x800000u),
          "the selection is drawn highlighted");
    n0 = g_nev;
    (void)w16_SetFocus(lb);
    tap(0x28u, -1);
    pump();
    CHECK(w16_send(lb, 0x0409u, 0u, 0u) == 9 && find_notify(a, 103u, 1u, n0) != NULL &&
              find_notify(a, 103u, 4u, n0) != NULL,
          "focus (LBN_SETFOCUS), Down: item 9 selected with LBN_SELCHANGE");
    tap(0x43u, 'c');
    pump();
    CHECK(w16_send(lb, 0x0409u, 0u, 0u) == 2 && w16_send(lb, 0x040Fu, 0u, 0u) == 2,
          "'c' selects Carthage, scrolled to the top of the view");
    n0 = g_nev;
    click(M_LBUTTONDOWN, (int)ox + 20, (int)oy + ih + 2);
    click(M_LBUTTONUP, (int)ox + 20, (int)oy + ih + 2);
    click(M_LBUTTONDOWN, (int)ox + 20, (int)oy + ih + 2);
    click(M_LBUTTONUP, (int)ox + 20, (int)oy + ih + 2);
    pump();
    CHECK(w16_send(lb, 0x0409u, 0u, 0u) == 3 && find_notify(a, 103u, 2u, n0) != NULL,
          "a double click on the second visible row: Delhi with LBN_DBLCLK");
    CHECK(find_ev(a, 0x0019u, 0) != NULL, "the parent gets WM_CTLCOLOR");
    for (k = 0; k < g_nev && !(g_ev[k].hwnd == a && g_ev[k].msg == 0x0019u && (g_ev[k].lp >> 16) == 2u); k++) {
    }
    CHECK(k < g_nev, "with CTLCOLOR_LISTBOX");
    /* the Civilopedia's style: LBS_SORT | LBS_MULTICOLUMN | WS_HSCROLL */
    mc = lb_create(0x50900203u, 170, 10, 200, 100, a, 104u);
    (void)w16_send(mc, 0x0416u, 60u, 0u);
    (void)lb_add(mc, "Delta");
    (void)lb_add(mc, "alpha");
    (void)lb_add(mc, "Charlie");
    (void)lb_add(mc, "bravo");
    r = w16_send(mc, 0x040Au, 0u, BUF(TEXT_OFF));
    mem_read_bytes(BUF(TEXT_OFF), text, 6u);
    ok = r == 5 && memcmp(text, "alpha", 6u) == 0;
    r = w16_send(mc, 0x040Au, 3u, BUF(TEXT_OFF));
    mem_read_bytes(BUF(TEXT_OFF), text, 6u);
    CHECK(ok && r == 5 && memcmp(text, "Delta", 6u) == 0 && (w16_wnd_style(mc) & 0x00100000u) == 0u,
          "LBS_SORT without case: alpha first, Delta last; four items fit: no horizontal bar");
    for (k = 0; k < 40; k++) {
        (void)lb_add(mc, names[k % 10]);
    }
    CHECK((w16_wnd_style(mc) & 0x00100000u) != 0u, "44 items in 60-pixel columns: the horizontal bar shown");
    /* F17 (RV4 P47-D1): the partly visible fourth column (client 198 pixels) */
    for (k = 0; k < 44; k++) {
        (void)w16_send(mc, 0x0419u, (uint16_t)k, BUF(RECT_OFF));
        ir = rd_rect(BUF(RECT_OFF));
        if (ir.l == 180 && ir.t == 0) {
            break;
        }
    }
    w16_wnd_client_origin(mc, &ox, &oy);
    click(M_LBUTTONDOWN, (int)ox + 185, (int)oy + 2);
    click(M_LBUTTONUP, (int)ox + 185, (int)oy + 2);
    pump();
    CHECK(k < 44 && w16_send(mc, 0x0409u, 0u, 0u) == k,
          "a click on the partly visible fourth column selects its item %d (F17; got %d)", k,
          (int)w16_send(mc, 0x0409u, 0u, 0u));
    /* F17 (RV4 P47-R1): the parent destroys the list box in WM_CTLCOLOR while LB_DELETESTRING
     * repaints it; the count after the removal is still returned */
    g_kill_on_ctlcolor = lb;
    r = w16_send(lb, 0x0403u, 0u, 0u);
    CHECK(r == 9 && !w16_wnd_is_window(lb) && g_kill_on_ctlcolor == 0u,
          "a list box destroyed during LB_DELETESTRING's repaint: 9 returned, no use of its state (%d)",
          (int)r);
    g_kill_on_ctlcolor = 0u;
    /* an SS_CENTER static (DIALOG 666's) */
    put_str(CLS_OFF, "STATIC");
    put_str(TITLE_OFF, "Converting");
    st = w16_CreateWindow(BUF(CLS_OFF), BUF(TITLE_OFF), 0x50020001u, 10, 200, 200, 20, a, 105u, HINST, PARAM);
    put_str(TITLE_OFF, "Title");
    CHECK(st != 0u, "an SS_CENTER static is created");
    /* CreateDIBitmap: a 4 x 2 8-bit BI_RGB DIB with two colours, bottom-up */
    mem_fill(BUF(TEXT_OFF), 0u, 64u);
    mem_wr32(BUF(TEXT_OFF), 40u);
    mem_wr32(BUF(TEXT_OFF + 4u), 4u);
    mem_wr32(BUF(TEXT_OFF + 8u), 2u);
    mem_wr16(BUF(TEXT_OFF + 12u), 1u);
    mem_wr16(BUF(TEXT_OFF + 14u), 8u);
    mem_wr32(BUF(TEXT_OFF + 32u), 2u);                      /* biClrUsed */
    mem_wr32(BUF(TEXT_OFF + 40u), 0x000000FFu);             /* entry 0: blue (B, G, R, 0) */
    mem_wr32(BUF(TEXT_OFF + 44u), 0x00FF0000u);             /* entry 1: red */
    mem_wr32(BUF(TEXT_OFF + 48u), 0x00000000u);             /* bottom row: 0 0 0 0 */
    mem_wr32(BUF(TEXT_OFF + 52u), 0x01010101u);             /* top row: 1 1 1 1 */
    hbm = w16_CreateDIBitmap(0u, BUF(TEXT_OFF), 4u, BUF(TEXT_OFF + 48u), BUF(TEXT_OFF), 0u);
    CHECK(hbm != 0u && w16_GetBitmapBits(hbm, 8, BUF(RECT_OFF)) == 8 &&
              mem_rd8(BUF(RECT_OFF)) == w16_color_phys(NULL, 0x0000FFu) &&
              mem_rd8(BUF(RECT_OFF + 4u)) == w16_color_phys(NULL, 0xFF0000u),
          "CreateDIBitmap: the top row red, the bottom row blue (bottom-up DIB)");
    (void)w16_DeleteObject(hbm);
}

/* ---- RV4 P47-R2: frames painted over by a parent without WS_CLIPCHILDREN ------------------------ */

#define S_CLIPCHILDREN 0x02000000u

/* the screen pixels of window h's non-client area (its rectangle less its client area), row by
 * row into out (at most max); returns their number */
static int nc_pixels(uint16_t h, uint8_t *out, int max)
{
    W16Rect wr;
    int32_t ox;
    int32_t oy;
    int32_t cw;
    int32_t ch;
    int n = 0;
    int x;
    int y;
    if (!w16_wnd_window_rect(h, &wr)) {
        return 0;
    }
    w16_wnd_client_origin(h, &ox, &oy);
    w16_wnd_client_size(h, &cw, &ch);
    for (y = wr.t; y < wr.b; y++) {
        for (x = wr.l; x < wr.r; x++) {
            if (x >= ox && x < ox + cw && y >= oy && y < oy + ch) {
                continue;
            }
            if (n < max) {
                out[n] = screen_at(x, y);
            }
            n++;
        }
    }
    return n;
}

static int nc_count(uint16_t h, uint8_t v)
{
    static uint8_t px[8192];
    int n = nc_pixels(h, px, (int)sizeof px);
    int k;
    int c = 0;
    for (k = 0; k < n && k < (int)sizeof px; k++) {
        c += px[k] == v;
    }
    return c;
}

/* the pixels of value v in a screen rectangle */
static int rect_count(const W16Rect *r, uint8_t v)
{
    return count_px(r->l, r->t, r->r, r->b, v);
}

static void test_p47r2(void)
{
    static const char *const names[10] = { "Athens", "Babylon", "Carthage", "Delhi", "Egypt",
                                           "Figaro", "Gaul", "Hellas", "Kyoto", "Lima" };
    static const uint16_t k_nc_first[3] = { M_PAINT, M_NCPAINT, M_ERASEBKGND };
    static const uint16_t k_no_nc[2] = { M_PAINT, M_ERASEBKGND };
    static uint8_t before[8192];
    static uint8_t now[8192];
    static uint8_t before_mc[8192];
    uint8_t black;
    uint16_t p;
    uint16_t lb;
    uint16_t lb2;
    uint16_t mc;
    uint16_t q;
    uint16_t c;
    W16ScrollParts sp;
    int n;
    int n2;
    int nmc;
    int k;
    int ok;
    int n0;
    fresh();
    black = w16_color_phys(NULL, 0x000000u);
    g_fill_brush = w16_CreateSolidBrush(0x008000u);     /* green: the "snapshot" */
    g_fill_v = w16_color_phys(NULL, 0x008000u);
    g_fill_probe = 0u;
    g_fill_nc = 0;
    /* a dialog-like parent shown and not yet painted (its whole client area needs painting), as
     * GR_DialogOpen leaves DIALOG 131; its list (Find City's style) filled past a page: the bar
     * appears synchronously; a second list whose three items fit */
    p = create(S_POPUP | S_VISIBLE, 0, 0, 400, 300, 0u, 0u);
    lb = lb_create(0x50A00001u, 10, 10, 150, 98, p, 103u);  /* WS_BORDER | WS_VSCROLL | LBS_NOTIFY */
    for (k = 0; k < 10; k++) {
        (void)lb_add(lb, names[k]);
    }
    lb2 = lb_create(0x50A00001u, 200, 10, 150, 98, p, 105u);
    for (k = 0; k < 3; k++) {
        (void)lb_add(lb2, names[k]);
    }
    n = nc_pixels(lb, before, (int)sizeof before);
    CHECK((w16_wnd_style(lb) & 0x00200000u) != 0u && n > 0 && n <= (int)sizeof before &&
              nc_count(lb, g_fill_v) == 0,
          "P47-R2 setup: ten items, the vertical bar shown and drawn at once (%d frame pixels)", n);
    g_fill_paint = p;
    g_fill_probe = lb;
    pump();
    n2 = nc_pixels(lb, now, (int)sizeof now);
    CHECK(g_fill_nc > 0, "P47-R2: the parent's WM_PAINT (no WS_CLIPCHILDREN) painted over the list's "
          "frame (%d pixels of the fill there after its EndPaint)", g_fill_nc);
    CHECK(n2 == n && memcmp(before, now, (size_t)n) == 0 && nc_count(lb, g_fill_v) == 0,
          "P47-R2 (1): after the paint cycle the list's border and vertical bar are drawn again, "
          "pixel for pixel as before the parent's paint");
    ok = w16_wnd_scroll_bar(lb, 1, &sp) == 1;
    CHECK(ok && rect_count(&sp.a1, black) > 0 && rect_count(&sp.a2, black) > 0 &&
              rect_count(&sp.thumb, black) > 0,
          "P47-R2 (1): the bar's arrows (black triangles) and thumb are present");
    {
        W16Rect wr;
        (void)w16_wnd_window_rect(lb, &wr);
        CHECK(screen_at(wr.l, wr.t) == black && screen_at(wr.r - 1, wr.b - 1) == black &&
                  screen_at(wr.l, (wr.t + wr.b) / 2) == black,
              "P47-R2 (1): the list's border is black");
    }
    CHECK((w16_wnd_style(lb2) & 0x00200000u) == 0u && nc_count(lb2, g_fill_v) == 0 &&
              nc_count(lb2, black) == nc_pixels(lb2, now, (int)sizeof now),
          "P47-R2 (2): three items fit: no bar, the frame is the black border only (%d of %d)",
          nc_count(lb2, black), nc_pixels(lb2, now, (int)sizeof now));
    /* (3) the Civilopedia's hide and show around a selection (1098:1C72, 1C8F): the hidden list's
     * rectangle needs painting in the parent; shown again, the parent paints over it first */
    (void)w16_ShowWindow(lb, 0);
    (void)w16_ShowWindow(lb, 5);
    g_fill_nc = 0;
    pump();
    n2 = nc_pixels(lb, now, (int)sizeof now);
    CHECK(g_fill_nc > 0 && n2 == n && memcmp(before, now, (size_t)n) == 0,
          "P47-R2 (3): hidden and shown again, the list's border and bar are back after the parent's "
          "paint (%d pixels painted over)", g_fill_nc);
    /* (4) the Civilopedia's list: created hidden (0x40900203), filled with more columns than fit,
     * shown while the parent's client area needs painting */
    mc = lb_create(0x40900203u, 10, 150, 200, 100, p, 104u);
    (void)w16_send(mc, 0x0416u, 60u, 0u);
    for (k = 0; k < 44; k++) {
        (void)lb_add(mc, names[k % 10]);
    }
    w16_InvalidateRect(p, 0u, 1);
    (void)w16_ShowWindow(mc, 5);
    nmc = nc_pixels(mc, before_mc, (int)sizeof before_mc);
    g_fill_probe = mc;
    g_fill_nc = 0;
    pump();
    n2 = nc_pixels(mc, now, (int)sizeof now);
    ok = w16_wnd_scroll_bar(mc, 0, &sp) == 1;
    CHECK((w16_wnd_style(mc) & 0x00100000u) != 0u && g_fill_nc > 0 && n2 == nmc &&
              memcmp(before_mc, now, (size_t)nmc) == 0 && nc_count(mc, g_fill_v) == 0,
          "P47-R2 (4): a multicolumn list shown under the parent's paint: its border and horizontal "
          "bar are back (%d pixels painted over)", g_fill_nc);
    CHECK(ok && rect_count(&sp.a1, black) > 0 && rect_count(&sp.a2, black) > 0 &&
              rect_count(&sp.thumb, black) > 0,
          "P47-R2 (4): the horizontal bar's arrows and thumb are present");
    g_fill_paint = 0u;
    g_fill_probe = 0u;
    /* (5) the messages: a bordered child of the test class under a parent without
     * WS_CLIPCHILDREN gets WM_NCPAINT from its BeginPaint, before WM_ERASEBKGND, after the parent
     * painted over its frame; not when the parent painted only away from the frame */
    fresh();
    black = w16_color_phys(NULL, 0x000000u);
    g_fill_brush = w16_CreateSolidBrush(0x008000u);
    g_fill_v = w16_color_phys(NULL, 0x008000u);
    q = create(S_POPUP | S_VISIBLE, 0, 0, 300, 200, 0u, 0u);
    c = create(S_CHILD | S_VISIBLE | S_BORDER, 20, 20, 100, 60, q, 1u);
    pump();
    g_fill_paint = q;
    g_fill_probe = c;
    g_fill_nc = 0;
    n0 = g_nev;
    w16_InvalidateRect(q, 0u, 1);
    pump();
    CHECK(g_fill_nc > 0 && seq_is(c, n0, k_nc_first, 3) && nc_count(c, g_fill_v) == 0 &&
              nc_count(c, black) == nc_pixels(c, now, (int)sizeof now),
          "P47-R2 (5): the child's WM_PAINT: WM_NCPAINT, then WM_ERASEBKGND; its border is black again");
    n0 = g_nev;
    {
        vptr_t rc = BUF(RECT_OFF);                /* (200,120)-(280,180): away from the child */
        mem_wr16(rc, 200u);
        mem_wr16(fp_add(rc, 2u), 120u);
        mem_wr16(fp_add(rc, 4u), 280u);
        mem_wr16(fp_add(rc, 6u), 180u);
        w16_InvalidateRect(q, rc, 1);
        pump();
        mem_wr16(rc, 40u);                        /* (40,40)-(80,60): inside the child's client */
        mem_wr16(fp_add(rc, 2u), 40u);
        mem_wr16(fp_add(rc, 4u), 80u);
        mem_wr16(fp_add(rc, 6u), 60u);
        w16_InvalidateRect(q, rc, 1);
        pump();
    }
    CHECK(seq_is(c, n0, k_no_nc, 2),
          "P47-R2 (5): the parent painting away from the frame, or inside the child's client area "
          "only, leaves the frame alone (the child: WM_PAINT, WM_ERASEBKGND)");
    /* (6) a parent with WS_CLIPCHILDREN is unchanged: its paint leaves the child, which gets no
     * WM_NCPAINT from its BeginPaint */
    fresh();
    black = w16_color_phys(NULL, 0x000000u);
    g_fill_brush = w16_CreateSolidBrush(0x008000u);
    g_fill_v = w16_color_phys(NULL, 0x008000u);
    q = create(S_POPUP | S_VISIBLE | S_CLIPCHILDREN, 0, 0, 300, 200, 0u, 0u);
    c = create(S_CHILD | S_VISIBLE | S_BORDER, 20, 20, 100, 60, q, 1u);
    pump();
    g_fill_paint = q;
    g_fill_probe = c;
    g_fill_nc = -1;
    w16_InvalidateRect(q, 0u, 1);
    w16_InvalidateRect(c, 0u, 1);
    n0 = g_nev;
    pump();
    CHECK(g_fill_nc == 0 && seq_is(c, n0, k_no_nc, 2) &&
              nc_count(c, black) == nc_pixels(c, now, (int)sizeof now),
          "P47-R2 (6): WS_CLIPCHILDREN: the parent's paint leaves the child's frame, and the child's "
          "WM_PAINT has no WM_NCPAINT");
    g_fill_paint = 0u;
    g_fill_probe = 0u;
}

/* ---- P47b: the review findings 1, 2 and 9 of P47-R2 ---------------------------------------------- */

/* messages of window h logged from event `from` on */
static int ev_any(uint16_t h, int from)
{
    int n = 0;
    int i;
    for (i = from; i < g_nev; i++) {
        n += g_ev[i].hwnd == h;
    }
    return n;
}

static void test_p47b(void)
{
    static const uint16_t k_nc_first[3] = { M_PAINT, M_NCPAINT, M_ERASEBKGND };
    static uint8_t px[8192];
    uint8_t black;
    uint16_t m;
    uint16_t d;
    uint16_t lower;
    uint16_t pop;
    uint16_t c;
    uint16_t q;
    uint16_t g;
    W16ScrollParts sp;
    uint64_t t;
    int n0;
    int ok;
    /* (1) finding 1, the mechanism (queue.c's undispatched-WM_PAINT rule): a "map" window with an
     * update region below a "dialog"; a loop that removes messages and dispatches only the
     * dialog's (RunListBoxDialog 1098:1BEE through IsDialogMessage) gets the map's WM_PAINT again
     * and again: the first time at no cost, then as an idle poll; input comes first; once the
     * WM_PAINT is dispatched (validated), the next one is new again */
    fresh();
    m = create(S_POPUP | S_VISIBLE, 0, 0, 640, 480, 0u, 0u);
    d = create(S_POPUP | S_VISIBLE | S_DLGFRAME, 200, 150, 240, 180, 0u, 0u);
    pump();
    w16_InvalidateRect(m, 0u, 1);             /* as the game screen's change leaves a window */
    n0 = g_nev;
    t = w16_clock_us();
    ok = peek(0u, 0u) && mhwnd() == m && mmsg() == M_PAINT && w16_clock_us() == t;
    CHECK(ok, "P47b (1): the map window's WM_PAINT, not dispatched: no cost");
    ok = peek(0u, 0u) && mhwnd() == m && mmsg() == M_PAINT && w16_clock_us() == t + W16_COST_PEEK_FALSE_US;
    CHECK(ok, "P47b (1): the same WM_PAINT again: an idle poll (%llu us)",
          (unsigned long long)(w16_clock_us() - t));
    (void)w16_queue_post_input(d, 0x0100u, 0x0Du, 0x001C0001u, 0, 0);
    ok = peek(0u, 0u) && mhwnd() == d && mmsg() == 0x0100u &&
         w16_clock_us() == t + W16_COST_PEEK_FALSE_US;
    CHECK(ok, "P47b (1): a key for the dialog comes first (the dialog still answers)");
    (void)w16_DispatchMessage(BUF(MSG_OFF));
    ok = peek(0u, 0u) && mhwnd() == m && mmsg() == M_PAINT &&
         w16_clock_us() == t + 2u * W16_COST_PEEK_FALSE_US && ev_count(m, M_PAINT, n0) == 0;
    CHECK(ok, "P47b (1): then the map's WM_PAINT again, still an idle poll; the map got no WM_PAINT");
    /* MenuZ's loop (1220:0AC0) polls its key pump between: time passes there, so the WM_PAINT it
     * passes on comes again at no cost, as before P47b */
    ok = !peek(0x0100u, 0x0108u);
    t = w16_clock_us();
    ok = ok && peek(0u, 0u) && mhwnd() == m && mmsg() == M_PAINT && w16_clock_us() == t;
    CHECK(ok, "P47b (1): with a FALSE key-range PeekMessage between, the WM_PAINT again at no cost");
    (void)w16_DispatchMessage(BUF(MSG_OFF));   /* the dialog closed: the main loop dispatches it */
    t = w16_clock_us();
    CHECK(ev_count(m, M_PAINT, n0) == 1 && !peek(0u, 0u) && w16_clock_us() == t + W16_COST_PEEK_FALSE_US,
          "P47b (1): dispatched, the map painted, no WM_PAINT left");
    w16_InvalidateRect(m, 0u, 1);
    t = w16_clock_us();
    ok = peek(0u, 0u) && mhwnd() == m && w16_clock_us() == t;
    CHECK(ok, "P47b (1): invalidated again after its paint: a new WM_PAINT, no cost");
    (void)w16_DispatchMessage(BUF(MSG_OFF));
    /* (2) finding 2, rule 2 (REPAINT_FRAME): a bordered child with a vertical bar in a popup above
     * a lower top-level window; SetScrollRange hides and shows the bar: the child repaints its
     * frame and client area, and neither the popup nor the lower window gets a message or an
     * update region (before P47-R2, the old rectangle was exposed in both) */
    fresh();
    black = w16_color_phys(NULL, 0x000000u);
    lower = create(S_POPUP | S_VISIBLE, 0, 0, 400, 300, 0u, 0u);
    pop = create(S_POPUP | S_VISIBLE, 50, 50, 300, 200, 0u, 0u);
    c = create(S_CHILD | S_VISIBLE | S_BORDER | 0x00200000u, 20, 20, 120, 100, pop, 1u);
    pump();
    n0 = g_nev;
    w16_SetScrollRange(c, 1, 0, 0, 1);       /* SB_VERT, an empty range: the bar is hidden */
    pump();
    CHECK((w16_wnd_style(c) & 0x00200000u) == 0u && ev_count(c, M_NCPAINT, n0) == 1 &&
              ev_count(c, M_SIZE, n0) == 1 && ev_count(c, M_PAINT, n0) == 1 &&
              nc_count(c, black) == nc_pixels(c, px, (int)sizeof px),
          "P47b (2): SetScrollRange hides the bar: the child's frame (the border only) and client "
          "area repaint (WM_NCPAINT, WM_SIZE, WM_PAINT)");
    CHECK(ev_any(pop, n0) == 0 && ev_any(lower, n0) == 0,
          "P47b (2): neither the parent popup nor the window below gets a message (%d, %d)",
          ev_any(pop, n0), ev_any(lower, n0));
    n0 = g_nev;
    w16_SetScrollRange(c, 1, 0, 10, 1);      /* shown again */
    ok = !peek(M_PAINT, M_PAINT) || mhwnd() == c;
    if (ok && mmsg() == M_PAINT) {
        (void)w16_DispatchMessage(BUF(MSG_OFF));
    }
    pump();
    CHECK(ok && (w16_wnd_style(c) & 0x00200000u) != 0u && w16_wnd_scroll_bar(c, 1, &sp) == 1 &&
              rect_count(&sp.a1, black) > 0 && rect_count(&sp.a2, black) > 0 &&
              ev_any(pop, n0) == 0 && ev_any(lower, n0) == 0,
          "P47b (2): shown again: the bar is drawn, the only WM_PAINT is the child's, and the popup "
          "and the lower window get no message");
    /* (3) finding 9: a bordered grandchild under a child with WS_CLIPCHILDREN, all under a parent
     * without it: the parent's paint covers the grandchild's frame (its DC does not clip its
     * descendants) and the mark reaches the grandchild, whose BeginPaint sends WM_NCPAINT first */
    fresh();
    black = w16_color_phys(NULL, 0x000000u);
    g_fill_brush = w16_CreateSolidBrush(0x008000u);
    g_fill_v = w16_color_phys(NULL, 0x008000u);
    q = create(S_POPUP | S_VISIBLE, 0, 0, 300, 200, 0u, 0u);
    c = create(S_CHILD | S_VISIBLE | S_CLIPCHILDREN, 10, 10, 220, 160, q, 1u);
    g = create(S_CHILD | S_VISIBLE | S_BORDER, 20, 20, 100, 60, c, 2u);
    pump();
    g_fill_paint = q;
    g_fill_probe = g;
    g_fill_nc = 0;
    w16_InvalidateRect(q, 0u, 1);
    n0 = g_nev;
    pump();
    CHECK(g_fill_nc > 0 && seq_is(g, n0, k_nc_first, 3) && nc_count(g, g_fill_v) == 0 &&
              nc_count(g, black) == nc_pixels(g, px, (int)sizeof px),
          "P47b (3): the grandchild's frame painted over by the grandparent is drawn again (WM_PAINT, "
          "WM_NCPAINT, WM_ERASEBKGND; %d pixels painted over)", g_fill_nc);
    /* (4) finding 9: a window destroyed by its own WM_NCPAINT inside BeginPaint: BeginPaint returns
     * 0, EndPaint finds no DC, nothing else happens */
    g_fill_probe = 0u;
    c = create(S_CHILD | S_VISIBLE | S_BORDER, 150, 20, 100, 60, q, 3u);
    pump();
    g_kill_on_ncpaint = c;
    w16_InvalidateRect(q, 0u, 1);
    n0 = g_nev;
    pump();
    CHECK(g_kill_on_ncpaint == 0u && !w16_wnd_is_window(c) && w16_wnd_is_window(q) &&
              ev_count(c, M_ERASEBKGND, n0) == 0 && ev_count(c, M_NCDESTROY, n0) == 1 &&
              !peek(M_PAINT, M_PAINT),
          "P47b (4): destroyed by its WM_NCPAINT in BeginPaint: no WM_ERASEBKGND, no WM_PAINT left");
    g_kill_on_ncpaint = 0u;
    g_fill_paint = 0u;
}

/* extension FCE (docs/ext-FCE-record.md): DIALOG 131 (Find City: Go To City 101, Cancel 102, LISTBOX 103, STATIC
 * 106; no control 2) with the focus on its list.  Windows 3.1's IsDialogMessage turns an Escape key press into
 * WM_COMMAND IDCANCEL (2) for the dialog and never into a character (the original's Escape, which the core's list
 * dialogs ignore); w16_dlg_post_char posts WM_CHAR 1Bh as input for the dialog itself, which IsDialogMessage
 * dispatches to the dialog's own procedure (where ListDialogSubclassProc cancels, 1098:1DA8), and refuses a dialog
 * with a control 2, a hidden or disabled dialog, a window that is no dialog of the manager and a control */
static int fce_char_count(uint16_t hwnd, int from)
{
    int n = 0;
    int i;
    for (i = from; i < g_nev; i++) {
        n += (hwnd == 0u || g_ev[i].hwnd == hwnd) && g_ev[i].msg == 0x0102u;
    }
    return n;
}

static void test_fce(void)
{
    uint16_t dlg;
    uint16_t lb;
    uint16_t c2;
    uint16_t top;
    int n0;
    int i;
    int ok;
    int handled;
    fresh();
    g_defdlg = 1;
    (void)reg_class("CIVDIALOG", 0u, 0x1E);
    dlg = w16_CreateDialog(HINST, (vptr_t)131u, 0u, DLG_CODE);
    lb = w16_GetDlgItem(dlg, 103);
    (void)w16_ShowWindow(dlg, 1);
    (void)w16_SetFocus(lb);
    pump();
    CHECK(dlg != 0u && lb != 0u && w16_GetDlgItem(dlg, 2) == 0u && w16_wnd_focus() == lb &&
              w16_wnd_active() == dlg,
          "FCE: DIALOG 131 shown and active, the focus on its list 103, no control 2 (focus %04X active %04X)",
          w16_wnd_focus(), w16_wnd_active());
    /* the original under Windows 3.1: the Escape key press in IsDialogMessage */
    n0 = g_nev;
    (void)w16_queue_post_input(0u, 0x0100u, 0x1Bu, 0x00010001u, 0, 0);
    ok = peek(0x0100u, 0x0108u) && mhwnd() == lb && mmsg() == 0x0100u && mwp() == 0x1Bu;
    handled = ok ? w16_IsDialogMessage(dlg, BUF(MSG_OFF)) : 0;
    i = ev_index(dlg, 0x0111u, n0);
    CHECK(ok && handled == 1 && i >= 0 && g_ev[i].wp == 2u && fce_char_count(0u, n0) == 0 && !peek(0x0100u, 0x0108u),
          "FCE: Windows 3.1's IsDialogMessage turns Escape into WM_COMMAND IDCANCEL (2) for the dialog, no "
          "character for the dialog or the list, none left in the queue");
    /* the helper: WM_CHAR 1Bh as input for the dialog itself */
    n0 = g_nev;
    CHECK(w16_dlg_post_char(dlg, 0x1Bu, 0x00010001u) == 0, "FCE: posted for DIALOG 131 (no control 2)");
    ok = peek(0x0100u, 0x0108u) && mhwnd() == dlg && mmsg() == 0x0102u && mwp() == 0x1Bu && mlp() == 0x00010001u;
    handled = ok ? w16_IsDialogMessage(dlg, BUF(MSG_OFF)) : 0;
    CHECK(ok && handled == 1 && fce_char_count(dlg, n0) == 1 && fce_char_count(lb, n0) == 0 &&
              ev_index(dlg, 0x0111u, n0) < 0 && !peek(0x0100u, 0x0108u),
          "FCE: the queued message is WM_CHAR 1Bh for the dialog (lParam 00010001), not its focus; IsDialogMessage "
          "dispatches it to the dialog's procedure (no WM_COMMAND), nothing left");
    /* refusals: nothing posted */
    c2 = create(S_CHILD | S_VISIBLE, 0, 0, 10, 10, dlg, 2u);
    CHECK(c2 != 0u && w16_dlg_post_char(dlg, 0x1Bu, 0x00010001u) == 1 && !peek(0x0100u, 0x0108u),
          "FCE: refused while the dialog has a control 2 (IsDialogMessage gives Escape to it)");
    (void)w16_DestroyWindow(c2);
    (void)w16_EnableWindow(dlg, 0);
    CHECK(w16_dlg_post_char(dlg, 0x1Bu, 0x00010001u) == 1 && !peek(0x0100u, 0x0108u), "FCE: refused for a disabled dialog");
    (void)w16_EnableWindow(dlg, 1);
    (void)w16_ShowWindow(dlg, 0);
    CHECK(w16_dlg_post_char(dlg, 0x1Bu, 0x00010001u) == 1 && !peek(0x0100u, 0x0108u), "FCE: refused for a hidden dialog");
    (void)w16_ShowWindow(dlg, 1);
    pump();
    top = create(S_POPUP | S_VISIBLE | S_CAPTION, 10, 10, 200, 100, 0u, 0u);
    pump();
    CHECK(w16_dlg_post_char(lb, 0x1Bu, 0x00010001u) == 1 && w16_dlg_post_char(top, 0x1Bu, 0x00010001u) == 1 &&
              w16_dlg_post_char(0u, 0x1Bu, 0x00010001u) == 1 && w16_dlg_post_char(0x7FFEu, 0x1Bu, 0x00010001u) == 1 &&
              !peek(0x0100u, 0x0108u),
          "FCE: refused for a control, a window that is no dialog of the manager, no window and an invalid handle");
    CHECK(w16_dlg_post_char(dlg, 0x1Bu, 0x00010001u) == 0 && peek(0x0100u, 0x0108u) && mhwnd() == dlg && mmsg() == 0x0102u,
          "FCE: an inactive dialog that is shown and enabled: posted (the caller chooses the dialog)");
    (void)w16_DestroyWindow(top);
    (void)w16_DestroyWindow(dlg);
    CHECK(w16_dlg_post_char(dlg, 0x1Bu, 0x00010001u) == 1 && !peek(0x0100u, 0x0108u), "FCE: refused for a destroyed dialog");
    g_defdlg = 0;
}

/* F17 (RV4 F16-R1): a WM_DESTROY handler destroys the next sibling */
static void test_review4(void)
{
    uint16_t p;
    uint16_t c1;
    uint16_t c2;
    uint16_t c3;
    fresh();
    p = create(S_POPUP | S_VISIBLE, 0, 0, 300, 200, 0u, 0u);
    c1 = create(S_CHILD | S_VISIBLE, 0, 0, 50, 50, p, 1u);
    c2 = create(S_CHILD | S_VISIBLE, 60, 0, 50, 50, p, 2u);
    c3 = create(S_CHILD | S_VISIBLE, 120, 0, 50, 50, p, 3u);
    pump();
    /* the first child in the list is destroyed first; its handler destroys the one after it */
    g_kill_on_destroy = w16_wnd_first_child(p);
    g_kill = w16_wnd_next(g_kill_on_destroy);
    CHECK(g_kill != 0u, "three children");
    CHECK(w16_DestroyWindow(p) == 1 && !w16_wnd_is_window(p) && !w16_wnd_is_window(c1) &&
              !w16_wnd_is_window(c2) && !w16_wnd_is_window(c3) && g_kill_on_destroy == 0u,
          "a child's WM_DESTROY destroys its next sibling while the parent is destroyed: all four "
          "windows gone");
    g_kill_on_destroy = 0u;
}

/* F16 (RV3 P45-D1, P46-D1) */
static void test_review3(void)
{
    static const uint16_t k_ret[2] = { 0x0Du, 0x0Du };
    uint16_t a;
    uint16_t c;
    int16_t r;
    fresh();
    a = create(S_POPUP | S_VISIBLE | S_CAPTION | S_SYSMENU | S_MINBOX, 50, 50, 200, 100, 0u, 0u);
    c = create(S_POPUP | S_VISIBLE | S_CAPTION | S_SYSMENU, 300, 50, 200, 100, 0u, 0u);
    pump();
    (void)w16_ShowWindow(a, 6);                          /* SW_MINIMIZE: the icon at (16,420) */
    pump();
    (void)w16_SetFocus(c);
    click(M_LBUTTONDOWN, 32, 436);
    click(M_LBUTTONUP, 32, 436);
    pump();
    CHECK(w16_wnd_active() == a && w16_wnd_focus() == 0u,
          "a click on an icon activates it and leaves no focus (active %04X focus %04X)",
          w16_wnd_active(), w16_wnd_focus());
    (void)w16_ShowWindow(a, 9);                          /* SW_RESTORE */
    pump();
    (void)w16_SetFocus(c);
    g_mb_tw = c;
    r = mb_run(w16_GetDesktopWindow(), "Floating point error", "civ.exe", 0x1010u, k_ret, 2, 0, 0);
    CHECK(r == 1 && g_mb_enabled == 0, "MB_SYSTEMMODAL owned by the desktop: IDOK (%d), the other "
          "top-level windows disabled while it is open (%d)", r, g_mb_enabled);
    CHECK(w16_IsWindowEnabled(a) && w16_IsWindowEnabled(c) && w16_wnd_focus() == c && w16_wnd_active() == c,
          "after: both windows enabled, the focus and activation back on the earlier window");
}

/* ---- OPT-DISPLAY-NATIVE-MENU (host.h) ---------------------------------------------------------------------- */
/* the back end's menu loop: what w16 has set up when it runs, one idle step (with a message posted to the window,
 * a key queued before it, optionally the window destroyed or the bars asked back), then the command chosen */
static uint16_t g_nm_hwnd;
static int g_nm_calls;
static int g_nm_mouse;
static int g_nm_ch;
static int g_nm_loop;
static int g_nm_capture;
static int g_nm_idle;
static int g_nm_flip;
static int g_nm_shown_in;
static int g_nm_destroy;
static uint16_t g_nm_result;
static int g_nm_keys;                                      /* the keys handed to the back end's loop */
static uint16_t g_nm_key_msg[4];
static uint16_t g_nm_key_vk[4];
static uint32_t g_nm_key_lp[4];

static void nm_key(uint16_t message, uint16_t vk, uint32_t lParam)
{
    if (g_nm_keys < 4) {
        g_nm_key_msg[g_nm_keys] = message;
        g_nm_key_vk[g_nm_keys] = vk;
        g_nm_key_lp[g_nm_keys] = lParam;
    }
    g_nm_keys++;
}

static uint16_t nm_track(int by_mouse, int ch)
{
    g_nm_calls++;
    g_nm_mouse = by_mouse;
    g_nm_ch = ch;
    g_nm_loop = w16_sys_loop_active();
    g_nm_capture = w16_wnd_capture() == g_nm_hwnd;
    (void)w16_queue_post(g_nm_hwnd, 0x0401u, 7u, 0u);
    (void)w16_queue_post_input(0u, 0x0100u, 0x41u, 0x001E0001u, 0, 0);
    (void)w16_queue_post_input(0u, 0x0102u, 0x61u, 0x001E0001u, 0, 0);
    (void)w16_queue_post_input(0u, 0x0101u, 0x41u, 0xC01E0001u, 0, 0);
    (void)w16_queue_post_input(0u, 0x0200u, 0u, 0u, 30, 30);
    if (g_nm_flip) {
        w16_native_menu_want(0);
    }
    if (g_nm_destroy) {
        (void)w16_DestroyWindow(g_nm_hwnd);
    }
    g_nm_idle = w16_native_menu_idle();
    g_nm_shown_in = w16_native_menu_shown();
    if (g_nm_flip) {
        w16_native_menu_want(1);
    }
    return g_nm_result;
}

static void test_native_menu(void)
{
    vptr_t wc = BUF(WC_OFF);
    uint16_t a;
    uint16_t b;
    uint16_t hm;
    uint16_t owner;
    uint16_t flags;
    uint16_t id;
    uint16_t hfile;
    uint32_t gen;
    uint32_t gen2;
    int pos;
    int i;
    char text[64];
    int n0;
    const Ev *e;
    W16Rect r;
    fresh();
    put_str(CLS_OFF, "MenuWnd");
    mem_fill(wc, 0u, 26u);
    mem_wr32(fp_add(wc, 2u), PROC_CODE);
    mem_wr16(fp_add(wc, 10u), HINST);
    mem_wr32(fp_add(wc, 18u), VM_PTR(0u, 128u));           /* lpszMenuName MAKEINTRESOURCE(128) */
    mem_wr32(fp_add(wc, 22u), BUF(CLS_OFF));
    (void)w16_RegisterClass(wc);
    put_str(CLS_OFF, "MenuWnd");
    a = w16_CreateWindow(BUF(CLS_OFF), BUF(TITLE_OFF), S_POPUP | S_VISIBLE, 0, 0, 400, 300, 0u, 0u, HINST, PARAM);
    pump();
    owner = w16_native_menu(&hm, &gen);
    CHECK(a != 0u && w16_GetMenu(a) != 0u && owner == 0u && hm == 0u, "not asked: no owner (%04X)", owner);
    /* asked while a window holds the capture: it waits */
    (void)w16_SetCapture(a);
    w16_native_menu_want(1);
    pump();
    w16_GetClientRect(a, BUF(RECT_OFF));
    r = rd_rect(BUF(RECT_OFF));
    CHECK(rect_is(&r, 0, 0, 400, 300 - 18) && w16_native_menu(&hm, &gen) == 0u,
          "asked while the capture is held: the bar stays (%d %d %d %d)", r.l, r.t, r.r, r.b);
    (void)w16_ReleaseCapture();
    n0 = g_nev;
    pump();
    w16_GetClientRect(a, BUF(RECT_OFF));
    r = rd_rect(BUF(RECT_OFF));
    CHECK(rect_is(&r, 0, 0, 400, 300), "after the release: the bar hidden, the client grows by it (%d %d %d %d)",
          r.l, r.t, r.r, r.b);
    e = find_ev(a, M_SIZE, n0);
    CHECK(e != NULL && e->lp == ((300u << 16) | 400u), "WM_SIZE(400, 300), as SetMenu gives in Windows 3.1");
    CHECK(hit_at(a, 20, 8) == 1, "no bar to hit: HTCLIENT where the bar was");
    owner = w16_native_menu(&hm, &gen);
    CHECK(owner == a && hm == w16_GetMenu(a), "the owner and its menu: %04X %04X", owner, hm);
    /* the items */
    CHECK(w16_native_menu_item(hm, 0, &flags, &hfile, text, (int)sizeof text) == 1 && strcmp(text, "&File") == 0 &&
              (flags & 0x10u) != 0u && hfile == (uint16_t)w16_menu_item_id(hm, 0u),
          "position 0: the File popup (%s, flags %04X, handle %04X)", text, flags, hfile);
    CHECK(w16_native_menu_item(hm, 8, &flags, &id, text, (int)sizeof text) == 0 &&
              w16_native_menu_item(hm, -1, &flags, &id, text, (int)sizeof text) == 0 &&
              w16_native_menu_item(0x7777u, 0, &flags, &id, text, (int)sizeof text) == 0,
          "past the last item, a negative position, no such menu: 0");
    for (pos = 0; w16_native_menu_item(hfile, pos, &flags, &id, text, (int)sizeof text) == 1 && id != 101u; pos++) {
    }
    CHECK(id == 101u && strcmp(text, "&Save Game\tCtrl+S") == 0 && (flags & 0x11u) == 0u,
          "File's Save Game at %d: command 101, its tab and accelerator as written (%s)", pos, text);
    CHECK(w16_native_menu_item(hfile, pos, &flags, &id, text, 6) == 1 && strcmp(text, "&Save") == 0,
          "the text cut to max - 1 bytes: \"%s\"", text);
    /* the generation: a real change only */
    (void)w16_EnableMenuItem(hm, 101u, 0x0000u);
    (void)w16_CheckMenuItem(hm, 105u, 0x0000u);
    CHECK(w16_native_menu(&hm, &gen2) == a && gen2 == gen,
          "EnableMenuItem, CheckMenuItem to the same state: the same generation");
    (void)w16_EnableMenuItem(hm, 101u, 0x0001u);
    CHECK(w16_native_menu(&hm, &gen2) == a && gen2 != gen, "MF_GRAYED: a new generation");
    (void)w16_EnableMenuItem(hm, 101u, 0x0000u);
    put_str(TEXT_OFF, "Show &Units\tT");
    gen = gen2;
    (void)w16_ModifyMenu(hm, 316u, 0u, 316u, BUF(TEXT_OFF));
    CHECK(w16_native_menu(&hm, &gen2) == a && gen2 != gen, "ModifyMenu: a new generation");
    /* the keyboard (Alt): the back end's loop where w16's would run */
    w16_native_menu_track_fn = nm_track;
    w16_native_menu_key_fn = nm_key;
    g_nm_keys = 0;
    g_nm_hwnd = a;
    g_nm_calls = 0;
    g_nm_result = 101u;
    g_nm_flip = 1;
    n0 = g_nev;
    (void)w16_menu_syscommand(a, 0xF100u, 0u);
    e = find_ev(a, M_INITMENU, n0);
    CHECK(g_nm_calls == 1 && g_nm_mouse == 0 && g_nm_ch == 0 && e != NULL && e->wp == hm,
          "Alt (SC_KEYMENU 0): WM_INITMENU(the menu), then the back end's loop from the keyboard (%d)", g_nm_calls);
    CHECK(g_nm_loop && g_nm_capture, "meanwhile w16's system loop runs and the window holds the capture");
    e = find_ev(a, 0x0401u, n0);
    CHECK(g_nm_idle == 1 && e != NULL && e->wp == 7u && ev_count(a, 0x0100u, n0) == 0 &&
              ev_count(a, 0x0101u, n0) == 0 && ev_count(a, 0x0102u, n0) == 0 && ev_count(a, 0x0200u, n0) == 0,
          "the idle step: a posted message dispatched, the input queued before not (the menu's)");
    CHECK(g_nm_keys == 2 && g_nm_key_msg[0] == 0x0100u && g_nm_key_vk[0] == 0x41u &&
              g_nm_key_lp[0] == 0x001E0001u && g_nm_key_msg[1] == 0x0101u && g_nm_key_vk[1] == 0x41u &&
              g_nm_key_lp[1] == 0xC01E0001u,
          "the keys queued before: the press and the release to the back end's loop, in order; the character and "
          "the mouse not (%d)", g_nm_keys);
    w16_native_menu_key_fn = NULL;
    CHECK(g_nm_shown_in == 1, "the bars asked back during the loop: not applied while it runs");
    CHECK(w16_wnd_capture() == 0u && !w16_sys_loop_active(), "after: the capture released, the loop ended");
    e = find_ev(a, M_MENUSELECT, n0);
    CHECK(e != NULL && e->wp == 0u && e->lp == 0x0000FFFFu, "WM_MENUSELECT(0, 0xFFFF) at the end");
    n0 = g_nev;
    pump();
    e = find_ev(a, M_COMMAND, n0);
    CHECK(e != NULL && e->wp == 101u && e->lp == 0u && ev_count(a, M_COMMAND, n0) == 1,
          "the command chosen: WM_COMMAND(101, 0) posted once, as w16's own menu posts it");
    g_nm_flip = 0;
    (void)w16_menu_syscommand(a, 0xF100u, 'f');
    CHECK(g_nm_calls == 2 && g_nm_ch == 'f', "Alt+F: the character to the back end (%d)", g_nm_ch);
    pump();
    /* grayed, no such item, nothing chosen: nothing posted */
    (void)w16_EnableMenuItem(hm, 101u, 0x0001u);
    n0 = g_nev;
    (void)w16_menu_syscommand(a, 0xF100u, 0u);
    g_nm_result = 999u;
    (void)w16_menu_syscommand(a, 0xF100u, 0u);
    g_nm_result = 0u;
    (void)w16_menu_syscommand(a, 0xF100u, 0u);
    pump();
    CHECK(g_nm_calls == 5 && ev_count(a, M_COMMAND, n0) == 0, "a grayed item, no such item, none: nothing posted");
    (void)w16_EnableMenuItem(hm, 101u, 0x0000u);
    /* Alt+Space: the window's system menu is w16's; this window has none, so the bar's loop (w16's on_sys rule) */
    (void)w16_menu_syscommand(a, 0xF100u, 0x20u);
    CHECK(g_nm_calls == 6 && g_nm_ch == 0x20, "this window has no system menu: Alt+Space to the bar's loop too");
    /* the mouse: a click on the native bar goes to the window as WM_SYSCOMMAND(SC_MOUSEMENU | HTMENU) */
    n0 = g_nev;
    CHECK(w16_native_menu_click() == 1, "a click on the bar: posted");
    pump();
    e = find_ev(a, M_SYSCOMMAND, n0);
    CHECK(e != NULL && e->wp == 0xF095u && g_nm_calls == 7 && g_nm_mouse == 1 && g_nm_ch == 0,
          "WM_SYSCOMMAND(SC_MOUSEMENU | HTMENU) to the window, its DefWindowProc runs the back end's loop by mouse");
    (void)w16_EnableWindow(a, 0);
    CHECK(w16_native_menu_click() == 0, "a disabled window (a modal dialog's owner) takes no click");
    (void)w16_EnableWindow(a, 1);
    /* no track function: nothing */
    w16_native_menu_track_fn = NULL;
    n0 = g_nev;
    (void)w16_menu_syscommand(a, 0xF100u, 0u);
    CHECK(g_nm_calls == 7 && find_ev(a, M_INITMENU, n0) == NULL && !w16_sys_loop_active(),
          "no back end's loop: nothing");
    /* the window destroyed during the loop: the idle step ends it, nothing posted */
    w16_native_menu_track_fn = nm_track;
    put_str(CLS_OFF, "MenuWnd");
    b = w16_CreateWindow(BUF(CLS_OFF), BUF(TITLE_OFF), S_POPUP | S_VISIBLE, 20, 20, 200, 100, 0u, 0u, HINST, PARAM);
    w16_GetClientRect(b, BUF(RECT_OFF));
    r = rd_rect(BUF(RECT_OFF));
    CHECK(b != 0u && rect_is(&r, 0, 0, 200, 100), "a window made while the bars are hidden: no bar (%d %d %d %d)",
          r.l, r.t, r.r, r.b);
    g_nm_hwnd = b;
    g_nm_result = 101u;
    g_nm_destroy = 1;
    n0 = g_nev;
    (void)w16_menu_syscommand(b, 0xF100u, 0u);
    g_nm_destroy = 0;
    pump();
    CHECK(g_nm_calls == 8 && g_nm_idle == 0 && !w16_wnd_is_window(b) && !w16_sys_loop_active() &&
              w16_wnd_capture() == 0u && ev_count(b, M_COMMAND, n0) == 0,
          "destroyed during the loop: the idle step ends it, no capture, nothing posted");
    g_nm_hwnd = a;
    /* back */
    w16_native_menu_want(0);
    n0 = g_nev;
    pump();
    w16_GetClientRect(a, BUF(RECT_OFF));
    r = rd_rect(BUF(RECT_OFF));
    e = find_ev(a, M_SIZE, n0);
    CHECK(rect_is(&r, 0, 0, 400, 300 - 18) && e != NULL && e->lp == ((282u << 16) | 400u) &&
              w16_native_menu(&hm, &gen) == 0u && hit_at(a, 20, 8) == 5 && w16_native_menu_click() == 0,
          "asked back: the bar again (%d %d %d %d), WM_SIZE, no owner, HTMENU, no click", r.l, r.t, r.r, r.b);
    (void)w16_SetTimer(a, 9u, 2000u, 0u);                 /* watchdog: Escapes after 2 s idle */
    tap(0x1Bu, -1);                                        /* w16's menu loop ends at its first key */
    n0 = g_nev;
    i = g_nm_calls;
    (void)w16_menu_syscommand(a, 0xF100u, 0u);
    CHECK(g_nm_calls == i && find_ev(a, M_INITMENU, n0) != NULL,
          "the bar shown: the keyboard is w16's again (its menu loop, WM_INITMENU)");
    (void)w16_KillTimer(a, 9u);
    pump();
    w16_native_menu_track_fn = NULL;
}

/* NW-08 (docs/native-windows-record.md 14, host.h w16_native_map_want): asked for, the CIVILIZATION window fills the
 * screen with its client (WM_SIZE, WM_MOVE to the origin), its frame and scroll bars outside; another window stays;
 * the native bar's input is posted as the window's own bar sends it (not while disabled, not without that bar); a
 * changed frame and a new screen are filled again; the layout written is the rectangle before the fill, its edge on
 * the screen's edge following the screen; asked back: that rectangle again */
/* NW-09d (docs/native-windows-record.md 15): while the map window fills the screen and the back end asks
 * (w16_native_frameless_fn), a window whose frame the back end draws is frameless: its frame and caption rows show
 * and give the map window beneath, its body stays its own; the back end's own part press reaches the frame */
static uint16_t g_nf_test_h;

static int nf_test_fn(uint16_t h)
{
    return h == g_nf_test_h;
}

/* NW-09e: the move/size loop's reports to the back end (w16_native_track_fn) */
static int g_tr_n;
static int g_tr_ons;
static int g_tr_last_on;
static uint16_t g_tr_h;
static int16_t g_tr_r0[4];
static int16_t g_tr_cur[4];
static int g_tr_px;                      /* the screen at (1, 1), in the band w16's outline would invert, at the first */

static void tr_test_fn(uint16_t hwnd, int on, const int16_t r0[4], const int16_t cur[4])
{
    if (g_tr_n == 0) {
        g_tr_px = screen_at(1, 1);
    }
    g_tr_n++;
    g_tr_ons += on != 0;
    g_tr_last_on = on;
    g_tr_h = hwnd;
    memcpy(g_tr_r0, r0, sizeof g_tr_r0);
    memcpy(g_tr_cur, cur, sizeof g_tr_cur);
}

static void test_native_frameless(uint16_t m, uint16_t sm)
{
    int n0;
    W16Rect r;
    w16_GetWindowRect(sm, BUF(RECT_OFF));
    r = rd_rect(BUF(RECT_OFF));
    CHECK(rect_is(&r, 0, 0, 166, 127) && w16_native_frameless(sm) == 0, "NW-09d: not asked: framed");
    click(M_LBUTTONDOWN, 80, 1);
    CHECK(peek(0u, 0u) == 1 && mhwnd() == sm && mmsg() == M_NCLBUTTONDOWN, "not asked: its frame takes the click");
    click(M_LBUTTONUP, 80, 1);
    pump();
    g_nf_test_h = sm;
    w16_native_frameless_fn = nf_test_fn;
    n0 = g_nev;
    pump();
    CHECK(w16_native_frameless(sm) == 1 && w16_native_frameless(m) == 0, "asked: the World Map frameless, the map not");
    CHECK(find_ev(m, M_PAINT, n0) != NULL, "the map window repaints beneath the frame");
    click(M_LBUTTONDOWN, 80, 10);
    CHECK(peek(0u, 0u) == 1 && mhwnd() == m && mmsg() == M_LBUTTONDOWN && mlp() == mklong(80, 10),
          "a click in its caption rows reaches the map window (%04X %04X %08X)", mhwnd(), mmsg(), (unsigned)mlp());
    click(M_LBUTTONUP, 80, 10);
    pump();
    click(M_LBUTTONDOWN, 1, 70);
    CHECK(peek(0u, 0u) == 1 && mhwnd() == m && mmsg() == M_LBUTTONDOWN, "... and one in its left frame");
    click(M_LBUTTONUP, 1, 70);
    pump();
    click(M_LBUTTONDOWN, 80, 70);
    CHECK(peek(0u, 0u) == 1 && mhwnd() == sm && mmsg() == M_LBUTTONDOWN, "its body keeps its clicks");
    click(M_LBUTTONUP, 80, 70);
    pump();
    w16_native_part_token(sm, 80, 10, 1);
    click(M_LBUTTONDOWN, 81, 11);
    CHECK(peek(0u, 0u) == 1 && mhwnd() == sm && mmsg() == M_NCLBUTTONDOWN && mwp() == 2u,
          "the back end's caption press reaches the caption (%04X %04X %u)", mhwnd(), mmsg(), mwp());
    click(M_LBUTTONUP, 81, 11);
    pump();
    click(M_LBUTTONDOWN, 80, 10);
    CHECK(peek(0u, 0u) == 1 && mhwnd() == m, "the press used: the next caption click is the map's again");
    click(M_LBUTTONUP, 80, 10);
    pump();
    {
        /* NW-09e: the back end's caption drag of a frameless window: no outline on the screen, the back end told the
         * rectangle (on at the start and at each change, off once at the end), the window moved to the last one */
        int px0 = screen_at(1, 1);
        g_tr_n = 0;
        g_tr_ons = 0;
        g_tr_last_on = -1;
        g_tr_px = -1;
        w16_native_track_fn = tr_test_fn;
        w16_clock_advance(1000000u);           /* no double click with the presses before */
        w16_native_part_token(sm, 80, 10, 1);
        click(M_LBUTTONDOWN, 80, 10);
        click(M_MOUSEMOVE, 90, 20);
        click(M_MOUSEMOVE, 100, 30);
        click(M_LBUTTONUP, 100, 30);
        pump();
        w16_GetWindowRect(sm, BUF(RECT_OFF));
        r = rd_rect(BUF(RECT_OFF));
        CHECK(g_tr_n >= 3 && g_tr_ons == g_tr_n - 1 && g_tr_last_on == 0 && g_tr_h == sm && g_tr_r0[0] == 0 &&
                  g_tr_r0[1] == 0 && g_tr_r0[2] == 166 && g_tr_r0[3] == 127 && g_tr_cur[0] == 20 && g_tr_cur[1] == 20 &&
                  g_tr_cur[2] == 186 && g_tr_cur[3] == 147,
              "NW-09e: the frameless window's drag told to the back end (%d reports, %d on, the last %d at %d,%d,%d,%d)",
              g_tr_n, g_tr_ons, g_tr_last_on, g_tr_cur[0], g_tr_cur[1], g_tr_cur[2], g_tr_cur[3]);
        CHECK(g_tr_px == px0, "NW-09e: no outline inverted on the screen (%d, %d)", g_tr_px, px0);
        CHECK(rect_is(&r, 20, 20, 186, 147), "NW-09e: the window moved where the back end's outline was");
        (void)w16_MoveWindow(sm, 0, 0, 166, 127, 1);
        pump();
        w16_native_track_fn = NULL;
        g_tr_n = 0;
        w16_clock_advance(1000000u);
        w16_native_part_token(sm, 80, 10, 1);   /* without the back end's outline: w16's band on the screen */
        click(M_LBUTTONDOWN, 80, 10);
        click(M_MOUSEMOVE, 90, 20);
        click(M_LBUTTONUP, 90, 20);
        pump();
        w16_GetWindowRect(sm, BUF(RECT_OFF));
        r = rd_rect(BUF(RECT_OFF));
        CHECK(g_tr_n == 0 && rect_is(&r, 10, 10, 176, 137), "NW-09e: no back end: w16's own loop as before (%d %d %d %d)",
              r.l, r.t, r.r, r.b);
        (void)w16_MoveWindow(sm, 0, 0, 166, 127, 1);
        pump();
        w16_clock_advance(1000000u);
    }
    w16_native_frameless_fn = NULL;
    n0 = g_nev;
    pump();
    CHECK(w16_native_frameless(sm) == 0 && find_ev(sm, M_NCPAINT, n0) != NULL, "not asked again: framed, its frame drawn");
    click(M_LBUTTONDOWN, 80, 10);
    CHECK(peek(0u, 0u) == 1 && mhwnd() == sm && mmsg() == M_NCLBUTTONDOWN, "its caption takes the click again");
    click(M_LBUTTONUP, 80, 10);
    pump();
    g_nf_test_h = 0u;
}

static void test_native_map(void)
{
    static const int16_t none[12] = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
    uint16_t m;
    uint16_t sm;
    uint16_t st;
    int16_t mn = 0;
    int16_t mx = 0;
    int16_t pos = 0;
    int16_t page = 0;
    int n0;
    const Ev *e;
    W16Rect r;
    layout_setup();
    w16_fit_layout = 1;
    w16_layout_screen_w = 0;
    w16_layout_screen_h = 0;
    hh_game_view = 0;
    hh_game_w = 800;
    hh_game_h = 600;
    wr_prefs(none);
    m = create_layout_wnd("CIV", 0x02FF0000u, 0u);
    sm = create_layout_wnd("WdwSmMap", 0x80CC0000u, m);
    (void)w16_MoveWindow(m, 165, 0, 800 - 165, 600, 1);
    (void)w16_MoveWindow(sm, 0, 0, 166, 127, 1);
    (void)w16_ShowWindow(m, 1);
    (void)w16_ShowWindow(sm, 1);
    w16_SetScrollRange(m, 0, 0, 1960, 1);
    w16_SetScrollRange(m, 1, 0, 1000, 1);
    (void)w16_SetScrollPos(m, 0, 300, 1);
    pump();
    CHECK(W16_SCREEN_W == 800 && W16_SCREEN_H == 600 && m != 0u && sm != 0u && w16_native_map() == 0u &&
              w16_native_scroll(0, 1u, 0) == 0,
          "not asked: no filled window, no native scroll");
    /* MODERN-26/35 (host.h w16_layout_pending): the game's screen follows the host: nothing pending; a frame of
     * another size is */
    CHECK(w16_layout_pending(800, 600) == 0 && w16_layout_pending(640, 480) == 1,
          "MODERN-26: the layout followed: not pending (%d); a frame of the old size: pending",
          w16_layout_pending(800, 600));
    w16_native_map_want(1);
    CHECK(w16_layout_pending(800, 600) == 1, "MODERN-26: the map window wanted to fill the screen: pending");
    n0 = g_nev;
    pump();
    CHECK(w16_layout_pending(800, 600) == 0, "MODERN-26: filled at the PeekMessage: not pending");
    /* MODERN-35: the native menu's want is applied at the next PeekMessage (w16_native_menu_follow): pending until
     * then; while the capture is held it waits for the player's input: not pending */
    w16_native_menu_want(1);
    CHECK(w16_layout_pending(800, 600) == 1, "MODERN-35: the native menu wanted: pending");
    (void)w16_SetCapture(m);
    CHECK(w16_layout_pending(800, 600) == 0, "MODERN-35: ... not while the capture is held");
    (void)w16_ReleaseCapture();
    pump();
    CHECK(w16_layout_pending(800, 600) == 0, "MODERN-35: applied at the PeekMessage: not pending");
    w16_native_menu_want(0);
    CHECK(w16_layout_pending(800, 600) == 1, "MODERN-35: asked back: pending");
    pump();
    CHECK(w16_layout_pending(800, 600) == 0, "MODERN-35: ... until the PeekMessage");
    w16_GetClientRect(m, BUF(RECT_OFF));
    r = rd_rect(BUF(RECT_OFF));
    CHECK(w16_native_map() == m && rect_is(&r, 0, 0, 800, 600), "asked: the map window's client is the screen (%d %d %d %d)",
          r.l, r.t, r.r, r.b);
    e = find_ev(m, M_SIZE, n0);
    CHECK(e != NULL && e->lp == ((600u << 16) | 800u), "WM_SIZE(800, 600)");
    e = find_ev(m, M_MOVE, n0);
    CHECK(e != NULL && e->lp == 0u, "WM_MOVE: the client at the screen's origin");
    w16_GetWindowRect(m, BUF(RECT_OFF));
    r = rd_rect(BUF(RECT_OFF));
    CHECK(r.l < 0 && r.t < 0 && r.r > 800 && r.b > 600, "its frame, caption and scroll bars outside the screen");
    w16_GetWindowRect(sm, BUF(RECT_OFF));
    r = rd_rect(BUF(RECT_OFF));
    CHECK(rect_is(&r, 0, 0, 166, 127), "the World Map stays");
    CHECK(w16_native_scroll_info(0, &mn, &mx, &pos, &page) == 1 && mn == 0 && mx == 1960 && pos == 300 && page == 800,
          "the horizontal bar's range, position and page (%d..%d at %d, %d)", mn, mx, pos, page);
    n0 = g_nev;
    CHECK(w16_native_scroll(1, 3u, 0) == 1 && w16_native_scroll(0, 5u, 123) == 1, "the native bars' input: posted");
    pump();
    e = find_ev(m, 0x0115u, n0);
    CHECK(e != NULL && e->wp == 3u && e->lp == 0u, "WM_VSCROLL(SB_PAGEDOWN, 0), as the window's own bar sends it");
    e = find_ev(m, 0x0114u, n0);
    CHECK(e != NULL && e->wp == 5u && e->lp == 123u, "WM_HSCROLL(SB_THUMBTRACK, 123)");
    (void)w16_EnableWindow(m, 0);
    CHECK(w16_native_scroll(1, 0u, 0) == 0, "disabled (a modal dialog's owner): no input");
    (void)w16_EnableWindow(m, 1);
    /* the frame changes: the horizontal bar hidden (an empty range); filled again */
    w16_SetScrollRange(m, 0, 0, 0, 1);
    pump();
    w16_GetClientRect(m, BUF(RECT_OFF));
    r = rd_rect(BUF(RECT_OFF));
    CHECK(rect_is(&r, 0, 0, 800, 600) && w16_native_scroll(0, 1u, 0) == 0 &&
              w16_native_scroll_info(0, &mn, &mx, &pos, &page) == 0,
          "a bar hidden: the client still the screen (%d %d %d %d), that bar takes no input", r.l, r.t, r.r, r.b);
    test_native_frameless(m, sm);
    /* NATIVE-WINDOWS-09: a captioned window snapped to the host's inner right edge has its Win16 frame up to SM_CXFRAME
     * beyond the screen's edge; it stays docked when the host grows. One further out keeps its place. */
    st = create_layout_wnd("WdwSmMap", 0x80CC0000u, m);
    (void)w16_MoveWindow(sm, 800 - 166 + 2, 0, 166, 127, 1);
    (void)w16_MoveWindow(st, 800 - 166 + 4, 200, 166, 127, 1);
    (void)w16_ShowWindow(st, 1);
    pump();
    /* a new screen: filled again */
    hh_game_w = 1000;
    pump();
    w16_GetClientRect(m, BUF(RECT_OFF));
    r = rd_rect(BUF(RECT_OFF));
    CHECK(W16_SCREEN_W == 1000 && rect_is(&r, 0, 0, 1000, 600), "the host grew: the client is the new screen");
    w16_GetWindowRect(sm, BUF(RECT_OFF));
    r = rd_rect(BUF(RECT_OFF));
    CHECK(rect_is(&r, 836, 0, 1002, 127), "NW-09: the window docked at the right edge (2 px of frame beyond) follows it (%d %d %d %d)",
          r.l, r.t, r.r, r.b);
    w16_GetWindowRect(st, BUF(RECT_OFF));
    r = rd_rect(BUF(RECT_OFF));
    CHECK(rect_is(&r, 638, 200, 804, 327), "NW-09: a window 4 px beyond the edge (more than SM_CXFRAME) stays (%d %d %d %d)",
          r.l, r.t, r.r, r.b);
    (void)w16_DestroyWindow(st);
    pump();
    /* the layout: the rectangle before the fill, its right edge on the screen's edge following it */
    w16_layout_on_write(VA_g_preferences, 0x1Au);
    CHECK((int16_t)mem_rd16(VA_g_preferences) == 165 && (int16_t)mem_rd16(fp_add(VA_g_preferences, 2u)) == 0 &&
              (int16_t)mem_rd16(fp_add(VA_g_preferences, 4u)) == 1000 &&
              (int16_t)mem_rd16(fp_add(VA_g_preferences, 6u)) == 600,
          "the layout written: the map window's rectangle before the fill (%d %d %d %d)",
          (int16_t)mem_rd16(VA_g_preferences), (int16_t)mem_rd16(fp_add(VA_g_preferences, 2u)),
          (int16_t)mem_rd16(fp_add(VA_g_preferences, 4u)), (int16_t)mem_rd16(fp_add(VA_g_preferences, 6u)));
    /* asked back */
    w16_native_map_want(0);
    pump();
    w16_GetWindowRect(m, BUF(RECT_OFF));
    r = rd_rect(BUF(RECT_OFF));
    CHECK(w16_native_map() == 0u && rect_is(&r, 165, 0, 1000, 600) && w16_native_scroll(1, 0u, 0) == 0,
          "asked back: the rectangle before (%d %d %d %d), no native input", r.l, r.t, r.r, r.b);
    hh_game_w = 0;
    hh_game_h = 0;
    w16_fit_layout = 0;
    fresh();
}

/* MODERN-17 (the user's report of 2026-11-03 on the Modern chrome): with the provenance planes on, the light grey
 * box where a window's two scroll bars meet (the map window's corner) is the sizebox element, not the frame's (whose
 * Modern ring is open there, so its classic grey showed) */
static void test_sizebox_prov(void)
{
    uint16_t a;
    W16Rect r;
    uint32_t w;
    uint32_t f;
    fresh();
    w16_prov_enable(1);
    a = create(S_POPUP | S_VISIBLE | S_CAPTION | S_SYSMENU | S_THICKFRAME | S_SCROLLS, 40, 40, 300, 200, 0u, 0u);
    pump();
    w16_GetWindowRect(a, BUF(RECT_OFF));
    r = rd_rect(BUF(RECT_OFF));
    /* the box: SM_CXVSCROLL x SM_CYHSCROLL inside the 4-pixel sizing frame at the bottom right */
    w = w16_prov_screen_top() != NULL ? w16_prov_screen_top()[(size_t)(r.b - 4 - 8) * (size_t)W16_SCREEN_W +
                                                               (size_t)(r.r - 4 - 8)]
                                      : 0u;
    f = w16_prov_screen_top() != NULL ? w16_prov_screen_top()[(size_t)(r.t + 1) * (size_t)W16_SCREEN_W +
                                                               (size_t)(r.l + 100)]
                                      : 0u;
    CHECK(w16_prov_kind(w) == W16_PROV_CHROME && w16_prov_chrome_element(w) == W16_CHROME_SIZEBOX &&
              w16_prov_kind(f) == W16_PROV_CHROME &&
              (w16_prov_chrome_element(f) == W16_CHROME_FRAME_ACTIVE ||
               w16_prov_chrome_element(f) == W16_CHROME_FRAME_INACTIVE),
          "the box between the scroll bars is the sizebox element (word %08X), the frame stays the frame (%08X)",
          (unsigned)w, (unsigned)f);
    (void)w16_DestroyWindow(a);
    pump();
    w16_prov_enable(0);
}

/* MODERN-53 (the user's report of 2026-11-13: "Modern buttons have some artifacts on their corners"): with the
 * provenance planes on, a push button's four corner pixels (the parent's brush; the frame leaves them out) are the
 * button's element at their client coordinates, so the element spans the whole client; the pixels stay the brush's,
 * not the frame's black */
static void test_button_corner_prov(void)
{
    static const int def[2] = { 1, 0 };
    uint16_t a;
    int k;
    fresh();
    w16_prov_enable(1);
    a = create(S_POPUP | S_VISIBLE | S_CAPTION, 40, 40, 300, 200, 0u, 0u);
    for (k = 0; k < 2; k++) {
        uint16_t b = create_ctl("BUTTON", def[k] ? "OK" : "Exit", 0x50000000u | (uint32_t)def[k], 20 + 100 * k, 100,
                                80, 28, a, (uint16_t)(1 + k));
        W16Rect r;
        int c;
        int bad = 0;
        uint32_t want = def[k] ? W16_CHROME_BUTTON_DEFAULT : W16_CHROME_BUTTON_PUSH;
        pump();
        w16_GetWindowRect(b, BUF(RECT_OFF));
        r = rd_rect(BUF(RECT_OFF));
        for (c = 0; c < 4 && w16_prov_screen_top() != NULL; c++) {
            int32_t x = (c & 1) ? r.r - 1 : r.l;
            int32_t y = (c & 2) ? r.b - 1 : r.t;
            uint32_t w = w16_prov_screen_top()[(size_t)y * (size_t)W16_SCREEN_W + (size_t)x];
            if (w16_prov_kind(w) != W16_PROV_CHROME || w16_prov_chrome_element(w) != want ||
                (int32_t)w16_prov_chrome_x(w) != x - r.l || (int32_t)w16_prov_chrome_y(w) != y - r.t ||
                w16_screen()[(size_t)y * (size_t)W16_SCREEN_W + (size_t)x] ==
                    w16_screen()[(size_t)r.t * (size_t)W16_SCREEN_W + (size_t)(r.l + 1)]) {
                bad |= 1 << c;
            }
        }
        CHECK(w16_prov_screen_top() != NULL && bad == 0,
              "MODERN-53: the %s button's corners are its element at their client coordinates, their pixels the "
              "brush's, not the frame's (bad corners mask %X)", def[k] ? "default" : "push", (unsigned)bad);
    }
    (void)w16_DestroyWindow(a);
    pump();
    w16_prov_enable(0);
}

/* MODERN-54 (the user's request of 2026-11-13: Modern list boxes): the selected item records CHROME(listbox.hilite)
 * over its whole rectangle (its text GLYPH, the focus dots on it included), the focus ring on an unselected item
 * CHROME(listbox.focus) on its ring only; the pixels are the same with the planes off.  `sel` -1: no selection. */
static uint32_t lb_prov_pass(int prov, int sel, W16Rect *ir_out, int32_t *ox, int32_t *oy)
{
    static const char *const names[5] = { "Alphabet", "Bronze", "Currency", "Democracy", "Engineering" };
    uint16_t a;
    uint16_t lb;
    uint32_t h = 2166136261u;
    int32_t cw;
    int32_t ch;
    int32_t x;
    int32_t y;
    int k;
    fresh();
    w16_prov_enable(prov);
    a = create(S_POPUP | S_VISIBLE, 0, 0, 400, 300, 0u, 0u);
    lb = lb_create(0x50A00001u, 10, 10, 150, 98, a, 103u);
    for (k = 0; k < 5; k++) {
        (void)lb_add(lb, names[k]);
    }
    (void)w16_SetFocus(lb);
    (void)w16_send(lb, 0x0407u, (uint16_t)(sel < 0 ? 0xFFFFu : (unsigned)sel), 0u);
    pump();
    (void)w16_send(lb, 0x0419u, (uint16_t)(sel < 0 ? 0 : sel), BUF(RECT_OFF));
    *ir_out = rd_rect(BUF(RECT_OFF));
    w16_wnd_client_origin(lb, ox, oy);
    w16_wnd_client_size(lb, &cw, &ch);
    for (y = 0; y < ch; y++) {
        for (x = 0; x < cw; x++) {
            h = (h ^ screen_at((int)(*ox + x), (int)(*oy + y))) * 16777619u;
        }
    }
    return h;
}

static uint32_t lb_word(int32_t x, int32_t y)
{
    const uint32_t *top = w16_prov_screen_top();
    return top != NULL ? top[(size_t)y * (size_t)W16_SCREEN_W + (size_t)x] : 0u;
}

static void test_listbox_prov(void)
{
    W16Rect ir;
    int32_t ox;
    int32_t oy;
    int32_t x;
    int32_t y;
    uint32_t off;
    uint32_t on;
    int bad = 0;
    int glyphs = 0;
    off = lb_prov_pass(0, 1, &ir, &ox, &oy);
    on = lb_prov_pass(1, 1, &ir, &ox, &oy);
    CHECK(off == on, "MODERN-54: the list box's pixels are the same with the provenance planes off and on");
    for (y = ir.t; y < ir.b; y++) {
        for (x = ir.l; x < ir.r; x++) {
            uint32_t w = lb_word(ox + x, oy + y);
            if (w16_prov_kind(w) == W16_PROV_GLYPH) {
                glyphs++;
            } else if (w16_prov_kind(w) != W16_PROV_CHROME || w16_prov_chrome_element(w) != W16_CHROME_LISTBOX_HILITE ||
                       (int32_t)w16_prov_chrome_x(w) != x - ir.l || (int32_t)w16_prov_chrome_y(w) != y - ir.t) {
                bad++;
            }
        }
    }
    CHECK(bad == 0 && glyphs > 0 && w16_prov_kind(lb_word(ox + ir.l, oy + ir.b)) == W16_PROV_MATERIAL,
          "MODERN-54: the selected item is listbox.hilite at its own coordinates (its dots too), its text GLYPH, the "
          "next item MATERIAL (%d other words, %d glyph words)", bad, glyphs);
    off = lb_prov_pass(0, -1, &ir, &ox, &oy);
    on = lb_prov_pass(1, -1, &ir, &ox, &oy);
    bad = 0;
    for (y = ir.t; y < ir.b; y++) {
        for (x = ir.l; x < ir.r; x++) {
            uint32_t w = lb_word(ox + x, oy + y);
            int ring = y == ir.t || y == ir.b - 1 || x == ir.l || x == ir.r - 1;
            int focus = w16_prov_kind(w) == W16_PROV_CHROME && w16_prov_chrome_element(w) == W16_CHROME_LISTBOX_FOCUS &&
                        (int32_t)w16_prov_chrome_x(w) == x - ir.l && (int32_t)w16_prov_chrome_y(w) == y - ir.t;
            if (w16_prov_kind(w) != W16_PROV_GLYPH && ring != focus) {
                bad++;
            }
        }
    }
    CHECK(off == on && bad == 0, "MODERN-54: without a selection the focus ring on the first item is listbox.focus, "
          "its inside not (%d wrong words)", bad);
    w16_prov_enable(0);
}

/* ---- OPT-DISPLAY-SYS75: the System 7 skin (docs/system75-record.md) ------------------------------------------ */

/* OPT-DISPLAY-NATIVE-WINDOWS-01..03 (docs/native-windows-record.md): the window's identity for the presentation
 * (W16qWnd.serial: a freed handle given to a new window comes with a new serial), its body (the window less its frame
 * and caption) and the native windows' snapshot (pnwin_read: the top-level windows in z-order, shown, minimized,
 * covered parts), read inside the observer's guard only */
static void test_native_windows(void)
{
#if CIV_OBSERVER
    static PNWinSnap snap;
    W16qWnd qa;
    W16qWnd qb;
    W16qWnd qc;
    uint16_t a;
    uint16_t b2;
    uint16_t c;
    uint32_t sa;
    int i;
    int ia = -1;
    int ib = -1;
    int ic = -1;
    memset(&qa, 0, sizeof qa);
    memset(&qb, 0, sizeof qb);
    memset(&qc, 0, sizeof qc);
    fresh();
    a = create(S_POPUP | S_VISIBLE | S_CAPTION | S_SYSMENU, 20, 30, 300, 200, 0u, 0u);
    b2 = create(S_POPUP | S_VISIBLE | S_CAPTION | S_SCROLLS, 100, 100, 300, 200, 0u, 0u);
    pump();
    CHECK(w16q_wnd(a, &qa) && w16q_wnd(b2, &qb) && qa.serial != 0u && qb.serial == qa.serial + 1u,
          "creation serials: %u then %u", qa.serial, qb.serial);
    CHECK(qa.body.l == qa.cr.l && qa.body.t == qa.cr.t && qa.body.r == qa.cr.r && qa.body.b == qa.cr.b &&
              qa.body.t > qa.wr.t + 18,
          "a caption window without a menu or scroll bars: the body is the client, below the caption (%d %d %d %d)",
          qa.body.l, qa.body.t, qa.body.r, qa.body.b);
    CHECK(qb.body.l == qb.cr.l && qb.body.t == qb.cr.t && qb.body.r > qb.cr.r && qb.body.b > qb.cr.b &&
              qb.body.r < qb.wr.r && qb.body.b < qb.wr.b,
          "with scroll bars: the body holds them, inside the frame");
    sa = qa.serial;
    (void)w16_DestroyWindow(a);
    pump();
    /* w16 gives a freed handle again once every other handle was used: windows made and destroyed until a's comes */
    c = 0u;
    for (i = 0; i < 2100 && c != a; i++) {
        c = create(S_POPUP | S_BORDER, 400, 300, 100, 80, 0u, 0u);
        if (c != a) {
            (void)w16_DestroyWindow(c);
        }
    }
    (void)w16_ShowWindow(c, 8);                   /* SW_SHOWNA */
    pump();
    CHECK(c == a && w16q_wnd(c, &qc) && qc.serial > qb.serial && qc.serial != sa,
          "the freed handle %04X given to a new window comes with a new serial (%u, was %u)", c, qc.serial, sa);
    CHECK(pnwin_read(&snap) == -1, "the snapshot outside the guard: refused");
    if (W16_OBS_GUARD_BEGIN(W16_OBS_IN_OTHER, W16_OBS_OTHER_COMMAND)) {
        CHECK(pnwin_read(&snap) == 0, "the snapshot inside the guard");
        W16_OBS_GUARD_END();
    }
    for (i = 0; i < snap.n; i++) {
        if (snap.e[i].h16 == b2) {
            ib = i;
        } else if (snap.e[i].h16 == c) {
            ic = i;
        }
    }
    CHECK(ib >= 0 && ic >= 0 && ic < ib && snap.e[ic].serial == qc.serial && snap.e[ib].serial == qb.serial,
          "the snapshot: both windows, the newer on top, with their serials (%d %d)", ic, ib);
    CHECK(ib >= 0 && snap.e[ib].chrome == PNWIN_CHROME_CAPTION && snap.e[ib].shown && snap.e[ib].vis_all &&
              snap.e[ib].body.l == qb.body.l && snap.e[ib].body.b == qb.body.b,
          "the caption window: its chrome, shown, wholly visible, its body");
    CHECK(ic >= 0 && snap.e[ic].chrome == PNWIN_CHROME_BORDER, "the bordered popup: a border");
    /* a third window over b2's body: b2's covered part */
    a = create(S_POPUP | S_VISIBLE, 300, 250, 200, 100, 0u, 0u);
    pump();
    if (W16_OBS_GUARD_BEGIN(W16_OBS_IN_OTHER, W16_OBS_OTHER_COMMAND)) {
        (void)pnwin_read(&snap);
        W16_OBS_GUARD_END();
    }
    ia = -1;
    ib = -1;
    for (i = 0; i < snap.n; i++) {
        if (snap.e[i].h16 == b2) {
            ib = i;
        } else if (snap.e[i].h16 == a) {
            ia = i;
        }
    }
    if (ib >= 0) {
        PresentRect cov[16];
        int n = pnwin_covered(&snap.e[ib], cov, 16);
        int k;
        int inside = n > 0;
        for (k = 0; k < n; k++) {
            inside &= cov[k].l >= 300 && cov[k].t >= 250 && cov[k].r <= qb.body.r && cov[k].b <= qb.body.b;
        }
        CHECK(ia == 0 && !snap.e[ib].vis_all && inside, "a window over its body: that part covered (%d parts)", n);
    } else {
        CHECK(0, "b2 in the snapshot");
    }
    (void)w16_ShowWindow(b2, 6);                  /* SW_MINIMIZE */
    pump();
    if (W16_OBS_GUARD_BEGIN(W16_OBS_IN_OTHER, W16_OBS_OTHER_COMMAND)) {
        (void)pnwin_read(&snap);
        W16_OBS_GUARD_END();
    }
    ib = -1;
    for (i = 0; i < snap.n; i++) {
        if (snap.e[i].h16 == b2) {
            ib = i;
        }
    }
    CHECK(ib >= 0 && snap.e[ib].minimized && !snap.e[ib].shown, "minimized: kept, not shown (its icon on the stage)");
    (void)w16_ShowWindow(a, 0);                   /* SW_HIDE */
    pump();
    if (W16_OBS_GUARD_BEGIN(W16_OBS_IN_OTHER, W16_OBS_OTHER_COMMAND)) {
        (void)pnwin_read(&snap);
        W16_OBS_GUARD_END();
    }
    for (i = 0; i < snap.n && snap.e[i].h16 != a; i++) {
    }
    CHECK(i < snap.n && !snap.e[i].shown, "hidden: kept (its identity lives), not shown");
    /* OPT-DISPLAY-NATIVE-WINDOWS-05: the frame parts' visible points, at w16's own parts */
    {
        W16qWnd qd;
        uint16_t d = create(S_POPUP | S_VISIBLE | S_CAPTION | S_SYSMENU | S_MINBOX | S_MAXBOX | S_THICKFRAME, 330, 10,
                            280, 150, 0u, 0u);
        uint16_t cover;
        int id = -1;
        int k;
        int inside = 1;
        memset(&qd, 0, sizeof qd);
        pump();
        if (W16_OBS_GUARD_BEGIN(W16_OBS_IN_OTHER, W16_OBS_OTHER_COMMAND)) {
            (void)pnwin_read(&snap);
            W16_OBS_GUARD_END();
        }
        for (i = 0; i < snap.n; i++) {
            if (snap.e[i].h16 == d) {
                id = i;
            }
        }
        CHECK(id >= 0 && w16q_wnd(d, &qd) && snap.e[id].sizable && snap.e[id].parts == 0x0FFFu,
              "a sizable caption window with its boxes: all twelve parts visible (%04X)",
              id >= 0 ? (unsigned)snap.e[id].parts : 0u);
        if (id >= 0) {
            const PNWinEntry *e = &snap.e[id];
            int16_t x;
            int16_t y;
            x = e->ax[PNWIN_PART_CAPTION];
            y = e->ay[PNWIN_PART_CAPTION];
            inside &= x >= qd.cap.l && x < qd.cap.r && y >= qd.cap.t && y < qd.cap.b;
            x = e->ax[PNWIN_PART_SYSMENU];
            y = e->ay[PNWIN_PART_SYSMENU];
            inside &= x >= qd.sys.l && x < qd.sys.r && y >= qd.sys.t && y < qd.sys.b;
            x = e->ax[PNWIN_PART_MINIMIZE];
            inside &= x >= qd.min.l && x < qd.min.r;
            x = e->ax[PNWIN_PART_MAXIMIZE];
            inside &= x >= qd.max.l && x < qd.max.r;
            x = e->ax[PNWIN_PART_LEFT];
            inside &= x >= qd.wr.l && x < qd.inner.l;
            y = e->ay[PNWIN_PART_BOTTOM];
            inside &= y >= qd.inner.b && y < qd.wr.b;
            CHECK(inside, "the parts' points lie in w16's caption, boxes and borders");
        }
        /* a window over its system-menu box: that part has no visible point, the caption still has one */
        cover = create(S_POPUP | S_VISIBLE, 320, 0, 40, 40, 0u, 0u);
        pump();
        if (W16_OBS_GUARD_BEGIN(W16_OBS_IN_OTHER, W16_OBS_OTHER_COMMAND)) {
            (void)pnwin_read(&snap);
            W16_OBS_GUARD_END();
        }
        id = -1;
        for (k = 0; k < snap.n; k++) {
            if (snap.e[k].h16 == d) {
                id = k;
            }
        }
        CHECK(id >= 0 && (snap.e[id].parts & (1u << PNWIN_PART_SYSMENU)) == 0u &&
                  (snap.e[id].parts & (1u << PNWIN_PART_CAPTION)) != 0u && snap.e[id].ax[PNWIN_PART_CAPTION] >= 360,
              "the system-menu box covered: no point for it; the caption's point beside the cover");
        (void)w16_ShowWindow(d, 3);           /* SW_SHOWMAXIMIZED */
        pump();
        if (W16_OBS_GUARD_BEGIN(W16_OBS_IN_OTHER, W16_OBS_OTHER_COMMAND)) {
            (void)pnwin_read(&snap);
            W16_OBS_GUARD_END();
        }
        id = -1;
        for (k = 0; k < snap.n; k++) {
            if (snap.e[k].h16 == d) {
                id = k;
            }
        }
        CHECK(id >= 0 && !snap.e[id].sizable && (snap.e[id].parts & 0x0FF0u) == 0u,
              "maximized: not sizable, no sizing borders");
        (void)w16_DestroyWindow(cover);
        (void)w16_DestroyWindow(d);
        pump();
    }
#endif
}

static void test_skin(void)
{
    uint8_t *before;
    size_t size;
    uint8_t black;
    uint8_t white;
    uint16_t a;
    W16Rect c0;
    W16Rect c1;
    W16Rect box0;
    W16Rect box1;
    size_t diff = 0u;
    size_t i;
    int sysf;
    fresh();
    black = w16_color_phys(NULL, 0x000000u);
    white = w16_color_phys(NULL, 0xFFFFFFu);
    sysf = w16_font_system_face();
    CHECK(w16_font_height(W16_FONT_CHROME) == 16 && w16_font_ascent(W16_FONT_CHROME) == 13 &&
              w16_font_width(W16_FONT_CHROME, (const uint8_t *)"Chicago", 7) > 30 && !w16_skin() &&
              w16_chrome_face() == sysf,
          "SYS75: the chrome face parses (Chicago, 16 high, ascent 13); without the skin the chrome uses the system font");
    /* (20,30)-(320,230), sizing frame 3: caption rows 33..50 and its line 51; system box 23..41, minimize 281..299,
     * maximize 299..317; client (23,52)-(301,211); the vertical bar x 301..316: line, up arrow 52..66, its line 67,
     * track 68..195 */
    a = create(S_CAPTION | S_SYSMENU | S_MINBOX | S_MAXBOX | S_THICKFRAME | S_SCROLLS | S_VISIBLE, 20, 30, 300, 200,
               0u, 0u);
    /* a default push button at (43,152) and a push button, 80 x 28 */
    (void)create_ctl("BUTTON", "OK", 0x50000001u, 20, 100, 80, 28, a, 1u);
    (void)create_ctl("BUTTON", "Cancel", 0x50000000u, 120, 100, 80, 28, a, 2u);
    pump();
    size = (size_t)W16_SCREEN_W * (size_t)W16_SCREEN_H;
    before = (uint8_t *)malloc(size);
    if (before == NULL) {
        CHECK(0, "SYS75: memory");
        return;
    }
    memcpy(before, w16_screen(), size);
    w16_GetClientRect(a, BUF(RECT_OFF));
    c0 = rd_rect(BUF(RECT_OFF));
    (void)w16_wnd_box_rect(a, 1, &box0);
    w16_skin_want(1);
    (void)w16_SetCapture(a);
    pump();
    CHECK(!w16_skin(), "SYS75: asked while the capture is held: it waits");
    (void)w16_ReleaseCapture();
    pump();
    CHECK(w16_skin() && w16_chrome_face() == W16_FONT_CHROME, "SYS75: applied at the next peek after the release");
    for (i = 0u; i < size; i++) {
        diff += before[i] != w16_screen()[i];
    }
    w16_GetClientRect(a, BUF(RECT_OFF));
    c1 = rd_rect(BUF(RECT_OFF));
    (void)w16_wnd_box_rect(a, 1, &box1);
    CHECK(diff > 200u && rect_is(&c1, c0.l, c0.t, c0.r, c0.b) && rect_is(&box1, box0.l, box0.t, box0.r, box0.b),
          "SYS75: the chrome drawn again (%u pixels), the client and the boxes where they were", (unsigned)diff);
    CHECK(screen_at(20, 100) == black && screen_at(21, 100) == white && screen_at(22, 100) == black,
          "SYS75: the sizing frame black, white, black");
    CHECK(screen_at(60, 36) == black && screen_at(60, 37) == white && screen_at(60, 46) == black &&
              screen_at(60, 47) == white && screen_at(60, 34) == white,
          "SYS75: the active title bar's six lines, rows 36..46");
    CHECK(screen_at(26, 40) == black && screen_at(30, 40) == white && screen_at(25, 40) == white,
          "SYS75: the close box, outlined, with a white column beside it");
    CHECK(screen_at(302, 40) == black && screen_at(305, 42) == black && screen_at(305, 44) == white,
          "SYS75: the zoom box with its inner square");
    CHECK(screen_at(284, 40) == black && screen_at(288, 41) == black && screen_at(288, 39) == white,
          "SYS75: the collapse box with its line");
    CHECK(screen_at(301, 100) == black && screen_at(308, 150) != screen_at(309, 150) &&
              (screen_at(308, 150) == black || screen_at(308, 150) == white),
          "SYS75: the scroll track dithered black and white");
    CHECK(screen_at(308, 70) == white && screen_at(308, 68) == black,
          "SYS75: the white thumb at the track's top, its black edge");
    CHECK(screen_at(43, 165) == black && screen_at(45, 165) == black && screen_at(46, 165) == white &&
              screen_at(47, 165) == black && screen_at(48, 165) == white && screen_at(43, 152) != black &&
              screen_at(143, 165) == black && screen_at(144, 165) == white,
          "SYS75: the default button in its ring (3 black, a white gap, the outline), round corners; the other "
          "button outlined");
    if (g_outdir != NULL) {
        char path[1024];
        snprintf(path, sizeof path, "%s/skin-sys75.bmp", g_outdir);
        (void)hh_write_bmp(path, w16_screen(), W16_SCREEN_W, W16_SCREEN_H, w16_system_rgb());
    }
    w16_skin_want(0);
    pump();
    CHECK(!w16_skin() && memcmp(before, w16_screen(), size) == 0,
          "SYS75: back to Windows 3.1: every pixel as before the skin");
    free(before);
    /* the popups under the skin: Alt, Right, Down, Down, Return on MENU 128 (test_menu_track's keys), the screen
     * taken when Cut is selected */
    {
        vptr_t wc = BUF(WC_OFF);
        uint8_t dkgray;
        uint16_t m;
        int face;
        int ih;
        int edit_l;
        int ey;
        fresh();
        black = w16_color_phys(NULL, 0x000000u);
        white = w16_color_phys(NULL, 0xFFFFFFu);
        dkgray = w16_color_phys(NULL, 0x808080u);
        w16_skin_want(1);
        put_str(CLS_OFF, "MenuWnd");
        mem_fill(wc, 0u, 26u);
        mem_wr32(fp_add(wc, 2u), PROC_CODE);
        mem_wr16(fp_add(wc, 10u), HINST);
        mem_wr16(fp_add(wc, 16u), 6u);                    /* COLOR_WINDOW + 1: white */
        mem_wr32(fp_add(wc, 18u), VM_PTR(0u, 128u));
        mem_wr32(fp_add(wc, 22u), BUF(CLS_OFF));
        (void)w16_RegisterClass(wc);
        put_str(CLS_OFF, "MenuWnd");
        m = w16_CreateWindow(BUF(CLS_OFF), BUF(TITLE_OFF), S_POPUP | S_VISIBLE, 0, 0, 600, 400, 0u, 0u, HINST,
                             PARAM);
        pump();
        (void)w16_SetTimer(m, 9u, 2000u, 0u);             /* watchdog: Escapes after 2 s idle */
        face = w16_chrome_face();
        ih = w16_font_height(face) + 2;
        edit_l = 8 + (int)w16_font_width(face, (const uint8_t *)"File", 4) + 8;
        ey = 18 + ih + 8;                                 /* Cut's top */
        g_stuck = 0;
        g_snap_id = 202u;
        g_snap_px = edit_l + 4;
        g_snap_py = ey + 2;
        alt(1);
        alt(0);
        tap(0x27u, -1);
        tap(0x28u, -1);
        tap(0x28u, -1);
        tap(0x0Du, 0x0D);
        pump();
        g_snap_id = 0u;
        CHECK(w16_skin() && face == W16_FONT_CHROME && !g_stuck && snap_at(edit_l + 2, 2) == black &&
                  snap_at(2, 2) == white && snap_at(edit_l, 30) == black && snap_at(edit_l + 3, ey + 2) == black &&
                  snap_at(edit_l + 3, 18 + 2) == white && snap_at(edit_l + 5, 18 + ih + 3) == dkgray,
              "SYS75: the popup under the skin: the bar item and Cut inverted black, Undo white, the separator grey");
        if (g_outdir != NULL) {
            char path[1024];
            snprintf(path, sizeof path, "%s/skin-sys75-menu.bmp", g_outdir);
            (void)hh_write_bmp(path, g_snap, W16_SCREEN_BASE_W, W16_SCREEN_BASE_H, w16_system_rgb());
        }
        (void)w16_KillTimer(m, 9u);
        w16_skin_want(0);
        pump();
        CHECK(!w16_skin(), "SYS75: off again");
    }
}

int main(int argc, char **argv)
{
    static NeFile ne;
    char path[1024];
    uint8_t *data;
    uint32_t size;
    uint16_t h;
    if (argc < 3) {
        fprintf(stderr, "usage: test_user <gamedata> <outdir>\n");
        return 2;
    }
    g_outdir = argv[2];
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
    /* the module image stays allocated: the resource APIs (menus, accelerators) read it */
    g_sel = vm_block_alloc(0x400u, 0x40u, &h);
    disp_clear_test();
    if (disp_register_test(PROC_CODE, DC_WNDPROC, 10u, "test_wndproc",
                           (DispFnGeneric)test_wndproc) != 0) {
        printf("FAIL: cannot register the test window procedure\n");
        return 1;
    }
    if (disp_register_test(DLG_CODE, DC_DLGPROC, 10u, "test_dlgproc",
                           (DispFnGeneric)test_dlgproc) != 0) {
        printf("FAIL: cannot register the test dialog procedure\n");
        return 1;
    }
    test_classes();
    test_create();
    test_child();
    test_activation();
    test_paint();
    test_misc();
    test_menus();
    test_scroll_bars();
    test_move_limits();
    test_move_offscreen();
    test_controls();
    test_mouse();
    test_nc_drawing();
    test_menu_track();
    test_raise_review1();
    test_scroll_track();
    test_bar_command();
    test_msgbox();
    test_review3();
    test_listbox();
    test_p47r2();
    test_p47b();
    test_review4();
    test_sys_commands();
    test_status_limit();
    test_layout();
    test_about_template();
    test_d5k2_focus();
    test_fce();
    test_game_screen();
    test_black_desktop();
    test_screen_follow();
    test_follow_scroll();                       /* DISPLAY-69 (F) */
    test_native_menu();
    test_native_map();
    test_skin();
    test_native_windows();
    test_sizebox_prov();                        /* MODERN-17 */
    test_button_corner_prov();                  /* MODERN-53 */
    test_listbox_prov();                        /* MODERN-54 */
    disp_clear_test();
    vm_shutdown();
    free(data);
    printf("test_user: %s (%d checks, %d failures)\n", g_fail ? "FAIL" : "PASS", g_checks, g_fail);
    return g_fail ? 1 : 0;
}
