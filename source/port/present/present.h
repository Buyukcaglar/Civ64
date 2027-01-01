/*
 * present.h - the presentation layer's entry points (extension prompt 5.1..5.3 and 5.7;
 * DESIGN.md 12).  present/ reads the emulation and makes pictures; it never changes core-visible
 * state, the emulated clock or the base frame trace (invariant P0).
 *
 * Callers:
 *  - platform/w16: present_core_frame (w16_present, inside the observer's guard, then host_present),
 *    present_cursor (SetCursor), present_tick (through obs_tick);
 *  - the back ends: present_set_view for their picture buffer (the client size), present_view_point
 *    for the mouse, the options, the profile requests and the tick clock (profile.h);
 *  - tests and the harness: the options, the layout, the shown frame, the profiles.
 * The back end shows what present/ drew through host_show (host.h).  Portable C (prompt 1).
 */
#ifndef CIV_PRESENT_H
#define CIV_PRESENT_H

#include <stdint.h>

#include "frame.h"
#include "profile.h"
#include "scale.h"

/* Forgets every frame, the view, the profiles' registration (the Windows profile alone, visible),
 * a pending request, the tick's state, the hooks and the game's cursor (start of a run; the back
 * ends call it before the first present).  The options keep their values. */
void present_reset(void);

/* --scale-mode, --filter, --aspect (PresentPolicy, PresentFilter, PresentAspect).  A change draws
 * the whole client again. */
void present_set_options(int policy, int filter, int aspect);
void present_get_options(int *policy, int *filter, int *aspect);
/* Experimental 1:1 (branch experimental/one-to-one-pixels; the user's request of 2026-10-25): on, while the game is
 * in play every frame of both graphics - the game screen with the emulated Win16 windows, the DOS frames, the
 * windowless canvas - is drawn one host pixel per pixel (scale.h PRESENT_ONE), and the game screen is the client's size
 * in host pixels.  Before play the policy above applies.  A change draws the whole client again; the game screen
 * follows at the game's next message loop (F110).  present_set_one_to_one gives the new state. */
int present_set_one_to_one(int on);
int present_one_to_one(void);
/* MODERN-47 (the user's request of 2026-11-09 about 15:10 UTC; ppop.h; docs/ext-POPUP-record.md): Options > Display >
 * Scaling > "Original pixel density (1:1)" > "Draw popup content at" n = 1 (as before), 2 or 3.  While 1:1 applies and
 * n > 1, the windows the game opens over the map (the popups: every shown top-level Win16 window but the map window,
 * the World Map and the Status window, the DOS boxes, the windowless canvas's window floats, the Amiga and Atari ST
 * dialogs over their play page) are shown n times larger (by nearest neighbour, the largest factor up to n at which
 * they fit the client), and the in-play pages of their own (the DOS 320 x 200 screens, the Amiga and Atari ST pages) are
 * laid out at n times their 1:1 step.  Presentation only: the game's screen, windows, messages, timing and RNG are as
 * at 1x; the input follows (present_pop_point).  present_set_popup_scale gives the factor set (1..3). */
int present_set_popup_scale(int n);
int present_popup_scale(void);
/* MODERN-47: a client point (hx, hy) that shows a magnified popup pixel to the client point that pixel has at 1:1
 * (*sx, *sy; the picture the core and the layout know): 1; 0 elsewhere (not in the magnified rectangle, over the menu
 * loop's drop-downs, the back end's own deliveries under present_pop_raw, the layer off).  With always, every point
 * maps (a press latched on a popup: its drag beyond it).  present_pop_tracking: 1 while the system's move or size loop
 * runs (a latched caption drag follows the pointer one to one). */
