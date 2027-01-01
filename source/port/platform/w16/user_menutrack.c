/*
 * user_menutrack.c - menu tracking of the Win16 emulation (phase 4, P4-3; portable C): the menu
 * modes that DefWindowProc enters (Alt or F10 pressed and released alone, Alt with a letter, a
 * click on the menu bar), the modal menu loop with the popup menus it draws, and the WM_COMMAND of
 * a chosen item.  The menus themselves are user_menu.c's; the menu bar is drawn by user_wnd.c,
 * which also provides the overlays that keep the windows' drawing off an open popup.
 *
 * Recorded rules (platform facts (inferred) from the Windows 3.1 SDK's description of menus,
 * DefWindowProc and the keyboard messages, not verified here; the pixels, the popup layout and
 * the points marked "choice" are choices, FIDELITY F76):
 *  - Entry (DefWindowProc).  A child window passes WM_SYSKEYDOWN, WM_SYSKEYUP and WM_SYSCHAR to
 *    its parent.  For a top-level window: WM_SYSKEYDOWN of VK_MENU (not a repeat: lParam bit 30
 *    clear) or of VK_F10 arms that key, any other WM_SYSKEYDOWN disarms it; WM_SYSKEYUP of the
 *    armed key sends WM_SYSCOMMAND(SC_KEYMENU, 0), and every WM_SYSKEYUP disarms.  WM_SYSCHAR of a
 *    character from 0x20 on sends WM_SYSCOMMAND(SC_KEYMENU, the character).  WM_NCLBUTTONDOWN on
 *    HTMENU sends WM_SYSCOMMAND(SC_MOUSEMENU, the screen point) (user_wnd.c).
 *  - WM_SYSCOMMAND SC_KEYMENU / SC_MOUSEMENU (wParam & 0xFFF0) of a top-level window with a menu
 *    bar or a system-menu box runs the menu loop inside the call and returns 0; any other window:
 *    nothing.  SC_VSCROLL / SC_HSCROLL go to the scroll-bar loop (user_scrolltrack.c, P4-4), the
 *    other commands to user_syscmd.c (P4-5).  One system modal loop at a time (F15, choice): while
 *    the menu, scroll-bar, move/size or box loop runs, a request for another (Alt during a thumb
 *    drag, a procedure sending WM_SYSCOMMAND) does nothing.  DefWindowProc's WM_SYSKEYDOWN of VK_F4 with Alt
 *    (lParam bit 29) posts WM_SYSCOMMAND(SC_CLOSE, 0) to the top-level window (P4-5; choice:
 *    posted, ahead of the input).
 *  - The system menu (P4-5; choice of its items and placement, FIDELITY F78).  A top-level window
 *    with WS_SYSMENU and a caption, or minimized with WS_SYSMENU, has a system-menu box (an icon:
 *    the icon itself), which is the bar's first item, before the menu bar's items: Left from the
 *    first menu item reaches it, Right from it the first menu item.  Its mnemonic is Space
 *    (Alt+Space opens it); a click on the box (SC_MOUSEMENU | HTSYSMENU) opens it; Alt or F10
 *    alone selects it when there is no menu bar.  Its popup is one menu (user_menu.c) rebuilt for
 *    the window each time: "&Restore", "&Move", "&Size", "Mi&nimize", "Ma&ximize", a separator,
 *    "&Close\tAlt+F4", a separator, "S&witch To...\tCtrl+Esc", with Restore grayed for a normal
 *    window, Move for a maximized one, Size without WS_THICKFRAME or when not normal, Minimize
 *    without WS_MINIMIZEBOX or when minimized, Maximize without WS_MAXIMIZEBOX or when maximized;
 *    a window with a dialog frame and neither WS_THICKFRAME nor boxes has only "&Move" and
 *    "&Close\tAlt+F4".  It opens below the box (above an icon when it does not fit below).
 *    WM_INITMENU's wParam is the system menu when the loop starts on it (a click on the box,
 *    Alt+Space, or a window without a menu bar), else the menu bar; WM_INITMENUPOPUP(system menu,
 *    MAKELONG(0, TRUE)); WM_MENUSELECT carries MF_SYSMENU (0x2000) for the box (wParam and the
 *    menu: the system menu) and the system menu's items.  A chosen item posts WM_SYSCOMMAND(its SC_
 *    code, the screen point when it was chosen with the mouse, else 0) instead of WM_COMMAND.  A
 *    second click on the box within GetDoubleClickTime (500 ms) of the click that opened the loop
 *    chooses SC_CLOSE.  The box is drawn with a COLOR_HIGHLIGHT face while selected (user_wnd.c;
 *    an icon is not highlighted).
 *  - The loop sends WM_INITMENU(the menu) first and makes the window the capture (released at the
 *    end, choice: the earlier capture is not restored).  Keyboard entry selects the first bar item
 *    (no popup) or, with a character, acts on the first bar item with that mnemonic (opens its
 *    popup, or chooses a command on the bar; no match: MessageBeep and the loop ends); mouse entry selects the bar item under the point and opens its
 *    popup with no item selected.
 *  - The loop reads every message with PeekMessage(PM_REMOVE) (presentation, the cost of an empty
 *    queue and the harness's timed input as for the game's own calls; each iteration counts one API
 *    step).  The loop ends when the window is no longer the capture (F15).  Mouse and keyboard
 *    input is the menu's.  Key downs other than the menu's keys below go
 *    to TranslateMessage (choice: the menu's keys post no character); the WM_CHAR / WM_SYSCHAR it
 *    posts are mnemonics.  WM_PAINT, WM_TIMER and any other message are
 *    dispatched (DispatchMessage), as Windows' menu loop does.  WM_QUIT ends the loop and is posted
 *    again.  The loop also ends when its window is destroyed.
 *  - Keys: Left / Right move the bar selection (wrapping; with a popup open the new item's popup
 *    opens with its first item selected); in a cascaded popup Left closes it, Right on a popup item
 *    opens the cascade.  Down / Up on the bar open the popup (first item; Up: the
 *    last); Return on the bar opens it too, or chooses a command item of the bar (F15).
 *    In a popup Down / Up move the selection (wrapping, separators skipped), Home / End go to the
 *    first / last item, Return opens a cascade or chooses the item.  Escape closes the deepest popup,
 *    or on the bar ends the loop.  VK_MENU or VK_F10 pressed ends the loop.  A mnemonic (the
 *    character after the first single '&', compared in upper case) selects the next matching item
 *    of the deepest menu; when it is the only match in a popup, or on the bar (the first match), the
 *    item acts as with Return; no match: MessageBeep.
 *  - Mouse (after a click; in keyboard mode moves are ignored, choice): moving onto a bar item opens
 *    its popup, onto a popup item selects it and opens a cascade; a left or right button press outside
 *    the bar and the popups ends the loop (the click is eaten; the middle button is ignored), on the
 *    bar item whose popup is open ends it, on another bar item opens that popup; releasing the left
 *    button on an item chooses it, on a popup item of the bar keeps the popup open, on a command
 *    item of the bar chooses it (F15), outside the bar and the popups ends the loop (also in
 *    keyboard mode: the release of a button held when the loop started).
 *  - Grayed or disabled items can be selected; choosing one does nothing and keeps the menu open,
 *    and a grayed or disabled popup item does not open its popup (choice).
 *  - WM_INITMENUPOPUP(popup, MAKELONG(position, 0)) before a popup opens; WM_MENUSELECT(command id or
 *    popup handle, MAKELONG(item flags | MF_HILITE | MF_MOUSESELECT after a click, the item's menu))
 *    when the selection changes, and WM_MENUSELECT(0, MAKELONG(0xFFFF, 0)) when the loop ends.
 *  - A chosen item: after the menus close, WM_COMMAND(id, 0) is posted to the window (queued ahead of
 *    the input, w16_queue_post), so the game's next unfiltered PeekMessage returns it; a full queue
 *    drops it (choice, as a posted message).
 *  - Popups (choice): white with a one-pixel black border and a two-pixel dark grey shadow right and
 *    below; item rows of the font height + 2, separators 8 rows with a black line in their fourth
 *    row; text MT_LEFT pixels in, the text after a tab left-aligned in a column MT_GAP pixels after
 *    the longest text; MT_RIGHT pixels on the right, where a popup item has its black triangle; a
 *    checked item has a tick in the left margin.  The selected item: COLOR_HIGHLIGHT (0,0,128) with
 *    white text; grayed text dark grey.  A popup from the bar opens below its item (its top border on
 *    the bar's last row); a cascade opens to the right of its parent (else to the left), level with
 *    its item; popups are kept on the screen.  The selected bar item is drawn highlighted
 *    (user_wnd.c).
 *  - A popup saves the screen under it (its rectangle and shadow) when it opens and puts it back
 *    when it closes, so the windows it covered get no WM_PAINT (platform fact (inferred): Windows
 *    3.1's popup menus save the bits under them, CS_SAVEBITS); the remaining popups are redrawn.
 *    Window output is clipped away from the open popups, so the saved bits stay valid while the
 *    loop runs (choice: the game draws nothing during it; Windows would discard bits that drawing
 *    or an invalidation under the popup made stale and send WM_PAINT instead).  An invalidation
 *    made while a popup is open keeps its own update region.  (P4-8: the game's list-box dialog
 *    loop, 1098:1BEE, drops every message that is not the dialog's, so an exposed map window's
 *    WM_PAINT after Civilopedia 601..606 was returned for ever.)
 */
