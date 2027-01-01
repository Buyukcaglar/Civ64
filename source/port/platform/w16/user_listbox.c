/*
 * user_listbox.c - the LISTBOX control of the Win16 emulation (phase 4, P4-7; portable C).  The
 * program's list boxes are plain string lists: items 103 of DIALOG 131 and 104 of DIALOG 140
 * (0x50A00001: WS_BORDER | WS_VSCROLL | LBS_NOTIFY) and the "Listbox" that RunListBoxDialog
 * creates (1098:1AB5, 0x40900203: WS_BORDER | WS_HSCROLL | LBS_MULTICOLUMN | LBS_SORT |
 * LBS_NOTIFY).  None is owner-drawn; the program sends WM_SETFONT, LB_ADDSTRING, LB_SETCURSEL,
 * LB_GETCURSEL, LB_GETTEXT, LB_GETCOUNT, LB_SETCOLUMNWIDTH and LB_GETITEMRECT and reads
 * LBN_DBLCLK (1098:1E41, 1170:20A3).
 *
 * Recorded rules (platform facts (inferred) from the Windows 3.1 SDK's description of list boxes;
 * the pixels and the points marked "choice" are choices, FIDELITY F80):
 *  - Styles: LBS_NOTIFY 0x01, LBS_SORT 0x02, LBS_NOREDRAW 0x04 (ignored, choice), LBS_HASSTRINGS
 *    0x40 (the strings are kept anyway), LBS_MULTICOLUMN 0x200, LBS_NOINTEGRALHEIGHT 0x100 (the
 *    height is never adjusted, choice), WS_VSCROLL / WS_HSCROLL; LBS_MULTIPLESEL, LBS_EXTENDEDSEL,
 *    the owner-draw styles, LBS_USETABSTOPS and LBS_WANTKEYBOARDINPUT are not supported (creation
 *    faults, user_ctl.c).
 *  - Items: strings of at most LB_TEXT characters (choice), at most LB_MAX items (item rectangles
 *    are 16-bit: LB_GETITEMRECT is wrong for an item more than about 2,047 rows from the top, F17;
 *    LB_ERRSPACE -2
 *    beyond, choice).  LB_ADDSTRING appends, or with LBS_SORT inserts before the first item that
 *    compares greater (ASCII letters compared without case, choice: Windows uses the language's
 *    collation), and returns the index; LB_INSERTSTRING inserts at wParam (-1: the end; below -1 or
 *    past the end: LB_ERR);
 *    LB_DELETESTRING removes wParam and returns the count left; LB_RESETCONTENT removes all.
 *    The selection follows its item when items are inserted or removed before it, and is cleared
 *    when its item is removed.  An index outside the items returns LB_ERR (-1).
 *  - LB_SETCURSEL(i) selects i (-1: none, returning LB_ERR) and scrolls it into view, without a
 *    notification; LB_GETCURSEL returns the selection or LB_ERR; LB_GETTEXT(i, buffer) copies the
 *    item with its terminator and returns its length; LB_GETTEXTLEN; LB_GETCOUNT; LB_GETTOPINDEX /
 *    LB_SETTOPINDEX (the first visible item); LB_SETCOLUMNWIDTH(pixels); LB_GETITEMRECT(i, RECT
 *    far pointer) writes the item's client rectangle, also for an item scrolled out of view, and
 *    returns 1 (choice).  Other LB_ messages fault.
 *  - Layout: items are the font's height (the WM_SETFONT font, else the system font) and are
 *    drawn from the top of the client area.  One column: as many rows as fit (at least one); the
 *    vertical bar (WS_VSCROLL) scrolls by items, range 0..count - rows, and is hidden when every
 *    item fits.  LBS_MULTICOLUMN: items run down the columns (column width LB_SETCOLUMNWIDTH,
 *    default LB_COLW average character widths, choice); the horizontal bar (WS_HSCROLL) scrolls
 *    by columns and is hidden when every column fits.  Hiding or showing a bar changes the client
 *    area (user_wnd.c) and the layout is computed again.
 *  - Painting: WM_CTLCOLOR(hdc, MAKELONG(list, CTLCOLOR_LISTBOX 2)) to the parent, its brush (else
 *    white) fills the client area; each visible item is drawn with DrawText(DT_SINGLELINE |
 *    DT_NOPREFIX) LB_INSET pixels in, clipped to its rectangle, in the DC's colours and mode as the
 *    parent left them, grey (128,128,128) when the control is disabled.  The selected item: a
 *    COLOR_HIGHLIGHT (0,0,128) rectangle with COLOR_HIGHLIGHTTEXT (white) text.  With the focus,
 *    the selected item (else the first visible one) has a dotted focus rectangle, every other
 *    pixel black, white on the selection (choice: Windows inverts).  The border (WS_BORDER) and
 *    the scroll bars are the window manager's (non-client).  The control repaints itself at once
 *    through GetDC after a change.
 *  - Keys (WM_KEYDOWN): Up / Down move the selection by one item, PgUp / PgDn by a page (one
 *    column: the rows less one; multicolumn: the items of the wholly visible columns), Home / End
 *    to the first / last item; with LBS_MULTICOLUMN
 *    Left / Right move by a column (one column: as Up / Down).  Without a selection every key
 *    selects the first item (choice).  WM_CHAR: a printable character selects the next item after
 *    the selection that starts with it (without case, wrapping).  WM_GETDLGCODE returns
 *    DLGC_WANTARROWS | DLGC_WANTCHARS (0x81), so the dialog manager leaves those keys to the list.
 *  - Mouse: WM_LBUTTONDOWN takes the focus, selects the item under the point (a partly visible
 *    last column counts, F17) and captures;
 *    WM_MOUSEMOVE while captured selects the item under the point (clamped to the visible items;
 *    no automatic scrolling, choice); WM_LBUTTONUP releases; WM_LBUTTONDBLCLK selects the item
 *    under the point and, on an item, notifies LBN_DBLCLK (the class has CS_DBLCLKS).
 *  - Notifications: WM_COMMAND(id, MAKELONG(list, code)) to the parent: with LBS_NOTIFY,
 *    LBN_SELCHANGE 1 whenever a key or the mouse changes the selection and LBN_DBLCLK 2;
 *    always LBN_SETFOCUS 4 and LBN_KILLFOCUS 5.
 *  - WM_VSCROLL / WM_HSCROLL (the window manager's bar tracking, P4-4): SB_LINEUP / SB_LINEDOWN by
 *    one item (column), SB_PAGEUP / SB_PAGEDOWN by a page, SB_THUMBTRACK / SB_THUMBPOSITION to
 *    LOWORD(lParam), SB_TOP / SB_BOTTOM; SB_ENDSCROLL nothing.
 *  - Lifetime (F17): a send can destroy the control (the bar changes' WM_SIZE / WM_NCCALCSIZE,
 *    WM_CTLCOLOR, the notifications); its state is not used after a send that destroyed it.
 */
