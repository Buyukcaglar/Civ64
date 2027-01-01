/*
 * user_msgbox.c - MessageBox of the Win16 emulation (phase 4, P4-6; portable C): the modal message
 * box, a popup window of the built-in class "#MsgBox" (registered by user_wnd.c at the first box)
 * with BUTTON controls (user_ctl.c), and its loop.
 *
 * Recorded rules (platform facts (inferred) from the Windows 3.1 SDK's description of MessageBox;
 * the layout, pixels, icon images and the points marked "choice" are choices, FIDELITY F79):
 *  - Buttons by fuStyle & 0x0F: MB_OK "OK"; MB_OKCANCEL "OK", "Cancel"; MB_ABORTRETRYIGNORE
 *    "Abort", "Retry", "Ignore"; MB_YESNOCANCEL "Yes", "No", "Cancel"; MB_YESNO "Yes", "No";
 *    MB_RETRYCANCEL "Retry", "Cancel"; their ids IDOK 1, IDCANCEL 2, IDABORT 3, IDRETRY 4,
 *    IDIGNORE 5, IDYES 6, IDNO 7 are the result.  Mnemonics: A, R, I, Y, N (choice: the letters
 *    are not drawn underlined, BUTTON draws its text as given).  MB_DEFBUTTON2 / MB_DEFBUTTON3
 *    (0x100 / 0x200) make the second / third button the default (BS_DEFPUSHBUTTON, with the
 *    focus), when there is one; otherwise the first.  An unknown button code gives MB_OK (choice).
 *  - The icon by fuStyle & 0xF0: MB_ICONHAND 0x10, MB_ICONQUESTION 0x20, MB_ICONEXCLAMATION 0x30,
 *    MB_ICONASTERISK 0x40, other values none; MessageBeep(that icon value, 0 for none) when the
 *    box opens.  The
 *    icons are 32 x 32 squares with a black frame: red with a white "X", white with a black "?",
 *    yellow with a black "!", white with a blue "i" (system font; choice: Windows' icon images are
 *    not reproduced).
 *  - The window: WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_CLIPCHILDREN with WS_EX_DLGMODALFRAME, owned
 *    by hwndParent's top-level window; the caption is lpszCaption, "Error" when it is NULL; a white
 *    client area.  The text (system font, black) is split at '\n' ("\r\n" too) and wrapped at
 *    spaces (a word longer than a line is broken) to MB_TEXT_W pixels, at most MB_LINES lines;
 *    it starts MB_MARGIN pixels in (2 * MB_MARGIN + 32 with an icon, which is at (MB_MARGIN,
 *    MB_MARGIN), the text then centred on the icon when it is lower) and MB_MARGIN down.  The
 *    buttons, 40 x 14 dialog units (GetDialogBaseUnits), MB_GAP pixels apart, are centred
 *    MB_MARGIN pixels below the text and the icon; the client area is MB_MARGIN wider and lower
 *    than its contents; the window is centred on the screen (choice).
 *  - The modal loop: the owner (hwndParent's top-level window; the desktop window or none: no
 *    owner) is disabled while the box is open and enabled again before the box is destroyed, if
 *    it was enabled; with MB_SYSTEMMODAL (0x1000) or MB_TASKMODAL (0x2000) every enabled visible
 *    top-level window is disabled so, at most MB_OFF of them (F16; one application: both disable
 *    the program's windows, task-modal, choice); a capture is released first (choice, as Windows' WM_CANCELMODE); the box is shown and activated with the focus on the default
 *    button.  Every message is read with PeekMessage(PM_REMOVE) (one API step per iteration).  A
 *    WM_KEYDOWN for the box or one of its buttons: Return chooses the focused button (else the
 *    default one); Escape chooses Cancel when there is one, OK when it is the only button, else
 *    nothing; Tab, Right and Down move the focus to the next button, Shift+Tab, Left and Up to
 *    the previous one (wrapping).  A WM_CHAR for them other than Space chooses the button with that
 *    mnemonic (upper or lower case).  Every other message is translated and dispatched (Space
 *    presses and clicks the focused button; WM_PAINT and WM_TIMER of other windows).  A button's
 *    WM_COMMAND (BN_CLICKED) chooses it; WM_CLOSE (the system menu's Close, Alt+F4) acts as
 *    Escape.  WM_QUIT ends the box with IDCANCEL and is posted again; the box's destruction by
 *    another party ends it with IDCANCEL (choice).  A box opened while another one is open (by a
 *    procedure the loop dispatched to) runs its own loop; the outer box keeps painting and its
 *    choice is kept until its own loop runs again.  The window that had the focus before gets it
 *    back when it still exists; else the window active before the box is activated again unless
 *    it is minimized (F16, F17).
 */
