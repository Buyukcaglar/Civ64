/*
 * w16_obs.h - the observer's side of the Win16 emulation (extension prompt 5.2 O1..O4, O7;
 * DESIGN.md 12.5; claude/port/docs/verify/ext-d1-draft-A.md sections 3, 5, 6, 7).  Portable C.
 *
 *  - The read-only query API w16q_* (draft A 5.1): the only w16 functions present/ may call.  A
 *    query never faults, never allocates, never writes emulated memory or w16 state and makes no
 *    core diagnostic (no acc_chk, note_write, host_log or vm_fault).  Readers give 0 for an
 *    address the emulation would fault on (selector 0, an unallocated, freed or code selector, an
 *    offset beyond the limit) and for g_randSeed (1420:4EE0..4EE3), and count it in the
 *    presentation diagnostics (W16qDiag), which go to presentation-diag.log only.  Pointers a query
 *    returns are valid until the next core statement.
 *  - The emission macros W16_OBS_* of the events (draft A 3.3) and W16_TICK() (7.1): w16 builds
 *    the event and the observer delivers it to present/ (observe.h) inside the guard.
 *  - The guard (draft A 6.1): every call from w16 into presentation runs between
 *    W16_OBS_GUARD_BEGIN and W16_OBS_GUARD_END.  Checked builds keep a sentinel of the core-visible
 *    state (vm_steps, vm_site, the registers, the clock, the input queue, the handle and selector
 *    allocations, the emulated writes) and fault "O4 sentinel: <field>" when presentation changed
 *    it, and W16_OBS_FORBID faults "O4: <what>" at the forbidden entry points while the guard is
 *    open.  A nested call (re-entry) faults in Checked builds and is dropped in Release.
 * Under CIV_OBSERVER 0 (build.cmd checked noobs) every macro here expands to nothing and
 * w16_obs.c compiles to nothing.
 */
#ifndef CIV_W16_OBS_H
#define CIV_W16_OBS_H

#include <stdint.h>

#include "observe.h"
#include "vm.h"
#include "w16_int.h"

#if CIV_OBSERVER

/* ---- the guard (draft A 6.1) ----------------------------------------------------------------- */
enum { W16_OBS_IN_EVENT = 1, W16_OBS_IN_PROBE = 2, W16_OBS_IN_TICK = 3, W16_OBS_IN_OTHER = 4 };
/* the ids of W16_OBS_IN_OTHER (extension D3): the core present (gdi_pal.c w16_present ->
 * present_core_frame), the cursor route (user_cursor.c -> present_cursor), a harness command
 * (profile, policy, hostsize; tests/headless/harness.c) and the input stages (host_sync.c ->
 * present_input_filter and present_input_release; the harness's 7.8 arrival) */
enum { W16_OBS_OTHER_PRESENT = 1, W16_OBS_OTHER_CURSOR = 2, W16_OBS_OTHER_COMMAND = 3,
       W16_OBS_OTHER_INPUT = 4 };
extern int w16_obs_depth;                 /* 1 while presentation runs (0 at obs_init, hh_run) */
/* 1: enter (the depth becomes 1); 0: a nested call, dropped (Release) or faulted (Checked).
 * `in` is W16_OBS_IN_* and `id` the event type or the probe id, named by the sentinel's fault. */
int w16_obs_begin(int in, uint32_t id);
void w16_obs_end(void);
#define W16_OBS_GUARD_BEGIN(in, id) w16_obs_begin((in), (uint32_t)(id))
#define W16_OBS_GUARD_END() w16_obs_end()
/* the test seam (RV1-14): the depth after a fault that unwound out of the guard */
void w16_obs_reset(void);
/* rgn.c: a region over W16_RGN_MAX rectangles inside the observer, counted instead of logged */
void w16_obs_rgn_overflow(void);
#if CIV_CHECKED
void w16_obs_forbidden(const char *what);
#define W16_OBS_FORBID(what)                                                                       \
    do {                                                                                           \
        if (w16_obs_depth != 0) {                                                                  \
            w16_obs_forbidden(what);                                                               \
        }                                                                                          \
    } while (0)
#define W16_OBS_FORBID_ALLOC(what)                                                                 \
    do {                                                                                           \
        W16_OBS_FORBID(what);                                                                      \
        vm_obs_allocs++;                                                                           \
    } while (0)
