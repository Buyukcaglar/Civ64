/*
 * user_dlg.c - the dialog manager of the Win16 emulation (portable C; prompt 5.5 "Dialogs and
 * the dialog manager"): CreateDialog from the module's DIALOG resources, DefDlgProc (the
 * built-in "#32770" procedure, and what CivDialogProc 1098:1838 and the subclass procedures
 * call), IsDialogMessage, SendDlgItemMessage and GetDialogBaseUnits.
 *
 * Recorded rules (FIDELITY F27..F29):
 *  - Base units (8, 16) for every dialog (choice: the Windows 3.1 VGA system-font value from
 *    general knowledge, not verified here).  Dialog units become pixels as x*8/4 and y*16/8,
 *    exact for these base units, so the Windows 3.1 rounding question does not arise, and the
 *    game's truncating back-conversion x*4/8, y*8/16 (1098:0D43, 1098:13AC, 1100:048C) is an
 *    exact inverse.  The DS_SETFONT template (DIALOG 138) keeps the same base units (choice).
 *  - The template rectangle (x, y, x+cx, y+cy) in pixels is the client rectangle, relative to
 *    the owner's client area (the screen without an owner, or with DS_ABSALIGN); the window
 *    rectangle adds the non-client area (platform fact (inferred): the dialog manager adjusts the
 *    template rectangle as AdjustWindowRect does).  DS_MODALFRAME becomes WS_EX_DLGMODALFRAME.
 *  - Creation order: the dialog window (the template's class, else "#32770"; WS_VISIBLE
 *    removed), DWL_DLGPROC = the procedure (so the procedure sees no creation messages), the
 *    DS_SETFONT font (CreateFontIndirect: height -MulDiv(pt, 96, 72), FW_BOLD; WM_SETFONT to the
 *    dialog),
 *    the controls in template order (WS_CHILD added; WM_SETFONT with the dialog font), then
 *    WM_INITDIALOG with wParam = the first WS_TABSTOP control and lParam 0; a non-zero result
 *    moves the focus to that control (saved until activation while the dialog is hidden), and a
 *    WS_VISIBLE template is then shown (choice following the Windows 3.1 SDK's description).
 *    A control that cannot be created fails the whole CreateDialog.  The template is copied
 *    into the platform scratch selector for the duration, so CREATESTRUCT names and control
 *    creation data are valid far pointers.
 *  - DefDlgProc calls DWL_DLGPROC first (a DLGPROC-class code pointer through dispatch).  When
 *    it returns non-zero, the procedure's 16-bit result is returned for WM_CTLCOLOR,
 *    WM_COMPAREITEM, WM_VKEYTOITEM, WM_CHARTOITEM, WM_QUERYDRAGICON and WM_INITDIALOG, and
 *    DWL_MSGRESULT for the others; zero gives the default processing:
 *    WM_ERASEBKGND fills the client area with the brush that WM_CTLCOLOR(CTLCOLOR_DLG) sent to
 *    the dialog returns; WM_CLOSE sends WM_COMMAND(IDCANCEL, MAKELONG(cancel button, BN_CLICKED))
 *    unless that button exists and is disabled (choice: sent, not posted; the game imports no
 *    PostMessage); WM_ACTIVATE/WM_SETFOCUS restore the saved focus (else the first tab stop),
 *    deactivation and hiding save it; DM_GETDEFID returns MAKELONG(id, DC_HASDEFID) for the
 *    first BS_DEFPUSHBUTTON control's id (or one set by DM_SETDEFID), else 0; WM_NEXTDLGCTL
 *    moves the focus; everything else goes to DefWindowProc.
 *  - IsDialogMessage (Q10, decided: choice following the Windows 3.1 SDK's description): a
 *    message for another window returns FALSE.  For the dialog or its descendants, WM_KEYDOWN
 *    is offered to the focus control through WM_GETDLGCODE; unless it wants the key, Tab and
 *    Shift+Tab move over WS_TABSTOP controls, the arrow keys move within a WS_GROUP group,
 *    Enter sends WM_COMMAND with the focused push button's id, else the default id
 *    (DM_GETDEFID), else IDOK, and Escape sends IDCANCEL; each of these returns TRUE without
 *    TranslateMessage.  Every other message for the dialog is translated and dispatched and
 *    returns TRUE.  Mnemonic WM_CHAR handling waits for the standard controls (phase 4).
 *  - A disabled focus control (extension D5K2, the user's direction of 2026-10-16 11:12; an
 *    accepted deviation, FIDELITY): when EnableWindow(FALSE) disables the control that has the
 *    focus inside a visible, enabled dialog, the focus goes to the dialog's default push button,
 *    else its first usable WS_TABSTOP control, else the dialog (w16_dlg_focus_successor), where
 *    Windows 3.1 left no focus and the dialog received keys only as system keys.  For every
 *    dialog of this manager, not only MenuZ's: the platform does not know the program's dialogs.
 *  - A character for a dialog (extension FCE, docs/ext-FCE-record.md; a DOS-profile adapter rule, not a Windows 3.1
 *    behaviour): w16_dlg_post_char posts WM_CHAR as input for a visible, enabled top-level dialog of this manager
 *    that has no IDCANCEL control, with the dialog itself as the message's window, so that the program's loop
 *    hands it to the dialog's own window procedure (IsDialogMessage dispatches a message for the dialog).  Only
 *    the DOS profile's adapter asks for it (host_sync.c, input.h PI_CHAR_TO_DIALOG), with Escape, for the core's
 *    list and modal dialogs whose subclass procedures cancel on WM_CHAR 1Bh; Windows 3.1's IsDialogMessage turns
 *    an Escape key press into WM_COMMAND IDCANCEL instead and never into that character.
 */
