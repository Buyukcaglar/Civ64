/*
 * pmod_int.h - Modern's modules among themselves (pmod.c, pmod_pack.c, pmod_comp.c, pmod_probe.c).  Portable C.
 */
#ifndef CIV_PRESENT_PMOD_INT_H
#define CIV_PRESENT_PMOD_INT_H

#include <stddef.h>
#include <stdint.h>

struct PresentRect;

/* ---- MODERN-24 (docs/modern-performance.md 12): the compose on several threads -------------------------------------
 * PM_TLS: one per thread (the compose's scratch of the pixel being composed and its small caches).  pmod_par: 1 while
 * a compose's bands run on several threads (host_par_run): the shared caches are then filled under the locks below
 * and nothing is freed or evicted until the bands end (pmod_comp.c par_begin, par_end). */
#if defined(_MSC_VER)
#define PM_TLS __declspec(thread)
#else
#define PM_TLS __thread
#endif
extern int pmod_par;
enum {
    PM_LK_COMP = 0,                 /* the terrain's composites (pmod_comp.c composite) */
    PM_LK_STILL,                    /* the still tables and the terrain's layers (still_map_of, terrain_lays) */
    PM_LK_AP,                       /* the animated terrain's entries and plane (ap_note) */
    PM_LK_PL,                       /* the sample planes (pl_of) */
    PM_LK_PACK,                     /* the pack's image cache (pmod_pack.c) */
    PM_LK_UI,                       /* pmod_ui.c's glyph rasters */
    PM_LK_CUT,                      /* MODERN-31: the city plate's grown mask (pmod_comp.c plate_grown) */
    PM_LK_SC = 16,                  /* 16 .. 47: the sample cache's entries (sample), by entry */
    PM_LK_SC_N = 32,
    PM_LK_AC = 48,                  /* 48 .. 63: the picture cache's entries (ac_slot), by entry */
    PM_LK_AC_N = 16
};

/* pmod.c: 1 when the planes were turned on before the core drew (present_modern_prepare) */
int pmod_prepared(void);

/* ---- pmod_pack.c ------------------------------------------------------------------------------------------------- */
/* opens a pack (a folder holding manifest.json, or a .zip): 0, or -1 with *why (a static sentence) */
int pmod_pack_open(const char *path, const char **why);
void pmod_pack_close(void);
int pmod_pack_loaded(void);
void pmod_cache_budget(uint64_t bytes);

/* An image of the pack, decoded on demand (the cache): 0xAARRGGBB, w x h, rows w apart.  The pointer stays valid
 * until the next pmod_img_get of another image may evict it: the compositor takes what it needs per compose and
 * pins nothing across composes. */
typedef struct PmodImg {
    int32_t w, h;
    const uint32_t *px;
} PmodImg;
/* the image of file index f (pmod_pack's file table); 0, or -1 when it cannot be read (noted once) */
int pmod_img_get(int32_t f, PmodImg *out);
/* MODERN-18: 1 when image f (or the file its level is made from) is still being decoded ahead (the prewarm's
 * worker): pmod_img_get would wait for it.  The caller may draw without it now; the job goes first, and
 * pmod_prewarm_take_arrival gives 1 once (at a pmod_prewarm_poll) when every image so asked about has come. */
int pmod_img_pending(int32_t f);
/* MODERN-25: pmod_img_pending without the whole view at its arrival (its job still goes first): the composite draws
 * the square without that frame and the animation's next step composes it again */
int pmod_img_pending_quiet(int32_t f);
/* MODERN-22: 1 when image f's pixels are decoded and held (pmod_img_get gives them without decoding or evicting) */
int pmod_img_resident(int32_t f);
int pmod_prewarm_take_arrival(void);
/* MODERN-24: before a compose's bands run on several threads (pmod_par set after it), after them (cleared before) */
void pmod_pack_par_begin(void);
void pmod_pack_par_end(void);
/* MODERN-06: the image of file f reduced `level` times by two (2 x 2 boxes of premultiplied colour; an odd last row
 * or column averaged with itself), each level made once from the one above and cached as its own image (it outlives
 * the larger one's eviction): the masters stay at full size in the pack and the game shrinks them at runtime.
 * level 0 is pmod_img_get. */