int present_pop_point(int32_t hx, int32_t hy, int32_t *sx, int32_t *sy, int always);
/* MODERN-56 (the user's request of 2026-11-14: Options > Scaling > "Draw World Map and Status Windows at:" 1x, 2x, 3x,
 * under "Draw popup content at:"; docs/ext-POPUP-record.md MODERN-56): while 1:1 applies and n > 1, the play screen's
 * World Map and Status windows (the Win16 windows, the DOS panels drawn in them, the windowless canvas's W and S
 * pieces, the Amiga and Atari ST play page's minimap and status panel) are shown n times larger (ppop_fit_tools: the
 * largest factor up to n at which both fit), under the popups; in the Modern graphics composed at n times the 1:1 scale
 * (not pixelated).  Presentation only, as the popups'.  present_pop_point's return is then the layer of the point (1 a
 * popup, 2 the World Map, 3 the Status window); a press latched there passes that layer as always.  The factor set
 * (1..3). */
int present_set_tool_scale(int n);
int present_tool_scale(void);
/* DISPLAY-69 (N; the user's request of 2026-11-26): while 1:1 applies in the Modern graphics' windowless play, the
 * canvas's menu bar and its popups shown n times larger (default 2; the canvas makes room, wl.h pwl_set_bar_scale);
 * their input follows (present_pop_point: layer 4 the bar, 5 its popups).  The factor set (1..3). */
int present_set_menu_scale(int n);
int present_menu_scale(void);
int present_pop_tracking(void);
/* MODERN-47: the back end's own mouse deliveries at 1:1 view points (the OS native windows' frame parts): on (nesting)
 * while they are made, so that present_pop_point leaves them as they are */
void present_pop_raw(int on);
/* MODERN-47: a view rectangle of the 1:1 picture (an OS native window's body) to where it is shown: its magnified place
 * when it lies in the popups' rectangle (1), else unchanged (0) */
int present_pop_view_rect(PresentRect *v);
/* MODERN-26 (present.c, the layout hold): 1 while the window keeps its picture until the game's screen follows a new
 * layout (a switch of 1:1 in play, a game's first map with the native windows), and while Modern's whole view after it
 * is not shown yet; the native windows' host windows keep their place and pixels meanwhile (game_windows.inc). Host
 * clock only: always 0 in the headless and review runs. */
int present_picture_held(void);
/* MODERN-35 (present.c): 0 before the game's windows are made (present_game_screen), 1 after, under the host clock;
 * -1 under the other tick clocks (the headless and review runs: no hold). Modern's load page is kept through a load
 * from the title while it is 0 (pmst_view.c), then the layout hold keeps that picture. */
int present_game_made(void);
/* MODERN-27: the verify mode, a diagnosis (the back end sets it from CIV64_MODERN_VERIFY; 0 otherwise): each Modern
 * pass's view compared with a compose without the memo and caches (the speed log's X lines) */
extern int present_verify_on;
extern const char *present_verify_dump;   /* a path's prefix: the first differing views as PPM images, or NULL */
/* PERF-68: 1 (the default): a scale site writes and shows only the pixels its scale changed (present.c g_chg_rg); 0
 * (CIV64_REGIONS=0 in the environment, a diagnosis: read by the layer itself at the first present_set_view, so every
 * back end has it): every stage takes its rectangle whole, as before PERF-68 */
extern int present_regions_on;
/* PERF-68: valid during host_show only (beside present_show_reason).  NULL: the show's rectangle whole.  Otherwise
 * its box is host_show's rectangle and its spans hold every pixel of the window's picture this show changed: a back
 * end that keeps copies of the picture (the macOS surfaces) copies those alone; one that blits the rectangle from
 * the picture itself (Win32) need not ask */
const PresentRegion *present_show_region(void);
/* PERF-68 (step 2): called by a profile's frame() before it returns, at most once a call: the n rectangles `parts`
 * (at most PRESENT_PARTS_MAX; 0: none) hold every pixel of its frame that changed since its damage was last taken,
 * all of them inside the damage rectangle `box` it returns now.  The layer then compares and draws those alone
 * (present.c scale_fine); a pixel the list leaves out stays as it was drawn, so when in doubt the rectangle is
 * wider, or the call is not made.  n < 0, n above PRESENT_PARTS_MAX, box NULL, or no call: not known (the damage
 * rectangle whole, as before); a list whose box is not the damage the layer then gets (widened by a wrapper) is
 * dropped */
