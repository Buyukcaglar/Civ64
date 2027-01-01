/*
 * user_ctl.c - the standard controls of the Win16 emulation (portable C; prompt 5.5).  Three
 * kinds exist so far, the ones the program creates:
 *  - BUTTON push buttons: every BUTTON in the program's DIALOG templates is a BS_PUSHBUTTON or
 *    BS_DEFPUSHBUTTON (style low bits 0 or 1); the city screen's Exit and scroll buttons are
 *    BS_OWNERDRAW (0x0B, CreateWindow at 1030:9459);
 *  - single-line ES_LEFT EDIT controls (style low word 0): the text-entry dialog's control
 *    (CreateWindow at 1220:17D8, 0x50810000) and item 103 of DIALOG 137 (city names, 10F0:0066);
 *  - SS_LEFT STATIC controls (style low word 0): item 104 of DIALOG 137, items 106 of DIALOGs 131
 *    and 140; SS_CENTER (1) and SS_RIGHT (2) statics (P4-7): item 103 of DIALOG 666;
 *  - LISTBOX (P4-7, user_listbox.c): the plain string lists of DIALOGs 131 and 140 and the
 *    Civilopedia's "Listbox" (1098:1AB5); its styles are checked there.
 * Other button, edit and static styles (SS_ICON) and the SCROLLBAR and COMBOBOX classes fault at
 * creation (the game creates none of them in a dialog it opens).
 *
 * Recorded rules (platform facts (inferred) from the Windows 3.1 SDK unless marked choice):
 *  - Painting: WM_CTLCOLOR(hdc, MAKELONG(button, CTLCOLOR_BTN)) goes to the parent and its brush
 *    fills the client area (it shows at the rounded corners); a 1-pixel black frame without its
 *    four corner pixels (2 pixels for BS_DEFPUSHBUTTON), a COLOR_BTNFACE (192,192,192) face, a
 *    2-pixel white highlight at the top and left and a 2-pixel COLOR_BTNSHADOW (128,128,128)
 *    shadow at the bottom and right; pressed: a 1-pixel shadow at the top and left only and the
 *    text moved by (1, 1).  The text (WM_SETFONT font, else the system font) is centred in black,
 *    grey (128,128,128) when disabled; the focus shows as a dotted black rectangle one pixel
 *    around the text (choice of the exact pixels, FIDELITY F30; Windows 3.1 inverts the dots).
 *    Buttons paint at once through GetDC when their state changes.
 *  - Input: WM_LBUTTONDOWN/WM_LBUTTONDBLCLK capture the mouse, take the focus and press;
 *    WM_MOUSEMOVE while captured presses only inside the client area; WM_LBUTTONUP releases the
 *    capture and, when pressed, notifies WM_COMMAND(id, MAKELONG(button, BN_CLICKED)) to the
 *    parent.  Space presses on WM_KEYDOWN and clicks on WM_KEYUP.  WM_GETDLGCODE returns
 *    DLGC_BUTTON | DLGC_DEFPUSHBUTTON or DLGC_UNDEFPUSHBUTTON.
 *  - BS_OWNERDRAW: the control draws nothing itself.  It sends WM_CTLCOLOR(hdc, MAKELONG(button,
 *    CTLCOLOR_BTN)) to the parent first, as every button style does when it paints, and keeps
 *    the colours and mode the parent set in the DC (the brush is not used); then it sends
 *    WM_DRAWITEM to the parent with a DRAWITEMSTRUCT (CtlType ODT_BUTTON 4, the id, itemAction
 *    ODA_DRAWENTIRE 1 when painting, ODA_SELECT 2 when pressed or released, ODA_FOCUS 4 when the
 *    focus changes; itemState ODS_SELECTED 1 | ODS_DISABLED 4 | ODS_FOCUS 0x10; hwndItem, the DC,
 *    rcItem = the client rectangle, itemData 0) and wParam 0 (choice: the Windows 3.1 SDK does
 *    not use it; the program reads only lParam, 1030:9C4C).  Input as for push buttons.
 *  - BM_GETCHECK (0x400) returns 0, BM_SETCHECK (0x401) does nothing, BM_GETSTATE (0x402)
 *    returns 4 when pressed | 8 when focused, BM_SETSTATE (0x403) presses or releases,
 *    BM_SETSTYLE (0x404) replaces the button style (the low 4 bits) and repaints when lParam is
 *    non-zero.
 *
 * EDIT (single line, ES_LEFT, no ES_AUTOHSCROLL):
 *  - The text is the window text (WM_GETTEXT / WM_GETTEXTLENGTH as DefWindowProc).  The
 *    selection is an anchor and a caret position; typing replaces the selection.
 *  - Without ES_AUTOHSCROLL the control accepts no text that would extend past its right edge,
 *    and EM_LIMITTEXT (default 30,000) limits the length; an insertion that does not fit is
 *    truncated and the control sends EN_MAXTEXT (platform fact (inferred): Windows 3.1 SDK,
 *    EN_MAXTEXT).  The emulation stores at most 255 characters (choice; the program reads at
 *    most 63, 1220:19FD).
 *  - Notifications go to the parent as WM_COMMAND(id, MAKELONG(edit, code)): EN_SETFOCUS 0x100
 *    and EN_KILLFOCUS 0x200 on focus changes; EN_UPDATE 0x400 before and EN_CHANGE 0x300 after
 *    the display of changed text (typing, deletion, EM_REPLACESEL and WM_SETTEXT); EN_MAXTEXT
 *    0x501 before them (platform facts (inferred): Windows 3.1 SDK; that WM_SETTEXT notifies
 *    is inferred from the later documentation of EN_CHANGE).
 *  - WM_CHAR: backspace deletes the selection or the character before the caret; characters
 *    from 0x20 (except 0x7F) are inserted; other control characters are ignored (choice: the
 *    clipboard keys Ctrl+C/X/V do nothing because the port never touches the host clipboard,
 *    FIDELITY F34).  WM_KEYDOWN: Left, Right, Home and End move the caret, with Shift extending
 *    the selection; Delete deletes the selection or the character after the caret (Ctrl word
 *    moves are not modelled, choice).  WM_GETDLGCODE returns DLGC_WANTCHARS | DLGC_HASSETSEL |
 *    DLGC_WANTARROWS (0x89).
 *  - Mouse: WM_LBUTTONDOWN takes the focus, places the caret at the nearest character boundary
 *    (Shift extends) and captures; WM_MOUSEMOVE while captured extends; WM_LBUTTONUP releases;
 *    WM_LBUTTONDBLCLK selects the space-delimited word.
 *  - EM_GETSEL 0x400 returns MAKELONG(start, end); EM_SETSEL 0x401 takes lParam = MAKELONG(start,
 *    end), start -1 removes the selection, a negative end means the end of the text, both are
 *    clamped to the text and the caret goes to `end`; EM_GETMODIFY 0x408, EM_SETMODIFY 0x409,
 *    EM_REPLACESEL 0x412, EM_LIMITTEXT 0x415 (0: 65,535, choice).  Other EM_ messages fault.
 *  - Painting (choices, FIDELITY F34): WM_CTLCOLOR(hdc, MAKELONG(edit, CTLCOLOR_EDIT)) to the
 *    parent, its brush fills the client area; WS_BORDER: the control removes the style at
 *    WM_NCCREATE (its client area is then the whole window) and draws a one-pixel black
 *    (COLOR_WINDOWFRAME) border inside the client area itself (platform fact (inferred):
 *    Windows 3.x edit controls draw their own border), so its own repaint also restores the
 *    border after a parent without WS_CLIPCHILDREN painted over it.  The text (WM_SETFONT
 *    font, else the system font) starts one pixel inside the border and is centred vertically,
 *    in the DC's text and background colours and background mode as the parent left them, grey
 *    (128,128,128) when disabled.  With the focus the selection shows in COLOR_HIGHLIGHT
 *    (0,0,128) / COLOR_HIGHLIGHTTEXT white (platform fact (inferred): the Windows 3.1 default
 *    colour scheme) and the caret is a one-pixel-wide, line-high inversion of the physical
 *    colours (Windows inverts with its caret; here it does not blink).
 *
 * STATIC (SS_LEFT, SS_CENTER, SS_RIGHT): WM_CTLCOLOR(hdc, MAKELONG(static, CTLCOLOR_STATIC)) to the
 * parent, its brush fills the client area; the text (WM_SETFONT font selected) is drawn with
 * DrawText, left aligned (SS_CENTER: centred, SS_RIGHT: right aligned, each line) and broken
 * between words where a word would pass the right edge, with '&' prefixes
 * (platform fact (inferred): SS_LEFT is DT_LEFT | DT_WORDBREAK | DT_EXPANDTABS; tabs are not
 * expanded here, no program text contains one).  WM_GETDLGCODE returns DLGC_STATIC (0x100).
 */
