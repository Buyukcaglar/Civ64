/*
 * wl.h - the windowless play mode (extension WL; docs/verify/BRIEF-wl.md, docs/ext-WL-record.md; the user's direction
 * of 2026-10-15 about 10:47 UTC and the orchestrator's answers of 2026-10-18).  Portable C (DESIGN.md 1).
 *
 * While the option is on and the game's map window is shown (not iconic), the picture of play is one canvas made of
 * the three game windows' clients without their chrome, and of what floats over them:
 *  - pieces: M, the map window's client (the scroll bars are dropped), W, the World Map window's client, S, the
 *    Status window's client, and (extension WL2, the user's direction of 2026-10-18 about 23:20 UTC) B, the map
 *    window's menu bar, at the canvas's top left across the canvas's width (beyond its own width its last column is
 *    repeated).  W and S form one column on the side of M where their windows' centres lie (their mean against the
 *    map window's centre), ordered by their windows' tops; the column and M start below B, abutting, and what no
 *    piece covers is black.  Extension WL2: S, when it is the column's last piece, reaches the canvas's bottom: rows
 *    are inserted at its cut (PWL_FOOT rows above its client's bottom, moved up past the floats over the band), filled
 *    with the band of PWL_BAND rows above the cut repeated (the panel's own background: frame, texture and contents
 *    keep their size), the rows below the cut moved down with the floats anchored there.  A piece copies only its
 *    visible region (the DOS graphics: as if the windows they hide were not there); the rest of it is black.
 *  - floats: the frame's rectangles drawn above the windows (the other shown top-level windows by their visible
 *    regions' bounds, the menu loop's popups with their shadows, the move or size outline's strips, in the DOS
 *    graphics also the A canvas's re-skinned boxes and drop-downs instead of the windows they hide), each moved by the
 *    translation of its anchor (the piece whose window holds its centre, else M; extension WL2: the menu popups and
 *    the DOS drop-downs B) and clamped inside the canvas; drawn
 *    whole over the pieces, bottom to top.  A float larger than the canvas pauses WL (the frame as without WL).
 *    Extension D7g3: a DOS re-skin float is drawn into the frame over the windows' clients, so the pieces would carry
 *    its pixels too (a second box where its anchor's translation differs from the piece's); a piece leaves it black,
 *    as it leaves the windows above it, and the float alone shows it.
 * The canvas is the visible frame from there on: laid out, scaled and shown as any frame; a host point maps back to
 * the frame point of the topmost float or piece holding its canvas point (pwl_point).
 *
 * The scene (windows, regions, floats) is read inside the observer's guard (pwl_read: the core presents and the
 * ticks) and kept; everything else (the composition, the inverse map) uses only what was kept, so the back ends'
 * window procedures may call it.  Only this module's memory is written; nothing of the core, the emulation, the frames
 * of the profiles or the game screen changes (P0).
 */
#ifndef CIV_PRESENT_WL_H
#define CIV_PRESENT_WL_H

#include <stdint.h>

#include "frame.h"

enum { PWL_M = 0, PWL_W = 1, PWL_S = 2, PWL_PIECES = 3 };
#define PWL_B PWL_PIECES             /* extension WL2: the bar piece (PwlArr.p[PWL_B]; no PwlWin) */
#define PWL_RECTS 48                 /* visible-region rectangles kept per piece (more: the piece's whole rectangle) */
#define PWL_FLOATS 32                /* floats kept (more: the topmost ones) */
#define PWL_PART_BAR (PWL_PIECES + PWL_FLOATS)   /* extension WL2: pwl_point's part of the bar piece */
#define PWL_FOOT 12                  /* extension WL2: S's rows kept at its bottom (its panel's lower edge: the
                                        Windows graphics' inner frame lies 11 rows up) */
