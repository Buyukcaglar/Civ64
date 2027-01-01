/*
 * pmap_int.h - the map layer's state shared by its files (pmap.h; extension M,
 * claude/port/docs/verify/ext-d1-draft-D.md 3).  Not for the rest of present/.  Portable C.
 *
 * World pixels are linear: X may lie outside [0, 2560) (east-west wrap, D 4.4); the in-view
 * rectangle is [xv, xv + cw) x [yv, yv + ch) of the view snapshot; every other copy of a square is
 * ring.  Host coordinates are the view buffer's (the back end's client).
 */
#ifndef CIV_PRESENT_PMAP_INT_H
#define CIV_PRESENT_PMAP_INT_H

#include <stdint.h>

#include "pmap.h"
#include "scale.h"
#include "w16_obs.h"

#define PMAP_BLACK 0u               /* Windows: the physical index of BLACK_BRUSH (static entry 0) */
#define PMAP_RECTS_MAX 512          /* the clip's host rectangles after the outline is cut out */

/* anchors of the next geometry (D 11) */
enum { PMAP_ANCHOR_KEEP = 0,        /* the world pixel at the layer's host centre stays */
       PMAP_ANCHOR_CENTRE,          /* the client's centre at the layer's centre (a new level) */
       PMAP_ANCHOR_WHEEL };         /* the world pixel ax, ay stays under host point ahx, ahy */

/* the layer's geometry (D 4.2): host column hx in [rc.l, rc.r) shows world column
 * xo + floor((hx - rc.l) * nx / dx), likewise the rows */
typedef struct PmapGeo {
    int valid;
    int level;
    PresentLayout L;                /* the layout it was made for */
    PresentRect client;             /* the client (logical = screen) it was made for */
    PresentRect rc;                 /* the client's whole inner host rectangle (not clipped) */
    int64_t nx, dx, ny, dy;         /* world pixels per host pixel, nx/dx and ny/dy */
    int32_t xo, yo;                 /* the layer origin (world, linear; even at -1) */
    int32_t wl, hl;                 /* the layer's world extent */
    int32_t vxv, vyv;               /* the view origin xo and yo were clamped against */
    int32_t *col;                   /* nearest: world column - xo of each host column of rc */
    int32_t *row;
    int sharp;                      /* fit with the sharp filter: area weights (D 5.4) */
    int mix;                        /* unit ZF: not sharp, and a world pixel is not a whole number of host pixels on
                                       some axis: put with area weights from the world image (pmap_layer.c) */
    PresentTaps tx, ty;             /* sharp, mix: world columns/rows (- xo, - yo) per host column/row */
} PmapGeo;

typedef struct PmapState {
    int ready;                      /* pmap_reset ran (the observer is set up) */
    int level;
    /* the map window (pmap_inview.c) */
    PmapMap map;
    int map_test;                   /* pmap_test_map: never read from the emulation */
    PmapView view;
    uint16_t port_bmp;              /* the map port's bitmap (12D8:455C) at the last read */
    /* M: the core's map client, map.cw x map.ch indices (D 6.1) */
    uint8_t *m;
    int32_t mw, mh;
    /* MODERN-34: M's provenance words, mw x mh each, beside the pixels M takes from the port's bitmap (covered or off
     * the screen): that bitmap's top and below planes (W16_PROV_NONE without them); made while the provenance switch
     * is on (pmap_inview.c m_words), both or neither */
    uint32_t *m_top, *m_below;
    PresentRect port_dirty;         /* client coordinates: port damage applied at the next present */
    uint8_t rgb[768];               /* the system palette of the latest core present */
    uint32_t pal[256];              /* rgb as XRGB */
    /* the zoom and its anchor (pmap_zoom.c) */
    int anchor;
    int64_t ax, ay;                 /* PMAP_ANCHOR_WHEEL: the world pixel */
    int32_t ahx, ahy;               /* and its host point */
    int recheck;                    /* the map, the view or the level changed: evaluate again */
    /* the layer (pmap_layer.c) */
    PmapGeo geo;
    int active;                     /* drawn at the last overlay */
    PresentRect rects[PMAP_RECTS_MAX];  /* the clip (host) */
    int nrects;
    PresentRect box;                /* their bounding box */
    uint8_t *img;                   /* box-sized indices (nearest) */
    uint32_t *img32;                /* box-sized XRGB (sharp) */
    int32_t img_w, img_h;
    PresentRect dmg;                /* host damage to render and show */
    int reconvert;                  /* the palette changed: write the whole clip again */
    PresentRect restore;            /* logical: the base frame to give back */
    int restore_set;
    /* diagnostics (presentation-diag.log) */
    uint32_t n_rgn_overflow, n_size_wait, n_no_view, n_port_size, n_bad_read, n_too_small;
    uint32_t n_renders, n_follow, n_ring_press, n_ring_refused;
    uint64_t render_px;             /* host pixels rendered (the cost record) */
    /* the snapshots and the world canvas (Mb1: pmap_snap.c, pmap_world.c) */
    uint32_t n_snaps, n_no_memory, n_world_squares, n_world_updates, n_world_res;
    uint32_t sight_turn, sight_turn_max, snap_turn, snap_turn_max, n_turns;  /* Open D4 */
    uint64_t snap_us, snap_turn_us, snap_turn_max_us;   /* host time (informational) */
    uint64_t world_us, world_max_us;    /* the canvas updates' host time (informational) */
    /* ---- extension D6d: the layer in both profiles (draft D 5, 6.2, 14.7, 14.9; A-6) ---- */
    int live;                       /* the geometry and the clip are current (rects, box, img): the layer
                                       could be drawn; `active` adds that it is drawn for the visible profile */
    int lprof;                      /* the profile whose sources the image holds (PRESENT_PROFILE_*), while active */
    int force_prof;                 /* test seam (pmap_test_dos): the layer's profile, -1 the visible one */
    uint32_t dpal_gen;              /* the DOS play palette's generation the image was converted with */
    uint32_t n_dos_frame;           /* the DOS profile visible without the A frame of the core's size (5.1) */
    uint32_t n_layout_wait;         /* the view not (yet) laid out for a frame of the core's size */
    uint32_t n_dos_wait;            /* the DOS profile visible, its in-view source not filled yet */
    uint32_t n_dos_port_size;       /* M_dos: P_dos or Wn_dos of another size than the client (MZS: the overlaps) */
    uint32_t n_dos_fills;           /* M_dos refills that changed pixels */
    uint32_t n_dos_reconverts;      /* DOS palette steps converted again (14.7; sharp: rendered again) */
    uint32_t n_world_dos_updates, n_world_dos_squares;
    uint64_t world_dos_us;          /* G_dos's updates' host time (informational) */
    /* ---- end of extension D6d ---- */
    /* ---- extension MZI: the game's centring at +1 (the user's report of 2026-10-16; pmap_inview.c, pmap_layer.c) ---- */
    int creq;                       /* 1 the game set its view at +1 (SetMapViewAndRedraw), awaiting the view snapshot;
                                       2 taken with the snapshot: the layer centres on (ccol, crow) at its next update */
    int32_t ccol, crow;             /* the middle square of the game's requested view (its CenterMapViewOn square) */
    int ucur;                       /* 128 * civ + unit of the last blinking human unit, -1 none */
    int ublink;                     /* MODERN-18 (D4): 1 between the human's BlinkActiveUnitUntilInput entry and exit */
    int32_t ubx, uby;               /* MODERN-18 (D4): that unit's square at the entry (read only) */
    uint32_t n_centre_view, n_centre_unit;  /* centrings on the requested square / on a new active unit */
    /* ---- end of extension MZI ---- */
    /* ---- extension SNZ: the SNES graphics' sources (pmap_snes_source, pmap_layer.c; OPT-GFX-SNES-04) ---- */
    PmapSnesSrc snes;
    int snes_set;                   /* the SNES graphics' play frame is shown: the SNES profile's layer draws snes */
    uint32_t spal_gen;              /* snes.pal_gen the image was converted with */
    uint32_t n_snes_wait;           /* the SNES profile's layer without its client mirror of the client's size */
    uint32_t n_snes_reconverts;     /* its palette's steps converted again (sharp: rendered again) */
    /* ---- end of extension SNZ ---- */
} PmapState;