#define PMOD_LEVELS 12
int pmod_img_level(int32_t f, int level, PmodImg *out);
/* MODERN-22: pmod_img_resident of image f's reduced `level` (0: f's own); nothing is decoded or made for it */
int pmod_img_level_resident(int32_t f, int level);
/* MODERN-15: changes whenever the cache frees an image's pixels (the compositor's samples name images by address) */
uint32_t pmod_img_gen(void);

enum { PMOD_BLEND_NORMAL = 0, PMOD_BLEND_OPAQUE, PMOD_BLEND_ADD, PMOD_BLEND_MULTIPLY };

/* the frames of an image entry: n files and their end times in ms (cumulative), looped unless once */
typedef struct PmodFrames {
    int32_t n;
    int32_t *file;              /* n file indices (frame 0 is the entry's file unless `files` names it) */
    uint32_t *end_ms;           /* n cumulative ends; end_ms[n-1] the cycle */
    int once;
    int lerp;                   /* MODERN-06 `interpolate`: each frame cross-fades into the next over its duration */
} PmodFrames;

/* the common fields (modern-pack-format.md "Common fields of an image entry") */
typedef struct PmodEntry {
    int32_t file;               /* the file index, -1 none */
    int32_t tint;               /* the tint mask's file index, -1 none */
    double sx, sy;              /* the scale (0: from the file's size, at first use) */
    int blend;                  /* PMOD_BLEND_* */
    int32_t priority;
    int32_t order;              /* the entry's place in its section (ties: the later wins) */
    PmodFrames fr;
} PmodEntry;

/* assets: a picture's rectangle */
typedef struct PmodAsset {
    PmodEntry e;
    int32_t pic;                /* the CvPc id */
    int32_t x, y, w, h;         /* w = 0: the whole picture */
    int32_t overflow;           /* the margin (source pixels) the file adds around the rectangle on every side and
                                   that the compositor paints into the terrain around it; 0 none (a rectangle only) */
    int32_t layer;              /* the covering order over terrain (design correction 10.13): lower first */
    int cover;                  /* MODERN-13 `cover`: the art covers its whole rectangle off the map too (over the
                                   backdrop it was drawn over; pmod_comp.c cover_off) */
} PmodAsset;
/* materials: a palette index's texture */
typedef struct PmodMaterial {
    PmodEntry e;
    int32_t index;
    int anchor;                 /* 0 screen, 1 window, 2 client */
    int match_colour;
} PmodMaterial;
/* terrain: the sheet, its animated cells, overrides */
typedef struct PmodTerrainAnim {
    int32_t ncells;
    int16_t *cells;             /* (col, row) pairs */
    PmodFrames fr;
    /* MODERN-06 `packed`: each frame file holds only the listed cells, the k-th at (k % cols, k / cols) cells; else
     * a frame file has the sheet's layout.  A frame file that is the sheet itself is read at the cell's own place. */
    int packed;
    int32_t cols;
} PmodTerrainAnim;
typedef struct PmodOverride {
    uint32_t key;
    int32_t terrain;            /* -1: any */
    PmodEntry e;
} PmodOverride;
typedef struct PmodTerrain {
    int32_t sheet;              /* the file index, -1 none */
    int32_t cell;               /* the cell's side in the sheet (128 in terrain-v2) */
    int32_t nanim;
    PmodTerrainAnim *anim;
    int32_t nover;
    PmodOverride *over;
} PmodTerrain;
/* glyphs, chrome, cursors, exe, rules: drawn where the planes record their kind (MODERN-03c, pmod_ui.c) */
typedef struct PmodGlyph {
    char face[32];
    int32_t atlas, cells;       /* file indices of an atlas and its cells, -1 none */
    int32_t font_file;          /* a font file, rasterised by the host (present_modern_set_rasteriser), -1 none */
    char family[64];            /* font_file's family name ("" : the file's first) */
    int32_t weight;             /* font_file's weight (400 normal) */
    int32_t scale;              /* font_file's raster pixels per original pixel (`supersample`, default 4) */
} PmodGlyph;
typedef struct PmodChrome {
    PmodEntry e;
    char element[48];
    int32_t slice[4];
} PmodChrome;
typedef struct PmodNamed {      /* cursors and exe resources */
    PmodEntry e;
    char name[64];
    int32_t hot_x, hot_y;
} PmodNamed;
typedef struct PmodRule {
    PmodEntry e;
    int32_t kind;               /* the provenance kind matched (W16_PROV_*), -1 any */
    int32_t index;              /* MATERIAL's index, -1 any */
    char window_class[40];
} PmodRule;
/* MODERN-16 startup: the art and type of the Modern profile's own startup screens (present/modern/) */
typedef struct PmodStartupImage {
    char role[32];
    int32_t file;
} PmodStartupImage;
typedef struct PmodStartupFont {
    int32_t px;                 /* the GDI character height */
    int32_t file, cells;        /* the atlas and its cells' file indices */
} PmodStartupFont;