#include <string.h>

#include "handles.h"
#include "host.h"
#include "prov.h"
#include "queue.h"
#include "vm.h"
#include "w16_api.h"
#include "w16_int.h"
#include "w16_obs.h"

#define WM_ENABLE 0x000Au
#define WM_SETTEXT 0x000Cu
#define WM_PAINT 0x000Fu
#define WM_ERASEBKGND 0x0014u
#define WM_SETFOCUS 0x0007u
#define WM_KILLFOCUS 0x0008u
#define WM_CTLCOLOR 0x0019u
#define WM_SETFONT 0x0030u
#define WM_GETDLGCODE 0x0087u
#define WM_KEYDOWN 0x0100u
#define WM_KEYUP 0x0101u
#define WM_COMMAND 0x0111u
#define WM_MOUSEMOVE 0x0200u
#define WM_LBUTTONDOWN 0x0201u
#define WM_LBUTTONUP 0x0202u
#define WM_LBUTTONDBLCLK 0x0203u
#define BM_GETCHECK 0x0400u
#define BM_SETCHECK 0x0401u
#define BM_GETSTATE 0x0402u
#define BM_SETSTATE 0x0403u
#define BM_SETSTYLE 0x0404u
#define CTLCOLOR_BTN 3u
#define BN_CLICKED 0u
#define DLGC_DEFPUSHBUTTON 0x0010u
#define DLGC_UNDEFPUSHBUTTON 0x0020u
#define DLGC_BUTTON 0x2000u
#define VK_SPACE 0x20u
#define BS_DEFPUSHBUTTON 1u
#define BS_OWNERDRAW 0x0Bu
#define WM_DRAWITEM 0x002Bu
#define ODT_BUTTON 4u
#define ODA_DRAWENTIRE 1u
#define ODA_SELECT 2u
#define ODA_FOCUS 4u
#define ODS_SELECTED 0x0001u
#define ODS_DISABLED 0x0004u
#define ODS_FOCUS 0x0010u
#define WM_GETTEXT 0x000Du
#define WM_GETTEXTLENGTH 0x000Eu
#define WM_CHAR 0x0102u
#define EM_GETSEL 0x0400u
#define EM_SETSEL 0x0401u
#define EM_GETMODIFY 0x0408u
#define EM_SETMODIFY 0x0409u
#define EM_REPLACESEL 0x0412u
#define EM_LIMITTEXT 0x0415u
#define EM_LAST 0x041Fu
#define EN_SETFOCUS 0x0100u
#define EN_KILLFOCUS 0x0200u
#define EN_CHANGE 0x0300u
#define EN_UPDATE 0x0400u
#define EN_MAXTEXT 0x0501u
#define CTLCOLOR_EDIT 1u
#define CTLCOLOR_STATIC 6u
#define DLGC_WANTARROWS 0x0001u
#define DLGC_HASSETSEL 0x0008u
#define DLGC_WANTCHARS 0x0080u
#define DLGC_STATIC 0x0100u
#define VK_SHIFT 0x10u
#define VK_END 0x23u
#define VK_HOME 0x24u
#define VK_LEFT 0x25u
#define VK_RIGHT 0x27u
#define VK_DELETE 0x2Eu
#define WM_NCCREATE 0x0081u
#define WS_BORDER 0x00800000u
#define EDIT_MAX 255                /* characters the emulation stores (choice) */
#define EDIT_MARGIN 1               /* text inset from the client's left edge (choice) */

/* one state record per window handle: push buttons use the first four fields, EDIT controls
 * focus/captured and the selection fields */
typedef struct BtnState {
    uint8_t pressed;
    uint8_t focus;
    uint8_t captured;
    uint8_t space;
    uint8_t ready;              /* EDIT: limit set */
    uint8_t modified;           /* EDIT: EM_GETMODIFY */
    uint16_t anchor;            /* EDIT: the fixed end of the selection */
    uint16_t caret;             /* EDIT: the moving end, where the caret is */
    uint16_t limit;             /* EDIT: EM_LIMITTEXT */
    uint8_t border;             /* EDIT: created with WS_BORDER (drawn by the control) */
} BtnState;

static BtnState g_btn[W16_HWND_COUNT];

static BtnState *btn(uint16_t hwnd)
{
    if (hwnd < W16_HWND_FIRST || hwnd >= W16_HWND_FIRST + 2u * W16_HWND_COUNT) {
        return NULL;
    }
    return &g_btn[(hwnd - W16_HWND_FIRST) >> 1];
}

void w16_ctl_reset(void)
{
    memset(g_btn, 0, sizeof g_btn);
    w16_listbox_reset();
}

void w16_ctl_window_gone(uint16_t hwnd)
{
    BtnState *b = btn(hwnd);
    if (b != NULL) {
        memset(b, 0, sizeof *b);
    }
    w16_listbox_window_gone(hwnd);
}

/* case-insensitive class name comparison with an upper-case reference */
static int name_is(const char *a, const char *ref)
{
    while (*a != '\0' && *ref != '\0') {
        int c = (unsigned char)*a;
        if (c >= 'a' && c <= 'z') {
            c -= 32;
        }
        if (c != *ref) {
            return 0;
        }
        a++;
        ref++;
    }
    return *a == '\0' && *ref == '\0';
}

int w16_ctl_class_supported(const char *cls, uint32_t style)
{
    if (name_is(cls, "BUTTON")) {
        return (style & 0x0Fu) <= BS_DEFPUSHBUTTON || (style & 0x0Fu) == BS_OWNERDRAW;
    }
    if (name_is(cls, "EDIT")) {
        return (style & 0xFFFFu) == 0u;            /* ES_LEFT single line */
    }
    if (name_is(cls, "STATIC")) {
        return (style & 0xFFFFu) <= 2u;            /* SS_LEFT, SS_CENTER, SS_RIGHT (P4-7) */
    }
    if (name_is(cls, "LISTBOX")) {
        return w16_listbox_style_supported(style);  /* P4-7, user_listbox.c */
    }
    return 0;
}

/* ---- painting ------------------------------------------------------------------------------------ */

/* MODERN-02a (prov.h "Chrome elements", docs/modern-pack-format.md "chrome"): the control element being
 * drawn (a push button's state, an edit control's frame; 0 none).  While one is set, fill() records
 * CHROME(element, x, y) with (x, y) from the control's client origin (the target's ox/oy); otherwise an index
 * fill records MATERIAL.  Text drawn by the rasteriser records GLYPH over it.  Presentation state only. */
static uint32_t g_ctl_el;

