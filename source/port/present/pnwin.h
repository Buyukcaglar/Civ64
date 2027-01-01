/*
 * pnwin.h - the OS native windows subtype's portable part (OPT-DISPLAY-NATIVE-WINDOWS-01..03,
 * docs/native-windows-record.md): what of w16's window manager becomes a host window, read through the query only, and
 * the pure rules the back ends share: the chrome class of a Win16 style, the identity plan (which host windows stay,
 * which are made and which go), the frame-to-view rectangles and the inverse point.
 *
 * The Win16 model owns every window's identity, text, geometry, order and lifetime; the back end owns only its host
 * windows, made and destroyed after the model (never the other way). A host window belongs to one Win16 window for its
 * whole life: the key is the Win16 handle and w16's creation serial (W16qWnd.serial), so a handle that w16 frees and
 * gives to a new window is a new key, and the old host window goes before a new one is made. Menu popups of w16's menu
 * loop (no Win16 window) are floats keyed by their level and menu.
 *
 * Presentation only (P0): pnwin_read reads through w16q_* inside the observer's guard and writes this module's memory
 * only; nothing here changes core-visible state, draws a random number or delays a present. Portable C.
 */
#ifndef CIV_PRESENT_PNWIN_H
#define CIV_PRESENT_PNWIN_H

#include <stdint.h>

#include "frame.h"
#include "scale.h"

#define PNWIN_MAX 48                    /* windows and floats of one snapshot; more is an overflow (refused) */
#define PNWIN_VIS_MAX 24                /* the visible parts of one body kept; more: the body counts as all visible */

/* what a snapshot entry is (NW-10: a panel of the Amiga or Atari ST play page, which is not a Win16 window) */
enum { PNWIN_KIND_WINDOW = 0, PNWIN_KIND_MENU = 1, PNWIN_KIND_PANEL = 2 };

/* NW-10 (docs/native-windows-record.md 16): the look of a host window's title strip: the system's (Windows, Modern's
 * chrome), Workbench 1.x's (the Amiga graphics) or GEM's (the Atari ST graphics), in the page's own pens and font */
enum { PNWIN_LOOK_SYSTEM = 0, PNWIN_LOOK_WORKBENCH = 1, PNWIN_LOOK_GEM = 2 };
/* the pens a look takes from the page's palette (PNWinEntry.pens) */
enum { PNWIN_PEN_LIGHT = 0, PNWIN_PEN_DARK = 1, PNWIN_PEN_BLACK = 2, PNWIN_PEN_PANEL = 3, PNWIN_PENS = 4 };
/* the panels' identities (PNWinEntry.serial of a PNWIN_KIND_PANEL entry) */
enum { PNWIN_PANEL_MAP = 1, PNWIN_PANEL_STATUS = 2 };

/* the host chrome class of a Win16 top-level style (pnwin_chrome): the native frame the host window gets */
enum {
    PNWIN_CHROME_NONE = 0,              /* no frame (WS_POPUP alone; a menu float) */
    PNWIN_CHROME_BORDER = 1,            /* WS_BORDER without a caption: a thin line */
    PNWIN_CHROME_DIALOG = 2,            /* WS_DLGFRAME without WS_BORDER: a dialog frame, no caption */
    PNWIN_CHROME_CAPTION = 3            /* WS_CAPTION (WS_BORDER | WS_DLGFRAME): a native title bar */
};

/* the Win16 style bits the bridge reads (Windows 3.1 values) */
#define PNWIN_WS_POPUP 0x80000000u
#define PNWIN_WS_CHILD 0x40000000u
#define PNWIN_WS_MINIMIZE 0x20000000u
#define PNWIN_WS_CAPTION 0x00C00000u
#define PNWIN_WS_BORDER 0x00800000u
#define PNWIN_WS_DLGFRAME 0x00400000u
#define PNWIN_WS_SYSMENU 0x00080000u
#define PNWIN_WS_THICKFRAME 0x00040000u
#define PNWIN_WS_MINIMIZEBOX 0x00020000u
#define PNWIN_WS_MAXIMIZEBOX 0x00010000u
#define PNWIN_WS_EX_DLGMODALFRAME 0x00000001u
#define PNWIN_WS_MAXIMIZE 0x01000000u