#else
#define W16_OBS_FORBID(what) ((void)0)
#define W16_OBS_FORBID_ALLOC(what) ((void)0)
#endif

/* ---- events (draft A 3.3) -------------------------------------------------------------------- */
/* Delivers e (t_us is stamped here: w16_clock_us(), the free accessor) inside the guard. */
void w16_obs_event(ObsEvent *e);
/* a window event: OBS_WND_SHOW, OBS_WND_HIDE, OBS_WND_DESTROY, OBS_WND_TEXT, OBS_WND_ENABLE
 * (u.ctl.state = enabled), OBS_WND_ACTIVATE and OBS_FOCUS (u.act.other = the previous window) */
void w16_obs_wnd(uint16_t type, uint16_t hwnd, uint16_t other);
void w16_obs_create(uint16_t type, uint16_t hwnd, uint32_t style, uint32_t exstyle, uint16_t parent,
                    uint16_t id, uint16_t tmpl, uint32_t tmpl_name);
void w16_obs_rect(uint16_t hwnd, const W16Rect *old_r, const W16Rect *new_r);
void w16_obs_zorder(uint16_t hwnd, uint16_t after);
void w16_obs_ctl(uint16_t type, uint16_t hwnd, uint16_t state);
void w16_obs_lb(uint16_t hwnd, uint16_t op, int16_t index);
void w16_obs_edit(uint16_t hwnd, uint16_t what);
void w16_obs_menu(uint16_t type, uint16_t hwnd, uint16_t hmenu, uint8_t level, int16_t item,
                  const W16Rect *r);
void w16_obs_damage(const W16Rect *r);
void w16_obs_bitmap(uint16_t op, uint16_t hbmp, uint16_t hdc, const W16Rect *r);
void w16_obs_pal(uint16_t type, uint16_t hpal, uint16_t start, uint16_t count, uint16_t hdc,
                 uint8_t moved, uint16_t hwnd);
void w16_obs_cursor(uint16_t hcur, uint16_t prev);
void w16_obs_sound(uint16_t type, uint32_t name_vptr, uint16_t flags);
void w16_obs_screen(int32_t w, int32_t h);
/* A drawing operation: o is filled with op, the DC, its target and its current state (colours,
 * modes, alignment, selected objects) and `changed` (NULL: nothing changed); the caller adds the
 * operation's own fields and passes it to W16_OBS_DRAW.  hdc 0 with t NULL: window management
 * drawing on the screen (non-client parts, the desktop, menus). */
void w16_obs_draw_init(ObsDraw *o, uint16_t op, uint16_t hdc, const W16Target *t,
                       const W16Rect *changed);
void w16_obs_draw(const ObsDraw *o);                      /* ObsEvent.hwnd: the DC's window */
void w16_obs_draw_wnd(const ObsDraw *o, uint16_t hwnd);   /* ObsEvent.hwnd: hwnd */
/* r = (l, t, rr, b), each clamped to the int16_t range */
void w16_obs_rect32(W16Rect *r, int32_t l, int32_t t, int32_t rr, int32_t b);

#define W16_OBS_WND(type, hwnd, other) w16_obs_wnd((uint16_t)(type), (hwnd), (other))
#define W16_OBS_CREATE(type, hwnd, style, exstyle, parent, id, tmpl, tmpl_name)                    \
    w16_obs_create((uint16_t)(type), (hwnd), (style), (exstyle), (parent), (id), (tmpl), (tmpl_name))
#define W16_OBS_RECT(hwnd, old_r, new_r) w16_obs_rect((hwnd), (old_r), (new_r))
#define W16_OBS_ZORDER(hwnd, after) w16_obs_zorder((hwnd), (after))
#define W16_OBS_CTL(type, hwnd, state) w16_obs_ctl((uint16_t)(type), (hwnd), (uint16_t)(state))
#define W16_OBS_LB(hwnd, op, index) w16_obs_lb((hwnd), (uint16_t)(op), (int16_t)(index))
#define W16_OBS_EDIT(hwnd, what) w16_obs_edit((hwnd), (uint16_t)(what))
#define W16_OBS_MENU(type, hwnd, hmenu, level, item, r)                                            \
    w16_obs_menu((uint16_t)(type), (hwnd), (hmenu), (uint8_t)(level), (int16_t)(item), (r))