#include <string.h>

#include "clock.h"
#include "host.h"
#include "prov.h"
#include "queue.h"
#include "vm.h"
#include "w16_api.h"
#include "w16_int.h"
#include "w16_obs.h"

#define WM_SYSKEYDOWN 0x0104u
#define WM_SYSKEYUP 0x0105u
#define WM_SYSCHAR 0x0106u
#define WM_KEYDOWN 0x0100u
#define WM_KEYUP 0x0101u
#define WM_CHAR 0x0102u
#define WM_COMMAND 0x0111u
#define WM_SYSCOMMAND 0x0112u
#define WM_INITMENU 0x0116u
#define WM_INITMENUPOPUP 0x0117u
#define WM_MENUSELECT 0x011Fu
#define WM_MOUSEMOVE 0x0200u
#define WM_LBUTTONDOWN 0x0201u
#define WM_LBUTTONUP 0x0202u
#define WM_LBUTTONDBLCLK 0x0203u
#define WM_RBUTTONDOWN 0x0204u
#define WM_RBUTTONDBLCLK 0x0206u

#define SC_VSCROLL 0xF070u
#define SC_HSCROLL 0xF080u
#define SC_MOUSEMENU 0xF090u
#define SC_KEYMENU 0xF100u

#define VK_RETURN 0x0Du
#define VK_MENU 0x12u
#define VK_ESCAPE 0x1Bu
#define VK_END 0x23u
#define VK_HOME 0x24u
#define VK_LEFT 0x25u
#define VK_UP 0x26u
#define VK_RIGHT 0x27u
#define VK_DOWN 0x28u
#define VK_F10 0x79u

#define MF_GRAYED 0x0001u
#define MF_DISABLED 0x0002u
#define MF_CHECKED 0x0008u
#define MF_POPUP 0x0010u
#define MF_HILITE 0x0080u
#define MF_BYPOSITION 0x0400u
#define MF_SEPARATOR 0x0800u
#define MF_SYSMENU 0x2000u
#define MF_MOUSESELECT 0x8000u
#define SC_CLOSE 0xF060u
#define HTSYSMENU 3u
#define VK_F4 0x73u
#define DBLCLK_MS 500u

#define RGB_BLACK 0x000000u
#define RGB_WHITE 0xFFFFFFu
#define RGB_DKGRAY 0x808080u
#define RGB_HILITE 0x800000u      /* COLOR_HIGHLIGHT (0,0,128) */

/* popup layout (choice, FIDELITY F76) */
#define MT_LEFT 16                /* left margin: the check mark */
#define MT_RIGHT 16               /* right margin: a popup item's triangle */
#define MT_GAP 16                 /* between the longest text and the column after a tab */
#define MT_SEP_H 8                /* separator rows */
#define MT_SHADOW 2

#define MT_LEVELS 4               /* the bar and three popups (the game nests one) */
#define MT_ITEMS 48

typedef struct MtLevel {
    uint16_t hmenu;
    int off;                      /* the bar: 1 when item 0 is the system-menu box (P4-5) */
    int sys;                      /* a popup: the system menu */
    int n;
    int sel;                      /* the selected item, -1: none */
    W16Rect frame;                /* a popup's rectangle with its border (screen), no shadow */
    W16Rect item[MT_ITEMS];       /* item rectangles (screen) */
    W16Rect saved;                /* the screen area saved under the popup (with its shadow) */
    uint8_t *save;                /* its pixels (host memory), NULL: none */
    uint32_t *psave;              /* MODERN-02a: its provenance words (prov.h), NULL: none or NONE */
} MtLevel;

typedef struct Mt {
    uint16_t hwnd;
    int depth;                    /* open popups: levels 1..depth; level 0 is the bar */
    MtLevel lv[MT_LEVELS];
    W16Rect bar;
    int mouse;                    /* a click happened: mouse moves select */
    int done;
    uint16_t cmd;                 /* the chosen command */
    int chosen;
    int chosen_sys;               /* from the system menu: WM_SYSCOMMAND (P4-5) */
    uint32_t cmd_lp;              /* its lParam: the point of a choice with the mouse */
    uint16_t sysmenu;             /* the system menu, 0: none */
    int sys_click;                /* the loop started with a click on the system-menu box at */
    uint32_t click_time;          /* this time */
} Mt;

static uint16_t g_armed;          /* VK_MENU or VK_F10 pressed alone (rule above), 0: none */
static int g_sys_loop;            /* a system modal loop runs (rule above) */
#if CIV_OBSERVER
static const struct Mt *g_obs_mt; /* the running loop for w16_menu_track_info, NULL: none */
#endif

void w16_menu_track_reset(void)
{
    g_armed = 0u;
    g_sys_loop = 0;
#if CIV_OBSERVER
    g_obs_mt = NULL;
#endif
}

uint16_t (*w16_native_menu_track_fn)(int by_mouse, int ch);   /* OPT-DISPLAY-NATIVE-MENU (host.h) */
void (*w16_native_menu_key_fn)(uint16_t message, uint16_t vk, uint32_t lParam);
static uint16_t g_native_hwnd;                 /* the window whose native menu loop runs, 0: none */

int w16_sys_loop_begin(void)
{
    if (g_sys_loop) {
        return 0;
    }
    g_sys_loop = 1;
    return 1;
}

void w16_sys_loop_end(void)
{
    g_sys_loop = 0;
}

int w16_sys_loop_active(void)
{
    return g_sys_loop;
}

/* ---- items ------------------------------------------------------------------------------------ */