/* OPT-DISPLAY-NATIVE-WINDOWS-05: the parts of a Win16 window's frame that the native frame stands for (w16's hit test,
 * user_wnd.c hit_test: the caption, its boxes and the eight sizing borders of a WS_THICKFRAME window) */
enum {
    PNWIN_PART_CAPTION = 0,
    PNWIN_PART_SYSMENU = 1,
    PNWIN_PART_MINIMIZE = 2,
    PNWIN_PART_MAXIMIZE = 3,
    PNWIN_PART_LEFT = 4,
    PNWIN_PART_RIGHT = 5,
    PNWIN_PART_TOP = 6,
    PNWIN_PART_TOPLEFT = 7,
    PNWIN_PART_TOPRIGHT = 8,
    PNWIN_PART_BOTTOM = 9,
    PNWIN_PART_BOTTOMLEFT = 10,
    PNWIN_PART_BOTTOMRIGHT = 11,
    PNWIN_PARTS = 12
};
#define PNWIN_SM_SIZE 18                /* Windows 3.1's SM_CXSIZE / SM_CYSIZE: the corners of a sizing border */

typedef struct PNWinEntry {
    uint8_t kind;                       /* PNWIN_KIND_* */
    uint8_t chrome;                     /* PNWIN_CHROME_* */
    uint8_t shown;                      /* it and its ancestors visible and not minimized: the host window shows */
    uint8_t minimized;                  /* WS_MINIMIZE: its icon stays on the stage (w16 draws it) */
    uint8_t enabled;
    uint8_t active;                     /* the Win16 active window */
    uint8_t has_menu;                   /* it has a menu (the game's main window: its close is the run's close) */
    uint8_t vis_all;                    /* the whole body is visible (no part covered, or more parts than kept) */
    uint16_t h16;                       /* the Win16 handle; 0 for a float */
    uint16_t owner;                     /* the Win16 owner, 0 none */
    uint32_t serial;                    /* the identity's generation: w16's creation serial; a float: hmenu << 8 | level */
    uint32_t style, exstyle;
    PresentRect wr;                     /* the Win16 window rectangle (frame = screen coordinates) */
    PresentRect body;                   /* the host client's source: the window less its frame and caption (menu bar,
                                           client and scroll bars), or the float's rectangle */
    int nvis;                           /* the body's visible parts (frame coordinates), when vis_all is 0 */
    PresentRect vis[PNWIN_VIS_MAX];
    char cls[40];                       /* the Win16 class name */
    char text[128];                     /* the Win16 window text (Windows-1252) */
    /* OPT-DISPLAY-NATIVE-WINDOWS-05: the frame parts the native frame drives (pnwin_parts) and, for each part with a
       visible point (bit in `parts`), that point (frame coordinates): where a press on the native part is delivered */
    uint8_t sizable;                    /* WS_THICKFRAME without a dialog frame, neither minimized nor maximized */
    uint16_t parts;
    int16_t ax[PNWIN_PARTS], ay[PNWIN_PARTS];
    /* NW-10: the title strip's look (PNWIN_LOOK_*) and the page's pens for it (XRGB, PNWIN_PEN_*) */
    uint8_t look;
    uint32_t pens[PNWIN_PENS];
} PNWinEntry;

/* the Win16 top-level windows and the floats in their order, the topmost first (floats above every window) */
typedef struct PNWinSnap {
    int n;
    int overflow;                       /* more than PNWIN_MAX: the snapshot is incomplete (refused) */
    uint16_t active;                    /* the Win16 active window */
    PNWinEntry e[PNWIN_MAX];
} PNWinSnap;

/* ---- admission ---- */
/* Why the native windows are not shown now (0: admitted): the observer is not built (the query is absent), another
 * graphics profile is visible (DOS, Amiga, Atari ST, SNES draw their own screens), the Windows profile shows a frame
 * of its own (the Birth synchronisation's view), the windowless canvas shows, or there is no view. Not admitted, the
 * back end shows no native window and the stage shows the frame as Simulated Windows 3.1 does; the subtype stays in
 * effect and the windows return at the next admitted show. */