typedef struct PmodPack {
    char name[64];
    int32_t nfiles;
    char **files;               /* the pack's referenced file names, in manifest order */
    int32_t nassets, nmaterials, nglyphs, nchrome, ncursors, nexe, nrules;
    PmodAsset *assets;
    PmodMaterial *materials;
    PmodGlyph *glyphs;
    PmodChrome *chrome;
    PmodNamed *cursors, *exe;
    PmodRule *rules;
    PmodTerrain terrain;
    /* the assets by picture id: first[pic] .. the index list (sorted by priority, then order, best first) */
    int32_t *by_pic_first, *by_pic_n, *by_pic;
    int32_t npic_ids;
    int32_t material_of[256];   /* the best material per palette index, -1 none */
    uint32_t any_anim;          /* 1 when an entry has frames */
    int32_t max_overflow;       /* the largest asset overflow (0: the compositor never looks for one) */
    uint32_t any_cover;         /* MODERN-13: 1 when an asset has `cover` (the windows and the instances' order kept) */
    int32_t nstartup_images, nstartup_fonts;
    PmodStartupImage *startup_images;
    PmodStartupFont *startup_fonts;
    /* MODERN-17 `ink`: text darker than ink_dark (luma 0..255; 0 no rule) over art darker than it shows ink_light
       (0xRRGGBB) instead: the core's black text on the pack's dark panels (Civ1RE's ivory on ink) */
    int32_t ink_dark;
    uint32_t ink_light;
} PmodPack;
const PmodPack *pmod_pack(void);    /* NULL: none */
/* MODERN-18 (for MODERN-19's pmsk.c): file index f's name in the pack (an entry's `file`, a level's derived name),
 * valid while the pack stays open; NULL without a pack or outside 0..nfiles-1 (PmodPack.files is not filled) */
const char *pmod_file_name(int32_t f);

/* MODERN-16: the startup section's file index of image `role`, and of the atlas of height px with its cells (*cells);
 * -1 when the pack has none */
int32_t pmod_startup_image(const char *role);
int32_t pmod_startup_font(int32_t px, int32_t *cells);

/* MODERN-03c: the bytes of file index f (host_alloc; the caller frees): 0, or -1 (noted once) */
int pmod_file_bytes(int32_t f, uint8_t **data, size_t *len);
/* one more line in the pack's log */
void pmod_pack_note(const char *line);

/* the frame of fr at host time t (ms since the asset first showed, for `once`): the file index */
int32_t pmod_frame_at(const PmodFrames *fr, int32_t file0, uint64_t t_ms, uint64_t first_ms);
/* MODERN-06: the frame's index in fr (0 when fr has no frames) and, for `interpolate`, the next frame's index and the
 * weight of the next frame (0..256; 0 without interpolation and at the end of a `once`) */
int32_t pmod_frame_index(const PmodFrames *fr, uint64_t t_ms, uint64_t first_ms, int32_t *next, uint32_t *w256);
/* the redraw step of interpolated frames (ms): about 12 per second (design D4) */
#define PMOD_LERP_MS 80u
/* MODERN-15: set to 1 by pmod_frame_at and pmod_frame_index whenever the frame they give depends on the time (an
 * entry of more than one frame); the compose's memo keeps no pixel composed while it was set (pmod_comp.c) */