static int item_flags(const MtLevel *L, int i)
{
    int f;
    if (L->off && i == 0) {
        return MF_POPUP;                      /* the system-menu box */
    }
    f = w16_menu_item_flags(L->hmenu, (uint16_t)(i - L->off), MF_BYPOSITION);
    return f < 0 ? MF_SEPARATOR : f;
}

static const char *item_text(const MtLevel *L, int i)
{
    const char *s;
    if (L->off && i == 0) {
        return "& ";                          /* its mnemonic is Space */
    }
    s = w16_menu_item_text(L->hmenu, (uint16_t)(i - L->off), MF_BYPOSITION);
    return s != NULL ? s : "";
}

/* the command id or popup handle of item i of level k */
static int32_t item_id(const struct Mt *t, int k, int i);

static int is_sep(const MtLevel *L, int i)
{
    return (item_flags(L, i) & MF_SEPARATOR) != 0;
}

static int is_enabled(const MtLevel *L, int i)
{
    return (item_flags(L, i) & (MF_GRAYED | MF_DISABLED)) == 0;
}

static int is_popup(const MtLevel *L, int i)
{
    return (item_flags(L, i) & MF_POPUP) != 0;
}

/* Windows-1252 upper case (AnsiUpper's mapping of the letters) */
static uint8_t upper(uint8_t c)
{
    if ((c >= 'a' && c <= 'z') || (c >= 0xE0u && c != 0xF7u && c != 0xFFu)) {
        return (uint8_t)(c - 0x20u);
    }
    return c;
}

/* the mnemonic of an item text (upper case), 0: none */
static uint8_t mnemonic(const char *raw)
{
    char disp[64];
    int mn;
    int n = w16_menu_display(raw, disp, (int)sizeof disp, &mn);
    return (uint8_t)(mn >= 0 && mn < n ? upper((uint8_t)disp[mn]) : 0u);
}

/* ---- geometry --------------------------------------------------------------------------------- */

static int item_height(const MtLevel *L, int i)
{
    return is_sep(L, i) ? MT_SEP_H : w16_font_height(w16_chrome_face()) + 2;
}

/* the popup's frame size for its items */
static void popup_size(const MtLevel *L, int *w, int *h)
{
    int face = w16_chrome_face();
    int32_t maxt = 0;
    int32_t maxa = 0;
    int i;
    *h = 2;
    for (i = 0; i < L->n; i++) {
        const char *raw = item_text(L, i);
        const char *tab = strchr(raw, '\t');
        char disp[64];
        int mn;
        int n;
        *h += item_height(L, i);
        if (is_sep(L, i)) {
            continue;
        }
        n = w16_menu_display(raw, disp, (int)sizeof disp, &mn);
        if (w16_font_width(face, (const uint8_t *)disp, n) > maxt) {
            maxt = w16_font_width(face, (const uint8_t *)disp, n);
        }
        if (tab != NULL && w16_font_width(face, (const uint8_t *)tab + 1, (int)strlen(tab + 1)) > maxa) {
            maxa = w16_font_width(face, (const uint8_t *)tab + 1, (int)strlen(tab + 1));
        }
    }
    *w = 2 + MT_LEFT + (int)maxt + (maxa > 0 ? MT_GAP + (int)maxa : 0) + MT_RIGHT;
}

/* the left edge of the column after a tab (relative to the frame) */
static int accel_column(const MtLevel *L)
{
    int face = w16_chrome_face();
    int32_t maxt = 0;
    int i;
    for (i = 0; i < L->n; i++) {
        char disp[64];
        int mn;
        int n;
        if (is_sep(L, i)) {
            continue;
        }
        n = w16_menu_display(item_text(L, i), disp, (int)sizeof disp, &mn);
        if (w16_font_width(face, (const uint8_t *)disp, n) > maxt) {
            maxt = w16_font_width(face, (const uint8_t *)disp, n);
        }
    }
    return 1 + MT_LEFT + (int)maxt + MT_GAP;
}

/* the decimal text of v at d, without a terminator (at most 11 characters); returns its length */
static int dec_text(char *d, int32_t v)
{
    char r[10];
    int n = 0;
    int len = 0;
    uint32_t u = v < 0 ? 0u - (uint32_t)v : (uint32_t)v;
    do {
        r[n++] = (char)('0' + (int)(u % 10u));
        u /= 10u;
    } while (u != 0u);
    if (v < 0) {
        d[len++] = '-';
    }
    while (n > 0) {
        d[len++] = r[--n];
    }
    return len;
}

static void place(MtLevel *L, int x, int y, int w, int h)
{
    int i;
    int16_t top;
    if (x + w + MT_SHADOW > W16_SCREEN_W) {
        x = W16_SCREEN_W - MT_SHADOW - w;
    }
    if (y + h + MT_SHADOW > W16_SCREEN_H) {
        y = W16_SCREEN_H - MT_SHADOW - h;
    }
    if (x < 0) {
        x = 0;
    }
    if (y < 0) {
        y = 0;
    }
    L->frame.l = (int16_t)x;
    L->frame.t = (int16_t)y;
    L->frame.r = (int16_t)(x + w);
    L->frame.b = (int16_t)(y + h);
    top = (int16_t)(y + 1);
    for (i = 0; i < L->n; i++) {
        L->item[i].l = (int16_t)(x + 1);
        L->item[i].r = (int16_t)(x + w - 1);
        L->item[i].t = top;
        top = (int16_t)(top + item_height(L, i));
        L->item[i].b = top;
    }
}

/* the three rectangles a popup covers: its frame and the two shadow strips */
static void popup_rects(const MtLevel *L, W16Rect r[3])
{
    r[0] = L->frame;
    r[1].l = L->frame.r;
    r[1].r = (int16_t)(L->frame.r + MT_SHADOW);
    r[1].t = (int16_t)(L->frame.t + MT_SHADOW);
    r[1].b = (int16_t)(L->frame.b + MT_SHADOW);
    r[2].l = (int16_t)(L->frame.l + MT_SHADOW);
    r[2].r = L->frame.r;
    r[2].t = L->frame.b;
    r[2].b = (int16_t)(L->frame.b + MT_SHADOW);
}

static void set_overlays(const Mt *t)
{
    W16Rect r[3 * MT_LEVELS];
    int k;
    for (k = 1; k <= t->depth; k++) {
        popup_rects(&t->lv[k], &r[3 * (k - 1)]);
    }
    w16_wnd_set_overlays(r, 3 * t->depth);
}

/* ---- drawing ---------------------------------------------------------------------------------- */

/* the screen less the popups above level k */
static W16Rgn *vis_of(const Mt *t, int k)
{
    W16Rgn *vis = (W16Rgn *)host_alloc(sizeof *vis);
    W16Rect screen = { 0, 0, W16_SCREEN_W, W16_SCREEN_H };
    int j;
    rgn_set(vis, &screen);
    for (j = k + 1; j <= t->depth; j++) {
        W16Rect r[3];
        int q;
        popup_rects(&t->lv[j], r);
        for (q = 0; q < 3; q++) {
            rgn_sub_rect(vis, &r[q]);
        }
    }
    return vis;
}

/* a check mark (choice): two strokes, 7 pixels wide, two pixels thick */
static void draw_tick(const W16Rgn *vis, int x, int y, uint32_t rgb)
{
    static const int8_t dy[7] = { 3, 4, 5, 4, 3, 2, 1 };
    int k;
    for (k = 0; k < 7; k++) {
        w16_nc_fill_rgb(vis, x + k, y + dy[k], x + k + 1, y + dy[k] + 2, rgb);
    }
}