#define W16_OBS_DAMAGE(r) w16_obs_damage(r)
#define W16_OBS_BITMAP(op, hbmp, hdc, r) w16_obs_bitmap((uint16_t)(op), (hbmp), (hdc), (r))
#define W16_OBS_PAL(type, hpal, start, count, hdc, moved, hwnd)                                     \
    w16_obs_pal((uint16_t)(type), (hpal), (uint16_t)(start), (uint16_t)(count), (hdc),               \
                (uint8_t)(moved), (hwnd))
#define W16_OBS_CURSOR(hcur, prev) w16_obs_cursor((hcur), (prev))
#define W16_OBS_SOUND(type, name, flags) w16_obs_sound((uint16_t)(type), (name), (flags))
#define W16_OBS_SCREEN(w, h) w16_obs_screen((int32_t)(w), (int32_t)(h))
#define W16_OBS_DRAW(o) w16_obs_draw(o)
#define W16_OBS_DRAW_WND(o, hwnd) w16_obs_draw_wnd((o), (hwnd))

/* ---- the presentation tick (draft A 7.1) ------------------------------------------------------ */
/* Right after w16_present(0) at the four pumps and clock queries (queue.c w16_PeekMessage, clock.c
 * w16_GetTickCount, dos.c INT 21h AH=2Ch, user_cursor.c w16_SetCursor): calls obs_tick inside the
 * guard (the presentation's present_tick from D3b on). */
void w16_obs_tick(void);
#define W16_TICK() w16_obs_tick()

/* ---- the read-only query API (draft A 5.1) ---------------------------------------------------- */
/* The observer's start (obs_init, draft A 4.1 steps 3..5): the guard depth 0, the diagnostics
 * cleared and the probe table installed (vm_probe_install) with this module's hook, which builds
 * the ObsProbe and calls obs_probe.  It changes observer state only.  0, or -1 when the table is
 * refused (vm.h) or when called inside the observer (a listener, probe handler or tick: the table
 * never changes during a run, 4.1; a Checked fault "O4: w16q_obs_start"). */
int w16q_obs_start(const uint32_t *addr, const uint8_t *phases, uint32_t n);

uint64_t w16q_now_us(void);              /* w16_clock_us(): the virtual time, free */
uint64_t w16q_host_slept_us(void);       /* MODERN-18: host time the core slept off in its waits (host_sync.c) */
/* 1 inside the guard (a listener, probe handler, tick or a guarded host command such as the harness's
 * script commands), 0 outside: a presentation setter the host calls both ways enters the guard only
 * at 0 (a second W16_OBS_GUARD_BEGIN is the O4 re-entry fault) */
int w16q_obs_inside(void);
uint8_t w16q_rd8(vptr_t p, int *ok);     /* the value, or 0 with *ok = 0 (ok may be NULL) */
uint16_t w16q_rd16(vptr_t p, int *ok);
uint32_t w16q_rd32(vptr_t p, int *ok);
/* up to n bytes from p; follows the tiles of one huge block (VM_AHINCR) and stops at the end of
 * the readable range; returns the bytes copied */
uint32_t w16q_read(vptr_t p, void *dst, uint32_t n);
/* MODERN-40: the n bytes at p (n >= 1) in place when they lie in one readable selector and none meets
 * g_randSeed, so that w16q_rd8/rd16/rd32 of any part of them reads those bytes without a note; else NULL, and
 * nothing is noted (the caller reads part by part as before) */
const uint8_t *w16q_span(vptr_t p, uint32_t n);
/* a NUL-terminated copy of at most max - 1 bytes (max >= 1); returns its length */
uint32_t w16q_strn(vptr_t p, char *dst, uint32_t max);
/* a probe's arguments: the first argument word's SS:offset, the i-th argument word (16 bits),
 * the i-th and (i+1)-th words as a 32-bit value (low word first) and as a far pointer */
uint32_t w16q_arg_base(const ObsProbe *c);
int16_t w16q_arg16(const ObsProbe *c, unsigned i);
uint32_t w16q_arg32(const ObsProbe *c, unsigned i);
vptr_t w16q_argptr(const ObsProbe *c, unsigned i);
/* the register values at an exit probe (where the translator writes them, DESIGN.md 3.4) */
uint16_t w16q_ret_ax(void);
uint32_t w16q_ret_dxax(void);
/* a global block by handle, without GlobalLock (the lock count is core-visible): 1, or 0 */
int w16q_block(uint16_t hglobal, vptr_t *base, uint32_t *size);

