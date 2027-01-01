/*
 * w16_int.h - internal interfaces between the modules of the Win16 emulation (portable C;
 * prompt 5.5, DESIGN.md 5).  Not seen by core or rt: they reach w16 only through the API glue
 * (core/gen/civ_api.c -> w16_api.h).
 *
 * Model A: USER and GDI draw into one 8-bit virtual screen of physical palette indices, 640x480
 * until civ64's game screen (FIDELITY F105) gives it the host's size when the game begins.
 * Rectangles are half-open [l, r) x [t, b) in 16-bit coordinates, as in Win16.
 */
#ifndef CIV_W16_INT_H
#define CIV_W16_INT_H

#include <stdint.h>

#include "vm.h"

/* ---- reset -------------------------------------------------------------------------------- */
/* Forget every GDI and USER object (a fresh VM after ne_load): stock objects, the system
 * palette (static colours from the loaded image), fonts, DCs, classes, windows. */
void w16_reset(void);
void w16_gdi_reset(void);
void w16_font_reset(void);
void w16_user_reset(void);

/* ---- rectangles and regions (rgn.c) ----------------------------------------------------- */
typedef struct W16Rect {
    int16_t l, t, r, b;
} W16Rect;

#define W16_RGN_MAX 256
typedef struct W16Rgn {
    int n;                       /* disjoint rectangles, none empty */
    W16Rect r[W16_RGN_MAX];
} W16Rgn;

int w16_rect_empty(const W16Rect *a);
int w16_rect_intersect(W16Rect *out, const W16Rect *a, const W16Rect *b); /* 1: not empty */
void w16_rect_read(vptr_t p, W16Rect *out);       /* a Win16 RECT in emulated memory */
void w16_rect_write(vptr_t p, const W16Rect *r);

void rgn_clear(W16Rgn *g);
void rgn_set(W16Rgn *g, const W16Rect *r);
void rgn_copy(W16Rgn *dst, const W16Rgn *src);
void rgn_and_rect(W16Rgn *g, const W16Rect *r);    /* intersect */
void rgn_and(W16Rgn *g, const W16Rgn *h);           /* intersect with a region */
void rgn_sub_rect(W16Rgn *g, const W16Rect *r);    /* subtract */
void rgn_or_rect(W16Rgn *g, const W16Rect *r);     /* union */
void rgn_offset(W16Rgn *g, int dx, int dy);
int rgn_empty(const W16Rgn *g);
void rgn_bounds(const W16Rgn *g, W16Rect *out);     /* (0,0,0,0) when empty */
int rgn_has_point(const W16Rgn *g, int x, int y);

/* ---- surfaces ------------------------------------------------------------------------------ */
/* MODERN-02a (docs/modern-provenance-design.md 3): a provenance store, the `top` and `below` planes
 * of one surface or emulated block (prov.h has the word and the rules).  A plane is created on its
 * first word other than NONE (all zero, every word NONE); NULL means every word is NONE.  `n` is
 * the words per plane once created. */
typedef struct W16ProvStore {
    uint32_t *top;
    uint32_t *below;
    uint32_t n;
} W16ProvStore;

/* One byte per pixel: a physical palette index, or 0/1 on a monochrome surface.  MODERN-02a:
 * `prov` is the surface's provenance store (w16_dc_target sets it for colour memory bitmaps and the
 * screen while w16_prov_on; NULL: the surface records nothing, as on a monochrome surface, the
 * observer's caller surfaces (w16q_draw_on) and every surface while the switch is off), `pstride`
 * the words between its rows (the same as `stride` for every store w16 has).  Design 3 names
 * the surface's planes `top` and `below`: they are prov->top and prov->below, read through the
 * store so that a plane created during a primitive is seen at once. */
typedef struct W16Surf {
    uint8_t *px;
    int32_t w, h, stride;
    int mono;
    W16ProvStore *prov;
    int32_t pstride;
} W16Surf;

/* The virtual screen: W16_SCREEN_W x W16_SCREEN_H pixels, rows W16_SCREEN_W bytes apart; 640x480
 * (the BASE size) after w16_reset, the game screen's size after the switch of F105 (user_wnd.c
 * w16_set_screen_size).  The buffer holds the largest size: 2726 = 166 + 2560 and 1600, the left
 * column beside WdwMapOpen's largest map window (0xA00 x 0x640, 1208:0C1A). */
#define W16_SCREEN_BASE_W 640
#define W16_SCREEN_BASE_H 480
#define W16_SCREEN_MAX_W 2726
#define W16_SCREEN_MAX_H 1600
extern int16_t w16_screen_w, w16_screen_h;
#define W16_SCREEN_W ((int)w16_screen_w)
#define W16_SCREEN_H ((int)w16_screen_h)
uint8_t *w16_screen(void);                          /* the virtual screen */
/* The buffer at a new size (gdi_pal.c; for w16_set_screen_size only): the rows of the current
 * picture move to the new stride (what lies outside the new size is lost), the rest is `fill`,
 * and the whole screen is dirty. */