void present_frame_parts(const PresentRect *box, const PresentRect *parts, int n);
/* the policy the visible frames are laid out with now: PRESENT_ONE while 1:1 applies, else the option's */
int present_layout_policy(void);
/* the layout of a w x h frame of the visible graphics in a cw x ch client with the policy, aspect and (1:1) whole
 * step in use now (the map layer lays the core's frame out with it, as the view does) */
void present_layout_frame(PresentLayout *L, int32_t cw, int32_t ch, int32_t w, int32_t h);
/* 1 while 1:1 applies (the option on and the game in play).  The map zoom has no level out beyond normal meanwhile
 * (pmap.h pmap_request_zoom refuses it; a level out returns to normal when 1:1 begins to apply). */
int present_one_to_one_active(void);
/* FILTER-65: 1 while the filters Smooth and Scale2x / Scale3x can change the picture shown now: an art pixel of the
 * frame, or of the zoomed map drawn now, is larger than one client pixel on an axis (0: 1:1 with the Windows graphics
 * at zoom 0 and below, where the art's pixels are the screen's) */
int present_filter_effect(void);
/* Cached presentation-only wait: fresh actions are inert; owned physical
 * releases still reach their original input owner. Safe at host arrival. */
int present_input_suspended(void);
/* Amiga's native16-pixel map cells: presentation-only viewport extent for the
 * current host client, capped at one80x50 world plus its sidebar: the client
 * at the scale of a 320x200 page (the policy and gameplay aspect; 1:1 its own
 * whole step), so play follows the window like DOS (2026-10-29).
 * No emulated game-screen size or Windows/DOS layout is changed. */
int present_amiga_game_size(int32_t *w,int32_t *h);
int present_atari_game_size(int32_t *w,int32_t *h);
/* NW-10 (docs/native-windows-record.md 16): the Amiga and Atari ST play page under OS native windows. The back end
 * says whether it shows the OS native windows (the subtype in effect, windowed); with the Amiga or Atari ST graphics
 * visible (present_native_panels) their play page then grows by its left column and its bar (present_amiga_game_size)
 * and, while that page shows (its map view or a dialog over it), is laid out with its map part at the client's corner
 * (present_panels_active; the column and the bar lie left of and above the client in the view's coordinates).
 * present_panel_render draws view rectangle v (view pixels, which may lie outside the client) of the visible frame at
 * the view's layout into dst (its width x height, XRGB, top-down), with scaler `which` (0 or 1): 1, or 0 without a
 * layout or with an empty v. Presentation only. */
void present_set_native_panels(int on);
int present_native_panels(void);
int present_panels_active(void);
int present_panel_render(int which, const PresentRect *v, uint32_t *dst);
/* MODERN-56: the factor of the Amiga and Atari ST panels under OS native windows (present_set_tool_scale's while 1:1
 * applies and the play page's panels show, else 1): the back end shows a panel's view rectangle that many times larger
 * from its top left corner (present_panel_render draws such a rectangle: its pixels n times the view's, from the
 * rectangle's corner), and a client point of it is the view point (v.l + x / n, v.t + y / n) */
int present_tool_panel_n(void);
/* Extension CRT (crt.h; the user's request of 2026-10-17): "CRT scanlines" on or off, the whole client drawn again
 * at once; it filters the scaled picture in both graphics profiles.  present_set_crt gives the new state. */
int present_set_crt(int on);
int present_crt(void);
/* extension CRT3 (tests): the filter's scanlines over the shown frame now (its source rows; the DOS A frame's 200
 * rows double-scanned: 400; extension CRT4: every frame double-scanned, the Windows screen's 480 rows: 960), 0 while
 * the filter has no tables */