extern PM_TLS int pmod_time_used;            /* MODERN-24: per thread */

/* ---- pmod_comp.c ------------------------------------------------------------------------------------------------- */
void pmod_comp_invalidate(void);
void pmod_comp_reset(void);         /* the pack changed */
/* MODERN-03c, for pmod_ui.c: the compositor's sampler (pmod_comp.c sample), the mirror's top word at screen (x, y)
 * (NONE outside), its generation (changes with every mirror copy that changes it, MODERN-15), the animation's clock
 * and its bookkeeping */
uint32_t pmod_sample(const uint32_t *px, int32_t w, int32_t h, double x, double y, double fx, double fy);
/* MODERN-18 (play): pmod_sample of file fi's image (w x h, px: level 0) where a footprint over 1.5 pixels reads the
 * reduced level (pmod_img_level) that brings it to 0.75 .. 1.5: one bilinear tap instead of up to 16 */
uint32_t pmod_sample_file(int32_t fi, int32_t w, int32_t h, const uint32_t *px, double x, double y, double fx,
                          double fy);
uint32_t pmod_mirror_word(int32_t x, int32_t y);
/* MODERN-32: the mirror's index byte at screen (x, y) (0 outside); pmod_sentry_look: a colour (ARGB, premultiplied or
 * straight) in the sentry look, its alpha kept (the map's sentried unit and the city window's card alike) */
uint8_t pmod_mirror_index(int32_t x, int32_t y);
uint32_t pmod_sentry_look(uint32_t c);
uint32_t pmod_mirror_gen(void);
void pmod_mirror_dims(int32_t *w, int32_t *h);  /* MODERN-15: the mirror's size (0 x 0: none) */
uint64_t pmod_now_ms(void);
void pmod_anim_note(int32_t hx, int32_t hy, uint64_t next);
uint64_t pmod_next_boundary(const PmodFrames *fr, uint64_t t);
/* MODERN-21 (the user's direction of 2026-11-04: the open sea still; rivers, shores and inland waters animated).
 * The map's ocean bodies: connected Ocean squares, 8-neighbour, the east-west wrap (x 79 touches x 0), rows 0..49
 * without a north-south wrap.  A body of at most PMOD_INLAND_MAX squares is inland water (Civ1 has no lake terrain;
 * the largest seen: 18 squares on 11 new games, 6 on Earth; the smallest world ocean 2265).
 * pmod_water_sync takes the map (sea[x * 50 + y] 1 for Ocean) and finds the bodies again when it changed (1 then);
 * pmod_water_body the size of (x, y)'s body (x wrapped; 0: not Ocean, outside the rows or no map yet).
 * pmod_water_key: an appearance key of square (x, y) with PMOD_KEY_STILL added when the square is open sea drawn
 * still: Ocean, no land among its 8 neighbours (every quarter set 0), no whole-square coast, no river mouth, no roads
 * (bit 21), and its body not inland.  Bit 31 is never set by ComputeTileAppearanceKey (31 bits at most; F360's
 * extended key keeps it clear too); RenderTileFromKey's decoding (tile_layers) drops it, and every cache that keys on
 * the key (the composites, the steps' preps, the TILE dictionary) keeps still and animated apart.  The composite of a
 * key with it takes every layer from the sheet's own cell (no animated cell, no step).
 * pmod_water_tile_key: the TILE dictionary's key of the core's key of Ocean square (x, y) (pmod_probe.c tile_render):
 * pmod_water_key's, and since F360 (core/seakey.h; the core's key of an Ocean square with a road or railroad is the
 * extended key, whose bit 21 pmod_water_key refuses) such a square is still too when open sea: its land mask 0, no
 * river mouth, its body not inland.  Its picture is the sea's own composite (the bare key: no roads) with the roads
 * over it.  pmod_map_update's square keys come from the bare map (no roads), so pmod_water_key gives them alike. */