extern PmapState pmap_g;

/* pmap_layer.c */
void pmap_layer_free(void);
/* the world rectangle [x0, x1) x [y0, y1) (linear) changed: its host pixels are damaged */
void pmap_layer_damage_world(int64_t x0, int64_t y0, int64_t x1, int64_t y1);
/* the whole clip is damaged (reconvert: only the palette changed) */
void pmap_layer_damage_all(int reconvert);
/* the activity, the geometry and the clip evaluated again when something changed (5.1..5.3) */
void pmap_layer_update(void);
/* the world pixel shown at host column hx / row hy by the current geometry (valid only) */
int64_t pmap_geo_x(const PmapGeo *g, int32_t hx);
int64_t pmap_geo_y(const PmapGeo *g, int32_t hy);

/* pmap_world.c: the ring's index at world (x mod 2560, y), 0 <= y < 1600 (the world canvas; black
 * before its first render or without its memory) */
uint8_t pmap_ring_px(int32_t x, int32_t y);
/* the canvas follows the latest snapshot (inside the guard; level -1 only); extension D6d: the canvas of the layer's
 * profile (pmap_layer_profile: G_win or G_dos; extension SNZ: none for the SNES profile, whose world its play frame
 * draws) */
void pmap_world_update(void);
/* 1 when the level is -1 and the canvas is behind the latest snapshot (pmap_pending); extension D6d: the canvas of
 * the layer's profile */
int pmap_world_stale(void);
void pmap_world_free(void);

/* ---- the state snapshot (D 7.1; pmap_snap.c) ------------------------------------------------- */
typedef struct PmapSnap {
    uint32_t gen;                   /* increments at every trigger */
    uint8_t scr[64000];             /* g_lpScreenBuffer (1420:B394): the 320x200 layered map */
    uint8_t vis[4002];              /* g_tileVisibility 13E8:000A, one byte before and after */
    uint8_t units[0x3000];          /* g_units 1420:62FC, 8 x 128 x 12 */
    uint8_t cities[0xE00];          /* g_cities 1420:54FC, 128 x 28 */
    char names[256 * 32];           /* g_cityNames 12D8:04DA */
    int16_t human, reveal, draw_mode, viewer_mask, seed;
    int16_t tbm[256];               /* the rule tables (PmapSrc) */
    int16_t dir_dx[9], dir_dy[9];
    uint8_t unit_types[28 * 22];
    uint8_t terrain_types[24 * 8];
} PmapSnap;
enum { PMAP_TRIG_VIEW = 1, PMAP_TRIG_SIGHT, PMAP_TRIG_DELETE, PMAP_TRIG_TURN, PMAP_TRIG_BLINK };
/* the snapshot copied at a trigger (inside the guard); PMAP_TRIG_* for the Open D4 counts */
void pmap_snap_take(int why);
void pmap_snap_reset(void);
/* the host's wall clock in microseconds, for the cost counters only (never a decision) */
uint64_t pmap_wall_us(void);
const PmapSnap *pmap_snap_latest(void);

/* ---- the read interface (D 7.2; pmap_state.c) -------------------------------------------------- */
void pmap_src_snap(PmapSrc *out, const PmapSnap *snap);
/* live memory through w16q_* (inside the guard; the mirror checks, Mb2): valid until the next call */
const PmapSrc *pmap_src_live(void);
/* MODERN-21: the live map's terrain colour bytes, out[x * 50 + y], after pmap_src_live: 1, or 0 unreadable */
int pmap_live_map(uint8_t out[4000]);

/* ---- the Windows rules (D 7.3; pmap_win.c) ----------------------------------------------------- */
typedef struct MwShape {
    int16_t w, h;
    const uint8_t *px;              /* w * h pixels; NULL: a null handle (the core draws nothing) */
} MwShape;
/* the shape families by their handle tables, in this order */
enum { MW_SH_MAP = 0,               /* g_mapSprites[320] 1420:9350 */
       MW_SH_WHOLE = 320,           /* g_wholeTileShapes[11] 1420:98AE */
       MW_SH_COAST = 331,           /* g_coastShapes[9][4] 1420:95E2 */
       MW_SH_RIVER = 367,           /* g_riverShapes[32] 1420:96AC */
       MW_SH_TERRAIN = 399,         /* g_terrainShapes[12][16] 1420:972E */
       MW_SH_SHIELD = 591,          /* g_grasslandShieldShape 1420:96AA */
       MW_SH_ROAD = 592,            /* g_roadRailShapes[33] 1420:96EC */
       MW_SH_EDGE = 625,            /* g_unexploredEdgeShapes[4] 1420:962A */
       MW_SH_CITIZEN = 629,         /* g_citizenShapes[9] 1420:95D0 */
       MW_SH_COUNT = 638 };