void w16_screen_resize(int w, int h, uint8_t fill);
/* output reached the virtual screen inside r (screen coordinates): presentation work */
void w16_screen_dirty(const W16Rect *r);
/* Presents what changed since the last present (host_present), at most once per 1/60 s of
 * virtual time unless `force`; called by the queue at PeekMessage, by GetTickCount and by
 * SetCursor (prompt 5.5 "Presentation").  Never changes core-visible state. */
void w16_present(int force);

/* ---- GDI objects (gdi_obj.c) ------------------------------------------------------------- */
enum W16GdiKind { GO_NONE = 0, GO_PEN, GO_BRUSH, GO_FONT, GO_BITMAP, GO_PALETTE };

/* brush styles (Win16 LOGBRUSH lbStyle) */
#define W16_BS_SOLID 0u
#define W16_BS_NULL 1u
#define W16_BS_PATTERN 3u
/* pen styles */
#define W16_PS_SOLID 0
#define W16_PS_NULL 5

typedef struct W16Bitmap {
    int16_t w, h;
    uint8_t planes, bpp;        /* 1x1 (monochrome) or 1x8 */
    uint8_t *bits;              /* w*h bytes, top-down; 0/1 for monochrome */
    uint16_t dc;                /* the memory DC it is selected into (0: none) */
    int16_t dim_x, dim_y;       /* SetBitmapDimension (0.1 mm units, stored only) */
    /* MODERN-02a (design 3 "Memory bitmaps": ptop/pbelow): w*h words per plane, rows w words apart,
     * created on the first word other than NONE, freed by DeleteObject; never on a monochrome
     * bitmap (a colour -> mono blit records nothing) */
    W16ProvStore prov;
} W16Bitmap;

typedef struct W16Palette {
    uint16_t n;                 /* entries */
    uint8_t *e;                 /* 4 bytes per entry: red, green, blue, flags */
    uint8_t realized;           /* 1: mapped into the system palette (foreground) */
    uint8_t map[256];           /* logical index -> physical index while realized */
} W16Palette;

typedef struct W16Obj {
    uint8_t kind;               /* enum W16GdiKind */
    uint8_t stock;              /* 1: stock object (never deleted) */
    union {
        struct { int16_t style, width; uint32_t color; } pen;
        struct {
            uint16_t style;
            uint32_t color;             /* BS_SOLID */
            int mono;                   /* BS_PATTERN: the pattern bitmap was monochrome */
            uint8_t pat[64];            /* BS_PATTERN: 8x8 copy (indices, or 0/1) */
        } brush;
        struct { uint8_t lf[50]; int face; } font;  /* LOGFONT copy; matched face */
        W16Bitmap bmp;
        W16Palette pal;
    } u;
} W16Obj;

/* stock object indices (GetStockObject) */
#define W16_WHITE_BRUSH 0
#define W16_LTGRAY_BRUSH 1
#define W16_GRAY_BRUSH 2
#define W16_DKGRAY_BRUSH 3
#define W16_BLACK_BRUSH 4
#define W16_NULL_BRUSH 5
#define W16_WHITE_PEN 6
#define W16_BLACK_PEN 7
#define W16_NULL_PEN 8
#define W16_OEM_FIXED_FONT 10
#define W16_ANSI_FIXED_FONT 11
#define W16_ANSI_VAR_FONT 12
#define W16_SYSTEM_FONT 13
#define W16_DEVICE_DEFAULT_FONT 14
#define W16_DEFAULT_PALETTE 15
#define W16_SYSTEM_FIXED_FONT 16
#define W16_STOCK_COUNT 17
uint16_t w16_stock(int index);                      /* the stock handle */

W16Obj *w16_obj(uint16_t h);                        /* NULL: not a live GDI object */
W16Obj *w16_obj_kind(uint16_t h, int kind);         /* NULL: not a live object of that kind */
/* a new monochrome 1x1 bitmap object for a new memory DC (GDI's default selection) */
uint16_t w16_bitmap_new(int16_t w, int16_t h, uint8_t bpp);

/* ---- device contexts (gdi_dc.c) --------------------------------------------------------- */
enum W16DcKind { DCK_MEMORY = 1, DCK_WINDOW = 2, DCK_SCREEN = 3 };

typedef struct W16Dc {
    uint8_t used;
    uint8_t kind;               /* enum W16DcKind */
    uint8_t owndc;              /* window DC of a CS_OWNDC window (persistent) */
    uint8_t painting;           /* between BeginPaint and EndPaint: clip to `paint` */
    uint16_t hwnd;              /* window DC: the window (0: GetDC(NULL)) */
    uint16_t pen, brush, font, bitmap, palette;
    uint16_t default_bitmap;    /* memory DC: its own 1x1 monochrome bitmap */
    uint32_t text_color, bk_color;
    int16_t bk_mode;            /* TRANSPARENT 1, OPAQUE 2 */
    int16_t poly_mode;          /* ALTERNATE 1, WINDING 2 */
    uint16_t align;             /* TA_ flags */
    int16_t cur_x, cur_y;       /* current position (logical) */
    W16Rgn *paint;              /* update region (screen coordinates) while painting */
} W16Dc;