#include <string.h>

#include "civ_dispatch.h"
#include "handles.h"
#include "host.h"
#include "ne.h"
#include "queue.h"
#include "w16_api.h"
#include "w16_int.h"
#include "w16_obs.h"

#define DLG_BASE_X 8
#define DLG_BASE_Y 16

#define DWL_MSGRESULT 0
#define DWL_DLGPROC 4

#define WS_POPUP 0x80000000u
#define WS_CHILD 0x40000000u
#define WS_VISIBLE 0x10000000u
#define WS_DISABLED 0x08000000u
#define WS_GROUP 0x00020000u
#define WS_TABSTOP 0x00010000u
#define DS_ABSALIGN 0x0001u
#define DS_SETFONT 0x0040u
#define DS_MODALFRAME 0x0080u
#define WS_EX_DLGMODALFRAME 0x00000001u

#define WM_ACTIVATE 0x0006u
#define WM_SETFOCUS 0x0007u
#define WM_CLOSE 0x0010u
#define WM_ERASEBKGND 0x0014u
#define WM_SHOWWINDOW 0x0018u
#define WM_CTLCOLOR 0x0019u
#define WM_NEXTDLGCTL 0x0028u
#define WM_VKEYTOITEM 0x002Eu
#define WM_CHARTOITEM 0x002Fu
#define WM_SETFONT 0x0030u
#define WM_QUERYDRAGICON 0x0037u
#define WM_COMPAREITEM 0x0039u
#define WM_GETDLGCODE 0x0087u
#define WM_KEYDOWN 0x0100u
#define WM_INITDIALOG 0x0110u
#define WM_COMMAND 0x0111u
#define DM_GETDEFID 0x0400u
#define DM_SETDEFID 0x0401u
#define DC_HASDEFID 0x534Bu
#define CTLCOLOR_DLG 4u
#define IDOK 1u
#define IDCANCEL 2u
#define BN_CLICKED 0u

#define DLGC_WANTARROWS 0x0001u
#define DLGC_WANTTAB 0x0002u
#define DLGC_WANTALLKEYS 0x0004u
#define DLGC_DEFPUSHBUTTON 0x0010u
#define DLGC_UNDEFPUSHBUTTON 0x0020u

#define VK_TAB 0x09u
#define VK_RETURN 0x0Du
#define VK_SHIFT 0x10u
#define VK_ESCAPE 0x1Bu
#define VK_LEFT 0x25u
#define VK_UP 0x26u
#define VK_RIGHT 0x27u
#define VK_DOWN 0x28u

#define RT_DIALOG 5u

typedef struct DlgInfo {
    uint8_t used;               /* created by CreateDialog */
    uint8_t own_font;           /* the font was created by the dialog manager */
    uint16_t font;
    uint16_t focus;             /* saved focus control */
    uint16_t defid;
} DlgInfo;

static DlgInfo g_dlg[W16_HWND_COUNT];

static DlgInfo *info(uint16_t hwnd)
{
    if (hwnd < W16_HWND_FIRST || hwnd >= W16_HWND_FIRST + 2u * W16_HWND_COUNT) {
        return NULL;
    }
    return &g_dlg[(hwnd - W16_HWND_FIRST) >> 1];
}

void w16_dlg_reset(void)
{
    memset(g_dlg, 0, sizeof g_dlg);
}

void w16_dlg_window_gone(uint16_t hwnd)
{
    DlgInfo *d = info(hwnd);
    if (d == NULL) {
        return;
    }
    if (d->used && d->own_font && d->font != 0u) {
        (void)w16_DeleteObject(d->font);
    }
    memset(d, 0, sizeof *d);
}

uint32_t w16_GetDialogBaseUnits(void)
{
    return ((uint32_t)DLG_BASE_Y << 16) | DLG_BASE_X;
}

/* ---- the dialog procedure ------------------------------------------------------------------ */

