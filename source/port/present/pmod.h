/*
 * pmod.h - Modern: the provenance probes and their verification (MODERN-02b), the pack loader and the compositor
 * (MODERN-03a/b) and the review harness's entry points (MODERN-04); docs/modern-provenance-design.md, the pack
 * format docs/modern-pack-format.md, D3..D6 of docs/graphics-mods-modern-custom-plan-20261102.md.  Portable C.
 *
 * The host's wiring (section "host API" below; the Options card and the live switch call only these):
 *   1. present_modern_prepare() before the core runs (after obs_init / present_profiles_init), whenever a Modern
 *      pack is found or may be chosen later: it turns the w16 provenance planes on (w16_prov_enable(1)).  Without it
 *      every probe returns at its first branch and a pack loaded later is refused for drawing (design 8: "restart
 *      with the pack").
 *   2. present_modern_set_pack(path): a folder holding manifest.json or a .zip; 0 loaded, -1 refused (only a missing
 *      or invalid manifest.json refuses a pack); present_modern_reason() names why.  NULL forgets the pack.
 *   3. present_modern_enable(on): the live switch (the Modern card); the next present draws with or without the
 *      pack.  present_modern_active() is 1 while the compositor draws (prepared, a pack, the switch on).
 *   4. Nothing per frame: the compositor runs inside present.c's layer() and the animation inside present_tick.
 *      present_modern_tick(host_us) is optional, for a back end whose own loop wants to pace the animation
 *      (it only marks the animated rectangles due; it never sends a message or reads a virtual clock).
 *   present_modern_set_cache_budget(bytes) sets the decoded-image cache's budget (default 1 GB; the host passes a
 *   quarter of its physical memory); the cache never refuses an image, it evicts least recently used.
 *
 * P0.  The probes run inside the observer's guard and read the emulation through w16q_* only; they write the w16
 * planes (host memory beside the emulation) and this module's tables.  The compositor reads the screen planes and the
 * virtual screen's bytes and writes only the view.  The simulation, the RNG, the virtual clock and the core's frames
 * are the same with Modern on or off (tests/test_pmod.c, the harness's --modern-pack runs).
 */
#ifndef CIV_PRESENT_PMOD_H
#define CIV_PRESENT_PMOD_H

#include <stddef.h>
#include <stdint.h>

#include "frame.h"

struct ObsProbe;
struct PresentLayout;

/* ---- host API ------------------------------------------------------------------------------------------------- */
int present_modern_prepare(void);
int present_modern_set_pack(const char *path);
const char *present_modern_reason(void);
void present_modern_enable(int on);
int present_modern_enabled(void);
int present_modern_active(void);
/* MODERN-03c: 1 when the Modern style can be chosen (a pack loaded and the provenance on since the start) */
int present_modern_ready(void);
void present_modern_tick(uint64_t host_us);
void present_modern_set_cache_budget(uint64_t bytes);
/* MODERN-03c: the host's font rasteriser for `glyphs` entries with font_file (win32: GDI; none: those entries are
 * not drawn and an atlas entry for the face is used, else the original glyph).  It draws character ch (Windows-1252)
 * of the font in font[0..n) (family "" : the file's first; weight 400 normal) into w x h coverage bytes (0..255) of a
 * glyph cell whose baseline lies `ascent` pixels down: 0, or -1 refused.  Called outside the guard, at the compose. */
typedef int (*PmodRaster)(void *ctx, const uint8_t *font, size_t n, const char *family, int32_t weight, uint8_t ch,
                          int32_t w, int32_t h, int32_t ascent, uint8_t *alpha);
void present_modern_set_rasteriser(PmodRaster fn, void *ctx);
/* MODERN-03c: the host's cursor of pack art (win32): w x h ARGB (straight alpha) at `scale` image pixels per logical
 * pixel, hot spot (hot_x, hot_y) in image pixels; the host resamples it to its cursor factors.  Without a hook the
 * art is reduced to logical pixels and given to host_set_cursor_pixels. */
typedef void (*PmodCursorHook)(const uint32_t *argb, int32_t w, int32_t h, int32_t hot_x, int32_t hot_y, double scale);
void present_modern_set_cursor_hook(PmodCursorHook fn);

/* ---- MODERN-02b: the probes (pmod_probe.c) --------------------------------------------------------------------- */
/* the run's tables forgotten (present_profiles_init) */
void pmod_probe_reset(void);
/* the observer's probe hits (present.c's map listener passes every hit; nothing while the planes are off) */
void pmod_on_probe(const struct ObsProbe *p);

/* The picture table: PIC's 8-bit index names a (picture id, colour base) pair read by GR_PicRead in this run, in
 * the order first read (design correction 10.3), with a host copy of its decoded bytes (w x h, rows w apart). */
#define PMOD_PIC_MAX 256
typedef struct PmodPic {
    uint16_t id;                /* the CvPc resource id */
    uint8_t base;               /* GR_PicRead's colour base */
    int32_t w, h;
    uint8_t *px;                /* the bytes GR_PicRead left in the port (host_alloc) */
} PmodPic;
const PmodPic *pmod_pic(uint32_t index);          /* NULL: not assigned */
uint32_t pmod_pic_count(void);

/* The TILE dictionary: (appearance key, terrain) -> an id never reused in the run, with the bytes RenderTileFromKey
 * wrote (the verification's reference, design 4 "Verification"; correction 10.4). */
#define PMOD_TILE_MAX 0x7FFFFu
/* MODERN-31: a picture the composites left on a tile (a road, railroad, irrigation, a mine, a river...): its table
 * index, a tile pixel of it and the picture's pixel there less that tile pixel (one entry per placement) */