/* windows */
typedef struct W16qWnd {
    uint16_t hwnd;
    char cls[40];                         /* the class name */
    uint32_t style, exstyle;
    uint16_t id, parent, owner, menu;     /* parent: the desktop for a top-level window */
    W16Rect wr, cr;                       /* window and client rectangles, screen coordinates */
    uint8_t visible;                      /* the window's own WS_VISIBLE */
    uint8_t shown;                        /* it and its ancestors are visible */
    uint8_t enabled;
    char text[128];                       /* the first 127 bytes of the window text */
    uint32_t serial;                      /* OPT-DISPLAY-NATIVE-WINDOWS-01: w16's creation number of the window in the
                                             run (1, 2, ...); with the handle its identity: a freed handle given to a
                                             new window comes with a new serial */
    W16Rect body;                         /* OPT-DISPLAY-NATIVE-WINDOWS-03: the window rectangle less its frame and
                                             caption (the menu bar w16 draws, the client, the scroll bars); an icon:
                                             its rectangle (screen coordinates) */
    W16Rect inner;                        /* OPT-DISPLAY-NATIVE-WINDOWS-05: the window rectangle less its frame (the
                                             sizing borders lie between wr and inner) */
    W16Rect cap, sys, min, max;           /* the caption rows and its system-menu, minimize and maximize boxes; empty
                                             when absent (DefWindowProc's hit test: HTCAPTION, HTSYSMENU, HTREDUCE,
                                             HTZOOM) */
    uint8_t frameless;                    /* NW-09d (MODERN-18): the back end draws its frame and caption; w16 draws
                                             only its body there, and the screen under its frame and caption shows the
                                             windows below (w16_native_frameless) */
} W16qWnd;
typedef W16Rgn W16qRgn;                   /* the layout of W16Rgn (at most W16_RGN_MAX rectangles) */
int w16q_wnd(uint16_t h, W16qWnd *out);   /* 1, or 0 for no such window */
uint16_t w16q_wnd_first(uint16_t parent); /* the topmost child (z-order), 0: none */
uint16_t w16q_wnd_next(uint16_t h);       /* the next sibling below, 0: none */
uint16_t w16q_active(void);
uint16_t w16q_focus(void);
uint16_t w16q_capture(void);
uint16_t w16q_desktop(void);
/* the window's visible region (its window rectangle less what covers it), screen coordinates;
 * 0, or -1 for an invalid handle.  A window being destroyed (from WM_DESTROY to its record's
 * release: OBS_WND_DESTROY) has an empty region. */
int w16q_wnd_vis(uint16_t h, W16qRgn *out);
/* the client part of the visible region and the client's screen origin (w16_wnd_client_vis);
 * empty for a window being destroyed, as w16q_wnd_vis */
int w16q_wnd_client_vis(uint16_t h, int32_t *cx, int32_t *cy, W16qRgn *out);

/* controls */
typedef struct W16qBtn {
    uint32_t style;
    uint8_t pressed, focus, captured;
} W16qBtn;
typedef struct W16qEdit {
    uint16_t anchor, caret;               /* the selection's fixed and moving ends */
    uint16_t limit;
    uint8_t focus, modified, border;
    uint16_t len;
    char text[256];                       /* the control's text (at most 255 bytes) */
} W16qEdit;
int w16q_btn(uint16_t h, W16qBtn *out);   /* 1 for a BUTTON, else 0 */
int w16q_edit(uint16_t h, W16qEdit *out); /* 1 for an EDIT, else 0 */
/* Read-only client point at a raw byte boundary, using the core EDIT metrics. */
int w16q_edit_point(uint16_t h, uint16_t index, int16_t *x, int16_t *y);
int w16q_lb_count(uint16_t h);            /* the item count of a LISTBOX, -1: not one */
/* the item's text, at most max - 1 bytes and NUL-terminated (max >= 1); its length, -1: none */
int w16q_lb_item(uint16_t h, int i, char *buf, int max);
int w16q_lb_sel(uint16_t h);              /* the selected item, -1: none or not a LISTBOX */
int w16q_lb_top(uint16_t h);              /* the first visible item, -1: not a LISTBOX */
int w16q_lb_item_h(uint16_t h);           /* a row's height (its font's), 0: not a LISTBOX */
/* MODERN-30: a window's extra word at byte offset off >= 0 (GetWindowWord's, read only): 1, or 0 (*out 0) for no such
 * window or a negative offset; the pointer's screen position as the input queue last took it */