#define PWL_BAND 32                  /* extension WL2: S's rows repeated into the inserted rows */
#define PWL_TEX_MAX 64               /* extension WL4: the Status window's background tile's largest side kept */
#define PWL_IMG_SCALE 4              /* extension WL5: the menu image's file pixels per game pixel (each side) */
#define PWL_IMG_MAX 128              /* extension WL5: the menu image's largest side kept, in game pixels */

/* The underlying map origin remains available while a native profile owns
   composition. Used only to normalize shared windowless game geometry. */
int pwl_core_map_origin(int32_t *x);
int pwl_core_geometry_pending(int32_t screen_w,int32_t screen_h);
/* DISPLAY-69 (F359 amended): the map window's left edge for windowless 1:1, from the core's geometry (0: none) */
int pwl_core_map_left(int32_t *left);

/* one game window as read */
typedef struct PwlWin {
    uint8_t ok;                      /* exists, shown, not iconic */
    uint16_t hwnd;
    PresentRect wr, cr;              /* window and client rectangles (frame coordinates) */
    int nvis;                        /* the client's visible region, -1: more than PWL_RECTS (the whole client) */
    PresentRect vis[PWL_RECTS];
} PwlWin;

/* what the arrangement is made of (pwl_read fills it inside the guard; tests give it) */
typedef struct PwlScene {
    int32_t fw, fh;                  /* the frame's size (the virtual screen's) */
    PwlWin win[PWL_PIECES];          /* the map window (M), the World Map (W), the Status window (S) */
    PresentRect bar;                 /* the map window's menu bar (empty: none) */
    int32_t bar_n;                   /* DISPLAY-69 (N): the menu bar's factor (pwl_set_bar_scale; 0 or 1: none) */
    int nbarvis;                     /* the map window's visible region within the bar, -1: the whole bar */
    PresentRect barvis[PWL_RECTS];
    int nfloat;                      /* bottom to top */
    PresentRect fl[PWL_FLOATS];      /* the float's rectangle (frame) */
    PresentRect fla[PWL_FLOATS];     /* the rectangle whose centre picks its anchor (the outline's strips: the outline) */
    uint8_t flbox[PWL_FLOATS];       /* extension D7g3: 1 for a DOS graphics re-skin (drawn into the frame over the
                                        pieces, not a window: the pieces leave it black, compose) */
    uint8_t flbar[PWL_FLOATS];       /* extension WL2: 1 for a menu popup or a DOS drop-down (anchored at B) */
    /* extension WL4 (the user's direction of 2026-10-20, docs/ext-WL4CRT3-record.md): the Windows graphics' menu skin.
     * skin 1 (the Windows graphics): on the canvas the bar's white becomes skin_gray (the Status window's panel gray)
     * and a menu popup's white the Status window's background tile (tex, tex_w x tex_h XRGB, its origin the popup's
     * top-left; tex_w 0: skin_gray), except the white text of a highlighted item or title (compose) */
    uint8_t skin;
    /* unit MACB1 (the user's report of 2026-10-22: in windowless play the DOS graphics' CIVILOPEDIA title is broken):
     * 1 when the scene is the DOS graphics'.  WL2 repeats the bar's last column right of the map window's bar, which
     * suits the Windows graphics' bar (its titles end inside the window); the DOS bar's titles stand at DOS's fixed
     * places across 320 DOS pixels (R:0238:1005..1075), so a map window narrower than them cut CIVILOPEDIA and the
     * repeated column drew a stripe of its letters.  With dos the composition takes those canvas pixels from the DOS
     * bar instead (pdos_reskin.h pdos_reskin_bar_ext). */
    uint8_t dos;
    /* OPT-GFX-SNES-04: 1 when the scene is the SNES graphics' play frame: no skin (its bar and popups are the SNES
     * edition's, psnes_menu.h), and the map piece's covered parts come from its SNES mirror (psnes_play_mirror) */
    uint8_t snes;
    uint32_t skin_gray;
    int32_t tex_w, tex_h;
    uint32_t tex[PWL_TEX_MAX * PWL_TEX_MAX];
    PresentRect flin[PWL_FLOATS];    /* extension WL4: a menu popup's rectangle without its shadow (empty: none) */
} PwlScene;

