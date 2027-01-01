/*
 * pmap.h - the map layer: the game's map window zoomed in the presented picture (extension prompt
 * 5.8, Z-1..Z-3; DESIGN.md 12.9..12.11; claude/port/docs/verify/ext-d1-draft-D.md, revision 3, with
 * ext-d1-decisions.md area D).  Portable C (prompt 1).
 *
 * The zoom has fifteen levels (decision C1, the user's direction; the finer steps the user's request of 2026-12-22,
 * unit ZF, docs/ext-ZF-record.md): 0, the default, shows the game as it is (no layer); +1..+7 enlarge the frame's own
 * scale in steps of about a tenth up to double, -1..-7 reduce it to half, over the client of the map window (class CIV, WdwMapProc 1208:0054).  The layer is drawn in host pixels after the scaler, into the
 * view buffer, clipped to the client's visible region; in view it shows the core's own map pixels
 * (the mirror M: the virtual screen where the client is visible, the map port's bitmap where it is
 * covered, D 6.1); out of view (the ring, the levels below 0 only) the world canvas the Windows rules draw from
 * the latest state snapshot (D 7, Mb1).  Extension D6d: in the DOS profile the same layer shows the DOS
 * map: in view the DOS rule set's shadows (D 6.2), the ring the DOS world canvas (D 14.9), in the play
 * palette (D 14.7).  Input over the layer is mapped back to virtual-screen points (D 12.1) and a
 * left press on a ring square becomes the small-map click that recentres the map there (D 12.2).
 *
 * P0 (D 1): the zoom state lives here and never reaches present_game_screen(_follow), the virtual
 * screen, the core frame or the base trace.  The emulation is read only through w16q_* (inside the
 * observer's guard: the probe and event listeners, pmap_on_core_present, the tick, the filter
 * stage); nothing here calls a w16 API, writes emulated memory, allocates in the emulation or draws
 * a random number.  pmap_request_zoom, pmap_overlay, pmap_hit and pmap_layer_point read only this
 * module's own copies, so the back ends may call them from their window procedures.
 *
 * Under CIV_OBSERVER 0 (build.cmd checked noobs) there is no layer: the level stays 0, every request
 * is refused ("not in this build") and the other entries do nothing (draft A 9, D 1).
 */
#ifndef CIV_PRESENT_PMAP_H
#define CIV_PRESENT_PMAP_H

#include <stdint.h>

#include "frame.h"
#include "host.h"

struct ObsEvent;   /* observe.h */
struct ObsProbe;

/* the levels (unit ZF, the user's request of 2026-12-22): -7 halves, 0 is the default, +7 doubles the frame's own
 * scale; -3 (three quarters) and +4 (one and a half) are the in-between levels of 2026-10-24, so every size of the
 * earlier builds is still one of the levels */
enum { PMAP_ZOOM_OUT = -7, PMAP_ZOOM_3_4 = -3, PMAP_ZOOM_DEFAULT = 0, PMAP_ZOOM_3_2 = 4, PMAP_ZOOM_IN = 7 };
/* z = *p / *q, a level's factor on the frame's own scale (pmap_zoom.c): whole thirty-seconds, so that at a whole
 * frame scale every map square (32 map pixels) is the same whole number of host pixels.  A level that does not exist:
 * 1 / 1 */
void pmap_zoom_ratio(int level, int32_t *p, int32_t *q);

#define PMAP_WORLD_W 2560          /* world pixels: 80 x 50 squares of 32 x 32 map pixels */
#define PMAP_WORLD_H 1600
#define PMAP_VIS_MAX 64            /* a visible region of more rectangles leaves the layer off (5.1) */
#define PMAP_OWN_MAX 256           /* MODERN-46: the own region's rectangles (PmapMap.own) */
#define PMAP_MIN_LAYER 96          /* a level in needs 3 x 3 squares in the layer (4.3) */