#define PMOD_TILE_PLACE 16
typedef struct PmodPlace {
    uint16_t pic;
    uint8_t u, v;
    int16_t dx, dy;
} PmodPlace;
typedef struct PmodTile {
    uint32_t key;
    int16_t terrain;            /* GetTerrainType of the square (-1: unknown) */
    int16_t w, h;               /* 32 x 32 */
    uint8_t ref[32 * 32];
    /* the square's bare appearance (the human's known improvements cleared, as pmap_modern.c): its key, and 1 per
     * pixel where the core's tile equals the bare tile (terrain; roads, irrigation and the like are not) */
    uint32_t bare_key;
    uint8_t bare_ok;
    uint8_t terrain_px[32 * 32];
    /* MODERN-31: the picture claims RenderTileFromKey's tile kept where it is not terrain (terrain_px 0), by placement:
     * nplace of them (a tile with more keeps the first PMOD_TILE_PLACE) */
    uint8_t nplace;
    PmodPlace place[PMOD_TILE_PLACE];
} PmodTile;
const PmodTile *pmod_tile(uint32_t id);           /* NULL: no such id */
uint32_t pmod_tile_find(uint32_t key, int terrain);   /* MODERN-51: the id of (key, terrain) recorded, 0 none */
uint32_t pmod_tile_count(void);
/* MODERN-57 (the mod kit): the terrain sheet's cells (row * 16 + column) tile id is drawn from: their count */
int pmod_tile_cells(uint32_t id, int *out, int max);

/* the colour substitutions ReplaceTileColor made in this run (civ colours, city and grey tiles; design 6) */
int pmod_subst(uint8_t from, uint8_t to);

/* Verification (design 4): 1 when `word` is a valid claim for a pixel whose index byte is `index`; *subst (may be
 * NULL) 1 when it is valid through a ReplaceTileColor substitution (the compositor tints by the shown colour), 2 when
 * only through two in a row (MODERN-32: a sentried unit, DrawUnitAt 1110:10DB, greys its civ's colours, which
 * InitGameColorTables made from the sprite's key colours; the compositor draws the instance in the sentry look). */
int pmod_verify(uint32_t word, uint8_t index, int *subst);

/* The probes' counters (diagnostics, the harness): hits per kind, words written, replays refused. */
typedef struct PmodProbeStats {
    uint32_t pic_reads, pic_full, tile_renders, tile_full, overlays, composites, port_draws, fills, substs, recolours;
    uint32_t refused;           /* a replay whose arguments were unreadable (nothing written) */
} PmodProbeStats;
const PmodProbeStats *pmod_probe_stats(void);
/* MODERN-15: changes whenever what the probes' tables say changed (a picture, a tile, a substitution, a reset) */
uint32_t pmod_probe_gen(void);
/* MODERN-27: changes only when a change of the tables may alter a pixel composed before (pmod_probe_gen less the new
 * tiles: their ids were in no word before) */
uint32_t pmod_probe_memo_gen(void);

/* The replays' arithmetic, pure (tests compare them with the core's own output; the probes use them):
 * CompositeTileToBuffer 11A8:13C0 and DrawTileToPortPixels 11A8:15CE's scaled path call emit(ctx, dst_off,
 * src_off) for every byte the core writes (offsets from the destination's and the tile pixels' first byte), in
 * the core's order; the key test is the caller's: the core writes the byte when its value is not the key, or
 * always when `all` is 1 (the key 0xFF of the unkeyed paths).  0, or -1 when the arguments draw nothing. */
typedef void (*PmodEmit)(void *ctx, int32_t dst, int32_t src, int all);
int pmod_replay_composite(int16_t sw, int16_t sh, uint8_t key, int scaled, int pad, int16_t num, int16_t den,
                          PmodEmit emit, void *ctx);

/* tests only (tests/test_pmod.c): the tables filled as the probes would, without the core: a picture at table index
 * `index` (0, -1 refused), a dictionary tile (its id; terrain_px NULL: no bare mask) and a substitution */
int pmod_test_pic(uint32_t index, uint16_t id, uint8_t base, int32_t w, int32_t h, const uint8_t *px);
uint32_t pmod_test_tile(uint32_t key, int16_t terrain, const uint8_t ref[32 * 32], uint32_t bare_key,
                        const uint8_t *terrain_px);
void pmod_test_subst(uint8_t from, uint8_t to);
/* MODERN-31: tile id's placement of picture claim `word` at its tile pixel (u, v) */
void pmod_test_tile_place(uint32_t id, uint32_t word, int u, int v);
/* MODERN-31: world square (col, row)'s bare key and terrain in the map's snapshot (the squares' Modern terrain without
 * a core); col -1: no snapshot again */
void pmod_test_square(int col, int row, uint32_t bare_key, int terrain);
/* tests only, MODERN-47: the city window's map box at screen pixel (ox, oy) (its 5 x 5 squares of 24 pixels) and its
 * client (512 x 320, the box at (214, 44) in it: where the walls over a fortified unit are left out) when on, as
 * csm_take takes them at a core present (which takes them again: set it after pmod_on_core_present) */
void pmod_test_csm(int on, int32_t ox, int32_t oy);
/* tests only, MODERN-15: the compositor's caches (the memo, the sample planes and caches, the claim and glyph-neighbour
 * tables, the opaque picture path) used (1, the default) or not (0: the reference a compose without them gives) */