#include <string.h>

#include "host.h"
#include "queue.h"
#include "vm.h"
#include "w16_api.h"
#include "w16_int.h"
#include "w16_obs.h"

#define WM_PAINT 0x000Fu
#define WM_CLOSE 0x0010u
#define WM_KEYDOWN 0x0100u
#define WM_CHAR 0x0102u
#define WM_COMMAND 0x0111u

#define WS_POPUP 0x80000000u
#define WS_CHILD 0x40000000u
#define WS_VISIBLE 0x10000000u
#define WS_CLIPCHILDREN 0x02000000u
#define WS_CAPTION 0x00C00000u
#define WS_SYSMENU 0x00080000u
#define WS_TABSTOP 0x00010000u
#define WS_EX_DLGMODALFRAME 0x00000001u
#define BS_PUSHBUTTON 0x0000u
#define BS_DEFPUSHBUTTON 0x0001u

#define VK_TAB 0x09u
#define VK_RETURN 0x0Du
#define VK_SHIFT 0x10u
#define VK_ESCAPE 0x1Bu
#define VK_LEFT 0x25u
#define VK_UP 0x26u
#define VK_RIGHT 0x27u
#define VK_DOWN 0x28u

#define IDOK 1
#define IDCANCEL 2

/* layout (choice, FIDELITY F79) */
#define MB_LINES 24
#define MB_LINE_LEN 160
#define MB_TEXT_W 400
#define MB_MARGIN 16
#define MB_GAP 8
#define MB_ICON 32
#define MB_OFF 32                 /* top-level windows a system- or task-modal box disables */

typedef struct MsgBox {
    uint16_t hwnd;
    int nbtn;
    uint16_t btn[3];
    int id[3];
    int def;                      /* the default button's index */
    int icon;                     /* fuStyle & 0xF0, 0: none */
    int nlines;
    char line[MB_LINES][MB_LINE_LEN];
    int text_x;
    int text_y;
    int result;                   /* 0 until a button is chosen */
    struct MsgBox *outer;         /* the box open when this one opened */
} MsgBox;

static MsgBox *g_mb;              /* the innermost open box; the others through `outer` */

static const char *const g_label[8] = { "", "OK", "Cancel", "Abort", "Retry", "Ignore", "Yes", "No" };
static const char g_mnemonic[8] = { 0, 0, 0, 'A', 'R', 'I', 'Y', 'N' };

static int16_t (*g_hook)(uint16_t, vptr_t, vptr_t, uint16_t);  /* the test seam (w16_int.h) */

void w16_msgbox_reset(void)
{
    g_mb = NULL;                  /* the hook stays: tests set it around a reset */
}

void w16_msgbox_set_hook(int16_t (*hook)(uint16_t hwndParent, vptr_t lpszText, vptr_t lpszTitle,
                                          uint16_t fuStyle))
{
    g_hook = hook;
}

#if CIV_OBSERVER
/* ---- extension D5b: the read-only accessor for the observer's w16q_msgbox (w16_obs.c; draft A 5.2,
 * A-B3) ----
 * The record of the open box whose window is h, copied: found on the g_mb chain (innermost first), and
 * only while its window is visible (from w16_ShowWindow on; before that the buttons may still be being
 * created).  It writes nothing in w16 and allocates nothing.  0 for any other window, including the box
 * at its OBS_WND_CREATE (g_mb is set after the create returns) and at its OBS_WND_DESTROY (g_mb is
 * restored before DestroyWindow). */