#include <string.h>

#include "handles.h"
#include "host.h"
#include "prov.h"
#include "vm.h"
#include "w16_api.h"
#include "w16_int.h"
#include "w16_obs.h"

#define WM_NCCREATE 0x0081u
#define WM_NCDESTROY 0x0082u
#define WM_SIZE 0x0005u
#define WM_SETFOCUS 0x0007u
#define WM_KILLFOCUS 0x0008u
#define WM_ENABLE 0x000Au
#define WM_PAINT 0x000Fu
#define WM_ERASEBKGND 0x0014u
#define WM_CTLCOLOR 0x0019u
#define WM_SETFONT 0x0030u
#define WM_GETDLGCODE 0x0087u
#define WM_KEYDOWN 0x0100u
#define WM_CHAR 0x0102u
#define WM_COMMAND 0x0111u
#define WM_HSCROLL 0x0114u
#define WM_VSCROLL 0x0115u
#define WM_MOUSEMOVE 0x0200u
#define WM_LBUTTONDOWN 0x0201u
#define WM_LBUTTONUP 0x0202u
#define WM_LBUTTONDBLCLK 0x0203u

#define LB_ADDSTRING 0x0401u
#define LB_INSERTSTRING 0x0402u
#define LB_DELETESTRING 0x0403u
#define LB_RESETCONTENT 0x0405u
#define LB_SETCURSEL 0x0407u
#define LB_GETCURSEL 0x0409u
#define LB_GETTEXT 0x040Au
#define LB_GETTEXTLEN 0x040Bu
#define LB_GETCOUNT 0x040Cu
#define LB_GETTOPINDEX 0x040Fu
#define LB_SETCOLUMNWIDTH 0x0416u
#define LB_SETTOPINDEX 0x0418u
#define LB_GETITEMRECT 0x0419u
#define LB_MSGLAST 0x042Fu
#define LB_ERR (-1)
#define LB_ERRSPACE (-2)

#define LBN_SELCHANGE 1u
#define LBN_DBLCLK 2u
#define LBN_SETFOCUS 4u
#define LBN_KILLFOCUS 5u

#define LBS_NOTIFY 0x0001u
#define LBS_SORT 0x0002u
#define LBS_MULTICOLUMN 0x0200u
#define WS_HSCROLL 0x00100000u
#define WS_VSCROLL 0x00200000u
#define CTLCOLOR_LISTBOX 2u
#define DLGC_WANTARROWS 0x0001u
#define DLGC_WANTCHARS 0x0080u
#define DT_SINGLELINE 0x0020u
#define DT_NOPREFIX 0x0800u

#define SB_HORZ 0
#define SB_VERT 1
#define SB_LINEUP 0u
#define SB_LINEDOWN 1u
#define SB_PAGEUP 2u
#define SB_PAGEDOWN 3u
#define SB_THUMBPOSITION 4u
#define SB_THUMBTRACK 5u
#define SB_TOP 6u
#define SB_BOTTOM 7u

#define VK_PRIOR 0x21u
#define VK_NEXT 0x22u
#define VK_END 0x23u
#define VK_HOME 0x24u
#define VK_LEFT 0x25u
#define VK_UP 0x26u
#define VK_RIGHT 0x27u
#define VK_DOWN 0x28u

/* choices, FIDELITY F80 */
#define LB_TEXT 255               /* characters kept per item */
#define LB_MAX 4096               /* items */
#define LB_COLW 15                /* default column width in average character widths */
#define LB_INSET 2                /* text inset from the item's left edge */

typedef struct Lb {
    int n;
    int cap;
    char **item;
    int sel;                      /* -1: none */
    int top;                      /* the first visible item (multicolumn: a column's first) */
    int colw;                     /* LB_SETCOLUMNWIDTH, 0: the default */
    uint8_t focus;
    uint8_t captured;
    uint8_t busy;                 /* layout() in progress (its bar changes send WM_SIZE) */
    uint8_t vbar;                 /* created with WS_VSCROLL / WS_HSCROLL */
    uint8_t hbar;
} Lb;