void pmod_test_caches(int on);
/* tests only, MODERN-22: the animated entries' still tables (pmod_comp.c still_map) used (1, the default) or not (0:
 * every animated entry animated everywhere); either forgets the tables made */
void pmod_test_still(int on);
/* tests only, MODERN-44 (F6): the cover scans that found again only the bands of the mirror's changed rows so far, *bands
 * (may be NULL) the bands the last one scanned */
uint32_t pmod_test_cover_rows(int32_t *bands);
/* DISPLAY-69 (pmod_comp.c hole_pass): the Modern compose's hole pass on the windowless canvas at level 0 (the map
 * piece's covered client composed from pmap's M), its counts since the reset: the passes, the screen pixels patched,
 * the client pixels composed, and its host time in microseconds (informational): the patch with the covers built over
 * it, the hole's compose, the mirror put back with the covers built again, the longest pass.  Tests only: the pass
 * left out (off 1) or run (0, the default) */
typedef struct PmodHoleStats {
    uint64_t passes, patched, composed;
    uint64_t us_build, us_compose, us_restore, us_max;
} PmodHoleStats;
const PmodHoleStats *pmod_hole_stats(void);
void pmod_hole_stats_reset(void);
void pmod_test_hole(int off);
/* tests only, MODERN-24: every compose of more than one tile row cut into its bands (pmod_comp.c compose_body), composed
 * on the calling thread in reverse order (1), or the bands only for a large compose on several threads (0, the default) */
void pmod_test_par(int on);
/* tests only, MODERN-27: pmod_compose_stop stops a compose at once (1), or after its least run (0, the default:
 * 8 ms of host time) */
void pmod_test_stop_min(int none);
/* tests only, MODERN-28: the screen tiles whose kept chrome element mask (the ek scans' skip) differs from the mirror's
 * words (0: all fresh; -1: no mirror) */
int pmod_test_ekm_stale(void);
/* tests only, MODERN-28: the per-tile map of the pixels with a changed entry within one pixel (pal_jobs' pc_block) for
 * entries chg[256] over the mirror, into out (the mirror's pixels); the tiles with one (-1: no mirror) */
int pmod_test_pc_map(const uint8_t chg[256], uint8_t *out);
/* tests only, MODERN-28: the animated terrain's steps in bands under pmod_test_par whose entries were made in another
 * order than the serial scan's (pmod_comp.c atd_make); *checked those compared */
int32_t pmod_test_at_order(int32_t *checked);
/* tests only, MODERN-28: the due set's tiles (pmod_comp.c dt_rects) on given pixels: 0, or the number of the first case
 * that failed (1 a blob across four tiles is one rectangle, exactly it; 2 a diagonal band of 400 rows: every pixel in a
 * rectangle, two to four of them, not their box; 3 the same joined to one; 4 nothing noted: none; 5 the band of 2000
 * rows: at least four, a quarter of their box at most; 6 two blobs 40 pixels apart: their box; 7 two a view apart:
 * two).  The due set is emptied before and after */
int pmod_test_dt(void);

/* ---- statistics of the screen's planes (the harness's --dump-prov, MODERN-04) ------------------------------------ */
enum { PMOD_K_NONE = 0, PMOD_K_PIC, PMOD_K_TILE, PMOD_K_GLYPH, PMOD_K_MATERIAL, PMOD_K_CHROME, PMOD_K_CURSOR,
       PMOD_K_EXT, PMOD_K_COUNT };
typedef struct PmodRegionStats {
    uint32_t total;
    uint32_t kind[PMOD_K_COUNT];         /* pixels per recorded kind */
    uint32_t verified[PMOD_K_COUNT];     /* of them, verified against the index byte */
} PmodRegionStats;
/* The screen rectangle r (clipped): the counts.  0, or -1 when the planes are off. */
int pmod_region_stats(const PresentRect *r, PmodRegionStats *st);
/* The kinds image of the screen rectangle r: XRGB, w x h of r, rows r's width apart (host_alloc; the caller frees):
 * NONE black, PIC verified green / failed red, TILE verified blue / failed magenta, GLYPH white, MATERIAL grey,
 * CHROME yellow, other kinds cyan.  NULL when the planes are off. */
uint32_t *pmod_kinds_image(const PresentRect *r, int32_t *w, int32_t *h);

/* ---- MODERN-03: the compositor (pmod_comp.c) --------------------------------------------------------------------- */
/* present.c layer(): after present_scale, before the map layer's overlay; draws pack art into view (the client,
 * cw x ch XRGB) over the host rectangle *out (grown by what it writes) for the visible frame f laid out by L.
 * Nothing unless present_modern_active() and the Windows profile is visible. */
void pmod_compose(const PresentFrame *f, uint32_t *view, int32_t cw, int32_t ch, const struct PresentLayout *L,
                  PresentRect *out);
/* MODERN-26: pmod_compose, but its bands may go on running on the host's pool (host.h host_par_start) after it
 * returns: 1 then, and the compose is ended by pmod_compose_take (*out given there); 0 when it composed as pmod_compose
 * (*out grown).  While it runs nothing else of the compositor's may be called (the caller's state: f, view and L stay
 * as they are; the window's picture shows meanwhile), but pmod_compose_busy, pmod_compose_take and pmod_join.
 * pmod_compose_busy: 1 while its bands run; pmod_compose_take: waits for them and ends it: 1 with *out as
 * pmod_compose would have left it, 0 when no compose was started; pmod_join: ends it, *out kept for the take.  Headless
 * (no pool) it composes as pmod_compose: the same pixels, the bands' records in the same order. */