static int16_t call_dlgproc(uint32_t proc, uint16_t hwnd, uint16_t msg, uint16_t wParam,
                            int32_t lParam)
{
    uint16_t sp_before = cpu.sp;
    int16_t r;
    stk_push16(hwnd);
    stk_push16(msg);
    stk_push16(wParam);
    stk_push32((uint32_t)lParam);
    r = disp_call_DLGPROC(proc, W16_RA_DLGPROC, hwnd, msg, wParam, lParam);
    if (cpu.sp != sp_before) {
        vm_fault(VM_FAULT_STACK, proc, "dialog procedure did not pop its 10 argument bytes");
    }
    return r;
}

/* ---- control navigation ---------------------------------------------------------------------- */

static int usable(uint16_t h)
{
    uint32_t st = w16_wnd_style(h);
    return w16_wnd_visible(h) && (st & WS_DISABLED) == 0u;
}

/* the dialog's direct child that is h or contains h (0: none) */
static uint16_t dlg_child_of(uint16_t dlg, uint16_t h)
{
    while (h != 0u && w16_wnd_is_window(h)) {
        uint16_t p = (w16_wnd_style(h) & WS_CHILD) ? w16_GetParent(h) : 0u;
        if (p == dlg) {
            return h;
        }
        h = p;
    }
    return 0;
}

/* children in creation order (z-order: first created topmost) */
static int children(uint16_t dlg, uint16_t *out, int max)
{
    int n = 0;
    uint16_t c;
    for (c = w16_wnd_first_child(dlg); c != 0u && n < max; c = w16_wnd_next(c)) {
        out[n++] = c;
    }
    return n;
}

#define MAX_CTL 64

/* GetNextDlgTabItem: the next (or previous) usable WS_TABSTOP control after `from` */
static uint16_t next_tab(uint16_t dlg, uint16_t from, int prev)
{
    uint16_t c[MAX_CTL];
    int n = children(dlg, c, MAX_CTL);
    int start = -1;
    int i;
    for (i = 0; i < n; i++) {
        if (c[i] == from) {
            start = i;
        }
    }
    for (i = 1; i <= n; i++) {
        int k = start < 0 ? (prev ? n - i : i - 1) : (prev ? (start - i + 2 * n) % n : (start + i) % n);
        if ((w16_wnd_style(c[k]) & WS_TABSTOP) && usable(c[k])) {
            return c[k];
        }
    }
    return 0;
}

/* GetNextDlgGroupItem: the next (or previous) usable control of from's WS_GROUP group */
static uint16_t next_group(uint16_t dlg, uint16_t from, int prev)
{
    uint16_t c[MAX_CTL];
    int n = children(dlg, c, MAX_CTL);
    int at = -1;
    int first;
    int last;
    int i;
    for (i = 0; i < n; i++) {
        if (c[i] == from) {
            at = i;
        }
    }
    if (at < 0) {
        return 0;
    }
    first = at;
    while (first > 0 && !(w16_wnd_style(c[first]) & WS_GROUP)) {
        first--;
    }
    last = at;
    while (last + 1 < n && !(w16_wnd_style(c[last + 1]) & WS_GROUP)) {
        last++;
    }
    for (i = 1; i <= last - first + 1; i++) {
        int span = last - first + 1;
        int k = first + (prev ? (at - first - i + 2 * span) % span : (at - first + i) % span);
        if (usable(c[k])) {
            return c[k];
        }
    }
    return 0;
}

static void dlg_set_focus(uint16_t dlg, uint16_t ctl)
{
    DlgInfo *d = info(dlg);
    if (ctl == 0u) {
        return;
    }
    if (!w16_wnd_visible(dlg)) {
        if (d != NULL) {
            d->focus = ctl;
        }
        return;
    }
    (void)w16_SetFocus(ctl);
}

/* The control that has, or last had, a dialog's focus (saved by creation, deactivation or hiding),
 * 0 when none or no longer a child.  Activation gives it the focus when the dialog's procedure
 * kept WM_ACTIVATE from DefDlgProc (user_wnd.c activate; MenuZ's title mode, 1220:1655): Windows
 * 3.1 set the focus during CreateDialog, before the dialog was shown (platform fact (inferred);
 * user observation 2026-10-10: the first Enter at the title menu starts a new game). */
uint16_t w16_dlg_saved_focus(uint16_t dlg)
{
    DlgInfo *d = info(dlg);
    return (d != NULL && d->focus != 0u && dlg_child_of(dlg, d->focus) != 0u) ? d->focus : 0u;
}