typedef struct PwlPiece {
    uint8_t on;
    PresentRect src;                 /* the frame rectangle shown (M: bar top to client bottom) */
    int32_t dx, dy;                  /* canvas point = frame point + (dx, dy) */
} PwlPiece;

typedef struct PwlFloat {
    PresentRect src;
    int anchor;
    int32_t dx, dy;
    uint8_t box;                     /* extension D7g3: PwlScene.flbox */
    PresentRect menu;                /* extension WL4: PwlScene.flin while skin (frame; empty: not skinned) */
    uint8_t pop;                     /* MODERN-47: a popup (a window or a DOS box: not a menu popup, a DOS drop-down
                                        or a strip of the move or size outline) */
    uint8_t bar;                     /* MODERN-47: PwlScene.flbar */
} PwlFloat;

typedef struct PwlArr {
    uint8_t active;                  /* a map window: the canvas is made (unless paused) */
    uint8_t paused;                  /* a float larger than the canvas */
    uint8_t left;                    /* the column stands left of M */
    int32_t cw, ch;                  /* the canvas */
    PwlPiece p[PWL_PIECES + 1];      /* extension WL2: + B */
    int32_t s_cut, s_ext;            /* extension WL2: S's rows inserted (s_ext, 0 none) at frame row s_cut */
    /* PARITY-WM (the user's direction of 2026-11-24: the Status window as wide as the World Map in every play style;
     * NW-09c's rule, docs/native-windows-record.md 15, on the canvas): while W and S are both shown and S's client is
     * narrower than W's (the core's own track limit makes it 157 of 160 pixels at its first move, 1218:05D6; a civ.prf
     * of another frame width), S stands s_xl = (the difference) / 2 columns into the column and the rest, s_xr, is
     * right of it; the added columns repeat S's first and last column (the panel's outer margin), and a point there
     * is that column's.  W is never widened, S never cut; the core's rectangles, civ.prf and the logs are unchanged. */
    int32_t s_xl, s_xr;
    /* DISPLAY-69 (N; the user's request of 2026-11-26: "in 1:1 modern graphics top menu extremely small draw them 2x by
     * default"): the bar's factor bar_n (1: none).  Over n > 1 the presentation shows B n times larger from the canvas's
     * top left (present.c's menu layers); the canvas makes room for it: M and the column begin n bar heights down
     * (rows bar .. n bars empty, under the magnified bar), and a menu popup anchored at B stands at n times its 1:1
     * place (under its magnified title), moved the least so that its n times larger copy fits the canvas; drop_n is n
     * when every such popup's copy fits, else 1 (they are shown 1:1 there) */
    int32_t bar_n, drop_n;
    int nfloat;
    PwlFloat f[PWL_FLOATS];
} PwlArr;

/* pure: the arrangement of a scene (BRIEF-wl.md 4, 5) */
void pwl_arrange(const PwlScene *sc, PwlArr *a);
/* DISPLAY-69 (F359 amended), pure: the left edge of the map window whose client begins right of the World Map /
 * Status column's windows (their rightmost right edge less one: the frames overlap by one pixel, as F103's default
 * layout); 0 without a column or with the column on the right */
int32_t pwl_map_left_of(const PwlScene *sc, const PwlArr *a);
/* extension WL3, pure: the game screen for a view of vw x vh logical pixels, so that the canvas of scene sc
 * (arrangement a) fills the view: each side grown by what the canvas leaves out of the frame (the frames, captions
 * and scroll bars), on a side only while the canvas follows the game screen there one to one (the map window's
 * right, or bottom, edge on the screen's edge, so that it follows by its size, F110; at the bottom the map client
 * the canvas's tallest piece); the other side the view's.  0 when a has no canvas. */