/* a triangle pointing right, `rows` high, centred on (x, cy) */
static void draw_arrow(const W16Rgn *vis, int x, int cy, int rows, uint32_t rgb)
{
    int i;
    for (i = 0; i < rows; i++) {
        int half = i <= rows / 2 ? i : rows - 1 - i;
        w16_nc_fill_rgb(vis, x, cy - rows / 2 + i, x + half + 1, cy - rows / 2 + i + 1, rgb);
    }
}

static void draw_item(const Mt *t, int k, int i, const W16Rgn *vis)
{
    const MtLevel *L = &t->lv[k];
    const W16Rect *r = &L->item[i];
    int sel = L->sel == i;
    int flags = item_flags(L, i);
    uint32_t bg = sel ? (w16_skin() ? RGB_BLACK : RGB_HILITE) : RGB_WHITE;   /* System 7: inverted */
    uint32_t fg = (flags & MF_GRAYED) ? RGB_DKGRAY : sel ? RGB_WHITE : RGB_BLACK;
    const char *raw = item_text(L, i);
    const char *tab = strchr(raw, '\t');
    int32_t y;
    /* MODERN-02a (prov.h "Chrome elements"): the item's element, item origin; its text records GLYPH */
    w16_nc_element(flags & MF_SEPARATOR ? W16_CHROME_POPUP_SEPARATOR
                   : sel ? W16_CHROME_POPUP_ITEM_HILITE : W16_CHROME_POPUP_ITEM, r);
    if (flags & MF_SEPARATOR) {
        w16_nc_fill_rgb(vis, r->l, r->t, r->r, r->b, RGB_WHITE);
        w16_nc_fill_rgb(vis, r->l, r->t + 3, r->r, r->t + 4, w16_skin() ? RGB_DKGRAY : RGB_BLACK);
        w16_nc_element(W16_CHROME_NONE, NULL);
        return;
    }
    w16_nc_fill_rgb(vis, r->l, r->t, r->r, r->b, bg);
    y = r->t + 1;
    w16_nc_menu_text_rgb(vis, r, r->l + MT_LEFT, y, raw, fg);
    if (tab != NULL) {
        (void)w16_nc_text_rgb(vis, r, L->frame.l + accel_column(L), y, tab + 1, (int)strlen(tab + 1), fg);
    }
    if (flags & MF_CHECKED) {
        draw_tick(vis, r->l + (MT_LEFT - 7) / 2, r->t + (r->b - r->t - 7) / 2 - 1, fg);
    }
    if (flags & MF_POPUP) {
        draw_arrow(vis, r->r - MT_RIGHT + 4, (r->t + r->b) / 2, 7, sel ? RGB_WHITE : RGB_BLACK);
    }
    w16_nc_element(W16_CHROME_NONE, NULL);
}

static void draw_popup(const Mt *t, int k)
{
    const MtLevel *L = &t->lv[k];
    W16Rgn *vis = vis_of(t, k);
    W16Rect r[3];
    int i;
    popup_rects(L, r);
    /* MODERN-02a: the popup element (its frame, origin the frame's corner), each item its own, each
     * shadow strip POPUP_SHADOW with the strip's origin */
    w16_nc_element(W16_CHROME_POPUP, &L->frame);
    w16_nc_fill_rgb(vis, L->frame.l, L->frame.t, L->frame.r, L->frame.b, RGB_BLACK);
    for (i = 0; i < L->n; i++) {
        draw_item(t, k, i, vis);
    }
    if (w16_skin()) {
        /* System 7 (choice): a one-pixel black shadow; the strips' other pixels keep the screen below */
        w16_nc_element(W16_CHROME_POPUP_SHADOW, &r[1]);
        w16_nc_fill_rgb(vis, r[1].l, r[1].t, r[1].l + 1, r[1].b - 1, RGB_BLACK);
        w16_nc_element(W16_CHROME_POPUP_SHADOW, &r[2]);
        w16_nc_fill_rgb(vis, r[2].l, r[2].t, r[2].r + 1, r[2].t + 1, RGB_BLACK);
    } else {
        w16_nc_element(W16_CHROME_POPUP_SHADOW, &r[1]);
        w16_nc_fill_rgb(vis, r[1].l, r[1].t, r[1].r, r[1].b, RGB_DKGRAY);
        w16_nc_element(W16_CHROME_POPUP_SHADOW, &r[2]);
        w16_nc_fill_rgb(vis, r[2].l, r[2].t, r[2].r, r[2].b, RGB_DKGRAY);
    }
    w16_nc_element(W16_CHROME_NONE, NULL);
    host_free(vis);
}

static void redraw_item(const Mt *t, int k, int i)
{
    W16Rgn *vis;
    if (k == 0 || i < 0) {
        return;
    }
    vis = vis_of(t, k);
    draw_item(t, k, i, vis);
    host_free(vis);
}

/* ---- the loop's actions ------------------------------------------------------------------------- */

static int alive(Mt *t)
{
    if (!w16_wnd_is_window(t->hwnd)) {
        t->done = 1;
        return 0;
    }
    return 1;
}

static int32_t item_id(const Mt *t, int k, int i)
{
    const MtLevel *L = &t->lv[k];
    if (L->off && i == 0) {
        return t->sysmenu;
    }
    return w16_menu_item_id(L->hmenu, (uint16_t)(i - L->off));
}

static void menu_select(Mt *t, int k)
{
    const MtLevel *L = &t->lv[k];
    int i = L->sel;
    int sys = L->sys || (L->off && i == 0);
    uint16_t flags;
    int32_t id;
    if (i < 0 || !alive(t)) {
        return;
    }
    flags = (uint16_t)((item_flags(L, i) & ~MF_BYPOSITION) | MF_HILITE | (t->mouse ? MF_MOUSESELECT : 0u) |
                       (sys ? MF_SYSMENU : 0u));
    id = item_id(t, k, i);
    (void)w16_send(t->hwnd, WM_MENUSELECT, (uint16_t)(id < 0 ? 0 : id),
                   ((uint32_t)(sys ? t->sysmenu : L->hmenu) << 16) | flags);
}

/* the bar's selection drawn: the system-menu box or a menu-bar item (P4-5) */
static void bar_hilite(Mt *t, int i)
{
    int off = t->lv[0].off;
    if (off) {
        w16_wnd_sys_hilite(t->hwnd, i == 0);
    }
    w16_wnd_menu_hilite(t->hwnd, i >= off ? i - off : -1);
}

/* select item i (-1: none) of level k */
static void select_item(Mt *t, int k, int i)
{
    MtLevel *L = &t->lv[k];
    int old = L->sel;
    if (old == i) {
        return;
    }
    L->sel = i;
    if (k == 0) {
        bar_hilite(t, i);
    } else {
        redraw_item(t, k, old);
        redraw_item(t, k, i);
    }
#if CIV_OBSERVER
    {
        W16Rect none = { 0, 0, 0, 0 };
        W16_OBS_MENU(OBS_MENU_HILITE, t->hwnd, L->hmenu, (uint8_t)k, i,
                     (i >= 0 && i < MT_ITEMS) ? &L->item[i] : &none);
    }
#endif
    menu_select(t, k);
}