/* fill [x0,x1) x [y0,y1) (logical coordinates of the target) with a physical colour */
static void fill(W16Target *t, int32_t x0, int32_t y0, int32_t x1, int32_t y1, uint8_t v,
                 W16Rect *changed)
{
    int i;
    W16Rect r;
    r.l = (int16_t)(x0 + t->ox);
    r.t = (int16_t)(y0 + t->oy);
    r.r = (int16_t)(x1 + t->ox);
    r.b = (int16_t)(y1 + t->oy);
    for (i = 0; i < t->clip.n; i++) {
        W16Rect p;
        int32_t y;
        if (!w16_rect_intersect(&p, &r, &t->clip.r[i])) {
            continue;
        }
        for (y = p.t; y < p.b; y++) {
            memset(t->s.px + (size_t)y * (size_t)t->s.stride + (size_t)p.l, v, (size_t)(p.r - p.l));
        }
        if (t->s.prov != NULL) {              /* MODERN-02a (prov.h): the element's CHROME, else MATERIAL */
            if (g_ctl_el != W16_CHROME_NONE) {
                w16_prov_fill_chrome(&t->s, &p, g_ctl_el, t->ox, t->oy);
            } else {
                w16_prov_fill(&t->s, &p, w16_prov_material(v));
            }
        }
        if (changed->r <= changed->l || changed->b <= changed->t) {
            *changed = p;
        } else {
            if (p.l < changed->l) {
                changed->l = p.l;
            }
            if (p.t < changed->t) {
                changed->t = p.t;
            }
            if (p.r > changed->r) {
                changed->r = p.r;
            }
            if (p.b > changed->b) {
                changed->b = p.b;
            }
        }
    }
}

/* MODERN-53 (the user's report of 2026-11-13: "Modern buttons have some artifacts on their corners"): the push
 * button's element covers its whole client.  The parent's brush fills the four corner pixels the frame leaves out
 * (recorded MATERIAL), so the element's first pixel in raster order was (1, 0) and its extent one column short: the
 * Modern art took w - 1 columns (its last column stretched over the client's last) and the corners showed the brush's
 * classic colour.  The corners' provenance only (their pixels stay the brush's) records the element, CHROME(el, x, y);
 * without the provenance planes nothing changes. */
static void prov_corners(W16Target *t, int32_t w, int32_t h)
{
    static const int8_t at[4][2] = { { 0, 0 }, { 1, 0 }, { 0, 1 }, { 1, 1 } };
    int i;
    int k;
    if (t->s.prov == NULL || g_ctl_el == W16_CHROME_NONE) {
        return;
    }
    for (k = 0; k < 4; k++) {
        W16Rect r;
        r.l = (int16_t)((at[k][0] ? w - 1 : 0) + t->ox);
        r.t = (int16_t)((at[k][1] ? h - 1 : 0) + t->oy);
        r.r = (int16_t)(r.l + 1);
        r.b = (int16_t)(r.t + 1);
        for (i = 0; i < t->clip.n; i++) {
            W16Rect p;
            if (w16_rect_intersect(&p, &r, &t->clip.r[i])) {
                w16_prov_fill_chrome(&t->s, &p, g_ctl_el, t->ox, t->oy);
            }
        }
    }
}

static void grow(W16Rect *acc, const W16Rect *r);

/* a rectangle with rounded corners: row k from the top or the bottom (k < n) is inset by ins[k] on both sides */
static void round_fill(W16Target *t, int32_t x0, int32_t y0, int32_t x1, int32_t y1, const int8_t *ins, int n,
                       uint8_t v, W16Rect *changed)
{
    int32_t y;
    for (y = y0; y < y1; y++) {
        int32_t dt = y - y0;
        int32_t db = y1 - 1 - y;
        int32_t k = dt < n ? ins[dt] : db < n ? ins[db] : 0;
        fill(t, x0 + k, y, x1 - k, y + 1, v, changed);
    }
}

/* OPT-DISPLAY-SYS75 (docs/system75-record.md; choice after System 7's push button): a rounded black outline on
 * white, the default button inside a rounded black ring with a white gap, pressed inverted, its text in Chicago
 * unless the button has a font of its own, no focus rectangle */
static void s7_button(uint16_t hwnd, const BtnState *b, W16Target *t, int def, int32_t w, int32_t h,
                      W16Rect *changed)
{
    static const int8_t ring[4] = { 4, 2, 1, 1 };
    static const int8_t gap[4] = { 3, 1, 1, 0 };
    static const int8_t outline[4] = { 3, 1, 1, 0 };
    static const int8_t inside[3] = { 2, 1, 0 };
    uint8_t black = w16_color_phys(NULL, 0x000000u);
    uint8_t white = w16_color_phys(NULL, 0xFFFFFFu);
    uint8_t grey = w16_color_phys(NULL, 0x808080u);
    uint8_t bg = b->pressed ? black : white;
    const char *text = w16_wnd_text(hwnd);
    uint16_t font = w16_wnd_font(hwnd);
    int face_id = font != 0u ? w16_font_face_of(font) : w16_chrome_face();
    int32_t k = 0;
    int n = (int)strlen(text);
    if (w < 8 || h < 8) {
        fill(t, 0, 0, w, h, black, changed);
        return;
    }
    if (def && w > 16 && h > 16) {
        round_fill(t, 0, 0, w, h, ring, 4, black, changed);
        round_fill(t, 3, 3, w - 3, h - 3, gap, 4, white, changed);
        k = 4;
    }
    round_fill(t, k, k, w - k, h - k, outline, 4, black, changed);
    round_fill(t, k + 1, k + 1, w - k - 1, h - k - 1, inside, 3, bg, changed);
    if (face_id < 0) {
        face_id = w16_chrome_face();
    }
    if (n > 0) {
        uint8_t fg = !w16_IsWindowEnabled(hwnd) ? grey : b->pressed ? white : black;
        W16Rect tchanged = { 0, 0, 0, 0 };
        int32_t tw = w16_font_width(face_id, (const uint8_t *)text, n);
        int32_t th = w16_font_height(face_id);
        (void)w16_font_text(t, face_id, (w - tw) / 2, (h - th) / 2, (const uint8_t *)text, n, 0, fg, bg, &tchanged);
        if (tchanged.r > tchanged.l && tchanged.b > tchanged.t) {
            grow(changed, &tchanged);
        }
    }
}

/* BS_OWNERDRAW: WM_CTLCOLOR(hdc, CTLCOLOR_BTN), then WM_DRAWITEM(0, DRAWITEMSTRUCT) to the parent;
 * the 26-byte structure lives in the scratch selector for the call (CtlType, CtlID, itemID 0,
 * itemAction, itemState, hwndItem, hDC, rcItem = the client rectangle, itemData 0) */
static void draw_item(uint16_t hwnd, uint16_t hdc, uint16_t action)
{
    BtnState *b = btn(hwnd);
    uint16_t parent = w16_GetParent(hwnd);
    uint16_t state = 0u;
    int32_t w;
    int32_t h;
    uint32_t mark;
    vptr_t dis;
    if (b == NULL || parent == 0u) {
        return;
    }
    if (b->pressed) {
        state |= ODS_SELECTED;
    }
    if (!w16_IsWindowEnabled(hwnd)) {
        state |= ODS_DISABLED;
    }
    if (b->focus) {
        state |= ODS_FOCUS;
    }
    (void)w16_send(parent, WM_CTLCOLOR, hdc, ((uint32_t)CTLCOLOR_BTN << 16) | hwnd);
    w16_wnd_client_size(hwnd, &w, &h);
    mark = w16_scratch_mark();
    dis = w16_scratch_alloc(26u);
    if (dis != 0u) {
        W16Rect r = { 0, 0, 0, 0 };
        r.r = (int16_t)w;
        r.b = (int16_t)h;
        mem_wr16(dis, ODT_BUTTON);
        mem_wr16(fp_add(dis, 2u), (uint16_t)w16_GetDlgCtrlID(hwnd));
        mem_wr16(fp_add(dis, 4u), 0u);
        mem_wr16(fp_add(dis, 6u), action);
        mem_wr16(fp_add(dis, 8u), state);
        mem_wr16(fp_add(dis, 10u), hwnd);
        mem_wr16(fp_add(dis, 12u), hdc);
        w16_rect_write(fp_add(dis, 14u), &r);
        mem_wr32(fp_add(dis, 22u), 0u);
        (void)w16_send(parent, WM_DRAWITEM, 0u, dis);
    }
    w16_scratch_release(mark);
}