typedef struct PmapWinRes {
    int ok;                         /* loaded (or set by a test) */
    MwShape sh[MW_SH_COUNT];
    uint8_t transparent;            /* g_shapeTransparentColor 12D8:44FB */
    uint8_t is16;                   /* g_is16ColorDisplay 1420:17A8 == 1 */
    uint8_t mono;                   /* g_monochromeMode 12D8:28FC != 0 */
    uint8_t light[8], dark[8];      /* g_civLightColor 12D8:45CE, g_civDarkColor 12D8:45DE */
    uint8_t ega[16];                /* g_egaToSystemColor 12D8:45BE */
    uint8_t nearest[16];            /* g_egaNearestColors 12D8:45FE */
    uint16_t font;                  /* g_civFonts[17] 1420:5484 (CIV font ids 3 and 8) */
    int16_t font_h, font_asc;       /* its tmHeight and tmAscent */
    uint8_t phys[256];              /* GetColorIndexRGB(i) 1098:01B0 through the map port DC's palette
                                       (the indices the rules use: 0, ega[], dark[]) */
    uint8_t phys_black, phys_white, phys_grey;   /* RGB 0, 0xFFFFFF, 0x808080 likewise */
} PmapWinRes;
extern PmapWinRes pmap_res;
/* MODERN-03c (design 5 "Zoom levels other than 0"): while the Modern layer may ask (pmod_map_on), the world canvas
 * has a plane of provenance words beside its bytes (pmap_world.c): mw_prov_plane, the canvas it shadows
 * mw_prov_canvas; the shape writers (pmap_win.c blit) copy their blocks' PIC words into it, every other writer clears
 * what it covers.  pmap_ring_word reads it (NONE outside or without it). */
extern uint32_t *mw_prov_plane;
extern const uint8_t *mw_prov_canvas;
uint32_t pmap_ring_word(int32_t x, int32_t y);
/* the shapes and colours read again (inside the guard): 1 when anything changed */
int mw_res_load(void);
void mw_res_free(void);
int mw_terrain(const PmapSrc *s, int x, int y);           /* GetTerrainType 1110:16C0 */
int mw_known(const PmapSrc *s, int x, int y);             /* GetKnownTileImprovements 1110:19E0 */
int mw_real(const PmapSrc *s, int x, int y);              /* GetTileImprovements 1110:199B */
int mw_special(const PmapSrc *s, int x, int y);           /* HasSpecialResource 1110:1C72 */
int mw_hut(const PmapSrc *s, int terrain, int x, int y);  /* HasHut 1110:1CD9 */
uint32_t mw_key(const PmapSrc *s, int x, int y);          /* ComputeTileAppearanceKey 1118:04B4 */
void mw_render_key(uint32_t key, int terrain, uint8_t out[32 * 32]);   /* RenderTileFromKey 1118:0000 */
int mw_city_at(const PmapSrc *s, int x, int y);           /* FindCityAt 11C8:00C4 */
/* MODERN-17 (the Modern map's cities without their tribe-colour box, pmod_comp.c): the city marker tile_part draws on
 * square (x, y) and its label, in the square's pixels: the owner (-1: no marker), the size number's box (digits 0: the
 * disorder icon instead), the label's text width and its rows below the square's top */
typedef struct MwCityMark {
    int owner, digits;
    int32_t dl, dt, dr, db;
    int32_t label_w, label_t, label_h;
} MwCityMark;
int mw_city_marker(const PmapSrc *s, int ci, MwCityMark *m);   /* city record ci on its square */
int mw_unit_at(const PmapSrc *s, int x, int y, int *civ); /* FindUnitAtTile 1110:180E, read-only */
int mw_best_defender(const PmapSrc *s, int civ, int unit);   /* FindBestDefenderInStack 11C0:1A2C */
/* the unit RedrawMapSquare 1110:1461 / DrawUnitStack 1110:1516 / DrawUnit 1110:0DBA draw on square
 * (x, y), -1 for none */
int mw_top_unit(const PmapSrc *s, int x, int y, int *civ);
/* one square into the 32 x 32 cell at (ox, oy) of dst, clipped to it: DrawMapTile 1110:04D0 (tile,
 * fog edges, city marker; no flush), then the unit (DrawUnit, DrawUnitAt 1110:0FF6) */
void mw_square(const PmapSrc *s, int x, int y, const W16Surf *dst, int32_t ox, int32_t oy);
/* the same, clipped to `clip` (dst coordinates) instead of the cell: the core's own drawing, whose
 * stack shadow reaches 2 pixels into the next squares (the settled check, pmap_check.c); `parts`
 * MW_PART_TILE (DrawMapTile's tile, fog edges and city marker) and MW_PART_UNIT (the unit) */
enum { MW_PART_TILE = 1, MW_PART_UNIT = 2 };
void mw_square_clip(const PmapSrc *s, int x, int y, const W16Surf *dst, int32_t ox, int32_t oy,
                    const W16Rect *clip, int parts);
/* a city label (DrawCityLabels 1208:1F64) for the city square at (sx, sy) of dst, clipped */
void mw_label(const char *name, int32_t sx, int32_t sy, const W16Surf *dst, const W16Rect *clip);
void mw_label_words(const char *name, int32_t sx, int32_t sy, const W16Surf *dst, const W16Rect *clip,
                    uint32_t *words);   /* MODERN-55 */
/* ---- extension D6a ---- */
/* mw_unit's `which`: DrawUnit 1110:0DBA (the carried check of 1110:0ECE and the stack shadow of 1110:0F35, then
 * DrawUnitAt's part) or DrawUnitAt 1110:0FF6 alone (the sprite and its marks) */
enum { MW_UNIT_STACK = 1, MW_UNIT_AT = 2 };
/* unit (civ, unit) at the port position (ox, oy) of dst (the square's top-left), clipped to clip */
void mw_unit(const PmapSrc *s, int civ, int unit, const W16Surf *dst, int32_t ox, int32_t oy, const W16Rect *clip,
             int which);
/* ---- end of extension D6a ---- */

/* pmap_zoom.c */
int64_t pmap_fdiv(int64_t a, int64_t b);
int64_t pmap_cdiv(int64_t a, int64_t b);
/* the geometry for `level` over layout L and the map client (rc, nx..dy, wl, hl; no origin and no
 * tables): 1, or 0 when there is no image */