int pwl_screen_of(const PwlScene *sc, const PwlArr *a, int32_t vw, int32_t vh, int32_t *gw, int32_t *gh);
/* extension WL3: pwl_screen_of for the current scene while the option is on (0 otherwise) */
int pwl_screen_for_view(int32_t vw, int32_t vh, int32_t *gw, int32_t *gh);

/* the option (the window menu's "Windowless play", --windowless, civ64.cfg windowless): 1 on.  Under CIV_OBSERVER 0
 * pwl_set refuses 1 (returns 0) */
int pwl_set(int on);
int pwl_get(void);
/* forgets the scene, the arrangement and the canvas (present_reset); the option keeps its value */
void pwl_reset(void);

/* inside the observer's guard: reads the scene for the visible profile prof (PRESENT_PROFILE_*); a change of the
 * arrangement is composed at the next pwl_frame */
void pwl_read(int prof);

/* The frame to show for the visible profile's frame src (its damage *dmg, frame coordinates, taken): src itself while
 * WL does not show (the option off, no map window, paused, or src not of the scene's size: an N frame, the Birth
 * synchronisation's view), *dmg unchanged; else the canvas, composed where it changed, with *dmg its damage (canvas
 * coordinates).  pwl_peek: the same frame, its damage kept for the next pwl_frame. */
const PresentFrame *pwl_frame(const PresentFrame *src, PresentRect *dmg);
const PresentFrame *pwl_peek(const PresentFrame *src);

/* 1 while something of WL waits to be shown (a read due after the option went on, a new arrangement or its damage,
 * the canvas to leave): the tick shows it even for a profile that shows at the core presents */
int pwl_pending(void);
/* 1 while the last pwl_frame or pwl_peek gave the canvas */
int pwl_showing(void);
/* 1 while the arrangement is made and not paused (the map layer's geometry follows it, whatever the visible frame) */
int pwl_geo_active(void);
const PwlArr *pwl_arr(void);
/* the scene of the arrangement in use (what was kept at the last read that changed it; the logs) */
const PwlScene *pwl_scene(void);

/* the canvas point (cx, cy) to its frame point: the topmost float holding it, else the piece holding it (*part: the
 * float's number + PWL_PIECES, or the piece), 1; elsewhere the nearest pixel of the nearest piece, *part -1, 0.  With
 * part_in >= 0 (a latched press, BRIEF-wl.md 9): through that part's translation, clamped to the frame, 1 */
int pwl_point(int32_t cx, int32_t cy, int part_in, int32_t *fx, int32_t *fy, int *part);
/* M's translation: 1 while pwl_geo_active */
int pwl_map_offset(int32_t *dx, int32_t *dy);
/* the floats' canvas rectangles (the map layer leaves them to the canvas), the count */
int pwl_float_rects(PresentRect *out, int max);
/* DISPLAY-69 (the user's report of 2026-11-26, glitch B: in Modern windowless play at map zoom 0 an open bar menu left
 * a rectangle of classic Windows pixels one column width right of its Modern drop-down): w16 opens a popup at its core
 * place over the map client, the canvas shows it at its bar title (WL2), so the map piece's visible region has a hole
 * there, which put_mirror fills from pmap's M (the classic picture) and pwl_point maps nowhere (a covered point).  These
 * read-only queries give the Modern compose those pixels (pmod_comp.c hole_pass); pwl_point is unchanged (input and
 * pmsk still refuse a covered point).
 *  - pwl_hole_frame_rects: the map piece's covered client that the canvas shows (its frame rectangles: M's source less
 *    its visible rectangles, the pixels put_mirror converts, less the floats' canvas rectangles through M's
 *    translation), disjoint; the count, 0 for none (no arrangement or paused, the DOS or SNES graphics, the client
 *    wholly visible, every covered part under a float: the column on the right), -1 when more than max (at most
 *    PWL_HOLE_MAX);
 *  - pwl_point_hole: 1 when canvas point (cx, cy) lies in no float's canvas rectangle and in the map piece's, and its
 *    frame point (*fx, *fy) is covered (not in the piece's visible rectangles); 0 elsewhere. */