int w16q_wnd_word(uint16_t h, int16_t off, uint16_t *out);
void w16q_cursor_pos(int32_t *x, int32_t *y);

/* ---- extension D5b: the message box (draft A 5.2, A-B3; DESIGN 12.10) ----
 * An open `#MsgBox` (user_msgbox.c): its laid-out lines, the text origin, the icon, each button's id,
 * window and label, and the default button's index.  The query answers from the box's OBS_WND_SHOW
 * (w16_ShowWindow, user_msgbox.c 497) until its destruction: at the box's OBS_WND_CREATE (before g_mb is
 * set and the buttons exist), between that and the show (the window not yet visible) and at its
 * OBS_WND_DESTROY (g_mb already restored, 528) it returns 0.  Caller storage, about 3.9 KB. */
#define W16Q_MB_LINES 24                  /* MB_LINES (user_msgbox.c 88) */
#define W16Q_MB_LINE_LEN 160              /* MB_LINE_LEN (89) */
typedef struct W16qMsgBox {
    uint16_t hwnd;
    int16_t nlines;
    char line[W16Q_MB_LINES][W16Q_MB_LINE_LEN];
    int16_t text_x, text_y;               /* client coordinates of the first line */
    int16_t icon;                         /* fuStyle & 0xF0, 0: none */
    int16_t nbtn, def;                    /* 1..3 buttons; the default button's index */
    struct {
        int16_t id;                       /* IDOK 1 .. IDNO 7 */
        uint16_t hwnd;
        char label[8];                    /* g_label[id] (113) */
    } btn[3];
} W16qMsgBox;
int w16q_msgbox(uint16_t h, W16qMsgBox *out);  /* 1 for an open, shown #MsgBox, else 0 */
/* ---- end of extension D5b ---- */

/* ---- extension D6f: the menus (draft A 5.1, 5.2; DESIGN 12.10) ----
 * A menu item by position: its MF_ flags (MF_GRAYED 1, MF_DISABLED 2, MF_CHECKED 8, MF_POPUP 10h,
 * MF_SEPARATOR 800h), its command id or, for a popup item, its popup's handle, the raw text (with '&' and
 * the part after a tab), the display text ('&' removed, cut at the tab: what w16 draws) and the index of the
 * underlined letter in it (-1: none).  has_rect is 1 with the item's screen rectangle when hmenu is the menu
 * bar of a shown top-level window (the bar's title rectangle, w16_wnd_menu_bar) or, D6f's addition, a popup
 * open in the running menu loop (the item's row in it, user_menutrack.c).  0 for no such menu or position. */
#define W16Q_MENU_TEXT 64                 /* user_menu.c MAX_TEXT */
typedef struct W16qMenuItem {
    uint16_t flags;
    uint16_t id;
    char raw[W16Q_MENU_TEXT];
    char text[W16Q_MENU_TEXT];
    int16_t mnemonic;
    uint8_t has_rect;
    W16Rect rect;
} W16qMenuItem;
int w16q_menu_item(uint16_t hmenu, int pos, W16qMenuItem *out);
/* the menu bar of a shown top-level window: *hmenu its menu, *bar its rectangle and items[0..max) its
 * titles' rectangles (screen, as w16 draws them); the item count, 0 when the window shows no menu bar */
int w16q_menu_bar(uint16_t hwnd, uint16_t *hmenu, W16Rect *bar, W16Rect *items, int max);
/* ---- end of extension D6f ---- */