int pmod_compose_start(const PresentFrame *f, uint32_t *view, int32_t cw, int32_t ch, const struct PresentLayout *L,
                       PresentRect *out);
int pmod_compose_busy(void);
int pmod_compose_take(PresentRect *out);
void pmod_join(void);
/* MODERN-27 (item 5): the compose begun on the pool ended now, its bands not yet begun left out (the core's thread
 * waits only for those that run, short: whole frame rows of about 12,288 client pixels), after the compose ran 8 ms
 * at least: pmod_compose_take then gives the client rows composed; *rest_fy the first frame row of the rows left
 * out, whose client rows the caller composes again (scaled afresh, as any job), -1 when none were.  Nothing when
 * none was begun */
void pmod_compose_stop(int32_t *rest_fy);
/* MODERN-27 (item 5): pmod_compose_start of frame rectangle fr scaled by sc (its layout the compose's): *out is
 * present_scale's client rectangle of fr, and each band scales its own client rows first (as present_scale would
 * have before the compose), so the rows of bands a stop leaves out stay as they were */
struct PresentScaler;
int pmod_compose_start_scaled(const PresentFrame *f, uint32_t *view, int32_t cw, int32_t ch,
                              const struct PresentScaler *sc, const PresentRect *fr, PresentRect *out);
/* MODERN-27 (item 5): the frame rows, at most `rows`, of a compose of a frame rectangle fw pixels wide under layout L
 * whose bands on the pool (pmod_compose_start) end in about span_us: rounds of as many bands as the pool has
 * threads, each of whole frame rows as compose_body cuts them, by the cost of a client pixel on one thread in the last composes
 * begun on the pool (`rows` until there was one).  A core's probe waits for them at most that long */
int32_t pmod_compose_cut(const struct PresentLayout *L, int32_t fw, int32_t rows, uint32_t span_us);
/* MODERN-27: while on, a pmod_compose of 4,096 client pixels or more composes its bands (whole frame rows, as one begun
 * on the pool) on the pool's threads with the core's (host_par_run), not only one of 65,536 or more in bands of whole
 * screen tile rows (present.c: an animation step's job composed in the tick) */
void pmod_compose_small_par(int on);
/* MODERN-27 (the verify mode): changes at each change of the mirror (words, indices or the palette) */
uint32_t pmod_mirror_seq(void);
/* MODERN-27 (the verify mode): 1 while the map's view is not the mirror's (taken at the core's map draw, before the
 * core presents that draw: a compose then reads the cities at the new view over the mirror's old map) */
int pmod_view_ahead(void);
/* MODERN-27: the verify mode's compose (present.c, CIV64_MODERN_VERIFY): as pmod_compose, without the memo and the
 * caches, the memo's state kept: a pass's view against it pixel by pixel (a diagnosis, never in a normal run) */
void pmod_compose_plain(const PresentFrame *f, uint32_t *view, int32_t cw, int32_t ch, const struct PresentLayout *L,
                        PresentRect *out);
/* MODERN-48: as pmod_compose, at a layout other than the view's (present.c: the popup layer's magnified rectangle at n
 * times the 1:1 scale), into a picture of its own: no memo, no animated entries or due set of the view's written, the
 * covers due left to the view; its own sampled-art cache and sample planes.  The view's next compose is as without it */
void pmod_compose_aside(const PresentFrame *f, uint32_t *view, int32_t cw, int32_t ch, const struct PresentLayout *L,
                        PresentRect *out);
/* MODERN-48: the verify mode's reference of it: the same without any cache */
void pmod_compose_aside_plain(const PresentFrame *f, uint32_t *view, int32_t cw, int32_t ch,
                              const struct PresentLayout *L, PresentRect *out);
/* MODERN-26 (memory): game 1: the startup screens' own pictures (the pack's startup/ folder) out of the cache while
 * the game shows, at most once a second (the startup screens keep their prepared copies; shown again, they decode at
 * first use), and the prewarm leaves them; game 0: the startup screens show again (decoded ahead as before) */
void pmod_startup_release(int game);
/* the tick (present_tick_at, host time): 1 when an animated asset shown changed its frame since the last compose,
 * with the client rectangle to compose again in *due */
int pmod_anim_due(uint64_t now_us, PresentRect *due);
/* the animation's clock for the next compose (present_tick_at passes its host time) */
void pmod_set_time(uint64_t now_us);
/* MODERN-27: the composes take a pixel of animated terrain alone, kept as its entry, from its step's colour (the host's
 * clock: what the window shows of it; headless and the tests compose it again) */
void pmod_ap_fast(int on);
/* MODERN-27: the scroll shift of the last core present (pmod_on_core_present): 1 with the client rectangle whose
 * composed pixels moved by (*dx, *dy) client pixels (the caller moves its picture's the same: what nothing moved into
 * is composed again), once; 0 none.  Its exported helper moves the w x h pixels of a 32-bit picture of `stride`
 * pixels a row at rectangle r by (dx, dy) inside r (what nothing moves into black). */
int pmod_take_shift(PresentRect *rc, int32_t *dx, int32_t *dy);
void pmod_shift_picture(uint32_t *px, int32_t stride, const PresentRect *r, int32_t dx, int32_t dy);
/* MODERN-40: with the shift pmod_take_shift handed out (r, dx, dy), pmod_shift_picture also moves the columns the
 * world's east-west wrap brings back to the other side (pmod_comp.c wrap_rect); pmod_shift_wrapped gives the client
 * rectangle they hold then (1), else 0 */