enum {
    PNWIN_ADMITTED = 0,
    PNWIN_WHY_OBSERVER = 1,
    PNWIN_WHY_PROFILE = 2,
    PNWIN_WHY_FRAME = 3,
    PNWIN_WHY_WINDOWLESS = 4,
    PNWIN_WHY_VIEW = 5
};
int pnwin_admit(void);
const char *pnwin_why_text(int why);    /* a short English reason (logs, the record); "" for PNWIN_ADMITTED */
/* FORUM-63 (docs/forum-63-record.md, N2), pure: the native layout only pauses (the host windows hidden and kept; the
 * stage still the map window with its scroll bars, menu bar and size; the map window filled; the frames frameless)
 * instead of being retired: admission `why` is PNWIN_WHY_FRAME under a graphics profile whose play screen lies on the
 * core's (`core_like`: DOS, SNES; they show the city, the Civilopedia and the reports as full screens of their own),
 * while the stage is the map window (`stage_main`: its Win16 handle, 0 none) and that window is still the one filled
 * (`map_now`: w16_native_map). 1 pause, 0 the old rule (shown when admitted, retired otherwise) */
int pnwin_pause(int why, int core_like, uint16_t stage_main, uint16_t map_now);

/* ---- the snapshot ---- */
/* The Win16 top-level windows (the desktop's children, in z-order) and the open popups of w16's menu loop, inside the
 * observer's guard: 0, or -1 outside the guard or without the observer (*s then untouched). */
int pnwin_read(PNWinSnap *s);

/* ---- the pure rules ---- */
/* the chrome class of a Win16 top-level style: WS_CAPTION -> CAPTION; WS_DLGFRAME or WS_EX_DLGMODALFRAME -> DIALOG;
 * WS_BORDER or WS_THICKFRAME -> BORDER; else NONE */
int pnwin_chrome(uint32_t style, uint32_t exstyle);

/* A back end's host window: its key and chrome (used 0: a free slot). */
typedef struct PNWinKey {
    uint8_t used;
    uint8_t kind;
    uint8_t chrome;
    uint16_t h16;
    uint32_t serial;
} PNWinKey;

/* The identity plan from the back end's slots to a snapshot:
 *  - slot_of[i]: the slot that keeps showing snapshot entry i, -1 when entry i needs a new host window;
 *  - destroy[0..ndestroy): the used slots whose key is in no entry, or whose chrome changed (a new host window is made
 *    for the entry): destroyed first, so that no host window of an old identity ever shows a new one;
 *  - create[0..ncreate): the entries needing a new host window, in snapshot order;
 *  - free_after: the free slots once the destroyed are free (ncreate at most that, else -1 is returned and nothing is
 *    to be applied: the back end refuses the snapshot).
 * Two entries with one key (never from w16) count as one, the first kept, the other created anew. 0, or -1. */
typedef struct PNWinPlan {
    int slot_of[PNWIN_MAX];
    int ndestroy;
    int destroy[PNWIN_MAX];
    int ncreate;
    int create[PNWIN_MAX];
    int free_after;
} PNWinPlan;
int pnwin_plan(const PNWinKey *slots, int nslots, const PNWinSnap *s, PNWinPlan *p);

/* The view rectangle (client pixels of the stage's picture) that shows only the frame rectangle r (scale.h
 * present_host_rect_inner): a host window's client; empty when nothing of r is on the image. */
void pnwin_view_rect(const PresentLayout *L, const PresentRect *r, PresentRect *out);
/* The view rectangle of every image pixel that shows any of r (present_host_rect): the stage's part under a window. */
void pnwin_view_cover(const PresentLayout *L, const PresentRect *r, PresentRect *out);

/* The inverse transform (for the input bridge, OPT-DISPLAY-NATIVE-WINDOWS-04): the point (cx, cy) of a host client
 * that shows view rectangle v to the frame point: the view point (v.l + cx, v.t + cy) through present_map_point, so a
 * host window's client and the stage at the same view pixel give the same frame point. 1 on the image, 0 clamped. */
int pnwin_point(const PresentLayout *L, const PresentRect *v, int32_t cx, int32_t cy, int32_t *lx, int32_t *ly);

/* ---- OPT-DISPLAY-NATIVE-WINDOWS-04/05: the input's rules ---- */
/* The frame parts of a Win16 top-level window from its window rectangle, its rectangle less the frame (inner), its
 * caption and boxes (empty when absent; w16's NcParts): out[PNWIN_PART_*], empty when the window has no such part (the
 * sizing borders only when sizable), as w16's hit test finds them. */