W16Dc *w16_dc(uint16_t hdc);                        /* NULL: not a live DC */
/* Window DCs: created by USER for CS_OWNDC windows (persistent) and by GetDC for the others
 * (a common DC with Win 3.1 defaults); released by ReleaseDC / window destruction. */
uint16_t w16_dc_new_window(uint16_t hwnd, int owndc);
void w16_dc_free(uint16_t hdc);
void w16_dc_defaults(W16Dc *dc);                    /* Win 3.1 default attributes */

/* A DC's drawing target: the surface, where logical (0,0) lies on it, and the clip region in
 * surface coordinates.  Window DCs draw on the virtual screen (origin = the client area's
 * screen position; clip = the client part of the visible region, and the update region while
 * painting). */
typedef struct W16Target {
    W16Surf s;
    int32_t ox, oy;
    W16Rgn clip;
    int screen;                 /* 1: the virtual screen */
    W16Dc *dc;
} W16Target;
int w16_dc_target(uint16_t hdc, W16Target *t);      /* 0, or -1 for an invalid DC */
void w16_target_done(const W16Target *t, const W16Rect *changed); /* marks screen output dirty */

/* The DC-free rasterisers (gdi_draw.c, gdi_font.c; extension M, ext-d1-draft-D.md 17 A-3b): they
 * draw on t's surface through its origin and clip and read neither t->dc nor any other state, so
 * the API functions (which prepare the target and resolve colours from the DC) and the observer's
 * w16q_draw_on (a caller surface, no DC) draw the same pixels.  Each returns 1 and the changed
 * surface box when it wrote a pixel, else 0. */
enum { W16_PAINT_NULL = 0, W16_PAINT_SOLID = 1, W16_PAINT_PATTERN = 2 };
typedef struct W16Paint {
    uint8_t style;              /* W16_PAINT_* */
    uint8_t v;                  /* SOLID: the value */
    uint8_t pat[64];            /* PATTERN: 8 x 8 values, repeating from the logical origin */
} W16Paint;
/* a brush resolved for a DC's colours and palette, on a monochrome (0/1) or colour surface */
void w16_paint_brush(W16Paint *p, const W16Dc *dc, const W16Obj *br, int mono);
int w16_rast_fill(const W16Target *t, const W16Paint *p, int32_t l, int32_t tp, int32_t r, int32_t b,
                  W16Rect *changed);
int w16_rast_frame(const W16Target *t, const W16Paint *p, const W16Rect *r, W16Rect *changed);
/* a line of value v and pen width `width` (a width x width square per pixel), end point omitted */
int w16_rast_line(const W16Target *t, int32_t x0, int32_t y0, int32_t x1, int32_t y1, uint8_t v,
                  int width, W16Rect *changed);
/* TextOut's drawing with the TA_ alignment `align` (TA_UPDATECP is the caller's) at the reference
 * point (x, y): the text's width, its drawn top-left in *ax, *ay; `opaque` paints bg behind */
int32_t w16_text_draw(W16Target *t, int fi, int32_t x, int32_t y, uint16_t align, const uint8_t *s,
                      int n, int opaque, uint8_t fg, uint8_t bg, int32_t *ax, int32_t *ay,
                      W16Rect *changed, int *set);
/* DrawText's layout and drawing in rc (logical) with format fmt (DT_CALCRECT: nothing drawn): the
 * line count, the widest line in *maxw */
int w16_text_box(W16Target *t, int fi, const uint8_t *text, int n, const W16Rect *rc, uint16_t fmt,
                 int opaque, uint8_t fg, uint8_t bg, int32_t *maxw, W16Rect *changed, int *set);

/* ---- colours and the palette manager (gdi_pal.c) ---------------------------------------- */
/* the desktop colour, an explicit RGB matched like any other: (192,192,192) (choice, FIDELITY F24),
 * black in civ64 (F107: civ64 sets w16_desktop_rgb before w16_reset; the harness with
 * `--desktop black`).  w16_reset does not change it. */
extern uint32_t w16_desktop_rgb;
#define W16_DESKTOP_RGB (w16_desktop_rgb)
const uint8_t *w16_system_rgb(void);                /* 256 x (r, g, b) */
/* physical index of a COLORREF on the DC (explicit RGB: nearest static colour; PALETTEINDEX:
 * through the DC's palette; PALETTERGB: nearest entry of the DC's palette) */
uint8_t w16_color_phys(const W16Dc *dc, uint32_t colorref);
/* 0/1 for a monochrome surface: 1 when the colour is light (see gdi_pal.c) */
uint8_t w16_color_mono(const W16Dc *dc, uint32_t colorref);
uint8_t w16_phys_mono(uint8_t phys);
uint32_t w16_phys_rgb(uint8_t phys);                /* COLORREF of a physical entry */
void w16_palette_reset(void);
void w16_palette_deleted(uint16_t hpal);            /* a palette object goes away */