/* the OBS_OP_CTL_PAINT event of a control's own drawing (draft A 3.3): the client rectangle */
#if CIV_OBSERVER
static void obs_ctl_paint(uint16_t hwnd, uint16_t hdc, const W16Target *t, const W16Rect *changed,
                          int32_t w, int32_t h)
{
    ObsDraw o;
    w16_obs_draw_init(&o, OBS_OP_CTL_PAINT, hdc, t, changed);
    w16_obs_rect32(&o.rect, 0, 0, w, h);
    W16_OBS_DRAW_WND(&o, hwnd);
}
#else
#define obs_ctl_paint(hwnd, hdc, t, changed, w, h) ((void)0)
#endif

static void paint(uint16_t hwnd, uint16_t hdc)
{
    BtnState *b = btn(hwnd);
    uint32_t style = w16_wnd_style(hwnd);
    int def = (style & 0x0Fu) == BS_DEFPUSHBUTTON;
    int32_t w;
    int32_t h;
    int32_t k;
    uint16_t parent = w16_GetParent(hwnd);
    uint16_t br;
    uint32_t mark;
    vptr_t rc;
    W16Target t;
    W16Rect changed = { 0, 0, 0, 0 };
    uint8_t black = w16_color_phys(NULL, 0x000000u);
    uint8_t white = w16_color_phys(NULL, 0xFFFFFFu);
    uint8_t face = w16_color_phys(NULL, 0xC0C0C0u);
    uint8_t shadow = w16_color_phys(NULL, 0x808080u);
    const char *text = w16_wnd_text(hwnd);
    int face_id;
    int32_t tw;
    int32_t th;
    int32_t tx;
    int32_t ty;
    int n;
    if ((style & 0x0Fu) == BS_OWNERDRAW) {
        draw_item(hwnd, hdc, ODA_DRAWENTIRE);
        return;
    }
    w16_wnd_client_size(hwnd, &w, &h);
    if (b == NULL || w <= 0 || h <= 0) {
        return;
    }
    br = parent != 0u ? (uint16_t)w16_send(parent, WM_CTLCOLOR, hdc,
                                           ((uint32_t)CTLCOLOR_BTN << 16) | hwnd) : 0u;
    if (!w16_wnd_is_window(hwnd)) {
        return;
    }
    if (br != 0u) {
        mark = w16_scratch_mark();
        rc = w16_scratch_alloc(8u);
        if (rc != 0u) {
            W16Rect r = { 0, 0, 0, 0 };
            r.r = (int16_t)w;
            r.b = (int16_t)h;
            w16_rect_write(rc, &r);
            (void)w16_FillRect(hdc, rc, br);
        }
        w16_scratch_release(mark);
    }
    if (w16_dc_target(hdc, &t) != 0) {
        return;
    }
    g_ctl_el = def ? (b->pressed ? W16_CHROME_BUTTON_DEFAULT_PRESSED : W16_CHROME_BUTTON_DEFAULT)
                   : (b->pressed ? W16_CHROME_BUTTON_PUSH_PRESSED : W16_CHROME_BUTTON_PUSH);   /* MODERN-02a */
    if (w16_skin()) {
        s7_button(hwnd, b, &t, def, w, h, &changed);
        g_ctl_el = W16_CHROME_NONE;
        w16_target_done(&t, &changed);
        obs_ctl_paint(hwnd, hdc, &t, &changed, w, h);
        return;
    }
    prov_corners(&t, w, h);                     /* MODERN-53 */
    /* frame without the corner pixels, and the inner frame of the default button */
    fill(&t, 1, 0, w - 1, 1, black, &changed);
    fill(&t, 1, h - 1, w - 1, h, black, &changed);
    fill(&t, 0, 1, 1, h - 1, black, &changed);
    fill(&t, w - 1, 1, w, h - 1, black, &changed);
    k = 1;
    if (def && w > 4 && h > 4) {
        fill(&t, 1, 1, w - 1, 2, black, &changed);
        fill(&t, 1, h - 2, w - 1, h - 1, black, &changed);
        fill(&t, 1, 1, 2, h - 1, black, &changed);
        fill(&t, w - 2, 1, w - 1, h - 1, black, &changed);
        k = 2;
    }
    fill(&t, k, k, w - k, h - k, face, &changed);
    if (b->pressed) {
        fill(&t, k, k, w - k, k + 1, shadow, &changed);
        fill(&t, k, k, k + 1, h - k, shadow, &changed);
    } else {
        fill(&t, k, k, w - k - 1, k + 2, white, &changed);
        fill(&t, k, k, k + 2, h - k - 1, white, &changed);
        fill(&t, k, h - k - 2, w - k, h - k, shadow, &changed);
        fill(&t, w - k - 2, k, w - k, h - k, shadow, &changed);
    }
    face_id = w16_font_face_of(w16_wnd_font(hwnd));
    if (face_id < 0) {
        face_id = w16_font_system_face();
    }
    n = (int)strlen(text);
    if (face_id >= 0 && n > 0) {
        uint8_t fg = w16_IsWindowEnabled(hwnd) ? black : shadow;
        W16Rect tchanged = { 0, 0, 0, 0 };
        tw = w16_font_width(face_id, (const uint8_t *)text, n);
        th = w16_font_height(face_id);
        tx = (w - tw) / 2 + (b->pressed ? 1 : 0);
        ty = (h - th) / 2 + (b->pressed ? 1 : 0);
        (void)w16_font_text(&t, face_id, tx, ty, (const uint8_t *)text, n, 0, fg, face, &tchanged);
        if (tchanged.r > tchanged.l && tchanged.b > tchanged.t) {
            if (changed.r <= changed.l || changed.b <= changed.t) {
                changed = tchanged;
            } else {
                if (tchanged.l < changed.l) {
                    changed.l = tchanged.l;
                }
                if (tchanged.t < changed.t) {
                    changed.t = tchanged.t;
                }
                if (tchanged.r > changed.r) {
                    changed.r = tchanged.r;
                }
                if (tchanged.b > changed.b) {
                    changed.b = tchanged.b;
                }
            }
        }
        if (b->focus) {
            int32_t x;
            int32_t y;
            for (x = tx - 1; x < tx + tw + 1; x += 2) {
                fill(&t, x, ty - 1, x + 1, ty, black, &changed);
                fill(&t, x, ty + th, x + 1, ty + th + 1, black, &changed);
            }
            for (y = ty - 1; y < ty + th + 1; y += 2) {
                fill(&t, tx - 1, y, tx, y + 1, black, &changed);
                fill(&t, tx + tw, y, tx + tw + 1, y + 1, black, &changed);
            }
        }
    }
    g_ctl_el = W16_CHROME_NONE;
    w16_target_done(&t, &changed);
    obs_ctl_paint(hwnd, hdc, &t, &changed, w, h);
}

/* repaint at once; an owner-drawn button reports `action` (ODA_DRAWENTIRE, ODA_SELECT for a
 * press or release, ODA_FOCUS for a focus change) */
static void repaint_as(uint16_t hwnd, uint16_t action)
{
    uint16_t hdc;
    if (!w16_wnd_is_window(hwnd) || !w16_wnd_visible(hwnd)) {
        return;
    }
    hdc = w16_GetDC(hwnd);
    if (hdc != 0u) {
        if ((w16_wnd_style(hwnd) & 0x0Fu) == BS_OWNERDRAW) {
            draw_item(hwnd, hdc, action);
        } else {
            paint(hwnd, hdc);
        }
        (void)w16_ReleaseDC(hwnd, hdc);
    }
}

static void repaint(uint16_t hwnd)
{
    repaint_as(hwnd, ODA_DRAWENTIRE);
}