/* ---- the run (observe.c, present.c) -------------------------------------------------------------- */
/* Level 0, no map window, no view, no layer, nothing pending (obs_init, before the core runs). */
void pmap_reset(void);
/* The observer's listener (obs_init registers it after the profiles): the map port's bitmap damage
 * (OBS_BITMAP) for M; the view snapshot at DrawTilesToPort and RedrawMapRect exits (D 7.1, 8); the
 * active unit at BlinkActiveUnitUntilInput and AnimateUnitMove entries (D 11.3). */
void pmap_on_event(const struct ObsEvent *e);
void pmap_on_probe(const struct ObsProbe *p);
/* Every core present, in every profile, whatever the level (present_core_frame; D 6.1, A-2): the map
 * window is read again, M takes the changed client pixels, the layer notes its damage; at level -1
 * the world canvas follows the latest snapshot (D 7.4). */
void pmap_on_core_present(const uint8_t *screen, int32_t w, int32_t h, const uint8_t *rgb768,
                          PresentRect r);
/* The tick (present_tick, inside the observer's guard, before the layer's show): at level -1 the
 * world canvas follows the latest snapshot and damages the layer where it changed (D 7.4). */
void pmap_tick(void);

/* ---- the zoom (pmap_zoom.c) ---------------------------------------------------------------------- */
/* A request for a level PMAP_ZOOM_OUT..PMAP_ZOOM_IN (chords, wheel, menu, --zoom, the harness's zoom command): 0, or
 * -1 with the reason ("map window too small" for a level in below 3 x 3 squares, D 4.3).  `anchored`: the
 * world pixel under the host point (hx, hy) stays there (the wheel, D 11.1); else the client's
 * centre stays at the layer's centre.  Without a map window the level is kept and applies when one
 * exists (D 4.3).  The layer shows at the next show (the tick, A-1). */
int pmap_request_zoom(int level, int anchored, int32_t hx, int32_t hy, const char **reason);
/* A host command of the arrival stage (input.h PI_CMD_ZOOM_IN, _OUT, _RESET; `steps` whole wheel
 * steps, `at` 1 for the wheel's anchor at (hx, hy)): the level clamped to the levels there are
 * (several steps in: to the last one the map window is large enough for), then pmap_request_zoom.  0 changed, 1 unchanged (already at that level), -1 refused (reason). */
int pmap_zoom_command(int cmd, int steps, int at, int32_t hx, int32_t hy, const char **reason);
int pmap_level(void);
/* 1 when one more step in from the current level would be refused now, or there is none (+7): the system menu
 * grays "Zoom in" (D 13) */
int pmap_in_refused(void);

/* ---- the layer (pmap_layer.c; A-1, A-2) --------------------------------------------------------- */
/* 1 when the layer has something to show without a core present (a zoom, a pan, the palette, a
 * ring update, a base area to give back): the tick then shows (A-1). */
int pmap_pending(void);
/* A-2's first half: the logical rectangle of the base frame that the layer covered and covers no
 * longer (a level back to 0, a dialog, a moved window): 1, and present.c scales it from the visible
 * frame into the view before pmap_overlay.  0: nothing to give back. */
int pmap_restore(PresentRect *logical);
/* A-2: after every write of the base frame into the view (CORE, TICK and VIEW shows) and before
 * host_show.  *host_damage holds the client rectangle the scaler just wrote (may be empty): the
 * layer's pixels there are put back, the layer's own damage is rendered, and what was written is
 * united into *host_damage. */
void pmap_overlay(uint32_t *view, int32_t cw, int32_t ch, PresentRect *host_damage);
/* 1 while the layer was drawn at the last overlay (presented.log's zoom fields, A-6) */
int pmap_active(void);
/* MODERN-41: the largest client rectangle the layer's next overlay paints whole (the Windows graphics' layer over a
 * client of cw x ch: its put writes every pixel there, the base frame's pixels under it unseen): 1 and *r, else 0 */
int pmap_layer_cover(int32_t cw, int32_t ch, PresentRect *r);
/* the layer's index image (8 bits per host pixel over the clip's bounding box; NULL when not
 * active): profiles.log's map hash (A-6) */