/* ---- fonts (gdi_font.c) -------------------------------------------------------------------- */
/* the face a DC's selected font resolves to (index into the font engine) */
int w16_font_face_of(uint16_t hfont);
int w16_font_system_face(void);                     /* SYSTEM_FONT's face (vgasys.fon) */
/* the System 7 chrome's Chicago (w16_chicago.c, docs/system75-record.md): a face index of its own, never
 * enumerated or matched for the game; the system face when it does not parse */
#define W16_FONT_CHROME (-2)
extern const uint8_t w16_chicago_fnt[];
extern const uint32_t w16_chicago_fnt_size;
int w16_font_match(const uint8_t *lf50);            /* best face for a LOGFONT, or -1 */
/* draw `n` bytes of text at logical (x, y) with the DC's alignment flags already applied;
 * returns the advance width */
int32_t w16_font_text(W16Target *t, int face, int32_t x, int32_t y, const uint8_t *s, int n,
                      int opaque, uint8_t fg, uint8_t bg, W16Rect *changed);
int32_t w16_font_width(int face, const uint8_t *s, int n);
int16_t w16_font_height(int face);
int16_t w16_font_ascent(int face);
uint16_t w16_font_res_id(int face);                  /* the face's FONT resource id (tests) */
/* MODERN-02a: the face's provenance id, GLYPH's 6-bit face field (gdi_font.c "Provenance face ids"):
 * 0 the system font, 1.. the added files' faces in the order they were added, 63 the chrome's
 * Chicago; W16_PROV_FACE_NONE (0xFF) for a face past 62, whose glyphs record NONE */
int w16_font_prov_face(int face);
/* MODERN-03c: the glyph cell of character ch (as recorded: the drawn glyph's character) of the face whose provenance id
 * is pface: its width, the face's pixel height and ascent and FONT resource id; 1, or 0 when no face has that id */
int w16_font_prov_cell(uint32_t pface, uint8_t ch, int32_t *cw, int32_t *height, int32_t *ascent, uint16_t *res_id);
void w16_font_textmetric(int face, uint8_t out31[31]);
void w16_font_logfont(int face, uint8_t out50[50]);

/* ---- USER windows (user_wnd.c) ------------------------------------------------------------ */
/* client origin of the window in screen coordinates and the client part of its visible region
 * (screen coordinates); returns 0, or -1 when hwnd is not a window */
int w16_wnd_client_vis(uint16_t hwnd, int32_t *ox, int32_t *oy, W16Rgn *vis);
int w16_wnd_is_window(uint16_t hwnd);
/* send a message to a window procedure (synchronous); hwnd must be a window */
int32_t w16_send(uint16_t hwnd, uint16_t msg, uint16_t wParam, uint32_t lParam);
uint32_t w16_wnd_class_style(uint16_t hwnd);
uint16_t w16_wnd_class_brush(uint16_t hwnd);
/* the persistent DC of a CS_OWNDC window (0: none) */
uint16_t w16_wnd_own_dc(uint16_t hwnd);
/* a procedure call (window, DLGPROC-class or built-in procedure; pascal arguments pushed here) */
int32_t w16_call_proc(uint32_t proc, uint32_t ra, uint16_t hwnd, uint16_t msg, uint16_t wParam,
                      uint32_t lParam);
/* CreateWindow with an extended style and a host class name (the dialog manager) */
uint16_t w16_create_window(uint32_t exstyle, const char *cls_name, vptr_t lpszClassName,
                           vptr_t lpszWindowName, uint32_t dwStyle, int16_t x, int16_t y,
                           int16_t nWidth, int16_t nHeight, uint16_t hwndParent, uint16_t hmenu,
                           uint16_t hinst, vptr_t lpvParam);
/* AdjustWindowRect: the window rectangle of a client rectangle */
void w16_wnd_adjust_rect(W16Rect *r, uint32_t style, uint32_t exstyle, int menu);
uint32_t w16_wnd_get_long(uint16_t hwnd, int16_t nOffset);   /* GetWindowLong (not imported) */
uint16_t w16_wnd_first_child(uint16_t hwnd);        /* topmost child (0: none) */
uint16_t w16_wnd_next(uint16_t hwnd);               /* next sibling below (0: none) */
uint32_t w16_wnd_style(uint16_t hwnd);
uint16_t w16_wnd_focus(void);
uint16_t w16_wnd_active(void);
/* a count that grows whenever an update region is validated or dropped (BeginPaint, ValidateRect,
 * DispatchMessage's and UpdateWindow's validation, a minimized, destroyed or reset window):
 * queue.c's undispatched-WM_PAINT rule (P47b) */