/* the screen under a popup about to be drawn (rule above) */
static void save_under(MtLevel *L)
{
    W16Rect b;
    const uint8_t *scr = w16_screen();
    int y;
    b.l = (int16_t)(L->frame.l < 0 ? 0 : L->frame.l);
    b.t = (int16_t)(L->frame.t < 0 ? 0 : L->frame.t);
    b.r = (int16_t)(L->frame.r + MT_SHADOW > W16_SCREEN_W ? W16_SCREEN_W : L->frame.r + MT_SHADOW);
    b.b = (int16_t)(L->frame.b + MT_SHADOW > W16_SCREEN_H ? W16_SCREEN_H : L->frame.b + MT_SHADOW);
    L->save = NULL;
    L->psave = NULL;
    if (b.r <= b.l || b.b <= b.t) {
        return;
    }
    L->saved = b;
    L->save = (uint8_t *)host_alloc((size_t)(b.r - b.l) * (size_t)(b.b - b.t));
    for (y = b.t; y < b.b; y++) {
        memcpy(L->save + (size_t)(y - b.t) * (size_t)(b.r - b.l),
               scr + (size_t)y * W16_SCREEN_W + (size_t)b.l, (size_t)(b.r - b.l));
    }
    /* MODERN-02a: the provenance words with the pixels, so the popup's MATERIAL does not stay behind */
    L->psave = w16_prov_on ? w16_prov_screen_save(&b) : NULL;
}

/* puts back the saved pixels inside r (the popup's rectangle or a shadow) */
static void restore_under(const MtLevel *L, const W16Rect *r)
{
    uint8_t *scr = w16_screen();
    W16Rect c;
    int y;
    c.l = r->l > L->saved.l ? r->l : L->saved.l;
    c.t = r->t > L->saved.t ? r->t : L->saved.t;
    c.r = r->r < L->saved.r ? r->r : L->saved.r;
    c.b = r->b < L->saved.b ? r->b : L->saved.b;
    if (c.r <= c.l || c.b <= c.t) {
        return;
    }
    for (y = c.t; y < c.b; y++) {
        memcpy(scr + (size_t)y * W16_SCREEN_W + (size_t)c.l,
               L->save + (size_t)(y - L->saved.t) * (size_t)(L->saved.r - L->saved.l) +
                   (size_t)(c.l - L->saved.l),
               (size_t)(c.r - c.l));
    }
    if (w16_prov_on) {
        w16_prov_screen_restore(L->psave, &L->saved, &c);   /* MODERN-02a */
    }
    w16_screen_dirty(&c);
#if CIV_OBSERVER
    {
        ObsDraw o;
        w16_obs_draw_init(&o, OBS_OP_MENU_PAINT, 0u, NULL, &c);
        o.rect = c;
        W16_OBS_DRAW(&o);
    }
#endif
}

static void close_deepest(Mt *t)
{
    W16Rect r[3];
    MtLevel *L;
    int q;
    int k;
    if (t->depth == 0) {
        return;
    }
    L = &t->lv[t->depth];
    popup_rects(L, r);
    t->depth--;
    set_overlays(t);
    for (q = 0; q < 3; q++) {
        if (L->save != NULL) {
            restore_under(L, &r[q]);
        } else {
            w16_wnd_expose(&r[q]);
        }
    }
    host_free(L->save);
    L->save = NULL;
    host_free(L->psave);
    L->psave = NULL;
    for (k = 1; k <= t->depth; k++) {
        draw_popup(t, k);
    }
#if CIV_OBSERVER
    {
        W16Rect u = L->frame;                 /* the popup with its shadow */
        u.r = (int16_t)(u.r + MT_SHADOW);
        u.b = (int16_t)(u.b + MT_SHADOW);
        W16_OBS_MENU(OBS_MENU_CLOSE, t->hwnd, L->hmenu, (uint8_t)(t->depth + 1), -1, &u);
    }
#endif
}

static void close_to(Mt *t, int depth)
{
    while (t->depth > depth) {
        close_deepest(t);
    }
}

static int first_item(const MtLevel *L, int from, int step)
{
    int k;
    int i = from;
    for (k = 0; k < L->n; k++) {
        i = (i + step + L->n) % L->n;
        if (!is_sep(L, i)) {
            return i;
        }
    }
    return -1;
}

/* open the popup of the selected item of the deepest level; `sel`: 1 first item, -1 last, 0 none */
static void open_popup(Mt *t, int sel)
{
    MtLevel *P = &t->lv[t->depth];
    MtLevel *L;
    int i = P->sel;
    int32_t hp;
    int w;
    int h;
    int x;
    int y;
    if (t->depth + 1 >= MT_LEVELS || i < 0 || !is_popup(P, i) || !is_enabled(P, i)) {
        return;
    }
    hp = item_id(t, t->depth, i);
    if (hp <= 0) {
        return;
    }
    if (t->depth == 0 && P->off && i == 0) {
        (void)w16_send(t->hwnd, WM_INITMENUPOPUP, (uint16_t)hp, 0x00010000u);   /* the system menu */
    } else {
        (void)w16_send(t->hwnd, WM_INITMENUPOPUP, (uint16_t)hp, (uint32_t)(uint16_t)(i - P->off));
    }
    if (!alive(t)) {
        return;
    }
    L = &t->lv[t->depth + 1];
    memset(L, 0, sizeof *L);
    L->hmenu = (uint16_t)hp;
    L->sys = (t->depth == 0 && P->off && i == 0) || P->sys;
    L->sel = -1;
    L->n = w16_menu_count(L->hmenu);
    if (L->n > MT_ITEMS) {
        L->n = MT_ITEMS;
    }
    if (L->n <= 0) {
        return;
    }
    popup_size(L, &w, &h);
    if (t->depth == 0 && P->off && i == 0) {
        x = P->item[0].l;                     /* below the system-menu box, or above an icon */
        y = P->item[0].b;
        if (y + h + MT_SHADOW > W16_SCREEN_H && P->item[0].t - h >= 0) {
            y = P->item[0].t - h;
        }
    } else if (t->depth == 0) {
        x = P->item[i].l;
        y = t->bar.b - 1;
    } else {
        x = P->frame.r;
        y = P->item[i].t - 1;
        if (x + w + MT_SHADOW > W16_SCREEN_W && P->frame.l - w >= 0) {
            x = P->frame.l - w;
        }
    }
    place(L, x, y, w, h);
    if (w16_trace_fn != NULL) {
        char text[MT_ITEMS * 7 + 1];          /* "id+" or "id-" per item, separators skipped */
        int at = 0;
        int k;
        for (k = 0; k < L->n && at + 8 < (int)sizeof text; k++) {
            int32_t id;
            int n;
            if (is_sep(L, k)) {
                continue;
            }
            id = is_popup(L, k) ? 0 : item_id(t, t->depth + 1, k);
            {
                char one[16];
                n = 0;
                if (at != 0) {
                    one[n++] = ' ';
                }
                n += dec_text(one + n, id);
                one[n++] = is_enabled(L, k) ? '+' : '-';
                if (at + n >= (int)sizeof text) {
                    break;
                }
                memcpy(text + at, one, (size_t)n);
                at += n;
            }
        }
        text[at < (int)sizeof text ? at : (int)sizeof text - 1] = '\0';
        W16_TRACE("popup", L->hmenu, t->hwnd, text);
    }
    save_under(L);
    t->depth++;
    set_overlays(t);
    draw_popup(t, t->depth);
    W16_OBS_MENU(OBS_MENU_OPEN, t->hwnd, L->hmenu, (uint8_t)t->depth, -1, &L->frame);
    if (sel != 0) {
        select_item(t, t->depth, first_item(L, sel > 0 ? -1 : 0, sel > 0 ? 1 : -1));
    }
}

static void bar_move(Mt *t, int step)
{
    int had = t->depth > 0;
    MtLevel *B = &t->lv[0];
    int i = B->sel < 0 ? 0 : (B->sel + step + B->n) % B->n;
    close_to(t, 0);
    select_item(t, 0, i);
    if (had && !t->done) {
        open_popup(t, 1);
    }
}