const uint8_t *pmap_layer_image(int32_t *w, int32_t *h);
/* ---- extension D6d (draft D 16.3, A-6: profiles.log's `map` hash per profile) ----
 * The layer of profile `prof` (PRESENT_PROFILE_WINDOWS or _DOS) rendered whole now over the current clip's bounding
 * box from that profile's sources, whichever profile is visible, as XRGB in that profile's current palette (*w x *h
 * pixels), valid until the next call.  NULL (and 0 x 0) when the level is 0, the layer has no current geometry and
 * clip, or the profile's in-view source is missing (M not taken, the DOS profile not registered, M_dos not filled
 * yet).  At level -1 that profile's world canvas is brought up to date first (inside the observer's guard: the
 * tick's sample hook). */
const uint32_t *pmap_layer_sample(int prof, int32_t *w, int32_t *h);
/* ---- end of extension D6d ---- */

/* ---- extension SNZ (OPT-GFX-SNES-04; docs/snes-graphics-record.md 15): the SNES graphics' sources of the layer.
 * Their play frame (psnes_play.c) sets them while it is shown; the layer then draws them for the SNES profile (as it
 * draws M and G_win for the Windows profile): in the client mirror's extent its pixels, beyond the poles black, else
 * the SNES world canvas (psnes_zoom.c, levels out only).  The geometry, the clip and the input stay the layer's. */
typedef struct PmapSnesSrc {
    const uint8_t *m;                     /* the map client's indices as last drawn, mw x mh, for the view whose */
    int32_t mxv, myv, mw, mh;             /* world origin was (mxv, myv) */
    const uint8_t *ring;                  /* the world's indices, PMAP_WORLD_W x PMAP_WORLD_H (NULL: not drawn) */
    const uint32_t *pal;                  /* the indices' XRGB, 256 entries */
    uint32_t pal_gen;                     /* changes whenever pal changes (the waves' steps) */
    uint8_t black;                        /* the index of black: beyond the poles, the world not drawn */
} PmapSnesSrc;
/* The sources (copied; the pointers stay the caller's and valid until the next call), or NULL: none (the layer draws
 * the Windows profile's).  A new extent of the mirror or a new world damages the layer there. */
void pmap_snes_source(const PmapSnesSrc *src);
/* The layer drawn again from them over world pixels [x0, x1) x [y0, y1): with copies 1 also over every east-west copy
 * of them the layer shows (the world's squares), with 0 there only (the mirror's pixels). */
void pmap_snes_damage(int64_t x0, int64_t y0, int64_t x1, int64_t y1, int copies);
/* ---- end of extension SNZ ---- */

/* ---- input (pmap_input.c; D 12) ---------------------------------------------------------------- */
enum { PMAP_PT_NONE = 0,     /* not in the layer: the visible frame's mapping applies */
       PMAP_PT_VIEW,         /* in view, the client pixel visible */
       PMAP_PT_COVERED,      /* in view, the client pixel covered by a window */
       PMAP_PT_RING,         /* a ring square (level -1) */
       PMAP_PT_POLE };       /* beyond the poles */
typedef struct PmapPt {
    int kind;                /* PMAP_PT_* (the values of input.h's PI_LAYER_*) */
    int32_t sx, sy;          /* the virtual-screen point: in view, or the clamped nearest point */
    int16_t col, row;        /* the world square (PMAP_PT_RING) */
} PmapPt;
/* 1: the host point is over the layer or over the map client's visible host region (the wheel,
 * D 12.3) */
int pmap_hit(int32_t hx, int32_t hy);
/* D 12.1: the host point's class (out->kind), 1 when it lies in the layer, else 0 (NONE) */
int pmap_layer_point(int32_t hx, int32_t hy, PmapPt *out);
/* D 12.2, the filter stage's frame 4 (input.c, inside the observer's guard): a ring press gives a
 * move and the press at the equivalent small-map point (2), or 0 when the small map cannot take it;
 * its moves give 0; its release the release at the same point (1), or 0 when the press was not
 * delivered.  Every output event is frame 0. */
int pmap_filter_ring(const HostEvent *ev, HostEvent *out, int max);