/* Extension D5K2 (the user's direction of 2026-10-16 11:12; an accepted deviation from Windows 3.1, which left
 * no focus): the window that receives the focus when EnableWindow(FALSE) disables the focus window `lost`
 * (user_wnd.c; `lost` is already marked disabled).  The nearest dialog of this dialog manager that holds
 * `lost` through WS_CHILD parents, when it is visible and enabled: its default push button (the defid that
 * DM_GETDEFID reports, read here without sending the message) when usable, else its first usable WS_TABSTOP
 * control, else the dialog itself.  0 (no focus, Windows 3.1's rule) for any other window: a top-level
 * window, a child outside such a dialog, a hidden or disabled dialog. */
uint16_t w16_dlg_focus_successor(uint16_t lost)
{
    uint16_t dlg = lost;
    DlgInfo *d = NULL;
    uint16_t c;
    while (d == NULL && dlg != 0u && w16_wnd_is_window(dlg) && (w16_wnd_style(dlg) & WS_CHILD)) {
        dlg = w16_GetParent(dlg);
        d = info(dlg);
        if (d != NULL && !d->used) {
            d = NULL;
        }
    }
    if (d == NULL || !w16_wnd_is_window(dlg) || !usable(dlg)) {
        return 0u;
    }
    if (d->defid != 0u) {
        c = w16_GetDlgItem(dlg, (int16_t)d->defid);
        if (c != 0u && c != lost && usable(c)) {
            return c;
        }
    }
    c = next_tab(dlg, 0u, 0);
    return (c != 0u && c != lost) ? c : dlg;
}

static void save_focus(uint16_t dlg)
{
    DlgInfo *d = info(dlg);
    uint16_t f = w16_wnd_focus();
    if (d != NULL && f != 0u && dlg_child_of(dlg, f) != 0u) {
        d->focus = f;
    }
}

static void restore_focus(uint16_t dlg)
{
    DlgInfo *d = info(dlg);
    uint16_t f = (d != NULL && d->focus != 0u && dlg_child_of(dlg, d->focus) != 0u) ? d->focus : 0u;
    if (f == 0u) {
        f = next_tab(dlg, 0u, 0);
    }
    if (f != 0u) {
        (void)w16_SetFocus(f);
    }
}

/* ---- DefDlgProc ------------------------------------------------------------------------------ */

static int32_t send_command(uint16_t dlg, uint16_t id, uint16_t hctl)
{
    return w16_send(dlg, WM_COMMAND, id, ((uint32_t)BN_CLICKED << 16) | hctl);
}

static int32_t dlg_default(uint16_t hwnd, uint16_t msg, uint16_t wParam, int32_t lParam)
{
    DlgInfo *d = info(hwnd);
    switch (msg) {
    case WM_ERASEBKGND: {
        uint16_t br = (uint16_t)w16_send(hwnd, WM_CTLCOLOR, wParam,
                                         ((uint32_t)CTLCOLOR_DLG << 16) | hwnd);
        uint32_t mark;
        vptr_t rc;
        if (br == 0u || !w16_wnd_is_window(hwnd)) {
            return 0;
        }
        mark = w16_scratch_mark();
        rc = w16_scratch_alloc(8u);
        if (rc != 0u) {
            w16_GetClientRect(hwnd, rc);
            (void)w16_FillRect(wParam, rc, br);
        }
        w16_scratch_release(mark);
        return 1;
    }
    case WM_CLOSE: {
        uint16_t cancel = w16_GetDlgItem(hwnd, (int16_t)IDCANCEL);
        if (cancel == 0u || w16_IsWindowEnabled(cancel)) {
            (void)send_command(hwnd, IDCANCEL, cancel);
        }
        return 0;
    }
    case WM_ACTIVATE:
        if (wParam != 0u) {
            restore_focus(hwnd);
        } else {
            save_focus(hwnd);
        }
        return 0;
    case WM_SETFOCUS:
        restore_focus(hwnd);
        return 0;
    case WM_SHOWWINDOW:
        if (wParam == 0u) {
            save_focus(hwnd);
        }
        return w16_DefWindowProc(hwnd, msg, wParam, lParam);
    case DM_GETDEFID:
        if (d != NULL && d->defid != 0u) {
            return (int32_t)(((uint32_t)DC_HASDEFID << 16) | d->defid);
        }
        return 0;
    case DM_SETDEFID:
        if (d != NULL) {
            d->defid = wParam;
        }
        return 1;
    case WM_NEXTDLGCTL: {
        uint16_t to;
        if ((lParam & 0xFFFF) != 0) {
            to = wParam;
        } else {
            to = next_tab(hwnd, dlg_child_of(hwnd, w16_wnd_focus()), wParam != 0u);
        }
        if (to != 0u) {
            (void)w16_SetFocus(to);
        }
        return 0;
    }
    default:
        return w16_DefWindowProc(hwnd, msg, wParam, lParam);
    }
}