int pmod_shift_wrapped(const PresentRect *r, int32_t dx, int32_t dy, PresentRect *wr);
/* MODERN-40 (tests only): the scroll shift's wrap on (1, the default) or off */
void pmod_test_wrap(int on);
/* MODERN-23: while held (present.c: the player acts, docs/modern-performance.md 11), no animation step is due: the
 * assets', the terrain's and the zoom layer's steps wait (each frame still follows the clock: a step after the hold
 * shows the frame of its time, the look and speed are kept); the footprints of covers that came or went are not held */
void pmod_anim_hold(int on);
int pmod_anim_held(void);
/* MODERN-06, layer() after the compose and the map layer: the client pixels that showed nothing but animated
 * terrain sampled again at their next frame (host time now_us) into view (cw x ch, as composed); 1 with *out the
 * pixels written.  Pixels under the map layer are left to it. */
int pmod_anim_terrain(uint32_t *view, int32_t cw, int32_t ch, uint64_t now_us, PresentRect *out);
/* layer(): when the animation is due at now_us, the frame rectangle to scale again before the compose (1), and the
 * animation's clock set to now */
int pmod_take_due(const struct PresentLayout *L, const PresentFrame *f, uint64_t now_us, PresentRect *fr);
/* MODERN-06: the same as up to `max` separate frame rectangles (the count; 0 when not due): present.c scales and
 * composes each by itself after the damage's compose, then calls pmod_due_paced, which keeps the next asset step at
 * least four times that work's own time away (the terrain's pacing, design correction 10.18).  MODERN-13: first, and
 * whether or not the animation is due, the footprints of `cover` instances that came or went at the last compose's
 * rebuild outside its damage (a parade figure's previous frame or place), so no cover leaves a trail.  MODERN-28: the
 * steps' rectangles follow the animated pixels by tiles of 16 x 16 client pixels (a coast's edge across the view is
 * many small rectangles, not a few boxes mostly of still pixels); more than max are joined in pairs */
#define PMOD_DUE_MAX 256
int pmod_take_due_n(const struct PresentLayout *L, const PresentFrame *f, uint64_t now_us, PresentRect *fr, int max);
void pmod_due_paced(void);
/* MODERN-18 (play): the same pacing from cost_us, the composing time of a step that present.c composed in slices
 * (its deferred frames: a pass of its own), not the time since pmod_take_due_n */
void pmod_due_paced_cost(uint64_t cost_us);
/* MODERN-18 (play): the index of the first of those rectangles that is an asset step's (the covers' come first); while
 * pmod_due_step(1), the compose draws the pixels the terrain steps keep (animated terrain alone) as they last drew
 * them and composes only the others (an asset's step changes nothing else) */
int pmod_due_from(void);
void pmod_due_step(int on);
/* MODERN-18 (present.c's deferred core frames, profile.h): at a pass's start, unless something forgot the whole memo
 * and was not yet composed (a change that is not local, the pack's tables, a new layout), up to `max` frame rectangles
 * holding every client pixel the changes since the previous pass can alter by the memo's rules (a palette step's
 * pixels, the local mirror changes and LOCAL_RAD around them, every pixel the memo forgot or does not keep; animated
 * terrain alone left to its own steps when anim_clean): their count (0: none), else -1 (the pass composes the
 * damage).
 * pmod_pass_whole: a pass of the whole frame begins (the animated terrain's entries afresh, as a whole compose). */
int pmod_pal_jobs(const PresentFrame *f, int32_t cw, int32_t ch, const struct PresentLayout *L, int anim_clean,
                  PresentRect *jobs, int max);
/* MODERN-40: pmod_pal_jobs's jobs tall (1) or one tile row each (0, the default): a run of tiles that continues a job
 * of the tile row above it extends that job down when their union holds at most a quarter more than their tiles (the
 * pass after a scroll shift: present.c) */
void pmod_pal_jobs_tall(int on);
/* MODERN-38: when pmod_pal_jobs refused, before the pass's first compose: up to `max` frame rectangles holding the
 * pixels the local changes pending alter (their forget's: the memo forgetting everything drops them), those inside
 * `inside` (the damage, NULL none) left out; their count (0 none) */
int pmod_lr_jobs(const PresentFrame *f, int32_t cw, int32_t ch, const struct PresentLayout *L,
                 const PresentRect *inside, PresentRect *jobs, int max);
void pmod_pass_whole(void);
/* MODERN-18 (pmod_pack.c "the prewarm"): while a pack is ready, at each tick: the first call starts the worker that
 * decodes the pack's images ahead (none headless; before Modern shows, only the game's look: the switch finds it
 * ready), later calls adopt its results into the cache.  pmod_prewarm_state:
 * 0 not started, 1 the worker runs, 2 done or no worker; *jobs its files, *settled those adopted or left. */
void pmod_prewarm_poll(void);
int pmod_prewarm_state(int32_t *jobs, int32_t *settled);
/* tests (no worker headless): the prewarm's jobs made and run at once on the calling thread, for pmod_prewarm_poll to
 * adopt: their count, -1 without a pack */
int32_t pmod_prewarm_test_inline(void);
/* present_core_frame (inside the guard): the mirror of the screen's index bytes, planes and palette over r (the whole
 * screen when the mirror is new) while Modern is active */