/* ---- the view snapshot (D 7.1, 8) ------------------------------------------------------------- */
typedef struct PmapView {
    int32_t xv, yv, cw, ch, cols, rows;   /* the client's world origin (32 * g_mapViewLeft +
                                             g_mapScrollX, ...), the client size of g_mapWindowPort's
                                             rect, g_mapViewCols 1408:00CA, g_mapViewRows 1408:00C8 */
    uint16_t hwnd;
    uint8_t constructor_initial;          /* constructor-published map still awaiting its first nonzero
                                             core viewer mask; same-map redraws preserve this provenance */
    uint32_t gen;                         /* increments at every view taken (0: none yet) */
    /* MODERN-49 (scroll49): the game's latest setting of its view at +1 or +2 (SetMapViewAndRedraw, extension MZI's
     * request: the middle square it asked for, before SetMapViewOrigin's limits), counted when its view is taken:
     * req is the count (0: none yet; kept from view to view), (req_col, req_row) that square. The Amiga and Atari ST
     * play pages centre their own camera on it (pamiga_play.c), as the zoom layer does (pmap_centre_square). */
    uint32_t req;
    int32_t req_col, req_row;
} PmapView;
const PmapView *pmap_view_current(void);

/* ---- the read interface (D 7.2, RV2-6; pmap_state.c) ----------------------------------------- */
/* The inputs of the Windows rules: the latest state snapshot (D 7.1), or live memory (the mirror
 * checks, at a probe).  Out-of-range reads return 0 (a zero record) and count map_bad_read; px
 * outside 320 x 200 is 0 without a count, as GetScreenBufferPixel 11E8:0DCF returns it. */
typedef struct PmapSrc {
    uint8_t (*px)(const struct PmapSrc *s, int32_t x, int32_t y);    /* g_lpScreenBuffer pixel */
    uint8_t (*vis)(const struct PmapSrc *s, int32_t index);          /* g_tileVisibility, -1..4000 */
    const uint8_t *(*unit)(const struct PmapSrc *s, int civ, int u); /* 12-byte record */
    const uint8_t *(*city)(const struct PmapSrc *s, int i);          /* 28-byte record */
    const char *(*name)(const struct PmapSrc *s, int name_index);    /* NUL-terminated */
    int16_t human, reveal, draw_mode, viewer_mask, seed;  /* 12D8:4300, 12D8:4302, 1330:400C,
                                                             1408:00CC, g_randomSeed 13C0:0000 */
    /* the rule tables, copied with the state (Mb1; the design names them "read once"): */
    const int16_t *tbm;                   /* g_terrainByMapColor 12D8:0000 as 256 words: GetTerrainType
                                             1110:16C0 indexes it by the pixel */
    const int16_t *dir_dx, *dir_dy;       /* g_dirDX 12C8:0000, g_dirDY 12D0:0000, directions 0..8 */
    const uint8_t *unit_types;            /* g_unitTypes 1420:1A38, 28 x 22 bytes */
    const uint8_t *terrain_types;         /* g_terrainTypes 1420:17D4, 24 x 8 bytes */
    uint32_t gen;                         /* the snapshot's generation (0: none yet; live: 0) */
    int16_t city_mode;                    /* g_cityScreenMapMode 1330:0000 (live only; a snapshot
                                             takes 0, the main map's rules: Mb1) */
    const void *ctx;
} PmapSrc;
/* The latest snapshot's reader, never NULL (all zero before the first trigger).  Valid until the
 * next trigger: read it inside one callback. */
const PmapSrc *pmap_src_current(void);
/* Observer-only live reader. Record/name pointers are short-lived; copy them
 * before another query. Allows other profiles to display current city state. */
const PmapSrc *pmap_src_live(void);

/* Read-only game semantics shared by graphics profiles. These retain the
 * recovered Win16 rules; a renderer supplies only its artwork and layout. */
int mw_terrain(const PmapSrc *s, int x, int y);
int mw_known(const PmapSrc *s, int x, int y);
int mw_special(const PmapSrc *s, int x, int y);
int mw_hut(const PmapSrc *s, int terrain, int x, int y);
int mw_city_at(const PmapSrc *s, int x, int y);
int mw_unit_at(const PmapSrc *s, int x, int y, int *civ);
int mw_top_unit(const PmapSrc *s, int x, int y, int *civ);