uint32_t w16_wnd_validations(void);
int w16_wnd_visible(uint16_t hwnd);                 /* the window's own WS_VISIBLE */
int w16_wnd_class_is(uint16_t hwnd, const char *name);
void w16_wnd_client_origin(uint16_t hwnd, int32_t *x, int32_t *y);  /* screen coordinates */
void w16_wnd_client_size(uint16_t hwnd, int32_t *cx, int32_t *cy);
const char *w16_wnd_text(uint16_t hwnd);           /* the window text (never NULL) */
void w16_wnd_set_text(uint16_t hwnd, const char *s); /* replaces it (no message, no repaint) */
uint16_t w16_wnd_font(uint16_t hwnd);              /* the WM_SETFONT font (0: none) */
/* palette realization changed physical entries: WM_PALETTECHANGED to the top-level windows */
void w16_user_palette_changed(uint16_t hwnd);

/* ---- USER dialogs and menus (user_dlg.c, user_menu.c) ------------------------------------ */
int32_t w16_dialog_proc(uint16_t hwnd, uint16_t msg, uint16_t wParam, uint32_t lParam);
void w16_dlg_window_gone(uint16_t hwnd);
uint16_t w16_dlg_saved_focus(uint16_t dlg);   /* saved focus control, 0: none */
/* extension D5K2: the focus after EnableWindow(FALSE) disabled the focus window `lost` (already marked
   disabled): inside a visible, enabled dialog of the dialog manager its default push button, else its first
   usable WS_TABSTOP control, else the dialog; 0 (Windows 3.1: no focus) for any other window */
uint16_t w16_dlg_focus_successor(uint16_t lost);
/* extension FCE (docs/ext-FCE-record.md): WM_CHAR ch (lParam lparam) posted as input whose window is the dialog hdlg
   itself, when hdlg is a visible, enabled top-level dialog of the dialog manager without an IDCANCEL control:
   0 posted, -1 the input queue full (dropped), 1 refused (nothing posted); host_sync.c, for input.h's
   PI_CHAR_TO_DIALOG character that only the DOS profile's adapter makes */
int w16_dlg_post_char(uint16_t hdlg, uint16_t ch, uint32_t lparam);
void w16_dlg_reset(void);
void w16_user_misc_reset(void);           /* user_misc.c: icons and accelerator tables */
/* user_ctl.c: the standard controls (push buttons, single-line EDIT, SS_LEFT STATIC) */
int32_t w16_control_proc(uint16_t hwnd, uint16_t msg, uint16_t wParam, uint32_t lParam);
int w16_ctl_class_supported(const char *cls, uint32_t style);
void w16_ctl_window_gone(uint16_t hwnd);
/* user_listbox.c (P4-7): the LISTBOX procedure, its supported styles, its per-window state */
int32_t w16_listbox_proc(uint16_t hwnd, uint16_t msg, uint16_t wParam, uint32_t lParam);
int w16_listbox_style_supported(uint32_t style);
void w16_listbox_window_gone(uint16_t hwnd);
void w16_listbox_reset(void);
void w16_ctl_reset(void);
/* the class menu of a new top-level window (MENU resource named by menu_name) */
void w16_menu_attach(uint16_t hwnd, vptr_t menu_name, uint16_t *hmenu);
void w16_menu_reset(void);
void w16_menu_window_gone(uint16_t hmenu);          /* the window owning hmenu is destroyed */
/* the MF_GRAYED | MF_DISABLED bits of the item with command id in hmenu or its popups, -1: none */
int w16_menu_command_state(uint16_t hmenu, uint16_t id);
/* an item's text and flags (tests; flags selects MF_BYPOSITION), NULL / -1: no such item */
const char *w16_menu_item_text(uint16_t hmenu, uint16_t item, uint16_t flags);
int w16_menu_item_flags(uint16_t hmenu, uint16_t item, uint16_t flags);
/* user_wnd.c: USER handles for menus, and DrawMenuBar's frame redraw */
uint16_t w16_user_handle_new(void);
void w16_user_handle_free(uint16_t h);
void w16_wnd_nc_redraw(uint16_t hwnd);
/* user_menu.c: the item count of a menu (-1: no such menu) and the id at a position (the command id,
 * or a popup item's popup handle; -1: no such item) */
int w16_menu_count(uint16_t hmenu);
int32_t w16_menu_item_id(uint16_t hmenu, uint16_t pos);
/* the bar item that holds command id at any depth: *popup its popup (0: a command on the bar) and
 * *pos its position; 0 when the menu has no such command */
int w16_menu_command_popup(uint16_t hmenu, uint16_t id, uint16_t *popup, int *pos);
/* user_wnd.c: the capture window (0: none) */
uint16_t w16_wnd_capture(void);
/* a mouse tracking loop of hwnd ends without its release (F15): hwnd is no longer the capture, or
 * the loop found no message (`idle`) and the posted input's left button is up */