void pmod_on_core_present(const uint8_t *screen, int32_t w, int32_t h, const uint8_t *rgb768, const PresentRect *r);
/* present_tick_at (inside the guard): the whole mirror when Modern became active since the last present */
void pmod_sync(void);
/* present_tick_at: 1 once after Modern was switched, a pack loaded or the mirror made (the whole view again) */
int pmod_take_redraw(void);
/* the map layer at zoom levels other than 0 (pmap_layer.c; design 5 "Zoom levels other than 0"):
 * pmod_map_update (inside the guard, pmap_inview.c's refill) takes the bare tiles of the latest snapshot;
 * pmod_map_on is 1 while the layer may ask; pmod_map_world gives the Modern colour of world pixel (wx, wy) at the
 * sub-pixel (u, v) (1/65536) for a host pixel covering fp world pixels, given the world indices nb[] of the pixel,
 * its left, right, upper and lower neighbours: 1 with *rgb where the pixel is bare terrain, else 0 (classic) */
void pmod_map_update(void);
int pmod_map_on(void);
int pmod_map_world(int64_t wx, int64_t wy, uint32_t u, uint32_t v, double fp, const uint8_t nb[5], uint32_t *rgb);
/* MODERN-06: the zoom layer's animated terrain (host time, never the simulation's): pmod_map_anim_due is 1 when a
 * terrain pixel the layer drew reached its next frame by now_us (present_tick_at shows then); pmod_map_anim_take
 * (pmap_overlay, after pmod_set_time) takes it: 1 when the layer's whole box is to be put again */
int pmod_map_anim_due(uint64_t now_us);
int pmod_map_anim_take(void);
/* MODERN-06, the zoom layer's put (pmap_layer.c put_modern): pmod_map_anim_row forgets client row hy's pixels
 * [l, r) (cw x ch the client), pmod_map_anim_mark keeps client pixel (hx, hy) as the animated terrain the last
 * pmod_map_world drew there; pmod_map_anim_put samples the kept pixels inside the n clip rectangles again at their
 * next frame into view (1 with *out the pixels written), without putting the layer again */
void pmod_map_anim_row(int32_t hy, int32_t l, int32_t r, int32_t cw, int32_t ch);
/* MODERN-41: a count that changes whenever the Modern map's colours may change without a change of the world's
 * pixels (the pack, its images, the caches, the cities' plates): the zoom layer's kept Modern pixels (pmap_layer.c)
 * are made again then */
uint32_t pmod_map_epoch(void);
void pmod_map_anim_mark(int32_t hx, int32_t hy, int32_t cw, int32_t ch);
/* MODERN-42: the layer's kept pixels shifted by (dx, dy) inside host rectangle box (a view move, outside a put): the
 * marks pmod_map_anim_mark kept move with them; box pixels no mark moves onto are forgotten, others untouched */
void pmod_map_anim_shift(const PresentRect *box, int32_t dx, int32_t dy, int32_t cw, int32_t ch);
int pmod_map_anim_put(uint32_t *view, int32_t cw, int32_t ch, const PresentRect *rects, int n, PresentRect *out);
/* MODERN-44 (the audit's F3): the zoom layer's kept pixels, view pixel (hx, hy) at mm[(hy - oy) * w + hx - ox] (mm NULL:
 * none), given before pmod_map_anim_put / pmod_map_anim_restore (the layer: before its animation branch, after its
 * puts).  pmod_map_anim_put (a step) then also writes each sample into mm and notes the pixel as holding the step's
 * sample; a put afresh (pmod_map_anim_row, pmod_map_anim_mark) or another mm, size or place forgets that.
 * pmod_map_anim_restore, after kept pixels were copied back into the view (put_modern_kept), samples the marked pixels
 * inside the n rectangles that do not hold the last step's sample, at that step's time and from its composites, into
 * view and mm (all 0); all 1 samples every marked pixel inside them into view alone (the verify mode's reference into
 * a copy, mm_verify) and notes nothing.  Neither steps the animation: its next step stays as scheduled (without a step
 * so far, a restore is one: pmod_map_anim_put).  1 with *out the pixels written.  The verify mode compares a restore
 * with every marked pixel sampled afresh at the step's time: an X line with stale 10 */
void pmod_map_anim_keep(uint32_t *mm, int32_t w, int32_t h, int32_t ox, int32_t oy);
int pmod_map_anim_restore(uint32_t *view, int32_t cw, int32_t ch, const PresentRect *rects, int n, int all,
                          PresentRect *out);
/* MODERN-44 (windowless's F4): as wl.h pmod_pal_tiles, only the tiles whose client pixels may read the palette or are
 * not kept (TF_SPEC), without those that show a classic colour (TF_PC: a fallback, unverified or MEMO_UD pixel, which
 * shows the classic colour the view holds at its own place, as present_scale wrote it: a changed frame pixel beside it
 * reaches it only through the scale's taps) */
int pmod_pal_tiles_spec(const PresentFrame *f, const PresentRect *c, PresentRect *out);
/* compositor counters for the harness: host pixels drawn from the pack and fallen back, per call */
typedef struct PmodCompStats {
    uint64_t drawn, fallback, unverified;
    uint64_t reused;            /* MODERN-15: of those, the pixels the compose's memo gave as the last compose made them */
    uint64_t pal_passes;        /* MODERN-18: pmod_pal_jobs's palette passes (not -1) and their jobs */
    uint64_t pal_jobs;
    uint64_t pal_tiles;         /* MODERN-22: the screen tiles (16 x 8) those passes looked at, pixel by pixel */
    uint64_t par_composes;      /* MODERN-24: the composes whose rows ran in bands (pmod_comp.c), and their bands */
    uint64_t par_bands;
} PmodCompStats;
const PmodCompStats *pmod_comp_stats(void);
void pmod_comp_stats_reset(void);