static Lb *g_lb[W16_HWND_COUNT];

static int slot(uint16_t hwnd)
{
    if (hwnd < W16_HWND_FIRST || hwnd >= W16_HWND_FIRST + 2u * W16_HWND_COUNT) {
        return -1;
    }
    return (int)((hwnd - W16_HWND_FIRST) >> 1);
}

static void lb_free(Lb *b)
{
    int i;
    for (i = 0; i < b->n; i++) {
        host_free(b->item[i]);
    }
    host_free(b->item);
    host_free(b);
}

void w16_listbox_window_gone(uint16_t hwnd)
{
    int k = slot(hwnd);
    if (k >= 0 && g_lb[k] != NULL) {
        lb_free(g_lb[k]);
        g_lb[k] = NULL;
    }
}

void w16_listbox_reset(void)
{
    int k;
    for (k = 0; k < (int)W16_HWND_COUNT; k++) {
        if (g_lb[k] != NULL) {
            lb_free(g_lb[k]);
            g_lb[k] = NULL;
        }
    }
}

int w16_listbox_style_supported(uint32_t style)
{
    /* LBS_NOTIFY, LBS_SORT, LBS_NOREDRAW, LBS_HASSTRINGS, LBS_NOINTEGRALHEIGHT, LBS_MULTICOLUMN */
    return (style & 0xFFFFu & ~(0x0001u | 0x0002u | 0x0004u | 0x0040u | 0x0100u | 0x0200u)) == 0u;
}

static Lb *lb_of(uint16_t hwnd)
{
    int k = slot(hwnd);
    return k >= 0 ? g_lb[k] : NULL;
}

/* ---- geometry ----------------------------------------------------------------------------------- */

static int face_of(uint16_t hwnd)
{
    int face = w16_font_face_of(w16_wnd_font(hwnd));
    return face >= 0 ? face : w16_font_system_face();
}

static int item_h(uint16_t hwnd)
{
    int h = w16_font_height(face_of(hwnd));
    return h > 0 ? h : 1;
}

static int multi(uint16_t hwnd)
{
    return (w16_wnd_style(hwnd) & LBS_MULTICOLUMN) != 0u;
}

static int col_w(uint16_t hwnd, const Lb *b)
{
    int w = b->colw;
    if (w <= 0) {
        w = LB_COLW * (int)w16_font_width(face_of(hwnd), (const uint8_t *)"x", 1);
    }
    return w > 0 ? w : 1;
}

static int rows_of(uint16_t hwnd)
{
    int32_t cw;
    int32_t ch;
    int r;
    w16_wnd_client_size(hwnd, &cw, &ch);
    r = (int)(ch / item_h(hwnd));
    return r > 0 ? r : 1;
}

/* the visible columns (multicolumn) */
static int vis_cols(uint16_t hwnd, const Lb *b)
{
    int32_t cw;
    int32_t ch;
    int c;
    w16_wnd_client_size(hwnd, &cw, &ch);
    c = (int)(cw / col_w(hwnd, b));
    return c > 0 ? c : 1;
}

/* the largest useful top: one column: count - rows; multicolumn: the first item of the last
 * page of columns */
static int max_top(uint16_t hwnd, const Lb *b)
{
    int rows = rows_of(hwnd);
    if (multi(hwnd)) {
        int cols = (b->n + rows - 1) / rows;
        int first = cols - vis_cols(hwnd, b);
        return first > 0 ? first * rows : 0;
    }
    return b->n - rows > 0 ? b->n - rows : 0;
}

static void clamp_top(uint16_t hwnd, Lb *b)
{
    int m = max_top(hwnd, b);
    if (multi(hwnd)) {
        int rows = rows_of(hwnd);
        b->top -= b->top % rows;
    }
    if (b->top > m) {
        b->top = m;
    }
    if (b->top < 0) {
        b->top = 0;
    }
}

/* the bars and their ranges for the current client size (rule above); 0 when a send destroyed
 * the control (its state is gone, F17) */
static int layout(uint16_t hwnd, Lb *b)
{
    int pass;
#if CIV_OBSERVER
    int top0 = b->top;
#endif
    if (b->busy) {
        return 1;
    }
    b->busy = 1u;
    for (pass = 0; pass < 3 && lb_of(hwnd) == b; pass++) {
        uint32_t style = w16_wnd_style(hwnd);
        int rows = rows_of(hwnd);
        int fnBar = multi(hwnd) ? SB_HORZ : SB_VERT;
        int created = fnBar == SB_HORZ ? b->hbar : b->vbar;
        uint32_t bit = fnBar == SB_HORZ ? WS_HSCROLL : WS_VSCROLL;
        int units;
        int page;
        clamp_top(hwnd, b);
        if (!created) {
            break;
        }
        if (fnBar == SB_HORZ) {
            units = (b->n + rows - 1) / rows;
            page = vis_cols(hwnd, b);
        } else {
            units = b->n;
            page = rows;
        }
        if (units > page) {
            int pos = fnBar == SB_HORZ ? b->top / rows : b->top;
            w16_SetScrollRange(hwnd, (int16_t)fnBar, 0, (int16_t)(units - page), (style & bit) != 0u);
            if (lb_of(hwnd) != b) {
                return 0;
            }
            (void)w16_SetScrollPos(hwnd, (int16_t)fnBar, (int16_t)pos, 1);
            if ((style & bit) != 0u) {
                break;                        /* it was shown already: stable */
            }
        } else {
            if ((style & bit) == 0u) {
                break;                        /* hidden and not needed */
            }
            w16_SetScrollRange(hwnd, (int16_t)fnBar, 0, 0, 1);   /* hides it */
        }
    }
    if (lb_of(hwnd) != b) {
        return 0;
    }
    clamp_top(hwnd, b);
    b->busy = 0u;
#if CIV_OBSERVER
    if (b->top != top0) {
        W16_OBS_LB(hwnd, OBS_LB_TOP, b->top);
    }
#endif
    return 1;
}