static void set_pressed(uint16_t hwnd, BtnState *b, int on)
{
    if ((b->pressed != 0u) != (on != 0)) {
        b->pressed = (uint8_t)(on != 0);
        W16_OBS_CTL(OBS_CTL_PRESSED, hwnd, b->pressed);
        repaint_as(hwnd, ODA_SELECT);
    }
}

static void click(uint16_t hwnd)
{
    uint16_t parent = w16_GetParent(hwnd);
    uint16_t id = (uint16_t)w16_GetDlgCtrlID(hwnd);
    if (parent != 0u) {
        (void)w16_send(parent, WM_COMMAND, id, ((uint32_t)BN_CLICKED << 16) | hwnd);
    }
}

/* ---- EDIT ---------------------------------------------------------------------------------------- */

static int ctl_face(uint16_t hwnd)
{
    int face = w16_font_face_of(w16_wnd_font(hwnd));
    return face >= 0 ? face : w16_font_system_face();
}

/* invert the physical colours of [x0,x1) x [y0,y1) (the caret) */
static void invert(W16Target *t, int32_t x0, int32_t y0, int32_t x1, int32_t y1, W16Rect *changed)
{
    int i;
    W16Rect r;
    r.l = (int16_t)(x0 + t->ox);
    r.t = (int16_t)(y0 + t->oy);
    r.r = (int16_t)(x1 + t->ox);
    r.b = (int16_t)(y1 + t->oy);
    for (i = 0; i < t->clip.n; i++) {
        W16Rect p;
        int32_t x;
        int32_t y;
        if (!w16_rect_intersect(&p, &r, &t->clip.r[i])) {
            continue;
        }
        for (y = p.t; y < p.b; y++) {
            uint8_t *row = t->s.px + (size_t)y * (size_t)t->s.stride;
            for (x = p.l; x < p.r; x++) {
                row[x] = (uint8_t)(t->s.mono ? (row[x] ^ 1u) : (row[x] ^ 0xFFu));
            }
        }
        if (changed->r <= changed->l || changed->b <= changed->t) {
            *changed = p;
        } else {
            if (p.l < changed->l) {
                changed->l = p.l;
            }
            if (p.t < changed->t) {
                changed->t = p.t;
            }
            if (p.r > changed->r) {
                changed->r = p.r;
            }
            if (p.b > changed->b) {
                changed->b = p.b;
            }
        }
    }
}

static void grow(W16Rect *acc, const W16Rect *r)
{
    if (r->r <= r->l || r->b <= r->t) {
        return;
    }
    if (acc->r <= acc->l || acc->b <= acc->t) {
        *acc = *r;
        return;
    }
    if (r->l < acc->l) {
        acc->l = r->l;
    }
    if (r->t < acc->t) {
        acc->t = r->t;
    }
    if (r->r > acc->r) {
        acc->r = r->r;
    }
    if (r->b > acc->b) {
        acc->b = r->b;
    }
}

static BtnState *edit(uint16_t hwnd)
{
    BtnState *e = btn(hwnd);
    if (e != NULL && !e->ready) {
        e->ready = 1u;
        e->limit = 30000u;
        e->anchor = 0u;
        e->caret = 0u;
    }
    return e;
}

/* the text's origin in the client area and the width available to it */
static void edit_layout(uint16_t hwnd, int face, int32_t *x0, int32_t *y0, int32_t *avail)
{
    int32_t w;
    int32_t h;
    int32_t lh = w16_font_height(face);
    BtnState *e = btn(hwnd);
    int32_t k = (e != NULL && e->border) ? 1 : 0;
    w16_wnd_client_size(hwnd, &w, &h);
    *x0 = k + EDIT_MARGIN;
    *y0 = h > lh ? (h - lh) / 2 : 0;
    *avail = w - 2 * (k + EDIT_MARGIN);
}

static void edit_sel(const BtnState *e, int *a, int *b)
{
    *a = e->anchor < e->caret ? e->anchor : e->caret;
    *b = e->anchor < e->caret ? e->caret : e->anchor;
}

static void edit_paint(uint16_t hwnd, uint16_t hdc)
{
    BtnState *e = edit(hwnd);
    uint16_t parent = w16_GetParent(hwnd);
    uint16_t br;
    int32_t w;
    int32_t h;
    int32_t x0;
    int32_t y0;
    int32_t avail;
    int32_t x;
    int face = ctl_face(hwnd);
    const char *s;
    int n;
    int a = 0;
    int b = 0;
    uint8_t fg;
    uint8_t bg;
    int opaque;
    W16Target t;
    W16Rect changed = { 0, 0, 0, 0 };
    W16Rect part;
    w16_wnd_client_size(hwnd, &w, &h);
    if (e == NULL || w <= 0 || h <= 0) {
        return;
    }
    br = parent != 0u ? (uint16_t)w16_send(parent, WM_CTLCOLOR, hdc,
                                           ((uint32_t)CTLCOLOR_EDIT << 16) | hwnd) : 0u;
    if (!w16_wnd_is_window(hwnd)) {
        return;
    }
    if (br != 0u) {
        uint32_t mark = w16_scratch_mark();
        vptr_t rc = w16_scratch_alloc(8u);
        if (rc != 0u) {
            W16Rect r = { 0, 0, 0, 0 };
            r.r = (int16_t)w;
            r.b = (int16_t)h;
            w16_rect_write(rc, &r);
            (void)w16_FillRect(hdc, rc, br);
        }
        w16_scratch_release(mark);
    }
    if (w16_dc_target(hdc, &t) != 0) {
        return;
    }
    if (e->border) {
        uint8_t frame = w16_color_phys(NULL, 0x000000u);
        g_ctl_el = W16_CHROME_EDIT_FRAME;      /* MODERN-02a: the frame only; the field stays MATERIAL */
        fill(&t, 0, 0, w, 1, frame, &changed);
        fill(&t, 0, h - 1, w, h, frame, &changed);
        fill(&t, 0, 1, 1, h - 1, frame, &changed);
        fill(&t, w - 1, 1, w, h - 1, frame, &changed);
        g_ctl_el = W16_CHROME_NONE;
    }
    s = w16_wnd_text(hwnd);
    n = (int)strlen(s);
    if (e->focus) {
        edit_sel(e, &a, &b);
    }
    edit_layout(hwnd, face, &x0, &y0, &avail);
    fg = w16_IsWindowEnabled(hwnd) ? w16_color_phys(t.dc, t.dc->text_color)
                                   : w16_color_phys(NULL, 0x808080u);
    bg = w16_color_phys(t.dc, t.dc->bk_color);
    opaque = t.dc->bk_mode == 2;
    x = x0;
    part.l = part.t = part.r = part.b = 0;
    x += w16_font_text(&t, face, x, y0, (const uint8_t *)s, a, opaque, fg, bg, &part);
    grow(&changed, &part);
    part.l = part.t = part.r = part.b = 0;
    x += w16_font_text(&t, face, x, y0, (const uint8_t *)s + a, b - a, 1,
                       w16_color_phys(NULL, 0xFFFFFFu), w16_color_phys(NULL, 0x800000u), &part);
    grow(&changed, &part);
    part.l = part.t = part.r = part.b = 0;
    (void)w16_font_text(&t, face, x, y0, (const uint8_t *)s + b, n - b, opaque, fg, bg, &part);
    grow(&changed, &part);
    if (e->focus) {
        int32_t cx = x0 + w16_font_width(face, (const uint8_t *)s, e->caret);
        invert(&t, cx, y0, cx + 1, y0 + w16_font_height(face), &changed);
    }
    w16_target_done(&t, &changed);
    obs_ctl_paint(hwnd, hdc, &t, &changed, w, h);
}