int w16_msgbox_info(uint16_t h, W16qMsgBox *out)
{
    const MsgBox *b = g_mb;
    int k;
    int i;
    memset(out, 0, sizeof *out);
    while (b != NULL && b->hwnd != h) {
        b = b->outer;
    }
    if (h == 0u || b == NULL || !w16_wnd_is_window(h) || !w16_wnd_visible(h)) {
        return 0;
    }
    out->hwnd = b->hwnd;
    out->nlines = (int16_t)(b->nlines < W16Q_MB_LINES ? b->nlines : W16Q_MB_LINES);
    for (i = 0; i < out->nlines; i++) {
        memcpy(out->line[i], b->line[i], W16Q_MB_LINE_LEN);
        out->line[i][W16Q_MB_LINE_LEN - 1] = '\0';
    }
    out->text_x = (int16_t)b->text_x;
    out->text_y = (int16_t)b->text_y;
    out->icon = (int16_t)b->icon;
    out->nbtn = (int16_t)(b->nbtn < 3 ? b->nbtn : 3);
    out->def = (int16_t)b->def;
    for (k = 0; k < out->nbtn; k++) {
        out->btn[k].id = (int16_t)b->id[k];
        out->btn[k].hwnd = b->btn[k];
        if (b->id[k] >= 0 && b->id[k] < 8) {
            strncpy(out->btn[k].label, g_label[b->id[k]], sizeof out->btn[k].label - 1u);
        }
    }
    return 1;
}
#endif

static void read_cstr(vptr_t p, char *buf, size_t size)
{
    size_t i;
    for (i = 0; i + 1u < size; i++) {
        buf[i] = (char)mem_rd8(fp_add(p, (uint32_t)i));
        if (buf[i] == '\0') {
            return;
        }
    }
    buf[i] = '\0';
}

static void add_line(MsgBox *b, const char *s, int n)
{
    if (b->nlines >= MB_LINES) {
        return;
    }
    if (n >= MB_LINE_LEN) {
        n = MB_LINE_LEN - 1;
    }
    memcpy(b->line[b->nlines], s, (size_t)n);
    b->line[b->nlines][n] = '\0';
    b->nlines++;
}

/* split and wrap the text (rule above); returns the widest line's width */
static int32_t layout_text(MsgBox *b, const char *text)
{
    int face = w16_font_system_face();
    int32_t widest = 0;
    const char *p = text;
    for (;;) {
        const char *end = strchr(p, '\n');
        int n = end != NULL ? (int)(end - p) : (int)strlen(p);
        if (n > 0 && p[n - 1] == '\r') {
            n--;
        }
        for (;;) {
            int fit = n;
            int32_t w;
            while (fit > 1 && w16_font_width(face, (const uint8_t *)p, fit) > MB_TEXT_W) {
                int k = fit - 1;
                while (k > 0 && p[k] != ' ') {
                    k--;
                }
                fit = k > 0 ? k : fit - 1;     /* at the last space, or one character less */
            }
            w = w16_font_width(face, (const uint8_t *)p, fit);
            widest = w > widest ? w : widest;
            add_line(b, p, fit);
            if (fit >= n) {
                break;
            }
            p += fit;
            n -= fit;
            while (n > 0 && *p == ' ') {
                p++;
                n--;
            }
            if (n == 0) {
                break;
            }
        }
        if (end == NULL) {
            break;
        }
        p = end + 1;
    }
    return widest;
}

static void draw_icon(uint16_t hdc, int icon)
{
    static const char glyph[4] = { 'X', '?', '!', 'i' };
    static const uint32_t face_rgb[4] = { 0x0000FFu, 0xFFFFFFu, 0x00FFFFu, 0xFFFFFFu };
    static const uint32_t mark_rgb[4] = { 0xFFFFFFu, 0x000000u, 0x000000u, 0xFF0000u };
    int k = (icon >> 4) - 1;
    uint32_t mark;
    vptr_t rc;
    vptr_t s;
    W16Rect r;
    int font;
    uint16_t br;
    if (k < 0 || k > 3) {
        return;
    }
    mark = w16_scratch_mark();
    rc = w16_scratch_alloc(8u);
    s = w16_scratch_alloc(2u);
    if (rc != 0u && s != 0u) {
        r.l = MB_MARGIN;
        r.t = MB_MARGIN;
        r.r = MB_MARGIN + MB_ICON;
        r.b = MB_MARGIN + MB_ICON;
        w16_rect_write(rc, &r);
        br = w16_CreateSolidBrush(face_rgb[k]);
        (void)w16_FillRect(hdc, rc, br);
        (void)w16_DeleteObject(br);
        (void)w16_FrameRect(hdc, rc, w16_GetStockObject(4));          /* BLACK_BRUSH */
        font = w16_font_system_face();
        mem_wr8(s, (uint8_t)glyph[k]);
        (void)w16_SetBkMode(hdc, 1);                                  /* TRANSPARENT */
        (void)w16_SetTextColor(hdc, mark_rgb[k]);
        (void)w16_TextOut(hdc,
                          (int16_t)(MB_MARGIN + (MB_ICON - w16_font_width(font, (const uint8_t *)&glyph[k], 1)) / 2),
                          (int16_t)(MB_MARGIN + (MB_ICON - w16_font_height(font)) / 2), s, 1);
    }
    w16_scratch_release(mark);
}