int32_t present_crt_rows(void);
/* Extension CRT5b (the user's addition of 2026-10-21 about 00:30 UTC: in a window the scanlines shrank with the
 * picture; they shall look as full screen at every size): the back end gives the full-screen client size of the
 * monitor its window is on (w or h < 1: none, the window's own image is the reference); while "CRT scanlines" is on
 * a change draws the whole client again.  The scanlines are then spaced as over the image rows the shown frame has
 * full screen there (present_crt_period_rows, crt.h present_crt_set_period).  Extension CRT6 (the user's report of
 * 2026-10-22: the gameplay's scanlines super-fine): the Windows game screen, the windowless canvas and every DOS frame
 * in play take the accepted screen of their graphics as the base instead (the 640 x 480 Windows screen, 960
 * scanlines; the DOS 320 x 200 title at the intro's aspect item, 400), laid out full screen on that monitor;
 * present_crt_period_rows gives the base's image rows and present_crt_rows its scanlines. */
void present_set_screen(int32_t w, int32_t h);
int32_t present_crt_period_rows(void);
/* extension A43: the aspect (scale.h) a w x h frame of the visible profile is laid out with now: the gameplay item's
 * while the profile is in play (profile.h in_play), else the intro item's for a 320x200 frame (profile.h
 * square_only), else square.  The map layer lays the core's frame out with it, as the view does. */
int present_layout_aspect(int32_t w, int32_t h);

/* The presentation part of the core's present (w16_present, inside the observer's guard; draft A
 * 8.3): the w x h virtual screen of palette indices (rows w bytes apart; 640x480 until the game
 * screen, FIDELITY F105) and the 768-byte system palette, with the rectangle *r that changed.  The
 * Windows frame is updated first (a new size makes a new frame, wholly changed, and *r becomes the
 * whole frame), then every registered profile's on_core_present runs; when the visible profile
 * shows the core frame, its damage is shown (reason PRESENT_SHOW_CORE).  The caller then calls
 * host_present with the screen and *r, unconditionally (the core frame: the base frame trace and
 * --dump-frames), whatever the profile. */
void present_core_frame(const uint8_t *screen, int32_t w, int32_t h, const uint8_t *rgb768,
                        PresentRect *r);
/* present_core_frame, then host_present with the same screen and rectangle (tests) */
void present_core(const uint8_t *screen, int32_t w, int32_t h, const uint8_t *rgb768, int32_t x0,
                  int32_t y0, int32_t x1, int32_t y1);

/* The game screen's size for the current view (FIDELITY F105, DESIGN.md 12.4): the client in
 * logical pixels of the current layout of a 640x480 frame, floor(cw * 640 / sw) x
 * floor(ch * 480 / sh), clamped to [640, maxw] x [480, maxh].  0 without a view.  It reads only
 * 640x480, the client size and the policy, never the visible profile or its frame (P0, decision K1;
 * draft A 1 item 2). */
int present_game_screen(int32_t maxw, int32_t maxh, int32_t *w, int32_t *h);
/* FIDELITY F110: the game screen while the game runs, at the scale present_game_screen last used
 * (its laid-out 640x480 size, kept until present_reset; the first call records it when none is),
 * or at the largest smaller one at which a 640x480 frame still fits the client: a larger client
 * gives a larger screen, never a larger scale.  0 without a view.  Profile-independent as above. */
int present_game_screen_follow(int32_t maxw, int32_t maxh, int32_t *w, int32_t *h);

/* The back end's picture buffer: cw x ch XRGB pixels, top-down, owned by the back end; NULL (or a
 * size below 1) when there is none.  present/ draws the whole client into it at once and shows it
 * (reason PRESENT_SHOW_VIEW). */
void present_set_view(uint32_t *bits, int32_t cw, int32_t ch);
/* PERF-68 (outside item 5): 1 while no part of the back end's window can be seen (minimised, fully covered, its
 * Space not shown, the application hidden), 0 again when it can (the default; a back end that never calls it, as
 * Win32, presents as always).  Meanwhile the game runs on and the profiles advance, but nothing is scaled into the
 * view or shown (the ticks' steps 7 and 8, the core present's scale and show); seen again after a skipped draw, the
 * whole client is drawn and shown once at the next tick (show_all, as a switch's redraw) */