int w16_wnd_track_lost(uint16_t hwnd, int idle);
/* ---- MessageBox (user_msgbox.c, P4-6) and its window-manager services ------------------------ */
int32_t w16_msgbox_proc(uint16_t hwnd, uint16_t msg, uint16_t wParam, uint32_t lParam);
void w16_msgbox_reset(void);
/* a test seam: called first by MessageBox; a non-zero result is returned without a box (NULL: none) */
void w16_msgbox_set_hook(int16_t (*hook)(uint16_t hwndParent, vptr_t lpszText, vptr_t lpszTitle,
                                          uint16_t fuStyle));
/* registers the built-in class "#MsgBox" once (user_wnd.c) */
void w16_wnd_msgbox_class(void);
/* the top-level window of a window (itself when top-level; 0: no such window) */
uint16_t w16_wnd_top_level(uint16_t hwnd);
/* the system modal loops (menus, scroll bars, move/size, boxes; F15): one at a time; begin returns
 * 0 when one is already running (the new one does not start), end closes it (user_menutrack.c) */
int w16_sys_loop_begin(void);
void w16_sys_loop_end(void);
int w16_sys_loop_active(void);         /* 1 while one runs */

/* ---- menu tracking (user_menutrack.c, P4-3) and its window-manager services (user_wnd.c) ---- */
/* DefWindowProc's WM_SYSKEYDOWN / WM_SYSKEYUP / WM_SYSCHAR and WM_SYSCOMMAND */
int32_t w16_menu_sys_key(uint16_t hwnd, uint16_t msg, uint16_t wParam, uint32_t lParam);
int32_t w16_menu_syscommand(uint16_t hwnd, uint16_t wParam, uint32_t lParam);
void w16_menu_track_reset(void);
/* the menu bar of a shown top-level window and its item rectangles (screen); returns the item count
 * (0: no menu bar) */
int w16_wnd_menu_bar(uint16_t hwnd, W16Rect *bar, W16Rect *items, int max);
/* the highlighted menu-bar item of hwnd (-1: none; hwnd 0 clears it without drawing); the bar is
 * redrawn */
void w16_wnd_menu_hilite(uint16_t hwnd, int index);
/* the open popup menus' rectangles (screen): kept out of every visible region and of the desktop's
 * repainting; n = 0 removes them */
void w16_wnd_set_overlays(const W16Rect *r, int n);
/* invalidate (with erase) what the windows show of `area`, repaint their frames and the desktop */
void w16_wnd_expose(const W16Rect *area);

/* ---- scroll-bar tracking (user_scrolltrack.c, P4-4) and its window-manager services ------------ */
/* a standard scroll bar's parts (screen), orientation and range/position */
typedef struct W16ScrollParts {
    W16Rect a1, a2, track, thumb;
    int vert;
    int16_t min, max, pos;
} W16ScrollParts;
/* WM_SYSCOMMAND SC_VSCROLL (fnBar 1) / SC_HSCROLL (0) at the screen point lParam: the tracking loop */
void w16_scroll_track(uint16_t hwnd, int fnBar, uint32_t lParam);
/* the parts of a shown window's standard bar; 0: none */
int w16_wnd_scroll_bar(uint16_t hwnd, int fnBar, W16ScrollParts *out);
/* draw the bar with arrow `pressed` (1, 2; 0 none) sunken and the thumb `at` pixels into the track
 * (-1: at the position); hwnd 0 clears the state without drawing */
void w16_wnd_scroll_show(uint16_t hwnd, int fnBar, int pressed, int at);

/* ---- system commands (user_syscmd.c, P4-5) and their window-manager services ------------------ */
/* WM_SYSCOMMAND's default for the commands other than the menus' and the scroll bars' */
void w16_syscmd(uint16_t hwnd, uint16_t wParam, uint32_t lParam);
/* forgets the move or size outline (A-3a's state; w16_user_reset) */
void w16_syscmd_reset(void);
/* WM_NCLBUTTONDOWN on the minimize (which 1) or maximize (2) box at the screen point lParam */
void w16_syscmd_box(uint16_t hwnd, int which, uint32_t lParam);
/* the window rectangle (screen); 0: no such window */
int w16_wnd_window_rect(uint16_t hwnd, W16Rect *out);
/* WM_GETMINMAXINFO's tracking sizes; 0: the window is gone */
int w16_wnd_track_limits(uint16_t hwnd, int16_t *minx, int16_t *miny, int16_t *maxx, int16_t *maxy);
/* the minimize (1) or maximize (2) box of a shown window; 0: none */
int w16_wnd_box_rect(uint16_t hwnd, int which, W16Rect *out);
/* draw the box pressed or raised; hwnd 0 clears the state */
void w16_wnd_box_show(uint16_t hwnd, int which, int pressed);
/* the system-menu box of a shown top-level window with WS_SYSMENU (an icon: the icon) and whether
 * it has a dialog frame; 0: none */