int pmap_geo_frame(PmapGeo *g, int level, const PresentLayout *L, const PresentRect *client);
/* the origin by the pending anchor (or `old`'s centre), clamped (D 11.1, 11.2) */
void pmap_geo_origin(PmapGeo *g, const PmapGeo *old);
void pmap_geo_clamp(PmapGeo *g);
/* extension MZ: the view's centre at the client's centre (the origin from pmap_g.view and g's frame), clamped; a new
 * view at -1 (pmap_layer.c) */
void pmap_geo_centre(PmapGeo *g);

/* ---- extension MZW: the World Map's rectangle at -1 and +1 (pmap_smrect.c) ---- */
typedef struct PmapSmRectDiag {
    uint32_t draws, frames;         /* World Map draw events taken into `under`; the core's FrameRects */
    uint32_t patches;               /* patches written into the Windows profile's frame */
    uint32_t unknown;               /* framed pixels never seen without the frame (kept as drawn) */
    uint32_t no_screen;             /* no virtual screen of g_win's size */
    PresentRect rect;               /* the last zoom rectangle drawn (client; FrameRect's l, t, r + 2, b + 2) */
    uint32_t ink_px, hidden_px;     /* the last patch: its border pixels drawn; the core's frame pixels hidden */
    PresentRect frame;              /* the World Map as last read: g_smMapViewFrame (fl, ft, fr, fb) */
    int32_t ox, oy, scale;          /* its image origin (fl - viewLeft s, ft - viewTop s) and scale */
} PmapSmRectDiag;
void pmap_smrect_reset(void);
void pmap_smrect_event(const struct ObsEvent *e);        /* pmap_on_event: the World Map's draws */
void pmap_smrect_present(PresentRect r);                 /* core_present: after g_win was converted */
void pmap_smrect_update(void);                           /* the end of pmap_layer_update: a zoom, a view */
const PmapSmRectDiag *pmap_smrect_diag(void);
void pmap_smrect_test_screen(const uint8_t *px, int32_t w, int32_t h);   /* tests: the virtual screen */
/* pmap_input.c: the small map's window (pmap_smmap_read: pmap.h) */
uint16_t pmap_smmap_hwnd(void);
/* ---- end of extension MZW ---- */
/* the active unit's square (col, row) at +1: the layer pans the least that shows it with a
 * one-square margin where the clamps allow (D 11.3) */
void pmap_follow_square(int32_t col, int32_t row);
/* extension MZI: at +1 the layer centred on square (col, row) (its centre at the client's centre, the copy nearest
 * to the view's centre), then the clamps (inside the view); 1 when the origin changed */
int pmap_centre_square(int32_t col, int32_t row);
/* extension MZI: a different unit became active on square (col, row): at +1, when the layer would have to pan to show it
 * with the one-square margin, centred on it (pmap_centre_square); 1 when the origin changed */
int pmap_centre_unit(int32_t col, int32_t row);

/* pmap_inview.c */
int pmap_in_view(int64_t x, int64_t y);
uint8_t pmap_m_px(int64_t x, int64_t y);        /* in view only */
/* MODERN-34: the word M keeps for in-view pixel (x, y), its top or below plane's (in view only; meaningful where the
 * client is not visible on the screen, where M has the port bitmap's pixel); W16_PROV_NONE without M's words */
uint32_t pmap_m_word(int64_t x, int64_t y, int below);
/* the nearest point of the map client's visible region to the screen point (sx, sy): 1, else 0
 * (no visible region) */
int pmap_nearest_visible(int32_t *sx, int32_t *sy);
int pmap_point_visible(int32_t sx, int32_t sy);
/* MODERN-46: screen point (sx, sy) in the map client's own region (PmapMap.own): its screen pixel and words are the
 * map's (outside it M's, the port bitmap's, serve); 1, else 0 */
int pmap_point_own(int32_t sx, int32_t sy);

/* pmap_input.c: the ring presses forgotten and the arrival stage's classification registered */
void pmap_input_reset(void);

/* pmap_check.c: the listener's part of the mirror checks (pmap_on_probe; nothing while off) */
struct ObsProbe;
void pmap_check_probe(const struct ObsProbe *p);

/* ---- extension D6a: the map display model (pmap_model.c; draft D 9) and the present check (10.1) ------- */
struct ObsEvent;
/* The owner "pmap" of area B's shadow engine (dos/pdos_shadow.h): its macros (the six of D 9.3) and hooks (the
 * surfaces P, S and Wn of 9.2), the DOS rule set always and the Windows one when `win` is 1 (--mirror 2).
 * pmap_reset registers it with win 0 (and clears the counters); pmap_mirror_start(2) again with 1.  0, or -1
 * when the engine refused a table. */
int pmap_model_register(int win);
/* MODERN-52: the map layer moved to DOS instance i (pdosx_api.h): out of the bound instance (its element removed, its
 * map shadows freed, its macros and hooks gone), into i (registered there, the element and M_dos taken again), the
 * visible map drawn once by i's driver into the map port's and the map window's new shadows.  i bound: nothing */