void present_set_occluded(int occluded);
/* MODERN-25 (ptrace.h): the back end painted the window's client rectangle (l, t, r, b) from the picture buffer (its
 * WM_PAINT): a line of the present trace when it is open */
void present_trace_paint(int32_t l, int32_t t, int32_t r, int32_t b);

/* A client point of the view to the visible frame's point (scale.h present_map_point): 1 on the
 * image, 0 when clamped to its nearest pixel. */
int present_view_point(int32_t hx, int32_t hy, int32_t *lx, int32_t *ly);
/* Extension WL: present_view_point with the windowless canvas's parts (wl.h pwl_point): *part (may be NULL) the part
 * whose translation mapped the point, -1 none; part_in >= 0 maps through that part (a latched press's), clamped to the
 * frame.  Without the canvas shown it is present_view_point (*part -1). */
int present_view_point_part(int32_t hx, int32_t hy, int part_in, int32_t *lx, int32_t *ly, int *part);

/* Extension WL (docs/ext-WL-record.md): the windowless play mode, a presentation option.  On, play is shown as one
 * canvas of the three game windows' clients and the menu bar without their chrome (wl.h) while the map window is
 * shown; a change draws the whole client again.  1, or 0 when refused (CIV_OBSERVER 0 refuses on).  Reads and writes
 * presentation state only (P0). */
int present_set_windowless(int on);
int present_windowless(void);           /* the option */
int present_windowless_showing(void);   /* 1 while the canvas is the shown frame */
/* OPT-DISPLAY-MODEL-02 (pdisplay.h): why a display change waits now, PDISPLAY_BUSY_CAPTURE while the emulated capture
 * is held (a game window, or w16's menu, scroll, move or size loop), else 0; 0 without the observer. Read only. */
unsigned present_display_busy(void);
/* Extension WL5 (docs/ext-WL5-record.md): the windowless Windows menus' background image from the bytes of the
 * user's PNG file (wl.h pwl_menu_png; data NULL: none): 1 used, 0 refused (WL4's game tile).  Presentation only. */
int present_set_menu_png(const uint8_t *data, uint32_t size);

/* The current layout of the visible frame in the view (NULL before a view is set); the back end's
 * cursor factors follow it (scale.h present_cursor_factors_of). */
const PresentLayout *present_view_layout(void);

/* Extension UX1: the factors at which the back end draws a profile's own pointer
 * (host_set_cursor_pixels; one argb pixel per DOS pointer pixel): scale.h present_pointer_factors_of
 * for the visible frame's current layout and the layout of the Windows frame at its current size
 * (640x480, or the game screen, FIDELITY F105) in the same view with the same options, so the DOS
 * pointer has the Windows game cursor's pixel size; 1 x 1 without a view.  Reads presentation state
 * only (P0). */
void present_pointer_factors(int *kx, int *ky);

/* The visible profile's frame (the Windows profile: the RGB conversion of the virtual screen). */
const PresentFrame *present_shown_frame(void);

/* The Windows frame, whatever profile is visible: the core's XRGB frame, current from every core
 * present on (updated before any on_core_present; draft A 8.3, A-B5); read-only, valid until the
 * next core present.  The harness's relation check and area B's A canvas read it. */
const PresentFrame *present_core_xrgb(void);

/* The visible frame as 8-bit indices with its 256-entry table, when the visible profile has one
 * (an N frame from D4 on; A-B8): 1, else 0.  The 8-bit dumps (tick-NNNNN.bmp). */
int present_shown_indexed(const uint8_t **px, int32_t *w, int32_t *h, uint8_t rgb768[768]);

/* The cursor route (draft A 8.5; RV1-7): the game's current cursor changed (w16_SetCursor, inside
 * the observer's guard): `res` its RT_CURSOR resource (`len` bytes, living for the run), or NULL
 * with `idc` a predefined IDC_* number, or NULL with 0 for no cursor.  It is kept (present_reset
 * forgets it) and issued: the visible profile's own pixels when its cursor callback gives them
 * (host_set_cursor_pixels, drawn at present_pointer_factors), else exactly this cursor
 * (host_set_cursor, drawn at the visible layout's cursor factors).  A switch, a frame-size
 * change and a tick whose profile reports a changed pointer issue it again.  Never changes emulated
 * state. */