#define PWL_HOLE_MAX 64
int pwl_hole_frame_rects(PresentRect *out, int max);
int pwl_point_hole(int32_t cx, int32_t cy, int32_t *fx, int32_t *fy);
/* MODERN-47 (ppop.h, the popup layer): the popups shown over the play screen, bottom to top, in the visible frame's
 * coordinates, into pop (room for maxpop): the count; the rectangles shown 1:1 above them (the menu loop's popups, the
 * DOS drop-downs) into ex (room for maxex), *nex their count.
 *  - pwl_popup_read: a frame of the core screen's size (the Windows and Modern graphics, the DOS A canvas, the SNES
 *    play view): read inside the observer's guard (0 without the observer): the shown top-level windows other than
 *    the map window, the World Map and the Status window by their visible regions' bounds (a frameless window of the
 *    OS native windows within its body), in the DOS graphics the re-skinned boxes instead of the windows they hide;
 *  - pwl_popup_canvas: the windowless canvas: the arrangement's floats that are windows or DOS boxes (canvas
 *    coordinates; 0 while it is not made or paused). */
int pwl_popup_read(int prof, PresentRect *pop, int maxpop, PresentRect *ex, int maxex, int *nex);
int pwl_popup_canvas(PresentRect *pop, int maxpop, PresentRect *ex, int maxex, int *nex);
/* DISPLAY-69 (N): the bar factor asked for (1..3; present.c: while 1:1 applies in the Modern graphics), taken at the
 * next read; pwl_bar_canvas: the bar's canvas rectangle and the factors in effect (PwlArr.bar_n, drop_n): 1 when the
 * canvas is made with a bar factor above 1, else 0 */
void pwl_set_bar_scale(int n);
int pwl_bar_canvas(PresentRect *bar, int32_t *bar_n, int32_t *drop_n);
/* MODERN-56 (ppop.h ppop_fit_tools): the World Map's (tf[0]) and the Status window's (tf[1]) rectangles in the visible
 * frame's coordinates, empty when not shown; the count shown.
 *  - pwl_tool_read: a frame of the core screen's size: inside the observer's guard (0 without the observer): their
 *    window rectangles (a frameless window of the OS native windows: its body);
 *  - pwl_tool_canvas: the windowless canvas: the W and S pieces (S with its inserted rows and, PARITY-WM, its added
 *    columns: as wide as W); the count, with
 *    PWL_TOOL_S_FOOT set when S is the column's last piece (the client's rows below it then show the column's
 *    background at 1:1, magnified with S down to the client's bottom). */
#define PWL_TOOL_S_FOOT 0x100
int pwl_tool_read(int prof, PresentRect tf[2]);
int pwl_tool_canvas(PresentRect tf[2]);
/* MODERN-42: the canvas rectangles frame rectangle d shows on, one per piece and float (pwl_point's every canvas point
 * into d inside one of them): their count, -1 without an arrangement (max: PWL_PIECES + 1 + PWL_FLOATS suffices) */
int pwl_frame_to_canvas(const PresentRect *d, PresentRect *out, int max);

/* the relation of the last canvas shown (the harness's --presented): every canvas pixel equals the source frame's
 * pixel the arrangement puts there, or black; the count of pixels that differ (0 while WL does not show) */
uint32_t pwl_check(const PresentFrame *canvas);
/* MODERN-43: the last pwl_check's first differing canvas pixel (row-major), or -1, -1 when none */
void pwl_check_first(int32_t *x, int32_t *y);
/* counters for the logs: shows of the canvas, pauses entered, arrangements made */
void pwl_counts(uint32_t *shows, uint32_t *pauses, uint32_t *arranges);