void pmap_model_move(int i);
void pmap_dos_unbind(void);                /* the element removed (before the old instance's shadows go) */
void pmap_dos_rebind(void);                /* the element, blink, palette and M_dos state taken again */
/* every probe and every event, after the engine has seen it (the map listener runs after the profiles) */
void pmap_model_probe(const struct ObsProbe *p);
void pmap_model_event(const struct ObsEvent *e);
/* the model's unexplained lines (mirror.log under --mirror 2), NULL: none */
void pmap_model_set_log(void (*line)(void *ctx, const char *text), void *ctx);
typedef struct PmapModelDiag {
    uint32_t squares, units, label_calls;   /* macro entries the Windows rule set drew */
    uint32_t fills;                         /* black fills outside the macros (9.4, explained) */
    uint32_t copies;                        /* copies between map shadows (7.4, clipped as drawn) */
    uint32_t tiles;                         /* DrawTile entries drawn inside the contexts */
    uint32_t tiles_outside;                 /* ... outside them (unexplained, Open D5) */
    uint32_t replays;                       /* other drawing and copies replayed (the engine counts them) */
    uint32_t bits;                          /* raw bits taken into a Windows-rule shadow (likewise) */
    uint32_t unexplained;                   /* the model's own unexplained count (tiles_outside) */
    uint32_t dos_deferred;                  /* events of the DOS rule set left to D6c */
    uint32_t scaled, unsized, resizes;
    uint32_t clipped;                       /* window draws and copies that reached only part of their
                                               rectangle (ObsDraw.changed: a paint's update region) */
    uint32_t nothing;                       /* ... that reached nothing (explained: no pixel changed) */
    uint32_t bevels;                        /* city bevels in the undefined colour taken from the core (index 10,
                                               GetColorIndexRGB 1098:01B0) */
    /* ---- extension D6c: the DOS rule set's events (pmap_dos.c draws; dos_deferred stays 0) ---- */
    uint32_t dos_squares, dos_units, dos_label_calls;   /* macro entries the DOS rule set drew */
    uint32_t dos_fills;                     /* black fills outside the macros, DOS colour 0 (9.4) */
    uint32_t dos_copies;                    /* copies between the DOS map shadows */
    uint32_t dos_tiles;                     /* DrawTile frames inside the contexts drawn with DOS art (9.3, 14.6) */
    uint32_t dos_tile_ctx;                  /* ... whose handle is not in g_mapSprites: the context's unit */
    uint32_t dos_tile_unknown;              /* ... with no DOS shape (nothing drawn) */
    uint32_t dos_tiles_outside;             /* DrawTile frames outside the contexts (unexplained, Open D5) */
    uint32_t dos_nothing;                   /* window draws and copies that reached nothing */
    uint32_t dos_scaled;                    /* DrawTile on the scaled port (not drawn, its copy unexplained) */
    uint32_t dos_bits;                      /* raw bits into a DOS map shadow (unexplained, never pasted: B7) */
    uint32_t dos_unexplained;               /* the DOS map shadows' unexplained events (draws, copies, bits, tiles) */
    /* ---- end of extension D6c ---- */
} PmapModelDiag;
const PmapModelDiag *pmap_model_diag(void);
#if CIV_OBSERVER
/* test seam: the model's reads of the emulation (NULL members and a NULL q: the w16q_* defaults) */
typedef struct PmapModelQ {
    uint32_t (*read)(uint32_t vptr, void *dst, uint32_t n);         /* w16q_read */
    uint16_t (*dc_bitmap)(uint16_t hdc);                             /* a memory DC's bitmap, 0: none */
    int (*dc)(uint16_t hdc, W16qDc *out);                            /* w16q_dc: 1, or 0 */
    int (*block)(uint16_t h, uint32_t *base, uint32_t *size);        /* w16q_block: 1, or 0 */
    int (*bitmap)(uint16_t h, W16qBitmap *out);                      /* w16q_bitmap: 1, or 0 */
    const PmapSrc *(*src)(void);                                     /* pmap_src_live */
    int (*res_load)(void);                                           /* mw_res_load */
    int (*client_origin)(uint16_t hwnd, int32_t *x, int32_t *y);     /* w16q_wnd's cr (screen): 1, or 0 */
} PmapModelQ;
void pmap_model_set_query(const PmapModelQ *q);
#endif
/* pmap_check.c: the present check at every core present (pmap_on_core_present, after the map window is read):
 * Wn's Windows-rule shadow against the virtual screen over the client's visible region (--mirror 2) */
void pmap_check_present(const uint8_t *screen, int32_t w, int32_t h, const PresentRect *r);
/* the comparison itself (tests): the pixels of `rc` (screen coordinates) inside the map's visible region and
 * outside the `nx` excluded rectangles, screen against the client-sized shadow pixels `sh` (stride `ss`, size
 * sw x sh_h, client origin (m->cx, m->cy)); the count of differing pixels (a pixel outside the shadow differs),
 * the first in *fx, *fy, *core, *ours; *n the pixels compared */
uint32_t pmap_present_compare(const PmapMap *m, const PresentRect *rc, const PresentRect *excl, int nx,
                              const uint8_t *screen, int32_t w, int32_t h, const uint8_t *sh, int32_t ss,
                              int32_t sw, int32_t sh_h, int32_t *fx, int32_t *fy, uint32_t *core, uint32_t *ours,
                              uint32_t *n);
/* ---- end of extension D6a ---- */

/* ---- extension D6c: the DOS rule set of the map display model (pmap_dos.c; draft D 14.0..14.6, 6.2) ----------- */
struct PdosSurf;
struct PdosShape;
struct PdosPic;
/* What is drawn on the screen over the windows, outside any window's region (pmap_check.c): an open menu's popups
 * (w16q_menu_state) and the move or size outline's four strips (PmapMap.band): at most `max` rectangles (screen
 * coordinates) into excl, the count.  The present check excludes them, the map element does not cover them. */
int pmap_screen_exclusions(const PmapMap *m, PresentRect *excl, int max);
/* ---- extension D6fS-a (pmap_check.c): the A canvas's forms of the two above.  The region the DOS map element and the
 * DOS profile's layer draw over: PmapMap.avis (a_set), else the visible region; *n its count (-1: overflow).  The
 * exclusions on the A canvas: the open popups the DOS graphics do not hide (the system menu's; pdos_reskin_popups_shown:
 * the frame and the two shadow strips of each), and the outline's strips ---- */
const PresentRect *pmap_a_vis(const PmapMap *m, int *n);
int pmap_screen_exclusions_a(const PmapMap *m, PresentRect *excl, int max);
/* ---- end of extension D6fS-a ---- */
/* R:1AEA:03BA's layers 1..13 (14.2) for square (x, y) at the map pixel (sx, sy) of dst, DOS art at 2x, the core's
 * decisions from s, clipped to clip (dst coordinates) */
void pmap_dos_square(const PmapSrc *s, int x, int y, struct PdosSurf *dst, int32_t sx, int32_t sy, const W16Rect *clip);
/* unit (civ, unit) at the square position (sx, sy): which MW_UNIT_STACK (R:1AEA:0E29: the carried rule, the stack
 * shadow, then 0FB3) or MW_UNIT_AT (R:1AEA:0FB3: the shape and its marks) (14.3) */
void pmap_dos_unit(const PmapSrc *s, int civ, int unit, struct PdosSurf *dst, int32_t sx, int32_t sy, const W16Rect *clip,
                   int which);
/* the label of the city square at (sx, sy) (14.5): `edge` is the client in dst coordinates (the clamp, the truncation
 * and the bottom rule); the box of its pixels (conservative: the text width and the font's line height plus the
 * shadow row) in *box, 0 when nothing is drawn */
int pmap_dos_label_box(const char *name, int32_t sx, int32_t sy, const W16Rect *edge, W16Rect *box);
/* MODERN-37: 0 only when no name's pmap_dos_label_box at (sx, sy) with `edge` meets upd (SectRect's rule), without
 * the name: a bound of the box from the place and the width limit */