/* Return on the deepest selection, a mnemonic's only match, or a release (pt: the screen point of a
 * choice with the mouse, else 0) */
static void act(Mt *t, uint32_t pt)
{
    MtLevel *L = &t->lv[t->depth];
    int i = L->sel;
    if (i < 0) {
        return;
    }
    if (is_popup(L, i)) {
        open_popup(t, 1);
        return;
    }
    if (!is_enabled(L, i) || is_sep(L, i)) {
        return;
    }
    t->cmd = (uint16_t)item_id(t, t->depth, i);
    t->chosen = 1;
    t->chosen_sys = L->sys;
    t->cmd_lp = L->sys ? pt : 0u;
    t->done = 1;
}

static void mnemonic_key(Mt *t, uint8_t ch)
{
    MtLevel *L = &t->lv[t->depth];
    uint8_t c = upper(ch);
    int matches = 0;
    int next = -1;
    int k;
    int start = L->sel < 0 ? -1 : L->sel;
    for (k = 1; k <= L->n; k++) {
        int i = (start + k + L->n) % L->n;
        if (!is_sep(L, i) && mnemonic(item_text(L, i)) == c) {
            if (next < 0) {
                next = i;
            }
            matches++;
        }
    }
    if (next < 0) {
        w16_MessageBeep(0u);
        return;
    }
    if (t->depth == 0) {
        select_item(t, 0, next);
        if (is_popup(L, next)) {
            open_popup(t, 1);
        } else {
            act(t, 0u);
        }
        return;
    }
    select_item(t, t->depth, next);
    if (matches == 1) {
        act(t, 0u);
    }
}

/* a key down; returns 0 for a key that is not one of the menu's */
static int key(Mt *t, uint16_t vk)
{
    MtLevel *L = &t->lv[t->depth];
    switch (vk) {
    case VK_MENU:
    case VK_F10:
        t->done = 1;
        break;
    case VK_ESCAPE:
        if (t->depth == 0) {
            t->done = 1;
        } else {
            close_deepest(t);
            menu_select(t, t->depth);
        }
        break;
    case VK_LEFT:
        if (t->depth >= 2) {
            close_deepest(t);
            menu_select(t, t->depth);
        } else {
            bar_move(t, -1);
        }
        break;
    case VK_RIGHT:
        if (t->depth >= 1 && L->sel >= 0 && is_popup(L, L->sel) && is_enabled(L, L->sel)) {
            open_popup(t, 1);
        } else {
            bar_move(t, 1);
        }
        break;
    case VK_DOWN:
    case VK_UP:
        if (t->depth == 0) {
            open_popup(t, vk == VK_DOWN ? 1 : -1);
        } else {
            select_item(t, t->depth, first_item(L, L->sel < 0 ? (vk == VK_DOWN ? -1 : 0) : L->sel,
                                                vk == VK_DOWN ? 1 : -1));
        }
        break;
    case VK_HOME:
    case VK_END:
        if (t->depth > 0) {
            select_item(t, t->depth, first_item(L, vk == VK_HOME ? -1 : 0, vk == VK_HOME ? 1 : -1));
        }
        break;
    case VK_RETURN:
        act(t, 0u);                           /* the bar: its popup opens, or its command (F15) */
        break;
    default:
        return 0;
    }
    return 1;
}

/* where a screen point lies: level and item (-1: on no item); 0 outside the bar and the popups */
static int where(const Mt *t, int x, int y, int *k, int *item)
{
    int j;
    int i;
    for (j = t->depth; j >= 0; j--) {
        const MtLevel *L = &t->lv[j];
        const W16Rect *f = j == 0 ? &t->bar : &L->frame;
        const W16Rect *b = &L->item[0];
        if ((x < f->l || x >= f->r || y < f->t || y >= f->b) &&
            !(j == 0 && L->off && x >= b->l && x < b->r && y >= b->t && y < b->b)) {
            continue;
        }
        *k = j;
        *item = -1;
        for (i = 0; i < L->n; i++) {
            const W16Rect *r = &L->item[i];
            if (x >= r->l && x < r->r && y >= r->t && y < r->b) {
                *item = i;
                break;
            }
        }
        return 1;
    }
    return 0;
}

/* the pointer is over item i of level k (a move with the mouse tracking, or a press) */
static void point_at(Mt *t, int k, int i)
{
    if (k == 0) {
        if (i >= 0 && i != t->lv[0].sel) {
            close_to(t, 0);
            select_item(t, 0, i);
            open_popup(t, 0);
        } else if (i >= 0 && t->depth == 0) {
            open_popup(t, 0);
        }
        return;
    }
    if (i < 0 || is_sep(&t->lv[k], i)) {
        return;
    }
    if (!(t->depth == k + 1 && t->lv[k].sel == i)) {
        close_to(t, k);
    }
    select_item(t, k, i);
    if (!t->done && t->depth == k && is_popup(&t->lv[k], i)) {
        open_popup(t, 0);
    }
}

static void mouse(Mt *t, uint16_t message, int x, int y, uint32_t time)
{
    int k = 0;
    int i = -1;
    int in = where(t, x, y, &k, &i);
    if ((message == WM_LBUTTONDOWN || message == WM_LBUTTONDBLCLK) && in && k == 0 && i == 0 &&
        t->lv[0].off && t->sys_click && (int32_t)(time - t->click_time) <= (int32_t)DBLCLK_MS) {
        t->cmd = SC_CLOSE;                    /* a double click on the system-menu box (P4-5) */
        t->chosen = 1;
        t->chosen_sys = 1;
        t->cmd_lp = ((uint32_t)(uint16_t)y << 16) | (uint16_t)x;
        t->done = 1;
        return;
    }
    switch (message) {
    case WM_MOUSEMOVE:
        if (t->mouse && in) {
            point_at(t, k, i);
        }
        break;
    case WM_LBUTTONDOWN:
    case WM_LBUTTONDBLCLK:
        t->mouse = 1;
        if (!in || (k == 0 && i >= 0 && i == t->lv[0].sel && t->depth > 0)) {
            t->done = 1;
        } else {
            point_at(t, k, i);
        }
        break;
    case WM_LBUTTONUP:
        if (!in) {
            t->done = 1;
        } else if (k > 0 && i >= 0 && t->mouse) {
            point_at(t, k, i);
            if (!t->done && t->depth == k && !is_popup(&t->lv[k], i)) {
                act(t, ((uint32_t)(uint16_t)y << 16) | (uint16_t)x);
            }
        } else if (k == 0 && i >= 0 && t->mouse && t->depth == 0 && i == t->lv[0].sel &&
                   !is_popup(&t->lv[0], i)) {
            act(t, 0u);                       /* a command item of the bar (F15) */
        }
        break;
    case WM_RBUTTONDOWN:
    case WM_RBUTTONDBLCLK:
        if (!in) {
            t->done = 1;
        }
        break;
    default:
        break;
    }
}

/* ---- the loop ------------------------------------------------------------------------------------ */