/* the test seam: the scene pwl_read would read (NULL: read the emulation again) */
void pwl_test_scene(const PwlScene *sc);

/* Extension WL5 (the user's direction of 2026-10-20 about 23:00 UTC, docs/ext-WL5-record.md): the menu image, the
 * bytes of the user's PNG file (civ-winmenu-bg.png beside civ64.exe, read by the host at the start; png.h).  Its
 * sides must be multiples of PWL_IMG_SCALE and at most PWL_IMG_MAX * PWL_IMG_SCALE; each PWL_IMG_SCALE x
 * PWL_IMG_SCALE block of file pixels becomes one game pixel (the mean of its colours, rounded), so the user's
 * 512 x 512 file, drawn in 4 x 4 blocks, gives a 128 x 128 picture.  Accepted: 1, and the Windows graphics' menu
 * popups show that picture instead of the Status window's tile (WL4), repeated from each popup's top-left; refused
 * (data NULL, not a valid PNG, another size): 0, and the game's tile again (the previous image forgotten).  The bar's
 * gray, the highlight, the text and the borders are unchanged; only this module's memory is written (P0). */
int pwl_menu_png(const uint8_t *data, uint32_t size);
/* the menu image kept: 1 with its size in game pixels, else 0 with 0 x 0 (w, h may be NULL) */
int pwl_menu_image(int32_t *w, int32_t *h);

/* MODERN-43 (present.c): gdi_pal.c, before a core present (that present alone): the n rectangles (at most 8) whose
 * union holds the pixels drawn since the last one (their bounding rectangle is its rectangle, n 0: none drawn), and
 * palette: its rectangle holds an animation step's colour changes besides (the rest of it took only other colours).
 * During the core present (its consumers: pmap_on_core_present, the profiles) present_core_index_rect gives a
 * palette step's index part (the parts' bounding rectangle): 1 with *out, or 0 when the present's rectangle is its
 * index changes' too (not a palette step's) */
void present_core_parts(const PresentRect *parts, int n, int palette);
int present_core_index_rect(PresentRect *out);
/* MODERN-43: during a core present (its consumers), its parts as given (the pixels drawn; a palette step's colour
 * changes lie beyond them in the present's rectangle): their count (0: none drawn) into out (room for max), -1 when
 * none were given (the present's rectangle whole) */
int present_core_parts_get(PresentRect *out, int max);
/* MODERN-44 (present.c): gdi_pal.c, before a palette step's core present: the canvas's regions (pwl_regions) while the
 * windowless canvas shows on the Windows profile (their count into out, room for max), else -1; then, before that
 * present alone, the n regions rg it scanned with the bounding rectangle of the pixels holding a changed entry in each
 * (bb, empty: none) and of those in none (rest), every such pixel of the screen in one of them (n < 0: none given) */
int present_pal_regions(PresentRect *out, int max);
void present_core_pal_parts(const PresentRect *rg, const PresentRect *bb, int n, const PresentRect *rest);
/* MODERN-43 (wl.c): the last pwl_frame's own damage (the arrangement's, M taken again, M's colours: canvas pixels;
 * the whole canvas on a full compose): 1 with *out, 0 when it did not compose the canvas */
int pwl_frame_own(PresentRect *out);
/* MODERN-43 (pmod_comp.c): the frame rectangle of frame f's tiles meeting frame rectangle c whose client pixels may
 * show a classic colour (a fallback, unverified or MEMO_UD pixel) or read the palette (TF_PC, TF_SPEC): 1 with *out
 * (empty when none), -1 unknown */