int pmap_dos_label_may_meet(int32_t sx, int32_t sy, const W16Rect *edge, const W16Rect *upd);
void pmap_dos_label(const char *name, int32_t sx, int32_t sy, struct PdosSurf *dst, const W16Rect *edge,
                    const W16Rect *clip);
/* D4CE[index] (g_mapSprites[index]'s DOS counterpart) at the map pixel (x, y): the move and combat frames (14.6) */
void pmap_dos_sprite(int index, struct PdosSurf *dst, int32_t x, int32_t y, const W16Rect *clip);
/* the A canvas's map element (draft B 6.2): Wn_dos at the client, clipped to its visible region less the exclusions;
 * at every core present (pmap_on_core_present, after the map window is read) */
void pmap_dos_present(void);
/* a DOS map shadow's surface is about to be freed: the element that shows it is removed */
void pmap_dos_surface_freed(const struct PdosSurf *s);
void pmap_dos_reset(void);                 /* the counters and the element state (pmap_model_register) */
/* the model's black-brush rule (pmap_model.c, D6a's fill rule): the DOS replay of PaintMapView's fill */
int pmap_model_black_brush(uint16_t hbrush, uint16_t hpal, uint32_t text_rgb, uint32_t bk_rgb);
typedef struct PmapDosDiag {
    uint32_t squares, units, labels, sprites;   /* what the DOS rules drew */
    uint32_t no_art;                        /* a shape or the page-2 picture missing in the store (nothing drawn) */
    uint32_t odd;                           /* a position with an odd map pixel (the core's are even: 14.1) */
    uint32_t elem_sets, elem_removes;       /* the map element given to and taken from pdos_compose */
    uint32_t clip_over;                     /* a visible region of more than PDOS_CLIP_MAX rectangles: no element */
    /* ---- extension D6d: the DOS ring (G_dos, 14.9; not counted in squares, units and labels above) ---- */
    uint32_t ring_squares, ring_units, ring_labels;
    /* ---- end of extension D6d ---- */
} PmapDosDiag;
const PmapDosDiag *pmap_dos_diag(void);
/* the drawing steps, in the order of 14.2 (squares), 14.3 (units), 14.5 and 14.6 (the test seam's trace) */
enum { PMAP_DL_OCEAN = 1, PMAP_DL_COAST, PMAP_DL_MOUTH, PMAP_DL_BASE, PMAP_DL_IRRIGATION, PMAP_DL_RIVER, PMAP_DL_LAND,
       PMAP_DL_GRASS, PMAP_DL_POLLUTION, PMAP_DL_ROAD, PMAP_DL_DOT, PMAP_DL_MINE, PMAP_DL_SPECIAL, PMAP_DL_HUT,
       PMAP_DL_FORTRESS, PMAP_DL_EDGE, PMAP_DL_CITY, PMAP_DL_STACK, PMAP_DL_UNIT, PMAP_DL_FORTIFIED, PMAP_DL_LETTER,
       PMAP_DL_SENTRY, PMAP_DL_LABEL, PMAP_DL_SPRITE };
#if CIV_OBSERVER
/* test seam: the DOS art (NULL members and a NULL r: the store's pdos_shape, pdos_pic(PDOS_F_SP299_PIC) and
 * pdos_table_u16) and a trace of every drawing step (layer PMAP_DL_*, step: the DOS index of a shape, the page-2 x
 * of a rectangle, a city step 101..106, a letter, a label's length; x, y the DOS position) */
typedef struct PmapDosRes {
    const struct PdosShape *(*shape)(int family, int index);
    const struct PdosPic *(*page2)(void);
    const struct PdosPic *(*page3)(void);   /* OPT-GFX-EGA-04: SPRITES.PIC, page 3 on EGA (NULL: the store's) */
    int (*ega)(void);                       /* OPT-GFX-EGA-04: DGROUP:D762 == 0 (NULL: pdos_ega_active) */
    uint16_t (*colour)(int table, uint32_t i);
    void (*trace)(void *ctx, int layer, int step, int32_t x, int32_t y);
    void *ctx;
    int (*p98)(void);                       /* OPT-GFX-PC98-04: the PC-98 driver's squares (NULL: its shape set open) */
} PmapDosRes;
void pmap_dos_set_res(const PmapDosRes *r);
#endif
/* ---- end of extension D6c ---- */

/* ---- extension D6d: the DOS profile's layer (draft D 4.1, 4.2, 5, 6.2, 14.7, 14.9) -------------------------------
 * In the DOS profile the layer's in-view source is M_dos, a client-sized copy of the DOS rule set's shadows taken at
 * every core present while the level is not 0: Wn_dos where the client is visible, P_dos where it is covered (6.2);
 * the ring is G_dos, the world in DOS pixels drawn by the DOS rules from the latest snapshot (14.9); the indices are
 * the play palette's, converted through pdos_play_rgb8 and again at each of its steps (14.7).  A DOS art pixel is
 * 2 x 2 map pixels at an even world pixel (14.1), so G_dos holds one index per DOS pixel and m = 2 s_l (4.1). */
#define PMAP_DOS_W (PMAP_WORLD_W / 2)   /* G_dos: 1280 x 800 DOS pixels, 16 x 16 a square */
#define PMAP_DOS_H (PMAP_WORLD_H / 2)
#define PMAP_DOS_BLACK 0u               /* the DOS rule set's black (DOS 0: the play palette's black, D 4.4) */
/* the profile whose sources the layer uses now: the test seam's, else the visible profile */
int pmap_layer_profile(void);
const PresentLayout *pmap_core_layout(void);   /* a frame of the core's size in the view (7.4) */
/* pmap_world.c: G_dos's index at world (x mod 2560, y), 0 <= y < 1600 (black before its first render) */
uint8_t pmap_ring_px_dos(int32_t x, int32_t y);
/* the canvas of `prof` follows the latest snapshot (level -1; `damage`: the layer is damaged where it changed, when
 * the layer shows that profile) */
void pmap_world_update_prof(int prof);
/* pmap_dos.c: the inputs of R:1AEA:03BA (14.2) and of the top unit's R:1AEA:0E29 (14.3) for one square, as the DOS
 * rules read them from a PmapSrc: equal keys draw equal pixels (G_dos's descriptors, 7.4) */