/* menu tracking (user_menutrack.c) */
#define W16Q_MENU_LEVELS 8
typedef struct W16qMenu {
    uint16_t hwnd;                        /* the window whose menu is tracked */
    int16_t depth;                        /* open popup levels (0: only the bar) */
    W16Rect bar;                          /* the menu bar (screen) */
    struct {
        uint16_t hmenu;
        uint8_t sys;                      /* the system menu */
        int16_t n;                        /* items */
        int16_t sel;                      /* the highlighted item, -1: none */
        W16Rect frame;                    /* the popup's rectangle (level 0: the bar) */
        W16Rect sel_rect;                 /* the highlighted item's rectangle (empty: none) */
    } lv[W16Q_MENU_LEVELS];
    uint8_t mouse;                        /* extension D6fS-b: the loop follows the mouse (a press or a click opened or
                                             reached it: user_menutrack.c's mouse mode), 0 the keyboard mode */
} W16qMenu;
int w16q_menu_state(W16qMenu *out);       /* 1 while the menu loop runs, else 0 */

/* ---- extension D6fS-a (docs/ext-D6fS-a-record.md): the Windows windows the DOS graphics hide (read only) ----------
 * w16q_wnd_vis_skip / w16q_wnd_client_vis_skip: the visible region of the window (w16q_wnd_vis) or of its client
 * (w16q_wnd_client_vis) computed as if the open popup menus (their overlays) and the top-level windows named in
 * skip[0..nskip) (with their descendants) were not on the screen: what the window would show where the DOS graphics
 * replace those windows by their own boxes.  0, or -1 for an invalid handle (the region cleared); a window being
 * destroyed has an empty region.
 * w16q_upd_pending: 1 when a shown window whose window rectangle meets r (screen) has a non-empty update region (its
 * WM_PAINT is still to come: the virtual screen there may still show what covered it), else 0.
 * w16q_menu_saved: the screen pixels the running menu loop saved under popup level `level` (1..) when it opened (the
 * popup's rectangle with its shadow, clipped to the screen): 1 with the rectangle and the pixels (rows of its width,
 * valid until the next core statement), 0 when no such popup is open or nothing was saved. */
int w16q_wnd_vis_skip(uint16_t h, const uint16_t *skip, int nskip, W16qRgn *out);
int w16q_wnd_client_vis_skip(uint16_t h, const uint16_t *skip, int nskip, int32_t *cx, int32_t *cy, W16qRgn *out);
int w16q_upd_pending(const W16Rect *r);
int w16q_menu_saved(int level, W16Rect *rect, const uint8_t **px);
/* ---- end of extension D6fS-a ---- */

/* GDI */
typedef struct W16qDc {
    uint8_t kind;                         /* enum W16DcKind */
    uint8_t painting;
    uint16_t hwnd, pen, brush, font, bitmap, palette;
    uint32_t text_rgb, bk_rgb;
    int16_t bk_mode, poly_mode;
    uint16_t align;
    int16_t cur_x, cur_y;
} W16qDc;
typedef struct W16qBitmap {
    int16_t w, h;
    uint8_t bpp;                          /* 1 or 8 */
    const uint8_t *bits;                  /* w*h bytes, top-down (0/1 for monochrome) */
    uint16_t dc;                          /* the memory DC it is selected into, 0: none */
} W16qBitmap;
typedef struct W16qFont {
    int face;                             /* the font engine's face, -1: none */
    uint8_t lf[50];                       /* the LOGFONT (zero for a stock font) */
    int16_t height, ascent;
    uint16_t res_id;                      /* the face's FONT resource id */
} W16qFont;
typedef struct W16qPal {
    uint16_t n;
    const uint8_t *entries;               /* 4 bytes per entry: red, green, blue, flags */
    uint8_t realized;
    const uint8_t *map;                   /* logical -> physical index while realized */
} W16qPal;
int w16q_dc(uint16_t hdc, W16qDc *out);
int w16q_bitmap(uint16_t h, W16qBitmap *out);
/* MODERN-34: an 8-bit bitmap's provenance planes (prov.h: w*h words each, rows w words apart, top-down as its bits;
 * NULL: none yet, a monochrome bitmap or the switch off): 1, or 0 when h is not a bitmap */
int w16q_bitmap_prov(uint16_t h, const uint32_t **top, const uint32_t **below);
int w16q_font(uint16_t h, W16qFont *out);
/* MODERN-03c: a GLYPH word's cell (gdi_font.c w16_font_prov_cell): face provenance id pface, character ch; 1, or 0 */
int w16q_font_prov_cell(uint32_t pface, uint8_t ch, int32_t *cw, int32_t *height, int32_t *ascent, uint16_t *res_id);
int w16q_palette(uint16_t h, W16qPal *out);
const uint8_t *w16q_screen(int32_t *w, int32_t *h);   /* the virtual screen (rows w bytes apart) */
const uint8_t *w16q_system_rgb(void);                 /* 256 x (r, g, b) */