/* item i's client rectangle (also when it is not visible) */
static W16Rect item_rect(uint16_t hwnd, const Lb *b, int i)
{
    W16Rect r;
    int ih = item_h(hwnd);
    int32_t cw;
    int32_t ch;
    w16_wnd_client_size(hwnd, &cw, &ch);
    if (multi(hwnd)) {
        int rows = rows_of(hwnd);
        int w = col_w(hwnd, b);
        int col = i / rows - b->top / rows;
        r.l = (int16_t)(col * w);
        r.r = (int16_t)(r.l + w);
        r.t = (int16_t)((i % rows) * ih);
    } else {
        r.l = 0;
        r.r = (int16_t)cw;
        r.t = (int16_t)((i - b->top) * ih);
    }
    r.b = (int16_t)(r.t + ih);
    return r;
}

/* the item under a client point, -1: none (clamp: the nearest visible item) */
static int item_at(uint16_t hwnd, const Lb *b, int x, int y, int clamp)
{
    int ih = item_h(hwnd);
    int rows = rows_of(hwnd);
    int32_t cw;
    int32_t ch;
    int row;
    int i;
    w16_wnd_client_size(hwnd, &cw, &ch);
    if (!clamp && (x < 0 || y < 0 || x >= cw || y >= rows * ih)) {
        return -1;
    }
    row = y < 0 ? 0 : y / ih;
    if (row >= rows) {
        row = rows - 1;
    }
    if (multi(hwnd)) {
        int colw = col_w(hwnd, b);
        int col = (x < 0 ? 0 : x / colw);
        int cols = (int)((cw + colw - 1) / colw);     /* drawn columns, a partly visible one too */
        if (col >= cols) {
            col = cols - 1;
        }
        i = b->top + col * rows + row;
    } else {
        i = b->top + row;
    }
    if (i >= b->n) {
        return clamp && b->n > 0 ? b->n - 1 : -1;
    }
    return i;
}

static int visible(uint16_t hwnd, const Lb *b, int i)
{
    int rows = rows_of(hwnd);
    if (i < 0 || i >= b->n) {
        return 0;
    }
    if (multi(hwnd)) {
        return i >= b->top && i < b->top + vis_cols(hwnd, b) * rows;
    }
    return i >= b->top && i < b->top + rows;
}

static void ensure_visible(uint16_t hwnd, Lb *b, int i)
{
    int rows = rows_of(hwnd);
    if (i < 0 || i >= b->n || visible(hwnd, b, i)) {
        return;
    }
    if (multi(hwnd)) {
        int cols = vis_cols(hwnd, b);
        int col = i / rows;
        if (i < b->top) {
            b->top = col * rows;
        } else {
            b->top = (col - cols + 1) * rows;
        }
    } else if (i < b->top) {
        b->top = i;
    } else {
        b->top = i - rows + 1;
    }
    clamp_top(hwnd, b);
}

/* ---- painting ----------------------------------------------------------------------------------- */

static void focus_rect(uint16_t hdc, const W16Rect *r, uint32_t rgb)
{
    int x;
    int y;
    for (x = r->l; x < r->r; x += 2) {
        (void)w16_SetPixel(hdc, (int16_t)x, r->t, rgb);
        (void)w16_SetPixel(hdc, (int16_t)x, (int16_t)(r->b - 1), rgb);
    }
    for (y = r->t; y < r->b; y += 2) {
        (void)w16_SetPixel(hdc, r->l, (int16_t)y, rgb);
        (void)w16_SetPixel(hdc, (int16_t)(r->r - 1), (int16_t)y, rgb);
    }
}

/* MODERN-54 (the user's request of 2026-11-13: Modern list boxes): the provenance of the selected item and of the
 * focus rectangle, so a pack can draw them (prov.h listbox.hilite, listbox.focus); their pixels stay as drawn.  With
 * ring 0 every pixel of r (client coordinates) records CHROME(el, x, y) from r's top left, before the item's text
 * (whose glyphs record GLYPH over it); with ring 1 only r's one-pixel ring, after the focus dots, leaving the text's
 * GLYPH words on it.  Nothing without the provenance planes (every other profile). */
static void prov_item(uint16_t hdc, const W16Rect *r, uint32_t el, int ring)
{
    W16Target t;
    W16Rect a;
    uint32_t *top;
    int i;
    if (!w16_prov_on || w16_dc_target(hdc, &t) != 0 || t.s.prov == NULL || r->l >= r->r || r->t >= r->b) {
        return;
    }
    a.l = (int16_t)(r->l + t.ox);
    a.t = (int16_t)(r->t + t.oy);
    a.r = (int16_t)(r->r + t.ox);
    a.b = (int16_t)(r->b + t.oy);
    top = w16_prov_store_top(t.s.prov);
    for (i = 0; i < t.clip.n; i++) {
        W16Rect p;
        int32_t x;
        int32_t y;
        if (!w16_rect_intersect(&p, &a, &t.clip.r[i])) {
            continue;
        }
        if (!ring) {
            w16_prov_fill_chrome(&t.s, &p, el, a.l, a.t);
            continue;
        }
        for (y = p.t; y < p.b; y++) {
            for (x = p.l; x < p.r; x++) {
                size_t at = (size_t)y * (size_t)t.s.pstride + (size_t)x;
                if ((y == a.t || y == a.b - 1 || x == a.l || x == a.r - 1) && top != NULL &&
                    w16_prov_kind(top[at]) != W16_PROV_GLYPH) {
                    W16Rect q;
                    q.l = (int16_t)x;
                    q.t = (int16_t)y;
                    q.r = (int16_t)(x + 1);
                    q.b = (int16_t)(y + 1);
                    w16_prov_fill_chrome(&t.s, &q, el, a.l, a.t);
                }
            }
        }
    }
}