int pmod_pal_tiles(const PresentFrame *f, const PresentRect *c, PresentRect *out);
/* MODERN-43 (pmod_comp.c): a palette animation step presents only the screen pixels whose entry changed (gdi_pal.c);
 * the Modern compose's client pixels that depend on the palette apart from those (a kept pixel that read a changed
 * entry or group, one not kept and not composed again at its own step, a forgotten one), as the frame rectangle of the
 * frame f's tiles holding one (the canvas's while it shows, else the screen's) into *out (empty: none) and 1; 0 when
 * no entry changed since the last compose; -1 unknown (the whole frame composed again, as before).  anim_clean as
 * pmod_pal_jobs's.  Their tiles' flags found clean are refreshed.  skip (NULL: none): a frame rectangle whose tiles are
 * left out (the caller composes none of it: under the map layer) */
struct PresentLayout;
int pmod_wl_pal_rect(const PresentFrame *f, int32_t cw, int32_t ch, const struct PresentLayout *L, int anim_clean,
                     const PresentRect *skip, PresentRect *out);

/* MODERN-43 (wl.c): rectangle lists.  pwl_list_add adds r (empty: nothing) to list l of n rectangles (room for max,
 * at least 1) so that their union holds it: inside one, nothing; else joined to one it meets or touches when their
 * bounding rectangle is larger than both by at most a quarter of the smaller, else added, else (full) joined to the
 * one it grows least; a grown one takes those it now joins.  The new count */
#define PWL_LIST_MAX 16
#define PWL_PARTS_MAX 24
int pwl_list_add(PresentRect *l, int n, int max, const PresentRect *r);
/* MODERN-43: for the next pwl_frame alone: the n frame rectangles (at most PWL_PARTS_MAX) whose union holds every
 * frame pixel changed since the last pwl_frame (present.c: a core present's parts, the only damage of the frame;
 * NULL or n < 0: none given).  pwl_frame maps each by itself, unless the frame's damage lies outside their bounding
 * rectangle (then the damage whole, as before).  MODERN-44: tags (NULL: none) gives each part's region (pwl_regions;
 * -1: any): a tagged part's changed pixels lie in that region's source rectangle, so it is mapped through that region
 * alone (a palette step's colours on the map, whose rectangle also meets the World Map's and the Status window's
 * sources where they lie over the map: not their columns too) */
void pwl_frame_parts(const PresentRect *parts, const int *tags, int n);
/* MODERN-44: the canvas's regions, the frame rectangles its pieces and floats take pixels from, in a fixed order (the
 * pieces PWL_M .. PWL_B, an off one empty, then the floats): their count into out (room for max), -1 while the
 * canvas's arrangement is not active or they do not fit */
#define PWL_REGIONS (PWL_PIECES + 1 + PWL_FLOATS)
int pwl_regions(PresentRect *out, int max);
/* MODERN-43: the last pwl_frame's canvas damage as a list (its union the damage pwl_frame gave; each composed by
 * itself): the count (at most PWL_LIST_MAX) into out (room for max), -1 when not listed (the whole canvas composed,
 * or not composed) */
int pwl_frame_list(PresentRect *out, int max);
/* PERF-68 (step 4): for the next pwl_frame alone: the n frame rectangles (n at most PRESENT_PARTS_MAX; NULL or n < 0:
 * none) that hold every frame pixel changed inside the frame's damage since the last pwl_frame (a profile's parts:
 * present_frame_parts).  When the canvas is composed in part (not whole, no MODERN-43 parts, not SNES) pwl_frame
 * composes the canvas only at its own damage, the bar, the floats and an extended Status window over the damage (as
 * before: their pixels are not one frame pixel moved), and each part through the map, the World Map and an
 * unextended Status window.  pwl_frame's damage and list are unchanged */
#define PWL_COVER_MAX 512
void pwl_frame_cover(const PresentRect *parts, int n);
/* PERF-68 (step 4): the canvas rectangles the last pwl_frame composed by a cover (their union holds every canvas pixel
 * it changed; each inside its damage): their count (at most PWL_COVER_MAX) into out (room for max), -1 when it did not
 * compose by a cover or they do not fit */
int pwl_frame_cover_list(PresentRect *out, int max);

#endif /* CIV_PRESENT_WL_H */