/* the current cursor (SetCursor): its handle, the module and resource id of a loaded cursor, or
 * the IDC number of a predefined one */
typedef struct W16qCursor {
    uint16_t handle;                      /* 0: none */
    uint16_t hinst;                       /* 0: a predefined cursor */
    uint16_t id;                          /* the resource id, or the IDC number */
} W16qCursor;
int w16q_cursor(W16qCursor *out);         /* 1 when a cursor is set */

/* the move or size outline while the screen shows it (extension M, ext-d1-draft-D.md 5.2, 17 A-3):
 * 1 with the band's outer rectangle (screen) and its width in pixels, 0 when none is shown */
int w16q_sys_track(W16Rect *band_outer, int *width);

/* Drawing on a caller surface with w16's own rasterisers (extension M, ext-d1-draft-D.md 7.3, 17
 * A-3, A-3b): no DC, no handle, no emulated memory; the virtual screen is never touched.  The
 * surface is 8-bit (dst->mono 0), rows dst->stride bytes apart; logical (0, 0) lies at (ox, oy) and
 * the drawing is clipped to `clip` (surface coordinates; empty: the whole surface). */
enum {
    W16Q_OP_FILLRECT = 1,   /* rect with the paint: hbrush through hpal (text_rgb, bk_rgb for a
                               monochrome pattern), or the solid value fg when hbrush is 0 */
    W16Q_OP_FRAMERECT,      /* the 1-pixel frame inside rect, painted as FILLRECT */
    W16Q_OP_LINE,           /* from (x0, y0) to (x1, y1), end point omitted, value fg, pen_width */
    W16Q_OP_TEXTOUT,        /* text at the reference point (x0, y0) with the TA_ flags `align`
                               (TA_UPDATECP ignored) in font hfont: fg, and bg when opaque */
    W16Q_OP_DRAWTEXT,       /* text laid out in rect with the DT_ flags `format` (DT_CALCRECT:
                               nothing drawn) in font hfont: fg, and bg when opaque */
    W16Q_OP_COLOR           /* nothing drawn: colorref's physical index through palette hpal (0:
                               the default palette), as a DC with that palette selected maps it */
};
typedef struct W16qOp {
    int op;                               /* W16Q_OP_* */
    int32_t ox, oy;
    W16Rect clip;
    W16Rect rect;
    int32_t x0, y0, x1, y1;
    uint8_t fg, bg, opaque;
    int pen_width;
    uint16_t hbrush, hpal, hfont;
    uint32_t text_rgb, bk_rgb, colorref;
    uint16_t align, format;
    const uint8_t *text;                  /* presentation memory */
    int len;
    /* MODERN-55: TEXTOUT and DRAWTEXT only: when not NULL, the glyph words (W16_PROV_GLYPH, NONE where a cell
     * has no encodable word) of the pixels the text writes, in this plane of the surface's size (rows `stride`
     * words apart); other pixels unchanged.  NULL: nothing recorded (as before) */
    uint32_t *prov_top;
    /* results */
    int32_t result;                       /* TEXTOUT: the width; DRAWTEXT: the lines; COLOR: the
                                             index; else 0 */
    int32_t maxw;                         /* DRAWTEXT: the widest line */
    W16Rect changed;                      /* the surface box written (empty: nothing) */
} W16qOp;
/* 1 when something was drawn (or COLOR mapped), 0 when nothing was, -1 for a bad operation, a
 * monochrome or empty surface (or one of more than 2^31 bytes), a coordinate that leaves the 16-bit
 * range with its offset, or an unknown font (counted as a bad handle; hfont 0 is the system font).
 * Text longer than 512 bytes is cut there, as the API wrappers cut it. */
int w16q_draw_on(const W16Surf *dst, W16qOp *op);

/* the presentation diagnostics (presentation-diag.log; never run.log or events.log) */
#define W16Q_DIAG_LAST 16
typedef struct W16qDiag {
    uint32_t bad_reads, bad_handles, forbidden;
    uint32_t dropped;                     /* nested calls dropped by the guard (Release) */
    uint32_t rgn_overflows;               /* a query's region over W16_RGN_MAX (rgn.c, not logged) */
    struct {
        vptr_t p;                         /* the address (bad reads, forbidden) or the handle */
        uint16_t probe;                   /* the probe id running then, 0xFFFF: none */
    } last[W16Q_DIAG_LAST];
    uint32_t nlast;                       /* records made (the last 16 are kept) */
} W16qDiag;
const W16qDiag *w16q_diag(void);