static void paint(MsgBox *b)
{
    uint32_t mark = w16_scratch_mark();
    vptr_t ps = w16_scratch_alloc(32u);
    vptr_t s = w16_scratch_alloc(MB_LINE_LEN);
    int fh = w16_font_height(w16_font_system_face());
    uint16_t hdc;
    int i;
    if (ps != 0u && s != 0u) {
        hdc = w16_BeginPaint(b->hwnd, ps);
        if (b->icon != 0) {
            draw_icon(hdc, b->icon);
        }
        (void)w16_SetBkMode(hdc, 1);
        (void)w16_SetTextColor(hdc, 0x000000u);
        for (i = 0; i < b->nlines; i++) {
            int n = (int)strlen(b->line[i]);
            mem_write_bytes(s, b->line[i], (uint32_t)n);
            (void)w16_TextOut(hdc, (int16_t)b->text_x, (int16_t)(b->text_y + i * fh), s, (int16_t)n);
        }
        (void)w16_EndPaint(b->hwnd, ps);
    }
    w16_scratch_release(mark);
}

static int has_id(const MsgBox *b, int id)
{
    int k;
    for (k = 0; k < b->nbtn; k++) {
        if (b->id[k] == id) {
            return 1;
        }
    }
    return 0;
}

/* Escape and WM_CLOSE (rule above) */
static int escape_id(const MsgBox *b)
{
    if (has_id(b, IDCANCEL)) {
        return IDCANCEL;
    }
    return b->nbtn == 1 && b->id[0] == IDOK ? IDOK : 0;
}

int32_t w16_msgbox_proc(uint16_t hwnd, uint16_t msg, uint16_t wParam, uint32_t lParam)
{
    MsgBox *b = g_mb;
    while (b != NULL && b->hwnd != hwnd) {
        b = b->outer;
    }
    if (b == NULL) {
        return w16_DefWindowProc(hwnd, msg, wParam, (int32_t)lParam);
    }
    switch (msg) {
    case WM_PAINT:
        paint(b);
        return 0;
    case WM_COMMAND:
        if (b->result == 0 && (lParam >> 16) == 0u && has_id(b, wParam)) {
            b->result = wParam;                 /* BN_CLICKED */
        }
        return 0;
    case WM_CLOSE:
        if (b->result == 0) {
            b->result = escape_id(b);
        }
        return 0;
    default:
        return w16_DefWindowProc(hwnd, msg, wParam, (int32_t)lParam);
    }
}

/* the focus's button index, -1: none */
static int focus_index(const MsgBox *b)
{
    uint16_t f = w16_wnd_focus();
    int k;
    for (k = 0; k < b->nbtn; k++) {
        if (b->btn[k] != 0u && b->btn[k] == f) {
            return k;
        }
    }
    return -1;
}

static uint8_t upper(uint8_t c)
{
    return (uint8_t)(c >= 'a' && c <= 'z' ? c - 0x20u : c);
}

/* a key message for the box or its buttons (rule above); 1: handled */
static int box_key(MsgBox *b, uint16_t m, uint16_t wp)
{
    int f;
    int k;
    if (m == WM_KEYDOWN) {
        f = focus_index(b);
        switch (wp) {
        case VK_RETURN:
            b->result = b->id[f >= 0 ? f : b->def];
            return 1;
        case VK_ESCAPE:
            b->result = escape_id(b);
            return 1;
        case VK_TAB:
        case VK_LEFT:
        case VK_UP:
        case VK_RIGHT:
        case VK_DOWN: {
            int back = wp == VK_LEFT || wp == VK_UP ||
                       (wp == VK_TAB && (w16_queue_key((uint8_t)VK_SHIFT) & 0x80u) != 0u);
            int to = ((f >= 0 ? f : b->def) + (back ? b->nbtn - 1 : 1)) % b->nbtn;
            if (b->btn[to] != 0u) {
                (void)w16_SetFocus(b->btn[to]);
            }
            return 1;
        }
        default:
            return 0;
        }
    }
    if (m == WM_CHAR && wp != ' ') {
        for (k = 0; k < b->nbtn; k++) {
            if (g_mnemonic[b->id[k]] != 0 && (uint8_t)g_mnemonic[b->id[k]] == upper((uint8_t)wp)) {
                b->result = b->id[k];
            }
        }
        return 1;
    }
    return 0;
}