/* the module's counters as one line (presentation-diag.log, the Win32 debug log) */
const char *pmap_diag(void);

/* ---- extension MZW (pmap_smrect.c; ext-MZW-record.md) ---- */
/* 1 when the World Map's patch at -1 or +1 currently replaces the Windows profile's frame (g_win) pixel (x, y)
 * (screen coordinates): a border pixel of the zoom rectangle or a hidden pixel of the core's frame, where g_win is
 * not the RGB conversion of the virtual screen by design; else 0 (always 0 under CIV_OBSERVER 0).  The harness's
 * relation check (--presented) admits exactly these pixels. */
int pmap_smrect_owns(int32_t x, int32_t y);
/* ---- end of extension MZW ---- */

/* ---- the mirror checks (D 10, M1 and M2 of decision C2; pmap_check.c; the harness's --mirror) --- */
/* From now on the checks key, render and settled run inside the observer's listener, reading only
 * through w16q_* and drawing only on their own memory.  `line` receives each settled check and each
 * mismatch as one line of mirror.log without its newline (D 10.2).  Mode 2 (extension D6a, M2) adds
 * the Windows rule set of the map display model (pmap_model.c) and the present check at every core
 * present; it needs the DOS profile registered (its shadow engine, draft B B19).  0, or -1 when refused
 * (a mode other than 1 and 2, mode 2 without the DOS profile; every mode under CIV_OBSERVER 0). */
int pmap_mirror_start(int mode, void (*line)(void *ctx, const char *text), void *ctx);
/* The end line ("end mirror checks N mismatches M unexplained U ..."; U is 0 in mode 1), then the
 * checks stop. */
void pmap_mirror_end(void);

/* ---- test seams (tests/test_map.c) -------------------------------------------------------------- */
/* the map window as pmap_on_core_present reads it (screen coordinates) */
typedef struct PmapMap {
    uint16_t hwnd;                        /* 0: no map window */
    uint8_t shown, iconic;
    int32_t cx, cy, cw, ch;               /* the client's screen origin and size */
    int nvis;                             /* the visible region's rectangles; -1: more than VIS_MAX */
    PresentRect vis[PMAP_VIS_MAX];
    uint8_t band;                         /* a move or size outline shown: its outer rectangle and */
    PresentRect band_outer;               /* width (w16q_sys_track) */
    int32_t band_w;
    /* ---- extension D6fS-a: the client's region on the A canvas of the DOS graphics: without the open popups and the
     * windows the DOS graphics hide (w16q_wnd_client_vis_skip, pdos_reskin_hidden_wnds), which the DOS map element
     * and, in the DOS profile, the layer draw over (pmap_a_vis); a_set 0 (a test's map): the visible region serves */
    uint8_t a_set;
    int navis;                            /* -1: more than VIS_MAX */
    PresentRect avis[PMAP_VIS_MAX];
    /* ---- end of extension D6fS-a ---- */
    /* ---- MODERN-46: the client's own region, whose screen pixels and words are the map's: the visible region less the
     * window rectangle of each frameless top-level window above the map's top-level window.  NW-09d leaves such a
     * window's frame and caption rows in the visible region, but the screen there keeps the frame w16 drew until the
     * map paints them again (the map does not while a modal window is open), and the back end's frame covers them.
     * M takes the screen (fill_m) and the layer the screen's words (pmap_point_own) only here.  own_set 0 (a test's
     * map): the visible region serves; nown -1: more than PMAP_OWN_MAX, no screen pixel taken (the port bitmap's) */
    uint8_t own_set;
    int nown;
    PresentRect own[PMAP_OWN_MAX];
    /* ---- end of MODERN-46 ---- */
} PmapMap;
/* the small map as the filter stage reads it (D 12.2) */
typedef struct PmapSmMap {
    uint8_t usable;                       /* shown, enabled, not iconic, data->visible set */
    int32_t cx, cy, cw, ch;               /* its client (screen) */
    int nvis;
    PresentRect vis[PMAP_VIS_MAX];
    int32_t fl, ft, fr, fb;               /* g_smMapViewFrame 1420:B3CC */
    int32_t scale;                        /* g_smMapScale 1410:0000 */
    int32_t view_left, view_top, cols, rows;
    /* ---- extension MZW (the World Map's rectangle at -1 and +1, pmap_smrect.c) ---- */
    uint16_t hwnd;                        /* its window (g_worldMapWindowPort 12B0:001C +0) */
    uint8_t drawn;                        /* shown, not iconic, data->visible set: DrawSmTiles draws it */
    /* ---- end of extension MZW ---- */
} PmapSmMap;
/* Tests: the map window and the view (NULL view: none) as given, M filled with `fill` (each pixel
 * its client column's low byte when fill is negative); the emulation is then never read for them. */