/* read-only accessors of the modules' private state for the queries (under CIV_OBSERVER only) */
int w16_wnd_info(uint16_t h, W16qWnd *out);                       /* user_wnd.c */
int w16_wnd_vis(uint16_t h, W16Rgn *out);                         /* user_wnd.c */
int w16_wnd_client_vis_obs(uint16_t h, int32_t *cx, int32_t *cy, W16Rgn *out); /* user_wnd.c */
uint16_t w16_wnd_desktop(void);                                   /* user_wnd.c */
int w16_btn_info(uint16_t h, W16qBtn *out);                       /* user_ctl.c */
int w16_edit_info(uint16_t h, W16qEdit *out);                     /* user_ctl.c */
int w16_edit_point(uint16_t h, uint16_t index, int16_t *x, int16_t *y);
int w16_lb_info(uint16_t h, int *n, int *sel, int *top);          /* user_listbox.c */
const char *w16_lb_text(uint16_t h, int i);                       /* user_listbox.c */
int w16_lb_item_h(uint16_t h);                                    /* user_listbox.c */
int w16_menu_track_info(W16qMenu *out);                           /* user_menutrack.c */
int w16_cursor_info(uint16_t h, uint16_t *hinst, uint16_t *id);   /* user_cursor.c */
int w16_sys_track_info(W16Rect *band_outer, int *width);           /* user_syscmd.c (M, A-3a) */
int w16_msgbox_info(uint16_t h, W16qMsgBox *out);                  /* user_msgbox.c (extension D5b) */
/* extension D6f: an item rectangle of a popup open in the running menu loop: 1, or 0 when hmenu is no open
 * popup or pos is outside it */
int w16_menu_track_item(uint16_t hmenu, int pos, W16Rect *out);    /* user_menutrack.c (extension D6f) */
/* extension D6fS-a: the visible region without the popups' overlays and the skipped windows (client: 1 for the
 * client's, with its origin), the update regions meeting a screen rectangle, a popup level's saved pixels */
int w16_wnd_vis_skip(uint16_t h, int client, const uint16_t *skip, int nskip, int32_t *cx, int32_t *cy,
                     W16Rgn *out);                                 /* user_wnd.c */
int w16_wnd_upd_pending(const W16Rect *r);                         /* user_wnd.c */
int w16_menu_track_saved(int level, W16Rect *rect, const uint8_t **px);   /* user_menutrack.c */

#else /* CIV_OBSERVER */

#define W16_OBS_GUARD_BEGIN(in, id) 1
#define W16_OBS_GUARD_END() ((void)0)
#define W16_OBS_FORBID(what) ((void)0)
#define W16_OBS_FORBID_ALLOC(what) ((void)0)
#define W16_OBS_WND(type, hwnd, other) ((void)0)
#define W16_OBS_CREATE(type, hwnd, style, exstyle, parent, id, tmpl, tmpl_name) ((void)0)
#define W16_OBS_RECT(hwnd, old_r, new_r) ((void)0)
#define W16_OBS_ZORDER(hwnd, after) ((void)0)
#define W16_OBS_CTL(type, hwnd, state) ((void)0)
#define W16_OBS_LB(hwnd, op, index) ((void)0)
#define W16_OBS_EDIT(hwnd, what) ((void)0)
#define W16_OBS_MENU(type, hwnd, hmenu, level, item, r) ((void)0)
#define W16_OBS_DAMAGE(r) ((void)0)
#define W16_OBS_BITMAP(op, hbmp, hdc, r) ((void)0)
#define W16_OBS_PAL(type, hpal, start, count, hdc, moved, hwnd) ((void)0)
#define W16_OBS_CURSOR(hcur, prev) ((void)0)
#define W16_OBS_SOUND(type, name, flags) ((void)0)
#define W16_OBS_SCREEN(w, h) ((void)0)
#define W16_TICK() ((void)0)

#endif /* CIV_OBSERVER */

#endif /* CIV_W16_OBS_H */