void present_cursor(const uint8_t *res, uint32_t len, uint16_t idc);

/* Extension CUR1 (the user's direction of 2026-10-22 about 11:40 UTC; docs/ext-CUR1-record.md): in the Windows
 * graphics the menu bar and an open drop-down menu always show the game's Windows torch cursor (its cursor 129),
 * windowed and in windowless play, during a drag that started elsewhere and while a menu is open; everywhere else the
 * game's own cursor as before.  Presentation only (P0): what the host shows, never the game's cursor (w16_SetCursor's
 * state) or its input.
 *  - present_menu_at: 1 when client point (hx, hy) of the view shows a menu area of the Windows graphics: the menu bar
 *    of a shown top-level window within its visible region, or a popup open in the menu loop (frame rectangles kept
 *    at the ticks inside the observer's guard; the windowless canvas: its bar piece, and its floats and pieces
 *    through their frame points); 0 elsewhere, outside the image, for the DOS graphics, during the Birth
 *    synchronisation's view and under CIV_OBSERVER 0.  Its first call starts the keeping (a run without a host that
 *    asks keeps nothing).  Reads kept presentation state only, so a back end's window procedure may call it.
 *  - present_menu_cursor: the torch's RT_CURSOR resource (living for the run), kept when the game's cursor 129
 *    passed present_cursor; 0 before that (*res NULL).
 *  - present_menu_cursor_art: MODERN-14: while Modern shows the Windows graphics, the pack's art for the torch
 *    (pmod.h PmodCursorArt; GROUP_CURSOR/129), which the back end shows over the menu areas instead: 1, else 0.
 *  - present_menu_gen: changes whenever the kept menu areas change (a back end re-checks the pointer).
 *  - present_menu_test: tests give the kept areas (n frame rectangles, n -1: back to the reads) and the torch. */
struct PmodCursorArt;
int present_menu_at(int32_t hx, int32_t hy);
int present_menu_cursor(const uint8_t **res, uint32_t *len);
int present_menu_cursor_art(struct PmodCursorArt *out);
uint32_t present_menu_gen(void);
void present_menu_test(const PresentRect *areas, int n, const uint8_t *torch, uint32_t torch_len);
/* MODERN-37: the Amiga, Atari ST and SNES profiles, hidden, are not given the map drawing's probes that their listeners
 * do nothing for (present.c listen_probe): mode 0 (the default) under the host clock only, 1 under every clock (a
 * test's run beside one with -1), -1 never */
void present_test_hidden_skip(int mode);
uint64_t present_test_hidden_skipped(void);  /* the probes that skip has not delivered so far */
uint64_t present_test_hidden_skipped_at(void);  /* MODERN-39: those of them at the map drawing's named ids' sites */

/* The tick at an explicit virtual time (present_tick reads w16q_now_us; tests drive this one). */
void present_tick_at(uint64_t now_us);
/* Native presentation elapsed time: the live host's pause-aware clock when
 * selected by its display policy; explicit virtual time in headless runs. */
uint64_t present_animation_time(uint64_t virtual_now_us);
/* MODERN-17: whether the host's window has the keyboard (1 from the start; the host's WM_SETFOCUS and WM_KILLFOCUS):
 * Modern's pages show their gold focus edge and hover only while it has (Civ1RE) */
void present_set_focus(int focused);
int present_focus(void);

/* The Win32 back end's debug log at the run's end (draft A 5.3): the observer's presentation
 * diagnostics (w16q_diag) and the DOS store's accessor diagnostics, through host_log; nothing under
 * CIV_OBSERVER 0.  The harness writes the same to presentation-diag.log. */
void present_diag_log(void);

#endif /* CIV_PRESENT_H */