int32_t w16_DefDlgProc(uint16_t hwndDlg, uint16_t uMsg, uint16_t wParam, int32_t lParam)
{
    uint32_t proc;
    if (!w16_wnd_is_window(hwndDlg)) {
        return 0;
    }
    proc = w16_wnd_get_long(hwndDlg, DWL_DLGPROC);
    if (proc != 0u) {
        int16_t r = call_dlgproc(proc, hwndDlg, uMsg, wParam, lParam);
        if (!w16_wnd_is_window(hwndDlg)) {
            return 0;
        }
        if (r != 0) {
            switch (uMsg) {
            case WM_CTLCOLOR:
            case WM_COMPAREITEM:
            case WM_VKEYTOITEM:
            case WM_CHARTOITEM:
            case WM_QUERYDRAGICON:
            case WM_INITDIALOG:
                return (int32_t)(uint16_t)r;
            default:
                return vm_s32(w16_wnd_get_long(hwndDlg, DWL_MSGRESULT));
            }
        }
    }
    return dlg_default(hwndDlg, uMsg, wParam, lParam);
}

int32_t w16_dialog_proc(uint16_t hwnd, uint16_t msg, uint16_t wParam, uint32_t lParam)
{
    return w16_DefDlgProc(hwnd, msg, wParam, (int32_t)lParam);
}

int32_t w16_SendDlgItemMessage(uint16_t hwndDlg, int16_t idDlgItem, uint16_t uMsg, uint16_t wParam,
                               int32_t lParam)
{
    uint16_t h = w16_GetDlgItem(hwndDlg, idDlgItem);
    if (h == 0u) {
        return 0;
    }
    return w16_send(h, uMsg, wParam, (uint32_t)lParam);
}

/* ---- templates --------------------------------------------------------------------------------- */

static int name_eq_ci(const char *a, const char *b)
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

/* the DIALOG resource named by a far pointer (integer id, "#nnn" or a name) */
static const NeResource *find_dialog(vptr_t name)
{
    const NeFile *ne = ne_loaded();
    char s[16];
    uint32_t i;
    if (ne == NULL) {
        return NULL;
    }
    if (VM_SEL(name) == 0u) {
        return ne_find_resource(ne, RT_DIALOG, VM_OFF(name));
    }
    for (i = 0; i + 1u < sizeof s; i++) {
        s[i] = (char)mem_rd8(fp_add(name, i));
        if (s[i] == '\0') {
            break;
        }
    }
    s[sizeof s - 1u] = '\0';
    if (s[0] == '#') {
        uint32_t v = 0;
        for (i = 1; s[i] >= '0' && s[i] <= '9'; i++) {
            v = v * 10u + (uint32_t)(s[i] - '0');
        }
        return ne_find_resource(ne, RT_DIALOG, (uint16_t)v);
    }
    for (i = 0; i < (uint32_t)ne->nres; i++) {
        const NeResource *r = &ne->res[i];
        if (r->type_id == RT_DIALOG && r->name_id == 0u && name_eq_ci(r->name, s)) {
            return r;
        }
    }
    return NULL;
}

/* template reader over the scratch copy */
typedef struct Tpl {
    vptr_t base;
    uint32_t len;
    uint32_t at;
    int bad;
} Tpl;

static uint8_t t8(Tpl *t)
{
    if (t->at + 1u > t->len) {
        t->bad = 1;
        return 0;
    }
    return mem_rd8(fp_add(t->base, t->at++));
}

static uint16_t t16(Tpl *t)
{
    uint16_t lo = t8(t);
    return (uint16_t)(lo | ((uint16_t)t8(t) << 8));
}

/* a string field: returns its far pointer (0 for an empty or ordinal field), skipping it */
static vptr_t tstr(Tpl *t, char *out, uint32_t outsize, uint16_t *ordinal)
{
    vptr_t p = fp_add(t->base, t->at);
    uint32_t n = 0;
    uint8_t c;
    if (ordinal != NULL) {
        *ordinal = 0u;
    }
    if (t->at < t->len && mem_rd8(p) == 0xFFu) {
        (void)t8(t);
        if (ordinal != NULL) {
            *ordinal = t16(t);
        } else {
            (void)t16(t);
        }
        if (outsize > 0u) {
            out[0] = '\0';
        }
        return p;
    }
    do {
        c = t8(t);
        if (n + 1u < outsize) {
            out[n++] = (char)c;
        }
    } while (c != 0u && !t->bad);
    if (outsize > 0u) {
        out[n < outsize ? n : outsize - 1u] = '\0';
    }
    return p;
}

static int16_t du_x(int16_t v)
{
    return (int16_t)((int32_t)v * DLG_BASE_X / 4);
}

static int16_t du_y(int16_t v)
{
    return (int16_t)((int32_t)v * DLG_BASE_Y / 8);
}