void pmap_test_map(const PmapMap *m, const PmapView *v, int fill);
/* Tests: the small map as given (NULL: read the emulation again). */
void pmap_test_smmap(const PmapSmMap *s);
/* The small map now (pmap_input.c's read_smmap; pmap_test_smmap's in tests): 1, or 0 when it cannot be read; and the
 * zoom levels' rectangle on its client now (pmap_smrect.c; FrameRect's l, t, r + 2, b + 2): 1, or 0 at level 0.
 * Inside the observer's guard (a profile drawing the World Map in its own art: psnes_world.c). */
int pmap_smmap_read(PmapSmMap *o);
int pmap_smrect_rect(PresentRect *out);

/* ---- extension WLM (windowless play over a covered map client; the user's report of 2026-10-26) ----
 * M, the core's map client as pmap_on_core_present keeps it at every level (the virtual screen where the client is
 * visible, the map port's bitmap where a window covers it), for the windowless canvas (wl.c), which fills the
 * covered parts of its map piece from it instead of leaving them black.  1 with *out filled when M is the client of
 * window hwnd at its current size; 0 otherwise (and always under CIV_OBSERVER 0).  Read only this module's copies. */
typedef struct PmapMirror {
    int32_t cx, cy, cw, ch;               /* the client (screen coordinates) */
    const uint8_t *m;                     /* cw x ch physical indices */
    const uint32_t *pal;                  /* their XRGB (the system palette of the latest core present) */
    /* DISPLAY-69: M's provenance words beside m (MODERN-34: the port bitmap's top and below planes where it took the
     * bitmap's pixels), cw x ch each; NULL without them (the provenance switch off).  The Modern compose's hole pass
     * (pmod_comp.c hole_pass) composes the canvas's covered client from them */
    const uint32_t *top, *below;
} PmapMirror;
int pmap_client_mirror(uint16_t hwnd, PmapMirror *out);
/* the screen rectangle of M taken again since the last call (covered parts included): 1, or 0 when none */
int pmap_client_mirror_damage(PresentRect *screen);
/* ---- end of extension WLM ---- */

/* ---- MODERN-42 (pmap_inview.c): M read at its own world origin, the view at its last refill (the view snapshot of a
 * redraw comes before its present: until then M shows the old view).  pmap_m_in: 1 when world pixel (x, y) lies in M;
 * pmap_m_at, pmap_m_word_at: its index and its top or below word there (in M only); pmap_m_origin: the origin.  Under
 * CIV_OBSERVER only, as M ---- */
int pmap_m_in(int64_t x, int64_t y);
uint8_t pmap_m_at(int64_t x, int64_t y);
uint32_t pmap_m_word_at(int64_t x, int64_t y, int below);
void pmap_m_origin(int32_t *x, int32_t *y);
/* the cause the zoom layer's next whole damage (pmap_layer_damage_all) names in the speed log's F line: a constant
 * string (pmap_layer.c) */
void pmap_layer_damage_why(const char *why);
/* Tests: the zoom layer's shifts made so far (pmap_layer.c) */
uint64_t pmap_test_layer_shifts(void);
/* ---- end of MODERN-42 ---- */
/* ---- MODERN-43: tests: the view moves the layer held for M's refill (pmap_layer.c); M's origin set to (x, y) as at
 * a refill for that view (pmap_inview.c) ---- */