static void edit_repaint(uint16_t hwnd)
{
    uint16_t hdc;
    if (!w16_wnd_is_window(hwnd) || !w16_wnd_visible(hwnd)) {
        return;
    }
    hdc = w16_GetDC(hwnd);
    if (hdc != 0u) {
        edit_paint(hwnd, hdc);
        (void)w16_ReleaseDC(hwnd, hdc);
    }
}

static void edit_notify(uint16_t hwnd, uint16_t code)
{
    uint16_t parent = w16_GetParent(hwnd);
    uint16_t id = (uint16_t)w16_GetDlgCtrlID(hwnd);
    if (parent != 0u && w16_wnd_is_window(parent)) {
        (void)w16_send(parent, WM_COMMAND, id, ((uint32_t)code << 16) | hwnd);
    }
}

/* replace the selection by ins[0..nins) as far as it fits; returns 1 when the text changed */
static int edit_replace(uint16_t hwnd, BtnState *e, const char *ins, int nins)
{
    char buf[EDIT_MAX + 1];
    const char *s = w16_wnd_text(hwnd);
    int n = (int)strlen(s);
    int a;
    int b;
    int keep;
    int fit;
    int32_t x0;
    int32_t y0;
    int32_t avail;
    int face = ctl_face(hwnd);
    edit_sel(e, &a, &b);
    keep = n - (b - a);
    fit = nins;
    if (keep + fit > (int)e->limit) {
        fit = (int)e->limit - keep;
    }
    if (keep + fit > EDIT_MAX) {
        fit = EDIT_MAX - keep;
    }
    if (fit < 0) {
        fit = 0;
    }
    edit_layout(hwnd, face, &x0, &y0, &avail);
    for (;;) {
        memcpy(buf, s, (size_t)a);
        memcpy(buf + a, ins, (size_t)fit);
        memcpy(buf + a + fit, s + b, (size_t)(n - b));
        buf[keep + fit] = '\0';
        if (fit == 0 || w16_font_width(face, (const uint8_t *)buf, keep + fit) <= avail) {
            break;
        }
        fit--;
    }
    if (fit < nins) {
        edit_notify(hwnd, EN_MAXTEXT);
        if (!w16_wnd_is_window(hwnd)) {
            return 0;
        }
        s = w16_wnd_text(hwnd);
        if ((int)strlen(s) != n) {
            return 0;                           /* the parent changed the text meanwhile */
        }
    }
    if (fit == 0 && a == b) {
        return 0;
    }
    w16_wnd_set_text(hwnd, buf);
    e->anchor = e->caret = (uint16_t)(a + fit);
    e->modified = 1u;
    W16_OBS_EDIT(hwnd, OBS_EDIT_TEXT);
    edit_notify(hwnd, EN_UPDATE);
    edit_repaint(hwnd);
    edit_notify(hwnd, EN_CHANGE);
    return 1;
}

/* the character boundary nearest to client x */
static uint16_t edit_hit(uint16_t hwnd, int16_t x)
{
    int face = ctl_face(hwnd);
    const char *s = w16_wnd_text(hwnd);
    int n = (int)strlen(s);
    int32_t x0;
    int32_t y0;
    int32_t avail;
    int best = 0;
    int32_t best_d = 0x7FFFFFFF;
    int i;
    edit_layout(hwnd, face, &x0, &y0, &avail);
    for (i = 0; i <= n; i++) {
        int32_t d = x0 + w16_font_width(face, (const uint8_t *)s, i) - x;
        if (d < 0) {
            d = -d;
        }
        if (d < best_d) {
            best_d = d;
            best = i;
        }
    }
    return (uint16_t)best;
}

/* read a NUL-terminated string from emulated memory (at most max characters) */
static int read_cstr(vptr_t p, char *out, int max)
{
    int n = 0;
    if (p != 0u) {
        while (n < max) {
            uint8_t c = mem_rd8(fp_add(p, (uint32_t)n));
            if (c == 0u) {
                break;
            }
            out[n++] = (char)c;
        }
    }
    out[n] = '\0';
    return n;
}

static int32_t edit_proc(uint16_t hwnd, uint16_t msg, uint16_t wParam, uint32_t lParam)
{
    BtnState *e = edit(hwnd);
    const char *s = w16_wnd_text(hwnd);
    int n = (int)strlen(s);
    int a;
    int b;
    int shift = (w16_queue_key(VK_SHIFT) & 0x80u) != 0u;
    edit_sel(e, &a, &b);
    switch (msg) {
    case WM_NCCREATE: {
        uint32_t style = w16_wnd_style(hwnd);
        if (style & WS_BORDER) {
            e->border = 1u;
            (void)w16_SetWindowLong(hwnd, -16, (int32_t)(style & ~WS_BORDER));
        }
        return w16_DefWindowProc(hwnd, msg, wParam, (int32_t)lParam);
    }
    case WM_PAINT: {
        uint32_t mark = w16_scratch_mark();
        vptr_t ps = w16_scratch_alloc(32u);
        if (ps != 0u) {
            uint16_t hdc = w16_BeginPaint(hwnd, ps);
            if (hdc != 0u) {
                edit_paint(hwnd, hdc);
            }
            w16_EndPaint(hwnd, ps);
        }
        w16_scratch_release(mark);
        return 0;
    }
    case WM_ERASEBKGND:
        return 1;
    case WM_GETDLGCODE:
        return (int32_t)(DLGC_WANTCHARS | DLGC_HASSETSEL | DLGC_WANTARROWS);
    case WM_SETFOCUS:
        e->focus = 1u;
        edit_repaint(hwnd);
        edit_notify(hwnd, EN_SETFOCUS);
        return 0;
    case WM_KILLFOCUS:
        e->focus = 0u;
        if (e->captured) {
            e->captured = 0u;
            w16_ReleaseCapture();
        }
        edit_repaint(hwnd);
        edit_notify(hwnd, EN_KILLFOCUS);
        return 0;
    case WM_CHAR:
        if (wParam == 0x08u) {
            if (a == b && a > 0) {
                e->anchor = (uint16_t)(a - 1);
                e->caret = (uint16_t)a;
            }
            if (e->anchor != e->caret) {
                (void)edit_replace(hwnd, e, "", 0);
            }
        } else if (wParam >= 0x20u && wParam != 0x7Fu && wParam <= 0xFFu) {
            char c = (char)wParam;
            (void)edit_replace(hwnd, e, &c, 1);
        }
        return 0;
    case WM_KEYDOWN:
        switch (wParam) {
        case VK_LEFT:
            if (e->caret > 0u) {
                e->caret--;
            }
            break;
        case VK_RIGHT:
            if ((int)e->caret < n) {
                e->caret++;
            }
            break;
        case VK_HOME:
            e->caret = 0u;
            break;
        case VK_END:
            e->caret = (uint16_t)n;
            break;
        case VK_DELETE:
            if (a == b && b < n) {
                e->anchor = (uint16_t)a;
                e->caret = (uint16_t)(a + 1);
            }
            if (e->anchor != e->caret) {
                (void)edit_replace(hwnd, e, "", 0);
            }
            return 0;
        default:
            return 0;
        }
        if (!shift) {
            e->anchor = e->caret;
        }
        W16_OBS_EDIT(hwnd, OBS_EDIT_SEL);
        edit_repaint(hwnd);
        return 0;
    case WM_LBUTTONDOWN:
        if (w16_wnd_focus() != hwnd) {
            (void)w16_SetFocus(hwnd);
            if (!w16_wnd_is_window(hwnd)) {
                return 0;
            }
        }
        e->caret = edit_hit(hwnd, (int16_t)(lParam & 0xFFFFu));
        if (!shift) {
            e->anchor = e->caret;
        }
        (void)w16_SetCapture(hwnd);
        e->captured = 1u;
        W16_OBS_EDIT(hwnd, OBS_EDIT_SEL);
        edit_repaint(hwnd);
        return 0;
    case WM_MOUSEMOVE:
        if (e->captured) {
            uint16_t c = edit_hit(hwnd, (int16_t)(lParam & 0xFFFFu));
            if (c != e->caret) {
                e->caret = c;
                W16_OBS_EDIT(hwnd, OBS_EDIT_SEL);
                edit_repaint(hwnd);
            }
        }
        return 0;
    case WM_LBUTTONUP:
        if (e->captured) {
            e->captured = 0u;
            w16_ReleaseCapture();
        }
        return 0;
    case WM_LBUTTONDBLCLK: {
        int i = edit_hit(hwnd, (int16_t)(lParam & 0xFFFFu));
        int j = i;
        while (i > 0 && s[i - 1] != ' ') {
            i--;
        }
        while (j < n && s[j] != ' ') {
            j++;
        }
        e->anchor = (uint16_t)i;
        e->caret = (uint16_t)j;
        W16_OBS_EDIT(hwnd, OBS_EDIT_SEL);
        edit_repaint(hwnd);
        return 0;
    }
    case WM_ENABLE:
        edit_repaint(hwnd);
        return 0;
    case WM_SETTEXT: {
        char text[EDIT_MAX + 1];
        (void)read_cstr((vptr_t)lParam, text, EDIT_MAX);
        w16_wnd_set_text(hwnd, text);
        e->anchor = e->caret = 0u;
        e->modified = 0u;
        W16_OBS_EDIT(hwnd, OBS_EDIT_TEXT);
        edit_notify(hwnd, EN_UPDATE);
        edit_repaint(hwnd);
        edit_notify(hwnd, EN_CHANGE);
        return 1;
    }
    case WM_SETFONT: {
        int32_t r = w16_DefWindowProc(hwnd, msg, wParam, (int32_t)lParam);
        if ((lParam & 0xFFFFu) != 0u) {
            edit_repaint(hwnd);
        }
        return r;
    }
    case EM_GETSEL:
        return (int32_t)(((uint32_t)b << 16) | (uint32_t)a);
    case EM_SETSEL: {
        int16_t start = (int16_t)(lParam & 0xFFFFu);
        int16_t end = (int16_t)(lParam >> 16);
        if (start == -1) {
            e->anchor = e->caret;
        } else {
            if (end < 0 || end > n) {
                end = (int16_t)n;
            }
            if (start < 0 || start > n) {
                start = (int16_t)n;
            }
            e->anchor = (uint16_t)start;
            e->caret = (uint16_t)end;
        }
        W16_OBS_EDIT(hwnd, OBS_EDIT_SEL);
        edit_repaint(hwnd);
        return 1;
    }
    case EM_GETMODIFY:
        return e->modified;
    case EM_SETMODIFY:
        e->modified = (uint8_t)(wParam != 0u);
        return 0;
    case EM_REPLACESEL: {
        char text[EDIT_MAX + 1];
        int k = read_cstr((vptr_t)lParam, text, EDIT_MAX);
        (void)edit_replace(hwnd, e, text, k);
        return 0;
    }
    case EM_LIMITTEXT:
        e->limit = wParam != 0u ? wParam : 0xFFFFu;
        return 0;
    default:
        if (msg >= EM_GETSEL && msg <= EM_LAST) {
            vm_fault(VM_FAULT_INTERNAL, 0u, "EDIT message not implemented yet (phase 4)");
            return 0;
        }
        return w16_DefWindowProc(hwnd, msg, wParam, (int32_t)lParam);
    }
}