#define PMOD_INLAND_MAX 64
#define PMOD_KEY_STILL 0x80000000u
int pmod_water_sync(const uint8_t sea[4000]);
int32_t pmod_water_body(int x, int y);
int pmod_water_open_key(uint32_t key);  /* 1: the key's own fields say open water (the body not asked) */
uint32_t pmod_water_key(uint32_t key, int x, int y);
uint32_t pmod_water_tile_key(uint32_t key, int x, int y);  /* F360: and the open-sea Ocean-road key */
/* ---- pmod_ui.c (MODERN-03c) ---------------------------------------------------------------------------------- */
void pmod_ui_reset(void);
/* MODERN-24: before a compose's bands run on several threads (pmod_ui.c) */
void pmod_ui_par_prep(const PmodPack *pk);
/* inside the observer's guard (pmod_on_core_present, pmod_sync): the faces' glyph cells, the windows (rules) */
void pmod_ui_on_present(void);
/* a GLYPH word's art at cell position (gx, gy) (original pixels, with the fraction) for a host pixel covering fp
 * original pixels: 1 with *art (alpha the coverage, RGB the colour the text colour is multiplied by; 0 outside the
 * glyph's ink), 0 when no entry draws that face and character */
int pmod_ui_glyph(const PmodPack *pk, uint32_t w, double gx, double gy, double fp, uint32_t *art);
/* MODERN-17: 1 when the cell pmod_ui_glyph draws for word w is `own` (a picture in its own colours: its RGB drawn as
 * is, not times the text colour; it reaches two pixels past the original's ink) */
int pmod_ui_glyph_own(const PmodPack *pk, uint32_t w);
/* the glyph cell of a GLYPH word (the entry's cw/ch, else the face's): 1, or 0 when unknown */
int pmod_ui_glyph_cell(uint32_t w, int32_t *cw, int32_t *ch);
/* a CHROME word's art (nine-slice per element; civ.exe's icon over ICON) at screen (sx, sy) and fraction (u, v) */
uint32_t pmod_ui_chrome(const PmodPack *pk, uint32_t w, int32_t sx, int32_t sy, uint32_t u, uint32_t v, double fpx,
                        double fpy, int32_t hx, int32_t hy, int *ok, int *blend);
/* the first rule matching word w at screen (sx, sy): a texture tiled in host space */
uint32_t pmod_ui_rule(const PmodPack *pk, uint32_t w, int32_t sx, int32_t sy, double fpx, double fpy, int32_t hx,
                      int32_t hy, int *ok, int *blend);
/* MODERN-13: the topmost window holding screen pixel (sx, sy), as an index into the list read at the last present
 * (-1: none, or no list: the observer is off or the pack has no `cover` asset and no window rule) */
int32_t pmod_ui_window_at(int32_t sx, int32_t sy);
/* DISPLAY-69: during the hole pass (pmod_comp.c), the points fn admits are the map window's (map: its hwnd) in
 * pmod_ui_window_at; fn NULL ends it.  Set on the core's thread, before any band runs */
void pmod_ui_window_hole(int (*fn)(int32_t, int32_t), uint16_t map);
/* MODERN-18: window i's rectangle (screen pixels, right and bottom excluded): 1, or 0 when there is none */
int pmod_ui_window_rect(int32_t i, struct PresentRect *out);
/* MODERN-18: window i's class ("" when there is none) */
const char *pmod_ui_window_class(int32_t i);
/* MODERN-15: changes when what pmod_ui_on_present read changed (a face's cells became known, the window list), so
 * the compose's memo forgets the pixels composed before (pmod_comp.c) */
uint32_t pmod_ui_gen(void);
/* MODERN-27: changes only when a face's cells became known (or a test set its faces or windows): the compose's memo
 * forgets every pixel then; a change of the window list alone forgets only where it alters (pmod_ui_wchg_take) */
uint32_t pmod_ui_face_gen(void);
/* MODERN-27: the screen rectangles where the topmost window differs since the last take (at most max: their count),
 * or -1 when they are not known (every pixel); the list emptied */
int pmod_ui_wchg_take(struct PresentRect *r, int max);
/* one axis of a nine-slice (tests): see pmod_ui.c */
double pmod_nine(double X, int32_t W, double k, int32_t a, int32_t b, int32_t n);

#endif /* CIV_PRESENT_PMOD_INT_H */