int w16_wnd_sys_box(uint16_t hwnd, W16Rect *box, int *dlgframe);
/* draw the system-menu box highlighted (on) or not; hwnd 0 clears */
void w16_wnd_sys_hilite(uint16_t hwnd, int on);
/* the system menu rebuilt for a window of this style (user_menu.c) */
uint16_t w16_menu_system(uint32_t style, int dlgframe);
/* an icon's image (user_misc.c): COLORREF colours and AND-mask bits in 32-pixel rows; 0: none */
int w16_icon_decode(uint16_t hicon, uint32_t *rgb, uint8_t *mask, int *width, int *height);
/* the non-client drawing kit (P4-2) on the screen, clipped to vis (and clip): a filled rectangle,
 * system-font text (returns its width), a menu item's display text ('&' removed, cut at a tab; *mn
 * the underlined index or -1) and menu text with its mnemonic underlined */
void w16_nc_fill_rgb(const W16Rgn *vis, int l, int t, int r, int b, uint32_t rgb);
/* MODERN-02a (prov.h "Chrome elements"): the kit's fills from now on draw chrome element `element` whose
 * rectangle starts at r (screen); W16_CHROME_NONE (r may be NULL) ends it */
void w16_nc_element(uint32_t element, const W16Rect *r);
int32_t w16_nc_text_rgb(const W16Rgn *vis, const W16Rect *clip, int32_t x, int32_t y, const char *str,
                        int n, uint32_t rgb);
int w16_menu_display(const char *raw, char *out, int max, int *mn);
void w16_nc_menu_text_rgb(const W16Rgn *vis, const W16Rect *clip, int32_t x, int32_t y, const char *raw,
                          uint32_t rgb);

/* ---- scratch selector (DESIGN.md 3.7) ------------------------------------------------------ */
/* Allocates n bytes (rounded to 2) in the platform scratch selector as a stack; returns the
 * far pointer, or 0 when the 64 KB are exhausted.  w16_scratch_mark / w16_scratch_release
 * bracket nested callbacks. */
vptr_t w16_scratch_alloc(uint32_t n);
uint32_t w16_scratch_mark(void);
void w16_scratch_release(uint32_t mark);

/* ---- event trace (P4-8; DESIGN.md 9 "Event trace") ----------------------------------------- */
/* A back end may set w16_trace_fn (w16_util.c; NULL: no trace) to receive named events:
 *   "dialog": a dialog window created from a DIALOG template (a = the template's integer id, 0
 *             for a named template, whose name is `text`; b = the dialog window);
 *   "menu":   an item chosen in the menu loop, before its WM_COMMAND is posted (a = the command
 *             id, b = the window);
 *   "accel":  an accelerator matched by TranslateAccelerator, before its WM_COMMAND (a = the
 *             command id, b = the window);
 *   "popup":  a popup menu opened by the menu loop (a = the menu, b = the window, text = each
 *             item's id with + for enabled or - for grayed or disabled, 0 for a cascade);
 *   "palette": AnimatePalette (a = the first entry, b = the count);
 *   "realize": RealizePalette that changed the system palette (a = the entries changed, b = the
 *             DC's window).
 * The trace only observes: the callback must not call back into w16, core or the VM, so that a
 * traced run is the same run. */
extern void (*w16_trace_fn)(const char *kind, uint32_t a, uint32_t b, const char *text);
#define W16_TRACE(kind, a, b, text)                                                              \
    do {                                                                                         \
        if (w16_trace_fn != NULL) {                                                              \
            w16_trace_fn((kind), (uint32_t)(a), (uint32_t)(b), (text));                          \
        }                                                                                        \
    } while (0)

/* ---- test switch: a 16-colour desktop (P4-8) ----------------------------------------------------
 * 0 (the default, and always in civ64): GetDeviceCaps gives the recorded table of prompt 5.5
 * (gdi_dc.c).  1: GetDeviceCaps reports a 16-colour planar VGA desktop instead (gdi_dc.c), so that
 * the game's DetectDisplayCaps (1008:059A) sets g_is16ColorDisplay and ConvertArtworkFor16Color-
 * Display (10B8:0000, dialog 666) can be reached headless.  Set only by the harness
 * (`--display 16`, after w16_reset); nothing else in the emulation changes with it. */
extern int w16_caps_16_colours;

/* ---- civ64's window fits (FIDELITY F103, F104) --------------------------------------------------
 * 0 (the default; the harness and the tests): the map, World Map and Status windows take their
 * places from civ.prf, and the About box its size, as the original does.  1 (set by civ64 after
 * w16_reset; the harness with `--fit-layout 1`): a civ.prf layout that does not fit the 640x480
 * screen, or none, is replaced by the default layout when those windows are created (user_wnd.c
 * layout_admit), civ.prf is written with the windows' own rectangles (w16_layout_on_write), and
 * the About box's template is read 2 x 1 dialog units smaller (user_dlg.c, F104). */
extern int w16_fit_layout;
/* F103 at SavePreferences's _lwrite (1008:0D36) of the preferences (buf, n): under the switch, the
 * three window rectangles become those of the windows themselves (user_wnd.c), and
 * w16_layout_saved (when set) is told the screen size they were written on */