/* a host string in the scratch selector (released by the caller's mark) */
static vptr_t scratch_str(const char *s)
{
    uint32_t n = (uint32_t)strlen(s) + 1u;
    vptr_t p = w16_scratch_alloc(n);
    if (p != 0u) {
        mem_write_bytes(p, s, n);
    }
    return p;
}

int16_t w16_MessageBox(uint16_t hwndParent, vptr_t lpszText, vptr_t lpszTitle, uint16_t fuStyle)
{
    static const int sets[6][3] = { { 1, 0, 0 }, { 1, 2, 0 }, { 3, 4, 5 }, { 6, 7, 2 }, { 6, 7, 0 },
                                     { 4, 2, 0 } };
    static char text[1024];
    MsgBox *b;
    char title[128];
    uint32_t base = w16_GetDialogBaseUnits();
    int bw = (int)(40u * (base & 0xFFFFu) / 4u);
    int bh = (int)(14u * (base >> 16) / 8u);
    int fh = w16_font_height(w16_font_system_face());
    int set = fuStyle & 0x0F;
    int cw;
    int ch;
    int top;
    int k;
    int32_t tw;
    uint16_t owner = hwndParent != 0u && w16_wnd_is_window(hwndParent) &&
                     hwndParent != w16_GetDesktopWindow() ? hwndParent : 0u;
    uint16_t prev_focus = w16_wnd_focus();
    uint16_t prev_active = w16_wnd_active();
    uint16_t off[MB_OFF];
    int noff = 0;
    uint16_t hinst = 0u;
    int owner_disabled = 0;
    W16Rect r;
    uint32_t mark;
    vptr_t msg;
    int16_t result;
    if (g_hook != NULL) {
        result = g_hook(hwndParent, lpszText, lpszTitle, fuStyle);
        if (result != 0) {
            return result;
        }
    }
    b = (MsgBox *)host_alloc(sizeof *b);
    memset(b, 0, sizeof *b);
    b->outer = g_mb;
    if (lpszText != 0u) {
        read_cstr(lpszText, text, sizeof text);
    } else {
        text[0] = '\0';
    }
    if (lpszTitle != 0u) {
        read_cstr(lpszTitle, title, sizeof title);
    } else {
        strcpy(title, "Error");
    }
    if (set > 5) {
        set = 0;                                /* MB_OK (rule above) */
    }
    for (k = 0; k < 3 && sets[set][k] != 0; k++) {
        b->id[k] = sets[set][k];
    }
    b->nbtn = k;
    b->def = (int)((fuStyle >> 8) & 3u) < b->nbtn ? (int)((fuStyle >> 8) & 3u) : 0;
    b->icon = (fuStyle & 0xF0u) >= 0x10u && (fuStyle & 0xF0u) <= 0x40u ? (int)(fuStyle & 0xF0u) : 0;
    tw = layout_text(b, text);
    b->text_x = b->icon != 0 ? 2 * MB_MARGIN + MB_ICON : MB_MARGIN;
    b->text_y = MB_MARGIN;
    if (b->icon != 0 && b->nlines * fh < MB_ICON) {
        b->text_y = MB_MARGIN + (MB_ICON - b->nlines * fh) / 2;
    }
    top = MB_MARGIN + (b->icon != 0 && b->nlines * fh < MB_ICON ? MB_ICON : b->nlines * fh) + MB_MARGIN;
    cw = b->text_x + (int)tw + MB_MARGIN;
    if (cw < b->nbtn * bw + (b->nbtn - 1) * MB_GAP + 2 * MB_MARGIN) {
        cw = b->nbtn * bw + (b->nbtn - 1) * MB_GAP + 2 * MB_MARGIN;
    }
    ch = top + bh + MB_MARGIN;
    r.l = 0;
    r.t = 0;
    r.r = (int16_t)cw;
    r.b = (int16_t)ch;
    w16_wnd_adjust_rect(&r, WS_POPUP | WS_CAPTION | WS_SYSMENU, WS_EX_DLGMODALFRAME, 0);
    if (owner != 0u) {
        hinst = w16_GetWindowWord(owner, -6);   /* GWW_HINSTANCE */
        owner = w16_wnd_top_level(owner);
        if (owner != 0u && w16_IsWindowEnabled(owner)) {
            (void)w16_EnableWindow(owner, 0);
            owner_disabled = 1;
        }
    }
    if ((fuStyle & 0x3000u) != 0u) {
        uint16_t h;
        for (h = w16_wnd_first_child(w16_GetDesktopWindow()); h != 0u && noff < MB_OFF; h = w16_wnd_next(h)) {
            if (h != owner && w16_wnd_visible(h) && w16_IsWindowEnabled(h)) {
                (void)w16_EnableWindow(h, 0);
                off[noff++] = h;
            }
        }
    }
    if (w16_wnd_capture() != 0u) {
        w16_ReleaseCapture();
    }
    w16_wnd_msgbox_class();
    mark = w16_scratch_mark();
    b->hwnd = w16_create_window(WS_EX_DLGMODALFRAME, "#MsgBox", scratch_str("#MsgBox"), scratch_str(title),
                                WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_CLIPCHILDREN,
                                (int16_t)((W16_SCREEN_W - (r.r - r.l)) / 2),
                                (int16_t)((W16_SCREEN_H - (r.b - r.t)) / 2), (int16_t)(r.r - r.l),
                                (int16_t)(r.b - r.t), owner, 0u, hinst, 0u);
    g_mb = b;
    if (b->hwnd != 0u) {
        int x = (cw - (b->nbtn * bw + (b->nbtn - 1) * MB_GAP)) / 2;
        for (k = 0; k < b->nbtn && w16_wnd_is_window(b->hwnd); k++) {
            b->btn[k] = w16_create_window(0u, "BUTTON", scratch_str("BUTTON"), scratch_str(g_label[b->id[k]]),
                                          WS_CHILD | WS_VISIBLE | WS_TABSTOP |
                                              (k == b->def ? BS_DEFPUSHBUTTON : BS_PUSHBUTTON),
                                          (int16_t)(x + k * (bw + MB_GAP)), (int16_t)top, (int16_t)bw,
                                          (int16_t)bh, b->hwnd, (uint16_t)b->id[k], hinst, 0u);
        }
    }
    w16_scratch_release(mark);
    if (b->hwnd != 0u && w16_wnd_is_window(b->hwnd)) {
        (void)w16_ShowWindow(b->hwnd, 1);       /* SW_SHOWNORMAL */
        if (b->btn[b->def] != 0u && w16_wnd_is_window(b->btn[b->def])) {
            (void)w16_SetFocus(b->btn[b->def]);
        }
        w16_MessageBeep((uint16_t)b->icon);
    }
    mark = w16_scratch_mark();
    msg = w16_scratch_alloc(18u);
    while (b->result == 0 && msg != 0u && b->hwnd != 0u && w16_wnd_is_window(b->hwnd)) {
        uint16_t h;
        uint16_t m;
        uint16_t wp;
        VM_API_STEP();
        if (!w16_PeekMessage(msg, 0u, 0u, 0u, W16_PM_REMOVE)) {
            continue;
        }
        h = mem_rd16(msg);
        m = mem_rd16(fp_add(msg, 2u));
        wp = mem_rd16(fp_add(msg, 4u));
        if (m == W16_WM_QUIT) {
            w16_PostQuitMessage((int16_t)wp);
            break;
        }
        if ((h == b->hwnd || w16_IsChild(b->hwnd, h)) && box_key(b, m, wp)) {
            continue;
        }
        (void)w16_TranslateMessage(msg);
        (void)w16_DispatchMessage(msg);
    }
    w16_scratch_release(mark);
    result = (int16_t)(b->result != 0 ? b->result : IDCANCEL);
    g_mb = b->outer;
    if (owner_disabled && w16_wnd_is_window(owner)) {
        (void)w16_EnableWindow(owner, 1);
    }
    for (k = 0; k < noff; k++) {
        if (w16_wnd_is_window(off[k])) {
            (void)w16_EnableWindow(off[k], 1);
        }
    }
    if (b->hwnd != 0u && w16_wnd_is_window(b->hwnd)) {
        (void)w16_DestroyWindow(b->hwnd);
    }
    if (prev_focus != 0u && w16_wnd_is_window(prev_focus)) {
        (void)w16_SetFocus(prev_focus);
    } else if (prev_active != 0u && w16_wnd_is_window(prev_active) &&
               (w16_wnd_style(prev_active) & 0x20000000u) == 0u) {
        (void)w16_SetFocus(prev_active);        /* not an icon (WS_MINIMIZE) */
    }
    host_free(b);
    return result;
}