typedef struct PmapDosKey {
    uint8_t black;                  /* not seen by the viewers (DrawTilesToPort mode 0's black fill, 7.4) */
    int16_t mode;                   /* g_mapDrawMode (DCFC clear, the fog's mode 2, the city) */
    int16_t t, known;               /* GetTerrainType, GetKnownTileImprovements */
    int16_t tn[8];                  /* the 8 neighbours' terrain, x wrapped (layers 1, 1b, 4') */
    int16_t tu[4];                  /* N, E, S, W unwrapped (layer 4) */
    int16_t kn[8];                  /* the neighbours' known improvements, unwrapped (layer 7) */
    uint8_t p2;                     /* the river set's bit: g_lpScreenBuffer (x, y + 150) & 8 */
    uint8_t special, hut;           /* the core's decisions (layers 9, 10) */
    uint8_t fog;                    /* N, E, S, W without the human's bit (layer 12) */
    uint8_t city;                   /* 1: a city is drawn (layer 13); its fields: */
    int8_t owner, size;
    uint8_t cflags;                 /* 1 disorder, 2 a unit or a stored unit, 4 walls */
    uint8_t ucivp1, utype, ustat;   /* the top unit (mw_top_unit): civ + 1 (0: none), type, flags */
    uint8_t uflags;                 /* 1 carried (not drawn), 2 the stack shadow, 4 the goto letter */
} PmapDosKey;
void pmap_dos_key(const PmapSrc *s, int x, int y, PmapDosKey *k);
/* one ring square at the DOS pixel (dx, dy) of dst (k = 1 pen, 14.9): the square's layers, then the top unit with its
 * stack shadow, clipped to clip; nothing for a black key's square (the caller fills it) */
void pmap_dos_ring_square(const PmapSrc *s, int x, int y, struct PdosSurf *dst, int32_t dx, int32_t dy,
                          const W16Rect *clip);
/* a ring label (14.5 "In the DOS ring": at (sx - 16, sy + 32) map pixels, without clamp or truncation) for the
 * city square at the DOS pixel (dx, dy): its pixels' span (text and shadow) in *span; drawn into dst clipped to clip
 * when dst is not NULL.  0 when nothing would be drawn. */
int pmap_dos_ring_label(const char *name, int32_t dx, int32_t dy, struct PdosSurf *dst, const W16Rect *clip,
                        W16Rect *span);
/* M_dos (6.2): taken at each core present (pmap_on_core_present, after the map window is read) while the level is
 * not 0 and the DOS profile is registered; the layer is damaged where it changed */
void pmap_dos_inview_present(void);
void pmap_dos_inview_free(void);
int pmap_dos_in_view(int64_t x, int64_t y);
uint8_t pmap_dos_m_px(int64_t x, int64_t y);    /* in view only */
int pmap_dos_inview_ready(void);                /* M_dos is the client's size and filled */
/* the DOS profile can show the layer: registered and presenting its A frame (draft B 6.3) */
int pmap_dos_frame_ok(void);
/* the play palette as XRGB (pdos_play_rgb8 converted) and its generation */
const uint32_t *pmap_dos_xrgb(uint32_t *gen);
/* extension D6f (the zoom layer's z order, the orchestrator's direction of 2026-10-16): the host rectangles of the
 * re-skins shown on the A canvas (pdos_reskin_a_rects: the MenuZ and message boxes, the drop-downs, the menu bar; every
 * host pixel one of their pixels reaches under layout L), which pmap_overlay leaves to the A frame while the layer draws
 * the DOS profile.  The count, at most max */
#define PMAP_COVER_MAX 16
int pmap_dos_cover(const PresentLayout *L, PresentRect *host, int max);
#if CIV_OBSERVER
/* test seams: the layer's profile forced (-1: the visible one) and M_dos filled for the current map window
 * (fill < 0: each pixel (x / 2 + 3 * (y / 2)) & 0xFF, one value per DOS pixel of the client) */
void pmap_test_dos(int prof, int fill);
/* G_dos drawn whole from s (no damage) */
void pmap_test_world_dos(const PmapSrc *s);
/* ---- extension MZS: the in-view fills with given sources (6.1, 6.2 "Sizes") ---- */
/* M's client rectangle u (inside the client) taken again as at a core present, from the screen (w x h) and a port
 * bitmap of bw x bh (bits, top-down; NULL: none); M as pmap_test_map left it */
void pmap_test_refill(const PresentRect *u, const uint8_t *screen, int32_t w, int32_t h, const uint8_t *bits,
                      int32_t bw, int32_t bh);
/* MODERN-34: the same with the port bitmap's provenance planes (top, below: bw x bh words, NULL: none); M's words made
 * first when there are none */
void pmap_test_refill_prov(const PresentRect *u, const uint8_t *screen, int32_t w, int32_t h, const uint8_t *bits,
                           const uint32_t *top, const uint32_t *below, int32_t bw, int32_t bh);
/* DISPLAY-69: pmap_client_mirror gives M under pmap_test_map too (on; 0, the default: never), the palette its pal
 * converts from rgb768 (NULL: kept), as a core present would take it */
void pmap_test_client_mirror(int on, const uint8_t *rgb768);
/* MODERN-34: the Modern layer's word of world pixel (wx, wy) (pmap_layer.c sprite_word; below: world_below_at's, 0
 * where it gives none) */
uint32_t pmap_test_sprite_word(int64_t wx, int64_t wy, int below);
struct PdosSurf;                                /* pdos_mach.h */
/* M_dos filled for the current map window from Wn_dos ws and P_dos ps (NULL: none) as at a core present; valid 0:
 * the fill of a new M_dos */
void pmap_test_dos_fill(const struct PdosSurf *ws, const struct PdosSurf *ps, int valid);
/* ---- end of extension MZS ---- */
#endif
/* ---- end of extension D6d ---- */

/* ---- extension DBL: the active unit's square on the DOS game's own blink clock (docs/ext-DBL-record.md) -----------
 * BlinkActiveUnitUntilInput 11C0:0EC2 hides the unit with RestoreBlockXY (11C0:0FC3; DrawMapTile's square, flushed by
 * 1110:0CF1) and shows it with DrawUnit (11C0:10AE; FlushSquareToWindow 11E8:07D1), both a 32 x 32 square of the map
 * port copied to the client within the window data's client rectangle.  In the DOS graphics the two pictures are drawn
 * by the DOS rules once (pmap_model_blink_pics) and the one of the DOS clock's phase (dos/pdos_ublink.h: A the square
 * without the unit, B with it) is written over that square of Wn_dos at every core present and every tick while the
 * blink lasts; P_dos keeps the core's own drawing (the settled check reads it) */