void w16_layout_on_write(vptr_t buf, uint16_t n);

/* ---- civ64's game screen (FIDELITY F105; DESIGN.md 12.4) ----------------------------------------
 * The screen is 640x480 through the title, intro, Birth and setup screens.  At the first creation
 * of a top-level window of class "CIV" (WdwMapOpen 1208:0B4E, which WinMain calls once at
 * 1008:020B after RunIntroAndTitleMenu) w16 asks host_game_screen (host.h) once per run and takes
 * the size it gives, clamped to the BASE and MAX sizes (w16_set_screen_size).  The host decides:
 * civ64 gives the client's size at the current scale, the harness only with `--game-screen`.
 * Under w16_fit_layout, a civ.prf layout written on another screen size follows the new screen
 * (user_wnd.c layout_follow): w16_layout_screen_w/h is that size (0: 640x480, or the layout's
 * extent when it reaches beyond, MODERN-28), which civ64 keeps in civ64.cfg through w16_layout_saved. */
void w16_set_screen_size(int w, int h);
/* FIDELITY F110 (the user's direction of 2026-10-11): from that window's creation on, the screen
 * follows the host window.  At the game's own PeekMessage calls without a message range (queue.c),
 * outside the system modal loops, w16 asks host_game_screen_follow and, for another size, sets it
 * and lets the top-level windows follow (user_wnd.c w16_screen_follow). */
void w16_screen_follow(void);
/* OPT-DISPLAY-NATIVE-MENU (host.h): the back end's request for the native menu applied (user_wnd.c), queue.c's
 * PeekMessage without a range calls it after w16_screen_follow; 1 while the bars are hidden; the menus' generation
 * (user_menu.c) */
void w16_native_menu_follow(void);
int w16_native_menu_shown(void);
/* OPT-DISPLAY-SYS75 (host.h): the back end's request for the System 7 skin applied (user_wnd.c), queue.c's
 * PeekMessage without a range calls it after w16_native_menu_follow; 1 while applied; the chrome's face (Chicago
 * under the skin, else the system font) for the menu loop's popups */
void w16_skin_follow(void);
/* OPT-DISPLAY-NATIVE-WINDOWS-08 (host.h): the back end's request for the map window's fill applied (user_wnd.c),
 * queue.c's PeekMessage without a range calls it after w16_skin_follow */
void w16_native_map_follow(void);
int w16_skin(void);
int w16_chrome_face(void);
uint32_t w16_menu_generation(void);
extern int16_t w16_layout_screen_w, w16_layout_screen_h;
extern void (*w16_layout_saved)(int w, int h);

/* ---- Win32 mode (host_sync.c, phase 5): host input and the host clock ----------------------- */
#define W16_TIMING_NONE 0      /* the harness and the tests: purely virtual, no host input */
#define W16_TIMING_HOST 1      /* --timing host (default of civ64) */
#define W16_TIMING_CLASSIC 2   /* --timing classic */
#define W16_SYNC_POLL 0        /* a poll: PeekMessage, GetKeyboardState, GetCursorPos */
#define W16_SYNC_WAIT 1        /* PeekMessage returning FALSE */
#define W16_SYNC_CLOCK 2       /* GetTickCount: a wait when it spins (W16_SPIN_STEPS) */
#define W16_SYNC_NO_INPUT 0x10 /* or'ed in: the clock only, host input stays pending (host_sync.c) */
#define W16_SPIN_STEPS 16u     /* statement markers between clock queries that make a spin (choice) */
extern int w16_host_timing;
void w16_host_start(int timing);   /* after w16_clock_reset; origin = the host clock now */
void w16_host_sync(int kind);      /* W16_SYNC_*: nothing under W16_TIMING_NONE */
uint32_t w16_host_dropped(void);   /* host input the full emulated queue could not take */
#if CIV_OBSERVER
/* The harness's 7.8 mode (extension D3; ext-d1-draft-A.md 10.1, 12.4): the syncs take input as in
 * Win32 mode (the ring through the filter stage, then posted) and skip the clock part: no host time,
 * no sleep, the virtual clock as in the harness. */
#define W16_TIMING_SCRIPT 3
/* Called at the start of the n-th input-taking sync of the run (n from 1; the counter is w16-private
 * and never core-visible), before that sync polls the ring: the 7.8 mode's `sync <n>` lines. */
extern void (*w16_host_input_sync_fn)(uint32_t n);
/* Each message host_sync.c posted into the emulated queue (the 7.8 mode's coreinput.log): the
 * message, wParam, lParam, the mouse point and a key down's translated character (0: none). */
extern void (*w16_host_post_fn)(uint16_t msg, uint16_t wparam, uint32_t lparam, int16_t x, int16_t y,
                                uint8_t ch);
uint32_t w16_host_input_syncs(void);   /* input-taking syncs since w16_host_start */
#endif

#endif /* CIV_W16_INT_H */