/* Windows-1252 copy of a host string into the scratch selector */
static vptr_t scratch_str(const char *s)
{
    uint32_t n = (uint32_t)strlen(s) + 1u;
    vptr_t p = w16_scratch_alloc(n);
    if (p != 0u) {
        mem_write_bytes(p, s, n);
    }
    return p;
}

static const char *const g_predef[6] = { "BUTTON", "EDIT", "STATIC", "LISTBOX", "SCROLLBAR", "COMBOBOX" };

uint16_t w16_CreateDialog(uint16_t hinst, vptr_t lpszDlgTemp, uint16_t hwndOwner, vptr_t dlgprc)
{
    const NeFile *ne = ne_loaded();
    const NeResource *res = find_dialog(lpszDlgTemp);
    uint32_t mark;
    Tpl t;
    uint32_t style;
    uint8_t count;
    int16_t x;
    int16_t y;
    int16_t cx;
    int16_t cy;
    char menu[40];
    char cls[40];
    char caption[256];
    vptr_t pcls;
    vptr_t pcap;
    uint16_t menu_ord;
    uint16_t font = 0;
    uint32_t exstyle = 0;
    W16Rect r;
    uint16_t hdlg;
    DlgInfo *d;
    uint16_t first_tab;
    int i;
    if (res == NULL || ne == NULL || res->offset + res->length > ne->size || res->length < 13u) {
        return 0;
    }
    mark = w16_scratch_mark();
    t.base = w16_scratch_alloc(res->length);
    t.len = res->length;
    t.at = 0;
    t.bad = 0;
    if (t.base == 0u) {
        return 0;
    }
    mem_write_bytes(t.base, ne->data + res->offset, res->length);
    style = (uint32_t)t16(&t);
    style |= (uint32_t)t16(&t) << 16;
    count = t8(&t);
    x = (int16_t)t16(&t);
    y = (int16_t)t16(&t);
    cx = (int16_t)t16(&t);
    cy = (int16_t)t16(&t);
    (void)tstr(&t, menu, sizeof menu, &menu_ord);
    pcls = tstr(&t, cls, sizeof cls, NULL);
    pcap = tstr(&t, caption, sizeof caption, NULL);
    if (menu[0] != '\0' || menu_ord != 0u) {
        w16_scratch_release(mark);
        vm_fault(VM_FAULT_INTERNAL, 0u, "CreateDialog: dialog templates with menus are not implemented");
        return 0;
    }
    if (cls[0] == '\0') {
        strcpy(cls, "#32770");
        pcls = scratch_str(cls);
    }
    if (style & DS_SETFONT) {
        char face[32];
        uint16_t pt = t16(&t);
        vptr_t lf;
        (void)tstr(&t, face, sizeof face, NULL);
        lf = w16_scratch_alloc(50u);
        if (lf != 0u) {
            mem_wr16(lf, (uint16_t)(-(int16_t)((pt * 96u + 36u) / 72u)));  /* lfHeight: -MulDiv(pt, 96, 72) */
            mem_wr16(fp_add(lf, 8u), 700u);                             /* lfWeight FW_BOLD */
            mem_write_bytes(fp_add(lf, 18u), face, (uint32_t)strlen(face) + 1u);
            font = w16_CreateFontIndirect(lf);
        }
    }
    if (t.bad) {
        w16_scratch_release(mark);
        return 0;
    }
    /* Port adaptation (FIDELITY F104; the user's report of 2026-10-10: "About popup window is a bit
     * larger than its own content"), civ64 only (w16_fit_layout): the About box, DIALOG 129
     * (CIVDIALOG, 305 x 120, no controls), is read as 303 x 119.  GR_DialogOpen (1098:13AC..13DF)
     * converts the created window's rectangle, frame included, back with PixelsToDialogUnits
     * (1098:0D43: x * 4 / baseX, y * 8 / baseY), which leaves a client one dialog frame smaller
     * than the template: 301 x 116 with base units 8 x 16 and SM_CXDLGFRAME 4, the same in the
     * original with these values; ShowAboutBox's picture is 299 x 115 at 0,0 on a client the game
     * clears white, so a white strip 2 pixels wide and 1 high showed at the right and bottom.  At
     * 303 x 119 the client is 299 x 115. */
    if (w16_fit_layout && res->name_id == 129u && count == 0u && cx == 305 && cy == 120 &&
        strcmp(cls, "CIVDIALOG") == 0) {
        cx = 303;
        cy = 119;
    }
    {
        static char msg[96];
        uint32_t n = 0;
        uint32_t k;
        const char *head = "w16: CreateDialog ";
        uint16_t idv = res->name_id;
        char num[8];
        int nd = 0;
        for (k = 0; head[k] != '\0'; k++) {
            msg[n++] = head[k];
        }
        do {
            num[nd++] = (char)('0' + idv % 10u);
            idv = (uint16_t)(idv / 10u);
        } while (idv != 0u && nd < 6);
        while (nd > 0) {
            msg[n++] = num[--nd];
        }
        msg[n++] = ' ';
        for (k = 0; cls[k] != '\0' && n + 12u < sizeof msg; k++) {
            msg[n++] = cls[k];
        }
        msg[n++] = ' ';
        msg[n++] = (char)('0' + count / 10u % 10u);
        msg[n++] = (char)('0' + count % 10u);
        msg[n] = '\0';
        host_log(msg);
    }
    if (style & DS_MODALFRAME) {
        exstyle |= WS_EX_DLGMODALFRAME;
    }
    r.l = du_x(x);
    r.t = du_y(y);
    r.r = (int16_t)(r.l + du_x(cx));
    r.b = (int16_t)(r.t + du_y(cy));
    w16_wnd_adjust_rect(&r, style & ~WS_VISIBLE, exstyle, 0);
    if (!(style & WS_CHILD) && !(style & DS_ABSALIGN) && hwndOwner != 0u &&
        w16_wnd_is_window(hwndOwner)) {
        int32_t ox;
        int32_t oy;
        w16_wnd_client_origin(hwndOwner, &ox, &oy);
        r.l = (int16_t)(r.l + ox);
        r.r = (int16_t)(r.r + ox);
        r.t = (int16_t)(r.t + oy);
        r.b = (int16_t)(r.b + oy);
    }
    hdlg = w16_create_window(exstyle, cls, pcls, pcap, style & ~WS_VISIBLE, r.l, r.t,
                             (int16_t)(r.r - r.l), (int16_t)(r.b - r.t), hwndOwner, 0u, hinst, 0u);
    if (hdlg == 0u) {
        if (font != 0u) {
            (void)w16_DeleteObject(font);
        }
        w16_scratch_release(mark);
        return 0;
    }
    W16_TRACE("dialog", res->name_id, hdlg, res->name_id == 0u ? res->name : NULL);
    (void)w16_SetWindowLong(hdlg, DWL_DLGPROC, (int32_t)dlgprc);
    d = info(hdlg);
    memset(d, 0, sizeof *d);
    d->used = 1u;
    if (font != 0u) {
        d->font = font;
        d->own_font = 1u;
        (void)w16_send(hdlg, WM_SETFONT, font, 0u);
    }
    for (i = 0; i < count && w16_wnd_is_window(hdlg); i++) {
        int16_t ix = (int16_t)t16(&t);
        int16_t iy = (int16_t)t16(&t);
        int16_t icx = (int16_t)t16(&t);
        int16_t icy = (int16_t)t16(&t);
        uint16_t id = t16(&t);
        uint32_t istyle = (uint32_t)t16(&t);
        char icls[40];
        char itext[256];
        vptr_t picls;
        vptr_t pitext;
        uint8_t ninfo;
        vptr_t pinfo = 0u;
        uint16_t hctl;
        int16_t l;
        int16_t tp;
        istyle |= (uint32_t)t16(&t) << 16;
        if (t.at < t.len && (mem_rd8(fp_add(t.base, t.at)) & 0x80u) != 0u) {
            uint8_t k = t8(&t);
            if (k < 0x80u || k > 0x85u) {
                w16_scratch_release(mark);
                (void)w16_DestroyWindow(hdlg);
                return 0;
            }
            strcpy(icls, g_predef[k - 0x80u]);
            picls = scratch_str(icls);
        } else {
            picls = tstr(&t, icls, sizeof icls, NULL);
        }
        pitext = tstr(&t, itext, sizeof itext, NULL);
        ninfo = t8(&t);
        if (ninfo != 0u) {
            pinfo = fp_add(t.base, t.at);
            t.at += ninfo;
        }
        if (t.bad || t.at > t.len) {
            w16_scratch_release(mark);
            (void)w16_DestroyWindow(hdlg);
            return 0;
        }
        l = du_x(ix);
        tp = du_y(iy);
        hctl = w16_create_window(0u, icls, picls, pitext, istyle | WS_CHILD, l, tp,
                                 (int16_t)(du_x((int16_t)(ix + icx)) - l),
                                 (int16_t)(du_y((int16_t)(iy + icy)) - tp), hdlg, id, hinst, pinfo);
        if (hctl == 0u) {
            w16_scratch_release(mark);
            if (w16_wnd_is_window(hdlg)) {
                (void)w16_DestroyWindow(hdlg);
            }
            return 0;
        }
        if (d->defid == 0u && w16_wnd_class_is(hctl, "BUTTON") && (istyle & 0x0Fu) == 1u) {
            d->defid = id;            /* BS_DEFPUSHBUTTON */
        }
        if (font != 0u) {
            (void)w16_send(hctl, WM_SETFONT, font, 0u);
        }
    }
    w16_scratch_release(mark);
    if (!w16_wnd_is_window(hdlg)) {
        return 0;
    }
    W16_OBS_CREATE(OBS_DLG_CREATE, hdlg, w16_wnd_style(hdlg), exstyle, hwndOwner, 0u, res->name_id,
                   lpszDlgTemp);
    first_tab = next_tab(hdlg, 0u, 0);
    if (w16_send(hdlg, WM_INITDIALOG, first_tab, 0u) != 0 && first_tab != 0u &&
        w16_wnd_is_window(first_tab)) {
        dlg_set_focus(hdlg, first_tab);
    }
    if (w16_wnd_is_window(hdlg) && (style & WS_VISIBLE)) {
        (void)w16_ShowWindow(hdlg, 1);
    }
    return w16_wnd_is_window(hdlg) ? hdlg : 0u;
}