static void track(uint16_t hwnd, int by_mouse, uint32_t lParam, int on_sys)
{
    Mt *t = (Mt *)host_alloc(sizeof *t);
    uint32_t mark;
    vptr_t msg;
    uint16_t hmenu = w16_GetMenu(hwnd);
    W16Rect box = { 0, 0, 0, 0 };
    int dlgframe = 0;
    int sys = w16_wnd_sys_box(hwnd, &box, &dlgframe);
    g_armed = 0u;
    if (!w16_sys_loop_begin()) {
        host_free(t);
        return;                               /* one loop at a time (rule above) */
    }
    memset(t, 0, sizeof *t);
    t->hwnd = hwnd;
    t->lv[0].hmenu = hmenu;
    t->lv[0].sel = -1;
    if (sys) {
        t->sysmenu = w16_menu_system(w16_wnd_style(hwnd), dlgframe);
        sys = t->sysmenu != 0u;
    }
    t->lv[0].off = sys;
    t->lv[0].item[0] = box;
    t->sys_click = by_mouse && on_sys;
    t->click_time = w16_clock_tick_count();
    (void)w16_send(hwnd, WM_INITMENU, (on_sys && sys) || hmenu == 0u ? t->sysmenu : hmenu, 0u);
    if (alive(t)) {
        t->lv[0].n = sys + (hmenu != 0u ? w16_wnd_menu_bar(hwnd, &t->bar, t->lv[0].item + sys,
                                                            MT_ITEMS - sys) : 0);
        if (t->lv[0].n <= 0) {
            t->done = 1;
        }
    }
#if CIV_OBSERVER
    g_obs_mt = t;
    W16_OBS_MENU(OBS_MENU_TRACK, hwnd, hmenu, 0u, 1, &t->bar);
#endif
    (void)w16_SetCapture(hwnd);
    if (!t->done) {
        if (by_mouse) {
            int k;
            int i;
            t->mouse = 1;
            if (where(t, (int16_t)(lParam & 0xFFFFu), (int16_t)(lParam >> 16), &k, &i) && k == 0 && i >= 0) {
                point_at(t, 0, i);
            } else {
                t->done = 1;
            }
        } else if ((lParam & 0xFFFFu) != 0u) {
            uint8_t c = upper((uint8_t)lParam);
            int i;
            for (i = 0; i < t->lv[0].n && mnemonic(item_text(&t->lv[0], i)) != c; i++) {
            }
            if (i == t->lv[0].n) {
                w16_MessageBeep(0u);
                t->done = 1;
            } else {
                mnemonic_key(t, (uint8_t)lParam);
            }
        } else {
            select_item(t, 0, t->lv[0].n > t->lv[0].off ? t->lv[0].off : 0);
        }
    }
    mark = w16_scratch_mark();
    msg = w16_scratch_alloc(18u);
    while (!t->done && msg != 0u) {
        uint16_t m;
        uint16_t wp;
        VM_API_STEP();
        if (!w16_PeekMessage(msg, 0u, 0u, 0u, W16_PM_REMOVE)) {
            if (alive(t) && w16_wnd_capture() != hwnd) {
                t->done = 1;                  /* the capture is lost (rule above) */
            }
            continue;
        }
        m = mem_rd16(fp_add(msg, 2u));
        wp = mem_rd16(fp_add(msg, 4u));
        if (m >= W16_WM_NCMOUSEMOVE && m <= W16_WM_NCMOUSELAST) {
            m = (uint16_t)(m + 0x160u);
        }
        if (m == W16_WM_QUIT) {
            w16_PostQuitMessage((int16_t)wp);
            t->done = 1;
        } else if (m >= W16_WM_MOUSEFIRST && m <= W16_WM_MOUSELAST) {
            mouse(t, m, (int16_t)mem_rd16(fp_add(msg, 14u)), (int16_t)mem_rd16(fp_add(msg, 16u)),
                  mem_rd32(fp_add(msg, 10u)));
        } else if (m == WM_KEYDOWN || m == WM_SYSKEYDOWN) {
            if (!key(t, (uint16_t)(wp & 0xFFu))) {
                (void)w16_TranslateMessage(msg);
            }
        } else if (m == WM_CHAR || m == WM_SYSCHAR) {
            if ((wp & 0xFFu) >= 0x20u) {
                mnemonic_key(t, (uint8_t)wp);
            }
        } else if (m < W16_WM_KEYFIRST || m > W16_WM_KEYLAST) {
            (void)w16_DispatchMessage(msg);
        }
        if (alive(t) && w16_wnd_capture() != hwnd) {
            t->done = 1;
        }
    }
    w16_scratch_release(mark);
    close_to(t, 0);
    if (w16_wnd_is_window(hwnd)) {
        w16_wnd_menu_hilite(hwnd, -1);
        w16_wnd_sys_hilite(hwnd, 0);
        (void)w16_send(hwnd, WM_MENUSELECT, 0u, 0x0000FFFFu);
    } else {
        w16_wnd_menu_hilite(0u, -1);
        w16_wnd_sys_hilite(0u, 0);
    }
    w16_ReleaseCapture();
    if (t->chosen && w16_wnd_is_window(hwnd)) {
        if (t->chosen_sys) {
            (void)w16_queue_post(hwnd, WM_SYSCOMMAND, t->cmd, t->cmd_lp);
        } else {
            W16_TRACE("menu", t->cmd, hwnd, NULL);
            (void)w16_queue_post(hwnd, WM_COMMAND, t->cmd, 0u);
        }
    }
    g_armed = 0u;
    w16_sys_loop_end();
#if CIV_OBSERVER
    g_obs_mt = NULL;
    W16_OBS_MENU(OBS_MENU_TRACK, hwnd, hmenu, 0u, 0, &t->bar);
#endif
    host_free(t);
}

/* ---- DefWindowProc ------------------------------------------------------------------------------- */

int32_t w16_menu_sys_key(uint16_t hwnd, uint16_t msg, uint16_t wParam, uint32_t lParam)
{
    uint32_t style = w16_wnd_style(hwnd);
    if ((style & 0x40000000u) != 0u) {                     /* WS_CHILD: to the parent */
        uint16_t parent = w16_GetParent(hwnd);
        return parent != 0u ? w16_send(parent, msg, wParam, lParam) : 0;
    }
    switch (msg) {
    case WM_SYSKEYDOWN:
        if ((wParam == VK_MENU && !(lParam & 0x40000000u)) || wParam == VK_F10) {
            g_armed = wParam;
        } else {
            g_armed = 0u;
            if (wParam == VK_F4 && (lParam & 0x20000000u)) {           /* Alt+F4 (P4-5) */
                (void)w16_queue_post(hwnd, WM_SYSCOMMAND, SC_CLOSE, 0u);
            }
        }
        break;
    case WM_SYSKEYUP:
        if (g_armed != 0u && wParam == g_armed) {
            g_armed = 0u;
            (void)w16_send(hwnd, WM_SYSCOMMAND, SC_KEYMENU, 0u);
        }
        g_armed = 0u;
        break;
    case WM_SYSCHAR:
        g_armed = 0u;
        if ((wParam & 0xFFu) >= 0x20u) {
            (void)w16_send(hwnd, WM_SYSCOMMAND, SC_KEYMENU, (uint32_t)(wParam & 0xFFu));
        }
        break;
    default:
        break;
    }
    return 0;
}

/* ---- OPT-DISPLAY-NATIVE-MENU (host.h, docs/native-menu-record.md) -----------------------------------------------
 * The native menu shows the window's bar: the back end's menu loop runs where this module's would, inside
 * DefWindowProc's WM_SYSCOMMAND, as one of w16's system loops: WM_INITMENU first, the window the capture, the
 * loop (w16_native_menu_track_fn; meanwhile the back end calls w16_native_menu_idle, which dispatches the
 * messages that are due as this module's loop does), then the capture released, WM_MENUSELECT(0, 0xFFFF) and
 * the chosen command posted as this module's loop posts it (WM_COMMAND, lParam 0), when the item is still in the
 * menu and neither grayed nor disabled. The popups' WM_INITMENUPOPUP and the selections' WM_MENUSELECT are not
 * sent: the game handles neither (nor WM_INITMENU). */