static void paint(uint16_t hwnd, Lb *b, uint16_t hdc)
{
    uint16_t parent = w16_GetParent(hwnd);
    uint16_t font = w16_wnd_font(hwnd);
    uint16_t old_font = 0u;
    uint16_t br;
    int enabled = w16_IsWindowEnabled(hwnd) != 0;
    int32_t cw;
    int32_t ch;
    uint32_t mark;
    vptr_t rc;
    vptr_t str;
    int i;
    int last;
    int fi;
    w16_wnd_client_size(hwnd, &cw, &ch);
    if (cw <= 0 || ch <= 0) {
        return;
    }
    if (font != 0u) {
        old_font = w16_SelectObject(hdc, font);
    }
    br = parent != 0u ? (uint16_t)w16_send(parent, WM_CTLCOLOR, hdc,
                                           ((uint32_t)CTLCOLOR_LISTBOX << 16) | hwnd) : 0u;
    if (!w16_wnd_is_window(hwnd) || lb_of(hwnd) != b) {
        return;
    }
    mark = w16_scratch_mark();
    rc = w16_scratch_alloc(8u);
    str = w16_scratch_alloc(LB_TEXT + 1u);
    if (rc != 0u && str != 0u) {
        W16Rect r = { 0, 0, 0, 0 };
        r.r = (int16_t)cw;
        r.b = (int16_t)ch;
        w16_rect_write(rc, &r);
        (void)w16_FillRect(hdc, rc, br != 0u ? br : w16_GetStockObject(0));   /* WHITE_BRUSH */
        if (!enabled) {
            (void)w16_SetTextColor(hdc, 0x808080u);
        }
        last = multi(hwnd) ? b->top + vis_cols(hwnd, b) * rows_of(hwnd) : b->top + rows_of(hwnd);
        if (multi(hwnd)) {
            last += rows_of(hwnd);            /* a partly visible column */
        }
        for (i = b->top; i < b->n && i < last; i++) {
            W16Rect ir = item_rect(hwnd, b, i);
            W16Rect tr = ir;
            int len = (int)strlen(b->item[i]);
            if (ir.l >= cw) {
                break;
            }
            tr.l = (int16_t)(tr.l + LB_INSET);
            mem_write_bytes(str, b->item[i], (uint32_t)len);
            if (i == b->sel) {
                uint16_t hb = w16_CreateSolidBrush(0x800000u);      /* COLOR_HIGHLIGHT */
                uint32_t oc = w16_SetTextColor(hdc, 0xFFFFFFu);
                int16_t om = w16_SetBkMode(hdc, 1);                 /* TRANSPARENT */
                w16_rect_write(rc, &ir);
                (void)w16_FillRect(hdc, rc, hb);
                (void)w16_DeleteObject(hb);
                prov_item(hdc, &ir, W16_CHROME_LISTBOX_HILITE, 0);     /* MODERN-54 */
                w16_rect_write(rc, &tr);
                (void)w16_DrawText(hdc, str, (int16_t)len, rc, DT_SINGLELINE | DT_NOPREFIX);
                (void)w16_SetTextColor(hdc, oc);
                (void)w16_SetBkMode(hdc, om);
            } else {
                w16_rect_write(rc, &tr);
                (void)w16_DrawText(hdc, str, (int16_t)len, rc, DT_SINGLELINE | DT_NOPREFIX);
            }
        }
        fi = b->sel >= 0 ? b->sel : b->top;
        if (b->focus && fi < b->n && visible(hwnd, b, fi)) {
            W16Rect ir = item_rect(hwnd, b, fi);
            focus_rect(hdc, &ir, fi == b->sel ? 0xFFFFFFu : 0x000000u);
            prov_item(hdc, &ir, fi == b->sel ? W16_CHROME_LISTBOX_HILITE : W16_CHROME_LISTBOX_FOCUS, 1);
        }
    }
    w16_scratch_release(mark);
    if (font != 0u && w16_wnd_is_window(hwnd)) {
        (void)w16_SelectObject(hdc, old_font);
    }
}

static void repaint(uint16_t hwnd, Lb *b)
{
    uint16_t hdc;
    if (!w16_wnd_is_window(hwnd) || !w16_wnd_visible(hwnd)) {
        return;
    }
    hdc = w16_GetDC(hwnd);
    if (hdc != 0u) {
        paint(hwnd, b, hdc);
        (void)w16_ReleaseDC(hwnd, hdc);
    }
}

/* ---- changes ------------------------------------------------------------------------------------ */

static void notify(uint16_t hwnd, uint16_t code, int need_notify_style)
{
    uint16_t parent = w16_GetParent(hwnd);
    if (parent == 0u || (need_notify_style && (w16_wnd_style(hwnd) & LBS_NOTIFY) == 0u)) {
        return;
    }
    (void)w16_send(parent, WM_COMMAND, (uint16_t)w16_GetDlgCtrlID(hwnd), ((uint32_t)code << 16) | hwnd);
}