void pnwin_parts(const PresentRect *wr, const PresentRect *inner, const PresentRect *cap, const PresentRect *sys,
                 const PresentRect *min, const PresentRect *max, int sizable, PresentRect out[PNWIN_PARTS]);
/* A visible point of part: the centre of the largest piece of part within the visible rectangles vis[0..nvis) (all
 * of part when nvis is 0 and all_visible). 1 with (*x, *y), or 0 when no pixel of part is visible. */
int pnwin_anchor(const PresentRect *part, const PresentRect *vis, int nvis, int all_visible, int32_t *x, int32_t *y);
/* The part of a native hit-test code (Win32's HTCAPTION 2, HTSYSMENU 3, HTMINBUTTON 8, HTMAXBUTTON 9, HTLEFT 10 ..
 * HTBOTTOMRIGHT 17, Windows 3.1's values too): PNWIN_PART_*, or -1 for another code. */
int pnwin_part_of_hit(int ht);
/* The view pixel that the frame point (fx, fy) maps to: a pixel of the frame pixel's cover whose inverse
 * (present_map_point) is that frame point, else the cover's centre. 1 exact, 2 the centre, 0 off the image. */
int pnwin_view_point(const PresentLayout *L, int32_t fx, int32_t fy, int32_t *vx, int32_t *vy);

/* The covered parts of an entry's body (its body less its visible parts), clipped to the body, in frame coordinates:
 * at most max rectangles into out; the count, or -1 when more are needed (the back end then covers nothing). */
int pnwin_covered(const PNWinEntry *e, PresentRect *out, int max);

/* ---- OPT-DISPLAY-NATIVE-WINDOWS-08 (docs/native-windows-record.md 14): the map window as the host's own ---- */
/* The game's map window: the first window entry of class "CIV" that shows (not minimized), the index or -1. With the
 * native windows shown the host window (the stage) is that window: it gets no host window of its own, its native
 * chrome, menu and scroll bars are the stage's, and the entries below it are behind it (not shown). */
int pnwin_main(const PNWinSnap *s);

/* The band of a Win16 window around its body (its frame and caption: the cover less the view rectangle v, in view
 * pixels), which the native frame does not cover pixel for pixel: shown as the picture just outside the window (the
 * line next to it, repeated across the band), never black, so no outline or shadow appears where the native frame
 * leaves it uncovered. Each piece is r with its source line: a column (vert 0: the left and right pieces, src its x)
 * or a row (vert 1: the top and bottom pieces with the corners, src its y), the line outside the cover when it is on
 * the image (vw x vh), else the body's own edge line; then a corner whose side has its outside line on the image is
 * that side's piece's (the body's edge line crosses the frame's border there). The count (0..4) into out. */
typedef struct PNWinBand {
    PresentRect r;
    int vert;
    int32_t src;
} PNWinBand;
int pnwin_bands(const PresentRect *cover, const PresentRect *v, int32_t vw, int32_t vh, PNWinBand out[4]);

/* The native scroll bar's parts (Windows 3.1's codes, which the Win16 window's own bar sends: user_scrolltrack.c) */
enum {
    PNWIN_SB_LINEUP = 0,
    PNWIN_SB_LINEDOWN = 1,
    PNWIN_SB_PAGEUP = 2,
    PNWIN_SB_PAGEDOWN = 3,
    PNWIN_SB_THUMBPOSITION = 4,
    PNWIN_SB_THUMBTRACK = 5,
    PNWIN_SB_ENDSCROLL = 8
};
/* The part at `at` pixels from a bar's start of length len: arrows of `arrow` pixels at both ends, the thumb from
 * thumb_t to thumb_b (thumb_t == thumb_b: none, the bar disabled or too short). PNWIN_SB_LINEUP, _LINEDOWN, _PAGEUP,
 * _PAGEDOWN, PNWIN_SB_THUMBTRACK for the thumb, or -1 outside the bar or on no part. */
int pnwin_sb_part(int32_t at, int32_t len, int32_t arrow, int32_t thumb_t, int32_t thumb_b);
/* The position of a thumb dragged so that it starts at `top` pixels from the bar's start (thumb pixels long), within
 * min..max: linear over the track between the arrows, rounded to the nearest, clamped. */