/* ---- IsDialogMessage ---------------------------------------------------------------------------- */

int16_t w16_IsDialogMessage(uint16_t hwndDlg, vptr_t lpmsg)
{
    uint16_t hwnd = mem_rd16(lpmsg);
    uint16_t message = mem_rd16(fp_add(lpmsg, 2u));
    uint16_t wParam = mem_rd16(fp_add(lpmsg, 4u));
    if (!w16_wnd_is_window(hwndDlg) || hwnd == 0u ||
        (hwnd != hwndDlg && !w16_IsChild(hwndDlg, hwnd))) {
        return 0;
    }
    if (message == WM_KEYDOWN) {
        uint16_t code = (uint16_t)w16_send(hwnd, WM_GETDLGCODE, 0u, 0u);
        uint16_t focus_ctl = dlg_child_of(hwndDlg, hwnd);
        switch (wParam) {
        case VK_TAB:
            if (!(code & (DLGC_WANTTAB | DLGC_WANTALLKEYS))) {
                uint16_t to = next_tab(hwndDlg, focus_ctl, (w16_queue_key(VK_SHIFT) & 0x80u) != 0u);
                if (to != 0u) {
                    (void)w16_SetFocus(to);
                }
                return 1;
            }
            break;
        case VK_LEFT:
        case VK_UP:
        case VK_RIGHT:
        case VK_DOWN:
            if (!(code & (DLGC_WANTARROWS | DLGC_WANTALLKEYS))) {
                uint16_t to = next_group(hwndDlg, focus_ctl, wParam == VK_LEFT || wParam == VK_UP);
                if (to != 0u && to != focus_ctl) {
                    (void)w16_SetFocus(to);
                }
                return 1;
            }
            break;
        case VK_RETURN:
            if (!(code & DLGC_WANTALLKEYS)) {
                uint16_t id;
                uint16_t hctl;
                if (focus_ctl != 0u && (code & (DLGC_DEFPUSHBUTTON | DLGC_UNDEFPUSHBUTTON)) != 0u) {
                    id = (uint16_t)w16_GetDlgCtrlID(focus_ctl);
                } else {
                    uint32_t def = (uint32_t)w16_send(hwndDlg, DM_GETDEFID, 0u, 0u);
                    id = (uint16_t)((def >> 16) == DC_HASDEFID ? (def & 0xFFFFu) : IDOK);
                }
                hctl = w16_GetDlgItem(hwndDlg, (int16_t)id);
                if (hctl == 0u || w16_IsWindowEnabled(hctl)) {
                    (void)send_command(hwndDlg, id, hctl);
                }
                return 1;
            }
            break;
        case VK_ESCAPE:
            if (!(code & DLGC_WANTALLKEYS)) {
                (void)send_command(hwndDlg, IDCANCEL, w16_GetDlgItem(hwndDlg, (int16_t)IDCANCEL));
                return 1;
            }
            break;
        default:
            break;
        }
    }
    (void)w16_TranslateMessage(lpmsg);
    (void)w16_DispatchMessage(lpmsg);
    return 1;
}

/* ---- a character for a dialog (extension FCE) ------------------------------------------------------- */

/* Extension FCE (docs/ext-FCE-record.md; the header's last rule): WM_CHAR ch with lParam lparam posted as input whose
 * window is hdlg, when hdlg is a top-level dialog of this manager (CreateDialog), visible and enabled, without an
 * IDCANCEL control.  0: posted; -1: the input queue is full (dropped); 1: refused (nothing posted). */
int w16_dlg_post_char(uint16_t hdlg, uint16_t ch, uint32_t lparam)
{
    DlgInfo *d = info(hdlg);
    if (d == NULL || !d->used || !w16_wnd_is_window(hdlg) || (w16_wnd_style(hdlg) & WS_CHILD) != 0u ||
        !usable(hdlg) || w16_GetDlgItem(hdlg, (int16_t)IDCANCEL) != 0u) {
        return 1;
    }
    return w16_queue_post_input(hdlg, W16_WM_CHAR, ch, lparam, 0, 0);
}