/* ---- STATIC -------------------------------------------------------------------------------------- */

/* width of s[0..n) as DrawText shows it ('&' prefixes removed, "&&" one '&') */
static int32_t shown_width(int face, const char *s, int n)
{
    uint8_t out[EDIT_MAX + 1];
    int k = 0;
    int i;
    for (i = 0; i < n && k < EDIT_MAX; i++) {
        if (s[i] == '&' && i + 1 < n) {
            i++;
        }
        out[k++] = (uint8_t)s[i];
    }
    return w16_font_width(face, out, k);
}

static void static_paint(uint16_t hwnd, uint16_t hdc)
{
    uint16_t parent = w16_GetParent(hwnd);
    uint16_t font = w16_wnd_font(hwnd);
    uint16_t old_font = 0u;
    uint16_t br;
    int32_t w;
    int32_t h;
    int face = ctl_face(hwnd);
    int16_t lh = w16_font_height(face);
    const char *s;
    int n;
    int pos = 0;
    int32_t y = 0;
    uint32_t mark;
    vptr_t rc;
    vptr_t str;
    w16_wnd_client_size(hwnd, &w, &h);
    if (w <= 0 || h <= 0) {
        return;
    }
    if (font != 0u) {
        old_font = w16_SelectObject(hdc, font);
    }
    br = parent != 0u ? (uint16_t)w16_send(parent, WM_CTLCOLOR, hdc,
                                           ((uint32_t)CTLCOLOR_STATIC << 16) | hwnd) : 0u;
    if (!w16_wnd_is_window(hwnd)) {
        return;
    }
    mark = w16_scratch_mark();
    rc = w16_scratch_alloc(8u);
    str = w16_scratch_alloc(EDIT_MAX + 1u);
    if (rc != 0u && str != 0u) {
        W16Rect r = { 0, 0, 0, 0 };
        r.r = (int16_t)w;
        r.b = (int16_t)h;
        if (br != 0u) {
            w16_rect_write(rc, &r);
            (void)w16_FillRect(hdc, rc, br);
        }
        s = w16_wnd_text(hwnd);
        n = (int)strlen(s);
        if (n > EDIT_MAX) {
            n = EDIT_MAX;
        }
        /* lines: break at CR/LF, else after the last space that keeps the line within the width
         * (a single longer word stays whole and is clipped); spaces at a break are dropped */
        while (pos < n && y < h) {
            int end = pos;
            int brk = -1;
            int next;
            while (end < n && s[end] != '\r' && s[end] != '\n') {
                if (s[end] == ' ' && shown_width(face, s + pos, end - pos) <= w) {
                    brk = end;
                }
                end++;
            }
            if (shown_width(face, s + pos, end - pos) > w && brk > pos) {
                end = brk;
            }
            next = end;
            while (next < n && s[next] == ' ') {
                next++;
            }
            if (next < n && s[next] == '\r') {
                next++;
            }
            if (next < n && s[next] == '\n') {
                next++;
            }
            if (end > pos) {
                W16Rect line = { 0, 0, 0, 0 };
                line.t = (int16_t)y;
                line.r = (int16_t)w;
                line.b = (int16_t)(y + lh);
                mem_write_bytes(str, s + pos, (uint32_t)(end - pos));
                w16_rect_write(rc, &line);
                (void)w16_DrawText(hdc, str, (int16_t)(end - pos), rc,
                                   (uint16_t)(w16_wnd_style(hwnd) & 3u));   /* DT_CENTER 1, DT_RIGHT 2 */
            }
            y += lh;
            pos = next;
        }
    }
    w16_scratch_release(mark);
    if (font != 0u && w16_wnd_is_window(hwnd)) {
        (void)w16_SelectObject(hdc, old_font);
    }
}

static int32_t static_proc(uint16_t hwnd, uint16_t msg, uint16_t wParam, uint32_t lParam)
{
    switch (msg) {
    case WM_PAINT: {
        uint32_t mark = w16_scratch_mark();
        vptr_t ps = w16_scratch_alloc(32u);
        if (ps != 0u) {
            uint16_t hdc = w16_BeginPaint(hwnd, ps);
            if (hdc != 0u) {
                static_paint(hwnd, hdc);
            }
            w16_EndPaint(hwnd, ps);
        }
        w16_scratch_release(mark);
        return 0;
    }
    case WM_ERASEBKGND:
        return 1;
    case WM_GETDLGCODE:
        return (int32_t)DLGC_STATIC;
    case WM_SETTEXT:
    case WM_ENABLE:
    case WM_SETFONT: {
        int32_t r = w16_DefWindowProc(hwnd, msg, wParam, (int32_t)lParam);
        if ((msg != WM_SETFONT || (lParam & 0xFFFFu) != 0u) && w16_wnd_is_window(hwnd) &&
            w16_wnd_visible(hwnd)) {
            uint16_t hdc = w16_GetDC(hwnd);
            if (hdc != 0u) {
                static_paint(hwnd, hdc);
                (void)w16_ReleaseDC(hwnd, hdc);
            }
        }
        return r;
    }
    default:
        return w16_DefWindowProc(hwnd, msg, wParam, (int32_t)lParam);
    }
}