/* the scroll bar's position after the top changed */
static void sync_bar(uint16_t hwnd, const Lb *b)
{
    if (multi(hwnd)) {
        if ((w16_wnd_style(hwnd) & WS_HSCROLL) != 0u) {
            (void)w16_SetScrollPos(hwnd, SB_HORZ, (int16_t)(b->top / rows_of(hwnd)), 1);
        }
    } else if ((w16_wnd_style(hwnd) & WS_VSCROLL) != 0u) {
        (void)w16_SetScrollPos(hwnd, SB_VERT, (int16_t)b->top, 1);
    }
}

/* select i by a key or the mouse: scrolled into view, repainted, LBN_SELCHANGE when it changed */
static void user_select(uint16_t hwnd, Lb *b, int i)
{
    int old = b->sel;
    int top = b->top;
    if (i < 0 || i >= b->n) {
        return;
    }
    b->sel = i;
    ensure_visible(hwnd, b, i);
    W16_OBS_LB(hwnd, OBS_LB_SELECT, i);
    if (b->top != top) {
        W16_OBS_LB(hwnd, OBS_LB_TOP, b->top);
        sync_bar(hwnd, b);
    }
    repaint(hwnd, b);
    if (old != i) {
        notify(hwnd, LBN_SELCHANGE, 1);
    }
}

static int read_item(vptr_t p, char *out)
{
    int n = 0;
    if (p == 0u) {
        out[0] = '\0';
        return 0;
    }
    while (n < LB_TEXT) {
        char c = (char)mem_rd8(fp_add(p, (uint32_t)n));
        if (c == '\0') {
            break;
        }
        out[n++] = c;
    }
    out[n] = '\0';
    return n;
}

static int cmp_nocase(const char *a, const char *c)
{
    for (;; a++, c++) {
        int x = (unsigned char)*a;
        int y = (unsigned char)*c;
        if (x >= 'a' && x <= 'z') {
            x -= 32;
        }
        if (y >= 'a' && y <= 'z') {
            y -= 32;
        }
        if (x != y || x == 0) {
            return x - y;
        }
    }
}

static int32_t insert(uint16_t hwnd, Lb *b, int at, vptr_t text)
{
    char buf[LB_TEXT + 1];
    int len = read_item(text, buf);
    int k;
    if (b->n >= LB_MAX) {
        return LB_ERRSPACE;
    }
    if (at < 0 || at > b->n) {
        at = b->n;
    }
    if (b->n == b->cap) {
        int cap = b->cap > 0 ? b->cap * 2 : 16;
        char **item = (char **)host_alloc((size_t)cap * sizeof *item);
        if (b->n > 0) {
            memcpy(item, b->item, (size_t)b->n * sizeof *item);
        }
        host_free(b->item);
        b->item = item;
        b->cap = cap;
    }
    for (k = b->n; k > at; k--) {
        b->item[k] = b->item[k - 1];
    }
    b->item[at] = (char *)host_alloc((size_t)len + 1u);
    memcpy(b->item[at], buf, (size_t)len + 1u);
    b->n++;
    if (w16_trace_fn != NULL) {             /* the item, as hex bytes (harness event trace, P4-9) */
        static const char hx[] = "0123456789ABCDEF";
        char t[2 * LB_TEXT + 1];
        for (k = 0; k < len; k++) {
            t[2 * k] = hx[(unsigned char)buf[k] >> 4];
            t[2 * k + 1] = hx[(unsigned char)buf[k] & 15u];
        }
        t[2 * len] = '\0';
        W16_TRACE("lbitem", at, hwnd, t);
    }
    if (b->sel >= at) {
        b->sel++;
    }
    W16_OBS_LB(hwnd, OBS_LB_INSERT, at);
    if (layout(hwnd, b)) {
        repaint(hwnd, b);
    }
    return at;
}

static void remove_at(Lb *b, int at)
{
    int k;
    host_free(b->item[at]);
    for (k = at; k + 1 < b->n; k++) {
        b->item[k] = b->item[k + 1];
    }
    b->n--;
    if (b->sel == at) {
        b->sel = -1;
    } else if (b->sel > at) {
        b->sel--;
    }
}

/* ---- the procedure ----------------------------------------------------------------------------- */

static int32_t keydown(uint16_t hwnd, Lb *b, uint16_t vk)
{
    int rows = rows_of(hwnd);
    int page = multi(hwnd) ? rows * vis_cols(hwnd, b) : rows;
    int i = b->sel;
    int step = multi(hwnd) ? rows : 1;
    if (b->n == 0) {
        return 0;
    }
    if (i < 0) {
        if (vk == VK_UP || vk == VK_DOWN || vk == VK_PRIOR || vk == VK_NEXT || vk == VK_HOME ||
            vk == VK_END || vk == VK_LEFT || vk == VK_RIGHT) {
            user_select(hwnd, b, 0);
        }
        return 0;
    }
    switch (vk) {
    case VK_UP: i--; break;
    case VK_DOWN: i++; break;
    case VK_LEFT: i -= step; break;
    case VK_RIGHT: i += step; break;
    case VK_PRIOR: i -= page > 1 ? page - (multi(hwnd) ? 0 : 1) : 1; break;
    case VK_NEXT: i += page > 1 ? page - (multi(hwnd) ? 0 : 1) : 1; break;
    case VK_HOME: i = 0; break;
    case VK_END: i = b->n - 1; break;
    default: return 0;
    }
    if (i < 0) {
        i = 0;
    }
    if (i >= b->n) {
        i = b->n - 1;
    }
    user_select(hwnd, b, i);
    return 0;
}