static void native_track(uint16_t hwnd, uint16_t hmenu, int by_mouse, uint32_t lParam)
{
    uint16_t cmd;
    if (w16_native_menu_track_fn == NULL || !w16_sys_loop_begin()) {
        return;
    }
    (void)w16_send(hwnd, WM_INITMENU, hmenu, 0u);
    if (!w16_wnd_is_window(hwnd)) {
        w16_sys_loop_end();
        return;
    }
    (void)w16_SetCapture(hwnd);
    g_native_hwnd = hwnd;
    W16_TRACE("menu", by_mouse, hwnd, "the native menu's loop (OPT-DISPLAY-NATIVE-MENU)");
    cmd = w16_native_menu_track_fn(by_mouse, by_mouse ? 0 : (int)(lParam & 0xFFu));
    g_native_hwnd = 0u;
    if (w16_wnd_capture() == hwnd) {
        w16_ReleaseCapture();
    }
    if (w16_wnd_is_window(hwnd)) {
        (void)w16_send(hwnd, WM_MENUSELECT, 0u, 0x0000FFFFu);
        if (cmd != 0u && w16_GetMenu(hwnd) == hmenu && w16_menu_command_state(hmenu, cmd) == 0) {
            W16_TRACE("menu", cmd, hwnd, NULL);
            (void)w16_queue_post(hwnd, WM_COMMAND, cmd, 0u);
        }
    }
    w16_sys_loop_end();
}

int w16_native_menu_idle(void)
{
    uint32_t mark;
    vptr_t msg;
    int keep = g_native_hwnd != 0u;
    int k;
    mark = w16_scratch_mark();
    msg = w16_scratch_alloc(18u);
    for (k = 0; keep && msg != 0u && k < 64; k++) {
        uint16_t m;
        VM_API_STEP();
        if (!w16_PeekMessage(msg, 0u, 0u, 0u, W16_PM_REMOVE)) {
            break;
        }
        m = mem_rd16(fp_add(msg, 2u));
        if (m == W16_WM_QUIT) {
            w16_PostQuitMessage((int16_t)mem_rd16(fp_add(msg, 4u)));
            keep = 0;
        } else if (m >= W16_WM_KEYFIRST && m <= W16_WM_KEYLAST) {
            /* a key queued before the loop began: the loop's, as this module's loop takes the queued keys (the presses
             * and releases; the loop makes the characters from them) */
            if (w16_native_menu_key_fn != NULL &&
                (m == WM_KEYDOWN || m == WM_KEYUP || m == WM_SYSKEYDOWN || m == WM_SYSKEYUP)) {
                w16_native_menu_key_fn(m, mem_rd16(fp_add(msg, 4u)), mem_rd32(fp_add(msg, 6u)));
            }
        } else if ((m >= W16_WM_MOUSEFIRST && m <= W16_WM_MOUSELAST) ||
                   (m >= W16_WM_NCMOUSEMOVE && m <= W16_WM_NCMOUSELAST)) {
            /* the menu's: the back end's loop has the host's mouse, so this is input queued before it began */
        } else {
            (void)w16_DispatchMessage(msg);
        }
        if (g_native_hwnd == 0u || !w16_wnd_is_window(g_native_hwnd) || w16_wnd_capture() != g_native_hwnd) {
            keep = 0;                         /* the window destroyed or the capture lost: the loop ends */
        }
    }
    w16_scratch_release(mark);
    return keep;
}

int32_t w16_menu_syscommand(uint16_t hwnd, uint16_t wParam, uint32_t lParam)
{
    uint16_t sc = (uint16_t)(wParam & 0xFFF0u);
    if (sc == SC_KEYMENU || sc == SC_MOUSEMENU) {
        W16Rect box;
        int dlgframe = 0;
        int sys = w16_wnd_sys_box(hwnd, &box, &dlgframe);
        uint16_t hmenu = w16_GetMenu(hwnd);
        if ((w16_wnd_style(hwnd) & 0x40000000u) == 0u && (hmenu != 0u || sys)) {
            int on_sys = sys && ((sc == SC_MOUSEMENU && (wParam & 0x000Fu) == HTSYSMENU) ||
                                 (sc == SC_KEYMENU && (lParam & 0xFFFFu) == 0x20u) || hmenu == 0u);
            if (hmenu != 0u && !on_sys && w16_native_menu_shown()) {
                native_track(hwnd, hmenu, sc == SC_MOUSEMENU, lParam);   /* OPT-DISPLAY-NATIVE-MENU */
            } else {
                track(hwnd, sc == SC_MOUSEMENU, lParam, on_sys);
            }
        }
    } else if (sc == SC_VSCROLL || sc == SC_HSCROLL) {
        w16_scroll_track(hwnd, sc == SC_VSCROLL, lParam);       /* P4-4, user_scrolltrack.c */
    } else {
        w16_syscmd(hwnd, wParam, lParam);                       /* P4-5, user_syscmd.c */
    }
    return 0;
}

#if CIV_OBSERVER
/* ---- the read-only accessor for the observer's query (w16_obs.c w16q_menu_state; draft A 5.2) */
int w16_menu_track_info(W16qMenu *out)
{
    const Mt *t = g_obs_mt;
    int k;
    memset(out, 0, sizeof *out);
    if (t == NULL) {
        return 0;
    }
    out->hwnd = t->hwnd;
    out->depth = (int16_t)t->depth;
    out->bar = t->bar;
    out->mouse = (uint8_t)(t->mouse != 0);    /* extension D6fS-b */
    for (k = 0; k <= t->depth && k < MT_LEVELS && k < W16Q_MENU_LEVELS; k++) {
        const MtLevel *L = &t->lv[k];
        out->lv[k].hmenu = L->hmenu;
        out->lv[k].sys = (uint8_t)(L->sys != 0);
        out->lv[k].n = (int16_t)L->n;
        out->lv[k].sel = (int16_t)L->sel;
        out->lv[k].frame = k == 0 ? t->bar : L->frame;
        if (L->sel >= 0 && L->sel < MT_ITEMS) {
            out->lv[k].sel_rect = L->item[L->sel];
        }
    }
    return 1;
}

/* extension D6f (w16q_menu_item's rectangle of an open popup's item): read only, as w16_menu_track_info */
int w16_menu_track_item(uint16_t hmenu, int pos, W16Rect *out)
{
    const Mt *t = g_obs_mt;
    int k;
    if (t == NULL || hmenu == 0u || pos < 0) {
        return 0;
    }
    for (k = 1; k <= t->depth && k < MT_LEVELS; k++) {
        const MtLevel *L = &t->lv[k];
        if (L->hmenu == hmenu) {
            if (pos >= L->n || pos >= MT_ITEMS) {
                return 0;
            }
            *out = L->item[pos];
            return 1;
        }
    }
    return 0;
}

/* extension D6fS-a (w16q_menu_saved): the pixels save_under kept for popup level `level`; read only */
int w16_menu_track_saved(int level, W16Rect *rect, const uint8_t **px)
{
    const Mt *t = g_obs_mt;
    const MtLevel *L;
    if (t == NULL || level < 1 || level > t->depth || level >= MT_LEVELS) {
        return 0;
    }
    L = &t->lv[level];
    if (L->save == NULL || L->saved.r <= L->saved.l || L->saved.b <= L->saved.t) {
        return 0;
    }
    *rect = L->saved;
    *px = L->save;
    return 1;
}
#endif