/* ---- the procedure ------------------------------------------------------------------------------- */

int32_t w16_control_proc(uint16_t hwnd, uint16_t msg, uint16_t wParam, uint32_t lParam)
{
    BtnState *b = btn(hwnd);
    if (b == NULL) {
        return 0;
    }
    if (w16_wnd_class_is(hwnd, "EDIT")) {
        return edit_proc(hwnd, msg, wParam, lParam);
    }
    if (w16_wnd_class_is(hwnd, "STATIC")) {
        return static_proc(hwnd, msg, wParam, lParam);
    }
    if (w16_wnd_class_is(hwnd, "LISTBOX")) {
        return w16_listbox_proc(hwnd, msg, wParam, lParam);    /* P4-7, user_listbox.c */
    }
    switch (msg) {
    case WM_PAINT: {
        uint32_t mark = w16_scratch_mark();
        vptr_t ps = w16_scratch_alloc(32u);
        if (ps != 0u) {
            uint16_t hdc = w16_BeginPaint(hwnd, ps);
            if (hdc != 0u) {
                paint(hwnd, hdc);
            }
            w16_EndPaint(hwnd, ps);
        }
        w16_scratch_release(mark);
        return 0;
    }
    case WM_ERASEBKGND:
        return 1;
    case WM_GETDLGCODE:
        return (int32_t)(DLGC_BUTTON | (((w16_wnd_style(hwnd) & 0x0Fu) == BS_DEFPUSHBUTTON) ?
                                        DLGC_DEFPUSHBUTTON : DLGC_UNDEFPUSHBUTTON));
    case WM_LBUTTONDOWN:
    case WM_LBUTTONDBLCLK:
        (void)w16_SetCapture(hwnd);
        b->captured = 1u;
        if (w16_wnd_focus() != hwnd) {
            (void)w16_SetFocus(hwnd);
        }
        set_pressed(hwnd, b, 1);
        return 0;
    case WM_MOUSEMOVE:
        if (b->captured) {
            int32_t w;
            int32_t h;
            int16_t x = (int16_t)(lParam & 0xFFFFu);
            int16_t y = (int16_t)(lParam >> 16);
            w16_wnd_client_size(hwnd, &w, &h);
            set_pressed(hwnd, b, x >= 0 && y >= 0 && x < w && y < h);
        }
        return 0;
    case WM_LBUTTONUP:
        if (b->captured) {
            int was = b->pressed;
            b->captured = 0u;
            w16_ReleaseCapture();
            set_pressed(hwnd, b, 0);
            if (was) {
                click(hwnd);
            }
        }
        return 0;
    case WM_KEYDOWN:
        if (wParam == VK_SPACE && !b->captured) {
            b->space = 1u;
            set_pressed(hwnd, b, 1);
        }
        return 0;
    case WM_KEYUP:
        if (wParam == VK_SPACE && b->space) {
            b->space = 0u;
            set_pressed(hwnd, b, 0);
            click(hwnd);
        }
        return 0;
    case WM_SETFOCUS:
        b->focus = 1u;
        repaint_as(hwnd, ODA_FOCUS);
        return 0;
    case WM_KILLFOCUS:
        b->focus = 0u;
        if (b->space) {
            b->space = 0u;
            if (b->pressed) {
                b->pressed = 0u;
                W16_OBS_CTL(OBS_CTL_PRESSED, hwnd, 0u);
            }
        }
        repaint_as(hwnd, ODA_FOCUS);
        return 0;
    case WM_ENABLE:
        repaint(hwnd);
        return 0;
    case WM_SETTEXT: {
        int32_t r = w16_DefWindowProc(hwnd, msg, wParam, (int32_t)lParam);
        repaint(hwnd);
        return r;
    }
    case WM_SETFONT: {
        int32_t r = w16_DefWindowProc(hwnd, msg, wParam, (int32_t)lParam);
        if ((lParam & 0xFFFFu) != 0u) {
            repaint(hwnd);
        }
        return r;
    }
    case BM_GETCHECK:
        return 0;
    case BM_SETCHECK:
        return 0;
    case BM_GETSTATE:
        return (int32_t)((b->pressed ? 4u : 0u) | (b->focus ? 8u : 0u));
    case BM_SETSTATE:
        set_pressed(hwnd, b, wParam != 0u);
        return 0;
    case BM_SETSTYLE:
        (void)w16_SetWindowLong(hwnd, -16, (int32_t)((w16_wnd_style(hwnd) & ~0x0Fu) | (wParam & 0x0Fu)));
        if (lParam != 0u) {
            repaint(hwnd);
        }
        return 0;
    default:
        return w16_DefWindowProc(hwnd, msg, wParam, (int32_t)lParam);
    }
}

#if CIV_OBSERVER
/* ---- read-only accessors for the observer's queries (w16_obs.c w16q_btn, w16q_edit; draft A 5.2)
 * Neither changes a record: an EDIT not yet initialised (edit() sets `ready`) is reported with
 * the values edit() would give it. */
int w16_btn_info(uint16_t h, W16qBtn *out)
{
    const BtnState *b = btn(h);
    memset(out, 0, sizeof *out);
    if (b == NULL || !w16_wnd_is_window(h) || !w16_wnd_class_is(h, "BUTTON")) {
        return 0;
    }
    out->style = w16_wnd_style(h);
    out->pressed = b->pressed;
    out->focus = b->focus;
    out->captured = b->captured;
    return 1;
}

int w16_edit_info(uint16_t h, W16qEdit *out)
{
    const BtnState *e = btn(h);
    const char *s;
    size_t n;
    memset(out, 0, sizeof *out);
    if (e == NULL || !w16_wnd_is_window(h) || !w16_wnd_class_is(h, "EDIT")) {
        return 0;
    }
    out->anchor = e->ready ? e->anchor : 0u;
    out->caret = e->ready ? e->caret : 0u;
    out->limit = e->ready ? e->limit : 30000u;
    out->focus = e->focus;
    out->modified = e->modified;
    out->border = e->border;
    s = w16_wnd_text(h);
    n = strlen(s);
    if (n > sizeof out->text - 1u) {
        n = sizeof out->text - 1u;
    }
    memcpy(out->text, s, n);
    out->text[n] = '\0';
    out->len = (uint16_t)n;
    return 1;
}

int w16_edit_point(uint16_t h, uint16_t index, int16_t *x, int16_t *y)
{
    int face;
    int32_t px, py, avail, width, height;
    const char *s;
    size_t n;
    if (x == NULL || y == NULL || btn(h) == NULL || !w16_wnd_is_window(h) ||
        !w16_wnd_class_is(h, "EDIT")) return 0;
    s = w16_wnd_text(h);
    n = strlen(s);
    if (index > n) index = (uint16_t)n;
    face = ctl_face(h);
    edit_layout(h, face, &px, &py, &avail);
    px += w16_font_width(face, (const uint8_t *)s, index);
    py += w16_font_height(face) / 2;
    w16_wnd_client_size(h, &width, &height);
    if (width <= 0 || height <= 0) return 0;
    /* A clamped click would select a different byte. Let presentation use
       ordinary cursor keys for text beyond the core control's viewport. */
    if (px < 0 || px >= width || py < 0 || py >= height || px > 32767 || py > 32767) return 0;
    *x = (int16_t)px;
    *y = (int16_t)py;
    return 1;
}
#endif