static void scroll(uint16_t hwnd, Lb *b, int horz, uint16_t code, uint16_t pos)
{
    int rows = rows_of(hwnd);
    int unit = horz ? rows : 1;
    int page = horz ? vis_cols(hwnd, b) * rows : rows;
    int top = b->top;
    if ((horz != 0) != (multi(hwnd) != 0)) {
        return;
    }
    switch (code) {
    case SB_LINEUP: b->top -= unit; break;
    case SB_LINEDOWN: b->top += unit; break;
    case SB_PAGEUP: b->top -= page; break;
    case SB_PAGEDOWN: b->top += page; break;
    case SB_THUMBTRACK:
    case SB_THUMBPOSITION: b->top = (int)(int16_t)pos * unit; break;
    case SB_TOP: b->top = 0; break;
    case SB_BOTTOM: b->top = max_top(hwnd, b); break;
    default: return;
    }
    clamp_top(hwnd, b);
    if (b->top != top) {
        W16_OBS_LB(hwnd, OBS_LB_TOP, b->top);
        sync_bar(hwnd, b);
        repaint(hwnd, b);
    }
}

int32_t w16_listbox_proc(uint16_t hwnd, uint16_t msg, uint16_t wParam, uint32_t lParam)
{
    Lb *b = lb_of(hwnd);
    int k;
    if (msg == WM_NCCREATE) {
        k = slot(hwnd);
        if (k >= 0) {
            if (g_lb[k] != NULL) {
                lb_free(g_lb[k]);
            }
            g_lb[k] = (Lb *)host_alloc(sizeof(Lb));
            g_lb[k]->sel = -1;
            g_lb[k]->vbar = (w16_wnd_style(hwnd) & WS_VSCROLL) != 0u;
            g_lb[k]->hbar = (w16_wnd_style(hwnd) & WS_HSCROLL) != 0u;
        }
        return w16_DefWindowProc(hwnd, msg, wParam, (int32_t)lParam);
    }
    if (b == NULL) {
        return w16_DefWindowProc(hwnd, msg, wParam, (int32_t)lParam);
    }
    switch (msg) {
    case WM_NCDESTROY:
        w16_listbox_window_gone(hwnd);
        return w16_DefWindowProc(hwnd, msg, wParam, (int32_t)lParam);
    case WM_SIZE:
        if (layout(hwnd, b)) {
            repaint(hwnd, b);
        }
        return 0;
    case WM_PAINT: {
        uint32_t mark = w16_scratch_mark();
        vptr_t ps = w16_scratch_alloc(32u);
        if (ps != 0u) {
            uint16_t hdc = w16_BeginPaint(hwnd, ps);
            if (hdc != 0u) {
                paint(hwnd, b, hdc);
            }
            w16_EndPaint(hwnd, ps);
        }
        w16_scratch_release(mark);
        return 0;
    }
    case WM_ERASEBKGND:
        return 1;
    case WM_GETDLGCODE:
        return (int32_t)(DLGC_WANTARROWS | DLGC_WANTCHARS);
    case WM_SETFONT: {
        int32_t r = w16_DefWindowProc(hwnd, msg, wParam, (int32_t)lParam);
        if (lb_of(hwnd) == b && layout(hwnd, b) && (lParam & 0xFFFFu) != 0u) {
            repaint(hwnd, b);
        }
        return r;
    }
    case WM_ENABLE:
        repaint(hwnd, b);
        return 0;
    case WM_SETFOCUS:
        b->focus = 1u;
        repaint(hwnd, b);
        notify(hwnd, LBN_SETFOCUS, 0);
        return 0;
    case WM_KILLFOCUS:
        b->focus = 0u;
        repaint(hwnd, b);
        notify(hwnd, LBN_KILLFOCUS, 0);
        return 0;
    case WM_KEYDOWN:
        return keydown(hwnd, b, wParam);
    case WM_CHAR:
        if (wParam >= 0x20u && wParam != 0x7Fu && b->n > 0) {
            char c[2] = { (char)wParam, '\0' };
            for (k = 1; k <= b->n; k++) {
                int i = ((b->sel < 0 ? -1 : b->sel) + k) % b->n;
                char first[2] = { b->item[i][0], '\0' };
                if (first[0] != '\0' && cmp_nocase(first, c) == 0) {
                    user_select(hwnd, b, i);
                    break;
                }
            }
        }
        return 0;
    case WM_LBUTTONDOWN:
    case WM_LBUTTONDBLCLK: {
        int i = item_at(hwnd, b, (int16_t)(lParam & 0xFFFFu), (int16_t)(lParam >> 16), 0);
        if (w16_wnd_focus() != hwnd) {
            (void)w16_SetFocus(hwnd);
            if (lb_of(hwnd) != b) {
                return 0;
            }
        }
        if (i >= 0) {
            user_select(hwnd, b, i);
        }
        if (lb_of(hwnd) != b) {
            return 0;
        }
        if (msg == WM_LBUTTONDOWN) {
            (void)w16_SetCapture(hwnd);
            b->captured = 1u;
        } else if (i >= 0) {
            notify(hwnd, LBN_DBLCLK, 1);
        }
        return 0;
    }
    case WM_MOUSEMOVE:
        if (b->captured && w16_wnd_capture() == hwnd) {
            int i = item_at(hwnd, b, (int16_t)(lParam & 0xFFFFu), (int16_t)(lParam >> 16), 1);
            if (i >= 0 && i != b->sel) {
                user_select(hwnd, b, i);
            }
        }
        return 0;
    case WM_LBUTTONUP:
        if (b->captured) {
            b->captured = 0u;
            if (w16_wnd_capture() == hwnd) {
                w16_ReleaseCapture();
            }
        }
        return 0;
    case WM_VSCROLL:
    case WM_HSCROLL:
        scroll(hwnd, b, msg == WM_HSCROLL, wParam, (uint16_t)(lParam & 0xFFFFu));
        return 0;
    case LB_ADDSTRING: {
        int at = b->n;
        if (w16_wnd_style(hwnd) & LBS_SORT) {
            char buf[LB_TEXT + 1];
            (void)read_item(lParam, buf);
            for (at = 0; at < b->n && cmp_nocase(b->item[at], buf) <= 0; at++) {
            }
        }
        return insert(hwnd, b, at, lParam);
    }
    case LB_INSERTSTRING:
        if ((int16_t)wParam < -1 || (int16_t)wParam > b->n) {
            return LB_ERR;
        }
        return insert(hwnd, b, (int16_t)wParam, lParam);
    case LB_DELETESTRING:
        if ((int16_t)wParam < 0 || (int16_t)wParam >= b->n) {
            return LB_ERR;
        }
        remove_at(b, (int16_t)wParam);
        W16_OBS_LB(hwnd, OBS_LB_DELETE, (int16_t)wParam);
        k = b->n;
        if (layout(hwnd, b)) {
            repaint(hwnd, b);
        }
        return k;
    case LB_RESETCONTENT:
        while (b->n > 0) {
            remove_at(b, b->n - 1);
        }
        b->top = 0;
        W16_OBS_LB(hwnd, OBS_LB_RESET, -1);
        if (layout(hwnd, b)) {
            repaint(hwnd, b);
        }
        return 0;
    case LB_SETCURSEL: {
        int i = (int16_t)wParam;
        int top = b->top;
        if (i < -1 || i >= b->n) {
            return LB_ERR;
        }
        b->sel = i;
        ensure_visible(hwnd, b, i);
        W16_OBS_LB(hwnd, OBS_LB_SELECT, i);
        if (b->top != top) {
            W16_OBS_LB(hwnd, OBS_LB_TOP, b->top);
            sync_bar(hwnd, b);
        }
        repaint(hwnd, b);
        return i < 0 ? LB_ERR : i;
    }
    case LB_GETCURSEL:
        return b->sel >= 0 ? b->sel : LB_ERR;
    case LB_GETTEXT:
    case LB_GETTEXTLEN: {
        int i = (int16_t)wParam;
        int len;
        if (i < 0 || i >= b->n) {
            return LB_ERR;
        }
        len = (int)strlen(b->item[i]);
        if (msg == LB_GETTEXT && lParam != 0u) {
            mem_write_bytes(lParam, b->item[i], (uint32_t)len + 1u);
        }
        return len;
    }
    case LB_GETCOUNT:
        return b->n;
    case LB_GETTOPINDEX:
        return b->top;
    case LB_SETTOPINDEX: {
        int i = (int16_t)wParam;
        if (i < 0 || i >= b->n) {
            return LB_ERR;
        }
        b->top = i;
        clamp_top(hwnd, b);
        W16_OBS_LB(hwnd, OBS_LB_TOP, b->top);
        sync_bar(hwnd, b);
        repaint(hwnd, b);
        return 0;
    }
    case LB_SETCOLUMNWIDTH:
        b->colw = (int16_t)wParam;
        if (layout(hwnd, b)) {
            repaint(hwnd, b);
        }
        return 0;
    case LB_GETITEMRECT: {
        int i = (int16_t)wParam;
        W16Rect r;
        if (i < 0 || i >= b->n || lParam == 0u) {
            return LB_ERR;
        }
        r = item_rect(hwnd, b, i);
        w16_rect_write(lParam, &r);
        return 1;
    }
    default:
        if (msg >= 0x0400u && msg <= LB_MSGLAST) {
            vm_fault(VM_FAULT_INTERNAL, msg, "list box message not implemented (phase 4)");
            return LB_ERR;
        }
        return w16_DefWindowProc(hwnd, msg, wParam, (int32_t)lParam);
    }
}

#if CIV_OBSERVER
/* ---- read-only accessors for the observer's queries (w16_obs.c w16q_lb_*; draft A 5.2) ---- */
int w16_lb_info(uint16_t h, int *n, int *sel, int *top)
{
    const Lb *b = lb_of(h);
    if (b == NULL || !w16_wnd_is_window(h)) {
        *n = 0;
        *sel = -1;
        *top = 0;
        return 0;
    }
    *n = b->n;
    *sel = b->sel;
    *top = b->top;
    return 1;
}

/* a row's height (the list's font, as item_h): 0 for no list (extension SNES-05: the observer's w16q_lb_item_h) */
int w16_lb_item_h(uint16_t h)
{
    return lb_of(h) != NULL && w16_wnd_is_window(h) ? item_h(h) : 0;
}

const char *w16_lb_text(uint16_t h, int i)
{
    const Lb *b = lb_of(h);
    if (b == NULL || !w16_wnd_is_window(h) || i < 0 || i >= b->n) {
        return NULL;
    }
    return b->item[i];
}
#endif
