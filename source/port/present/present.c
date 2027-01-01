/*
 * present.c - the presentation layer's state and entry points (present.h, profile.h; extension
 * prompt 5.1..5.3, 5.5, 5.7; DESIGN.md 12.5; claude/port/docs/verify/ext-d1-draft-A.md 7, 8).
 * Phase S1 made one profile and one logical frame (the RGB conversion of the virtual screen), scaled
 * into the back end's picture buffer by the current policy and shown.  Phase D3 adds the profiles
 * (the registered set, the visible one, a pending request), the presentation tick (7.2), switching
 * at the next tick (8.2), the re-layout when the visible frame changes its size (A-B6), the
 * profile-aware view functions with present_core_xrgb and present_shown_indexed (8.3) and the cursor
 * route (8.5).  Nothing here changes core-visible state: the emulation is read through w16q_* only
 * and the tick never reaches w16_present's state or the base trace (P0, draft A 1).  Portable C
 * (prompt 1).
 */
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>                             /* PERF-68: getenv, atexit (env_once) */
#include <string.h>
#include <time.h>                               /* PERF-68: the damage check's first line (env_once) */

#include "bs/pbs_assets.h"
#include "bs/pbs_view.h"
#include "crt.h"                               /* extension CRT */
#include "dos/pdos_common.h"
#include "dos/pdos_reskin.h"                   /* extension D6f: pdos_reskin_diag */
#include "host.h"
#include "input.h"
#include "modern/pmst.h"                     /* MODERN-16: Modern's startup screens */
#include "modern/pmsk.h"                     /* MODERN-19: the game-style overlays */
#include "pamiga_profile.h"
#include "patari.h"
#include "pnative_zoom.h"
#include "psnes_profile.h"                     /* OPT-GFX-SNES-02 */
#include "observe.h"
#include "pmap.h"
#include "pmap_int.h"                          /* MODERN-18: the map layer's clip (pmsk_over_layer) */
#include "pkit.h"                              /* MODERN-57: the mod kit */
#include "pmod.h"                              /* MODERN-02b/03: Modern's probes and compositor */
#include "ppop.h"                              /* MODERN-47: the popup layer's transform */
#include "present.h"
#include "slots.h"
#include "w16_obs.h"
#include "wl.h"                                /* extension WL: the windowless play mode */
#include "pdisplay.h"                          /* OPT-DISPLAY-MODEL-02: why a display change waits */
#include "psmooth.h"                           /* FILTER-65: the smoothing filters */
#include "pspeed.h"                            /* MODERN-23: the speed log */
#include "ptrace.h"                            /* MODERN-25: the present trace */
#include "dosx/pdosx_route.h"            /* MODERN-52: the DOS profile's instances (after the DOS headers) */

#define CORE_W 640                    /* the virtual screen until the game screen (F105) */
#define CORE_H 480
#define IDC_ARROW_NUM 32512u          /* the back ends' cursor before the game sets one */

static int g_policy = PRESENT_INTEGER;
static int g_filter = PRESENT_NEAREST;          /* the layouts' filter: PRESENT_NEAREST or PRESENT_SHARP */
/* FILTER-65 (psmooth.h): the option's filter, any PresentFilter; PRESENT_SMOOTH and PRESENT_SCALENX filter the
 * finished client picture (post_show), over a layout scaled with g_filter */
static int g_fmode = PRESENT_NEAREST;
static int g_aspect = PRESENT_SQUARE;
/* experimental 1:1 (branch experimental/one-to-one-pixels; present.h present_set_one_to_one): the option, and whether
 * the game has begun (present_game_screen: the game opens its map window) */
static int g_one;
static int g_game_on;
static int g_geometry_wait,g_wait_redraw,g_publish_switch_from=-1;
static int g_occl, g_occl_owed;               /* PERF-68 (outside 5): present_set_occluded; a draw skipped since */
static int occl_skip(void);
/* host time + 1 at which the pending core geometry was first seen, 0 none (viewport_ready) */
static uint64_t g_geometry_since;
/* the game screen's largest size (the host's maxw, maxh of present_game_screen: w16_int.h W16_SCREEN_MAX_W/H, the
 * original's largest map window 2560 x 1600 and the World Map/Status column beside it) */
static int32_t g_one_maxw = 2726;
static int32_t g_one_maxh = 1600;
/* MODERN-47 (present.h present_set_popup_scale; ppop.h): the popup layer.  The option (1..3); the popups of a frame of
 * the core screen's size read inside the observer's guard (frame rectangles, bottom to top; the menu loop's drop-downs
 * and the DOS drop-downs apart) and whether the system's move or size loop runs; the transform the window's picture
 * shows (g_popc: g_view = M(g_work), show()) and the one a Modern pass composes for (taken at its beginning, shown at its
 * end); the client pixels to copy again at the next show (a transform changed); the back end's raw deliveries; the page
 * factor the layout was made with (pop_page_n) */
#define POP_MAX 24
#define POP_EX_MAX 8
#define POP_READ_EVERY_US 8000u
typedef struct PopT {
    PpopXf xf;
    PresentRect ex[POP_EX_MAX];          /* client rectangles shown 1:1 above the popups */
    int nex;
    int npop;                            /* the popups in it (the speed log) */
    PresentRect pr[POP_MAX];             /* MODERN-48: their client rectangles (the sharp compose's, pop_sharp) */
    int npr;
    PpopXf tx[4];                        /* MODERN-56: the World Map's and the Status window's transforms (ppop_fit_tools;
                                            n 0 or 1: 1:1), under the popups'; DISPLAY-69 (N): [2] the menu bar's,
                                            [3] its popups' (POP_L_BAR, POP_L_DROP), above them */
} PopT;
/* DISPLAY-69 (N; the user's request of 2026-11-26: "in 1:1 modern graphics top menu extremely small draw them 2x by
 * default"; present.h present_set_menu_scale): the windowless canvas's menu bar and its popups shown g_mbar_n times
 * larger while 1:1 applies in the Modern graphics (wl.h pwl_set_bar_scale: the canvas makes room) */
static int g_mbar_n = 2;
static int g_pop_n = 1;
/* MODERN-56 (present.h present_set_tool_scale): the option "Draw World Map and Status Windows at:" (1..3) and the two
 * windows' frame rectangles read with the popups (pop_read; empty: not shown) */
static int g_tool_n = 1;
static PresentRect g_toolf[2];
static PresentRect g_popf[POP_MAX];
static int g_popf_n;
static PresentRect g_popfx[POP_EX_MAX];
static int g_popfx_n;
static int g_pop_track;
static uint64_t g_pop_read_us;
static PopT g_popc;
static PopT g_pop_pass;
static int g_pop_passv;
static PresentRect g_pop_dirty;
static int g_pop_raw;
static int g_lay_popn = 1;
/* the zoom layer's part (pop_map): the clip generation the shown transform agrees with, since when a transform waits
 * for the layer (host microseconds; 0: none), and an option's change (no wait) */
#define POP_MAP_WAIT_US 300000u
static uint32_t g_pop_mgen;
static uint64_t g_pop_mwait;
static int g_pop_mnow;
/* MODERN-48: the magnified compose (pop_sharp_part); MODERN-56: one for each layer (POP_L_POPUPS, the World Map's
 * POP_L_WM, the Status window's POP_L_ST), the sharp functions working on g_shp[g_shl] */
enum { POP_L_POPUPS = 0, POP_L_WM = 1, POP_L_ST = 2, POP_L_BAR = 3, POP_L_DROP = 4, POP_LAYERS = 5 };
typedef struct PopSharp {
    uint32_t *v;                        /* the magnified compose (cw x ch, rows cw apart) */
    size_t vn;
    uint32_t *snap;                     /* its 1:1 source as composed */
    size_t snapn;
    int ok;
    PresentLayout L;
    uint64_t at;                        /* the last compose of changed tiles (host time) */
    PresentRect pend;                   /* source pixels changed and not composed yet (put off) */
    uint64_t cost;                      /* that compose's own time (us): the next one at least POP_SHARP_COST_X times
                                           as far (the steps' pacing by their cost) */
    PresentScaler sc;                   /* the classic picture at the magnified layout */
} PopSharp;
static PopSharp g_shp[POP_LAYERS];
static int g_shl;
#define g_popv (g_shp[g_shl].v)
#define g_popv_n (g_shp[g_shl].vn)
#define g_popsnap (g_shp[g_shl].snap)
#define g_popsnap_n (g_shp[g_shl].snapn)
#define g_popsnap_ok (g_shp[g_shl].ok)
#define g_popsnap_L (g_shp[g_shl].L)
#define g_popsharp_at (g_shp[g_shl].at)
#define g_pop_pend (g_shp[g_shl].pend)
#define g_popsharp_cost (g_shp[g_shl].cost)
#define g_popsc (g_shp[g_shl].sc)
static uint32_t *g_view;              /* the back end's picture buffer (NULL: none) */
/* MODERN-25 (F1, F2: docs/modern-rendering-audit-20261105.md 3): the presentation draws into its own buffer (target()),
 * and a show copies its rectangle into the back end's (g_view), which the window paints from (WM_PAINT); g_hold the
 * client pixels a Modern pass is drawing: a show copies them only at the pass's end (or the press's response by
 * itself), so the window never shows the classic picture under a composite to come, nor a view in part */
static uint32_t *g_work;
static size_t g_work_n;
static PresentRect g_hold;
/* PERF-68 (step 1): the view side by the pixels a scale really changed.  A scale site (the tick's step 7, a core
 * present's) writes into the drawing only the pieces that differ from what it holds (scale.h present_scale_changed:
 * g_chg_rg, the pixels written); its show copies those into the window's picture (front_copy_region) and hands them to
 * the back end (present_show_region), which copies no more into its surfaces.  Only on the plain path (fine_ok, show's
 * last branch) and only while the window's picture is known to hold the drawing whole (g_same); everything else takes
 * its rectangle whole, as before: the rectangles, the shows and the pixels are the same either way.
 * present_regions_on 0 (CIV64_REGIONS=0 in the environment, read here for every back end: env_once): every stage
 * takes its rectangle whole */
int present_regions_on = 1;
static PresentRegion g_chg_rg;                 /* the last scale_fine's changed pixels (its box: the scale's `out`) */
static const PresentRegion *g_show_rg;         /* for the next show() alone (cleared at its entry): its scale's */
static const PresentRegion *g_host_rg;         /* during show()'s host_show: present_show_region */
static int g_lx_wrote;                         /* layer_ex wrote the drawing, or may have (its caller clears it) */
/* g_same: every client pixel of the window's picture (g_view) is the drawing's (g_work).  Found by comparing the two
 * (same_find: a fact, not an assumption about every path), kept by a show that copies all its scale site wrote
 * (show), lost at every other show and at every other taker of the drawing (target() outside a scale site, g_site).
 * Without it the pixels a scale leaves unwritten could be ones the window never got (a popup's magnified part, a
 * pass's held pixels, a filter's): the rectangle is then copied whole, as before */
static int g_same;
static int g_site;                             /* inside a scale site (its scale, its layer): target() is its own */
static uint32_t g_same_wait;                   /* shows to pass before the two are compared again (they differed) */
#define SAME_WAIT_SHOWS 16u
/* PERF-68 (step 2): the frame's parts.  A profile's frame() may say which pixels of its frame changed inside the
 * damage it returns (present_frame_parts: g_fp, g_fpn, g_fp_box, for the vframe under way alone).  vframe keeps the
 * list for the scale site that follows it (g_vp, g_vpn; -1: not known), and scale_fine compares and writes only the
 * client pixels that show those parts (g_cand_rg: present_scale_changed's `within`), not the whole rectangle.  The
 * scaler trusts the list: a pixel outside it stays as the drawing has it.  So a list is used only when
 *  (1) its box is the damage the profile returned at this take (a wrapper that widens the damage drops it),
 *  (2) the frame vframe returns is the profile's own (no windowless canvas made of it), and
 *  (3) the drawing held this frame's picture whole before this take (g_drawn): then a pixel outside the parts is
 *      already what present_scale would write there.  A take that was not drawn whole (the layout hold, Modern's
 *      deferred frames, a cover's skip, a pass) or another writer of the drawing (the map layer, Modern, a filter's
 *      clean image) leaves the drawing unlike the frame somewhere: the next rectangles are compared whole (step 1's
 *      way, which reads the truth at every pixel) until a scale of the whole frame.
 * The DOS profile's class A frames give parts (step 3); in windowless play the canvas composed by them gives its own
 * (step 4: pwl_frame_cover_list) */
static PresentRect g_fp[PRESENT_PARTS_MAX];
static int g_fpn = -1;
static PresentRect g_fp_box;
static PresentRect g_vp[PRESENT_PARTS_MAX];
static int g_vpn = -1;
static PresentRegion g_cand_rg;                /* scale_fine's: the client pixels that show the parts */
/* g_drawn: the frame whose picture the drawing (g_work) holds at every image pixel, scaled by g_scaler, but for the
 * frame's changes not taken yet (g_drawn_px: its pixels then); NULL: not known.  Set at the end of a scale site that
 * drew all of what vframe took and wrote nothing else (drawn_note); lost at every take (vframe: until that site's
 * end), at every other taker of the drawing (target() outside a scale site), with a new layout or buffer */
static const PresentFrame *g_drawn;
static const uint32_t *g_drawn_px;
static int g_vf_drawn;                         /* vframe's: the drawing held its frame before this take */
/* PERF-68 (main2): the shadow, a copy of g_drawn's pixels (scale.h present_scale_source) for the layouts that compare
 * at the frame's resolution (whole factors above 1:1, or fit with the nearest filter): g_sh_ok says that g_sh holds
 * the pixels of frame g_sh_f (g_sh_px, g_sh_w x g_sh_h) whose picture the drawing holds (g_drawn's), kept with it at
 * each scale site's end (drawn_note: the whole frame copied when it was scaled whole, else the take's damage when the
 * site did not compare it); lost with g_drawn.  g_sh_site: this site's scale compared and copied its damage */
static uint32_t *g_sh;
static size_t g_sh_n;
static const PresentFrame *g_sh_f;
static const uint32_t *g_sh_px;
static int32_t g_sh_w, g_sh_h;
static int g_sh_ok;
static int g_sh_site;
static PresentRegion g_cand_src;               /* scale_fine's parts at the frame's resolution (present_scale_source) */
/* PERF-68 (main2): the filters by region.  g_psame: every client pixel of the window's picture is the filters' picture
 * of the clean image (post_show's of the whole client), found by filtering the whole client into a buffer of its own
 * and comparing (psame_find), kept by a show that filters the region its scale changed (post_show_region), lost at
 * every other show and every other writer of the clean image (target() outside a scale site).  While it holds, a scale
 * site writes into the clean image only the pixels that differ (present_scale_changed) and the show filters those
 * pixels' reach alone, as rectangles (g_post_rg: the back end's region), not the whole rectangle */
static int g_psame;
static uint32_t g_psame_wait;
static uint32_t *g_pf_buf[2];                  /* psame_find's picture and middle picture */
static size_t g_pf_n[2];
static PresentRegion g_post_rg;
static int g_post_big;                         /* this scale site's damage large (scale_fine's filter path) */
static int g_post_skip;                        /* large damages left to scale whole (the last one's changes dense) */
#define POST_SKIP_SHOWS 8
static PresentRect g_vf_dmg;                   /* vframe's: the damage it returned */
/* layer_ex put pixels into the drawing that are not its frame's scaled, or may have (Modern's composes, the map
 * layer's put, a pass's steps; its caller clears it): the drawing no longer holds the frame.  Not set by the layer's
 * base area scaled again (pmap_restore: the frame's own pixels, g_lx_wrote alone) */
static int g_lx_over;
/* extension CRT (crt.h): "CRT scanlines" on; the clean client image the scaler and the map layer draw into while
 * it is on (g_cw x g_ch), and the filter's tables, which follow the layout */
static int g_crt_on;
static uint32_t *g_clean;
static int32_t g_clean_n;
static PresentCrt g_crt;
/* FILTER-65: the smoothing filter's stages for the layout, and its picture when "CRT scanlines" follows it */
static Psmooth g_sm;
static Psmooth g_sm_map;              /* the zoomed map layer's: the art's scale differs from the frame's there */
static PresentRect g_sm_box;          /* the layer's box filtered so at the last show (empty: none) */
static uint32_t *g_mid;
static int32_t g_mid_n;
static int32_t g_mon_w, g_mon_h;      /* extension CRT5b: the full-screen client of the window's monitor (0: none) */
static int32_t g_cw, g_ch;
/* F110: the laid-out size of a 640x480 frame when the game screen was asked (0: not yet) */
static int32_t g_game_sw, g_game_sh;
static PresentScaler g_scaler;
static int g_layout_ready;
static int32_t g_lay_w, g_lay_h;      /* the visible frame's size the layout was made for */
static int g_lay_aspect = PRESENT_SQUARE;   /* extension UX3: and the pixel aspect (frame_aspect) */
static int g_lay_wl;                  /* extension WL: and whether it was the canvas (pwl_showing) */
static int g_lay_one;                 /* experimental 1:1: and whether it was laid out one to one (one_active) */
static int g_lay_startup;             /* retained native startup frame, independently of core scene */
/* NW-10 (docs/native-windows-record.md 16) */
static int g_native_panels;           /* the back end shows the OS native windows (the subtype in effect) */
static int g_lay_panels;              /* the layout was made with the panels' crop (panels_active) */
static PresentScaler g_pscaler[2];    /* the two panels' renders (present_panel_render) */
/* the profiles (8.2): the registered ones, the visible one, the pending request (-1: none) */
static const PresentProfile *g_prof[PRESENT_PROFILES] = {&present_profile_windows, NULL};
static int g_visible = PRESENT_PROFILE_WINDOWS;
static int g_req = -1;
static int g_modern_req = -1;         /* MODERN-03c: present_modern_enable's value at the pending switch, -1 none */
static int g_mod_was;                 /* PERF-68: Modern was active at the last tick (tick_at_body: its end redraws) */
static int g_dos_req = -1;            /* MODERN-52: the DOS driver (instance) chosen for the next tick, -1 none */
/* the tick (7.2) */
static int g_tick_clock = PRESENT_TICK_VIRTUAL;
static uint32_t g_tick_period = PRESENT_TICK_PERIOD_US;
static uint64_t g_tick_last;          /* the throttle clock's time of the last show */
/* MODERN-18 (profile.h, docs/modern-performance.md): the budget under the host clock, and Modern's deferred core
 * frames: their frame damage not yet composed, and the pass in progress (frame rectangles scaled and composed in
 * order, slice by slice; the client rectangle composed so far) */
static uint64_t g_tick_gap;           /* the least time from the last show to the next (0: the period) */
static uint64_t g_slept_last;         /* the core's slept time at the last show (w16q_host_slept_us) */
static int g_show_due = 1;
static int g_mdefer_force;
static PresentRect g_mpend;
static int g_mpend_any;
#define MPASS_MAX 512
#define MPASS_BAND 8                  /* frame rows a row pass composes at a time (about 20 ms at 1920 x 1440) */
#define MPASS_SLICE 4                 /* the most frame rows of a job one compose takes (a job is cut so) */
static uint64_t g_mslice_us;          /* the recent cost of one compose of the pass (an average), for the budget */
static uint64_t g_pass_slept;         /* MODERN-18: the core's sleep (slept_us) at the pass's last slice */
static PresentRect g_mjob[MPASS_MAX];
static int g_mjobs;
static int g_mjob_i;
static uint8_t g_mjob_due[MPASS_MAX]; /* MODERN-18: a step pass's job: 1 a rectangle composed again (a cover came or went),
                                         2 an animated asset's step (pmod_due_step); 0 any other pass's */
static int g_mdue;                    /* MODERN-18: the pass holds the animated assets' step (mdue_add) */
static uint64_t g_mdue_us;            /* MODERN-18: its composing so far (pmod_due_paced_cost) */
static int g_mterr;                   /* MODERN-18: the animated terrain's step had its tick before the pending pass */
static PresentRect g_mout;
/* MODERN-25 (F2): a pass begun again when the core's picture changed where it has composed (a scroll, a window moved
 * while the pass composed the view before): g_mfr the frame pixels it composed, g_mchg the frame pixels whose index
 * changed since it began (content_note), g_mrestart its new beginnings since its last show (at most MPASS_RESTARTS:
 * a picture that keeps changing is shown as it is composed) */
static PresentRect g_mfr;
static PresentRect g_mchg;
static PresentRect g_mown;             /* the frame pixels whose index changed in the pass's own damage (its g_mchg at
                                          its beginning): the press's response shown first only over all of them */
static int g_mrestart;
#define MPASS_RESTARTS 4
/* MODERN-40: a scroll shift moved the picture (scroll_picture) and the pass after it has not been shown yet: that
 * pass's jobs are tall (pmod_pal_jobs_tall) and joined at most a quarter more, in an interaction too, so it composes
 * the strip the scroll brought in and the memo's forgets, not the moved part across the whole client (g_mpass_shift:
 * the pass running is such a pass) */
static int g_shift_pend;
static int g_mpass_shift;
static uint8_t *g_cidx;                /* the core screen's indices at its last frame (content_note) */
static int32_t g_cidx_w, g_cidx_h;
static int g_mclient;                 /* the pass ends with a show of the whole client (a new layout's borders) */
/* MODERN-23 (profile.h present_note_input): the player first */
static uint64_t g_input_at;           /* the last key or button event's host time (0: none yet) */
static int g_interact;                /* the last tick's: an interaction */
static int g_msk_due;                 /* MODERN-30: an option row's hover or focus changed (pmsk_poll): the tick's
                                         overlays paint it */
static int g_int_wait;               /* from a press until the pass holding the core's frames drawn since is shown */
static uint32_t g_int_gen;            /* the core's generation at that press (g_core_gen) */
static int g_mpass_dmg;               /* the pass in progress composes damage (mpass_begin), not only steps */
static uint32_t g_mpass_core;         /* the core's generation when it began: its frames up to this one */
static uint64_t g_int_gap;            /* in an interaction: the least time from a slice to the next */
static PresentRect g_mpart;           /* in an interaction: composed by the pass and not yet shown */
static uint64_t g_mpart_at;           /* its last show */
static int g_mresp_n;                 /* the pass's first jobs over the press's damage, shown by themselves first */
static uint32_t g_int_pre;            /* the press (g_int_gen) whose response was put before a pass in progress */
static int g_reason;                  /* the reason of the host_show in progress */
static PresentHooks g_hooks;
static uint64_t g_sample_next;
/* the cursor route (8.5): the game's current cursor, and whether pixels are shown */
static const uint8_t *g_cur_res;
static uint32_t g_cur_len;
static uint16_t g_cur_idc;
static int g_cur_set;                 /* the game has set a cursor (present_cursor) */
static int g_cur_pixels;              /* the host shows a profile's pixels */
static int g_cur_modern;              /* MODERN-14: the host shows the pack's art (modern_cursor) */
static uint32_t g_player_refusals;    /* the player's refused switches in this run (RV1-8) */
static int g_dos_located;             /* extension HM: a Locate recorded the DOS files in this run (profile.h) */
static const char *g_locate_hint;     /* the back end's hint, NULL: the window menu's (present_set_locate_hint) */
/* extension CUR1 (present.h present_menu_at): the Windows graphics' menu areas (frame rectangles) kept at the reads,
 * their generation, whether a host asked (the reads start then), the tests' areas, and the torch (cursor 129) */
#define MENU_RECTS 64
#define MENU_TORCH_ID 129u
typedef struct MenuAreas {
    int n;
    PresentRect r[MENU_RECTS];
} MenuAreas;
static MenuAreas g_menu;
static uint32_t g_menu_gen;
static int g_menu_want;
static uint64_t g_menu_read_us;       /* the host time of the last read (0: none yet) */
/* PERF-68: the windowless scene's reads at the ticks (wl.h pwl_read: the windows' places and visible regions, the
 * floats, the skin: about 3 us each, at every one of the 1,300 to 4,600 ticks a second of the game's clock and input
 * polls).  Under the host clock a tick puts its read off while the last one (a tick's, a core present's, an
 * option's) is younger than WL_READ_EVERY_US and no input came since, as the menu areas' and the popups' reads
 * (MENU_READ_EVERY_US, POP_READ_EVERY_US); a tick that goes on to compose or show reads first and decides again on
 * what it read (tick_at_body, g_wl_late), so nothing is ever composed on an arrangement older than its own tick's.
 * Never headless (its clock moves only in sleeps: every tick reads, as before), nor with Modern, a switch, the
 * Birth view, the geometry's wait or anything pending on the canvas */
#define WL_READ_EVERY_US 8000u
static uint64_t g_wl_read_us;         /* the host time of the last read + 1 (0: none, or input since: the next reads) */
static int g_wl_late;                 /* this tick's read was put off (wl_read_put_off) */
static int g_menu_tested;
static const uint8_t *g_torch_res;
static uint32_t g_torch_len;

/* ---- MODERN-25 (begin): the present trace (ptrace.h; off unless opened) ----
 * Every scale and compose into the back buffer and every show of it noted: present_scale and pmod_compose below are
 * these (the calls in parentheses are the functions themselves). */
static uint32_t g_core_gen;                    /* (MODERN-23, below) */
static int g_show_pass;
static int g_show_part;
static int g_show_resp;                        /* a pass's show of the press's response by itself */

static void tr_scale(PresentScaler *s, const uint32_t *px, uint32_t *dst, const PresentRect *fr, PresentRect *out)
{
    (present_scale)(s, px, dst, fr, out);
    if (ptrace_on && s == &g_scaler) {
        ptrace_scaled(&s->L, fr, g_core_gen, present_modern_active() && !pmst_shown());
    }
}

static void tr_compose(const PresentFrame *f, uint32_t *view, int32_t cw, int32_t ch, const PresentLayout *L,
                       PresentRect *out)
{
    PresentRect c = *out;
    PmodCompStats s0 = *pmod_comp_stats();
    (pmod_compose)(f, view, cw, ch, L, out);
    if (ptrace_on && present_modern_active()) {
        const PmodCompStats *s1 = pmod_comp_stats();
        ptrace_composed(L, &c, g_core_gen);
        /* the compose's pixels kept classic (fallback, unverified), drawn and reused (the memo's) */
        ptrace_note("comp", (int32_t)(s1->fallback - s0.fallback), (int32_t)(s1->unverified - s0.unverified),
                    (int32_t)(s1->drawn - s0.drawn), (int32_t)(s1->reused - s0.reused));

    }
}

/* PERF-68: the frame px scaled whole into dst by the scaler itself, untraced (the damage check's reference) */
static void scale_plain(const PresentScaler *s, const uint32_t *px, uint32_t *dst)
{
    (present_scale)(s, px, dst, NULL, NULL);
}
#define present_scale tr_scale
#define pmod_compose tr_compose

/* the trace's source of a show (show below) */
static int tr_src(int reason)
{
    if (g_show_part) {
        return PTR_SRC_PART;
    }
    if (g_show_resp) {
        return PTR_SRC_RESP;
    }
    if (g_show_pass) {
        return PTR_SRC_PASS;
    }
    return reason == PRESENT_SHOW_VIEW ? PTR_SRC_VIEW : reason == PRESENT_SHOW_CORE ? PTR_SRC_CORE : PTR_SRC_TICK;
}

void present_trace_paint(int32_t l, int32_t t, int32_t r, int32_t b)
{
    PresentRect c;
    if (!ptrace_on || !g_layout_ready) {
        return;
    }
    c.l = l;
    c.t = t;
    c.r = r;
    c.b = b;
    ptrace_show(&g_scaler.L, &c, PTR_SRC_PAINT, present_modern_active() && !pmst_shown(), g_core_gen);
}
/* ---- MODERN-25 (end) ---- */

static const PresentProfile *vis(void)
{
    return g_prof[g_visible] != NULL ? g_prof[g_visible] : &present_profile_windows;
}

static void mpass_sync(void);                   /* MODERN-26 (before target) */

/* the visible profile's frame (the Windows profile and D3's DOS profile: g_win).  Extension WL: the canvas made of it
 * while the windowless play mode shows (wl.h); vframe takes the damage, shown keeps it */
static const PresentFrame *shown(void)
{
    if (g_visible == PRESENT_PROFILE_WINDOWS && pmst_shown()) {
        return vis()->peek();                  /* MODERN-16: Modern's startup screens, never the windowless canvas */
    }
    return pwl_peek(vis()->peek());
}

static void vframe_parts(void);               /* MODERN-43 */
static int g_vf_parts;                         /* MODERN-43: the core present's own vframe (vframe_parts) */
static int g_vf_listed;                        /* MODERN-43: its frame went through pwl_frame (pwl_frame_list) */

static const PresentFrame *vframe(PresentRect *dmg)
{
    const PresentFrame *f;
    const PresentFrame *v;
    const PresentFrame *was = g_drawn;         /* PERF-68 (step 2: the parts' note at g_fp) */
    int have;
    g_vf_listed = 0;
    g_fpn = -1;                                /* PERF-68: this take's parts alone (present_frame_parts) */
    g_vpn = -1;
    g_drawn = NULL;                            /* (a take: the drawing lacks it until its scale site's end) */
    g_vf_drawn = 0;
    g_sh_site = 0;                             /* PERF-68 (main2) */
    vframe_parts();
    if (g_visible == PRESENT_PROFILE_WINDOWS && pmst_shown()) {
        pwl_frame_parts(NULL, NULL, -1);
        f = vis()->frame(dmg);                 /* MODERN-16 */
        g_fpn = -1;                            /* PERF-68: (the startup screens: no parts) */
        g_vf_dmg = *dmg;
        return f;
    }
    f = vis()->frame(dmg);
    have = g_fpn >= 0 && memcmp(&g_fp_box, dmg, sizeof *dmg) == 0;   /* PERF-68: (before the canvas changes *dmg) */
    g_vf_listed = 1;
    pwl_frame_cover(have ? g_fp : NULL, have ? g_fpn : -1);   /* PERF-68 (step 4): the canvas composed by them */
    v = pwl_frame(f, dmg);
    /* PERF-68: the parts kept for the scale site: the profile's own frame and damage, or (step 4) the canvas's
     * rectangles pwl_frame composed by them, which the drawing held before this take */
    g_vf_dmg = *dmg;
    g_vf_drawn = was != NULL && was == v && g_drawn_px == v->px;
    if (have && v == f && !pwl_showing() && memcmp(&g_fp_box, dmg, sizeof *dmg) == 0 && g_vf_drawn) {
        memcpy(g_vp, g_fp, (size_t)g_fpn * sizeof g_vp[0]);
        g_vpn = g_fpn;
    } else if (have && v != f && pwl_showing() && g_vf_drawn) {
        g_vpn = pwl_frame_cover_list(g_vp, PRESENT_PARTS_MAX);   /* (-1: not composed by them, or too many) */
    }
    g_fpn = -1;
    return v;
}

static void lhold_reset(void);

void present_reset(void)
{
    int i;
    mpass_sync();                              /* MODERN-26 */
    lhold_reset();                             /* MODERN-35 */
    pwin_reset();
    present_scaler_free(&g_scaler);
    present_crt_free(&g_crt);                  /* extension CRT: the option kept, its buffers freed */
    if (g_clean != NULL) {
        host_free(g_clean);
        g_clean = NULL;
    }
    psmooth_free(&g_sm);                       /* FILTER-65 */
    psmooth_free(&g_sm_map);
    memset(&g_sm_box, 0, sizeof g_sm_box);
    if (g_mid != NULL) {
        host_free(g_mid);
        g_mid = NULL;
    }
    g_mid_n = 0;
    host_free(g_work);                          /* MODERN-25 */
    g_work = NULL;
    g_work_n = 0u;
    memset(&g_hold, 0, sizeof g_hold);
    present_region_free(&g_chg_rg);             /* PERF-68 */
    g_show_rg = NULL;
    g_host_rg = NULL;
    g_same = 0;
    g_site = 0;
    g_same_wait = 0u;
    present_region_free(&g_cand_rg);            /* PERF-68 (step 2) */
    present_region_free(&g_cand_src);           /* PERF-68 (main2) */
    present_region_free(&g_post_rg);
    host_free(g_pf_buf[0]);
    host_free(g_pf_buf[1]);
    g_pf_buf[0] = NULL;
    g_pf_buf[1] = NULL;
    g_pf_n[0] = 0u;
    g_pf_n[1] = 0u;
    g_psame = 0;
    g_psame_wait = 0u;
    g_post_big = 0;
    g_post_skip = 0;
    host_free(g_sh);
    g_sh = NULL;
    g_sh_n = 0u;
    g_sh_f = NULL;
    g_sh_px = NULL;
    g_sh_ok = 0;
    g_sh_site = 0;
    g_fpn = -1;
    g_vpn = -1;
    g_drawn = NULL;
    g_drawn_px = NULL;
    g_vf_drawn = 0;
    g_lx_over = 0;
    g_clean_n = 0;
    g_mon_w = 0;                               /* extension CRT5b */
    g_mon_h = 0;
    g_layout_ready = 0;
    g_lay_w = 0;
    g_lay_h = 0;
    g_lay_aspect = PRESENT_SQUARE;             /* extension UX3 */
    g_view = NULL;
    g_cw = 0;
    g_ch = 0;
    g_game_sw = 0;
    g_game_sh = 0;
    g_game_on = 0;                             /* experimental 1:1: the option kept */
    g_geometry_wait=g_wait_redraw=0;g_publish_switch_from=-1;g_geometry_since=0u;
    g_mod_was = 0;                             /* PERF-68 */
    g_lay_one = 0;
    g_lay_startup = 0;
    g_lay_panels = 0;                          /* NW-10: the back end's wish (g_native_panels) kept */
    g_popf_n = 0;                              /* MODERN-47: the option kept */
    g_popfx_n = 0;
    g_pop_track = 0;
    g_pop_read_us = 0u;
    memset(&g_popc, 0, sizeof g_popc);
    memset(&g_pop_pass, 0, sizeof g_pop_pass);
    g_pop_passv = 0;
    memset(&g_pop_dirty, 0, sizeof g_pop_dirty);
    g_pop_raw = 0;
    g_lay_popn = 1;
    g_pop_mgen = 0u;
    g_pop_mwait = 0u;
    g_pop_mnow = 0;
    present_scaler_free(&g_pscaler[0]);
    present_scaler_free(&g_pscaler[1]);
    for (i = 0; i < PRESENT_PROFILES; i++) {
        g_prof[i] = NULL;
    }
    g_prof[PRESENT_PROFILE_WINDOWS] = &present_profile_windows;
    g_visible = PRESENT_PROFILE_WINDOWS;
    g_req = -1;
    g_modern_req = -1;
    g_tick_clock = PRESENT_TICK_VIRTUAL;
    g_tick_period = PRESENT_TICK_PERIOD_US;
    g_tick_last = 0u;
    g_reason = PRESENT_SHOW_NONE;
    memset(&g_hooks, 0, sizeof g_hooks);
    g_sample_next = 0u;
    g_cur_res = NULL;
    g_cur_len = 0u;
    g_cur_idc = 0u;
    g_cur_set = 0;
    g_cur_pixels = 0;
    g_cur_modern = 0;
    g_player_refusals = 0u;
    pi_reset();                        /* the arrival stage's keys, buttons and latches (10.1) */
    present_slots_reset();             /* same full reset, including synchronous chooser key custody */
    pbs_view_reset();                  /* extension BS3: no Birth synchronised, its frame freed */
    pmst_reset();                      /* MODERN-16: no startup screen, its art freed */
    pwl_reset();                       /* extension WL: no scene, no canvas; the option kept */
    g_lay_wl = 0;
    memset(&g_menu, 0, sizeof g_menu); /* extension CUR1: no menu areas, no torch, the reads stopped */
    g_menu_gen++;
    g_menu_want = 0;
    g_menu_read_us = 0u;
    g_wl_read_us = 0u;                 /* PERF-68: the next tick reads the windowless scene */
    g_wl_late = 0;
    g_menu_tested = 0;
    g_torch_res = NULL;
    g_torch_len = 0u;
}

/* ---- experimental 1:1 (begin; the user's request of 2026-10-25, branch experimental/one-to-one-pixels) ----
 * While the option is on and the game is in play (the game has opened its map window, or the visible profile is in
 * play: profile.h in_play, the DOS gameplay), every frame is laid out one to one (scale.h PRESENT_ONE): each pixel of
 * the frame - the game screen with the emulated Win16 windows, the DOS A frame, the in-play 320 x 200 screens, the
 * windowless canvas - is one host pixel, centred, square whatever the 4:3 items; and the game screen that follows the
 * client is the client's size in host pixels (present_game_screen, _follow).  Before play, the policy as chosen. */
static int one_active(void)
{
    const PresentProfile *p = vis();
    return g_one && (g_game_on || (p->in_play != NULL && p->in_play()));
}

/* the policy the visible frames are laid out with now */
static int lay_policy(void)
{
    return one_active() ? PRESENT_ONE : g_policy;
}

/* The user's threshold of 2026-10-25: the visible map area may not exceed the whole world's coverage, so 1:1 gives
 * way on a client larger than the largest game screen: the smallest whole step k at which the game screen (the client
 * in steps of k) fits it, k = max(1, ceil(cw / maxw), ceil(ch / maxh)); every frame in play, in both graphics, is
 * then drawn at k (scale.h present_layout_compute_k), so the picture fills the client rather than stand in a border. */
static int32_t one_k(int32_t cw, int32_t ch)
{
    int32_t kx = (int32_t)(((int64_t)cw + g_one_maxw - 1) / g_one_maxw);
    int32_t ky = (int32_t)(((int64_t)ch + g_one_maxh - 1) / g_one_maxh);
    int32_t k = kx > ky ? kx : ky;
    return k < 1 ? 1 : k;
}

/* present_layout_compute with the policy given, PRESENT_ONE at the client's whole step (one_k) */
static void lay(PresentLayout *L, int32_t cw, int32_t ch, int32_t w, int32_t h, int policy, int aspect)
{
    if (policy == PRESENT_ONE) {
        present_layout_compute_k(L, cw, ch, w, h, g_filter, one_k(cw, ch));
    } else {
        present_layout_compute(L, cw, ch, w, h, policy, g_filter, aspect);
    }
}
/* Native Amiga cells are half the core map's32-pixel cells. Its visual world
 * limit therefore needs its own whole-step threshold, without resizing the
 * emulated screen or changing the existing Windows/DOS policy. */
static int32_t amiga_one_k(int32_t cw,int32_t ch)
{
    int32_t x=(int32_t)(((int64_t)cw+1359)/1360),y=(int32_t)(((int64_t)ch+807)/808);
    int32_t k=x>y?x:y,fitx=cw/320,fity=ch/200,fit=fitx<fity?fitx:fity;
    /* A tall/narrow host cannot fit the minimum native page at the requested
       world-limit step. Choose a step both viewport and scaler can keep;
       only the world-limited axis then needs a border. */
    if(fit<1)fit=1;if(k>fit)k=fit;return k<1?1:k;
}
/* ---- NW-10 (docs/native-windows-record.md 16): the Amiga and Atari ST play page under OS native windows ----
 * Their play page is a layout of its own (pamiga_play.c): a menu bar in rows 0..7, the World Map (0, 8, 80, 58) and
 * the status panel (0, 58, 80, 200) in a column left of x 80, the map at x >= 80. While the back end shows the OS
 * native windows (present_set_native_panels) the page is laid out so that the client shows its map part only: the
 * canvas grows by the column and the bar (present_amiga_game_size: the map part is the client at the page's scale) and
 * its column 80, row 8 lie at the client's corner (the map part centred when it is smaller than the client); the two
 * panels are the back end's host windows, which show the column's pixels at the same scale (present_panel_render) and
 * give their input to the page's own handlers through the same layout (their view points lie left of and above the
 * client). Presentation only: the page's drawing, input and state are the profile's as before. */

static int panels_profile(void)
{
    return g_native_panels && (g_visible == PRESENT_PROFILE_AMIGA || g_visible == PRESENT_PROFILE_ATARI_ST);
}

/* the 1:1 whole step of the map part (amiga_one_k's rule for a client that shows the map part only: one world, 1280 x
 * 800, the least map part 240 x 192) */
static int32_t panels_one_k(int32_t cw, int32_t ch)
{
    int32_t x = (int32_t)(((int64_t)cw + 1279) / 1280), y = (int32_t)(((int64_t)ch + 799) / 800);
    int32_t k = x > y ? x : y, fitx = cw / 240, fity = ch / 192, fit = fitx < fity ? fitx : fity;
    if (fit < 1) fit = 1;
    if (k > fit) k = fit;
    return k < 1 ? 1 : k;
}

/* the panels' layout is in effect: the visible profile's play page (its map view or a dialog over it) at the page's
 * size */
static int panels_active(void)
{
    const PresentFrame *f;
    int view;
    int32_t w;
    int32_t h;
    if (!panels_profile() || pwl_showing()) {
        return 0;
    }
    view = g_visible == PRESENT_PROFILE_AMIGA ? (pamiga_in_play() ? pamiga_view() : -1)
                                              : (patari_in_play() ? patari_view() : -1);
    if (view != PAMIGA_VIEW_PLAY && view != PAMIGA_VIEW_MODAL) {
        return 0;
    }
    f = vis()->peek();
    return f != NULL && present_amiga_game_size(&w, &h) && f->w == w && f->h == h;
}

/* the page laid out for its map part: at the scale a 320 x 200 page has in the client (the column and the bar in a
 * virtual client that much larger), then moved so that column 80, row 8 is the client's corner */
static void panels_lay(PresentLayout *L, int32_t cw, int32_t ch, int32_t w, int32_t h, int policy, int aspect)
{
    int32_t cx;
    int32_t cy;
    int32_t mw;
    int32_t mh;
    if (policy == PRESENT_ONE) {
        int32_t k = panels_one_k(cw, ch);
        present_layout_compute_k(L, cw + 80 * k, ch + 8 * k, w, h, g_filter, k);
    } else {
        PresentLayout P;
        lay(&P, cw, ch, 320, 200, policy, present_layout_aspect(320, 200));
        lay(L, cw + (int32_t)(((int64_t)80 * P.sw + 319) / 320), ch + (int32_t)(((int64_t)8 * P.sh + 199) / 200), w,
            h, policy, aspect);
    }
    cx = (int32_t)(((int64_t)80 * L->sw + L->w - 1) / L->w);   /* the first image column whose source is >= 80 */
    cy = (int32_t)(((int64_t)8 * L->sh + L->h - 1) / L->h);
    mw = L->sw - cx;
    mh = L->sh - cy;
    L->cw = cw;
    L->ch = ch;
    L->ox = (mw < cw ? (cw - mw) / 2 : 0) - cx;
    L->oy = (mh < ch ? (ch - mh) / 2 : 0) - cy;
}

void present_set_native_panels(int on)
{
    mpass_sync();                              /* DISPLAY-69 (K): the layout the bands read */
    g_native_panels = on != 0;
}

int present_native_panels(void)
{
    return panels_profile();
}

int present_panels_active(void)
{
    return g_layout_ready && g_lay_panels;
}

static int one_active(void);

/* MODERN-56 (present.h) */
int present_tool_panel_n(void)
{
    if (g_tool_n <= 1 || !present_panels_active() || !one_active()) {
        return 1;
    }
    return g_tool_n;
}

int present_panel_render(int which, const PresentRect *v, uint32_t *dst)
{
    PresentLayout La;
    const PresentFrame *f = shown();
    int n = present_tool_panel_n();
    if (which < 0 || which > 1 || v == NULL || dst == NULL || v->r <= v->l || v->b <= v->t || !g_layout_ready ||
        f == NULL || f->px == NULL || f->w != g_scaler.L.w || f->h != g_scaler.L.h) {
        return 0;
    }
    La = g_scaler.L;                           /* the stage's layout, its client the panel's view rectangle */
    La.cw = v->r - v->l;
    La.ch = v->b - v->t;
    La.ox = g_scaler.L.ox - v->l;
    La.oy = g_scaler.L.oy - v->t;
    if (n > 1) {                               /* MODERN-56: n times the view's pixels from v's corner */
        La.sw = g_scaler.L.sw * n;
        La.sh = g_scaler.L.sh * n;
        La.ox = n * (g_scaler.L.ox - v->l);
        La.oy = n * (g_scaler.L.oy - v->t);
        La.kx = g_scaler.L.kx * n;
        La.ky = g_scaler.L.ky * n;
    }
    present_scaler_set(&g_pscaler[which], &La);
    present_scale(&g_pscaler[which], f->px, dst, NULL, NULL);
    return 1;
}

static int native_startup_frame(void)
{
    return (g_visible==PRESENT_PROFILE_AMIGA&&pamiga_startup_frame())||
           (g_visible==PRESENT_PROFILE_ATARI_ST&&patari_startup_frame())||
           (g_visible==PRESENT_PROFILE_SNES&&psnes_startup_frame())||
           (g_visible==PRESENT_PROFILE_WINDOWS&&pmst_shown());
}
/* MODERN-47 (present.h present_set_popup_scale): the factor of a page of its own in play under 1:1 (the DOS N canvas's
 * 320 x 200 screens, an Amiga or Atari ST page that is not over the play page): the option's, else 1.  The layout of
 * such a frame is its 1:1 step times it (the largest that fits); the pages over a play page and the windows over the
 * map are the popup layer's (show) */
static int pop_page_n(void)
{
    PresentRect r;
    if (g_pop_n <= 1 || !one_active() || pwl_showing()) {
        return 1;
    }
    if (g_visible == PRESENT_PROFILE_DOS) {
        return present_input_frame() == (uint8_t)PI_FRAME_N ? g_pop_n : 1;
    }
    if (g_visible == PRESENT_PROFILE_AMIGA) {
        return pamiga_in_play() && pamiga_page_rect(&r) == 1 ? g_pop_n : 1;
    }
    if (g_visible == PRESENT_PROFILE_ATARI_ST) {
        return patari_in_play() && patari_page_rect(&r) == 1 ? g_pop_n : 1;
    }
    return 1;
}
static void frame_lay(PresentLayout *L,int32_t cw,int32_t ch,int32_t w,int32_t h,int policy,int aspect)
{
    /* Core play begins before the retained briefing has a native successor.
       Its displayed frame keeps startup scale/aspect, including snapshots. */
    if(native_startup_frame()) {
        policy=g_policy;
        aspect=(g_aspect&PRESENT_ASPECT_4_3)&&w==320&&h==200?PRESENT_ASPECT_4_3:PRESENT_SQUARE;
        /* MODERN-16: Civ1RE fitted its 1280x800 canvas into the client uniformly (HALFTONE StretchBlt) */
        /* MODERN-17: with Civ1RE's HALFTONE (the area filter) and its ink margins RGB(13,16,18), whatever the
           window's settings; the canvas fills the client in every launch path */
        if(g_visible==PRESENT_PROFILE_WINDOWS&&pmst_shown()) {
            present_layout_compute(L,cw,ch,w,h,PRESENT_FIT,PRESENT_SHARP,PRESENT_SQUARE);
            L->border=0x0D1012u;
            return;
        }
    }
    if(panels_active()) {                      /* NW-10: the map part fills the client, the column the panels' */
        panels_lay(L,cw,ch,w,h,policy,aspect);
        return;
    }
    if(policy==PRESENT_ONE&&((g_visible==PRESENT_PROFILE_AMIGA&&pamiga_in_play()&&pamiga_view()!=PAMIGA_VIEW_CORE)||
       (g_visible==PRESENT_PROFILE_ATARI_ST&&patari_in_play()&&patari_view()!=PATARI_VIEW_CORE)))
        present_layout_compute_k(L,cw,ch,w,h,g_filter,amiga_one_k(cw,ch)*pop_page_n());   /* MODERN-47 */
    else if(policy==PRESENT_ONE&&pop_page_n()>1)
        present_layout_compute_k(L,cw,ch,w,h,g_filter,one_k(cw,ch)*pop_page_n());       /* MODERN-47: a DOS page */
    else lay(L,cw,ch,w,h,policy,aspect);
}
/* The user's direction of 2026-10-29 ("make Amiga/Atari and other future graphics implementations follow the window
 * like DOS does"): the play page follows the client as the DOS gameplay's game screen does (game_size), the client in
 * logical pixels at the scale a 320 x 200 page has in it (the policy and the gameplay's aspect), so the page fills it
 * but for a remainder under one step; 1:1 at its own whole step (amiga_one_k).  320 x 200 up to one world (1360 x 808). */
int present_amiga_game_size(int32_t *w,int32_t *h)
{
    PresentLayout L;
    int64_t gw,gh;
    if(!w||!h||!g_view||g_cw<1||g_ch<1)return 0;
    if(panels_profile()) {
        /* NW-10: the client shows the map part only: the column (80) and the bar (8) beside it */
        if(one_active()){int32_t k=panels_one_k(g_cw,g_ch);gw=g_cw/k+80;gh=g_ch/k+8;}
        else {
            lay(&L,g_cw,g_ch,320,200,g_policy,present_layout_aspect(320,200));
            if(L.sw<1||L.sh<1)return 0;
            gw=(int64_t)g_cw*320/L.sw+80;gh=(int64_t)g_ch*200/L.sh+8;
        }
    }
    else if(one_active()){int32_t k=amiga_one_k(g_cw,g_ch);gw=g_cw/k;gh=g_ch/k;}
    else {
        lay(&L,g_cw,g_ch,320,200,g_policy,present_layout_aspect(320,200));
        if(L.sw<1||L.sh<1)return 0;
        gw=(int64_t)g_cw*320/L.sw;gh=(int64_t)g_ch*200/L.sh;
    }
    *w=(int32_t)(gw<320?320:(gw>1360?1360:gw));*h=(int32_t)(gh<200?200:(gh>808?808:gh));return 1;
}
int present_atari_game_size(int32_t *w,int32_t *h){return present_amiga_game_size(w,h);}

int present_layout_policy(void)
{
    return lay_policy();
}

void present_layout_frame(PresentLayout *L, int32_t cw, int32_t ch, int32_t w, int32_t h)
{
    /* Public core/map geometry is shared across profiles. Native display
     * frames use frame_lay privately, with their smaller world threshold. */
    lay(L, cw, ch, w, h, lay_policy(), present_layout_aspect(w, h));
}

int present_one_to_one_active(void)
{
    return one_active();
}

int present_input_suspended(void)
{
    if(g_geometry_wait)return 1;
    if(g_visible==PRESENT_PROFILE_AMIGA)return pamiga_handoff_active();
    if(g_visible==PRESENT_PROFILE_ATARI_ST)return patari_handoff_active();
    return g_visible==PRESENT_PROFILE_DOS&&pdos_profile_handoff();
}

static int viewport_ready(void)
{
    int32_t w,h;int wait=0;
    if(g_view&&one_active()&&pwl_get()&&
       (g_visible==PRESENT_PROFILE_WINDOWS||g_visible==PRESENT_PROFILE_DOS)&&
       present_game_screen_follow(g_one_maxw,g_one_maxh,&w,&h))
        wait=pwl_core_geometry_pending(w,h);
    /* Bounded: only the core's unranged peek applies the new geometry (w16_screen_follow), never a
     * system modal loop (menu tracking, keyboard Move/Size).  Such a loop ends only on input, which
     * the wait suspends; after 0.5 s the picture and the input resume on the current geometry. */
    if(!wait)g_geometry_since=0u;
    else {
        uint64_t now=host_now_us()+1u;
        if(!g_geometry_since)g_geometry_since=now;
        if(now-g_geometry_since<500000u){g_geometry_wait=1;return 0;}
    }
    if(g_geometry_wait)g_wait_redraw=1;
    g_geometry_wait=0;return 1;
}

/* the user's direction of 2026-10-25: no map zoom out beyond normal while 1:1 applies; a level out goes back to normal
 * when it begins to apply (pmap.h: the level is the map layer's own state, P0) */
static void one_zoom_clamp(void)
{
    if (one_active() && pmap_level() < 0) {
        (void)pmap_request_zoom(0, 0, 0, 0, NULL);
    }
}
/* ---- experimental 1:1 (end) ---- */

/* ---- extension UX3 (begin; the user's direction of 2026-10-16 about 10:21) ----
 * The pixel aspect the visible frame f is laid out with: 4:3 for a 320x200 frame while the option is on,
 * unless the visible profile keeps its current frame square (profile.h square_only: DOS Birth; extension
 * UX5); square otherwise (scale.h: 640x480 and larger frames are always square).  A change
 * re-lays out like a new frame size (relayout_due): at the tick for a profile shown through it, the whole
 * client drawn again (borders included) and the cursor issued again at the new layout's factors. */
static int frame_aspect(const PresentFrame *f)
{
    if(native_startup_frame())return (g_aspect&PRESENT_ASPECT_4_3)&&f->w==320&&f->h==200?
                                     PRESENT_ASPECT_4_3:PRESENT_SQUARE;
    return present_layout_aspect(f->w, f->h);
}

/* extension A43 (the user's request of 2026-10-17, docs/verify/BRIEF-extras.md): while the visible profile is in play
 * (profile.h in_play: the DOS gameplay), the "4:3 aspect ratio for 320 x 200 DOS gameplay" item (the bit
 * PRESENT_ASPECT_PLAY) decides for every frame, the in-play 320x200 screens included; otherwise UX3's rule above
 * with the intro item (the bit PRESENT_ASPECT_4_3) */
int present_layout_aspect(int32_t w, int32_t h)
{
    const PresentProfile *p = vis();
    if (one_active()) {
        return PRESENT_SQUARE;                 /* experimental 1:1: square pixels */
    }
    if (p->in_play != NULL && p->in_play()) {
        return (g_aspect & PRESENT_ASPECT_PLAY) != 0 ? PRESENT_ASPECT_PLAY : PRESENT_SQUARE;
    }
    if ((g_aspect & PRESENT_ASPECT_4_3) == 0 || w != 320 || h != 200) {
        return PRESENT_SQUARE;
    }
    return (p->square_only != NULL && p->square_only()) ? PRESENT_SQUARE : PRESENT_ASPECT_4_3;
}

static int relayout(void);
static void cursor_issue(void);           /* extension WL: present_core_frame issues it again */

/* 1: frame f needs a new layout and the whole client (none yet, another size, or another pixel aspect whose
 * picture differs).  Another pixel aspect with the same picture (an integer client with no whole 6/5 pair,
 * such as 640x480: the square 2x2 either way) only takes the new layout here, nothing drawn again: the image's
 * size and place, which are all the scaler, present_map_point and the pointer factors read, stay. */
static int relayout_due(const PresentFrame *f)
{
    PresentLayout L;
    int a;
    if (!g_layout_ready || f->w != g_lay_w || f->h != g_lay_h || g_lay_wl != pwl_showing() ||
        g_lay_one != one_active() || g_lay_startup != native_startup_frame() || g_lay_panels != panels_active() ||
        g_lay_popn != pop_page_n()) {
        return 1;                              /* extension WL: the canvas came or went; MODERN-47: a page's factor */
    }
    a = frame_aspect(f);
    if (a == g_lay_aspect) {
        return 0;
    }
    frame_lay(&L, g_cw, g_ch, f->w, f->h, lay_policy(), a);
    if (L.sw != g_scaler.L.sw || L.sh != g_scaler.L.sh || L.ox != g_scaler.L.ox || L.oy != g_scaler.L.oy) {
        return 1;
    }
    (void)relayout();
    return 0;
}
/* ---- extension UX3 (end) ---- */

/* the layout of the visible frame in the view; 0 when there is no view */
static int relayout(void)
{
    PresentLayout L;
    const PresentFrame *f = shown();
    int a;
    if (g_view == NULL) {
        g_layout_ready = 0;
        return 0;
    }
    a = frame_aspect(f);                       /* extension UX3: the option, or square for the profile */
    frame_lay(&L, g_cw, g_ch, f->w, f->h, lay_policy(), a);
    present_scaler_set(&g_scaler, &L);
    g_drawn = NULL;                            /* PERF-68: (another layout: until a scale of the whole frame) */
    g_layout_ready = 1;
    g_lay_w = f->w;
    g_lay_h = f->h;
    g_lay_aspect = a;
    g_lay_wl = pwl_showing();                  /* extension WL */
    g_lay_one = one_active();                  /* experimental 1:1 */
    g_lay_startup = native_startup_frame();
    g_lay_panels = panels_active();            /* NW-10 */
    g_lay_popn = pop_page_n();                 /* MODERN-47 */
    one_zoom_clamp();
    return 1;
}

/* ---- extension CRT (begin; the user's request of 2026-10-17, docs/verify/BRIEF-extras.md; crt.h) ----
 * While "CRT scanlines" is on, every drawing of the client (the scaler, the map layer) goes to the clean image, and
 * show() filters the written rectangle, grown by the filter's reach, into the back end's buffer.  The source grid is
 * the visible frame's pixels, the DOS A frame's DOS pixels (its art at 2x: input_frame 2).  Extension CRT3: the
 * DOS A frame is DOS's 320 x 200 mode, which DOSBox Pure Unleashed double-scans with the user's "Aspect Ratio
 * Correction: On (double-scan when applicable)": two scanlines per DOS row (400); the Windows graphics' screen is
 * Windows 3.1's 480-line mode (not double-scanned): one per row, as before (crt.h present_crt_scanlines).  Extension
 * CRT4 (the user's direction of 2026-10-20): double-scanned everywhere, whatever the graphics, frame and resolution:
 * two scanlines per source row of the shown frame (the Windows screen's 480 rows: 960; the WL canvas its rows x 2) */
static void show_all(void);
static void refresh_windowless(void);

/* FILTER-65: a filter of the finished client picture is chosen: "CRT scanlines" or a smoothing filter (psmooth.h) */
static int sm_on(void)
{
    return g_fmode == PRESENT_SMOOTH || g_fmode == PRESENT_SCALENX;
}

static int post_on(void)
{
    return g_crt_on || sm_on();
}

static int crt_active(void)
{
    return post_on() && g_clean != NULL && g_view != NULL && g_layout_ready;
}

/* MODERN-26 (the ticks of 100 to 220 ms while a view composed): a pass's compose whose bands run on the host's pool
 * while the core's thread goes on (pmod.h pmod_compose_start): its ticks are short and the window keeps the picture it
 * holds (the pass shows its view at its end, g_hold, as before).  Until the compose ends, nothing that its bands read
 * or write changes: every core frame, probe and event, layout, reset and whole view, and any tick's work first ends
 * it (mpass_sync: waiting for its bands when they still run), and a tick while they run does nothing else
 * (tick_at_body).  Its end is what mpass_run did after pmod_compose (mpass_absorb).  Headless (no pool) and with
 * `all`, the compose ends where it begins, as before.  The core's thread so waits for the bands at its next probe
 * (the speed log's W lines count those waits; the observer's listeners below). */
static int g_in_tick;                           /* MODERN-26: inside present_tick_at (the speed log's W lines) */
static struct {
    int on;                                     /* the bands run (or ran): not yet absorbed */
    unsigned due;                               /* the job's (MODERN-18: a step pass's) */
    uint64_t c0;                                /* its begin (host time) */
    const PresentFrame *f;                      /* its frame */
    PresentRect fr;                             /* MODERN-27: the frame rectangle (its rows left out: a job again) */
    PresentRect tc;                             /* the present trace's (tr_compose's): the rectangle asked, */
    uint32_t tgen;                              /* the frame's generation */
    PmodCompStats ts0;                          /* and the compose's counters before it */
} g_mas;
static void mpass_absorb(void);
/* MODERN-27 (item 5): a compose begun on the pool ends in about this (pmod_compose_cut; us) */
#define MPASS_POOL_US 16000u

static void mpass_sync(void)
{
    if (g_mas.on) {
        mpass_absorb();
    }
}

static uint32_t *target(void)
{
    mpass_sync();                               /* MODERN-26: the drawing is the bands' while they run */
    if (!g_site) {
        g_same = 0;                             /* PERF-68: a writer of the drawing other than a scale site */
        g_drawn = NULL;
        g_psame = 0;                            /* (main2: of the clean image too) */
    }
    return post_on() && g_clean != NULL ? g_clean : g_work != NULL ? g_work : g_view;
}

/* MODERN-25: client rectangle r of the drawing (g_work) into the window's picture (g_view) */
static void front_copy(const PresentRect *r)
{
    PresentRect q = *r;
    int32_t y;
    if (g_work == NULL || g_view == NULL) {
        return;
    }
    present_rect_clip(&q, g_cw, g_ch);
    for (y = q.t; y < q.b; y++) {
        size_t o = (size_t)y * (size_t)g_cw + (size_t)q.l;
        memcpy(g_view + o, g_work + o, (size_t)(q.r - q.l) * sizeof(uint32_t));
    }
    if (ptrace_on && g_layout_ready && q.l < q.r && q.t < q.b) {
        ptrace_front(&g_scaler.L, &q);          /* the present trace: the window's picture */
    }
}

/* MODERN-25: r into the window's picture but for the pixels a pass holds (g_hold): r less g_hold, up to 4 pieces */
static void front_copy_free(const PresentRect *r)
{
    PresentRect h = g_hold;
    PresentRect q;
    if (present_rect_empty(&h) || h.l >= r->r || r->l >= h.r || h.t >= r->b || r->t >= h.b) {
        front_copy(r);
        return;
    }
    q = *r;                                     /* above */
    q.b = h.t < r->b ? h.t : r->b;
    if (q.t < q.b) {
        front_copy(&q);
    }
    q = *r;                                     /* below */
    q.t = h.b > r->t ? h.b : r->t;
    if (q.t < q.b) {
        front_copy(&q);
    }
    q.t = h.t > r->t ? h.t : r->t;              /* beside it, within its rows */
    q.b = h.b < r->b ? h.b : r->b;
    if (q.t < q.b) {
        PresentRect a = q;
        a.l = r->l;
        a.r = h.l < r->r ? h.l : r->r;
        if (a.l < a.r) {
            front_copy(&a);
        }
        a.l = h.r > r->l ? h.r : r->l;
        a.r = r->r;
        if (a.l < a.r) {
            front_copy(&a);
        }
    }
}

/* PERF-68: the region's pixels of the drawing into the window's picture: front_copy of its box, but only the spans
 * (the rest of the box holds the drawing's pixels already: g_same, show); the trace's note is front_copy's */
static void front_copy_region(const PresentRegion *g)
{
    PresentRect q = g->box;
    int32_t y;
    if (g_work == NULL || g_view == NULL) {
        return;
    }
    present_rect_clip(&q, g_cw, g_ch);
    for (y = q.t; y < q.b; y++) {
        const PresentSpan *sp = NULL;
        PresentSpan one;
        int32_t n = present_region_row(g, y, &sp, &one);
        int32_t i;
        for (i = 0; i < n; i++) {
            int32_t l = sp[i].l > q.l ? sp[i].l : q.l;
            int32_t r = sp[i].r < q.r ? sp[i].r : q.r;
            if (l < r) {
                size_t o = (size_t)y * (size_t)g_cw + (size_t)l;
                memcpy(g_view + o, g_work + o, (size_t)(r - l) * sizeof(uint32_t));
            }
        }
    }
    if (ptrace_on && g_layout_ready && q.l < q.r && q.t < q.b) {
        ptrace_front(&g_scaler.L, &q);          /* the present trace: the window's picture */
    }
}

/* PERF-68: g_same found: the window's picture compared with the drawing, every client pixel (one pass of reads,
 * ended at the first row that differs).  Asked by a scale site about to take the fine path while it is not known
 * (after a whole view, a popup, a filter, Modern, the map layer); while they differ, again only after
 * SAME_WAIT_SHOWS shows */
static void same_find(void)
{
    size_t n = (size_t)g_cw * (size_t)g_ch;
    if (g_same || g_same_wait > 0u || g_view == NULL || g_work == NULL || n == 0u || g_work_n != n) {
        return;
    }
    g_same = memcmp(g_view, g_work, n * sizeof(uint32_t)) == 0;
    if (!g_same) {
        g_same_wait = SAME_WAIT_SHOWS;
    }
}

/* MODERN-25: the drawing buffer for the back end's picture of cw x ch (its pixels the picture's: the back end keeps
 * the last picture while the client's size changes) */
static void work_buffer(void)
{
    size_t n = g_view != NULL ? (size_t)g_cw * (size_t)g_ch : 0u;
    if (n != g_work_n) {
        host_free(g_work);
        g_work = n > 0u ? (uint32_t *)host_alloc(n * sizeof(uint32_t)) : NULL;
        g_work_n = g_work != NULL ? n : 0u;
    }
    if (g_work != NULL) {
        memcpy(g_work, g_view, n * sizeof(uint32_t));
    }
    memset(&g_hold, 0, sizeof g_hold);
    g_same = 0;                                 /* PERF-68: another picture (found again by same_find) */
    g_same_wait = 0u;
    g_psame = 0;                                /* (main2) */
    g_psame_wait = 0u;
    g_drawn = NULL;                             /* (and no frame's: until a scale of the whole frame) */
}

static void crt_buffers(void)
{
    int32_t n = post_on() && g_view != NULL ? g_cw * g_ch : 0;
    int32_t m = g_crt_on && sm_on() ? n : 0;   /* FILTER-65: the smoothed picture the scanlines are put over */
    g_psame = 0;                                /* PERF-68 (main2) */
    if (n != g_clean_n) {
        if (g_clean != NULL) {
            host_free(g_clean);
        }
        g_clean = n > 0 ? (uint32_t *)host_alloc((size_t)n * sizeof(uint32_t)) : NULL;
        g_clean_n = n;
    }
    if (m != g_mid_n) {
        if (g_mid != NULL) {
            host_free(g_mid);
        }
        g_mid = m > 0 ? (uint32_t *)host_alloc((size_t)m * sizeof(uint32_t)) : NULL;
        g_mid_n = m;
    }
    if (n == 0 || !g_crt_on) {
        present_crt_free(&g_crt);
    }
    if (n == 0 || !sm_on()) {
        psmooth_free(&g_sm);
        psmooth_free(&g_sm_map);
        memset(&g_sm_box, 0, sizeof g_sm_box);
    }
}

/* ---- extension CRT5b (the user's addition of 2026-10-21 about 00:30 UTC; crt.h present_crt_set_period) ----
 * The image rows the shown frame has full screen on the window's monitor: the layout of the same frame, policy,
 * filter and pixel aspect in the monitor's full-screen client (full screen is a client of exactly that size,
 * host_win32.c hw_set_fullscreen); without a monitor (the headless host) the window's own image rows. */
static int32_t frame_period_rows(void)
{
    PresentLayout F;
    if (g_mon_w < 1 || g_mon_h < 1 || !g_layout_ready) {
        return g_scaler.L.sh;
    }
    frame_lay(&F, g_mon_w, g_mon_h, g_scaler.L.w, g_scaler.L.h, lay_policy(), g_lay_aspect);
    return F.sh;
}

/* ---- extension CRT6 (the user's report of 2026-10-22: the gameplay's scanlines super-fine, the intro, title, Birth
 * and setup screens' accepted; the filter consistent on every screen; crt.h present_crt_set_period) ----
 * The scanline base.  The accepted screens keep theirs byte for byte: the Windows graphics' 640 x 480 screen (a frame
 * of at most 640 x 480) and, before the game (profile.h in_play 0), every DOS frame (the N frame, 320 x 200; an A
 * frame, the 640 x 480 Windows layout): two scanlines per source row (CRT4) spaced as over the frame's own image rows
 * full screen on the window's monitor (CRT5b).  Every other frame - the Windows game screen and the windowless canvas
 * larger than 640 x 480, whose size follows the client at the game's kept scale (F105, F110, WL3), and every DOS frame
 * in play (the A frame at the game screen's size, the in-play 320 x 200 screens) - takes the accepted screen of its
 * graphics as the reference instead of its own
 * rows: the Windows graphics the 640 x 480 screen (square pixels, 960 scanlines), the DOS graphics the 320 x 200 title
 * (the intro's 4:3 item, 400 scanlines), laid out with the policy and filter full screen on the window's monitor
 * (without a monitor: in the client).  Image row e then has the reference's row e's weight (rows past the reference's
 * continue its spacing), so the period, depth and grid rule in screen pixels are the title's whatever the frame. */
static void crt_base(int32_t gh, int32_t *lines, int32_t *ph)
{
    const PresentProfile *p = vis();
    int dos = p != &present_profile_windows;
    PresentLayout R;
    int32_t rw = CORE_W;
    int32_t rh = CORE_H;
    int ra = PRESENT_SQUARE;
    if (dos ? !(p->in_play != NULL && p->in_play()) : (g_scaler.L.w <= CORE_W && g_scaler.L.h <= CORE_H)) {
        *lines = present_crt_scanlines(gh);    /* extension CRT4: two per source row (DOS N 400, Windows 960) */
        *ph = frame_period_rows();             /* extension CRT5b: spaced as full screen on the window's monitor */
        return;
    }
    if (dos) {
        rw = 320;                              /* the DOS title's N frame and the intro's aspect item */
        rh = 200;
        ra = (g_aspect & PRESENT_ASPECT_4_3) != 0 ? PRESENT_ASPECT_4_3 : PRESENT_SQUARE;
    }
    if (g_mon_w >= 1 && g_mon_h >= 1) {
        frame_lay(&R, g_mon_w, g_mon_h, rw, rh, lay_policy(), ra);
    } else {
        frame_lay(&R, g_cw, g_ch, rw, rh, lay_policy(), ra);
    }
    *lines = present_crt_scanlines(rh);
    *ph = R.sh;
}

/* the tables for the current layout and base; 1 when they were made again (extension CRT6: the base can change while
 * the layout stays, at the start of play: show() then filters the whole client from the clean image) */
static int crt_sync(void)
{
    const PresentProfile *p = vis();
    int32_t q = p->input_frame != NULL && p->input_frame() == 2u ? 2 : 1;
    int32_t gw = g_scaler.L.w / q;
    int32_t gh = g_scaler.L.h / q;
    int32_t ph;
    gw = gw < 1 ? 1 : gw;
    gh = gh < 1 ? 1 : gh;
    crt_base(gh, &gh, &ph);                    /* extension CRT6: the accepted screens' base */
    if (!g_crt.valid || !present_layout_equal(&g_crt.L, &g_scaler.L) || g_crt.gw != gw || g_crt.gh != gh ||
        g_crt.ph != ph) {
        present_crt_set_period(&g_crt, &g_scaler.L, gw, gh, ph);
        return 1;
    }
    return 0;
}

/* PERF-68 (main2): 1 when crt_sync would keep the tables (nothing changed) */
static int crt_in_step(void)
{
    const PresentProfile *p = vis();
    int32_t q = p->input_frame != NULL && p->input_frame() == 2u ? 2 : 1;
    int32_t gw = g_scaler.L.w / q;
    int32_t gh = g_scaler.L.h / q;
    int32_t ph;
    gw = gw < 1 ? 1 : gw;
    gh = gh < 1 ? 1 : gh;
    crt_base(gh, &gh, &ph);
    return g_crt.valid && present_layout_equal(&g_crt.L, &g_scaler.L) && g_crt.gw == gw && g_crt.gh == gh &&
           g_crt.ph == ph;
}

/* PERF-68 (main2): 1 when sm_sync would keep the stages */
static int sm_in_step(void)
{
    const PresentProfile *p = vis();
    int32_t q = p->input_frame != NULL && p->input_frame() == 2u ? 2 : 1;
    return psmooth_same(&g_sm, g_fmode, &g_scaler.L, q);
}

/* PERF-68 (main2): 1 when the zoomed map layer's pixels are filtered over a lattice of their own (or were at the
 * last show): post_show's case the region's show leaves to it */
static int sm_map_on(void)
{
#if CIV_OBSERVER
    PresentRect box;
    const PresentRect *rects = NULL;
    int n = 0;
    int32_t l = 0;
    int32_t t = 0;
    int32_t xo = 0;
    int32_t yo = 0;
    int64_t nx = 1;
    int64_t dx = 1;
    int64_t ny = 1;
    int64_t dy = 1;
    if (!present_rect_empty(&g_sm_box)) {
        return 1;
    }
    return sm_on() && pmap_layer_lattice(&box, &rects, &n, &l, &t, &nx, &dx, &ny, &dy, &xo, &yo) && n > 0;
#else
    return !present_rect_empty(&g_sm_box);
#endif
}

/* FILTER-65: the smoothing filter's stages for the current layout; 1 when they were made again */
static int sm_sync(void)
{
    const PresentProfile *p = vis();
    int32_t q = p->input_frame != NULL && p->input_frame() == 2u ? 2 : 1;   /* the DOS A frame: its art at 2x */
    if (!psmooth_same(&g_sm, g_fmode, &g_scaler.L, q)) {
        psmooth_set(&g_sm, g_fmode, &g_scaler.L, q);
        return 1;
    }
    return 0;
}

/* FILTER-65: the zoomed map layer's stages (pmap.h pmap_layer_lattice): the art pixel there is q world pixels, each
 * dx / nx client pixels, and the lattice starts at the world origin's part of an art pixel.  *n the layer's clip
 * rectangles now (0: no layer, or its lattice is the frame's own); -1 when the stages or the box changed since the
 * last show, else 0 */
static int sm_map_sync(PresentRect *box, const PresentRect **rects, int *n)
{
#if CIV_OBSERVER
    const PresentProfile *p = vis();
    int32_t q = p->input_frame != NULL && p->input_frame() == 2u ? 2 : 1;
    PsmoothGeo g;
    PsmoothGeo fr;
    int32_t l = 0;
    int32_t t = 0;
    int32_t xo = 0;
    int32_t yo = 0;
    int64_t nx = 1;
    int64_t dx = 1;
    int64_t ny = 1;
    int64_t dy = 1;
    int changed;
    *n = 0;
    memset(box, 0, sizeof *box);
    if (!pmap_layer_lattice(box, rects, n, &l, &t, &nx, &dx, &ny, &dy, &xo, &yo)) {
        *n = 0;
        return present_rect_empty(&g_sm_box) ? 0 : -1;
    }
    memset(&g, 0, sizeof g);
    g.cw = g_cw;
    g.ch = g_ch;
    g.zone = *box;
    g.ox = l;
    g.oy = t;
    g.numx = q * dx;
    g.denx = nx;
    g.offx = (((int64_t)xo % q + q) % q) * dx;
    g.numy = q * dy;
    g.deny = ny;
    g.offy = (((int64_t)yo % q + q) % q) * dy;
    psmooth_geo_layout(&fr, &g_scaler.L, q);
    if (g.numx * fr.denx == fr.numx * g.denx && g.numy * fr.deny == fr.numy * g.deny && g_fmode == PRESENT_SMOOTH) {
        *n = 0;                                /* the frame's scale: Smooth's box is the frame's */
        return present_rect_empty(&g_sm_box) ? 0 : -1;
    }
    changed = !psmooth_same_geo(&g_sm_map, g_fmode, &g) || g_sm_box.l != box->l || g_sm_box.t != box->t ||
              g_sm_box.r != box->r || g_sm_box.b != box->b;
    if (!psmooth_same_geo(&g_sm_map, g_fmode, &g)) {
        psmooth_set_geo(&g_sm_map, g_fmode, &g);
    }
    return changed ? -1 : 0;
#else
    (void)rects;
    *n = 0;
    memset(box, 0, sizeof *box);
    return 0;
#endif
}

/* FILTER-65 (present.h) */
int present_filter_effect(void)
{
    const PresentProfile *p = vis();
    const PresentLayout *L = &g_scaler.L;
    int32_t q = p->input_frame != NULL && p->input_frame() == 2u ? 2 : 1;
    if (L->w < 1 || L->h < 1) {
        return 1;                              /* no picture yet: nothing known against it */
    }
    if ((int64_t)q * L->sw > L->w || (int64_t)q * L->sh > L->h) {
        return 1;
    }
#if CIV_OBSERVER
    {
        PresentRect box;
        const PresentRect *rects = NULL;
        int n = 0;
        int32_t l = 0;
        int32_t t = 0;
        int32_t xo = 0;
        int32_t yo = 0;
        int64_t nx = 1;
        int64_t dx = 1;
        int64_t ny = 1;
        int64_t dy = 1;
        if (pmap_layer_lattice(&box, &rects, &n, &l, &t, &nx, &dx, &ny, &dy, &xo, &yo) &&
            (q * dx > nx || q * dy > ny)) {
            return 1;
        }
    }
#endif
    return 0;
}

/* FILTER-65: client rectangle r of the clean image through the chosen filters (the smoothing filter, then "CRT
 * scanlines") into the window's picture; *o the client rectangle written: r grown by the filters' reach, or the whole
 * client when a filter's tables were made again (extension CRT6; a new layout) */
static void post_show(const PresentRect *r, PresentRect *o)
{
    const uint32_t *src = g_clean;
    PresentRect e = *r;
    int whole = g_crt_on ? crt_sync() : 0;
    whole |= sm_on() ? sm_sync() : 0;
    if (whole) {
        e.l = 0;
        e.t = 0;
        e.r = g_cw;
        e.b = g_ch;
    }
    present_rect_clip(&e, g_cw, g_ch);
    if (present_rect_empty(&e)) {
        memset(o, 0, sizeof *o);
        return;
    }
    if (sm_on()) {
        PresentRect g;
        PresentRect m;
        PresentRect box;
        const PresentRect *rects = NULL;
        int nrects = 0;
        int mid = g_crt_on && g_mid != NULL;
        uint32_t *dst = mid ? g_mid : g_view;
        int map = sm_map_sync(&box, &rects, &nrects);
        if (map < 0) {                         /* the layer's lattice or box changed: both boxes again */
            present_rect_union(&e, &g_sm_box);
            if (nrects > 0) {
                present_rect_union(&e, &box);
            }
            present_rect_clip(&e, g_cw, g_ch);
        }
        memset(&g_sm_box, 0, sizeof g_sm_box);
        if (nrects > 0) {
            g_sm_box = box;
        }
        psmooth_expand(&g_sm, &e, &g);
        if (nrects > 0) {
            psmooth_expand(&g_sm_map, &e, &m);
            present_rect_union(&g, &m);
        }
        e = g;
        psmooth_apply(&g_sm, g_clean, dst, &e);
        if (nrects > 0) {                      /* the layer's pixels again, over its own lattice */
            int i;
            for (i = 0; i < nrects; i++) {
                PresentRect c = rects[i];
                c.l = c.l > e.l ? c.l : e.l;
                c.t = c.t > e.t ? c.t : e.t;
                c.r = c.r < e.r ? c.r : e.r;
                c.b = c.b < e.b ? c.b : e.b;
                if (c.l < c.r && c.t < c.b) {
                    psmooth_apply(&g_sm_map, g_clean, dst, &c);
                }
            }
        }
        src = mid ? g_mid : NULL;
    }
    if (g_crt_on && src != NULL) {
        present_crt_expand(&g_crt, &e, o);
        present_crt_apply(&g_crt, src, g_view, o);
    } else {
        *o = e;
    }
}

/* ---- PERF-68 (main2, begin): the filters by region (g_psame) ---- */
/* the filters' picture of client rectangle r alone (r clipped; its reach read from the clean image, the middle picture
 * outside the smoothing's output as it stands, as post_show): the client rectangle written into *o.  The tables are
 * in step (post_show_region) and no map layer is filtered over its own lattice */
static void post_rect(const PresentRect *r, PresentRect *o)
{
    const uint32_t *src = g_clean;
    PresentRect e = *r;
    present_rect_clip(&e, g_cw, g_ch);
    if (present_rect_empty(&e)) {
        memset(o, 0, sizeof *o);
        return;
    }
    if (sm_on()) {
        PresentRect g;
        int mid = g_crt_on && g_mid != NULL;
        psmooth_expand(&g_sm, &e, &g);
        e = g;
        psmooth_apply(&g_sm, g_clean, mid ? g_mid : g_view, &e);
        src = mid ? g_mid : NULL;
    }
    if (g_crt_on && src != NULL) {
        present_crt_expand(&g_crt, &e, o);
        present_crt_apply(&g_crt, src, g_view, o);
    } else {
        *o = e;
    }
}

/* the show of a scale site's changed pixels rg (box *out) through the filters: the rectangles holding them
 * (present_region_rects) filtered one by one (post_rect: each output pixel that reads a changed clean pixel); 1, *o
 * their bounding rectangle and g_post_rg the pixels written; 0 when the tables were made again or the map layer is
 * filtered over its own lattice, -1 when the changes are spread over their box (the rectangles would cover most of
 * it, or be too many): nothing done (the caller takes post_show).  Only while g_psame holds */
#define POST_RECTS_MAX 32                      /* (more rectangles than this: their box filtered at once) */
static int post_show_region(const PresentRegion *rg, PresentRect *o)
{
    PresentRect q[PRESENT_PARTS_MAX];
    PresentRect w[PRESENT_PARTS_MAX];
    PresentRect box;
    const PresentRect *rects = NULL;
    int nrects = 0;
    int n;
    int i;
    if ((g_crt_on && !crt_in_step()) || (sm_on() && !sm_in_step()) || sm_map_on()) {
        return 0;                              /* (tables to be made again: post_show filters the whole client) */
    }
    if (sm_on() && (sm_map_sync(&box, &rects, &nrects) != 0 || nrects > 0)) {
        return 0;                              /* (not expected after sm_map_on: post_show's state as it was) */
    }
    if (present_region_area(rg) * 8 > (int64_t)(rg->box.r - rg->box.l) * (int64_t)(rg->box.b - rg->box.t)) {
        return -1;                             /* (dense: an eighth of the box's pixels changed) */
    }
    n = present_region_rects(rg, 16, 16, q, PRESENT_PARTS_MAX);
    if (n > POST_RECTS_MAX) {
        n = present_region_rects(rg, 64, 64, q, PRESENT_PARTS_MAX);   /* (coarser: fewer, larger rectangles) */
    }
    {
        int64_t a = 0;
        int64_t ab = (int64_t)(rg->box.r - rg->box.l) * (int64_t)(rg->box.b - rg->box.t);
        for (i = 0; i < n; i++) {
            a += (int64_t)(q[i].r - q[i].l) * (int64_t)(q[i].b - q[i].t);
        }
        if (n > POST_RECTS_MAX || 2 * a > ab) {
            return -1;                         /* (changes spread over the box: the box at once, as post_show) */
        }
    }
    memset(o, 0, sizeof *o);
    for (i = 0; i < n; i++) {
        post_rect(&q[i], &w[i]);
        present_rect_union(o, &w[i]);
    }
    present_region_of_rects(&g_post_rg, o, w, n);
    return 1;
}

/* the filters' picture of the whole client into dst (mid: the smoothing's, when "CRT scanlines" follows it), as
 * post_show writes it (no map layer filtered over its own lattice) */
static void post_whole(uint32_t *dst, uint32_t *mid)
{
    PresentRect e;
    PresentRect g;
    const uint32_t *src = g_clean;
    e.l = 0;
    e.t = 0;
    e.r = g_cw;
    e.b = g_ch;
    g = e;
    if (sm_on()) {
        psmooth_apply(&g_sm, g_clean, g_crt_on ? mid : dst, &g);
        src = g_crt_on ? mid : NULL;
    }
    if (g_crt_on && src != NULL) {
        present_crt_apply(&g_crt, src, dst, &g);
    } else if (!sm_on()) {
        memcpy(dst, g_clean, (size_t)g_cw * (size_t)g_ch * sizeof(uint32_t));
    }
}

/* g_psame found: the whole client filtered into a buffer of its own and compared with the window's picture (one
 * filter pass and one read of both); while they differ, again only after SAME_WAIT_SHOWS shows.  Not with tables to be
 * made again, a middle picture missing, or the map layer filtered over its own lattice */
static void psame_find(void)
{
    size_t n = (size_t)g_cw * (size_t)g_ch;
    int k;
    if (g_psame || g_psame_wait > 0u || g_view == NULL || g_clean == NULL || n == 0u || (size_t)g_clean_n != n ||
        (g_crt_on && sm_on() && (g_mid == NULL || (size_t)g_mid_n != n)) || (g_crt_on && !crt_in_step()) ||
        (sm_on() && !sm_in_step()) || sm_map_on()) {
        return;
    }
    for (k = 0; k < 2; k++) {
        if (g_pf_n[k] != n) {
            host_free(g_pf_buf[k]);
            g_pf_buf[k] = (uint32_t *)host_alloc(n * sizeof(uint32_t));
            g_pf_n[k] = g_pf_buf[k] != NULL ? n : 0u;
        }
        if (g_pf_buf[k] == NULL) {
            return;
        }
    }
    post_whole(g_pf_buf[0], g_pf_buf[1]);
    g_psame = memcmp(g_view, g_pf_buf[0], n * sizeof(uint32_t)) == 0;
    if (!g_psame) {
        g_psame_wait = SAME_WAIT_SHOWS;
    }
}
/* ---- PERF-68 (main2, end) ---- */

int32_t present_crt_period_rows(void)
{
    int32_t lines = 0;
    int32_t ph = 0;
    const PresentProfile *p = vis();
    int32_t q = p->input_frame != NULL && p->input_frame() == 2u ? 2 : 1;
    if (!g_layout_ready) {
        return g_scaler.L.sh;
    }
    crt_base(g_scaler.L.h / q < 1 ? 1 : g_scaler.L.h / q, &lines, &ph);   /* extension CRT6: the base's rows */
    return ph;
}

void present_set_screen(int32_t w, int32_t h)
{
    w = w > 0 && h > 0 ? w : 0;
    h = w > 0 ? h : 0;
    if (w == g_mon_w && h == g_mon_h) {
        return;
    }
    g_mon_w = w;
    g_mon_h = h;
    if (g_crt_on && crt_active()) {
        show_all();                            /* the scanlines' spacing changed */
    }
}

int present_set_crt(int on)
{
    on = on != 0;
    if (on != g_crt_on) {
        mpass_sync();                          /* DISPLAY-69 (K): the compose's target (g_clean) may be freed */
        g_crt_on = on;
        crt_buffers();
        if (g_view != NULL) {
            show_all();
        }
    }
    return g_crt_on;
}

int present_crt(void)
{
    return g_crt_on;
}

int32_t present_crt_rows(void)
{
    return g_crt.valid ? g_crt.gh : 0;           /* extension CRT3 (tests) */
}
/* ---- extension CRT (end) ---- */

/* ---- MODERN-23 (begin): the speed log's frames (pspeed.h) ----
 * A core frame with damage is a generation (present_core_frame); a show puts generations on the window: every one
 * when the core frame is shown as it comes (not deferred), the whole view, or the core's own present; under Modern's
 * deferred frames a pass's show those its damage held when it began (g_mpass_gen, mpass_begin), others none new. */
static uint32_t g_core_gen;
static uint32_t g_shown_gen;
static uint32_t g_mpass_gen;                   /* the generation a pass's damage holds (a step pass: none new) */
/* g_show_pass: a pass's own show (mpass_run); g_show_part: a pass's slices shown in an interaction (mpart_show)
 * (declared with the present trace above) */
static int mdefer(void);

static void shown_gen(int reason)
{
    uint32_t cov;
    if (!pspeed_on) {
        return;
    }
    cov = reason == PRESENT_SHOW_VIEW || reason == PRESENT_SHOW_CORE || !mdefer() ? g_core_gen : g_shown_gen;
    if (g_show_part) {
        pspeed_part(g_mpass_gen);              /* MODERN-23: the response's first pixels on the window */
        return;
    }
    if (g_show_pass && (int32_t)(g_mpass_gen - cov) > 0) {
        cov = g_mpass_gen;
    }
    if ((int32_t)(cov - g_shown_gen) > 0) {
        g_shown_gen = cov;
    }
    pspeed_shown(g_shown_gen);
    pspeed_view(pmst_view_name());             /* Modern's startup screens by name, "game" otherwise */
}
/* ---- MODERN-23 (end) ---- */

/* ---- MODERN-26 (begin): the layout hold ----
 * The user's 1:1 video (2026-11-05): with 1:1 on from the launch and a saved game loaded, the finished Modern view of
 * the game's FRAMED layout showed for seconds (the CIVILIZATION window in its own rectangle, its Win16 caption and menu
 * under the OS native menu, the map inset) before the full-client layout; and a switch to 1:1 in play first showed the
 * old view small in the middle (MODERN-25 F6). Both are layouts on their way: the game's screen follows the window at
 * the game's next PeekMessage (F110), the native windows' map window fills the screen there too (NATIVE-WINDOWS-08),
 * and the game paints them after. While that is pending the window keeps its picture (the load cover, or else the last
 * view): no show writes it, but the back end still follows at each one (host_show with no client part: the native
 * windows' admission, the map window's want, the stage's menu and bars; pnwin's host windows wait, present_picture_held).
 * The hold ends when the game's frame follows the window (host_layout_pending 0) and the core has gone idle after its
 * last frame (its painting done), or after LHOLD_LIMIT_US; then the whole view is composed as one pass and shown whole
 * (g_mclient, g_hold), the Windows graphics without Modern drawn and shown at once. The game, its timing, model, RNG
 * and input are untouched: only what the window shows waits. Host clock only (the headless and review runs never hold). */
#define LHOLD_LIMIT_US 8000000u                 /* the longest hold (a frame that never follows; with OS Native
                                                   windows on a machine 99 % busy the load's frame followed after
                                                   3.2 s: 3 s showed the old-sized view at the limit) */
#define LHOLD_IDLE_US 12000u                    /* the core slept this long after a frame of the followed layout:
                                                   its painting done */
#define LHOLD_SETTLE_US 100000u                 /* or this long with no frame since it followed (nothing to paint) */
#define LHOLD_CALM_US 80000u                    /* or no painting frame for this long (a core busy, its colours cycling) */
#define LHOLD_PAINT_PX 16384                    /* a frame whose index changes cover this many pixels paints still (a
                                                   unit's blink, the Status window's, does not) */
#define LHOLD_POLL_US 8000u                     /* the back end followed and asked at most this often (the core polls
                                                   thousands of times a second) */
static int g_lhold;                             /* the hold is on */
static uint64_t g_lhold_poll_us;                /* the last poll's time */
static int g_lhold_pass;                        /* its end's whole pass, not shown yet (Modern) */
static uint64_t g_lhold_t0;                     /* its beginning (host time) */
static uint64_t g_lhold_fr_slept;               /* the core's sleep (slept_us) at its last frame or the last pending
                                                   answer: the core's own idle time counts, not the clock's (a game busy
                                                   after its load presents nothing, and has not painted yet) */
static int g_lhold_fresh;                       /* a frame came since the game's frame followed */
static uint64_t g_lhold_chg_us;                 /* the last frame of the followed layout that painted (LHOLD_PAINT_PX) */
static PresentRect g_fchg;                      /* the core's last frame's index changes (content_note) */
static int32_t g_lhold_shows;                   /* the shows held (the present trace) */
static int g_lhold_pend;                        /* host_layout_pending's last answer (the present trace) */
static uint64_t slept_us(void);
static int host_clock(void);
static void mpass_clear(void);
static void show_all(void);
static void cursor_issue(void);

/* the hold applies: the core's frame shown by the Windows graphics (Modern over it or not), in play, a view.
 * MODERN-35: the windowless canvas too (its game screen follows the window as the framed one does, WL3; the game's
 * pending layout is asked of the core's frame, lhold_pending, not of the canvas) */
static int lhold_on(void)
{
    return g_lhold && host_clock() && g_game_on && g_visible == PRESENT_PROFILE_WINDOWS && !pmst_shown() &&
           g_view != NULL && vis()->shows_core_frame();
}

/* MODERN-35: host_layout_pending of the core's frame (the game screen's size; not the windowless canvas's) */
static int lhold_pending(void)
{
    const PresentFrame *cf = pwin_frame();
    return host_layout_pending(cf->w, cf->h);
}

/* MODERN-35: the hold armed while Modern's startup screens show over the core's frame (the briefing, the load page
 * kept through the load, pmst_view.c): it applies when they go, so that their last picture stays until the game's
 * frame follows the window (not the game's first frame of the old layout, its framed CIVILIZATION window) */
static int lhold_waits(void)
{
    return g_lhold && host_clock() && g_game_on && g_visible == PRESENT_PROFILE_WINDOWS && pmst_shown();
}

static void lhold_begin(const char *why)
{
    uint64_t now;
    if (g_lhold || !host_clock() || !g_game_on) {
        return;
    }
    now = host_now_us();
    g_lhold = 1;
    g_lhold_pass = 0;
    g_lhold_t0 = now;
    g_lhold_fr_slept = slept_us();
    g_lhold_fresh = 0;
    g_lhold_shows = 0;
    g_lhold_pend = 1;
    ptrace_note(why, g_cw, g_ch, g_lay_w, g_lay_h);
}

/* Modern's whole view as one pass from the current frame: the borders and the classic picture under the composite
 * drawn now (into the drawing, held), the composite in the pass's slices, the client shown whole at its end */
static void mpass_whole(void)
{
    PresentRect under;
    const PresentFrame *f = shown();
    present_scale(&g_scaler, f->px, target(), NULL, &under);
    mpass_clear();
    g_mpend.l = 0;
    g_mpend.t = 0;
    g_mpend.r = f->w;
    g_mpend.b = f->h;
    g_mpend_any = 1;
    g_mclient = 1;
    g_hold.l = 0;
    g_hold.t = 0;
    g_hold.r = g_cw;
    g_hold.b = g_ch;
}

/* the hold ends: `whole` the view drawn again from the frame as it is now (shown whole: Modern at its pass's end) */
static void lhold_end(int whole, const char *why)
{
    int on = lhold_on();
    if (!g_lhold) {
        return;
    }
    g_lhold = 0;
    ptrace_note(why, g_lhold_shows, (int32_t)((host_now_us() - g_lhold_t0) / 1000u), g_lay_w, g_lay_h);
    g_lhold_shows = 0;
    if (!whole || !on || !relayout()) {
        return;                                 /* another profile or no view: their own shows */
    }
    if (mdefer()) {
        mpass_whole();
        g_lhold_pass = 1;
    } else {
        show_all();
    }
    cursor_issue();                             /* the pointer's factors of the new layout */
}

/* a core frame (core_frame_body): the hold begins at a new layout the game's frame does not follow yet; while it is
 * on, whether it is a frame of the followed layout, and the core's sleep then (its painting goes on until it sleeps) */
static void lhold_frame(const PresentFrame *f, int relaid)
{
    (void)f;                                    /* MODERN-35: the core's frame is asked (lhold_pending) */
    if (g_lhold) {
        int64_t a = (int64_t)(g_fchg.r - g_fchg.l) * (int64_t)(g_fchg.b - g_fchg.t);
        if (lhold_pending()) {
            g_lhold_fresh = 0;
            g_lhold_fr_slept = slept_us();
        } else if (!g_lhold_fresh || (!present_rect_empty(&g_fchg) && a >= LHOLD_PAINT_PX)) {
            g_lhold_fresh = 1;                  /* the followed layout's first frame, or one that painted */
            g_lhold_chg_us = host_now_us();
            g_lhold_fr_slept = slept_us();
        }
        return;
    }
    if (relaid && host_clock() && g_game_on && lhold_pending()) {
        lhold_begin("hold-begin");
    }
}

/* at a tick while the hold is on: the back end follows (gw_sync), then the end when due; 1 while it goes on */
static int lhold_poll(void)
{
    const PresentFrame *f;
    uint64_t now = host_now_us();
    int pend;
    if (!lhold_on()) {
        if (lhold_waits()) {
            /* MODERN-35: armed under Modern's startup screens: their shows go on; the limit counts from their end */
            if (g_lhold_shows >= 0) {
                ptrace_note("hold-wait", g_cw, g_ch, g_lay_w, g_lay_h);
                g_lhold_shows = -1;
            }
            g_lhold_t0 = now;
            g_lhold_fresh = 0;
            g_lhold_fr_slept = slept_us();
            return 0;
        }
        lhold_end(0, "hold-off");
        return 0;
    }
    if (g_lhold_shows < 0) {
        g_lhold_shows = 0;                      /* MODERN-35: their end: the hold applies from here */
        g_lhold_pend = -1;
    }
    if (now >= g_lhold_poll_us && now - g_lhold_poll_us < LHOLD_POLL_US) {
        return 1;
    }
    g_lhold_poll_us = now;
    f = shown();
    g_reason = PRESENT_SHOW_TICK;
    host_show(0, 0, 0, 0, f->px, f->w, f->h);   /* nothing drawn: the native windows, menu and bars follow */
    g_reason = PRESENT_SHOW_NONE;
    if (!lhold_on()) {
        lhold_end(0, "hold-off");
        return 0;
    }
    if (now - g_lhold_t0 >= LHOLD_LIMIT_US) {
        lhold_end(1, "hold-limit");
        return 0;
    }
    f = pwin_frame();                           /* MODERN-35: the core's frame (not the windowless canvas) */
    pend = host_layout_pending(f->w, f->h);
    if (pend != g_lhold_pend) {
        g_lhold_pend = pend;
        ptrace_note("hold-pending", pend, (int32_t)((now - g_lhold_t0) / 1000u), f->w, f->h);
    }
    if (pend) {
        g_lhold_fresh = 0;                      /* settled only after the core's next frames */
        g_lhold_fr_slept = slept_us();
        return 1;
    }
    if (g_lhold_fresh ? slept_us() - g_lhold_fr_slept < LHOLD_IDLE_US && now - g_lhold_chg_us < LHOLD_CALM_US
                      : slept_us() - g_lhold_fr_slept < LHOLD_SETTLE_US) {
        return 1;
    }
    lhold_end(1, "hold-end");
    return 0;
}

int present_picture_held(void)
{
    return lhold_on() || (g_lhold_pass && g_mclient && mdefer());
}

int present_game_made(void)
{
    return host_clock() ? g_game_on : -1;      /* MODERN-35 */
}

/* MODERN-35 (present_reset): no hold armed (a reset with the game's windows forgotten) */
static void lhold_reset(void)
{
    g_lhold = 0;
    g_lhold_pass = 0;
    g_lhold_shows = 0;
}
/* ---- MODERN-26 (end) ---- */

/* ---- MODERN-47 (begin; the user's request of 2026-11-09 about 15:10 UTC; present.h present_set_popup_scale; ppop.h;
 * docs/ext-POPUP-record.md): the popup layer ----
 * The drawing (g_work) keeps the 1:1 picture whatever the option; show() copies it into the window's picture through
 * the transform (ppop_copy): outside its magnified rectangle each pixel itself, inside it the popups' rectangle
 * magnified.  The popups are read inside the observer's guard (pop_read: the core presents, the ticks); the transform
 * follows them at a show whose picture is theirs (pop_take: not while a Modern pass composes a view of an older state;
 * a pass composes for the transform taken at its beginning, shown at its end).  A new transform copies the old and the
 * new magnified rectangles again (g_pop_dirty).  Option 1: no work beyond the flags' tests. */

/* a frame of the core screen's size shows (pnwin.c frame_on_core's rule): the Windows graphics' core frame (Modern's
 * too; not Modern's startup screens), the DOS A canvas, the SNES play view */
static int pop_core_like(void)
{
    uint8_t in = present_input_frame();
    const PresentFrame *f;
    const PresentFrame *core;
    if (g_visible == PRESENT_PROFILE_WINDOWS) {
        return vis()->shows_core_frame() && in == (uint8_t)PI_FRAME_WINDOWS && !pmst_shown();
    }
    if (g_visible != PRESENT_PROFILE_DOS && g_visible != PRESENT_PROFILE_SNES) {
        return 0;
    }
    if (in != (uint8_t)PI_FRAME_A && in != (uint8_t)PI_FRAME_WINDOWS) {
        return 0;
    }
    f = vis()->peek();
    core = pwin_frame();
    return f != NULL && core != NULL && f->w == core->w && f->h == core->h && f->w > 0 && f->h > 0;
}

/* DISPLAY-69 (N): the menu bar's factor asked of the windowless canvas now: g_mbar_n while 1:1 applies in the Modern
 * graphics' windowless play, else 1 */
static int mbar_want(void)
{
    return g_mbar_n > 1 && g_visible == PRESENT_PROFILE_WINDOWS && present_modern_active() && one_active() &&
                   pwl_get()
               ? g_mbar_n
               : 1;
}

/* MODERN-56: either option on; a transform of t not the identity; t's tool windows magnified */
static int pop_opt(void)
{
    return g_pop_n > 1 || g_tool_n > 1 || mbar_want() > 1;
}

static int tool_on(const PopT *t)
{
    return t->tx[0].n > 1 || t->tx[1].n > 1 || t->tx[2].n > 1 || t->tx[3].n > 1;   /* (DISPLAY-69 (N): the bar's) */
}

static int pop_xf_on(const PopT *t)
{
    return t->xf.n > 1 || tool_on(t);
}

/* MODERN-56: layer l's transform in t (POP_L_*) */
static const PpopXf *pop_lxf(const PopT *t, int l)
{
    return l == POP_L_POPUPS ? &t->xf : &t->tx[l - 1];
}

/* the popups of a frame of the core screen's size (inside the observer's guard; tick: at most every
 * POP_READ_EVERY_US) */
static void pop_read(int tick)
{
#if CIV_OBSERVER
    uint64_t now;
    W16Rect o;
    int bw = 0;
    if (!pop_opt() || g_view == NULL || !one_active() || pwl_showing() || !pop_core_like()) {
        g_popf_n = 0;
        g_popfx_n = 0;
        g_pop_track = 0;
        memset(g_toolf, 0, sizeof g_toolf);
        return;
    }
    now = host_now_us();
    if (tick && g_pop_read_us != 0u && now >= g_pop_read_us && now - g_pop_read_us < POP_READ_EVERY_US) {
        return;
    }
    g_pop_read_us = now != 0u ? now : 1u;
    g_popf_n = pwl_popup_read(g_visible, g_popf, POP_MAX, g_popfx, POP_EX_MAX, &g_popfx_n);
    if (g_pop_n <= 1) {
        g_popf_n = 0;                           /* MODERN-56: the drop-downs only (over the tool windows) */
    }
    memset(g_toolf, 0, sizeof g_toolf);
    if (g_tool_n > 1) {
        (void)pwl_tool_read(g_visible, g_toolf);   /* MODERN-56 */
    }
    g_pop_track = w16q_sys_track(&o, &bw) && bw > 0;
#else
    (void)tick;
#endif
}

/* pop_read outside a core present or tick (an option changed): in the observer's guard (refresh_windowless's rule) */
static void pop_read_now(void)
{
#if CIV_OBSERVER
    g_pop_read_us = 0u;
    if (w16q_obs_inside()) {
        pop_read(0);
    } else if (W16_OBS_GUARD_BEGIN(W16_OBS_IN_OTHER, W16_OBS_OTHER_COMMAND)) {
        pop_read(0);
        W16_OBS_GUARD_END();
    }
#endif
}

/* DISPLAY-69 (N): the menu bar's and its popups' transforms in t (POP_L_BAR, POP_L_DROP): the bar's canvas rectangle
 * magnified from its top left (as many columns as fit), the popups' bounding box (fx, nfx: the canvas's menu popups,
 * which the canvas placed at n times their 1:1 place) magnified from its own top left; n 1 when they do not fit */
static void mbar_target(PopT *t, const PresentRect *fx, int nfx)
{
    PresentRect bar;
    PresentRect c;
    PresentRect d;
    int32_t nb = 1;
    int32_t nd = 1;
    int i;
    t->tx[2].n = 1;
    t->tx[3].n = 1;
    if (mbar_want() <= 1 || !pwl_showing() || !pwl_bar_canvas(&bar, &nb, &nd) || nb <= 1 || g_view == NULL ||
        !g_layout_ready) {
        return;
    }
    present_host_rect(&g_scaler.L, &bar, &c);
    present_rect_clip(&c, g_cw, g_ch);
    if (present_rect_empty(&c)) {
        return;
    }
    if (c.r - c.l > (g_cw - c.l) / nb) {
        c.r = c.l + (g_cw - c.l) / nb;
    }
    if (c.t + nb * (c.b - c.t) <= g_ch && c.r > c.l) {
        t->tx[2].n = (int)nb;
        t->tx[2].src = c;
        t->tx[2].dst.l = c.l;
        t->tx[2].dst.t = c.t;
        t->tx[2].dst.r = c.l + nb * (c.r - c.l);
        t->tx[2].dst.b = c.t + nb * (c.b - c.t);
    }
    memset(&d, 0, sizeof d);
    for (i = 0; i < nfx; i++) {
        PresentRect h;
        present_host_rect(&g_scaler.L, &fx[i], &h);
        if (!present_rect_empty(&h)) {
            present_rect_union(&d, &h);
        }
    }
    if (nd > 1 && t->tx[2].n > 1 && !present_rect_empty(&d) && d.l >= 0 && d.t >= 0 &&
        d.l + nd * (d.r - d.l) <= g_cw && d.t + nd * (d.b - d.t) <= g_ch) {
        t->tx[3].n = (int)nd;
        t->tx[3].src = d;
        t->tx[3].dst.l = d.l;
        t->tx[3].dst.t = d.t;
        t->tx[3].dst.r = d.l + nd * (d.r - d.l);
        t->tx[3].dst.b = d.t + nd * (d.b - d.t);
    }
}

/* the transform the shown frame's popups ask for now: their rectangles (the windowless canvas's window floats, the
 * popups read, an Amiga or Atari ST page over the play page) in client pixels, about the bottom-most one's centre */
static void pop_target(PopT *t)
{
    PresentRect fr[POP_MAX];
    PresentRect fx[POP_EX_MAX];
    PresentRect b;
    int nfr = 0;
    int nfx = 0;
    int i;
    int32_t ax = 0;
    int32_t ay = 0;
    PresentRect tf[2];
    int wlf = 0;                                /* MODERN-56: pwl_tool_canvas's flags */
    memset(t, 0, sizeof *t);
    memset(&b, 0, sizeof b);
    memset(tf, 0, sizeof tf);
    if (pop_opt() && g_view != NULL && g_layout_ready && one_active()) {
        if (g_tool_n > 1) {                     /* MODERN-56: the World Map and the Status window */
            if (pwl_showing()) {
                wlf = pwl_tool_canvas(tf);
            } else if (pop_core_like()) {
                memcpy(tf, g_toolf, sizeof tf);
            } else if (panels_profile()) {
                /* the OS-native panels: magnified by their own windows (present_tool_panel_n), the client the map */
            } else if (g_visible == PRESENT_PROFILE_AMIGA) {
                (void)(pamiga_in_play() && pamiga_tool_rects(tf));
                wlf = PWL_TOOL_S_FOOT;          /* the play page's column: the status panel its last piece */
            } else if (g_visible == PRESENT_PROFILE_ATARI_ST) {
                (void)(patari_in_play() && patari_tool_rects(tf));
                wlf = PWL_TOOL_S_FOOT;
            }
        }
        if (pwl_showing()) {
            nfr = pwl_popup_canvas(fr, POP_MAX, fx, POP_EX_MAX, &nfx);
        } else if (pop_core_like()) {
            nfr = g_popf_n;
            nfx = g_popfx_n;
            memcpy(fr, g_popf, (size_t)nfr * sizeof fr[0]);
            memcpy(fx, g_popfx, (size_t)nfx * sizeof fx[0]);
        } else if (g_visible == PRESENT_PROFILE_AMIGA || g_visible == PRESENT_PROFILE_ATARI_ST) {
            int k = g_visible == PRESENT_PROFILE_AMIGA ? (pamiga_in_play() ? pamiga_page_rect(&fr[0]) : 0)
                                                       : (patari_in_play() ? patari_page_rect(&fr[0]) : 0);
            nfr = k == 2 ? 1 : 0;
        }
        if (g_pop_n <= 1) {
            nfr = 0;                            /* MODERN-56: the tool windows alone */
        }
    }
    for (i = 0; i < nfr; i++) {
        PresentRect c;
        present_host_rect(&g_scaler.L, &fr[i], &c);
        if (present_rect_empty(&c)) {
            continue;
        }
        if (t->npop++ == 0) {
            ax = c.l + (c.r - c.l) / 2;
            ay = c.t + (c.b - c.t) / 2;
        }
        present_rect_union(&b, &c);
        if (t->npr < POP_MAX) {
            t->pr[t->npr++] = c;                /* MODERN-48 */
        }
    }
    ppop_fit(&t->xf, t->npop > 0 ? &b : NULL, ax, ay, g_cw, g_ch, g_pop_n);
    if (t->xf.n <= 1) {
        t->npr = 0;                             /* MODERN-48: (the identity: nothing composed apart) */
    }
    if (g_tool_n > 1 && (!present_rect_empty(&tf[0]) || !present_rect_empty(&tf[1]))) {
        PresentRect tc[2];
        memset(tc, 0, sizeof tc);
        for (i = 0; i < 2; i++) {
            if (!present_rect_empty(&tf[i])) {
                present_host_rect(&g_scaler.L, &tf[i], &tc[i]);
            }
        }
        if ((wlf & PWL_TOOL_S_FOOT) != 0 && !present_rect_empty(&tc[1]) && tc[1].b < g_ch) {
            tc[1].b = g_ch;                     /* windowless: the column's background below S, magnified with it */
        }
        ppop_fit_tools(t->tx, tc, g_cw, g_ch, g_tool_n);   /* MODERN-56 */
    }
    mbar_target(t, fx, nfx);                    /* DISPLAY-69 (N) */
    if (pop_xf_on(t)) {
        for (i = 0; i < nfx && t->nex < POP_EX_MAX; i++) {
            PresentRect c;
            int l;
            int meet = 0;
            present_host_rect(&g_scaler.L, &fx[i], &c);
            if (t->tx[3].n > 1) {
                break;                          /* DISPLAY-69 (N): the menu popups magnified (POP_L_DROP) */
            }
            for (l = 0; l < POP_LAYERS && !present_rect_empty(&c); l++) {
                const PpopXf *x = pop_lxf(t, l);
                meet = meet || (x->n > 1 && c.l < x->dst.r && x->dst.l < c.r && c.t < x->dst.b && x->dst.t < c.b);
            }
            if (meet) {
                t->ex[t->nex++] = c;
            }
        }
    }
}

static int pop_differ(const PopT *a, const PopT *b)
{
    if (ppop_differ(&a->xf, &b->xf) || ppop_differ(&a->tx[0], &b->tx[0]) || ppop_differ(&a->tx[1], &b->tx[1]) ||
        ppop_differ(&a->tx[2], &b->tx[2]) || ppop_differ(&a->tx[3], &b->tx[3])) {   /* (DISPLAY-69 (N)) */
        return 1;                               /* (MODERN-56: the tool windows' too) */
    }
    return pop_xf_on(a) &&
           (a->nex != b->nex || memcmp(a->ex, b->ex, (size_t)a->nex * sizeof a->ex[0]) != 0 ||
            a->npr != b->npr || memcmp(a->pr, b->pr, (size_t)a->npr * sizeof a->pr[0]) != 0);   /* MODERN-48 */
}

/* transform t shown from now: the old magnified rectangle and the new one copied again at this show */
static void pop_apply(const PopT *t)
{
    PresentRect mb;
    int l;
    for (l = 0; l < POP_LAYERS; l++) {         /* (MODERN-56: each layer's) */
        const PpopXf *o = pop_lxf(&g_popc, l);
        const PpopXf *nw = pop_lxf(t, l);
        if (o->n > 1) {
            present_rect_union(&g_pop_dirty, &o->dst);
        }
        if (nw->n > 1) {
            present_rect_union(&g_pop_dirty, &nw->dst);
        }
        if (l == POP_L_POPUPS || ppop_differ(o, nw)) {
            g_shp[l].ok = 0;                   /* MODERN-48: the magnified compose made again (pop_sharp_part) */
            memset(&g_shp[l].pend, 0, sizeof g_shp[l].pend);
        }
    }
    g_popc = *t;
    (void)pmap_layer_pop(&mb, &g_pop_mgen);    /* (pop_map) agreed with the zoom layer's clip as it is */
    g_pop_mwait = 0u;
    g_pop_mnow = 0;
    if (pspeed_on) {
        int32_t s[4];
        int32_t d[4];
        s[0] = g_popc.xf.src.l;
        s[1] = g_popc.xf.src.t;
        s[2] = g_popc.xf.src.r;
        s[3] = g_popc.xf.src.b;
        d[0] = g_popc.xf.dst.l;
        d[1] = g_popc.xf.dst.t;
        d[2] = g_popc.xf.dst.r;
        d[3] = g_popc.xf.dst.b;
        pspeed_pop(g_popc.xf.n, g_popc.npop, s, d);
    }
    if (ptrace_on) {
        ptrace_note("pop", g_popc.xf.n, g_popc.xf.dst.l, g_popc.xf.dst.t, g_popc.npop);
        if (tool_on(&g_popc)) {
            ptrace_note("tool", g_popc.tx[0].n, g_popc.tx[0].dst.r, g_popc.tx[1].n, g_popc.tx[1].dst.b);
        }
    }
    if (pspeed_on && tool_on(&g_popc)) {
        for (l = 0; l < 2; l++) {               /* (the tool windows'; DISPLAY-69 (N): not the bar's) */
            int32_t s[4];
            int32_t d[4];
            s[0] = g_popc.tx[l].src.l;
            s[1] = g_popc.tx[l].src.t;
            s[2] = g_popc.tx[l].src.r;
            s[3] = g_popc.tx[l].src.b;
            d[0] = g_popc.tx[l].dst.l;
            d[1] = g_popc.tx[l].dst.t;
            d[2] = g_popc.tx[l].dst.r;
            d[3] = g_popc.tx[l].dst.b;
            pspeed_pop(g_popc.tx[l].n, -1 - l, s, d);   /* MODERN-56: pops= -1 the World Map, -2 the Status */
        }
    }
}

/* no Modern pass has a view of another state to show (none pending, none composing, no pixels held) */
static int pop_settled(void)
{
    return !g_mas.on && !g_mpend_any && g_mjobs == 0 && present_rect_empty(&g_hold);
}

/* Over the zoom layer (not the DOS profile's: its boxes are drawn over the layer, not cut from its clip) a popup comes
 * and goes with the layer's clip, not with a Modern pass: the overlay that changes the clip gives the popup's pixels
 * back (composed then from the shown frame) or puts the map over them again (at its publication).  So a transform
 * whose change reaches the layer's box applies at the first show after such an overlay: one that only adds popup
 * pixels when the clip has changed since the shown transform agreed with it and its pixels given back are composed;
 * one that gives pixels back to the map, when also published (not held).  Until then the old transform stays (else a
 * new magnified rectangle would show the map under a popup not yet given back, or the old one the map put over a
 * closed popup, magnified), at most POP_MAP_WAIT_US (then the settled rule).  The popups and the map window's region
 * are read at the same core present (windowless: both the arrangement's floats).  1: apply t now; -1: wait; 0: not the
 * layer's (the settled rule or a pass's end) */
static int pop_map(const PopT *t)
{
    PresentRect box;
    PresentRect u;
    uint32_t gen = 0u;
    int st = pmap_layer_pop(&box, &gen);
    uint64_t now;
    if (!ppop_differ(&t->xf, &g_popc.xf)) {
        g_pop_mgen = gen;                       /* agreed */
        g_pop_mwait = 0u;
        g_pop_mnow = 0;
        return 0;
    }
    if (st == 0 || g_pop_mnow) {
        return 0;
    }
    memset(&u, 0, sizeof u);
    if (t->xf.n > 1) {
        u = t->xf.src;
    }
    if (g_popc.xf.n > 1) {
        present_rect_union(&u, &g_popc.xf.src);
    }
    if (present_rect_empty(&u) || u.l >= box.r || box.l >= u.r || u.t >= box.b || box.t >= u.b) {
        return 0;
    }
    if (gen != g_pop_mgen && (st & 2) != 0) {
        const PresentRect *o = &g_popc.xf.src;
        const PresentRect *nw = &t->xf.src;
        int back = g_popc.xf.n > 1 &&
                   (t->xf.n <= 1 || o->l < nw->l || o->t < nw->t || o->r > nw->r || o->b > nw->b);
        if (!back || (st & 4) != 0) {
            return 1;
        }
    }
    now = host_clock() ? host_now_us() : 0u;
    if (now == 0u) {
        return 0;
    }
    if (g_pop_mwait == 0u) {
        g_pop_mwait = now;
    }
    return now - g_pop_mwait < POP_MAP_WAIT_US ? -1 : 0;
}

/* at a show: the transform its picture has (over the zoom layer: pop_map; a pass's end: the one taken at its
 * beginning; a settled picture: the popups' now) */
static void pop_take(void)
{
    PopT t;
    int m;
    pop_target(&t);
    m = pop_map(&t);
    if (m != 0) {
        if (m > 0) {
            pop_apply(&t);
            if (g_pop_passv) {
                g_pop_pass = t;                 /* a pass in progress ends with it (its picture there is this one) */
            }
        }
        return;
    }
    if (g_show_pass && !g_show_resp) {
        if (g_pop_passv) {
            g_pop_passv = 0;
            if (pop_differ(&g_pop_pass, &g_popc)) {
                pop_apply(&g_pop_pass);
            }
        }
        return;
    }
    if (!pop_settled()) {
        return;
    }
    if (pop_differ(&t, &g_popc)) {
        pop_apply(&t);
    }
}

/* ---- MODERN-48 (the user's request of 2026-11-12 about 08:50 UTC: "at 2x and 3x in modern graphics style, these
 * screens shall not be pixelated ... ok for other graphics mode, so do not change anything for them";
 * docs/ext-POPUP-record.md): the Modern graphics' popups composed at n times the 1:1 scale ----
 * In the Modern graphics (not its startup screens) the magnified rectangle's popups are not the 1:1 picture's pixels
 * enlarged: each popup's part of a copied rectangle is composed again from the shown frame at the layout that shows
 * src at dst (ppop_layout: n times the 1:1 scale), as Modern composes a frame at a scale of n outside 1:1: the classic
 * picture at that scale (its whole-pixel blocks: what has no art), the pack's art, chrome and glyphs over it
 * (pmod_compose_aside: no memo, the view's state untouched) and the style overlays of the popups (the city screen's
 * panels and buttons, captions, option rows: pmsk_compose_aside), into a picture of its own (g_popv), then copied into
 * the window's picture over the nearest-neighbour copy, but for the exclusions (shown 1:1 above).  dst's pixels outside
 * the popups (the box between two popups) stay the 1:1 picture's, magnified.  Composed at the shows that copy them, so
 * it changes exactly when the 1:1 picture does (a transform's change: the whole dst); the frame is the one the show
 * shows.  The verify mode composes each part again without any cache (pmod_compose_aside_plain) and compares: X lines
 * with stale 18.  Every other graphics, and option 1, as before. */
static uint32_t *g_popvv;                       /* the verify mode's reference */
static size_t g_popvv_n;

/* MODERN-56: the sharp functions' layer g_shl: its transform, its rectangles (the popups'; a tool window's own src) */
static const PpopXf *sh_xf(void)
{
    return pop_lxf(&g_popc, g_shl);
}

static int sh_npr(void)
{
    return g_shl == POP_L_POPUPS ? g_popc.npr : (sh_xf()->n > 1 ? 1 : 0);
}

static const PresentRect *sh_pr(int i)
{
    return g_shl == POP_L_POPUPS ? &g_popc.pr[i] : &sh_xf()->src;
}

static int pop_sharp(void)
{
    return sh_xf()->n > 1 && sh_npr() > 0 && g_visible == PRESENT_PROFILE_WINDOWS && present_modern_active() &&
           !pmst_shown() && g_layout_ready;
}

/* frame f's classic picture, the pack's art and the popups' overlays of client rectangle c at layout Lp into buf;
 * *o the client pixels written */
static void pop_sharp_draw(const PresentFrame *f, uint32_t *buf, const PresentLayout *Lp, const PresentRect *c,
                           int plain, PresentRect *o)
{
    PresentRect fr;
    PresentRect o2;
    memset(o, 0, sizeof *o);
    if (!ppop_frame_rect(Lp, c, &fr)) {
        return;
    }
    present_scale(&g_popsc, f->px, buf, &fr, &o2);
    if (present_rect_empty(&o2)) {
        return;
    }
    *o = o2;
    if (plain) {
        pmod_compose_aside_plain(f, buf, g_cw, g_ch, Lp, &o2);
    } else {
        pmod_compose_aside(f, buf, g_cw, g_ch, Lp, &o2);
    }
    o2 = *o;
    if (g_shl == POP_L_POPUPS || g_shl == POP_L_DROP) {
        pmsk_compose_aside(f, buf, g_cw, g_ch, Lp, &o2);
    } else if (g_shl == POP_L_BAR) {
        pmsk_compose_aside_bar(f, buf, g_cw, g_ch, Lp, &o2);   /* DISPLAY-69 (N) */
    } else {
        pmsk_compose_aside_tool(f, buf, g_cw, g_ch, Lp, &o2);   /* MODERN-56: the Status panel's, the minimap's */
    }
}

/* the verify mode: q (written from g_popv) composed again without caches and compared */
static void pop_sharp_verify(const PresentFrame *f, const PresentLayout *Lp, const PresentRect *c, const PresentRect *q)
{
    size_t n = (size_t)g_cw * (size_t)g_ch;
    PresentRect o;
    uint64_t nd = 0u;
    uint64_t npx = 0u;
    int32_t fx = -1;
    int32_t fy = -1;
    int32_t x;
    int32_t y;
    if (g_popvv_n < n) {
        host_free(g_popvv);
        g_popvv = (uint32_t *)host_alloc(n * sizeof(uint32_t));
        g_popvv_n = g_popvv != NULL ? n : 0u;
    }
    if (g_popvv == NULL) {
        return;
    }
    pop_sharp_draw(f, g_popvv, Lp, c, 1, &o);
    for (y = q->t; y < q->b; y++) {
        const uint32_t *a = g_popv + (size_t)y * (size_t)g_cw;
        const uint32_t *b = g_popvv + (size_t)y * (size_t)g_cw;
        for (x = q->l; x < q->r; x++) {
            npx++;
            if (((a[x] ^ b[x]) & 0xFFFFFFu) != 0u && nd++ == 0u) {
                fx = x;
                fy = y;
            }
        }
    }
    pspeed_verify(nd, npx, q->l, q->t, q->r, q->b, fx, fy, 18);
}

/* the magnified compose kept (g_popv): the 1:1 source pixels it was composed for (g_popsnap, client coordinates of
 * the 1:1 picture), valid for layout g_popsnap_L while g_popsnap_ok.  A copied rectangle composes again only the
 * tiles of its source whose 1:1 pixels changed since (the popups' own animation, a changed row); the rest of it is
 * copied from g_popv as composed before.  Without it a city screen open composed its animated parts again at every
 * show of the view's damage over it: 330 ms a second at 2x, the core's thread busy at 3x (p48-w2, p48-w3) */
#define POP_TILE 16
#define POP_RUNS 32
/* the popups' own animation (the city screen's map: Modern's animated terrain steps the 1:1 picture's pixels there
 * several times a second) composed again at most this often, but at once within POP_SHARP_INPUT_US of a key or button
 * (a click's response); a change put off is composed at the tick that reaches the gap (pop_flush) */
#define POP_SHARP_GAP_US 150000u
#define POP_SHARP_INPUT_US 600000u
#define POP_SHARP_COST_X 6u

/* 1 when changed tiles are composed now (else put off: g_pop_pend) */
static int pop_sharp_now(void)
{
    uint64_t now;
    if (!host_clock()) {
        return 1;                               /* (headless: no clock to pace by) */
    }
    now = host_now_us();
    if ((g_input_at != 0u && now - g_input_at < POP_SHARP_INPUT_US) ||
        (now - g_popsharp_at >= POP_SHARP_GAP_US && now - g_popsharp_at >= POP_SHARP_COST_X * g_popsharp_cost)) {
        return 1;
    }
    return 0;
}

/* the popups' parts of client rectangle c (inside dst) composed into g_popv */
static void pop_sharp_rect(const PresentFrame *f, const PresentLayout *Lp, const PresentRect *c)
{
    int i;
    for (i = 0; i < sh_npr(); i++) {
        PresentRect m;
        PresentRect q;
        PresentRect o;
        ppop_fwd_rect(sh_xf(), sh_pr(i), &m);
        q.l = m.l > c->l ? m.l : c->l;
        q.t = m.t > c->t ? m.t : c->t;
        q.r = m.r < c->r ? m.r : c->r;
        q.b = m.b < c->b ? m.b : c->b;
        present_rect_clip(&q, g_cw, g_ch);
        if (present_rect_empty(&q)) {
            continue;
        }
        pop_sharp_draw(f, g_popv, Lp, &q, 0, &o);
        if (!present_rect_empty(&o) && present_verify_on) {
            pop_sharp_verify(f, Lp, &q, &q);
        }
    }
}

static void pop_snap(const uint32_t *src, const PresentRect *r)
{
    int32_t y;
    for (y = r->t; y < r->b; y++) {
        size_t o = (size_t)y * (size_t)g_cw + (size_t)r->l;
        memcpy(g_popsnap + o, src + o, (size_t)(r->r - r->l) * sizeof(uint32_t));
    }
}

static int pop_snap_differs(const uint32_t *src, const PresentRect *r)
{
    int32_t y;
    for (y = r->t; y < r->b; y++) {
        size_t o = (size_t)y * (size_t)g_cw + (size_t)r->l;
        if (memcmp(g_popsnap + o, src + o, (size_t)(r->r - r->l) * sizeof(uint32_t)) != 0) {
            return 1;
        }
    }
    return 0;
}

/* the popups' part of client rectangle e (the window's picture copied there already from the 1:1 picture src)
 * composed at n times the 1:1 scale where its source changed, and copied over it from g_popv, but for the
 * exclusions ex[0..nex) (MODERN-56: the menu loop's drop-downs and the layers above g_shl) */
static void pop_sharp_part(const PresentFrame *f, const uint32_t *src, const PresentRect *e, const PresentRect *ex,
                           int nex)
{
    PresentLayout Lp;
    PresentRect s;
    PresentRect q;
    size_t n = (size_t)g_cw * (size_t)g_ch;
    int i;
    if (f == NULL || f->px == NULL || g_view == NULL || src == NULL || n == 0u) {
        return;
    }
    if (g_popv_n != n || g_popsnap_n != n) {
        host_free(g_popv);
        host_free(g_popsnap);
        g_popv = (uint32_t *)host_alloc(n * sizeof(uint32_t));
        g_popsnap = (uint32_t *)host_alloc(n * sizeof(uint32_t));
        g_popv_n = g_popv != NULL && g_popsnap != NULL ? n : 0u;
        g_popsnap_n = g_popv_n;
        g_popsnap_ok = 0;
    }
    if (g_popv_n == 0u) {
        return;
    }
    ppop_layout(sh_xf(), &g_scaler.L, &Lp);
    if (!g_popsnap_ok || !present_layout_equal(&Lp, &g_popsnap_L)) {
        g_popsnap_ok = 0;
        g_popsnap_L = Lp;
    }
    present_scaler_set(&g_popsc, &Lp);          /* (kept while the layout is the same) */
    q = *e;
    present_rect_clip(&q, g_cw, g_ch);
    ppop_inv_rect(sh_xf(), &q, &s);
    present_rect_clip(&s, g_cw, g_ch);
    if (present_rect_empty(&s)) {
        return;
    }
    if (!g_popsnap_ok) {
        PresentRect m;
        ppop_fwd_rect(sh_xf(), &s, &m);
        pop_sharp_rect(f, &Lp, &m);
        pop_snap(src, &s);
        /* valid once the whole of dst was composed (a transform's change copies it whole) */
        g_popsnap_ok = q.l <= sh_xf()->dst.l && q.t <= sh_xf()->dst.t && q.r >= sh_xf()->dst.r &&
                       q.b >= sh_xf()->dst.b;
    } else {
        /* the changed tiles' runs; composed as their box when that is at most twice their area (one compose on the
         * pool's threads), else each by itself */
        PresentRect runs[POP_RUNS];
        PresentRect box;
        int nr = 0;
        int64_t area = 0;
        int32_t ty;
        int now = pop_sharp_now();
        memset(&box, 0, sizeof box);
        for (ty = s.t; ty < s.b; ty += POP_TILE) {
            int32_t tx;
            PresentRect run;
            run.t = ty;
            run.b = ty + POP_TILE < s.b ? ty + POP_TILE : s.b;
            run.l = run.r = -1;
            for (tx = s.l; tx < s.r + POP_TILE; tx += POP_TILE) {   /* (the last: none, the run ends) */
                PresentRect t;
                int ch = 0;
                memset(&t, 0, sizeof t);
                if (tx < s.r) {
                    t.l = tx;
                    t.r = tx + POP_TILE < s.r ? tx + POP_TILE : s.r;
                    t.t = run.t;
                    t.b = run.b;
                    ch = pop_snap_differs(src, &t);
                }
                if (ch) {
                    if (run.l < 0) {
                        run.l = t.l;
                    }
                    run.r = t.r;
                } else if (run.l >= 0 && !now) {
                    present_rect_union(&g_pop_pend, &run);   /* (put off: its g_popv pixels shown meanwhile) */
                    run.l = run.r = -1;
                } else if (run.l >= 0) {
                    if (nr == POP_RUNS) {
                        runs[nr - 1] = box;     /* (too many: their box) */
                    } else {
                        runs[nr++] = run;
                    }
                    present_rect_union(&box, &run);
                    area += (int64_t)(run.r - run.l) * (run.b - run.t);
                    pop_snap(src, &run);
                    run.l = run.r = -1;
                }
            }
        }
        if (nr > 0) {
            int k;
            g_popsharp_at = host_clock() ? host_now_us() : 0u;
            if (nr == 1 || (int64_t)(box.r - box.l) * (box.b - box.t) <= 2 * area || nr == POP_RUNS) {
                runs[0] = box;
                nr = 1;
            }
            for (k = 0; k < nr; k++) {
                PresentRect m;
                ppop_fwd_rect(sh_xf(), &runs[k], &m);
                pop_sharp_rect(f, &Lp, &m);
            }
            g_popsharp_cost = g_popsharp_at != 0u ? host_now_us() - g_popsharp_at : 0u;
        }
    }
    for (i = 0; i < sh_npr(); i++) {
        PresentRect m;
        PresentRect c;
        ppop_fwd_rect(sh_xf(), sh_pr(i), &m);
        c.l = m.l > q.l ? m.l : q.l;
        c.t = m.t > q.t ? m.t : q.t;
        c.r = m.r < q.r ? m.r : q.r;
        c.b = m.b < q.b ? m.b : q.b;
        if (!present_rect_empty(&c)) {
            ppop_copy_less(g_popv, g_view, g_cw, g_ch, &c, ex, nex);
        }
    }
}

/* MODERN-56: the pieces of r less the rectangles cut[0..ncut) into out (room for max; a piece that finds no room
 * is dropped, not possible for max 4^ncut), their count */
#define POP_PIECES 64
static int rects_less(const PresentRect *r, const PresentRect *cut, int ncut, PresentRect *out, int max)
{
    PresentRect tmp[POP_PIECES];
    int n = 0;
    int k;
    if (present_rect_empty(r)) {
        return 0;
    }
    out[n++] = *r;
    for (k = 0; k < ncut; k++) {
        const PresentRect *c = &cut[k];
        int m = 0;
        int i;
        for (i = 0; i < n; i++) {
            const PresentRect *p = &out[i];
            PresentRect q;
            PresentRect a;
            q.l = p->l > c->l ? p->l : c->l;
            q.t = p->t > c->t ? p->t : c->t;
            q.r = p->r < c->r ? p->r : c->r;
            q.b = p->b < c->b ? p->b : c->b;
            if (q.l >= q.r || q.t >= q.b) {
                if (m < POP_PIECES) {
                    tmp[m++] = *p;
                }
                continue;
            }
            a = *p;                             /* above, below, then beside within q's rows */
            a.b = q.t;
            if (!present_rect_empty(&a) && m < POP_PIECES) {
                tmp[m++] = a;
            }
            a = *p;
            a.t = q.b;
            if (!present_rect_empty(&a) && m < POP_PIECES) {
                tmp[m++] = a;
            }
            a = q;
            a.l = p->l;
            a.r = q.l;
            if (!present_rect_empty(&a) && m < POP_PIECES) {
                tmp[m++] = a;
            }
            a = q;
            a.l = q.r;
            a.r = p->r;
            if (!present_rect_empty(&a) && m < POP_PIECES) {
                tmp[m++] = a;
            }
        }
        n = m < max ? m : max;
        memcpy(out, tmp, (size_t)n * sizeof out[0]);
    }
    return n;
}

/* ppop_copy, then the popups composed sharp over it where pop_sharp applies.  MODERN-56: with a tool window magnified,
 * the layers from the bottom (1:1, the World Map, the Status window, the popups), each pixel of e written once: by the
 * topmost layer whose magnified rectangle holds it (so a pixel whose source a pass holds keeps what it showed) */
static void pop_copy_part(const PresentFrame *f, const uint32_t *src, const PresentRect *e, const PresentRect *hold)
{
    PresentRect pc[POP_PIECES];
    PresentRect cut[POP_LAYERS];
    PresentRect exx[POP_EX_MAX + POP_LAYERS];
    PpopXf id;
    int np;
    int i;
    int l;
    if (!tool_on(&g_popc)) {
        ppop_copy(&g_popc.xf, g_popc.ex, g_popc.nex, src, g_view, g_cw, g_ch, e, hold);
        g_shl = POP_L_POPUPS;
        if (pop_sharp()) {
            pop_sharp_part(f, src, e, g_popc.ex, g_popc.nex);
        }
        return;
    }
    memset(&id, 0, sizeof id);
    id.n = 1;
    for (l = 0, i = 0; l < POP_LAYERS; l++) {
        const PpopXf *x = pop_lxf(&g_popc, l);
        if (x->n > 1) {
            cut[i++] = x->dst;
        }
    }
    np = rects_less(e, cut, i, pc, POP_PIECES);
    for (i = 0; i < np; i++) {
        ppop_copy(&id, NULL, 0, src, g_view, g_cw, g_ch, &pc[i], hold);
    }
    for (l = 0; l < POP_LAYERS; l++) {
        const PpopXf *x = pop_lxf(&g_popc, l);
        PresentRect r;
        int nh = 0;
        int k;
        if (x->n <= 1) {
            continue;
        }
        r.l = e->l > x->dst.l ? e->l : x->dst.l;
        r.t = e->t > x->dst.t ? e->t : x->dst.t;
        r.r = e->r < x->dst.r ? e->r : x->dst.r;
        r.b = e->b < x->dst.b ? e->b : x->dst.b;
        present_rect_clip(&r, g_cw, g_ch);
        if (present_rect_empty(&r)) {
            continue;
        }
        for (k = l + 1; k < POP_LAYERS; k++) {
            const PpopXf *y = pop_lxf(&g_popc, k);
            if (y->n > 1) {
                cut[nh++] = y->dst;
            }
        }
        np = rects_less(&r, cut, nh, pc, POP_PIECES);
        for (i = 0; i < np; i++) {
            ppop_copy(x, g_popc.ex, g_popc.nex, src, g_view, g_cw, g_ch, &pc[i], hold);
        }
        g_shl = l;
        if (np > 0 && pop_sharp()) {
            memcpy(exx, g_popc.ex, (size_t)g_popc.nex * sizeof exx[0]);
            memcpy(exx + g_popc.nex, cut, (size_t)nh * sizeof exx[0]);
            pop_sharp_part(f, src, &r, exx, g_popc.nex + nh);
        }
    }
    g_shl = POP_L_POPUPS;
}
/* ---- MODERN-48 (end of the sharp compose) ---- */

/* show()'s copy while the layer is on, or its last transform's pixels are due: o's pixels and the dirty rectangle
 * through the transform (extension CRT: the filter over them as before, the magnified part from the clean image
 * unfiltered); *o becomes the client rectangle written */
static void pop_copy(PresentRect *o, const PresentFrame *f)
{
    PresentRect parts[5 + POP_EX_MAX + 4];
    PresentRect all;
    const PresentRect *hold = g_show_pass ? NULL : &g_hold;   /* front_copy_free's rule */
    int np;
    int i;
    memset(&all, 0, sizeof all);
    if (crt_active()) {
        PresentRect e = *o;
        PresentRect oc;
        present_rect_union(&e, &g_pop_dirty);
        post_show(&e, &oc);                     /* FILTER-65: the smoothing filter, the scanlines */
        all = oc;
        if (pop_xf_on(&g_popc)) {
            PresentRect q;
            int l;
            memset(&q, 0, sizeof q);
            for (l = 0; l < POP_LAYERS; l++) {  /* (MODERN-56: each layer's) */
                const PpopXf *x = pop_lxf(&g_popc, l);
                PresentRect d;
                PresentRect m;
                if (x->n <= 1) {
                    continue;
                }
                d.l = oc.l > x->dst.l ? oc.l : x->dst.l;
                d.t = oc.t > x->dst.t ? oc.t : x->dst.t;
                d.r = oc.r < x->dst.r ? oc.r : x->dst.r;
                d.b = oc.b < x->dst.b ? oc.b : x->dst.b;
                if (!present_rect_empty(&d)) {
                    present_rect_union(&q, &d);
                }
                ppop_fwd_rect(x, &oc, &m);
                present_rect_union(&q, &m);
            }
            if (!present_rect_empty(&q)) {
                pop_copy_part(f, g_clean, &q, NULL);   /* MODERN-48 */
                present_rect_union(&all, &q);
            }
        }
    } else {
        if (!present_rect_empty(&g_pop_dirty)) {
            pop_copy_part(f, g_work, &g_pop_dirty, hold);   /* MODERN-48 */
            present_rect_union(&all, &g_pop_dirty);
        }
        np = ppop_damage(&g_popc.xf, g_popc.ex, g_popc.nex, o, parts);
        for (i = 0; i < 4; i++) {               /* MODERN-56: o's part of a tool window magnified (DISPLAY-69 (N): the bar's) */
            if (g_popc.tx[i].n > 1) {
                ppop_fwd_rect(&g_popc.tx[i], o, &parts[np]);
                if (!present_rect_empty(&parts[np])) {
                    np++;
                }
            }
        }
        for (i = 0; i < np; i++) {
            const PresentRect *d = &g_pop_dirty;
            if (!present_rect_empty(d) && parts[i].l >= d->l && parts[i].t >= d->t && parts[i].r <= d->r &&
                parts[i].b <= d->b) {
                continue;                       /* MODERN-48: copied (and composed) with the dirty rectangle */
            }
            pop_copy_part(f, g_work, &parts[i], hold);   /* MODERN-48 */
            present_rect_union(&all, &parts[i]);
        }
    }
    memset(&g_pop_dirty, 0, sizeof g_pop_dirty);
    present_rect_clip(&all, g_cw, g_ch);
    if (present_rect_empty(&all)) {
        memset(&all, 0, sizeof all);
    }
    *o = all;
    if (ptrace_on && g_layout_ready && !present_rect_empty(&all)) {
        ptrace_front(&g_scaler.L, &all);        /* the present trace: the window's picture */
    }
}
/* ---- MODERN-47 (the layer's state and copy; its entry points after show) ---- */

static int g_show_quiet;                       /* MODERN-43: a frame's part shown before its last (show_list) */

static void show(int reason, const PresentRect *out, const PresentFrame *f)
{
    PresentRect o = *out;
    /* PERF-68: this show's scale's region (never a later show's: cleared here) and what the back end gets of it; the
     * picture is the drawing's after this show only by the region's branch below */
    const PresentRegion *rg = g_show_rg;
    const PresentRegion *hrg = NULL;
    int same = g_same;
    int psame = g_psame;                       /* PERF-68 (main2) */
    g_show_rg = NULL;
    g_same = 0;
    g_psame = 0;
    if (g_psame_wait > 0u) {
        g_psame_wait--;
    }
    if (g_same_wait > 0u) {
        g_same_wait--;
    }
    if (lhold_on()) {
        /* MODERN-26: the layout hold: the window keeps its picture; the back end follows (no client part) */
        g_lhold_shows++;
        g_reason = reason;
        host_show(0, 0, 0, 0, f->px, f->w, f->h);
        g_reason = PRESENT_SHOW_NONE;
        return;
    }
    if (pop_opt() || pop_xf_on(&g_popc)) {
        pop_take();                            /* MODERN-47: the transform this picture has */
    }
    if (pop_xf_on(&g_popc) || !present_rect_empty(&g_pop_dirty)) {
        pop_copy(&o, f);                       /* MODERN-47: through the popup layer */
    } else if (crt_active()) {                 /* extension CRT: the filter over the written part */
        int pr = 0;
        if (rg != NULL && psame && rg->rows && present_rect_empty(&g_hold) && memcmp(&rg->box, &o, sizeof o) == 0) {
            pr = post_show_region(rg, &o);
            if (g_post_big) {
                g_post_skip = pr < 0 ? (int)POST_SKIP_SHOWS : 0;
            }
        }
        g_post_big = 0;
        if (pr > 0) {
            /* PERF-68 (main2): a scale site's show while the picture was the clean image's filtered: the reach of the
             * pixels it changed filtered (the rest is so already) */
            if (g_post_rg.rows) {
                hrg = &g_post_rg;
            }
            g_psame = 1;
        } else {
            post_show(out, &o);                /* extension CRT6: new tables, the whole client; FILTER-65 */
            /* PERF-68 (main2): the picture was the clean image's filtered and the clean image changed only inside
             * out since (every other writer loses g_psame: target()): out's reach filtered again keeps it so (new
             * tables: the whole client filtered); not over a map layer's own lattice, a pass or a hold */
            g_psame = psame && present_rect_empty(&g_hold) && !g_show_pass && !sm_map_on();
        }
        if (ptrace_on && g_layout_ready) {
            ptrace_front(&g_scaler.L, &o);
        }
    } else if (g_show_pass) {
        front_copy(&o);                        /* MODERN-25: a pass's end (or its response): its pixels whole */
    } else if (rg != NULL && same && present_rect_empty(&g_hold) && memcmp(&rg->box, &o, sizeof o) == 0) {
        /* PERF-68: a scale site's show: the picture held the drawing whole before its scale, which wrote inside o and
         * nothing else has: the pixels it changed (or o whole when it kept none) make the picture the drawing's again,
         * as front_copy_free(&o) would */
        if (rg->rows) {
            front_copy_region(rg);
            hrg = rg;
        } else {
            front_copy(&o);
        }
        g_same = 1;
    } else {
        front_copy_free(&o);                   /* MODERN-25: not the pixels a pass is drawing */
    }
    g_reason = reason;
    g_host_rg = hrg;                           /* PERF-68: present_show_region, for this host_show alone */
    host_show(o.l, o.t, o.r, o.b, f->px, f->w, f->h);
    g_host_rg = NULL;
    g_reason = PRESENT_SHOW_NONE;
    if (pspeed_on) {
        PresentRect c = o;                     /* PERF-68: the speed log's damage (the P line's dmg=) */
        present_rect_clip(&c, g_cw, g_ch);
        if (!present_rect_empty(&c)) {
            /* (the pixels changed where the show knew them, else its rectangle) */
            pspeed_damaged(hrg != NULL ? (uint64_t)present_region_area(hrg)
                                       : (uint64_t)(c.r - c.l) * (uint64_t)(c.b - c.t));
        }
    }
    if (!g_show_quiet) {
        shown_gen(reason);                     /* MODERN-23: the speed log's frames */
    }
    if (ptrace_on && g_layout_ready) {
        ptrace_show(&g_scaler.L, &o, tr_src(reason), present_modern_active() && !pmst_shown(), g_core_gen);
    }
}

/* ---- MODERN-47: the popup layer's entry points ---- */
/* a transform asked for and not shown yet while nothing else shows (an option, a tick without a show): shown now */
static void pop_flush(void)
{
    PopT t;
    PresentRect e;
    int quiet = g_show_quiet;
    int l;
    if ((!pop_opt() && !pop_xf_on(&g_popc) && present_rect_empty(&g_pop_dirty)) || g_view == NULL ||
        !g_layout_ready || g_geometry_wait || lhold_on() || !pop_settled()) {
        return;
    }
    for (l = 0; l < POP_LAYERS; l++) {          /* (MODERN-56: each layer's) */
        g_shl = l;
        if (!present_rect_empty(&g_pop_pend) && sh_xf()->n > 1 && pop_sharp_now()) {
            PresentRect m;
            ppop_fwd_rect(sh_xf(), &g_pop_pend, &m);   /* MODERN-48: the popups' changes put off, composed now */
            present_rect_union(&g_pop_dirty, &m);
            memset(&g_pop_pend, 0, sizeof g_pop_pend);
        }
    }
    g_shl = POP_L_POPUPS;
    pop_target(&t);
    if ((!pop_differ(&t, &g_popc) || pop_map(&t) < 0) && present_rect_empty(&g_pop_dirty)) {
        return;                                /* (or waiting for the zoom layer) */
    }
    memset(&e, 0, sizeof e);
    g_show_quiet = 1;                          /* (not a frame of the speed log) */
    show(PRESENT_SHOW_TICK, &e, shown());
    g_show_quiet = quiet;
}

int present_set_popup_scale(int n)
{
    n = n < 1 ? 1 : (n > PPOP_SCALE_MAX ? PPOP_SCALE_MAX : n);
    if (n == g_pop_n) {
        return n;
    }
    mpass_sync();                              /* MODERN-26 */
    g_pop_n = n;
    g_pop_mnow = 1;                            /* (pop_map: the picture is the same, only the transform changes) */
    if (g_view != NULL) {
        pop_read_now();
        if (g_layout_ready && g_lay_popn != pop_page_n()) {
            show_all();                        /* a page's factor: its new layout */
            cursor_issue();
        } else {
            pop_flush();                       /* else the layer only (a pass in progress: at its end or a tick) */
        }
    }
    return n;
}

int present_popup_scale(void)
{
    return g_pop_n;
}

/* MODERN-56 */
int present_set_tool_scale(int n)
{
    n = n < 1 ? 1 : (n > PPOP_SCALE_MAX ? PPOP_SCALE_MAX : n);
    if (n == g_tool_n) {
        return n;
    }
    mpass_sync();                              /* MODERN-26 */
    g_tool_n = n;
    g_pop_mnow = 1;
    if (g_view != NULL) {
        pop_read_now();
        pop_flush();                           /* the layer only (a pass in progress: at its end or a tick) */
    }
    return n;
}

int present_tool_scale(void)
{
    return g_tool_n;
}

/* DISPLAY-69 (N) */
int present_set_menu_scale(int n)
{
    n = n < 1 ? 1 : (n > PPOP_SCALE_MAX ? PPOP_SCALE_MAX : n);
    if (n == g_mbar_n) {
        return n;
    }
    mpass_sync();                              /* MODERN-26 */
    g_mbar_n = n;
    g_pop_mnow = 1;
    return n;
}

int present_menu_scale(void)
{
    return g_mbar_n;
}

int present_pop_point(int32_t hx, int32_t hy, int32_t *sx, int32_t *sy, int always)
{
    int i;
    int l;
    if (!pop_xf_on(&g_popc) || g_pop_raw > 0) {
        return 0;
    }
    if (always) {
        /* (MODERN-56: the layer the press latched: 1 the popups, 2 the World Map, 3 the Status window) */
        l = always >= 2 && always <= POP_LAYERS ? always - 1 : POP_L_POPUPS;   /* (DISPLAY-69 (N): 4 the bar, 5 its popups) */
        if (l == POP_L_BAR || l == POP_L_DROP) {
            /* DISPLAY-69 (N): a press on the bar drags into its popups (the menu loop tracks both): the one of the two
             * that holds the point, else the latched one's mapping */
            if (ppop_inv(pop_lxf(&g_popc, POP_L_DROP), hx, hy, sx, sy, 0)) {
                return 1 + POP_L_DROP;
            }
            if (ppop_inv(pop_lxf(&g_popc, POP_L_BAR), hx, hy, sx, sy, 0)) {
                return 1 + POP_L_BAR;
            }
        }
        return ppop_inv(pop_lxf(&g_popc, l), hx, hy, sx, sy, 1) ? 1 + l : 0;
    }
    for (i = 0; i < g_popc.nex; i++) {
        const PresentRect *x = &g_popc.ex[i];
        if (hx >= x->l && hx < x->r && hy >= x->t && hy < x->b) {
            return 0;                          /* a drop-down shown 1:1 above the popups */
        }
    }
    for (l = POP_LAYERS - 1; l >= 0; l--) {    /* from the top: the popups, the Status window, the World Map */
        if (ppop_inv(pop_lxf(&g_popc, l), hx, hy, sx, sy, 0)) {
            return 1 + l;
        }
    }
    return 0;
}

int present_pop_tracking(void)
{
    return pop_xf_on(&g_popc) && g_pop_track;
}

void present_pop_raw(int on)
{
    g_pop_raw += on ? 1 : (g_pop_raw > 0 ? -1 : 0);
}

int present_pop_view_rect(PresentRect *v)
{
    if (v == NULL) {
        return 0;
    }
    if (g_popc.xf.n > 1 && ppop_view_rect(&g_popc.xf, v)) {
        return 1;
    }
    return (g_popc.tx[1].n > 1 && ppop_view_rect(&g_popc.tx[1], v)) ||   /* MODERN-56: a tool window's body */
           (g_popc.tx[0].n > 1 && ppop_view_rect(&g_popc.tx[0], v));
}
/* ---- MODERN-47 (end) ---- */

static uint64_t g_mod_now;                     /* MODERN-03b: the tick's time (the animation's clock) */
static int mdefer(void);                       /* MODERN-18 */

/* the map layer over the scaled frame f (extension M, draft D 5.3, A-2): first the base frame given
 * back where the layer's clip shrank or the layer went, then the layer's damage and the layer
 * again where the scaler just wrote; *out grows by the client pixels written */
/* MODERN-18: the style overlays (MODERN-19) again where the map layer just drew over the composite: its clip within
 * r.  Elsewhere they were painted after their compose; pmsk paints with alpha, and twice over the same composite would
 * show them stronger (a deferred pass's union of jobs, r, holds pixels no job composed again) */
static void pmsk_over_layer(const PresentFrame *f, const PresentRect *r)
{
#if CIV_OBSERVER
    int i;
    if (!pmap_active()) {
        return;
    }
    for (i = 0; i < pmap_g.nrects; i++) {
        PresentRect q = pmap_g.rects[i];
        q.l = q.l > r->l ? q.l : r->l;
        q.t = q.t > r->t ? q.t : r->t;
        q.r = q.r < r->r ? q.r : r->r;
        q.b = q.b < r->b ? q.b : r->b;
        if (!present_rect_empty(&q)) {
            PresentRect q0 = q;
            PresentRect nd = {0, 0, 0, 0};
            int k = ptrace_on && pmsk_need(f, target(), g_cw, g_ch, &g_scaler.L, &q, &nd);
            pmsk_compose(f, target(), g_cw, g_ch, &g_scaler.L, &q);
            if (ptrace_on && (k || q.l < q0.l || q.t < q0.t || q.r > q0.r || q.b > q0.b)) {
                /* MODERN-44 (the present trace): a style overlay over the layer painted beyond the pixels the layer
                 * put again (its signature changed: its whole rectangle), the rectangle given, written, needed */
                ptrace_note("lmsk-q", q0.l, q0.t, q0.r, q0.b);
                ptrace_note("lmsk-w", q.l, q.t, q.r, q.b);
                if (k) {
                    ptrace_note("lmsk-n", nd.l, nd.t, nd.r, nd.b);
                }
            }
        }
    }
#else
    (void)f;
    (void)r;
#endif
}

/* the overlays over a Modern compose of r: the active unit's ring (MODERN-18, D4) and the style overlays (MODERN-19) */
static int layer_shown(void);
static int native_zoom(PNativeZoom *z);        /* unit ZF */

/* MODERN-27: a less b, at most four rectangles into out: their number */
static int rect_less(const PresentRect *a, const PresentRect *b, PresentRect out[4])
{
    PresentRect m = *a;
    int n = 0;
    if (present_rect_empty(a)) {
        return 0;
    }
    if (b->r <= a->l || b->l >= a->r || b->b <= a->t || b->t >= a->b || present_rect_empty(b)) {
        out[0] = *a;
        return 1;
    }
    if (b->t > m.t) {                          /* above b */
        out[n] = m;
        out[n].b = b->t;
        n++;
        m.t = b->t;
    }
    if (b->b < m.b) {                          /* below it */
        out[n] = m;
        out[n].t = b->b;
        n++;
        m.b = b->b;
    }
    if (b->l > m.l) {                          /* beside it */
        out[n] = m;
        out[n].r = b->l;
        n++;
    }
    if (b->r < m.r) {
        out[n] = m;
        out[n].l = b->r;
        n++;
    }
    return n;
}

static void overlays_on(const PresentFrame *f, PresentRect *r)
{
    pmod_ring_compose(target(), g_cw, g_ch, &g_scaler.L, r);
    pmsk_compose(f, target(), g_cw, g_ch, &g_scaler.L, r);
}

/* MODERN-28: overlays() is called after a compose of the pass (mpass_run, mpass_absorb): its later jobs are composed
 * from the frame, each with its overlays after it */
static int g_ov_pass;
/* MODERN-28: frame pixels a changed style overlay has the pass compose again: for the pass that begins next
 * (mpass_begin, g_mforce), and those given to the pass that runs (g_mforced: again after its restart) */
static PresentRect g_mforce;
static PresentRect g_mforced;

/* MODERN-28: *u the box of need's client pixels that neither r (composed now) nor a later damage job of the pass covers
 * (the animation steps' jobs not counted); empty when the pass covers all of them */
static void need_left(const PresentRect *need, const PresentRect *r, PresentRect *u)
{
    static PresentRect cov[MPASS_MAX + 1];
    int32_t n = 0;
    int k;
    cov[n++] = *r;
    for (k = g_mjob_i; k < g_mjobs && n < MPASS_MAX + 1; k++) {
        if (g_mjob_due[k] == 0u) {
            present_host_rect(&g_scaler.L, &g_mjob[k], &cov[n]);
            n++;
        }
    }
    (void)present_rect_uncovered(need, cov, n, u);
}

/* MODERN-28: the frame rectangle under client rectangle c (empty: none, or no layout) */
static PresentRect frame_under(const PresentFrame *f, const PresentRect *c)
{
    const struct PresentLayout *L = &g_scaler.L;
    PresentRect fr;
    memset(&fr, 0, sizeof fr);
    if (L->sw > 0 && L->sh > 0 && !present_rect_empty(c)) {
        fr.l = (int32_t)(((int64_t)(c->l - L->ox) * L->w) / L->sw);
        fr.t = (int32_t)(((int64_t)(c->t - L->oy) * L->h) / L->sh);
        fr.r = (int32_t)(((int64_t)(c->r - L->ox) * L->w + L->sw - 1) / L->sw);
        fr.b = (int32_t)(((int64_t)(c->b - L->oy) * L->h + L->sh - 1) / L->sh);
        present_rect_clip(&fr, f->w, f->h);
    }
    return fr;
}

/* MODERN-28: frame rectangle fr as damage jobs of MPASS_BAND rows at the pass's place `at` (within the press's
 * response when `at` lies in it: shown with it, never half painted); 0 when they do not fit */
static int mjobs_insert(int at, const PresentRect *fr)
{
    int nb;
    int k;
    if (present_rect_empty(fr)) {
        return 1;
    }
    nb = (int)((fr->b - fr->t + MPASS_BAND - 1) / MPASS_BAND);
    if (at < 0 || at > g_mjobs || g_mjobs + nb > MPASS_MAX) {
        return 0;
    }
    memmove(&g_mjob[at + nb], &g_mjob[at], (size_t)(g_mjobs - at) * sizeof g_mjob[0]);
    memmove(&g_mjob_due[at + nb], &g_mjob_due[at], (size_t)(g_mjobs - at) * sizeof g_mjob_due[0]);
    for (k = 0; k < nb; k++) {
        PresentRect b = *fr;
        b.t = fr->t + k * MPASS_BAND;
        b.b = b.t + MPASS_BAND < fr->b ? b.t + MPASS_BAND : fr->b;
        g_mjob[at + k] = b;
        g_mjob_due[at + k] = 0u;
    }
    g_mjobs += nb;
    if (g_mresp_n > 0 && at <= g_mresp_n) {
        g_mresp_n += nb;
    }
    present_rect_union(&g_mforced, fr);
    return 1;
}

/* MODERN-28: client rectangle left composed again by the pass, not now: jobs of the pass that runs (its next ones),
 * else of the pass that begins next (the damage pending); 0 when there is neither or no room */
static int mforce(const PresentFrame *f, const PresentRect *left)
{
    PresentRect fr = frame_under(f, left);
    if (present_rect_empty(&fr)) {
        return 0;
    }
    if (g_mjobs > 0) {
        return mjobs_insert(g_mjob_i, &fr);
    }
    if (g_mpend_any) {
        present_rect_union(&g_mforce, &fr);
        present_rect_union(&g_mpend, &fr);
        return 1;
    }
    return 0;
}

static void overlays(const PresentFrame *f, PresentRect *r)
{
    uint64_t po = pspeed_on ? host_now_us() : 0u;   /* MODERN-23: the speed log */
    uint64_t tq0 = ptrace_on ? host_now_us() : 0u, tq1 = 0u, tq2 = 0u;   /* MODERN-28: the present trace */
    PresentRect need;
    PresentRect left;
    PresentRect o2;
    PresentRect r0 = *r;
    int inpass = g_ov_pass;                     /* (target() below may end a compose of the pass, its overlays first) */
    int two = 0;
    int nd;
    int clip = 0;
    int later = 0;
    memset(&need, 0, sizeof need);
    nd = present_modern_active() && !layer_shown() && pmsk_need(f, target(), g_cw, g_ch, &g_scaler.L, r, &need);
    tq1 = ptrace_on ? host_now_us() : 0u;
    left = need;
    /* MODERN-28: with a pass running or due, a changed style overlay's pixels are composed again by the pass: those it
     * composes later as they are, the others as its next jobs (opening a city screen composed its whole rectangle
     * again here, 2.6 million pixels at 1920 x 1440 in 121 ms, then its pass's bands composed it once more; after a
     * city's founding the same in a tick of 73 to 103 ms); the overlay paints where r was composed and, as an
     * unchanged one, after each of those jobs.  Without a pass, or without room in it, as before */
    if (nd && (inpass || (mdefer() && host_clock() && (g_mjobs > 0 || g_mpend_any)))) {
        need_left(&need, r, &left);
        clip = 1;
        later = !present_rect_empty(&left) && mforce(f, &left);
    }
    if (nd && !later && !present_rect_empty(&left)) {
        /* MODERN-27: a style overlay whose signature changed paints its whole rectangle, with alpha, over what the
         * view holds there; beyond r that is the composite with the overlay painted before (the whole memo was
         * forgotten at a menu's change and a pass composed every pixel again; now only what the change alters): the
         * frame's pixels under it composed again first (their memo: as before), so the overlay shows once */
        PresentRect fr = frame_under(f, &left);
        if (!present_rect_empty(&fr)) {
            present_scale(&g_scaler, f->px, target(), &fr, &o2);
            pmod_compose(f, target(), g_cw, g_ch, &g_scaler.L, &o2);
            two = !present_rect_empty(&o2);
        }
    }
    tq2 = ptrace_on ? host_now_us() : 0u;
    if (clip && !later && !present_rect_empty(&left) && !two) {
        clip = 0;                               /* (nothing of the frame there: the whole overlay painted, as before) */
    }
    pmsk_clip_changed(clip);
    if (two) {
        /* MODERN-27: the overlays over the pixels composed again first (the changed one's whole lies there), then over
         * the rest of r; over the box of the two they were painted again where neither was composed (a dragged
         * window's rule, darker each time) */
        PresentRect part[4];
        PresentRect all;
        int np = rect_less(r, &o2, part);
        int k;
        overlays_on(f, &o2);
        all = o2;
        for (k = 0; k < np; k++) {
            overlays_on(f, &part[k]);
            present_rect_union(&all, &part[k]);
        }
        present_rect_union(r, &all);
    } else {
        overlays_on(f, r);
    }
    pmsk_clip_changed(0);
    if (ptrace_on && (nd || host_now_us() - tq0 >= 1000u)) {
        /* MODERN-28 (the present trace): an overlay's call that took 1 ms or more, or found a changed overlay: the
         * probe's, the compose's again and the paint's microseconds and how (1 composed again here, 2 the pass's
         * own, 4 given to the pass), r, the changed overlays' box, the part the pass did not compose later */
        uint64_t tq3 = host_now_us();
        ptrace_note("ov-t", (int32_t)(tq1 - tq0), (int32_t)(tq2 - tq1), (int32_t)(tq3 - tq2),
                    two + 2 * clip + 4 * later);
        ptrace_note("ov-r", r0.l, r0.t, r0.r, r0.b);
        if (nd) {
            ptrace_note("ov-need", need.l, need.t, need.r, need.b);
            ptrace_note("ov-left", left.l, left.t, left.r, left.b);
        }
    }
    pspeed_add(PSP_OVERLAY, po);
}

/* MODERN-26 (ticks of 33 ms or less): the animated terrain's step waits for the next tick when this tick's layer has
 * composed this long already (the step is 20 to 25 ms at 2560 x 1600; it stays due) */
#define LAYER_STEP_SPLIT_US 10000u

/* MODERN-44 (F4): layer_ex's animated assets' steps (due) kept apart from out when their bounding rectangle with it
 * would be mostly neither (a unit's blink under the map layer and a part of the World Map: the layer put again over
 * 0..1376 x 0..608, about 20 ms, and the show 0..1480 x 0..873): each overlaid by itself, the steps' rectangle left
 * in g_lx_due for the caller (damage_parts shows it by itself).  Only while g_lx_split (damage_parts); elsewhere out
 * holds them as before */
static int g_lx_split;
static PresentRect g_lx_due;
static void verify_skip(const PresentFrame *f, const PresentRect *skip, int over);   /* MODERN-45 */
static void verify_skip_client(const PresentFrame *f, const PresentRect *hs);         /* MODERN-45 */
/* MODERN-45: every rectangle of the map layer (pmap_layer_covers: its next overlay paints each whole), not only its
 * largest (pmap_layer_cover), as frame rectangles (covers_frame); the frame pixels left out under them, a few
 * rectangles each inside one of the layer's (their box would hold pixels outside the layer: the left panel between
 * the windowed layer's top rectangle and its largest) */
#define COVERS_MAX 16                          /* the layer's rectangles taken (more: its largest ones) */
#define SKIP_MAX 16                            /* the rectangles of frame pixels left out, at most */
#define CUT_MAX 32                             /* the parts of a rectangle less the layer's, at most */
typedef struct SkipList {
    int n;
    PresentRect r[SKIP_MAX];                   /* each inside one of the layer's frame rectangles */
} SkipList;
static int covers_frame(const PresentFrame *f, PresentRect *fcs, int prev);
/* MODERN-45 (item 1): a deferred pass's frame pixels left out under the map layer (mjob_less_cover), for its end's
 * layer_ex: composed there as before when the layer no longer holds them, else checked in the verify mode (as dsk) */
static SkipList g_lx_skip;

/* MODERN-45: part in, inside the layer's frame rectangle fc, into s: joined with a rectangle of s inside fc (their
 * box stays inside it), else a rectangle of its own; 0 when there is no room (nothing added) */
static int skip_add(SkipList *s, const PresentRect *in, const PresentRect *fc)
{
    int i;
    for (i = 0; i < s->n; i++) {
        const PresentRect *e = &s->r[i];
        if (e->l >= fc->l && e->t >= fc->t && e->r <= fc->r && e->b <= fc->b) {
            present_rect_union(&s->r[i], in);
            return 1;
        }
    }
    if (s->n >= SKIP_MAX) {
        return 0;
    }
    s->r[s->n++] = *in;
    return 1;
}

/* MODERN-45: frame rectangle r less the layer's frame rectangles fcs (m of them): the parts to compose into keep
 * (their count, at most CUT_MAX), the parts left out into s, the box of their client rectangles into *hu (when not
 * NULL), each noted in the present trace as note (when not NULL).  A part without room (keep's or s's) is kept whole,
 * composed as before */
static int cover_cut(const PresentRect *r, const PresentRect *fcs, int m, PresentRect *keep, SkipList *s,
                     PresentRect *hu, const char *note)
{
    PresentRect a[CUT_MAX];
    int na = 1;
    int i;
    a[0] = *r;
    for (i = 0; i < m; i++) {
        PresentRect b[CUT_MAX];
        int nb = 0;
        int j;
        for (j = 0; j < na; j++) {
            PresentRect in = a[j];
            PresentRect part[4];
            int np;
            in.l = in.l > fcs[i].l ? in.l : fcs[i].l;
            in.t = in.t > fcs[i].t ? in.t : fcs[i].t;
            in.r = in.r < fcs[i].r ? in.r : fcs[i].r;
            in.b = in.b < fcs[i].b ? in.b : fcs[i].b;
            if (present_rect_empty(&in) || nb + 4 + (na - j - 1) > CUT_MAX || !skip_add(s, &in, &fcs[i])) {
                b[nb++] = a[j];
                continue;
            }
            if (hu != NULL) {
                PresentRect h;
                present_host_rect(&g_scaler.L, &in, &h);
                present_rect_union(hu, &h);
            }
            if (ptrace_on && note != NULL) {
                ptrace_note(note, in.l, in.t, in.r, in.b);   /* the present trace */
            }
            np = rect_less(&a[j], &fcs[i], part);
            memcpy(&b[nb], part, (size_t)np * sizeof part[0]);
            nb += np;
        }
        memcpy(a, b, (size_t)nb * sizeof b[0]);
        na = nb;
    }
    memcpy(keep, a, (size_t)na * sizeof a[0]);
    return na;
}

#if CIV_OBSERVER
/* MODERN-45: 1 when one of the layer's rectangles (pmap_layer_covers, now) holds client rectangle hs, else 0 */
static int covers_hold(const PresentRect *hs)
{
    PresentRect c[COVERS_MAX];
    int n = pmap_layer_covers(g_cw, g_ch, c, COVERS_MAX);
    int i;
    for (i = 0; i < n; i++) {
        if (hs->l >= c[i].l && hs->t >= c[i].t && hs->r <= c[i].r && hs->b <= c[i].b) {
            return 1;
        }
    }
    return 0;
}
#endif

/* MODERN-41 (docs/modern-performance.md 20): Modern's compose of out and its overlays, but not under the map layer's
 * largest rectangle (pmap_layer_cover: the layer's put paints every pixel there after this, so the composite there was
 * never seen: about two thirds of the client at 1:1 on 2560 x 1528, each unit's move composed again on the windowless
 * canvas, 2.5 to 10 s on a busy machine).  MODERN-45: under every rectangle of the layer (pmap_layer_covers), not
 * only its largest: a window over the map splits the layer's clip into several, and the others were composed at each
 * damage over them (a windowless city window's opening: the canvas damage over the whole map piece, the parts of the
 * layer around the window, 2.2 million pixels drawn without the memo, about 140 ms).  *sk: the client rectangles
 * left out, each inside one of the layer's (cover_cut; none: sk->n 0); out as given */
static void compose_open(const PresentFrame *f, PresentRect *out, SkipList *sk)
{
    sk->n = 0;
#if CIV_OBSERVER
    {
        PresentRect cv[COVERS_MAX];
        int m = pmap_layer_covers(g_cw, g_ch, cv, COVERS_MAX);
        if (m > 0) {
            PresentRect part[CUT_MAX];
            int n = cover_cut(out, cv, m, part, sk, NULL, NULL);
            if (sk->n > 0) {
                PresentRect all = *out;
                int k;
                for (k = 0; k < n; k++) {
                    pmod_compose(f, target(), g_cw, g_ch, &g_scaler.L, &part[k]);
                    overlays(f, &part[k]);
                    present_rect_union(&all, &part[k]);
                }
                *out = all;
                return;
            }
        }
    }
#endif
    pmod_compose(f, target(), g_cw, g_ch, &g_scaler.L, out);
    overlays(f, out);
}

static int lx_apart(const PresentRect *a, const PresentRect *b)
{
    PresentRect u = *a;
    int64_t aa = (int64_t)(a->r - a->l) * (int64_t)(a->b - a->t);
    int64_t ab = (int64_t)(b->r - b->l) * (int64_t)(b->b - b->t);
    if (present_rect_empty(a) || present_rect_empty(b) ||
        !(b->r <= a->l || b->l >= a->r || b->b <= a->t || b->t >= a->b)) {
        return 0;                              /* (one empty, or they overlap: together) */
    }
    present_rect_union(&u, b);
    return (int64_t)(u.r - u.l) * (int64_t)(u.b - u.t) > 2 * (aa + ab);
}

static void layer_ex(const PresentFrame *f, PresentRect *out, int compose_out)
{
    SkipList sk;                              /* MODERN-41: left out under the map layer (compose_open); MODERN-45:
                                                 client rectangles, each inside one of the layer's */
    PresentRect lr;
    PresentRect rest;                         /* MODERN-18: the restored rectangle (composed when out was) */
    PresentRect dsep;                         /* MODERN-44: the steps kept apart (g_lx_split) */
    SkipList dsk;                             /* MODERN-45: the steps' frame pixels left out under the map layer */
    uint64_t t_lay = host_clock() ? host_now_us() : 0u;   /* MODERN-26 */
    memset(&rest, 0, sizeof rest);
    dsk = g_lx_skip;                          /* MODERN-45: a pass's (its end) */
    memset(&g_lx_skip, 0, sizeof g_lx_skip);
    sk.n = 0;
    memset(&dsep, 0, sizeof dsep);
    memset(&g_lx_due, 0, sizeof g_lx_due);
    if (g_view == NULL || !g_layout_ready) {
        return;
    }
    if (present_modern_active() || layer_shown() || dsk.n > 0) {
        g_lx_wrote = 1;                        /* PERF-68: Modern's composes, the map layer's put, a pass's steps */
        g_lx_over = 1;                         /* (step 2: not the frame's pixels) */
    }
    if (pmap_restore(&lr)) {
        PresentRect o2;
        present_rect_clip(&lr, f->w, f->h);
        if (!present_rect_empty(&lr)) {
            g_lx_wrote = 1;                    /* PERF-68: the layer's base area scaled again */
            present_scale(&g_scaler, f->px, target(), &lr, &o2);
            present_rect_union(out, &o2);
            present_rect_union(&rest, &o2);
        }
    }
    if (present_modern_active() && !pmst_shown()) {   /* MODERN-16: not under the startup screens */
        /* MODERN-03 (pmod.h): the pack's art over the damage (into target(): CRT filters it); MODERN-06: then each
         * rectangle of animated assets due gets its classic pixels again and is composed by itself (two animated
         * cities far apart are two small composes, not the box around both), the steps paced by their cost */
        PresentRect fr[PMOD_DUE_MAX];
        PresentRect due;
        PresentRect fcs[COVERS_MAX];          /* MODERN-45: the layer's frame rectangles (covers_frame) */
        int nfc;
        int n;
        int k;
        if (compose_out) {
            compose_open(f, out, &sk);
        } else {
            pmod_compose(f, target(), g_cw, g_ch, &g_scaler.L, &rest);   /* MODERN-18: out was composed by a pass */
            overlays(f, &rest);
            present_rect_union(out, &rest);
        }
        /* MODERN-18 (play): under the deferred frames the steps are a pass's jobs (mdue_add) */
        n = mdefer() ? 0 : pmod_take_due_n(&g_scaler.L, f, g_mod_now, fr, PMOD_DUE_MAX);
        memset(&due, 0, sizeof due);
        /* MODERN-45 (item 2): each step's frame rectangle less the map layer's rectangles (covers_frame, while they
         * are the last core frame's, as cover_less leaves the largest out of a core frame's damage): the layer's put
         * paints every pixel there, so the classic picture scaled, composed and overlaid there was only put over
         * again.  Back at a layer's zoom after zoom 0, the animated assets noted at zoom 0 (anim_note) were composed
         * under the layer at each of their steps and so noted again: about 25 ms a step at 2560 x 1508, and after a
         * map click their 21 rectangles over the new map (0.7 to 1.2 million pixels drawn, 171 to 275 ms; the user's
         * ticks of 131 to 266 ms after a click).  Left out, those pixels are no longer noted (the layer animates its
         * own).  The layer moved by its overlay below: composed then as before; the verify mode: stale 8 */
        nfc = n > 0 ? covers_frame(f, fcs, 1) : 0;
        for (k = 0; k < n; k++) {
            PresentRect part[CUT_MAX];
            int np = 1;
            int j;
            part[0] = fr[k];
            if (nfc > 0) {
                np = cover_cut(&fr[k], fcs, nfc, part, &dsk, NULL, NULL);
            }
            for (j = 0; j < np; j++) {
                PresentRect o2;
                present_scale(&g_scaler, f->px, target(), &part[j], &o2);
                pmod_due_step(k >= pmod_due_from());   /* MODERN-18: an asset step's: the terrain steps' pixels kept */
                pmod_compose(f, target(), g_cw, g_ch, &g_scaler.L, &o2);
                pmod_due_step(0);
                overlays(f, &o2);
                present_rect_union(&due, &o2);
            }
        }
        for (k = 0; ptrace_on && k < dsk.n; k++) {
            ptrace_note("lx-dsk", dsk.r[k].l, dsk.r[k].t, dsk.r[k].r, dsk.r[k].b);   /* MODERN-45: the trace */
        }
        if (n > 0) {
            pmod_due_paced();
            if (g_lx_split && lx_apart(out, &due)) {
                dsep = due;                    /* MODERN-44: overlaid by itself below */
            } else {
                present_rect_union(out, &due);
            }
        }
    }
    if (!present_rect_empty(&dsep)) {
        /* MODERN-44 (F4): the steps first, so the layer's own damage (a blink's square) joins them; the layer, the
         * ring and the overlays over the layer there as over out below (pmap_overlay: the layer put again where the
         * steps wrote, its damage) */
        uint64_t po = pspeed_on ? host_now_us() : 0u;
        pmap_overlay(target(), g_cw, g_ch, &dsep);
        if (present_modern_active() && !pmst_shown()) {
            pmod_ring_compose(target(), g_cw, g_ch, &g_scaler.L, &dsep);
            pmsk_over_layer(f, &dsep);
        }
        pspeed_add(PSP_OVERLAY, po);
        g_lx_due = dsep;
        if (ptrace_on) {
            ptrace_note("lx-due", dsep.l, dsep.t, dsep.r, dsep.b);
        }
    }
    {
        uint64_t po = pspeed_on ? host_now_us() : 0u;   /* MODERN-23: the speed log */
        uint64_t lx0 = ptrace_on ? host_now_us() : 0u;  /* MODERN-44: the present trace's (lx-t) */
        uint64_t lx1;
        PresentRect lxi = *out;
        static PNativeZoom nz;
        pmap_overlay(target(), g_cw, g_ch, out);
        if (native_zoom(&nz)) {
            pnative_zoom_draw(&nz, f, &g_scaler.L, target(), out);   /* unit ZF */
        }
        lx1 = ptrace_on ? host_now_us() : 0u;
#if CIV_OBSERVER
        {
            /* MODERN-41: the overlay did not paint all of what compose_open left out (the layer went or moved at this
             * overlay): composed now, the layer's pixels put back over it.  MODERN-45: each rectangle left out, no
             * longer inside one of the layer's (covers_hold); else checked in the verify mode (stale 17) */
            int si;
            for (si = 0; si < sk.n; si++) {
                if (!covers_hold(&sk.r[si])) {
                    PresentRect o2 = sk.r[si];
                    pmod_compose(f, target(), g_cw, g_ch, &g_scaler.L, &o2);
                    overlays(f, &o2);
                    pmap_overlay(target(), g_cw, g_ch, &o2);
                    present_rect_union(out, &o2);
                    if (ptrace_on) {
                        ptrace_note("lx-sk-m", o2.l, o2.t, o2.r, o2.b);
                    }
                } else if (present_verify_on) {
                    verify_skip_client(f, &sk.r[si]);
                }
            }
        }
        if (dsk.n > 0) {
            /* MODERN-45: the steps' frame pixels left out (above) or a pass's (g_lx_skip), each rectangle: no longer
             * inside one of the layer's rectangles after this overlay (the layer moved): scaled, composed and
             * overlaid now as before, the layer over them (damage_parts' rule) */
            int si;
            for (si = 0; si < dsk.n; si++) {
                PresentRect hs;
                present_host_rect(&g_scaler.L, &dsk.r[si], &hs);
                if (!covers_hold(&hs)) {
                    PresentRect o2;
                    present_scale(&g_scaler, f->px, target(), &dsk.r[si], &o2);
                    pmod_compose(f, target(), g_cw, g_ch, &g_scaler.L, &o2);
                    overlays(f, &o2);
                    pmap_overlay(target(), g_cw, g_ch, &o2);
                    present_rect_union(out, &o2);
                    if (ptrace_on) {
                        ptrace_note("lx-dsk-m", o2.l, o2.t, o2.r, o2.b);
                    }
                } else if (present_verify_on) {
                    /* the verify mode: the layer put over it as over the classic picture there; the active unit's
                     * ring and the overlays over the layer come after this check in both (below), so verify_skip
                     * leaves them out (with them it found the ring's pixels: X stale 8, 58 to 140 px) */
                    verify_skip(f, &dsk.r[si], 0);
                }
            }
        }
#endif
        if (present_modern_active() && !pmst_shown()) {
            pmod_ring_compose(target(), g_cw, g_ch, &g_scaler.L, out);   /* MODERN-18 (D4): the active unit's ring */
            pmsk_over_layer(f, out);                                  /* MODERN-19: the overlays over the map layer */
        }
        pspeed_add(PSP_OVERLAY, po);
        if (ptrace_on && host_now_us() - lx0 >= 1000u) {
            /* MODERN-44 (the present trace): a layer's overlay of 1 ms or more: the layer's put (pmap_overlay) and
             * what follows (the fallback, the ring, the overlays over the layer) in microseconds, the rectangle
             * given and the one it grew to */
            ptrace_note("lx-t", (int32_t)(lx1 - lx0), (int32_t)(host_now_us() - lx1), 0, 0);
            ptrace_note("lx-i", lxi.l, lxi.t, lxi.r, lxi.b);
            ptrace_note("lx-o", out->l, out->t, out->r, out->b);
        }
    }
    if (present_modern_active() && !pmst_shown() && compose_out) {   /* MODERN-16 */
        /* MODERN-06: the animated terrain's next step, sampled again by itself (not under the map layer, which
         * animates its own: pmap_overlay); MODERN-18 (play): not at a deferred pass's end, whose tick has composed
         * its last slice (the step at a tick of its own, present_tick_at) */
        PresentRect ta;
        if (!(host_clock() && host_now_us() - t_lay > LAYER_STEP_SPLIT_US) &&   /* MODERN-26: else at the next tick */
            pmod_anim_terrain(target(), g_cw, g_ch, g_mod_now, &ta)) {
            present_rect_union(out, &ta);
            pmod_ring_compose(target(), g_cw, g_ch, &g_scaler.L, &ta);   /* MODERN-18 (D4): over the new step */
        }
    }
    if (present_modern_active() || layer_shown() || sk.n > 0) {
        g_lx_wrote = 1;                        /* PERF-68: (the layer came at this overlay; Modern began in it) */
        g_lx_over = 1;
    }
}

static void layer(const PresentFrame *f, PresentRect *out)
{
    layer_ex(f, out, 1);
}

/* ---- MODERN-18 (begin): the budget and Modern's deferred core frames (profile.h) ---- */
static int host_clock(void)
{
    return g_tick_clock == PRESENT_TICK_HOST;
}

/* ---- MODERN-23 (begin): the player first (profile.h) ---- */
int present_interaction_rule(uint64_t since_us, int pending)
{
    return since_us < PRESENT_INTERACT_US || (pending && since_us < PRESENT_INTERACT_MAX_US);
}

void present_note_input(const HostEvent *e)
{
    if (e != NULL && (e->type == HOST_EV_KEYDOWN || e->type == HOST_EV_KEYUP || e->type == HOST_EV_CHAR ||
                      e->type == HOST_EV_LBUTTONDOWN || e->type == HOST_EV_LBUTTONUP ||
                      e->type == HOST_EV_RBUTTONDOWN || e->type == HOST_EV_RBUTTONUP)) {
        g_input_at = host_now_us();
        if (g_input_at == 0u) {
            g_input_at = 1u;                    /* (0 is none) */
        }
        g_int_gen = g_core_gen;                 /* the response: the frames the core draws from now */
        g_int_wait = 1;
    }
    g_wl_read_us = 0u;                          /* PERF-68: after any input (a pointer's move too) the next tick
                                                   reads the windowless scene */
}

int present_interacting(void)
{
    return g_interact;
}

/* unit ZF: 1 (and *z, unless NULL) while the Amiga or Atari ST play page shows a zoomed map (pnative_zoom.h).  Not with
 * Scale2x / Scale3x, whose rules read the page's own pixels */
static int native_zoom(PNativeZoom *z)
{
#if CIV_OBSERVER
    static PNativeZoom t;
    if (pmap_level() == 0 || g_fmode == PRESENT_SCALENX) {
        return 0;
    }
    z = z != NULL ? z : &t;
    if (g_visible == PRESENT_PROFILE_AMIGA) {
        return pamiga_in_play() && pamiga_play_fine(pamiga_play(), z);
    }
    return g_visible == PRESENT_PROFILE_ATARI_ST && patari_in_play() && patari_map_fine(z);
#else
    (void)z;
    return 0;
#endif
}

/* the map layer over the map (a zoom level other than 0): it is put at a pass's end only, so no slice of it is shown
 * before (the layer would be missing there until then) */
static int layer_shown(void)
{
#if CIV_OBSERVER
    return pmap_active() || native_zoom(NULL);  /* unit ZF: its pixels are not the scaler's either */
#else
    return 0;
#endif
}

/* ---- PERF-68 (begin): a scale site's fine path (g_chg_rg; the statics' note at g_same) ---- */
/* the plain path: the drawing is g_work and nothing but the scaler writes it or the window's picture (no filter, no
 * Modern, no pass or hold, no popup transform, no map layer) */
static int fine_ok(void)
{
    return present_regions_on && g_view != NULL && g_work != NULL && g_layout_ready && g_scaler.valid &&
           g_scaler.L.cw == g_cw && g_scaler.L.ch == g_ch && !post_on() && !present_modern_active() &&
           pop_settled() && !pop_xf_on(&g_popc) && present_rect_empty(&g_pop_dirty) && !layer_shown() &&
           !lhold_on() && !g_show_pass;
}

/* PERF-68 (main2): fine_ok's plain path with the filters on: the drawing is the clean image (g_psame) */
static int fine_post_ok(void)
{
    return present_regions_on && g_view != NULL && g_layout_ready && g_scaler.valid && g_scaler.L.cw == g_cw &&
           g_scaler.L.ch == g_ch && crt_active() && !present_modern_active() && pop_settled() && !pop_xf_on(&g_popc) &&
           present_rect_empty(&g_pop_dirty) && !layer_shown() && !lhold_on() && !g_show_pass &&
           present_rect_empty(&g_hold) && !sm_map_on();
}

/* the frame's damage scaled into the drawing, only the pixels that differ written: 1, *out present_scale's and
 * g_chg_rg the pixels written (box *out); 0: not the plain path, or the window's picture is not the drawing's:
 * nothing done (the caller scales as before).  Inside a scale site (g_site) */
/* step 2: np >= 0: the frame's parts for this damage (g_vp[0 .. np - 1], vframe's: the note at g_fp): only the client
 * pixels that show them are compared and written (present_host_rect of each part: every client pixel a pixel of the
 * part reaches, as the scaler's own rule for a damage); -1: every pixel of the rectangle */
static const PresentRegion *parts_region(const PresentRect *dmg, int np)
{
    PresentRect hr[PRESENT_PARTS_MAX];
    PresentRect box;
    int n = 0;
    int i;
    if (np < 0 || np > PRESENT_PARTS_MAX) {
        return NULL;
    }
    present_host_rect(&g_scaler.L, dmg, &box);  /* (present_scale_changed's rectangle) */
    for (i = 0; i < np; i++) {
        PresentRect q = g_vp[i];
        q.l = q.l > dmg->l ? q.l : dmg->l;
        q.t = q.t > dmg->t ? q.t : dmg->t;
        q.r = q.r < dmg->r ? q.r : dmg->r;
        q.b = q.b < dmg->b ? q.b : dmg->b;
        if (!present_rect_empty(&q)) {
            present_host_rect(&g_scaler.L, &q, &hr[n]);
            if (!present_rect_empty(&hr[n])) {
                n++;
            }
        }
    }
    present_region_of_rects(&g_cand_rg, &box, hr, n);
    return &g_cand_rg;                          /* (rows 0, memory short or too many spans: the rectangle whole) */
}

static int scale_fine(const PresentFrame *f, const PresentRect *dmg, PresentRect *out)
{
    uint32_t *t;
    int np = g_vpn;
    g_vpn = -1;                                /* (step 2: the parts are this scale's alone, used or not) */
    if (fine_post_ok() && f->w == g_scaler.L.w && f->h == g_scaler.L.h) {
        /* PERF-68 (main2): the filters on: the clean image compared and written where it differs (no parts: the
         * clean image is not g_drawn's), its show filtering those pixels' reach alone (show: post_show_region) */
        g_post_big = (int64_t)(dmg->r - dmg->l) * (int64_t)(dmg->b - dmg->t) * 8 > (int64_t)f->w * (int64_t)f->h;
        if (g_post_big && g_post_skip > 0) {
            g_post_skip--;                     /* (the last large damage's changes were dense: scaled whole) */
            return 0;
        }
        psame_find();
        if (!g_psame) {
            return 0;
        }
        t = target();
        if (t != g_clean || !g_psame || !fine_post_ok()) {
            return 0;
        }
        (present_scale_changed)(&g_scaler, f->px, t, dmg, NULL, &g_chg_rg, out);
        if (ptrace_on) {
            ptrace_scaled(&g_scaler.L, dmg, g_core_gen, present_modern_active() && !pmst_shown());
        }
        return 1;
    }
    if (!fine_ok() || f->w != g_scaler.L.w || f->h != g_scaler.L.h) {
        return 0;
    }
    same_find();
    if (!g_same) {
        return 0;
    }
    t = target();
    if (t != g_work || !g_same || !fine_ok()) {
        return 0;
    }
    if (g_sh_ok && g_vf_drawn && g_sh_f == f && g_sh_px == f->px && g_sh_w == f->w && g_sh_h == f->h &&
        present_scale_by_source(&g_scaler)) {
        /* PERF-68 (main2): the drawing holds the shadow's picture: the frame compared with it at its own resolution
         * (the parts there, as frame rectangles) */
        const PresentRegion *w = NULL;
        if (np >= 0 && np <= PRESENT_PARTS_MAX) {
            PresentRect box = *dmg;
            present_rect_clip(&box, f->w, f->h);
            present_region_of_rects(&g_cand_src, &box, g_vp, np);
            w = &g_cand_src;
        }
        present_scale_source(&g_scaler, f->px, g_sh, t, dmg, w, &g_chg_rg, out);
        g_sh_site = 1;
    } else {
        (present_scale_changed)(&g_scaler, f->px, t, dmg, parts_region(dmg, np), &g_chg_rg, out);
    }
    if (ptrace_on) {                           /* (tr_scale's note) */
        ptrace_scaled(&g_scaler.L, dmg, g_core_gen, present_modern_active() && !pmst_shown());
    }
    return 1;
}

const PresentRegion *present_show_region(void)
{
    return g_host_rg;
}

/* step 2 */
void present_frame_parts(const PresentRect *box, const PresentRect *parts, int n)
{
    if (box == NULL || n < 0 || n > PRESENT_PARTS_MAX || (n > 0 && parts == NULL)) {
        g_fpn = -1;
        return;
    }
    g_fp_box = *box;
    if (n > 0) {
        memcpy(g_fp, parts, (size_t)n * sizeof g_fp[0]);
    }
    g_fpn = n;
}

/* step 2: a scale site's end (g_drawn's note), after its layer.  f: the frame vframe returned to it; dmg: the damage
 * it scaled into the drawing (NULL: the whole frame).  The drawing holds the frame's picture when the whole frame
 * was scaled now, or when it held the picture before the take and all the take's damage was scaled; into g_work, by
 * the layout in use, and the layer put nothing of its own over it (g_lx_over; the layer's base area scaled again
 * from the same frame keeps it) */
static void drawn_note(const PresentFrame *f, const PresentRect *dmg)
{
    int clean = !g_lx_over;
    int all = dmg == NULL;
    /* PERF-68 (main2): the shadow held this frame's pixels before the take; this site's scale compared it */
    int sh_was = g_sh_ok && g_vf_drawn && f != NULL && g_sh_f == f && g_sh_px == f->px && g_sh_w == f->w &&
                 g_sh_h == f->h;
    int site = g_sh_site;
    if (!all && g_vf_drawn && f != NULL) {
        PresentRect c = g_vf_dmg;
        present_rect_clip(&c, f->w, f->h);
        all = present_rect_empty(&c) || (dmg->l <= c.l && dmg->t <= c.t && dmg->r >= c.r && dmg->b >= c.b);
    }
    g_sh_site = 0;
    g_sh_ok = 0;
    g_vf_drawn = 0;
    g_drawn = NULL;
    if (all && clean && f != NULL && f->px != NULL && g_view != NULL && g_work != NULL &&
        !(post_on() && g_clean != NULL) && g_layout_ready && g_scaler.valid && f->w == g_scaler.L.w &&
        f->h == g_scaler.L.h && g_scaler.L.cw == g_cw && g_scaler.L.ch == g_ch) {
        g_drawn = f;
        g_drawn_px = f->px;
        if (present_scale_by_source(&g_scaler)) {
            /* PERF-68 (main2): the shadow kept with it: the whole frame when it was scaled whole; else the take's
             * damage (the only pixels that may differ from the shadow) unless this site's scale compared and copied
             * it; a shadow not held before the take stays lost (until a whole frame) */
            size_t n = (size_t)f->w * (size_t)f->h;
            if (dmg == NULL) {
                if (n != g_sh_n) {
                    host_free(g_sh);
                    g_sh = (uint32_t *)host_alloc(n * sizeof(uint32_t));
                    g_sh_n = g_sh != NULL ? n : 0u;
                }
                if (g_sh != NULL) {
                    memcpy(g_sh, f->px, n * sizeof(uint32_t));
                    g_sh_ok = 1;
                }
            } else if (sh_was) {
                if (!site) {
                    PresentRect c = g_vf_dmg;
                    int32_t y;
                    present_rect_clip(&c, f->w, f->h);
                    for (y = c.t; y < c.b && !present_rect_empty(&c); y++) {
                        size_t o = (size_t)y * (size_t)f->w + (size_t)c.l;
                        memcpy(g_sh + o, f->px + o, (size_t)(c.r - c.l) * sizeof(uint32_t));
                    }
                }
                g_sh_ok = 1;
            }
            if (g_sh_ok) {
                g_sh_f = f;
                g_sh_px = f->px;
                g_sh_w = f->w;
                g_sh_h = f->h;
            }
        }
    }
}
/* ---- PERF-68 (end) ---- */

/* MODERN-27: the verify mode (present_verify_on, the back end's CIV64_MODERN_VERIFY; a diagnosis, never in a normal
 * run): at a pass's end, the frame's rectangle it composed is scaled and composed again without the memo and caches
 * (pmod_compose_plain) with its overlays into a buffer of its own, and compared with the pass's view pixel by pixel
 * (the speed log's X line) */
int present_verify_on;
const char *present_verify_dump;
static int g_vdumps;
static uint32_t g_vseq;                         /* the mirror's sequence at the pass's beginning */
static uint32_t vseq(void)
{
#if CIV_OBSERVER
    return pmod_mirror_seq() + 65536u * pmap_view_current()->gen;   /* and the map's view (screen to world) */
#else
    return pmod_mirror_seq();
#endif
}
static uint32_t *g_vbuf;
static size_t g_vcap;

static void verify_rect(const PresentFrame *f, const PresentRect *frect, int tag);
static void verify_pass(const PresentFrame *f)
{
    verify_rect(f, &g_mfr, 0);
}

/* MODERN-43: a palette animation step's core present holds only the screen pixels whose entry changed (gdi_pal.c
 * pal_rect; it was the whole screen), their bounding rectangle, and gdi_pal.c says which part of it may hold other
 * indices (present_core_parts: the dirty rectangle's parts); the rest took only other colours.  The profile's
 * conversion (pwin_core), the hidden profiles and the map layer take the whole rectangle (its colours); the Modern
 * mirror only the index part (pmod_on_core_present: the rest is unchanged there).  The frame's damage dmg (vframe)
 * holds the changed colours on the frame, the canvas or g_win converted there; the Modern composite changes only where
 * the indices may have, where a client pixel shows a classic colour or reads the palette within a pixel of a changed
 * colour (pmod_pal_tiles: the memo's tile flags), and at the palette's other dependants (pmod_wl_pal_rect: a kept pixel
 * that read a changed entry, one not kept, a forgotten one; the whole frame when that is unknown), so only those are
 * scaled, composed and shown.  Only on a frame composed now (not the deferred pass's: pmod_pal_jobs finds them there).
 * The verify mode compares the whole canvas then (stale 3; stale 4: pwl_check, the canvas itself) */
#define PARTS_MAX 8
static int g_pp_next_set;                     /* present_core_parts: for the next core present */
static int g_ps_next;
static PresentRect g_pp_next[PARTS_MAX];
static int g_ppn_next;
static int g_pp_set;                          /* this core present's: its parts given */
static PresentRect g_pp[PARTS_MAX];
static int g_ppn;
static int g_ps;                              /* a palette step's (present_core_index_rect) */
static PresentRect g_ps_idx;                  /* the parts' bounding rectangle */
static int g_ps_narrow;                       /* its frame damage narrowed (the verify mode compares it whole) */
/* MODERN-44: a palette step's colour changes by the canvas's regions (present_core_pal_parts): for the next core
 * present, then this one's (g_pal_n < 0: none given) */
#define PAL_RG_MAX 12
static int g_pal_next_n = -1;
static PresentRect g_pal_next_rg[PAL_RG_MAX];
static PresentRect g_pal_next_bb[PAL_RG_MAX];
static PresentRect g_pal_next_rest;
static int g_pal_n = -1;
static PresentRect g_pal_rg[PAL_RG_MAX];
static PresentRect g_pal_bb[PAL_RG_MAX];
static PresentRect g_pal_rest;

int present_pal_regions(PresentRect *out, int max)
{
    if (g_visible != PRESENT_PROFILE_WINDOWS || !pwl_showing() || pmst_shown() || pbs_view_shown()) {
        return -1;
    }
    return pwl_regions(out, max);
}

void present_core_pal_parts(const PresentRect *rg, const PresentRect *bb, int n, const PresentRect *rest)
{
    int i;
    g_pal_next_n = rg == NULL || bb == NULL || rest == NULL || n < 0 || n > PAL_RG_MAX ? -1 : n;
    for (i = 0; i < g_pal_next_n; i++) {
        g_pal_next_rg[i] = rg[i];
        g_pal_next_bb[i] = bb[i];
    }
    if (g_pal_next_n >= 0) {
        g_pal_next_rest = *rest;
    }
}

void present_core_parts(const PresentRect *parts, int n, int palette)
{
    int i;
    n = n < 0 ? 0 : n > PARTS_MAX ? PARTS_MAX : n;
    for (i = 0; i < n; i++) {
        g_pp_next[i] = parts[i];
    }
    g_ppn_next = n;
    g_ps_next = palette != 0;
    g_pp_next_set = 1;
}

/* the core present's parts taken (present_core_frame) */
static void parts_take(int32_t w, int32_t h)
{
    int i;
    g_pp_set = g_pp_next_set;
    g_ps = g_pp_set && g_ps_next;
    g_ppn = 0;
    memset(&g_ps_idx, 0, sizeof g_ps_idx);
    for (i = 0; g_pp_set && i < g_ppn_next; i++) {
        PresentRect q = g_pp_next[i];
        present_rect_clip(&q, w, h);
        if (!present_rect_empty(&q)) {
            g_pp[g_ppn++] = q;
            present_rect_union(&g_ps_idx, &q);
        }
    }
    g_pp_next_set = 0;
    g_ps_next = 0;
    g_ppn_next = 0;
    g_pal_n = g_ps ? g_pal_next_n : -1;         /* MODERN-44: a palette step's regions */
    for (i = 0; i < g_pal_n; i++) {
        g_pal_rg[i] = g_pal_next_rg[i];
        g_pal_bb[i] = g_pal_next_bb[i];
        present_rect_clip(&g_pal_bb[i], w, h);
    }
    g_pal_rest = g_pal_next_rest;
    present_rect_clip(&g_pal_rest, w, h);
    g_pal_next_n = -1;
    if (ptrace_on && g_pp_set) {
        ptrace_note("parts", g_ppn, g_ps, g_ps_idx.r - g_ps_idx.l, g_ps_idx.b - g_ps_idx.t);   /* the present trace */
        for (i = 0; i < g_ppn && g_ppn > 1; i++) {
            ptrace_note("part", g_pp[i].l, g_pp[i].t, g_pp[i].r, g_pp[i].b);
        }
    }
}

/* the present trace: the canvas's pieces when they changed, the map layer's cover */
static void tr_arr(void)
{
    static PresentRect last[PWL_PIECES + 1];
    static int32_t lastd[PWL_PIECES + 1][2];
    const PwlArr *a = pwl_arr();
    PresentRect c;
    int k;
    if (!ptrace_on || a == NULL) {
        return;
    }
    for (k = 0; k < PWL_PIECES + 1; k++) {
        if (memcmp(&last[k], &a->p[k].src, sizeof last[k]) != 0 || lastd[k][0] != a->p[k].dx ||
            lastd[k][1] != a->p[k].dy) {
            last[k] = a->p[k].src;
            lastd[k][0] = a->p[k].dx;
            lastd[k][1] = a->p[k].dy;
            ptrace_note("wl-pc", k, a->p[k].on, a->p[k].dx, a->p[k].dy);
            ptrace_note("wl-src", a->p[k].src.l, a->p[k].src.t, a->p[k].src.r, a->p[k].src.b);
        }
    }
#if CIV_OBSERVER
    if (pmap_layer_cover(g_cw, g_ch, &c)) {
        ptrace_note("cover", c.l, c.t, c.r, c.b);
    }
#else
    (void)c;
#endif
}

int present_core_index_rect(PresentRect *out)
{
    if (!g_ps) {
        return 0;
    }
    *out = g_ps_idx;
    return 1;
}

int present_core_parts_get(PresentRect *out, int max)
{
    int i;
    if (!g_pp_set || g_ppn > max) {
        return -1;
    }
    for (i = 0; i < g_ppn; i++) {
        out[i] = g_pp[i];
    }
    return g_ppn;
}

/* MODERN-43: the canvas composes a core present's damage part by part (pwl_frame_parts) only when every pixel of the
 * Windows frame that may have changed lies in a part: the frame held no damage before the present's conversion
 * (g_fr_clean: none left untaken), and besides the present's parts the conversion changed only pixels another writer
 * had patched (the World Map's zoom rectangle written into g_win, pmap_smrect.c, and any other that damages g_win:
 * g_fr_patched, every damage not a conversion's since a conversion covered it; the converted pixels outside the parts
 * kept their indices and colours) and those patched during the present (its consumers: g_win's damage then, while
 * the conversion's is set aside, g_fr_after).  g_fr_more: those two, the present's last part (a palette step's first
 * part: its whole rectangle, where colours changed).  The conversion's damage is given back at the frame's taking
 * (vframe) or the present's end */
static int g_fr_zeroed;
static int g_fr_clean;
static PresentRect g_fr_after;                 /* the frame's damage after the conversion */
static PresentRect g_fr_conv;                  /* the conversion's rectangle */
static PresentRect g_fr_patched;               /* pixels a writer other than a conversion may have changed */
static PresentRect g_fr_more;                  /* this present's pixels besides its parts (fr_restore) */

static void fr_rect_and(PresentRect *o, const PresentRect *a, const PresentRect *b)
{
    o->l = a->l > b->l ? a->l : b->l;
    o->t = a->t > b->t ? a->t : b->t;
    o->r = a->r < b->r ? a->r : b->r;
    o->b = a->b < b->b ? a->b : b->b;
    if (present_rect_empty(o)) {
        memset(o, 0, sizeof *o);
    }
}

static void fr_aside(const PresentRect *before, const PresentRect *r)
{
    PresentFrame *wf = pwin_frame();
    g_fr_clean = present_rect_empty(before);
    present_rect_union(&g_fr_patched, before);  /* not taken, or not a conversion's: as patched */
    g_fr_conv = *r;
    present_rect_clip(&g_fr_conv, wf->w, wf->h);
    memset(&g_fr_more, 0, sizeof g_fr_more);
    if (!g_fr_zeroed) {
        g_fr_after = wf->damage;
        memset(&wf->damage, 0, sizeof wf->damage);
        g_fr_zeroed = 1;
    }
}

static void fr_restore(void)
{
    PresentFrame *wf;
    PresentRect extra;
    if (!g_fr_zeroed) {
        return;
    }
    wf = pwin_frame();
    extra = wf->damage;                         /* patched during the present */
    present_rect_union(&wf->damage, &g_fr_after);
    g_fr_zeroed = 0;
    fr_rect_and(&g_fr_more, &g_fr_patched, &g_fr_conv);   /* patched before, converted again now */
    present_rect_union(&g_fr_more, &extra);
    if (g_fr_conv.l <= g_fr_patched.l && g_fr_conv.t <= g_fr_patched.t && g_fr_conv.r >= g_fr_patched.r &&
        g_fr_conv.b >= g_fr_patched.b) {
        g_fr_patched = extra;                   /* the conversion covered every patched pixel */
    } else {
        present_rect_union(&g_fr_patched, &extra);
    }
}

static void vframe_parts(void)
{
    fr_restore();
    if (g_vf_parts && g_fr_clean && g_pp_set && g_ppn < PWL_PARTS_MAX && g_visible == PRESENT_PROFILE_WINDOWS &&
        !pbs_view_shown() && !pmst_shown()) {
        PresentRect pp[PWL_PARTS_MAX];
        PresentRect rg[PAL_RG_MAX];
        int tg[PWL_PARTS_MAX];
        int n = g_ps ? 1 : g_ppn;
        int i;
        for (i = 0; i < n; i++) {
            pp[i] = g_ps ? g_fr_conv : g_pp[i];  /* a palette step's: its whole rectangle (its colours) */
            tg[i] = -1;
        }
        if (g_ps && g_pal_n > 0 && g_ppn + g_pal_n + 2 <= PWL_PARTS_MAX && pwl_regions(rg, PAL_RG_MAX) == g_pal_n &&
            memcmp(rg, g_pal_rg, (size_t)g_pal_n * sizeof rg[0]) == 0) {
            /* MODERN-44: a palette step's, its regions unchanged since gdi_pal.c scanned them: the parts drawn, then
             * each region's changed colours through that region alone, those in no region through any */
            n = 0;
            for (i = 0; i < g_ppn; i++) {
                pp[n] = g_pp[i];
                tg[n++] = -1;
            }
            for (i = 0; i < g_pal_n; i++) {
                if (!present_rect_empty(&g_pal_bb[i])) {
                    pp[n] = g_pal_bb[i];
                    tg[n++] = i;
                }
            }
            if (!present_rect_empty(&g_pal_rest)) {
                pp[n] = g_pal_rest;
                tg[n++] = -1;
            }
        }
        if (!present_rect_empty(&g_fr_more)) {
            pp[n] = g_fr_more;
            tg[n++] = -1;
        }
        pwl_frame_parts(pp, tg, n);
    } else {
        pwl_frame_parts(NULL, NULL, -1);
    }
}

static void dmg_whole(const PresentFrame *f, PresentRect *dmg)
{
    dmg->l = 0;
    dmg->t = 0;
    dmg->r = f->w;
    dmg->b = f->h;
}

/* MODERN-43 (the list): the frame's damage dmg (vframe's), narrowed for a palette step's present, also as the
 * rectangles whose union holds it (into dl, room for max): their count, or -1 (dmg alone).  Not a palette's: the
 * canvas's list (pwl_frame_list: its own damage and the core present's parts through each piece) */
static int cover_frame(const PresentFrame *f, PresentRect *fc);

static int pal_step_damage(const PresentFrame *f, PresentRect *dmg, PresentRect *dl, int max)
{
    PresentRect pr;
    PresentRect fc;                            /* MODERN-44: the frame under the map layer (cover_less) */
    int hc;
    PresentRect nd;
    PresentRect c;
    PresentRect b;
    int k;
    int n = 0;
    g_ps_narrow = 0;
    if (f == NULL || !present_modern_active() || g_visible != PRESENT_PROFILE_WINDOWS || pmst_shown() ||
        (!g_ps && dmg->l <= 0 && dmg->t <= 0 && dmg->r >= f->w && dmg->b >= f->h)) {
        return -1;
    }
    tr_arr();
    /* MODERN-44: the frame under the map layer left out (cover_less: a palette step's is put again there, not
     * composed: compose_open) */
    hc = g_ps && g_vf_listed && pwl_showing() && cover_frame(f, &fc);
    k = pmod_wl_pal_rect(f, g_cw, g_ch, &g_scaler.L, host_clock(), hc ? &fc : NULL, &pr);
    if (k == 0) {
        return !g_ps && g_vf_listed && pwl_showing() ? pwl_frame_list(dl, max) : -1;
    }
    if (k < 0) {
        dmg_whole(f, dmg);
        return -1;
    }
    if (!g_ps) {
        /* a palette change in a whole-screen present's rectangle (or none on the screen): its pixels a pixel around */
        if (!present_rect_empty(dmg)) {
            dmg->l -= 1;
            dmg->t -= 1;
            dmg->r += 1;
            dmg->b += 1;
            present_rect_clip(dmg, f->w, f->h);
        }
        present_rect_union(dmg, &pr);
        return -1;
    }
    /* the palette step's present: the frame's damage dmg holds its changed colours (the canvas or g_win converted
     * there); the composite changes only where the indices may have (g_ps_idx on the frame, the canvas's own damage),
     * where a client pixel shows a classic colour or reads the palette within a pixel of a changed colour
     * (pmod_pal_tiles), and at the palette's other dependants (pr) */
    memset(&nd, 0, sizeof nd);
    if (pwl_showing() && g_vf_listed) {
        /* the canvas: as a list, the changed colours by the canvas's own list (each piece's, not their box) */
        PresentRect cr[64];
        PresentRect cl[PWL_LIST_MAX];
        PresentRect own;
        int nl;
        int i;
        int j;
        /* MODERN-44: the scaler's taps: one frame pixel a client pixel (nearest, or whole factors) */
        const PresentLayout *L = &g_scaler.L;
        int one_tap = L->filter == PRESENT_NEAREST || (L->w > 0 && L->h > 0 && L->sw >= L->w && L->sh >= L->h &&
                                                       L->sw % L->w == 0 && L->sh % L->h == 0);
        if (!pwl_frame_own(&own)) {
            return -1;                          /* (dmg as it is) */
        }
        for (j = 0; j < g_ppn; j++) {
            int nc = pwl_frame_to_canvas(&g_pp[j], cr, 64);
            if (nc < 0) {
                return -1;
            }
            for (i = 0; i < nc; i++) {
                n = pwl_list_add(dl, n, max, &cr[i]);
            }
        }
        n = pwl_list_add(dl, n, max, &own);
        nl = pwl_frame_list(cl, PWL_LIST_MAX);
        if (nl < 0) {
            cl[0] = *dmg;
            nl = 1;
        }
        for (i = 0; i < nl; i++) {
            PresentRect g;
            PresentRect ring[4];
            int nr = 0;
            int rk;
            c = cl[i];
            g = c;
            g.l -= 1;
            g.t -= 1;
            g.r += 1;
            g.b += 1;
            present_rect_clip(&g, f->w, f->h);
            if (one_tap) {
                /* MODERN-44 (F4): one tap, a client pixel reads its own frame pixel alone: a pixel showing its
                 * classic colour (TF_PC) changes only within the changed colours (c); the pixel around them only
                 * where it reads the palette itself (TF_SPEC: pmod_pal_tiles_spec).  The map's left edge no longer
                 * takes the Status window's 16-pixel tile column beside it, the whole canvas high */
                present_rect_clip(&c, f->w, f->h);
                nr = rect_less(&g, &c, ring);
                g = c;
            }
            if (pmod_pal_tiles(f, &g, &b) < 0) {
                dmg_whole(f, dmg);
                return -1;
            }
            n = pwl_list_add(dl, n, max, &b);
            if (ptrace_on) {
                ptrace_note("palstep-t", b.l, b.t, b.r, b.b);   /* the tiles' */
            }
            for (rk = 0; rk < nr; rk++) {
                if (pmod_pal_tiles_spec(f, &ring[rk], &b) < 0) {
                    dmg_whole(f, dmg);
                    return -1;
                }
                n = pwl_list_add(dl, n, max, &b);
                if (ptrace_on && !present_rect_empty(&b)) {
                    ptrace_note("palstep-r", b.l, b.t, b.r, b.b);   /* MODERN-44: the ring's */
                }
            }
        }
        n = pwl_list_add(dl, n, max, &pr);
        for (i = 0; i < n; i++) {
            present_rect_union(&nd, &dl[i]);
        }
        present_rect_clip(&nd, f->w, f->h);
        if (ptrace_on) {
            ptrace_note("palstep-o", own.l, own.t, own.r, own.b);   /* the canvas's own and the index part */
            ptrace_note("palstep-i", g_ps_idx.l, g_ps_idx.t, g_ps_idx.r, g_ps_idx.b);
            ptrace_note("palstep", dmg->l, dmg->t, dmg->r, dmg->b);
            ptrace_note("palstep-p", pr.l, pr.t, pr.r, pr.b);   /* the palette's dependants */
            ptrace_note("palstep-n", nd.l, nd.t, nd.r, nd.b);
        }
        *dmg = nd;
        g_ps_narrow = 1;
        return n;
    }
    nd = g_ps_idx;
    c = *dmg;
    c.l -= 1;
    c.t -= 1;
    c.r += 1;
    c.b += 1;
    present_rect_clip(&c, f->w, f->h);
    if (pmod_pal_tiles(f, &c, &b) < 0) {
        dmg_whole(f, dmg);
        return -1;
    }
    present_rect_union(&nd, &b);
    present_rect_union(&nd, &pr);
    present_rect_clip(&nd, f->w, f->h);
    if (ptrace_on) {
        ptrace_note("palstep", dmg->l, dmg->t, dmg->r, dmg->b);
        ptrace_note("palstep-t", b.l, b.t, b.r, b.b);       /* the tiles' */
        ptrace_note("palstep-p", pr.l, pr.t, pr.r, pr.b);   /* the palette's dependants */
        ptrace_note("palstep-n", nd.l, nd.t, nd.r, nd.b);
    }
    *dmg = nd;
    g_ps_narrow = 1;
    return -1;
}

/* MODERN-41: the windowless canvas's compose at a core frame (frame rectangle frect; NULL the whole canvas), the memo's
 * reuse across the palette's steps (pmod_comp.c wl_memo_moved): an X line with stale 3 */
static void verify_wl(const PresentFrame *f, const PresentRect *frect)
{
    PresentRect fr;
    if (present_verify_on && f != NULL) {
        /* MODERN-42: the canvas against its definition composed whole, the map piece's M converted everywhere (wl.c
         * put_mirror leaves out the pixels the visible copy writes over): an X line with stale 4, at any zoom */
        uint32_t bad = pwl_check(f);
        int32_t bx;
        int32_t by;
        pwl_check_first(&bx, &by);             /* MODERN-43: the first differing canvas pixel */
        pspeed_verify(bad, (uint64_t)f->w * (uint64_t)f->h, 0, 0, f->w, f->h, bx, by, 4);
    }
    if (frect != NULL) {
        fr = *frect;
    } else {
        fr.l = 0;
        fr.t = 0;
        fr.r = f->w;
        fr.b = f->h;
    }
    verify_rect(f, &fr, 3);
}

/* tag 0: a pass's (stale as the mirror or the view changed since its beginning), else the X line's stale.  MODERN-45:
 * under the map layer only the pixels outside its rectangles (pmap_layer_covers: its overlay painted every pixel
 * inside them after the compose; they were never compared, so the memo's reuse beside the layer, the panels and the
 * windows over the map, went unchecked in the windowed play style): an X line with stale 15 (a pass's; 1 when stale
 * as above) or 16 (tag 3's, the windowless canvas's), its pixel count those compared.  Not compared when the layer
 * gives no rectangles or maybe more than VERIFY_COVERS */
#define VERIFY_COVERS 64
static uint8_t *g_vrow;                         /* MODERN-45: a row's pixels inside the layer's rectangles */
static int32_t g_vrow_cap;
static void verify_rect(const PresentFrame *f, const PresentRect *frect, int tag)
{
    PresentRect fr = *frect;
    PresentRect o2;
    uint32_t *save = g_work;
    const uint32_t *w;
    uint64_t nd = 0u;
    uint64_t npx = 0u;
    int32_t fx = -1;
    int32_t fy = -1;
    int32_t x;
    int32_t y;
    int stale;
    size_t n = (size_t)g_cw * (size_t)g_ch;
    PresentRect cv[VERIFY_COVERS];
    int ncv = 0;
    if (!present_verify_on || !present_modern_active() || post_on() || f == NULL || n == 0u ||
        (w = g_work != NULL ? g_work : g_view) == NULL) {
        return;
    }
    if (layer_shown()) {
#if CIV_OBSERVER
        ncv = pmap_layer_covers(g_cw, g_ch, cv, VERIFY_COVERS);
        if (ncv <= 0 || ncv >= VERIFY_COVERS) {
            return;
        }
        if (g_vrow_cap < g_cw) {
            host_free(g_vrow);
            g_vrow = (uint8_t *)host_alloc((size_t)g_cw);
            g_vrow_cap = g_vrow != NULL ? g_cw : 0;
            if (g_vrow == NULL) {
                return;
            }
        }
#else
        return;
#endif
    }
    present_rect_clip(&fr, f->w, f->h);
    if (present_rect_empty(&fr)) {
        return;
    }
    if (g_vcap < n) {
        host_free(g_vbuf);
        g_vbuf = (uint32_t *)host_alloc(n * sizeof(uint32_t));
        g_vcap = n;
    }
    g_work = g_vbuf;
    present_scale(&g_scaler, f->px, g_vbuf, &fr, &o2);
    pmod_compose_plain(f, g_vbuf, g_cw, g_ch, &g_scaler.L, &o2);
    overlays(f, &o2);
    g_work = save;
    present_rect_clip(&o2, g_cw, g_ch);
    for (y = o2.t; y < o2.b; y++) {
        const uint32_t *a = w + (size_t)y * (size_t)g_cw;
        const uint32_t *b = g_vbuf + (size_t)y * (size_t)g_cw;
        const uint8_t *in = NULL;
        if (ncv > 0) {
            int k;
            memset(g_vrow + o2.l, 0, (size_t)(o2.r - o2.l));
            for (k = 0; k < ncv; k++) {
                int32_t l = cv[k].l > o2.l ? cv[k].l : o2.l;
                int32_t r = cv[k].r < o2.r ? cv[k].r : o2.r;
                if (y >= cv[k].t && y < cv[k].b && l < r) {
                    memset(g_vrow + l, 1, (size_t)(r - l));
                }
            }
            in = g_vrow;
        }
        for (x = o2.l; x < o2.r; x++) {
            if (in != NULL && in[x]) {
                continue;
            }
            npx++;
            if (((a[x] ^ b[x]) & 0xFFFFFFu) != 0u) {
                if (nd++ == 0u) {
                    fx = x;
                    fy = y;
                }
            }
        }
    }
    /* stale: the mirror or the map's view changed during the pass, or the view is ahead of the mirror (the plain
     * compose reads the cities at the new view over the old map; the memo's pixels are the old map's) */
    stale = tag != 0 ? tag : vseq() != g_vseq || pmod_view_ahead();
    if (ncv > 0) {
        stale = tag != 0 ? 16 : stale ? 1 : 15;  /* MODERN-45 */
    }
    pspeed_verify(nd, npx, o2.l, o2.t, o2.r, o2.b, fx, fy, stale);
    if (nd > 0u && present_verify_dump != NULL && g_vdumps < 4) {
        /* the pass's view, the plain compose's and their differences (white), three PPM images of o2 */
        static const char *const kind[3] = {"pass", "plain", "diff"};
        int k;
        for (k = 0; k < 3; k++) {
            char path[600];
            FILE *df;
            (void)snprintf(path, sizeof path, "%s-%d-%s.ppm", present_verify_dump, g_vdumps, kind[k]);
            df = fopen(path, "wb");
            if (df == NULL) {
                continue;
            }
            fprintf(df, "P6\n%d %d\n255\n", (int)(o2.r - o2.l), (int)(o2.b - o2.t));
            for (y = o2.t; y < o2.b; y++) {
                const uint32_t *a = w + (size_t)y * (size_t)g_cw;
                const uint32_t *b = g_vbuf + (size_t)y * (size_t)g_cw;
                for (x = o2.l; x < o2.r; x++) {
                    uint32_t c = k == 0 ? a[x] : k == 1 ? b[x] : ((a[x] ^ b[x]) & 0xFFFFFFu) != 0u ? 0xFFFFFFu : 0u;
                    fputc((int)((c >> 16) & 255u), df);
                    fputc((int)((c >> 8) & 255u), df);
                    fputc((int)(c & 255u), df);
                }
            }
            fclose(df);
        }
        g_vdumps++;
    }
}

/* ---- MODERN-43 (begin): a core frame's damage in parts ----
 * The canvas's damage is a list (pwl_frame_list; a palette step's: pal_step_damage), and the map layer's largest
 * rectangle (pmap_layer_cover) is left out of it (cover_less; MODERN-44: a palette step's too): the layer's put paints
 * every pixel there (compose_open leaves it out of the compose for that reason), so the classic picture scaled there
 * was only put over again (put_open over the whole damage) and the pixels the layer itself changed are its own damage
 * (pmap_overlay: its render, a palette's reconvert_parts, the animated terrain).  Left out only while the layer's
 * rectangle is the one of the last core frame (cover_seen), as the frame rectangle whose client pixels lie inside it
 * (cover_frame); when after the layer's overlay its rectangle no longer holds them (the layer moved meanwhile) they are
 * scaled and composed as before.
 * Each rectangle left is scaled and composed by itself, the layer overlaid over it (layer: each part fresh, the
 * overlays painted once), and shown by itself (show_list).  The verify mode: the canvas whole (stale 4, stale 3 at
 * zoom 0), and the part left out scaled and overlaid again as before and compared with what it shows (stale 8) */
#define DL_N 64                                /* the list less the cover: 4 rectangles per rectangle at most */
#define DL_MERGE 8                             /* the rectangles scaled and composed by themselves, at most */
static PresentRect g_cov_prev;                 /* the layer's rectangle after the last core frame's overlay */
static int g_cov_prev_ok;
static PresentRect g_covs_prev[COVERS_MAX];    /* MODERN-45: all its rectangles then (pmap_layer_covers) */
static int g_covs_prev_n;

static void cover_seen(void)
{
#if CIV_OBSERVER
    g_cov_prev_ok = pmap_layer_cover(g_cw, g_ch, &g_cov_prev);
    g_covs_prev_n = pmap_layer_covers(g_cw, g_ch, g_covs_prev, COVERS_MAX);
    g_covs_prev_n = g_covs_prev_n > 0 ? g_covs_prev_n : 0;
#else
    g_cov_prev_ok = 0;
    g_covs_prev_n = 0;
#endif
}

#if CIV_OBSERVER
/* MODERN-45: the frame rectangle *fc whose scaled pixels (present_host_rect) lie in client rectangle c: 1, else 0 */
static int cover_frame_of(const PresentFrame *f, const PresentRect *c, PresentRect *fc)
{
    const PresentLayout *L = &g_scaler.L;
    PresentRect h;
    int i;
    if (L->sw <= 0 || L->sh <= 0 || L->w != f->w || L->h != f->h || c->l - L->ox < 0 || c->t - L->oy < 0 ||
        c->r <= c->l || c->b <= c->t) {
        return 0;
    }
    fc->l = (int32_t)(((int64_t)(c->l - L->ox) * L->w + L->sw - 1) / L->sw);
    fc->t = (int32_t)(((int64_t)(c->t - L->oy) * L->h + L->sh - 1) / L->sh);
    fc->r = (int32_t)(((int64_t)(c->r - L->ox) * L->w) / L->sw);
    fc->b = (int32_t)(((int64_t)(c->b - L->oy) * L->h) / L->sh);
    present_rect_clip(fc, f->w, f->h);
    for (i = 0; i < 4 && !present_rect_empty(fc); i++) {
        present_host_rect(L, fc, &h);
        if (h.l >= c->l && h.t >= c->t && h.r <= c->r && h.b <= c->b) {
            return 1;
        }
        fc->l += h.l < c->l ? 1 : 0;
        fc->t += h.t < c->t ? 1 : 0;
        fc->r -= h.r > c->r ? 1 : 0;
        fc->b -= h.b > c->b ? 1 : 0;
    }
    return 0;
}
#endif

/* MODERN-45: the frame rectangles (cover_frame_of) of every rectangle of the layer (pmap_layer_covers; disjoint, so
 * theirs are) into fcs (COVERS_MAX at most): their count; prev, only while those rectangles are the last core frame's
 * (cover_seen), as cover_frame_ex's prev */
static int covers_frame(const PresentFrame *f, PresentRect *fcs, int prev)
{
    int m = 0;
#if CIV_OBSERVER
    PresentRect c[COVERS_MAX];
    int n;
    int i;
    if (f == NULL || !present_modern_active() || pmst_shown() || !g_layout_ready) {
        return 0;
    }
    n = pmap_layer_covers(g_cw, g_ch, c, COVERS_MAX);
    if (n <= 0 || (prev && (n != g_covs_prev_n || memcmp(c, g_covs_prev, (size_t)n * sizeof c[0]) != 0))) {
        return 0;
    }
    for (i = 0; i < n; i++) {
        if (cover_frame_of(f, &c[i], &fcs[m])) {
            m++;
        }
    }
#else
    (void)f;
    (void)fcs;
    (void)prev;
#endif
    return m;
}

/* the frame rectangle *fc whose scaled pixels (present_host_rect) lie in the layer's largest rectangle: 1, else 0;
 * MODERN-45: prev, only while that rectangle is the last core frame's (cover_seen: the pixels left out keep the
 * layer's put of then), else the layer's now (a pass's: its end puts the layer over the pixels it left out) */
static int cover_frame_ex(const PresentFrame *f, PresentRect *fc, int prev)
{
#if CIV_OBSERVER
    PresentRect c;
    if (f == NULL || !present_modern_active() || pmst_shown() || (prev && !g_cov_prev_ok) || !g_layout_ready ||
        !pmap_layer_cover(g_cw, g_ch, &c) || (prev && memcmp(&c, &g_cov_prev, sizeof c) != 0)) {
        return 0;
    }
    return cover_frame_of(f, &c, fc);
#else
    (void)f;
    (void)fc;
    (void)prev;
#endif
    return 0;
}

static int cover_frame(const PresentFrame *f, PresentRect *fc)
{
    return cover_frame_ex(f, fc, 1);
}

/* list dl (dn rectangles, -1 none) less the cover: the new count (at most DL_MERGE), *skip the part left out (frame
 * rectangle, empty: none), *dmg their bounding rectangle */
static int cover_less(const PresentFrame *f, PresentRect *dl, int dn, PresentRect *dmg, PresentRect *skip)
{
    PresentRect fc;
    PresentRect tmp[DL_N];
    int n = 0;
    int i;
    int k;
    memset(skip, 0, sizeof *skip);
    memset(&fc, 0, sizeof fc);
    if (dn < 0) {
        return dn;
    }
    for (i = 0; i < dn && ptrace_on; i++) {
        ptrace_note("cf-i", dl[i].l, dl[i].t, dl[i].r, dl[i].b);   /* MODERN-44: the present trace: each given */
    }
    /* MODERN-44 (F4): a palette step's too (MODERN-43 kept its cover: the verify mode's X stale 8 found 3796 pixels
     * of open sea one unit of blue off after a unit's blink, the layer's pixels rendered afresh at the blink by a
     * sampler other than the palette step's, which the layer's whole put at each palette step repaired; the layer's
     * overlay now restores those pixels too, MODERN-44 layer/putcost): the layer animates its own pixels there
     * (pmap_overlay), so the classic picture's scale, the compose and the layer's whole put under the cover are left
     * out, the cover's damage the layer's own */
    if (dn > 0 && 4 * dn <= DL_N && cover_frame(f, &fc)) {
        for (i = 0; i < dn; i++) {
            PresentRect part[4];
            PresentRect in = dl[i];
            int np;
            in.l = in.l > fc.l ? in.l : fc.l;
            in.t = in.t > fc.t ? in.t : fc.t;
            in.r = in.r < fc.r ? in.r : fc.r;
            in.b = in.b < fc.b ? in.b : fc.b;
            if (present_rect_empty(&in)) {
                tmp[n++] = dl[i];
                continue;
            }
            present_rect_union(skip, &in);
            np = rect_less(&dl[i], &fc, part);
            for (k = 0; k < np; k++) {
                tmp[n++] = part[k];
            }
        }
    } else {
        for (i = 0; i < dn; i++) {
            tmp[n++] = dl[i];
        }
    }
    dn = 0;
    for (i = 0; i < n; i++) {
        dn = pwl_list_add(dl, dn, DL_MERGE, &tmp[i]);
    }
    memset(dmg, 0, sizeof *dmg);
    for (i = 0; i < dn; i++) {
        present_rect_union(dmg, &dl[i]);
        if (ptrace_on) {
            ptrace_note("cf-e", dl[i].l, dl[i].t, dl[i].r, dl[i].b);   /* MODERN-44: the present trace: each left */
        }
    }
    return dn;
}

/* the verify mode: the part left out (frame rectangle skip) scaled and the layer overlaid as before, over what it
 * shows (the time held), compared with it: an X line with stale 8 (what this present shows: as before).  MODERN-45:
 * over, the active unit's ring and the overlays over the layer as well (damage_parts: after layer()); 0 for a check
 * made before them (layer_ex's) */
static void verify_skip(const PresentFrame *f, const PresentRect *skip, int over)
{
#if CIV_OBSERVER
    PresentRect hs;
    PresentRect o;
    uint32_t *t = target();
    size_t n = (size_t)g_cw * (size_t)g_ch;
    uint64_t nd = 0u;
    int32_t fx = -1;
    int32_t fy = -1;
    int32_t x;
    int32_t y;
    int held = pmod_anim_held();
    if (!present_verify_on || post_on() || t == NULL || n == 0u) {
        return;
    }
    present_host_rect(&g_scaler.L, skip, &hs);
    present_rect_clip(&hs, g_cw, g_ch);
    if (present_rect_empty(&hs)) {
        return;
    }
    if (g_vcap < n) {
        host_free(g_vbuf);
        g_vbuf = (uint32_t *)host_alloc(n * sizeof(uint32_t));
        g_vcap = g_vbuf != NULL ? n : 0u;
        if (g_vbuf == NULL) {
            return;
        }
    }
    for (y = hs.t; y < hs.b; y++) {
        memcpy(g_vbuf + (size_t)y * (size_t)g_cw + (size_t)hs.l, t + (size_t)y * (size_t)g_cw + (size_t)hs.l,
               (size_t)(hs.r - hs.l) * sizeof(uint32_t));
    }
    pmod_anim_hold(1);
    present_scale(&g_scaler, f->px, t, skip, &o);
    pmap_overlay(t, g_cw, g_ch, &o);
    if (over) {
        pmod_ring_compose(t, g_cw, g_ch, &g_scaler.L, &o);
        pmsk_over_layer(f, &o);
    }
    pmod_anim_hold(held);
    {
        PresentRect db;
        memset(&db, 0, sizeof db);
    for (y = hs.t; y < hs.b; y++) {
        const uint32_t *a = t + (size_t)y * (size_t)g_cw;
        const uint32_t *b = g_vbuf + (size_t)y * (size_t)g_cw;
        for (x = hs.l; x < hs.r; x++) {
            if (((a[x] ^ b[x]) & 0xFFFFFFu) != 0u) {
                PresentRect px;
                px.l = x;
                px.t = y;
                px.r = x + 1;
                px.b = y + 1;
                present_rect_union(&db, &px);
                if (nd++ == 0u) {
                    fx = x;
                    fy = y;
                }
            }
        }
    }
    if (ptrace_on && nd > 0u) {
        ptrace_note("vskip", (int32_t)nd, fx, fy, 0);   /* MODERN-44: the trace's: the first, the box, its colours */
        ptrace_note("vskip-b", db.l, db.t, db.r, db.b);
        ptrace_note("vskip-c", (int32_t)(g_vbuf[(size_t)fy * (size_t)g_cw + (size_t)fx] & 0xFFFFFFu),
                    (int32_t)(t[(size_t)fy * (size_t)g_cw + (size_t)fx] & 0xFFFFFFu), 0, 0);
    }
    }
    pspeed_verify(nd, (uint64_t)(hs.r - hs.l) * (uint64_t)(hs.b - hs.t), hs.l, hs.t, hs.r, hs.b, fx, fy, 8);
#else
    (void)f;
    (void)skip;
    (void)over;
#endif
}

/* MODERN-45, the verify mode: compose_open's client rectangle hs0 left out under the layer: the frame under it scaled
 * and the layer overlaid (the time held), compared with what the view shows in hs0 (an X line with stale 17), the
 * view then put back as it was (the scale reaches past hs0, where the view holds the composite) */
static void verify_skip_client(const PresentFrame *f, const PresentRect *hs0)
{
#if CIV_OBSERVER
    PresentRect hs = *hs0;
    PresentRect fr;
    PresentRect o;
    uint32_t *t = target();
    size_t n = (size_t)g_cw * (size_t)g_ch;
    uint64_t nd = 0u;
    int32_t fx = -1;
    int32_t fy = -1;
    int32_t x;
    int32_t y;
    int held = pmod_anim_held();
    if (!present_verify_on || post_on() || t == NULL || n == 0u || f == NULL) {
        return;
    }
    present_rect_clip(&hs, g_cw, g_ch);
    fr = frame_under(f, &hs);
    if (present_rect_empty(&hs) || present_rect_empty(&fr)) {
        return;
    }
    if (g_vcap < n) {
        host_free(g_vbuf);
        g_vbuf = (uint32_t *)host_alloc(n * sizeof(uint32_t));
        g_vcap = g_vbuf != NULL ? n : 0u;
        if (g_vbuf == NULL) {
            return;
        }
    }
    memcpy(g_vbuf, t, n * sizeof(uint32_t));
    pmod_anim_hold(1);
    present_scale(&g_scaler, f->px, t, &fr, &o);
    pmap_overlay(t, g_cw, g_ch, &o);
    pmod_anim_hold(held);
    for (y = hs.t; y < hs.b; y++) {
        const uint32_t *a = t + (size_t)y * (size_t)g_cw;
        const uint32_t *b = g_vbuf + (size_t)y * (size_t)g_cw;
        for (x = hs.l; x < hs.r; x++) {
            if (((a[x] ^ b[x]) & 0xFFFFFFu) != 0u) {
                if (nd++ == 0u) {
                    fx = x;
                    fy = y;
                }
            }
        }
    }
    present_rect_clip(&o, g_cw, g_ch);
    present_rect_union(&o, &hs);
    for (y = o.t; y < o.b; y++) {
        memcpy(t + (size_t)y * (size_t)g_cw + (size_t)o.l, g_vbuf + (size_t)y * (size_t)g_cw + (size_t)o.l,
               (size_t)(o.r - o.l) * sizeof(uint32_t));
    }
    if (ptrace_on && nd > 0u) {
        ptrace_note("vskc", (int32_t)nd, fx, fy, 0);
    }
    pspeed_verify(nd, (uint64_t)(hs.r - hs.l) * (uint64_t)(hs.b - hs.t), hs.l, hs.t, hs.r, hs.b, fx, fy, 17);
#else
    (void)f;
    (void)hs0;
#endif
}

/* MODERN-44 (F4), the verify mode: after a frame of the per-piece path (damage_parts: each part scaled, composed and
 * overlaid by itself, the layer's rectangle left out), the frame whole processed as before it over the view (scaled,
 * composed and overlaid outside the layer's largest rectangle, the layer put over it, its overlays), the animation
 * held, and compared with the per-piece path's view: an X line with stale 9.  The view is then the whole one's (the
 * caller shows the whole client), so each frame's per-piece path starts from a view the whole path made and the
 * comparison finds the frame whose per-piece path differs */
static void verify_whole(const PresentFrame *f)
{
#if CIV_OBSERVER
    PresentRect whole;
    PresentRect o;
    SkipList sk;
    int si;
    uint32_t *t = target();
    size_t n = (size_t)g_cw * (size_t)g_ch;
    size_t i;
    uint64_t nd = 0u;
    int32_t fx = -1;
    int32_t fy = -1;
    int held = pmod_anim_held();
    if (!present_verify_on || post_on() || t == NULL || n == 0u || f == NULL || !present_modern_active() ||
        pmst_shown()) {
        return;
    }
    if (g_vcap < n) {
        host_free(g_vbuf);
        g_vbuf = (uint32_t *)host_alloc(n * sizeof(uint32_t));
        g_vcap = g_vbuf != NULL ? n : 0u;
        if (g_vbuf == NULL) {
            return;
        }
    }
    memcpy(g_vbuf, t, n * sizeof(uint32_t));
    whole.l = 0;
    whole.t = 0;
    whole.r = f->w;
    whole.b = f->h;
    pmod_anim_hold(1);
    present_scale(&g_scaler, f->px, t, &whole, &o);
    compose_open(f, &o, &sk);
    pmap_overlay(t, g_cw, g_ch, &o);
    for (si = 0; si < sk.n; si++) {
        if (!covers_hold(&sk.r[si])) {
            PresentRect o2 = sk.r[si];         /* (as layer_ex: the layer went or moved) */
            pmod_compose(f, t, g_cw, g_ch, &g_scaler.L, &o2);
            overlays(f, &o2);
            pmap_overlay(t, g_cw, g_ch, &o2);
            present_rect_union(&o, &o2);
        }
    }
    pmod_ring_compose(t, g_cw, g_ch, &g_scaler.L, &o);
    pmsk_over_layer(f, &o);
    pmod_anim_hold(held);
    for (i = 0; i < n; i++) {
        if (((t[i] ^ g_vbuf[i]) & 0xFFFFFFu) != 0u) {
            if (nd++ == 0u) {
                fx = (int32_t)(i % (size_t)g_cw);
                fy = (int32_t)(i / (size_t)g_cw);
            }
        }
    }
    pspeed_verify(nd, (uint64_t)n, 0, 0, g_cw, g_ch, fx, fy, 9);
#else
    (void)f;
#endif
}

/* the list's rectangles (dn, 0: none) scaled, composed and overlaid each by itself, then the part left out when the
 * layer no longer covers it: the view rectangles written into so (their count; room for 2 * dn + 2, MODERN-44: each
 * layer call's animated assets' steps apart, layer_ex), their bounding rectangle *out */
static int damage_parts(const PresentFrame *vf, const PresentRect *dl, int dn, const PresentRect *skip,
                        PresentRect *so, PresentRect *out)
{
    int ns = 0;
    int i;
    memset(out, 0, sizeof *out);
    for (i = 0; i < dn || (i == 0 && dn == 0); i++) {
        PresentRect o;
        memset(&o, 0, sizeof o);
        if (dn > 0) {
            present_scale(&g_scaler, vf->px, target(), &dl[i], &o);
        }
        g_lx_split = 1;                        /* MODERN-44: the steps apart (layer_ex) */
        layer(vf, &o);                         /* (with nothing scaled: the layer's own damage) */
        g_lx_split = 0;
        so[ns++] = o;
        present_rect_union(out, &o);
        if (!present_rect_empty(&g_lx_due)) {
            so[ns++] = g_lx_due;               /* MODERN-44: shown by itself */
            present_rect_union(out, &g_lx_due);
        }
    }
#if CIV_OBSERVER
    if (!present_rect_empty(skip)) {
        PresentRect hs;
        PresentRect c;
        present_host_rect(&g_scaler.L, skip, &hs);
        if (!pmap_layer_cover(g_cw, g_ch, &c) || hs.l < c.l || hs.t < c.t || hs.r > c.r || hs.b > c.b) {
            PresentRect o;
            present_scale(&g_scaler, vf->px, target(), skip, &o);   /* the layer moved: as before */
            layer(vf, &o);
            so[ns++] = o;
            present_rect_union(out, &o);
            if (ptrace_on) {
                ptrace_note("cf-skip", o.l, o.t, o.r, o.b);
            }
        } else if (present_verify_on) {
            verify_skip(vf, skip, 1);
        }
    }
#else
    (void)skip;
#endif
    return ns;
}

/* the view rectangles so (ns) shown, joined where they meet; the speed log's frame at the last */
static void show_list(int reason, const PresentRect *so, int ns, const PresentFrame *f)
{
    PresentRect m[PWL_LIST_MAX];
    int n = 0;
    int i;
    for (i = 0; i < ns; i++) {
        n = pwl_list_add(m, n, PWL_LIST_MAX, &so[i]);
    }
    if (n == 0) {
        memset(&m[0], 0, sizeof m[0]);
        n = 1;
    }
    for (i = 0; i < n; i++) {
        g_show_quiet = i + 1 < n;
        show(reason, &m[i], f);
    }
    g_show_quiet = 0;
}
/* ---- MODERN-43 (end) ---- */

/* this tick's: the response (the core's frames drawn since the press) pending or in a pass; the passes after it
 * (the map's colour cycling) do not extend the interaction */
/* MODERN-28: a registered profile says the game is in play (its in_play: DOS from the setup's end, the Amiga's and the
 * Atari's play scene); the hidden profiles' advance then slows (tick_at_body step 2) */
static int play_now(void)
{
    int i;
    for (i = 0; i < PRESENT_PROFILES; i++) {
        if (g_prof[i] != NULL && g_prof[i]->in_play != NULL && g_prof[i]->in_play()) {
            return 1;
        }
    }
    return 0;
}

static int interaction_now(void)
{
    uint64_t now;
    if (g_input_at == 0u) {
        return 0;
    }
    now = host_now_us();
    return present_interaction_rule(now > g_input_at ? now - g_input_at : 0u,
                                    g_int_wait && (g_mpend_any || g_mjobs > 0));
}

/* (MODERN-23's mpart_show, the pass's slices shown as composed in an interaction, went with MODERN-25 F2: a view is
 * shown whole at its pass's end) */
/* ---- MODERN-23 (end) ---- */

static uint64_t slept_us(void)
{
#if CIV_OBSERVER
    return w16q_host_slept_us();
#else
    return 0u;
#endif
}

/* the least time from a show to the next: the period, or more under the host clock (g_tick_gap) */
static uint64_t tick_gap(void)
{
    return host_clock() && g_tick_gap > (uint64_t)g_tick_period ? g_tick_gap : (uint64_t)g_tick_period;
}

/* a show (or a pass's slice) began at t0 (host time) and has ended: its cost decides the next one's earliest time,
 * twice the cost while the core had time to spare since the last (it slept at least as long), else four times */
static void budget_after(uint64_t t0)
{
    uint64_t t1;
    uint64_t cost;
    uint64_t s;
    if (!host_clock()) {
        return;
    }
    t1 = host_now_us();
    cost = t1 > t0 ? t1 - t0 : 0u;
    s = slept_us();
    g_tick_gap = cost * (s - g_slept_last >= cost ? 2u : 4u);
    if (g_tick_gap > 200000u) {
        g_tick_gap = 200000u;                   /* a whole redraw's cost: at most a fifth of a second without shows */
    }
    if (pmst_world_making() && g_tick_gap < 40000u) {
        g_tick_gap = 40000u;                    /* the Modern Birth while the world is made: 25 shows a second, as
                                                   the Windows graphics' Birth then (the world sooner) */
    }
    g_slept_last = s;
}

/* Modern's core frames are deferred: under the host clock (or the harness's --modern-defer), Modern visible over the
 * core's frame (not its startup screens, not the windowless canvas) */
static int mdefer(void)
{
    return (host_clock() || g_mdefer_force) && present_modern_active() && g_visible == PRESENT_PROFILE_WINDOWS &&
           !pmst_shown() && !pwl_showing() && g_view != NULL && g_layout_ready && vis()->shows_core_frame();
}

/* MODERN-45 (item 1, the user's windowed map clicks: present 600 to 750 ms against 225 to 480 ms windowless): a
 * deferred pass composed its jobs under the map layer too (the palette's, the damage's bands, the animated assets'
 * steps), which its end's layer put (layer_ex: pmap_overlay over the pass's rectangle) paints over whole: after a map
 * click the recentred view, 4.6 million client pixels composed (150 ms) and the core's thread waiting for the pool's
 * bands, before the put.  A job's frame rectangle less the layer's (cover_frame_ex without the last core frame's: the
 * end puts the layer over these pixels, compose_open's rule) is composed; the part left out is noted (g_mskip, frame;
 * g_mskip_h, client: in the pass's rectangle, so the layer is put over it and it is shown at the end, as before), the
 * other parts are the pass's next jobs (with the job's kind; in the press's response when the job was).  No room for
 * them (MPASS_MAX): the job as before.  The end's layer_ex composes g_mskip as before when the layer no longer holds
 * it, else the verify mode compares it (verify_skip, X stale 8).  An empty result: nothing to compose */
static SkipList g_mskip;                        /* the frame pixels left out (MODERN-45: under each rectangle) */
static PresentRect g_mskip_h;                   /* their client rectangles' box */

static PresentRect mjob_less_cover(const PresentFrame *f, const PresentRect *fr, unsigned due)
{
    PresentRect r = *fr;
#if CIV_OBSERVER
    PresentRect fcs[COVERS_MAX];
    PresentRect part[CUT_MAX];
    PresentRect hu;
    int nfc;
    int np;
    int k;
    int at = g_mjob_i;                          /* the next job's place (a tall job's rest: after them) */
    if (g_mjobs + CUT_MAX - 1 > MPASS_MAX) {
        return r;                               /* (no room for its parts: as before) */
    }
    nfc = covers_frame(f, fcs, 0);              /* MODERN-45: every rectangle of the layer */
    if (nfc <= 0) {
        return r;
    }
    memset(&hu, 0, sizeof hu);
    np = cover_cut(fr, fcs, nfc, part, &g_mskip, &hu, "mskip");
    if (present_rect_empty(&hu)) {
        return r;                               /* (nothing left out: the job whole) */
    }
    if (np > 1) {
        memmove(&g_mjob[at + np - 1], &g_mjob[at], (size_t)(g_mjobs - at) * sizeof g_mjob[0]);
        memmove(&g_mjob_due[at + np - 1], &g_mjob_due[at], (size_t)(g_mjobs - at) * sizeof g_mjob_due[0]);
        for (k = 1; k < np; k++) {
            g_mjob[at + k - 1] = part[k];
            g_mjob_due[at + k - 1] = (uint8_t)due;
        }
        g_mjobs += np - 1;
        if (g_mresp_n > 0) {
            g_mresp_n += np - 1;                /* (a job composed while a response is pending is the response's) */
        }
    }
    present_rect_union(&g_mskip_h, &hu);
    present_rect_union(&g_mout, &hu);
    present_rect_union(&g_hold, &hu);
    if (np == 0) {
        memset(&r, 0, sizeof r);
    } else {
        r = part[0];
    }
#else
    (void)f;
    (void)due;
#endif
    return r;
}

/* MODERN-45: before a pass's layer_ex (its end, its response's show): the pixels it left out under the layer (also
 * those of before a restart) into its rectangle out (the layer put over them, shown), and layer_ex's check of them
 * (g_lx_skip) */
static void mskip_take(PresentRect *out)
{
    if (g_mskip.n > 0) {
        present_rect_union(out, &g_mskip_h);
        g_lx_skip = g_mskip;
        memset(&g_mskip, 0, sizeof g_mskip);
        memset(&g_mskip_h, 0, sizeof g_mskip_h);
    }
}

static void mpass_clear(void)
{
    mpass_sync();                               /* MODERN-26: the compose begun ends first */
    memset(&g_mskip, 0, sizeof g_mskip);        /* MODERN-45 */
    memset(&g_mskip_h, 0, sizeof g_mskip_h);
    memset(&g_mpend, 0, sizeof g_mpend);
    g_mpend_any = 0;
    g_mjobs = 0;
    g_mjob_i = 0;
    memset(&g_mout, 0, sizeof g_mout);
    g_mclient = 0;
    g_mdue = 0;
    g_mdue_us = 0u;
    g_mpass_dmg = 0;                            /* MODERN-23 */
    g_mresp_n = 0;
    memset(&g_mpart, 0, sizeof g_mpart);        /* MODERN-25: a cleared pass's slices never shown (MR-01) */
    memset(&g_hold, 0, sizeof g_hold);          /* (everything is composed and shown now) */
    memset(&g_mfr, 0, sizeof g_mfr);
    memset(&g_mchg, 0, sizeof g_mchg);
    memset(&g_mown, 0, sizeof g_mown);
    memset(&g_mforce, 0, sizeof g_mforce);      /* MODERN-28 (everything composed again by the caller) */
    memset(&g_mforced, 0, sizeof g_mforced);
    g_mrestart = 0;
    g_shift_pend = 0;                           /* MODERN-40 */
    g_mpass_shift = 0;
}

/* MODERN-23: in an interaction the memo's jobs over the damage (the response) first, the others after them in their
 * order (a stable partition; each job a rectangle composed by itself, in any order); their count when others follow
 * (mpass_run shows them by themselves first), else 0.  After the memo forgot everything (a menu or a dialog came or
 * went: every pixel may depend on it) the next pass's jobs are the whole view: 1.5 s at 2560 x 1600, before the
 * menu's own pixels were shown. */
int present_jobs_response_first(PresentRect *jobs, int n, const PresentRect *r)
{
    int k;
    int a = 0;
    if (jobs == NULL || r == NULL || n <= 0) {
        return 0;
    }
    for (k = 0; k < n; k++) {
        const PresentRect j = jobs[k];
        if (j.l < r->r && r->l < j.r && j.t < r->b && r->t < j.b) {
            if (k != a) {
                /* in place, stable: the others between move one place on (at most MPASS_MAX jobs) */
                memmove(&jobs[a + 1], &jobs[a], (size_t)(k - a) * sizeof jobs[0]);
                jobs[a] = j;
            }
            a++;
        }
    }
    return a < n ? a : 0;
}

static int mjobs_resp_first(const PresentRect *r)
{
    return present_jobs_response_first(g_mjob, g_mjobs, r);
}

/* MODERN-23: the press's response drawn (the core's frames after it) while a pass begun before it is in progress (after
 * a menu came or went the next palette pass is the whole view: 1.2 to 1.8 s at 2560 x 1600, the menu's closing waited
 * behind it): the pending damage's bands before the pass's remaining jobs, shown by themselves (mpass_run), then the
 * pass goes on.  The damage stays pending: the next pass applies the memo's rules to it as usual (the bands' compose
 * has applied its forgetting, so their pixels are not composed again unless the memo cannot tell).  Each job composes
 * its rectangle from the current frame, in any order: only the order of the composes changes.  Damage up to a quarter
 * of the frame (a menu, a dialog, a unit's move). */
static void mpass_preempt(const PresentFrame *f)
{
    PresentRect r = g_mpend;
    int nb;
    int left = g_mjobs - g_mjob_i;
    int k;
    g_int_pre = g_int_gen;                      /* once a press */
    if (g_mclient) {
        return;                                 /* MODERN-25 (F2): a new layout's view: shown whole at its end */
    }
    /* MODERN-25 (F2): the response's bands cover the pass's own changes too (a menu closed, the next one opened: the
     * pass a whole view after the memo forgot everything, its changed pixels the old menu's): shown by themselves they
     * show every changed pixel of the frame at once, an atomic view.  The pass's own changes large (a scroll): after
     * the pass, which begins again over the response's changes where it composed (mpass_restart) */
    present_rect_union(&r, &g_mown);
    present_rect_clip(&r, f->w, f->h);
    if (present_rect_empty(&r) || left <= 0 ||
        (int64_t)(r.r - r.l) * (int64_t)(r.b - r.t) * 4 > (int64_t)f->w * (int64_t)f->h) {
        /* a large response (a scroll, the city screen): after the pass as before; its frames' later non-local changes
         * make the next pass compose the damage again, the map twice a scroll (measured: 1.3 s to 2.3 s at 1920) */
        return;
    }
    nb = (int)((r.b - r.t + MPASS_BAND - 1) / MPASS_BAND);
    if (nb + left > MPASS_MAX) {
        return;                                 /* (not reached: a frame of 4096 rows at most here) */
    }
    memmove(&g_mjob[nb], &g_mjob[g_mjob_i], (size_t)left * sizeof g_mjob[0]);
    memmove(&g_mjob_due[nb], &g_mjob_due[g_mjob_i], (size_t)left * sizeof g_mjob_due[0]);
    for (k = 0; k < nb; k++) {
        PresentRect b = r;
        b.t = r.t + k * MPASS_BAND;
        b.b = b.t + MPASS_BAND < r.b ? b.t + MPASS_BAND : r.b;
        g_mjob[k] = b;
        g_mjob_due[k] = 0u;
    }
    g_mjob_i = 0;
    g_mjobs = nb + left;
    g_mresp_n = nb;
    present_rect_union(&g_mown, &g_mchg);       /* MODERN-25: the response's changes are the pass's own now (its */
    memset(&g_mchg, 0, sizeof g_mchg);          /* bands compose them from the frame now: not begun again for them) */
    g_mpass_gen = g_core_gen;                   /* the response's frames: shown with the bands */
    g_mpass_core = g_core_gen;
    g_mpass_dmg = 1;
}

/* a new pass over the deferred damage: the pixels the changes can alter (pmod_pal_jobs), else the damage in bands of
 * MPASS_BAND frame rows */
static int mdue_add(const PresentFrame *f);

static void mpass_begin(const PresentFrame *f)
{
    PresentRect r = g_mpend;
    PresentRect force = g_mforce;               /* MODERN-28: a changed style overlay's pixels (overlays(), mforce) */
    int n;
    memset(&g_mforce, 0, sizeof g_mforce);
    memset(&g_mforced, 0, sizeof g_mforced);
    present_rect_clip(&force, f->w, f->h);
    g_mpass_gen = g_core_gen;                   /* MODERN-23: every damage so far is this pass's */
    g_vseq = vseq();                 /* MODERN-27 (the verify mode) */
    g_mpass_dmg = 1;
    g_mpass_core = g_core_gen;
    g_mresp_n = 0;
    memset(&g_mfr, 0, sizeof g_mfr);            /* MODERN-25 */
    g_mown = g_mchg;
    memset(&g_mchg, 0, sizeof g_mchg);
    memset(&g_mpart, 0, sizeof g_mpart);
    memset(&g_mpend, 0, sizeof g_mpend);
    g_mpend_any = 0;
    if (pop_opt() || pop_xf_on(&g_popc)) {
        pop_target(&g_pop_pass);                /* MODERN-47: the popups of the state this pass composes */
        g_pop_passv = 1;
    }
    memset(&g_mout, 0, sizeof g_mout);
    g_mjob_i = 0;
    g_mjobs = 0;
    memset(g_mjob_due, 0, sizeof g_mjob_due);
    g_mdue = 0;
    g_mdue_us = 0u;
    g_mpass_shift = g_shift_pend;               /* MODERN-40 */
    present_rect_clip(&r, f->w, f->h);
    if (present_rect_empty(&r)) {
        return;
    }
    ptrace_note("pass-begin", r.l, r.t, r.r, r.b);   /* MODERN-25: the present trace */
    /* the jobs the memo's rules give, unless the client is whole again (the classic picture under all of it) */
    pmod_pal_jobs_tall(g_mpass_shift);         /* MODERN-40 */
    n = g_mclient ? -1 : pmod_pal_jobs(f, g_cw, g_ch, &g_scaler.L, host_clock(), g_mjob, MPASS_MAX);
    pmod_pal_jobs_tall(0);
    if (n >= 0) {
        g_mjobs = n;
        if (g_interact && host_clock() && g_int_wait) {
            g_mresp_n = mjobs_resp_first(&r);   /* MODERN-23: the player first */
        }
        if (!mjobs_insert(0, &force)) {
            /* MODERN-28: no room for them: the damage in bands (it holds them) */
            n = -1;
            g_mjobs = 0;
            g_mresp_n = 0;
            memset(&g_mforced, 0, sizeof g_mforced);
        }
    }
    if (n >= 0) {
        int nd;
        nd = mdue_add(f);                       /* MODERN-18 (play): the steps due after the damage, as layer's */
        if (ptrace_on) {
            ptrace_note("jobs", n, nd, g_mresp_n, g_interact);   /* MODERN-27: the present trace */
        }
        return;
    }
    if (!g_mclient) {
        /* MODERN-43: a palette step's damage holds only its changed pixels (pal_step_damage): the pixels depending on
         * the palette otherwise, and a pixel around */
        PresentRect pr;
        int k = pmod_wl_pal_rect(f, g_cw, g_ch, &g_scaler.L, host_clock(), NULL, &pr);
        if (k < 0) {
            r.l = 0;
            r.t = 0;
            r.r = f->w;
            r.b = f->h;
        } else if (k > 0) {
            r.l -= 1;
            r.t -= 1;
            r.r += 1;
            r.b += 1;
            present_rect_clip(&r, f->w, f->h);
            present_rect_union(&r, &pr);
        }
    }
    if (r.l == 0 && r.t == 0 && r.r == f->w && r.b == f->h) {
        pmod_pass_whole();                      /* the whole frame: the animated terrain's entries afresh */
    }
    {
        PresentRect dmg = r;
        int nl;
        for (n = 0; r.t < r.b; r.t += MPASS_BAND) {
            PresentRect b = r;
            if (n == MPASS_MAX) {
                g_mjob[n - 1].b = r.b;          /* not reached at MPASS_BAND rows (8192 frame rows) */
                break;
            }
            b.b = r.t + MPASS_BAND < r.b ? r.t + MPASS_BAND : r.b;
            g_mjob[n++] = b;
        }
        /* MODERN-38: the local changes pending, the pixels they alter outside the damage (after a change that forgot
         * the whole memo the first compose drops them: the city window closed, the status panel's bevel left dark) */
        nl = g_mclient ? 0 : pmod_lr_jobs(f, g_cw, g_ch, &g_scaler.L, &dmg, &g_mjob[n], MPASS_MAX - 32 - n);
        if (nl > 0 && ptrace_on) {
            ptrace_note("lr-jobs", nl, g_mjob[n].t, g_mjob[n + nl - 1].b, 0);
        }
        n += nl > 0 ? nl : 0;
    }
    g_mjobs = n;
    present_rect_union(&g_mforced, &force);     /* MODERN-28: the bands hold them (forced again after a restart) */
    mdue_add(f);                                /* MODERN-18 (play): the steps due after the damage, as layer's */
}

/* MODERN-18 (play): the animated assets' step (and the footprints of covers that came or went) as jobs of a pass,
 * after the damage's jobs (as layer composes them after the damage), composed in the budget's slices and shown with
 * the pass, not in one compose at a tick (70 to 130 ms on a map full of cities: the core stood still that long
 * several times a second); appended to g_mjob when there is room for all of them, the count */
static int mdue_add(const PresentFrame *f)
{
    PresentRect fr[PMOD_DUE_MAX];
    int n;
    int from;
    int k;
    int room = MPASS_MAX - g_mjobs;             /* MODERN-28: the steps' rectangles in the room left (joined to fit) */
    if (room < 32) {
        return 0;                               /* (not reached: the bands and the jobs stay far below) */
    }
    n = pmod_take_due_n(&g_scaler.L, f, g_mod_now, fr, room < PMOD_DUE_MAX ? room : PMOD_DUE_MAX);
    from = pmod_due_from();
    for (k = 0; k < n; k++) {
        g_mjob[g_mjobs + k] = fr[k];
        g_mjob_due[g_mjobs + k] = (uint8_t)(k >= from ? 2u : 1u);
    }
    if (n > 0) {
        g_mjobs += n;
        g_mdue = 1;
    }
    return n > 0 ? n : 0;
}

/* MODERN-18 (play): the steps due as a pass of their own (no damage pending); 1 when it began */
static int mdue_begin(const PresentFrame *f)
{
    g_mpass_gen = g_shown_gen;                  /* MODERN-23: no damage of its own */
    g_vseq = vseq();                 /* MODERN-27 (the verify mode) */
    g_mpass_dmg = 0;
    g_mresp_n = 0;
    memset(&g_mfr, 0, sizeof g_mfr);            /* MODERN-25: the changes from now (mpass_restart) */
    memset(&g_mchg, 0, sizeof g_mchg);
    memset(&g_mpart, 0, sizeof g_mpart);
    memset(&g_mout, 0, sizeof g_mout);
    memset(g_mjob_due, 0, sizeof g_mjob_due);
    g_mjobs = 0;
    g_mjob_i = 0;
    g_mdue = 0;
    g_mdue_us = 0u;
    return mdue_add(f) > 0;
}

/* MODERN-25 (F2): a pass over the core's damage runs its slices back to back as in an interaction (MODERN-23), not
 * at the budget's gaps: the window shows its view only at its end (g_hold), so a gap only delays the whole view */
static int mpass_paints(void);

static int mpass_fast(void)
{
    return host_clock() && (g_interact || (g_mpass_dmg && mpass_paints()));
}

/* MODERN-26 (the idle CPU: 53 to 66 % on VICTORY.SAV after MODERN-25 against MODERN-23's 43 to 44 %): the pass (or the
 * damage pending) changes more than the colours: a new layout's whole view, or frame pixels whose indices changed (a
 * unit, a menu, a scroll: g_mown, g_mchg). A pass of the palette's steps alone (the colour cycling, about five a second,
 * changes no index) keeps the budget's gaps as before MODERN-25, so that its frames coalesce into fewer passes */
static int mpass_paints(void)
{
    return g_mclient || !present_rect_empty(&g_mown) || !present_rect_empty(&g_mchg);
}

/* MODERN-25: the frame rows one compose of a pass takes: MPASS_SLICE on one thread; with the compose's bands on
 * several threads (MODERN-24, pmod_comp.c compose_body: a band is whole screen tile rows, 8 frame rows each, of about
 * PAR_BAND_PX client pixels) two tile rows per thread, so that every thread has bands to take (MPASS_SLICE times half
 * the threads gave 2 or 3 bands a compose: the pool mostly idle).  The pass shows its view when it ends (g_hold), so
 * fewer, larger composes delay nothing on the window; half of it in an interaction */
static int32_t mpass_cut(void)
{
    int n = host_par_threads();
    int32_t cut = n > 1 ? (int32_t)(16 * (n > 32 ? 32 : n)) : MPASS_SLICE;
    return g_interact && host_clock() ? (cut / 2 > 1 ? cut / 2 : 1) : cut;
}

/* MODERN-25 (F2): the pass begun again when the core's picture changed where it composed (its pixels from the frame
 * before): its jobs left and what it composed become damage again (the memo keeps the pixels that did not change),
 * the pixels it holds stay held; 1 when it did.  A pass of the animation's steps alone (mdue_begin) too: its jobs
 * compose from the newer frame once it came (a scroll under the water's step: the step's squares of the new view among
 * the old), so it becomes a pass over the damage */
static int mpass_restart(void)
{
    PresentRect rest;
    int k;
    if (g_mjobs == 0 || g_mrestart >= MPASS_RESTARTS || present_rect_empty(&g_mchg) ||
        present_rect_empty(&g_mfr) || g_mchg.l >= g_mfr.r || g_mfr.l >= g_mchg.r || g_mchg.t >= g_mfr.b ||
        g_mfr.t >= g_mchg.b) {
        return 0;
    }
    rest = g_mfr;
    for (k = g_mjob_i; k < g_mjobs; k++) {
        present_rect_union(&rest, &g_mjob[k]);
    }
    present_rect_union(&g_mpend, &rest);
    present_rect_union(&g_mchg, &g_mown);       /* the next beginning's own changes: these and the new */
    memset(&g_mown, 0, sizeof g_mown);
    present_rect_union(&g_mforce, &g_mforced);  /* MODERN-28: a changed overlay's pixels, composed again by that one */
    memset(&g_mforced, 0, sizeof g_mforced);
    g_mpend_any = 1;
    g_mjobs = 0;
    g_mjob_i = 0;
    g_mresp_n = 0;
    memset(&g_mout, 0, sizeof g_mout);
    g_mrestart++;
    ptrace_note("pass-restart", g_mchg.l, g_mchg.t, g_mchg.r, g_mchg.b);   /* (the present trace) */
    return 1;
}

/* MODERN-26: the end of the pass's compose begun on the pool (pmod_compose_take waits for its bands when they still
 * run): what mpass_run does after pmod_compose */
static void mpass_absorb(void)
{
    PresentRect o2;
    uint64_t w0 = 0u;
    int took;
    int32_t rest = -1;
    if (!g_mas.on) {
        return;
    }
    g_mas.on = 0;
    if (pspeed_on && !g_in_tick && pmod_compose_busy()) {
        w0 = host_now_us();                     /* the speed log's W line: the core's thread waits for the bands */
    }
    /* MODERN-27 (item 5): its bands not yet begun left out (the core's frame, probe or event waits only for those
     * that run): their rows the job's again, first, composed from the frame then as every job */
    pmod_compose_stop(&rest);
    took = pmod_compose_take(&o2);
    if (took && rest >= 0 && rest < g_mas.fr.b) {
        PresentRect rr = g_mas.fr;
        rr.t = rest > rr.t ? rest : rr.t;
        if (g_mjob_i > 0) {
            g_mjob_i--;                         /* the compose's own place (its jobs taken) */
        } else if (g_mjobs < MPASS_MAX) {
            memmove(&g_mjob[1], &g_mjob[0], (size_t)g_mjobs * sizeof g_mjob[0]);
            memmove(&g_mjob_due[1], &g_mjob_due[0], (size_t)g_mjobs * sizeof g_mjob_due[0]);
            g_mjobs++;
            g_mresp_n += g_mresp_n > 0 ? 1 : 0;
        } else {
            rr.t = rr.b;                        /* (not reached: a job was taken for the compose) */
        }
        if (rr.t < rr.b) {
            g_mjob[g_mjob_i] = rr;
            g_mjob_due[g_mjob_i] = (uint8_t)g_mas.due;
            if (g_mjobs <= g_mjob_i) {
                g_mjobs = g_mjob_i + 1;
            }
        }
        if (ptrace_on) {
            ptrace_note("stop", rr.l, rr.t, rr.r, rr.b);   /* the present trace */
        }
    }
    if (w0 != 0u) {
        pspeed_pool_wait(w0);
    }
    if (!took) {
        pmod_due_step(0);
        return;
    }
    pmod_due_step(0);
    if (ptrace_on && present_modern_active()) {
        const PmodCompStats *s1 = pmod_comp_stats();
        ptrace_composed(&g_scaler.L, rest >= 0 ? &o2 : &g_mas.tc, g_mas.tgen);   /* as tr_compose notes a compose */
        ptrace_note("comp", (int32_t)(s1->fallback - g_mas.ts0.fallback),
                    (int32_t)(s1->unverified - g_mas.ts0.unverified), (int32_t)(s1->drawn - g_mas.ts0.drawn),
                    (int32_t)(s1->reused - g_mas.ts0.reused));
    }
    g_ov_pass = 1;                              /* MODERN-28 */
    overlays(g_mas.f, &o2);
    g_ov_pass = 0;
    present_rect_union(&g_mout, &o2);
    present_rect_union(&g_hold, &o2);           /* MODERN-25: shown at the pass's end */
    if (g_interact && host_clock() && !layer_shown()) {
        present_rect_union(&g_mpart, &o2);       /* MODERN-23: shown at this tick's end */
    }
    if (g_mas.due != 0u) {
        g_mdue_us += host_now_us() - g_mas.c0;  /* MODERN-18: the steps' own composing (pmod_due_paced_cost) */
    }
}

/* MODERN-27 (item 5): the most frame rows of a job fw frame pixels wide one compose on the pool takes: its bands about
 * MPASS_POOL_US (a core's probe or frame waits for them at most that long; one round of bands on the pool's threads,
 * not a fraction of them), never more than cut */
static int32_t mpass_pool_cut(int32_t cut, int32_t fw)
{
    return pmod_compose_cut(&g_scaler.L, fw, cut, MPASS_POOL_US);
}

/* MODERN-27: the most frame rows of an animation step's job fw frame pixels wide composed in the tick (mpass_run):
 * about MPASS_STEP_PX client pixels, its bands on the pool's threads with the core's (pmod_compose_small_par), so
 * that a step's job whose pixels are not in the memo yet (after a switch: the first composites, the pack's decodes;
 * 46 to 77 ms in one compose of the pool's size, 40 to 79 ms in one of this size on the core's thread alone) keeps
 * its tick short; kept by the memo, a fraction of a millisecond */
#define MPASS_STEP_PX 65536.0
static int32_t mpass_step_cut(int32_t fw)
{
    const PresentLayout *L = &g_scaler.L;
    double row;
    double r;
    if (fw <= 0 || L->w <= 0 || L->h <= 0 || L->sw <= 0 || L->sh <= 0) {
        return 1;
    }
    row = (double)fw * L->sw / L->w * ((double)L->sh / L->h);   /* a frame row's client pixels */
    r = MPASS_STEP_PX / (row < 1.0 ? 1.0 : row);
    return r < 1.0 ? 1 : r > 65536.0 ? 65536 : (int32_t)r;
}

/* the most frame rows of a job's compose: an animation step's in the tick (sd), else on the pool (MPASS_POOL_US) or,
 * outside the host clock, cut */
static int32_t mpass_job_cut(int sd, uint64_t budget, int32_t cut, int32_t fw)
{
    return sd ? mpass_step_cut(fw) : budget != UINT64_MAX ? mpass_pool_cut(cut, fw) : cut;
}

/* the pass's next slice (all of it when `all` or outside the host clock): 1 when the pass ended and was shown */
static int mpass_run(uint64_t tnow, int all)
{
    const PresentFrame *f;
    uint64_t t0 = host_now_us();
    uint64_t budget;
    PresentRect out;
    int did = 0;
    /* MODERN-23: a job's piece in an interaction half as tall (a compose of 4 frame rows across the map is about
     * 11 ms at 1920 x 1440, 15 ms at 2560 x 1600: the slice's input wait); MODERN-25: by the pool's threads */
    int32_t cut = mpass_cut();
    if (!mdefer()) {
        mpass_clear();
        return 0;
    }
    if (g_mas.on) {
        if (!all && pmod_compose_busy()) {
            return 0;                           /* MODERN-26: the pool still composes */
        }
        mpass_absorb();
    }
    f = shown();
    if (g_mjobs > 0 && !all) {
        (void)mpass_restart();                  /* MODERN-25: the picture changed where the pass composed */
    }
    if (g_mjobs == 0) {
        mpass_begin(f);
        if (g_mjobs == 0) {
            if (g_mpass_dmg) {
                /* MODERN-23: damage that changes no composed pixel (the memo's rules: no job): its frames are on the
                 * window as they are (the speed log's frames only: the press's visible response may come in a later
                 * frame, so the interaction still waits for it) */
                g_mpass_dmg = 0;
                g_show_pass = 1;
                shown_gen(PRESENT_SHOW_NONE);
                g_show_pass = 0;
            }
            return 0;
        }
        if (g_interact && host_clock() && host_now_us() - t0 >= PRESENT_INTERACT_SLICE_US / 2u) {
            /* MODERN-23: the player first: the job search (and the instances it built) took half a slice; the first
             * slice at the next tick, after the input waiting meanwhile */
            g_int_gap = 0u;
            g_pass_slept = slept_us();
            g_tick_last = tnow;
            return 0;
        }
    } else if (g_mresp_n == 0 && g_mjob_i < g_mjobs && g_interact && host_clock() && g_int_wait && g_mpend_any &&
               g_int_pre != g_int_gen && (int32_t)(g_core_gen - g_int_gen) > 0 &&
               (int32_t)(g_mpass_core - g_int_gen) <= 0) {
        mpass_preempt(f);                       /* MODERN-23: the press's response before the pass begun before it */
    }
    /* a slice of about 6 ms while the core is busy, 14 ms while it has time to spare (budget_after's measure; with
     * the pass's own steps around it a tick stays under about 40 ms) */
    budget = all || !host_clock() ? UINT64_MAX : (slept_us() - g_slept_last >= 6000u ? 14000u : 6000u);
    if (budget != UINT64_MAX && mpass_fast()) {   /* MODERN-25: also a pass over damage outside an interaction */
        budget = PRESENT_INTERACT_SLICE_US;     /* MODERN-23: the player first: input waits at most about this */
    }
    while (g_mjob_i < g_mjobs) {
        PresentRect o2;
        PresentRect fr = g_mjob[g_mjob_i];
        unsigned due = g_mjob_due[g_mjob_i];   /* MODERN-18: a step pass's job */
        /* MODERN-27: an animation step's job outside an interaction (the assets' rectangles, the covers') is composed
         * in the tick (below), in pieces of about MPASS_STEP_PX client pixels: mostly kept by the memo.  Begun on the
         * pool, each was a tick and the budget's gap of its own (a step of 14 jobs about 0.6 s), and the terrain's
         * steps waited for the pass (4 a second at 2560 x 1600 against MODERN-26's 6) */
        int sd = budget != UINT64_MAX && target() != g_view && due != 0u && !g_interact;
        uint64_t c0;
        if (g_mresp_n > 0 && g_mjob_i >= g_mresp_n) {
            break;                              /* MODERN-23: the press's response composed: shown by itself first */
        }
        c0 = host_now_us();
        if (budget != UINT64_MAX && did && c0 - t0 + g_mslice_us > budget) {
            break;                              /* the next compose would overrun the slice: after the gap */
        }
        if (fr.b - fr.t > mpass_job_cut(sd, budget, cut, fr.r - fr.l)) {
            /* a tall job in pieces, each a compose of its own (MODERN-27: on the pool, about MPASS_POOL_US) */
            fr.b = fr.t + mpass_job_cut(sd, budget, cut, fr.r - fr.l);
            g_mjob[g_mjob_i].t = fr.b;
        } else {
            /* the jobs' own area joined so far (not the union's: the union's slack would grow with every join) */
            int64_t acc = (int64_t)(fr.r - fr.l) * (fr.b - fr.t);
            /* MODERN-27: an interaction's pass joins up to 8 times its jobs' pixels (the rest as the memo keeps it, a
             * fraction of a drawn pixel's cost; one compose on the pool's threads instead of a tile row's strips one
             * after another: the scroll's edges, a menu, a window), any other a quarter more (idle: the blink's and
             * the animated assets' small jobs stay small, composed many to a slice; joined, each was a compose on the
             * pool and a slice of its own, the pass several times longer and the terrain's steps fewer) */
            int64_t jn = g_interact && !g_mpass_shift ? 8 : 5;   /* MODERN-40: a scroll shift's pass a quarter */
            int64_t jd = g_interact && !g_mpass_shift ? 1 : 4;
            g_mjob_i++;
            /* MODERN-25: the next jobs of the same kind joined while they meet this one's rows and their union is
             * mostly theirs, at most a quarter more than the jobs' own pixels (a whole view's bands, a palette pass's
             * runs of tiles): one compose, its rows on the pool's threads.  A pixel of the union no job named is
             * composed again as the memo keeps it (the same pixel, or the frame's newer one) */
            while (g_mjob_i < g_mjobs && (g_mresp_n == 0 || g_mjob_i < g_mresp_n) &&
                   g_mjob_due[g_mjob_i] == due) {
                PresentRect nx = g_mjob[g_mjob_i];
                PresentRect u = fr;
                int64_t a1 = (int64_t)(nx.r - nx.l) * (nx.b - nx.t);
                present_rect_union(&u, &nx);
                if (nx.t > fr.b || nx.b < fr.t || u.b - u.t > mpass_job_cut(sd, budget, cut, u.r - u.l) ||
                    (int64_t)(u.r - u.l) * (u.b - u.t) * jd > (acc + a1) * jn) {
                    break;
                }
                fr = u;
                acc += a1;
                g_mjob_i++;
            }
        }
        present_rect_clip(&fr, f->w, f->h);
        if (!present_rect_empty(&fr)) {
            fr = mjob_less_cover(f, &fr, due);  /* MODERN-45 (item 1) */
        }
        if (!present_rect_empty(&fr)) {
            uint64_t c;
            PresentRect tc;
            PmodCompStats ts0;
            int on = 0;
            if (ptrace_on) {
                ptrace_note(due == 0u ? "job0" : due == 1u ? "job1" : "job2", fr.l, fr.t, fr.r, fr.b);  /* MODERN-27 */
            }
            pmod_due_step(due == 2u);           /* MODERN-18: an asset step's: the terrain steps' pixels kept */
            ts0 = *pmod_comp_stats();
            if (budget == UINT64_MAX || target() == g_view || sd) {   /* MODERN-27: sd, an animation step's job */
                present_scale(&g_scaler, f->px, target(), &fr, &o2);
                pmod_compose_small_par(sd);
                pmod_compose(f, target(), g_cw, g_ch, &g_scaler.L, &o2);
                pmod_compose_small_par(0);
            } else {
                /* MODERN-27 (item 5): its rows scaled in its bands (the rows of those a stop leaves out stay as
                 * the window's composite was, as the memo knows them) */
                on = pmod_compose_start_scaled(f, target(), g_cw, g_ch, &g_scaler, &fr, &o2);
            }
            tc = o2;
            if (on) {
                /* MODERN-26: its bands on the pool: this tick ends; its end at the tick after they returned */
                g_mas.on = 1;
                g_mas.due = due;
                g_mas.c0 = c0;
                g_mas.f = f;
                g_mas.fr = fr;
                g_mas.tc = tc;
                g_mas.tgen = g_core_gen;
                g_mas.ts0 = ts0;
                present_rect_union(&g_mfr, &fr);
                g_int_gap = 0u;
                g_pass_slept = slept_us();
                g_tick_last = tnow;
                return 0;
            }
            /* MODERN-27: else pmod_compose_start composed it here (a job too small for the pool), once: a second
             * compose over its pixels would blend a translucent art over the first one's (darker each time) */
            if (ptrace_on && present_modern_active()) {
                const PmodCompStats *s1 = pmod_comp_stats();
                ptrace_composed(&g_scaler.L, &tc, g_core_gen);   /* the present trace, as tr_compose notes one */
                ptrace_note("comp", (int32_t)(s1->fallback - ts0.fallback),
                            (int32_t)(s1->unverified - ts0.unverified), (int32_t)(s1->drawn - ts0.drawn),
                            (int32_t)(s1->reused - ts0.reused));
            }
            pmod_due_step(0);
            g_ov_pass = 1;                      /* MODERN-28 */
            overlays(f, &o2);
            g_ov_pass = 0;
            present_rect_union(&g_mout, &o2);
            present_rect_union(&g_hold, &o2);   /* MODERN-25: shown at the pass's end */
            present_rect_union(&g_mfr, &fr);    /* MODERN-25: composed from the frame now */
            if (g_interact && host_clock() && !layer_shown()) {
                present_rect_union(&g_mpart, &o2);   /* MODERN-23: shown at this tick's end */
            }
            c = host_now_us() - c0;
            g_mslice_us = (3u * g_mslice_us + c) / 4u;
            if (due != 0u) {
                g_mdue_us += c;                 /* MODERN-18: the steps' own composing (pmod_due_paced_cost) */
            }
            did = 1;
        }
        if (budget != UINT64_MAX && host_now_us() - t0 >= budget) {
            break;
        }
    }
    if (g_mresp_n > 0 && g_mjob_i >= g_mresp_n && g_mjob_i < g_mjobs) {
        /* MODERN-23: the jobs over the press's damage done: shown now as a pass of their own (the press answered);
         * the rest of the view goes on as the pass's remainder from the next slice */
        PresentRect outa = g_mout;
        g_mresp_n = 0;
        memset(&g_mout, 0, sizeof g_mout);
        memset(&g_mpart, 0, sizeof g_mpart);
        mskip_take(&outa);                      /* MODERN-45 */
        layer_ex(f, &outa, 0);
        if (g_mpass_dmg && g_int_wait && (int32_t)(g_mpass_core - g_int_gen) > 0) {
            g_int_wait = 0;
        }
        g_mpart_at = tnow;
        g_show_pass = 1;
        g_show_resp = 1;                        /* MODERN-25: the trace's source */
        if (!present_rect_empty(&outa)) {
            show(PRESENT_SHOW_TICK, &outa, f);
        }
        g_show_resp = 0;
        g_show_pass = 0;
        g_int_gap = 0u;
        g_pass_slept = slept_us();
        g_tick_last = tnow;
        return 0;
    }
    if (g_mjob_i < g_mjobs && mpass_fast()) {
        /* MODERN-23: the player first: the next slice at the next tick while the core has time to spare (it slept the
         * slice's cost since the last), else after the slice's own cost (half the time each); MODERN-25: the slices
         * are not shown before the pass's end (g_hold: the window shows a view whole or not at all) */
        uint64_t c = host_now_us() - t0;
        g_int_gap = slept_us() - g_pass_slept >= c ? 0u : c;
        g_pass_slept = slept_us();
        g_tick_last = tnow;
        return 0;
    }
    if (g_mjob_i < g_mjobs) {
        g_tick_last = tnow;                     /* the next slice after the budget's gap */
        budget_after(t0);
        if (host_clock() && slept_us() - g_pass_slept >= g_tick_gap / 2u) {
            /* MODERN-18 (the switch): the core waits (it slept at least the slice's cost since the last): the next
             * slice after as long as this one took, not twice, so a whole view is done in about twice its composing */
            g_tick_gap /= 2u;
        }
        g_pass_slept = slept_us();
        return 0;
    }
    if (!all && mpass_restart()) {
        g_tick_last = tnow;                     /* MODERN-25: not shown: composed again from the newer picture */
        return 0;
    }
    g_mrestart = 0;
    memset(&g_mforced, 0, sizeof g_mforced);    /* MODERN-28: composed, the pass shown */
    g_shift_pend = 0;                           /* MODERN-40: the shift's pass shown */
    g_mpass_shift = 0;
    g_lhold_pass = 0;                           /* MODERN-26: the hold's whole view shown now */
    memset(&g_mown, 0, sizeof g_mown);          /* MODERN-25: shown now */
    out = g_mout;
    if (g_mclient) {
        out.l = 0;                              /* a new layout: its borders too */
        out.t = 0;
        out.r = g_cw;
        out.b = g_ch;
        g_mclient = 0;
    }
    g_mjobs = 0;
    g_mjob_i = 0;
    memset(&g_mout, 0, sizeof g_mout);
    mskip_take(&out);                           /* MODERN-45 */
    if (g_mdue) {
        /* MODERN-18 (play): the next asset step at least four times its composing later (its slices', not the gaps
         * between them) */
        pmod_due_paced_cost(g_mdue_us);
        g_mdue = 0;
        g_mdue_us = 0u;
    }
    layer_ex(f, &out, 0);
    memset(&g_mpart, 0, sizeof g_mpart);        /* MODERN-23: the pass's own show has all of it */
    if (g_mpass_dmg && g_int_wait && (int32_t)(g_mpass_core - g_int_gen) > 0) {
        g_int_wait = 0;                         /* the latest press's response shown (a pass begun before its
                                                   response leaves it waiting: the next pass holds it) */
    }
    g_mpass_dmg = 0;
    g_mpart_at = tnow;
    g_show_pass = 1;                            /* MODERN-23: the speed log's frames */
    present_rect_union(&out, &g_hold);          /* MODERN-25: every pixel the pass held */
    verify_pass(f);                             /* MODERN-27: the verify mode only */
    if (!present_rect_empty(&out)) {
        show(PRESENT_SHOW_TICK, &out, f);
    } else {
        shown_gen(PRESENT_SHOW_NONE);           /* nothing to show: its generations are as shown */
    }
    memset(&g_hold, 0, sizeof g_hold);
    g_show_pass = 0;
    g_tick_last = tnow;
    budget_after(t0);
    return 1;
}

int present_show_due(void)
{
    return g_show_due;
}

void present_set_modern_defer(int on)
{
    g_mdefer_force = on != 0;
    if (!g_mdefer_force && !host_clock()) {
        present_flush_modern();
    }
}

void present_flush_modern(void)
{
    int k;
    /* MODERN-18: a step pass in progress first, then the damage pending (at most a few passes) */
    for (k = 0; k < 4 && (g_mpend_any || g_mjobs > 0); k++) {
        if (!mpass_run(g_tick_last, 1)) {
            break;
        }
    }
}
/* ---- MODERN-18 (end) ---- */

/* ---- PERF-68 (begin): the damage check (pspeed.h PSC_*; a test aid, off unless the back end opened its file) ----
 * After a show the presentation's kept pictures are compared with the same pictures computed whole: the windowless
 * canvas (pwl_check), the drawing against the visible frame scaled whole, and the window's picture against the drawing
 * through the chosen filters; at a core frame the Windows frame against the virtual screen converted whole (the DOS
 * composition's is pdos_compose.c's, the surface's the back end's).  Its own buffers only: nothing shown or kept
 * changes (the speed log's scale= counts its whole scale).  Left out and counted as such: Modern's composite (its own
 * verify mode, present_verify_on), the layout hold, a popup or tool window magnified (the popup layer's copy), and
 * the map layer's rectangles (the layer's pixels lie over the scaled frame there). */
static uint32_t *g_dck[3];                      /* the frame scaled whole, the filters' picture, their middle picture */
static size_t g_dck_n[3];

static uint32_t *dck_buf(int k, size_t n)
{
    if (g_dck_n[k] != n) {
        host_free(g_dck[k]);
        g_dck[k] = n > 0u ? (uint32_t *)host_alloc(n * sizeof(uint32_t)) : NULL;
        g_dck_n[k] = g_dck[k] != NULL ? n : 0u;
    }
    return g_dck[k];
}

/* the pixels of a and b (rows `stride` apart) that differ inside r but outside the nex rectangles ex: their count
 * added to *nd, their bounding rectangle united into *box, the pixels compared added to *npx */
static void dck_cmp(const uint32_t *a, const uint32_t *b, int32_t stride, const PresentRect *r, const PresentRect *ex,
                    int nex, uint64_t *nd, uint64_t *npx, PresentRect *box)
{
    int32_t x;
    int32_t y;
    int k;
    for (y = r->t; y < r->b; y++) {
        const uint32_t *pa = a + (size_t)y * (size_t)stride;
        const uint32_t *pb = b + (size_t)y * (size_t)stride;
        int rows = 0;                           /* a rectangle of ex holds a part of this row */
        for (k = 0; k < nex; k++) {
            rows |= y >= ex[k].t && y < ex[k].b && ex[k].l < r->r && ex[k].r > r->l;
        }
        if (!rows) {
            *npx += (uint64_t)(r->r - r->l);
            if (memcmp(pa + r->l, pb + r->l, (size_t)(r->r - r->l) * sizeof(uint32_t)) == 0) {
                continue;
            }
        }
        for (x = r->l; x < r->r; x++) {
            int in = 0;
            for (k = 0; rows && k < nex && !in; k++) {
                in = y >= ex[k].t && y < ex[k].b && x >= ex[k].l && x < ex[k].r;
            }
            if (in) {
                continue;
            }
            *npx += rows ? 1u : 0u;
            if (((pa[x] ^ pb[x]) & 0xFFFFFFu) != 0u) {
                PresentRect c;
                c.l = x;
                c.t = y;
                c.r = x + 1;
                c.b = y + 1;
                present_rect_union(box, &c);
                (*nd)++;
            }
        }
    }
}

/* the Windows frame against the virtual screen converted whole (the core frame's conversion, pwin_core), but for the
 * pixels the map layer's patch and the city names write into it (pmap_smrect_owns) */
static void dck_win(const uint8_t *screen, int32_t w, int32_t h, const uint8_t *rgb768)
{
    const PresentFrame *f = pwin_frame();
    uint32_t lut[256];
    PresentRect box;
    uint64_t nd = 0u;
    int32_t x;
    int32_t y;
    int i;
    if (screen == NULL || rgb768 == NULL || f->px == NULL || f->w != w || f->h != h) {
        pspeed_check_skip(PSC_WIN);
        return;
    }
    for (i = 0; i < 256; i++) {
        const uint8_t *c = rgb768 + 3 * i;
        lut[i] = ((uint32_t)c[0] << 16) | ((uint32_t)c[1] << 8) | (uint32_t)c[2];
    }
    memset(&box, 0, sizeof box);
    for (y = 0; y < h; y++) {
        const uint8_t *si = screen + (size_t)y * (size_t)w;
        const uint32_t *d = f->px + (size_t)y * (size_t)w;
        for (x = 0; x < w; x++) {
            if (lut[si[x]] != d[x] && !pmap_smrect_owns(x, y)) {
                PresentRect c;
                c.l = x;
                c.t = y;
                c.r = x + 1;
                c.b = y + 1;
                present_rect_union(&box, &c);
                nd++;
            }
        }
    }
    pspeed_check(PSC_WIN, nd, (uint64_t)w * (uint64_t)h, box.l, box.t, box.r, box.b);
}

/* the window's picture as post_show writes it, whole, into dst (the clean image through the smoothing filter and
 * "CRT scanlines" with the tables of the last show); 0 when it cannot be made */
static int dck_post(uint32_t *dst, size_t n)
{
    const uint32_t *src = g_clean;
    PresentRect e;
    PresentRect o;
    e.l = 0;
    e.t = 0;
    e.r = g_cw;
    e.b = g_ch;
    if (sm_on()) {
        PresentRect g;
        int mid = g_crt_on && g_mid != NULL;
        uint32_t *d = mid ? dck_buf(2, n) : dst;
        if (d == NULL || !g_sm.valid) {
            return 0;
        }
        psmooth_expand(&g_sm, &e, &g);
        psmooth_apply(&g_sm, g_clean, d, &g);
        if (!present_rect_empty(&g_sm_box)) {   /* the zoomed map layer's pixels over its own lattice (post_show) */
#if CIV_OBSERVER
            PresentRect box;
            const PresentRect *rects = NULL;
            int nrects = 0;
            int32_t l = 0;
            int32_t t = 0;
            int32_t xo = 0;
            int32_t yo = 0;
            int64_t nx = 1;
            int64_t dx = 1;
            int64_t ny = 1;
            int64_t dy = 1;
            int i;
            if (!pmap_layer_lattice(&box, &rects, &nrects, &l, &t, &nx, &dx, &ny, &dy, &xo, &yo) || nrects < 1) {
                return 0;
            }
            for (i = 0; i < nrects; i++) {
                PresentRect c = rects[i];
                c.l = c.l > g.l ? c.l : g.l;
                c.t = c.t > g.t ? c.t : g.t;
                c.r = c.r < g.r ? c.r : g.r;
                c.b = c.b < g.b ? c.b : g.b;
                if (c.l < c.r && c.t < c.b) {
                    psmooth_apply(&g_sm_map, g_clean, d, &c);
                }
            }
#else
            return 0;
#endif
        }
        e = g;
        src = mid ? d : NULL;
    }
    if (g_crt_on && src != NULL) {
        if (!g_crt.valid) {
            return 0;
        }
        present_crt_expand(&g_crt, &e, &o);
        present_crt_apply(&g_crt, src, dst, &o);
    }
    return 1;
}

/* after a show of frame f (the visible frame, its damage taken and drawn): the canvas, the drawing and the window's
 * picture */
static void dck_view(const PresentFrame *f)
{
    size_t n = (size_t)g_cw * (size_t)g_ch;
    PresentRect whole;
    PresentRect box;
    PresentRect cv[COVERS_MAX];
    const uint32_t *draw;
    uint32_t *ref;
    uint64_t nd = 0u;
    uint64_t npx = 0u;
    int ncv = 0;
    if (!pspeed_check_on) {
        return;
    }
    if (pwl_showing() && f != NULL) {
        int32_t bx = -1;
        int32_t by = -1;
        uint32_t bad = pwl_check(f);
        pwl_check_first(&bx, &by);              /* (the first differing canvas pixel: its rectangle) */
        pspeed_check(PSC_CANVAS, bad, (uint64_t)f->w * (uint64_t)f->h, bx, by, bx + 1, by + 1);
    }
    if (g_view == NULL || n == 0u || !g_layout_ready || f == NULL || f->px == NULL || f->w != g_scaler.L.w ||
        f->h != g_scaler.L.h || g_scaler.L.cw != g_cw || g_scaler.L.ch != g_ch || lhold_on() || g_mas.on ||
        present_modern_active()) {
        pspeed_check_skip(PSC_SCALE);
        pspeed_check_skip(PSC_VIEW);
        return;
    }
    whole.l = 0;
    whole.t = 0;
    whole.r = g_cw;
    whole.b = g_ch;
    draw = post_on() && g_clean != NULL ? g_clean : g_work != NULL ? g_work : g_view;
#if CIV_OBSERVER
    if (pmap_active()) {
        ncv = pmap_layer_covers(g_cw, g_ch, cv, COVERS_MAX);
        if (ncv <= 0 || ncv >= COVERS_MAX) {
            ncv = -1;                           /* (no rectangles, or maybe more than these) */
        }
    }
#endif
    ref = ncv >= 0 ? dck_buf(0, n) : NULL;
    if (ref == NULL) {
        pspeed_check_skip(PSC_SCALE);
    } else {
        memset(&box, 0, sizeof box);
        scale_plain(&g_scaler, f->px, ref);
        dck_cmp(draw, ref, g_cw, &whole, cv, ncv, &nd, &npx, &box);
        pspeed_check(PSC_SCALE, nd, npx, box.l, box.t, box.r, box.b);
    }
    nd = 0u;
    npx = 0u;
    memset(&box, 0, sizeof box);
    if (pop_xf_on(&g_popc) || !present_rect_empty(&g_pop_dirty) || !present_rect_empty(&g_hold)) {
        pspeed_check_skip(PSC_VIEW);            /* (the popup layer's copy; a pass's held pixels) */
    } else if (crt_active()) {
        ref = dck_buf(1, n);
        if (ref == NULL || !dck_post(ref, n)) {
            pspeed_check_skip(PSC_VIEW);
        } else {
            dck_cmp(g_view, ref, g_cw, &whole, NULL, 0, &nd, &npx, &box);
            pspeed_check(PSC_VIEW, nd, npx, box.l, box.t, box.r, box.b);
        }
    } else if (g_work != NULL) {
        dck_cmp(g_view, g_work, g_cw, &whole, NULL, 0, &nd, &npx, &box);
        pspeed_check(PSC_VIEW, nd, npx, box.l, box.t, box.r, box.b);
    } else {
        pspeed_check_skip(PSC_VIEW);
    }
}
/* ---- PERF-68 (end of the damage check) ---- */

/* the whole client drawn again from the visible frame, whose damage is taken, and shown (VIEW) */
static void show_all(void)
{
    PresentRect dmg;
    PresentRect out;
    const PresentFrame *f;
    mpass_sync();                               /* MODERN-26 */
    if(!viewport_ready())return;
    f = vframe(&dmg);      /* extension WL: the canvas while it shows */
    g_vpn = -1;                                /* PERF-68: (the whole frame below: its parts are not needed) */
    if (!relayout()) {
        return;
    }
    if (lhold_on()) {
        /* MODERN-26: the layout hold: drawn when it ends (a new view of the stage meanwhile keeps its seeded picture) */
        mpass_clear();
        g_wait_redraw = 0;
        return;
    }
    mpass_clear();                             /* MODERN-18: everything composed now */
    g_lhold_pass = 0;
    present_scale(&g_scaler, f->px, target(), NULL, &out);
    g_lx_over = 0;                             /* PERF-68 (step 2): the whole frame drawn (drawn_note) */
    layer(f, &out);
    drawn_note(f, NULL);
    show(PRESENT_SHOW_VIEW, &out, f);
    dck_view(f);                               /* PERF-68: the damage check (off: returns at once) */
    g_wait_redraw=0;
}

void present_set_options(int policy, int filter, int aspect)
{
    g_policy = policy == PRESENT_FIT ? PRESENT_FIT : PRESENT_INTEGER;
    /* FILTER-65: Smooth over a picture scaled with the area weights, Scale-N over nearest neighbour's */
    g_fmode = filter == PRESENT_SHARP || filter == PRESENT_SMOOTH || filter == PRESENT_SCALENX ? filter
                                                                                                : PRESENT_NEAREST;
    g_filter = g_fmode == PRESENT_SHARP || g_fmode == PRESENT_SMOOTH ? PRESENT_SHARP : PRESENT_NEAREST;
    g_aspect = aspect & (PRESENT_ASPECT_4_3 | PRESENT_ASPECT_PLAY);   /* extension A43: the two items' bits */
    mpass_sync();                              /* MODERN-26: the drawing's buffer may change */
    crt_buffers();                             /* FILTER-65: the clean image while a smoothing filter is chosen */
    if (g_view != NULL) {
        show_all();
    }
}

void present_get_options(int *policy, int *filter, int *aspect)
{
    *policy = g_policy;
    *filter = g_fmode;                         /* FILTER-65: the option's */
    *aspect = g_aspect;
}

/* experimental 1:1 (present.h); MODERN-26: switched in play, the window keeps its picture until the game's screen
 * follows the new layout (the layout hold: never the old frame small in the middle, MODERN-25 F6) */
int present_set_one_to_one(int on)
{
    int changed = (on != 0) != g_one;
    mpass_sync();                              /* MODERN-26 */
    g_one = on != 0;
    one_zoom_clamp();
    if (g_view != NULL) {
        refresh_windowless();
        if (changed) {
            lhold_begin("hold-one");
        }
        show_all();
    }
    return g_one;
}

int present_one_to_one(void)
{
    return g_one;
}

/* ---- extension WL (begin): the windowless play mode (wl.h; docs/ext-WL-record.md) ---- */
int present_set_windowless(int on)
{
    int changed = (on != 0) != pwl_get();
    mpass_sync();                              /* DISPLAY-69 (K): the arrangement the bands read (pwl_point) */
    if (!pwl_set(on)) {
        return 0;                              /* CIV_OBSERVER 0: the scene needs the query */
    }
    if (changed && g_view != NULL) {
        refresh_windowless();
        show_all();                            /* off: the frame again at once; on: the canvas from the next read */
    }
    return 1;
}

int present_windowless(void)
{
    return pwl_get();
}

int present_windowless_showing(void)
{
    return pwl_showing();
}

unsigned present_display_busy(void)
{
#if CIV_OBSERVER
    return w16q_capture() != 0u ? (unsigned)PDISPLAY_BUSY_CAPTURE : 0u;
#else
    return 0u;
#endif
}

int present_set_menu_png(const uint8_t *data, uint32_t size)
{
    int r;
    mpass_sync();                              /* DISPLAY-69 (K): the canvas the bands read */
    r = pwl_menu_png(data, size);              /* extension WL5 */
    if (pwl_showing() && g_view != NULL) {
        show_all();
    }
    return r;
}

/* the windowless canvas has something to show at a tick: a scene change (pwl_pending), or, while it shows, damage of
 * the base frame written between core presents (E5 staging: MZW's World Map patch, pmap_smrect.c, writes g_win at
 * the layer's update; without WL the layer's restore rectangle re-scales it from g_win, under WL the canvas is
 * composed from it first) */
static int wl_due(void)
{
    const PresentFrame *b;
    if (pwl_pending()) {
        return 1;
    }
    if (!pwl_showing()) {
        return 0;
    }
    b = vis()->peek();
    return b != NULL && !present_rect_empty(&b->damage);
}
/* ---- extension WL (end) ---- */

/* ---- extension CUR1 (begin; the user's direction of 2026-10-22 about 11:40 UTC; docs/ext-CUR1-record.md) ----
 * The Windows graphics' menu areas show the game's torch cursor (present.h present_menu_at).  The areas are read
 * inside the observer's guard (the core presents and the ticks), only while the Windows graphics are visible and
 * after a host asked: each shown top-level window's menu bar within the window's visible region, and the popups open
 * in the menu loop (they lie above every window).  Read only; nothing of the emulation changes (P0). */
static void menu_add(MenuAreas *a, PresentRect r)
{
    if (r.l < r.r && r.t < r.b && a->n < MENU_RECTS) {
        a->r[a->n++] = r;
    }
}

#if CIV_OBSERVER
static PresentRect menu_rect(const W16Rect *w)
{
    PresentRect r;
    r.l = w->l;
    r.t = w->t;
    r.r = w->r;
    r.b = w->b;
    return r;
}
#endif

#define MENU_READ_EVERY_US 8000u      /* the ticks read at most every 8 ms (host time); every core present reads */

static void menu_read(int tick)
{
#if CIV_OBSERVER
    static W16qRgn rgn;
    MenuAreas a;
    W16qMenu ms;
    W16qWnd w;
    W16Rect bar;
    W16Rect items[16];
    uint16_t hmenu = 0u;
    uint16_t h;
    int i;
    uint64_t now;
    if (!g_menu_want || g_menu_tested) {
        return;
    }
    now = host_now_us();
    if (tick && g_menu_read_us != 0u && now - g_menu_read_us < MENU_READ_EVERY_US) {
        return;
    }
    g_menu_read_us = now != 0u ? now : 1u;
    memset(&a, 0, sizeof a);
    if (g_visible == PRESENT_PROFILE_WINDOWS) {
        if (w16q_menu_state(&ms) == 1) {
            for (i = 1; i <= ms.depth && i < W16Q_MENU_LEVELS; i++) {
                menu_add(&a, menu_rect(&ms.lv[i].frame));
            }
        }
        for (h = w16q_wnd_first(w16q_desktop()); h != 0u; h = w16q_wnd_next(h)) {
            PresentRect b;
            if (w16q_wnd(h, &w) != 1 || !w.shown || w.menu == 0u ||
                w16q_menu_bar(h, &hmenu, &bar, items, (int)(sizeof items / sizeof items[0])) <= 0) {
                continue;
            }
            b = menu_rect(&bar);
            if (w16q_wnd_vis(h, &rgn) != 0) {
                continue;
            }
            for (i = 0; i < rgn.n; i++) {
                PresentRect v = menu_rect(&rgn.r[i]);
                PresentRect o;
                o.l = v.l > b.l ? v.l : b.l;
                o.t = v.t > b.t ? v.t : b.t;
                o.r = v.r < b.r ? v.r : b.r;
                o.b = v.b < b.b ? v.b : b.b;
                menu_add(&a, o);
            }
        }
    }
    if (a.n != g_menu.n || memcmp(a.r, g_menu.r, (size_t)a.n * sizeof a.r[0]) != 0) {
        g_menu = a;
        g_menu_gen++;
    }
#else
    (void)tick;
#endif
}

/* PERF-68: the windowless scene read now (inside the observer's guard: a tick's, a core present's, an option's), and
 * its time for the ticks' gate (g_wl_read_us) */
static void wl_read(void)
{
    pwl_set_bar_scale(mbar_want());            /* DISPLAY-69 (N) */
    pwl_read(g_visible);
    pspeed_wl_read();                          /* (the speed log's reads=) */
    g_wl_read_us = g_tick_clock == PRESENT_TICK_HOST ? host_now_us() + 1u : 0u;
    g_wl_late = 0;
}

/* PERF-68: 1 when the tick at tnow may put its read of the windowless scene off (g_wl_read_us, above); switching: a
 * profile's switch or the Birth view's is due at this tick */
static int wl_read_put_off(uint64_t tnow, int switching)
{
    return g_tick_clock == PRESENT_TICK_HOST && !switching && g_wl_read_us != 0u && tnow + 1u >= g_wl_read_us &&
           tnow + 1u - g_wl_read_us < WL_READ_EVERY_US && !g_wait_redraw && !g_geometry_wait && !g_lhold &&
           !present_modern_active() && !pmst_shown() && !pbs_view_shown() && !g_mpend_any && g_mjobs == 0 &&
           !g_mas.on && !pwl_pending();
}

/* the windowless arrangement read again at once (1:1 and windowless changes).  The host calls it outside the
 * observer; the harness's script commands run inside its guard (commands_due), where a second guard is the O4
 * re-entry fault (Checked) or a dropped read (Release), so there the read runs in the guard already held */
static void refresh_windowless(void)
{
#if CIV_OBSERVER
    if (w16q_obs_inside()) {
        wl_read();                             /* (PERF-68: pwl_read and its time) */
        g_menu_read_us = 0u;
        menu_read(0);
        pop_read(0);                           /* MODERN-47 */
    } else if (W16_OBS_GUARD_BEGIN(W16_OBS_IN_OTHER, W16_OBS_OTHER_COMMAND)) {
        wl_read();
        g_menu_read_us = 0u;
        menu_read(0);
        pop_read(0);                           /* MODERN-47 */
        W16_OBS_GUARD_END();
    }
#endif
}

int present_menu_at(int32_t hx, int32_t hy)
{
    int32_t fx = 0;
    int32_t fy = 0;
    int part = -1;
    int i;
    g_menu_want = 1;
    (void)present_pop_point(hx, hy, &hx, &hy, 0);   /* MODERN-47: a magnified popup's pixel: its 1:1 point */
    if (g_visible != PRESENT_PROFILE_WINDOWS || g_prof[g_visible] == NULL || pbs_view_active() || pmst_shown() ||
        !present_view_point_part(hx, hy, -1, &fx, &fy, &part)) {
        return 0;
    }
    if (part == PWL_PART_BAR) {
        return 1;                              /* the windowless canvas's bar piece (with its filled width) */
    }
    for (i = 0; i < g_menu.n; i++) {
        const PresentRect *r = &g_menu.r[i];
        if (fx >= r->l && fx < r->r && fy >= r->t && fy < r->b) {
            return 1;
        }
    }
    return 0;
}

int present_menu_cursor(const uint8_t **res, uint32_t *len)
{
    *res = g_torch_res;
    *len = g_torch_len;
    return g_torch_res != NULL;
}

int present_menu_cursor_art(PmodCursorArt *out)
{
    memset(out, 0, sizeof *out);
    return g_torch_res != NULL && present_modern_active() && g_visible == PRESENT_PROFILE_WINDOWS &&
           pmod_cursor_art_of(0, (uint16_t)MENU_TORCH_ID, out) == 1;
}

uint32_t present_menu_gen(void)
{
    return g_menu_gen;
}

void present_menu_test(const PresentRect *areas, int n, const uint8_t *torch, uint32_t torch_len)
{
    int i;
    memset(&g_menu, 0, sizeof g_menu);
    g_menu_tested = n >= 0;
    for (i = 0; areas != NULL && i < n; i++) {
        menu_add(&g_menu, areas[i]);
    }
    g_menu_gen++;
    g_torch_res = torch;
    g_torch_len = torch != NULL ? torch_len : 0u;
}
/* ---- extension CUR1 (end) ---- */

static void core_frame_body(const uint8_t *screen, int32_t w, int32_t h, const uint8_t *rgb768, PresentRect *r);

/* MODERN-25 (F2): the core frame's pixels in r whose index changed since its last frame into g_mchg (a palette step
 * changes none); the indices kept.  Only while Modern defers its frames (else the copy is dropped) */
static void content_note(const uint8_t *screen, int32_t w, int32_t h, const PresentRect *r)
{
    PresentRect q = *r;
    int32_t y;
    memset(&g_fchg, 0, sizeof g_fchg);
    if (screen == NULL || w < 1 || h < 1 || (!mdefer() && !g_lhold)) {   /* MODERN-26: and during the layout hold */
        host_free(g_cidx);
        g_cidx = NULL;
        g_cidx_w = 0;
        g_cidx_h = 0;
        return;
    }
    if (g_cidx == NULL || g_cidx_w != w || g_cidx_h != h) {
        host_free(g_cidx);
        g_cidx = (uint8_t *)host_alloc((size_t)w * (size_t)h);
        memcpy(g_cidx, screen, (size_t)w * (size_t)h);
        g_cidx_w = w;
        g_cidx_h = h;
        q.l = 0;
        q.t = 0;
        q.r = w;
        q.b = h;
        present_rect_union(&g_mchg, &q);
        g_fchg = q;
        return;
    }
    present_rect_clip(&q, w, h);
    for (y = q.t; y < q.b; y++) {
        const uint8_t *a = screen + (size_t)y * (size_t)w;
        uint8_t *b = g_cidx + (size_t)y * (size_t)w;
        int32_t x0 = q.l;
        int32_t x1 = q.r;
        if (memcmp(a + x0, b + x0, (size_t)(x1 - x0)) == 0) {
            continue;
        }
        while (x0 < x1 && a[x0] == b[x0]) {
            x0++;
        }
        while (x1 > x0 && a[x1 - 1] == b[x1 - 1]) {
            x1--;
        }
        memcpy(b + x0, a + x0, (size_t)(x1 - x0));
        {
            PresentRect c;
            c.l = x0;
            c.r = x1;
            c.t = y;
            c.b = y + 1;
            present_rect_union(&g_mchg, &c);
            present_rect_union(&g_fchg, &c);   /* MODERN-26: this frame's own */
        }
    }
}

void present_core_frame(const uint8_t *screen, int32_t w, int32_t h, const uint8_t *rgb768,
                        PresentRect *r)
{
    uint64_t psp0 = pspeed_on ? host_now_us() : 0u;   /* MODERN-23: the speed log */
    mpass_sync();                              /* MODERN-26: the frame the bands read stays until they end */
    parts_take(w, h);                          /* MODERN-43: its parts, a palette step's (present_core_parts) */
    g_ps_narrow = 0;
    memset(&g_fchg, 0, sizeof g_fchg);         /* MODERN-26: this frame's index changes (content_note) */
    if (r->r > r->l && r->b > r->t) {
        g_core_gen++;                          /* MODERN-23: a generation (shown_gen) */
        pspeed_core_frame(g_core_gen);
        ptrace_core(g_core_gen, screen, w, h, r);   /* MODERN-25: the present trace */
        content_note(screen, w, h, r);         /* MODERN-25: the indices that changed (a pass begun again) */
    }
    pkit_note_present(screen, w, h, rgb768);   /* MODERN-57: the mod kit's screen */
    core_frame_body(screen, w, h, rgb768, r);
    if (pspeed_check_on) {
        dck_win(screen, w, h, rgb768);         /* PERF-68: the damage check: the Windows frame */
    }
    fr_restore();                              /* MODERN-43: (not taken) */
    g_ps = 0;
    g_pp_set = 0;
    pspeed_add(PSP_CORE, psp0);
}

/* MODERN-27: the scroll shift (pmod_comp.c scroll_shift): the drawing's pixels of the map client moved as the memo's,
 * so the pass composes only the exposed strips and what the core drew otherwise; the window shows the moved client
 * only at the end of the pass begun after it (g_hold: whole, F2): a pass under way begins again (its jobs are the
 * view's before the move) */
static void scroll_picture(void)
{
    PresentRect rc;
    int32_t dx;
    int32_t dy;
    if (!pmod_take_shift(&rc, &dx, &dy) || g_view == NULL) {
        return;
    }
    present_rect_clip(&rc, g_cw, g_ch);
    pmod_shift_picture(target(), g_cw, &rc, dx, dy);
    if (ptrace_on && g_layout_ready) {
        /* the present trace: the moved pixels hold the frame's content there (the shift's premise; the verify mode's
         * and test_scroll's check), as a compose's would (its stale and mixed detectors); the strips are the jobs' */
        PresentRect mv = rc;
        mv.l += dx > 0 ? dx : 0;
        mv.r += dx < 0 ? dx : 0;
        mv.t += dy > 0 ? dy : 0;
        mv.b += dy < 0 ? dy : 0;
        if (!present_rect_empty(&mv)) {
            ptrace_composed(&g_scaler.L, &mv, g_core_gen);
        }
        if (pmod_shift_wrapped(&rc, dx, dy, &mv)) {
            ptrace_composed(&g_scaler.L, &mv, g_core_gen);   /* MODERN-40: the wrapped columns, as the moved */
        }
    }
    if (!mdefer()) {
        return;                                /* composed at once, the damage whole */
    }
    present_rect_union(&g_hold, &rc);
    g_shift_pend = 1;                          /* MODERN-40 */
    if (g_mjobs > 0) {
        PresentRect rest = g_mfr;
        int k;
        for (k = g_mjob_i; k < g_mjobs; k++) {
            present_rect_union(&rest, &g_mjob[k]);
        }
        present_rect_union(&g_mpend, &rest);
        present_rect_union(&g_mforce, &g_mforced);  /* MODERN-28: as mpass_restart */
        memset(&g_mforced, 0, sizeof g_mforced);
        g_mpend_any = 1;
        g_mjobs = 0;
        g_mjob_i = 0;
        g_mresp_n = 0;
        memset(&g_mout, 0, sizeof g_mout);
        ptrace_note("pass-shift", rc.l, rc.t, rc.r, rc.b);
    }
}

static void core_frame_body(const uint8_t *screen, int32_t w, int32_t h, const uint8_t *rgb768, PresentRect *r)
{
    const PresentProfile *p;
    const PresentFrame *f;
    int i;
    uint64_t ct[4];                            /* MODERN-28: the present trace's stage times (cf-t) */
    ct[0] = ptrace_on ? host_now_us() : 0u;
    {
        PresentRect d0 = pwin_frame()->damage; /* MODERN-43 */
        int stepped = 0;
        if (g_ps) {
            /* PERF-68 (main2): a palette step's: its dirty parts whole, elsewhere the pixels whose colour changed */
            (void)pwin_core_step(screen, w, h, rgb768, r, g_pp, g_ppn, NULL, &stepped);
        } else {
            (void)pwin_core(screen, w, h, rgb768, r);   /* g_win first, whatever is visible (A-B5) */
        }
        fr_aside(&d0, r);                      /* MODERN-43 */
    }
    pbs_view_core_damage(*r);                  /* extension BS3: the view composes the live screen */
    f = pwin_frame();
    ct[1] = ptrace_on ? host_now_us() : 0u;
    for (i = 0; i < PRESENT_PROFILES; i++) {   /* every registered profile (O6) */
        if (g_prof[i] != NULL && g_prof[i]->on_core_present != NULL) {
            g_prof[i]->on_core_present(screen, f->w, f->h, rgb768, *r);
        }
    }
    ct[2] = ptrace_on ? host_now_us() : 0u;
    pmap_on_core_present(screen, f->w, f->h, rgb768, *r);   /* M's mirror, whatever is visible */
    ct[3] = ptrace_on ? host_now_us() : 0u;
    /* MODERN-03: the compositor's mirror (active only); MODERN-43: of a palette step's present, the part whose indices
     * may have changed (the rest took only other colours: rgb768) */
    pmod_on_core_present(screen, f->w, f->h, rgb768, g_ps ? &g_ps_idx : r);
    if (ptrace_on) {
        ptrace_note("cf-t", (int32_t)(ct[1] - ct[0]), (int32_t)(ct[2] - ct[1]), (int32_t)(ct[3] - ct[2]),
                    (int32_t)(host_now_us() - ct[3]));
    }
    scroll_picture();                          /* MODERN-27: the scroll shift's picture */
    wl_read();                                 /* extension WL: the scene after this present (inside the guard);
                                                  PERF-68: and its time (the ticks' gate) */
    menu_read(0);                              /* extension CUR1: the menu areas (inside the guard) */
    pop_read(0);                               /* MODERN-47: the popups (inside the guard) */
    p = vis();
    if(!viewport_ready())return;
    if (p->shows_core_frame()) {
        PresentRect dmg;
        const PresentFrame *vf;
        g_vf_parts = 1;                        /* MODERN-43: this present's parts to the canvas (vframe_parts) */
        vf = vframe(&dmg);                     /* extension WL: the canvas while it shows */
        g_vf_parts = 0;
        if (g_view != NULL && !occl_skip()) {   /* PERF-68 (outside 5): not while the window is not seen */
            /* a frame of a new size (the game screen, F105): a new layout and the whole client,
             * the new layout's borders too (extension UX3: or of another pixel aspect; extension WL: the canvas
             * came, went or took another size, the cursor issued again at the new layout's factors) */
            int wl_was = g_lay_wl;
            int whole = g_wait_redraw || relayout_due(vf);
            if (whole || mdefer()) {
                g_vpn = -1;                    /* PERF-68: (the frame whole, or a pass's: its parts are not used) */
            }
            if (!whole && mdefer()) {
                /* MODERN-18: the mirror is taken (pmod_on_core_present above); the tick composes the damage */
                present_rect_clip(&dmg, vf->w, vf->h);
                if (!present_rect_empty(&dmg)) {
                    present_rect_union(&g_mpend, &dmg);
                    g_mpend_any = 1;
                }
                lhold_frame(vf, 0);            /* MODERN-26: the layout hold's frames */
                return;
            }
            if (whole) {
                mpass_clear();                 /* MODERN-18: everything composed now */
            }
            if (whole && !g_wait_redraw && mdefer() && relayout()) {
                /* MODERN-18: a new layout (the game screen's first map, a resize): the borders and the classic
                 * picture under the composite now, the composite in the pass's slices, the client shown when it is
                 * complete */
                PresentRect out;
                present_scale(&g_scaler, vf->px, target(), NULL, &out);
                g_mpend.l = 0;
                g_mpend.t = 0;
                g_mpend.r = vf->w;
                g_mpend.b = vf->h;
                g_mpend_any = 1;
                g_mclient = 1;
                g_hold.l = 0;                  /* MODERN-25: the classic picture never shown (MR-01, MR-02) */
                g_hold.t = 0;
                g_hold.r = g_cw;
                g_hold.b = g_ch;
                g_wait_redraw = 0;
                if (wl_was || g_lay_wl) {
                    cursor_issue();
                }
                lhold_frame(vf, 1);            /* MODERN-26: a new layout the game's frame may not follow yet */
                return;
            }
            if (!whole || relayout()) {
                PresentRect out;
                PresentRect so[2 * DL_MERGE + 1];   /* MODERN-43: the parts shown (show_list); MODERN-44: steps */
                int ns = -1;
                int fine = 0;                  /* PERF-68: out's pixels changed are g_chg_rg's */
                lhold_frame(vf, whole);        /* MODERN-26 (the Windows graphics without Modern) */
                if (lhold_on()) {
                    /* MODERN-35: the layout hold keeps the picture and its end draws the whole view (show_all):
                     * nothing is drawn meanwhile (the windowless canvas composed Modern's whole view at each of the
                     * game's frames, about 1 s each on a busy machine, and held the hold's end back); the show
                     * below only lets the back end follow */
                    memset(&out, 0, sizeof out);
                    g_vpn = -1;                /* PERF-68: (nothing drawn) */
                } else {
                    PresentRect dl[DL_N];      /* MODERN-43: the damage in parts */
                    PresentRect skip;
                    int dn = -1;
                    memset(&skip, 0, sizeof skip);
                    if (!whole) {
                        dn = pal_step_damage(vf, &dmg, dl, PWL_LIST_MAX);   /* MODERN-43 */
                        dn = cover_less(vf, dl, dn, &dmg, &skip);
                    }
                    if (ptrace_on) {
                        ptrace_note("cf-dmg", dmg.l, dmg.t, dmg.r, dmg.b);   /* MODERN-43: the frame's damage */
                        ptrace_note("cf-dl", dn, skip.l, skip.r - skip.l, skip.b - skip.t);
                    }
                    if (dn >= 0) {
                        g_vpn = -1;            /* PERF-68: (scaled in its own parts: the frame's are not used) */
                        ns = damage_parts(vf, dl, dn, &skip, so, &out);
                    } else {
                        PresentRect pre;       /* PERF-68: a scale site (scale_fine) */
                        memset(&out, 0, sizeof out);   /* (written by whichever scale runs below) */
                        g_site = 1;
                        fine = !whole && scale_fine(vf, &dmg, &out);
                        if (!fine) {
                            present_scale(&g_scaler, vf->px, target(), whole ? NULL : &dmg, &out);
                            g_same = 0;        /* (the rectangle written whole) */
                        }
                        pre = out;
                        g_lx_wrote = 0;
                        g_lx_over = 0;
                        layer(vf, &out);
                        g_site = 0;
                        drawn_note(vf, whole ? NULL : &dmg);   /* (step 2) */
                        fine = fine && !g_lx_wrote && memcmp(&pre, &out, sizeof out) == 0;
                        if (!fine) {
                            g_same = 0;        /* (the layer wrote, or may have) */
                        }
                    }
                    cover_seen();
                    if (ptrace_on) {
                        ptrace_note("cf-out", out.l, out.t, out.r, out.b);   /* MODERN-43: the frame's view damage */
                    }
                    if (present_verify_on && pwl_showing()) {
                        /* MODERN-41: the verify mode only; MODERN-43: a narrowed palette step's or a damage in
                         * parts, the whole canvas */
                        verify_wl(vf, whole || g_ps_narrow || dn >= 0 ? NULL : &dmg);
                        if (dn >= 0 && ns >= 0) {
                            verify_whole(vf);          /* MODERN-44: stale 9, then the whole client shown */
                            out.l = 0;
                            out.t = 0;
                            out.r = g_cw;
                            out.b = g_ch;
                            ns = -1;
                        }
                    }
                }
                if (ns >= 0) {
                    show_list(PRESENT_SHOW_CORE, so, ns, vf);   /* MODERN-43 */
                } else {
                    g_show_rg = fine ? &g_chg_rg : NULL;   /* PERF-68 */
                    show(PRESENT_SHOW_CORE, &out, vf);
                }
                dck_view(vf);                  /* PERF-68: the damage check (off: returns at once) */
                g_wait_redraw=0;
                if (whole && (wl_was || g_lay_wl)) {
                    cursor_issue();
                }
            }
        }
    }
}

void present_core(const uint8_t *screen, int32_t w, int32_t h, const uint8_t *rgb768, int32_t x0,
                  int32_t y0, int32_t x1, int32_t y1)
{
    PresentRect r;
    r.l = x0;
    r.t = y0;
    r.r = x1;
    r.b = y1;
    present_core_frame(screen, w, h, rgb768, &r);
    host_present(screen, (int)w, (int)h, rgb768, (int)r.l, (int)r.t, (int)r.r, (int)r.b);
}

/* PERF-68 (step 1's review): the shared layer's diagnosis switches, read from the environment by the layer itself,
 * once, at the first view a back end sets (before any scale or show), so that every back end has them: read by the
 * macOS back end alone, the Windows one had no way back to whole rectangles without a rebuild, and no damage check.
 * CIV64_REGIONS=0: present_regions_on 0 (the view side by whole rectangles, as before PERF-68; the pixels are the same
 * either way).  CIV64_VERIFY=<file>: the damage check's lines written to it (pspeed.h pspeed_check_open; a test aid
 * that only compares and writes its file).  Off and without cost without the variables (the headless runs) */
static void env_once(void)
{
    static int done;
    const char *p;
    FILE *cf;
    if (done) {
        return;
    }
    done = 1;
    p = getenv("CIV64_REGIONS");
    if (p != NULL && p[0] == '0') {
        present_regions_on = 0;
    }
    p = getenv("CIV64_VERIFY");
    if (p != NULL && p[0] != '\0' && !pspeed_check_on) {
        cf = fopen(p, "w");
        if (cf != NULL) {
            char about[96];
            time_t t = time(NULL);
            const struct tm *ut = gmtime(&t);
            if (ut != NULL) {
                (void)snprintf(about, sizeof about, "civ64 damage check (PERF-68), started %04d-%02d-%02d"
                               " %02d:%02d:%02d UTC", ut->tm_year + 1900, ut->tm_mon + 1, ut->tm_mday, ut->tm_hour,
                               ut->tm_min, ut->tm_sec);
            } else {
                (void)snprintf(about, sizeof about, "civ64 damage check (PERF-68)");
            }
            if (pspeed_check_open(cf, about) == 0) {
                (void)atexit(pspeed_check_close);   /* (its last C line) */
            }
        }
    }
}

/* PERF-68 (outside 5, present.h): the window not seen: a draw that would have been made is owed (1) */
static int occl_skip(void)
{
    if (!g_occl) {
        return 0;
    }
    g_occl_owed = 1;
    return 1;
}

void present_set_occluded(int occluded)
{
    occluded = occluded != 0;
    if (g_occl && !occluded && g_occl_owed) {
        g_wait_redraw = 1;                     /* the whole client once, at the next tick (step 3's show_all) */
        g_occl_owed = 0;
    }
    g_occl = occluded;
}

void present_set_view(uint32_t *bits, int32_t cw, int32_t ch)
{
    env_once();                                /* PERF-68: CIV64_REGIONS, CIV64_VERIFY (every back end's) */
    mpass_sync();                              /* MODERN-26: the bands write the drawing of this layout */
    memset(&g_popc, 0, sizeof g_popc);         /* MODERN-47: a new picture: its transform at its next show */
    memset(&g_pop_dirty, 0, sizeof g_pop_dirty);
    g_pop_passv = 0;
    if (bits == NULL || cw < 1 || ch < 1) {
        g_view = NULL;
        g_cw = 0;
        g_ch = 0;
        g_layout_ready = 0;
        work_buffer();                         /* MODERN-25: none */
        return;
    }
    g_view = bits;
    g_cw = cw;
    g_ch = ch;
    work_buffer();                             /* MODERN-25: the drawing's own buffer */
    crt_buffers();                             /* extension CRT: the clean image of the new size */
    show_all();
}

int present_view_point(int32_t hx, int32_t hy, int32_t *lx, int32_t *ly)
{
    return present_view_point_part(hx, hy, -1, lx, ly, NULL);
}

/* extension WL: while the canvas shows, its point goes back to the frame point of the float or piece holding it
 * (pwl_point: 0 for a black part or outside every piece, the nearest piece's pixel); part_in >= 0, a latched press's
 * part, maps through that part's translation */
int present_view_point_part(int32_t hx, int32_t hy, int part_in, int32_t *lx, int32_t *ly, int *part)
{
    const PresentFrame *f = shown();
    int inside;
    int32_t cx = 0;
    int32_t cy = 0;
    if (part != NULL) {
        *part = -1;
    }
    if (!g_layout_ready && !relayout()) {
        inside = hx >= 0 && hx < f->w && hy >= 0 && hy < f->h;
        cx = hx < 0 ? 0 : (hx >= f->w ? f->w - 1 : hx);
        cy = hy < 0 ? 0 : (hy >= f->h ? f->h - 1 : hy);
    } else {
        inside = present_map_point(&g_scaler.L, hx, hy, &cx, &cy);
    }
    if (pwl_showing()) {
        int on = pwl_point(cx, cy, part_in, lx, ly, part);
        return part_in >= 0 ? on : inside && on;
    }
    *lx = cx;
    *ly = cy;
    return inside;
}

const PresentLayout *present_view_layout(void)
{
    if (!g_layout_ready && !relayout()) {
        return NULL;
    }
    return &g_scaler.L;
}

/* extension UX1: the DOS pointer at the Windows game cursor's factors (scale.h) */
void present_pointer_factors(int *kx, int *ky)
{
    PresentLayout w;
    const PresentFrame *wf;
    const PresentLayout *v = present_view_layout();
    if (v == NULL) {
        *kx = 1;
        *ky = 1;
        return;
    }
    if (g_cur_modern && !g_cur_pixels) {
        /* DISPLAY-69 (O; the user's report of 2026-11-26: "Cursor is gigantic"): the pixels are the Modern pack's art
         * for the game's own cursor (modern_cursor, a back end without the hook: 32 logical pixels as the Windows
         * cursor it replaces), drawn at the Windows game cursor's factors, not at the DOS pointer's (UX1b: about
         * twice those, for a 16 pixel pointer): 160 pixels at Integer 3x, 64 at 1:1 before */
        present_cursor_factors_of(v, kx, ky);
        return;
    }
    wf = pwl_showing() ? shown() : pwin_frame();   /* the Windows frame: 640x480 or the game screen (WL: the canvas) */
    lay(&w, g_cw, g_ch, wf->w > 0 ? wf->w : CORE_W, wf->h > 0 ? wf->h : CORE_H, lay_policy(),
        g_aspect & PRESENT_ASPECT_4_3);
    present_pointer_factors_of(v, &w, kx, ky);
}

const PresentFrame *present_shown_frame(void)
{
    return shown();
}

const PresentFrame *present_core_xrgb(void)
{
    return pwin_frame();
}

int present_shown_indexed(const uint8_t **px, int32_t *w, int32_t *h, uint8_t rgb768[768])
{
    const PresentProfile *p = vis();
    return p->indexed != NULL ? p->indexed(px, w, h, rgb768) : 0;
}

/* the view in logical pixels of a scale (sw x sh: a 640x480 frame's laid-out size) */
static int game_size(int32_t sw, int32_t sh, int32_t maxw, int32_t maxh, int32_t *w, int32_t *h)
{
    int64_t gw = (int64_t)g_cw * CORE_W / sw;
    int64_t gh = (int64_t)g_ch * CORE_H / sh;
    gw = gw < CORE_W ? CORE_W : (gw > maxw ? maxw : gw);
    gh = gh < CORE_H ? CORE_H : (gh > maxh ? maxh : gh);
    *w = (int32_t)gw;
    *h = (int32_t)gh;
    return 1;
}

int present_game_screen(int32_t maxw, int32_t maxh, int32_t *w, int32_t *h)
{
    PresentLayout L;
    int began = !g_game_on;
    g_game_on = 1;                             /* experimental 1:1: the game has begun */
    if (began) {
        /* MODERN-35 (the user's video of 2026-11-07: a load at integer scale with OS Native windows showed the game's
         * framed layout, then it small in the middle with classic city boxes and empty native windows, then the
         * final view): the game's windows are made now; the window keeps its picture (the load page kept through
         * the load, the briefing, else the load cover) until the game's frame follows the window, as at a new
         * layout (MODERN-26), whether host_layout_pending says so at the first frame or only later */
        lhold_begin("hold-game");
    }
    g_one_maxw = maxw > 0 ? maxw : g_one_maxw;
    g_one_maxh = maxh > 0 ? maxh : g_one_maxh;
    if (g_view == NULL || g_cw < 1 || g_ch < 1) {
        return 0;
    }
    lay(&L, g_cw, g_ch, CORE_W, CORE_H, lay_policy(), g_aspect & PRESENT_ASPECT_4_3);
    if (L.sw < 1 || L.sh < 1) {
        return 0;
    }
    if (!one_active()) {                       /* experimental 1:1: its scale is not the one the game keeps */
        g_game_sw = L.sw;                      /* F110: the scale the game keeps */
        g_game_sh = L.sh;
    }
    return game_size(L.sw, L.sh, maxw, maxh, w, h);
}

/* extension WL3 (the user's direction of 2026-10-19: windowless play draws on the whole client, without the black
 * border): while the option is on, the game screen that follows the view grows by what the canvas leaves out of the
 * frame (pwl_screen_for_view), so that the map window, which follows the screen by its size (F110), makes the canvas
 * the view's size; the game learns it as from the player's own enlarging of the host window */
static int follow_size(int32_t sw, int32_t sh, int32_t maxw, int32_t maxh, int32_t *w, int32_t *h)
{
    int32_t gw;
    int32_t gh;
    if (!game_size(sw, sh, maxw, maxh, w, h)) {
        return 0;
    }
    if (pwl_screen_for_view(*w, *h, &gw, &gh)) {
        *w = gw < CORE_W ? CORE_W : (gw > maxw ? maxw : gw);
        *h = gh < CORE_H ? CORE_H : (gh > maxh ? maxh : gh);
    }
    return 1;
}

int present_game_screen_follow(int32_t maxw, int32_t maxh, int32_t *w, int32_t *h)
{
    PresentLayout L;
    if (one_active()) {
        /* experimental 1:1: the client in host pixels (in whole steps beyond the threshold, one_k), whatever scale
         * the game began at */
        g_one_maxw = maxw > 0 ? maxw : g_one_maxw;
        g_one_maxh = maxh > 0 ? maxh : g_one_maxh;
        if (g_view == NULL || g_cw < 1 || g_ch < 1) {
            return 0;
        }
        lay(&L, g_cw, g_ch, CORE_W, CORE_H, PRESENT_ONE, PRESENT_SQUARE);
        return follow_size(L.sw, L.sh, maxw, maxh, w, h);
    }
    if (g_game_sw < 1 || g_game_sh < 1) {
        if (!present_game_screen(maxw, maxh, w, h)) {
            return 0;
        }
        return follow_size(g_game_sw, g_game_sh, maxw, maxh, w, h);
    }
    if (g_view == NULL || g_cw < 1 || g_ch < 1) {
        return 0;
    }
    /* a client that cannot hold 640x480 at the game's scale: the scale at which it can (the
     * user's 2400x1300 at k 3 would otherwise keep 800x480, shown at k 2 between bars) */
    present_layout_compute(&L, g_cw, g_ch, CORE_W, CORE_H, lay_policy(), g_filter, g_aspect & PRESENT_ASPECT_4_3);
    if (L.sw >= 1 && L.sh >= 1 && L.sw < g_game_sw) {
        return follow_size(L.sw, L.sh, maxw, maxh, w, h);
    }
    return follow_size(g_game_sw, g_game_sh, maxw, maxh, w, h);
}

/* ---- the cursor route (8.5) ------------------------------------------------------------------- */
/* the visible profile's pixels when it has its own pointer, else the game's current cursor; before
 * the game sets one, nothing (or, after pixels, the back ends' first cursor, the arrow) */
/* MODERN-03c: the pack's art for the game's cursor while Modern is active: through the host's hook (its own
 * factors), else reduced to logical pixels for host_set_cursor_pixels; 1 when shown.  MODERN-14: before the game sets
 * a cursor (the intro), the back ends' arrow, IDC/32512 */
static int modern_cursor(void)
{
    PmodCursorArt a;
    PmodCursorHook hook;
    uint32_t *px;
    int32_t w, h, x, y;
    if (!present_modern_active() || g_visible != PRESENT_PROFILE_WINDOWS) {
        return 0;
    }
    if (!g_cur_set) {
#if CIV_OBSERVER
        pmod_cursor_note(1, (uint16_t)IDC_ARROW_NUM);   /* present_cursor notes the game's own (inside the guard) */
#else
        return 0;
#endif
    }
    if (pmod_cursor_art(&a) != 1) {
        return 0;
    }
    hook = pmod_cursor_hook();
    if (hook != NULL) {
        hook(a.argb, a.w, a.h, a.hot_x, a.hot_y, a.scale);
        return 1;
    }
    w = (int32_t)((double)a.w / a.scale + 0.5);
    h = (int32_t)((double)a.h / a.scale + 0.5);
    if (w < 1 || h < 1 || w > 256 || h > 256) {
        return 0;
    }
    px = (uint32_t *)host_alloc((size_t)w * (size_t)h * sizeof(uint32_t));
    for (y = 0; y < h; y++) {
        for (x = 0; x < w; x++) {               /* nearest: the image pixel at the logical pixel's centre */
            int32_t sx = (int32_t)(((double)x + 0.5) * a.scale);
            int32_t sy = (int32_t)(((double)y + 0.5) * a.scale);
            px[(size_t)y * (size_t)w + (size_t)x] =
                a.argb[(size_t)(sy < a.h ? sy : a.h - 1) * (size_t)a.w + (size_t)(sx < a.w ? sx : a.w - 1)];
        }
    }
    host_set_cursor_pixels(px, w, h, (int32_t)((double)a.hot_x / a.scale), (int32_t)((double)a.hot_y / a.scale));
    host_free(px);
    return 1;
}

static void cursor_issue(void)
{
    PresentCursor c;
    int changed = 0;
    memset(&c, 0, sizeof c);
    if (vis()->cursor(&c, &changed) == 1) {
        host_set_cursor_pixels(c.argb, c.w, c.h, c.hx, c.hy);
        g_cur_pixels = 1;
    } else if (modern_cursor()) {
        g_cur_pixels = 0;                       /* the game's own cursor again whenever the pack has none */
        g_cur_modern = 1;
    } else if (g_cur_set) {
        host_set_cursor(g_cur_res, g_cur_len, g_cur_idc);
        g_cur_pixels = 0;
        g_cur_modern = 0;
    } else if (g_cur_pixels || g_cur_modern) {
        host_set_cursor(NULL, 0u, (uint16_t)IDC_ARROW_NUM);   /* MODERN-14: also after the pack's arrow */
        g_cur_pixels = 0;
        g_cur_modern = 0;
    }
}

void present_cursor(const uint8_t *res, uint32_t len, uint16_t idc)
{
    g_cur_res = res;
    g_cur_len = len;
    g_cur_idc = idc;
    g_cur_set = 1;
#if CIV_OBSERVER
    {
        W16qCursor q;                          /* extension CUR1: the torch, the game's cursor 129 (read only) */
        int known;
        memset(&q, 0, sizeof q);
        known = res != NULL && w16q_cursor(&q) == 1 && q.hinst != 0u;
        if (res != NULL && len > 4u && !g_menu_tested && known && q.id == MENU_TORCH_ID) {
            g_torch_res = res;
            g_torch_len = len;
        }
        if (res == NULL) {
            pmod_cursor_note(1, idc);           /* MODERN-03c: the cursor the pack may replace */
        } else if (known) {
            pmod_cursor_note(0, q.id);
        } else {
            pmod_cursor_note(0, 0u);            /* MODERN-14: an unknown cursor has no art (not the last one's) */
        }
    }
#endif
    cursor_issue();
}

/* ---- profiles: registration, requests, switching (8.2) ------------------------------------------ */
const PresentProfile *present_profile(int id)
{
    return id >= 0 && id < PRESENT_PROFILES ? g_prof[id] : NULL;
}

const char *present_profile_name(int id)
{
    return id == PRESENT_PROFILE_WINDOWS ? "windows" : id == PRESENT_PROFILE_DOS ? "dos" :
           id == PRESENT_PROFILE_AMIGA ? "amiga" : id == PRESENT_PROFILE_ATARI_ST ? "atarist" :
           id == PRESENT_PROFILE_SNES ? "snes" : id == PRESENT_PROFILE_MODERN ? "modern" : "?";
}

#if CIV_OBSERVER
/* the observer's listeners of a profile (observe.h; ctx: the profile).  MODERN-26: every probe and event ends a
 * compose begun on the pool first (mpass_sync), so the core goes on only between composes: a build that let the
 * core's input polls and the hidden profiles' listeners go on while the bands ran made the whole views slower (the
 * core's frames drawn during a pass, most likely: VICTORY.SAV's scroll arrows 0.93 s against 0.58 s at 2543 x 1492,
 * 3.95 s against 1.80 s at 1:1; modern-performance.md 13.2) */
static int hid_event_skip(const PresentProfile *pr, const ObsEvent *e);

static void listen_event(void *ctx, const ObsEvent *e)
{
    const PresentProfile *pr = (const PresentProfile *)ctx;
    mpass_sync();                              /* MODERN-26: the state the bands read */
    if (hid_event_skip(pr, e)) {
        return;                                /* MODERN-44 */
    }
    pr->on_event(e);
}

/* MODERN-37: the probes of the core's map drawing (about 43 a square: some 160,000 for a redraw of a 2378 x 1492 map
 * window at 1:1) whose delivery to the Amiga, Atari ST and SNES profiles does nothing: no code of theirs names them,
 * every branch of their listeners tests another id first, and what runs for every probe there only reads (the
 * audit: modern-performance.md 18).  While such a profile is hidden, under the host clock (as AdvanceMovie, MODERN-18),
 * they are not delivered to it; the DOS profile, the Birth view and the map layer still get every probe */
static const uint16_t g_hid_ids[] = {
    OBS_P_DrawMapTile, OBS_P_DrawCityLabels, OBS_P_TileCacheLookup, OBS_P_ComputeTileAppearanceKey,
    OBS_P_RedrawMapSquare, OBS_P_RenderTileFromKey, OBS_P_TileCacheInsert, OBS_P_CompositeTileToBuffer,
    OBS_P_SetGrPort, OBS_P_OverlayTile, OBS_P_TileExtract, OBS_P_ReplaceTileColor, OBS_P_CopyPortBits,
    OBS_P_SetCivFont, OBS_P_DrawTextAtPortXY, OBS_P_MapLogicalPointToPort, OBS_P_DrawTilesToPort,
    OBS_P_ExtractPictureTile2x, OBS_P_DrawUnit};
/* MODERN-39: the same for ids those profiles do name, at the map drawing's own call sites only (the probe's return
 * address).  Each listener that names one of these ids tests a return address it calls from (none of these), a
 * segment (0x1018, 0x1138 and others: none of these), or the city screen's port with 1030:571A before it acts; the
 * Amiga's ending tests its own scene's sites (modern-performance.md 19).  CreateBrushForColorIndex (SetForeColor's
 * 1098:0EB0) stays delivered: the Amiga's replay takes every one while it plays. */
typedef struct {
    uint16_t id;
    uint32_t ra;
} HidSite;
static const HidSite g_hid_at[] = {
    {OBS_P_RandomBelow, 0x12081A1Du},          /* DrawTilesToPort's two (1208:1A18, 1208:1A24) */
    {OBS_P_RandomBelow, 0x12081A29u},
    {OBS_P_CopyPortToWindow, 0x11100D9Au},     /* a square's copy to the map window (1110:0D95) */
    {OBS_P_DrawTextInRect, 0x12082046u}};      /* DrawCityLabels' (1208:2041) */
static uint8_t g_hid[OBS_NPROBES];              /* 1: skipped; 2: skipped at g_hid_at's sites */
static int g_hid_ready;
static int g_hid_mode;                           /* present_test_hidden_skip: 0 the host clock, 1 always, -1 never */
static uint64_t g_hid_skipped;                   /* present_test_hidden_skipped */
static uint64_t g_hid_at_skipped;                /* present_test_hidden_skipped_at: g_hid_at's among them */

static int hid_skip(const PresentProfile *pr, const ObsProbe *p)
{
    uint16_t id = p->id;
    size_t i;
    if (!g_hid_ready) {
        memset(g_hid, 0, sizeof g_hid);
        for (i = 0u; i < sizeof g_hid_ids / sizeof g_hid_ids[0]; i++) {
            g_hid[g_hid_ids[i]] = 1u;
        }
        for (i = 0u; i < sizeof g_hid_at / sizeof g_hid_at[0]; i++) {
            g_hid[g_hid_at[i].id] = 2u;
        }
        g_hid_ready = 1;
    }
    if (id >= (uint16_t)OBS_NPROBES || g_hid[id] == 0u || g_hid_mode < 0 ||
        (g_hid_mode == 0 && g_tick_clock != PRESENT_TICK_HOST) || pr == vis() ||
        (pr != g_prof[PRESENT_PROFILE_AMIGA] && pr != g_prof[PRESENT_PROFILE_ATARI_ST] &&
         pr != g_prof[PRESENT_PROFILE_SNES])) {
        return 0;
    }
    if (g_hid[id] == 1u) {
        return 1;
    }
    for (i = 0u; i < sizeof g_hid_at / sizeof g_hid_at[0]; i++) {
        if (g_hid_at[i].id == id && g_hid_at[i].ra == p->ra) {
            g_hid_at_skipped++;
            return 1;
        }
    }
    return 0;
}

/* MODERN-44 (the observer agent's audit, observer44-p0: about 3 % of a map click's game part): the screen-damage and
 * bitmap events, of every core drawing, whose delivery to the Amiga, Atari ST and SNES profiles does nothing: no code
 * of theirs names OBS_SCREEN_DAMAGE or OBS_BITMAP, every branch of their event listeners (pamiga_profile.c event and
 * its subs, the Atari ST's the same files, psnes_profile.c on_event) tests another type first or returns on its own
 * state, and what runs for every event there only reads (pamiga_animation_time).  While such a profile is hidden, under
 * the host clock (as hid_skip), they are not delivered to it; OBS_DRAW stays delivered (their play, modal, ending and
 * SNES status read it) */
static uint64_t g_hid_ev_skipped;               /* the events not delivered so far */

static int hid_event_skip(const PresentProfile *pr, const ObsEvent *e)
{
    if ((e->type != OBS_SCREEN_DAMAGE && e->type != OBS_BITMAP) || g_hid_mode < 0 ||
        (g_hid_mode == 0 && g_tick_clock != PRESENT_TICK_HOST) || pr == vis() ||
        (pr != g_prof[PRESENT_PROFILE_AMIGA] && pr != g_prof[PRESENT_PROFILE_ATARI_ST] &&
         pr != g_prof[PRESENT_PROFILE_SNES])) {
        return 0;
    }
    g_hid_ev_skipped++;
    return 1;
}

static void listen_probe(void *ctx, const ObsProbe *p)
{
    const PresentProfile *pr = (const PresentProfile *)ctx;
    mpass_sync();                              /* MODERN-26 */
    if (hid_skip(pr, p)) {
        g_hid_skipped++;
        return;                                /* MODERN-37 */
    }
    /* MODERN-18: the Birth movie's AdvanceMovie (about 900,000 calls while a world is made, about 2.6 us each through
     * the DOS, Amiga, Atari ST and SNES profiles' probe chains; no profile reads it) reaches a hidden profile only
     * under the virtual clocks: under the host clock its timelines catch up at its next probe or tick */
    if (p->id == OBS_P_AdvanceMovie && g_tick_clock == PRESENT_TICK_HOST && pr != vis() &&
        !(pr == g_prof[PRESENT_PROFILE_DOS] && pbs_view_active())) {
        return;
    }
    pr->on_probe(p);
}

static void listen_map_event(void *ctx, const ObsEvent *e)
{
    mpass_sync();                              /* MODERN-26 */
    (void)ctx;
    pmap_on_event(e);
    pmst_on_event(e);                          /* MODERN-16: the core's place in its startup */
}

static void listen_map_probe(void *ctx, const ObsProbe *p)
{
    mpass_sync();                              /* MODERN-26 */
    (void)ctx;
    pmap_on_probe(p);
    pmod_on_probe(p);                          /* MODERN-02b: the pixel loops' provenance (pmod.h) */
    pmst_on_probe(p);                          /* MODERN-16 */
}

/* extension BS3: the Birth synchronisation's view listens with the DOS profile (pbs_view.h) */
static void listen_bs_probe(void *ctx, const ObsProbe *p)
{
    mpass_sync();                              /* MODERN-26 */
    (void)ctx;
    pbs_view_on_probe(p);
}
#endif

/* MODERN-37: the hidden profiles' skip of the map drawing's probes (listen_probe) under the host clock only (0, the
 * default), under every clock (1: the tests' comparison of a run with it and one without) or never (-1) */
void present_test_hidden_skip(int mode)
{
#if CIV_OBSERVER
    g_hid_mode = mode > 0 ? 1 : mode < 0 ? -1 : 0;
#else
    (void)mode;
#endif
}

/* MODERN-37: the probes not delivered by that skip so far (every hidden profile's count) */
uint64_t present_test_hidden_skipped(void)
{
#if CIV_OBSERVER
    return g_hid_skipped;
#else
    return 0u;
#endif
}

/* MODERN-39: those of them skipped at g_hid_at's sites */
uint64_t present_test_hidden_skipped_at(void)
{
#if CIV_OBSERVER
    return g_hid_at_skipped;
#else
    return 0u;
#endif
}

int present_profiles_init(void)
{
    int i;
    for (i = 0; i < PRESENT_PROFILES; i++) {
        g_prof[i] = NULL;
    }
    g_prof[PRESENT_PROFILE_WINDOWS] = &present_profile_windows;
    g_visible = PRESENT_PROFILE_WINDOWS;
    g_req = -1;
    g_modern_req = -1;
    g_dos_req = -1;                            /* MODERN-52 */
    pbs_view_reset();                          /* extension BS3 */
    pmst_reset();                              /* MODERN-16 */
#if CIV_OBSERVER
    {
        /* in the order the observer delivers to them: Windows, then DOS (DESIGN.md 12.5); MODERN-52: the DOS profile
         * is its instances' dispatcher (present/dosx/pdosx.c) */
        static const PresentProfile *const all[PRESENT_PROFILES] = {&present_profile_windows,
                                                                    &pdosx_profile, &pamiga_profile, &patari_profile,
                                                                    &psnes_profile};
        for (i = 0; i < PRESENT_PROFILES; i++) {
            const PresentProfile *p = all[i];
            if (i != PRESENT_PROFILE_WINDOWS && !p->available(NULL)) {
                continue;                      /* never registered in this run (RV1-6) */
            }
            g_prof[i] = p;
            if (p->reset != NULL) {
                p->reset();
            }
            if (p->on_event != NULL || p->on_probe != NULL) {
                ObsListener l;
                l.on_event = p->on_event != NULL ? listen_event : NULL;
                l.on_probe = p->on_probe != NULL ? listen_probe : NULL;
                l.ctx = (void *)p;
                if (obs_listen(&l) != 0) {
                    return -1;
                }
            }
        }
    }
    if (g_prof[PRESENT_PROFILE_DOS] != NULL) {
        /* extension BS3 (BRIEF-bs.md D6): BS can be active only with the DOS profile registered; its view
         * listens after the DOS profile, so DOS Birth has started when the view sees the Birth's start */
        ObsListener l;
        l.on_event = NULL;
        l.on_probe = listen_bs_probe;
        l.ctx = NULL;
        if (obs_listen(&l) != 0) {
            return -1;
        }
    }
    {
        /* the map layer (extension M) listens after the profiles: its mirror and view snapshot */
        ObsListener l;
        pmap_reset();
        pmod_probe_reset();                    /* MODERN-02b */
        l.on_event = listen_map_event;
        l.on_probe = listen_map_probe;
        l.ctx = NULL;
        if (obs_listen(&l) != 0) {
            return -1;
        }
    }
#endif
    return 0;
}

void present_profile_register(int id, const PresentProfile *p)
{
    if (id < 0 || id >= PRESENT_PROFILES || (id == PRESENT_PROFILE_WINDOWS && p == NULL)) {
        return;
    }
    g_prof[id] = p;
    if (p != NULL && p->reset != NULL) {
        p->reset();
    }
    if (p == NULL && g_visible == id) {
        g_visible = PRESENT_PROFILE_WINDOWS;
    }
    if (p == NULL && g_req == id) {
        g_req = -1;
    }
}

/* MODERN-03c: why the Modern style cannot be chosen (D7: the card's status says the same) */
static const char *modern_refusal(void)
{
    static char text[400];
    const char *why = present_modern_reason();
    if (why == NULL || why[0] == '\0' || strcmp(why, "no pack") == 0) {
        return "The Modern graphics need a Modern pack: put Civ-Modern.zip, or the folder Civ-Modern holding its "
               "manifest.json, in the GameData folder, then restart civ64.";
    }
    snprintf(text, sizeof text, "The Modern pack cannot be used: %s", why);
    return text;
}

/* MODERN-03c: 1 when style s (a profile id or PRESENT_PROFILE_MODERN) can be chosen */
static int style_ok(int s)
{
    if (s == PRESENT_PROFILE_MODERN) {
        return g_prof[PRESENT_PROFILE_WINDOWS] != NULL && present_modern_ready();
    }
    return s >= 0 && s < PRESENT_PROFILES && g_prof[s] != NULL;
}

/* MODERN-52 (present.h): the DOS profile's driver, VGA 0, EGA 1, the PC-98's 2 */
int present_request_dos_driver(int d)
{
#if CIV_OBSERVER
    if (d < 0 || d >= PDOSX_INSTANCES || !(pdosx_enabled() & (1u << d))) {
        return -1;
    }
    g_dos_req = d == pdosx_selected() ? -1 : d;
    return 0;
#else
    return d == 0 ? 0 : -1;
#endif
}

int present_dos_driver_to_come(void)
{
#if CIV_OBSERVER
    return g_dos_req >= 0 ? g_dos_req : pdosx_selected();
#else
    return 0;
#endif
}

int present_dos_driver_shown(void)
{
#if CIV_OBSERVER
    return pdosx_selected();
#else
    return 0;
#endif
}

int present_dos_driver_ready(int d)
{
#if CIV_OBSERVER
    return d >= 0 && d < PDOSX_INSTANCES && (pdosx_enabled() & (1u << d)) != 0u;
#else
    return d == 0;
#endif
}

int present_profile_to_come(void)
{
    int next = g_req >= 0 ? g_req : g_visible;
    int m = g_modern_req >= 0 ? g_modern_req : present_modern_enabled();
    return next == PRESENT_PROFILE_WINDOWS && m && present_modern_ready() ? PRESENT_PROFILE_MODERN : next;
}

/* why profile p cannot be shown in this run */
static const char *refusal(int p)
{
    if (p == PRESENT_PROFILE_MODERN) {
        return modern_refusal();
    }
#if CIV_OBSERVER
    if (p == PRESENT_PROFILE_DOS) {
        const char *why = "";
        (void)pdos_profile.available(&why);
        return why;
    }
    if (p == PRESENT_PROFILE_AMIGA) return pamiga_message();
    if (p == PRESENT_PROFILE_ATARI_ST) return patari_message();
    if (p == PRESENT_PROFILE_SNES) return psnes_message();
    return "There is no such graphics profile.";
#else
    (void)p;
    return "The DOS graphics are not in this build.";    /* draft A 10.2 */
#endif
}

int present_request_profile(int p, const char **reason)
{
    if (p < 0 || p >= PRESENT_PROFILES || g_prof[p] == NULL) {
        if (reason != NULL) {
            *reason = refusal(p);
        }
        return -1;
    }
    g_req = p;
    return 0;
}

int present_start_profile(int p, const char **reason)
{
    if (p == PRESENT_PROFILE_MODERN) {             /* MODERN-03c: the Windows profile with the pack */
        if (!style_ok(p)) {
            if (reason != NULL) {
                *reason = refusal(p);
            }
            return -1;
        }
        present_modern_enable(1);
        p = PRESENT_PROFILE_WINDOWS;
    } else if (p >= 0 && p < PRESENT_PROFILES && g_prof[p] != NULL) {
        present_modern_enable(0);
    }
    g_modern_req = -1;
    if (p < 0 || p >= PRESENT_PROFILES || g_prof[p] == NULL) {
        if (reason != NULL) {
            *reason = refusal(p);
        }
        return -1;
    }
    g_visible = p;
    g_req = -1;
    g_modern_req = -1;
    g_publish_switch_from=-1;
#if CIV_OBSERVER
    if (W16_OBS_GUARD_BEGIN(W16_OBS_IN_OTHER, W16_OBS_OTHER_COMMAND)) {
        wl_read();                             /* (PERF-68: pwl_read and its time) */
        g_menu_read_us = 0u;
        menu_read(0);
        pop_read(0);                           /* MODERN-47 */
        W16_OBS_GUARD_END();
    }
#endif
    if (g_view != NULL) {
        show_all();
    }
    cursor_issue();
    return 0;
}

int present_profile_visible(void)
{
    return g_visible;
}

int present_profile_pending(void)
{
    return g_req;
}

int present_visible_shows_core(void)
{
    return vis()->shows_core_frame();
}

uint8_t present_input_frame(void)
{
    const PresentProfile *p = vis();
    return p->input_frame != NULL ? p->input_frame() : (uint8_t)PI_FRAME_WINDOWS;
}

int present_player_profile(int p)
{
    int next = present_profile_to_come();          /* the style to come (MODERN-03c: Modern beside the profiles) */
    const char *why = NULL;
    if (p == PRESENT_PROFILE_TOGGLE) {
        int step;
        if (next == PRESENT_PROFILE_DOS) {     /* MODERN-52: DOS VGA, DOS EGA, PC-98, then the next profile */
            int d;
            for (d = present_dos_driver_to_come() + 1; d < 3; d++) {
                if (present_dos_driver_ready(d)) {
                    return present_request_dos_driver(d);
                }
            }
        }
        p = next == PRESENT_PROFILE_WINDOWS ? PRESENT_PROFILE_DOS : PRESENT_PROFILE_WINDOWS;
        for (step = 1; step <= PRESENT_PROFILES; step++) {     /* the styles 0..5 in order, Modern after SNES */
            int candidate = (next + step) % (PRESENT_PROFILES + 1);
            if (style_ok(candidate)) { p = candidate; break; }
        }
        if (p == PRESENT_PROFILE_DOS) {
            (void)present_request_dos_driver(0);   /* MODERN-52: the cycle enters DOS at its VGA driver */
        }
    }
    if (style_ok(p)) {
        int base = p == PRESENT_PROFILE_MODERN ? PRESENT_PROFILE_WINDOWS : p;
        int m = p == PRESENT_PROFILE_MODERN;
        if (p == next) {
            return 1;                              /* already the style to come */
        }
        if (base == g_visible) {
            g_req = -1;                            /* back to the visible profile: no switch (Modern at once) */
            g_modern_req = -1;
            present_modern_enable(m);
            return 0;
        }
        if (present_request_profile(base, &why) != 0) {
            return -1;
        }
        g_modern_req = m;                          /* applied with the switch (present_tick_at) */
        return 0;
    }
    why = refusal(p);
    if (p == PRESENT_PROFILE_AMIGA || p == PRESENT_PROFILE_ATARI_ST || p == PRESENT_PROFILE_SNES ||
        p == PRESENT_PROFILE_MODERN) {
        if (g_player_refusals++ == 0u) host_message(HOST_CAPTION, why);
        else host_beep();
        return -1;
    }
    if (g_player_refusals++ == 0u) {
#if CIV_OBSERVER
        /* the store's message, then where to act (draft A 10.2; E.4.3's "once per chord press"
         * corrected to one message per run).  Extension HM: the item is in the window menu's Graphics
         * submenu, written with the ellipsis as the menu shows it (U+2026 is 0x85 in Windows-1252,
         * host_message's code page); after a Locate that recorded the DOS files in this run, which takes
         * them only at the next start, the restart instead of Locate again */
        static const char hint[] = " To use them, choose Graphics > \"Locate DOS files\x85\" in the "
                                   "window menu; the DOS graphics become available the next time "
                                   "civ64 starts.";
        static const char located[] = " The DOS files you located are used from the next start: "
                                      "restart civ64 to use the DOS graphics.";
        const char *h = g_dos_located ? located : g_locate_hint != NULL ? g_locate_hint : hint;
        size_t hn = strlen(h) + 1u;
        char text[640];
        size_t a = strlen(why);
        if (a > sizeof text - hn) {
            a = sizeof text - hn;
        }
        memcpy(text, why, a);
        memcpy(text + a, h, hn);
        host_message(HOST_CAPTION, text);
#else
        host_message(HOST_CAPTION, why);
#endif
    } else {
        host_beep();                               /* later refusals in the run (RV1-8) */
    }
    return -1;
}

uint32_t present_player_refusals(void)
{
    return g_player_refusals;
}

/* extension HM: a "Locate DOS files..." that recorded the DOS files in this run (profile.h) */
void present_set_dos_located(int located)
{
    g_dos_located = located != 0;
}

/* where the back end locates the DOS files, for the refusal's hint (profile.h) */
void present_set_locate_hint(const char *hint)
{
    g_locate_hint = hint;
}

/* ---- extension BS3: the Birth synchronisation (BRIEF-bs.md D6, D7) ------------------------------------- */
int present_birth_sync(int on, const char **reason)
{
    pbs_view_set_enabled(on);
    if (!on) {
        return 0;
    }
#if CIV_OBSERVER
    if (g_prof[PRESENT_PROFILE_DOS] == NULL) {
        if (reason != NULL) {
            *reason = "The DOS graphics are not available in this run: the Windows Birth plays natively.";
        }
        return -1;
    }
    if (pbs_assets_status() != PBS_OK && pbs_assets_open() != PBS_OK) {
        if (reason != NULL) {
            *reason = pbs_assets_message();
        }
        return -1;
    }
    return 0;
#else
    if (reason != NULL) {
        *reason = "The DOS graphics are not in this build.";
    }
    return -1;
#endif
}

int present_birth_sync_active(void)
{
    return pbs_view_active();
}

/* ---- the tick (7.2) ----------------------------------------------------------------------------- */
void present_set_tick_clock(int clock, uint32_t period_us)
{
    g_tick_clock = clock == PRESENT_TICK_HOST ? PRESENT_TICK_HOST
                   : (clock == PRESENT_TICK_EVERY ? PRESENT_TICK_EVERY : PRESENT_TICK_VIRTUAL);   /* extension D6fS-a */
    g_tick_period = period_us >= 1u ? period_us : PRESENT_TICK_PERIOD_US;
    g_tick_last = 0u;
}

void present_get_tick_clock(int *clock, uint32_t *period_us)
{
    *clock = g_tick_clock;
    *period_us = g_tick_period;
}

static int g_unfocused;                 /* MODERN-17: 0 focused (the default), 1 the window lost the keyboard */

void present_set_focus(int focused)
{
    g_unfocused = !focused;
}

int present_focus(void)
{
    return !g_unfocused;
}

uint64_t present_animation_time(uint64_t virtual_now_us)
{
    return g_tick_clock == PRESENT_TICK_HOST ? host_now_us() : virtual_now_us;
}

int present_show_reason(void)
{
    return g_reason;
}

void present_set_hooks(const PresentHooks *h)
{
    if (h == NULL) {
        memset(&g_hooks, 0, sizeof g_hooks);
    } else {
        g_hooks = *h;
    }
    g_sample_next = g_hooks.sample_every_us;   /* the first multiple after 0 */
}

void present_tick(void)
{
#if CIV_OBSERVER
    present_tick_at(w16q_now_us());
#endif
}

static void tick_at_body(uint64_t now);

/* PERF-68 (outside items 1 and 2): under the host clock the core's polls call the tick about 20,000 times a second in
 * its TickCount spins (an attack's 1.05 s, a move's steps) and 1,300 a second at idle, while the window takes a
 * picture at the display's rate at most (tick_gap: 8.3 to 33 ms).  A tick within PRESENT_POLL_GAP_US of the last
 * one that ran does nothing: what it would have done (the profiles' advance to `now`, the reads, the pointer, a show
 * that fell due) the next tick that runs does, with that tick's `now`, as a tick one poll later would.  So each of
 * the spin's polls costs less real time: the classic clock charges 50 us for it whatever it costs, and a spin whose
 * polls cost more than that ran longer than its virtual time (the animations' slowness on a slow or busy machine).
 * Not while something waits for the next tick (a switch, a redraw, a driver, the layout hold), under Modern (its
 * passes' slices run back to back at the ticks), in the Birth synchronisation's view, with a sample hook, in the
 * verify mode or for present_tick_flush (a modal loop's tick); never headless (the virtual clock's ticks are the frame
 * trace's).  A core frame drawn since the last tick that ran (g_core_gen) always runs it: the game's answer to input
 * is shown as soon as before */
#define PRESENT_POLL_GAP_US 1000u
static uint64_t g_poll_ran;                    /* host time + 1 of the last tick that ran (0: none) */
static uint32_t g_poll_gen;                    /* g_core_gen at it */

static int poll_rest(void)
{
    uint64_t t;
    if (!host_clock() || g_req >= 0 || g_modern_req >= 0 || g_dos_req >= 0 || g_wait_redraw ||
        g_publish_switch_from >= 0 || g_mas.on || g_lhold || present_modern_active() || pbs_view_active() ||
        g_hooks.on_sample != NULL || present_verify_on || g_tick_last == UINT64_MAX) {
        g_poll_ran = 0u;                       /* (UINT64_MAX: present_tick_flush's tick, a modal loop's) */
        return 0;
    }
    t = host_now_us();
    if (g_poll_ran != 0u && t + 1u >= g_poll_ran && t + 1u - g_poll_ran < PRESENT_POLL_GAP_US &&
        g_core_gen == g_poll_gen) {
        return 1;
    }
    g_poll_ran = t + 1u;
    g_poll_gen = g_core_gen;
    return 0;
}

void present_tick_at(uint64_t now)
{
    uint64_t psp0;
    if (poll_rest()) {
        return;                                /* PERF-68 (outside 1, 2): the tick of a moment ago stands */
    }
    if (!pspeed_on) {
        tick_at_body(now);
        if (pop_opt() || pop_xf_on(&g_popc)) {
            pop_flush();                       /* MODERN-47: a transform no show of the tick took */
        }
        return;
    }
    psp0 = host_now_us();                      /* MODERN-23: the speed log's tick */
    pspeed_tick_begin(g_core_gen);
    g_in_tick++;                               /* MODERN-26: a wait for the bands inside it is the tick's */
    tick_at_body(now);
    if (pop_opt() || pop_xf_on(&g_popc)) {
        pop_flush();                           /* MODERN-47 */
    }
    g_in_tick--;
    pspeed_add(PSP_TICK, psp0);
}

static void tick_at_body(uint64_t now)
{
    const PresentProfile *p;
    const PresentFrame *f;
    PresentCursor c;
    PresentRect dmg;
    PresentRect out;
    PresentRect pre;                           /* PERF-68: step 7's scale site (scale_fine): out before the layer, */
    int fine = 0;                              /* and whether out's pixels changed are g_chg_rg's */
    int took = 0;                              /* PERF-68 (step 2): step 7 took the frame's damage (vframe) */
    uint64_t tnow = g_tick_clock == PRESENT_TICK_HOST ? host_now_us() : now;
    int changed = 0;
    int mod_redraw;
    int whole_began = 0;                       /* MODERN-27 (item 7) */
    int switched = 0, switch_from = g_visible, birth_switch;
    int i;
    static uint64_t adv_last[PRESENT_PROFILES];   /* MODERN-18: a hidden profile's last advance (host time) */
    if (g_mas.on) {
        if (pmod_compose_busy()) {
            return;                            /* MODERN-26: the pool composes: the window keeps its picture */
        }
        mpass_absorb();                        /* its bands ended: the compose's end, then this tick's work */
    }
    /* MODERN-18: whether this tick may show (profile.h present_show_due) */
    g_show_due = !host_clock() || tnow < g_tick_last || tnow - g_tick_last >= tick_gap();
    /* MODERN-23: the player first (profile.h present_note_input): the animation's steps wait meanwhile */
    g_interact = host_clock() && present_modern_active() && interaction_now();   /* (never headless: its clock) */
    pmod_anim_hold(g_interact || present_verify_on);   /* MODERN-27: the verify mode: the time held */
    /* 1. a pending request: the switch, with its whole-client redraw (8.2) */
    if (g_req >= 0) {
        if(g_publish_switch_from<0)g_publish_switch_from=g_visible;
        if (g_prof[g_req] != NULL) {
            g_visible = g_req;
        }
        g_req = -1;
        switched = 1;
        g_menu_read_us = 0u;
    }
    if (g_modern_req >= 0) {                   /* MODERN-03c: the Modern switch that goes with the request */
        present_modern_enable(g_modern_req);
        g_modern_req = -1;
    }
    /* PERF-68 (step 1's review, its damage check's find; in 1.3.2 too): Modern went off while its base profile stays
     * the visible one (the style chosen back to the Windows graphics: present_player_profile's "Modern at once"; a
     * pack forgotten).  No switch then draws the client again, and the compositor asks for the whole view only while
     * it is active (pmod_take_redraw), so the pack's art stayed in the drawing wherever the game's own damage did not
     * come: the Status window's frame beside a map that the palette's steps redraw, until the game drew there.  The
     * whole client once from the classic frame, as a switch's (step 3's show_all); with a switch, that same one */
    if (g_mod_was && !present_modern_active()) {
        g_wait_redraw = 1;
    }
    g_mod_was = present_modern_active();
#if CIV_OBSERVER
    /* MODERN-52: the DOS driver chosen: its instance shown from now, the map layer moved to it (pmap_model_move: the
     * visible map drawn once by its driver), the whole client redrawn as a switch's.  The map layer moves between the
     * map instance's brackets (a tick inside a DrawMapTile or a unit's move waits for the next one) */
    if (g_dos_req >= 0 && (g_dos_req == pdosx_selected() || pdosx_map->shadow_depth() == 0)) {
        if (pdosx_select(g_dos_req)) {
            pmap_model_move(g_dos_req);
            if (g_visible == PRESENT_PROFILE_DOS && g_publish_switch_from < 0) {
                g_publish_switch_from = PRESENT_PROFILE_DOS;
            }
        }
        g_dos_req = -1;
    }
#endif
    switched=g_publish_switch_from>=0;
    if(switched)switch_from=g_publish_switch_from;
    /* 2. every registered profile advances, visible or not (O6, T2); MODERN-18: under the host clock a hidden one at
     *    the display's rate (the core polls about 20,000 times a second; DOS at every tick while it gives the Birth
     *    synchronisation's view).  MODERN-28: in play (play_now) a hidden one at most every PRESENT_HIDDEN_PLAY_US and
     *    not at all in an interaction under Modern (g_interact: the player first) */
    {
        int32_t at[PRESENT_PROFILES];          /* MODERN-28: the present trace's advance times (adv-t, over 1 ms) */
        int32_t asum = 0;
        int play = host_clock() && play_now();
        for (i = 0; i < PRESENT_PROFILES; i++) {
            at[i] = 0;
            if (g_prof[i] != NULL && g_prof[i]->advance != NULL) {
                uint64_t a0;
                if (host_clock() && i != g_visible && !(i == PRESENT_PROFILE_DOS && pbs_view_active())) {
                    uint64_t per = play && (uint64_t)g_tick_period < PRESENT_HIDDEN_PLAY_US ? PRESENT_HIDDEN_PLAY_US
                                                                                            : (uint64_t)g_tick_period;
                    if ((play && g_interact) || (tnow >= adv_last[i] && tnow - adv_last[i] < per)) {
                        continue;
                    }
                }
                adv_last[i] = tnow;
                a0 = ptrace_on ? host_now_us() : 0u;
                g_prof[i]->advance(now);
                if (ptrace_on) {
                    at[i] = (int32_t)(host_now_us() - a0);
                    asum += at[i];
                }
            }
        }
        if (ptrace_on && asum > 1000) {
            ptrace_note("adv-t", at[PRESENT_PROFILE_DOS], at[PRESENT_PROFILE_AMIGA], at[PRESENT_PROFILE_ATARI_ST],
                        at[PRESENT_PROFILE_SNES]);
        }
    }
    /* 2b. extension BS3 (BRIEF-bs.md 3.2 item 6): the Birth synchronisation's view, after DOS Birth
     *     advanced to this tick, visible or not; a change between the view and the virtual screen
     *     redraws the whole client when the Windows profile is visible (as a switch does) */
    pbs_view_advance(now);
    birth_switch = pbs_view_take_switch() && g_visible == PRESENT_PROFILE_WINDOWS && g_view != NULL;
    if (present_modern_ready()) {
        pmod_prewarm_poll();                   /* MODERN-18: the pack's images decoded ahead (a worker; none headless),
                                                  from before a switch to Modern (its game look first) */
        if (host_clock()) {
            pmod_startup_release(g_game_on && !pmst_shown());   /* MODERN-26: the startup art out while in game */
        }
    }
    {
        uint64_t psp0 = pspeed_on ? host_now_us() : 0u;
        pmst_advance(now);                     /* MODERN-16: Modern's startup screens, visible or not */
        pspeed_add(PSP_STARTUP, psp0);         /* MODERN-23 */
    }
    if (pmst_take_switch() && g_visible == PRESENT_PROFILE_WINDOWS && g_view != NULL) {
        birth_switch = 1;                      /* their frame came or went: the whole client, as a switch */
    }
    /* extension WL: the scene at this tick (the DOS graphics' boxes); PERF-68: put off while the last read is young
     * (wl_read_put_off): read below before this tick composes or shows anything (wl_read: step 3's, 5a's, 6's) */
    g_wl_late = wl_read_put_off(tnow, switched || birth_switch);
    if (!g_wl_late) {
        wl_read();
    }
    menu_read(1);                              /* extension CUR1: the menu areas at this tick */
    pop_read(1);                               /* MODERN-47: the popups at this tick */
#if CIV_OBSERVER
    if (present_modern_active() && g_visible == PRESENT_PROFILE_WINDOWS && !pmst_shown() && pmsk_poll()) {
        g_msk_due = 1;                         /* MODERN-30: the boxes' option rows under the pointer */
    }
#endif
    if(!viewport_ready())return;
    p = vis();
    /* 3. the visible profile's pointer, when it changed (8.5) */
    memset(&c, 0, sizeof c);
    if (p->cursor(&c, &changed) == 1) {
        if (changed || !g_cur_pixels) {
            host_set_cursor_pixels(c.argb, c.w, c.h, c.hx, c.hy);
            g_cur_pixels = 1;
        }
    } else if (g_cur_pixels) {
        cursor_issue();                        /* back to the game's cursor */
    }
    /* 3a. the map layer's world canvas follows the latest state snapshot (extension M, draft D 7.4;
     *     level -1 only): its damage makes the layer pending for step 5 */
    pmap_tick();
    /* MODERN-03b: the presentation's clock is the animation's (never the simulation's); the mirror when Modern just
     * became active, and then the whole view */
    g_mod_now = tnow;
    pmod_set_time(present_verify_on ? 0u : tnow);   /* MODERN-27: the verify mode's composes all at time 0 */
    pmod_ap_fast(host_clock());                 /* MODERN-27: MEMO_APX (pmod_comp.c PMOD_APX_FAST) */
    pmod_sync();
    mod_redraw = pmod_take_redraw();
    if (present_modern_active() && !g_cur_pixels && pmod_cursor_due(tnow)) {
        cursor_issue();                         /* MODERN-03c: the pack cursor's next frame */
    }
    /* Publish only after the target owner and its windowless/input geometry
       have advanced. An earlier draw exposes stale core fallback frames. */
    if ((mod_redraw || birth_switch) && !switched && !g_wait_redraw && mdefer() && !lhold_on() && relayout()) {
        /* MODERN-35: not while the layout hold keeps the picture (Modern's startup screens just went): its end
         * composes the whole view of the followed layout */
        /* MODERN-18: the whole view again (the compositor asks: a city came or changed; Modern's startup screens
         * went): the borders and the classic picture under the composite now, the composite in the
         * pass's slices, the whole client shown when it is complete (show_all's, without its freeze) */
        PresentRect under;
        present_scale(&g_scaler, shown()->px, target(), NULL, &under);
        mpass_clear();
        g_mpend.l = 0;
        g_mpend.t = 0;
        g_mpend.r = shown()->w;
        g_mpend.b = shown()->h;
        g_mpend_any = 1;
        g_mclient = 1;
        g_hold.l = 0;                          /* MODERN-25: the classic picture never shown (MR-01 in play) */
        g_hold.t = 0;
        g_hold.r = g_cw;
        g_hold.b = g_ch;
        mod_redraw = 0;
        birth_switch = 0;
        whole_began = 1;
        cursor_issue();
    }
    if (switched || birth_switch || g_wait_redraw || mod_redraw) {
        if (g_wl_late) {
            wl_read();                         /* PERF-68: the read put off, before the whole view (show_all asks */
            pmap_tick();                       /* the geometry's wait itself); the map layer follows it */
        }
        show_all();
        cursor_issue();
        g_tick_last = tnow;
        budget_after(tnow);                    /* MODERN-18 */
        if (switched && g_hooks.on_switch != NULL) g_hooks.on_switch(now, switch_from, g_visible);
        g_publish_switch_from=-1;
    }
    /* 4. the sample hook (7.4) at the first tick at or after a sample time */
    if (g_hooks.on_sample != NULL && g_hooks.sample_every_us != 0u && now >= g_sample_next) {
        uint64_t k = now / g_hooks.sample_every_us;
        g_hooks.on_sample(k, now);
        g_sample_next = (k + 1u) * g_hooks.sample_every_us;
    }
    if (switched || birth_switch) return;
    if (whole_began && host_clock()) {
        /* MODERN-27 (item 7): the whole view's setup at this tick (the classic picture under it, the pass), its
         * first compose at the next (its prologue: the covers, the columns, the caches; after a switch from the
         * Windows graphics 27 to 74 ms), the core's input and frames between them */
        g_tick_last = tnow;
        g_int_gap = 0u;
        return;
    }
    if (g_lhold && lhold_poll()) {
        return;                                /* MODERN-26: the layout hold: the window keeps its picture */
    }
decide:                                        /* (PERF-68: again from here after a read put off, step 6) */
    /* 5. a profile that shows the core frame shows at the core presents, unless the map layer has
     *    something to show (extension M, draft D 5.3, A-1: a zoom, a view taken, a palette) */
    if ((p->shows_core_frame() && !pmap_pending() && !wl_due() && !pmod_anim_due(tnow, NULL) &&
         !pmod_map_anim_due(tnow) && !g_mpend_any && g_mjobs == 0 && !g_msk_due) || g_view == NULL) {
        return;                                /* extension WL: or the windowless canvas has something to show;
                                                  MODERN-03b: or an animated asset changed its frame; MODERN-18: or
                                                  Modern's deferred core frames; MODERN-30: or an option row */
    }
    /* 5a. the visible frame changed its size (A-B6), or (extension UX3) its pixel aspect: the profile's
     *     square_only changed under the 4:3 option: re-layout, the whole client, the cursor again (the
     *     back end's factors follow the new layout), without the throttle */
    f = shown();                               /* extension WL: the canvas while it shows */
    if ((!p->shows_core_frame() || wl_due()) && relayout_due(f)) {
        if (g_wl_late) {
            wl_read();                         /* PERF-68: the read put off, before the whole view (as step 3's) */
            pmap_tick();
        }
        show_all();
        cursor_issue();
        g_tick_last = tnow;
        budget_after(tnow);                    /* MODERN-18 */
        return;
    }
    /* 6. the throttle: the virtual period headless, the display's period in Win32 (extension D6fS-a: none under
     *    PRESENT_TICK_EVERY); MODERN-18: under the host clock the budget's gap (tick_gap) */
    if ((g_interact || ((g_mpass_dmg || g_mpend_any) && mpass_paints())) && host_clock() &&
        (g_mjobs > 0 || g_mpend_any) && mdefer()) {   /* MODERN-26: the palette's passes at the budget's gaps */
        /* MODERN-23: the player first: the pass's slices back to back (g_int_gap), not at the budget's gap */
        if (tnow >= g_tick_last && tnow - g_tick_last < g_int_gap) {
            return;
        }
    } else if (g_tick_clock != PRESENT_TICK_EVERY && tnow >= g_tick_last && tnow - g_tick_last < tick_gap()) {
        return;
    }
    if (occl_skip()) {
        return;                                /* PERF-68 (outside 5): the window not seen: steps 7 and 8 owed */
    }
    if (g_wl_late) {
        /* PERF-68: this tick goes on to compose and show: the windowless scene's read it put off first, then what a
         * tick does on its read (the geometry's wait, the map layer following it) and steps 5 to 6 decided again on
         * it (a new arrangement: the canvas pending, another layout), so that the canvas is composed on this tick's
         * own read, as when every tick read */
        wl_read();
        if (!viewport_ready()) {
            return;
        }
        pmap_tick();
        goto decide;
    }
    /* MODERN-18: Modern's deferred core frames, a slice of the pass (the pass shows when it is done); the animated
     * assets' step when due, as a pass's last jobs (mdue_add) or a pass of its own; the animated terrain's step when
     * due at step 7, before the damage pending once (the palette's steps come several times a second and would hold
     * it back for good) */
    if (g_mjobs == 0 && !g_mpend_any && mdefer() && mdue_begin(f)) {
        (void)mpass_run(tnow, 0);
        return;
    }
    if (g_mjobs > 0 || g_mpend_any) {
        if (g_mjobs > 0 || g_mterr || !mdefer() || !pmod_anim_due(tnow, NULL)) {
            g_mterr = 0;
            (void)mpass_run(tnow, 0);
            return;
        }
        g_mterr = 1;                           /* the terrain's step first (once: then the pass) */
    }
    /* 7, 8. the visible frame's damage, scaled into the view, the map layer's, and shown (a
     *       profile that shows the core frame has shown its damage at the core presents) */
    memset(&out, 0, sizeof out);
    memset(&dmg, 0, sizeof dmg);
    if (!p->shows_core_frame() || wl_due()) {
        f = vframe(&dmg);                     /* extension WL: the canvas's damage while it shows */
        took = 1;
        present_rect_clip(&dmg, f->w, f->h);
        if (!present_rect_empty(&dmg)) {
            g_site = 1;                        /* PERF-68: a scale site (scale_fine): this scale and the layer below */
            fine = scale_fine(f, &dmg, &out);
            if (!fine) {
                present_scale(&g_scaler, f->px, target(), &dmg, &out);
                g_same = 0;                    /* (the rectangle written whole) */
            }
        }
        g_vpn = -1;                            /* (step 2: an empty damage's parts) */
    }
    g_msk_due = 0;                             /* MODERN-30: layer's overlays paint the changed rows (pmsk_need) */
    pre = out;
    g_lx_wrote = 0;
    g_lx_over = 0;
    g_site = 1;
    layer(f, &out);
    g_site = 0;
    fine = fine && !g_lx_wrote && memcmp(&pre, &out, sizeof out) == 0;
    if (g_lx_wrote) {
        g_same = 0;                            /* (the layer wrote, or may have) */
    }
    if (took) {
        drawn_note(f, &dmg);                   /* (step 2: all of the take scaled) */
    } else if (g_lx_over) {
        g_drawn = NULL;                        /* (step 2: the layer alone put its pixels into the drawing) */
    }
    if (present_rect_empty(&out)) {
        if (g_lay_panels && !p->shows_core_frame() && !present_rect_empty(&dmg)) {
            /* NW-10: the damage lies in the panels' column only (left of and above the client): the back end's
             * panels follow it (host_show with no client part) */
            g_reason = PRESENT_SHOW_TICK;
            host_show(0, 0, 0, 0, f->px, f->w, f->h);
            g_reason = PRESENT_SHOW_NONE;
            g_tick_last = tnow;
        }
        return;
    }
    g_show_rg = fine ? &g_chg_rg : NULL;       /* PERF-68: the pixels this scale changed, for this show alone */
    show(PRESENT_SHOW_TICK, &out, f);
    g_tick_last = tnow;
    budget_after(tnow);                        /* MODERN-18 */
    dck_view(f);                               /* PERF-68: the damage check (off: returns at once; after the budget) */
}

/* ---- extension SL (begin): the tick of a modal slot screen (present/slots.h) -------------------------------- */
/* present_tick_at without step 6's throttle (the back end's modal loop paces itself): the throttle clock's last
 * show is put past every time, so that step 6 passes, and back when nothing was shown */
void present_tick_flush(uint64_t now)
{
    uint64_t last = g_tick_last;
    g_tick_last = UINT64_MAX;
    present_tick_at(now);
    if (g_tick_last == UINT64_MAX) {
        g_tick_last = last;
    }
}
/* ---- extension SL (end) ------------------------------------------------------------------------------------- */

/* ---- diagnostics (draft A 5.3) ------------------------------------------------------------------ */
#if CIV_OBSERVER
static char *put_str(char *s, const char *a)
{
    while (*a != '\0') {
        *s++ = *a++;
    }
    return s;
}

static char *put_dec(char *s, uint32_t v)
{
    char t[10];
    int n = 0;
    do {
        t[n++] = (char)('0' + (int)(v % 10u));
        v /= 10u;
    } while (v != 0u);
    while (n > 0) {
        *s++ = t[--n];
    }
    return s;
}

static char *put_hex8(char *s, uint32_t v)
{
    static const char hx[] = "0123456789ABCDEF";
    int i;
    for (i = 7; i >= 0; i--) {
        *s++ = hx[(v >> (4 * i)) & 15u];
    }
    return s;
}
#endif

void present_diag_log(void)
{
#if CIV_OBSERVER
    const W16qDiag *d = w16q_diag();
    uint32_t n = d->nlast < W16Q_DIAG_LAST ? d->nlast : W16Q_DIAG_LAST;
    uint32_t k;
    char line[1024];                           /* the longest: the map layer's (pmap_diag) */
    char *s = line;
    int i;
    s = put_str(s, "presentation-diag bad_reads ");
    s = put_dec(s, d->bad_reads);
    s = put_str(s, " bad_handles ");
    s = put_dec(s, d->bad_handles);
    s = put_str(s, " forbidden ");
    s = put_dec(s, d->forbidden);
    s = put_str(s, " dropped ");
    s = put_dec(s, d->dropped);
    s = put_str(s, " rgn_overflows ");
    s = put_dec(s, d->rgn_overflows);
    s = put_str(s, " records ");
    s = put_dec(s, d->nlast);
    *s = '\0';
    host_log(line);
    for (k = 0u; k < n; k++) {
        s = put_str(line, "presentation-diag last ");
        s = put_hex8(s, d->last[k].p);
        s = put_str(s, " probe ");
        s = put_dec(s, d->last[k].probe);
        *s = '\0';
        host_log(line);
    }
    s = put_str(line, "presentation-diag pdos");
    for (i = 0; i < PDOS_DIAG_COUNT; i++) {
        s = put_str(s, " ");
        s = put_str(s, pdos_diag_name(i));
        s = put_str(s, " ");
        s = put_dec(s, pdos_diag_count(i));
    }
    *s = '\0';
    host_log(line);
    s = put_str(line, "presentation-diag pdos_rows");     /* extension D5f: the gate's counters by scene row */
    for (i = 0; i < pdos_diag_rows(); i++) {
        uint32_t c[PDOS_DR_COUNT];
        uint16_t row = pdos_diag_row_at(i, c);
        int kc;
        for (kc = 0; kc < PDOS_DR_COUNT; kc++) {
            if (c[kc] != 0u && (size_t)(s - line) < sizeof line - 48u) {
                s = put_str(s, " r");
                s = put_dec(s, row);
                s = put_str(s, ".");
                s = put_str(s, pdos_diag_row_name(kc));
                s = put_str(s, " ");
                s = put_dec(s, c[kc]);
            }
        }
    }
    *s = '\0';
    host_log(line);
    s = put_str(line, "presentation-diag ");
    s = put_str(s, pmap_diag());               /* the map layer (extension M) */
    *s = '\0';
    host_log(line);
    s = put_str(line, "presentation-diag ");
    s = put_str(s, pbs_view_diag());           /* the Birth synchronisation (extension BS3) */
    *s = '\0';
    host_log(line);
    s = put_str(line, "presentation-diag ");
    s = put_str(s, pmst_diag());               /* MODERN-16: Modern's startup screens */
    *s = '\0';
    host_log(line);
    s = put_str(line, "presentation-diag ");
    s = put_str(s, pdos_reskin_diag());        /* the menu bar's and the A boxes' places (extension D6f) */
    *s = '\0';
    host_log(line);
    s = put_str(line, "presentation-diag ");
    s = put_str(s, pdos_reskin_diag2());       /* the A box's section and DOS place (extension D6fSd) */
    *s = '\0';
    host_log(line);
#endif
}