/* ---- MODERN-03c: cursors and the zoom layer's sprites (pmod_ui.c, pmod_comp.c) ------------------------------------- */
/* present_cursor (inside the guard): the game's cursor, a predefined IDC number or a module cursor's id */
void pmod_cursor_note(int predefined, uint16_t id);
typedef struct PmodCursorArt {
    const uint32_t *argb;       /* valid until the next image is decoded */
    int32_t w, h, hot_x, hot_y;
    double scale;               /* image pixels per logical pixel */
} PmodCursorArt;
/* the pack's art for the game's cursor now (its frame at the animation's clock): 1, or 0 (the game's own) */
int pmod_cursor_art(PmodCursorArt *out);
/* MODERN-14: the pack's art for any cursor (pmod_cursor_note's arguments), the current cursor untouched: 1, or 0 */
int pmod_cursor_art_of(int predefined, uint16_t id, PmodCursorArt *out);
/* 1 when the cursor shown from the pack reached its next frame (present_tick_at issues it again) */
int pmod_cursor_due(uint64_t now_us);
PmodCursorHook pmod_cursor_hook(void);
/* The zoom layer's sprites (pmap_win.c, design 5 "Zoom levels other than 0"): a world pixel (wx, wy) the layer drew
 * from a shape whose block carried the PIC word `word`, now showing world index `index`: 1 with *rgb the pack's art
 * over `under` (verified as on the screen: pmod_verify), else 0.  `at` reads another world pixel's word and index
 * (1, or 0 outside the world): a tint mask takes the civ colour of the whole sprite (design correction 10.17). */
typedef int (*PmodWorldAt)(int64_t wx, int64_t wy, uint32_t *word, uint8_t *index);
int pmod_map_sprite(uint32_t word, uint8_t index, int64_t wx, int64_t wy, PmodWorldAt at, uint32_t u, uint32_t v,
                    double fp, uint32_t under, uint32_t *rgb);
/* MODERN-06 (design correction 10.19): covering in the zoom layer.  pmod_map_cover_begin starts a put of the layer
 * (the instances found per square are kept until the next); pmod_map_cover gives world pixel (wx, wy)'s colour with
 * every drawn instance whose rectangle or margin holds it (found among the PIC claims `at` reads in its square and,
 * with margins, the neighbours) drawn in `layer` order over `under`: 1 with *rgb, 0 when none holds it.
 * pmod_map_under is what lies under a PIC or TILE claim `word` there: for a PIC claim enclosed by fills on all four
 * sides (a city's box) the nearest fill's palette colour, else the square's Modern terrain (bare key); 0 for a word
 * of another kind (a glyph, a fill: the layer keeps its classic pixel, as at zoom 0).  `below_at` (NULL: none) reads
 * a world pixel's below word where the layer knows it (1, or 0 elsewhere): a PIC claim drawn over a fill lies on its
 * palette colour, one drawn over another claim or a label on what the below words enclose it in, as on the screen
 * (design correction 10.24: the blinking unit on a city). */
void pmod_map_cover_begin(void);
/* MODERN-42: after pmod_map_cover_begin and pmod_map_fog_begin, before a put of the n host rectangles r of the
 * client cw x ch (the cw, ch the put passes to pmod_map_anim_row and pmod_map_anim_mark): makes every lazy state
 * pmod_map_city/world/cover/under/sprite/unexplored/fog/anim_row/anim_mark read for those pixels ready, so that they
 * may be called from the pool's threads (host_par_run) at the same time until pmod_map_put_par_end: 1, or 0 when they
 * may not (the put stays on the caller's thread; no pmod_map_put_par_end then).  While the rows run: each thread's
 * pmod_map_anim_mark takes the last pmod_map_world of the same thread (per thread); anim_row and anim_mark write only
 * the marks of the host row given, so threads must put disjoint rows; nothing else of pmod (the compose, a present,
 * pmod_map_cover_begin, pmod_map_fog_begin, pmod_map_anim_put/shift) may run until pmod_map_put_par_end, which the
 * caller's thread calls after host_par_run returned. */
int pmod_map_put_par_begin(const PresentRect *r, int n, int32_t cw, int32_t ch);
void pmod_map_put_par_end(void);
int pmod_map_cover(int64_t wx, int64_t wy, uint32_t u, uint32_t v, double fp, PmodWorldAt at, uint32_t under,
                   uint32_t *rgb);
int pmod_map_under(uint32_t word, int64_t wx, int64_t wy, uint32_t u, uint32_t v, double fp, PmodWorldAt at,
                   PmodWorldAt below_at, uint32_t *rgb);
/* MODERN-17 (the user's direction: no tribe-colour box in front of a city, the city's name in its tribe's colour):
 * a zoom-layer pixel of a city's square or of a city's name, before the layer's other rules (pmap_layer.c
 * put_modern): in the square the city's art over the square's Modern terrain, without the box's fill, frame and bevel,
 * the size number in the tribe's colour with a dark outline; a name's text pixel in its city's tribe colour (its
 * shadow kept).  1 with *rgb, else 0 (a sprite's claim outside the number: pmod_map_under, now the terrain in a city's
 * square). */
int pmod_map_city(uint32_t word, uint8_t index, int64_t wx, int64_t wy, uint32_t u, uint32_t v, double fp, PmodWorldAt at,
                  uint32_t *rgb);