int32_t pnwin_sb_thumb_pos(int32_t top, int32_t len, int32_t arrow, int32_t thumb, int32_t min, int32_t max);

/* ---- NW-09 (docs/native-windows-record.md 15): magnetic edges and the centred title ---- */
/* The edges of a rectangle (a move moves all four; a size the dragged ones) */
enum { PNWIN_EDGE_L = 1, PNWIN_EDGE_T = 2, PNWIN_EDGE_R = 4, PNWIN_EDGE_B = 8, PNWIN_EDGE_ALL = 15 };
/* What a snapping target is (visible frame bounds, screen pixels):
 *  WINDOW: another window: an edge meets its opposite edge from outside (side by side, while the two overlap or come
 *          within the threshold along the other axis), or its same edge when the two lie one above the other or side
 *          by side (aligned rows and columns);
 *  INSIDE: the host's play area: an edge meets the same edge from inside;
 *  OUTSIDE: the host's outer frame: as WINDOW (outside next to it, or aligned with its edges when beside it). */
enum { PNWIN_SNAP_WINDOW = 0, PNWIN_SNAP_INSIDE = 1, PNWIN_SNAP_OUTSIDE = 2 };
typedef struct PNWinSnapTarget {
    PresentRect r;
    int kind;
} PNWinSnapTarget;
/* The moving rectangle m, whose edges `edges` move, against t[0..n): in each axis the nearest meeting edge within thr
 * pixels (ties: the first target, the left / top edge first). *dx, *dy: the offsets to add to the moving edges of that
 * axis (a move: to the whole rectangle), 0 when nothing is near. The snapped edges (PNWIN_EDGE_*) as the result. */
int pnwin_snap(const PresentRect *m, int edges, const PNWinSnapTarget *t, int n, int32_t thr, int32_t *dx,
               int32_t *dy);
/* The part a native frame part drags (PNWIN_PART_*): the edges it moves (CAPTION: all; a sizing border its own; the
 * boxes none) */
int pnwin_part_edges(int part);
/* The horizontal place of a centred title tw pixels wide in a title bar from l to r (the visible frame), with the
 * caption buttons from `buttons` (r when none) and margins of `margin` pixels: the text's left edge centred on the
 * bar, moved left of the buttons when it would reach them and never left of l + margin; *w the width it may take
 * (less than tw: the text is cut with an ellipsis). */
int32_t pnwin_title_x(int32_t l, int32_t r, int32_t buttons, int32_t tw, int32_t margin, int32_t *w);

/* ---- NW-10 (docs/native-windows-record.md 16): the Amiga and Atari ST panels ---- */
/* The play page's panels (pamiga_play.c's layout, frame coordinates of the page): the World Map (0, 8, 80, 58) and
 * the status panel (0, 58, 80, 200), left of the map part, which starts at column 80 below the bar's 8 rows */
#define PNWIN_PAGE_LEFT 80
#define PNWIN_PAGE_TOP 8
/* The entry of panel `which` (PNWIN_PANEL_MAP, _STATUS) with look `look` and pens (NULL: neutral defaults): a captioned
 * window without a system menu (no close) that is not sizable, its body and window the panel's page rectangle, its
 * text "World Map" or "Status". 0, or -1 for another panel. Pure. */
int pnwin_panel_entry(int which, int look, const uint32_t *pens, PNWinEntry *out);
/* The snapshot of the panels while the visible Amiga or Atari ST play page is laid out for them
 * (present_panels_active): the World Map first, then the status panel, in the profile's look and pens. 0, or -1 when
 * the page is not laid out for them (*s then untouched). */
int pnwin_panels(PNWinSnap *s);
/* The view rectangle of page rectangle r without the client's clip (pnwin_view_rect's rule over the whole image): a
 * panel's view pixels, which lie left of and above the client */
void pnwin_panel_view(const PresentLayout *L, const PresentRect *r, PresentRect *out);
/* A panel's title in the visible page's own font (pamiga_play_title of the Amiga or Atari ST graphics): 1 with dst
 * written (w x h XRGB) and *tw, 0 when that font is not available (the back end then draws its own) */
int pnwin_panel_title(int look, const char *text, uint32_t ink, uint32_t paper, uint32_t *dst, int32_t w, int32_t h,
                      int32_t *tw);

#endif /* CIV_PRESENT_PNWIN_H */