#define PMAP_BLINK_SQ 32
typedef struct PmapBlinkPics {
    int ok;                                     /* 1: the pictures were drawn */
    int32_t sx, sy;                             /* the square in the map port (RestoreBlockXY 1110:045D, 0480) */
    W16Rect fl;                                 /* the flushes' rectangle: the square within the client (1110:0CF1,
                                                   11E8:084C..087E) */
    uint8_t a[PMAP_BLINK_SQ * PMAP_BLINK_SQ];   /* phase A: the square (the core's hide; R:1AEA:03BA) */
    uint8_t b[PMAP_BLINK_SQ * PMAP_BLINK_SQ];   /* phase B: the square and the unit (the core's show; R:1AEA:0E29) */
} PmapBlinkPics;
/* pmap_model.c: the two pictures of unit (civ, unit)'s square as the DOS rule set draws them from the core's state
 * now; 0 (o->ok 0) without P_dos or a map window, a row outside the map, or with g_autoFlushToWindow 0 (neither the
 * hide nor the show reaches the client: 1110:0CF6, 11E8:07FE) */
int pmap_model_blink_pics(int civ, int unit, PmapBlinkPics *o);
/* pmap_dos.c: BlinkActiveUnitUntilInput's entry for a unit (below 80h; the pictures drawn at the first write); the map
 * drawn again during the blink (the pictures drawn again); the write of the phase's picture into Wn_dos (1: a pixel
 * changed), nothing once the DOS clock's blink has ended or is another one's */
void pmap_dos_blink_begin(int civ, int unit);
void pmap_dos_blink_stale(void);
int pmap_dos_blink_apply(void);
typedef struct PmapDosBlinkDiag {
    uint32_t begins, renders, writes, stops;
} PmapDosBlinkDiag;
const PmapDosBlinkDiag *pmap_dos_blink_diag(void);
/* ---- end of extension DBL ---- */

/* ---- MODERN-44 (F1 of the audit docs/modern-performance-audit-20261108.md: the zoom layer publishes only a completed
 * M generation; F8: period-aware moves) ----
 * pmap_m_complete (pmap_inview.c): 1 when M is a complete generation for the view snapshot: labelled for it (its
 * origin is the snapshot's) and its last refill not taken while a view draw was open (the live view origin differing
 * from the snapshot's: SetMapViewAndRedraw's dissolve, a scroll's RedrawMapRect).  pmap_src_ready (pmap_layer.c):
 * the layer's sources complete for its profile: pmap_m_complete (the ring, kept whole from each snapshot at level < 0,
 * is complete at every instant; the SNES profile: always).  pmap_layer_shown_xy (pmap_layer.c): the world pixel the
 * picture on the screen shows at host point (hx, hy): pmap_geo_x/pmap_geo_y of the published geometry (equal to
 * pmap_g.geo's while no geometry change waits for its publication).  pmap_wrap_d (pmap_layer.c): d reduced by the
 * world's width to [-W/2, W/2).  pmap_layer_damage_follow (pmap_layer.c): a whole damage that follows the view's move
 * (the world ring re-centred, the SNES ring): at the next publication a shift stands for it as for a move (MODERN-42);
 * pmap_layer_damage_all(0) with a cause named (pmap_layer_damage_why: pmod's mirror or images) is the content's, the
 * whole layer rendered even when the origin moved meanwhile. */
int pmap_m_complete(void);
int pmap_src_ready(void);
void pmap_layer_shown_xy(int32_t hx, int32_t hy, int64_t *x, int64_t *y);
int64_t pmap_wrap_d(int64_t d);
void pmap_layer_damage_follow(const char *why);
/* ---- end of MODERN-44 ---- */

/* ---- FORUM-63 (pmap_names.c): the city names the core's 32-label list leaves out ----
 * pmap_names_scan: CollectVisibleCityLabels 1208:1DD7's walk over s for its arguments and the scroll offsets, without
 * the cap: every city it would add, in its order (column by column from `left`), with the pixel place of its square
 * as the core computes it; the count (at most PMAP_NAMES_MAX) into out.  pmap_names_extra: the cities of that walk
 * the core's list (core_n entries: ids, xs, ys) does not hold: none unless the list is full (32) and each of its
 * cities is in the walk at the same place.  Both are pure (tests).
 * The state: pmap_names_collect at every CollectVisibleCityLabels entry (pmap_model.c); pmap_names_cur: the extra
 * names for the core's list as it is now (`core`: the 0xC4 bytes at g_cityLabelCount 1408:0000; a memo), for the DOS
 * rule set; pmap_names_hide / pmap_names_commit: the list shown on the map client (a dissolve begun: none; a view
 * finished: the extra names now); pmap_names_refill: 1 when M must be taken whole at this present (the names in it are
 * of another list); pmap_names_present: the names written into the Windows profile's frame and M after the present's
 * conversion and M's refill; pmap_names_owns: a pixel of g_win's that may hold a name (pmap_smrect_owns);
 * pmap_names_shown: city record ci has an extra name in the shown list (whatever graphics are visible) */
#define PMAP_NAMES_MAX 128
typedef struct PmapName {
    int16_t ci;                     /* the city record */
    int16_t x, y;                   /* its square's pixel in the map port (g_cityLabelX, g_cityLabelY) */
} PmapName;
typedef struct PmapNamesDiag {
    uint32_t collects, commits, renders, puts;
    uint32_t refused;               /* a walk of more than 32 cities whose list did not match the core's */
    uint32_t shown;                 /* the extra names of the last commit */
} PmapNamesDiag;
int pmap_names_scan(const PmapSrc *s, int left, int top, int right, int bottom, int scroll_x, int scroll_y,
                    PmapName *out);
int pmap_names_extra(const PmapName *all, int n, int core_n, const int16_t *ids, const int16_t *xs, const int16_t *ys,
                     PmapName *out);
void pmap_names_reset(void);
void pmap_names_collect(const PmapSrc *s, int left, int top, int right, int bottom, int scroll_x, int scroll_y);
const PmapName *pmap_names_cur(const uint8_t *core, int *n);
void pmap_names_hide(void);
void pmap_names_commit(void);
int pmap_names_refill(void);
void pmap_names_present(const uint8_t *screen, int32_t w, int32_t h);
int pmap_names_owns(int32_t x, int32_t y);
int pmap_names_shown(int ci);
const PmapNamesDiag *pmap_names_diag(void);
/* pmap_inview.c: screen rectangle r of M changed (the windowless canvas's copy, pmap_client_mirror_damage) */
void pmap_mirror_damage_add(const PresentRect *r);
/* ---- end of FORUM-63 ---- */

#endif /* CIV_PRESENT_PMAP_INT_H */