/* MODERN-60: after the layer's other rules (pmap_layer.c put_modern), host pixel (hx, hy) of world pixel (wx, wy):
 * every city's name near it in the pack's face (the glyphs at the pixel's footprint fp), over what lies under the
 * classic name where that inked.  With *rgb (the pixel keeps no animated terrain): 1 drawn over the given *rgb, 2 over
 * what lies under the name (no classic pixel), 3 over the fog (tiled in host space); else 0 and *rgb untouched */
int pmod_map_label(int64_t wx, int64_t wy, uint32_t u, uint32_t v, double fp, int32_t hx, int32_t hy, PmodWorldAt at,
                   uint32_t *rgb);
/* MODERN-18 (MODERN-19's D8, docs/modern-performance.md): the zoom layer's unexplored area as at zoom 0.  At zoom 0 the
 * pack's rule for MATERIAL 0 in the map window (class CIV; the smoky fog) textures the core's black; the layer draws
 * that black itself.  pmod_map_unexplored: 1 when a layer pixel of classic index `index` whose word is `word` is that
 * black (the black index with no word, or a MATERIAL 0 word).  pmod_map_fog_begin (at each put, the layer's layout
 * L): finds that rule (none: a MATERIAL 0 material wins, as at zoom 0, or no rule); pmod_map_fog: host pixel (hx, hy)'s
 * fog, the texture tiled in host space exactly as pmod_compose's rule draws it at zoom 0 (seamless across squares,
 * panning and zoom levels): 1 with *rgb, 0 without a rule. */
int pmod_map_unexplored(uint32_t word, uint8_t index);
void pmod_map_fog_begin(const struct PresentLayout *L);
int pmod_map_fog(int32_t hx, int32_t hy, uint32_t *rgb);
/* MODERN-18 (MODERN-19's D4): the ring under the human's active unit, the pack's startup role "style/ring" (thin,
 * white), while the core waits for that unit's orders (BlinkActiveUnitUntilInput, pmap's probe; the unit's square
 * read only) and only while the core shows the unit there: it follows the core's own blink.  The unit's instance is
 * found among the square's PIC claims (an asset whose file names a unit, `__unit__`); the ring lies on the square's
 * ground, centred under the figure, and the figure's own art stays over it (the ring is weighted by one less the
 * figure's coverage).  Taken at each core present (pmod_on_core_present, inside the guard): a change composes the old
 * and the new ring's squares again (zoom 0: with the due rectangles; the zoom layer: its world damage).
 * pmod_ring_compose: paints it into view where it
 * meets *out, at zoom 0 in the frame's layout L, at the layer's levels in the layer's geometry (inside its visible
 * parts); grows *out.  present.c calls it after every compose, the layer's put and the animated terrain's step; a
 * pixel that still shows what the ring drew there is left (an alpha ring drawn twice would brighten). */
void pmod_ring_compose(uint32_t *view, int32_t cw, int32_t ch, const struct PresentLayout *L, PresentRect *out);
/* tests only: the ring's square at screen (qx, qy) while on (pmap's probe state replaced; -1 back to it), then taken
 * from the mirror as at a core present; pmod_ring_shown: 1 while it is drawn, with its unit's asset index */
void pmod_test_ring(int on, int32_t qx, int32_t qy);
int pmod_ring_shown(int32_t *ai);
/* the tribe colour a city's name and size number show: the civ's light colour, lifted toward white to a luma of 112
 * when darker (pure) */
uint32_t pmod_city_ink(uint32_t civ_rgb);
/* DISPLAY-69 (C): a colour substitution (from, to) the map layer draws itself, recorded as the core's probe records it */
void pmod_subst_note(uint8_t from, uint8_t to);
/* DISPLAY-69 (I), tests only: the loaded pack's ink rule for text colour text over bg on a kind's surface */
uint32_t pmod_test_text_on(uint32_t text, uint32_t bg, uint32_t kind);
/* tests only: square (col, row) holds owner's city with the size number's box and the label (owner -1: none; col -1:
 * every square cleared) */
void pmod_test_city(int col, int row, int owner, int dl, int dt, int dr, int db, int lw, int lt, int lh);
/* the screen mirror's top word at (x, y) (NONE outside or while Modern is off) */
uint32_t pmod_mirror_word_at(int32_t x, int32_t y);
/* MODERN-06: the screen mirror's below word at (x, y) (NONE outside or while Modern is off) */
uint32_t pmod_mirror_below_at(int32_t x, int32_t y);
/* tests only: a face's glyph cells as pmod_ui_on_present reads them, a window (cls NULL: none; MODERN-22: the windows
 * set stay over the presents until cleared) */
/* MODERN-57: a face's FONT resource id as the glyph cells recorded it, -1 when the face is unknown */
int pmod_ui_face_res(uint32_t face);
void pmod_test_face(uint32_t face, int32_t height, int32_t ascent, uint16_t res_id, const uint8_t cw[256]);
void pmod_test_window(int32_t l, int32_t t, int32_t r, int32_t b, const char *cls);

/* ---- MODERN-03a: the pack (pmod_pack.c) -------------------------------------------------------------------------- */
/* the files manifest.json references (every `file`, `files`, `tint`, `atlas`, `cells`, `font_file`, `sheet`), each
 * once, in the manifest's order, through fn; the count, or -1 when the manifest is not valid JSON (gmodlist's
 * identity over the referenced files) */
int pmod_manifest_files(const uint8_t *json, size_t n, void (*fn)(void *ctx, const char *name), void *ctx);
/* the pack's log (entries skipped and why), one line per note, NUL-separated; the count of notes */
uint32_t pmod_pack_notes(const char **text);

#endif /* CIV_PRESENT_PMOD_H */