uint64_t pmap_test_layer_holds(void);
void pmap_test_m_origin(int32_t x, int32_t y);
/* MODERN-43: tests: the host pixels the palette steps put again so far (pmap_layer.c) */
uint64_t pmap_test_layer_palette_px(void);
/* ---- MODERN-44 (pmap_layer.c): the verify mode (present.h present_verify_on, a diagnosis): at the next overlay that
 * publishes the Modern layer, every kept pixel of the layer's clip is put afresh into a copy and compared with the
 * view (mm_verify over the whole clip): an X line with stale `stale` (startup's F9: an invalidation skipped).  Nothing
 * outside the verify mode.  Tests: pmap_test_m_open: a view draw open (1: M's refills incomplete) or closed (0: as a
 * complete refill) (pmap_inview.c); the bad pixels of the completed-source check (stale 13) so far; the overlays that
 * kept the last complete picture so far ---- */
void pmap_layer_verify_kept(int stale);
void pmap_test_m_open(int open);
uint64_t pmap_test_layer_stale13(void);
uint64_t pmap_test_layer_hold_overlays(void);
/* ---- end of MODERN-44 ---- */
/* ---- MODERN-45 (pmap_layer.c): a clip change that keeps the image is local (the pixels the layer no longer covers
 * given back, those it covers anew rendered and put; the verify mode: the new clip compared at the next publication,
 * stale 14).  Tests: the local clip changes so far, the whole ones so far ---- */
uint64_t pmap_test_layer_clip_local(void);
uint64_t pmap_test_layer_clip_whole(void);
/* Every client rectangle the layer's next overlay paints whole, under pmap_layer_cover's conditions (the Windows
 * graphics' layer drawn over a client of cw x ch; else 0): the layer's clip rectangles (disjoint, non-empty, host
 * client pixels as pmap_layer_cover's; its rectangle is the largest of them), at most max into out (more: the largest
 * max of them, in no particular order); their count.  Valid until the next pmap_restore / pmap_overlay (either may
 * change the clip), as pmap_layer_cover's */
int pmap_layer_covers(int32_t cw, int32_t ch, PresentRect *out, int max);
/* ---- end of MODERN-45 ---- */
/* ---- FILTER-65 (present/psmooth.h): the drawn layer's lattice, for the filters of the finished picture.  1 while the
 * layer was drawn at the last overlay: *box its clip's bounding box and *rects its *n clip rectangles (client pixels;
 * valid until the next pmap_restore / pmap_overlay), and the geometry: client column hx shows world column
 * *xo + floor((hx - *l) * *nx / *dx), likewise the rows.  0: no layer ---- */
int pmap_layer_lattice(PresentRect *box, const PresentRect **rects, int *n, int32_t *l, int32_t *t, int64_t *nx,
                       int64_t *dx, int64_t *ny, int64_t *dy, int32_t *xo, int32_t *yo);
/* ---- MODERN-47 (popup; pmap_layer.c): the popup layer's timing over the zoom layer (present.c pop_map).  *gen: the
 * clip's generation (each change of the clip drawn: local, whole, drawn, no longer drawn).  0: the layer is not drawn,
 * or is the DOS profile's (its boxes drawn over the layer, not cut from its clip); else *box the clip's bounding box
 * (client pixels) and the bits 1 (drawn), 2 (no pixels given back wait for their compose), 4 (an overlay published
 * the clip's pixels since its last change) ---- */
int pmap_layer_pop(PresentRect *box, uint32_t *gen);

/* ---- OPT-GFX-SNES-04 (the SNES graphics' map, psnes_profile.c) ----
 * The map window as pmap_on_core_present read it last (hwnd 0: none; always none under CIV_OBSERVER 0), and what is
 * drawn on the screen over the windows (an open menu's popups, the move or size outline's strips): at most `max`
 * rectangles (screen coordinates) into excl, their count.  Read only this module's copies and the menu state. */
const PmapMap *pmap_map_current(void);
int pmap_map_exclusions(PresentRect *excl, int max);
/* ---- end of OPT-GFX-SNES-04 ---- */

#endif /* CIV_PRESENT_PMAP_H */
