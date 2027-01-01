/*
 * pmod_comp.c - MODERN-03a/b: the compositor (docs/modern-provenance-design.md 5, 6): pack art drawn in host space
 * over the scaled classic frame, from the screen's provenance planes, verified per logical pixel; the animation on
 * the presentation's clock; civ tinting; the terrain sheet and its animated cells; the map layer's squares at zoom
 * levels other than 0.  Portable C.
 *
 * Per host pixel of the damaged rectangle (pmod_compose, called by present.c layer() after present_scale and before
 * the map layer's overlay, into target(), so CRT filters it):
 *  1. host -> logical frame pixel (fx, fy) with the fraction (u, v) in 1/65536, from the PresentLayout (integer, fit,
 *     1:1 and the 4:3 aspect alike); on the windowless canvas the frame pixel is a canvas pixel and pwl_point gives
 *     its screen pixel (floats and skinned pixels fail step 2);
 *  2. the frame's RGB must equal the palette RGB of the screen pixel's index byte (the mirror, taken with the frame at
 *     the core present): otherwise the frame is not the screen there and the classic pixel stays;
 *  3. the top word is verified against the index byte (pmod_verify, design 4); a failure keeps the classic pixel;
 *  4. by kind: PIC samples the asset whose rectangle holds (x, y) of the picture, TILE the terrain composite of the
 *     square's bare appearance key (the square's roads, irrigation, mines and huts claim their own pictures,
 *     correction 10.12) with the drawn rectangles and margins that cover it on top (correction 10.13), MATERIAL the
 *     palette index's texture tiled in host space; MODERN-03c (pmod_ui.c): GLYPH the face's atlas cell or host-
 *     rasterised font over the art of a neighbouring background pixel, its ink also drawn over the pixels around
 *     the glyph inside its cell (the original's background there: MATERIAL or anything else); CHROME the element's
 *     nine-slice image (civ.exe's icon over ICON); a pixel no kind draws, NONE included, the first matching rule.
 * The source step of a DDA-scaled draw is taken from the neighbouring words (a 1/2 draw advances x by 2), so the
 * sub-pixel lands where the core's sample came from.  Alpha blends over the `below` word's art when it has one, else
 * over the classic pixel.  A pixel shown through a ReplaceTileColor substitution (a civ colour) is tinted by its own
 * palette RGB: the asset's luminance times that colour, weighted by the entry's tint mask (wholly without a mask).
 *
 * P0: reads the mirror (copied at the core present and the tick, inside the observer's guard), the frame and the
 * pack; writes the view.  Nothing is allocated while Modern is off.
 */
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "host.h"
#include "modern/pmsk.h"                      /* MODERN-19: pmsk_on_present */
#include "pmap_int.h"
#include "pmod.h"
#include "pmod_int.h"
#include "present.h"
#include "profile.h"
#include "prov.h"
#include "pspeed.h"                             /* MODERN-23: the speed log */
#include "ptrace.h"                     /* MODERN-27: the local forgets in the present trace */
#include "scale.h"
#include "map/pmap_rules.h"
#include "seakey.h"                             /* F360: the Ocean-road key */
#include "w16_obs.h"
#include "wl.h"

/* ---- the mirror of the screen (index bytes, planes, palette) -------------------------------------------------- */
static struct {
    uint8_t *idx;
    uint32_t *top, *below;
    int32_t w, h;
    uint8_t rgb[768];
    int valid;
} M;
static int g_redraw;
static uint32_t g_mgen;             /* MODERN-03c: the mirror's generation (pmod_ui.c's chrome extents); MODERN-15: it
                                       changes when a copy changed the mirror */
static PM_TLS int g_no_anim;        /* the zoom layer's sprites: no host pixel to note (MODERN-42: per thread) */
static uint64_t g_now_ms;
static PmodCompStats g_stats;
static PresentRect g_anim;          /* host pixels showing an animated asset since the last due */
static uint64_t g_anim_next;        /* the earliest frame boundary among them (ms) */
static int g_anim_any;
/* MODERN-06: the same pixels as a few separate rectangles (pmod_take_due_n): two animated cities far apart are
 * composed again as two small rectangles, not as the box around both.  MODERN-28 (item 7): by client tiles of DT x DT
 * pixels, each with the box of its noted pixels (dt_add); pmod_take_due_n makes the rectangles from them (dt_rects).
 * The 32 rectangles that grew around the pixels (a pixel within 4 of one joined it) held about forty times the
 * animated pixels at idle on a map (a coast's edge across the view: 97.5 % of an asset step's composed pixels were
 * the memo's, 13 % of the core's thread at 2543 x 1492) */
#define DT_SH 4
#define DT (1 << DT_SH)
static PresentRect *g_dt;           /* per tile the box of its noted pixels (client pixels; r <= l: none) */
static int32_t g_dt_w, g_dt_h;
static int32_t g_dtn;               /* the tiles noted */
static int g_dt_off;              /* the verify mode's plain compose notes nothing (its state is put back after it) */
static PresentRect g_dtr[PMOD_DUE_MAX];   /* dt_rects' */
static uint64_t g_due_t0;           /* host time (us) the last pmod_take_due_n began (pmod_due_paced) */
/* MODERN-24 (docs/modern-performance.md 12): a compose's band of client rows (compose_body): its counts, its drawn
 * rectangle, the anim_note calls of its pixels in their order (replayed into g_anim after the bands, in band order:
 * the calls of one thread in row order) and its animated terrain (tanim_note) */
typedef struct AnLog {
    int32_t hx, hy;
    uint64_t next;
} AnLog;
typedef struct CBand {
    int32_t t, b;                   /* client rows t .. b - 1 */
    PresentRect grow;
    uint64_t reused, drawn, fallback, unverified;
    AnLog *log;
    size_t nlog, caplog;
    PresentRect tanim;
    uint64_t tanim_next;
    int tanim_any;
    uint64_t t0, t1;                /* MODERN-27: its begin and end (host time, us: pmod_compose_cut) */
    uint32_t *acc;                  /* MODERN-27: its scale's sums (the sharp filter; kept) */
    size_t nacc;
    uint32_t *sacc;                 /* MODERN-27: the sums its scale uses (acc; NULL: the scaler's) */
    uint8_t *tf;                    /* MODERN-27: its tiles' flags, g_tf's tile rows tr0 .. (compose_tail) */
    size_t ntf, ntfu;               /* (allocated, used) */
    int32_t tr0;
} CBand;
static PM_TLS CBand *g_band;        /* the band this thread composes (NULL: not in bands, the globals directly) */
int pmod_par;                       /* MODERN-24 (pmod_int.h): the bands run on several threads */
static uint64_t g_map_anim_next = UINT64_MAX;  /* MODERN-06: the zoom layer's next terrain boundary (ms) */
/* MODERN-06: animated terrain is redrawn by itself (pmod_anim_terrain, pmod_map_anim_put): each client pixel that
 * shows nothing but animated terrain keeps what it was sampled from, so a frame step samples again without the
 * compose's claims, verification and covers (a full compose of the view costs about 125 ns a pixel; the step about
 * a fifth of that).  A pixel that mixes animated terrain with anything else is composed again (anim_note). */
typedef struct APx {
    uint16_t e;                     /* 0 none; the screen: entry + 1 (g_ae); the zoom layer: square + 1 */
    uint16_t x, y;                  /* the square pixel (0..32) in 1/2048 */
    uint16_t cov;                   /* MODERN-18 (play), the screen: 0, else the cover's blend + 1 (g_apc) */
} APx;
typedef struct AEnt {
    uint32_t key;
    int16_t ter;
    uint8_t used;
    int8_t level;                   /* the sheet level its footprint draws from */
    float fx, fy;
} AEnt;
#define AE_N 4096
static APx *g_ap;                   /* the screen's client pixels */
/* MODERN-18 (play): per screen client pixel whose APx has cov: the art of the one still instance over its animated
 * terrain (cover_at drew only it: a city's or a unit's margin, a ship over the water), drawn over each step's sample
 * as the compose drew it (over, the same function and the same terrain colour: the same pixel) */
static uint32_t *g_apc;
/* MODERN-18 (play): per screen client pixel with an APx entry: the colour last drawn there (the compose or the step);
 * an asset step's compose (g_due_step: the rectangles around animated assets, pmod_take_due_n) draws it again from
 * here instead of composing it in full: water around a city or a unit is many times their own pixels */
static uint32_t *g_apv;
static int g_due_step;
static int g_due_from;              /* the first of pmod_take_due_n's rectangles that is an asset step's */
static int32_t g_ap_w, g_ap_h;
static AEnt *g_ae;                  /* AE_N, open addressing on (key, ter, footprint) */
static int g_nae;
static PresentRect g_tanim;         /* client pixels of g_ap with animated terrain since the last step */
static uint64_t g_tanim_next;
static int g_tanim_any;
static APx *g_lp;                   /* the zoom layer's client pixels */
static int32_t g_lp_w, g_lp_h;
static uint32_t g_lp_gen;           /* MODERN-44: counts g_lp's makings (g_lk: a step of an older plane) */
static int g_ap_frame;              /* 1 while the last compose drew the screen's frame (the plane is current) */
#if CIV_OBSERVER
static double g_lp_fp;
static PM_TLS struct {              /* the animated terrain pmod_map_world drew last (pmod_map_anim_mark; MODERN-42: per
                                       thread, the put's rows may run on several) */
    int valid;
    int i;
    double x, y, fp;
} g_lw;
static int g_map_par;               /* MODERN-42: a put's rows run on several threads (pmod_map_put_par_begin) */
#endif
static PM_TLS struct {              /* the terrain art_of drew last (compose reads it after each claim; MODERN-24: per
                                       thread, as every scratch of the pixel being composed) */
    int valid;
    uint32_t key;
    int ter;
    double x, y, fx, fy;
    uint64_t next;
} g_pa;
static uint64_t *g_first;           /* per asset: the first time it showed (ms + 1), for `once` */
static int32_t g_nfirst;
/* MODERN-15: the compose's memo.  A palette fade steps the palette and the core presents the whole screen each step,
 * and the classic frame changes everywhere, while the Modern pixels mostly stay what they were (the art does not fade):
 * every step composed the whole view again, about 350 ms at 1920 x 1440, and the intro, the menus and the fades crawled.
 * Each client pixel now keeps what its last compose gave it (the colour written, or that it kept the classic pixel)
 * with the compose's tick, valid while nothing it was made from may have changed:
 *  - the mirror's index bytes and planes (a copy that changed them), the probes' tables (pmod_probe_gen), what
 *    pmod_ui_on_present read (pmod_ui_gen), the pack, the layout and the client: any of these forgets every pixel
 *    (g_inv), as the covers and the chrome extents are read from anywhere on the screen; but a change of picture,
 *    tile and unclaimed pixels alone (a unit's blink or move) forgets only the pixels near it and near the instances
 *    it changed (g_lpend, below);
 *  - a palette entry forgets the pixels whose colour came from it (pal_note: a tint by the pixel's own colour, a
 *    glyph's text colour, the classic colour of a neighbour; g_pix), and any palette change the pixels that read
 *    entries the memo does not name (two or more, an instance's civ colour, the brightest of several: g_pinv); the
 *    map's palette cycling turns 8 entries a few times a second, the rest of the screen stays.  MODERN-18 (play):
 *    of two or more entries named, the groups of 8 they lie in are kept (g_mg, bit ix >> 3), and only a change in
 *    one of those groups forgets the pixel (g_pgt); a text's ink, its background and its neighbours' entries are not
 *    the cycling ones;
 *  - a pixel whose colour depends on the classic pixel under it (translucent art over it, ink over it: ud) is kept
 *    when that was its own palette colour, and given again only when the client pixel is that colour again (the
 *    frame's pixel, scaled, before the compose: MEMO_UD);
 *  - a pixel that read the time (an entry of frames, animated terrain: g_px_time, pmod_time_used) is never kept.
 * Whether the frame is the screen there (step 2) is checked afresh each time.  On the windowless canvas only across
 * the palette's steps (MODERN-41, wl_memo_moved).  8 bytes per client pixel, freed when Modern is off. */
static uint32_t *g_mo;              /* per client pixel: the colour written */
static uint32_t *g_mm;              /* per client pixel: tick << MEMO_TICK_SHIFT | the palette entry << 5 | MEMO_UD |
                                       MEMO_PANY | MEMO_PAL | the outcome (0 none, 1 fallback, 2 unverified, 3 drawn) */
#define MEMO_PAL 4u                 /* it read the palette: the entry named, or ... */
#define MEMO_PANY 8u                /* ... entries not named */
#define MEMO_UD 16u                 /* over the client pixel's classic colour */
#define MEMO_SCHED 32u              /* MODERN-18, outcome 0 only: composed again at its animation's step (anim_note)
                                       and no classic colour under it */
#define MEMO_APAL 64u               /* MODERN-18, outcome 0 only: it read the palette, the groups g_mg at the tick */
#define MEMO_APX 128u               /* MODERN-27, outcome 0 only: animated terrain alone, its APx entry made at the tick
                                       (free of the palette and its classic colour): its step's colour g_apv */
#define MEMO_TICK_SHIFT 13
static int32_t g_mw, g_mh;
static int32_t g_mkey[8];           /* the layout the memo was made for */
static uint32_t g_tick, g_inv, g_pinv;
static uint32_t g_pix[256];         /* per palette entry: the tick of its last change */
static uint32_t *g_mg;              /* MODERN-18: per client pixel with MEMO_PANY: the groups of 8 entries it read */
static uint32_t g_pgt[32];          /* per group of 8 entries: the tick of its last change */
static uint8_t g_pchg[256];         /* the entries changed since the last compose */
static int g_mdirty = 1;            /* something every pixel may depend on changed since the last compose */
static const char *g_mwhy = "start";   /* MODERN-27: its first cause since (the speed log's F lines) */
#define MDIRTY(why) (g_mdirty = 1, g_mwhy = g_mwhy != NULL ? g_mwhy : (why))
static int g_nocache;               /* pmod_test_caches(0): the memo, the planes and the other caches unused */
static uint32_t g_map_epoch;        /* MODERN-41: pmod_map_epoch */
/* MODERN-15: a mirror change of PIC, TILE and NONE words only (old and new, both planes), or of the index alone under
 * any but CURSOR and EXT words (a blinking text's colour), is local (local_row): a pixel reads the mirror at most
 * LOCAL_RAD screen pixels from itself (plain_near 64, then the art there: terrain_near 48 and the
 * draw's steps) and the instances over it, or as near; the chrome extents and the text runs end at the same pixels
 * before and after it.  g_lr: its screen pixels, grown by the footprints of the instances it made, took or altered
 * (local_diff); the memo forgets the client pixels over these and LOCAL_RAD around (local_forget).  Any other change,
 * or one that makes the instances or covers appear or go altogether, forgets every pixel (g_mdirty). */
#define LOCAL_RAD 128
/* MODERN-22: of those reads only the near searches (terrain_near, backdrop, plain_near: a stack's under, a cover's
 * backdrop) reach further than NEAR_RAD screen pixels; the others read the pixel's own words, the draw's steps one pixel
 * away, the glyphs and the size digits within three (GLYPH_RAD's bound in a window without terrain), the instances
 * (local_diff) and the city squares.  A pixel whose compose ran a near search is marked far (g_mf).  A local change
 * forgets the pixels NEAR_RAD around it and the far ones its whole radius around (local_forget1, pmod_pal_jobs): a
 * unit's blink forgot about 270 x 270 screen pixels each time (about 650 000 client pixels at 1920 x 1440, twice a
 * second), now its square, a few pixels around it and the few far pixels. */
#define NEAR_RAD 8
static uint8_t *g_mf;               /* MODERN-22: per client pixel: its last compose ran a near search (MODERN-27: its
                                       reach, 1 to 255, 0 none) */
static PM_TLS int g_px_far;         /* MODERN-22: the pixel being composed ran one */
static uint8_t *g_mp;               /* MODERN-27: per client pixel: its last compose read the client position (a
                                       material's texture, a rule's or the chrome's art: scroll_shift forgets it) */
static PM_TLS int g_px_pos;         /* MODERN-27: the pixel being composed read it */
/* MODERN-27: the map's view (pmap_g.view) is taken at the core's map draw (take_view), before the core presents
 * that draw: a compose between the two reads the cities and their names (screen_world) at the new view over the
 * mirror's old map.  The next core present changed those pixels' words (forgotten as usual) unless the scroll shift
 * moved them as kept: it forgets the pixels composed since then (their tick, memo_put keeps it for every pixel) */
static uint32_t g_vahead;           /* the first tick composed while the view was not the mirror's (0 none) */
#if CIV_OBSERVER
static int32_t g_mvx, g_mvy;        /* the view at the last core present */
static int g_mv_ok;
#endif
static PM_TLS int g_px_apx;         /* MODERN-27: the pixel being composed made an APx entry (ap_note) */
static int g_apfast;                /* MODERN-27: the composes take MEMO_APX pixels from g_apv (the host's clock) */
/* MODERN-27: MEMO_APX (0: off; on since the verify mode found the views equal to the plain compose's) */
#define PMOD_APX_FAST 1
static int g_apx_fast = PMOD_APX_FAST;
/* MODERN-27: how far its near searches read the mirror: screen pixels (the larger of the two distances) from its own
 * screen pixel (g_px_ox, g_px_oy); a local change forgets a far pixel only within its reach (and a pixel more) */
static PM_TLS int32_t g_px_reach;
static PM_TLS int32_t g_px_ox, g_px_oy;
/* MODERN-27: a far pixel's reach kept (0: every far pixel any reach, 255, as MODERN-26's far flag; on since the
 * verify mode found the views equal to the plain compose's) */
#define PMOD_FAR_REACH 1
static int g_far_reach = PMOD_FAR_REACH;

/* a search from screen pixel (x, y) that reads d pixels from it */
static void reach_at(int32_t x, int32_t y, int32_t d)
{
    int32_t ax = x > g_px_ox ? x - g_px_ox : g_px_ox - x;
    int32_t ay = y > g_px_oy ? y - g_px_oy : g_px_oy - y;
    int32_t r = (ax > ay ? ax : ay) + d;
    if (r > g_px_reach) {
        g_px_reach = r;
    }
}

/* MODERN-27: the screen pixel of client pixel hx, hy (pmod_pal_jobs's g_colx; the compose's outside the world layer) */
static int32_t reach_fx(const struct PresentLayout *L, int32_t hx)
{
    return (int32_t)(((2 * (int64_t)(hx - L->ox) + 1) * L->w * 32768) / (65536 * (int64_t)L->sw));
}

static int32_t reach_fy(const struct PresentLayout *L, int32_t hy)
{
    return (int32_t)(((2 * (int64_t)(hy - L->oy) + 1) * L->h * 32768) / (65536 * (int64_t)L->sh));
}

/* a far pixel of reach mf at screen pixel (fx, fy) may read screen rectangle r: within its reach and a pixel more */
static int reach_meets(int32_t fx, int32_t fy, uint32_t mf, const PresentRect *r)
{
    int32_t dx = fx < r->l ? r->l - fx : fx >= r->r ? fx - (r->r - 1) : 0;
    int32_t dy = fy < r->t ? r->t - fy : fy >= r->b ? fy - (r->b - 1) : 0;
    return (dx > dy ? dx : dy) <= (int32_t)mf + 1;
}
/* MODERN-22: per screen tile of PT_W x PT_H pixels (the pass's jobs, pmod_pal_jobs), what its client pixels may hold:
 * TF_SPEC a pixel the palette, the time or a forget can make a job (not kept, or drawn reading the palette), TF_PC one
 * only a changed entry within a screen pixel of it can (fallback, unverified, drawn over its classic colour),
 * TF_STALE one older than the whole forget (g_inv), TF_FAR a far one (g_mf), TF_ANIM one not kept that its own step
 * composes or samples again (an APx entry or MEMO_SCHED, no palette group: a job only when not anim_clean).  Set
 * whenever such a pixel may appear (memo_put, local_forget1, memo_begin; TF_SPEC where an APx entry goes, ap_clear and
 * pmod_compose), cleared by the pass that looked at every pixel of the tile and found none: a pass looks only at the
 * tiles that may hold a job. */
#define PT_W 16
#define PT_H 8
#define TF_SPEC 1u
#define TF_STALE 2u
#define TF_FAR 4u
#define TF_PC 8u
#define TF_ANIM 16u
static uint8_t *g_tf;
static int32_t g_tf_w, g_tf_h;      /* its tiles across and down */
static PM_TLS size_t g_mtile;       /* the tile of the pixel being composed */
static void tf_all(uint8_t bits);
static void tf_rect(const PresentRect *r0, uint8_t bits, uint8_t need);
static int g_lpend;                 /* a local change not yet applied to the memo */
/* MODERN-18 (play): the local changes as a few rectangles, each with the radius the memo forgets around it (a unit's
 * blink on the map and the status line's text are two small rectangles, not the one box over both) */
#define LR_MAX 256                  /* MODERN-27: 16 before (merged less: lr_add); MODERN-37: 64 before (a 1:1 scroll's
                                       changed names) */
typedef struct LrRect {
    PresentRect r;
    int32_t rad;
} LrRect;
typedef struct LrList {
    int n;
    LrRect e[LR_MAX];
} LrList;
static LrList g_lr;

/* r with radius rad into the list: into a rectangle of the same radius it touches (within the radius), else its own;
 * the list full, into the last (the larger radius).  MODERN-27: only when their box adds little to what they cover
 * (a quarter of the larger) or one holds the other: a menu's highlight in the menu bar and its popup below it were
 * one box over the map beside the popup (a sixth of the view composed again at each menu) */
static int64_t lr_area(const PresentRect *r)
{
    return r->r > r->l && r->b > r->t ? (int64_t)(r->r - r->l) * (int64_t)(r->b - r->t) : 0;
}

static void lr_add(LrList *l, const PresentRect *r, int32_t rad)
{
    int i;
    if (r->r <= r->l || r->b <= r->t) {
        return;
    }
    for (i = 0; i < l->n; i++) {
        LrRect *e = &l->e[i];
        if (e->rad == rad && r->l <= e->r.r + rad && e->r.l <= r->r + rad && r->t <= e->r.b + rad &&
            e->r.t <= r->b + rad) {
            PresentRect u = e->r;
            PresentRect x;
            int64_t a = lr_area(&e->r);
            int64_t b = lr_area(r);
            present_rect_union(&u, r);
            x.l = e->r.l > r->l ? e->r.l : r->l;
            x.t = e->r.t > r->t ? e->r.t : r->t;
            x.r = e->r.r < r->r ? e->r.r : r->r;
            x.b = e->r.b < r->b ? e->r.b : r->b;
            if (lr_area(&u) - a - b + lr_area(&x) > (a > b ? a : b) / 4 && l->n < LR_MAX) {
                continue;                       /* their box much larger than both: kept apart */
            }
            e->r = u;
            return;
        }
    }
    if (l->n < LR_MAX) {
        l->e[l->n].r = *r;
        l->e[l->n].rad = rad;
        l->n++;
        return;
    }
    {
        /* MODERN-37: the list full: into the rectangle whose box it grows least (the first of equals), with the larger
         * radius, not always into the last: after a 1:1 scroll of the whole client the changed city names across the
         * kept view (the core's labels drawn again; 64 runs and more) became one box over most of it, so most of the
         * kept pixels were composed again.  Every rectangle stays inside one with at least its radius: what
         * local_forget1 forgets for it is forgotten as before */
        int best = 0;
        int64_t grow = -1;
        for (i = 0; i < l->n; i++) {
            PresentRect u = l->e[i].r;
            int64_t g;
            present_rect_union(&u, r);
            g = lr_area(&u) - lr_area(&l->e[i].r);
            if (grow < 0 || g < grow) {
                grow = g;
                best = i;
            }
        }
        present_rect_union(&l->e[best].r, r);
        if (rad > l->e[best].rad) {
            l->e[best].rad = rad;
        }
    }
}

static void lr_merge(LrList *d, const LrList *s)
{
    int i;
    for (i = 0; i < s->n; i++) {
        lr_add(d, &s->e[i].r, s->e[i].rad);
    }
}
static int g_pdirty;                /* the palette changed */
static uint32_t g_m_probe, g_m_ui;
static PM_TLS int g_px_pal, g_px_time;  /* the pixel being composed read the palette (1 the entry g_px_ix, 2 others),
                                           the time */
static PM_TLS int32_t g_px_ix;
static PM_TLS uint32_t g_px_gm;     /* MODERN-18: the groups of 8 entries it read (all for one not named) */
static PM_TLS int g_px_sched;       /* MODERN-18: and it is composed again at its animation's step (anim_note) */
#define MEMO_TICK_MAX (1u << (32 - MEMO_TICK_SHIFT))
static int32_t *g_colx;             /* per client column: the frame column and its fraction (pmod_compose) */
static uint32_t *g_colu;
static uint8_t *g_colui;            /* and the fraction's place in the sample planes' period (pl_begin) */
static int32_t g_ncol;

const PmodCompStats *pmod_comp_stats(void)
{
    return &g_stats;
}

void pmod_comp_stats_reset(void)
{
    memset(&g_stats, 0, sizeof g_stats);
}

static void mirror_free(void)
{
    host_free(M.idx);
    host_free(M.top);
    host_free(M.below);
    memset(&M, 0, sizeof M);
}

/* ---- the terrain composites ------------------------------------------------------------------------------------ */
typedef PmapTileCell Layer;          /* a sheet cell and where it goes (map/pmap_rules.h) */

/* a bare key's sheet cells (pmap_rule_tile_cells) */
#define SPECIAL_SOLO 64     /* MODERN-50: a terrain of SPECIAL_SOLO + ter: the special's layer alone (special_art) */
static int tile_layers(uint32_t key, int ter, Layer *L)
{
    int n;
    int i;
    int m = 0;
    if (ter < SPECIAL_SOLO) {
        return pmap_rule_tile_cells(key, ter, L);
    }
    ter -= SPECIAL_SOLO;
    n = pmap_rule_tile_cells(key, ter, L);
    for (i = 0; i < n; i++) {
        if (L[i].row == 14 && L[i].col == ter) {
            L[m++] = L[i];
        }
    }
    return m;
}

/* MODERN-57 (the mod kit): the terrain sheet's cells TILE id's square is drawn from, row * 16 + column into out (at most
 * max, a cell once): their count; 0 for an unknown id */
int pmod_tile_cells(uint32_t id, int *out, int max)
{
    const PmodTile *t = pmod_tile(id);
    Layer L[32];
    int n, i, j, m = 0;
    if (t == NULL) return 0;
    n = tile_layers(t->key & ~PMOD_KEY_STILL, t->terrain, L);
    for (i = 0; i < n && m < max; i++) {
        int c = L[i].row * 16 + L[i].col;
        for (j = 0; j < m && out[j] != c; j++) {
        }
        if (j == m) out[m++] = c;
    }
    return m;
}

/* The composites: one per (bare key, terrain, level, animation stamp), cell x cell ARGB at the level's cell (MODERN-06:
 * the sheet's cell reduced `level` times by two; a 512 px master sheet is drawn from its 128 px level at ordinary
 * zooms).  The cache holds at most COMP_N composites and COMP_BYTES of pixels; when either is full it is emptied. */
#define COMP_N 4096
#define COMP_BYTES ((size_t)256u << 20)
typedef struct Comp {
    uint32_t key;
    int16_t ter;
    uint8_t used;
    uint8_t level;
    uint32_t stamp;                 /* the animated cells' frames it was made with */
    uint32_t *px;                   /* cell x cell ARGB */
} Comp;
static Comp *g_comp;                /* COMP_N (host_alloc at first use) */
static int g_ncomp;
static size_t g_comp_bytes;
static uint32_t g_comp_gen;         /* changes when the composites are freed (terrain_art's memo) */
/* MODERN-24: composites made while the bands ran with the table full (none at COMP_N * 3 / 4 entries but in a large
 * view of many keys): kept until the bands end */
#define COMP_OVF 256
static uint32_t *g_comp_ovf[COMP_OVF];
static int g_ncomp_ovf;

static void comp_free(void)
{
    int i;
    if (g_comp == NULL) {
        return;
    }
    for (i = 0; i < COMP_N; i++) {
        host_free(g_comp[i].px);
    }
    memset(g_comp, 0, (size_t)COMP_N * sizeof(Comp));
    g_ncomp = 0;
    g_comp_bytes = 0u;
    g_comp_gen++;
}

/* the animated entry holding sheet cell (col, row), or -1; *k its place in the entry's list */
static int anim_of(const PmodTerrain *t, int col, int row, int32_t *k)
{
    int a;
    int32_t i;
    for (a = 0; a < t->nanim; a++) {
        for (i = 0; i < t->anim[a].ncells; i++) {
            if (t->anim[a].cells[2 * i] == col && t->anim[a].cells[2 * i + 1] == row) {
                if (k != NULL) {
                    *k = i;
                }
                return a;
            }
        }
    }
    return -1;
}

/* ---- MODERN-21: the ocean bodies (pmod_int.h pmod_water_sync) ---------------------------------------------------- */
#define WB_W 80
#define WB_H 50
static uint8_t g_wb_sea[WB_W * WB_H];      /* the map last synced: 1 Ocean */
static uint16_t g_wb_size[WB_W * WB_H];     /* per square: its body's size (0 not Ocean) */
static int g_wb_valid;

int pmod_water_sync(const uint8_t sea[4000])
{
    static uint16_t q[WB_W * WB_H];         /* a body's squares in the order its flood fill found them */
    int i;
    if (g_wb_valid && memcmp(g_wb_sea, sea, sizeof g_wb_sea) == 0) {
        return 0;
    }
    for (i = 0; i < WB_W * WB_H; i++) {
        g_wb_sea[i] = (uint8_t)(sea[i] != 0u);
        g_wb_size[i] = 0u;
    }
    for (i = 0; i < WB_W * WB_H; i++) {
        int head = 0;
        int tail = 0;
        int k;
        if (!g_wb_sea[i] || g_wb_size[i] != 0u) {
            continue;
        }
        q[tail++] = (uint16_t)i;
        g_wb_size[i] = 1u;                      /* 1 while the fill runs: found */
        while (head < tail) {
            int s = q[head++];
            int x = s / WB_H;
            int y = s % WB_H;
            int dx;
            int dy;
            for (dx = -1; dx <= 1; dx++) {
                for (dy = -1; dy <= 1; dy++) {
                    int yy = y + dy;
                    int j;
                    if ((dx == 0 && dy == 0) || yy < 0 || yy >= WB_H) {
                        continue;
                    }
                    j = ((x + dx + WB_W) % WB_W) * WB_H + yy;
                    if (g_wb_sea[j] && g_wb_size[j] == 0u) {
                        g_wb_size[j] = 1u;
                        q[tail++] = (uint16_t)j;
                    }
                }
            }
        }
        for (k = 0; k < tail; k++) {
            g_wb_size[q[k]] = (uint16_t)tail;
        }
    }
    g_wb_valid = 1;
    return 1;
}

int32_t pmod_water_body(int x, int y)
{
    if (!g_wb_valid || y < 0 || y >= WB_H) {
        return 0;
    }
    x %= WB_W;
    if (x < 0) {
        x += WB_W;
    }
    return g_wb_size[x * WB_H + y];
}

/* the key's fields (pmap_win.c mw_key; tile_layers): bit 30 Ocean, 27..29 the whole-square coast, 23..26 the river
 * mouths, 21 roads, 4..12 the quarter sets.  Since F360 an Ocean key with bit 21 is the extended key of an Ocean
 * square with a road or railroad (core/seakey.h: the land mask in 0..7, the roads in 8..20), refused here; the TILE
 * dictionary asks pmod_water_tile_key, which reads that key's own fields */
int pmod_water_open_key(uint32_t key)
{
    return (key & 0x40000000u) != 0u && ((key >> 23) & 0x7Fu) == 0u && (key & (1u << 21)) == 0u &&
           ((key >> 4) & 0x1FFu) == 0u;
}

uint32_t pmod_water_key(uint32_t key, int x, int y)
{
    int32_t n;
    if (!pmod_water_open_key(key)) {
        return key;
    }
    n = pmod_water_body(x, y);
    return n > PMOD_INLAND_MAX ? key | PMOD_KEY_STILL : key;
}

uint32_t pmod_water_tile_key(uint32_t key, int x, int y)
{
    if (!seakey_is(key)) {
        return pmod_water_key(key, x, y);
    }
    /* F360: open sea when no neighbour is land (the land mask, bits 0..7) and no river mouth (bits 23..26) */
    if ((key & 0xFFu) != 0u || ((key >> 23) & 0xFu) != 0u) {
        return key;
    }
    return pmod_water_body(x, y) > PMOD_INLAND_MAX ? key | PMOD_KEY_STILL : key;
}

static uint64_t next_boundary(const PmodFrames *fr, uint64_t t)
{
    uint64_t cyc;
    uint64_t base;
    int32_t i;
    if (fr->n <= 1) {
        return UINT64_MAX;
    }
    if (fr->lerp) {
        return t + PMOD_LERP_MS;            /* MODERN-06: a cross-fade is redrawn at the animation's rate */
    }
    cyc = fr->end_ms[fr->n - 1];
    base = t - t % cyc;
    for (i = 0; i < fr->n; i++) {
        if (t % cyc < fr->end_ms[i]) {
            return base + fr->end_ms[i];
        }
    }
    return base + cyc;
}

/* MODERN-28: the tiles' grid at least w x h tiles (their boxes kept) */
static void dt_grow(int32_t w, int32_t h)
{
    PresentRect *n;
    int32_t y;
    w = w > 2 * g_dt_w ? w : 2 * g_dt_w;
    h = h > 2 * g_dt_h ? h : 2 * g_dt_h;
    w = w < 32 ? 32 : w;
    h = h < 32 ? 32 : h;
    n = (PresentRect *)host_alloc((size_t)w * (size_t)h * sizeof(PresentRect));
    memset(n, 0, (size_t)w * (size_t)h * sizeof(PresentRect));
    for (y = 0; g_dt != NULL && y < g_dt_h; y++) {
        memcpy(n + (size_t)y * (size_t)w, g_dt + (size_t)y * (size_t)g_dt_w, (size_t)g_dt_w * sizeof(PresentRect));
    }
    host_free(g_dt);
    g_dt = n;
    g_dt_w = w;
    g_dt_h = h;
}

/* MODERN-28: the noted tiles forgotten */
static void dt_clear(void)
{
    if (g_dtn > 0 && g_dt != NULL) {
        memset(g_dt, 0, (size_t)g_dt_w * (size_t)g_dt_h * sizeof(PresentRect));
    }
    g_dtn = 0;
}

/* MODERN-06: host pixel (hx, hy) into the set of due rectangles.  MODERN-28: into its tile's box */
static void anim_set_add(int32_t hx, int32_t hy)
{
    int32_t tx = hx >> DT_SH;
    int32_t ty = hy >> DT_SH;
    PresentRect *b;
    if (g_dt_off || hx < 0 || hy < 0) {
        return;
    }
    if (tx >= g_dt_w || ty >= g_dt_h) {
        dt_grow(tx + 1, ty + 1);
    }
    b = &g_dt[(size_t)ty * (size_t)g_dt_w + (size_t)tx];
    if (b->r <= b->l) {
        b->l = hx;
        b->t = hy;
        b->r = hx + 1;
        b->b = hy + 1;
        g_dtn++;
        return;
    }
    if (hx < b->l) b->l = hx;
    if (hy < b->t) b->t = hy;
    if (hx + 1 > b->r) b->r = hx + 1;
    if (hy + 1 > b->b) b->b = hy + 1;
}

/* MODERN-28: the due rectangles from the noted tiles, at most cap (>= 1) into out, in rows' order; their count.  Per
 * tile row the runs of noted tiles (the union of their boxes), each joined to a rectangle ending in the tile row above
 * that it meets when their union is at most a quarter more than their own pixels (a city's or a glow's few tiles one
 * rectangle, a coast's edge across the rows a rectangle per row or few), then two whose union adds fewer pixels than a
 * compose's own cost (DT_JOIN_PX), then while more than cap, neighbours in that order joined (the boxes' union: a
 * pixel no rectangle named before is composed again as the memo keeps it) */
typedef struct DtOut {
    PresentRect r;
    int64_t own;                    /* the joined runs' pixels */
    int32_t row;                    /* the last tile row joined */
} DtOut;
static DtOut *g_dto;
static int32_t g_dto_cap;
static int32_t *g_dta, *g_dtb;      /* the rectangles ending in the tile row above, and in this one */
static int32_t g_dta_cap;

static int64_t dt_area(const PresentRect *r)
{
    return (int64_t)(r->r - r->l) * (int64_t)(r->b - r->t);
}

/* MODERN-28: a compose's own cost (about 0.55 ms: the scale, the overlays, the masks' tests) is about that of 50000
 * composed pixels (about 11 ns each; the asset steps' composes of a trace at 2543 x 1492): two rectangles are composed
 * as their union when it adds fewer pixels than that (dt_join), the pair adding the fewest first.  A rectangle's
 * partners are the DT_JOIN_NEAR before and after it in the rows' order */
#define DT_JOIN_PX 49152
#define DT_JOIN_NEAR 64
static int32_t *g_dtbj;             /* per rectangle its partner adding the fewest pixels (-1: none), */
static int64_t *g_dtbw;             /* and those pixels */
static int32_t g_dtbj_cap;

static int64_t dt_waste(const PresentRect *a, const PresentRect *b)
{
    PresentRect u = *a;
    present_rect_union(&u, b);
    return dt_area(&u) - dt_area(a) - dt_area(b);
}

/* dt_join's: rectangle i's partner (own < 0: joined into another) */
static void dt_best(int32_t i, int32_t n)
{
    int32_t k = i - DT_JOIN_NEAR > 0 ? i - DT_JOIN_NEAR : 0;
    int32_t e = i + DT_JOIN_NEAR < n - 1 ? i + DT_JOIN_NEAR : n - 1;
    g_dtbj[i] = -1;
    g_dtbw[i] = INT64_MAX;
    for (; k <= e; k++) {
        if (k != i && g_dto[k].own >= 0) {
            int64_t w = dt_waste(&g_dto[i].r, &g_dto[k].r);
            if (w < g_dtbw[i]) {
                g_dtbw[i] = w;
                g_dtbj[i] = k;
            }
        }
    }
}

/* MODERN-28: dt_rects' n rectangles joined while a pair adds fewer than DT_JOIN_PX pixels, the fewest first (in the
 * rows' order kept); their count */
static int32_t dt_join(int32_t n)
{
    int32_t i;
    int32_t m = 0;
    if (n < 2) {
        return n;
    }
    if (g_dtbj_cap < n) {
        host_free(g_dtbj);
        host_free(g_dtbw);
        g_dtbj_cap = g_dto_cap;
        g_dtbj = (int32_t *)host_alloc((size_t)g_dtbj_cap * sizeof(int32_t));
        g_dtbw = (int64_t *)host_alloc((size_t)g_dtbj_cap * sizeof(int64_t));
    }
    for (i = 0; i < n; i++) {
        dt_best(i, n);
    }
    for (;;) {
        int32_t a = -1;
        int32_t lo;
        int32_t hi;
        int64_t w = DT_JOIN_PX;
        for (i = 0; i < n; i++) {
            if (g_dto[i].own >= 0 && g_dtbj[i] >= 0 && g_dtbw[i] < w) {
                w = g_dtbw[i];
                a = i;
            }
        }
        if (a < 0) {
            break;
        }
        lo = a < g_dtbj[a] ? a : g_dtbj[a];
        hi = a < g_dtbj[a] ? g_dtbj[a] : a;
        present_rect_union(&g_dto[lo].r, &g_dto[hi].r);
        g_dto[lo].own += g_dto[hi].own;
        g_dto[hi].own = -1;
        for (i = 0; i < n; i++) {
            if (g_dto[i].own < 0) {
                continue;
            }
            if (i == lo || g_dtbj[i] == lo || g_dtbj[i] == hi) {
                dt_best(i, n);
            } else if (i >= lo - DT_JOIN_NEAR && i <= lo + DT_JOIN_NEAR) {
                int64_t v = dt_waste(&g_dto[i].r, &g_dto[lo].r);
                if (v < g_dtbw[i]) {
                    g_dtbw[i] = v;
                    g_dtbj[i] = lo;
                }
            }
        }
    }
    for (i = 0; i < n; i++) {
        if (g_dto[i].own >= 0) {
            g_dto[m++] = g_dto[i];
        }
    }
    return m;
}

static int dt_rects(PresentRect *out, int cap)
{
    int32_t n = 0;
    int32_t na = 0;
    int32_t tx;
    int32_t ty;
    int32_t i;
    if (g_dtn <= 0 || g_dt == NULL || cap < 1) {
        return 0;
    }
    if (g_dta_cap < g_dt_w + 1) {
        host_free(g_dta);
        host_free(g_dtb);
        g_dta_cap = g_dt_w + 1;
        g_dta = (int32_t *)host_alloc((size_t)g_dta_cap * sizeof(int32_t));
        g_dtb = (int32_t *)host_alloc((size_t)g_dta_cap * sizeof(int32_t));
    }
    for (ty = 0; ty < g_dt_h; ty++) {
        const PresentRect *row = g_dt + (size_t)ty * (size_t)g_dt_w;
        int32_t nb = 0;
        for (tx = 0; tx < g_dt_w; tx++) {
            PresentRect run;
            int64_t a;
            int32_t j = -1;
            PresentRect u;
            if (row[tx].r <= row[tx].l) {
                continue;
            }
            run = row[tx];
            while (tx + 1 < g_dt_w && row[tx + 1].r > row[tx + 1].l) {
                present_rect_union(&run, &row[++tx]);
            }
            a = dt_area(&run);
            u = run;
            for (i = 0; i < na; i++) {
                const DtOut *o = &g_dto[g_dta[i]];
                if (run.l < o->r.r && o->r.l < run.r) {
                    u = o->r;
                    present_rect_union(&u, &run);
                    if (dt_area(&u) * 4 <= (o->own + a) * 5) {
                        j = g_dta[i];
                        break;
                    }
                }
            }
            if (j >= 0) {
                g_dto[j].r = u;
                g_dto[j].own += a;
                g_dto[j].row = ty;
            } else {
                if (n == g_dto_cap) {
                    int32_t c = g_dto_cap != 0 ? 2 * g_dto_cap : 256;
                    DtOut *m = (DtOut *)host_alloc((size_t)c * sizeof(DtOut));
                    if (n > 0) {
                        memcpy(m, g_dto, (size_t)n * sizeof(DtOut));
                    }
                    host_free(g_dto);
                    g_dto = m;
                    g_dto_cap = c;
                }
                g_dto[n].r = run;
                g_dto[n].own = a;
                g_dto[n].row = ty;
                j = n++;
            }
            for (i = 0; i < nb && g_dtb[i] != j; i++) {
            }
            if (i == nb && nb < g_dta_cap) {
                g_dtb[nb++] = j;
            }
        }
        {
            int32_t *t = g_dta;
            g_dta = g_dtb;
            g_dtb = t;
            na = nb;
        }
    }
    n = dt_join(n);
    while (n > cap) {
        int32_t m = 0;
        for (i = 0; i < n; i += 2) {
            g_dto[m] = g_dto[i];
            if (i + 1 < n) {
                present_rect_union(&g_dto[m].r, &g_dto[i + 1].r);
                g_dto[m].own += g_dto[i + 1].own;
            }
            m++;
        }
        n = m;
    }
    for (i = 0; i < n; i++) {
        out[i] = g_dto[i].r;
    }
    return (int)n;
}

/* pmod_test_dt's: every pixel of the band (x0 + y .. x0 + y + w - 1 in row y0 + y, y < h) in one of the n rectangles */
static int dt_test_cover(const PresentRect *r, int n, int32_t x0, int32_t y0, int32_t w, int32_t h)
{
    int32_t x;
    int32_t y;
    int k;
    for (y = 0; y < h; y++) {
        for (x = y; x < y + w; x++) {
            for (k = 0; k < n; k++) {
                if (x0 + x >= r[k].l && x0 + x < r[k].r && y0 + y >= r[k].t && y0 + y < r[k].b) {
                    break;
                }
            }
            if (k == n) {
                return 0;
            }
        }
    }
    return 1;
}

int pmod_test_dt(void)
{
    PresentRect out[PMOD_DUE_MAX];
    int64_t sum = 0;
    int32_t x;
    int32_t y;
    int n;
    int k;
    int bad = 0;
    g_dt_off = 0;
    dt_clear();
    for (y = 14; y < 18; y++) {                 /* 1: across the tiles' corner at 32, 16 */
        for (x = 30; x < 35; x++) {
            anim_set_add(x, y);
        }
    }
    n = dt_rects(out, PMOD_DUE_MAX);
    if (n != 1 || out[0].l != 30 || out[0].t != 14 || out[0].r != 35 || out[0].b != 18) {
        bad = 1;
    }
    dt_clear();
    for (y = 0; y < 400 && !bad; y++) {         /* 2: a band 6 pixels wide down and to the right, 400 rows */
        for (x = y; x < y + 6; x++) {
            anim_set_add(100 + x, 50 + y);
        }
    }
    n = bad ? 0 : dt_rects(out, PMOD_DUE_MAX);
    for (k = 0; k < n; k++) {
        sum += dt_area(&out[k]);
    }
    /* its 26 tile rows' rectangles joined while a pair adds fewer than DT_JOIN_PX pixels: a few, not their box */
    if (!bad && (n < 2 || n > 4 || sum > 406 * 400 - DT_JOIN_PX || !dt_test_cover(out, n, 100, 50, 6, 400))) {
        bad = 2;
    }
    n = bad ? 0 : dt_rects(out, 1);             /* 3: the same tiles (dt_rects keeps them), at most one */
    if (!bad && (n != 1 || !dt_test_cover(out, n, 100, 50, 6, 400))) {
        bad = 3;
    }
    dt_clear();
    if (!bad && dt_rects(out, 8) != 0) {
        bad = 4;
    }
    dt_clear();
    for (y = 0; y < 2000 && !bad; y++) {        /* 5: the same band, 2000 rows: not their box (4 million pixels) */
        for (x = y; x < y + 6; x++) {
            anim_set_add(100 + x, 50 + y);
        }
    }
    n = bad ? 0 : dt_rects(out, PMOD_DUE_MAX);
    for (k = 0, sum = 0; k < n; k++) {
        sum += dt_area(&out[k]);
    }
    if (!bad && (n < 4 || sum > 2006 * 2000 / 4 || !dt_test_cover(out, n, 100, 50, 6, 2000))) {
        bad = 5;
    }
    dt_clear();
    for (y = 0; y < 4 && !bad; y++) {           /* 6: two cities' glows 40 pixels apart: one rectangle; */
        for (x = 0; x < 5; x++) {
            anim_set_add(30 + x, 14 + y);
            anim_set_add(70 + x, 30 + y);
        }
    }
    if (!bad && (dt_rects(out, PMOD_DUE_MAX) != 1 || out[0].l != 30 || out[0].t != 14 || out[0].r != 75 ||
                 out[0].b != 34)) {
        bad = 6;
    }
    dt_clear();
    for (y = 0; y < 4 && !bad; y++) {           /* 7: a view apart: two */
        for (x = 0; x < 5; x++) {
            anim_set_add(30 + x, 14 + y);
            anim_set_add(1500 + x, 900 + y);
        }
    }
    if (!bad && dt_rects(out, PMOD_DUE_MAX) != 2) {
        bad = 7;
    }
    dt_clear();
    return bad;
}

static void anim_note_set(int32_t hx, int32_t hy, uint64_t next);
static int g_aside;                     /* MODERN-48: pmod_compose_aside's compose runs (read by its bands) */

static void anim_note(int32_t hx, int32_t hy, uint64_t next)
{
    g_px_time = 1;                          /* MODERN-15: the compose's memo keeps no animated pixel */
    if (g_no_anim || g_aside) {
        return;
    }
    g_px_sched = 1;                         /* MODERN-18 */
    if (g_band != NULL) {
        CBand *b = g_band;                  /* MODERN-24: in the band's record, into the set after the bands */
        if (b->nlog == b->caplog) {
            size_t cap = b->caplog != 0u ? 2u * b->caplog : 1024u;
            AnLog *m = (AnLog *)host_alloc(cap * sizeof(AnLog));
            if (b->nlog > 0u) {
                memcpy(m, b->log, b->nlog * sizeof(AnLog));
            }
            host_free(b->log);
            b->log = m;
            b->caplog = cap;
        }
        b->log[b->nlog].hx = hx;
        b->log[b->nlog].hy = hy;
        b->log[b->nlog].next = next;
        b->nlog++;
        return;
    }
    anim_note_set(hx, hy, next);
}

/* the due set's part of anim_note (MODERN-24: replayed from the bands' records) */
static void anim_note_set(int32_t hx, int32_t hy, uint64_t next)
{
    PresentRect r;
    r.l = hx;
    r.t = hy;
    r.r = hx + 1;
    r.b = hy + 1;
    present_rect_union(&g_anim, &r);
    if (!g_anim_any || next < g_anim_next) {
        g_anim_next = next;
    }
    g_anim_any = 1;
    anim_set_add(hx, hy);
}

/* the sheet's levels that keep the cells whole: the deepest level whose cell is still at least 4 pixels */
static int terrain_max_level(const PmodTerrain *t)
{
    int l = 0;
    while (l + 1 < PMOD_LEVELS && (t->cell % (2 << l)) == 0 && (t->cell >> (l + 1)) >= 4) {
        l++;
    }
    return l;
}

/* the level whose cell gives a host pixel about one to two image pixels: fp the footprint at level 0 (image pixels
 * per host pixel) */
static int terrain_level(const PmodTerrain *t, double fp)
{
    int l = 0;
    int max = terrain_max_level(t);
    while (l < max && fp >= 2.0) {
        fp *= 0.5;
        l++;
    }
    return l;
}

/* The composite of a bare key at a level: NULL when the pack has no sheet.  `which` 0 takes each animated cell's
 * frame now, 1 the frame it cross-fades into (MODERN-06 `interpolate`); *w256 the cross-fade's weight of the first
 * animated cell (0: none, the composite of `which` 0 is the whole picture); *next the animation's next boundary
 * (UINT64_MAX). */
/* MODERN-42: the frame files the composites of this thread drew without since terrain_art cleared it (MODERN-25's
 * fallback to the sheet's cell): the zoom layer puts itself again when one of them comes (pmod_take_redraw) */
#define PF_N 4
static PM_TLS int32_t g_comp_pf[PF_N];
static PM_TLS int g_comp_npf;

static void pf_add(int32_t *set, int *n, int32_t f)
{
    int k;
    for (k = 0; k < *n; k++) {
        if (set[k] == f) {
            return;
        }
    }
    if (*n < PF_N) {
        set[(*n)++] = f;
    }
}

static const uint32_t *composite(uint32_t key, int ter, int level, int which, int32_t *cell, uint64_t *next,
                                 uint32_t *w256)
{
    const PmodPack *p = pmod_pack();
    const PmodTerrain *t = p != NULL ? &p->terrain : NULL;
    Layer L[16];
    int32_t fidx[16];               /* per layer: the frame's file index, -1 not animated */
    int32_t kidx[16];               /* per layer: its place in a packed entry */
    int32_t aidx[16];
    uint32_t stamp = (uint32_t)level * 7919u;
    uint32_t hsh;
    int got_w = 0;
    int32_t c;
    int slot;
    int n;
    int i;
    int32_t x;
    int32_t y;
    uint32_t *out;
    *next = UINT64_MAX;
    *w256 = 0u;
    if (t == NULL || t->sheet < 0) {
        return NULL;
    }
    c = t->cell >> level;
    *cell = c;
    n = tile_layers(key, ter, L);
    for (i = 0; i < n; i++) {
        int32_t k = 0;
        /* MODERN-21: an open-sea key (PMOD_KEY_STILL) takes every layer from the sheet's own cell */
        int a = t->nanim != 0 && !(key & PMOD_KEY_STILL) ? anim_of(t, L[i].col, L[i].row, &k) : -1;
        aidx[i] = a;
        kidx[i] = k;
        fidx[i] = -1;
        if (a >= 0) {
            const PmodTerrainAnim *an = &t->anim[a];
            int32_t nx = 0;
            uint32_t w = 0u;
            int32_t fi = pmod_frame_index(&an->fr, g_now_ms, 0u, &nx, &w);
            uint64_t b = next_boundary(&an->fr, g_now_ms);
            if (which && w != 0u) {
                fi = nx;
            }
            fidx[i] = an->fr.n > 0 ? an->fr.file[fi] : t->sheet;
            if (fidx[i] != t->sheet && !present_verify_on && pmod_img_pending_quiet(fidx[i])) {
                /* MODERN-25 (MR-01): a frame still being decoded ahead (the prewarm's worker: the water's 12 frames
                 * took 30 s on a busy machine) is not waited for, and the square is not left classic: the sheet's
                 * own cell (the Modern square, still), its own composite, until the frame comes (the animation's next
                 * step composes the square again: *next).  MODERN-27: the verify mode waits for it (its animation is
                 * held, so no step would compose the square again: its views differed from the plain compose's from
                 * the frames' arrival on, over every water square composed before) */
                pf_add(g_comp_pf, &g_comp_npf, fidx[i]);   /* MODERN-42 */
                fidx[i] = t->sheet;
                fi = -2;
                w = 0u;
            }
            if (!got_w) {
                *w256 = w;
                got_w = 1;
            }
            stamp = stamp * 31u + (uint32_t)fi + 1u;
            *next = b < *next ? b : *next;
        }
    }
    if (pmod_par) {
        host_par_lock(PM_LK_COMP);          /* MODERN-24: found or made by one band at a time */
    }
    if (g_comp == NULL) {
        g_comp = (Comp *)host_alloc((size_t)COMP_N * sizeof(Comp));
    }
    hsh = (key * 2654435761u) ^ (uint32_t)(ter * 40503) ^ (stamp * 97u);
    slot = (int)(hsh & (COMP_N - 1));
    for (i = 0; i < COMP_N; i++) {
        Comp *e = &g_comp[(slot + i) & (COMP_N - 1)];
        if (!e->used) {
            slot = (slot + i) & (COMP_N - 1);
            break;
        }
        if (e->key == key && e->ter == ter && e->stamp == stamp && e->level == (uint8_t)level) {
            out = e->px;
            if (pmod_par) {
                host_par_unlock(PM_LK_COMP);
            }
            return out;
        }
    }
    /* MODERN-18 (the switch): an image still being decoded ahead was not waited for (seconds for the sheet): the
     * square showed its classic picture until it came.  MODERN-25 (MR-01): the classic picture never shows under
     * Modern: the sheet is waited for (pmod_img_level: the worker's job, or decoded here; the prewarm makes it first,
     * during the intro); an animated frame not yet decoded is the sheet's cell (above) */
    if (pmod_par) {
        /* MODERN-24: nothing freed while the bands run (another band's square samples them): over the budget until
         * they end (par_end); a full table keeps the new one aside */
        if (i == COMP_N || g_ncomp >= COMP_N - 1) {
            slot = -1;
        }
    } else if (i == COMP_N || g_ncomp >= COMP_N * 3 / 4 || g_comp_bytes + (size_t)c * (size_t)c * 4u > COMP_BYTES) {
        comp_free();
        slot = (int)(hsh & (COMP_N - 1));
    }
    out = (uint32_t *)host_alloc((size_t)c * (size_t)c * sizeof(uint32_t));
    for (i = 0; i < c * c; i++) {
        out[i] = ter >= SPECIAL_SOLO ? 0u : 0xFF000000u;   /* black under the ocean quarters (MODERN-50: none alone) */
    }
    for (i = 0; i < n; i++) {
        PmodImg src = {0, 0, NULL};
        int32_t x0 = L[i].q < 0 ? 0 : ((L[i].q == 1 || L[i].q == 2) ? c / 2 : 0);
        int32_t y0 = L[i].q < 0 ? 0 : (L[i].q >= 2 ? c / 2 : 0);
        int32_t side = L[i].q < 0 ? c : c / 2;
        int32_t sx0 = c * L[i].col;             /* the cell's place in the image read */
        int32_t sy0 = c * L[i].row;
        int ok = -1;
        if (fidx[i] >= 0 && fidx[i] != t->sheet) {
            const PmodTerrainAnim *an = &t->anim[aidx[i]];
            ok = pmod_img_level(fidx[i], level, &src);
            if (ok == 0 && an->packed) {
                sx0 = c * (kidx[i] % an->cols);
                sy0 = c * (kidx[i] / an->cols);
            }
            if (ok == 0 && ((int64_t)sx0 + c > src.w || (int64_t)sy0 + c > src.h)) {
                ok = -1;                        /* a frame without the cell: the sheet's */
            }
            if (ok != 0) {
                sx0 = c * L[i].col;
                sy0 = c * L[i].row;
            }
        }
        if (ok != 0 && pmod_img_level(t->sheet, level, &src) != 0) {
            host_free(out);
            if (pmod_par) {
                host_par_unlock(PM_LK_COMP);
            }
            return NULL;
        }
        if ((int64_t)sx0 + c > src.w || (int64_t)sy0 + c > src.h) {
            continue;                           /* a cell the sheet does not have */
        }
        for (y = y0; y < y0 + side; y++) {
            const uint32_t *s = src.px + (size_t)(sy0 + y) * (size_t)src.w + (size_t)(sx0 + x0);
            uint32_t *d = out + (size_t)y * (size_t)c + (size_t)x0;
            for (x = 0; x < side; x++) {
                uint32_t sp = s[x];
                uint32_t a8 = sp >> 24;
                if (a8 == 255u || ter >= SPECIAL_SOLO) {
                    d[x] = sp;
                } else if (a8 != 0u) {
                    uint32_t dp = d[x];
                    uint32_t r = (((dp >> 16) & 255u) * (255u - a8) + ((sp >> 16) & 255u) * a8 + 127u) / 255u;
                    uint32_t gg = (((dp >> 8) & 255u) * (255u - a8) + ((sp >> 8) & 255u) * a8 + 127u) / 255u;
                    uint32_t b = ((dp & 255u) * (255u - a8) + (sp & 255u) * a8 + 127u) / 255u;
                    d[x] = 0xFF000000u | (r << 16) | (gg << 8) | b;
                }
            }
        }
    }
    if (slot < 0) {
        if (g_ncomp_ovf == COMP_OVF) {
            host_free(out);                     /* (not reached: 256 more keys in one compose) */
            out = NULL;
        } else {
            g_comp_ovf[g_ncomp_ovf++] = out;
        }
        host_par_unlock(PM_LK_COMP);
        return out;
    }
    g_comp[slot].key = key;
    g_comp[slot].ter = (int16_t)ter;
    g_comp[slot].stamp = stamp;
    g_comp[slot].level = (uint8_t)level;
    g_comp[slot].px = out;
    g_comp[slot].used = 1u;
    g_ncomp++;
    g_comp_bytes += (size_t)c * (size_t)c * 4u;
    if (pmod_par) {
        host_par_unlock(PM_LK_COMP);
    }
    return out;
}

static uint32_t sample(const uint32_t *px, int32_t w, int32_t h, double x, double y, double fx, double fy);
static uint32_t lerp_argb(uint32_t a, uint32_t b, uint32_t w256);

/* MODERN-22: an animated layer of a composite (terrain_lays): its square there and the frames' pixel under each of
 * its pixels; its frames' table of where they are alike (NULL: none, animated everywhere) */
struct StillMap;
typedef struct TLay {
    int32_t l, t, r, b;
    int32_t dx, dy;                 /* the frames' pixel: the composite's + (dx, dy) */
    const struct StillMap *s;
} TLay;
typedef struct TLays {
    uint32_t key;
    int16_t ter;
    int8_t level;
    int8_t n;                       /* the animated layers, -1 animated everywhere */
    uint32_t gen;                   /* g_still_gen + 1 when made (0: empty) */
    TLay lay[16];
} TLays;
static const TLays *terrain_lays(uint32_t key, int ter, int level, int32_t c);
static int terrain_still(const TLays *ls, int32_t c, double cx, double cy, double fx, double fy);

/* MODERN-06: the terrain art of bare key (key, ter) at square pixel (x, y) (0..32, fractions included) for a host
 * pixel covering fx x fy square pixels: the level chosen by the footprint, the frames cross-faded.  1 with *c, 0
 * without a sheet; *next the animation's next boundary (UINT64_MAX also where the frames are alike, MODERN-22). */
static PM_TLS struct {             /* the last square's composites (host pixels come square by square) */
    int valid;
    uint32_t key;
    int ter;
    int level;
    uint64_t now;
    uint32_t gen;
    const PmodPack *pack;
    const uint32_t *cp[2];
    int32_t cell;
    uint32_t w256;
    uint64_t next;
    const TLays *ls;                /* MODERN-22: its animated layers (NULL when nothing in it is animated) */
    uint32_t sgen;                  /* MODERN-24: g_still_gen when made (still_free clears only its own thread's) */
    TLays lsv;                      /* MODERN-24: ls's copy (another thread may make another key in its cache entry) */
    int32_t pf[PF_N];               /* MODERN-42: the frame files its composites drew without (g_comp_pf) */
    int npf;
} g_tm;
/* MODERN-42: the frame files terrain_art's draws of this thread went without since the zoom layer's last call began */
static PM_TLS int32_t g_art_pf[PF_N];
static PM_TLS int g_art_npf;
/* MODERN-42: the zoom layer's calls (map_in, map_out around each of its entry points; nested calls counted): the
 * frame files their terrain went without, gathered for all threads in g_map_pf (under PM_LK_MAP while the put's rows
 * run on several threads) until pmod_take_redraw finds one of them come: the layer is then put again (pmod_map_epoch) */
#define PM_LK_MAP 7                         /* a host_par_lock index pmod_int.h leaves free */
#define MAP_PF_N 16
static int32_t g_map_pf[MAP_PF_N];
static int g_map_npf;
static int g_map_pf_over;                   /* more than MAP_PF_N: put again at the next arrival of any */
static PM_TLS int g_map_depth;

static void map_in(void)
{
    if (g_map_depth++ == 0) {
        g_art_npf = 0;                      /* what the screen's compose went without is not the layer's */
    }
}

static void map_out(void)
{
    int k;
    if (--g_map_depth != 0 || g_art_npf == 0) {
        return;
    }
    if (pmod_par) {
        host_par_lock(PM_LK_MAP);
    }
    for (k = 0; k < g_art_npf; k++) {
        int j;
        for (j = 0; j < g_map_npf && g_map_pf[j] != g_art_pf[k]; j++) {
        }
        if (j == g_map_npf) {
            if (g_map_npf < MAP_PF_N) {
                g_map_pf[g_map_npf++] = g_art_pf[k];
            } else {
                g_map_pf_over = 1;
            }
        }
    }
    if (pmod_par) {
        host_par_unlock(PM_LK_MAP);
    }
    g_art_npf = 0;
}

static uint32_t g_still_gen;        /* (below) */

static int terrain_art(uint32_t key, int ter, double x, double y, double fx, double fy, uint32_t *c, uint64_t *next)
{
    const PmodPack *p = pmod_pack();
    double s;
    int level;
    uint32_t c0;
    int tu = pmod_time_used;
    if (p == NULL || p->terrain.sheet < 0) {
        return 0;
    }
    level = terrain_level(&p->terrain, (fx > fy ? fx : fy) * p->terrain.cell / 32.0);
    if (!g_tm.valid || g_tm.key != key || g_tm.ter != ter || g_tm.level != level || g_tm.now != g_now_ms ||
        g_tm.gen != g_comp_gen || g_tm.pack != p || g_tm.sgen != g_still_gen) {
        int tries;
        g_tm.valid = 0;
        g_comp_npf = 0;                         /* MODERN-42 */
        for (tries = 0; tries < 2; tries++) {
            uint32_t gen = g_comp_gen;
            uint64_t n1;
            uint32_t w1;
            g_tm.cp[1] = NULL;
            g_tm.cp[0] = composite(key, ter, level, 0, &g_tm.cell, &g_tm.next, &g_tm.w256);
            if (g_tm.cp[0] == NULL) {
                return 0;
            }
            if (g_tm.w256 != 0u) {
                /* the composite of the next frames: making it may empty the cache (then both again) */
                g_tm.cp[1] = composite(key, ter, level, 1, &g_tm.cell, &n1, &w1);
            }
            if (g_comp_gen == gen) {
                break;
            }
        }
        if (g_tm.cp[1] == NULL) {
            g_tm.w256 = 0u;
        }
        g_tm.npf = g_comp_npf;                  /* MODERN-42 */
        memcpy(g_tm.pf, g_comp_pf, sizeof g_tm.pf);
        g_tm.valid = 1;
        g_tm.key = key;
        g_tm.ter = ter;
        g_tm.level = level;
        g_tm.now = g_now_ms;
        g_tm.gen = g_comp_gen;
        g_tm.pack = p;
        g_tm.sgen = g_still_gen;
        g_tm.ls = NULL;
        if (g_tm.next != UINT64_MAX) {
            const TLays *ls;
            if (pmod_par) {
                host_par_lock(PM_LK_STILL);     /* MODERN-24 */
            }
            ls = terrain_lays(key, ter, level, g_tm.cell);
            if (ls != NULL) {
                g_tm.lsv = *ls;                 /* MODERN-24: this thread's copy */
                g_tm.ls = &g_tm.lsv;
            }
            if (pmod_par) {
                host_par_unlock(PM_LK_STILL);
            }
        }
    }
    *next = g_tm.next;
    if (g_tm.npf > 0) {
        int k;
        for (k = 0; k < g_tm.npf; k++) {
            pf_add(g_art_pf, &g_art_npf, g_tm.pf[k]);   /* MODERN-42 */
        }
    }
    s = g_tm.cell / 32.0;
    c0 = sample(g_tm.cp[0], g_tm.cell, g_tm.cell, x * s, y * s, fx * s, fy * s);
    if (g_tm.w256 != 0u) {
        c0 = lerp_argb(c0, sample(g_tm.cp[1], g_tm.cell, g_tm.cell, x * s, y * s, fx * s, fy * s), g_tm.w256);
    }
    if (g_tm.ls != NULL && terrain_still(g_tm.ls, g_tm.cell, x * s, y * s, fx * s, fy * s)) {
        *next = UINT64_MAX;             /* MODERN-22: the frames are alike where it reads (the same colour always) */
        pmod_time_used = tu;
    }
    *c = c0;
    return 1;
}

/* MODERN-50 (the user's report of 2026-11-13, approved by the lead): the Windows map draws a square's special resource
 * (the deer, the fish, the oasis...) over the roads and railroads drawn on its square; Modern's composites held it in
 * the terrain, under the rails.  special_split: over terrain pixel `with` of bare key (key, ter) at square pixel (x, y),
 * the same terrain without the special (*base) and the special's layer alone (*sp, straight alpha); 0 when the square
 * has none, `with` is not that terrain's colour or the special does not show at the pixel.  *next its frames' next
 * boundary (UINT64_MAX still) */
#define KEY_SPECIAL 0x4u            /* tile_layers: the row 14 cell of the square's terrain */
static int near_rgb(uint32_t a, uint32_t b)
{
    int k;
    for (k = 0; k < 24; k += 8) {
        int d = (int)((a >> k) & 255u) - (int)((b >> k) & 255u);
        if (d > 3 || d < -3) {
            return 0;
        }
    }
    return 1;
}

static int special_split(uint32_t key, int ter, double x, double y, double fx, double fy, uint32_t with, uint32_t *base,
                         uint32_t *sp, uint64_t *next)
{
    uint32_t w2;
    uint64_t n0;
    uint64_t n1;
    *next = UINT64_MAX;
    if (!(key & KEY_SPECIAL) || ter < 0 || ter >= 12) {
        return 0;
    }
    if (!terrain_art(key, ter, x, y, fx, fy, &w2, &n0) || !near_rgb(w2 & 0xFFFFFFu, with & 0xFFFFFFu) ||
        !terrain_art(key & ~KEY_SPECIAL, ter, x, y, fx, fy, base, &n0) ||
        (*base & 0xFFFFFFu) == (w2 & 0xFFFFFFu) ||
        !terrain_art(key, ter + SPECIAL_SOLO, x, y, fx, fy, sp, &n1) || (*sp >> 24) == 0u) {
        return 0;
    }
    *base &= 0xFFFFFFu;
    *next = n1;
    return 1;
}

/* ---- sampling ------------------------------------------------------------------------------------------------ */
/* the image at (x, y) in image pixels with a footprint of fx x fy image pixels per host pixel: bilinear up close, a
 * box of up to 4 x 4 bilinear taps farther; ARGB */
static uint32_t bil(const uint32_t *px, int32_t w, int32_t h, double x, double y)
{
    int32_t x0;
    int32_t y0;
    double ax;
    double ay;
    uint32_t c[4];
    double ch[4];
    int k;
    x -= 0.5;
    y -= 0.5;
    x0 = (int32_t)(x < 0.0 ? x - 1.0 : x);
    y0 = (int32_t)(y < 0.0 ? y - 1.0 : y);
    ax = x - (double)x0;
    ay = y - (double)y0;
    for (k = 0; k < 4; k++) {
        int32_t xx = x0 + (k & 1);
        int32_t yy = y0 + (k >> 1);
        xx = xx < 0 ? 0 : (xx >= w ? w - 1 : xx);
        yy = yy < 0 ? 0 : (yy >= h ? h - 1 : yy);
        c[k] = px[(size_t)yy * (size_t)w + (size_t)xx];
    }
    for (k = 0; k < 4; k++) {
        int sh = 24 - 8 * k;
        double a = (double)((c[0] >> sh) & 255u) * (1.0 - ax) + (double)((c[1] >> sh) & 255u) * ax;
        double b = (double)((c[2] >> sh) & 255u) * (1.0 - ax) + (double)((c[3] >> sh) & 255u) * ax;
        ch[k] = a * (1.0 - ay) + b * ay;
    }
    return ((uint32_t)(ch[0] + 0.5) << 24) | ((uint32_t)(ch[1] + 0.5) << 16) | ((uint32_t)(ch[2] + 0.5) << 8) |
           (uint32_t)(ch[3] + 0.5);
}

/* MODERN-15: the boxes of bilinear taps (a host pixel's footprint of more than 1.5 image pixels: 4 to 16 taps), per
 * (image, x, y, footprint): a compose that the mirror's change made again (a unit's blink, the cursor) samples the
 * same places of the same images.  Pack images only (sample's callers), named by address while pmod_img_gen stays;
 * 48 bytes an entry, 48 MB, made at the first use and freed with the memo. */
#define SC_BITS 20
typedef struct SCache {
    const uint32_t *px;
    double x, y, fx, fy;
    uint32_t c;
    uint32_t gen;                   /* pmod_img_gen() + 1 when made (0: empty) */
} SCache;
static SCache *g_sc;

static uint32_t sample(const uint32_t *px, int32_t w, int32_t h, double x, double y, double fx, double fy)
{
    int nx = fx > 1.5 ? (fx > 4.0 ? 4 : (int)(fx + 0.5)) : 1;
    int ny = fy > 1.5 ? (fy > 4.0 ? 4 : (int)(fy + 0.5)) : 1;
    double s[4] = {0.0, 0.0, 0.0, 0.0};
    int i;
    int j;
    SCache *e;
    uint32_t gen;
    uint64_t k[5];
    uint64_t hsh;
    uint32_t c;
    int lk;
    if (nx == 1 && ny == 1) {
        return bil(px, w, h, x, y);
    }
    if (g_sc == NULL) {
        g_sc = (SCache *)host_alloc(((size_t)1 << SC_BITS) * sizeof(SCache));
        memset(g_sc, 0, ((size_t)1 << SC_BITS) * sizeof(SCache));
    }
    gen = pmod_img_gen() + 1u;
    k[0] = (uint64_t)(uintptr_t)px;
    memcpy(&k[1], &x, sizeof x);
    memcpy(&k[2], &y, sizeof y);
    memcpy(&k[3], &fx, sizeof fx);
    memcpy(&k[4], &fy, sizeof fy);
    hsh = 0x9E3779B97F4A7C15ull;
    for (i = 0; i < 5; i++) {
        hsh = (hsh ^ k[i]) * 0xFF51AFD7ED558CCDull;
        hsh ^= hsh >> 32;
    }
    e = &g_sc[hsh & (((uint64_t)1 << SC_BITS) - 1u)];
    lk = PM_LK_SC + (int)(hsh & (PM_LK_SC_N - 1));
    if (pmod_par) {
        host_par_lock(lk);                  /* MODERN-24: an entry is read and written whole */
    }
    if (!g_nocache && e->gen == gen && e->px == px && memcmp(&e->x, &x, sizeof x) == 0 &&
        memcmp(&e->y, &y, sizeof y) == 0 && memcmp(&e->fx, &fx, sizeof fx) == 0 && memcmp(&e->fy, &fy, sizeof fy) == 0) {
        c = e->c;
        if (pmod_par) {
            host_par_unlock(lk);
        }
        return c;
    }
    if (pmod_par) {
        host_par_unlock(lk);
    }
    for (j = 0; j < ny; j++) {
        for (i = 0; i < nx; i++) {
            uint32_t t = bil(px, w, h, x + fx * ((i + 0.5) / nx - 0.5), y + fy * ((j + 0.5) / ny - 0.5));
            s[0] += (double)(t >> 24);
            s[1] += (double)((t >> 16) & 255u);
            s[2] += (double)((t >> 8) & 255u);
            s[3] += (double)(t & 255u);
        }
    }
    for (i = 0; i < 4; i++) {
        s[i] = s[i] / (nx * ny) + 0.5;
    }
    c = ((uint32_t)s[0] << 24) | ((uint32_t)s[1] << 16) | ((uint32_t)s[2] << 8) | (uint32_t)s[3];
    if (g_nocache) {
        return c;
    }
    if (pmod_par) {
        host_par_lock(lk);
    }
    e->px = px;
    e->x = x;
    e->y = y;
    e->fx = fx;
    e->fy = fy;
    e->c = c;
    e->gen = gen;
    if (pmod_par) {
        host_par_unlock(lk);
    }
    return c;
}

static uint32_t over(uint32_t art, uint32_t under, int blend)
{
    uint32_t a = art >> 24;
    uint32_t r;
    uint32_t g;
    uint32_t b;
    if (blend == PMOD_BLEND_OPAQUE) {
        return art & 0xFFFFFFu;
    }
    if (blend == PMOD_BLEND_ADD) {
        r = ((under >> 16) & 255u) + (((art >> 16) & 255u) * a + 127u) / 255u;
        g = ((under >> 8) & 255u) + (((art >> 8) & 255u) * a + 127u) / 255u;
        b = (under & 255u) + ((art & 255u) * a + 127u) / 255u;
        return ((r > 255u ? 255u : r) << 16) | ((g > 255u ? 255u : g) << 8) | (b > 255u ? 255u : b);
    }
    if (blend == PMOD_BLEND_MULTIPLY) {
        uint32_t m = ((((art >> 16) & 255u) * a + 255u * (255u - a)) / 255u);
        r = (((under >> 16) & 255u) * m + 127u) / 255u;
        m = ((((art >> 8) & 255u) * a + 255u * (255u - a)) / 255u);
        g = (((under >> 8) & 255u) * m + 127u) / 255u;
        m = (((art & 255u) * a + 255u * (255u - a)) / 255u);
        b = ((under & 255u) * m + 127u) / 255u;
        return (r << 16) | (g << 8) | b;
    }
    if (a == 255u) {
        return art & 0xFFFFFFu;
    }
    r = (((art >> 16) & 255u) * a + ((under >> 16) & 255u) * (255u - a) + 127u) / 255u;
    g = (((art >> 8) & 255u) * a + ((under >> 8) & 255u) * (255u - a) + 127u) / 255u;
    b = ((art & 255u) * a + (under & 255u) * (255u - a) + 127u) / 255u;
    return (r << 16) | (g << 8) | b;
}

/* MODERN-06: a cross-fade of two ARGB colours, b weighted w256 of 256 */
static uint32_t lerp_argb(uint32_t a, uint32_t b, uint32_t w256)
{
    /* MODERN-22: two channels at a time (fbil's way; each channel's sum stays below 65 536, so the same values as one
     * at a time), and nothing to do where the two are alike (the terrain's still parts, prep_get) */
    uint32_t v = 256u - w256;
    uint32_t rb;
    uint32_t ag;
    if (a == b) {
        return a;
    }
    rb = (((a & 0xFF00FFu) * v + (b & 0xFF00FFu) * w256 + 0x800080u) >> 8) & 0xFF00FFu;
    ag = ((((a >> 8) & 0xFF00FFu) * v + ((b >> 8) & 0xFF00FFu) * w256 + 0x800080u) >> 8) & 0xFF00FFu;
    return rb | (ag << 8);
}

/* MODERN-06: a cross-fade of two straight-alpha ARGB colours by their alpha (premultiplied), b weighted w256 of 256:
 * a frame's transparent pixel (colour 0) takes the other frame's colour instead of darkening it */
static uint32_t lerp_pm(uint32_t a, uint32_t b, uint32_t w256)
{
    uint32_t aa = (a >> 24) * (256u - w256);
    uint32_t ab = (b >> 24) * w256;
    uint32_t al = aa + ab;              /* alpha x 256 */
    uint32_t r = 0u;
    int sh;
    if (al == 0u) {
        return 0u;
    }
    for (sh = 0; sh < 24; sh += 8) {
        uint32_t c = (((a >> sh) & 255u) * aa + ((b >> sh) & 255u) * ab + al / 2u) / al;
        r |= (c > 255u ? 255u : c) << sh;
    }
    return r | (((al + 128u) >> 8) << 24);
}

/* MODERN-06: the frame image(s) of an asset entry at host time (since `first` for `once`): *im0 the frame and, for
 * `interpolate`, *im1 the next with *w256 its weight (0: im0 alone).  0, or -1 without an image. */
static int entry_imgs(const PmodEntry *e, uint64_t first, PmodImg *im0, PmodImg *im1, uint32_t *w256)
{
    *w256 = 0u;
    if (e->fr.lerp && e->fr.n > 1) {
        int32_t nx = 0;
        int32_t i = pmod_frame_index(&e->fr, g_now_ms, first, &nx, w256);
        if (*w256 != 0u && pmod_img_get(e->fr.file[nx], im1) != 0) {
            *w256 = 0u;                     /* the next frame first: the cache keeps the latest fetched */
        }
        return pmod_img_get(e->fr.file[i], im0);
    }
    return pmod_img_get(pmod_frame_at(&e->fr, e->file, g_now_ms, first), im0);
}

/* ---- MODERN-22: where an animated entry's frames are all alike ----------------------------------------------------
 * The city's 24 frames differ only in its smoke (16 177 of its 112 581 drawn pixels); every other pixel of every
 * city was composed again at each of the animation's steps (12 a second, cross-faded), with the city's digits, the
 * stack under it and the covers over it.  Per animated entry, once all its frames are decoded (no decode is caused
 * for this), the pixels where some frame differs from frame 0 are counted in a summed-area table; a sample whose taps
 * (the footprint and the bilinear taps around it, the reduced levels' boxes, a margin) touch none of them is the same
 * at every time, so the pixel is not animated: no step composes it again and the memo keeps it.  An entry whose
 * frames differ in size, or move at more than half of their pixels, stays animated everywhere.
 * The terrain's animated entries (the water's 12 frames, the specials' 24) get the same tables, per reduced level the
 * composites read (terrain_still): the rivers, the coasts' land and the specials' ground are alike in every frame
 * (75 to 97 per cent of their cells), the open sea is not.  A frame of more than STILL_PX pixels gets no table (the
 * water's full size, 4096 x 3072: 50 MB of table). */
#define STILL_MAX 64
#define STILL_PX 4194304
typedef struct StillMap {
    const int32_t *files;           /* the entry's frame files (its identity while the pack is open) */
    int32_t n;
    int level;                      /* the frames' reduced level read (pmod_img_level; 0 the files themselves) */
    int terrain;                    /* a terrain entry's: its making redraws the view (g_still_new) */
    int state;                      /* 0 not made yet, 1 animated everywhere, 2 the table */
    uint64_t tried_ms;              /* the last try while a frame was not decoded */
    int32_t w, h;
    uint32_t *sat;                  /* (w + 1) x (h + 1): the moving pixels above and left of each corner */
} StillMap;
static StillMap g_still[STILL_MAX];
static int g_nstill;
static int g_still_off;             /* pmod_test_still(0): every animated entry animated everywhere (tests) */
static int g_still_new;             /* a terrain table was made: the view again (pmod_take_redraw) */
static int g_still_quiet;           /* MODERN-44: the verify mode: terrain tables made at their first lookup since the
                                     * last pmod_take_redraw (no redraw; the kept layer compared afresh, X stale 12) */
/* g_still_gen (above): changes when a terrain table is made or the tables are freed (terrain_lays) */
static TLays *g_tl;                 /* terrain_lays' cache */

static void still_free(void)
{
    int i;
    for (i = 0; i < g_nstill; i++) {
        host_free(g_still[i].sat);
    }
    memset(g_still, 0, sizeof g_still);
    g_nstill = 0;
    g_tm.valid = 0;                 /* it names the tables */
    g_still_gen++;
    host_free(g_tl);
    g_tl = NULL;
}

void pmod_test_still(int on)
{
    g_still_off = !on;
    still_free();
}

/* the frame image of file fi at reduced level `level` (0: its own) */
static int still_img(int32_t fi, int level, PmodImg *im)
{
    return level <= 0 ? pmod_img_get(fi, im) : pmod_img_level(fi, level, im);
}

/* make table s now when its frames are all decoded: 1 when it is made */
static int still_make(StillMap *s)
{
    PmodImg im0;
    const uint32_t **fp;
    int i;
    int32_t x;
    int32_t y;
    uint64_t moving = 0u;
    uint32_t *sat;
    /* MODERN-44 (F9, the startup agent's load route: a whole re-put of the zoom layer 37 ms after the first map, 589 ms):
     * a lookup found the table unmade before (its pixels were drawn animated everywhere without it).  A table made at
     * its first lookup (still_map_body, the entry new) was never drawn without: nothing to draw again */
    int asked = s->tried_ms != 0u;
    s->tried_ms = g_now_ms + 1u;
    for (i = 0; i < s->n; i++) {
        if (!pmod_img_level_resident(s->files[i], s->level)) {
            return 0;                       /* tried again after half a second */
        }
    }
    if (still_img(s->files[0], s->level, &im0) != 0 || im0.w <= 0 || im0.h <= 0 ||
        (int64_t)im0.w * (int64_t)im0.h > STILL_PX) {
        s->state = 1;
        return 0;
    }
    /* resident: no decode, so no eviction, and every frame's pixels stay where they are */
    fp = (const uint32_t **)host_alloc((size_t)s->n * sizeof *fp);
    for (i = 0; i < s->n; i++) {
        PmodImg f;
        if (still_img(s->files[i], s->level, &f) != 0 || f.w != im0.w || f.h != im0.h) {
            host_free((void *)fp);
            s->state = 1;
            return 0;
        }
        fp[i] = f.px;
    }
    sat = (uint32_t *)host_alloc((size_t)(im0.w + 1) * (size_t)(im0.h + 1) * sizeof(uint32_t));
    memset(sat, 0, (size_t)(im0.w + 1) * sizeof(uint32_t));
    for (y = 0; y < im0.h; y++) {
        uint32_t row = 0u;
        uint32_t *d = sat + (size_t)(y + 1) * (size_t)(im0.w + 1);
        const uint32_t *u = d - (im0.w + 1);
        d[0] = 0u;
        for (x = 0; x < im0.w; x++) {
            size_t o = (size_t)y * (size_t)im0.w + (size_t)x;
            uint32_t c0 = fp[0][o];
            uint32_t mv = 0u;
            for (i = 1; i < s->n && !mv; i++) {
                mv = fp[i][o] != c0;
            }
            row += mv;
            moving += mv;
            d[x + 1] = u[x + 1] + row;
        }
        if (moving * 2u > (uint64_t)im0.w * (uint64_t)im0.h) {
            host_free(sat);                 /* moving at more than half of its pixels: animated everywhere */
            host_free((void *)fp);
            s->state = 1;
            return 0;
        }
    }
    host_free((void *)fp);
    s->sat = sat;
    s->w = im0.w;
    s->h = im0.h;
    *(volatile int *)&s->state = 2;         /* MODERN-24: made, after its table */
    if (s->terrain) {
        if (asked) {
            g_still_new = 1;
        } else if (present_verify_on) {
            g_still_quiet++;                /* MODERN-44: the verify mode's check of the kept layer (pmod_take_redraw) */
        }
        g_still_gen++;                      /* the composites' layers name it now (terrain_lays) */
    }
    return 1;
}

/* the table of frames `files` (n) at `level` (made now when they are all decoded), NULL when they move everywhere or
 * it is not made */
static const StillMap *still_map_body(const int32_t *files, int32_t n, int level, int terrain);

/* MODERN-24: while the bands run a made table is found without the lock (made tables never change until still_free,
 * which runs between composes; an entry is filled before it is counted and made before it says so), anything else
 * under the lock */
static const StillMap *still_map_of(const int32_t *files, int32_t n, int level, int terrain)
{
    const StillMap *r;
    int i;
    int k;
    if (!pmod_par) {
        return still_map_body(files, n, level, terrain);
    }
    k = *(volatile int *)&g_nstill;
    for (i = 0; i < k; i++) {
        const StillMap *m = &g_still[i];
        if (m->files == files && m->n == n && m->level == level && *(const volatile int *)&m->state == 2) {
            return m;
        }
    }
    host_par_lock(PM_LK_STILL);
    r = still_map_body(files, n, level, terrain);
    host_par_unlock(PM_LK_STILL);
    return r;
}

static const StillMap *still_map_body(const int32_t *files, int32_t n, int level, int terrain)
{
    StillMap *s = NULL;
    int i;
    for (i = 0; i < g_nstill; i++) {
        if (g_still[i].files == files && g_still[i].n == n && g_still[i].level == level) {
            s = &g_still[i];
            break;
        }
    }
    if (s == NULL) {
        if (g_nstill == STILL_MAX) {
            return NULL;
        }
        s = &g_still[g_nstill];
        memset(s, 0, sizeof *s);
        s->files = files;
        s->n = n;
        s->level = level;
        s->terrain = terrain;
        *(volatile int *)&g_nstill = g_nstill + 1;   /* MODERN-24: counted once filled */
    }
    if (s->state == 2) {
        return s;
    }
    if (s->state == 1 || (s->tried_ms != 0u && g_now_ms < s->tried_ms + 500u)) {
        return NULL;
    }
    return still_make(s) ? s : NULL;
}

static const StillMap *still_map(const PmodEntry *e)
{
    return still_map_of(e->fr.file, e->fr.n, 0, 0);
}

/* the terrain's tables not made yet, tried again (the animated terrain's pixels are not composed again by its steps,
 * pmod_anim_terrain, so the view is composed again when one is made): at pmod_take_redraw */
static void still_poll(void)
{
    int i;
    for (i = 0; i < g_nstill; i++) {
        StillMap *s = &g_still[i];
        if (s->terrain && s->state == 0 && g_now_ms >= s->tried_ms + 500u) {
            (void)still_make(s);
        }
    }
}

/* the moving pixels of table s in [l, r) x [t, b), clipped to the table */
static uint32_t still_sum(const StillMap *s, int32_t l, int32_t t, int32_t r, int32_t b)
{
    size_t W = (size_t)s->w + 1u;
    l = l < 0 ? 0 : (l > s->w ? s->w : l);
    r = r < l ? l : (r > s->w ? s->w : r);
    t = t < 0 ? 0 : (t > s->h ? s->h : t);
    b = b < t ? t : (b > s->h ? s->h : b);
    return s->sat[(size_t)b * W + (size_t)r] - s->sat[(size_t)t * W + (size_t)r] - s->sat[(size_t)b * W + (size_t)l] +
           s->sat[(size_t)t * W + (size_t)l];
}

/* MODERN-22: the animated layers of the composite of bare key (key, ter) at `level` (cell c; composite's layout),
 * made once per table change (g_still_gen) in a small cache */
#define TL_N 256

static const TLays *terrain_lays(uint32_t key, int ter, int level, int32_t c)
{
    const PmodPack *p = pmod_pack();
    const PmodTerrain *t = p != NULL ? &p->terrain : NULL;
    Layer L[16];
    TLays *e;
    int n;
    int i;
    if (t == NULL || t->nanim == 0 || (key & PMOD_KEY_STILL)) {
        return NULL;
    }
    if (g_tl == NULL) {
        g_tl = (TLays *)host_alloc((size_t)TL_N * sizeof(TLays));
        memset(g_tl, 0, (size_t)TL_N * sizeof(TLays));
    }
    e = &g_tl[((key * 2654435761u) ^ (uint32_t)(ter * 40503) ^ (uint32_t)level * 7919u) & (TL_N - 1)];
    if (e->gen == g_still_gen + 1u && e->key == key && e->ter == ter && e->level == level) {
        return e;
    }
    e->key = key;
    e->ter = (int16_t)ter;
    e->level = (int8_t)level;
    e->gen = g_still_gen + 1u;
    e->n = 0;
    if (g_still_off) {
        e->n = -1;
        return e;
    }
    n = tile_layers(key, ter, L);
    for (i = 0; i < n; i++) {
        int32_t k = 0;
        int a = anim_of(t, L[i].col, L[i].row, &k);
        const PmodTerrainAnim *an;
        TLay *y;
        int32_t f;
        if (a < 0) {
            continue;
        }
        an = &t->anim[a];
        if (an->fr.n <= 1) {
            continue;                       /* the sheet's own cell, or one frame: the same at every time */
        }
        for (f = 0; f < an->fr.n && an->fr.file[f] != t->sheet; f++) {
        }
        if (f < an->fr.n || (an->packed && an->cols <= 0)) {
            e->n = -1;                      /* a frame that is the sheet, read at the cell's own place */
            return e;
        }
        y = &e->lay[e->n];
        y->l = L[i].q < 0 ? 0 : ((L[i].q == 1 || L[i].q == 2) ? c / 2 : 0);
        y->t = L[i].q < 0 ? 0 : (L[i].q >= 2 ? c / 2 : 0);
        y->r = y->l + (L[i].q < 0 ? c : c / 2);
        y->b = y->t + (L[i].q < 0 ? c : c / 2);
        y->dx = an->packed ? c * (k % an->cols) : c * L[i].col;
        y->dy = an->packed ? c * (k / an->cols) : c * L[i].row;
        y->s = still_map_body(an->fr.file, an->fr.n, level, 1);   /* (MODERN-24: under terrain_art's lock) */
        if (y->s != NULL && ((int64_t)y->dx + c > y->s->w || (int64_t)y->dy + c > y->s->h)) {
            continue;                       /* no frame has the cell (one size, the table's): the sheet's */
        }
        e->n++;
    }
    return e;
}

/* MODERN-22: 1 when a sample of the composite (cell c, its layers ls) at (cx, cy) with footprint (fx, fy) reads only
 * pixels where every animated layer's frames are alike (sample: the footprint's taps, each bilinear) */
static int terrain_still(const TLays *ls, int32_t c, double cx, double cy, double fx, double fy)
{
    double mx = 0.5 * fx + 2.0;
    double my = 0.5 * fy + 2.0;
    int32_t l;
    int32_t t;
    int32_t r;
    int32_t b;
    int i;
    if (ls->n < 0 || cx - mx < -1.0e6 || cx + mx > 1.0e6 || cy - my < -1.0e6 || cy + my > 1.0e6) {
        return 0;
    }
    if (ls->n == 0) {
        return 1;
    }
    l = (int32_t)(cx - mx) - 1;             /* (truncation toward zero: one more pixel each way) */
    t = (int32_t)(cy - my) - 1;
    r = (int32_t)(cx + mx) + 2;
    b = (int32_t)(cy + my) + 2;
    /* taps outside the composite read its edge pixels (bil clamps) */
    l = l < 0 ? 0 : (l > c - 1 ? c - 1 : l);
    t = t < 0 ? 0 : (t > c - 1 ? c - 1 : t);
    r = r < l + 1 ? l + 1 : (r > c ? c : r);
    b = b < t + 1 ? t + 1 : (b > c ? c : b);
    for (i = 0; i < ls->n; i++) {
        const TLay *y = &ls->lay[i];
        int32_t il = l > y->l ? l : y->l;
        int32_t it = t > y->t ? t : y->t;
        int32_t ir = r < y->r ? r : y->r;
        int32_t ib = b < y->b ? b : y->b;
        if (il >= ir || it >= ib) {
            continue;
        }
        if (y->s == NULL || still_sum(y->s, il + y->dx, it + y->dy, ir + y->dx, ib + y->dy) != 0u) {
            return 0;
        }
    }
    return 1;
}

/* 1 when entry e's frames are alike wherever a sample at (ux, uy) image pixels with footprint (fx, fy) reads (levels:
 * the sample may come from a reduced level, pmod_sample_file) */
static int still_at(const PmodEntry *e, double ux, double uy, double fx, double fy, int levels)
{
    const StillMap *s;
    double mx;
    double my;
    int32_t l;
    int32_t t;
    int32_t r;
    int32_t b;
    size_t W;
    if (g_still_off || e->fr.n <= 1 || (s = still_map(e)) == NULL) {
        return 0;
    }
    /* sample's taps lie within the footprint and bil reads the pixels around each (1.5 pixels); a reduced level's
     * pixel is a box of up to 1.33 footprints, its bilinear taps reach two of them: 3.5 footprints and 3 pixels */
    if (levels) {
        double m = fx > fy ? fx : fy;
        mx = 3.5 * (m > 1.0 ? m : 1.0) + 3.0;
        my = mx;
    } else {
        mx = 0.5 * fx + 2.0;
        my = 0.5 * fy + 2.0;
    }
    if (ux - mx < -1.0e6 || ux + mx > 1.0e6 || uy - my < -1.0e6 || uy + my > 1.0e6) {
        return 0;
    }
    l = (int32_t)(ux - mx) - 1;             /* (truncation toward zero: one more pixel each way) */
    t = (int32_t)(uy - my) - 1;
    r = (int32_t)(ux + mx) + 2;
    b = (int32_t)(uy + my) + 2;
    /* taps outside the image read its edge pixels (bil clamps) */
    l = l < 0 ? 0 : (l > s->w - 1 ? s->w - 1 : l);
    t = t < 0 ? 0 : (t > s->h - 1 ? s->h - 1 : t);
    r = r < l + 1 ? l + 1 : (r > s->w ? s->w : r);
    b = b < t + 1 ? t + 1 : (b > s->h ? s->h : b);
    W = (size_t)s->w + 1u;
    return s->sat[(size_t)b * W + (size_t)r] - s->sat[(size_t)t * W + (size_t)r] - s->sat[(size_t)b * W + (size_t)l] +
               s->sat[(size_t)t * W + (size_t)l] ==
           0u;
}

/* an asset's file sampled at (fx, fy) source pixels from the file's corner (the margin included) with a footprint of
 * (ffx, ffy) source pixels; aw x ah the source size the file covers */
static uint32_t asset_px(const PmodAsset *a, const PmodImg *im, int32_t aw, int32_t ah, double fx, double fy,
                         double ffx, double ffy)
{
    double sx = a->e.sx > 0.0 ? a->e.sx : (double)im->w / (double)aw;
    double sy = a->e.sy > 0.0 ? a->e.sy : (double)im->h / (double)ah;
    return sample(im->px, im->w, im->h, fx * sx, fy * sy, ffx * sx, ffy * sy);
}

static uint32_t luma(uint32_t c)
{
    return (((c >> 16) & 255u) * 77u + ((c >> 8) & 255u) * 150u + (c & 255u) * 29u) >> 8;
}

/* MODERN-15: the pixel being composed read palette entry ix (-1: an entry not known here) */
static void pal_note(int32_t ix)
{
    g_px_gm |= ix < 0 || ix > 255 ? 0xFFFFFFFFu : 1u << ((uint32_t)ix >> 3);
    if (ix < 0 || ix > 255 || (g_px_pal == 1 && g_px_ix != ix)) {
        g_px_pal = 2;
    } else if (g_px_pal == 0) {
        g_px_pal = 1;
        g_px_ix = ix;
    }
}

/* design 6: the asset's luminance times the civ colour, weighted by m (0..255); alpha kept (the caller notes the
 * colour's palette entry, pal_note) */
static uint32_t tint(uint32_t art, uint32_t civ, uint32_t m)
{
    uint32_t lum = (((art >> 16) & 255u) * 77u + ((art >> 8) & 255u) * 150u + (art & 255u) * 29u) >> 8;
    uint32_t r = (((civ >> 16) & 255u) * lum + 127u) / 255u;
    uint32_t g = (((civ >> 8) & 255u) * lum + 127u) / 255u;
    uint32_t b = ((civ & 255u) * lum + 127u) / 255u;
    r = (r * m + ((art >> 16) & 255u) * (255u - m) + 127u) / 255u;
    g = (g * m + ((art >> 8) & 255u) * (255u - m) + 127u) / 255u;
    b = (b * m + (art & 255u) * (255u - m) + 127u) / 255u;
    return (art & 0xFF000000u) | (r << 16) | (g << 8) | b;
}

/* MODERN-32 (the user's report of 2026-11-06 UTC: "I cannot distinguish difference between idle unit and sentry unit
 * in the city view, and representation of sentry unit on map somewhat malformed"): the core draws a sentried unit
 * with its civ's colours greyed (DrawUnitAt 1110:10DB..114C); Modern draws the whole figure, its tint mask taking that
 * grey, desaturated by SENTRY_GREY/256 towards its luminance and dimmed to SENTRY_DIM/256, its alpha (and outline)
 * kept: the map's instance (inst_art, the claims, the zoom layer) and the city window's card (pmsk.c) alike.  Linear in
 * the colour channels, so the same for premultiplied art (channels never above alpha) and straight colours. */
#define SENTRY_GREY 216u
#define SENTRY_DIM 190u
uint32_t pmod_sentry_look(uint32_t c)
{
    uint32_t r = (c >> 16) & 255u;
    uint32_t g = (c >> 8) & 255u;
    uint32_t b = c & 255u;
    uint32_t l = (r * 77u + g * 150u + b * 29u) >> 8;
    r = (r * (256u - SENTRY_GREY) + l * SENTRY_GREY) >> 8;
    g = (g * (256u - SENTRY_GREY) + l * SENTRY_GREY) >> 8;
    b = (b * (256u - SENTRY_GREY) + l * SENTRY_GREY) >> 8;
    r = (r * SENTRY_DIM + 128u) >> 8;
    g = (g * SENTRY_DIM + 128u) >> 8;
    b = (b * SENTRY_DIM + 128u) >> 8;
    return (c & 0xFF000000u) | (r << 16) | (g << 8) | b;
}

/* MODERN-31 (B3, the user's report of 2026-11-06 UTC: "(previously removed) windows city mask is being drawn on the
 * city icons on the map"): the Modern city (pic 200's city at 386, 226) carries a grey number plate, its tint mask,
 * made for the tribe-colour box that MODERN-17 took off the map.  Without the box the plate drew grey (no instance
 * colour) between the size number's digits.  It is not drawn: the city's art is sampled as sample() does, each image
 * pixel weighted by 1 - its mask grown by PLATE_GROW image pixels (the plate's dark outline and its shadow go with it;
 * the mask's pixel at the same place of its own size), so no plate pixel reaches the pixels around it either; the
 * square's terrain and the size number show there.  A sample that reads no masked pixel is sample()'s own. */
#define PLATE_GROW 4
static int plate_cut(const PmodAsset *a)
{
    return a->pic == 200 && a->x == 386 && a->y == 226 && a->e.tint >= 0;
}

/* the mask's red grown by PLATE_GROW pixels each way (the largest within the square around each pixel) and the
 * rectangle of its pixels not 0 (g_pg_l .. g_pg_r - 1, g_pg_t .. g_pg_b - 1), of the pack's file g_pg_fi (its size
 * g_pg_w x g_pg_h).  Made once per pack (pmod_comp_reset and memo_free forget it): before the frames' images are
 * fetched (to fetch the mask the cache may free others) and before a compose's bands (par_begin, plate_prep); never
 * changed while bands run, so read without a lock once made (g_pg_ok; MSVC's volatile orders it). */
static uint8_t *g_pg;
static size_t g_pg_cap;
static volatile int32_t g_pg_ok;
static int32_t g_pg_fi = -1;
static int32_t g_pg_w, g_pg_h;
static int32_t g_pg_l, g_pg_t, g_pg_r, g_pg_b;
/* city asset a's grown mask, made when it is not (under PM_LK_CUT while bands run); NULL: none (no image, no memory:
 * the city drawn as before MODERN-31) */
static const uint8_t *plate_mask(const PmodAsset *a)
{
    const uint8_t *r;
    PmodImg tm;
    if (g_pg_ok && g_pg_fi == a->e.tint) {
        return g_pg;
    }
    if (pmod_img_get(a->e.tint, &tm) != 0 || tm.w <= 0 || tm.h <= 0) {
        return NULL;
    }
    if (pmod_par) {
        host_par_lock(PM_LK_CUT);
    }
    if (!(g_pg_ok && g_pg_fi == a->e.tint)) {
        size_t n = (size_t)tm.w * (size_t)tm.h;
        g_pg_ok = 0;
        if (n * 2u > g_pg_cap) {
            host_free(g_pg);
            g_pg = (uint8_t *)host_alloc(n * 2u);
            g_pg_cap = g_pg != NULL ? n * 2u : 0u;
        }
        if (g_pg != NULL) {
            uint8_t *t = g_pg + n;              /* the rows' pass, then the columns' into the first half */
            int32_t x;
            int32_t y;
            g_pg_l = tm.w;
            g_pg_t = tm.h;
            g_pg_r = 0;
            g_pg_b = 0;
            for (y = 0; y < tm.h; y++) {
                for (x = 0; x < tm.w; x++) {
                    uint32_t m = 0u;
                    int32_t i;
                    for (i = x - PLATE_GROW; i <= x + PLATE_GROW; i++) {
                        uint32_t v;
                        if (i < 0 || i >= tm.w) {
                            continue;
                        }
                        v = tm.px[(size_t)y * (size_t)tm.w + (size_t)i] >> 16 & 255u;
                        m = v > m ? v : m;
                    }
                    t[(size_t)y * (size_t)tm.w + (size_t)x] = (uint8_t)m;
                }
            }
            for (y = 0; y < tm.h; y++) {
                for (x = 0; x < tm.w; x++) {
                    uint8_t m = 0u;
                    int32_t j;
                    for (j = y - PLATE_GROW; j <= y + PLATE_GROW; j++) {
                        if (j >= 0 && j < tm.h && t[(size_t)j * (size_t)tm.w + (size_t)x] > m) {
                            m = t[(size_t)j * (size_t)tm.w + (size_t)x];
                        }
                    }
                    g_pg[(size_t)y * (size_t)tm.w + (size_t)x] = m;
                    if (m != 0u) {
                        g_pg_l = x < g_pg_l ? x : g_pg_l;
                        g_pg_t = y < g_pg_t ? y : g_pg_t;
                        g_pg_r = x + 1 > g_pg_r ? x + 1 : g_pg_r;
                        g_pg_b = y + 1 > g_pg_b ? y + 1 : g_pg_b;
                    }
                }
            }
            g_pg_fi = a->e.tint;
            g_pg_w = tm.w;
            g_pg_h = tm.h;
            g_pg_ok = 1;
        }
    }
    r = g_pg_ok && g_pg_fi == a->e.tint ? g_pg : NULL;
    if (pmod_par) {
        host_par_unlock(PM_LK_CUT);
    }
    return r;
}
/* before a compose's bands: the pack's city plate's grown mask (none yet: made) */
static void plate_prep(const PmodPack *pk)
{
    int32_t i;
    if (g_pg_ok) {
        return;
    }
    for (i = 0; i < pk->nassets; i++) {
        if (plate_cut(&pk->assets[i])) {
            (void)plate_mask(&pk->assets[i]);
            return;
        }
    }
}
/* image px (w x h) sampled as sample() does, each pixel weighted by 1 - gm's (plate_mask's) at the same place of its
 * own size; a sample whose image pixels all miss gm's rectangle is sample()'s */
static int32_t cut_x0(double b)
{
    return (int32_t)(b < 0.0 ? b - 1.0 : b);   /* bil's first pixel (monotonic in b) */
}
static uint32_t sample_cut(const uint32_t *px, int32_t w, int32_t h, const uint8_t *gm, double x, double y, double fx,
                           double fy)
{
    int nx = fx > 1.5 ? (fx > 4.0 ? 4 : (int)(fx + 0.5)) : 1;
    int ny = fy > 1.5 ? (fy > 4.0 ? 4 : (int)(fy + 0.5)) : 1;
    double s[4] = {0.0, 0.0, 0.0, 0.0};     /* alpha and the colour, each image pixel's by what is kept of it */
    double kw = 0.0;
    uint32_t any = 0u;
    uint32_t c;
    int same = g_pg_w == w && g_pg_h == h;
    int i;
    int j;
    int k;
    {
        /* the image pixels the taps read: bil's around the first and the last tap of each axis, clamped as bil does;
         * their mask pixels (a monotonic map) outside gm's rectangle are all 0 */
        int32_t xa = cut_x0(x + fx * (0.5 / nx - 0.5) - 0.5);
        int32_t xb = cut_x0(x + fx * ((nx - 0.5) / nx - 0.5) - 0.5) + 1;
        int32_t ya = cut_x0(y + fy * (0.5 / ny - 0.5) - 0.5);
        int32_t yb = cut_x0(y + fy * ((ny - 0.5) / ny - 0.5) - 0.5) + 1;
        xa = xa < 0 ? 0 : (xa >= w ? w - 1 : xa);
        xb = xb < 0 ? 0 : (xb >= w ? w - 1 : xb);
        ya = ya < 0 ? 0 : (ya >= h ? h - 1 : ya);
        yb = yb < 0 ? 0 : (yb >= h ? h - 1 : yb);
        if (!same) {
            xa = (int32_t)((int64_t)xa * g_pg_w / w);
            xb = (int32_t)((int64_t)xb * g_pg_w / w);
            ya = (int32_t)((int64_t)ya * g_pg_h / h);
            yb = (int32_t)((int64_t)yb * g_pg_h / h);
        }
        if (xb < g_pg_l || xa >= g_pg_r || yb < g_pg_t || ya >= g_pg_b) {
            return sample(px, w, h, x, y, fx, fy);
        }
    }
    for (j = 0; j < ny; j++) {
        for (i = 0; i < nx; i++) {
            /* sample's tap and bil's four pixels around it */
            double bx = x + fx * ((i + 0.5) / nx - 0.5) - 0.5;
            double by = y + fy * ((j + 0.5) / ny - 0.5) - 0.5;
            int32_t x0 = cut_x0(bx);
            int32_t y0 = cut_x0(by);
            double ax = bx - (double)x0;
            double ay = by - (double)y0;
            for (k = 0; k < 4; k++) {
                int32_t xx = x0 + (k & 1);
                int32_t yy = y0 + (k >> 1);
                uint32_t t;
                uint32_t m;
                double kp;
                xx = xx < 0 ? 0 : (xx >= w ? w - 1 : xx);
                yy = yy < 0 ? 0 : (yy >= h ? h - 1 : yy);
                t = px[(size_t)yy * (size_t)w + (size_t)xx];
                m = same ? gm[(size_t)yy * (size_t)w + (size_t)xx]
                         : gm[(size_t)((int64_t)yy * g_pg_h / h) * (size_t)g_pg_w + (size_t)((int64_t)xx * g_pg_w / w)];
                any |= m;
                kp = ((k & 1) ? ax : 1.0 - ax) * ((k >> 1) ? ay : 1.0 - ay) * (double)(255u - m) / 255.0;
                s[0] += kp * (double)(t >> 24);
                s[1] += kp * (double)((t >> 16) & 255u);
                s[2] += kp * (double)((t >> 8) & 255u);
                s[3] += kp * (double)(t & 255u);
                kw += kp;
            }
        }
    }
    if (any == 0u) {
        return sample(px, w, h, x, y, fx, fy);
    }
    c = (uint32_t)(s[0] / (nx * ny) + 0.5) << 24;
    if (kw > 0.0) {
        for (k = 1; k < 4; k++) {
            uint32_t v = (uint32_t)(s[k] / kw + 0.5);
            c |= (v > 255u ? 255u : v) << (24 - 8 * k);
        }
    }
    return c;
}
/* asset_px of the city without its plate (gm: plate_mask's) */
static uint32_t asset_cut(const PmodAsset *a, const PmodImg *im, const uint8_t *gm, int32_t aw, int32_t ah, double fx,
                          double fy, double ffx, double ffy)
{
    double sx = a->e.sx > 0.0 ? a->e.sx : (double)im->w / (double)aw;
    double sy = a->e.sy > 0.0 ? a->e.sy : (double)im->h / (double)ah;
    return sample_cut(im->px, im->w, im->h, gm, fx * sx, fy * sy, ffx * sx, ffy * sy);
}

/* ---- MODERN-03c: for pmod_ui.c ----------------------------------------------------------------------------- */
uint32_t pmod_sample(const uint32_t *px, int32_t w, int32_t h, double x, double y, double fx, double fy)
{
    return sample(px, w, h, x, y, fx, fy);
}

uint32_t pmod_sample_file(int32_t fi, int32_t w, int32_t h, const uint32_t *px, double x, double y, double fx,
                          double fy)
{
    double m = fx > fy ? fx : fy;
    int l = 0;
    PmodImg lv;
    while (m > 1.5 && l + 1 < PMOD_LEVELS) {
        m *= 0.5;
        l++;
    }
    if (l > 0 && w > 0 && h > 0 && pmod_img_level(fi, l, &lv) == 0 && lv.w > 0 && lv.h > 0) {
        double kx = (double)lv.w / (double)w;
        double ky = (double)lv.h / (double)h;
        return sample(lv.px, lv.w, lv.h, x * kx, y * ky, fx * kx, fy * ky);
    }
    if (l > 0 && pmod_img_get(fi, &lv) == 0) {
        px = lv.px;                             /* making the level may have evicted the caller's pixels */
    }
    return sample(px, w, h, x, y, fx, fy);
}

uint32_t pmod_mirror_gen(void)
{
    return g_mgen;
}

static uint32_t g_mseq;             /* MODERN-27: any change of the mirror (pmod_mirror_seq) */

uint32_t pmod_mirror_seq(void)
{
    return g_mseq;
}

/* MODERN-27 (pmod.h) */
int pmod_view_ahead(void)
{
#if CIV_OBSERVER
    return g_mv_ok && (pmap_g.view.xv != g_mvx || pmap_g.view.yv != g_mvy);
#else
    return 0;
#endif
}

void pmod_mirror_dims(int32_t *w, int32_t *h)
{
    *w = M.w;
    *h = M.h;
}

uint64_t pmod_now_ms(void)
{
    return g_now_ms;
}

void pmod_anim_note(int32_t hx, int32_t hy, uint64_t next)
{
    anim_note(hx, hy, next);
}

uint64_t pmod_next_boundary(const PmodFrames *fr, uint64_t t)
{
    return next_boundary(fr, t);
}

/* ---- one claim's art ------------------------------------------------------------------------------------------ */
typedef struct Px {
    int32_t sx, sy;                 /* the screen pixel */
    uint32_t u, v;                  /* the fraction in it, 1/65536 */
    double fpx, fpy;                /* logical pixels per host pixel */
    int32_t hx, hy;
    uint32_t civ;                   /* the pixel's palette RGB (the tint) */
    int16_t civ_i1;                 /* MODERN-15: civ's palette entry + 1 (0: not known) */
    int subst;
    /* the zoom layer (pmod_map_sprite): the world pixel and the layer's reader of other world pixels, which finds a
     * sprite's civ colour (NULL on the screen, where the instances give it) */
    PmodWorldAt wat;
    int64_t wx, wy;
} Px;
static void pal_note_civ(const Px *p);   /* MODERN-22 */
/* MODERN-17: cities on the Modern map without their tribe-colour box (defined with the map layer below) */
static int city_in(const Px *p);
static int city_screen(const PmodPack *pk, uint32_t w, const Px *p, uint32_t *out);
static int city_under_at(int32_t sx, int32_t sy, const Px *p, uint32_t *rgb);
static int label_ink(int32_t sx, int32_t sy, uint8_t ix, uint32_t *rgb);
static void csm_take(void);         /* the city window's map (inside the observer's guard) */
static int csm_apart(int32_t ax, int32_t ay, int32_t bx, int32_t by);  /* MODERN-47 */
/* MODERN-47 (the lead's decision of 2026-11-09 UTC, after the user's "every unit is seen with a rectangle around them
 * from the city window, that rectangle shall not present"): the walls the core draws over a fortified unit (DrawUnitAt
 * 1110:0FF6: DrawMapSprite 0x1D, pic200's city-walls frame at 418, 226; the pack's pic200/city/city_walls, whose art
 * shows at the classic frame's pixels off the map: corner brackets round the unit) are not drawn in the city window:
 * fw_hide (inside the observer's guard) says so for a claim of the walls asset g_fw_ai at screen pixel (sx, sy) whose
 * walls lie round a unit's figure (uw: the word at the walls' middle, fw_mid; the frame reaches a pixel past the
 * unit's classic box, over the window's ground).  The overlay writes an 'F' there instead (pmsk.c); the map keeps its
 * walls.  g_fw_ai: the pack's walls asset, -1 none (taken at the core's present, fw_take) */
static int32_t g_fw_ai = -1;
static int fw_hide(const PmodPack *pk, int32_t sx, int32_t sy, uint32_t uw);
static uint32_t fw_mid(const PmodPack *pk, int32_t ai, uint32_t w, int32_t sx, int32_t sy);
static void ring_take(void);        /* MODERN-18 (D4): the active unit's ring (inside the observer's guard) */
/* MODERN-31: the map squares under units (cvsq_build) and a map square's terrain (defined with the map layer below) */
static int g_ncvsq;                 /* the squares cvsq_build found covered */
static void cvsq_build(const PmodPack *pk);
static void crd_build(const PmodPack *pk);
static void lab_scan(void);
/* MODERN-55: a screen pixel near an extra city name's Modern glyphs (lab_zone) and that name's ink over it (lab_ink);
 * g_lab_any: some city of the view has a name the core did not draw (lab_scan); LZ_MAX: a row's pixels near them */
#define LZ_MAX 2048
static int g_lab_any;
static int lab_zone(int32_t sx, int32_t sy, uint32_t w, int *ci, int32_t *lx, int32_t *ly);
static uint32_t lab_ink(const PmodPack *pk, int ci, int32_t lx, int32_t ly, uint32_t u, uint32_t v, double fp,
                        uint32_t base);
static int sq_terrain(const Px *p, uint32_t *c);
static int sq_under(const PmodPack *pk, uint32_t w, uint32_t bw, const Px *p, uint32_t *under);
/* MODERN-50 (the user's report of 2026-11-13, New York's city map): the city window's map box (DrawCityMapTile
 * 1030:90A8) copies each square of the map at 3/4 (SetTileScale 3, 4: 32 source pixels in 24): every picture claim
 * there but the city screen's own 1:1 icons (pic200 icon assets: the worked squares' food, shields and trade) takes
 * the step 4/3 (csm_scaled; step_frac measured short runs, a thin rail's diagonal, as integer steps 1 or 2: the
 * oversized, detached rail strips over the sea squares); a translucent icon claim there has its square's under
 * (csm_under: the square's terrain and every instance over it but the icon's), and the square's tile placements are
 * instances (csq_build) even where the icons hide all their claims */
static int csm_scaled(const PmodAsset *a, int32_t sx, int32_t sy);
static int csm_under(const PmodPack *pk, uint32_t w, const Px *p, uint32_t *under);
static void csq_build(const PmodPack *pk);
static int screen_special(const Px *p, uint32_t with, uint32_t *base, uint32_t *sp);

static int inst_civ(const PmodAsset *a, int32_t ai, uint32_t w, const Px *p, uint32_t *civ, int *grey);

static uint32_t word_at(int32_t x, int32_t y)
{
    return x >= 0 && y >= 0 && x < M.w && y < M.h && M.top != NULL ? M.top[(size_t)y * (size_t)M.w + (size_t)x]
                                                                       : W16_PROV_NONE;
}

uint32_t pmod_mirror_word(int32_t x, int32_t y)
{
    return word_at(x, y);
}

uint8_t pmod_mirror_index(int32_t x, int32_t y)
{
    return x >= 0 && y >= 0 && x < M.w && y < M.h && M.idx != NULL ? M.idx[(size_t)y * (size_t)M.w + (size_t)x] : 0u;
}

/* MODERN-44: the zoom layer read the mirror while it was not valid (no words: its kept pixels may lack the sprites);
 * every reader writes the same 1 (the put's bands among them) */
static volatile int g_minv_read;

uint32_t pmod_mirror_word_at(int32_t x, int32_t y)
{
    if (!M.valid) {
        g_minv_read = 1;
        return W16_PROV_NONE;
    }
    return word_at(x, y);
}

uint32_t pmod_mirror_below_at(int32_t x, int32_t y)
{
    if (!M.valid) {
        g_minv_read = 1;
        return W16_PROV_NONE;
    }
    return x >= 0 && y >= 0 && x < M.w && y < M.h && M.below != NULL ? M.below[(size_t)y * (size_t)M.w + (size_t)x]
                                                                     : W16_PROV_NONE;
}

/* MODERN-44: the mirror valid again (pmod_on_core_present, pmod_sync): what the zoom layer put from it while it was
 * not (without the words of the core's view) is forgotten (the epoch) and the layer put whole at its next publishing
 * overlay; nothing when the layer read nothing meanwhile */
static void mirror_revalid(void)
{
    if (!g_minv_read) {
        return;
    }
    g_minv_read = 0;
    g_map_epoch++;
    if (ptrace_on) {
        ptrace_note("mrval", (int32_t)g_map_epoch, M.w, M.h, 0);
    }
#if CIV_OBSERVER
    pmap_layer_damage_why("zoom layer mirror valid");
    pmap_layer_damage_all(0);
#endif
}

static uint32_t pal_at(int32_t x, int32_t y)
{
    uint8_t ix = M.idx[(size_t)y * (size_t)M.w + (size_t)x];
    pal_note(ix);                           /* MODERN-15 */
    return ((uint32_t)M.rgb[3 * ix] << 16) | ((uint32_t)M.rgb[3 * ix + 1] << 8) | M.rgb[3 * ix + 2];
}

/* the source step of the draw around the screen pixel along x (dx 1) or y (dy 1): the difference of the claimed
 * coordinates of the same source in the next (else previous) pixel, 1 when unknown (design correction 10.6) */
/* MODERN-06: set while a below word is read (stack_under): its draw's step is found among the below plane's words
 * (the top plane there holds the claim over it, often of the same picture: the stacked units of pic200) */
static PM_TLS int g_step_below;

static int32_t step_of(uint32_t w, const Px *p, int dx, int dy)
{
    uint32_t k = w16q_prov_kind(w);
    int s;
    for (s = 1; s >= -1; s -= 2) {
        int32_t nx = p->sx + s * dx;
        int32_t ny = p->sy + s * dy;
        uint32_t n = !g_step_below ? word_at(nx, ny)
                     : nx >= 0 && ny >= 0 && nx < M.w && ny < M.h && M.below != NULL
                         ? M.below[(size_t)ny * (size_t)M.w + (size_t)nx]
                         : W16_PROV_NONE;
        int32_t d;
        if (w16q_prov_kind(n) != k) {
            continue;
        }
        if (k == W16_PROV_PIC) {
            if (w16q_prov_pic_id(n) != w16q_prov_pic_id(w)) {
                continue;
            }
            d = dx ? (int32_t)w16q_prov_pic_x(n) - (int32_t)w16q_prov_pic_x(w)
                   : (int32_t)w16q_prov_pic_y(n) - (int32_t)w16q_prov_pic_y(w);
        } else {
            if (w16q_prov_tile_dict(n) != w16q_prov_tile_dict(w)) {
                continue;
            }
            d = dx ? (int32_t)w16q_prov_tile_x(n) - (int32_t)w16q_prov_tile_x(w)
                   : (int32_t)w16q_prov_tile_y(n) - (int32_t)w16q_prov_tile_y(w);
        }
        d *= s;
        if (d >= 1 && d <= 16) {
            return d;
        }
    }
    return 1;
}

/* MODERN-49 (the user's report of 2026-11-12: "sample save game Nuuk's city view, unit otside the city looks
 * incorrect"): a picture drawn scaled by a fraction (the city window's map box draws its 32 pixel units at 3/4, the
 * source stepping by 1 and 2 pixels in turn) gave each claim its own integer step_of, 1 or 2: one instance at the full
 * 32 pixels from a corner placed for step 1, spilling over the neighbouring squares, and others at half size for
 * step 2 (the second, cut off hull below it).  The step of an instance's claim is now measured along the run of
 * claims of the same asset through the pixel (its source coordinate rising evenly) and snapped to n / d (d <= 4)
 * when the run allows: *den the d, the n returned; a run of equal steps (any integer scale), a magnified drawing (a
 * source pixel repeated) or a run that fits no reduction n / d > 1 keeps step_of's step as before */
static uint32_t step_word(int32_t nx, int32_t ny)
{
    return !g_step_below ? word_at(nx, ny)
           : nx >= 0 && ny >= 0 && nx < M.w && ny < M.h && M.below != NULL ? M.below[(size_t)ny * (size_t)M.w + (size_t)nx]
                                                                           : W16_PROV_NONE;
}

static int32_t step_frac(uint32_t w, const Px *p, const PmodAsset *a, int dx, int dy, int32_t *den)
{
    int32_t st = step_of(w, p, dx, dy);
    int32_t s0 = dx ? (int32_t)w16q_prov_pic_x(w) : (int32_t)w16q_prov_pic_y(w);
    int32_t lo = 0;
    int32_t hi = 0;
    int32_t slo = s0;
    int32_t shi = s0;
    int32_t n;
    int32_t ds;
    int32_t d;
    int even = 1;
    int ne = 0;
    int s;
    *den = 1;
    if (a == NULL || a->w == 0) {
        return st;
    }
    if (csm_scaled(a, p->sx, p->sy)) {
        *den = 3;                               /* MODERN-50: the city window's map box: 3/4 exactly */
        return 4;
    }
    for (s = -1; s <= 1; s += 2) {
        int32_t prev = s0;
        int32_t gap = 0;
        int32_t i;
        for (i = 1; i <= 48; i++) {
            uint32_t q = step_word(p->sx + s * i * dx, p->sy + s * i * dy);
            int32_t qx;
            int32_t qy;
            int32_t sc;
            int32_t e;
            if (w16q_prov_kind(q) != W16_PROV_PIC || w16q_prov_pic_id(q) != w16q_prov_pic_id(w)) {
                if (++gap > 8) {
                    break;
                }
                continue;
            }
            qx = (int32_t)w16q_prov_pic_x(q);
            qy = (int32_t)w16q_prov_pic_y(q);
            if (qx < a->x || qy < a->y || qx >= a->x + a->w || qy >= a->y + a->h) {
                break;                          /* another asset of the sheet */
            }
            sc = dx ? qx : qy;
            e = (sc - prev) * s;
            if (e < 0 || e > 16 * (gap + 1)) {
                break;                          /* another instance */
            }
            if (e == 0) {
                return st;                      /* a magnified drawing: step_of's step, as before */
            }
            if (gap == 0 && e != st) {
                even = 0;
            } else if (gap == 0 && even && ++ne >= 6) {
                return st;                      /* six equal steps: an integer scale */
            }
            gap = 0;
            prev = sc;
            if (s < 0) {
                lo = i;
                slo = sc;
            } else {
                hi = i;
                shi = sc;
            }
        }
    }
    n = lo + hi;
    ds = shi - slo;
    if (even || n < 4 || ds <= 0) {
        return st;
    }
    for (d = 1; d <= 4; d++) {
        int32_t num = (2 * ds * d + n) / (2 * n);   /* round(ds * d / n) */
        int32_t err = num * n - ds * d;          /* (num / d - ds / n) * n * d */
        if (num > d && (err < 0 ? -err : err) < d) {   /* a reduction only (more than one source pixel a step) */
            *den = d;
            return num;
        }
    }
    return st;
}

/* MODERN-49: a claim's instance corner along one axis: screen s, source c, the asset's a0, its step num / den */
static int32_t step_corner(int32_t s, int32_t c, int32_t a0, int32_t num, int32_t den)
{
    int32_t k = (c - a0) * den;
    return den == 1 ? s - (c - a0) / num : s - (k <= 0 ? 0 : (k + num - 1) / num);
}

/* the asset of picture table entry pi holding (x, y), or NULL */
static const PmodAsset *asset_of(const PmodPack *p, const PmodPic *pp, int32_t x, int32_t y, int32_t *ai)
{
    int32_t k;
    if (pp == NULL || (int32_t)pp->id >= p->npic_ids) {
        return NULL;
    }
    for (k = 0; k < p->by_pic_n[pp->id]; k++) {
        int32_t i = p->by_pic[p->by_pic_first[pp->id] + k];
        const PmodAsset *a = &p->assets[i];
        if (a->w == 0 || (x >= a->x && y >= a->y && x < a->x + a->w && y < a->y + a->h)) {
            *ai = i;
            return a;
        }
    }
    return NULL;
}

/* MODERN-15: the sampled art of a picture claim, per (word, draw step, fraction in the screen pixel).  An asset's
 * master is up to 16 times the original's size and a host pixel's footprint is sampled with up to 4 x 4 bilinear taps,
 * a sixth of a microsecond a pixel; the intro's panorama and the menus' pictures show the same claims frame after frame
 * (moved, or composed again), so each is sampled once.  Only an entry of one frame without a tint mask (the tint and a
 * substitution's colour are applied after), on the screen (no world reader), for the screen's footprint per host pixel;
 * forgotten with the pack (pmod_comp_reset), the probes' tables and the footprint.  Entries of a picture row lie side by
 * side (a row of host pixels reads one run of them).  16 bytes an entry, 16 MB, made at the first use. */
#define AC_BITS 20
typedef struct ACache {
    uint32_t w;                     /* the word */
    uint32_t uv;                    /* u << 16 | v */
    uint32_t c;                     /* the sample */
    uint16_t gen;                   /* g_ac_gen when made (0: empty) */
    int8_t stx, sty;
} ACache;
static ACache *g_ac;
static uint16_t g_ac_gen = 1u;
static uint32_t g_ac_pg;
static double g_ac_fpx, g_ac_fpy;

static void ac_forget(void)
{
    if (++g_ac_gen == 0u) {
        g_ac_gen = 1u;
        if (g_ac != NULL) {
            memset(g_ac, 0, ((size_t)1 << AC_BITS) * sizeof(ACache));
        }
    }
}

/* the entry for (w, stx, sty, p's fraction), NULL when p may not use the cache */
static ACache *ac_slot(uint32_t w, int32_t stx, int32_t sty, const Px *p)
{
    uint32_t h;
    if (p->wat != NULL || stx > 127 || sty > 127) {
        return NULL;
    }
    if (pmod_par && (g_ac == NULL || p->fpx != g_ac_fpx || p->fpy != g_ac_fpy || pmod_probe_gen() != g_ac_pg)) {
        return NULL;                        /* MODERN-24: forgotten before the bands only (par_begin) */
    }
    if (p->fpx != g_ac_fpx || p->fpy != g_ac_fpy || pmod_probe_gen() != g_ac_pg) {
        g_ac_fpx = p->fpx;
        g_ac_fpy = p->fpy;
        g_ac_pg = pmod_probe_gen();
        ac_forget();
    }
    if (g_ac == NULL) {
        g_ac = (ACache *)host_alloc(((size_t)1 << AC_BITS) * sizeof(ACache));
        memset(g_ac, 0, ((size_t)1 << AC_BITS) * sizeof(ACache));
    }
    h = (w16q_prov_pic_id(w) * 2654435761u) ^ (w16q_prov_pic_y(w) * 40503u) ^ ((p->v >> 13) * 97u) ^
        ((uint32_t)stx << 20) ^ ((uint32_t)sty << 24);
    h = (h ^ (h >> 15)) * 2246822519u;
    h ^= h >> 13;
    return &g_ac[(h + w16q_prov_pic_x(w) * 8u + (p->u >> 13)) & (((uint32_t)1 << AC_BITS) - 1u)];
}

/* MODERN-15: the sampled art of a one-frame untinted asset drawn at its own size (step 1 x 1), laid out as the asset
 * at the client's resolution: per source pixel of the asset's rectangle the samples at each fraction a client pixel
 * takes in it (the layout's few: a scale of 3 gives 3 x 3).  Exact, as the cache above (the same sample, made once),
 * without its collisions: the intro's panorama moves a pixel a frame and its 640 x 320 claims at 3 x 3 fractions are
 * twice the cache.  Forgotten with the cache's keys and the layout; at most PL_BUDGET bytes, else the cache serves. */
#define PL_BUDGET ((size_t)96 << 20)
#define PL_FRAC 8
typedef struct APlane {
    uint32_t *c;                    /* (y * nv + vi) * (w * nu) + x * nu + ui */
    uint8_t *ok;
    int32_t x0, y0, w, h;           /* the asset's rectangle in the picture (made: w > 0; -1: none to be made) */
} APlane;
typedef struct AplSet {
    APlane *pl;
    int32_t n;                      /* the pack's assets when made */
    size_t bytes;
    double fpx, fpy;
    uint32_t pg;
    int32_t nu, nv;
    uint32_t u[PL_FRAC], v[PL_FRAC];
} AplSet;
static AplSet g_apl;

static void pl_forget(void)
{
    int32_t i;
    for (i = 0; i < g_apl.n; i++) {
        host_free(g_apl.pl[i].c);
        host_free(g_apl.pl[i].ok);
    }
    host_free(g_apl.pl);
    g_apl.pl = NULL;
    g_apl.n = 0;
    g_apl.bytes = 0;
}

/* the period of the fractions of n source pixels over m client pixels (m / gcd), 0 when longer than PL_FRAC */
static int32_t pl_period(int32_t n, int32_t m)
{
    int32_t a = n;
    int32_t b = m;
    while (b != 0) {
        int32_t t = a % b;
        a = b;
        b = t;
    }
    return a > 0 && m / a <= PL_FRAC ? m / a : 0;
}

/* the fractions this compose's client pixels take (pmod_compose): the planes kept while they, the footprint and the
 * probes' tables stay */
static void pl_begin(const PmodPack *pk, const struct PresentLayout *L, double fpx, double fpy)
{
    uint32_t u[PL_FRAC];
    uint32_t v[PL_FRAC];
    int32_t nu = pl_period(L->w, L->sw);
    int32_t nv = pl_period(L->h, L->sh);
    int32_t k;
    memset(u, 0, sizeof u);
    memset(v, 0, sizeof v);
    for (k = 0; k < nu; k++) {
        u[k] = (uint32_t)(((2 * (int64_t)k + 1) * L->w * 32768 / L->sw) & 0xFFFF);  /* as pmod_compose's columns */
    }
    for (k = 0; k < nv; k++) {
        v[k] = (uint32_t)(((2 * (int64_t)k + 1) * L->h * 32768 / L->sh) & 0xFFFF);
    }
    if (g_apl.pl != NULL &&
        (g_apl.n != pk->nassets || fpx != g_apl.fpx || fpy != g_apl.fpy || pmod_probe_gen() != g_apl.pg ||
         nu != g_apl.nu || nv != g_apl.nv || memcmp(u, g_apl.u, (size_t)nu * sizeof(uint32_t)) != 0 ||
         memcmp(v, g_apl.v, (size_t)nv * sizeof(uint32_t)) != 0)) {
        pl_forget();
    }
    g_apl.fpx = fpx;
    g_apl.fpy = fpy;
    g_apl.pg = pmod_probe_gen();
    g_apl.nu = nu;
    g_apl.nv = nv;
    memcpy(g_apl.u, u, sizeof u);
    memcpy(g_apl.v, v, sizeof v);
}

static APlane *pl_make(const PmodAsset *a, int32_t ai, const PmodPic *pp);

/* asset ai's plane (made at its first use), NULL when it has none (the fractions' period too long, the budget).
 * MODERN-24: while the bands run a made plane is found without the lock (its size is set last), else made under it */
static APlane *pl_of(const PmodAsset *a, int32_t ai, const PmodPic *pp)
{
    APlane *pl;
    APlane *const volatile *pv = (APlane *const volatile *)&g_apl.pl;
    if (!pmod_par) {
        return pl_make(a, ai, pp);
    }
    if (g_apl.nu == 0 || g_apl.nv == 0) {
        return NULL;
    }
    if (*pv != NULL && ai >= 0 && ai < g_apl.n) {
        int32_t w = *(const volatile int32_t *)&(*pv)[ai].w;
        if (w != 0) {
            return w > 0 ? &(*pv)[ai] : NULL;
        }
    }
    host_par_lock(PM_LK_PL);
    pl = pl_make(a, ai, pp);
    host_par_unlock(PM_LK_PL);
    return pl;
}

static APlane *pl_make(const PmodAsset *a, int32_t ai, const PmodPic *pp)
{
    APlane *pl;
    if (g_apl.nu == 0 || g_apl.nv == 0) {
        return NULL;
    }
    if (g_apl.pl == NULL) {
        APlane *m;
        g_apl.n = pmod_pack()->nassets;
        m = (APlane *)host_alloc((size_t)g_apl.n * sizeof(APlane));
        memset(m, 0, (size_t)g_apl.n * sizeof(APlane));
        *(APlane *volatile *)&g_apl.pl = m;     /* MODERN-24: filled first */
    }
    if (ai < 0 || ai >= g_apl.n) {
        return NULL;
    }
    pl = &g_apl.pl[ai];
    if (pl->w == 0) {
        size_t ne;
        int32_t w = a->w != 0 ? a->w : pp->w;
        pl->x0 = a->w != 0 ? a->x : 0;
        pl->y0 = a->w != 0 ? a->y : 0;
        pl->h = a->w != 0 ? a->h : pp->h;
        ne = (size_t)(w > 0 ? w : 0) * (size_t)(pl->h > 0 ? pl->h : 0) * (size_t)g_apl.nu * (size_t)g_apl.nv;
        if (w <= 0 || pl->h <= 0 || g_apl.bytes + ne * 5u > PL_BUDGET) {
            *(volatile int32_t *)&pl->w = -1;
            return NULL;
        }
        pl->c = (uint32_t *)host_alloc(ne * sizeof(uint32_t));
        pl->ok = (uint8_t *)host_alloc(ne);
        memset(pl->ok, 0, ne);
        g_apl.bytes += ne * 5u;
        *(volatile int32_t *)&pl->w = w;        /* MODERN-24: made, its size last */
    }
    return pl->w > 0 ? pl : NULL;
}

/* the plane entry of picture pixel (x, y) of asset ai at p, *out NULL when p is not one of a plane's pixels */
static size_t pl_slot(const PmodAsset *a, int32_t ai, const PmodPic *pp, int32_t x, int32_t y, const Px *p,
                      APlane **out)
{
    APlane *pl;
    int32_t ui;
    int32_t vi;
    *out = NULL;
    if (p->wat != NULL || p->fpx != g_apl.fpx || p->fpy != g_apl.fpy) {
        return 0;
    }
    for (ui = 0; ui < g_apl.nu && g_apl.u[ui] != p->u; ui++) {
    }
    for (vi = 0; vi < g_apl.nv && g_apl.v[vi] != p->v; vi++) {
    }
    if (ui == g_apl.nu || vi == g_apl.nv || (pl = pl_of(a, ai, pp)) == NULL || x < pl->x0 || y < pl->y0 ||
        x >= pl->x0 + pl->w || y >= pl->y0 + pl->h) {
        return 0;
    }
    *out = pl;
    return ((size_t)(y - pl->y0) * (size_t)g_apl.nv + (size_t)vi) * ((size_t)pl->w * (size_t)g_apl.nu) +
           (size_t)(x - pl->x0) * (size_t)g_apl.nu + (size_t)ui;
}

/* MODERN-15: a picture claim's entry and draw step, kept for the next host pixel of the same screen pixel (the same
 * word there, the mirror and the probes' tables unchanged) */
static PM_TLS struct {
    uint32_t w;
    int32_t sx, sy;
    int below;
    const PmodPack *pk;
    uint32_t mgen, pg;
    const PmodPic *pp;
    const PmodAsset *a;
    int32_t ai, stx, sty;
} g_aoc = {0u, -1, -1, 0, NULL, 0u, 0u, NULL, NULL, -1, 1, 1};

/* a picture word's asset (NULL: none), its picture entry, asset index and draw step at p */
static const PmodAsset *pic_claim(const PmodPack *pk, uint32_t w, const Px *p, const PmodPic **pp, int32_t *ai,
                                  int32_t *stx, int32_t *sty)
{
    const PmodAsset *a;
    if (!g_nocache && p->wat == NULL && w == g_aoc.w && p->sx == g_aoc.sx && p->sy == g_aoc.sy &&
        g_aoc.below == g_step_below && g_aoc.pk == pk && g_aoc.mgen == g_mgen && g_aoc.pg == pmod_probe_gen()) {
        *pp = g_aoc.pp;                         /* MODERN-15: the claim of the host pixel before */
        *ai = g_aoc.ai;
        *stx = g_aoc.stx;
        *sty = g_aoc.sty;
        return g_aoc.a;
    }
    *ai = -1;
    *pp = pmod_pic(w16q_prov_pic_id(w));
    a = asset_of(pk, *pp, (int32_t)w16q_prov_pic_x(w), (int32_t)w16q_prov_pic_y(w), ai);
    *stx = a != NULL ? step_of(w, p, 1, 0) : 1;
    *sty = a != NULL ? step_of(w, p, 0, 1) : 1;
    if (p->wat == NULL) {
        g_aoc.w = w;
        g_aoc.sx = p->sx;
        g_aoc.sy = p->sy;
        g_aoc.below = g_step_below;
        g_aoc.pk = pk;
        g_aoc.mgen = g_mgen;
        g_aoc.pg = pmod_probe_gen();
        g_aoc.pp = *pp;
        g_aoc.a = a;
        g_aoc.ai = *ai;
        g_aoc.stx = *stx;
        g_aoc.sty = *sty;
    }
    return a;
}

/* the art (ARGB) a word claims at p, 0 with *ok 0 when it has none; *blend the entry's */
static uint32_t art_of(const PmodPack *pk, uint32_t w, const Px *p, int *ok, int *blend)
{
    uint32_t k = w16q_prov_kind(w);
    *ok = 0;
    *blend = PMOD_BLEND_NORMAL;
    if (k == W16_PROV_PIC) {
        const PmodPic *pp;
        int32_t x = (int32_t)w16q_prov_pic_x(w);
        int32_t y = (int32_t)w16q_prov_pic_y(w);
        int32_t ai;
        const PmodAsset *a;
        PmodImg im;
        PmodImg im1;
        uint32_t w256;
        int32_t aw;
        int32_t ah;
        int32_t stx;
        int32_t sty;
        double sx;
        double sy;
        double fx;
        double fy;
        uint32_t c;
        uint64_t first = 0u;
        ACache *ac = NULL;
        APlane *pl = NULL;
        size_t pi = 0;
        int tu;
        int cut;
        const uint8_t *cutm;
        a = pic_claim(pk, w, p, &pp, &ai, &stx, &sty);
        if (a == NULL) {
            return 0u;
        }
        if (ai == g_fw_ai && ai >= 0 && p->wat == NULL && fw_hide(pk, p->sx, p->sy, fw_mid(pk, ai, w, p->sx, p->sy))) {
            *ok = 1;                            /* MODERN-47: the walls over a fortified unit in the city window, */
            return 0u;                          /* wholly transparent: the unit and the ground under it show */
        }
        if (a->e.fr.once && g_first != NULL && ai < g_nfirst) {
            if (g_first[ai] == 0u) {
                g_first[ai] = g_now_ms + 1u;
            }
            first = g_first[ai] - 1u;
        }
        if (!g_nocache && a->e.fr.n <= 1 && a->e.tint < 0) {
            /* MODERN-15: sampled before? */
            if (stx == 1 && sty == 1) {
                pi = pl_slot(a, ai, pp, x, y, p, &pl);
            }
            if (pl == NULL) {
                ac = ac_slot(w, stx, sty, p);
            }
            int hit;
            if (ac != NULL && pmod_par) {
                host_par_lock(PM_LK_AC + (int)((size_t)(ac - g_ac) & (PM_LK_AC_N - 1)));   /* MODERN-24 */
            }
            hit = (pl != NULL && ((const volatile uint8_t *)pl->ok)[pi]) ||
                  (ac != NULL && ac->gen == g_ac_gen && ac->w == w && ac->uv == (p->u << 16 | p->v) &&
                   ac->stx == stx && ac->sty == sty);
            c = !hit ? 0u : pl != NULL ? pl->c[pi] : ac->c;
            if (ac != NULL && pmod_par) {
                host_par_unlock(PM_LK_AC + (int)((size_t)(ac - g_ac) & (PM_LK_AC_N - 1)));
            }
            if (hit) {
                if (p->subst) {
                    pal_note(p->civ_i1 - 1);    /* MODERN-15 */
                    c = tint(c, p->civ, 255u);
                    if (p->subst == 2) {
                        c = pmod_sentry_look(c);    /* MODERN-32 */
                    }
                }
                *blend = a->e.blend;
                *ok = 1;
                return c;
            }
        }
        tu = pmod_time_used;                   /* MODERN-22: before the frames are asked for */
        cutm = plate_cut(a) ? plate_mask(a) : NULL;    /* MODERN-31: before the frames (the cache keeps the latest
                                                         * fetched) */
        cut = cutm != NULL;
        if (entry_imgs(&a->e, first, &im, &im1, &w256) != 0) {
            return 0u;
        }
        aw = (a->w != 0 ? a->w : pp->w) + 2 * a->overflow;   /* the file covers the margin too */
        ah = (a->h != 0 ? a->h : pp->h) + 2 * a->overflow;
        sx = a->e.sx > 0.0 ? a->e.sx : (double)im.w / (double)aw;
        sy = a->e.sy > 0.0 ? a->e.sy : (double)im.h / (double)ah;
        x += a->overflow;                      /* from here, file coordinates over the scale */
        y += a->overflow;
        fx = (double)(x - a->x) + (double)p->u / 65536.0 * stx;
        fy = (double)(y - a->y) + (double)p->v / 65536.0 * sty;
        c = cut ? asset_cut(a, &im, cutm, aw, ah, fx, fy, p->fpx * stx, p->fpy * sty)
                : asset_px(a, &im, aw, ah, fx, fy, p->fpx * stx, p->fpy * sty);
        if (w256 != 0u) {
            /* MODERN-06: `interpolate` cross-fades the frame into the next */
            c = lerp_pm(c,
                        cut ? asset_cut(a, &im1, cutm, aw, ah, fx, fy, p->fpx * stx, p->fpy * sty)
                            : asset_px(a, &im1, aw, ah, fx, fy, p->fpx * stx, p->fpy * sty),
                        w256);
        }
        if (pl != NULL) {
            pl->c[pi] = c;                      /* MODERN-15 */
            ((volatile uint8_t *)pl->ok)[pi] = 1u;   /* MODERN-24: after its sample (the same from any band) */
        } else if (ac != NULL) {
            if (pmod_par) {
                host_par_lock(PM_LK_AC + (int)((size_t)(ac - g_ac) & (PM_LK_AC_N - 1)));   /* MODERN-24 */
            }
            ac->w = w;                          /* MODERN-15 */
            ac->uv = p->u << 16 | p->v;
            ac->c = c;
            ac->gen = g_ac_gen;
            ac->stx = (int8_t)stx;
            ac->sty = (int8_t)sty;
            if (pmod_par) {
                host_par_unlock(PM_LK_AC + (int)((size_t)(ac - g_ac) & (PM_LK_AC_N - 1)));
            }
        }
        if (cut) {
            /* MODERN-31: the mask is the plate, not drawn */
        } else if (a->e.tint >= 0) {
            /* MODERN-06 (design correction 10.17): the mask's civ-colour parts take the colour of the whole drawn
             * instance, not of this pixel: the Modern ring lies where the classic shape shows terrain or its own
             * black, so a per-pixel colour left it untinted (the Egyptian Settlers' pale ring) */
            uint32_t civ;
            int grey = 0;
            PmodImg tm;
            if (inst_civ(a, ai, w, p, &civ, &grey) && pmod_img_get(a->e.tint, &tm) == 0) {
                uint32_t m = sample(tm.px, tm.w, tm.h, fx * sx, fy * sy, 1.0, 1.0) >> 16 & 255u;
                if (m != 0u) {
                    pal_note_civ(p);            /* MODERN-15: an instance's brightest */
                    c = tint(c, civ, m);
                }
            }
            if (grey) {
                c = pmod_sentry_look(c);        /* MODERN-32: the instance's, as inst_art */
            }
        } else if (p->subst) {
            pal_note(p->civ_i1 - 1);            /* MODERN-15 */
            c = tint(c, p->civ, 255u);          /* no mask: wholly, by the colour the pixel shows */
            if (p->subst == 2) {
                c = pmod_sentry_look(c);        /* MODERN-32 */
            }
        }
        if (a->e.fr.n > 1 && still_at(&a->e, fx * sx, fy * sy, p->fpx * stx * sx, p->fpy * sty * sy, 0)) {
            pmod_time_used = tu;                /* MODERN-22: the frames are alike where it reads */
        } else if (a->e.fr.n > 1) {
            anim_note(p->hx, p->hy, a->e.fr.once ? (g_now_ms - first < a->e.fr.end_ms[a->e.fr.n - 1]
                                                       ? next_boundary(&a->e.fr, g_now_ms - first) + first
                                                       : UINT64_MAX)
                                                 : next_boundary(&a->e.fr, g_now_ms));
        }
        *blend = a->e.blend;
        *ok = 1;
        return c;
    }
    if (k == W16_PROV_TILE) {
        const PmodTile *t = pmod_tile(w16q_prov_tile_dict(w));
        int32_t x = (int32_t)w16q_prov_tile_x(w);
        int32_t y = (int32_t)w16q_prov_tile_y(w);
        uint32_t c = 0u;
        int32_t stx;
        int32_t sty;
        int32_t o;
        uint64_t next = UINT64_MAX;
        PmodImg im;
        if (t == NULL || !t->bare_ok || !t->terrain_px[y * 32 + x]) {
            return 0u;                          /* not bare terrain: the core's pixel */
        }
        stx = step_of(w, p, 1, 0);
        sty = step_of(w, p, 0, 1);
        for (o = 0; o < pk->terrain.nover; o++) {
            const PmodOverride *ov = &pk->terrain.over[o];
            if (ov->key == t->key && (ov->terrain < 0 || ov->terrain == t->terrain) &&
                pmod_img_get(pmod_frame_at(&ov->e.fr, ov->e.file, g_now_ms, 0u), &im) == 0) {
                *ok = 1;
                *blend = ov->e.blend;
                if (ov->e.fr.n > 1) {
                    anim_note(p->hx, p->hy, next_boundary(&ov->e.fr, g_now_ms));
                }
                return sample(im.px, im.w, im.h, ((double)x + (double)p->u / 65536.0 * stx) * im.w / 32.0,
                              ((double)y + (double)p->v / 65536.0 * sty) * im.h / 32.0,
                              p->fpx * stx * im.w / 32.0, p->fpy * sty * im.h / 32.0);
            }
        }
        if (!terrain_art(t->bare_key, t->terrain, (double)x + (double)p->u / 65536.0 * stx,
                         (double)y + (double)p->v / 65536.0 * sty, p->fpx * stx, p->fpy * sty, &c, &next)) {
            return 0u;
        }
        if (next != UINT64_MAX && !g_no_anim) {
            g_pa.valid = 1;                     /* MODERN-06: the compose notes it (fast or composed again) */
            g_pa.key = t->bare_key;
            g_pa.ter = t->terrain;
            g_pa.x = (double)x + (double)p->u / 65536.0 * stx;
            g_pa.y = (double)y + (double)p->v / 65536.0 * sty;
            g_pa.fx = p->fpx * stx;
            g_pa.fy = p->fpy * sty;
            g_pa.next = next;
        }
        *ok = 1;
        return c;
    }
    if (k == W16_PROV_MATERIAL) {
        int32_t mi = pk->material_of[w16q_prov_material_index(w)];
        const PmodMaterial *m;
        PmodImg im;
        double s;
        double tx;
        double ty;
        int32_t f;
        uint32_t c;
        if (mi < 0) {
            return 0u;
        }
        m = &pk->materials[mi];
        g_px_pos = 1;                           /* MODERN-27: its texture at the client pixel */
        f = pmod_frame_at(&m->e.fr, m->e.file, g_now_ms, 0u);
        if (pmod_img_get(f, &im) != 0) {
            return 0u;
        }
        s = m->e.sx > 0.0 ? m->e.sx * p->fpx : 1.0;   /* texture pixels per host pixel */
        tx = (double)p->hx * s;
        ty = (double)p->hy * (m->e.sy > 0.0 ? m->e.sy * p->fpy : 1.0);
        tx -= (double)im.w * (double)(int64_t)(tx / im.w);
        ty -= (double)im.h * (double)(int64_t)(ty / im.h);
        c = im.px[(size_t)((int32_t)ty % im.h) * (size_t)im.w + (size_t)((int32_t)tx % im.w)];
        if (m->match_colour) {
            pal_note(p->civ_i1 - 1);            /* MODERN-15 */
            c = tint(c, p->civ, 255u);
        }
        if (m->e.fr.n > 1) {
            anim_note(p->hx, p->hy, next_boundary(&m->e.fr, g_now_ms));
        }
        *blend = m->e.blend;
        *ok = 1;
        return c;
    }
    return 0u;
}

/* ---- covering and overflow (MODERN-03b; design correction 10.13) ------------------------------------------------------
 * The classic shapes are keyed: where a unit, a city, a fog edge or a road segment is transparent the square's
 * terrain stays, so its pixels carry TILE and the picture's claims cover only the classic silhouette.  The Modern art
 * of such a rectangle (a wider road band, a unit of another outline) draws over the terrain of its whole rectangle and,
 * with an `overflow` margin, over the terrain around it (two wide diagonal road or rail segments meeting at a square's
 * corner continue into the two side squares).
 *
 * An instance is one drawn rectangle: an asset with a rectangle and the screen pixel of its origin, found from its
 * verified picture claims (origin = the claim's screen pixel less its distance from the rectangle's corner over the
 * draw's step).  The instances are found again from the mirror when it changed (at the compose; nothing is kept while
 * Modern is off) and binned by 16 x 16 screen pixels.  A verified TILE pixel inside an instance's rectangle or margin
 * shows the instance's file sampled there over its terrain art, the instances in `layer` order (lower first; on a tie
 * the earlier entry), under every other claim.  The tint of an instance is the colour shown by its claims through a
 * substitution (civ colours).  A rectangle's margin beyond a square redrawn alone refreshes with the next compose of
 * that area. */
/* DISPLAY-69 (I; the Intelligence Report's blue rules between the tribes vanished into the panel's stone): a pack's
 * `rules` replace a flat colour, and the game draws its rules as one-pixel fills (DrawAxisAlignedLine 11E8:0912 is
 * FillRectLogical), one provenance word with a panel's fill.  A screen pixel of a MATERIAL run one pixel thick with the
 * same other word on both sides (a line across one surface) is a line, not a surface: the rules leave it its classic
 * colour.  A frame's edge (another surface or the chrome outside) and a surface itself still take the rule. */
static int rule_line(uint32_t w, const Px *p)
{
    uint32_t a;
    if (p->wat != NULL || w16q_prov_kind(w) != W16_PROV_MATERIAL) {
        return 0;
    }
    a = word_at(p->sx, p->sy - 1);
    if (a != w && a == word_at(p->sx, p->sy + 1) && w16q_prov_kind(a) == W16_PROV_MATERIAL) {
        return 1;
    }
    a = word_at(p->sx - 1, p->sy);
    return a != w && a == word_at(p->sx + 1, p->sy) && w16q_prov_kind(a) == W16_PROV_MATERIAL;
}

static uint32_t art_any(const PmodPack *pk, uint32_t w, const Px *p, uint8_t ix, int *ok, int *blend);

#define COVER_UNDER 8
typedef struct Cover {
    int32_t ai;                     /* the asset */
    int32_t ox, oy;                 /* the screen pixel of the rectangle's corner (a->x, a->y) */
    int32_t stx, sty;               /* source pixels per screen pixel (MODERN-49: over sdx, sdy) */
    int32_t sdx, sdy;               /* MODERN-49: the steps' denominators (step_frac), 1 for an integer step */
    PresentRect fp;                 /* the footprint: rectangle and margin, screen pixels */
    uint32_t civ;                   /* the substituted colour its claims show (has_civ) */
    int has_civ;
    int grey;                       /* MODERN-32: a claim of it shows through two substitutions (a sentried unit) */
    /* MODERN-13 (kept only while the pack has a `cover` asset): the rectangle without the margin, the window of its
     * first claim (pmod_ui_window_at; MODERN-18: always kept, cover_at_x) and the instances its claims were drawn over
     * (their below words) */
    PresentRect rc;
    int32_t win;
    PresentRect wr;                 /* MODERN-27: that window's rectangle and its class's hash (inst_same) */
    uint32_t wcls;
    int32_t nunder;
    int32_t under[COVER_UNDER];
} Cover;
#define COVER_BIN 16
/* MODERN-27: window wi's identity across window lists (its index changes when a menu's popup opens above it) */
static void win_ident(int32_t wi, PresentRect *wr, uint32_t *cls)
{
    const char *c = pmod_ui_window_class(wi);
    uint32_t hsh = 2166136261u;
    memset(wr, 0, sizeof *wr);
    if (!pmod_ui_window_rect(wi, wr)) {
        memset(wr, 0, sizeof *wr);
    }
    for (; *c != '\0'; c++) {
        hsh = (hsh ^ (uint8_t)*c) * 16777619u;
    }
    *cls = wi >= 0 ? hsh : 0u;
}
static struct {
    Cover *c;
    int32_t n, cap;
    uint32_t *hash;                 /* (ai, ox, oy) -> index + 1 */
    uint32_t hcap;
    int32_t *first, *cnt, *list;    /* per bin: list[first .. first + cnt) */
    int32_t nlist, lcap, bw, bh, bins;
    int dirty;
    int32_t ncov;                   /* MODERN-13: the instances of `cover` assets */
    int32_t *pinst;                 /* MODERN-13: per mirror pixel its top claim's instance (-1), while ncov */
    size_t npinst;
} C;
/* MODERN-13: the `cover` instances of the previous build (the view shows them) and the screen rectangles a change of
 * them leaves to compose again (taken by pmod_compose into g_cdue, host rectangles that pmod_take_due_n hands out) */
static Cover *g_ocv;
static int32_t g_nocv, g_capocv;
#define CDUE_MAX 16                 /* (PMOD_DUE_MAX / 2 before MODERN-28 raised that) */
static PresentRect g_cds[CDUE_MAX];
static int g_ncds;
static PresentRect g_cdue[CDUE_MAX];
static int g_ncdue;

static void cover_free(void)
{
    host_free(C.c);
    host_free(C.hash);
    host_free(C.first);
    host_free(C.cnt);
    host_free(C.list);
    host_free(C.pinst);
    memset(&C, 0, sizeof C);
    host_free(g_ocv);
    g_ocv = NULL;
    g_nocv = g_capocv = 0;
    g_ncds = 0;
    g_ncdue = 0;
}

/* r into the list l (n of at most CDUE_MAX): joined to the rectangle it grows least when full */
static void rect_list_add(PresentRect *l, int *n, const PresentRect *r)
{
    int i;
    int best = 0;
    int64_t growth = -1;
    if (present_rect_empty(r)) {
        return;
    }
    if (*n < CDUE_MAX) {
        l[(*n)++] = *r;
        return;
    }
    for (i = 0; i < *n; i++) {
        PresentRect u = l[i];
        int64_t g;
        present_rect_union(&u, r);
        g = (int64_t)(u.r - u.l) * (u.b - u.t) - (int64_t)(l[i].r - l[i].l) * (l[i].b - l[i].t);
        if (growth < 0 || g < growth) {
            growth = g;
            best = i;
        }
    }
    present_rect_union(&l[best], r);
}

static uint32_t cover_hash(int32_t ai, int32_t ox, int32_t oy)
{
    uint32_t h = (uint32_t)ai * 2654435761u ^ (uint32_t)ox * 40503u ^ (uint32_t)oy * 97u;
    return h ^ (h >> 13);
}

static int32_t cover_find(int32_t ai, int32_t ox, int32_t oy)
{
    uint32_t i;
    if (C.hcap == 0u) {
        return -1;
    }
    for (i = cover_hash(ai, ox, oy) & (C.hcap - 1u); C.hash[i] != 0u; i = (i + 1u) & (C.hcap - 1u)) {
        const Cover *v = &C.c[C.hash[i] - 1u];
        if (v->ai == ai && v->ox == ox && v->oy == oy) {
            return (int32_t)C.hash[i] - 1;
        }
    }
    return -1;
}

static void cover_hash_put(int32_t k)
{
    uint32_t i;
    for (i = cover_hash(C.c[k].ai, C.c[k].ox, C.c[k].oy) & (C.hcap - 1u); C.hash[i] != 0u; i = (i + 1u) & (C.hcap - 1u)) {
    }
    C.hash[i] = (uint32_t)k + 1u;
}

static int32_t cover_add(const Cover *v)
{
    int32_t k;
    if (C.n == C.cap) {
        int32_t cap = C.cap != 0 ? 2 * C.cap : 256;
        Cover *c = (Cover *)host_alloc((size_t)cap * sizeof(Cover));
        if (C.c != NULL) {
            memcpy(c, C.c, (size_t)C.n * sizeof(Cover));
            host_free(C.c);
        }
        C.c = c;
        C.cap = cap;
    }
    if (2u * (uint32_t)(C.n + 1) > C.hcap) {    /* rehash at half load */
        C.hcap = C.hcap != 0u ? 2u * C.hcap : 1024u;
        host_free(C.hash);
        C.hash = (uint32_t *)host_alloc((size_t)C.hcap * sizeof(uint32_t));
        for (k = 0; k < C.n; k++) {
            cover_hash_put(k);
        }
    }
    k = C.n++;
    C.c[k] = *v;
    cover_hash_put(k);
    return k;
}

static int32_t cdiv_up(int32_t a, int32_t b)
{
    return a <= 0 ? 0 : (a + b - 1) / b;
}

static int32_t inst_index(const PmodPack *pk, uint32_t w, const Px *p);

/* MODERN-13: the instance of below word bw at screen pixel p (its draw step read from the below plane), -1 */
static int32_t below_inst(const PmodPack *pk, uint32_t bw, const Px *p)
{
    int32_t k;
    g_step_below = 1;
    k = inst_index(pk, bw, p);
    g_step_below = 0;
    return k;
}

static int cover_same(const Cover *a, const Cover *b)
{
    return a->ai == b->ai && a->ox == b->ox && a->oy == b->oy && a->stx == b->stx && a->sty == b->sty &&
           a->sdx == b->sdx && a->sdy == b->sdy && a->fp.l == b->fp.l && a->fp.t == b->fp.t && a->fp.r == b->fp.r && a->fp.b == b->fp.b &&
           a->has_civ == b->has_civ && (!a->has_civ || a->civ == b->civ) && a->grey == b->grey;
}

/* MODERN-43: cover_order's step at screen pixel (sx, sy) of a related instance (rel), the row's last resolved pixel in
 * *lk, *lai, *lpic */
static void order_px(const PmodPack *pk, const uint8_t *rel, int32_t sx, int32_t sy, int32_t *lk, int32_t *lai,
                     uint32_t *lpic)
{
    size_t si = (size_t)sy * (size_t)M.w + (size_t)sx;
    uint32_t bw = M.below[si];
    int32_t ai = -1;
    int32_t u;
    int32_t j;
    int32_t k = C.pinst[si];
    Px q;
    Cover *v;
    if (k < 0 || !rel[k] || w16q_prov_kind(bw) != W16_PROV_PIC) {
        return;
    }
    if (asset_of(pk, pmod_pic(w16q_prov_pic_id(bw)), (int32_t)w16q_prov_pic_x(bw), (int32_t)w16q_prov_pic_y(bw),
                 &ai) == NULL) {
        return;
    }
    if (k == *lk && ai == *lai && w16q_prov_pic_id(bw) == *lpic) {
        return;
    }
    memset(&q, 0, sizeof q);
    q.sx = sx;
    q.sy = sy;
    u = below_inst(pk, bw, &q);
    *lk = k;
    *lai = ai;
    *lpic = w16q_prov_pic_id(bw);
    v = &C.c[k];
    if (u < 0 || u == k) {
        return;
    }
    for (j = 0; j < v->nunder && v->under[j] != u; j++) {
    }
    if (j == v->nunder && v->nunder < COVER_UNDER) {
        v->under[v->nunder++] = u;
    }
}

/* MODERN-13: the order of the instances, after the first pass: each instance's `under` (the instances its claims were
 * drawn over, from their below words) for the instances a `cover` footprint meets; then the footprints of the `cover`
 * instances that came or went since the previous build (g_cds: the view still shows the old ones there) */
static void cover_order(const PmodPack *pk)
{
    uint8_t *rel;
    PresentRect *rr;                            /* MODERN-43: the related instances' footprints */
    int32_t *sl;
    int32_t *sr;
    int32_t nrr = 0;
    int32_t k;
    int32_t j;
    int32_t sx;
    int32_t sy;
    rel = (uint8_t *)host_alloc((size_t)C.n + 1u);
    memset(rel, 0, (size_t)C.n + 1u);
    for (k = 0; k < C.n; k++) {
        if (!pk->assets[C.c[k].ai].cover) {
            continue;
        }
        rel[k] = 1;
        for (j = 0; j < C.n; j++) {
            const PresentRect *a = &C.c[k].fp;
            const PresentRect *b = &C.c[j].fp;
            if (a->l < b->r && b->l < a->r && a->t < b->b && b->t < a->b) {
                rel[j] = 1;
            }
        }
    }
    /* MODERN-43: a pixel takes the step (order_px) only inside a related instance's footprint (its claims lie in it,
     * an instance found within a pixel of its claim's estimate: cover_take; two pixels around), and a pixel it leaves
     * out changes nothing (it never reaches *lk): per row only those footprints' spans, in the row's order, each pixel
     * once.  Every pixel of the screen was looked at at each build (each unit's blink, a third of cover_build) */
    rr = (PresentRect *)host_alloc(((size_t)C.n + 1u) * sizeof(PresentRect));
    sl = (int32_t *)host_alloc(((size_t)C.n + 1u) * sizeof(int32_t));
    sr = (int32_t *)host_alloc(((size_t)C.n + 1u) * sizeof(int32_t));
    for (k = 0; k < C.n; k++) {
        if (rel[k]) {
            PresentRect q = C.c[k].fp;
            q.l -= 2;
            q.t -= 2;
            q.r += 2;
            q.b += 2;
            present_rect_clip(&q, M.w, M.h);
            if (!present_rect_empty(&q)) {
                rr[nrr++] = q;
            }
        }
    }
    for (sy = 0; sy < M.h && M.below != NULL && nrr > 0; sy++) {
        int32_t lk = -1;                        /* the last pixel's (instance, below asset): resolved already */
        int32_t lai = -1;
        uint32_t lpic = 0u;
        int32_t ns = 0;
        int32_t is;
        for (j = 0; j < nrr; j++) {
            int32_t i;
            if (sy < rr[j].t || sy >= rr[j].b) {
                continue;
            }
            for (i = ns; i > 0 && sl[i - 1] > rr[j].l; i--) {
                sl[i] = sl[i - 1];
                sr[i] = sr[i - 1];
            }
            sl[i] = rr[j].l;
            sr[i] = rr[j].r;
            ns++;
        }
        for (is = 0, sx = 0; is < ns; is++) {
            if (sx < sl[is]) {
                sx = sl[is];
            }
            for (; sx < sr[is]; sx++) {
                order_px(pk, rel, sx, sy, &lk, &lai, &lpic);
            }
        }
    }
    if (present_verify_on && M.below != NULL) {
        /* MODERN-43, the verify mode: the order made again over every pixel (as before), the instances whose under
         * lists differ: an X line with stale 7 (the reference's lists kept) */
        int32_t *keep = (int32_t *)host_alloc(((size_t)C.n + 1u) * (COVER_UNDER + 1u) * sizeof(int32_t));
        uint32_t bad = 0u;
        int32_t bk = -1;
        for (k = 0; k < C.n; k++) {
            keep[(size_t)k * (COVER_UNDER + 1u)] = C.c[k].nunder;
            memcpy(&keep[(size_t)k * (COVER_UNDER + 1u) + 1u], C.c[k].under, sizeof C.c[k].under);
            C.c[k].nunder = 0;
        }
        for (sy = 0; sy < M.h; sy++) {
            int32_t lk = -1;
            int32_t lai = -1;
            uint32_t lpic = 0u;
            for (sx = 0; sx < M.w; sx++) {
                order_px(pk, rel, sx, sy, &lk, &lai, &lpic);
            }
        }
        for (k = 0; k < C.n; k++) {
            const int32_t *o = &keep[(size_t)k * (COVER_UNDER + 1u)];
            if (o[0] != C.c[k].nunder || memcmp(o + 1, C.c[k].under, (size_t)C.c[k].nunder * sizeof(int32_t)) != 0) {
                bk = bk < 0 ? k : bk;
                bad++;
            }
        }
        pspeed_verify(bad, (uint64_t)C.n, 0, 0, M.w, M.h, bk < 0 ? -1 : C.c[bk].ox, bk < 0 ? -1 : C.c[bk].oy, 7);
        host_free(keep);
    }
    host_free(rr);
    host_free(sl);
    host_free(sr);
    host_free(rel);
    /* the footprints that changed */
    for (j = 0; j < g_nocv; j++) {
        k = cover_find(g_ocv[j].ai, g_ocv[j].ox, g_ocv[j].oy);
        if (k < 0 || !pk->assets[C.c[k].ai].cover || !cover_same(&C.c[k], &g_ocv[j])) {
            rect_list_add(g_cds, &g_ncds, &g_ocv[j].fp);
        }
    }
    for (k = 0; k < C.n; k++) {
        if (!pk->assets[C.c[k].ai].cover) {
            continue;
        }
        for (j = 0; j < g_nocv && !cover_same(&C.c[k], &g_ocv[j]); j++) {
        }
        if (j == g_nocv) {
            rect_list_add(g_cds, &g_ncds, &C.c[k].fp);
        }
    }
}

/* the instances of the mirror's verified picture claims and their bins */
/* MODERN-18 (play): the palette entries the last cover_build read (its instances' substituted colours): only a change
 * of one of them makes the covers' civ colours change (the map's colour cycling turns other entries) */
static uint8_t g_csub[256];
static uint32_t g_csub_gm;                      /* MODERN-22: their groups of 8 */

/* MODERN-22: the entries the civ colour of an instance (inst_civ, Cover.civ) came from: those cover_build read (their
 * groups), with p (the drawn pixel, NULL for an instance's own) its own entry when it shows a substituted colour; in
 * the world's sprites every entry.  It was every entry: a city's name over a unit, the unit itself, were composed again
 * at each of the map's colour steps. */
static void pal_note_civ(const Px *p)
{
    if (p != NULL && p->wat != NULL) {
        pal_note(-1);
        return;
    }
    if (p != NULL && p->subst) {
        pal_note(p->civ_i1 - 1);
    }
    g_px_gm |= g_csub_gm;
    g_px_pal = 2;
}

/* MODERN-26 (1:1: the frame is the client's size and this scan took a third of the core's thread at idle, in ticks
 * of up to 230 ms at every blink of the active unit): a picture claim of the scan (cover_build), found by cv_claim, on
 * the pool's threads by bands of rows when the frame is large (no image, cache or instance is touched: the mirror,
 * the probes' tables and the pack only read); cover_take then makes the instances from them in the frame's order on
 * the core's thread, as the scan did pixel by pixel: the same instances in the same order for any number of threads */
typedef struct CvClaim {
    int32_t sx, sy;                 /* the screen pixel */
    int32_t ai;                     /* its asset */
    int32_t ox, oy;                 /* the asset's corner, as Cover */
    int32_t stx, sty;
    int32_t sdx, sdy;               /* MODERN-49 */
    int32_t subst;                  /* pmod_verify's */
} CvClaim;
#define CV_BANDS_MAX 64
#define CV_PAR_PX 262144            /* frames of at least this many pixels (1:1 at about 512 x 512 and more) */
static struct {
    CvClaim *c;
    int32_t n, cap;
} g_cvb[CV_BANDS_MAX];
static int32_t g_cvb_n;             /* the bands of this scan */
static const PmodPack *g_cvb_pk;
/* MODERN-44 (the audit's F6; MODERN-43's idle profile: cover_build 3.8 % of the core's thread, a third of it the claims'
 * scan at each blink of the active unit): the bands' claims are kept after a scan.  A claim reads the mirror's word and
 * index at its pixel, the words beside it (step_of: x and y +-1), the probes' tables (pmod_probe_gen) and the pack.
 * When only the mirror's words changed since (C.dirty 2, cvr_rows: the changed rows, grown by one row each way), the
 * next scan finds again only the bands holding those rows and keeps the others' claims; cover_take then takes all of
 * them in the frame's order as before (the same claims in the same order: the same instances, their order, pinst,
 * civ colours and bins).  Every other cause of a scan (C.dirty 1: the probes, the windows, the palette, a sync, the
 * pack, a reset) or another frame, pack, table or band count scans every band.  The verify mode scans every band again
 * after a partial scan and compares the claims: an X line with stale 10 (its l the claims' count, fx, fy the first
 * claim that differs) */
static struct {
    int ok;                         /* the bands hold the claims of the mirror less the rows below */
    const PmodPack *pk;
    int32_t w, h, nb;
    uint32_t pg;
    int32_t dt, db;                 /* the rows changed since (dt >= db: none): their bounding range */
    int nr;                         /* the changed rows as up to CVR_RANGES ranges (rt, rb), -1: more (dt, db) */
    int32_t rt[8], rb[8];
    int32_t nlist;
    int32_t list[CV_BANDS_MAX];     /* the bands to find again */
    uint32_t nparts;                /* the partial scans so far (pmod_test_cover_rows) */
} g_cvr;
static int g_cvd1;                  /* the trace's cvr note: the last cause of a whole scan (C.dirty 1 by its site) */

uint32_t pmod_test_cover_rows(int32_t *bands)
{
    if (bands != NULL) {
        *bands = g_cvr.nlist;
    }
    return g_cvr.nparts;
}

#define CVR_RANGES 8

static void cvr_rows(int32_t t, int32_t b)
{
    int i;
    t--;
    b++;
    if (t >= b) {
        return;
    }
    if (g_cvr.dt >= g_cvr.db) {
        g_cvr.dt = t;
        g_cvr.db = b;
    } else {
        g_cvr.dt = t < g_cvr.dt ? t : g_cvr.dt;
        g_cvr.db = b > g_cvr.db ? b : g_cvr.db;
    }
    /* MODERN-44: the ranges apart (a blink's unit and the World Map's dot: two short ranges, not the rows between) */
    if (g_cvr.nr < 0) {
        return;
    }
    for (i = 0; i < g_cvr.nr; i++) {
        if (t <= g_cvr.rb[i] && b >= g_cvr.rt[i]) {
            g_cvr.rt[i] = t < g_cvr.rt[i] ? t : g_cvr.rt[i];
            g_cvr.rb[i] = b > g_cvr.rb[i] ? b : g_cvr.rb[i];
            return;                             /* (merged into one; ranges that now meet are left apart: alike) */
        }
    }
    if (g_cvr.nr == CVR_RANGES) {
        g_cvr.nr = -1;                          /* more: the bounding range */
        return;
    }
    g_cvr.rt[g_cvr.nr] = t;
    g_cvr.rb[g_cvr.nr] = b;
    g_cvr.nr++;
}

/* MODERN-44: 1 when rows [y0, y1) hold a changed one */
static int cvr_meets(int32_t y0, int32_t y1)
{
    int i;
    if (g_cvr.nr < 0) {
        return g_cvr.dt < y1 && g_cvr.db > y0;
    }
    for (i = 0; i < g_cvr.nr; i++) {
        if (g_cvr.rt[i] < y1 && g_cvr.rb[i] > y0) {
            return 1;
        }
    }
    return 0;
}

/* screen pixel (sx, sy)'s picture claim of an asset, verified: 1 and its claim, else 0 */
static int cv_claim(const PmodPack *pk, int32_t sx, int32_t sy, CvClaim *o)
{
    size_t si = (size_t)sy * (size_t)M.w + (size_t)sx;
    uint32_t w = M.top[si];
    const PmodPic *pp;
    const PmodAsset *a;
    int32_t ai = -1;
    int32_t x;
    int32_t y;
    int subst = 0;
    Px q;
    if (w16q_prov_kind(w) != W16_PROV_PIC) {
        return 0;
    }
    pp = pmod_pic(w16q_prov_pic_id(w));
    x = (int32_t)w16q_prov_pic_x(w);
    y = (int32_t)w16q_prov_pic_y(w);
    a = asset_of(pk, pp, x, y, &ai);
    if (a == NULL || a->w == 0 || !pmod_verify(w, M.idx[si], &subst)) {
        return 0;
    }
    memset(&q, 0, sizeof q);
    q.sx = sx;
    q.sy = sy;
    o->sx = sx;
    o->sy = sy;
    o->ai = ai;
    o->stx = step_frac(w, &q, a, 1, 0, &o->sdx);  /* MODERN-49 */
    o->sty = step_frac(w, &q, a, 0, 1, &o->sdy);
    o->ox = step_corner(sx, x, a->x, o->stx, o->sdx);
    o->oy = step_corner(sy, y, a->y, o->sty, o->sdy);
    o->subst = subst;
    return 1;
}

/* host_par_run's call: band i's rows' claims, in order */
static void cv_band(void *arg, int i)
{
    int32_t y0 = (int32_t)((int64_t)M.h * i / g_cvb_n);
    int32_t y1 = (int32_t)((int64_t)M.h * (i + 1) / g_cvb_n);
    int32_t sx;
    int32_t sy;
    (void)arg;
    g_cvb[i].n = 0;
    for (sy = y0; sy < y1; sy++) {
        for (sx = 0; sx < M.w; sx++) {
            CvClaim c;
            if (!cv_claim(g_cvb_pk, sx, sy, &c)) {
                continue;
            }
            if (g_cvb[i].n == g_cvb[i].cap) {
                int32_t cap = g_cvb[i].cap != 0 ? 2 * g_cvb[i].cap : 4096;
                CvClaim *nc = (CvClaim *)host_alloc((size_t)cap * sizeof(CvClaim));
                if (g_cvb[i].c != NULL) {
                    memcpy(nc, g_cvb[i].c, (size_t)g_cvb[i].n * sizeof(CvClaim));
                    host_free(g_cvb[i].c);
                }
                g_cvb[i].c = nc;
                g_cvb[i].cap = cap;
            }
            g_cvb[i].c[g_cvb[i].n++] = c;
        }
    }
}

/* MODERN-44: band g_cvr.list[i] */
static void cv_band_list(void *arg, int i)
{
    cv_band(arg, g_cvr.list[i]);
}

/* MODERN-44, the verify mode: after a partial scan, every band scanned again and compared with the claims kept */
static void cvr_verify(int32_t nb)
{
    static CvClaim *keep;
    static size_t kcap;
    size_t n = 0u;
    size_t k;
    uint64_t nd = 0u;
    int32_t fx = -1;
    int32_t fy = -1;
    int32_t b;
    for (b = 0; b < nb; b++) {
        n += (size_t)g_cvb[b].n;
    }
    if (n > kcap) {
        host_free(keep);
        keep = (CvClaim *)host_alloc(n * sizeof(CvClaim));
        kcap = keep != NULL ? n : 0u;
        if (keep == NULL) {
            return;
        }
    }
    k = 0u;
    for (b = 0; b < nb; b++) {
        if (g_cvb[b].n > 0) {
            memcpy(keep + k, g_cvb[b].c, (size_t)g_cvb[b].n * sizeof(CvClaim));
        }
        k += (size_t)g_cvb[b].n;
    }
    host_par_run(nb, cv_band, NULL);            /* (the bands now hold the full scan's claims) */
    k = 0u;
    for (b = 0; b < nb; b++) {
        int32_t i;
        for (i = 0; i < g_cvb[b].n; i++, k++) {
            const CvClaim *c = &g_cvb[b].c[i];
            if (k >= n || memcmp(c, &keep[k], sizeof *c) != 0) {
                if (nd++ == 0u) {
                    fx = c->sx;
                    fy = c->sy;
                }
            }
        }
    }
    if (k < n) {
        if (nd == 0u) {
            fx = keep[k].sx;
            fy = keep[k].sy;
        }
        nd += (uint64_t)(n - k);
    }
    pspeed_verify(nd, (uint64_t)(k > n ? k : n), (int32_t)k, g_cvr.dt, M.w, g_cvr.db, fx, fy, 10);
}

/* a claim's instance: the row's last one or one within a pixel of its corner, else a new one; *last the row's last */
static void cover_take(const PmodPack *pk, int keep, const CvClaim *c, int32_t *last)
{
    const PmodAsset *a = &pk->assets[c->ai];
    size_t si = (size_t)c->sy * (size_t)M.w + (size_t)c->sx;
    int32_t dx;
    int32_t dy;
    int32_t found = -1;
    Cover v;
    memset(&v, 0, sizeof v);
    v.ai = c->ai;
    v.stx = c->stx;
    v.sty = c->sty;
    v.sdx = c->sdx;                     /* MODERN-49 */
    v.sdy = c->sdy;
    v.ox = c->ox;
    v.oy = c->oy;
    /* the same instance seen from another claim (a DDA step moves the estimate by a pixel) */
    if (*last >= 0 && C.c[*last].ai == v.ai && C.c[*last].ox - v.ox <= 1 && v.ox - C.c[*last].ox <= 1 &&
        C.c[*last].oy - v.oy <= 1 && v.oy - C.c[*last].oy <= 1) {
        found = *last;
    }
    for (dy = -1; found < 0 && dy <= 1; dy++) {
        for (dx = -1; found < 0 && dx <= 1; dx++) {
            found = cover_find(v.ai, v.ox + dx, v.oy + dy);
        }
    }
    if (found < 0) {
        v.fp.l = v.ox - cdiv_up(a->overflow * v.sdx, v.stx);
        v.fp.t = v.oy - cdiv_up(a->overflow * v.sdy, v.sty);
        v.fp.r = v.ox + cdiv_up((a->w + a->overflow) * v.sdx, v.stx) + 1;
        v.fp.b = v.oy + cdiv_up((a->h + a->overflow) * v.sdy, v.sty) + 1;
        present_rect_clip(&v.fp, M.w, M.h);
        v.rc.l = v.ox;                  /* MODERN-13 */
        v.rc.t = v.oy;
        v.rc.r = v.ox + cdiv_up(a->w * v.sdx, v.stx);
        v.rc.b = v.oy + cdiv_up(a->h * v.sdy, v.sty);
        v.win = pmod_ui_window_at(c->sx, c->sy);     /* MODERN-18: every instance (cover_at_x) */
        win_ident(v.win, &v.wr, &v.wcls);            /* MODERN-27 */
        found = cover_add(&v);
        if (a->cover) {
            C.ncov++;
        }
    }
    if (keep) {
        C.pinst[si] = found;
    }
    if (c->subst) {
        /* 10.17: the brightest substituted colour, the civ's light colour (a unit shows light and dark) */
        uint8_t ix = M.idx[si];
        uint32_t col = ((uint32_t)M.rgb[3 * ix] << 16) | ((uint32_t)M.rgb[3 * ix + 1] << 8) | M.rgb[3 * ix + 2];
        g_csub[ix] = 1u;                /* MODERN-18 */
        g_csub_gm |= 1u << (ix >> 3);
        if (!C.c[found].has_civ || luma(col) > luma(C.c[found].civ)) {
            C.c[found].civ = col;
            C.c[found].has_civ = 1;
        }
        if (c->subst == 2) {
            C.c[found].grey = 1;        /* MODERN-32: the sentry look (pmod_sentry_look) */
        }
    }
    *last = found;
}

static void cover_build(const PmodPack *pk)
{
    int32_t sx;
    int32_t sy;
    int32_t k;
    int32_t b;
    int keep = pk->any_cover != 0u;             /* MODERN-13 */
    int rows_only = C.dirty == 2;               /* MODERN-44: only the mirror's words changed (cvr_rows) */
    int cvd = C.dirty == 2 ? 0 : C.dirty == 1 ? (g_cvd1 != 0 ? g_cvd1 : 8) : 9;
    C.dirty = 0;
    g_cvd1 = 0;
    memset(g_csub, 0, sizeof g_csub);
    g_csub_gm = 0u;
    g_nocv = 0;
    for (k = 0; k < C.n; k++) {
        if (C.c[k].ai < pk->nassets && pk->assets[C.c[k].ai].cover) {
            if (g_nocv == g_capocv) {
                int32_t cap = g_capocv != 0 ? 2 * g_capocv : 64;
                Cover *c = (Cover *)host_alloc((size_t)cap * sizeof(Cover));
                if (g_ocv != NULL) {
                    memcpy(c, g_ocv, (size_t)g_nocv * sizeof(Cover));
                    host_free(g_ocv);
                }
                g_ocv = c;
                g_capocv = cap;
            }
            g_ocv[g_nocv++] = C.c[k];
        }
    }
    C.n = 0;
    C.ncov = 0;
    if (C.hcap != 0u) {
        memset(C.hash, 0, (size_t)C.hcap * sizeof(uint32_t));
    }
    if (M.top == NULL || pk->nassets == 0) {
        g_cvr.ok = 0;                           /* MODERN-44 */
        for (k = 0; k < g_nocv; k++) {
            rect_list_add(g_cds, &g_ncds, &g_ocv[k].fp);
        }
        return;
    }
    if (keep && C.npinst != (size_t)M.w * (size_t)M.h) {
        host_free(C.pinst);
        C.npinst = (size_t)M.w * (size_t)M.h;
        C.pinst = (int32_t *)host_alloc(C.npinst * sizeof(int32_t));
    }
    if (keep) {
        memset(C.pinst, 0xFF, C.npinst * sizeof(int32_t));    /* -1 */
    }
    if (host_par_threads() > 1 && (int64_t)M.w * (int64_t)M.h >= CV_PAR_PX) {
        /* MODERN-26: the claims found on the pool's threads by bands of rows, taken in the frame's order */
        int32_t nb = host_par_threads() * 2;
        int32_t cy = -1;
        int32_t last = -1;
        if (nb > CV_BANDS_MAX) {
            nb = CV_BANDS_MAX;
        }
        if (nb > M.h) {
            nb = M.h;
        }
        g_cvb_n = nb;
        g_cvb_pk = pk;
        if (ptrace_on) {
            /* MODERN-44: the scan's kind: a, the whole scan's cause (0 rows only, else g_cvd1's site, 9 a bins'
             * scan); b, what refused the partial one (1 no claims kept, 2 the pack, 4 the size, 8 the bands, 16
             * the probes' tables); c, the changed rows */
            ptrace_note("cvr", cvd,
                        (g_cvr.ok ? 0 : 1) | (g_cvr.pk == pk ? 0 : 2) | (g_cvr.w == M.w && g_cvr.h == M.h ? 0 : 4) |
                            (g_cvr.nb == nb ? 0 : 8) | (g_cvr.pg == pmod_probe_gen() ? 0 : 16),
                        g_cvr.dt, g_cvr.db);
        }
        if (rows_only && g_cvr.ok && g_cvr.pk == pk && g_cvr.w == M.w && g_cvr.h == M.h && g_cvr.nb == nb &&
            g_cvr.pg == pmod_probe_gen()) {
            /* MODERN-44: the bands holding the changed rows found again, the others' claims kept */
            g_cvr.nlist = 0;
            for (b = 0; b < nb; b++) {
                int32_t y0 = (int32_t)((int64_t)M.h * b / nb);
                int32_t y1 = (int32_t)((int64_t)M.h * (b + 1) / nb);
                if (cvr_meets(y0, y1)) {
                    g_cvr.list[g_cvr.nlist++] = b;
                }
            }
            g_cvr.nparts++;
            if (g_cvr.nlist == 1) {
                cv_band(NULL, g_cvr.list[0]);
            } else if (g_cvr.nlist > 1) {
                host_par_run(g_cvr.nlist, cv_band_list, NULL);
            }
            if (present_verify_on) {
                cvr_verify(nb);
            }
        } else {
            host_par_run(nb, cv_band, NULL);
        }
        g_cvr.ok = 1;
        g_cvr.pk = pk;
        g_cvr.w = M.w;
        g_cvr.h = M.h;
        g_cvr.nb = nb;
        g_cvr.pg = pmod_probe_gen();
        g_cvr.dt = 0;
        g_cvr.db = 0;
        g_cvr.nr = 0;
        for (b = 0; b < nb; b++) {
            for (k = 0; k < g_cvb[b].n; k++) {
                const CvClaim *c = &g_cvb[b].c[k];
                if (c->sy != cy) {
                    cy = c->sy;
                    last = -1;                  /* a row's first claim, as below */
                }
                cover_take(pk, keep, c, &last);
            }
        }
    } else {
        g_cvr.ok = 0;                           /* MODERN-44: no claims kept */
        for (sy = 0; sy < M.h; sy++) {
            int32_t last = -1;
            for (sx = 0; sx < M.w; sx++) {
                CvClaim c;
                if (cv_claim(pk, sx, sy, &c)) {
                    cover_take(pk, keep, &c, &last);
                }
            }
        }
    }
    cvsq_build(pk);                             /* MODERN-31: the tiles' pictures under the units */
    crd_build(pk);                              /* MODERN-51: the city squares' roads and railroads */
    lab_scan();                                 /* MODERN-51: the names the core drew */
    csq_build(pk);                              /* MODERN-50: the city map box's squares' pictures under its icons */
    if (keep) {
        cover_order(pk);                        /* MODERN-13 */
    }
    /* the bins */
    C.bw = (M.w + COVER_BIN - 1) / COVER_BIN;
    C.bh = (M.h + COVER_BIN - 1) / COVER_BIN;
    if (C.bins != C.bw * C.bh) {
        host_free(C.first);
        host_free(C.cnt);
        C.bins = C.bw * C.bh;
        C.first = (int32_t *)host_alloc((size_t)C.bins * sizeof(int32_t));
        C.cnt = (int32_t *)host_alloc((size_t)C.bins * sizeof(int32_t));
    }
    memset(C.cnt, 0, (size_t)C.bins * sizeof(int32_t));
    C.nlist = 0;
    for (k = 0; k < C.n; k++) {
        const PresentRect *f = &C.c[k].fp;
        int32_t bx;
        int32_t by;
        if (present_rect_empty(f)) {
            continue;
        }
        for (by = f->t / COVER_BIN; by <= (f->b - 1) / COVER_BIN; by++) {
            for (bx = f->l / COVER_BIN; bx <= (f->r - 1) / COVER_BIN; bx++) {
                C.cnt[by * C.bw + bx]++;
                C.nlist++;
            }
        }
    }
    if (C.nlist > C.lcap) {
        host_free(C.list);
        C.lcap = C.nlist;
        C.list = (int32_t *)host_alloc((size_t)C.lcap * sizeof(int32_t));
    }
    for (b = 0, k = 0; b < C.bins; b++) {
        C.first[b] = k;
        k += C.cnt[b];
        C.cnt[b] = 0;
    }
    for (k = 0; k < C.n; k++) {
        const PresentRect *f = &C.c[k].fp;
        int32_t bx;
        int32_t by;
        if (present_rect_empty(f)) {
            continue;
        }
        for (by = f->t / COVER_BIN; by <= (f->b - 1) / COVER_BIN; by++) {
            for (bx = f->l / COVER_BIN; bx <= (f->r - 1) / COVER_BIN; bx++) {
                int32_t bi = by * C.bw + bx;
                int32_t *l = C.list + C.first[bi];
                int32_t j = C.cnt[bi]++;
                /* insertion by (layer, entry): lower first */
                while (j > 0) {
                    const PmodAsset *pa = &pk->assets[C.c[l[j - 1]].ai];
                    const PmodAsset *pb = &pk->assets[C.c[k].ai];
                    if (pa->layer < pb->layer || (pa->layer == pb->layer && C.c[l[j - 1]].ai <= C.c[k].ai)) {
                        break;
                    }
                    l[j] = l[j - 1];
                    j--;
                }
                l[j] = k;
            }
        }
    }
}

/* instance vk's art at screen pixel p (its rectangle or margin holds p): 1 with *art (ARGB) */
static int inst_art(const PmodPack *pk, int32_t vk, const Px *p, uint32_t *art)
{
    const Cover *v = &C.c[vk];
    const PmodAsset *a = &pk->assets[v->ai];
    double fx;
    double fy;
    double qx;
    double qy;
    double sx;
    double sy;
    double ux;
    double uy;
    PmodImg im;
    PmodImg im1;
    uint32_t w256;
    uint64_t first = 0u;
    int tu;
    int cut;
    const uint8_t *cutm;
    if (p->sx < v->fp.l || p->sx >= v->fp.r || p->sy < v->fp.t || p->sy >= v->fp.b) {
        return 0;
    }
    if (v->ai == g_fw_ai && p->wat == NULL &&
        fw_hide(pk, p->sx, p->sy, word_at((v->fp.l + v->fp.r) / 2, (v->fp.t + v->fp.b) / 2))) {
        return 0;                               /* MODERN-47: as art_of's walls in the city window */
    }
    qx = (double)v->stx / (double)v->sdx;   /* MODERN-49 */
    qy = (double)v->sty / (double)v->sdy;
    fx = (double)(p->sx - v->ox) * qx + (double)p->u / 65536.0 * qx;   /* from the corner, source pixels */
    fy = (double)(p->sy - v->oy) * qy + (double)p->v / 65536.0 * qy;
    if (fx < (double)-a->overflow || fx >= (double)(a->w + a->overflow) || fy < (double)-a->overflow ||
        fy >= (double)(a->h + a->overflow)) {
        return 0;
    }
    if (a->e.fr.once && g_first != NULL && v->ai < g_nfirst && g_first[v->ai] != 0u) {
        first = g_first[v->ai] - 1u;
    }
    tu = pmod_time_used;                       /* MODERN-22: before the frames are asked for */
    cutm = plate_cut(a) ? plate_mask(a) : NULL;    /* MODERN-31 (B3): before the frames */
    cut = cutm != NULL;
    if (entry_imgs(&a->e, first, &im, &im1, &w256) != 0) {
        return 0;
    }
    sx = a->e.sx > 0.0 ? a->e.sx : (double)im.w / (double)(a->w + 2 * a->overflow);
    sy = a->e.sy > 0.0 ? a->e.sy : (double)im.h / (double)(a->h + 2 * a->overflow);
    ux = (fx + a->overflow) * sx;
    uy = (fy + a->overflow) * sy;
    if (cut) {
        *art = sample_cut(im.px, im.w, im.h, cutm, ux, uy, p->fpx * qx * sx, p->fpy * qy * sy);
    } else if (w256 == 0u && !(a->e.fr.lerp && a->e.fr.n > 1)) {
        /* MODERN-18 (play): a large footprint from a reduced level (the frame entry_imgs fetched) */
        *art = pmod_sample_file(pmod_frame_at(&a->e.fr, a->e.file, g_now_ms, first), im.w, im.h, im.px, ux, uy,
                                p->fpx * qx * sx, p->fpy * qy * sy);
    } else {
        *art = sample(im.px, im.w, im.h, ux, uy, p->fpx * qx * sx, p->fpy * qy * sy);
    }
    if (w256 != 0u) {
        *art = lerp_pm(*art,
                       cut ? asset_cut(a, &im1, cutm, a->w + 2 * a->overflow, a->h + 2 * a->overflow, fx + a->overflow,
                                       fy + a->overflow, p->fpx * qx, p->fpy * qy)
                           : asset_px(a, &im1, a->w + 2 * a->overflow, a->h + 2 * a->overflow, fx + a->overflow,
                                      fy + a->overflow, p->fpx * qx, p->fpy * qy),
                       w256);   /* MODERN-06 */
    }
    if (!cut && v->has_civ && a->e.tint >= 0) {
        PmodImg tm;
        if (pmod_img_get(a->e.tint, &tm) == 0) {
            uint32_t m = sample(tm.px, tm.w, tm.h, ux, uy, 1.0, 1.0) >> 16 & 255u;
            if (m != 0u) {
                pal_note_civ(NULL);             /* MODERN-15: the instance's brightest */
                *art = tint(*art, v->civ, m);
            }
        }
    }
    if (!cut && v->grey) {
        *art = pmod_sentry_look(*art);         /* MODERN-32 */
    }
    if (a->e.fr.n > 1 && still_at(&a->e, ux, uy, p->fpx * qx * sx, p->fpy * qy * sy,
                                  w256 == 0u && !(a->e.fr.lerp && a->e.fr.n > 1))) {
        pmod_time_used = tu;                    /* MODERN-22: the frames are alike where it reads */
    } else if (a->e.fr.n > 1) {
        anim_note(p->hx, p->hy, next_boundary(&a->e.fr, g_now_ms));
    }
    return 1;
}

/* the instances over terrain pixel p, drawn over *c; 1 when any drew.  MODERN-06: instance `skip` is left out and
 * *seen is set when instance `want` drew (the stack's under, stack_under) */
/* MODERN-18 (play): what the last cover_at_x drew: how many instances, the last one's art and blend, whether one of
 * them is animated (its frames) */
static PM_TLS int g_cv_n, g_cv_anim, g_cv_blend;
static PM_TLS uint32_t g_cv_art;

/* MODERN-50: the roads' and railroads' layers (0 and 1): the specials over them (special_split); MODERN-51: the city
 * square's own pieces under its art (city_screen, map_city_b) */
/* MODERN-50: the special the last cover_at_x left for its caller to draw over the top claim's art (a road's) */
static PM_TLS int g_sp_post;
static PM_TLS uint32_t g_sp_art;
/* MODERN-51: cover_at_x and map_cover_b draw the roads' and railroads' instances alone (under a city's art) */
static PM_TLS int g_cv_low;
static PM_TLS int g_mc_low;
static int spill_layer(const PmodAsset *a)
{
    return a->layer <= 1;
}

static int cover_at_x(const PmodPack *pk, const Px *p, uint32_t *c, int32_t skip, int32_t want, int *seen)
{
    int32_t bi;
    int32_t j;
    int32_t win = -2;                           /* MODERN-18: the pixel's window, when an instance is near */
    int any = 0;
    int spp = 0;                                /* MODERN-50: 1 the special waits over the roads (spa), 2 drawn */
    uint32_t spa = 0u;
    g_sp_post = 0;
    g_cv_n = 0;
    g_cv_anim = 0;
    if (C.n == 0 || p->sx < 0 || p->sy < 0 || p->sx >= M.w || p->sy >= M.h) {
        return 0;
    }
    bi = (p->sy / COVER_BIN) * C.bw + p->sx / COVER_BIN;
    for (j = 0; j < C.cnt[bi]; j++) {
        int32_t vk = C.list[C.first[bi] + j];
        uint32_t art;
        if (vk == skip) {
            continue;
        }
        if (g_cv_low && !spill_layer(&pk->assets[C.c[vk].ai])) {
            continue;                           /* MODERN-51: the roads alone (under a city's art) */
        }
        if (win == -2) {
            win = pmod_ui_window_at(p->sx, p->sy);
        }
        if (C.c[vk].win != win || !inst_art(pk, vk, p, &art)) {
            /* MODERN-18: an instance stays in the window it was drawn in (the window clipped its picture there: the
             * Status window's last stone tile, cut by its client, never over the map that shows under its frame in
             * OS native windows, NW-09d) */
            continue;
        }
        if (vk == want && seen != NULL) {
            *seen = 1;
        }
        if ((art >> 24) == 0u && pk->assets[C.c[vk].ai].e.blend != PMOD_BLEND_OPAQUE) {
            /* MODERN-18 (play): wholly transparent here, *c as it was (over: exact for every blend but opaque); the
             * terrain under a city's or a unit's empty margin stays animated terrain alone (pmod_anim_terrain), not a
             * mixed pixel the whole compose makes again at each step of the water */
            continue;
        }
        if (spill_layer(&pk->assets[C.c[vk].ai])) {
            uint32_t base;
            if (!any && spp == 0 && screen_special(p, *c, &base, &spa)) {
                *c = base;                      /* MODERN-50: the terrain without its special, under the roads */
                spp = 1;
            }
        } else if (spp == 1) {
            *c = over(spa, *c, PMOD_BLEND_NORMAL);
            spp = 2;
        }
        *c = over(art, *c, pk->assets[C.c[vk].ai].e.blend);
        any = 1;
        g_cv_n++;                               /* MODERN-18 */
        g_cv_art = art;
        g_cv_blend = pk->assets[C.c[vk].ai].e.blend;
        g_cv_anim |= pk->assets[C.c[vk].ai].e.fr.n > 1;
    }
    if (spp == 1) {
        if (skip >= 0 && spill_layer(&pk->assets[C.c[skip].ai])) {
            g_sp_post = 1;                      /* over the road's claim the caller draws (stack_under) */
            g_sp_art = spa;
        } else {
            *c = over(spa, *c, PMOD_BLEND_NORMAL);
        }
    }
    return any;
}

static int cover_at(const PmodPack *pk, const Px *p, uint32_t *c)
{
    return cover_at_x(pk, p, c, -1, -1, NULL);
}

/* ---- MODERN-06: what lies under a picture claim whose planes hold no terrain (design correction 10.20) -----------
 * The A1 defect, 2026-11-02 UTC (the white box behind the Settlers): the classic stack of units draws a second shape two
 * pixels down and right under the top one, both opaque boxes in the civ's colour.  The planes keep one layer below, so
 * under the top unit lies the lower unit's claim and no terrain; where both Modern units are transparent the compose
 * fell back to the classic pixel, the box (white for a white civ).  The same happened to a unit's icon on a panel.
 * Now, when a translucent claim's below word is not TILE, its under is built again:
 *  - on the map: the terrain of the square, found from the nearest TILE word (either plane) along the pixel's row or
 *    column whose tile coordinates extrapolate into the same square; over it every covering instance but the claim's
 *    own (cover_at_x), and the below claim's art when its instance was not among them;
 *  - a MATERIAL below: its art, else its palette colour (never the claim's own classic colour);
 *  - elsewhere (an icon drawn on a fresh bitmap): the art of the nearest pixel outside the instance's rectangle. */
static int32_t inst_index(const PmodPack *pk, uint32_t w, const Px *p)
{
    const PmodAsset *a;
    int32_t ai = -1;
    int32_t stx;
    int32_t sty;
    int32_t sdx;
    int32_t sdy;
    int32_t ox;
    int32_t oy;
    int32_t dx;
    int32_t dy;
    if (w16q_prov_kind(w) != W16_PROV_PIC || C.n == 0) {
        return -1;
    }
    a = asset_of(pk, pmod_pic(w16q_prov_pic_id(w)), (int32_t)w16q_prov_pic_x(w), (int32_t)w16q_prov_pic_y(w), &ai);
    if (a == NULL || a->w == 0) {
        return -1;
    }
    stx = step_frac(w, p, a, 1, 0, &sdx);      /* MODERN-49 */
    sty = step_frac(w, p, a, 0, 1, &sdy);
    ox = step_corner(p->sx, (int32_t)w16q_prov_pic_x(w), a->x, stx, sdx);
    oy = step_corner(p->sy, (int32_t)w16q_prov_pic_y(w), a->y, sty, sdy);
    for (dy = -1; dy <= 1; dy++) {
        for (dx = -1; dx <= 1; dx++) {
            int32_t k = cover_find(ai, ox + dx, oy + dy);
            if (k >= 0) {
                return k;
            }
        }
    }
    return -1;
}

/* F360: 1 when the tile terrain_near last read is drawn still (its bare key has PMOD_KEY_STILL: the open sea) */
static PM_TLS int g_tn_still;           /* per compose thread, as g_px_far */

/* the terrain of the square under screen pixel p (see above): 1 with *c.  MODERN-47: never across the edge of the city
 * window's map box (csm_apart), as backdrop below: the units present lie just below the box, on the window's ground */
static int terrain_near(const Px *p, uint32_t *c)
{
    static const int8_t dir[4][2] = {{-1, 0}, {1, 0}, {0, -1}, {0, 1}};
    int32_t d;
    int k;
    int pl;
    g_px_far = 1;                           /* MODERN-22 */
    g_tn_still = 0;
    for (d = 1; d <= 48; d++) {
        reach_at(p->sx, p->sy, d + 1);      /* MODERN-27: (and step_of a pixel beyond) */
        for (k = 0; k < 4; k++) {
            int32_t x = p->sx + dir[k][0] * d;
            int32_t y = p->sy + dir[k][1] * d;
            size_t si;
            if (x < 0 || y < 0 || x >= M.w || y >= M.h || csm_apart(p->sx, p->sy, x, y)) {
                continue;
            }
            si = (size_t)y * (size_t)M.w + (size_t)x;
            for (pl = 0; pl < 2; pl++) {
                uint32_t w = pl == 0 ? M.top[si] : (M.below != NULL ? M.below[si] : W16_PROV_NONE);
                const PmodTile *t;
                int32_t st = 1;
                int32_t tx;
                int32_t ty;
                uint64_t next = UINT64_MAX;
                if (w16q_prov_kind(w) != W16_PROV_TILE) {
                    continue;
                }
                t = pmod_tile(w16q_prov_tile_dict(w));
                if (t == NULL || !t->bare_ok) {
                    continue;
                }
                if (pl == 0) {
                    Px q = *p;
                    q.sx = x;
                    q.sy = y;
                    st = step_of(w, &q, dir[k][0] != 0, dir[k][1] != 0);
                }
                tx = (int32_t)w16q_prov_tile_x(w) - dir[k][0] * d * st;
                ty = (int32_t)w16q_prov_tile_y(w) - dir[k][1] * d * st;
                if (tx < 0 || ty < 0 || tx >= 32 || ty >= 32) {
                    continue;               /* another square's tile */
                }
                if (!terrain_art(t->bare_key, t->terrain, (double)tx + (double)p->u / 65536.0 * st,
                                 (double)ty + (double)p->v / 65536.0 * st, p->fpx * st, p->fpy * st, c, &next)) {
                    return 0;
                }
                if (next != UINT64_MAX) {
                    anim_note(p->hx, p->hy, next);  /* composed again with the terrain's frames */
                }
                g_tn_still = (t->bare_key & PMOD_KEY_STILL) != 0u;   /* F360 */
                return 1;
            }
        }
    }
    return 0;
}

/* the art of the nearest pixel outside rectangle r along p's row or column (its classic colour without art): 1.
 * MODERN-47: never across the edge of the city window's map box (csm_apart): a fortified unit present, just below the
 * box, took the pixel above its walls' footprint, a square of the box, under the walls' top (a bar of the square's
 * sea or grass over the unit) instead of the window's ground beside it */
static int backdrop(const PmodPack *pk, const Px *p, const PresentRect *r, uint32_t *c)
{
    int32_t best = -1;
    int32_t bx = 0;
    int32_t by = 0;
    int32_t cand[4][2];
    int k;
    uint32_t w;
    uint32_t base;
    uint32_t a;
    int ok;
    int bl;
    Px q;
    g_px_far = 1;                           /* MODERN-22 */
    cand[0][0] = r->l - 1;
    cand[0][1] = p->sy;
    cand[1][0] = r->r;
    cand[1][1] = p->sy;
    cand[2][0] = p->sx;
    cand[2][1] = r->t - 1;
    cand[3][0] = p->sx;
    cand[3][1] = r->b;
    for (k = 0; k < 4; k++) {
        int32_t x = cand[k][0];
        int32_t y = cand[k][1];
        int32_t dist = (x > p->sx ? x - p->sx : p->sx - x) + (y > p->sy ? y - p->sy : p->sy - y);
        if (x < 0 || y < 0 || x >= M.w || y >= M.h || csm_apart(p->sx, p->sy, x, y)) {
            continue;
        }
        if (best < 0 || dist < best) {
            best = dist;
            bx = x;
            by = y;
        }
    }
    if (best < 0) {
        return 0;
    }
    reach_at(bx, by, 1);                    /* MODERN-27: (and the art there a pixel beyond: step_of) */
    w = word_at(bx, by);
    base = pal_at(bx, by);
    q = *p;
    q.sx = bx;
    q.sy = by;
    q.civ = base;
    q.civ_i1 = (int16_t)(M.idx[(size_t)by * (size_t)M.w + (size_t)bx] + 1);
    q.subst = 0;
    a = art_any(pk, w, &q, M.idx[(size_t)by * (size_t)M.w + (size_t)bx], &ok, &bl);
    *c = ok ? over(a, base, bl) : base;
    return 1;
}

/* F360: a claim of an ocean quarter piece of picture 200 (cells (20..27, 11): the coast's quarter sets, MODERN-20's
 * animated assets) */
static int sea_quarter(uint32_t w)
{
    const PmodPic *pp;
    uint32_t x;
    uint32_t y;
    if (w16q_prov_kind(w) != W16_PROV_PIC) {
        return 0;
    }
    pp = pmod_pic(w16q_prov_pic_id(w));
    x = w16q_prov_pic_x(w);
    y = w16q_prov_pic_y(w);
    return pp != NULL && pp->id == 200u && x >= 640u && x < 896u && y >= 352u && y < 384u;
}

static int stack_under(const PmodPack *pk, uint32_t w, uint32_t bw, const Px *p, uint32_t *under)
{
    uint32_t bk = w16q_prov_kind(bw);
    int32_t top_k = inst_index(pk, w, p);
    int32_t bel_k;
    int seen = 0;
    uint32_t c;
    int ok = 0;
    int bl = PMOD_BLEND_NORMAL;
    uint32_t ba;
    int still = 0;
    Px q = *p;
    q.subst = 0;
    if ((bk == W16_PROV_MATERIAL || bk == W16_PROV_NONE) && city_under_at(p->sx, p->sy, p, &c)) {
        *under = c;                         /* MODERN-17: no tribe-colour box under a city's art */
        return 1;
    }
    g_step_below = 1;
    bel_k = inst_index(pk, bw, p);
    g_step_below = 0;
    if (bk == W16_PROV_MATERIAL) {
        uint8_t ix = (uint8_t)w16q_prov_material_index(bw);
        c = ((uint32_t)M.rgb[3 * ix] << 16) | ((uint32_t)M.rgb[3 * ix + 1] << 8) | M.rgb[3 * ix + 2];
        pal_note(ix);                       /* MODERN-15 */
        ba = art_of(pk, bw, &q, &ok, &bl);
        *under = ok ? over(ba, c, bl) : c;
        return 1;
    }
    if (terrain_near(p, &c) || sq_terrain(p, &c)) {
        /* MODERN-31 (B4/B5): no TILE word along the pixel's row and column within its square (a railroad junction's
         * centre, its pieces' claims to the square's edges): the map square's terrain (sq_terrain), never the
         * backdrop's pixel next to the instance (a city name's ink or shadow, a unit) */
        still = g_tn_still;
        (void)cover_at_x(pk, p, &c, top_k, bel_k, &seen);
    } else if (top_k >= 0 && backdrop(pk, p, &C.c[top_k].fp, &c)) {
        seen = 0;
    } else {
        return 0;
    }
    /* F360: on a still sea square (a road or railroad in the open sea) the quarter piece below a road is the same
     * sea as the still terrain under it; its animated art would move under the road's translucent edge */
    if (bk == W16_PROV_PIC && !seen && !(still && sea_quarter(bw))) {
        g_step_below = 1;
        ba = art_of(pk, bw, &q, &ok, &bl);
        g_step_below = 0;
        if (ok) {
            c = over(ba, c, bl);
        }
    }
    *under = c;
    return 1;
}

/* ---- MODERN-13: covers off the map ------------------------------------------------------------------------------------
 * An asset with `cover` draws its art over its whole rectangle (and margin) off the map too, not only over its classic
 * silhouette: a parade figure, an attendant and its poses, a leader's body.  At a verified screen pixel of an instance's
 * footprint whose top claim is not TILE (terrain keeps 10.13's rule), GLYPH or CHROME (text and window chrome are later
 * UI), and which lies in the window of the instance's first claim (a later dialog is another window), the instance
 * draws unless the top claim lies above it:
 *  - the claim of another instance W lies above instance V when W's layer is higher; on the same layer when V is among
 *    the instances W's claims were drawn over (W's below words: W was drawn later), unless W is among V's; else, for
 *    two rectangles of the same picture of which one lies inside the other, the inner one (a part drawn onto the
 *    figure: a leader's eyes and mouth, an attendant's pose); else a W without `cover` is a backdrop (below V) and of two
 *    `cover` instances the one whose rectangle ends lower (the painter's order of the figures), then the larger, then
 *    the later found;
 *  - a claim of no instance (a picture without art, a fill, NONE) lies above V only when its below word is V's own
 *    claim (it was drawn over V).
 * The instances drawing at a pixel are drawn in that order over the pixel as composed.  At an instance's own claim the
 * stack starts from what lay below it instead: the below word's art over its classic colour, so a figure's transparent
 * art shows the backdrop, not the classic figure (when the below word is itself drawn by the stack, or NONE, the
 * nearest pixel along the row or column that no instance of the stack claims). */
#define COVER_STACK 16

/* the classic colour a word stands for (its picture's, tile's or fill's index): 1 with *rgb */
static int word_rgb(uint32_t w, uint32_t *rgb)
{
    uint32_t k = w16q_prov_kind(w);
    uint32_t ix;
    if (k == W16_PROV_PIC) {
        const PmodPic *pp = pmod_pic(w16q_prov_pic_id(w));
        uint32_t x = w16q_prov_pic_x(w);
        uint32_t y = w16q_prov_pic_y(w);
        if (pp == NULL || (int32_t)x >= pp->w || (int32_t)y >= pp->h) {
            return 0;
        }
        ix = pp->px[(size_t)y * (size_t)pp->w + x];
    } else if (k == W16_PROV_TILE) {
        const PmodTile *t = pmod_tile(w16q_prov_tile_dict(w));
        uint32_t x = w16q_prov_tile_x(w);
        uint32_t y = w16q_prov_tile_y(w);
        if (t == NULL || (int32_t)x >= t->w || (int32_t)y >= t->h) {
            return 0;
        }
        ix = t->ref[y * (uint32_t)t->w + x];
    } else if (k == W16_PROV_MATERIAL) {
        ix = w16q_prov_material_index(w);
    } else {
        return 0;
    }
    pal_note((int32_t)ix);                  /* MODERN-15 */
    *rgb = ((uint32_t)M.rgb[3 * ix] << 16) | ((uint32_t)M.rgb[3 * ix + 1] << 8) | M.rgb[3 * ix + 2];
    return 1;
}

static int under_has(const Cover *v, int32_t k)
{
    int32_t i;
    for (i = 0; i < v->nunder; i++) {
        if (v->under[i] == k) {
            return 1;
        }
    }
    return 0;
}

static int rect_inside(const PresentRect *a, const PresentRect *b)
{
    return a->l >= b->l && a->t >= b->t && a->r <= b->r && a->b <= b->b &&
           (a->l != b->l || a->t != b->t || a->r != b->r || a->b != b->b);
}

/* 1 when instance wk lies above instance vk (see above) */
static int inst_above(const PmodPack *pk, int32_t wk, int32_t vk)
{
    const Cover *W = &C.c[wk];
    const Cover *V = &C.c[vk];
    const PmodAsset *aw = &pk->assets[W->ai];
    const PmodAsset *av = &pk->assets[V->ai];
    if (aw->layer != av->layer) {
        return aw->layer > av->layer;
    }
    if (under_has(W, vk) != under_has(V, wk)) {
        return under_has(W, vk);
    }
    if (aw->pic == av->pic && rect_inside(&W->rc, &V->rc)) {
        return 1;
    }
    if (aw->pic == av->pic && rect_inside(&V->rc, &W->rc)) {
        return 0;
    }
    if (!aw->cover || !av->cover) {
        return !aw->cover ? 0 : 1;
    }
    if (W->rc.b != V->rc.b) {
        return W->rc.b > V->rc.b;
    }
    {
        /* standing on the same line: the larger in front (a leader's body between the attendants) */
        int64_t aw2 = (int64_t)(W->rc.r - W->rc.l) * (W->rc.b - W->rc.t);
        int64_t av2 = (int64_t)(V->rc.r - V->rc.l) * (V->rc.b - V->rc.t);
        if (aw2 != av2) {
            return aw2 > av2;
        }
    }
    return wk > vk;
}

/* the art over the classic colour of the nearest pixel along p's row or column whose top claim belongs to none of the
 * n instances s (and is no glyph or chrome): 1 with *c */
static int plain_near(const PmodPack *pk, const Px *p, const int32_t *s, int n, uint32_t *c)
{
    static const int8_t dir[4][2] = {{-1, 0}, {1, 0}, {0, -1}, {0, 1}};
    int32_t d;
    int k;
    g_px_far = 1;                           /* MODERN-22 */
    for (d = 1; d <= 64; d++) {
        reach_at(p->sx, p->sy, d + 1);      /* MODERN-27: (and the art there a pixel beyond: step_of) */
        for (k = 0; k < 4; k++) {
            int32_t x = p->sx + dir[k][0] * d;
            int32_t y = p->sy + dir[k][1] * d;
            size_t si;
            uint32_t w;
            uint32_t kk;
            uint32_t base;
            uint32_t a;
            int32_t own;
            int ok;
            int bl;
            int i;
            Px q;
            if (x < 0 || y < 0 || x >= M.w || y >= M.h) {
                continue;
            }
            si = (size_t)y * (size_t)M.w + (size_t)x;
            w = M.top[si];
            kk = w16q_prov_kind(w);
            if (kk == W16_PROV_GLYPH || kk == W16_PROV_CHROME || !pmod_verify(w, M.idx[si], NULL)) {
                continue;
            }
            own = C.pinst != NULL && C.npinst == (size_t)M.w * (size_t)M.h ? C.pinst[si] : -1;
            for (i = 0; i < n && s[i] != own; i++) {
            }
            if (i < n) {
                continue;
            }
            base = pal_at(x, y);
            q = *p;
            q.sx = x;
            q.sy = y;
            q.civ = base;
            q.civ_i1 = (int16_t)(M.idx[si] + 1);
            q.subst = 0;
            a = art_any(pk, w, &q, M.idx[si], &ok, &bl);
            *c = ok ? over(a, base, bl) : base;
            return 1;
        }
    }
    return 0;
}

/* the covers at screen pixel p (top word w, verified) over cur, the pixel as composed: 1 with *out when any drew */
static int cover_off(const PmodPack *pk, uint32_t w, const Px *p, uint32_t cur, uint32_t *out)
{
    int32_t cand[COVER_STACK];
    int32_t s[COVER_STACK];
    int nc = 0;
    int ns = 0;
    uint32_t k = w16q_prov_kind(w);
    int32_t own = -1;
    int32_t bown = -2;
    int32_t win;
    int32_t bi;
    int32_t j;
    int own_in = 0;
    int drew = 0;
    uint32_t c;
    int i;
    if (C.ncov == 0 || k == W16_PROV_TILE || k == W16_PROV_GLYPH || k == W16_PROV_CHROME || p->sx < 0 ||
        p->sy < 0 || p->sx >= M.w || p->sy >= M.h || C.bins == 0) {
        return 0;
    }
    bi = (p->sy / COVER_BIN) * C.bw + p->sx / COVER_BIN;
    for (j = 0; j < C.cnt[bi] && nc < COVER_STACK; j++) {
        int32_t vk = C.list[C.first[bi] + j];
        const Cover *v = &C.c[vk];
        if (pk->assets[v->ai].cover && p->sx >= v->fp.l && p->sx < v->fp.r && p->sy >= v->fp.t && p->sy < v->fp.b) {
            cand[nc++] = vk;
        }
    }
    if (nc == 0) {
        return 0;
    }
    win = pmod_ui_window_at(p->sx, p->sy);
    if (k == W16_PROV_PIC) {
        own = inst_index(pk, w, p);
    }
    for (i = 0; i < nc; i++) {
        own_in |= cand[i] == own && C.c[own].win == win;
    }
    for (i = 0; i < nc; i++) {
        int32_t vk = cand[i];
        if (C.c[vk].win != win) {
            continue;
        }
        if (vk != own && !own_in) {
            if (own >= 0) {
                if (inst_above(pk, own, vk)) {
                    continue;
                }
            } else {
                if (bown == -2) {
                    bown = M.below != NULL ? below_inst(pk, M.below[(size_t)p->sy * (size_t)M.w + (size_t)p->sx], p)
                                           : -1;
                }
                if (bown == vk) {
                    continue;           /* the claim was drawn over this instance */
                }
            }
        }
        /* in order: insertion, the instance below first */
        for (j = ns; j > 0 && inst_above(pk, s[j - 1], vk); j--) {
            s[j] = s[j - 1];
        }
        s[j] = vk;
        ns++;
    }
    if (ns == 0) {
        return 0;
    }
    c = cur;
    if (own_in) {
        /* the instance's own claim: from what lay below it */
        uint32_t bw = M.below != NULL ? M.below[(size_t)p->sy * (size_t)M.w + (size_t)p->sx] : W16_PROV_NONE;
        int32_t bk = w16q_prov_kind(bw) == W16_PROV_PIC ? below_inst(pk, bw, p) : -1;
        uint32_t base;
        for (i = 0; i < ns && s[i] != bk; i++) {
        }
        if (i == ns && word_rgb(bw, &base)) {
            int ok = 0;
            int bl = PMOD_BLEND_NORMAL;
            uint32_t ba;
            Px q = *p;
            q.subst = 0;
            q.civ = base;
            q.civ_i1 = 0;                       /* MODERN-15: word_rgb noted it */
            g_step_below = 1;
            ba = art_of(pk, bw, &q, &ok, &bl);
            g_step_below = 0;
            c = ok ? over(ba, base, bl) : base;
        } else if (!plain_near(pk, p, s, ns, &c)) {
            c = cur;
        }
    }
    for (i = 0; i < ns; i++) {
        uint32_t art;
        if (inst_art(pk, s[i], p, &art)) {
            c = over(art, c, pk->assets[C.c[s[i]].ai].e.blend);
            drew = 1;
        }
    }
    if (!drew) {
        return 0;
    }
    *out = c;
    return 1;
}

/* ---- the civ colour of a drawn instance (MODERN-06, design correction 10.17) ------------------------------------------
 * A tint mask's civ-colour parts take the civ colour of the whole drawn sprite: on the screen the brightest colour its
 * claims show through a ReplaceTileColor substitution (the civ's light colour; cover_build), in the zoom layer the same
 * found in the sprite's rectangle of the world canvas (a small cache keeps the pixel it came from and checks it again);
 * else the pixel's own colour when it shows one.  1 with *civ, 0 when the instance shows no civ colour. */
#define WCIV_N 64
static PM_TLS struct {
    int32_t ai;
    int64_t cx, cy;                 /* the rectangle's corner, world pixels */
    int64_t fx, fy;                 /* the substituted pixel it came from */
    uint32_t word;
    uint8_t ix;                     /* MODERN-32: its index then (another: the sprite is read again) */
    int grey;                       /* MODERN-32: a claim of the sprite showed through two substitutions */
    int ok;
} g_wciv[WCIV_N];

static int world_civ(const PmodAsset *a, int32_t ai, uint32_t w, const Px *p, uint32_t *civ, int *grey)
{
    int64_t cx = p->wx - ((int32_t)w16q_prov_pic_x(w) - a->x);
    int64_t cy = p->wy - ((int32_t)w16q_prov_pic_y(w) - a->y);
    uint32_t h = (uint32_t)ai * 2654435761u ^ (uint32_t)cx * 40503u ^ (uint32_t)cy * 97u;
    uint32_t best = 0u;
    int found = 0;
    int gr = 0;
    int32_t xx;
    int32_t yy;
    uint32_t ww;
    uint8_t ix;
    int s;
    int k = (int)((h ^ (h >> 11)) & (WCIV_N - 1));
    if (g_wciv[k].ok && g_wciv[k].ai == ai && g_wciv[k].cx == cx && g_wciv[k].cy == cy) {
        s = 0;
        if (p->wat(g_wciv[k].fx, g_wciv[k].fy, &ww, &ix) && ww == g_wciv[k].word && ix == g_wciv[k].ix &&
            pmod_verify(ww, ix, &s) && s) {
            *civ = ((uint32_t)M.rgb[3 * ix] << 16) | ((uint32_t)M.rgb[3 * ix + 1] << 8) | M.rgb[3 * ix + 2];
            *grey = g_wciv[k].grey;
            return 1;
        }
    }
    g_wciv[k].ok = 0;
    for (yy = 0; yy < a->h; yy++) {
        for (xx = 0; xx < a->w; xx++) {
            uint32_t c;
            s = 0;
            if (!p->wat(cx + xx, cy + yy, &ww, &ix) || w16q_prov_kind(ww) != W16_PROV_PIC ||
                w16q_prov_pic_id(ww) != w16q_prov_pic_id(w) || (int32_t)w16q_prov_pic_x(ww) != a->x + xx ||
                (int32_t)w16q_prov_pic_y(ww) != a->y + yy || !pmod_verify(ww, ix, &s) || !s) {
                continue;
            }
            c = ((uint32_t)M.rgb[3 * ix] << 16) | ((uint32_t)M.rgb[3 * ix + 1] << 8) | M.rgb[3 * ix + 2];
            if (s == 2) {
                gr = 1;                     /* MODERN-32 */
            }
            if (!found || luma(c) > luma(best)) {
                best = c;
                found = 1;
                g_wciv[k].ai = ai;
                g_wciv[k].cx = cx;
                g_wciv[k].cy = cy;
                g_wciv[k].fx = cx + xx;
                g_wciv[k].fy = cy + yy;
                g_wciv[k].word = ww;
                g_wciv[k].ix = ix;
                g_wciv[k].ok = 1;
            }
        }
    }
    if (found) {
        g_wciv[k].grey = gr;
        *civ = best;
        *grey = gr;
        return 1;
    }
    if (p->subst) {
        *civ = p->civ;
        *grey = p->subst == 2;
        return 1;
    }
    return 0;
}

/* *grey (MODERN-32): the instance is drawn in the sentry look */
static int inst_civ(const PmodAsset *a, int32_t ai, uint32_t w, const Px *p, uint32_t *civ, int *grey)
{
    *grey = 0;
    if (a->w != 0 && p->wat != NULL) {
        return world_civ(a, ai, w, p, civ, grey);
    }
    if (a->w != 0 && p->sx >= 0 && p->sy >= 0 && C.n > 0) {
        int32_t sdx;                    /* MODERN-49 */
        int32_t sdy;
        int32_t stx = step_frac(w, p, a, 1, 0, &sdx);
        int32_t sty = step_frac(w, p, a, 0, 1, &sdy);
        int32_t ox = step_corner(p->sx, (int32_t)w16q_prov_pic_x(w), a->x, stx, sdx);
        int32_t oy = step_corner(p->sy, (int32_t)w16q_prov_pic_y(w), a->y, sty, sdy);
        int32_t dx;
        int32_t dy;
        for (dy = -1; dy <= 1; dy++) {
            for (dx = -1; dx <= 1; dx++) {
                int32_t k = cover_find(ai, ox + dx, oy + dy);
                if (k >= 0 && C.c[k].has_civ) {
                    *civ = C.c[k].civ;
                    *grey = C.c[k].grey;
                    return 1;
                }
            }
        }
    }
    if (p->subst) {
        *civ = p->civ;
        *grey = p->subst == 2;
        return 1;
    }
    return 0;
}

/* ---- MODERN-03c: glyphs ---------------------------------------------------------------------------------------------
 * A glyph pixel (GLYPH, the text colour) shows the pack's glyph over the art of its nearest background pixel (the
 * original's: MATERIAL of an opaque background, or what lay under transparent text); a background pixel inside a
 * glyph's cell shows the pack glyph's ink over its own art (a smoother or bolder glyph reaches past the original's
 * pixels).  The text colour is the glyph pixel's palette colour times the art's RGB, by the art's alpha. */
static uint32_t mix(uint32_t under, uint32_t fg, uint32_t a)
{
    uint32_t r = (((fg >> 16) & 255u) * a + ((under >> 16) & 255u) * (255u - a) + 127u) / 255u;
    uint32_t g = (((fg >> 8) & 255u) * a + ((under >> 8) & 255u) * (255u - a) + 127u) / 255u;
    uint32_t b = ((fg & 255u) * a + (under & 255u) * (255u - a) + 127u) / 255u;
    return (r << 16) | (g << 8) | b;
}

/* MODERN-17: a city's name and size number in its tribe's colour, lifted toward white when darker than luma 112 */
uint32_t pmod_city_ink(uint32_t civ_rgb)
{
    uint32_t l = luma(civ_rgb);
    if (l < 112u) {
        civ_rgb = mix(civ_rgb, 0xFFFFFFu, ((112u - l) * 255u + (255u - l) - 1u) / (255u - l));
    }
    return civ_rgb & 0xFFFFFFu;
}

static uint32_t ink(uint32_t text, uint32_t art)
{
    uint32_t r = (((text >> 16) & 255u) * ((art >> 16) & 255u) + 127u) / 255u;
    uint32_t g = (((text >> 8) & 255u) * ((art >> 8) & 255u) + 127u) / 255u;
    uint32_t b = ((text & 255u) * (art & 255u) + 127u) / 255u;
    return (r << 16) | (g << 8) | b;
}

/* MODERN-17 (the pack's `ink`): dark text over dark art shows the pack's light ink instead (luma above) */
static uint32_t text_on(const PmodPack *pk, uint32_t text, uint32_t bg, uint32_t kind)
{
    /* only on the panels (a material's or the chrome's art): text over the map, a picture or a tile, its shadows
     * included, keeps its colour */
    if (pk->ink_dark > 0 && (kind == W16_PROV_MATERIAL || kind == W16_PROV_CHROME) &&
        luma(text) < (uint32_t)pk->ink_dark && luma(bg) < (uint32_t)pk->ink_dark) {
        /* DISPLAY-69 (I; the Intelligence Report's red "WAR" and the English line's green became the cream ink): a
         * saturated red- or green-dominant text colour carries meaning (a diplomatic state, a tribe): lifted toward
         * white until its luma reaches ink_dark, its hue kept (as pmod_city_ink); neutral and blue-dominant dark text
         * (MODERN-49: no classic navy) still takes the pack's light ink */
        uint32_t r = (text >> 16) & 255u;
        uint32_t g = (text >> 8) & 255u;
        uint32_t bl = text & 255u;
        uint32_t hi = r > g ? (r > bl ? r : bl) : (g > bl ? g : bl);
        uint32_t lo = r < g ? (r < bl ? r : bl) : (g < bl ? g : bl);
        uint32_t l = luma(text);
        if (hi - lo >= 32u && bl < hi && l < 255u) {
            uint32_t t = (uint32_t)pk->ink_dark;
            uint32_t a = ((t - l) * 255u + (255u - l) - 1u) / (255u - l);
            return mix(text, 0xFFFFFFu, a > 255u ? 255u : a) & 0xFFFFFFu;
        }
        return pk->ink_light;
    }
    return text;
}

uint32_t pmod_test_text_on(uint32_t text, uint32_t bg, uint32_t kind)
{
    return pmod_pack() != NULL ? text_on(pmod_pack(), text, bg, kind) : text;
}

/* MODERN-49 (1b): a coloured dark shadow (the Civilopedia titles' navy) under text text_on lifts shows grey, its
 * luma at least 24: the pack's light text over a neutral shadow, no classic blue */
static uint32_t shadow_on(const PmodPack *pk, uint32_t text, uint32_t bg, uint32_t kind)
{
    uint32_t r = (text >> 16) & 255u;
    uint32_t g = (text >> 8) & 255u;
    uint32_t b = text & 255u;
    uint32_t hi = r > g ? (r > b ? r : b) : (g > b ? g : b);
    uint32_t lo = r < g ? (r < b ? r : b) : (g < b ? g : b);
    uint32_t l;
    if (text_on(pk, text, bg, kind) == text || hi - lo < 32u) {
        return text;
    }
    l = luma(text);
    l = l < 24u ? 24u : l;
    return (l << 16) | (l << 8) | l;
}

/* MODERN-31 (B5, the user's video of 2026-11-06 UTC: "Calgary" with two dark dots over its "a", dark specks before its
 * "C"): what the compose draws under a translucent picture claim w at q's pixel, base its classic colour: the square
 * under a unit (sq_under), a stack's under (stack_under), else the art below over the classic colour (*classic set).
 * glyph_bg drew the claim's art over the classic colour: beside a city's name over a railroad the original's dark rail
 * pixel showed through the rail's gaps where the pack's glyph has no ink over the original's. */
static uint32_t claim_under(const PmodPack *pk, uint32_t w, const Px *q, uint32_t base, int *classic)
{
    uint32_t bw = M.below != NULL ? M.below[(size_t)q->sy * (size_t)M.w + (size_t)q->sx] : W16_PROV_NONE;
    uint32_t under = base;
    *classic = 1;
    if (M.below == NULL || w16q_prov_kind(w) != W16_PROV_PIC) {
        return base;
    }
    if ((g_ncvsq > 0 && sq_under(pk, w, bw, q, &under)) ||
        (w16q_prov_kind(bw) != W16_PROV_TILE && stack_under(pk, w, bw, q, &under))) {
        *classic = 0;
        return under;
    }
    {
        int bok = 0;
        int bbl = PMOD_BLEND_NORMAL;
        Px r = *q;
        uint32_t ba;
        r.subst = 0;
        ba = art_of(pk, bw, &r, &bok, &bbl);
        if (bok) {
            *classic = bbl != PMOD_BLEND_OPAQUE && !(bbl == PMOD_BLEND_NORMAL && (ba >> 24) == 255u);   /* over_dep */
            under = over(ba, base, bbl);
        }
    }
    return under;
}

/* the colour a glyph pixel's background shows: the nearest non-glyph pixel's art (else its classic colour); *kind its
 * provenance kind (W16_PROV_NONE without one) */
static uint32_t glyph_bg(const PmodPack *pk, const Px *p, uint32_t dflt, uint32_t *kind)
{
    /* MODERN-49 (1b, the lead's 2026-11-12 UTC: blue in the Civilopedia's "Tundra"): the first twelve as before, then
     * the ring out to three pixels.  The title's text has its shadow drawn twice (+1,+1 and +2,+2): a pixel of the
     * text beside both found no background within two pixels, took its own colour (kind NONE) and so kept the classic
     * blue, text_on lifting dark text on the panels only.  Past the ring, the eight directions out to eight pixels
     * (a letter's small counter, the "g" of "Advanced Flight", enclosed by the text and both shadows) */
    static const int8_t d[32][2] = {{-1, 0}, {1, 0}, {0, -1}, {0, 1}, {-2, 0}, {2, 0},
                                    {0, -2}, {0, 2}, {-1, -1}, {1, 1}, {1, -1}, {-1, 1},
                                    {-2, -1}, {2, -1}, {-2, 1}, {2, 1}, {-1, -2}, {1, -2}, {-1, 2}, {1, 2},
                                    {-3, 0}, {3, 0}, {0, -3}, {0, 3}, {-2, -2}, {2, -2}, {-2, 2}, {2, 2},
                                    {-3, -1}, {3, -1}, {-3, 1}, {3, 1}};
    static const int8_t e[8][2] = {{-1, 0}, {1, 0}, {0, -1}, {0, 1}, {-1, -1}, {1, -1}, {-1, 1}, {1, 1}};
    int i;
    for (i = 0; i < 32 + 5 * 8; i++) {
        int32_t x = p->sx + (i < 32 ? d[i][0] : e[(i - 32) % 8][0] * (4 + (i - 32) / 8));
        int32_t y = p->sy + (i < 32 ? d[i][1] : e[(i - 32) % 8][1] * (4 + (i - 32) / 8));
        uint32_t w = word_at(x, y);
        uint32_t base;
        uint32_t a;
        int ok;
        int bl;
        Px q = *p;
        if (x < 0 || y < 0 || x >= M.w || y >= M.h || w16q_prov_kind(w) == W16_PROV_GLYPH) {
            continue;
        }
        if ((w16q_prov_kind(w) == W16_PROV_MATERIAL || w16q_prov_kind(w) == W16_PROV_NONE) &&
            city_under_at(x, y, p, &base)) {
            *kind = W16_PROV_TILE;          /* MODERN-17: a city's box is the square's terrain */
            return base;
        }
        {
            uint8_t bix = M.idx[(size_t)y * (size_t)M.w + (size_t)x];
            base = ((uint32_t)M.rgb[3 * bix] << 16) | ((uint32_t)M.rgb[3 * bix + 1] << 8) | M.rgb[3 * bix + 2];
            q.sx = x;
            q.sy = y;
            q.civ = base;
            q.civ_i1 = (int16_t)(bix + 1);
            q.subst = 0;
            a = art_any(pk, w, &q, bix, &ok, &bl);
            *kind = w16q_prov_kind(w);
            if (ok && (bl == PMOD_BLEND_OPAQUE || (bl == PMOD_BLEND_NORMAL && (a >> 24) == 255u))) {
                /* MODERN-22: the art covers the classic colour, which the result does not read (a city's name over
                 * the map's water: its colour cycling composed the name again at every step) */
                return a & 0xFFFFFFu;
            }
            if (ok && bl == PMOD_BLEND_NORMAL && w16q_prov_kind(w) == W16_PROV_PIC) {
                int classic;
                uint32_t under = claim_under(pk, w, &q, base, &classic);   /* MODERN-31 (B5) */
                if (classic) {
                    pal_note(bix);
                }
                return over(a, under, bl) & 0xFFFFFFu;
            }
            pal_note(bix);                  /* MODERN-15 (pal_at): the classic colour shows */
            return ok ? over(a, base, bl) : base;
        }
    }
    pal_note(p->civ_i1 - 1);                /* MODERN-22: dflt is the pixel's own colour (glyph_px) */
    *kind = W16_PROV_NONE;
    return dflt;
}

/* MODERN-17: the glyph instances around a pixel (a character drawn at a cell origin: its words' face, character and
 * origin), each with a pixel it is the top word of (its colour).  Text drawn twice at a pixel's offset (the core's
 * shadows: dark first, the text over it; a bold double draw) is two instances whose cells overlap: the pixel shows
 * both glyphs' ink, the darker under the lighter (a glyph pixel keeps no word of the glyph under it, the planes'
 * opaque writes, so the order is the colours').  Pictures in their own colours (`own`, the gold coin) reach two
 * pixels and go over the text. */
typedef struct GInst {
    uint32_t w;                             /* a word of it: its face and character */
    int32_t ox, oy;                         /* its cell's origin on the screen */
    int32_t x, y;                           /* a pixel whose top word it is */
    int own;
    uint32_t text;                          /* its colour (not for own) */
    uint32_t order;                         /* under first */
} GInst;
#define GINST_MAX 8

static int csw_in(int32_t sx, int32_t sy);

/* MODERN-50 (the user's report of 2026-11-13 on New York's city screen: "Food Storage font size is too big to fit in
 * its area, and the font is garbled/wrong", the production heading "Mfg. Plant" "garbled and wrong"): the city
 * window's two pane headings are the core's white text on the panes' bands (MATERIAL 31).  Since MODERN-49 the style
 * overlay (pmsk.c paint_city) paints a band's inside as the stone over this composite, so the pack glyph's ink showed
 * only on the classic glyph's own pixels: a ragged, double-struck serif, the atlas glyph too tall for the strip.  A
 * glyph pixel of such a heading (in the city window's client, two pixels round it a 31 and no material but 31 and the
 * border's 0) is drawn as the band (no text, no ink round it); the overlay writes the headings in the panes' Modern
 * face, sized to fit (pmsk.c head_*).  The same test is pmsk.c's head_px */
static int glyph_head(int32_t x, int32_t y)
{
    int dy;
    int b31 = 0;
    if (!csw_in(x, y)) {                  /* off: no client rectangles */
        return 0;
    }
    for (dy = -2; dy <= 2; dy++) {
        int dx;
        for (dx = -2; dx <= 2; dx++) {
            uint32_t w;
            if (x + dx < 0 || y + dy < 0 || x + dx >= M.w || y + dy >= M.h) {
                continue;
            }
            w = word_at(x + dx, y + dy);
            if (w16q_prov_kind(w) == W16_PROV_MATERIAL) {
                uint32_t i = w16q_prov_material_index(w);
                if (i == 31u) {
                    b31 = 1;
                } else if (i != 0u) {
                    return 0;
                }
            } else if (w16q_prov_kind(w) != W16_PROV_GLYPH) {
                return 0;
            }
        }
    }
    return b31;
}

static int glyph_insts(const PmodPack *pk, const Px *p, GInst *g)
{
    static const int8_t d[25][2] = {{0, 0}, {-1, 0}, {1, 0}, {0, -1}, {0, 1}, {-1, -1}, {1, -1}, {-1, 1}, {1, 1},
                                    {-2, 0}, {2, 0}, {0, -2}, {0, 2}, {-2, -1}, {2, -1}, {-2, 1}, {2, 1},
                                    {-1, -2}, {1, -2}, {-1, 2}, {1, 2}, {-2, -2}, {2, -2}, {-2, 2}, {2, 2}};
    int n = 0;
    int i;
    for (i = 0; i < 25 && n < GINST_MAX; i++) {
        int32_t x = p->sx + d[i][0];
        int32_t y = p->sy + d[i][1];
        uint32_t w = word_at(x, y);
        int32_t ox;
        int32_t oy;
        int j;
        int own;
        if (w16q_prov_kind(w) != W16_PROV_GLYPH || glyph_head(x, y)) {
            continue;                       /* MODERN-50: a city pane heading's glyph: the overlay's text */
        }
        ox = x - (int32_t)w16q_prov_glyph_x(w);
        oy = y - (int32_t)w16q_prov_glyph_y(w);
        for (j = 0; j < n; j++) {
            if (g[j].ox == ox && g[j].oy == oy && w16q_prov_glyph_face(g[j].w) == w16q_prov_glyph_face(w) &&
                w16q_prov_glyph_char(g[j].w) == w16q_prov_glyph_char(w)) {
                break;
            }
        }
        if (j < n) {
            continue;
        }
        own = pmod_ui_glyph_own(pk, w);
        if (i >= 9 && !own) {
            continue;                       /* text reaches one pixel past its ink */
        }
        g[n].w = w;
        g[n].ox = ox;
        g[n].oy = oy;
        g[n].x = x;
        g[n].y = y;
        g[n].own = own;
        g[n].text = 0u;
        g[n].order = 0u;
        n++;
    }
    return n;
}

/* 1 when the instance is a shadow: beside a pixel of it, the same character a pixel away in a lighter colour.
 * MODERN-49 (1b): or two pixels away (the Civilopedia's titles: navy shadows at +1,+1 and +2,+2 under the blue text;
 * the deeper one's pixels lie two from the text's) */
static int glyph_shadow(const GInst *q)
{
    uint32_t mine = luma(q->text);
    int dy;
    for (dy = -2; dy <= 2; dy++) {
        int dx;
        for (dx = -2; dx <= 2; dx++) {
            int32_t x = q->x + dx;
            int32_t y = q->y + dy;
            uint32_t w = word_at(x, y);
            int32_t ox;
            int32_t oy;
            if (w16q_prov_kind(w) != W16_PROV_GLYPH || w16q_prov_glyph_face(w) != w16q_prov_glyph_face(q->w) ||
                w16q_prov_glyph_char(w) != w16q_prov_glyph_char(q->w)) {
                continue;
            }
            ox = x - (int32_t)w16q_prov_glyph_x(w);
            oy = y - (int32_t)w16q_prov_glyph_y(w);
            if (x < 0 || y < 0 || x >= M.w || y >= M.h) {
                continue;
            }
            if ((ox != q->ox || oy != q->oy) && ox - q->ox >= -2 && ox - q->ox <= 2 && oy - q->oy >= -2 &&
                oy - q->oy <= 2 && (dx * dx <= 1 && dy * dy <= 1 ? 1 : ox - q->ox != 0 && oy - q->oy != 0) &&
                luma(pal_at(x, y)) > mine) {
                return 1;
            }
        }
    }
    return 0;
}

/* the glyph instances around p over base (the panel's art; kind its provenance kind for text_on): 1 when one drew */
static int glyph_stack(const PmodPack *pk, const Px *p, uint32_t base, uint32_t kind, uint32_t *out)
{
    GInst g[GINST_MAX];
    int idx[GINST_MAX];
    int n = glyph_insts(pk, p, g);
    int i;
    int drew = 0;
    uint32_t cur = base;
    for (i = 0; i < n; i++) {
        int j;
        if (!g[i].own) {
            uint8_t ix = M.idx[(size_t)g[i].y * (size_t)M.w + (size_t)g[i].x];
            /* MODERN-17: a city's name (MODERN-22: its tribe's colour, not the palette's entry of its yellow) */
            if (!label_ink(g[i].x, g[i].y, ix, &g[i].text)) {
                g[i].text = g[i].x == p->sx && g[i].y == p->sy ? (pal_note(ix), p->civ) : pal_at(g[i].x, g[i].y);
            }
            if (!glyph_shadow(&g[i])) {
                g[i].text = text_on(pk, g[i].text, base, kind);     /* a shadow stays dark */
            } else {
                g[i].text = shadow_on(pk, g[i].text, base, kind);   /* MODERN-49 (1b) */
            }
            g[i].order = luma(g[i].text);
        } else {
            g[i].order = 0x10000u;          /* the pictures over the text */
        }
        for (j = i; j > 0 && g[idx[j - 1]].order > g[i].order; j--) {
            idx[j] = idx[j - 1];            /* stable: equal colours in the order found */
        }
        idx[j] = i;
    }
    for (i = 0; i < n; i++) {
        const GInst *q = &g[idx[i]];
        uint32_t a;
        double gx = (double)(p->sx - q->ox) + (double)p->u / 65536.0;
        double gy = (double)(p->sy - q->oy) + (double)p->v / 65536.0;
        if (pmod_ui_glyph(pk, q->w, gx, gy, p->fpx, &a) && (a >> 24) != 0u) {
            cur = mix(cur, q->own ? a & 0xFFFFFFu : ink(q->text, a), a >> 24);
            drew = 1;
        }
    }
    *out = cur;
    return drew;
}

/* a GLYPH pixel: 1 with *out */
static int glyph_px(const PmodPack *pk, uint32_t w, const Px *p, uint32_t *out)
{
    uint32_t a;
    uint32_t kind;
    uint32_t bg;
    double gx = (double)w16q_prov_glyph_x(w) + (double)p->u / 65536.0;
    double gy = (double)w16q_prov_glyph_y(w) + (double)p->v / 65536.0;
    int t0 = g_px_time;
    int u0 = pmod_time_used;
    if (!pmod_ui_glyph(pk, w, gx, gy, p->fpx, &a)) {
        return 0;
    }
    if (glyph_head(p->sx, p->sy)) {
        /* MODERN-50: a city pane heading's glyph pixel shows the band (MATERIAL 31's art), as if the core had drawn
         * no text there; any other glyph's ink near it as usual (glyph_stack) */
        int ok = 0;
        int bl = PMOD_BLEND_NORMAL;
        Px q = *p;
        uint32_t m;
        q.subst = 0;
        m = art_of(pk, w16q_prov_material(31u), &q, &ok, &bl);
        if (!ok) {
            return 0;
        }
        (void)glyph_stack(pk, p, over(m, p->civ, bl) & 0xFFFFFFu, W16_PROV_MATERIAL, out);
        return 1;
    }
    /* the text colour: glyph_stack notes the pixel's entry, unless it is a city's name (MODERN-22) */
    bg = glyph_bg(pk, p, p->civ, &kind);
    if (((g_px_time && !t0) || (pmod_time_used && !u0)) && kind != W16_PROV_MATERIAL && kind != W16_PROV_CHROME) {
        /* MODERN-22: the background read the time (animated terrain under a city's name): where the glyphs cover it
         * wholly the pixel does not show it (glyph_stack is monotone in its base but on the panels, text_on) */
        int t1 = g_px_time;
        int u1 = pmod_time_used;
        uint32_t lo;
        uint32_t hi;
        g_px_time = t0;
        pmod_time_used = u0;
        (void)glyph_stack(pk, p, 0u, kind, &lo);
        (void)glyph_stack(pk, p, 0xFFFFFFu, kind, &hi);
        if ((lo & 0xFFFFFFu) == (hi & 0xFFFFFFu)) {
            *out = lo;
            return 1;
        }
        g_px_time |= t1;
        pmod_time_used |= u1;
    }
    (void)glyph_stack(pk, p, bg, kind, out);
    return 1;
}

/* MODERN-15: per screen pixel 1 when one of its eight neighbours is a GLYPH pixel (MODERN-17: or a pixel two away is
 * one of an `own` cell, pmod_ui_glyph_own), made again after a mirror change or with another pack (glyph_edge looks
 * at every pixel the compose draws; most have no glyph around them) */
static uint8_t *g_gn;
static int32_t g_gn_w, g_gn_h;
static uint32_t g_gn_gen;
static const PmodPack *g_gn_pk;
/* MODERN-42: the mirror's pixels changed since glyph_near was made (mirror_rect's changed rows), or g_gn_all: every
 * one (a scroll shift, a new mirror).  It was made again over the whole screen at each change: a unit's blink scanned
 * 3.9 million words at 2560 x 1508 (about 2 % of the windowless idle's main thread) */
static PresentRect g_gn_dirty;
static int g_gn_all = 1;

static void gn_dirty(const PresentRect *r)
{
    if (r->r <= r->l || r->b <= r->t) {
        return;
    }
    if (g_gn_dirty.r <= g_gn_dirty.l || g_gn_dirty.b <= g_gn_dirty.t) {
        g_gn_dirty = *r;
        return;
    }
    g_gn_dirty.l = r->l < g_gn_dirty.l ? r->l : g_gn_dirty.l;
    g_gn_dirty.t = r->t < g_gn_dirty.t ? r->t : g_gn_dirty.t;
    g_gn_dirty.r = r->r > g_gn_dirty.r ? r->r : g_gn_dirty.r;
    g_gn_dirty.b = r->b > g_gn_dirty.b ? r->b : g_gn_dirty.b;
}

/* the marks of rectangle a (screen; the rest kept): from the glyph pixels two pixels around it, as the whole make */
static void gn_make(const PmodPack *pk, const PresentRect *a)
{
    int32_t x;
    int32_t y;
    int32_t y0 = a->t - 2 < 0 ? 0 : a->t - 2;
    int32_t y1 = a->b + 2 > M.h ? M.h : a->b + 2;
    int32_t x0 = a->l - 2 < 0 ? 0 : a->l - 2;
    int32_t x1 = a->r + 2 > M.w ? M.w : a->r + 2;
    for (y = a->t; y < a->b; y++) {
        memset(g_gn + (size_t)y * (size_t)M.w + (size_t)a->l, 0, (size_t)(a->r - a->l));
    }
    for (y = y0; y < y1 && M.top != NULL; y++) {
        for (x = x0; x < x1; x++) {
            int32_t yy;
            if (w16q_prov_kind(M.top[(size_t)y * (size_t)M.w + (size_t)x]) != W16_PROV_GLYPH) {
                continue;
            }
            {
                int32_t r = pmod_ui_glyph_own(pk, M.top[(size_t)y * (size_t)M.w + (size_t)x]) ? 2 : 1;
                for (yy = y - r; yy <= y + r; yy++) {
                    int32_t xx;
                    for (xx = x - r; xx <= x + r; xx++) {
                        if ((xx != x || yy != y) && xx >= a->l && yy >= a->t && xx < a->r && yy < a->b) {
                            g_gn[(size_t)yy * (size_t)M.w + (size_t)xx] = 1u;
                        }
                    }
                }
            }
        }
    }
}

static const uint8_t *glyph_near(const PmodPack *pk)
{
    PresentRect a;
    if (g_gn != NULL && g_gn_w == M.w && g_gn_h == M.h && g_gn_gen == g_mgen && g_gn_pk == pk && !g_gn_all) {
        return g_gn;
    }
    if (g_gn == NULL || g_gn_w != M.w || g_gn_h != M.h || g_gn_pk != pk || g_gn_all) {
        if (g_gn == NULL || g_gn_w != M.w || g_gn_h != M.h) {
            host_free(g_gn);
            g_gn = (uint8_t *)host_alloc((size_t)M.w * (size_t)M.h + 1u);
            g_gn_w = M.w;
            g_gn_h = M.h;
        }
        a.l = 0;
        a.t = 0;
        a.r = M.w;
        a.b = M.h;
    } else {
        /* MODERN-42: only the marks a changed pixel can alter (two pixels around it) */
        a = g_gn_dirty;
        a.l -= 2;
        a.t -= 2;
        a.r += 2;
        a.b += 2;
        present_rect_clip(&a, M.w, M.h);
    }
    if (a.r > a.l && a.b > a.t) {
        gn_make(pk, &a);
    }
    memset(&g_gn_dirty, 0, sizeof g_gn_dirty);
    g_gn_all = 0;
    g_gn_gen = g_mgen;
    g_gn_pk = pk;
    return g_gn;
}

/* a pixel next to a glyph pixel, inside that glyph's cell: the ink over cur; 1 when it drew.  MODERN-17: every
 * glyph around it (glyph_stack: a shadow's and its text's ink both), an `own` cell's picture (the gold coin, its
 * disc wider than the original's ring of ink) two pixels, in its own colours */
static int glyph_edge(const PmodPack *pk, const Px *p, uint32_t cur, uint32_t *out)
{
    if (!g_nocache && p->sx >= 0 && p->sy >= 0 && p->sx < M.w && p->sy < M.h && M.idx != NULL &&
        !glyph_near(pk)[(size_t)p->sy * (size_t)M.w + (size_t)p->sx]) {
        return 0;                           /* MODERN-15 */
    }
    if (p->sx < 0 || p->sy < 0 || p->sx >= M.w || p->sy >= M.h || M.idx == NULL) {
        return 0;
    }
    return glyph_stack(pk, p, cur, w16q_prov_kind(word_at(p->sx, p->sy)), out);
}

/* any kind's art but GLYPH's: PIC, TILE, MATERIAL (verified), CHROME, else the rules */
static uint32_t art_any(const PmodPack *pk, uint32_t w, const Px *p, uint8_t ix, int *ok, int *blend)
{
    uint32_t k = w16q_prov_kind(w);
    uint32_t a = 0u;
    *ok = 0;
    *blend = PMOD_BLEND_NORMAL;
    if (k == W16_PROV_CHROME) {
        g_px_pos = 1;                           /* MODERN-27 */
        a = pmod_ui_chrome(pk, w, p->sx, p->sy, p->u, p->v, p->fpx, p->fpy, p->hx, p->hy, ok, blend);
    } else if (k == W16_PROV_PIC || k == W16_PROV_TILE || k == W16_PROV_MATERIAL) {
        int subst = 0;
        if (pmod_verify(w, ix, &subst)) {
            a = art_of(pk, w, p, ok, blend);
        }
    }
    if (!*ok && pk->nrules > 0 && !rule_line(w, p)) {
        g_px_pos = 1;                           /* MODERN-27 */
        a = pmod_ui_rule(pk, w, p->sx, p->sy, p->fpx, p->fpy, p->hx, p->hy, ok, blend);
    }
    return a;
}

/* ---- the compose -------------------------------------------------------------------------------------------------- */
/* ---- MODERN-06: the animated terrain's planes ------------------------------------------------------------------ */
/* A step's composites: per (key, terrain, level) the frames' cross-fade made once per step (the compose
 * cross-fades two samples instead; the two differ by rounding only), and sampled in 16.16 fixed point. */
#define PREP_N 1024
typedef struct Prep {
    uint32_t key;
    int16_t ter;
    uint8_t level;
    uint8_t used;
    uint32_t step;                  /* the step it was made for */
    int32_t cell;
    uint64_t next;
    size_t cap;
    uint32_t *px;                   /* cell x cell ARGB */
} Prep;
static Prep *g_prep;
static int g_nprep;
static uint32_t g_step;

static void prep_free(void)
{
    int i;
    if (g_prep == NULL) {
        return;
    }
    for (i = 0; i < PREP_N; i++) {
        host_free(g_prep[i].px);
    }
    host_free(g_prep);
    g_prep = NULL;
    g_nprep = 0;
}

/* a new step: the prepared composites of the last are made again on use (the table emptied when half full) */
static void prep_step(void)
{
    g_step++;
    if (g_nprep >= PREP_N / 2) {
        prep_free();
    }
}

static const Prep *prep_get(uint32_t key, int ter, int level)
{
    uint32_t h = (key * 2654435761u) ^ (uint32_t)(ter * 40503) ^ (uint32_t)level * 7919u;
    Prep *e = NULL;
    const uint32_t *c0;
    const uint32_t *c1;
    uint64_t n1;
    uint32_t w1;
    uint32_t w256 = 0u;
    int32_t cell = 0;
    int32_t c1cell = 0;
    size_t n;
    size_t i;
    int k;
    if (g_prep == NULL) {
        g_prep = (Prep *)host_alloc((size_t)PREP_N * sizeof(Prep));
        memset(g_prep, 0, (size_t)PREP_N * sizeof(Prep));
    }
    for (k = 0; k < PREP_N; k++) {
        Prep *q = &g_prep[(h + (uint32_t)k) & (PREP_N - 1)];
        if (!q->used) {
            if (g_nprep >= PREP_N * 3 / 4) {
                return NULL;                    /* full until the next step */
            }
            e = q;
            e->used = 1u;
            e->key = key;
            e->ter = (int16_t)ter;
            e->level = (uint8_t)level;
            e->step = g_step - 1u;
            g_nprep++;
            break;
        }
        if (q->key == key && q->ter == ter && q->level == level) {
            e = q;
            break;
        }
    }
    if (e == NULL) {
        return NULL;
    }
    if (e->step == g_step) {
        return e->px != NULL ? e : NULL;
    }
    e->step = g_step;
    c0 = composite(key, ter, level, 0, &cell, &e->next, &w256);
    if (c0 == NULL) {
        return NULL;
    }
    n = (size_t)cell * (size_t)cell;
    if (e->cap < n) {
        host_free(e->px);
        e->px = (uint32_t *)host_alloc(n * sizeof(uint32_t));
        e->cap = n;
    }
    memcpy(e->px, c0, n * sizeof(uint32_t));   /* copied: making the next frames' may empty the cache */
    e->cell = cell;
    if (w256 != 0u) {
        c1 = composite(key, ter, level, 1, &c1cell, &n1, &w1);
        if (c1 != NULL && c1cell == cell) {
            for (i = 0u; i < n; i++) {
                e->px[i] = lerp_argb(e->px[i], c1[i], w256);
            }
        }
    }
    return e;
}

/* bilinear at (X, Y), 16.16 image pixels (pixel centres at .5), the edges clamped; 8-bit weights, two channels at a
 * time */
static uint32_t fbil(const uint32_t *px, int32_t n, int32_t X, int32_t Y)
{
    int32_t x = X - 32768;
    int32_t y = Y - 32768;
    int32_t x0 = x >> 16;
    int32_t y0 = y >> 16;
    uint32_t ax = ((uint32_t)x >> 8) & 255u;
    uint32_t ay = ((uint32_t)y >> 8) & 255u;
    int32_t x1 = x0 + 1;
    int32_t y1 = y0 + 1;
    uint32_t c00;
    uint32_t c01;
    uint32_t c10;
    uint32_t c11;
    uint32_t t0;
    uint32_t t1;
    uint32_t b0;
    uint32_t b1;
    uint32_t rb;
    uint32_t ag;
    x0 = x0 < 0 ? 0 : x0 >= n ? n - 1 : x0;
    x1 = x1 < 0 ? 0 : x1 >= n ? n - 1 : x1;
    y0 = y0 < 0 ? 0 : y0 >= n ? n - 1 : y0;
    y1 = y1 < 0 ? 0 : y1 >= n ? n - 1 : y1;
    c00 = px[(size_t)y0 * (size_t)n + (size_t)x0];
    c01 = px[(size_t)y0 * (size_t)n + (size_t)x1];
    c10 = px[(size_t)y1 * (size_t)n + (size_t)x0];
    c11 = px[(size_t)y1 * (size_t)n + (size_t)x1];
    t0 = (((c00 & 0xFF00FFu) * (256u - ax) + (c01 & 0xFF00FFu) * ax + 0x800080u) >> 8) & 0xFF00FFu;
    t1 = ((((c00 >> 8) & 0xFF00FFu) * (256u - ax) + ((c01 >> 8) & 0xFF00FFu) * ax + 0x800080u) >> 8) & 0xFF00FFu;
    b0 = (((c10 & 0xFF00FFu) * (256u - ax) + (c11 & 0xFF00FFu) * ax + 0x800080u) >> 8) & 0xFF00FFu;
    b1 = ((((c10 >> 8) & 0xFF00FFu) * (256u - ax) + ((c11 >> 8) & 0xFF00FFu) * ax + 0x800080u) >> 8) & 0xFF00FFu;
    rb = ((t0 * (256u - ay) + b0 * ay + 0x800080u) >> 8) & 0xFF00FFu;
    ag = ((t1 * (256u - ay) + b1 * ay + 0x800080u) >> 8) & 0xFF00FFu;
    return rb | (ag << 8);
}

/* sample() in fixed point: (X, Y) 16.16 image pixels, the footprint f (image pixels per host pixel, 16.16): a box
 * of up to 4 x 4 bilinear taps when it exceeds 1.5 */
static uint32_t fsample(const uint32_t *px, int32_t n, int32_t X, int32_t Y, int32_t FX, int32_t FY)
{
    int nx = FX > 98304 ? (FX > 262144 ? 4 : (FX + 32768) >> 16) : 1;
    int ny = FY > 98304 ? (FY > 262144 ? 4 : (FY + 32768) >> 16) : 1;
    uint32_t s[4] = {0u, 0u, 0u, 0u};
    uint32_t m;
    int i;
    int j;
    if (nx == 1 && ny == 1) {
        return fbil(px, n, X, Y);
    }
    for (j = 0; j < ny; j++) {
        int32_t ty = Y + (int32_t)(((int64_t)FY * (2 * j + 1)) / (2 * ny)) - FY / 2;
        for (i = 0; i < nx; i++) {
            int32_t tx = X + (int32_t)(((int64_t)FX * (2 * i + 1)) / (2 * nx)) - FX / 2;
            uint32_t c = fbil(px, n, tx, ty);
            s[0] += c >> 24;
            s[1] += (c >> 16) & 255u;
            s[2] += (c >> 8) & 255u;
            s[3] += c & 255u;
        }
    }
    m = (uint32_t)(nx * ny);
    return (((s[0] + m / 2u) / m) << 24) | (((s[1] + m / 2u) / m) << 16) | (((s[2] + m / 2u) / m) << 8) |
           ((s[3] + m / 2u) / m);
}

/* the next step after one that began at host time t0 (us): the frames' boundary, but at least four times the step's
 * own cost later, so a large animated view takes at most about a fifth of the time */
static uint64_t step_next(uint64_t next, uint64_t t0)
{
    uint64_t t1 = host_now_us();
    uint64_t least = g_now_ms + (t1 > t0 ? 4u * ((t1 - t0) / 1000u) : 0u);
    if (next == UINT64_MAX) {
        next = g_now_ms + PMOD_LERP_MS;
    }
    return next > least ? next : least;
}

static void ap_clear(void)
{
    if (g_ap != NULL) {
        memset(g_ap, 0, (size_t)g_ap_w * (size_t)g_ap_h * sizeof(APx));
        tf_all(TF_SPEC);                    /* MODERN-22: an entry gone (its pixel a job, unless composed again) */
    }
    if (g_ae != NULL) {
        memset(g_ae, 0, (size_t)AE_N * sizeof(AEnt));
    }
    g_nae = 0;
    memset(&g_tanim, 0, sizeof g_tanim);
    g_tanim_any = 0;
}

static void ap_free(void)
{
    prep_free();
    host_free(g_ap);
    host_free(g_apc);
    host_free(g_apv);
    host_free(g_ae);
    host_free(g_lp);
    g_ap = NULL;
    g_apc = NULL;
    g_apv = NULL;
    g_ae = NULL;
    g_lp = NULL;
    g_ap_w = 0;
    g_ap_h = 0;
    g_lp_w = 0;
    g_lp_h = 0;
    g_nae = 0;
    memset(&g_tanim, 0, sizeof g_tanim);
    g_tanim_any = 0;
}

static uint16_t ap_coord(double v)
{
    double t = v * 2048.0 + 0.5;
    return (uint16_t)(t < 0.0 ? 0.0 : t > 65535.0 ? 65535.0 : t);
}

/* the entry of (key, terrain, footprint): its index + 1, or 0 when the table is full */
static uint16_t ap_entry(uint32_t key, int ter, float fx, float fy)
{
    uint32_t h = (key * 2654435761u) ^ (uint32_t)(ter * 40503) ^ (uint32_t)(fx * 1024.0f) * 97u ^
                 (uint32_t)(fy * 1024.0f) * 131u;
    int i;
    if (g_ae == NULL) {
        g_ae = (AEnt *)host_alloc((size_t)AE_N * sizeof(AEnt));
        memset(g_ae, 0, (size_t)AE_N * sizeof(AEnt));
    }
    for (i = 0; i < AE_N; i++) {
        int j = (int)((h + (uint32_t)i) & (AE_N - 1));
        AEnt *e = &g_ae[j];
        if (!e->used) {
            if (g_nae >= AE_N * 3 / 4) {
                return 0u;
            }
            e->used = 1u;
            e->key = key;
            e->ter = (int16_t)ter;
            e->fx = fx;
            e->fy = fy;
            e->level = pmod_pack() != NULL
                           ? (int8_t)terrain_level(&pmod_pack()->terrain,
                                                   (fx > fy ? fx : fy) * pmod_pack()->terrain.cell / 32.0)
                           : 0;
            g_nae++;
            return (uint16_t)(j + 1);
        }
        if (e->key == key && e->ter == ter && e->fx == fx && e->fy == fy) {
            return (uint16_t)(j + 1);
        }
    }
    return 0u;
}

static void tanim_note(int32_t hx, int32_t hy, uint64_t next)
{
    PresentRect r;
    PresentRect *u = g_band != NULL ? &g_band->tanim : &g_tanim;   /* MODERN-24: the band's, joined after the bands */
    uint64_t *n = g_band != NULL ? &g_band->tanim_next : &g_tanim_next;
    int *any = g_band != NULL ? &g_band->tanim_any : &g_tanim_any;
    r.l = hx;
    r.t = hy;
    r.r = hx + 1;
    r.b = hy + 1;
    present_rect_union(u, &r);
    if (!*any || next < *n) {
        *n = next;
    }
    *any = 1;
}

/* the compose drew client pixel p->hx, p->hy from animated terrain (g_pa): alone, it is sampled again at the
 * next step by itself; mixed with anything else (covers, a translucent claim over it, a glyph's edge) it is
 * composed again (anim_note) */
static void ap_note(const Px *p, int mixed, uint64_t next, int32_t cw, int32_t ch, int cov, uint32_t cart,
                    uint32_t col)
{
    uint16_t e = 0u;
    if (next == UINT64_MAX) {
        next = g_pa.next;
    }
    if (!mixed) {
        if (pmod_par) {
            host_par_lock(PM_LK_AP);            /* MODERN-24: the plane made and the entries found by one band */
        }
        if (g_ap == NULL) {
            APx *m = (APx *)host_alloc((size_t)cw * (size_t)ch * sizeof(APx));
            g_apc = (uint32_t *)host_alloc((size_t)cw * (size_t)ch * sizeof(uint32_t));
            g_apv = (uint32_t *)host_alloc((size_t)cw * (size_t)ch * sizeof(uint32_t));
            g_ap_w = cw;
            g_ap_h = ch;
            memset(m, 0, (size_t)cw * (size_t)ch * sizeof(APx));
            *(APx *volatile *)&g_ap = m;        /* MODERN-24: the others first */
        }
        e = ap_entry(g_pa.key, g_pa.ter, (float)g_pa.fx, (float)g_pa.fy);
        if (pmod_par) {
            host_par_unlock(PM_LK_AP);
        }
    }
    if (e == 0u) {
        anim_note(p->hx, p->hy, next);
        return;
    }
    {
        APx *a = &g_ap[(size_t)p->hy * (size_t)cw + (size_t)p->hx];
        a->e = e;
        a->x = ap_coord(g_pa.x);
        a->y = ap_coord(g_pa.y);
        a->cov = (uint16_t)cov;             /* MODERN-18 */
        if (cov != 0) {
            g_apc[(size_t)p->hy * (size_t)cw + (size_t)p->hx] = cart;
        }
        g_apv[(size_t)p->hy * (size_t)cw + (size_t)p->hx] = col;
    }
    g_px_apx = 1;                           /* MODERN-27 */
    tanim_note(p->hx, p->hy, next);
}

static int anim_terrain_body(uint32_t *view, int32_t cw, int32_t ch, uint64_t now_us, PresentRect *out);

int pmod_anim_terrain(uint32_t *view, int32_t cw, int32_t ch, uint64_t now_us, PresentRect *out)
{
    uint64_t psp0 = pspeed_on ? host_now_us() : 0u;   /* MODERN-23: the speed log */
    int r = anim_terrain_body(view, cw, ch, now_us, out);
    if (r) {
        pspeed_add(PSP_ANIM, psp0);
    }
    return r;
}

/* MODERN-28: a step's rows y0 .. y1 - 1 (a band of them: their view and g_apv pixels only), their noted and written
 * pixels into *tanim and *out (any), the least next step into *next.  The step's entries were made before (at_entries:
 * prep_get only finds them here).  At integer scales the steps took about 40 % of the core's thread at idle (each
 * animated client pixel sampled); their bands now run on the pool's threads */
#define AT_BANDS 64
typedef struct AtBand {
    PresentRect tanim, out;
    int tanim_any, any;
    uint64_t next;
} AtBand;
static struct {
    uint32_t *view;
    int32_t cw;
    PresentRect r;
    const PresentRect *lr;
    int nlr;
    int nb;
    int rev;                        /* tests (pmod_test_par): the bands last first on this thread */
    AtBand b[AT_BANDS];
} g_at;
static int g_par_test;              /* pmod_test_par (below) */

/* client pixel (hx, hy) under the map layer's clip (it draws its own terrain there) */
static int at_layer(const PresentRect *lr, int nlr, int32_t hx, int32_t hy)
{
    int k;
    for (k = 0; k < nlr; k++) {
        if (hx >= lr[k].l && hx < lr[k].r && hy >= lr[k].t && hy < lr[k].b) {
            return 1;
        }
    }
    return 0;
}

/* The step's entries are made (prep_get) before the bands sample them, in the order the rows' samples ask for them (a
 * row's runs of one entry, left to right, rows top down): the table fills (PREP_N) as the serial step's did.
 * MODERN-28 (item 7: that serial scan, each animated client pixel looked at, was the largest part of the core's thread
 * at idle at integer scale): each band's first uses of an entry in its rows' order (atd_band, on the pool), then made
 * on the core's thread band by band, each entry once (atd_make).  prep_get's first call for an entry in a step is the
 * one that makes it (or finds the table full); its later calls only look: the same first calls in the same order, the
 * same table.  Tests (pmod_test_par) check the order against the serial scan's (g_atd_bad) */
static struct {
    uint16_t *e;
    int32_t n, cap;
    uint32_t seen[2048];            /* the entries' bits (a[].e is 16 bits) */
} g_atd[AT_BANDS];
static uint32_t g_atd_seen[2048];
static int32_t g_atd_bad, g_atd_checked;   /* pmod_test_at_order */

static void atd_band(void *arg, int i)
{
    int32_t n = g_at.r.b - g_at.r.t;
    int32_t y0 = g_at.r.t + (int32_t)((int64_t)n * i / g_at.nb);
    int32_t y1 = g_at.r.t + (int32_t)((int64_t)n * (i + 1) / g_at.nb);
    int32_t hx;
    int32_t hy;
    (void)arg;
    memset(g_atd[i].seen, 0, sizeof g_atd[i].seen);
    g_atd[i].n = 0;
    for (hy = y0; hy < y1; hy++) {
        const APx *a = g_ap + (size_t)hy * (size_t)g_at.cw;
        uint16_t le = 0u;
        for (hx = g_at.r.l; hx < g_at.r.r; hx++) {
            if (a[hx].e == 0u || a[hx].e == le || at_layer(g_at.lr, g_at.nlr, hx, hy)) {
                continue;
            }
            le = a[hx].e;
            if (g_atd[i].seen[le >> 5] & (1u << (le & 31u))) {
                continue;
            }
            g_atd[i].seen[le >> 5] |= 1u << (le & 31u);
            if (g_atd[i].n == g_atd[i].cap) {
                int32_t cap = g_atd[i].cap != 0 ? 2 * g_atd[i].cap : 256;
                uint16_t *ne = (uint16_t *)host_alloc((size_t)cap * sizeof(uint16_t));
                if (g_atd[i].e != NULL) {
                    memcpy(ne, g_atd[i].e, (size_t)g_atd[i].n * sizeof(uint16_t));
                    host_free(g_atd[i].e);
                }
                g_atd[i].e = ne;
                g_atd[i].cap = cap;
            }
            g_atd[i].e[g_atd[i].n++] = le;
        }
    }
}

/* the bands' entries made in band order, each once; tests: the order against at_entries' scan */
static void atd_make(int32_t cw, const PresentRect *r, const PresentRect *lr, int nlr)
{
    int i;
    int32_t k;
    int32_t m = 0;
    uint16_t *order = NULL;
    memset(g_atd_seen, 0, sizeof g_atd_seen);
    if (g_par_test) {
        order = (uint16_t *)host_alloc(65536u * sizeof(uint16_t));
    }
    for (i = 0; i < g_at.nb; i++) {
        for (k = 0; k < g_atd[i].n; k++) {
            uint16_t le = g_atd[i].e[k];
            if (g_atd_seen[le >> 5] & (1u << (le & 31u))) {
                continue;
            }
            g_atd_seen[le >> 5] |= 1u << (le & 31u);
            if (order != NULL) {
                order[m++] = le;
            }
            (void)prep_get(g_ae[le - 1u].key, g_ae[le - 1u].ter, g_ae[le - 1u].level);
        }
    }
    if (order != NULL) {
        /* the serial scan's first uses */
        int32_t hx;
        int32_t hy;
        int32_t j = 0;
        int bad = 0;
        memset(g_atd_seen, 0, sizeof g_atd_seen);
        for (hy = r->t; hy < r->b; hy++) {
            const APx *a = g_ap + (size_t)hy * (size_t)cw;
            uint16_t le = 0u;
            for (hx = r->l; hx < r->r; hx++) {
                if (a[hx].e == 0u || a[hx].e == le || at_layer(lr, nlr, hx, hy)) {
                    continue;
                }
                le = a[hx].e;
                if (g_atd_seen[le >> 5] & (1u << (le & 31u))) {
                    continue;
                }
                g_atd_seen[le >> 5] |= 1u << (le & 31u);
                bad |= j >= m || order[j] != le;
                j++;
            }
        }
        bad |= j != m;
        g_atd_bad += bad;
        g_atd_checked++;
        host_free(order);
    }
}

int32_t pmod_test_at_order(int32_t *checked)
{
    if (checked != NULL) {
        *checked = g_atd_checked;
    }
    return g_atd_bad;
}

static void at_rows(int32_t y0, int32_t y1, AtBand *b)
{
    uint32_t *view = g_at.view;
    int32_t cw = g_at.cw;
    const PresentRect *r = &g_at.r;
    int32_t hx;
    int32_t hy;
    for (hy = y0; hy < y1; hy++) {
        const APx *a = g_ap + (size_t)hy * (size_t)cw;
        uint32_t *line = view + (size_t)hy * (size_t)cw;
        uint16_t le = 0u;
        const Prep *pr = NULL;
        int32_t fx = 0;
        int32_t fy = 0;
        int32_t nl = -1;            /* the row's noted pixels [nl, nr) and written ones [wl, wr) */
        int32_t nr = -1;
        int32_t wl = -1;
        int32_t wr = -1;
        for (hx = r->l; hx < r->r; hx++) {
            if (a[hx].e == 0u) {
                continue;
            }
            if (at_layer(g_at.lr, g_at.nlr, hx, hy)) {
                continue;           /* under the map layer */
            }
            if (a[hx].e != le) {
                const AEnt *e = &g_ae[a[hx].e - 1u];
                le = a[hx].e;
                pr = prep_get(e->key, e->ter, e->level);
                if (pr != NULL) {
                    fx = (int32_t)((double)e->fx * pr->cell / 32.0 * 65536.0);
                    fy = (int32_t)((double)e->fy * pr->cell / 32.0 * 65536.0);
                    b->next = pr->next < b->next ? pr->next : b->next;
                }
            }
            if (nl < 0) {
                nl = hx;
            }
            nr = hx + 1;
            if (pr == NULL) {
                continue;           /* the step's table full: the next step */
            }
            line[hx] = fsample(pr->px, pr->cell, (int32_t)a[hx].x * pr->cell, (int32_t)a[hx].y * pr->cell, fx, fy) &
                       0xFFFFFFu;
            if (a[hx].cov != 0u) {
                line[hx] = over(g_apc[(size_t)hy * (size_t)cw + (size_t)hx], line[hx], (int)a[hx].cov - 1);
            }
            g_apv[(size_t)hy * (size_t)cw + (size_t)hx] = line[hx];   /* MODERN-18 */
            if (wl < 0) {
                wl = hx;
            }
            wr = hx + 1;
        }
        if (nl >= 0) {
            PresentRect q;
            q.l = nl;
            q.t = hy;
            q.r = nr;
            q.b = hy + 1;
            present_rect_union(&b->tanim, &q);
            b->tanim_any = 1;
        }
        if (wl >= 0) {
            PresentRect q;
            q.l = wl;
            q.t = hy;
            q.r = wr;
            q.b = hy + 1;
            present_rect_union(&b->out, &q);
            b->any = 1;
        }
    }
}

/* host_par_run's call: band i of the step's rows */
static void at_band(void *arg, int i)
{
    int32_t n = g_at.r.b - g_at.r.t;
    (void)arg;
    if (g_at.rev) {
        i = g_at.nb - 1 - i;
    }
    at_rows(g_at.r.t + (int32_t)((int64_t)n * i / g_at.nb), g_at.r.t + (int32_t)((int64_t)n * (i + 1) / g_at.nb),
            &g_at.b[i]);
}

static int anim_terrain_body(uint32_t *view, int32_t cw, int32_t ch, uint64_t now_us, PresentRect *out)
{
    PresentRect r;
    PresentRect lr[64];             /* the map layer's clip (it draws its own terrain there) */
    int nlr = 0;
    uint64_t next = UINT64_MAX;
    uint64_t t0;
    int any = 0;
    int nb = 1;
    int i;
    memset(out, 0, sizeof *out);
    if (pmod_anim_held() || !present_modern_active() || !g_tanim_any || now_us / 1000u < g_tanim_next ||
        g_ap == NULL || view == NULL || cw != g_ap_w || ch != g_ap_h || g_ae == NULL || !g_ap_frame ||
        present_profile_visible() != PRESENT_PROFILE_WINDOWS) {
        return 0;
    }
    t0 = host_now_us();
    g_now_ms = now_us / 1000u;
    r = g_tanim;
    present_rect_clip(&r, cw, ch);
    memset(&g_tanim, 0, sizeof g_tanim);
    g_tanim_any = 0;
    prep_step();
#if CIV_OBSERVER
    if (pmap_active()) {
        for (nlr = 0; nlr < pmap_g.nrects && nlr < 64; nlr++) {
            lr[nlr] = pmap_g.rects[nlr];
        }
    }
#endif
    /* MODERN-28: the rows in bands on the pool's threads (a large step; tests: last first on this thread), the
     * entries made first in the serial order */
    if (g_par_test || (host_par_threads() > 1 && (int64_t)(r.r - r.l) * (int64_t)(r.b - r.t) >= CV_PAR_PX)) {
        nb = g_par_test ? 2 : host_par_threads() * 2;
        nb = nb > AT_BANDS ? AT_BANDS : nb;
        nb = nb > r.b - r.t ? r.b - r.t : nb;
        nb = nb < 1 ? 1 : nb;
    }
    g_at.view = view;
    g_at.cw = cw;
    g_at.r = r;
    g_at.lr = lr;
    g_at.nlr = nlr;
    g_at.nb = nb;
    g_at.rev = g_par_test;
    for (i = 0; i < nb; i++) {
        memset(&g_at.b[i], 0, sizeof g_at.b[i]);
        g_at.b[i].next = UINT64_MAX;
    }
    if (nb > 1) {
        /* MODERN-28: the entries found on the bands, made in the serial scan's order (atd_band, atd_make) */
        if (g_par_test) {
            for (i = nb - 1; i >= 0; i--) {
                atd_band(NULL, i);
            }
        } else {
            host_par_run(nb, atd_band, NULL);
        }
        atd_make(cw, &r, lr, nlr);
        if (g_par_test) {
            for (i = 0; i < nb; i++) {
                at_band(NULL, i);
            }
        } else {
            host_par_run(nb, at_band, NULL);
        }
    } else {
        at_band(NULL, 0);
    }
    for (i = 0; i < nb; i++) {
        present_rect_union(&g_tanim, &g_at.b[i].tanim);
        g_tanim_any |= g_at.b[i].tanim_any;
        present_rect_union(out, &g_at.b[i].out);
        any |= g_at.b[i].any;
        next = g_at.b[i].next < next ? g_at.b[i].next : next;
    }
    g_tanim_next = step_next(next, t0);
    return any;
}

/* MODERN-13: frame rectangle fr (clipped to the layout's frame) as a client rectangle into g_cdue */
static void cdue_host(const struct PresentLayout *L, const PresentRect *fr)
{
    PresentRect r = *fr;
    PresentRect h;
    present_rect_clip(&r, L->w, L->h);
    if (present_rect_empty(&r)) {
        return;
    }
    h.l = L->ox + (int32_t)(((int64_t)r.l * L->sw) / L->w);
    h.t = L->oy + (int32_t)(((int64_t)r.t * L->sh) / L->h);
    h.r = L->ox + (int32_t)(((int64_t)r.r * L->sw + L->w - 1) / L->w);
    h.b = L->oy + (int32_t)(((int64_t)r.b * L->sh + L->h - 1) / L->h);
    rect_list_add(g_cdue, &g_ncdue, &h);
}

/* MODERN-13: screen rectangle s (a cover's footprint) into g_cdue: the frame is the screen, or on the windowless canvas
 * each piece and float showing part of s, at its place on the canvas */
static void cdue_add(const struct PresentLayout *L, int wl, const PresentRect *s)
{
    const PwlArr *a;
    int i;
    if (!wl) {
        cdue_host(L, s);
        return;
    }
    a = pwl_arr();
    for (i = 0; a != NULL && i < PWL_PIECES + 1 + a->nfloat && i < PWL_PIECES + 1 + PWL_FLOATS; i++) {
        const PresentRect *src = i <= PWL_PIECES ? &a->p[i].src : &a->f[i - PWL_PIECES - 1].src;
        int32_t dx = i <= PWL_PIECES ? a->p[i].dx : a->f[i - PWL_PIECES - 1].dx;
        int32_t dy = i <= PWL_PIECES ? a->p[i].dy : a->f[i - PWL_PIECES - 1].dy;
        PresentRect r;
        if (i <= PWL_PIECES && !a->p[i].on) {
            continue;
        }
        r.l = s->l > src->l ? s->l : src->l;
        r.t = s->t > src->t ? s->t : src->t;
        r.r = s->r < src->r ? s->r : src->r;
        r.b = s->b < src->b ? s->b : src->b;
        if (present_rect_empty(&r)) {
            continue;
        }
        r.l += dx;
        r.r += dx;
        r.t += dy;
        r.b += dy;
        cdue_host(L, &r);
    }
}

/* MODERN-15: host pixel (hx, hy) into rectangle g (present_rect_union of its 1 x 1 rectangle, without the call) */
static void grow_px(PresentRect *g, int32_t hx, int32_t hy)
{
    if (g->r <= g->l || g->b <= g->t) {
        g->l = hx;
        g->t = hy;
        g->r = hx + 1;
        g->b = hy + 1;
        return;
    }
    if (hx < g->l) {
        g->l = hx;
    }
    if (hy < g->t) {
        g->t = hy;
    }
    if (hx + 1 > g->r) {
        g->r = hx + 1;
    }
    if (hy + 1 > g->b) {
        g->b = hy + 1;
    }
}

/* MODERN-15: a verified picture claim at screen pixel (sx, sy) whose host pixels show its sample plane's entries as
 * they are when opaque: an asset of one frame without a tint mask drawn at its own size, blended normally or opaque,
 * no cover off the map and no glyph around it (pmod_compose's general path adds nothing then).  The plane, with *base
 * the claim's entry at the fractions' first place, or NULL. */
static APlane *pic_fast(const PmodPack *pk, uint32_t w, int32_t sx, int32_t sy, size_t *base, int *blend)
{
    const PmodPic *pp;
    const PmodAsset *a;
    APlane *pl;
    int32_t ai;
    int32_t stx;
    int32_t sty;
    int32_t x = (int32_t)w16q_prov_pic_x(w);
    int32_t y = (int32_t)w16q_prov_pic_y(w);
    Px q;
    if (g_nocache || C.ncov > 0 || (pk->nglyphs > 0 && glyph_near(pk)[(size_t)sy * (size_t)M.w + (size_t)sx])) {
        return NULL;
    }
    memset(&q, 0, sizeof q);
    q.sx = sx;
    q.sy = sy;
    a = pic_claim(pk, w, &q, &pp, &ai, &stx, &sty);
    if (ai == g_fw_ai && ai >= 0 && fw_hide(pk, sx, sy, fw_mid(pk, ai, w, sx, sy))) {
        return NULL;                            /* MODERN-47: art_of's transparent walls */
    }
    if (a == NULL || a->e.fr.n > 1 || a->e.tint >= 0 || stx != 1 || sty != 1 ||
        (a->e.blend != PMOD_BLEND_NORMAL && a->e.blend != PMOD_BLEND_OPAQUE) || (pl = pl_of(a, ai, pp)) == NULL ||
        x < pl->x0 || y < pl->y0 || x >= pl->x0 + pl->w || y >= pl->y0 + pl->h) {
        return NULL;
    }
    if (a->e.fr.once && g_first != NULL && ai < g_nfirst && g_first[ai] == 0u) {
        g_first[ai] = g_now_ms + 1u;            /* as art_of */
    }
    *blend = a->e.blend;
    *base = (size_t)(y - pl->y0) * (size_t)g_apl.nv * ((size_t)pl->w * (size_t)g_apl.nu) +
            (size_t)(x - pl->x0) * (size_t)g_apl.nu;
    return pl;
}

/* MODERN-15: 1 when over(art, under, blend) depends on under */
static int over_dep(uint32_t art, int blend)
{
    return blend != PMOD_BLEND_OPAQUE && !(blend == PMOD_BLEND_NORMAL && (art >> 24) == 255u);
}

/* MODERN-15: the instances before cover_build, for local_diff */
static Cover *g_lsnap;
static int32_t g_nlsnap, g_caplsnap, g_lsnap_ncov;
static uint8_t *g_lhit;
static int32_t g_caplhit;

static void local_take(void)
{
    if (g_caplsnap < C.n) {
        host_free(g_lsnap);
        g_caplsnap = C.n + C.n / 2 + 64;
        g_lsnap = (Cover *)host_alloc((size_t)g_caplsnap * sizeof(Cover));
    }
    if (C.n > 0) {
        memcpy(g_lsnap, C.c, (size_t)C.n * sizeof(Cover));
    }
    g_nlsnap = C.n;
    g_lsnap_ncov = C.ncov;
}

/* every field equal */
static int inst_same(const Cover *a, const Cover *b)
{
    int32_t i;
    if (a->ai != b->ai || a->ox != b->ox || a->oy != b->oy || a->stx != b->stx || a->sty != b->sty ||
        a->sdx != b->sdx || a->sdy != b->sdy ||   /* MODERN-49 */
        memcmp(&a->fp, &b->fp, sizeof a->fp) != 0 || a->civ != b->civ || a->has_civ != b->has_civ ||
        a->grey != b->grey ||
        memcmp(&a->rc, &b->rc, sizeof a->rc) != 0 || memcmp(&a->wr, &b->wr, sizeof a->wr) != 0 ||
        a->wcls != b->wcls || (a->win < 0) != (b->win < 0) || a->nunder != b->nunder) {
        return 0;
    }
    for (i = 0; i < a->nunder && i < COVER_UNDER; i++) {
        /* MODERN-27: the instances under it by what they are (a menu's popup over the map renumbered the instances
         * after it: every unit over a city or a road differed, and its footprint was forgotten) */
        int32_t ua = a->under[i];
        int32_t ub = b->under[i];
        if (ua < 0 || ub < 0 || ua >= g_nlsnap || ub >= C.n) {
            if (ua != ub) {
                return 0;
            }
            continue;
        }
        if (g_lsnap[ua].ai != C.c[ub].ai || g_lsnap[ua].ox != C.c[ub].ox || g_lsnap[ua].oy != C.c[ub].oy) {
            return 0;
        }
    }
    return 1;
}

/* the instances the local change made, took or altered (cover_build's against local_take's): their footprints into
 * g_lr; every pixel forgotten when there were instances (covers) and now are none, or the reverse */
static void local_diff(void)
{
    int32_t i;
    if ((g_nlsnap == 0) != (C.n == 0) || (g_lsnap_ncov == 0) != (C.ncov == 0)) {
        MDIRTY("covers");
        return;
    }
    if (g_caplhit < C.n) {
        host_free(g_lhit);
        g_caplhit = C.n + C.n / 2 + 64;
        g_lhit = (uint8_t *)host_alloc((size_t)g_caplhit);
    }
    if (C.n > 0) {
        memset(g_lhit, 0, (size_t)C.n);
    }
    for (i = 0; i < g_nlsnap; i++) {
        const Cover *a = &g_lsnap[i];
        int32_t k = cover_find(a->ai, a->ox, a->oy);
        if (k >= 0 && !g_lhit[k] && inst_same(a, &C.c[k])) {
            g_lhit[k] = 1u;
            continue;
        }
        lr_add(&g_lr, &a->fp, LOCAL_RAD);
    }
    for (i = 0; i < C.n; i++) {
        if (!g_lhit[i]) {
            lr_add(&g_lr, &C.c[i].fp, LOCAL_RAD);
        }
    }
}

/* MODERN-22: the tiles' flags (g_tf) for a screen of w x h, every bit set */
static void tf_alloc(int32_t w, int32_t h)
{
    int32_t tw = (w + PT_W - 1) / PT_W;
    int32_t th = (h + PT_H - 1) / PT_H;
    if (g_tf == NULL || g_tf_w != tw || g_tf_h != th) {
        host_free(g_tf);
        g_tf_w = tw;
        g_tf_h = th;
        g_tf = (uint8_t *)host_alloc((size_t)tw * (size_t)th + 1u);
    }
    memset(g_tf, TF_SPEC | TF_STALE | TF_FAR | TF_PC | TF_ANIM, (size_t)tw * (size_t)th);
}

static void tf_all(uint8_t bits)
{
    size_t i;
    for (i = 0; g_tf != NULL && i < (size_t)g_tf_w * (size_t)g_tf_h; i++) {
        g_tf[i] |= bits;
    }
}

/* bits into the flags of the tiles over screen rectangle r and a pixel around it; with need, only of those holding it */
static void tf_rect(const PresentRect *r0, uint8_t bits, uint8_t need)
{
    PresentRect r = *r0;
    int32_t x;
    int32_t y;
    if (g_tf == NULL) {
        return;
    }
    r.l -= 1;
    r.t -= 1;
    r.r += 1;
    r.b += 1;
    present_rect_clip(&r, g_tf_w * PT_W, g_tf_h * PT_H);   /* MODERN-43: the frame's tiles (the canvas's, larger) */
    if (r.r <= r.l || r.b <= r.t) {
        return;
    }
    for (y = r.t / PT_H; y * PT_H < r.b && y < g_tf_h; y++) {
        for (x = r.l / PT_W; x * PT_W < r.r && x < g_tf_w; x++) {
            uint8_t *t = &g_tf[(size_t)y * (size_t)g_tf_w + (size_t)x];
            if (need == 0u || (*t & need) != 0u) {
                *t |= bits;
            }
        }
    }
}

/* the client pixels of screen rectangle r and rad screen pixels around it (a column or row more each side) */
static void forget_zone(int32_t cw, int32_t ch, const struct PresentLayout *L, const PresentRect *r0, int32_t rad,
                        PresentRect *h)
{
    PresentRect r = *r0;
    r.l -= rad;
    r.t -= rad;
    r.r += rad;
    r.b += rad;
    present_rect_clip(&r, M.w, M.h);
    h->l = L->ox + (int32_t)((int64_t)r.l * L->sw / L->w) - 1;
    h->r = L->ox + (int32_t)(((int64_t)r.r * L->sw + L->w - 1) / L->w) + 1;
    h->t = L->oy + (int32_t)((int64_t)r.t * L->sh / L->h) - 1;
    h->b = L->oy + (int32_t)(((int64_t)r.b * L->sh + L->h - 1) / L->h) + 1;
    h->l = h->l < 0 ? 0 : h->l;
    h->t = h->t < 0 ? 0 : h->t;
    h->r = h->r > cw ? cw : h->r;
    h->b = h->b > ch ? ch : h->b;
}

/* the memo's client pixels over g_lr's rectangles and NEAR_RAD screen pixels around forgotten, and the far ones (g_mf)
 * their radius (LOCAL_RAD) around (MODERN-22) */
static void local_forget1(int32_t cw, int32_t ch, const struct PresentLayout *L, const LrRect *e)
{
    PresentRect nz;
    PresentRect fz;
    int32_t hy;
    if (e->r.r <= e->r.l || e->r.b <= e->r.t) {
        return;
    }
    forget_zone(cw, ch, L, &e->r, e->rad < NEAR_RAD ? e->rad : NEAR_RAD, &nz);
    forget_zone(cw, ch, L, &e->r, e->rad, &fz);
    {
        /* the tiles of the pixels forgotten: the near ones' all, the far ones' those holding a far pixel */
        PresentRect q = e->r;
        int32_t nr = e->rad < NEAR_RAD ? e->rad : NEAR_RAD;
        q.l -= nr;
        q.t -= nr;
        q.r += nr;
        q.b += nr;
        tf_rect(&q, TF_SPEC, 0u);
        q = e->r;
        q.l -= e->rad;
        q.t -= e->rad;
        q.r += e->rad;
        q.b += e->rad;
        tf_rect(&q, TF_SPEC, TF_FAR);
    }
    for (hy = nz.t; hy < nz.b && nz.l < nz.r; hy++) {
        uint32_t *mm = g_mm + (size_t)hy * (size_t)cw;
        /* MODERN-27: and their APx entries (a pixel of animated terrain is kept as its entry: a pass's scan,
         * pmod_pal_jobs, finds a forgotten one only without it; the pass after one that composed it no longer
         * composes a forget's pixels again, g_lracc) */
        APx *ap = g_ap != NULL && g_ap_w == cw && g_ap_h == ch ? g_ap + (size_t)hy * (size_t)cw : NULL;
        memset(mm + nz.l, 0, (size_t)(nz.r - nz.l) * sizeof(uint32_t));
        if (ap != NULL) {
            memset(ap + nz.l, 0, (size_t)(nz.r - nz.l) * sizeof(APx));
        }
    }
    {
        /* MODERN-27: the far pixels (g_mf) within their reach of it: looked for only in the tiles that may hold one
         * (TF_FAR; a pixel's tile is the screen tile its centre lies in, forget_zone's margin covers the rounding) */
        PresentRect q = e->r;
        int32_t tx;
        int32_t ty;
        q.l -= e->rad;
        q.t -= e->rad;
        q.r += e->rad;
        q.b += e->rad;
        present_rect_clip(&q, M.w, M.h);
        for (ty = q.t / PT_H; ty * PT_H < q.b && q.l < q.r; ty++) {
            for (tx = q.l / PT_W; tx * PT_W < q.r; tx++) {
                PresentRect t;
                PresentRect hz;
                if (g_tf != NULL && ty < g_tf_h && tx < g_tf_w &&
                    (g_tf[(size_t)ty * (size_t)g_tf_w + (size_t)tx] & TF_FAR) == 0u) {
                    continue;
                }
                t.l = tx * PT_W;
                t.t = ty * PT_H;
                t.r = t.l + PT_W;
                t.b = t.t + PT_H;
                forget_zone(cw, ch, L, &t, 0, &hz);
                hz.l = hz.l < fz.l ? fz.l : hz.l;
                hz.t = hz.t < fz.t ? fz.t : hz.t;
                hz.r = hz.r > fz.r ? fz.r : hz.r;
                hz.b = hz.b > fz.b ? fz.b : hz.b;
                for (hy = hz.t; hy < hz.b; hy++) {
                    uint32_t *mm = g_mm + (size_t)hy * (size_t)cw;
                    const uint8_t *mf = g_mf + (size_t)hy * (size_t)cw;
                    APx *ap = g_ap != NULL && g_ap_w == cw && g_ap_h == ch ? g_ap + (size_t)hy * (size_t)cw : NULL;
                    int32_t fy = reach_fy(L, hy);
                    int32_t hx;
                    for (hx = hz.l; hx < hz.r; hx++) {
                        /* MODERN-27: a pixel already forgotten (the near zone above, an earlier change's) skips the
                         * reach test: after a jump of the view the changes cover most of the client (30 ms a tick) */
                        if (mf[hx] && (mm[hx] != 0u || (ap != NULL && ap[hx].e != 0u)) &&
                            reach_meets(reach_fx(L, hx), fy, mf[hx], &e->r)) {
                            mm[hx] = 0u;
                            if (ap != NULL) {
                                ap[hx].e = 0u;
                            }
                        }
                    }
                }
            }
        }
    }
}

static void local_forget(int32_t cw, int32_t ch, const struct PresentLayout *L)
{
    int i;
    for (i = 0; i < g_lr.n; i++) {
        local_forget1(cw, ch, L, &g_lr.e[i]);
        if (ptrace_on) {
            /* MODERN-27: the screen rectangle and its radius (L LOCAL_RAD, G GLYPH_RAD) */
            ptrace_note(g_lr.e[i].rad == LOCAL_RAD ? "lfgL" : g_lr.e[i].rad == NEAR_RAD ? "lfgN" : "lfg",
                        g_lr.e[i].r.l, g_lr.e[i].r.t, g_lr.e[i].r.r, g_lr.e[i].r.b);
        }
    }
}

/* MODERN-42 (docs/modern-performance.md 21): local_forget on the windowless canvas.  MODERN-41 forgot every pixel at
 * any local change there (wl_memo_moved): the user's idle windowless play at zoom +1 forgot the whole memo 3 to 4 times
 * a second (a unit's blink), 0.25 to 0.4 s/s of compose.  A canvas pixel shows screen pixel pwl_point of it and its
 * compose reads the mirror and the instances around that screen pixel, as on the framed screen; so each of g_lr's
 * forget zones (screen rectangles grown by NEAR_RAD, and by the radius for the far pixels) is mapped through the
 * arrangement (pwl_frame_to_canvas: per piece and float, S's inserted rows and the bar's fill too), and the canvas
 * rectangles' client pixels are forgotten: the near zone's all, the far zone's far ones (g_mf; on the canvas every far
 * pixel's reach is 255, compose_rows, so the reach test would keep none of them in the zone).  An arrangement or offset
 * that differs from the last compose's still forgets everything (wl_memo_moved).  0 when there is no arrangement (the
 * caller forgets every pixel) */
static void wl_zone(int32_t cw, int32_t ch, const struct PresentLayout *L, const PresentFrame *f, const PresentRect *r0,
                    PresentRect *h)
{
    PresentRect r = *r0;
    present_rect_clip(&r, f->w, f->h);
    if (r.r <= r.l || r.b <= r.t) {
        memset(h, 0, sizeof *h);
        return;
    }
    h->l = L->ox + (int32_t)((int64_t)r.l * L->sw / L->w) - 1;
    h->r = L->ox + (int32_t)(((int64_t)r.r * L->sw + L->w - 1) / L->w) + 1;
    h->t = L->oy + (int32_t)((int64_t)r.t * L->sh / L->h) - 1;
    h->b = L->oy + (int32_t)(((int64_t)r.b * L->sh + L->h - 1) / L->h) + 1;
    h->l = h->l < 0 ? 0 : h->l;
    h->t = h->t < 0 ? 0 : h->t;
    h->r = h->r > cw ? cw : h->r;
    h->b = h->b > ch ? ch : h->b;
}

static int local_forget_wl(int32_t cw, int32_t ch, const struct PresentLayout *L, const PresentFrame *f)
{
    PresentRect cr[PWL_PIECES + 1 + PWL_FLOATS];
    int i;
    for (i = 0; i < g_lr.n; i++) {
        const LrRect *e = &g_lr.e[i];
        int far;
        if (e->r.r <= e->r.l || e->r.b <= e->r.t) {
            continue;
        }
        for (far = 0; far < 2; far++) {
            int32_t rad = far ? e->rad : e->rad < NEAR_RAD ? e->rad : NEAR_RAD;
            PresentRect q = e->r;
            int n;
            int k;
            q.l -= rad;
            q.t -= rad;
            q.r += rad;
            q.b += rad;
            present_rect_clip(&q, M.w, M.h);
            if (q.r <= q.l || q.b <= q.t) {
                continue;
            }
            n = pwl_frame_to_canvas(&q, cr, (int)(sizeof cr / sizeof cr[0]));
            if (n < 0) {
                return 0;
            }
            for (k = 0; k < n; k++) {
                PresentRect hz;
                int32_t hy;
                tf_rect(&cr[k], TF_SPEC, far ? (uint8_t)TF_FAR : (uint8_t)0u);
                wl_zone(cw, ch, L, f, &cr[k], &hz);
                for (hy = hz.t; hy < hz.b && hz.l < hz.r; hy++) {
                    uint32_t *mm = g_mm + (size_t)hy * (size_t)cw;
                    APx *ap = g_ap != NULL && g_ap_w == cw && g_ap_h == ch ? g_ap + (size_t)hy * (size_t)cw : NULL;
                    int32_t hx;
                    if (!far) {
                        memset(mm + hz.l, 0, (size_t)(hz.r - hz.l) * sizeof(uint32_t));
                        if (ap != NULL) {
                            memset(ap + hz.l, 0, (size_t)(hz.r - hz.l) * sizeof(APx));
                        }
                        continue;
                    }
                    {
                        const uint8_t *mf = g_mf + (size_t)hy * (size_t)cw;
                        for (hx = hz.l; hx < hz.r; hx++) {
                            if (mf[hx]) {
                                mm[hx] = 0u;
                                if (ap != NULL) {
                                    ap[hx].e = 0u;
                                }
                            }
                        }
                    }
                }
            }
        }
        if (ptrace_on) {
            ptrace_note("lfgW", e->r.l, e->r.t, e->r.r, e->r.b);
        }
    }
    return 1;
}

static void aside_free(void);           /* MODERN-48 */

static void memo_free(void)
{
    aside_free();
    host_free(g_ac);
    g_ac = NULL;
    ac_forget();
    pl_forget();
    host_free(g_gn);
    g_gn = NULL;
    host_free(g_sc);
    g_sc = NULL;
    host_free(g_pg);                    /* MODERN-31 */
    g_pg = NULL;
    g_pg_cap = 0u;
    g_pg_ok = 0;
    g_pg_fi = -1;
    host_free(g_mo);
    host_free(g_mm);
    host_free(g_mg);
    host_free(g_mf);
    host_free(g_mp);
    host_free(g_tf);
    g_mo = NULL;
    g_mm = NULL;
    g_mg = NULL;
    g_mf = NULL;
    g_mp = NULL;
    g_tf = NULL;
    g_tf_w = g_tf_h = 0;
    g_mw = g_mh = 0;
    host_free(g_colx);
    host_free(g_colu);
    host_free(g_colui);
    g_colx = NULL;
    g_colu = NULL;
    g_colui = NULL;
    g_ncol = 0;
    MDIRTY("memo freed");
    g_lpend = 0;
    g_lr.n = 0;
    host_free(g_lsnap);
    g_lsnap = NULL;
    g_nlsnap = g_caplsnap = 0;
    host_free(g_lhit);
    g_lhit = NULL;
    g_caplhit = 0;
}

static int g_wlf_pend;                  /* MODERN-45: a change of the floats alone (wl_memo_moved) */
static void wl_float_forget(int32_t cw, int32_t ch, const struct PresentLayout *L, const PresentFrame *f);

/* the memo for this compose (see g_mo): 1 when it may be used, the tick advanced and what changed applied */
static int memo_begin(const PresentFrame *f, int32_t cw, int32_t ch, const struct PresentLayout *L)
{
    int32_t key[8];
    key[0] = L->ox;
    key[1] = L->oy;
    key[2] = L->sw;
    key[3] = L->sh;
    key[4] = L->w;
    key[5] = L->h;
    key[6] = f->w;
    key[7] = f->h;
    if (g_mo == NULL || g_mw != cw || g_mh != ch || memcmp(key, g_mkey, sizeof key) != 0) {
        if (g_mo == NULL || g_mw != cw || g_mh != ch) {
            host_free(g_mo);
            host_free(g_mm);
            host_free(g_mg);
            host_free(g_mf);
            g_mo = (uint32_t *)host_alloc((size_t)cw * (size_t)ch * sizeof(uint32_t));
            g_mm = (uint32_t *)host_alloc((size_t)cw * (size_t)ch * sizeof(uint32_t));
            g_mg = (uint32_t *)host_alloc((size_t)cw * (size_t)ch * sizeof(uint32_t));
            g_mf = (uint8_t *)host_alloc((size_t)cw * (size_t)ch);
            memset(g_mf, 255, (size_t)cw * (size_t)ch); /* MODERN-22: far until composed (MODERN-27: any reach) */
            host_free(g_mp);
            g_mp = (uint8_t *)host_alloc((size_t)cw * (size_t)ch);
            memset(g_mp, 1, (size_t)cw * (size_t)ch); /* MODERN-27 */
            g_mw = cw;
            g_mh = ch;
        }
        memcpy(g_mkey, key, sizeof key);
        MDIRTY("layout");
        tf_alloc(f->w, f->h);                   /* MODERN-22: every tile may hold anything */
    }
    if (g_tick + 1u >= MEMO_TICK_MAX) {
        g_tick = 0u;
        MDIRTY("tick wrap");
        memset(g_mm, 0, (size_t)cw * (size_t)ch * sizeof(uint32_t));
        memset(g_pix, 0, sizeof g_pix);
        memset(g_pgt, 0, sizeof g_pgt);
        tf_all(TF_SPEC);                        /* MODERN-22 */
        g_vahead = 0u;                          /* MODERN-27 */
    }
    g_tick++;
#if CIV_OBSERVER
    if (g_vahead == 0u && g_mv_ok && (pmap_g.view.xv != g_mvx || pmap_g.view.yv != g_mvy)) {
        g_vahead = g_tick;                      /* MODERN-27 */
        if (ptrace_on) {
            ptrace_note("vahead", (int32_t)g_tick, pmap_g.view.xv - g_mvx, pmap_g.view.yv - g_mvy, 0);
        }
    }
#endif
    if (!g_mdirty && g_wlf_pend && pwl_showing()) {
        wl_float_forget(cw, ch, L, f);          /* MODERN-45: the floats' change (wl_memo_moved) */
    }
    g_wlf_pend = 0;
    if (!g_mdirty && g_lpend && pwl_showing() && !local_forget_wl(cw, ch, L, f)) {
        MDIRTY("windowless");                   /* MODERN-42: no arrangement to map the local change through */
    }
    if (g_mdirty) {
        pspeed_forget(g_mwhy);                  /* MODERN-27: the speed log's F line */
        g_mwhy = NULL;
        g_inv = g_tick;
        g_pinv = g_tick;
        g_mdirty = 0;
        g_gn_all = 1;                           /* MODERN-42: glyph_near whole again (the pack's images, its cells) */
        tf_all(TF_STALE);                       /* MODERN-22: every pixel older than the forget */
    } else if (g_lpend && !pwl_showing()) {
        local_forget(cw, ch, L);                /* MODERN-15 (MODERN-42: the canvas's above, local_forget_wl) */
    }
    g_lpend = 0;
    g_lr.n = 0;
    if (g_pdirty) {
        int i;
        for (i = 0; i < 256; i++) {
            if (g_pchg[i]) {
                g_pix[i] = g_tick;
                g_pgt[i >> 3] = g_tick;
                g_pchg[i] = 0u;
            }
        }
        g_pinv = g_tick;
        g_pdirty = 0;
    }
    return 1;
}

/* MODERN-18 (play): a MEMO_PANY pixel made at tick tk, which read the groups gm, still as the palette is */
static int pany_ok(uint32_t gm, uint32_t tk)
{
    int b;
    if (gm == 0xFFFFFFFFu) {
        return tk >= g_pinv;
    }
    for (b = 0; gm != 0u; b++, gm >>= 1) {
        if ((gm & 1u) != 0u && tk < g_pgt[b]) {
            return 0;
        }
    }
    return 1;
}

/* ---- MODERN-43 (begin): the palette step's composite (wl.h pmod_wl_pal_rect, pmod_pal_tiles) ----
 * A palette animation step presents only the screen pixels whose entry changed (gdi_pal.c pal_rect), and the canvas's
 * damage holds them: the client pixels showing or neighbouring them (fallback, unverified, MEMO_UD: the classic colour)
 * are composed again as for an index change there.  Other client pixels depend on the palette without one: a kept
 * pixel that read a changed entry (MEMO_PAL, the entry named; MEMO_PANY, its groups) and one not kept that read the
 * palette (MEMO_APAL, its groups); and the whole-screen present composed again every pixel not kept (one that read the
 * time, unless anim_clean and its own step composes it again: an APx entry, MEMO_SCHED) and every forgotten one (older
 * than g_inv).  pmod_pal_jobs finds them per frame tile but is refused on the canvas; this is its scan (pal_scan) with
 * those rules alone, over the canvas's tiles (the frame's, as memo_put marks them).  A tile found clean takes its
 * pixels' flags as pal_scan's does, so the next step skips it */
#define WL_PAL_BANDS 64
typedef struct WlPal {
    int32_t cw, ch, tw, th, nb, fw, fh;
    int anim_clean;
    PresentRect skip;                 /* the frame rectangle whose tiles are left out (empty: none) */
    uint32_t gchg;
    PresentRect u[WL_PAL_BANDS];      /* per band: the frame rectangle of its dirty tiles */
    uint32_t why[WL_PAL_BANDS][5];    /* the present trace: per band the tiles looked at, the dirty ones by their first
                                       * pixel's rule (not kept, forgotten, a group, an entry) */
    PresentRect ur[WL_PAL_BANDS][5];  /* the present trace: per band and rule the dirty tiles' frame rectangle */
} WlPal;

static int32_t *g_wp_tcl, *g_wp_tcr, *g_wp_trl, *g_wp_trr;  /* per tile column its client columns, row its rows */
static int32_t g_wp_ntc, g_wp_ntr;

static void wl_pal_band(void *arg, int bi)
{
    WlPal *s = (WlPal *)arg;
    int32_t y0 = (int32_t)((int64_t)s->th * bi / s->nb);
    int32_t y1 = (int32_t)((int64_t)s->th * (bi + 1) / s->nb);
    int32_t cw = s->cw;
    int32_t ch = s->ch;
    int32_t tw = s->tw;
    int anim_clean = s->anim_clean;
    uint32_t gchg = s->gchg;
    PresentRect u;
    int32_t x, y, hx, hy;
    uint32_t *why = s->why[bi];
    memset(&u, 0, sizeof u);
    memset(s->why[bi], 0, sizeof s->why[bi]);
    memset(s->ur[bi], 0, sizeof s->ur[bi]);
    for (y = y0; y < y1; y++) {
        uint8_t *tfr = g_tf + (size_t)y * (size_t)tw;
        if (g_wp_trr[y] <= g_wp_trl[y]) {
            continue;
        }
        for (x = 0; x < tw; x++) {
            uint8_t seen = 0u;
            int dirty = 0;
            int drule = 0;
            if (g_wp_tcr[x] <= g_wp_tcl[x] ||
                ((tfr[x] & (TF_SPEC | TF_STALE)) == 0u && (anim_clean || (tfr[x] & TF_ANIM) == 0u))) {
                continue;
            }
            if (x * PT_W >= s->skip.l && y * PT_H >= s->skip.t &&
                (x * PT_W + PT_W < s->fw ? x * PT_W + PT_W : s->fw) <= s->skip.r &&
                (y * PT_H + PT_H < s->fh ? y * PT_H + PT_H : s->fh) <= s->skip.b) {
                continue;                       /* left out (the caller's: under the map layer) */
            }
            why[0]++;
            for (hy = g_wp_trl[y]; hy < g_wp_trr[y] && !dirty; hy++) {
                const uint32_t *mm = g_mm + (size_t)hy * (size_t)cw;
                const uint32_t *mg = g_mg + (size_t)hy * (size_t)cw;
                const APx *ap = g_ap != NULL && g_ap_w == cw && g_ap_h == ch ? g_ap + (size_t)hy * (size_t)cw : NULL;
                const uint8_t *mf = g_mf + (size_t)hy * (size_t)cw;
                for (hx = g_wp_tcl[x]; hx < g_wp_tcr[x]; hx++) {
                    uint32_t mt = mm[hx];
                    uint32_t oc = mt & 3u;
                    int rule = 0;
                    if (oc == 0u) {
                        dirty = !(anim_clean && ((ap != NULL && ap[hx].e != 0u) || (mt & MEMO_SCHED) != 0u)) ||
                                ((mt & MEMO_APAL) != 0u &&
                                 ((mg[hx] & gchg) != 0u || !pany_ok(mg[hx], mt >> MEMO_TICK_SHIFT)));
                        rule = 1;
                    } else if ((mt >> MEMO_TICK_SHIFT) < g_inv) {
                        dirty = 1;
                        rule = 2;
                    } else if (oc != 3u) {
                        dirty = 0;              /* the classic pixel shows: the canvas's damage */
                    } else if ((mt & MEMO_PAL) != 0u && (mt & MEMO_PANY) != 0u) {
                        dirty = (mg[hx] & gchg) != 0u || !pany_ok(mg[hx], mt >> MEMO_TICK_SHIFT);
                        rule = 3;
                    } else if ((mt & MEMO_PAL) != 0u) {
                        dirty = g_pchg[(mt >> 5) & 255u] || (mt >> MEMO_TICK_SHIFT) < g_pix[(mt >> 5) & 255u];
                        rule = 4;
                    }
                    if (dirty) {
                        why[rule]++;
                        drule = rule;
                        break;
                    }
                    seen |= (uint8_t)((oc == 0u ? ((mt & MEMO_APAL) == 0u &&
                                                   ((ap != NULL && ap[hx].e != 0u) || (mt & MEMO_SCHED) != 0u)
                                                   ? TF_ANIM : TF_SPEC)
                                       : (mt & MEMO_PAL) != 0u ? TF_SPEC
                                       : oc != 3u || (mt & MEMO_UD) != 0u ? TF_PC : 0u) |
                                      (mf[hx] ? TF_FAR : 0u));
                }
            }
            if (dirty) {
                PresentRect t;
                t.l = x * PT_W;
                t.t = y * PT_H;
                t.r = t.l + PT_W < s->fw ? t.l + PT_W : s->fw;
                t.b = t.t + PT_H < s->fh ? t.t + PT_H : s->fh;
                present_rect_union(&u, &t);
                present_rect_union(&s->ur[bi][drule], &t);
            } else {
                tfr[x] = seen;                  /* every pixel of it looked at (as pal_scan) */
            }
        }
    }
    s->u[bi] = u;
}

int pmod_wl_pal_rect(const PresentFrame *f, int32_t cw, int32_t ch, const struct PresentLayout *L, int anim_clean,
                     const PresentRect *skip, PresentRect *out)
{
    WlPal ws;
    int32_t key[8];
    int32_t tw, th, x, y, hx, hy, l, t, r, b;
    uint32_t gchg = 0u;
    int any = 0;
    int i;
    int32_t nb = 1;
    memset(out, 0, sizeof *out);
    for (i = 0; i < 256; i++) {
        if (g_pchg[i]) {
            any = 1;
            gchg |= 1u << ((uint32_t)i >> 3);
            if (g_csub[i]) {
                return -1;                      /* the instances' civ colours (C.dirty): the whole frame */
            }
        }
    }
    if (!any) {
        return 0;                               /* no palette step since the last compose */
    }
    if (!present_modern_active() || !M.valid || f == NULL || L == NULL || g_nocache || g_mo == NULL || g_mm == NULL ||
        g_mg == NULL || g_mf == NULL || g_tf == NULL || g_mw != cw || g_mh != ch || g_mdirty || L->sw <= 0 ||
        L->sh <= 0 || L->w <= 0 || L->h <= 0 || pmod_probe_memo_gen() != g_m_probe ||
        pmod_ui_face_gen() != g_m_ui || present_profile_visible() != PRESENT_PROFILE_WINDOWS) {
        return -1;
    }
    key[0] = L->ox;
    key[1] = L->oy;
    key[2] = L->sw;
    key[3] = L->sh;
    key[4] = L->w;
    key[5] = L->h;
    key[6] = f->w;
    key[7] = f->h;
    tw = (f->w + PT_W - 1) / PT_W;
    th = (f->h + PT_H - 1) / PT_H;
    if (memcmp(key, g_mkey, sizeof key) != 0 || g_tf_w != tw || g_tf_h != th) {
        return -1;
    }
    if (g_wp_ntc < tw || g_wp_ntr < th) {
        host_free(g_wp_tcl);
        host_free(g_wp_tcr);
        host_free(g_wp_trl);
        host_free(g_wp_trr);
        g_wp_ntc = tw;
        g_wp_ntr = th;
        g_wp_tcl = (int32_t *)host_alloc((size_t)tw * sizeof(int32_t));
        g_wp_tcr = (int32_t *)host_alloc((size_t)tw * sizeof(int32_t));
        g_wp_trl = (int32_t *)host_alloc((size_t)th * sizeof(int32_t));
        g_wp_trr = (int32_t *)host_alloc((size_t)th * sizeof(int32_t));
        if (g_wp_tcl == NULL || g_wp_tcr == NULL || g_wp_trl == NULL || g_wp_trr == NULL) {
            g_wp_ntc = g_wp_ntr = 0;
            return -1;
        }
    }
    l = L->ox > 0 ? L->ox : 0;
    t = L->oy > 0 ? L->oy : 0;
    r = L->ox + L->sw < cw ? L->ox + L->sw : cw;
    b = L->oy + L->sh < ch ? L->oy + L->sh : ch;
    memset(g_wp_tcl, 0, (size_t)tw * sizeof(int32_t));
    memset(g_wp_tcr, 0, (size_t)tw * sizeof(int32_t));
    memset(g_wp_trl, 0, (size_t)th * sizeof(int32_t));
    memset(g_wp_trr, 0, (size_t)th * sizeof(int32_t));
    for (hx = l; hx < r; hx++) {
        /* the client pixel's frame column, as the compose's (pal_jobs_body's g_colx); never decreasing */
        int64_t nx = (2 * (int64_t)(hx - L->ox) + 1) * L->w * 32768;
        int32_t fx = (int32_t)(nx / (65536 * (int64_t)L->sw));
        if (fx >= 0 && fx < f->w) {
            x = fx / PT_W;
            if (g_wp_tcr[x] <= g_wp_tcl[x]) {
                g_wp_tcl[x] = hx;
            }
            g_wp_tcr[x] = hx + 1;
        }
    }
    for (hy = t; hy < b; hy++) {
        int64_t ny = (2 * (int64_t)(hy - L->oy) + 1) * L->h * 32768;
        int32_t fy = (int32_t)(ny / (65536 * (int64_t)L->sh));
        if (fy >= 0 && fy < f->h) {
            y = fy / PT_H;
            if (g_wp_trr[y] <= g_wp_trl[y]) {
                g_wp_trl[y] = hy;
            }
            g_wp_trr[y] = hy + 1;
        }
    }
    if (g_par_test || (host_par_threads() > 1 && (int64_t)cw * (int64_t)ch >= CV_PAR_PX)) {
        nb = g_par_test ? 2 : host_par_threads() * 2;
    }
    nb = nb > WL_PAL_BANDS ? WL_PAL_BANDS : nb;
    nb = nb > th ? th : nb;
    nb = nb < 1 ? 1 : nb;
    ws.cw = cw;
    ws.ch = ch;
    ws.tw = tw;
    ws.th = th;
    ws.nb = nb;
    ws.fw = f->w;
    ws.fh = f->h;
    ws.anim_clean = anim_clean;
    ws.gchg = gchg;
    if (skip != NULL && !present_rect_empty(skip)) {
        ws.skip = *skip;
    } else {
        memset(&ws.skip, 0, sizeof ws.skip);
        ws.skip.l = ws.skip.t = 1;              /* (empty: no tile inside) */
    }
    if (nb > 1) {
        host_par_run(nb, wl_pal_band, &ws);
    } else {
        wl_pal_band(&ws, 0);
    }
    for (i = 0; i < nb; i++) {
        present_rect_union(out, &ws.u[i]);
    }
    if (ptrace_on) {
        uint32_t wt[5] = {0u, 0u, 0u, 0u, 0u};
        int j;
        for (i = 0; i < nb; i++) {
            for (j = 0; j < 5; j++) {
                wt[j] += ws.why[i][j];
            }
        }
        ptrace_note("wlpal", (int32_t)wt[0], (int32_t)wt[1], (int32_t)wt[2], (int32_t)(wt[3] * 65536u + wt[4]));
        for (j = 1; j < 5; j++) {
            PresentRect ru;
            static const char *const nm[5] = {"", "wlpal-1", "wlpal-2", "wlpal-3", "wlpal-4"};
            memset(&ru, 0, sizeof ru);
            for (i = 0; i < nb; i++) {
                present_rect_union(&ru, &ws.ur[i][j]);
            }
            if (!present_rect_empty(&ru)) {
                ptrace_note(nm[j], ru.l, ru.t, ru.r, ru.b);   /* the dirty tiles' rectangle by their rule */
            }
        }
    }
    return 1;                                   /* (out may be empty: none depends) */
}

/* the screen's changed colours (a palette step's present) show only where a client pixel shows a classic colour or
 * reads the palette (pal_scan's TF_PC tiles, the changed-entry neighbours; TF_SPEC): the tiles' flags hold every such
 * pixel (memo_put, compose_tail; a tile looked at takes its pixels' flags exactly) */
static int pal_tiles_m(const PresentFrame *f, const PresentRect *c, uint8_t mask, PresentRect *out)
{
    PresentRect q = *c;
    int32_t x, y;
    memset(out, 0, sizeof *out);
    if (f == NULL || g_tf == NULL || g_mdirty || g_tf_w != (f->w + PT_W - 1) / PT_W ||
        g_tf_h != (f->h + PT_H - 1) / PT_H) {
        return -1;
    }
    present_rect_clip(&q, f->w, f->h);
    if (present_rect_empty(&q)) {
        return 1;
    }
    for (y = q.t / PT_H; y * PT_H < q.b && y < g_tf_h; y++) {
        for (x = q.l / PT_W; x * PT_W < q.r && x < g_tf_w; x++) {
            if ((g_tf[(size_t)y * (size_t)g_tf_w + (size_t)x] & mask) != 0u) {
                PresentRect t;
                t.l = x * PT_W;
                t.t = y * PT_H;
                t.r = t.l + PT_W < f->w ? t.l + PT_W : f->w;
                t.b = t.t + PT_H < f->h ? t.t + PT_H : f->h;
                present_rect_union(out, &t);
            }
        }
    }
    return 1;
}

int pmod_pal_tiles(const PresentFrame *f, const PresentRect *c, PresentRect *out)
{
    return pal_tiles_m(f, c, (uint8_t)(TF_PC | TF_SPEC), out);
}

/* MODERN-44 (pmod.h, windowless's F4): as pmod_pal_tiles, the TF_SPEC tiles only (a pixel that reads the palette, or
 * not kept); TF_PC's pixels show the classic colour as the view holds it at their own place (memo_put's cl, what
 * present_scale wrote there), so a frame pixel beside a changed one reaches them only through the scale's taps */
int pmod_pal_tiles_spec(const PresentFrame *f, const PresentRect *c, PresentRect *out)
{
    return pal_tiles_m(f, c, (uint8_t)TF_SPEC, out);
}
/* ---- MODERN-43 (end) ---- */

/* ---- DISPLAY-69: the hole pass's state (hole_pass, after compose_body's compose) ---- */
#define HOLE_FR PWL_HOLE_MAX        /* the hole's frame rectangles at most (pwl_hole_frame_rects; more: no pass) */
static int g_hole_on;               /* the mirror holds pmap's M at g_hole_sr: map_world takes those points too */
static int g_hole_job;              /* the hole's pixels being composed: memo_put keeps none of them */
static int g_hole_off;              /* tests (pmod_test_hole): no pass */
static PresentRect g_hole_sr[HOLE_FR];   /* the patched screen rectangles (the covered client, disjoint) */
static int g_hole_n;
static PmodHoleStats g_hole_st;     /* pmod_hole_stats */

/* screen pixel (sx, sy) lies in the covered client the hole pass patched */
static int hole_has(int32_t sx, int32_t sy)
{
    int i;
    for (i = 0; g_hole_on && i < g_hole_n; i++) {
        if (sx >= g_hole_sr[i].l && sx < g_hole_sr[i].r && sy >= g_hole_sr[i].t && sy < g_hole_sr[i].b) {
            return 1;
        }
    }
    return 0;
}

/* the outcome of client pixel mi kept (code 1 fallback, 2 unverified, 3 drawn with colour c), unless `keep` is 0 or
 * the pixel read the time; ud: it was made over the client pixel's classic colour, kept when that (cl) was the screen
 * pixel's palette colour (entry ix, colour rgb).  DISPLAY-69: a hole pixel is never kept (g_hole_job: its colour comes
 * from pmap's M, which the memo's forgets do not follow); its word and tile flags say so (a palette step's job) */
static void memo_put(size_t mi, uint32_t code, uint32_t c, int keep, int ud, uint32_t cl, uint8_t ix, uint32_t rgb)
{
    uint32_t m = code;
    int nokeep = !keep || g_hole_job || g_px_time || pmod_time_used || (ud && (cl & 0xFFFFFFu) != rgb);
    if (!g_far_reach) {
        g_px_reach = 255;                   /* MODERN-27: PMOD_FAR_REACH off */
    }
    g_mf[mi] = !g_px_far ? 0u : g_px_reach < 1 ? 1u : g_px_reach > 255 ? 255u : (uint8_t)g_px_reach;   /* MODERN-27 */
    g_mp[mi] = (uint8_t)(g_px_pos != 0);    /* MODERN-27 */
    if (nokeep || code != 3u || ud || g_px_pal || g_px_far) {
        /* MODERN-22: its tile may hold a job (pmod_pal_jobs; only a drawn pixel free of the palette, the time and its
         * classic colour may not) */
        uint8_t tb = (uint8_t)((g_px_far ? TF_FAR : 0u) |
                               (nokeep || g_px_pal ? TF_SPEC : code != 3u || ud ? TF_PC : 0u));
        CBand *bd = g_band;
        size_t o = bd != NULL ? (size_t)bd->tr0 * (size_t)g_tf_w : 0u;
        if (bd != NULL && bd->ntfu > 0u && g_mtile >= o && g_mtile - o < bd->ntfu) {
            bd->tf[g_mtile - o] |= tb;          /* MODERN-27: the band's own (compose_tail) */
        } else {
            g_tf[g_mtile] |= tb;
        }
    }
    if (nokeep) {
        /* MODERN-18 (play): one its animation's step composes again (or samples again, an APx entry), and the palette
         * groups it read (pmod_pal_jobs) */
        g_mm[mi] = (g_tick << MEMO_TICK_SHIFT) | (g_px_sched && !ud ? MEMO_SCHED : 0u) | (g_px_pal ? MEMO_APAL : 0u);
        if (g_px_pal) {
            g_mg[mi] = g_px_gm;
        } else if (g_apfast && g_px_apx && !ud && code == 3u) {
            g_mm[mi] |= MEMO_APX;               /* MODERN-27 (its tick above) */
        }
        return;
    }
    if (ud) {
        pal_note(ix);
        m |= MEMO_UD;
    }
    if (g_px_pal) {
        m |= MEMO_PAL | (g_px_pal == 2 ? MEMO_PANY : (uint32_t)g_px_ix << 5);
        if (g_px_pal == 2) {
            g_mg[mi] = g_px_gm;             /* MODERN-18 */
        }
    }
    g_mm[mi] = (g_tick << MEMO_TICK_SHIFT) | m;
    g_mo[mi] = c;
}

static void compose_body(const PresentFrame *f, uint32_t *view, int32_t cw, int32_t ch,
                         const struct PresentLayout *L, PresentRect *out);
static void compose_tail(int nb, const struct CBand *b, PresentRect *out);

void pmod_compose(const PresentFrame *f, uint32_t *view, int32_t cw, int32_t ch, const struct PresentLayout *L,
                  PresentRect *out)
{
    uint64_t psp0 = pspeed_on ? host_now_us() : 0u;   /* MODERN-23: the speed log */
    pmod_join();                                /* MODERN-26 */
    if (pspeed_on && out != NULL && out->r > out->l && out->b > out->t) {
        pspeed_px((uint64_t)(out->r - out->l) * (uint64_t)(out->b - out->t));
    }
    compose_body(f, view, cw, ch, L, out);
    pspeed_add(PSP_COMPOSE, psp0);
}

/* ---- MODERN-24 (docs/modern-performance.md 12): the compose's rows in bands, on several threads ---------------------
 * A whole view at 2560 x 1529 is 3.9 million client pixels, about 0.3 to 0.9 us each on the core's thread: 1.2 to 3.5 s.
 * The rows below the memo's begin (memo_begin, the covers, the columns, the planes' fractions: on the core's thread)
 * are cut into bands of whole screen tile rows (g_tf: no tile has pixels of two bands) of about PAR_BAND_PX client
 * pixels (MODERN-27: begun on the pool, whole frame rows of about PAR_FINE_PX, each band's tiles' flags its own),
 * composed by host_par_run on the pool's threads (host.h).  A band writes only its own rows' client pixels,
 * memo words and tiles; what its pixels read is the mirror, the covers and the pack (unchanged meanwhile) and the
 * caches, which give the same value whoever made it (pure: the composites, the samples, the planes, the images, the
 * still tables; made under their locks, nothing freed or evicted until the bands end: par_begin, par_end).  The
 * pixel's scratch and the one-entry caches are per thread (PM_TLS).  What a pixel adds to the view's sets is kept by
 * its band (anim_note's calls in order, tanim_note's rectangle) and joined after the bands in band order, so the
 * due set is the one the rows in order make.  The output is the same for any number of threads; tests compose the
 * bands in reverse order on one thread (pmod_test_par).  Nothing of the core or its random numbers is touched. */
#define PAR_MIN_PX 65536                /* a smaller compose on the core's thread alone */
#define PAR_BAND_PX 49152               /* about a band's client pixels (several bands per thread) */
#define PAR_ASYNC_MIN_PX 4096           /* MODERN-26: a smaller compose begun on the pool stays on the core's thread */
typedef struct CJob {
    const PmodPack *pk;
    const PresentFrame *f;
    uint32_t *view;
    int32_t cw, ch;
    const struct PresentLayout *L;
    PresentRect h;
    int wl, mo;
    int apf;                        /* MODERN-27: MEMO_APX pixels from g_apv */
    double fpx, fpy;
    int nb;
    int rev;                        /* tests: the bands in reverse order */
    const PresentScaler *sc;        /* MODERN-27: each band scales its rows (src: the frame's pixels) */
    const uint32_t *src;
    int hole;                       /* DISPLAY-69: the hole pass's: only pwl_point_hole's pixels, the rest untouched */
} CJob;
/* MODERN-27 (item 5): a stop (pmod_compose_stop) leaves out the bands not yet begun and waits for those in
 * progress, so a compose's bands on the pool are whole frame rows of about PAR_FINE_PX client pixels (a tile row
 * split among bands: each band's tiles' flags its own until compose_tail joins them).  A stop comes after the
 * compose ran STOP_MIN_US (the core probes about every millisecond while it waits for input: a stop at each would
 * leave the pool little done) */
#define PAR_FINE_PX 12288
#define STOP_MIN_US 8000u
static uint32_t g_stop_min = STOP_MIN_US;   /* pmod_test_stop_min */
static const PresentScaler *g_bsc;  /* MODERN-27: pmod_compose_start_scaled's, for compose_body's job */
static const uint32_t *g_bsrc;
static int g_bsdone;                /* compose_body's job scales its rows (all of the asked rectangle's) */
static CBand *g_cb;                 /* the bands (their records kept for the next compose) */
static int g_ncb;
/* (g_par_test: pmod_test_par, declared before the animated terrain's step) */
static int g_small_par;             /* MODERN-27: pmod_compose_small_par */

/* MODERN-26 (pmod.h pmod_compose_start): a compose whose bands run on the pool while the core's thread goes on.  It
 * is compose_body's compose, cut after the bands' start: what the bands read (the mirror, the covers, the memo's
 * begin, the columns, the pack's tables and images; the caller's frame, view and layout) stays as it is until
 * pmod_join, which every other entry of the compositor's state's comes after (present.c: the core's frames, probes
 * and events, the layout, the tick's other work; here the compose, the pack's reader and its closing); then the
 * bands' records join in band order as after host_par_run.  Nothing of the core or its random numbers is touched. */
static struct {
    int want;                       /* compose_body may leave its bands running */
    int on;                         /* they run, or ran and the compose has not ended */
    int ended;                      /* ended (pmod_join), its rectangle not yet taken */
    int nb;
    int taken;                      /* MODERN-27: the bands that ran, 0 .. taken - 1 (pmod_compose_stop) */
    int32_t rest;                   /* MODERN-27: the first frame row of those left out, -1 none */
    uint64_t t0;                    /* MODERN-27: its bands' start (host time, us) */
    CJob J;
    PresentRect out;
} g_as;
static double g_band_ns;            /* MODERN-27: a band's ns a client pixel on its thread (pmod_compose_cut; 0 none) */

void pmod_test_par(int on)
{
    g_par_test = on != 0;
}

void pmod_compose_small_par(int on)
{
    g_small_par = on != 0;
}

void pmod_test_stop_min(int none)
{
    g_stop_min = none ? 0u : STOP_MIN_US;   /* MODERN-27 */
}

/* the bands of client rows h->t .. h->b - 1 into g_cb (whole screen tile rows each; MODERN-27: a compose begun on
 * the pool or under pmod_compose_small_par, whole frame rows), their count */
static int bands_make(const PresentFrame *f, const struct PresentLayout *L, const PresentRect *h)
{
    int64_t row = (int64_t)(h->r - h->l);
    int fine = (g_as.want || g_small_par) && !g_par_test;   /* MODERN-27 (g_small_par: a wide job of one tile row) */
    int64_t lim = g_par_test ? 1 : fine ? PAR_FINE_PX : PAR_BAND_PX;   /* tests: a band per tile row */
    int64_t acc = 0;
    int32_t t = h->t;
    int32_t prev = INT32_MIN;
    int32_t hy;
    int n = 0;
    int cap = (int)(h->b - h->t) + 1;
    if (!g_par_test) {
        /* MODERN-27: a smaller compose in smaller bands, about two a thread (a menu's or a window's rectangle on
         * every thread, not on its PAR_BAND_PX's few; at least a tile row each, as before) */
        int64_t q = row * (int64_t)(h->b - h->t) / (2 * (int64_t)host_par_threads());
        lim = q < lim ? (q < 1 ? 1 : q) : lim;
    }
    if (g_ncb < cap) {
        int i;
        CBand *m = (CBand *)host_alloc((size_t)cap * sizeof(CBand));
        memset(m, 0, (size_t)cap * sizeof(CBand));
        for (i = 0; i < g_ncb; i++) {
            m[i] = g_cb[i];                     /* their records' buffers */
        }
        host_free(g_cb);
        g_cb = m;
        g_ncb = cap;
    }
    for (hy = h->t; hy <= h->b; hy++) {
        int32_t tr = prev;
        if (hy < h->b) {
            int64_t ny = (2 * (int64_t)(hy - L->oy) + 1) * L->h * 32768;
            int32_t fy = (int32_t)(ny / (65536 * (int64_t)L->sh));   /* as compose_rows */
            tr = fy < 0 ? -1 : fy >= f->h ? -2 : fine ? fy : fy / PT_H;
        }
        if (hy > t && (hy == h->b || (tr != prev && acc >= lim))) {
            CBand *B = &g_cb[n++];
            memset(B, 0, offsetof(CBand, log));
            B->nlog = 0u;
            memset(&B->tanim, 0, sizeof B->tanim);
            B->tanim_next = 0u;
            B->tanim_any = 0;
            B->t = t;
            B->b = hy;
            t = hy;
            acc = 0;
        }
        prev = tr;
        acc += row;
    }
    return n;
}

/* before the bands: what their pixels would make at first use on any thread, made now (the glyphs' neighbourhood, the
 * pmod_ui tables, the caches' tables and the picture cache's forgetting), room in the pack's file table; then
 * pmod_par */
static void par_begin(const PmodPack *pk, double fpx, double fpy)
{
    pmod_pack_par_begin();
    pmod_ui_par_prep(pk);
    plate_prep(pk);                             /* MODERN-31 */
    if (pk->nglyphs > 0 && !g_nocache && M.idx != NULL) {
        (void)glyph_near(pk);
    }
    if (!g_nocache) {
        Px q;
        memset(&q, 0, sizeof q);
        q.fpx = fpx;
        q.fpy = fpy;
        (void)ac_slot(0u, 1, 1, &q);            /* forgotten here when the footprint or the probes changed */
        if (g_sc == NULL) {
            g_sc = (SCache *)host_alloc(((size_t)1 << SC_BITS) * sizeof(SCache));
            memset(g_sc, 0, ((size_t)1 << SC_BITS) * sizeof(SCache));
        }
    }
    if (g_comp == NULL) {
        g_comp = (Comp *)host_alloc((size_t)COMP_N * sizeof(Comp));
    }
    pmod_par = 1;
}

/* after the bands: the composites over the budget and those kept aside freed, the pack's cache to its budget */
static void par_end(void)
{
    int i;
    pmod_par = 0;
    if (g_ncomp_ovf > 0) {
        for (i = 0; i < g_ncomp_ovf; i++) {
            host_free(g_comp_ovf[i]);
        }
        g_ncomp_ovf = 0;
        g_comp_gen++;                           /* every thread's terrain_art made again */
    }
    if (g_ncomp >= COMP_N * 3 / 4 || g_comp_bytes > COMP_BYTES) {
        comp_free();
    }
    pmod_pack_par_end();
}

static void compose_rows(const CJob *J, CBand *B);

/* MODERN-27: the sums band B's scale of job J uses (compose_rows: present_scale_rows): its own (a band on the
 * pool), or the scaler's (NULL) */
static uint32_t *band_acc(const CJob *J, CBand *B)
{
    uint32_t *acc = NULL;
    if (J->sc->L.policy != PRESENT_INTEGER && J->sc->L.filter != PRESENT_NEAREST) {
        size_t need = 3u * (size_t)(J->sc->L.w > 0 ? J->sc->L.w : 1);
        if (B->nacc < need) {
            host_free(B->acc);
            B->acc = (uint32_t *)host_alloc(need * sizeof(uint32_t));
            B->nacc = need;
        }
        acc = B->acc;
    }
    return acc;
}

/* MODERN-27: band B's tiles' flags, zero: g_tf's tile rows of its frame rows (memo_put sets them, compose_tail joins
 * them: a tile row may be split among bands) */
static void band_tf(const CJob *J, CBand *B)
{
    const struct PresentLayout *L = J->L;
    int64_t n0 = (2 * (int64_t)(B->t - L->oy) + 1) * L->h * 32768;
    int64_t n1 = (2 * (int64_t)(B->b - 1 - L->oy) + 1) * L->h * 32768;
    int32_t f0 = (int32_t)(n0 / (65536 * (int64_t)L->sh));   /* as compose_rows */
    int32_t f1 = (int32_t)(n1 / (65536 * (int64_t)L->sh));
    size_t need;
    B->ntfu = 0u;
    f0 = f0 < 0 ? 0 : f0;
    f1 = f1 >= J->f->h ? J->f->h - 1 : f1;
    f1 = f1 >= g_tf_h * PT_H ? g_tf_h * PT_H - 1 : f1;
    B->tr0 = f0 / PT_H;
    if (g_tf == NULL || g_tf_w <= 0 || f1 < f0) {
        return;
    }
    need = (size_t)(f1 / PT_H - f0 / PT_H + 1) * (size_t)g_tf_w;
    if (B->ntf < need) {
        host_free(B->tf);
        B->tf = (uint8_t *)host_alloc(need);
        B->ntf = need;
    }
    memset(B->tf, 0, need);
    B->ntfu = need;
}

/* host_par_run's call: band i (the last first in tests) */
static void band_run(void *arg, int i)
{
    const CJob *J = (const CJob *)arg;
    CBand *B = &g_cb[J->rev ? J->nb - 1 - i : i];
    B->t0 = host_now_us();                      /* MODERN-27: pmod_compose_cut */
    B->sacc = J->sc != NULL ? band_acc(J, B) : NULL;   /* MODERN-27 */
    band_tf(J, B);
    g_band = B;
    compose_rows(J, B);
    g_band = NULL;
    B->t1 = host_now_us();
}

/* client rows B->t .. B->b - 1 of the compose J (compose_body's loop until MODERN-24) */
static void compose_rows(const CJob *J, CBand *B)
{
    const PmodPack *pk = J->pk;
    const PresentFrame *f = J->f;
    uint32_t *view = J->view;
    int32_t cw = J->cw;
    int32_t ch = J->ch;
    const struct PresentLayout *L = J->L;
    PresentRect h = J->h;
    int wl = J->wl;
    int mo = J->mo;
    int hole = J->hole;                         /* DISPLAY-69: the other pixels are compose_body's, left as they are */
    double fpx = J->fpx;
    double fpy = J->fpy;
    int32_t hx;
    int32_t hy;
    if (J->sc != NULL) {
        /* MODERN-27 (item 5): its rows' classic picture first (as present_scale writes it): the rows of a band a
         * stop leaves out stay as they were (the window's composite, as the memo knows it) */
        present_scale_rows(J->sc, J->src, view, h.l, h.r, B->t, B->b, B->sacc);
    }
    for (hy = B->t; hy < B->b; hy++) {
        const APx *apr = g_due_step ? g_ap + (size_t)hy * (size_t)cw : NULL;   /* MODERN-18 */
        /* MODERN-27: the row's entries go below pixel by pixel (apz), but a MEMO_APX pixel's (taken from g_apv) */
        APx *apz = g_ap != NULL && !g_due_step && !g_aside ? g_ap + (size_t)hy * (size_t)cw : NULL;
        int64_t ny = (2 * (int64_t)(hy - L->oy) + 1) * L->h * 32768;
        int32_t fy = (int32_t)(ny / (65536 * (int64_t)L->sh));
        uint32_t v = (uint32_t)((ny / L->sh) & 0xFFFF);
        uint32_t *line = view + (size_t)hy * (size_t)cw;
        int32_t rl = -1;                        /* MODERN-15: the row's drawn pixels, rl .. rr - 1 (-1: none) */
        int32_t rr = -1;
        int32_t lfx = -1;
        int32_t sx = -1;
        int32_t sy = -1;
        int okp = 0;
        uint32_t sw = W16_PROV_NONE;            /* MODERN-15: the screen pixel's word, index and colour, verified */
        uint8_t six = 0;
        uint32_t srgb = 0u;
        int sver = -1;                          /* once per screen pixel (-1: not yet) */
        int ssub = 0;
        int sfk = -1;                           /* MODERN-15: pic_fast looked at (-1: not yet), its plane, entry */
        APlane *sfp = NULL;
        size_t sfb = 0;
        int sfbl = PMOD_BLEND_NORMAL;
        size_t rvi = g_apl.nv > 0 ? (size_t)((hy - L->oy) % g_apl.nv) : 0;
        size_t ttr;                             /* MODERN-22: the row's first tile (g_tf; the screen's frame) */
        int nlz = 0;                            /* MODERN-55: the row's pixels near an extra city name (lab_zone) */
        struct {
            int32_t hx;
            int ci;
            int32_t lx, ly;
        } lz[LZ_MAX];
        if (fy < 0 || fy >= f->h) {
            if (apz != NULL && !hole) {
                memset(apz + h.l, 0, (size_t)(h.r - h.l) * sizeof(APx));
            }
            continue;
        }
        ttr = (size_t)(fy / PT_H) * (size_t)g_tf_w;
        for (hx = h.l; hx < h.r; hx++) {
            int32_t fx = g_colx[hx];
            uint32_t u = g_colu[hx];
            if (apr != NULL && apr[hx].e != 0u) {
                line[hx] = g_apv[(size_t)hy * (size_t)cw + (size_t)hx];  /* MODERN-18: the terrain step's */
                rl = rl < 0 ? hx : rl;
                rr = hx + 1;
                continue;
            }
            size_t mi = (size_t)hy * (size_t)cw + (size_t)hx;
            int ud = 0;
            uint32_t cl;
            uint32_t w;
            uint8_t ix;
            uint32_t prgb;
            uint32_t art;
            int ok;
            int blend;
            int subst = 0;
            int pa = 0;
            int mixed = 0;
            int pcov = 0;                       /* MODERN-18: one still instance over opaque animated terrain */
            uint32_t pcart = 0u;
            uint32_t pcc = 0u;
            uint64_t pnext = UINT64_MAX;
            Px p;
            if (fx < 0 || fx >= f->w) {
                if (apz != NULL && !hole) {
                    memset(&apz[hx], 0, sizeof apz[hx]);
                }
                continue;
            }
            if (fx != lfx) {
                lfx = fx;
                g_mtile = ttr + (size_t)(fx / PT_W);   /* MODERN-22 (memo_put: the memo is the screen's) */
                okp = 1;
                if (hole) {
                    /* DISPLAY-69: a covered client pixel of the map piece, its screen point patched from pmap's M */
                    okp = pwl_point_hole(fx, fy, &sx, &sy) && hole_has(sx, sy);
                } else if (wl) {
                    int part = -1;
                    okp = pwl_point(fx, fy, -1, &sx, &sy, &part) == 1;
                } else {
                    sx = fx;
                    sy = fy;
                }
                okp = okp && sx >= 0 && sy >= 0 && sx < M.w && sy < M.h;
                if (okp) {
                    size_t si = (size_t)sy * (size_t)M.w + (size_t)sx;
                    six = M.idx[si];
                    srgb = ((uint32_t)M.rgb[3 * six] << 16) | ((uint32_t)M.rgb[3 * six + 1] << 8) |
                           M.rgb[3 * six + 2];
                    sw = M.top != NULL ? M.top[si] : W16_PROV_NONE;
                    sver = -1;
                    ssub = 0;
                    sfk = -1;
                    sfp = NULL;
                    okp =(f->px[(size_t)fy * (size_t)f->w + (size_t)fx] & 0xFFFFFFu) == srgb;
                }
            }
            if (!okp) {
                if (apz != NULL && !hole) {
                    memset(&apz[hx], 0, sizeof apz[hx]);
                }
                continue;
            }
            if (nlz < LZ_MAX && g_lab_any && lab_zone(sx, sy, sw, &lz[nlz].ci, &lz[nlz].lx, &lz[nlz].ly)) {
                lz[nlz].hx = hx;                /* MODERN-55: its glyphs drawn over the pixel below */
                nlz++;
            }
            if (apz != NULL) {
                if (mo && J->apf && apz[hx].e != 0u && (g_mm[mi] & (3u | MEMO_APX)) == MEMO_APX &&
                    (g_mm[mi] >> MEMO_TICK_SHIFT) >= g_inv) {
                    /* MODERN-27: animated terrain alone as its entry made it: its step's colour */
                    line[hx] = g_apv[mi];
                    B->reused++;
                    B->drawn++;
                    rl = rl < 0 ? hx : rl;
                    rr = hx + 1;
                    continue;
                }
                memset(&apz[hx], 0, sizeof apz[hx]);
            }
            if (mo && !hole) {                  /* DISPLAY-69: a hole pixel never as the memo kept it */
                uint32_t mt = g_mm[mi];
                uint32_t tk = mt >> MEMO_TICK_SHIFT;
                if ((mt & 3u) != 0u && tk >= g_inv &&
                    ((mt & MEMO_PAL) == 0u ||
                     ((mt & MEMO_PANY) != 0u ? pany_ok(g_mg[mi], tk) : tk >= g_pix[(mt >> 5) & 255u])) &&
                    ((mt & MEMO_UD) == 0u || (line[hx] & 0xFFFFFFu) == srgb)) {
                    /* MODERN-15: as the last compose made it */
                    B->reused++;
                    if ((mt & 3u) == 1u) {
                        B->fallback++;
                    } else if ((mt & 3u) == 2u) {
                        B->unverified++;
                    } else {
                        line[hx] = g_mo[mi];
                        B->drawn++;
                        rl = rl < 0 ? hx : rl;
                        rr = hx + 1;
                    }
                    continue;
                }
            }
            g_px_pal = 0;
            g_px_gm = 0u;
            g_px_sched = 0;
            g_px_time = 0;
            g_px_far = 0;                       /* MODERN-22 */
            g_px_pos = 0;                       /* MODERN-27 */
            g_px_apx = 0;                       /* MODERN-27 */
            g_px_reach = wl ? 255 : 0;          /* MODERN-27 (the world layer's screen pixels: another mapping) */
            g_px_ox = sx;
            g_px_oy = sy;
            pmod_time_used = 0;
            ix = six;
            prgb = srgb;
            w = sw;
            cl = line[hx];                      /* MODERN-15: the classic pixel, before the compose writes */
            {
                uint32_t k0 = w16q_prov_kind(w);   /* MODERN-03c: GLYPH, CHROME and NONE need no verification */
                if (k0 != W16_PROV_NONE && k0 != W16_PROV_GLYPH && k0 != W16_PROV_CHROME && sver < 0) {
                    sver = pmod_verify(w, ix, &ssub);
                }
                subst = ssub;
                if (k0 != W16_PROV_NONE && k0 != W16_PROV_GLYPH && k0 != W16_PROV_CHROME && !sver) {
                    B->fallback++;
                    if (mo) {
                        memo_put(mi, 1u, 0u, 1, 0, cl, ix, prgb);
                    }
                    continue;
                }
            }
            p.sx = sx;
            p.sy = sy;
            p.u = u;
            p.v = v;
            p.fpx = fpx;
            p.fpy = fpy;
            p.hx = hx;
            p.hy = hy;
            p.civ = prgb;
            p.civ_i1 = (int16_t)(ix + 1);
            p.subst = subst;
            p.wat = NULL;
            p.wx = 0;
            p.wy = 0;
            /* MODERN-51's raster name (map_label) was drawn here until MODERN-55: lab_zone's pixels, after the row */
            if (city_in(&p)) {
                /* MODERN-36: on the windowless canvas too (p's screen point is pwl_point's: the map piece's visible
                 * pixel), where the city's box stayed classic (its PIC claim has no art of its own) */
                uint32_t c;
                sfk = -1;                       /* MODERN-17: a city's square: no plane's sample for it */
                if (city_screen(pk, w, &p, &c)) {
                    line[hx] = c;
                    if (mo) {
                        memo_put(mi, 3u, c, 1, 0, cl, ix, prgb);
                    }
                    B->drawn++;
                    rl = rl < 0 ? hx : rl;
                    rr = hx + 1;
                    continue;
                }
            } else if (sfk < 0) {
                sfk = 1;
                sfp = !wl && w16q_prov_kind(w) == W16_PROV_PIC ? pic_fast(pk, w, sx, sy, &sfb, &sfbl) : NULL;
            }
            if (sfp != NULL) {
                /* MODERN-15: the plane's sample as art_of gives it, opaque: what the general path below makes */
                size_t e = sfb + rvi * (size_t)sfp->w * (size_t)g_apl.nu + g_colui[hx];
                if (sfp->ok[e]) {
                    uint32_t c = sfp->c[e];
                    if (subst) {
                        pal_note(six);
                        c = tint(c, prgb, 255u);
                    }
                    if (sfbl == PMOD_BLEND_OPAQUE || (c >> 24) == 255u) {
                        line[hx] = c & 0xFFFFFFu;
                        if (mo) {
                            memo_put(mi, 3u, line[hx], 1, 0, cl, ix, prgb);
                        }
                        B->drawn++;
                        rl = rl < 0 ? hx : rl;
                        rr = hx + 1;
                        continue;
                    }
                }
            }
            if (w16q_prov_kind(w) == W16_PROV_GLYPH) {
                uint32_t c;
                if (!glyph_px(pk, w, &p, &c)) {
                    B->unverified++;
                    if (mo) {
                        memo_put(mi, 2u, 0u, 1, 0, cl, ix, prgb);
                    }
                    continue;
                }
                line[hx] = c;
                if (mo) {
                    memo_put(mi, 3u, c, 1, 0, cl, ix, prgb);
                }
                B->drawn++;
                rl = rl < 0 ? hx : rl;
                rr = hx + 1;
                continue;
            }
            g_pa.valid = 0;
            if (w16q_prov_kind(w) == W16_PROV_CHROME || w16q_prov_kind(w) == W16_PROV_NONE) {
                art = art_any(pk, w, &p, ix, &ok, &blend);
            } else {
                art = art_of(pk, w, &p, &ok, &blend);
            }
            pa = g_pa.valid;                    /* MODERN-06: animated terrain alone (fast) unless mixed below */
            g_pa.valid = 0;
            if (C.n > 0 && w16q_prov_kind(w) == W16_PROV_TILE) {
                uint32_t c = ok ? over(art, line[hx], blend) : line[hx];
                int d0 = !ok || over_dep(art, blend);
                if (cover_at(pk, &p, &c)) {
                    if (pa && !mixed && !d0 && g_cv_n == 1 && !g_cv_anim && g_cv_blend != PMOD_BLEND_OPAQUE) {
                        pcov = g_cv_blend + 1;  /* MODERN-18: the step draws it again (ap_note, pmod_anim_terrain) */
                        pcart = g_cv_art;
                        pcc = c;
                    }
                    ud = d0;                    /* MODERN-15: over the classic pixel */
                    ok = 1;                     /* 10.13: rectangles and margins over this terrain pixel */
                    art = 0xFF000000u | c;
                    blend = PMOD_BLEND_OPAQUE;
                    mixed = 1;
                }
            }
            if (!ok && pk->nrules > 0 && w16q_prov_kind(w) != W16_PROV_CHROME && w16q_prov_kind(w) != W16_PROV_NONE &&
                !rule_line(w, &p)) {                /* DISPLAY-69 (I) */
                art = pmod_ui_rule(pk, w, sx, sy, fpx, fpy, hx, hy, &ok, &blend);
                g_px_pos |= ok;                 /* MODERN-38: a rule's texture lies at the client pixel (scroll_shift) */
            }
            if (!ok) {
                uint32_t c;
                if (C.ncov > 0 && cover_off(pk, w, &p, line[hx], &c)) {
                    line[hx] = c;               /* MODERN-13: a cover over a pixel without art of its own */
                    if (pk->nglyphs > 0 && glyph_edge(pk, &p, line[hx], &c)) {
                        line[hx] = c;
                    }
                    if (mo) {
                        memo_put(mi, 3u, line[hx], 1, 1, cl, ix, prgb);  /* MODERN-15: over the classic pixel */
                    }
                    B->drawn++;
                    rl = rl < 0 ? hx : rl;
                    rr = hx + 1;
                    continue;
                }
                if (pk->nglyphs > 0 && glyph_edge(pk, &p, line[hx], &c)) {
                    line[hx] = c;               /* MODERN-03c: a glyph's ink past the original's pixels */
                    if (mo) {
                        memo_put(mi, 3u, c, 1, 1, cl, ix, prgb);         /* MODERN-15: over the classic pixel */
                    }
                    B->drawn++;
                    rl = rl < 0 ? hx : rl;
                    rr = hx + 1;
                    continue;
                }
                B->unverified++;
                if (mo) {
                    memo_put(mi, 2u, 0u, 1, 0, cl, ix, prgb);
                }
                continue;
            }
            {
                uint32_t under = line[hx];
                int uu = 1;                     /* MODERN-15: under is the classic pixel */
                g_sp_post = 0;
                if ((art >> 24) != 255u && blend == PMOD_BLEND_NORMAL && w16q_prov_kind(w) == W16_PROV_PIC &&
                    csm_under(pk, w, &p, &under)) {
                    mixed = 1;                  /* MODERN-50: a city map box icon over its square's art */
                    uu = 0;
                } else if ((art >> 24) != 255u && blend == PMOD_BLEND_NORMAL && g_ncvsq > 0 &&
                    w16q_prov_kind(w) == W16_PROV_PIC &&
                    sq_under(pk, w, M.below != NULL ? M.below[(size_t)sy * (size_t)M.w + (size_t)sx] : W16_PROV_NONE,
                             &p, &under)) {
                    mixed = 1;                  /* MODERN-31 (B2): the square under a unit, built again */
                    uu = 0;
                } else if ((art >> 24) != 255u && blend == PMOD_BLEND_NORMAL && M.below != NULL &&
                    w16q_prov_kind(w) == W16_PROV_PIC &&
                    w16q_prov_kind(M.below[(size_t)sy * (size_t)M.w + (size_t)sx]) != W16_PROV_TILE &&
                    stack_under(pk, w, M.below[(size_t)sy * (size_t)M.w + (size_t)sx], &p, &under)) {
                    mixed = 1;                  /* MODERN-06: a stack's under, built again (10.20) */
                    uu = 0;
                } else if ((art >> 24) != 255u && blend == PMOD_BLEND_NORMAL && M.below != NULL) {
                    uint32_t bw = M.below[(size_t)sy * (size_t)M.w + (size_t)sx];
                    int bok = 0;
                    int bbl;
                    Px q = p;
                    uint32_t ba;
                    q.subst = 0;
                    ba = art_of(pk, bw, &q, &bok, &bbl);
                    if (bok) {
                        under = over(ba, under, bbl);
                        uu = over_dep(ba, bbl);
                    }
                    if (g_pa.valid) {
                        mixed = 1;              /* animated terrain below a translucent claim */
                        pa = 1;
                        pnext = g_pa.next;
                        g_pa.valid = 0;
                    }
                }
                line[hx] = over(art, under, blend);
                if (g_sp_post) {
                    line[hx] = over(g_sp_art, line[hx], PMOD_BLEND_NORMAL);   /* MODERN-50: the special over it */
                    g_sp_post = 0;
                }
                ud |= uu && over_dep(art, blend);
                if (C.ncov > 0) {
                    uint32_t c;
                    if (cover_off(pk, w, &p, line[hx], &c)) {
                        line[hx] = c;           /* MODERN-13: covers off the map */
                        mixed = 1;
                    }
                }
                if (pk->nglyphs > 0) {
                    uint32_t c;
                    if (glyph_edge(pk, &p, line[hx], &c)) {
                        line[hx] = c;
                        mixed = 1;
                    }
                }
            }
            if (pa && !g_aside) {
                /* MODERN-18: mixed only by the one still instance, nothing after it (covers off, glyph edges) */
                int cv = pcov != 0 && line[hx] == pcc && !ud ? pcov : 0;
                ap_note(&p, cv != 0 ? 0 : line[hx] == over(art, line[hx], PMOD_BLEND_NORMAL) && (art >> 24) == 255u ? mixed : 1,
                        pnext, cw, ch, cv, pcart, line[hx]);
            }
            if (mo) {
                memo_put(mi, 3u, line[hx], !pa, ud, cl, ix, prgb);
            }
            B->drawn++;
            rl = rl < 0 ? hx : rl;
            rr = hx + 1;
        }
        {
            /* MODERN-55: an extra city name's Modern glyphs over the pixels the row made (the memo keeps the map's
             * colour; a pixel the name inks is no terrain step's: the step would draw the map without it) */
            int k;
            for (k = 0; k < nlz; k++) {
                int32_t x = lz[k].hx;
                uint32_t c = lab_ink(pk, lz[k].ci, lz[k].lx, lz[k].ly, g_colu[x], v, fpx, line[x] & 0xFFFFFFu);
                if (c != (line[x] & 0xFFFFFFu)) {
                    line[x] = c;
                    if (apz != NULL) {
                        memset(&apz[x], 0, sizeof apz[x]);
                    } else if (g_ap != NULL && !g_aside) {
                        /* FORUM-63: an asset step's compose (g_due_step) composes a name's pixel over animated water
                         * in full and ap_note gives it an entry again; left there, the next terrain step drew the
                         * water without the name ("some names flash continuously"): the entry goes here too */
                        memset(&g_ap[(size_t)hy * (size_t)cw + (size_t)x], 0, sizeof g_ap[0]);
                    }
                    rl = rl < 0 || x < rl ? x : rl;
                    rr = x + 1 > rr ? x + 1 : rr;
                }
            }
        }
        if (rl >= 0) {
            grow_px(&B->grow, rl, hy);
            grow_px(&B->grow, rr - 1, hy);
        }
    }
}

/* MODERN-41 (docs/modern-performance.md 20): the memo on the windowless canvas too.  It was off there ("nothing kept"):
 * each step of the map's colour cycling composed the whole canvas afresh, 0.9 s at 1920 x 1440 and 1 to 4.5 s at
 * 2560 x 1528 on a busy machine, several times a second (the user's windowless play of 2026-11-07).  A canvas pixel is
 * a screen pixel through the arrangement (pwl_point: the pieces, the floats, the map's offset), which the memo's own
 * rules do not follow; so every pixel is forgotten when the arrangement or the map's offset is not the last compose's,
 * and at a change between the canvas and the framed screen; MODERN-41 also at any change of the mirror, a local one
 * too, which MODERN-42 maps through the arrangement instead (local_forget_wl, memo_begin).  What stays is the palette's
 * step and the rest of a local change: the canvas's pixels the same screen pixels, and the memo's palette and local
 * rules (a pixel that read a changed entry, the time, or the mirror near a local change composed again).  The scroll
 * shift is off on the canvas (scroll_shift).  1 when the memo must forget everything */
static PwlArr g_wl_arr;
static int32_t g_wl_mdx, g_wl_mdy;
static int g_wl_was = -1;

/* MODERN-45: 1 when arrangements a and b differ in more than their floats: not both made (active, not paused), or
 * another canvas, column side, S's inserted rows, S's added columns (PARITY-WM) or piece */
static int wl_arr_geo(const PwlArr *a, const PwlArr *b)
{
    int k;
    if (!a->active || a->paused || !b->active || b->paused || a->left != b->left || a->cw != b->cw ||
        a->ch != b->ch || a->s_cut != b->s_cut || a->s_ext != b->s_ext || a->s_xl != b->s_xl || a->s_xr != b->s_xr) {
        return 1;
    }
    for (k = 0; k < PWL_PIECES + 1; k++) {
        const PwlPiece *p = &a->p[k];
        const PwlPiece *q = &b->p[k];
        if (p->on != q->on || p->dx != q->dx || p->dy != q->dy || p->src.l != q->src.l || p->src.t != q->src.t ||
            p->src.r != q->src.r || p->src.b != q->src.b) {
            return 1;
        }
    }
    return 0;
}

/* MODERN-45: 1 when the floats of a and b differ (their count, or any field of one of them) */
static int wl_arr_floats(const PwlArr *a, const PwlArr *b)
{
    int i;
    if (a->nfloat != b->nfloat) {
        return 1;
    }
    for (i = 0; i < a->nfloat && i < PWL_FLOATS; i++) {
        const PwlFloat *f = &a->f[i];
        const PwlFloat *g = &b->f[i];
        if (f->src.l != g->src.l || f->src.t != g->src.t || f->src.r != g->src.r || f->src.b != g->src.b ||
            f->anchor != g->anchor || f->dx != g->dx || f->dy != g->dy || f->box != g->box ||
            f->menu.l != g->menu.l || f->menu.t != g->menu.t || f->menu.r != g->menu.r || f->menu.b != g->menu.b) {
            return 1;
        }
    }
    return 0;
}

/* MODERN-45 (the lead's city-window forgets): a change of the floats alone (a city window, a dialog or a menu popup
 * opened, moved or closed over an unchanged arrangement and map offset) forgot every pixel ("windowless": 140 to
 * 195 ms of compose at each windowless opening of a city window).  A canvas pixel's screen point (pwl_point) comes
 * from the topmost float whose canvas rectangle holds it, else from the pieces (their rectangles, and the scene's
 * visible parts, which the arrangement does not hold: a change there is the mirror's own change, forgotten through
 * g_lr), else from the nearest piece; so with the pieces unchanged only the pixels inside an old or a new float's
 * canvas rectangle may show another screen point.  Those client pixels are forgotten (all of them, as
 * local_forget_wl's near zone); every other pixel shows the same screen point and keeps the memo's own rules.  Taken
 * here (g_wlf_old: the floats before), applied by memo_begin with the memo's size known (wl_float_forget) */
static PwlArr g_wlf_old;

static void wl_float_rects_forget(int32_t cw, int32_t ch, const struct PresentLayout *L, const PresentFrame *f,
                                  const PwlArr *a)
{
    int i;
    APx *ap0 = g_ap != NULL && g_ap_w == cw && g_ap_h == ch ? g_ap : NULL;
    for (i = 0; i < a->nfloat && i < PWL_FLOATS; i++) {
        PresentRect c;
        PresentRect hz;
        int32_t hy;
        c.l = a->f[i].src.l + a->f[i].dx;
        c.t = a->f[i].src.t + a->f[i].dy;
        c.r = a->f[i].src.r + a->f[i].dx;
        c.b = a->f[i].src.b + a->f[i].dy;
        if (c.r <= c.l || c.b <= c.t) {
            continue;
        }
        tf_rect(&c, TF_SPEC, 0u);
        wl_zone(cw, ch, L, f, &c, &hz);
        for (hy = hz.t; hy < hz.b && hz.l < hz.r; hy++) {
            memset(g_mm + (size_t)hy * (size_t)cw + hz.l, 0, (size_t)(hz.r - hz.l) * sizeof(uint32_t));
            if (ap0 != NULL) {
                memset(ap0 + (size_t)hy * (size_t)cw + hz.l, 0, (size_t)(hz.r - hz.l) * sizeof(APx));
            }
        }
        if (ptrace_on) {
            ptrace_note("wlfr", hz.l, hz.t, hz.r, hz.b);
        }
    }
}

static void wl_float_forget(int32_t cw, int32_t ch, const struct PresentLayout *L, const PresentFrame *f)
{
    wl_float_rects_forget(cw, ch, L, f, &g_wlf_old);
    wl_float_rects_forget(cw, ch, L, f, &g_wl_arr);
}

static int wl_memo_moved(int wl)
{
    int moved = wl != g_wl_was;
    g_wl_was = wl;
    if (wl) {
        const PwlArr *a = pwl_arr();
        int32_t dx = 0;
        int32_t dy = 0;
        int mo = pwl_map_offset(&dx, &dy);
        if (!mo) {
            dx = dy = INT32_MIN;
        }
        if (a == NULL || dx != g_wl_mdx || dy != g_wl_mdy) {
            moved = 1;
            if (ptrace_on) {
                ptrace_note("wlm", a == NULL, 1, a != NULL ? a->nfloat : -1, g_wl_arr.nfloat);
            }
        } else if (memcmp(a, &g_wl_arr, sizeof g_wl_arr) != 0) {
            if (wl_arr_geo(a, &g_wl_arr)) {
                moved = 1;
                if (ptrace_on) {
                    ptrace_note("wlm", 0, 0, a->nfloat, g_wl_arr.nfloat);
                }
            } else if (!moved && wl_arr_floats(a, &g_wl_arr)) {
                if (!g_wlf_pend) {
                    g_wlf_old = g_wl_arr;       /* MODERN-45: the floats the memo's pixels were made under */
                }
                g_wlf_pend = 1;
                if (ptrace_on) {
                    ptrace_note("wlf", a->nfloat, g_wl_arr.nfloat, 0, 0);
                }
            }
            /* (else only bytes pwl_point never reads differ: the padding, the floats past nfloat) */
        }
        if (a != NULL) {
            g_wl_arr = *a;
        } else {
            memset(&g_wl_arr, 0, sizeof g_wl_arr);
        }
        g_wl_mdx = dx;
        g_wl_mdy = dy;
    }
    return moved;
}

static void hole_pass(const CJob *J0, PresentRect *out);   /* DISPLAY-69 (after compose_tail) */

static void compose_body(const PresentFrame *f, uint32_t *view, int32_t cw, int32_t ch,
                         const struct PresentLayout *L, PresentRect *out)
{
    const PmodPack *pk = pmod_pack();
    PresentRect h;
    int wl;
    int mo;
    int32_t hx;
    double fpx;
    double fpy;
    if (!present_modern_active() || pk == NULL || !M.valid || f == NULL || view == NULL || out == NULL ||
        L == NULL || L->sw <= 0 || L->sh <= 0 || L->w <= 0 || L->h <= 0 ||
        present_profile_visible() != PRESENT_PROFILE_WINDOWS) {
        return;
    }
    if (g_nfirst != pk->nassets) {
        host_free(g_first);
        g_nfirst = pk->nassets;
        g_first = g_nfirst != 0 ? (uint64_t *)host_alloc((size_t)g_nfirst * sizeof(uint64_t)) : NULL;
    }
    {
        /* MODERN-15: the probes' tables and what pmod_ui_on_present read (MODERN-27: the faces; the window list's
         * change is taken where it alters, pmod_on_core_present) */
        uint32_t pg = pmod_probe_memo_gen();      /* MODERN-27: not the new tiles */
        uint32_t ug = pmod_ui_face_gen();
        if (pg != g_m_probe || ug != g_m_ui) {
            MDIRTY(pg != g_m_probe ? "probes" : "windows");
            g_m_probe = pg;
            g_m_ui = ug;
            C.dirty = 1;
            g_cvd1 = 1;                         /* MODERN-44 (cvr note) */
        }
    }
    if (C.dirty || C.bins == 0) {
        int lk = g_lpend && !g_mdirty;          /* MODERN-15: a local change: the instances it changed */
        if (lk) {
            local_take();
        }
        cover_build(pk);                        /* 10.13: the drawn rectangles of the mirror */
        if (lk) {
            local_diff();
        }
    }
    wl = pwl_showing();
    g_ap_frame = 0;
    if (!wl && (f->w != M.w || f->h != M.h)) {
        if (!g_aside) {
            g_ncds = 0;
        }
        return;                                 /* not the screen's frame */
    }
    g_ap_frame = 1;
    if (g_ncds > 0 && !g_aside) {               /* (MODERN-48: the view's, not an aside compose's) */
        /* MODERN-13: covers that came or went outside the damage: composed again with the due rectangles */
        int i;
        for (i = 0; i < g_ncds; i++) {
            cdue_add(L, wl, &g_cds[i]);
        }
        g_ncds = 0;
    }
    h = *out;
    if (h.l < L->ox) h.l = L->ox;
    if (h.t < L->oy) h.t = L->oy;
    if (h.r > L->ox + L->sw) h.r = L->ox + L->sw;
    if (h.b > L->oy + L->sh) h.b = L->oy + L->sh;
    if (h.l < 0) h.l = 0;
    if (h.t < 0) h.t = 0;
    if (h.r > cw) h.r = cw;
    if (h.b > ch) h.b = ch;
    if (h.l >= h.r || h.t >= h.b) {
        return;
    }
    fpx = (double)L->w / (double)L->sw;
    fpy = (double)L->h / (double)L->sh;
    if (g_aside) {
        mo = 0;                                         /* MODERN-48: the memo is the view's (its layout) */
    } else if (g_nocache) {
        MDIRTY("windowless");                           /* (pmod_test_caches(0): nothing kept) */
        mo = 0;
    } else {
        if (wl_memo_moved(wl)) {
            MDIRTY("windowless");                       /* MODERN-41: wl_memo_moved */
        }
        mo = memo_begin(f, cw, ch, L);
    }
    if (g_ncol < cw) {
        host_free(g_colx);
        host_free(g_colu);
        host_free(g_colui);
        g_ncol = cw;
        g_colx = (int32_t *)host_alloc((size_t)cw * sizeof(int32_t));
        g_colu = (uint32_t *)host_alloc((size_t)cw * sizeof(uint32_t));
        g_colui = (uint8_t *)host_alloc((size_t)cw);
    }
    for (hx = h.l; hx < h.r; hx++) {
        /* MODERN-15: the frame column of each client column once, not per pixel */
        int64_t nx = (2 * (int64_t)(hx - L->ox) + 1) * L->w * 32768;
        g_colx[hx] = (int32_t)(nx / (65536 * (int64_t)L->sw));
        g_colu[hx] = (uint32_t)((nx / L->sw) & 0xFFFF);
    }
    pl_begin(pk, L, fpx, fpy);
    for (hx = h.l; hx < h.r && g_apl.nu > 0; hx++) {
        g_colui[hx] = (uint8_t)((hx - L->ox) % g_apl.nu);   /* g_colu[hx] is g_apl.u[this] */
    }
    if (g_aside) {
        /* MODERN-48: the animated terrain's entries are the view's client pixels: neither cleared nor noted */
    } else if (g_ap != NULL && (g_ap_w != cw || g_ap_h != ch)) {
        host_free(g_ap);
        host_free(g_apc);
        host_free(g_apv);
        g_ap = NULL;
        g_apc = NULL;
        g_apv = NULL;
        ap_clear();
    }
    if (g_ap == NULL) {
        g_due_step = 0;
    }
    if (g_aside) {
    } else if (g_ap != NULL && !g_due_step && h.l <= L->ox && h.t <= L->oy && h.r >= L->ox + L->sw &&
        h.b >= L->oy + L->sh && (!g_apfast || wl || !mo || g_inv == g_tick)) {
        /* MODERN-06: the whole layout composed: the entries afresh (MODERN-27: with MEMO_APX, unless the memo was
         * forgotten: those it keeps are its pixels') */
        ap_clear();
    } else if (g_ap != NULL && !g_due_step && h.l < h.r && h.t < h.b) {
        /* MODERN-22: the entries of h go below (a pixel not composed again, its frame pixel not the mirror's, keeps
         * its memo word without its entry: a job), the tiles under h */
        PresentRect q;
        int64_t ny0 = (2 * (int64_t)(h.t - L->oy) + 1) * L->h * 32768;
        int64_t ny1 = (2 * (int64_t)(h.b - 1 - L->oy) + 1) * L->h * 32768;
        q.l = g_colx[h.l];
        q.r = g_colx[h.r - 1] + 1;
        q.t = (int32_t)(ny0 / (65536 * (int64_t)L->sh));
        q.b = (int32_t)(ny1 / (65536 * (int64_t)L->sh)) + 1;
        tf_rect(&q, TF_SPEC, 0u);
    }
    {
        CJob J;
        CBand whole;
        int nb = 0;
        int k;
        J.pk = pk;
        J.f = f;
        J.view = view;
        J.cw = cw;
        J.ch = ch;
        J.L = L;
        J.h = h;
        J.wl = wl;
        J.mo = mo;
        J.apf = g_apfast && !wl && mo && g_apv != NULL && !g_nocache;   /* MODERN-27 */
        J.fpx = fpx;
        J.fpy = fpy;
        J.rev = g_par_test;
        J.sc = g_bsc;                           /* MODERN-27 */
        J.src = g_bsrc;
        J.hole = 0;                             /* DISPLAY-69: every pixel (hole_pass: the hole's after it) */
        J.nb = 0;
        g_bsdone = g_bsc != NULL;
        /* MODERN-41 (docs/modern-performance.md 20): the windowless canvas in bands on the pool too (its pixels read
         * the arrangement, pwl_point, which they never change; the memo's writes as the framed screen's,
         * wl_memo_moved); it was composed whole on the game's thread: 2.1 s for 4.8 million pixels at 1:1 on 2560 x 1528, every core
         * present (the user's windowless play of 2026-11-07). Not on the pool alone (g_as): its canvas is shown
         * after this compose */
        if ((g_par_test || host_par_threads() > 1) &&
            (int64_t)(h.r - h.l) * (int64_t)(h.b - h.t) >=
                (g_par_test ? 1 : g_as.want || g_small_par ? PAR_ASYNC_MIN_PX : PAR_MIN_PX)) {
            nb = bands_make(f, L, &h);           /* MODERN-24 */
        }
        if (nb > 1 || (nb == 1 && g_as.want && !g_par_test)) {   /* MODERN-26: one band on the pool too */
            J.nb = nb;
            g_stats.par_composes++;
            g_stats.par_bands += (uint64_t)nb;
            par_begin(pk, fpx, fpy);
            if (g_par_test) {
                for (k = 0; k < nb; k++) {
                    band_run(&J, k);            /* tests: the bands last first, on this thread */
                }
            } else {
                int started = 0;
                if (g_as.want && !wl) {
                    g_as.J = J;                 /* MODERN-26: the pool's threads alone; ended by pmod_join */
                    started = host_par_start(nb, band_run, &g_as.J) == 0;
                }
                if (started) {
                    g_as.on = 1;
                    g_as.nb = nb;
                    g_as.taken = nb;            /* MODERN-27: all of them unless stopped */
                    g_as.t0 = host_now_us();
                    g_as.out = *out;
                    return;
                }
                host_par_run(nb, band_run, &J);
            }
            par_end();
            compose_tail(nb, g_cb, out);
        } else {
            memset(&whole, 0, sizeof whole);
            whole.t = h.t;
            whole.b = h.b;
            compose_rows(&J, &whole);           /* (g_band NULL: anim_note and tanim_note as they were) */
            compose_tail(1, &whole, out);
        }
        hole_pass(&J, out);                     /* DISPLAY-69: the canvas's covered client, after the rest */
    }
}

/* the records of bands b[0 .. nb - 1] joined in band order (g_cb, or the whole compose's), their rectangle into *out */
static void compose_tail(int nb, const CBand *b, PresentRect *out)
{
    PresentRect grow;
    uint64_t n_reused = 0u;                     /* MODERN-15: g_stats' counts of this compose */
    uint64_t n_drawn = 0u;
    uint64_t n_fallback = 0u;
    uint64_t n_unverified = 0u;
    int k;
    memset(&grow, 0, sizeof grow);
    for (k = 0; k < nb; k++) {
        const CBand *B = &b[k];
        size_t i;
        n_reused += B->reused;
        n_drawn += B->drawn;
        n_fallback += B->fallback;
        n_unverified += B->unverified;
        present_rect_union(&grow, &B->grow);
        for (i = 0u; i < B->nlog; i++) {
            anim_note_set(B->log[i].hx, B->log[i].hy, B->log[i].next);   /* in the rows' order */
        }
        if (B->ntfu > 0u && g_tf != NULL) {
            uint8_t *d = g_tf + (size_t)B->tr0 * (size_t)g_tf_w;   /* MODERN-27: its tiles' flags */
            for (i = 0u; i < B->ntfu; i++) {
                d[i] |= B->tf[i];
            }
        }
        if (B->tanim_any) {
            present_rect_union(&g_tanim, &B->tanim);
            if (!g_tanim_any || B->tanim_next < g_tanim_next) {
                g_tanim_next = B->tanim_next;
            }
            g_tanim_any = 1;
        }
    }
    g_stats.reused += n_reused;                 /* MODERN-15: counted in locals, added once */
    g_stats.drawn += n_drawn;
    g_stats.fallback += n_fallback;
    g_stats.unverified += n_unverified;
    present_rect_union(out, &grow);
}

/* ---- DISPLAY-69 (the user's report of 2026-11-26: "There are some bugs, graphical glitches especially on modern
 * graphics"; glitch B: in Modern windowless play at map zoom 0 an open bar menu left a rectangle of classic Windows
 * pixels one column width right of its Modern drop-down, of the drop-down's size) -------------------------------------
 * w16 opens a menu popup at its core place over the map client (its frame and shadow are overlays, cut out of the
 * client's visible region); the canvas shows it at its bar title (WL2: the bar piece's translation), and M's translation
 * puts the region's hole one column width right of it while the World Map and Status column is on the left.  wl.c
 * put_mirror fills the hole (and any covered client: WLM's windows over it) from pmap's M, the map port's bitmap: the
 * classic picture.  The compose mapped no canvas pixel there (pwl_point refuses a covered point; the mirror holds the
 * popup there, and map_world refuses the point), so those classic pixels stayed.  The zoom layer composes this hole at
 * the other levels (DEF-2's clip of the whole client with MODERN-34's port words); this is its level-0 counterpart.
 * After compose_body's compose (the classic picture scaled under every pixel, the rest composed):
 *  a. the covered client's mirror pixels (pwl_hole_frame_rects within pmap's client and the mirror; every one, so that
 *     the covers do not depend on the damage) take pmap's M bytes and words, the mirror's kept aside;
 *  b. the covers are built again over them (their rows, C.dirty 2; map_world takes the patched points: hole_has), the
 *     glyphs' neighbourhood and the mirror's generation follow (gn_dirty, g_mgen: the caches keyed by it);
 *  c. the hole's client pixels within the compose's rectangle are composed (pwl_point_hole), the classic rows not
 *     scaled again (J.sc NULL), every other pixel and its animated entry left as they are; a hole pixel never as the
 *     memo kept it nor kept by it (g_hole_job); its animated entries and dues noted as any compose's (it animates);
 *  d. the mirror is put back, the covers built again (map_world as before), and their bookkeeping restored: the dues of
 *     covers that came or went (g_cds), the old instances (g_ocv), the scans' record and rows (g_cvr), the trace's
 *     cause (g_cvd1): neither build leaves a due or another scan, and nothing after the pass sees the patch (pmsk, the
 *     next core present's mirror_rect, the next compose).
 * Only on the shown canvas (wl; not an aside compose, whose covers are the view's), at level 0 (at the others the layer
 * draws the client), with pmap's words, the compose's bands ended (a canvas's compose never leaves them running, and its
 * entries join first).  pwl_point is unchanged: input and pmsk still refuse a covered point. */
static uint8_t *g_hole_buf;                 /* the patched pixels' mirror bytes, top and below words as they were */
static size_t g_hole_cap;
static Cover *g_hole_ocv;                   /* g_ocv as it was */
static int32_t g_hole_ocv_cap;
static unsigned char g_hole_cvr[sizeof g_cvr];   /* g_cvr as it was */

/* the frame row of client row hy (compose_rows' fy) */
static int32_t hole_frow(const struct PresentLayout *L, int32_t hy)
{
    int64_t ny = (2 * (int64_t)(hy - L->oy) + 1) * L->h * 32768;
    return (int32_t)(ny / (65536 * (int64_t)L->sh));
}

/* the client pixels of compose J0's rectangle whose frame pixel lies in canvas rectangle c: exactly those (each client
 * pixel shows one frame pixel, g_colx never decreasing), so disjoint canvas rectangles give disjoint client ones and no
 * pixel is composed twice (a second compose would take the first one's pixel for the classic one under it) */
static void hole_host(const CJob *J0, const PresentRect *c, PresentRect *h)
{
    int32_t x = J0->h.l;
    int32_t y = J0->h.t;
    while (x < J0->h.r && g_colx[x] < c->l) {
        x++;
    }
    h->l = x;
    while (x < J0->h.r && g_colx[x] < c->r) {
        x++;
    }
    h->r = x;
    while (y < J0->h.b && hole_frow(J0->L, y) < c->t) {
        y++;
    }
    h->t = y;
    while (y < J0->h.b && hole_frow(J0->L, y) < c->b) {
        y++;
    }
    h->b = y;
}

/* the covers built again over the mirror's rectangle sb (its rows found again; the caches keyed by the mirror's
 * generation and the glyphs' neighbourhood made again there) */
static void hole_covers(const PmodPack *pk, const PresentRect *sb)
{
    cvr_rows(sb->t, sb->b);
    C.dirty = 2;
    gn_dirty(sb);
    g_mgen++;
    cover_build(pk);
}

/* the mirror's patched pixels (g_hole_sr) swapped with g_hole_buf's (put: pmap's M given, the mirror's kept; back:
 * the mirror's again) */
static void hole_swap(const PmapMirror *mm, int put)
{
    size_t o = 0u;
    int i;
    for (i = 0; i < g_hole_n; i++) {
        const PresentRect *s = &g_hole_sr[i];
        size_t n = (size_t)(s->r - s->l);
        int32_t y;
        for (y = s->t; y < s->b; y++) {
            size_t si = (size_t)y * (size_t)M.w + (size_t)s->l;
            uint8_t *b = g_hole_buf + o;
            o += 9u * n;
            if (put) {
                size_t pi = (size_t)(y - mm->cy) * (size_t)mm->cw + (size_t)(s->l - mm->cx);
                memcpy(b, M.idx + si, n);
                memcpy(b + n, M.top + si, n * sizeof(uint32_t));
                memcpy(b + 5u * n, M.below + si, n * sizeof(uint32_t));
                memcpy(M.idx + si, mm->m + pi, n);
                memcpy(M.top + si, mm->top + pi, n * sizeof(uint32_t));
                memcpy(M.below + si, mm->below + pi, n * sizeof(uint32_t));
            } else {
                memcpy(M.idx + si, b, n);
                memcpy(M.top + si, b + n, n * sizeof(uint32_t));
                memcpy(M.below + si, b + 5u * n, n * sizeof(uint32_t));
            }
        }
    }
}

/* the review of 2026-11-26 (defect 2): an instance in the hole that came or went since the previous pass leaves its
 * footprint's overflow outside the damage as it was (the pass gives up both builds' dues, g_cds).  The patched
 * build's instances meeting the hole are kept (HP_MAX at most: more, no comparison), and those without their like in
 * the previous pass's (the same hole; an instance's corner within a pixel, cover_take's DDA step) give their footprint
 * within the hole as due rectangles (cdue_add), composed by the next round as any cover's that came or went */
#define HP_MAX 512
typedef struct HoleInst {
    int32_t ai, ox, oy;
    PresentRect fp;
} HoleInst;
static HoleInst g_hpv[HP_MAX];             /* the previous pass's (g_hpv_ok: valid for the hole g_hpv_sr) */
static HoleInst g_hcur[HP_MAX];
static int g_nhpv;
static int g_hpv_ok;
static PresentRect g_hpv_sr[HOLE_FR];
static int g_hpv_n;

/* the patched build's instances meeting the hole into g_hcur: their count, -1 when more than HP_MAX */
static int hole_insts(void)
{
    int n = 0;
    int32_t k;
    int i;
    for (k = 0; k < C.n; k++) {
        const Cover *v = &C.c[k];
        for (i = 0; i < g_hole_n; i++) {
            const PresentRect *h = &g_hole_sr[i];
            if (v->fp.l < h->r && h->l < v->fp.r && v->fp.t < h->b && h->t < v->fp.b) {
                break;
            }
        }
        if (i == g_hole_n) {
            continue;
        }
        if (n == HP_MAX) {
            return -1;
        }
        g_hcur[n].ai = v->ai;
        g_hcur[n].ox = v->ox;
        g_hcur[n].oy = v->oy;
        g_hcur[n].fp = v->fp;
        n++;
    }
    return n;
}

/* the footprints of a[0 .. na) without their like in b[0 .. nb), within the hole, due */
static void hole_due_diff(const struct PresentLayout *L, const HoleInst *a, int na, const HoleInst *b, int nb)
{
    int i;
    int j;
    int k;
    for (i = 0; i < na; i++) {
        for (j = 0; j < nb; j++) {
            if (a[i].ai == b[j].ai && a[i].ox - b[j].ox <= 1 && b[j].ox - a[i].ox <= 1 && a[i].oy - b[j].oy <= 1 &&
                b[j].oy - a[i].oy <= 1) {
                break;
            }
        }
        if (j < nb) {
            continue;
        }
        for (k = 0; k < g_hole_n; k++) {
            PresentRect r = a[i].fp;
            const PresentRect *h = &g_hole_sr[k];
            r.l = r.l > h->l ? r.l : h->l;
            r.t = r.t > h->t ? r.t : h->t;
            r.r = r.r < h->r ? r.r : h->r;
            r.b = r.b < h->b ? r.b : h->b;
            if (!present_rect_empty(&r)) {
                cdue_add(L, 1, &r);
            }
        }
    }
}

static void hole_pass(const CJob *J0, PresentRect *out)
{
    const PmodPack *pk = J0->pk;
    PresentRect fr[HOLE_FR];
    PresentRect hr[HOLE_FR];
    PresentRect cds[CDUE_MAX];
    PresentRect sb;
    PmapMirror mm;
    size_t npx = 0u;
    uint64_t t0;
    uint64_t t1;
    uint64_t t2;
    uint64_t t3;
    uint64_t n0;
    int32_t mdx = 0;
    int32_t mdy = 0;
    int32_t nocv;
    int ncds;
    int cvd1;
    int nfr;
    int nh = 0;
    int ncur;
    int same;
    int i;
    if (g_hole_off || g_hole_on || g_aside || g_as.on || !J0->wl || pmap_level() != 0 || C.dirty != 0 ||
        M.idx == NULL || M.top == NULL || M.below == NULL) {
        return;
    }
    nfr = pwl_hole_frame_rects(fr, HOLE_FR);
    if (nfr <= 0 || !pwl_map_offset(&mdx, &mdy) || !pmap_client_mirror(pwl_scene()->win[PWL_M].hwnd, &mm) ||
        mm.m == NULL || mm.top == NULL || mm.below == NULL) {
        g_hpv_ok = 0;                           /* (the next hole's first pass compares with none) */
        return;                                 /* no hole, or no M with its words: the classic pixels stay */
    }
    t0 = host_now_us();
    /* the covered client within pmap's M and the mirror, and the client pixels of each within the compose's */
    g_hole_n = 0;
    memset(&sb, 0, sizeof sb);
    for (i = 0; i < nfr; i++) {
        PresentRect s = fr[i];
        PresentRect c;
        PresentRect h;
        s.l = s.l > mm.cx ? s.l : mm.cx;
        s.t = s.t > mm.cy ? s.t : mm.cy;
        s.r = s.r < mm.cx + mm.cw ? s.r : mm.cx + mm.cw;
        s.b = s.b < mm.cy + mm.ch ? s.b : mm.cy + mm.ch;
        present_rect_clip(&s, M.w, M.h);
        if (present_rect_empty(&s)) {
            continue;
        }
        g_hole_sr[g_hole_n++] = s;
        present_rect_union(&sb, &s);
        npx += (size_t)(s.r - s.l) * (size_t)(s.b - s.t);
        c.l = s.l + mdx;                        /* its canvas place (pwl_hole_frame_rects' frame rectangles) */
        c.t = s.t + mdy;
        c.r = s.r + mdx;
        c.b = s.b + mdy;
        hole_host(J0, &c, &h);
        if (!present_rect_empty(&h)) {
            hr[nh++] = h;
        }
    }
    if (nh > 0 && g_hole_cap < 9u * npx) {
        host_free(g_hole_buf);
        g_hole_buf = (uint8_t *)host_alloc(9u * npx);
        g_hole_cap = g_hole_buf != NULL ? 9u * npx : 0u;
    }
    if (nh > 0 && g_hole_ocv_cap < g_nocv) {
        host_free(g_hole_ocv);
        g_hole_ocv = (Cover *)host_alloc((size_t)g_nocv * sizeof(Cover));
        g_hole_ocv_cap = g_hole_ocv != NULL ? g_nocv : 0;
    }
    if (nh == 0 || g_hole_buf == NULL || g_hole_ocv_cap < g_nocv) {
        g_hole_n = 0;                           /* the compose's rectangle does not meet the hole */
        return;
    }
    /* a, b: the mirror patched, the covers built over it, their bookkeeping kept */
    ncds = g_ncds;
    memcpy(cds, g_cds, sizeof cds);
    nocv = g_nocv;
    if (nocv > 0) {
        memcpy(g_hole_ocv, g_ocv, (size_t)nocv * sizeof(Cover));
    }
    cvd1 = g_cvd1;
    memcpy(g_hole_cvr, &g_cvr, sizeof g_cvr);
    hole_swap(&mm, 1);
    g_hole_on = 1;
    pmod_ui_window_hole(hole_has, pwl_scene()->win[PWL_M].hwnd);   /* the hole's points are the map window's */
    hole_covers(pk, &sb);
    ncur = hole_insts();
    t1 = host_now_us();
    /* c: the hole's pixels */
    n0 = g_stats.drawn + g_stats.fallback + g_stats.unverified;
    g_hole_job = 1;
    for (i = 0; i < nh; i++) {
        CJob J = *J0;
        CBand whole;
        int nb = 0;
        int k;
        J.h = hr[i];
        J.sc = NULL;                            /* the classic rows are the view's already */
        J.src = NULL;
        J.hole = 1;
        J.apf = 0;
        J.nb = 0;
        if ((g_par_test || host_par_threads() > 1) &&
            (int64_t)(J.h.r - J.h.l) * (int64_t)(J.h.b - J.h.t) >=
                (g_par_test ? 1 : g_small_par ? PAR_ASYNC_MIN_PX : PAR_MIN_PX)) {
            nb = bands_make(J.f, J.L, &J.h);
        }
        if (nb > 1) {
            J.nb = nb;
            g_stats.par_composes++;
            g_stats.par_bands += (uint64_t)nb;
            par_begin(pk, J.fpx, J.fpy);
            if (g_par_test) {
                for (k = 0; k < nb; k++) {
                    band_run(&J, k);            /* tests: the bands last first, on this thread */
                }
            } else {
                host_par_run(nb, band_run, &J);
            }
            par_end();
            compose_tail(nb, g_cb, out);
        } else {
            memset(&whole, 0, sizeof whole);
            whole.t = J.h.t;
            whole.b = J.h.b;
            compose_rows(&J, &whole);
            compose_tail(1, &whole, out);
        }
    }
    g_hole_job = 0;
    n0 = g_stats.drawn + g_stats.fallback + g_stats.unverified - n0;
    t2 = host_now_us();
    /* d: the mirror and the covers back, their bookkeeping as it was */
    hole_swap(&mm, 0);
    g_hole_on = 0;
    pmod_ui_window_hole(NULL, 0u);
    hole_covers(pk, &sb);
    memcpy(g_cds, cds, sizeof cds);
    g_ncds = ncds;
    if (nocv > 0) {
        memcpy(g_ocv, g_hole_ocv, (size_t)nocv * sizeof(Cover));
    }
    g_nocv = nocv;
    g_cvd1 = cvd1;
    memcpy(&g_cvr, g_hole_cvr, sizeof g_cvr);
    /* the instances that came or went in the same hole: their footprints due (defect 2 above) */
    same = g_hpv_ok && ncur >= 0 && g_hpv_n == g_hole_n &&
           memcmp(g_hpv_sr, g_hole_sr, (size_t)g_hole_n * sizeof g_hole_sr[0]) == 0;
    if (same) {
        hole_due_diff(J0->L, g_hcur, ncur, g_hpv, g_nhpv);
        hole_due_diff(J0->L, g_hpv, g_nhpv, g_hcur, ncur);
    }
    g_hpv_ok = ncur >= 0;
    if (g_hpv_ok) {
        memcpy(g_hpv, g_hcur, (size_t)ncur * sizeof g_hcur[0]);
        g_nhpv = ncur;
        memcpy(g_hpv_sr, g_hole_sr, (size_t)g_hole_n * sizeof g_hole_sr[0]);
        g_hpv_n = g_hole_n;
    }
    g_hole_n = 0;
    t3 = host_now_us();
    g_hole_st.passes++;
    g_hole_st.patched += (uint64_t)npx;
    g_hole_st.composed += n0;
    g_hole_st.us_build += t1 - t0;
    g_hole_st.us_compose += t2 - t1;
    g_hole_st.us_restore += t3 - t2;
    if (t3 - t0 > g_hole_st.us_max) {
        g_hole_st.us_max = t3 - t0;
    }
    if (ptrace_on) {
        ptrace_note("d69-hole", (int32_t)npx, (int32_t)n0, (int32_t)(t3 - t0), nh);   /* the present trace */
    }
}

const PmodHoleStats *pmod_hole_stats(void)
{
    return &g_hole_st;
}

void pmod_hole_stats_reset(void)
{
    memset(&g_hole_st, 0, sizeof g_hole_st);
}

void pmod_test_hole(int off)
{
    g_hole_off = off != 0;
}
/* ---- end of DISPLAY-69 ---- */

/* ---- MODERN-26 (pmod.h): the compose whose bands run on the pool ---------------------------------------------- */
void pmod_join(void)
{
    uint64_t psp0;
    int nb;
    if (!g_as.on) {
        return;
    }
    psp0 = pspeed_on ? host_now_us() : 0u;
    host_par_wait();
    g_as.on = 0;
    nb = g_as.taken < g_as.nb ? g_as.taken : g_as.nb;   /* MODERN-27: those that ran (pmod_compose_stop) */
    {
        /* MODERN-27 (item 5): the bands' cost of a client pixel on one thread: up at once, down slowly */
        uint64_t us = 0u;
        int64_t px = 0;
        int k;
        for (k = 0; k < nb; k++) {
            us += g_cb[k].t1 - g_cb[k].t0;
            px += (int64_t)(g_cb[k].b - g_cb[k].t) * (int64_t)(g_as.J.h.r - g_as.J.h.l);
        }
        if (px > 0) {
            double c = (double)us * 1000.0 / (double)px;
            g_band_ns = g_band_ns <= 0.0 || c > g_band_ns ? c : 0.75 * g_band_ns + 0.25 * c;
        }
    }
    par_end();
    g_as.rest = -1;
    if (nb < g_as.nb) {
        /* MODERN-27: stopped: the client rows composed, those of the bands that ran; the frame row the first
         * band left out begins (bands of whole frame rows: its client rows map to it and below, the composed
         * ones above it; a sharp filter's row above it composed again the same) */
        const struct PresentLayout *L = g_as.J.L;
        int32_t hy = g_cb[nb].t;
        int64_t ny = (2 * (int64_t)(hy - L->oy) + 1) * L->h * 32768;
        int32_t fy = (int32_t)(ny / (65536 * (int64_t)L->sh));
        g_as.rest = fy < 0 ? 0 : fy;
        g_as.out.b = g_as.out.b > hy ? hy : g_as.out.b;
        g_as.out.t = g_as.out.t > g_as.out.b ? g_as.out.b : g_as.out.t;
    }
    compose_tail(nb, g_cb, &g_as.out);
    g_as.ended = 1;
    pspeed_add(PSP_COMPOSE, psp0);              /* (the wait too: the core's thread waited for the pool) */
}

int pmod_compose_start(const PresentFrame *f, uint32_t *view, int32_t cw, int32_t ch, const struct PresentLayout *L,
                       PresentRect *out)
{
    uint64_t psp0 = pspeed_on ? host_now_us() : 0u;
    pmod_join();
    g_as.ended = 0;
    if (pspeed_on && out != NULL && out->r > out->l && out->b > out->t) {
        pspeed_px((uint64_t)(out->r - out->l) * (uint64_t)(out->b - out->t));
    }
    g_as.want = 1;
    g_as.rest = -1;
    compose_body(f, view, cw, ch, L, out);
    g_as.want = 0;
    pspeed_add(PSP_COMPOSE, psp0);
    return g_as.on;
}

/* MODERN-27 (pmod.h) */
int pmod_compose_start_scaled(const PresentFrame *f, uint32_t *view, int32_t cw, int32_t ch,
                              const PresentScaler *sc, const PresentRect *fr, PresentRect *out)
{
    int on;
    present_host_rect(&sc->L, fr, out);         /* present_scale's rectangle of fr */
    g_bsc = sc;
    g_bsrc = f->px;
    g_bsdone = 0;
    on = pmod_compose_start(f, view, cw, ch, &sc->L, out);
    if (!g_bsdone && !present_rect_empty(out)) {
        present_scale_rows(sc, f->px, view, out->l, out->r, out->t, out->b, NULL);   /* nothing composed */
    }
    g_bsc = NULL;
    g_bsrc = NULL;
    return on;
}

/* MODERN-27 (pmod.h): the verify mode's compose: without the memo and caches, ended before it returns, the memo's
 * state kept (only a diagnosis: the due set and the terrain step's entries may be noted again) */
static void *plain_dup(const void *p, size_t n)
{
    void *q = p != NULL && n != 0u ? host_alloc(n) : NULL;
    if (q != NULL) {
        memcpy(q, p, n);
    }
    return q;
}

static void plain_back(void *p, void *q, size_t n)
{
    if (p != NULL && q != NULL) {
        memcpy(p, q, n);
    }
    host_free(q);
}

void pmod_compose_plain(const PresentFrame *f, uint32_t *view, int32_t cw, int32_t ch, const struct PresentLayout *L,
                        PresentRect *out)
{
    /* every state the compose writes besides the view, kept (the next passes compose as without the verify) */
    int nc = g_nocache;
    int md = g_mdirty;
    const char *mw = g_mwhy;
    int ds = g_due_step;
    APx *ap;
    uint32_t *apc;
    uint32_t *apv;
    int32_t apw = g_ap_w;
    int32_t aph = g_ap_h;
    size_t npx = (size_t)g_ap_w * (size_t)g_ap_h;
    void *ae;
    int nae = g_nae;
    PresentRect tanim = g_tanim;
    uint64_t tanim_next = g_tanim_next;
    int tanim_any = g_tanim_any;
    PresentRect anim = g_anim;
    uint64_t anim_next = g_anim_next;
    int anim_any = g_anim_any;
    uint64_t map_next = g_map_anim_next;
    int ap_frame = g_ap_frame;
    void *tf;
    size_t ntf = (size_t)g_tf_w * (size_t)g_tf_h;
    void *first;
    int32_t nfirst = g_nfirst;
    pmod_join();
    ap = (APx *)plain_dup(g_ap, npx * sizeof(APx));
    apc = (uint32_t *)plain_dup(g_apc, npx * sizeof(uint32_t));
    apv = (uint32_t *)plain_dup(g_apv, npx * sizeof(uint32_t));
    ae = plain_dup(g_ae, (size_t)AE_N * sizeof(AEnt));
    tf = plain_dup(g_tf, ntf);
    first = plain_dup(g_first, (size_t)g_nfirst * sizeof(uint64_t));
    g_as.want = 0;
    g_nocache = 1;
    g_due_step = 0;
    g_dt_off = 1;                               /* MODERN-28: the due set's tiles untouched */
    compose_body(f, view, cw, ch, L, out);
    g_dt_off = 0;
    g_nocache = nc;
    g_mdirty = md;
    g_mwhy = mw;
    g_due_step = ds;
    if (g_ap_w == apw && g_ap_h == aph) {
        plain_back(g_ap, ap, npx * sizeof(APx));
        plain_back(g_apc, apc, npx * sizeof(uint32_t));
        plain_back(g_apv, apv, npx * sizeof(uint32_t));
    } else {
        host_free(ap);
        host_free(apc);
        host_free(apv);
    }
    plain_back(g_ae, ae, (size_t)AE_N * sizeof(AEnt));
    g_nae = nae;
    plain_back(g_tf, tf, ntf);
    if (g_nfirst == nfirst) {
        plain_back(g_first, first, (size_t)nfirst * sizeof(uint64_t));
    } else {
        host_free(first);
    }
    g_tanim = tanim;
    g_tanim_next = tanim_next;
    g_tanim_any = tanim_any;
    g_anim = anim;
    g_anim_next = anim_next;
    g_anim_any = anim_any;
    g_map_anim_next = map_next;
    g_ap_frame = ap_frame;
}

/* ---- MODERN-48 (pmod.h pmod_compose_aside; docs/ext-POPUP-record.md): a compose at another layout ----
 * The popup layer's magnified rectangle composed at n times the view's scale (present.c pop_sharp).  The view's state
 * stays as it is: no memo (its words are the view's client pixels at the view's layout), no animated terrain's entries
 * and no due set (the view's client pixels; the popups' animation shows when the view's own steps show their 1:1
 * pixels, whose damage the layer composes again), the covers due left to the view.  Its own sampled-art cache and
 * sample planes (keyed by the footprint and the fractions: the view's would be forgotten at every alternation), swapped
 * in for the compose.  Everything else (the composites, the samples, the glyphs' rasters, the covers) is shared: those
 * give the same value whichever compose made it. */
static ACache *g_ac_x;
static uint16_t g_ac_gen_x = 1u;
static uint32_t g_ac_pg_x;
static double g_ac_fpx_x, g_ac_fpy_x;
static AplSet g_apl_x;

static void aside_swap(void)
{
    ACache *ac = g_ac;
    uint16_t gen = g_ac_gen;
    uint32_t pg = g_ac_pg;
    double fx = g_ac_fpx;
    double fy = g_ac_fpy;
    AplSet pl = g_apl;
    g_ac = g_ac_x;
    g_ac_gen = g_ac_gen_x;
    g_ac_pg = g_ac_pg_x;
    g_ac_fpx = g_ac_fpx_x;
    g_ac_fpy = g_ac_fpy_x;
    g_apl = g_apl_x;
    g_ac_x = ac;
    g_ac_gen_x = gen;
    g_ac_pg_x = pg;
    g_ac_fpx_x = fx;
    g_ac_fpy_x = fy;
    g_apl_x = pl;
}

static void aside_free(void)
{
    aside_swap();
    host_free(g_ac);
    g_ac = NULL;
    ac_forget();
    pl_forget();
    aside_swap();
}

static void aside_run(const PresentFrame *f, uint32_t *view, int32_t cw, int32_t ch, const struct PresentLayout *L,
                      PresentRect *out, int plain)
{
    uint64_t psp0 = pspeed_on ? host_now_us() : 0u;
    int nc = g_nocache;
    int ds = g_due_step;
    int want = g_as.want;
    int sp = g_small_par;
    int apf = g_ap_frame;
    pmod_join();
    aside_swap();
    g_aside = 1;
    g_due_step = 0;
    g_as.want = 0;
    g_small_par = 1;                            /* (its smaller rectangles on the pool's threads too) */
    g_nocache = plain || nc;                    /* (the verify mode's: no cache at all) */
    compose_body(f, view, cw, ch, L, out);
    g_nocache = nc;
    g_as.want = want;
    g_small_par = sp;
    g_due_step = ds;
    g_aside = 0;
    g_ap_frame = apf;
    aside_swap();
    pspeed_add(PSP_COMPOSE, psp0);
}

void pmod_compose_aside(const PresentFrame *f, uint32_t *view, int32_t cw, int32_t ch, const struct PresentLayout *L,
                        PresentRect *out)
{
    aside_run(f, view, cw, ch, L, out, 0);
}

void pmod_compose_aside_plain(const PresentFrame *f, uint32_t *view, int32_t cw, int32_t ch,
                              const struct PresentLayout *L, PresentRect *out)
{
    aside_run(f, view, cw, ch, L, out, 1);
}

int pmod_compose_busy(void)
{
    return g_as.on && host_par_busy();
}

void pmod_compose_stop(int32_t *rest_fy)
{
    if (rest_fy != NULL) {
        *rest_fy = -1;
    }
    if (g_as.on) {
        int n;
        uint64_t t;
        while ((t = host_now_us()) - g_as.t0 < g_stop_min && host_par_busy()) {
            while (host_now_us() - t < 100u) {
                /* MODERN-27: the compose's least run (STOP_MIN_US) */
            }
        }
        n = host_par_stop();
        if (n >= 0 && n < g_as.nb) {
            g_as.taken = n;
        }
        pmod_join();
    }
    if (g_as.ended && rest_fy != NULL) {
        *rest_fy = g_as.rest;
    }
}

int pmod_compose_take(PresentRect *out)
{
    pmod_join();
    if (!g_as.ended) {
        return 0;
    }
    g_as.ended = 0;
    *out = g_as.out;
    return 1;
}

int32_t pmod_compose_cut(const struct PresentLayout *L, int32_t fw, int32_t rows, uint32_t span_us)
{
    int th = host_par_threads() - 1;            /* the pool's threads alone (host_par_start) */
    double tile;
    int64_t bt;
    int64_t rounds;
    int64_t r;
    if (g_band_ns <= 0.0 || L == NULL || fw <= 0 || rows <= 0 || th < 1 || L->w <= 0 || L->h <= 0 || L->sw <= 0 ||
        L->sh <= 0) {
        return rows;
    }
    tile = (double)fw * L->sw / L->w * ((double)L->sh / L->h);   /* a frame row's client pixels */
    if (tile < 1.0) {
        return rows;
    }
    bt = (int64_t)((PAR_FINE_PX + tile - 1.0) / tile);   /* bands_make on the pool: whole frame rows, PAR_FINE_PX */
    bt = bt < 1 ? 1 : bt;
    rounds = (int64_t)((double)span_us * 1000.0 / ((double)bt * tile * g_band_ns));
    rounds = rounds < 1 ? 1 : rounds;
    r = rounds * th * bt;
    return r < rows ? (int32_t)r : rows;
}

/* ---- MODERN-18: the pass's jobs (pmod.h pmod_pal_jobs) -------------------------------------------------------------
 * A palette step (the map's colour cycling, a fade) is a whole-screen core present whose mirror is unchanged, and every
 * client pixel was composed again: the memo's kept pixels quickly, the animated terrain's in full (85 to 570 ms at
 * 1920 x 1440); on the map the core presents the whole screen several times a second.  The pixels that can show
 * another picture are found by the memo's own rules (pmod_compose) applied ahead: a pixel kept with the palette
 * entries it read (an entry changed; any change for entries it did not name), one over its classic colour or showing
 * it (fallback, unverified, not composed: a changed entry within one screen pixel of it, the scaler's taps), one
 * forgotten since (g_inv, or a local forget already applied), one not kept (outcome 0: it read the time) unless it is
 * animated terrain alone (an APx entry: no classic colour in it; re-sampled at its steps by pmod_anim_terrain) or
 * composed again at its step and free of the palette (MEMO_SCHED: water under a coast's edge, a city's smoke), and
 * anim_clean; and the local mirror changes pending (a unit's blink, a moved unit: g_lr) with LOCAL_RAD around, what
 * the memo forgets for them (applied ones are forgotten pixels: MODERN-27).  A change that is not local forgets the
 * whole memo: pending, the usual pass; applied, every pixel is older than g_inv.  Their screen tiles (PT_W x PT_H)
 * are the jobs, a rectangle per run of tiles in a row of tiles.  MODERN-22: only the tiles that may hold such a pixel
 * are looked at (g_tf); the whole client was looked at for each pass, about a sixth of Modern's idle time on a map. */
static uint8_t *g_pt;               /* per screen tile: a job's */
static uint8_t *g_ptf;              /* MODERN-22: per screen tile: in a local change's radius (its far pixels jobs) */
static int32_t *g_tcl, *g_tcr;      /* MODERN-22: per tile column its client columns, per tile row its client rows */
static int32_t *g_trl, *g_trr;
static size_t g_pt_n;
/* MODERN-40 (pmod_pal_jobs_tall): after a scroll shift the jobs were a run per tile row (the strip the scroll brings in,
 * the forgets along its edges and the client's: 512 runs at 1:1 with the whole client, the rest of the frame whole
 * rows), joined across the moved part the memo kept (1.5 million pixels visited, a fifth of a composed pixel's cost
 * each); tall, a run that continues a job of the row above extends it down.  The jobs hold the same tiles and at most
 * a quarter more (a pixel no tile named is composed again as the memo keeps it) */
#define PJ_TALL_MAX 512
static int g_pj_tall;
static int32_t g_pj_po[PJ_TALL_MAX];    /* the jobs the tile row above extended or began, in its runs' order */
static int32_t g_pj_co[PJ_TALL_MAX];    /* this row's */
static int64_t g_pj_own[PJ_TALL_MAX];   /* per job: its runs' pixels */

void pmod_pal_jobs_tall(int on)
{
    g_pj_tall = on != 0;
}

void pmod_pass_whole(void)
{
    if (g_ap != NULL) {
        ap_clear();
    }
}

static int pal_jobs_body(const PresentFrame *f, int32_t cw, int32_t ch, const struct PresentLayout *L,
                         int anim_clean, PresentRect *jobs, int max);

/* MODERN-27: a far pixel (reach mf, screen pixel fx, fy) the pending changes' forget takes (local_forget1: within its
 * reach of one of them, and within that one's radius and a pixel or two more) */
static int far_pending(const LrList *lr, int32_t fx, int32_t fy, uint32_t mf)
{
    int i;
    for (i = 0; i < lr->n; i++) {
        const PresentRect *r = &lr->e[i].r;
        int32_t dx = fx < r->l ? r->l - fx : fx >= r->r ? fx - (r->r - 1) : 0;
        int32_t dy = fy < r->t ? r->t - fy : fy >= r->b ? fy - (r->b - 1) : 0;
        int32_t d = dx > dy ? dx : dy;
        if (d <= (int32_t)mf + 1 && d <= lr->e[i].rad + 2) {
            return 1;
        }
    }
    return 0;
}

/* MODERN-28: screen tile (tx, ty)'s pixels with a changed entry (g_pchg) within one pixel of them, the screen's
 * pixels around clipped at its edges, into b (b[row][column] in the tile); 1 when one is.  This map was built over the
 * whole screen at each pass (g_pc and per tile g_ptc: about 14 ms at 2543 x 1492 on the core's thread, while the scan
 * reads a few tiles); now only for the tiles the scan reads (pal_scan) */
static int pc_block(int32_t tx, int32_t ty, uint8_t b[PT_H][PT_W])
{
    uint8_t hr[PT_H + 2][PT_W];             /* the rows' changed entries grown by one pixel left and right */
    int32_t x0 = tx * PT_W;
    int32_t y0 = ty * PT_H;
    int32_t x1 = x0 + PT_W < M.w ? x0 + PT_W : M.w;
    int32_t y1 = y0 + PT_H < M.h ? y0 + PT_H : M.h;
    int32_t ya = y0 > 0 ? y0 - 1 : 0;
    int32_t yb = y1 < M.h ? y1 + 1 : M.h;
    int32_t x, y;
    uint8_t nz = 0u;
    for (y = ya; y < yb; y++) {
        const uint8_t *s = M.idx + (size_t)y * (size_t)M.w;
        uint8_t *h = hr[y - y0 + 1];
        for (x = x0; x < x1; x++) {
            h[x - x0] = (uint8_t)(g_pchg[s[x]] | (x > 0 ? g_pchg[s[x - 1]] : 0u) |
                                  (x + 1 < M.w ? g_pchg[s[x + 1]] : 0u));
        }
    }
    for (y = y0; y < y1; y++) {
        const uint8_t *up = y > 0 ? hr[y - y0] : NULL;
        const uint8_t *h = hr[y - y0 + 1];
        const uint8_t *dn = y + 1 < M.h ? hr[y - y0 + 2] : NULL;
        uint8_t *d = b[y - y0];
        for (x = 0; x < x1 - x0; x++) {
            d[x] = (uint8_t)((h[x] | (up != NULL ? up[x] : 0u) | (dn != NULL ? dn[x] : 0u)) != 0u);
            nz |= d[x];
        }
    }
    return nz != 0u;
}

/* MODERN-27: pal_jobs_body's tile scan over tile rows y0 .. y1 - 1 (a band of them: their g_pt and g_tf entries only;
 * the rest read); the tiles looked at into *ntiles */
#define PAL_SCAN_BANDS 64
typedef struct PalScan {
    const struct PresentLayout *L;
    const LrList *lr;
    int32_t cw, ch, tw, th, nb;
    int anim_clean;
    int any;                                /* MODERN-28: an entry changed (pc_block) */
    uint32_t gchg;
    uint64_t tiles[PAL_SCAN_BANDS];
} PalScan;

static void pal_scan(const PalScan *s, int32_t y0, int32_t y1, uint64_t *ntiles)
{
    const struct PresentLayout *L = s->L;
    const LrList *lr = s->lr;
    int32_t cw = s->cw;
    int32_t ch = s->ch;
    int32_t tw = s->tw;
    int anim_clean = s->anim_clean;
    uint32_t gchg = s->gchg;
    uint64_t tiles = 0u;
    int32_t x, y, hx, hy;
    uint8_t blk[PT_H][PT_W];                /* MODERN-28: the tile's changed-entry neighbours (pc_block) */
    if (!s->any) {
        memset(blk, 0, sizeof blk);         /* none: never written */
    }
    for (y = y0; y < y1; y++) {
        uint8_t *trow = g_pt + (size_t)y * (size_t)tw;
        const uint8_t *frow = g_ptf + (size_t)y * (size_t)tw;
        uint8_t *tfr = g_tf + (size_t)y * (size_t)tw;
        if (g_trr[y] <= g_trl[y]) {
            continue;
        }
        for (x = 0; x < tw; x++) {
            uint8_t seen = 0u;
            int dirty = 0;
            int need;
            /* MODERN-22: a tile that holds none of the pixels below is not looked at (g_tf) */
            if (trow[x] || g_tcr[x] <= g_tcl[x]) {
                continue;
            }
            need = (tfr[x] & (TF_SPEC | TF_STALE)) != 0u || (frow[x] && (tfr[x] & TF_FAR) != 0u) ||
                   (!anim_clean && (tfr[x] & TF_ANIM) != 0u);
            if (!need && (!s->any || (tfr[x] & TF_PC) == 0u)) {
                continue;
            }
            /* MODERN-28: or a changed entry within one pixel of one of its pixels, with TF_PC (the block made now,
             * only for a tile the scan reads) */
            if (s->any && !pc_block(x, y, blk) && !need) {
                continue;
            }
            tiles++;
            for (hy = g_trl[y]; hy < g_trr[y] && !dirty; hy++) {
                int64_t ny = (2 * (int64_t)(hy - L->oy) + 1) * L->h * 32768;
                int32_t fy = (int32_t)(ny / (65536 * (int64_t)L->sh));
                const uint32_t *mm = g_mm + (size_t)hy * (size_t)cw;
                const uint32_t *mg = g_mg + (size_t)hy * (size_t)cw;
                const APx *ap = g_ap != NULL && g_ap_w == cw && g_ap_h == ch ? g_ap + (size_t)hy * (size_t)cw : NULL;
                const uint8_t *mf = g_mf + (size_t)hy * (size_t)cw;
                const uint8_t *pc = blk[fy - y * PT_H];     /* MODERN-28: the tile's (pc_block), its column fx - x0 */
                int32_t x0 = x * PT_W;
                for (hx = g_tcl[x]; hx < g_tcr[x]; hx++) {
                    int32_t fx = g_colx[hx];
                    uint32_t mt = mm[hx];
                    uint32_t oc = mt & 3u;
                    if (oc == 0u) {
                        /* MODERN-18: one its step composes again or samples again is not a job either, unless a
                         * palette group it read changed */
                        dirty = !(anim_clean && ((ap != NULL && ap[hx].e != 0u) || (mt & MEMO_SCHED) != 0u)) ||
                                ((mt & MEMO_APAL) != 0u &&
                                 ((mg[hx] & gchg) != 0u || !pany_ok(mg[hx], mt >> MEMO_TICK_SHIFT)));
                    } else if ((mt >> MEMO_TICK_SHIFT) < g_inv) {
                        dirty = 1;
                    } else if (oc != 3u) {
                        dirty = pc[fx - x0];    /* the classic pixel shows */
                    } else if ((mt & MEMO_PAL) != 0u && (mt & MEMO_PANY) != 0u) {
                        /* MODERN-18: a group it read changed now or since it was made */
                        dirty = (mg[hx] & gchg) != 0u || !pany_ok(mg[hx], mt >> MEMO_TICK_SHIFT);
                    } else if ((mt & MEMO_PAL) != 0u &&
                               (g_pchg[(mt >> 5) & 255u] || (mt >> MEMO_TICK_SHIFT) < g_pix[(mt >> 5) & 255u])) {
                        dirty = 1;
                    } else {
                        dirty = (mt & MEMO_UD) != 0u && pc[fx - x0];
                    }
                    if (dirty || (frow[x] && mf[hx] && far_pending(lr, fx, fy, mf[hx]))) {
                        dirty = 1;              /* MODERN-22: or a far pixel in a local change's radius */
                        break;
                    }
                    seen |= (uint8_t)((oc == 0u ? ((mt & MEMO_APAL) == 0u &&
                                                   ((ap != NULL && ap[hx].e != 0u) || (mt & MEMO_SCHED) != 0u)
                                                   ? TF_ANIM : TF_SPEC)
                                       : (mt & MEMO_PAL) != 0u ? TF_SPEC
                                       : oc != 3u || (mt & MEMO_UD) != 0u ? TF_PC : 0u) |
                                      (mf[hx] ? TF_FAR : 0u));
                }
            }
            if (dirty) {
                trow[x] = 1u;
            } else {
                tfr[x] = seen;                  /* MODERN-22: every pixel of it looked at (none older than g_inv) */
            }
        }
    }
    *ntiles = tiles;
}

/* host_par_run's call: band i of the tile rows */
static void pal_scan_band(void *arg, int i)
{
    PalScan *s = (PalScan *)arg;
    pal_scan(s, (int32_t)((int64_t)s->th * i / s->nb), (int32_t)((int64_t)s->th * (i + 1) / s->nb), &s->tiles[i]);
}

int pmod_pal_jobs(const PresentFrame *f, int32_t cw, int32_t ch, const struct PresentLayout *L, int anim_clean,
                  PresentRect *jobs, int max)
{
    uint64_t psp0 = pspeed_on ? host_now_us() : 0u;   /* MODERN-23: the speed log */
    int n = pal_jobs_body(f, cw, ch, L, anim_clean, jobs, max);
    pspeed_add(PSP_JOBS, psp0);
    return n;
}

static int pal_jobs_body(const PresentFrame *f, int32_t cw, int32_t ch, const struct PresentLayout *L,
                         int anim_clean, PresentRect *jobs, int max)
{
    const PmodPack *pk = pmod_pack();
    int32_t key[8];
    int32_t tw, th, x, y, hx, hy, l, t, r, b;
    uint64_t pj_t[3];
    int any = 0;
    uint32_t gchg = 0u;                     /* MODERN-18: the groups of 8 entries changed */
    int i;
    int n = 0;
    int tall;                               /* MODERN-40: pmod_pal_jobs_tall */
    int32_t npo = 0;                        /* MODERN-40: the jobs open below the tile row above */
    /* the local changes pending (applied at the first job's compose); those applied before, by the forgotten pixels
     * themselves (MODERN-27: local_forget1 clears their APx entries; g_lracc, the changes applied since the last pass,
     * gave the next pass a pass's own forgets again: a menu's popup composed twice) */
    LrList lr;
    lr.n = 0;
    if (!present_modern_active() || pk == NULL || !M.valid || f == NULL || L == NULL || max < 1 || g_nocache ||
        g_mo == NULL || g_mw != cw || g_mh != ch || g_mdirty || pwl_showing() ||
        f->w != M.w || f->h != M.h || L->sw <= 0 || L->sh <= 0 || L->w <= 0 || L->h <= 0 ||
        L->w > L->sw || L->h > L->sh ||       /* reduced: the scaler's taps reach further than one pixel */
        pmod_probe_memo_gen() != g_m_probe || pmod_ui_face_gen() != g_m_ui ||
        present_profile_visible() != PRESENT_PROFILE_WINDOWS) {
        return -1;
    }
    key[0] = L->ox;
    key[1] = L->oy;
    key[2] = L->sw;
    key[3] = L->sh;
    key[4] = L->w;
    key[5] = L->h;
    key[6] = f->w;
    key[7] = f->h;
    if (memcmp(key, g_mkey, sizeof key) != 0) {
        return -1;
    }
    pj_t[0] = ptrace_on ? host_now_us() : 0u;   /* MODERN-28: the present trace's stage times (pj-t) */
    if (C.dirty || C.bins == 0) {
        /* the instances (as pmod_compose would first): a local change's into g_lr */
        int lk = g_lpend;
        if (lk) {
            local_take();
        }
        cover_build(pk);
        if (lk) {
            local_diff();
        }
        /* covers came or went without a local change, or a change not local: the usual pass.  MODERN-22: with a local
         * change, its rectangles hold their footprints (local_diff: every instance it made, took or altered) and the
         * first job's compose adds them to the due rectangles as the usual pass's would (a blinking unit is a cover:
         * each blink composed the whole damage, mostly as the memo kept it, about 5% of a new game's idle time) */
        if (g_mdirty || (g_ncds > 0 && !lk)) {
            return -1;
        }
    }
    if (g_lpend) {
        lr_merge(&lr, &g_lr);               /* forgotten at the first job's compose (memo_begin) */
    }
    for (i = 0; i < 256; i++) {
        any |= g_pchg[i];
        if (g_pchg[i]) {
            gchg |= 1u << ((uint32_t)i >> 3);   /* MODERN-18 */
        }
    }
    tw = (M.w + PT_W - 1) / PT_W;
    th = (M.h + PT_H - 1) / PT_H;
    if (g_tf == NULL || g_tf_w != tw || g_tf_h != th) {
        return -1;                              /* (not reached: the memo's tiles are the screen's) */
    }
    if (g_pt_n < (size_t)tw * (size_t)th) {
        host_free(g_pt);
        host_free(g_ptf);
        host_free(g_tcl);
        host_free(g_tcr);
        host_free(g_trl);
        host_free(g_trr);
        g_pt_n = (size_t)tw * (size_t)th;
        g_pt = (uint8_t *)host_alloc(g_pt_n);
        g_ptf = (uint8_t *)host_alloc(g_pt_n);
        g_tcl = (int32_t *)host_alloc(g_pt_n * sizeof(int32_t));
        g_tcr = (int32_t *)host_alloc(g_pt_n * sizeof(int32_t));
        g_trl = (int32_t *)host_alloc(g_pt_n * sizeof(int32_t));
        g_trr = (int32_t *)host_alloc(g_pt_n * sizeof(int32_t));
    }
    memset(g_pt, 0, (size_t)tw * (size_t)th);
    memset(g_ptf, 0, (size_t)tw * (size_t)th);
    for (i = 0; i < lr.n; i++) {
        /* the local changes: their pixels and NEAR_RAD around (what the memo forgets), and a pixel more; their far
         * pixels (g_mf) their radius around (MODERN-22) */
        int pass;
        for (pass = 0; pass < 2; pass++) {
            int32_t rad = pass == 0 && lr.e[i].rad > NEAR_RAD ? NEAR_RAD : lr.e[i].rad;
            uint8_t *mark = pass == 0 ? g_pt : g_ptf;
            PresentRect q = lr.e[i].r;
            q.l -= rad + 2;
            q.t -= rad + 2;
            q.r += rad + 2;
            q.b += rad + 2;
            present_rect_clip(&q, M.w, M.h);
            for (y = q.t / PT_H; y * PT_H < q.b; y++) {
                for (x = q.l / PT_W; x * PT_W < q.r; x++) {
                    mark[(size_t)y * (size_t)tw + (size_t)x] = 1u;
                }
            }
        }
    }
    pj_t[1] = ptrace_on ? host_now_us() : 0u;
    /* the changed entries' pixels grown by one pixel each way: per tile the scan reads (MODERN-28: pc_block) */
    pj_t[2] = ptrace_on ? host_now_us() : 0u;
    l = L->ox > 0 ? L->ox : 0;
    t = L->oy > 0 ? L->oy : 0;
    r = L->ox + L->sw < cw ? L->ox + L->sw : cw;
    b = L->oy + L->sh < ch ? L->oy + L->sh : ch;
    if (g_ncol < cw) {
        host_free(g_colx);
        host_free(g_colu);
        host_free(g_colui);
        g_ncol = cw;
        g_colx = (int32_t *)host_alloc((size_t)cw * sizeof(int32_t));
        g_colu = (uint32_t *)host_alloc((size_t)cw * sizeof(uint32_t));
        g_colui = (uint8_t *)host_alloc((size_t)cw);
    }
    for (hx = l; hx < r; hx++) {
        int64_t nx = (2 * (int64_t)(hx - L->ox) + 1) * L->w * 32768;
        g_colx[hx] = (int32_t)(nx / (65536 * (int64_t)L->sw));
    }
    /* MODERN-22: each tile's client columns and rows (a client pixel's frame column and row never decrease) */
    for (x = 0; x < tw; x++) {
        g_tcl[x] = 0;
        g_tcr[x] = 0;
    }
    for (y = 0; y < th; y++) {
        g_trl[y] = 0;
        g_trr[y] = 0;
    }
    for (hx = l; hx < r; hx++) {
        int32_t fx = g_colx[hx];
        if (fx >= 0 && fx < M.w) {
            x = fx / PT_W;
            if (g_tcr[x] <= g_tcl[x]) {
                g_tcl[x] = hx;
            }
            g_tcr[x] = hx + 1;
        }
    }
    for (hy = t; hy < b; hy++) {
        int64_t ny = (2 * (int64_t)(hy - L->oy) + 1) * L->h * 32768;
        int32_t fy = (int32_t)(ny / (65536 * (int64_t)L->sh));
        if (fy >= 0 && fy < M.h) {
            y = fy / PT_H;
            if (g_trr[y] <= g_trl[y]) {
                g_trl[y] = hy;
            }
            g_trr[y] = hy + 1;
        }
    }
    {
        /* MODERN-27 (a menu's pass waited for this scan on the core's thread: 10 to 30 ms at 2560 x 1600): its tile
         * rows in bands on the pool's threads (each band writes its own rows' g_pt and g_tf; the same jobs) */
        PalScan ps;
        int32_t nb = 1;
        int k;
        if (g_par_test || (host_par_threads() > 1 && (int64_t)cw * (int64_t)ch >= CV_PAR_PX)) {
            nb = g_par_test ? 2 : host_par_threads() * 2;
        }
        nb = nb > PAL_SCAN_BANDS ? PAL_SCAN_BANDS : nb;
        nb = nb > th ? th : nb;
        nb = nb < 1 ? 1 : nb;
        ps.L = L;
        ps.lr = &lr;
        ps.cw = cw;
        ps.ch = ch;
        ps.tw = tw;
        ps.th = th;
        ps.nb = nb;
        ps.anim_clean = anim_clean;
        ps.any = any;
        ps.gchg = gchg;
        memset(ps.tiles, 0, sizeof ps.tiles);
        if (nb > 1) {
            host_par_run(nb, pal_scan_band, &ps);
        } else {
            pal_scan_band(&ps, 0);
        }
        for (k = 0; k < nb; k++) {
            g_stats.pal_tiles += ps.tiles[k];
        }
    }
    if (ptrace_on) {
        uint64_t t3 = host_now_us();
        ptrace_note("pj-t", (int32_t)(pj_t[1] - pj_t[0]), (int32_t)(pj_t[2] - pj_t[1]), (int32_t)(t3 - pj_t[2]), any);
    }
    tall = g_pj_tall && max <= PJ_TALL_MAX;     /* MODERN-40 */
    for (y = 0; y < th; y++) {
        const uint8_t *trow = g_pt + (size_t)y * (size_t)tw;
        int32_t nco = 0;
        int32_t ip = 0;
        for (x = 0; x < tw; x++) {
            int32_t x0;
            if (!trow[x]) {
                continue;
            }
            x0 = x;
            while (x < tw && trow[x]) {
                x++;
            }
            if (tall) {
                /* MODERN-40: the first job of the row above not ending before this run; it continues when they meet
                 * and their union holds at most a quarter more than their runs */
                int32_t rl = x0 * PT_W;
                int32_t rr = x * PT_W < M.w ? x * PT_W : M.w;
                int32_t rt = y * PT_H;
                int32_t rb = (y + 1) * PT_H < M.h ? (y + 1) * PT_H : M.h;
                while (ip < npo && jobs[g_pj_po[ip]].r <= rl) {
                    ip++;
                }
                if (ip < npo && jobs[g_pj_po[ip]].l < rr && jobs[g_pj_po[ip]].b == rt) {
                    int32_t j = g_pj_po[ip];
                    int32_t ul = jobs[j].l < rl ? jobs[j].l : rl;
                    int32_t ur = jobs[j].r > rr ? jobs[j].r : rr;
                    int64_t own = g_pj_own[j] + (int64_t)(rr - rl) * (rb - rt);
                    if ((int64_t)(ur - ul) * (rb - jobs[j].t) * 4 <= own * 5) {
                        jobs[j].l = ul;
                        jobs[j].r = ur;
                        jobs[j].b = rb;
                        g_pj_own[j] = own;
                        g_pj_co[nco++] = j;
                        ip++;
                        continue;
                    }
                }
            }
            if (n == max) {
                jobs[n - 1].l = 0;          /* more runs than jobs: the last one to the end, whole rows */
                jobs[n - 1].r = M.w;
                jobs[n - 1].b = M.h;
                g_stats.pal_passes++;
                g_stats.pal_jobs += (uint64_t)n;
                return n;
            }
            jobs[n].l = x0 * PT_W;
            jobs[n].t = y * PT_H;
            jobs[n].r = x * PT_W < M.w ? x * PT_W : M.w;
            jobs[n].b = (y + 1) * PT_H < M.h ? (y + 1) * PT_H : M.h;
            if (tall) {
                g_pj_own[n] = (int64_t)(jobs[n].r - jobs[n].l) * (jobs[n].b - jobs[n].t);   /* MODERN-40 */
                g_pj_co[nco++] = n;
            }
            n++;
        }
        if (tall) {
            memcpy(g_pj_po, g_pj_co, (size_t)nco * sizeof g_pj_po[0]);   /* MODERN-40: the jobs open below */
            npo = nco;
        }
    }
    if (n == 0 && g_ncds > 0) {
        return -1;                          /* MODERN-22: no compose would add the covers' footprints */
    }
    g_stats.pal_passes++;
    g_stats.pal_jobs += (uint64_t)n;
    return n;
}

/* MODERN-38 (pmod.h): the local changes pending (g_lr) as jobs of a pass over the damage alone (pmod_pal_jobs refused):
 * the frame rectangles of the pixels their forget takes (local_forget1), their near zones whole and the tiles holding a
 * far pixel (g_mf) within its reach of one of them, a rectangle per run of tiles in a row of tiles; a run inside
 * `inside` (the damage's bands compose it) left out.  Such a pass composed the damage alone: under g_mdirty memo_begin
 * forgets every pixel and drops the pending forgets, so a pixel they alter outside the damage stayed on the window as
 * before until a later pass (the city window closed, the status panel's extent changed: its bevel's corner dark, 27
 * client pixels at 2543 x 1492, the verify mode's difference); without it the forget was applied at the first compose
 * and its pixels waited for the next pass.  A superset of the pixels the forget takes (it skips those forgotten).
 * The tiles whole inside `inside` make no job, so the far pixels whose own tiles all lie there are not looked at, and
 * none at all when it holds every tile (the restart's damage after a city window: the scan cost 6 ms at 2543 x 1492). */
int pmod_lr_jobs(const PresentFrame *f, int32_t cw, int32_t ch, const struct PresentLayout *L,
                 const PresentRect *inside, PresentRect *jobs, int max)
{
    static uint8_t *mk;                     /* per screen tile: a job's */
    static size_t nmk;
    int32_t tw, th, x, y, m;
    int32_t itl = 0, itt = 0, itr = 0, itb = 0;   /* the tiles whole inside `inside`: [itl, itr) x [itt, itb) */
    int i;
    int n = 0;
    if (!g_lpend || g_lr.n <= 0 || !present_modern_active() || !M.valid || f == NULL || L == NULL || jobs == NULL ||
        max < 1 || g_mo == NULL || g_mf == NULL || g_mw != cw || g_mh != ch || f->w != M.w || f->h != M.h ||
        L->sw <= 0 || L->sh <= 0 || L->w <= 0 || L->h <= 0) {
        return 0;
    }
    tw = (M.w + PT_W - 1) / PT_W;
    th = (M.h + PT_H - 1) / PT_H;
    if (g_tf == NULL || g_tf_w != tw || g_tf_h != th) {
        return 0;
    }
    if (inside != NULL) {
        PresentRect in = *inside;
        present_rect_clip(&in, M.w, M.h);
        if (in.r > in.l && in.b > in.t) {
            itl = (in.l + PT_W - 1) / PT_W;
            itt = (in.t + PT_H - 1) / PT_H;
            itr = in.r >= M.w ? tw : in.r / PT_W;
            itb = in.b >= M.h ? th : in.b / PT_H;
        }
    }
    if (itl == 0 && itt == 0 && itr >= tw && itb >= th) {
        return 0;                           /* every tile inside: no job */
    }
    if (!g_mdirty && pmod_probe_memo_gen() == g_m_probe && pmod_ui_face_gen() == g_m_ui && pmod_pack() != NULL &&
        (C.dirty || C.bins == 0)) {
        /* the instances first, as the compose would (pal_jobs_body): the local change's footprints into g_lr */
        local_take();
        cover_build(pmod_pack());
        local_diff();
    }
    if (nmk < (size_t)tw * (size_t)th) {
        host_free(mk);
        nmk = (size_t)tw * (size_t)th;
        mk = (uint8_t *)host_alloc(nmk);
        if (mk == NULL) {
            nmk = 0u;
            return 0;
        }
    }
    memset(mk, 0, (size_t)tw * (size_t)th);
    m = 2 + (L->w + L->sw - 1) / L->sw;     /* forget_zone's client pixel more each way, in screen pixels, and one */
    for (i = 0; i < g_lr.n; i++) {
        const LrRect *e = &g_lr.e[i];
        int32_t nr = e->rad < NEAR_RAD ? e->rad : NEAR_RAD;
        PresentRect q = e->r;
        PresentRect fz;
        int32_t tx;
        int32_t ty;
        if (e->r.r <= e->r.l || e->r.b <= e->r.t) {
            continue;
        }
        /* the near zone: every pixel */
        q.l -= nr + m;
        q.t -= nr + m;
        q.r += nr + m;
        q.b += nr + m;
        present_rect_clip(&q, M.w, M.h);
        for (ty = q.t / PT_H; ty * PT_H < q.b && q.l < q.r; ty++) {
            for (tx = q.l / PT_W; tx * PT_W < q.r; tx++) {
                mk[(size_t)ty * (size_t)tw + (size_t)tx] = 1u;
            }
        }
        /* the far pixels within their reach of it: as local_forget1 looks for them (the tiles that may hold one) */
        forget_zone(cw, ch, L, &e->r, e->rad, &fz);
        q = e->r;
        q.l -= e->rad;
        q.t -= e->rad;
        q.r += e->rad;
        q.b += e->rad;
        present_rect_clip(&q, M.w, M.h);
        for (ty = q.t / PT_H; ty * PT_H < q.b && q.l < q.r; ty++) {
            for (tx = q.l / PT_W; tx * PT_W < q.r; tx++) {
                PresentRect t;
                PresentRect hz;
                int32_t hy;
                if ((g_tf[(size_t)ty * (size_t)tw + (size_t)tx] & TF_FAR) == 0u) {
                    continue;
                }
                t.l = tx * PT_W;
                t.t = ty * PT_H;
                t.r = t.l + PT_W;
                t.b = t.t + PT_H;
                forget_zone(cw, ch, L, &t, 0, &hz);
                hz.l = hz.l < fz.l ? fz.l : hz.l;
                hz.t = hz.t < fz.t ? fz.t : hz.t;
                hz.r = hz.r > fz.r ? fz.r : hz.r;
                hz.b = hz.b > fz.b ? fz.b : hz.b;
                if (hz.l >= hz.r || hz.t >= hz.b) {
                    continue;
                }
                {
                    /* the tiles its pixels can mark (reach_fx and reach_fy rise with hx and hy) all inside: no job */
                    int32_t a0 = reach_fx(L, hz.l);
                    int32_t a1 = reach_fx(L, hz.r - 1);
                    int32_t b0 = reach_fy(L, hz.t);
                    int32_t b1 = reach_fy(L, hz.b - 1);
                    a0 = a0 < 0 ? 0 : a0;
                    b0 = b0 < 0 ? 0 : b0;
                    a1 = a1 >= M.w ? M.w - 1 : a1;
                    b1 = b1 >= M.h ? M.h - 1 : b1;
                    if (a1 < a0 || b1 < b0 ||
                        (a0 / PT_W >= itl && a1 / PT_W < itr && b0 / PT_H >= itt && b1 / PT_H < itb)) {
                        continue;
                    }
                }
                for (hy = hz.t; hy < hz.b; hy++) {
                    const uint8_t *mf = g_mf + (size_t)hy * (size_t)cw;
                    int32_t fy = reach_fy(L, hy);
                    int32_t hx;
                    for (hx = hz.l; hx < hz.r; hx++) {
                        if (mf[hx] && reach_meets(reach_fx(L, hx), fy, mf[hx], &e->r)) {
                            int32_t fx = reach_fx(L, hx);
                            if (fx >= 0 && fy >= 0 && fx < M.w && fy < M.h) {
                                mk[(size_t)(fy / PT_H) * (size_t)tw + (size_t)(fx / PT_W)] = 1u;   /* its own tile */
                            }
                        }
                    }
                }
            }
        }
    }
    for (y = 0; y < th; y++) {
        const uint8_t *row = mk + (size_t)y * (size_t)tw;
        for (x = 0; x < tw; x++) {
            PresentRect j;
            int32_t x0;
            if (!row[x]) {
                continue;
            }
            x0 = x;
            while (x < tw && row[x]) {
                x++;
            }
            j.l = x0 * PT_W;
            j.t = y * PT_H;
            j.r = x * PT_W < M.w ? x * PT_W : M.w;
            j.b = (y + 1) * PT_H < M.h ? (y + 1) * PT_H : M.h;
            if (inside != NULL && j.l >= inside->l && j.t >= inside->t && j.r <= inside->r && j.b <= inside->b) {
                continue;
            }
            if (n == max) {
                jobs[n - 1].l = 0;              /* more runs than room: the last one to the end, whole rows */
                jobs[n - 1].r = M.w;
                jobs[n - 1].b = M.h;
                return n;
            }
            jobs[n++] = j;
        }
    }
    return n;
}


/* ---- the mirror ------------------------------------------------------------------------------------------------ */
static int zero32(const uint32_t *p, size_t n)
{
    size_t i;
    for (i = 0u; i < n; i++) {
        if (p[i] != 0u) {
            return 0;
        }
    }
    return 1;
}

/* MODERN-15: a word a local change may hold (g_lpend) */
static int local_kind(uint32_t w)
{
    uint32_t k = w16q_prov_kind(w);
    return k == W16_PROV_PIC || k == W16_PROV_TILE || k == W16_PROV_NONE;
}

/* MODERN-15: the pixels of row y (n from column x0, mirror offset o) the copy changes, into g_lr; 0 when one of them
 * is not local: its words change and one of them is not local_kind, or only its index changes under a CURSOR or EXT
 * word (a glyph's colour is its own pixel's, its ink's and background's within two pixels: glyph_px) */
static int local_row(int32_t x0, int32_t y, size_t o, size_t n, const uint8_t *screen, const uint32_t *top,
                     const uint32_t *below, PresentRect *acc, int *kinds)
{
    size_t i;
    for (i = 0; i < n; i++) {
        uint32_t nt = top != NULL ? top[o + i] : 0u;
        uint32_t nb = below != NULL ? below[o + i] : 0u;
        if (M.idx[o + i] == screen[o + i] && M.top[o + i] == nt && M.below[o + i] == nb) {
            continue;
        }
        if (M.top[o + i] == nt && M.below[o + i] == nb) {
            if (w16q_prov_kind(nt) > W16_PROV_CHROME || w16q_prov_kind(nb) > W16_PROV_CHROME) {
                return 0;
            }
            /* MODERN-18 (play): 1 a glyph's pixel (only its index: its colour), 2 another */
            *kinds |= w16q_prov_kind(nt) == W16_PROV_GLYPH &&
                              (w16q_prov_kind(nb) == W16_PROV_GLYPH || w16q_prov_kind(nb) == W16_PROV_NONE)
                          ? 1
                          : 2;
        } else if (!local_kind(M.top[o + i]) || !local_kind(nt) || !local_kind(M.below[o + i]) || !local_kind(nb)) {
            return 0;
        } else {
            *kinds |= 2;
        }
        grow_px(acc, x0 + (int32_t)i, y);
    }
    return 1;
}

/* MODERN-18 (play): 0 when a pixel of the row the copy changes holds a CHROME, CURSOR or EXT word before or after;
 * else 2 when one holds a GLYPH word (a text run: its line in its window), 1 when none (a material, a picture) */
static int winlocal_row(size_t o, size_t n, const uint8_t *screen, const uint32_t *top, const uint32_t *below)
{
    size_t i;
    int r = 1;
    for (i = 0; i < n; i++) {
        uint32_t nt = top != NULL ? top[o + i] : 0u;
        uint32_t nb = below != NULL ? below[o + i] : 0u;
        if (M.idx[o + i] == screen[o + i] && M.top[o + i] == nt && M.below[o + i] == nb) {
            continue;
        }
        if (w16q_prov_kind(nt) >= W16_PROV_CHROME || w16q_prov_kind(nb) >= W16_PROV_CHROME ||
            w16q_prov_kind(M.top[o + i]) >= W16_PROV_CHROME || w16q_prov_kind(M.below[o + i]) >= W16_PROV_CHROME) {
            return 0;
        }
        if (w16q_prov_kind(nt) == W16_PROV_GLYPH || w16q_prov_kind(nb) == W16_PROV_GLYPH ||
            w16q_prov_kind(M.top[o + i]) == W16_PROV_GLYPH || w16q_prov_kind(M.below[o + i]) == W16_PROV_GLYPH) {
            r = 2;
        }
    }
    return r;
}

/* MODERN-18 (play): the window (its index, its rectangle on the screen) holding all of b, or -1 */
#define GLYPH_RAD 8
static int32_t win_of(const PresentRect *b, PresentRect *out)
{
    int32_t wi = pmod_ui_window_at(b->l, b->t);
    return wi >= 0 && pmod_ui_window_rect(wi, out) && b->l >= out->l && b->t >= out->t && b->r <= out->r &&
                   b->b <= out->b
               ? wi
               : -1;
}

/* MODERN-22: a change neither local nor inside one window, taken window by window.  The blinking active unit changes
 * its square on the map (PIC and TILE words: local) and its dot on the World Map (a MATERIAL word: a window's); as one
 * change it was neither, and the memo forgot every pixel at each blink (twice a second: a whole recompose of the view
 * each time).  Each window's pixels (the topmost window at the pixel) are judged as a change of their own: local
 * (local_row's test: their box and LOCAL_RAD around, a glyph colour's line across a window without terrain), else
 * inside the window without chrome (winlocal_row's: their rows across the window and LOCAL_RAD around, GLYPH_RAD in a
 * window without terrain), else the whole memo as before; at most WC_MAX windows and WC_MAX_PX changed pixels (more:
 * the whole memo). */
#define WC_MAX 8
#define WC_MAX_PX 16384
typedef struct WinChg {
    int32_t wi;                     /* the window (-1: none) */
    PresentRect box;                /* its changed pixels */
    int local;                      /* every one passes local_row's test */
    int lk;                         /* their kinds (local_row) */
    int wl;                         /* winlocal_row's class (0 a CHROME, CURSOR or EXT word, 1, 2 a GLYPH word) */
} WinChg;
typedef struct WinChgs {
    int ok;                         /* 0: too many windows or pixels */
    int n;
    uint32_t px;
    WinChg e[WC_MAX];
} WinChgs;

/* the pixels of row y (n from column x0, mirror offset o) the copy changes, into their windows' entries */
static void wc_row(WinChgs *wc, int32_t x0, int32_t y, size_t o, size_t n, const uint8_t *screen, const uint32_t *top,
                   const uint32_t *below)
{
    size_t i;
    for (i = 0; i < n && wc->ok; i++) {
        uint32_t ot = M.top[o + i];
        uint32_t ob = M.below[o + i];
        uint32_t nt = top != NULL ? top[o + i] : 0u;
        uint32_t nb = below != NULL ? below[o + i] : 0u;
        int32_t x = x0 + (int32_t)i;
        int32_t wi;
        int j;
        WinChg *e;
        if (M.idx[o + i] == screen[o + i] && ot == nt && ob == nb) {
            continue;
        }
        if (++wc->px > WC_MAX_PX) {
            wc->ok = 0;
            return;
        }
        wi = pmod_ui_window_at(x, y);
        for (j = 0; j < wc->n && wc->e[j].wi != wi; j++) {
        }
        if (j == wc->n) {
            if (wc->n == WC_MAX) {
                wc->ok = 0;
                return;
            }
            e = &wc->e[wc->n++];
            memset(e, 0, sizeof *e);
            e->wi = wi;
            e->local = 1;
            e->wl = 1;
        } else {
            e = &wc->e[j];
        }
        grow_px(&e->box, x, y);
        /* local_row's test */
        if (ot == nt && ob == nb) {
            if (w16q_prov_kind(nt) > W16_PROV_CHROME || w16q_prov_kind(nb) > W16_PROV_CHROME) {
                e->local = 0;
            } else {
                e->lk |= w16q_prov_kind(nt) == W16_PROV_GLYPH &&
                                 (w16q_prov_kind(nb) == W16_PROV_GLYPH || w16q_prov_kind(nb) == W16_PROV_NONE)
                             ? 1
                             : 2;
            }
        } else if (!local_kind(ot) || !local_kind(nt) || !local_kind(ob) || !local_kind(nb)) {
            e->local = 0;
        } else {
            e->lk |= 2;
        }
        /* winlocal_row's */
        if (w16q_prov_kind(nt) >= W16_PROV_CHROME || w16q_prov_kind(nb) >= W16_PROV_CHROME ||
            w16q_prov_kind(ot) >= W16_PROV_CHROME || w16q_prov_kind(ob) >= W16_PROV_CHROME) {
            e->wl = 0;
        } else if (e->wl != 0 &&
                   (w16q_prov_kind(nt) == W16_PROV_GLYPH || w16q_prov_kind(nb) == W16_PROV_GLYPH ||
                    w16q_prov_kind(ot) == W16_PROV_GLYPH || w16q_prov_kind(ob) == W16_PROV_GLYPH)) {
            e->wl = 2;
        }
    }
}

/* the windows' changes into g_lr as above: 1, or 0 (nothing added) when one of them is neither */
static int wc_apply(const WinChgs *wc)
{
    LrRect add[WC_MAX];
    int j;
    if (!wc->ok || wc->n == 0) {
        return 0;
    }
    for (j = 0; j < wc->n; j++) {
        const WinChg *e = &wc->e[j];
        PresentRect wr = {0, 0, 0, 0};
        int has = e->wi >= 0 && pmod_ui_window_rect(e->wi, &wr);
        add[j].r = e->box;
        add[j].rad = LOCAL_RAD;
        if (has) {
            present_rect_clip(&wr, M.w, M.h);
        }
        if (e->local) {
            if (e->lk == 1 && has && strcmp(pmod_ui_window_class(e->wi), "CIV") != 0) {
                add[j].r.l = wr.l;          /* only glyphs' colours, in a window without terrain (as mirror_rect) */
                add[j].r.r = wr.r;
                add[j].rad = GLYPH_RAD;
            }
        } else if (e->wl != 0 && has && e->box.l >= wr.l && e->box.t >= wr.t && e->box.r <= wr.r &&
                   e->box.b <= wr.b) {
            add[j].r.l = wr.l;              /* its rows across the window */
            add[j].r.r = wr.r;
            if (e->wl == 2 && strcmp(pmod_ui_window_class(e->wi), "CIV") != 0) {
                add[j].rad = GLYPH_RAD;
            }
        } else {
            return 0;
        }
    }
    for (j = 0; j < wc->n; j++) {
        lr_add(&g_lr, &add[j].r, add[j].rad);
    }
    return 1;
}

/* MODERN-27: a change that is neither local nor inside one window (a menu opened: its popup's chrome and the menu
 * bar's highlight, a button pressed, a window's frame) forgot every pixel (MDIRTY "mirror": 0.3 s at 2543 x 1492,
 * 1.3 s at 1:1 for each menu).  What such a pixel's compose reads of the mirror: its own words, the words within
 * GLYPH_RAD (glyphs, their background's art) and the near searches within LOCAL_RAD, as for a local change, and the
 * extent of each chrome element whose art it draws (its own word's or a neighbour's: pmod_ui.c extent, the run of
 * the element's words along the row and the column through its first pixel, text over it skipped).  So the change
 * forgets its rows' changed pixels and LOCAL_RAD around (as a local change), and every pixel of each chrome element
 * whose extent it may alter: an element (element, origin) whose word a changed pixel held before or holds now, or
 * whose run reaches a changed glyph pixel (the first non-glyph word left of it or above it, before or after).  Their
 * pixels are found in the mirror after the copy (the element's unchanged pixels are the same before; its changed
 * ones are among the change's own) and forgotten with LOCAL_RAD around.  More than EK_MAX elements: every pixel. */
#define EK_MAX 64
typedef struct EKey {
    uint32_t el;
    int32_t x0, y0;
    PresentRect bb;                 /* its pixels in the mirror after the change */
} EKey;
typedef struct EKeys {
    int n;                          /* -1: too many */
    EKey e[EK_MAX];
} EKeys;

static void ek_add(EKeys *k, uint32_t w, int32_t x, int32_t y)
{
    uint32_t el;
    int32_t x0;
    int32_t y0;
    int i;
    if (k->n < 0 || w16q_prov_kind(w) != W16_PROV_CHROME) {
        return;
    }
    el = w16q_prov_chrome_element(w);
    x0 = x - (int32_t)w16q_prov_chrome_x(w);
    y0 = y - (int32_t)w16q_prov_chrome_y(w);
    for (i = 0; i < k->n; i++) {
        if (k->e[i].el == el && k->e[i].x0 == x0 && k->e[i].y0 == y0) {
            return;
        }
    }
    if (k->n == EK_MAX) {
        k->n = -1;
        return;
    }
    memset(&k->e[k->n], 0, sizeof k->e[k->n]);
    k->e[k->n].el = el;
    k->e[k->n].x0 = x0;
    k->e[k->n].y0 = y0;
    k->n++;
}

/* the element whose run reaches glyph pixel (x, y) of plane pl (w x h): the first non-glyph word left of it and above
 * it (pmod_ui.c run_end skips glyph words) */
static void ek_glyph(EKeys *k, const uint32_t *pl, int32_t w, int32_t h, int32_t x, int32_t y)
{
    int32_t i;
    (void)h;
    if (pl == NULL) {
        return;
    }
    for (i = x - 1; i >= 0 && w16q_prov_kind(pl[(size_t)y * (size_t)w + (size_t)i]) == W16_PROV_GLYPH; i--) {
    }
    if (i >= 0) {
        ek_add(k, pl[(size_t)y * (size_t)w + (size_t)i], i, y);
    }
    for (i = y - 1; i >= 0 && w16q_prov_kind(pl[(size_t)i * (size_t)w + (size_t)x]) == W16_PROV_GLYPH; i--) {
    }
    if (i >= 0) {
        ek_add(k, pl[(size_t)i * (size_t)w + (size_t)x], x, i);
    }
}

/* the row's changed pixels (the copy not yet made): their runs into chg (with LOCAL_RAD; MODERN-27: runs more than
 * EK_GAP pixels apart each its own, not one span across the row), the elements whose extents they may alter */
#define EK_GAP 16
static void ek_row(EKeys *k, LrList *chg, int32_t x0, int32_t y, size_t o, size_t n, const uint8_t *screen,
                   const uint32_t *top, const uint32_t *below)
{
    size_t i;
    PresentRect run;
    memset(&run, 0, sizeof run);
    for (i = 0; i < n; i++) {
        uint32_t ot = M.top[o + i];
        uint32_t ob = M.below[o + i];
        uint32_t nt = top != NULL ? top[o + i] : 0u;
        uint32_t nb = below != NULL ? below[o + i] : 0u;
        int32_t x = x0 + (int32_t)i;
        if (M.idx[o + i] == screen[o + i] && ot == nt && ob == nb) {
            continue;
        }
        if (run.r > run.l && x > run.r + EK_GAP) {
            lr_add(chg, &run, LOCAL_RAD);
            memset(&run, 0, sizeof run);
        }
        grow_px(&run, x, y);
        if (ot == nt && ob == nb) {
            continue;                       /* its index alone: no extent reads it */
        }
        ek_add(k, ot, x, y);
        ek_add(k, ob, x, y);
        ek_add(k, nt, x, y);
        ek_add(k, nb, x, y);
        if (w16q_prov_kind(ot) == W16_PROV_GLYPH) {
            ek_glyph(k, M.top, M.w, M.h, x, y);
        }
        if (w16q_prov_kind(nt) == W16_PROV_GLYPH) {
            ek_glyph(k, top, M.w, M.h, x, y);
        }
    }
    lr_add(chg, &run, LOCAL_RAD);
}

/* MODERN-28: per screen tile (PT_W x PT_H) the chrome elements its mirror words hold, top and below (bit el & 63:
 * ek_mask's), made again when a scan reads a tile whose words changed (g_ekd: the mirror's copy, its scroll shift, a
 * new mirror).  The ek scans skip the tiles without an element sought (at 1:1 a menu's change read the whole mirror
 * two to three times: about 14 ms) */
static uint64_t *g_ekm;
static uint8_t *g_ekd;
static int32_t g_ek_tw, g_ek_th;

/* a new mirror (w x h): every tile's mask made again */
static void ekm_reset(int32_t w, int32_t h)
{
    int32_t tw = (w + PT_W - 1) / PT_W;
    int32_t th = (h + PT_H - 1) / PT_H;
    if (tw != g_ek_tw || th != g_ek_th || g_ekm == NULL) {
        host_free(g_ekm);
        host_free(g_ekd);
        g_ek_tw = tw;
        g_ek_th = th;
        g_ekm = (uint64_t *)host_alloc((size_t)tw * (size_t)th * sizeof(uint64_t));
        g_ekd = (uint8_t *)host_alloc((size_t)tw * (size_t)th);
    }
    memset(g_ekd, 1, (size_t)tw * (size_t)th);
}

/* the tiles of pixels l..r-1, t..b-1 of the mirror changed */
static void ekm_dirty(int32_t l, int32_t t, int32_t r, int32_t b)
{
    int32_t tx, ty;
    if (g_ekd == NULL) {
        return;
    }
    l = l < 0 ? 0 : l;
    t = t < 0 ? 0 : t;
    r = r > M.w ? M.w : r;
    b = b > M.h ? M.h : b;
    for (ty = t / PT_H; ty * PT_H < b && ty < g_ek_th; ty++) {
        for (tx = l / PT_W; tx * PT_W < r && tx < g_ek_tw; tx++) {
            g_ekd[(size_t)ty * (size_t)g_ek_tw + (size_t)tx] = 1u;
        }
    }
}

/* tile (tx, ty)'s mask as the mirror is */
static uint64_t ekm_tile(int32_t tx, int32_t ty)
{
    size_t i = (size_t)ty * (size_t)g_ek_tw + (size_t)tx;
    if (g_ekd[i]) {
        uint64_t m = 0u;
        int32_t x0 = tx * PT_W;
        int32_t x1 = x0 + PT_W < M.w ? x0 + PT_W : M.w;
        int32_t y1 = (ty + 1) * PT_H < M.h ? (ty + 1) * PT_H : M.h;
        int32_t x, y;
        for (y = ty * PT_H; y < y1; y++) {
            const uint32_t *t = M.top + (size_t)y * (size_t)M.w;
            const uint32_t *b = M.below + (size_t)y * (size_t)M.w;
            for (x = x0; x < x1; x++) {
                if (w16q_prov_kind(t[x]) == W16_PROV_CHROME) {
                    m |= (uint64_t)1u << (w16q_prov_chrome_element(t[x]) & 63u);
                }
                if (w16q_prov_kind(b[x]) == W16_PROV_CHROME) {
                    m |= (uint64_t)1u << (w16q_prov_chrome_element(b[x]) & 63u);
                }
            }
        }
        g_ekm[i] = m;
        g_ekd[i] = 0u;
    }
    return g_ekm[i];
}

/* MODERN-28: word w is chrome of an element in mask m (ek_mask: the keys' elements, an element 6 bits); a word that is
 * not is no such key's (the scans test it before ek_find) */
static int ek_in(uint64_t m, uint32_t w)
{
    return w16q_prov_kind(w) == W16_PROV_CHROME && ((m >> (w16q_prov_chrome_element(w) & 63u)) & 1u) != 0u;
}

static int ek_find(const EKeys *k, uint32_t w, int32_t x, int32_t y)
{
    uint32_t el = w16q_prov_chrome_element(w);
    int32_t x0 = x - (int32_t)w16q_prov_chrome_x(w);
    int32_t y0 = y - (int32_t)w16q_prov_chrome_y(w);
    int i;
    for (i = 0; i < k->n; i++) {
        if (k->e[i].el == el && k->e[i].x0 == x0 && k->e[i].y0 == y0) {
            return i;
        }
    }
    return -1;
}

/* MODERN-27: the last coordinate of key e's run from (sx, sy) in the mirror as it is (pmod_ui.c run_end's rule) */
static int32_t ek_run(int32_t sx, int32_t sy, int dx, int dy, const EKey *e)
{
    int32_t last = dx != 0 ? sx : sy;
    int32_t i;
    for (i = 1;; i++) {
        int32_t x = sx + dx * i;
        int32_t y = sy + dy * i;
        uint32_t n = word_at(x, y);
        if (w16q_prov_kind(n) == W16_PROV_GLYPH) {
            continue;
        }
        if (w16q_prov_kind(n) != W16_PROV_CHROME || w16q_prov_chrome_element(n) != e->el ||
            (int32_t)w16q_prov_chrome_x(n) != x - e->x0 || (int32_t)w16q_prov_chrome_y(n) != y - e->y0) {
            return last;
        }
        last = dx != 0 ? x : y;
    }
}

/* MODERN-27: each key's extent in the mirror as it is (pmod_ui.c extent: the runs along the row and the column through
 * its first pixel in raster order); w -1 when no pixel holds it.  A change alters an element's unchanged pixels only
 * through its extent: an element whose extent is the same before and after keeps them (the highlight of a menu's
 * title took pixels of the menu bar, whose whole bar was composed again at each menu) */
typedef struct EkExt {
    int32_t w, h;
} EkExt;

/* MODERN-28: the elements of keys k whose extent ex has not been found (ex NULL: of all) as a mask */
static uint64_t ek_mask(const EKeys *k, const EkExt *ex)
{
    uint64_t m = 0u;
    int i;
    for (i = 0; i < k->n; i++) {
        if (ex == NULL || ex[i].w < 0) {
            m |= (uint64_t)1u << (k->e[i].el & 63u);
        }
    }
    return m;
}

/* MODERN-28: the keys' least origin, the scans' first column and row (a key's pixels lie right of and below it) */
static void ek_origin(const EKeys *k, int32_t *xa, int32_t *ya)
{
    int i;
    *xa = M.w;
    *ya = M.h;
    for (i = 0; i < k->n; i++) {
        *xa = k->e[i].x0 < *xa ? k->e[i].x0 : *xa;
        *ya = k->e[i].y0 < *ya ? k->e[i].y0 : *ya;
    }
    *xa = *xa < 0 ? 0 : *xa;
    *ya = *ya < 0 ? 0 : *ya;
}

/* MODERN-28: the scans test a word against the elements of the keys still sought (ek_in) before ek_find (at 1:1 the
 * three scans of the whole mirror took 93 to 111 ms of a menu's change, each chrome pixel searched among the keys) */
static void ek_extents(const EKeys *k, EkExt *ex)
{
    int32_t xa;
    int32_t ya;
    int32_t x;
    int32_t y;
    uint64_t m;
    int i;
    for (i = 0; i < k->n; i++) {
        ex[i].w = -1;
        ex[i].h = -1;
    }
    ek_origin(k, &xa, &ya);
    m = ek_mask(k, ex);
    for (y = ya; y < M.h && m != 0u; y++) {
        const uint32_t *t = M.top + (size_t)y * (size_t)M.w;
        int32_t tx;
        for (tx = xa / PT_W; tx * PT_W < M.w && m != 0u; tx++) {
            int32_t x1 = (tx + 1) * PT_W < M.w ? (tx + 1) * PT_W : M.w;
            if ((ekm_tile(tx, y / PT_H) & m) == 0u) {
                continue;                       /* MODERN-28: no element sought in the tile */
            }
            for (x = tx * PT_W > xa ? tx * PT_W : xa; x < x1 && m != 0u; x++) {
                if (!ek_in(m, t[x]) || (i = ek_find(k, t[x], x, y)) < 0 || ex[i].w >= 0) {
                    continue;
                }
                ex[i].w = ek_run(x, y, 1, 0, &k->e[i]) - k->e[i].x0 + 1;
                ex[i].h = ek_run(x, y, 0, 1, &k->e[i]) - k->e[i].y0 + 1;
                m = ek_mask(k, ex);             /* the keys not yet found */
            }
        }
    }
}

/* MODERN-28: after the copy, in one scan: each key's extent (as ek_extents) and its pixels in both planes (as
 * ek_forget, into its bb; ek_keep_changed keeps the bb of those it keeps) */
static void ek_extents_bb(EKeys *k, EkExt *ex)
{
    int32_t xa;
    int32_t ya;
    int32_t x;
    int32_t y;
    uint64_t m = ek_mask(k, NULL);
    int i;
    for (i = 0; i < k->n; i++) {
        ex[i].w = -1;
        ex[i].h = -1;
    }
    ek_origin(k, &xa, &ya);
    for (y = ya; y < M.h && k->n > 0; y++) {
        const uint32_t *t = M.top + (size_t)y * (size_t)M.w;
        const uint32_t *b = M.below + (size_t)y * (size_t)M.w;
        int32_t tx;
        for (tx = xa / PT_W; tx * PT_W < M.w; tx++) {
            int32_t x1 = (tx + 1) * PT_W < M.w ? (tx + 1) * PT_W : M.w;
            if ((ekm_tile(tx, y / PT_H) & m) == 0u) {
                continue;                       /* MODERN-28: no element sought in the tile */
            }
            for (x = tx * PT_W > xa ? tx * PT_W : xa; x < x1; x++) {
                if (ek_in(m, t[x]) && (i = ek_find(k, t[x], x, y)) >= 0) {
                    grow_px(&k->e[i].bb, x, y);
                    if (ex[i].w < 0) {
                        ex[i].w = ek_run(x, y, 1, 0, &k->e[i]) - k->e[i].x0 + 1;
                        ex[i].h = ek_run(x, y, 0, 1, &k->e[i]) - k->e[i].y0 + 1;
                    }
                }
                if (ek_in(m, b[x]) && (i = ek_find(k, b[x], x, y)) >= 0) {
                    grow_px(&k->e[i].bb, x, y);
                }
            }
        }
    }
}

/* MODERN-27: the keys whose extent changed (held before and after, another extent) kept, the others dropped: an
 * element only before or only after has every pixel among the change's own */
static void ek_keep_changed(EKeys *k, const EkExt *eo, const EkExt *en)
{
    int i;
    int j = 0;
    for (i = 0; i < k->n; i++) {
        if (eo[i].w >= 0 && en[i].w >= 0 && (eo[i].w != en[i].w || eo[i].h != en[i].h)) {
            k->e[j++] = k->e[i];
        }
    }
    k->n = j;
}

/* the elements' pixels in the mirror (both planes: ek_extents_bb), each element's into g_lr with LOCAL_RAD around */
static void ek_forget(const EKeys *k)
{
    int i;
    for (i = 0; i < k->n; i++) {
        lr_add(&g_lr, &k->e[i].bb, LOCAL_RAD);
    }
}

/* tests only (MODERN-28): the tiles whose kept element mask (ekm_tile) differs from their words' in the mirror as it
 * is; -1 without a mirror */
int pmod_test_ekm_stale(void)
{
    int32_t tx, ty;
    int bad = 0;
    if (!M.valid || g_ekd == NULL) {
        return -1;
    }
    for (ty = 0; ty < g_ek_th; ty++) {
        for (tx = 0; tx < g_ek_tw; tx++) {
            uint64_t kept = ekm_tile(tx, ty);
            g_ekd[(size_t)ty * (size_t)g_ek_tw + (size_t)tx] = 1u;
            bad += ekm_tile(tx, ty) != kept;
        }
    }
    return bad;
}

/* tests only (MODERN-28): pc_block over every tile of the mirror with entries chg[256] changed, into out (the mirror's
 * w x h pixels: 1 where a changed entry is within one pixel); the tiles with one, or -1 without a mirror */
int pmod_test_pc_map(const uint8_t chg[256], uint8_t *out)
{
    uint8_t keep[256];
    uint8_t b[PT_H][PT_W];
    int32_t tx, ty, x, y;
    int n = 0;
    if (!M.valid || out == NULL) {
        return -1;
    }
    memcpy(keep, g_pchg, sizeof keep);
    memcpy(g_pchg, chg, sizeof keep);
    for (ty = 0; ty * PT_H < M.h; ty++) {
        for (tx = 0; tx * PT_W < M.w; tx++) {
            n += pc_block(tx, ty, b);
            for (y = ty * PT_H; y < M.h && y < (ty + 1) * PT_H; y++) {
                for (x = tx * PT_W; x < M.w && x < (tx + 1) * PT_W; x++) {
                    out[(size_t)y * (size_t)M.w + (size_t)x] = b[y - ty * PT_H][x - tx * PT_W];
                }
            }
        }
    }
    memcpy(g_pchg, keep, sizeof keep);
    return n;
}

/* ---- MODERN-27: the scroll shift ----------------------------------------------------------------------------------
 * A scroll of the map (an arrow's recentre, a World Map click, the centring, the 1:1 recentre) redraws the whole map
 * client: every pixel's words changed, so the memo forgot the whole map and the pass composed it in full.  The map's
 * art is the world's (a word is its square's: a tile's, a picture's or a glyph's own pixel; the cities and the water
 * bodies are the world's, screen_world), so what the client showed is what it shows now, moved by the view's change.
 * At a core present whose damage holds the map client, with the client the same window, wholly visible, at an integer
 * scale, and the view moved by less than the client (east-west modulo the world), the mirror, the memo (the composed
 * colours with their words: the pass takes them as kept), the animated terrain's entries, the tiles' flags, the
 * instances and the pending local changes inside the client are moved by it.  The mirror's change is then found as
 * usual against the moved mirror (the exposed strips, what the core drew otherwise: a unit moved, a name across a
 * strip's edge), by its changed pixels (the ek path: the window-wide rules would forget the whole map), and forgotten
 * with LOCAL_RAD around.  Besides, forgotten: the pixels within LOCAL_RAD of the client's edges (their near searches
 * read outside it, which did not move), the pixels whose art read the client position (g_mp), the cities' boxes and
 * names across a strip's edge whole (NEAR_RAD around), and the instances not wholly inside the client before and
 * after (local_diff).  The result is the compose without the memo's (test_pmod: test_scroll).
 * MODERN-40: the world wraps east-west (PMAP_WORLD_W): with a client narrower than the world, a horizontal scroll of
 * more than the world's columns the client does not show (P - W) takes columns out at one side whose world columns
 * come in at the other, P beyond (an arrow at 1:1 with the whole client: 916 of the 1,120 exposed columns).  They are
 * moved there as the kept columns are (wrap_rect: the mirror, the memo, the animated terrain's entries, the tiles'
 * flags, the instances, the pending local changes and the picture), so the exposed strip is the P - W columns no view
 * showed; the mirror's change, the forgets around the strips and the client's edges, the cities across the strips'
 * edges (sv_cities: the kept and the wrapped parts) and local_diff then apply as to the kept part (test_scroll_wrap). */
#if CIV_OBSERVER
static struct {
    int ok;
    uint16_t hwnd;
    int32_t cx, cy, cw, ch;
    int32_t xv, yv;
} g_sv;
#endif
#define SV_ALL (TF_SPEC | TF_STALE | TF_FAR | TF_PC | TF_ANIM)
static struct {
    int on;
    PresentRect rc;
    int32_t dx, dy;
    int32_t p;                      /* MODERN-40: the world's period in client pixels when columns wrapped, else 0 */
} g_svt;                            /* the last shift, for pmod_take_shift */
static struct {
    PresentRect rc;
    int32_t dx, dy, p;
} g_svp;                            /* MODERN-40: the shift pmod_take_shift handed out, for pmod_shift_picture */
/* MODERN-40: the wrap (0: the kept columns only, as MODERN-27's; on since the verify mode found the views equal to the
 * plain compose's) */
#define PMOD_WRAP 1
static int g_wrap = PMOD_WRAP;
static uint8_t *g_wrow;             /* MODERN-40: a row of the rectangle wrap_rect moves */
static size_t g_wrow_n;

/* moves the w x h elements of es bytes at (l, t) of an array of `stride` elements a row by (dx, dy) inside that
 * rectangle; an element nothing moves into takes *fill */
static void shift_rect(void *base, size_t es, size_t stride, int32_t l, int32_t t, int32_t w, int32_t h, int32_t dx,
                       int32_t dy, const void *fill)
{
    uint8_t *b = (uint8_t *)base;
    const uint8_t *fb = (const uint8_t *)fill;
    int same = 1;
    int32_t i;
    size_t k;
    if (base == NULL || w <= 0 || h <= 0) {
        return;
    }
    for (k = 1; k < es; k++) {
        same = same && fb[k] == fb[0];
    }
    for (i = 0; i < h; i++) {
        int32_t y = dy > 0 ? h - 1 - i : i;     /* a row read before it is written */
        int32_t sy = y - dy;
        uint8_t *d = b + ((size_t)(t + y) * stride + (size_t)l) * es;
        size_t f0 = 0u;                         /* the filled elements [f0, f1) */
        size_t f1 = (size_t)w;
        if (sy >= 0 && sy < h && dx < w && -dx < w) {
            const uint8_t *src = b + ((size_t)(t + sy) * stride + (size_t)l) * es;
            if (dx >= 0) {
                memmove(d + (size_t)dx * es, src, (size_t)(w - dx) * es);
                f1 = (size_t)dx;
            } else {
                memmove(d, src + (size_t)(-dx) * es, (size_t)(w + dx) * es);
                f0 = (size_t)(w + dx);
            }
        }
        if (same) {
            memset(d + f0 * es, fb[0], (f1 - f0) * es);
        } else {
            for (k = f0; k < f1; k++) {
                memcpy(d + k * es, fill, es);
            }
        }
    }
}

/* MODERN-40: room for a row of n bytes in g_wrow; 0 when there is none */
static int wrap_room(size_t n)
{
    if (g_wrow_n < n) {
        host_free(g_wrow);
        g_wrow = (uint8_t *)host_alloc(n);
        g_wrow_n = g_wrow != NULL ? n : 0u;
    }
    return g_wrow != NULL;
}

/* MODERN-40: the columns of a horizontal move by dx (|dx| < w) that the world's period p (elements, p > w) brings back
 * into a rectangle w wide: d - (p - w) of them, else 0 */
static int32_t wrap_cols(int32_t w, int32_t dx, int32_t p)
{
    int32_t d = dx < 0 ? -dx : dx;
    return p > w && d < w && d > p - w ? d - (p - w) : 0;
}

/* MODERN-40: shift_rect with the world's wrap of period p (elements): an element the move takes out at one side comes
 * in p beyond it when that lies inside the rectangle (wrap_cols), the rows by dy as shift_rect's; p 0, or no column
 * wrapped, shift_rect.  Needs wrap_room(w * es) */
static void wrap_rect(void *base, size_t es, size_t stride, int32_t l, int32_t t, int32_t w, int32_t h, int32_t dx,
                      int32_t dy, int32_t p, const void *fill)
{
    uint8_t *b = (uint8_t *)base;
    int32_t nw = p > 0 ? wrap_cols(w, dx, p) : 0;
    int32_t d = dx < 0 ? -dx : dx;
    int32_t f0 = dx >= 0 ? nw : w - d;          /* the exposed elements [f0, f0 + p - w) */
    const uint8_t *fb = (const uint8_t *)fill;
    int same = 1;
    int32_t i;
    size_t k;
    if (base == NULL || w <= 0 || h <= 0) {
        return;
    }
    for (k = 1; k < es; k++) {
        same = same && fb[k] == fb[0];
    }
    if (nw <= 0 || g_wrow == NULL || g_wrow_n < (size_t)w * es) {
        shift_rect(base, es, stride, l, t, w, h, dx, dy, fill);
        return;
    }
    for (i = 0; i < h; i++) {
        int32_t y = dy > 0 ? h - 1 - i : i;     /* a row read before it is written (shift_rect's order) */
        int32_t sy = y - dy;
        uint8_t *dr = b + ((size_t)(t + y) * stride + (size_t)l) * es;
        size_t e0 = (size_t)f0;
        size_t e1 = (size_t)(f0 + p - w);
        if (sy < 0 || sy >= h) {
            e0 = 0u;                            /* an exposed row */
            e1 = (size_t)w;
        } else {
            memcpy(g_wrow, b + ((size_t)(t + sy) * stride + (size_t)l) * es, (size_t)w * es);
            if (dx >= 0) {
                memcpy(dr + (size_t)d * es, g_wrow, (size_t)(w - d) * es);          /* moved */
                memcpy(dr, g_wrow + (size_t)(p - d) * es, (size_t)nw * es);         /* wrapped */
            } else {
                memcpy(dr, g_wrow + (size_t)d * es, (size_t)(w - d) * es);
                memcpy(dr + (size_t)(p - d) * es, g_wrow, (size_t)nw * es);
            }
        }
        if (same) {
            memset(dr + e0 * es, fb[0], (e1 - e0) * es);
        } else {
            for (k = e0; k < e1; k++) {
                memcpy(dr + k * es, fill, es);
            }
        }
    }
}

#if CIV_OBSERVER
/* the tiles' flags over screen rectangle R moved by (dx, dy): a tile takes those of the tiles its pixels came from, all
 * of them where a pixel came from outside R, and its own for its pixels outside R.  MODERN-40: ws (0 none) the wrapped
 * columns' further move: a pixel whose source lies outside R came from ws before it when that lies inside */
static void tf_shift(const PresentRect *R, int32_t dx, int32_t dy, int32_t ws)
{
    size_t n = (size_t)g_tf_w * (size_t)g_tf_h;
    uint8_t *old;
    int32_t tx;
    int32_t ty;
    if (g_tf == NULL || n == 0u) {
        return;
    }
    old = (uint8_t *)host_alloc(n);
    if (old == NULL) {
        tf_rect(R, SV_ALL, 0u);
        return;
    }
    memcpy(old, g_tf, n);
    for (ty = R->t / PT_H; ty * PT_H < R->b && ty < g_tf_h; ty++) {
        for (tx = R->l / PT_W; tx * PT_W < R->r && tx < g_tf_w; tx++) {
            PresentRect a;
            PresentRect sr;
            uint8_t f;
            int32_t x;
            int32_t y;
            a.l = tx * PT_W;
            a.t = ty * PT_H;
            a.r = a.l + PT_W;
            a.b = a.t + PT_H;
            f = a.l < R->l || a.t < R->t || a.r > R->r || a.b > R->b ? old[(size_t)ty * (size_t)g_tf_w + (size_t)tx]
                                                                    : 0u;
            int k;
            int32_t cov = 0;
            a.l = a.l < R->l ? R->l : a.l;
            a.t = a.t < R->t ? R->t : a.t;
            a.r = a.r > R->r ? R->r : a.r;
            a.b = a.b > R->b ? R->b : a.b;
            for (k = 0; k < (ws != 0 ? 2 : 1); k++) {
                /* the moved columns' sources, then (MODERN-40) the wrapped ones' */
                int32_t mx = k == 0 ? dx : dx + ws;
                sr.l = a.l - mx;
                sr.t = a.t - dy;
                sr.r = a.r - mx;
                sr.b = a.b - dy;
                if (sr.t < R->t || sr.b > R->b) {
                    f |= SV_ALL;                /* an exposed pixel: forgotten */
                }
                sr.l = sr.l < R->l ? R->l : sr.l;
                sr.t = sr.t < R->t ? R->t : sr.t;
                sr.r = sr.r > R->r ? R->r : sr.r;
                sr.b = sr.b > R->b ? R->b : sr.b;
                cov += sr.r > sr.l ? sr.r - sr.l : 0;
                for (y = sr.t / PT_H; sr.r > sr.l && y * PT_H < sr.b && y < g_tf_h; y++) {
                    for (x = sr.l / PT_W; x * PT_W < sr.r && x < g_tf_w; x++) {
                        f |= old[(size_t)y * (size_t)g_tf_w + (size_t)x];
                    }
                }
            }
            if (cov < a.r - a.l) {
                f |= SV_ALL;                    /* an exposed pixel: forgotten */
            }
            g_tf[(size_t)ty * (size_t)g_tf_w + (size_t)tx] = f;
        }
    }
    host_free(old);
}

/* rectangle *a of a coordinate space moved by (dx, dy) inside R: wholly inside R it moves (clipped to R), else it
 * grows by its moved part (the pending forgets and the steps' rectangles cover both) */
static void sv_move_rect(PresentRect *a, const PresentRect *R, int32_t dx, int32_t dy)
{
    PresentRect m;
    if (a->r <= a->l || a->b <= a->t || a->r <= R->l || a->l >= R->r || a->b <= R->t || a->t >= R->b) {
        return;
    }
    m.l = a->l + dx < R->l ? R->l : a->l + dx;
    m.t = a->t + dy < R->t ? R->t : a->t + dy;
    m.r = a->r + dx > R->r ? R->r : a->r + dx;
    m.b = a->b + dy > R->b ? R->b : a->b + dy;
    if (a->l >= R->l && a->t >= R->t && a->r <= R->r && a->b <= R->b) {
        *a = m;
    } else if (m.r > m.l && m.b > m.t) {
        present_rect_union(a, &m);
    }
}

static int sv_meets(const PresentRect *a, const PresentRect *b)
{
    return a->l < b->r && b->l < a->r && a->t < b->b && b->t < a->b;
}

/* footprint a within R and g pixels around it */
static int sv_within(const PresentRect *a, const PresentRect *R, int32_t g)
{
    return a->l >= R->l - g && a->t >= R->t - g && a->r <= R->r + g && a->b <= R->b + g;
}

/* the instances of list c (n) moved by (dx, dy): those whose footprint lies within R and NEAR_RAD / 2 around it (a
 * square's margin beyond the client's edge: the edges' forgets take those pixels, scroll_shift) and after the move
 * lies so again.  One the move takes out of the client (it meets R only within NEAR_RAD / 2 of its edges) is gone:
 * its pixels in the client show what moved there, those outside it never showed it (its footprint emptied: neither
 * local_diff nor the covers' due rectangles take it).  The others local_diff forgets where they were and where the
 * new ones are (a square across the client's edge after the move: what it covers outside the client did not move).
 * MODERN-40: ws (0 none) the wrapped columns' further move: one the move takes out whose footprint meets R moved by ws
 * further is moved there (local_diff finds it unchanged, else forgets where it is and where the new one is: the art
 * it left over the wrapped pixels) */
static void sv_move_covers(Cover *c, int32_t n, const PresentRect *R, int32_t dx, int32_t dy, int32_t ws)
{
    const int32_t g = NEAR_RAD / 2;
    int32_t i;
    for (i = 0; i < n; i++) {
        Cover *v = &c[i];
        PresentRect b = v->fp;
        int out;
        b.l += dx;
        b.r += dx;
        b.t += dy;
        b.b += dy;
        if (v->fp.r <= v->fp.l || v->fp.b <= v->fp.t || !sv_within(&v->fp, R, g)) {
            continue;
        }
        out = !sv_within(&b, R, g);
        if (out && ws != 0) {
            PresentRect b2 = b;
            b2.l += ws;
            b2.r += ws;
            if (sv_meets(&b2, R)) {
                v->ox += dx + ws;               /* MODERN-40: wrapped */
                v->oy += dy;
                v->fp = b2;
                if (v->rc.r > v->rc.l) {
                    v->rc.l += dx + ws;
                    v->rc.r += dx + ws;
                    v->rc.t += dy;
                    v->rc.b += dy;
                }
                continue;
            }
        }
        if (out && b.l < R->r - g && b.r > R->l + g && b.t < R->b - g && b.b > R->t + g) {
            continue;                           /* across the client after the move */
        }
        v->ox += dx;
        v->oy += dy;
        v->fp = b;
        if (out) {
            v->fp.r = v->fp.l;                  /* gone */
            v->fp.b = v->fp.t;
            v->rc = v->fp;
        } else if (v->rc.r > v->rc.l) {
            v->rc.l += dx;
            v->rc.r += dx;
            v->rc.t += dy;
            v->rc.b += dy;
        }
    }
}

static void sv_cities(const PmapMap *m, const PmapView *v, const PresentRect *E, int ne, const PresentRect *K);
#endif

int pmod_take_shift(PresentRect *rc, int32_t *dx, int32_t *dy)
{
    if (!g_svt.on) {
        return 0;
    }
    g_svt.on = 0;
    *rc = g_svt.rc;
    *dx = g_svt.dx;
    *dy = g_svt.dy;
    g_svp.rc = g_svt.rc;                        /* MODERN-40: for pmod_shift_picture's wrap */
    g_svp.dx = g_svt.dx;
    g_svp.dy = g_svt.dy;
    g_svp.p = g_svt.p;
    g_svt.p = 0;
    return 1;
}

void pmod_shift_picture(uint32_t *px, int32_t stride, const PresentRect *r, int32_t dx, int32_t dy)
{
    uint32_t z = 0u;
    int32_t p = 0;
    if (g_svp.p > 0 && memcmp(&g_svp.rc, r, sizeof *r) == 0 && g_svp.dx == dx && g_svp.dy == dy &&
        wrap_room((size_t)(r->r - r->l) * 4u)) {
        p = g_svp.p;                            /* MODERN-40: the shift taken, with its wrapped columns */
    }
    if (px != NULL && r->r > r->l && r->b > r->t) {
        wrap_rect(px, 4u, (size_t)stride, r->l, r->t, r->r - r->l, r->b - r->t, dx, dy, p, &z);
    }
}

int pmod_shift_wrapped(const PresentRect *r, int32_t dx, int32_t dy, PresentRect *wr)
{
    int32_t nw;
    if (g_svp.p <= 0 || memcmp(&g_svp.rc, r, sizeof *r) != 0 || g_svp.dx != dx || g_svp.dy != dy) {
        return 0;
    }
    nw = wrap_cols(r->r - r->l, dx, g_svp.p);
    if (nw <= 0) {
        return 0;
    }
    *wr = *r;
    wr->l = dx > 0 ? r->l : r->r - nw;
    wr->r = wr->l + nw;
    wr->t = dy > 0 ? r->t + dy : r->t;
    wr->b = dy < 0 ? r->b + dy : r->b;
    return wr->r > wr->l && wr->b > wr->t;
}

/* 1 when the mirror and the memo were moved (see above): mirror_rect then takes the change by its pixels */
static int scroll_shift(const uint8_t *screen, int32_t w, int32_t h, const PresentRect *r)
{
#if CIV_OBSERVER
    const PmapMap *m = &pmap_g.map;
    const PmapView *v = &pmap_g.view;
    const uint32_t *top = w16q_prov_screen_top();
    const uint32_t *below = w16q_prov_screen_below();
    PresentRect R;
    PresentRect K;
    PresentRect Kw;                             /* MODERN-40: the wrapped columns' pixels (empty: none) */
    PresentRect E[2];
    PresentRect Rc;
    int ne = 0;
    int32_t dx;
    int32_t dy;
    int32_t sdx;
    int32_t sdy;
    int32_t nw = 0;                             /* MODERN-40: the columns wrapped (frame pixels) */
    int32_t ws = 0;                             /* MODERN-40: their further move (frame pixels) */
    int32_t kx;
    int32_t ky;
    int32_t cdx;
    int32_t cdy;
    int32_t x;
    int32_t y;
    int i;
    int same;
    if (!M.valid || M.w != w || M.h != h || !pmap_g.ready || pmap_g.level != 0 || m->hwnd == 0u || !m->shown ||
        m->iconic || v->gen == 0u || v->hwnd != m->hwnd || m->cw <= 0 || m->ch <= 0) {
        g_sv.ok = 0;
        return 0;
    }
    R.l = m->cx;
    R.t = m->cy;
    R.r = m->cx + m->cw;
    R.b = m->cy + m->ch;
    present_rect_clip(&R, w, h);
    same = g_sv.ok && g_sv.hwnd == m->hwnd && g_sv.cx == m->cx && g_sv.cy == m->cy && g_sv.cw == m->cw &&
           g_sv.ch == m->ch;
    if (same && g_sv.xv == v->xv && g_sv.yv == v->yv) {
        return 0;                               /* the mirror's view */
    }
    if (R.r <= R.l || R.b <= R.t || r->l > R.l || r->t > R.t || r->r < R.r || r->b < R.b) {
        g_sv.ok = 0;                            /* the client not drawn whole for the new view: no view known */
        return 0;
    }
    dx = v->xv - g_sv.xv;
    dy = v->yv - g_sv.yv;
    g_sv.ok = 1;
    g_sv.hwnd = m->hwnd;
    g_sv.cx = m->cx;
    g_sv.cy = m->cy;
    g_sv.cw = m->cw;
    g_sv.ch = m->ch;
    g_sv.xv = v->xv;
    g_sv.yv = v->yv;
    if (!same || g_mdirty || g_mo == NULL || g_mp == NULL || pwl_showing() || g_mkey[6] != w || g_mkey[7] != h ||
        g_mkey[4] <= 0 || g_mkey[5] <= 0 || g_mkey[2] % g_mkey[4] != 0 || g_mkey[3] % g_mkey[5] != 0 ||
        m->nvis != 1 || m->vis[0].l > R.l || m->vis[0].t > R.t || m->vis[0].r < R.r || m->vis[0].b < R.b) {
        return 0;
    }
    dx %= PMAP_WORLD_W;
    if (dx > PMAP_WORLD_W / 2) {
        dx -= PMAP_WORLD_W;
    } else if (dx < -PMAP_WORLD_W / 2) {
        dx += PMAP_WORLD_W;
    }
    sdx = -dx;                                  /* the content moves against the view */
    sdy = -dy;
    if (sdx >= R.r - R.l || -sdx >= R.r - R.l || sdy >= R.b - R.t || -sdy >= R.b - R.t) {
        return 0;                               /* nothing kept */
    }
    kx = g_mkey[2] / g_mkey[4];
    ky = g_mkey[3] / g_mkey[5];
    cdx = sdx * kx;
    cdy = sdy * ky;
    /* the memo's client rectangle of R */
    Rc.l = g_mkey[0] + kx * R.l;
    Rc.t = g_mkey[1] + ky * R.t;
    Rc.r = g_mkey[0] + kx * R.r;
    Rc.b = g_mkey[1] + ky * R.b;
    /* MODERN-40: the columns the world's wrap brings back (the memo's rectangle whole in the client, room for a row of
     * every array in g_wrow) */
    if (g_wrap && Rc.l >= 0 && Rc.t >= 0 && Rc.r <= g_mw && Rc.b <= g_mh &&
        wrap_room((size_t)(Rc.r - Rc.l) * (sizeof(APx) > 4u ? sizeof(APx) : 4u))) {
        nw = wrap_cols(R.r - R.l, sdx, PMAP_WORLD_W);
        ws = nw <= 0 ? 0 : sdx < 0 ? PMAP_WORLD_W : -PMAP_WORLD_W;
    }
    /* the kept pixels K (moved), the exposed E, the wrapped Kw (MODERN-40) */
    K = R;
    K.l = sdx > 0 ? R.l + sdx : R.l;
    K.r = sdx < 0 ? R.r + sdx : R.r;
    K.t = sdy > 0 ? R.t + sdy : R.t;
    K.b = sdy < 0 ? R.b + sdy : R.b;
    Kw = K;
    Kw.r = Kw.l;
    if (nw > 0) {
        Kw.l = sdx > 0 ? R.l : R.r - nw;
        Kw.r = Kw.l + nw;
    }
    if (sdx != 0) {
        E[ne] = R;
        if (sdx > 0) {
            E[ne].l = R.l + nw;
            E[ne].r = K.l;
        } else {
            E[ne].l = K.r;
            E[ne].r = R.r - nw;
        }
        ne++;
    }
    if (sdy != 0) {
        E[ne] = R;
        if (sdy > 0) {
            E[ne].b = K.t;
        } else {
            E[ne].t = K.b;
        }
        ne++;
    }
    /* the mirror; the exposed pixels its index changed (mirror_rect finds them: their words the screen's) */
    {
        uint8_t z8 = 0u;
        uint32_t z32 = 0u;
        int32_t p = nw > 0 ? PMAP_WORLD_W : 0;  /* MODERN-40 */
        wrap_rect(M.idx, 1u, (size_t)w, R.l, R.t, R.r - R.l, R.b - R.t, sdx, sdy, p, &z8);
        wrap_rect(M.top, 4u, (size_t)w, R.l, R.t, R.r - R.l, R.b - R.t, sdx, sdy, p, &z32);
        wrap_rect(M.below, 4u, (size_t)w, R.l, R.t, R.r - R.l, R.b - R.t, sdx, sdy, p, &z32);
        ekm_dirty(R.l, R.t, R.r, R.b);          /* MODERN-28: the tiles' masks */
        pmsk_mirror_changed(R.l, R.t, R.r, R.b);   /* MODERN-44 (F6) */
        for (i = 0; i < ne; i++) {
            ekm_dirty(E[i].l, E[i].t, E[i].r, E[i].b);
            for (y = E[i].t; y < E[i].b; y++) {
                for (x = E[i].l; x < E[i].r; x++) {
                    size_t o = (size_t)y * (size_t)w + (size_t)x;
                    M.idx[o] = (uint8_t)(screen[o] ^ 1u);
                    M.top[o] = top != NULL ? top[o] : 0u;
                    M.below[o] = below != NULL ? below[o] : 0u;
                }
            }
        }
    }
    /* the tiles' flags (MODERN-40: before the forgets below mark the tiles of the pixels they forget, at the moved
     * positions; marked first and moved after, their TF_SPEC went to the tile the shift's amount beyond, and the pass
     * composed them only where a job's union happened to hold them: the verify mode's 1 to 3 levels in a dark square
     * near the map client's bottom edge once a scroll shift's pass no longer joined 8 times its jobs) */
    tf_shift(&R, sdx, sdy, ws);
    /* the memo and the entries over the client rectangle of R */
    present_rect_clip(&Rc, g_mw, g_mh);
    if (Rc.r > Rc.l && Rc.b > Rc.t) {
        uint32_t z32 = 0u;
        uint8_t f255 = 255u;
        uint8_t z8 = 0u;
        APx za;
        int32_t cw = Rc.r - Rc.l;
        int32_t chh = Rc.b - Rc.t;
        int32_t pc = nw > 0 ? PMAP_WORLD_W * kx : 0;   /* MODERN-40: the world's period in client pixels */
        memset(&za, 0, sizeof za);
        wrap_rect(g_mo, 4u, (size_t)g_mw, Rc.l, Rc.t, cw, chh, cdx, cdy, pc, &z32);
        wrap_rect(g_mm, 4u, (size_t)g_mw, Rc.l, Rc.t, cw, chh, cdx, cdy, pc, &z32);
        wrap_rect(g_mg, 4u, (size_t)g_mw, Rc.l, Rc.t, cw, chh, cdx, cdy, pc, &z32);
        wrap_rect(g_mf, 1u, (size_t)g_mw, Rc.l, Rc.t, cw, chh, cdx, cdy, pc, &f255);
        wrap_rect(g_mp, 1u, (size_t)g_mw, Rc.l, Rc.t, cw, chh, cdx, cdy, pc, &z8);
        if (g_ap != NULL && g_ap_w == g_mw && g_ap_h == g_mh) {
            PresentRect tr = Rc;
            wrap_rect(g_ap, sizeof(APx), (size_t)g_mw, Rc.l, Rc.t, cw, chh, cdx, cdy, pc, &za);
            wrap_rect(g_apc, 4u, (size_t)g_mw, Rc.l, Rc.t, cw, chh, cdx, cdy, pc, &z32);
            wrap_rect(g_apv, 4u, (size_t)g_mw, Rc.l, Rc.t, cw, chh, cdx, cdy, pc, &z32);
            if (g_tanim_any) {
                PresentRect t0 = g_tanim;
                tr = g_tanim;
                sv_move_rect(&tr, &Rc, cdx, cdy);
                if (pc > 0) {
                    /* MODERN-40: and where the wrapped ones went */
                    t0.l += cdx + ws * kx;
                    t0.r += cdx + ws * kx;
                    t0.t += cdy;
                    t0.b += cdy;
                    if (sv_meets(&t0, &Rc)) {
                        t0.l = t0.l > Rc.l ? t0.l : Rc.l;
                        t0.t = t0.t > Rc.t ? t0.t : Rc.t;
                        t0.r = t0.r < Rc.r ? t0.r : Rc.r;
                        t0.b = t0.b < Rc.b ? t0.b : Rc.b;
                        present_rect_union(&tr, &t0);
                    }
                }
                g_tanim = tr;
            }
        }
        /* the pixels whose art read the client position, and those composed while the view was ahead of the mirror
         * (g_vahead): forgotten (their tiles' flags) */
        for (y = Rc.t; y < Rc.b; y++) {
            uint8_t *mp = g_mp + (size_t)y * (size_t)g_mw;
            uint32_t *mm = g_mm + (size_t)y * (size_t)g_mw;
            for (x = Rc.l; x < Rc.r; x++) {
                if ((mp[x] || (g_vahead != 0u && (mm[x] >> MEMO_TICK_SHIFT) >= g_vahead)) && mm[x] != 0u) {
                    int32_t sx = (x - g_mkey[0]) / kx;
                    int32_t sy = (y - g_mkey[1]) / ky;
                    mm[x] = 0u;
                    if (g_ap != NULL && g_ap_w == g_mw && g_ap_h == g_mh) {
                        g_ap[(size_t)y * (size_t)g_mw + (size_t)x].e = 0u;
                    }
                    if (g_tf != NULL && sx >= 0 && sy >= 0 && sx < M.w && sy < M.h) {
                        g_tf[(size_t)(sy / PT_H) * (size_t)g_tf_w + (size_t)(sx / PT_W)] |= TF_SPEC;
                    }
                }
            }
        }
    }
    /* the instances (local_diff finds the moved ones unchanged), the pending forgets */
    sv_move_covers(C.c, C.n, &R, sdx, sdy, ws);
    sv_move_covers(g_ocv, g_nocv, &R, sdx, sdy, ws);
    {
        /* MODERN-40: a pending forget over the wrapped columns' sources also where they went */
        static LrList wl;
        wl.n = 0;
        for (i = 0; ws != 0 && i < g_lr.n; i++) {
            PresentRect a = g_lr.e[i].r;
            a.l += sdx + ws;
            a.r += sdx + ws;
            a.t += sdy;
            a.b += sdy;
            if (sv_meets(&a, &Kw)) {
                a.l = a.l > Kw.l ? a.l : Kw.l;
                a.t = a.t > Kw.t ? a.t : Kw.t;
                a.r = a.r < Kw.r ? a.r : Kw.r;
                a.b = a.b < Kw.b ? a.b : Kw.b;
                wl.e[wl.n].r = a;
                wl.e[wl.n].rad = g_lr.e[i].rad;
                wl.n++;
            }
        }
        for (i = 0; i < g_lr.n; i++) {
            sv_move_rect(&g_lr.e[i].r, &R, sdx, sdy);
        }
        for (i = 0; i < wl.n; i++) {
            lr_add(&g_lr, &wl.e[i].r, wl.e[i].rad);
        }
    }
    /* the client's edges, the cities across the strips' edges */
    {
        PresentRect ed[4];
        ed[0] = R;
        ed[0].r = R.l;
        ed[0].l = R.l - 1;
        ed[1] = R;
        ed[1].l = R.r;
        ed[1].r = R.r + 1;
        ed[2] = R;
        ed[2].b = R.t;
        ed[2].t = R.t - 1;
        ed[3] = R;
        ed[3].t = R.b;
        ed[3].b = R.b + 1;
        for (i = 0; i < 4; i++) {
            lr_add(&g_lr, &ed[i], LOCAL_RAD);
        }
    }
    sv_cities(m, v, E, ne, &K);
    if (nw > 0) {
        sv_cities(m, v, E, ne, &Kw);            /* MODERN-40 */
    }
    g_lpend = 1;
    cvr_rows(R.t, R.b);                         /* MODERN-44: the rows the shift moved */
    C.dirty = C.dirty == 1 ? 1 : 2;
    g_mgen++;
    g_gn_all = 1;                               /* MODERN-42: glyph_near made whole */
    g_mseq++;
    if (ptrace_on) {
        ptrace_note("shift", sdx, sdy, R.r - R.l, R.b - R.t);
        if (nw > 0) {
            ptrace_note("wrap", nw, ws, Kw.l, Kw.r);   /* MODERN-40 */
        }
    }
    g_svt.on = Rc.r > Rc.l && Rc.b > Rc.t;
    g_svt.rc = Rc;
    g_svt.dx = cdx;
    g_svt.dy = cdy;
    g_svt.p = nw > 0 ? PMAP_WORLD_W * kx : 0;  /* MODERN-40 */
    return 1;
#else
    (void)screen;
    (void)w;
    (void)h;
    (void)r;
    return 0;
#endif
}

/* MODERN-45: 1 when the copy changes a pixel of the row's n pixels from mirror offset o (index or words) */
static int mrow_changed(size_t o, size_t n, const uint8_t *screen, const uint32_t *top, const uint32_t *below)
{
    return memcmp(M.idx + o, screen + o, n) != 0 ||
           (top != NULL ? memcmp(M.top + o, top + o, n * sizeof(uint32_t)) != 0 : !zero32(M.top + o, n)) ||
           (below != NULL ? memcmp(M.below + o, below + o, n * sizeof(uint32_t)) != 0 : !zero32(M.below + o, n));
}

/* MODERN-45: the ek_row of the changed rows t..b-1 of c (mirror width w) that waited in mirror_rect, in their order
 * (the copy not yet made) */
static void ek_rows(EKeys *k, LrList *chg, const PresentRect *c, int32_t w, int32_t t, int32_t b,
                    const uint8_t *screen, const uint32_t *top, const uint32_t *below)
{
    int32_t y;
    for (y = t; y < b; y++) {
        size_t o = (size_t)y * (size_t)w + (size_t)c->l;
        size_t n = (size_t)(c->r - c->l);
        if (k->n >= 0 && mrow_changed(o, n, screen, top, below)) {
            ek_row(k, chg, c->l, y, o, n, screen, top, below);
        }
    }
}

static void mirror_rect(const uint8_t *screen, int32_t w, int32_t h, const PresentRect *r, int shifted)
{
    const uint32_t *top = w16q_prov_screen_top();
    const uint32_t *below = w16q_prov_screen_below();
    int32_t y;
    int changed = 0;
    int local = 1;                              /* MODERN-15: g_lpend */
    int wloc = 1;                               /* MODERN-18: no chrome among the changes (winlocal_row) */
    PresentRect cb;                             /* MODERN-18: the rows changed */
    PresentRect la;                             /* the local change's pixels (local_row) */
    int lk = 0;                                 /* their kinds (local_row) */
    WinChgs wc;                                 /* MODERN-22: the changes window by window */
    EKeys ek;                                   /* MODERN-27: the chrome elements a change that is not local alters */
    EkExt eko[EK_MAX];                          /* MODERN-27: their extents before it */
    int nek = 0;
    LrList chg;                                 /* MODERN-27: and its rows' changed pixels */
    PresentRect c = *r;
    uint64_t mt[4];                             /* MODERN-28: the present trace's stage times (mr-t) */
    int32_t run_t[CVR_RANGES];                  /* MODERN-44: the changed rows' runs (cvr_rows; more: cb's rows) */
    int32_t run_b[CVR_RANGES];
    int nrun = 0;
    int32_t ekw_t = -1;                         /* MODERN-45: the rows whose ek_row waits (ekw_t..ekw_b-1), else -1 */
    int32_t ekw_b = 0;
    mt[0] = ptrace_on ? host_now_us() : 0u;
    memset(&cb, 0, sizeof cb);
    memset(&la, 0, sizeof la);
    ek.n = 0;
    chg.n = 0;
    wc.ok = 1;
    wc.n = 0;
    wc.px = 0u;
    if (shifted) {
        /* MODERN-27: after scroll_shift, by the changed pixels (ek): the strips, what moved otherwise */
        local = 0;
        wloc = 0;
        wc.ok = 0;
    }
    if (w != M.w || h != M.h || M.idx == NULL) {
        changed = 1;
        local = 0;
        wloc = 0;
        wc.ok = 0;
        ek.n = -1;                              /* MODERN-27: no mirror before: every pixel */
        if (ptrace_on) {
            /* MODERN-44 (the trace's mrr notes): the mirror made again (its old and new size; valid, the epoch) */
            ptrace_note("mrr", M.w, M.h, w, h);
            ptrace_note("mrr-e", M.valid, (int32_t)g_map_epoch, 0, 0);
        }
        {
            /* MODERN-44 (the DOS -> Modern switch's stale zoom layer, X stale 2, about 530 000 pixels): a new size (the
             * windowless frame's 2579 x 1569 -> 2579 x 1549) cleared M whole, its validity and palette included, and
             * left it invalid until the next core present (pmod_on_core_present's first branch): meanwhile the zoom
             * layer's reads in the core's view (pmod_mirror_word_at, pmod_mirror_below_at) found no words, and the
             * pixels it kept so (the epoch had just changed below) stayed until a zoom put them afresh.  The mirror is
             * made whole below (every row compared and copied): it stays valid, with its palette */
            int was_valid = M.valid;
            uint8_t rgb[768];
            memcpy(rgb, M.rgb, sizeof rgb);
            mirror_free();
            M.valid = was_valid;
            memcpy(M.rgb, rgb, sizeof M.rgb);
        }
        g_cvr.ok = 0;                           /* MODERN-44: a new mirror: every claim found again */
        M.w = w;
        M.h = h;
        M.idx = (uint8_t *)host_alloc((size_t)w * (size_t)h);
        M.top = (uint32_t *)host_alloc((size_t)w * (size_t)h * sizeof(uint32_t));
        M.below = (uint32_t *)host_alloc((size_t)w * (size_t)h * sizeof(uint32_t));
        ekm_reset(w, h);                        /* MODERN-28 */
        c.l = 0;
        c.t = 0;
        c.r = w;
        c.b = h;
    }
    present_rect_clip(&c, w, h);
    for (y = c.t; y < c.b; y++) {
        size_t o = (size_t)y * (size_t)w + (size_t)c.l;
        size_t n = (size_t)(c.r - c.l);
        /* MODERN-15: the covers are found again and the memo forgets only when the copy changes something (the core
         * presents the whole screen at each step of a palette fade) */
        int rc = mrow_changed(o, n, screen, top, below);
        if (rc && local) {
            local = local_row(c.l, y, o, n, screen, top, below, &la, &lk);
        }
        if (rc && !local && ek.n >= 0) {
            /* MODERN-27: the rows from the first one that is not local (the rows before changed no word that an
             * extent reads: local_row's words, or an index alone).  MODERN-45 (item 1, the user's windowed map
             * clicks): while wloc is 1 (winlocal_row: no changed pixel of these rows holds a CHROME, CURSOR, EXT or
             * GLYPH word before or after), ek_row adds no element (ek_add takes CHROME words, ek_glyph is for GLYPH
             * ones), only the rows' runs into chg, which only the ek branch below reads; a window's change (the
             * branch of wloc and win_of: the recentred map of a click, 2560 x 1508 pixels, about half of the
             * compare's 50 to 65 ms) reads neither.  So these rows wait: their ek_row in their order when wloc
             * changes (this row's included) or when that branch is not the one taken, before the copy */
            if (wloc == 1) {
                ekw_t = ekw_t < 0 ? y : ekw_t;
                ekw_b = y + 1;
            } else {
                ek_row(&ek, &chg, c.l, y, o, n, screen, top, below);
            }
        }
        if (rc && !local && wloc) {
            int k = winlocal_row(o, n, screen, top, below);
            wloc = k == 0 ? 0 : (wloc > k ? wloc : k);
        }
        if (ekw_t >= 0 && wloc != 1) {
            ek_rows(&ek, &chg, &c, w, ekw_t, ekw_b, screen, top, below);   /* MODERN-45: the rows waiting */
            ekw_t = -1;
        }
        if (rc && wc.ok) {
            wc_row(&wc, c.l, y, o, n, screen, top, below);     /* MODERN-22 */
        }
        if (rc) {
            PresentRect rr;
            rr.l = c.l;
            rr.t = y;
            rr.r = c.r;
            rr.b = y + 1;
            present_rect_union(&cb, &rr);
            /* MODERN-44 (windowless's blink frames: the unit's rows and the World Map dot's, 61..623 scanned as one) */
            if (nrun <= CVR_RANGES) {
                if (nrun > 0 && run_b[nrun - 1] == y) {
                    run_b[nrun - 1] = y + 1;
                } else if (nrun < CVR_RANGES) {
                    run_t[nrun] = y;
                    run_b[nrun] = y + 1;
                    nrun++;
                } else {
                    nrun = CVR_RANGES + 1;
                }
            }
        }
        changed = changed || rc;
    }
    if (ekw_t >= 0) {
        /* MODERN-45: rows still waiting (local 0, wloc 1, ek empty): the window's branch below reads neither ek nor
         * chg; any other, their ek_row now */
        PresentRect wr0;
        if (!(wloc && win_of(&cb, &wr0) >= 0)) {
            ek_rows(&ek, &chg, &c, w, ekw_t, ekw_b, screen, top, below);
        } else if (ptrace_on) {
            ptrace_note("mr-ekw", ekw_t, ekw_b, 0, 0);   /* the present trace: the rows not scanned */
        }
    }
    mt[1] = ptrace_on ? host_now_us() : 0u;
    if (!local && ek.n > 0 && M.valid) {
        ek_extents(&ek, eko);                   /* MODERN-27: before the copy */
    }
    mt[2] = ptrace_on ? host_now_us() : 0u;
    /* MODERN-27: the copy after the whole change was read (ek_glyph reads the rows above and below as they were).
     * MODERN-28: of the rows from the first changed one to the last (cb; a row equal to the mirror's is not copied:
     * a palette change presents the whole screen, about 4 ms of copying at 2543 x 1492 for no change) */
    ekm_dirty(c.l, cb.t, c.r, cb.b);            /* MODERN-28: the tiles' masks */
    pmsk_mirror_changed(c.l, cb.t, c.r, cb.b);  /* MODERN-44 (F6): the Status panel's raster */
    for (y = cb.t; y < cb.b; y++) {
        size_t o = (size_t)y * (size_t)w + (size_t)c.l;
        size_t n = (size_t)(c.r - c.l);
        memcpy(M.idx + o, screen + o, n);
        if (top != NULL) {
            memcpy(M.top + o, top + o, n * sizeof(uint32_t));
        } else {
            memset(M.top + o, 0, n * sizeof(uint32_t));
        }
        if (below != NULL) {
            memcpy(M.below + o, below + o, n * sizeof(uint32_t));
        } else {
            memset(M.below + o, 0, n * sizeof(uint32_t));
        }
    }
    mt[3] = ptrace_on ? host_now_us() : 0u;
    if (changed) {
        g_mgen++;                               /* MODERN-15: the chrome extents, read again only after a change */
        if (ek.n < 0) {
            g_gn_all = 1;                       /* MODERN-42: a new mirror: glyph_near made whole */
        } else {
            PresentRect gd = cb;                /* MODERN-42: glyph_near made again around the changed rows */
            gd.l = c.l;
            gd.r = c.r;
            gn_dirty(&gd);
        }
        g_mseq++;                               /* MODERN-27 */
        if (nrun >= 1 && nrun <= CVR_RANGES) {
            int k;
            for (k = 0; k < nrun; k++) {
                cvr_rows(run_t[k], run_b[k]);   /* MODERN-44: the claims of the changed rows' runs found again */
            }
        } else {
            cvr_rows(cb.t, cb.b);               /* MODERN-44: the claims of these rows found again */
        }
        C.dirty = C.dirty == 1 ? 1 : 2;
        PresentRect wr;
        int32_t wi = -1;
        if (local) {
            int32_t rad = LOCAL_RAD;
            if (lk == 1 && (wi = win_of(&la, &wr)) >= 0 && strcmp(pmod_ui_window_class(wi), "CIV") != 0) {
                /* MODERN-18 (play): only glyphs' colours changed (the status window's unit line blinking), in a
                 * window without terrain: their lines across the window and the glyphs' edges, as below */
                present_rect_clip(&wr, M.w, M.h);
                la.l = wr.l;
                la.r = wr.r;
                rad = GLYPH_RAD;
            }
            lr_add(&g_lr, &la, rad);
            g_lpend = 1;                        /* MODERN-15: forgotten near it (pmod_compose, memo_begin) */
        } else if (wloc && (wi = win_of(&cb, &wr)) >= 0) {
            /* MODERN-18 (play): a glyph or material change (the status line's text, an explored square's black)
             * inside one window: what it alters lies in that window (a glyph run, a word's art), so the memo forgets
             * the rows changed (a text's across its window) and LOCAL_RAD around (as for a local change), not the whole view */
            present_rect_clip(&wr, M.w, M.h);
            int32_t rad = LOCAL_RAD;
            if (wloc == 2) {
                cb.l = wr.l;                    /* a text run: its lines across the window */
                cb.r = wr.r;
                if (strcmp(pmod_ui_window_class(wi), "CIV") != 0) {
                    rad = GLYPH_RAD;            /* no terrain there (its near searches): the glyphs' edges */
                }
            }
            lr_add(&g_lr, &cb, rad);
            g_lpend = 1;
            if (ptrace_on) {
                ptrace_note("mr-win", cb.l, cb.t, cb.r, cb.b);
            }
        } else if (wc_apply(&wc)) {
            g_lpend = 1;                        /* MODERN-22: window by window */
            if (ptrace_on) {
                ptrace_note("mr-wc", wc.n, (int32_t)wc.px, 0, 0);
            }
        } else if (ek.n >= 0 && M.valid) {
            /* MODERN-27: its changed pixels and the elements whose extents it altered (ek_forget) */
            lr_add(&g_lr, &la, LOCAL_RAD);
            lr_merge(&g_lr, &chg);
            nek = ek.n;
            if (ek.n > 0) {
                EkExt ekn[EK_MAX];
                ek_extents_bb(&ek, ekn);        /* MODERN-28: the extents and the pixels in one scan */
                ek_keep_changed(&ek, eko, ekn);
            }
            ek_forget(&ek);
            g_lpend = 1;
            if (ptrace_on) {
                ptrace_note("mr-ek", ek.n, chg.n, nek, cb.b - cb.t);
            }
        } else {
            MDIRTY("mirror");
            /* MODERN-44 (the layer agent's stale 2 after a live switch back from DOS): the zoom layer's pixels read
             * the mirror's words (sprite_word, pmod_mirror_word_at); a change not taken locally forgets them too, as
             * the images' path does: its kept pixels (the epoch) and the whole layer put again at its next publishing
             * overlay */
            g_map_epoch++;
#if CIV_OBSERVER
            pmap_layer_damage_why("zoom layer mirror");
            pmap_layer_damage_all(0);
#endif
        }
    }
    if (ptrace_on) {
        /* MODERN-28: the compare, the extents before, the copy and the rest (the ek path's extents after) */
        ptrace_note("mr-t", (int32_t)(mt[1] - mt[0]), (int32_t)(mt[2] - mt[1]), (int32_t)(mt[3] - mt[2]),
                    (int32_t)(host_now_us() - mt[3]));
    }
}

/* MODERN-27: the window list's change (a menu's popup opened or closed: pmod_ui_gen) forgot every pixel; now only
 * where the topmost window differs (pmod_ui_wchg_take: the rules' window class and the covers' windows read it at the
 * pixel itself) and LOCAL_RAD around, the instances whose window changed found by local_diff (inst_same compares the
 * windows' rectangles, not their indices) */
static void wchg_take(void)
{
    PresentRect wr[16];
    int n = pmod_ui_wchg_take(wr, 16);
    int i;
    if (n < 0) {
        MDIRTY("windows");
        C.dirty = 1;
        g_cvd1 = 2;
        return;
    }
    for (i = 0; i < n; i++) {
        present_rect_clip(&wr[i], M.w, M.h);
        lr_add(&g_lr, &wr[i], LOCAL_RAD);
    }
    if (n > 0) {
        g_lpend = 1;
        C.dirty = 1;                            /* the covers' windows */
        g_cvd1 = 3;
    }
}

void pmod_on_core_present(const uint8_t *screen, int32_t w, int32_t h, const uint8_t *rgb768, const PresentRect *r)
{
    if (!present_modern_active() || screen == NULL || w <= 0 || h <= 0) {
        return;
    }
    if (!M.valid) {
        PresentRect all;
        all.l = 0;
        all.t = 0;
        all.r = w;
        all.b = h;
        mirror_rect(screen, w, h, &all, 0);
        M.valid = 1;
        g_redraw = 1;
        mirror_revalid();                       /* MODERN-44 */
    } else {
        mirror_rect(screen, w, h, r, scroll_shift(screen, w, h, r));   /* MODERN-27 */
        if (ptrace_on && !M.valid) {
            /* MODERN-44 (the trace's mrv note): the mirror made again here (mirror_free): not valid until the next
             * core present; whether this present carries the palette (M.rgb was cleared) */
            ptrace_note("mrv", rgb768 != NULL, (int32_t)g_map_epoch, w, h);
        }
    }
    if (rgb768 != NULL && memcmp(M.rgb, rgb768, sizeof M.rgb) != 0) {
        int i;
        for (i = 0; i < 256; i++) {
            if (memcmp(M.rgb + 3 * i, rgb768 + 3 * i, 3) != 0) {
                g_pchg[i] = 1u;                 /* MODERN-15: the entries changed */
                if (g_csub[i]) {
                    C.dirty = 1;                /* MODERN-15: the instances' civ colours (MODERN-18: theirs only) */
                    g_cvd1 = 4;
                }
            }
        }
        memcpy(M.rgb, rgb768, sizeof M.rgb);
        g_pdirty = 1;
        g_mseq++;                               /* MODERN-27 */
    }
    pmod_ui_on_present();                   /* MODERN-03c: the glyph cells and windows (inside the guard) */
    wchg_take();                            /* MODERN-27 */
    pmsk_on_present();                      /* MODERN-19: the style overlays' windows and menu items */
    csm_take();                             /* MODERN-17: the city window's map */
    ring_take();                            /* MODERN-18 (D4): the active unit's ring */
#if CIV_OBSERVER
    g_mvx = pmap_g.view.xv;                 /* MODERN-27: the mirror's view (g_vahead) */
    g_mvy = pmap_g.view.yv;
    g_mv_ok = pmap_g.view.gen != 0u;
    g_vahead = 0u;
#endif
}

void pmod_sync(void)
{
#if !CIV_OBSERVER
    /* without the observer there are no planes (MODERN-02b): the mirror comes from the core present only */
#else
    const uint8_t *scr;
    int32_t w = 0;
    int32_t h = 0;
    if (!present_modern_active() || M.valid) {
        return;
    }
    scr = w16q_screen(&w, &h);
    if (scr != NULL && w > 0 && h > 0) {
        PresentRect all;
        all.l = 0;
        all.t = 0;
        all.r = w;
        all.b = h;
        mirror_rect(scr, w, h, &all, 0);
        memcpy(M.rgb, w16q_system_rgb(), sizeof M.rgb);
        C.dirty = 1;                        /* MODERN-15 */
        g_cvd1 = 5;
        MDIRTY("sync");
        M.valid = 1;
        g_redraw = 1;
        mirror_revalid();                   /* MODERN-44 */
        pmod_ui_on_present();
        (void)pmod_ui_wchg_take(NULL, 0);   /* MODERN-27: every pixel forgotten already (sync) */
        pmsk_on_present();                  /* MODERN-19 */
        csm_take();                         /* MODERN-17 */
        ring_take();                        /* MODERN-18 (D4) */
    }
#endif
}

int pmod_take_redraw(void)
{
    int r;
    int still;
    int arrival;
    int layer = 0;
    still_poll();                               /* MODERN-22 */
    still = g_still_new;
    g_still_new = 0;
    if (g_still_quiet > 0) {
        /* MODERN-44 (the startup agent's F9): a terrain table made at its first lookup redraws nothing; the verify
         * mode compares the layer's kept pixels with a put afresh at its next overlay (an X line with stale 12) */
        g_still_quiet = 0;
#if CIV_OBSERVER
        pmap_layer_verify_kept(12);
#endif
    }
    arrival = pmod_prewarm_take_arrival();
    if ((arrival || still) && present_modern_active()) {
        /* MODERN-18: the images the compose drew without (composite) have come: the whole view again.  MODERN-22:
         * also when a terrain table was made (its alike pixels, animated so far, are composed and kept: their steps
         * never compose them again) */
        g_redraw = 1;
        MDIRTY("images");
        g_tm.valid = 0;
        /* MODERN-43 (the verify mode's X stale 2 at idle, 118 162 pixels): a terrain table changes the layer's picture
         * after all: a pixel its put marked animated (pmod_map_anim_mark) is sampled again in fixed point
         * (pmod_map_anim_put), one now alike in every frame is drawn by terrain_art and not marked; the two differ by
         * rounding.  The kept pixels and their marks are made again (a whole put: about a tenth of MODERN-42's) */
        layer = arrival || still;
    }
    if (g_map_npf > 0 || g_map_pf_over) {
        /* MODERN-42 (the user's log: four whole puts of the zoom layer, about 3 s each, as a save's images came): the
         * layer is put again only when a frame file its terrain went without has come (or, past MAP_PF_N files,
         * whenever any arrival comes); every pixel then is drawn afresh and notes what it still goes without.
         * The lead's m42-final2: 14 whole puts as the frames came one after another during a slow load: once every
         * noted frame has come, or while some are still awaited at most every 3 s */
        static uint64_t t_last;
        const uint64_t gap = 3000000u;          /* a frame come while others are awaited: a put at most so often */
        uint64_t now = host_now_us();
        int came = 0;
        int wait = 0;
        int k;
        for (k = 0; k < g_map_npf; k++) {
            if (pmod_img_pending_quiet(g_map_pf[k])) {
                wait = 1;
            } else {
                came = 1;
            }
        }
        came = came || (g_map_pf_over && (arrival || still));
        layer = layer || (came && (!wait || now - t_last >= gap));
        if (layer) {
            t_last = now;
        }
    }
    if (layer && present_modern_active()) {
        g_map_npf = 0;
        g_map_pf_over = 0;
        g_map_epoch++;                          /* MODERN-41 */
#if CIV_OBSERVER
        pmap_layer_damage_why("zoom layer images");   /* MODERN-42: the F line's cause */
        pmap_layer_damage_all(0);               /* the zoom layer (none without the observer) */
#endif
    }
    r = g_redraw && M.valid && present_modern_active();
    if (r) {
        g_redraw = 0;
    }
    return r;
}

static void mc_free(void);              /* the zoom layer's square cover cache, defined with it below */

uint32_t pmod_map_epoch(void)
{
    return g_map_epoch;
}

void pmod_test_caches(int on)
{
    g_nocache = !on;
    MDIRTY("caches");
    g_map_epoch++;                              /* MODERN-41 */
}

void pmod_comp_invalidate(void)
{
    g_redraw = 1;
    MDIRTY("invalidate");                               /* MODERN-15 */
    g_map_epoch++;                              /* MODERN-41 */
    C.dirty = 1;
    g_cvd1 = 6;
    if (!present_modern_active()) {
        mirror_free();                          /* Modern off: nothing kept */
        memo_free();
        cover_free();
        comp_free();
        mc_free();
        host_free(g_comp);
        g_comp = NULL;
        host_free(g_first);
        g_first = NULL;
        g_nfirst = 0;
        pmod_ui_reset();
    }
}

void pmod_comp_reset(void)
{
    pmod_ui_reset();                            /* MODERN-03c */
    comp_free();
    still_free();                               /* MODERN-22: the tables name the old pack's files */
    ap_free();                                  /* MODERN-06 */
    mc_free();                                  /* its covers name the old pack's entries */
    g_pg_ok = 0;                                /* MODERN-31: the city plate's grown mask, of the old pack's file */
    g_pg_fi = -1;
    g_fw_ai = -1;                               /* MODERN-47: the old pack's walls (fw_take at the next present) */
    C.dirty = 1;                                /* the pack's assets changed */
    g_cvd1 = 7;
    MDIRTY("reset");                               /* MODERN-15 */
    g_map_epoch++;                              /* MODERN-41 */
    ac_forget();
    pl_forget();
    C.n = 0;                                    /* MODERN-13: the instances name the old pack's entries */
    C.ncov = 0;
    g_nocv = 0;
    g_ncds = 0;
    g_ncdue = 0;
    host_free(g_first);
    g_first = NULL;
    g_nfirst = 0;
    memset(&g_anim, 0, sizeof g_anim);
    g_anim_any = 0;
    dt_clear();                                 /* MODERN-28 */
    g_map_anim_next = UINT64_MAX;
    g_redraw = 1;
}

/* ---- the animation ---------------------------------------------------------------------------------------------- */
void pmod_ap_fast(int on)
{
    g_apfast = on != 0 && g_apx_fast;
}

void pmod_test_wrap(int on)
{
    g_wrap = on != 0;                           /* MODERN-40 */
}

void pmod_set_time(uint64_t now_us)
{
    g_now_ms = now_us / 1000u;
}

static int g_anim_hold;                         /* MODERN-23: the steps wait (pmod_anim_hold) */

void pmod_anim_hold(int on)
{
    g_anim_hold = on != 0;
}

int pmod_anim_held(void)
{
    return g_anim_hold;
}

int pmod_anim_due(uint64_t now_us, PresentRect *due)
{
    int d = !g_anim_hold && present_modern_active() && g_anim_any && now_us / 1000u >= g_anim_next;
    if (due == NULL && !g_anim_hold && present_modern_active() && g_tanim_any && now_us / 1000u >= g_tanim_next) {
        return 1;                               /* MODERN-06: the animated terrain's step (pmod_anim_terrain) */
    }
    if (due != NULL) {
        if (d) {
            *due = g_anim;
        } else {
            memset(due, 0, sizeof *due);
        }
    }
    return d;
}

int pmod_map_anim_due(uint64_t now_us)
{
    return !g_anim_hold && present_modern_active() && g_map_anim_next != UINT64_MAX &&
           now_us / 1000u >= g_map_anim_next;
}

int pmod_map_anim_take(void)
{
    if (g_anim_hold || !present_modern_active() || g_map_anim_next == UINT64_MAX || g_now_ms < g_map_anim_next) {
        return 0;
    }
    g_map_anim_next = UINT64_MAX;               /* noted again by the pixels drawn now */
    return 1;
}

/* the frame rectangle of host rectangle h */
static void frame_rect(const struct PresentLayout *L, const PresentFrame *f, const PresentRect *h, PresentRect *fr)
{
    fr->l = (int32_t)(((int64_t)(h->l - L->ox) * L->w) / L->sw);
    fr->t = (int32_t)(((int64_t)(h->t - L->oy) * L->h) / L->sh);
    fr->r = (int32_t)(((int64_t)(h->r - L->ox) * L->w + L->sw - 1) / L->sw);
    fr->b = (int32_t)(((int64_t)(h->b - L->oy) * L->h + L->sh - 1) / L->sh);
    present_rect_clip(fr, f->w, f->h);
}

int pmod_take_due(const struct PresentLayout *L, const PresentFrame *f, uint64_t now_us, PresentRect *fr)
{
    PresentRect h;
    if (!pmod_anim_due(now_us, &h) || L == NULL || f == NULL || L->sw <= 0 || L->sh <= 0) {
        return 0;
    }
    g_now_ms = now_us / 1000u;
    g_anim_any = 0;
    dt_clear();                                 /* MODERN-28 */
    memset(&g_anim, 0, sizeof g_anim);
    frame_rect(L, f, &h, fr);
    return !present_rect_empty(fr);
}

int pmod_take_due_n(const struct PresentLayout *L, const PresentFrame *f, uint64_t now_us, PresentRect *fr, int max)
{
    int n = 0;
    int i;
    PresentRect r;
    if (L == NULL || f == NULL || L->sw <= 0 || L->sh <= 0 || max <= 0) {
        return 0;
    }
    /* MODERN-13: the footprints of covers that came or went outside the damage, at once (not paced: the view still
     * shows the old ones there) */
    for (i = 0; i < g_ncdue; i++) {
        frame_rect(L, f, &g_cdue[i], &r);
        if (present_rect_empty(&r)) {
            continue;
        }
        if (n < max) {
            fr[n++] = r;
        } else {
            present_rect_union(&fr[max - 1], &r);
        }
    }
    g_ncdue = 0;
    g_due_from = n < max ? n : max;             /* MODERN-18: (a cover's rectangle merged into the last: none) */
    if (!pmod_anim_due(now_us, NULL) || !g_anim_any || now_us / 1000u < g_anim_next) {
        return n;
    }
    g_due_t0 = host_now_us();
    g_now_ms = now_us / 1000u;
    {
        /* MODERN-28: the tiles' rectangles, as many as the caller has room for (none: their box into its last) */
        int k = max - n > 0 ? dt_rects(g_dtr, max - n < PMOD_DUE_MAX ? max - n : PMOD_DUE_MAX) : 0;
        if (k == 0) {
            g_dtr[0] = g_anim;
            k = 1;
        }
        for (i = 0; i < k; i++) {
            frame_rect(L, f, &g_dtr[i], &r);
            if (present_rect_empty(&r)) {
                continue;
            }
            if (n < max) {
                fr[n++] = r;
            } else {
                present_rect_union(&fr[max - 1], &r);
            }
        }
    }
    g_anim_any = 0;
    dt_clear();
    memset(&g_anim, 0, sizeof g_anim);
    return n;
}

int pmod_due_from(void)
{
    return g_due_from;
}

void pmod_due_step(int on)
{
    g_due_step = on && g_ap != NULL && g_apv != NULL;
}

void pmod_due_paced(void)
{
    uint64_t t1 = host_now_us();
    uint64_t least;
    if (!g_anim_any || g_due_t0 == 0u) {
        return;
    }
    least = g_now_ms + (t1 > g_due_t0 ? 4u * ((t1 - g_due_t0) / 1000u) : 0u);
    if (g_anim_next < least) {
        g_anim_next = least;                    /* at most about a fifth of the time on the assets' steps */
    }
    g_due_t0 = 0u;
}

void pmod_due_paced_cost(uint64_t cost_us)
{
    uint64_t least = g_now_ms + 4u * (cost_us / 1000u);
    if (g_anim_any && g_anim_next < least) {
        g_anim_next = least;                    /* MODERN-18 (play): as pmod_due_paced, from the slices' time */
    }
    g_due_t0 = 0u;
}

#if !CIV_OBSERVER
/* without the observer there is no map layer (pmap is the observer's) */
int pmod_map_on(void)
{
    return 0;
}

void pmod_map_update(void)
{
}

int pmod_map_world(int64_t wx, int64_t wy, uint32_t u, uint32_t v, double fp, const uint8_t nb[5], uint32_t *rgb)
{
    (void)wx;
    (void)wy;
    (void)u;
    (void)v;
    (void)fp;
    (void)nb;
    (void)rgb;
    return 0;
}

void pmod_map_anim_row(int32_t hy, int32_t l, int32_t r, int32_t cw, int32_t ch)
{
    (void)hy;
    (void)l;
    (void)r;
    (void)cw;
    (void)ch;
}

void pmod_map_anim_mark(int32_t hx, int32_t hy, int32_t cw, int32_t ch)
{
    (void)hx;
    (void)hy;
    (void)cw;
    (void)ch;
}

void pmod_map_anim_shift(const PresentRect *box, int32_t dx, int32_t dy, int32_t cw, int32_t ch)
{
    (void)box;
    (void)dx;
    (void)dy;
    (void)cw;
    (void)ch;
}

int pmod_map_put_par_begin(const PresentRect *r, int n, int32_t cw, int32_t ch)
{
    (void)r;
    (void)n;
    (void)cw;
    (void)ch;
    return 0;
}

void pmod_map_put_par_end(void)
{
}

int pmod_map_anim_put(uint32_t *view, int32_t cw, int32_t ch, const PresentRect *rects, int n, PresentRect *out)
{
    (void)view;
    (void)cw;
    (void)ch;
    (void)rects;
    (void)n;
    memset(out, 0, sizeof *out);
    return 0;
}

void pmod_map_anim_keep(uint32_t *mm, int32_t w, int32_t h, int32_t ox, int32_t oy)
{
    (void)mm;
    (void)w;
    (void)h;
    (void)ox;
    (void)oy;
}

int pmod_map_anim_restore(uint32_t *view, int32_t cw, int32_t ch, const PresentRect *rects, int n, int all,
                          PresentRect *out)
{
    (void)view;
    (void)cw;
    (void)ch;
    (void)rects;
    (void)n;
    (void)all;
    memset(out, 0, sizeof *out);
    return 0;
}

void pmod_map_cover_begin(void)
{
}

int pmod_map_cover(int64_t wx, int64_t wy, uint32_t u, uint32_t v, double fp, PmodWorldAt at, uint32_t under,
                   uint32_t *rgb)
{
    (void)wx;
    (void)wy;
    (void)u;
    (void)v;
    (void)fp;
    (void)at;
    (void)under;
    (void)rgb;
    return 0;
}

int pmod_map_under(uint32_t word, int64_t wx, int64_t wy, uint32_t u, uint32_t v, double fp, PmodWorldAt at,
                   PmodWorldAt below_at, uint32_t *rgb)
{
    (void)word;
    (void)below_at;
    (void)wx;
    (void)wy;
    (void)u;
    (void)v;
    (void)fp;
    (void)at;
    (void)rgb;
    return 0;
}

int pmod_map_label(int64_t wx, int64_t wy, uint32_t u, uint32_t v, double fp, int32_t hx, int32_t hy, PmodWorldAt at,
                   uint32_t *rgb)
{
    (void)wx;
    (void)wy;
    (void)u;
    (void)v;
    (void)fp;
    (void)hx;
    (void)hy;
    (void)at;
    (void)rgb;
    return 0;
}

static void mc_free(void)
{
}

static void csm_take(void)
{
}

static void ring_take(void)
{
}

int pmod_map_unexplored(uint32_t word, uint8_t index)
{
    (void)word;
    (void)index;
    return 0;
}

void pmod_map_fog_begin(const struct PresentLayout *L)
{
    (void)L;
}

int pmod_map_fog(int32_t hx, int32_t hy, uint32_t *rgb)
{
    (void)hx;
    (void)hy;
    (void)rgb;
    return 0;
}

void pmod_ring_compose(uint32_t *view, int32_t cw, int32_t ch, const struct PresentLayout *L, PresentRect *out)
{
    (void)view;
    (void)cw;
    (void)ch;
    (void)L;
    (void)out;
}

void pmod_test_ring(int on, int32_t qx, int32_t qy)
{
    (void)on;
    (void)qx;
    (void)qy;
}

int pmod_ring_shown(int32_t *ai)
{
    if (ai != NULL) {
        *ai = -1;
    }
    return 0;
}

static int city_in(const Px *p)
{
    (void)p;
    return 0;
}

static int city_screen(const PmodPack *pk, uint32_t w, const Px *p, uint32_t *out)
{
    (void)pk;
    (void)w;
    (void)p;
    (void)out;
    return 0;
}

static int city_under_at(int32_t sx, int32_t sy, const Px *p, uint32_t *rgb)
{
    (void)sx;
    (void)sy;
    (void)p;
    (void)rgb;
    return 0;
}

static int label_ink(int32_t sx, int32_t sy, uint8_t ix, uint32_t *rgb)
{
    (void)sx;
    (void)sy;
    (void)ix;
    (void)rgb;
    return 0;
}

int pmod_map_city(uint32_t word, uint8_t index, int64_t wx, int64_t wy, uint32_t u, uint32_t v, double fp, PmodWorldAt at,
                  uint32_t *rgb)
{
    (void)word;
    (void)index;
    (void)wx;
    (void)wy;
    (void)u;
    (void)v;
    (void)fp;
    (void)at;
    (void)rgb;
    return 0;
}

void pmod_test_city(int col, int row, int owner, int dl, int dt, int dr, int db, int lw, int lt, int lh)
{
    (void)col;
    (void)row;
    (void)owner;
    (void)dl;
    (void)dt;
    (void)dr;
    (void)db;
    (void)lw;
    (void)lt;
    (void)lh;
}

static void cvsq_build(const PmodPack *pk)
{
    (void)pk;
    g_ncvsq = 0;
}

static int sq_terrain(const Px *p, uint32_t *c)
{
    (void)p;
    (void)c;
    return 0;
}

static int sq_under(const PmodPack *pk, uint32_t w, uint32_t bw, const Px *p, uint32_t *under)
{
    (void)pk;
    (void)w;
    (void)bw;
    (void)p;
    (void)under;
    return 0;
}

void pmod_test_square(int col, int row, uint32_t bare_key, int terrain)
{
    (void)col;
    (void)row;
    (void)bare_key;
    (void)terrain;
}

static int csm_apart(int32_t ax, int32_t ay, int32_t bx, int32_t by)
{
    (void)ax;
    (void)ay;
    (void)bx;
    (void)by;
    return 0;
}

void pmod_test_csm(int on, int32_t ox, int32_t oy)
{
    (void)on;
    (void)ox;
    (void)oy;
}

static int csm_scaled(const PmodAsset *a, int32_t sx, int32_t sy)
{
    (void)a;
    (void)sx;
    (void)sy;
    return 0;
}

static int csm_under(const PmodPack *pk, uint32_t w, const Px *p, uint32_t *under)
{
    (void)pk;
    (void)w;
    (void)p;
    (void)under;
    return 0;
}

static void csq_build(const PmodPack *pk)
{
    (void)pk;
}

static void crd_build(const PmodPack *pk)
{
    (void)pk;
}

static void lab_scan(void)
{
}

static int lab_zone(int32_t sx, int32_t sy, uint32_t w, int *ci, int32_t *lx, int32_t *ly)
{
    (void)sx;
    (void)sy;
    (void)w;
    (void)ci;
    (void)lx;
    (void)ly;
    return 0;
}

static uint32_t lab_ink(const PmodPack *pk, int ci, int32_t lx, int32_t ly, uint32_t u, uint32_t v, double fp,
                        uint32_t base)
{
    (void)pk;
    (void)ci;
    (void)lx;
    (void)ly;
    (void)u;
    (void)v;
    (void)fp;
    return base;
}

static int screen_special(const Px *p, uint32_t with, uint32_t *base, uint32_t *sp)
{
    (void)p;
    (void)with;
    (void)base;
    (void)sp;
    return 0;
}

static int fw_hide(const PmodPack *pk, int32_t sx, int32_t sy, uint32_t uw)
{
    (void)pk;
    (void)sx;
    (void)sy;
    (void)uw;
    return 0;
}

static uint32_t fw_mid(const PmodPack *pk, int32_t ai, uint32_t w, int32_t sx, int32_t sy)
{
    (void)pk;
    (void)ai;
    (void)w;
    (void)sx;
    (void)sy;
    return W16_PROV_NONE;
}
#else
/* ---- the map layer at zoom levels other than 0 (pmap_layer.c) -------------------------------------------------------- */
#define SQ 4000
static uint8_t (*g_sq_ref)[32 * 32];        /* the bare tile of each square (host_alloc at first use) */
static uint32_t *g_sq_key;
static int8_t *g_sq_ter;
static int g_sq_valid;
static uint32_t g_sq_gen, g_sq_res;
static uint64_t g_sq_checked;              /* MODERN-18: the host time the resources were last read */
static PmapSrc g_sq_base;
/* MODERN-17 (the user's direction): the squares' city markers as tile_part draws them (mw_city_marker), so the map
 * shows a city's art over its square's Modern terrain without the tribe-colour box, its size number and its name in
 * the tribe's colour */
typedef struct CitySq {
    int8_t owner;                   /* -1: no marker */
    uint8_t digits;                 /* the size number drawn (else the disorder icon) */
    int8_t dl, dt, dr, db;          /* its box in the square's pixels */
    int8_t lt, lh;                  /* the label's rows below the square's top */
    int16_t lw;                     /* the label's text width (0: none) */
    uint32_t fkey;                  /* MODERN-51: the square's whole key (mw_key: its roads and railroads) */
} CitySq;
static CitySq *g_cq;                /* SQ (host_alloc at first use) */
static int g_ncity;
static uint32_t g_cq_hash;
#define CITY_DARK 0x1A1410u         /* the size number's outline */
static void cq_build(void);
static void lab_take(int i, const char *name);   /* MODERN-51 */
static uint8_t g_lab_row[50];               /* MODERN-51: per row: a city's name lies below it (label_city's rows) */
/* MODERN-60: per row and square column (row * 80 + column): a name of that row's cities reaches the column's squares
 * below (its text, shadow and a pixel around: map_label_b's quick test) */
static uint8_t g_lab_cov[50 * 80];

static uint8_t sq_bare_px(const PmapSrc *s, int32_t x, int32_t y)
{
    (void)s;
    if (x >= 80 && x < 160 && y >= 100 && y < 200) {
        return 0u;                              /* the human's known-improvement layer, cleared */
    }
    return g_sq_base.px(&g_sq_base, x, y);
}

int pmod_map_on(void)
{
    const PmodPack *p = pmod_pack();
    /* MODERN-03c: the sprites (pmod_map_sprite) need only assets; the terrain needs the sheet */
    return present_modern_active() && p != NULL && ((p->terrain.sheet >= 0 && g_sq_valid) || p->nassets > 0);
}

void pmod_map_update(void)
{
    PmapSrc w;
    const PmapSnap *sn;
    int changed;
    int x;
    int y;
    const PmodPack *p = pmod_pack();
    if (!present_modern_active() || p == NULL || p->terrain.sheet < 0 || !pmap_g.ready) {
        return;
    }
    sn = pmap_snap_latest();
    if (sn == NULL || sn->gen == 0u) {
        return;
    }
    {
        /* MODERN-18: under the host clock, while the snapshot stays, the core's resources are read again at most
         * every 100 ms (mw_res_load at each of the core's polls cost about 170 ms a second) */
        int clk = PRESENT_TICK_VIRTUAL;
        uint32_t per = 0u;
        present_get_tick_clock(&clk, &per);
        if (clk == PRESENT_TICK_HOST && g_sq_valid && g_sq_gen == sn->gen) {
            uint64_t now = host_now_us();
            if (now >= g_sq_checked && now - g_sq_checked < 100000u) {
                return;
            }
            g_sq_checked = now;
        }
    }
    changed = mw_res_load();
    if (pmap_g.n_world_res != g_sq_res) {
        changed = 1;
        g_sq_res = pmap_g.n_world_res;
    }
    if (g_sq_valid && !changed && g_sq_gen == sn->gen) {
        return;
    }
    if (g_sq_ref == NULL) {
        g_sq_ref = (uint8_t (*)[32 * 32])host_alloc((size_t)SQ * 32u * 32u);
        g_sq_key = (uint32_t *)host_alloc((size_t)SQ * sizeof(uint32_t));
        g_sq_ter = (int8_t *)host_alloc((size_t)SQ);
    }
    g_sq_gen = sn->gen;
    pmap_src_snap(&g_sq_base, sn);
    w = g_sq_base;
    w.px = sq_bare_px;
    {
        /* MODERN-21: the ocean bodies of the snapshot's map (pmod_water_sync), before the keys ask for them */
        static uint8_t sea[4000];
        for (x = 0; x < 80; x++) {
            for (y = 0; y < 50; y++) {
                sea[x * 50 + y] = (uint8_t)(mw_terrain(&w, x, y) == 10);   /* Ocean */
            }
        }
        (void)pmod_water_sync(sea);
    }
    {
        int was = g_sq_valid && ptrace_on;      /* MODERN-44 (the trace's sqd note): the squares the rebuild changed */
        int nchg = 0;
        uint32_t e0 = g_map_epoch;
        for (x = 0; x < 80; x++) {
            for (y = 0; y < 50; y++) {
                int i = x * 50 + y;
                int t = mw_terrain(&w, x, y);
                uint32_t key = mw_key(&w, x, y);
                uint32_t ok = was ? g_sq_key[i] : 0u;
                int8_t ot = (int8_t)(was ? g_sq_ter[i] : 0);
                g_sq_ter[i] = (int8_t)t;
                mw_render_key(key, t, g_sq_ref[i]);
                /* MODERN-21: the open sea still; the key of the bare map (no roads) has the square's true coast, an
                 * Ocean square with a road or railroad included (F360: the probe's pmod_water_tile_key agrees) */
                g_sq_key[i] = pmod_water_key(key, x, y);
                if (was && (ok != g_sq_key[i] || ot != g_sq_ter[i])) {
                    nchg++;
                }
            }
        }
        g_sq_valid = 1;
        cq_build();
        if (ptrace_on) {
            /* the snapshot, the squares whose key or terrain changed (-1: none kept before), the cities' change
             * (cq_build's epoch step) and the epoch */
            ptrace_note("sqd", (int32_t)sn->gen, was ? nchg : -1, (int32_t)(g_map_epoch - e0), (int32_t)g_map_epoch);
        }
    }
}

/* MODERN-17: the city markers of the snapshot; a change composes everything again (the memo and the layer: a city
 * taken by another tribe changes its name's colour, which the core does not redraw) */
static void cq_build(void)
{
    uint32_t h = 2166136261u;
    int ci;
    int i;
    if (g_cq == NULL) {
        g_cq = (CitySq *)host_alloc((size_t)SQ * sizeof(CitySq));
        if (g_cq == NULL) {
            return;
        }
    }
    for (i = 0; i < SQ; i++) {
        g_cq[i].owner = -1;
    }
    g_ncity = 0;
    memset(g_lab_row, 0, sizeof g_lab_row);     /* MODERN-51 */
    memset(g_lab_cov, 0, sizeof g_lab_cov);     /* MODERN-60 */
    for (ci = 0; ci < 128 && !pmap_res.mono; ci++) {
        MwCityMark m;
        const uint8_t *cr = g_sq_base.city(&g_sq_base, ci);
        CitySq *q;
        if (mw_city_marker(&g_sq_base, ci, &m) < 0) {
            continue;
        }
        q = &g_cq[cr[4] * 50 + cr[5]];
        memset(q, 0, sizeof *q);
        q->owner = (int8_t)m.owner;
        q->digits = (uint8_t)m.digits;
        q->dl = (int8_t)m.dl;
        q->dt = (int8_t)m.dt;
        q->dr = (int8_t)m.dr;
        q->db = (int8_t)m.db;
        q->lt = (int8_t)m.label_t;
        q->lh = (int8_t)m.label_h;
        q->lw = (int16_t)m.label_w;
        q->fkey = mw_key(&g_sq_base, cr[4], cr[5]);   /* MODERN-51 */
        lab_take(cr[4] * 50 + cr[5], g_sq_base.name(&g_sq_base, cr[0x16]));   /* MODERN-51 */
        g_lab_row[cr[5]] = 1u;
        {
            /* MODERN-60: the name's columns (mw_label: centred under the square, its shadow a pixel right) */
            int32_t x0 = cr[4] * 32 + 16 - m.label_w / 2 - 3;
            int32_t x1 = cr[4] * 32 + 16 + m.label_w / 2 + 4;
            int32_t x;
            for (x = x0 >= 0 ? x0 / 32 : -((-x0 + 31) / 32); x * 32 <= x1; x++) {
                g_lab_cov[cr[5] * 80 + ((x % 80) + 80) % 80] = 1u;
            }
        }
        g_ncity++;
        h = (h ^ (uint32_t)(cr[4] * 50 + cr[5])) * 16777619u;
        h = (h ^ (uint32_t)(uint8_t)q->owner ^ (uint32_t)q->digits << 8 ^ (uint32_t)(uint8_t)q->dl << 16 ^
             (uint32_t)(uint8_t)q->dr << 24) * 16777619u;
        h = (h ^ (uint32_t)(uint16_t)q->lw) * 16777619u;
        h = (h ^ q->fkey) * 16777619u;          /* MODERN-51 */
        h = (h ^ (uint32_t)cr[0x16]) * 16777619u;
    }
    if (h != g_cq_hash) {
        g_cq_hash = h;
        g_redraw = 1;
        MDIRTY("cities");
        g_map_epoch++;                          /* MODERN-41 */
    }
}

/* MODERN-27 (scroll_shift): the cities whose box or name lies across the edge between the exposed pixels E[0..ne) and the kept K: theirs whole */
static void sv_cities(const PmapMap *m, const PmapView *v, const PresentRect *E, int ne, const PresentRect *K)
{
    int i;
    for (i = 0; g_cq != NULL && g_ncity > 0 && i < SQ; i++) {
        const CitySq *q = &g_cq[i];
        int32_t col = i / 50;
        int32_t row = i % 50;
        int32_t x0;
        int32_t x1;
        int32_t y0;
        int32_t y1;
        int32_t rel;
        PresentRect s;
        int k;
        int e = 0;
        if (q->owner < 0) {
            continue;
        }
        x0 = col * 32 + (q->dl < 0 ? q->dl : 0);
        x1 = col * 32 + (q->dr > 31 ? q->dr : 31) + 1;
        y0 = row * 32 + (q->dt < 0 ? q->dt : 0);
        y1 = row * 32 + (q->db > 31 ? q->db : 31) + 1;
        if (q->lw > 0) {
            int32_t lx0 = col * 32 + 16 - q->lw / 2 - 2;
            int32_t lx1 = col * 32 + 16 + q->lw / 2 + 3;
            x0 = lx0 < x0 ? lx0 : x0;
            x1 = lx1 > x1 ? lx1 : x1;
            y0 = row * 32 + q->lt - 1 < y0 ? row * 32 + q->lt - 1 : y0;
            y1 = row * 32 + q->lt + q->lh + 1 > y1 ? row * 32 + q->lt + q->lh + 1 : y1;
        }
        rel = (x0 - v->xv) % PMAP_WORLD_W;
        rel = rel < 0 ? rel + PMAP_WORLD_W : rel;
        if (rel >= PMAP_WORLD_W - (x1 - x0)) {
            rel -= PMAP_WORLD_W;                /* left of the view, reaching into it */
        }
        s.l = m->cx + rel;
        s.r = s.l + (x1 - x0);
        s.t = m->cy + (y0 - v->yv);
        s.b = m->cy + (y1 - v->yv);
        for (k = 0; k < ne; k++) {
            e = e || sv_meets(&s, &E[k]);
        }
        if (e && sv_meets(&s, K)) {
            lr_add(&g_lr, &s, NEAR_RAD);
        }
    }
}

/* the city square holding world pixel (wx, wy): its entry with the pixel's place in it, else NULL */
static const CitySq *city_sq(int64_t wx, int64_t wy, int32_t *tu, int32_t *tv, int *idx)
{
    int64_t col;
    int32_t row;
    int i;
    if (g_cq == NULL || g_ncity == 0 || wy < 0 || wy >= 1600) {
        return NULL;
    }
    col = wx >= 0 ? wx / 32 : -((-wx + 31) / 32);
    *tu = (int32_t)(wx - 32 * col);
    row = (int32_t)(wy / 32);
    *tv = (int32_t)(wy - 32 * row);
    i = (int)(((col % 80) + 80) % 80) * 50 + row;
    if (idx != NULL) {
        *idx = i;
    }
    return g_cq[i].owner >= 0 ? &g_cq[i] : NULL;
}

/* a screen pixel of the map window's client, inside the core's view: its world pixel (MODERN-31: with or without
 * cities).  MODERN-46: a pixel the map drew, in the client's own region (pmap_point_own): not a frameless window's
 * frame and caption rows, which keep the frame w16 drew until the map paints them (no cover, city or label from it).
 * DISPLAY-69: during the hole pass also a covered client pixel it patched from pmap's M (hole_has: the map is there) */
static int map_world(int32_t sx, int32_t sy, int64_t *wx, int64_t *wy)
{
    const PmapMap *m = &pmap_g.map;
    if (!pmap_g.ready || m->hwnd == 0u || !m->shown || m->iconic || sx < m->cx || sy < m->cy ||
        sx >= m->cx + m->cw || sy >= m->cy + m->ch || (!pmap_point_own(sx, sy) && !hole_has(sx, sy))) {
        return 0;
    }
    *wx = (int64_t)pmap_g.view.xv + (sx - m->cx);
    *wy = (int64_t)pmap_g.view.yv + (sy - m->cy);
    return pmap_in_view(*wx, *wy);
}

static int screen_world(int32_t sx, int32_t sy, int64_t *wx, int64_t *wy)
{
    return g_ncity != 0 && map_world(sx, sy, wx, wy);
}

/* ---- MODERN-31: the squares under the units ------------------------------------------------------------------------
 * B2 (the user's report of 2026-11-06 UTC): the Windows unit is an opaque 30 x 30 box at its square's corner, a stack's
 * lower unit two pixels down and right.  The square's railroad, road, irrigation or mine under it are no claims of the
 * top plane, so cover_build found no instance of the pieces the box hides wholly, and under the unit's transparent
 * Modern margin the compose drew the terrain alone (a TILE below: its art) or the hidden pieces' classic pixels one by
 * one (the stack's under: the below claim's art), or with no TILE word in reach the backdrop.  Now:
 *  - a square of the map window is covered when its centre pixel holds a verified picture claim that is none of its
 *    tile's placements (PmodTile.place: the pictures RenderTileFromKey's tile kept, pmod_probe.c), not in a city (the
 *    city's own rules, MODERN-17) nor at sea; its tile is the one a TILE word of the square names, either plane, whose
 *    tile pixel is the square's;
 *  - each placement of that tile is an instance there, as a claim of it would make it (cover_take);
 *  - a translucent picture claim over a covered square that is none of its tile's has the square's under: the square's
 *    terrain (the snapshot's bare key, as a city's square, city_base), every instance over the pixel but the claim's
 *    own (cover_at_x), and the below claim's art when its instance was not among them.
 * B4/B5: stack_under takes the square's terrain (sq_terrain) where terrain_near finds no TILE word. */
#define CVSQ_ON 0x80000000u
static uint32_t g_cvsq[SQ];                 /* per square (col * 50 + row): CVSQ_ON | its tile id (0: none known) */
static int16_t g_cvl[SQ];                   /* the squares g_cvsq marks (g_ncvsq) */

/* the map square under screen pixel (sx, sy): its index (col * 50 + row) and its pixel (*tu, *tv); 0 off the map */
static int sq_at(int32_t sx, int32_t sy, int *i, int32_t *tu, int32_t *tv)
{
    int64_t wx;
    int64_t wy;
    int64_t col;
    int32_t row;
    if (!map_world(sx, sy, &wx, &wy) || wy < 0 || wy >= 1600) {
        return 0;
    }
    col = wx >= 0 ? wx / 32 : -((-wx + 31) / 32);
    row = (int32_t)(wy / 32);
    *tu = (int32_t)(wx - 32 * col);
    *tv = (int32_t)(wy - 32 * (int64_t)row);
    *i = (int)(((col % 80) + 80) % 80) * 50 + row;
    return 1;
}

/* the terrain of the map square under p (the snapshot's bare key, pmod_map_update): 1 with *c */
static int sq_terrain(const Px *p, uint32_t *c)
{
    const PmodPack *pk = pmod_pack();
    uint64_t next = UINT64_MAX;
    int i;
    int32_t tu;
    int32_t tv;
    if (!g_sq_valid || pk == NULL || pk->terrain.sheet < 0 || !sq_at(p->sx, p->sy, &i, &tu, &tv) ||
        !terrain_art(g_sq_key[i], g_sq_ter[i], (double)tu + (double)p->u / 65536.0,
                     (double)tv + (double)p->v / 65536.0, p->fpx, p->fpy, c, &next)) {
        return 0;
    }
    if (next != UINT64_MAX) {
        anim_note(p->hx, p->hy, next);      /* composed again with the terrain's frames */
    }
    g_tn_still = (g_sq_key[i] & PMOD_KEY_STILL) != 0u;
    return 1;
}

/* picture claim w at pixel (tu, tv) of a square of tile t is one of t's placements */
static int tile_own(const PmodTile *t, uint32_t w, int32_t tu, int32_t tv)
{
    uint32_t k;
    if (t == NULL || w16q_prov_kind(w) != W16_PROV_PIC) {
        return 0;
    }
    for (k = 0u; k < t->nplace; k++) {
        if (t->place[k].pic == w16q_prov_pic_id(w) && (int32_t)w16q_prov_pic_x(w) - tu == t->place[k].dx &&
            (int32_t)w16q_prov_pic_y(w) - tv == t->place[k].dy) {
            return 1;
        }
    }
    return 0;
}

/* the tile a TILE word of the square at screen pixel (qx, qy) names (either plane, its tile pixel the square's): its
 * id, 0 none */
static uint32_t sq_tile(int32_t qx, int32_t qy)
{
    int32_t y;
    int pl;
    for (pl = 0; pl < 2; pl++) {
        const uint32_t *plane = pl == 0 ? M.top : M.below;
        if (plane == NULL) {
            continue;
        }
        for (y = qy < 0 ? 0 : qy; y < qy + 32 && y < M.h; y++) {
            int32_t x;
            for (x = qx < 0 ? 0 : qx; x < qx + 32 && x < M.w; x++) {
                uint32_t w = plane[(size_t)y * (size_t)M.w + (size_t)x];
                const PmodTile *t;
                if (w16q_prov_kind(w) != W16_PROV_TILE || (int32_t)w16q_prov_tile_x(w) != x - qx ||
                    (int32_t)w16q_prov_tile_y(w) != y - qy) {
                    continue;
                }
                t = pmod_tile(w16q_prov_tile_dict(w));
                if (t != NULL && t->bare_ok) {
                    return w16q_prov_tile_dict(w);
                }
            }
        }
    }
    return 0u;
}

/* cover_build's: the covered squares of the map window (g_cvsq) and their tiles' placements as instances */
static void cvsq_build(const PmodPack *pk)
{
    const PmapMap *m = &pmap_g.map;
    const PmapView *v = &pmap_g.view;
    int64_t wy;
    int k;
    for (k = 0; k < g_ncvsq; k++) {
        g_cvsq[g_cvl[k]] = 0u;
    }
    g_ncvsq = 0;
    /* the view ahead of the mirror (MODERN-27): its words are another view's; the core's present builds again */
    if (!g_sq_valid || M.top == NULL || !pmap_g.ready || m->hwnd == 0u || !m->shown || m->iconic ||
        pmod_view_ahead()) {
        return;
    }
    for (wy = (int64_t)v->yv - ((((int64_t)v->yv % 32) + 32) % 32) + 16; wy < (int64_t)v->yv + v->ch; wy += 32) {
        int64_t wx;
        if (wy < (int64_t)v->yv) {
            continue;
        }
        for (wx = (int64_t)v->xv - ((((int64_t)v->xv % 32) + 32) % 32) + 16; wx < (int64_t)v->xv + v->cw; wx += 32) {
            int32_t sx = m->cx + (int32_t)(wx - v->xv);
            int32_t sy = m->cy + (int32_t)(wy - v->yv);
            size_t si;
            uint32_t w;
            uint32_t id;
            const PmodTile *t;
            int subst = 0;
            int i;
            int32_t tu;
            int32_t tv;
            if (wx < (int64_t)v->xv || sx < 0 || sy < 0 || sx >= M.w || sy >= M.h ||
                !sq_at(sx, sy, &i, &tu, &tv) || tu != 16 || tv != 16 || (g_cq != NULL && g_cq[i].owner >= 0) ||
                g_sq_ter[i] == 10) {
                continue;                       /* off the client, a city or the sea */
            }
            si = (size_t)sy * (size_t)M.w + (size_t)sx;
            w = M.top[si];
            if (w16q_prov_kind(w) != W16_PROV_PIC || !pmod_verify(w, M.idx[si], &subst)) {
                continue;
            }
            id = sq_tile(sx - 16, sy - 16);
            t = id != 0u ? pmod_tile(id) : NULL;
            if (tile_own(t, w, 16, 16)) {
                continue;                       /* the tile's own picture (a railroad's junction) */
            }
            g_cvsq[i] = CVSQ_ON | id;
            g_cvl[g_ncvsq++] = (int16_t)i;
            for (k = 0; t != NULL && k < (int)t->nplace; k++) {
                const PmodPlace *pl = &t->place[k];
                const PmodAsset *a;
                int32_t ai = -1;
                int32_t last = -1;
                CvClaim c;
                a = asset_of(pk, pmod_pic(pl->pic), (int32_t)pl->u + pl->dx, (int32_t)pl->v + pl->dy, &ai);
                if (a == NULL || a->w == 0) {
                    continue;
                }
                memset(&c, 0, sizeof c);
                c.sx = sx;                      /* the instance's window: the square's (its centre is visible) */
                c.sy = sy;
                c.ai = ai;
                c.stx = 1;
                c.sty = 1;
                c.sdx = 1;                      /* MODERN-49 */
                c.sdy = 1;
                c.ox = sx - 16 + a->x - pl->dx;
                c.oy = sy - 16 + a->y - pl->dy;
                cover_take(pk, 0, &c, &last);
            }
        }
    }
}

/* MODERN-51 (the user's report of 2026-11-13 on MODERN-50: "City squares themselves always have roads or railroads
 * depending on their surrounding squares ... this is not implemented on Modern graphics"): the core draws a city's
 * square as its tile (RenderTileFromKey of mw_key: the city counts as a railroad for its neighbours' pieces, 1118:0791)
 * under the tribe-colour box, which hides it whole; Modern's city art leaves most of the square open, where the
 * square's terrain showed alone (city_base: the bare key).  The tile of the square's whole key (the dictionary's, by
 * key: pmod_tile_find) gives its road and railroad pieces (its placements of layers 0 and 1), each an instance at the
 * square as a claim of it would make it (crd_build; the zoom layer's mc_build).  The city's under draws them over the
 * square's terrain, under the city's art: on the screen city_under_at (stack_under's MODERN-17 branch: the city art's
 * transparent margin) and city_screen, in the zoom layer map_under_b (city_roads_map) and map_city_b.  The neighbours'
 * pieces reach into the city's square again (MODERN-50's skip of their margins there is gone) */
static const PmodTile *city_tile(int i)
{
    uint32_t id;
    if (g_cq == NULL || g_cq[i].owner < 0 || g_cq[i].fkey == 0u) {
        return NULL;
    }
    id = pmod_tile_find(g_cq[i].fkey, g_sq_ter[i]);
    return id != 0u ? pmod_tile(id) : NULL;
}

static void crd_build(const PmodPack *pk)
{
    const PmapMap *m = &pmap_g.map;
    const PmapView *v = &pmap_g.view;
    int64_t wy;
    if (g_ncity == 0 || !g_sq_valid || M.top == NULL || !pmap_g.ready || m->hwnd == 0u || !m->shown || m->iconic ||
        pmod_view_ahead()) {
        return;
    }
    for (wy = (int64_t)v->yv - ((((int64_t)v->yv % 32) + 32) % 32) + 16; wy < (int64_t)v->yv + v->ch; wy += 32) {
        int64_t wx;
        if (wy < (int64_t)v->yv) {
            continue;
        }
        for (wx = (int64_t)v->xv - ((((int64_t)v->xv % 32) + 32) % 32) + 16; wx < (int64_t)v->xv + v->cw; wx += 32) {
            int32_t sx = m->cx + (int32_t)(wx - v->xv);
            int32_t sy = m->cy + (int32_t)(wy - v->yv);
            const PmodTile *t;
            int i;
            int k;
            int32_t tu;
            int32_t tv;
            if (wx < (int64_t)v->xv || sx < 0 || sy < 0 || sx >= M.w || sy >= M.h ||
                !sq_at(sx, sy, &i, &tu, &tv) || tu != 16 || tv != 16 || (t = city_tile(i)) == NULL) {
                continue;
            }
            for (k = 0; k < (int)t->nplace; k++) {
                const PmodPlace *pl = &t->place[k];
                const PmodAsset *a;
                int32_t ai = -1;
                int32_t last = -1;
                CvClaim c;
                a = asset_of(pk, pmod_pic(pl->pic), (int32_t)pl->u + pl->dx, (int32_t)pl->v + pl->dy, &ai);
                if (a == NULL || a->w == 0 || !spill_layer(a)) {
                    continue;
                }
                memset(&c, 0, sizeof c);
                c.sx = sx;
                c.sy = sy;
                c.ai = ai;
                c.stx = 1;
                c.sty = 1;
                c.sdx = 1;
                c.sdy = 1;
                c.ox = sx - 16 + a->x - pl->dx;
                c.oy = sy - 16 + a->y - pl->dy;
                cover_take(pk, 0, &c, &last);
            }
        }
    }
}

/* a translucent claim w (its below word bw) at p over a covered square, none of its tile's: the square's under */
static int sq_under(const PmodPack *pk, uint32_t w, uint32_t bw, const Px *p, uint32_t *under)
{
    const PmodTile *t;
    int32_t top_k;
    int32_t bel_k;
    int32_t tu;
    int32_t tv;
    int seen = 0;
    int i;
    uint32_t c;
    if (g_ncvsq == 0 || w16q_prov_kind(bw) == W16_PROV_MATERIAL || !sq_at(p->sx, p->sy, &i, &tu, &tv) ||
        g_cvsq[i] == 0u) {
        return 0;
    }
    t = pmod_tile(g_cvsq[i] & ~CVSQ_ON);
    if (tile_own(t, w, tu, tv) || !sq_terrain(p, &c)) {
        return 0;
    }
    g_px_far = 1;                           /* MODERN-22: it read the square's other words (cvsq_build) */
    reach_at(p->sx, p->sy, 33);
    top_k = inst_index(pk, w, p);
    g_step_below = 1;
    bel_k = inst_index(pk, bw, p);
    g_step_below = 0;
    (void)cover_at_x(pk, p, &c, top_k, bel_k, &seen);
    if (w16q_prov_kind(bw) == W16_PROV_PIC && !seen) {
        Px q = *p;
        int ok = 0;
        int bl = PMOD_BLEND_NORMAL;
        uint32_t ba;
        q.subst = 0;
        g_step_below = 1;
        ba = art_of(pk, bw, &q, &ok, &bl);
        g_step_below = 0;
        if (ok) {
            c = over(ba, c, bl);
        }
    }
    *under = c;
    return 1;
}

/* MODERN-17: the city window's map (ProcessCity 1030:083D..09BD, DrawCityMapTile 1030:90A8): the squares around the
 * city at 3/4 of their size (SetTileScale(3, 4), 24 x 24 screen pixels), square (left + dx, top + dy) at the window's
 * client pixel (214 + 24 dx, 44 + 24 dy), dx and dy 0..4 without the four corners, where left and top are the city's
 * square less 2 (g_currentCity's; ProcessCity's temporary g_mapViewLeft and g_mapViewTop, 1030:083D, are the map's
 * again when the core presents).  The city's square is the stored map block (RestoreBlockXY) with its box, so the
 * window's map showed the box.  Taken at each core present (inside the observer's guard); a change forgets the memo. */
#define VA_CITY_SCREEN_ACTIVE 0x1260002Au  /* g_cityScreenActive */
#define VA_CITY_SCREEN_WINDOW 0x14205162u  /* g_cityScreenWindow (WindowPort far pointer; +0 hwnd) */
#define VA_CITY_MAP_MODE 0x13300000u       /* g_cityScreenMapMode */
#define VA_CURRENT_CITY 0x126000B2u        /* g_currentCity (ProcessCity, 1030:03E9) */
#define VA_CITY_RECORDS 0x142054FCu        /* g_cities[128], 28 bytes: +4 x, +5 y */
#define CSM_X 214
#define CSM_Y 44
#define CSM_SQ 24
static struct {
    int on;
    int32_t ox, oy;                 /* the screen pixel of square (0, 0) */
    int32_t col, row;               /* its map square */
    W16qRgn vis;                    /* the window client's visible part */
} g_csm;
/* MODERN-47: the city window's client (its visible part, screen pixels) whatever its map box shows (g_csm's needs the
 * map mode): where fw_hide leaves the walls over a fortified unit out */
static struct {
    int on;
    W16qRgn vis;
} g_csw;

/* MODERN-45: the city window's map box (g_csm's, when on) forgotten locally: its screen pixels and LOCAL_RAD around,
 * as a local change of the mirror there.  g_csm is read only by csm_world (city_world), which answers only inside the
 * box (its 5 x 5 squares from (ox, oy)); its readers look at the pixel itself or at most two pixels beside it
 * (glyph_bg), so a change of g_csm changes only the compose of pixels within a few pixels of the old or the new box
 * (MODERN-47: and by csm_apart, for the near searches terrain_near and backdrop of pixels near the box: far pixels
 * within LOCAL_RAD).
 * The whole memo was forgotten ("city window"): at each opening and closing of a city window a compose of the whole
 * view, 140 to 195 ms windowless, besides the window's own pixels */
static void csm_forget(void)
{
    PresentRect b;
    if (!g_csm.on) {
        return;
    }
    b.l = g_csm.ox;
    b.t = g_csm.oy;
    b.r = g_csm.ox + 5 * CSM_SQ;
    b.b = g_csm.oy + 5 * CSM_SQ;
    lr_add(&g_lr, &b, LOCAL_RAD);
    g_lpend = 1;
    if (ptrace_on) {
        ptrace_note("csmf", b.l, b.t, b.r, b.b);
    }
}

/* MODERN-47: 1 when exactly one of screen pixels (ax, ay) and (bx, by) lies in the city window's map box (g_csm, when
 * on; its 5 x 5 squares from (ox, oy)) */
static int csm_apart(int32_t ax, int32_t ay, int32_t bx, int32_t by)
{
    int ia;
    int ib;
    if (!g_csm.on) {
        return 0;
    }
    ia = ax >= g_csm.ox && ay >= g_csm.oy && ax < g_csm.ox + 5 * CSM_SQ && ay < g_csm.oy + 5 * CSM_SQ;
    ib = bx >= g_csm.ox && by >= g_csm.oy && bx < g_csm.ox + 5 * CSM_SQ && by < g_csm.oy + 5 * CSM_SQ;
    return ia != ib;
}

/* MODERN-47: 1 when screen pixel (sx, sy) lies in the city window's client (g_csw) */
static int csw_in(int32_t sx, int32_t sy)
{
    int i;
    for (i = 0; i < g_csw.vis.n; i++) {
        const W16Rect *r = &g_csw.vis.r[i];
        if (sx >= r->l && sx < r->r && sy >= r->t && sy < r->b) {
            return 1;
        }
    }
    return 0;
}

/* MODERN-47: g_csw's client forgotten locally (as csm_forget): fw_hide answers only inside it, and the near searches
 * (terrain_near, backdrop) of pixels near it read it at most LOCAL_RAD away */
static void csw_forget(void)
{
    int i;
    for (i = 0; i < g_csw.vis.n; i++) {
        PresentRect b;
        b.l = g_csw.vis.r[i].l;
        b.t = g_csw.vis.r[i].t;
        b.r = g_csw.vis.r[i].r;
        b.b = g_csw.vis.r[i].b;
        lr_add(&g_lr, &b, LOCAL_RAD);
        g_lpend = 1;
        if (ptrace_on) {
            ptrace_note("cswf", b.l, b.t, b.r, b.b);
        }
    }
}

/* MODERN-47: the pack's walls asset (its file pic200__city__city_walls) while a city window is open, else -1; a
 * change forgets the client */
static void fw_take(void)
{
    const PmodPack *pk = pmod_pack();
    int32_t ai = -1;
    int32_t i;
    for (i = 0; g_csw.on && pk != NULL && i < pk->nassets; i++) {
        const char *name = pmod_file_name(pk->assets[i].e.file);
        if (name != NULL && strstr(name, "__city__city_walls") != NULL) {
            ai = i;
            break;
        }
    }
    if (ai != g_fw_ai) {
        csw_forget();
        g_fw_ai = ai;
    }
}

static int fw_hide(const PmodPack *pk, int32_t sx, int32_t sy, uint32_t uw)
{
    const char *name;
    int32_t ai = -1;
    if (!g_csw.on || w16q_prov_kind(uw) != W16_PROV_PIC || !csw_in(sx, sy) ||
        asset_of(pk, pmod_pic(w16q_prov_pic_id(uw)), (int32_t)w16q_prov_pic_x(uw), (int32_t)w16q_prov_pic_y(uw),
                 &ai) == NULL ||
        ai < 0) {
        return 0;
    }
    name = pmod_file_name(pk->assets[ai].e.file);
    return name != NULL && strstr(name, "__unit__") != NULL;   /* round a unit's figure, not a city's walls */
}

/* MODERN-47: the word at the middle of the walls (asset ai) whose claim w lies at screen pixel (sx, sy): its corner
 * from the claim's place in the picture, at 1:1, or at 3/4 on the city window's map (g_csm: SetTileScale(3, 4); the
 * estimate within a few pixels, well inside the unit there) */
static uint32_t fw_mid(const PmodPack *pk, int32_t ai, uint32_t w, int32_t sx, int32_t sy)
{
    const PmodAsset *a = &pk->assets[ai];
    int32_t dx = (int32_t)w16q_prov_pic_x(w) - a->x;
    int32_t dy = (int32_t)w16q_prov_pic_y(w) - a->y;
    if (g_csm.on && sx >= g_csm.ox && sy >= g_csm.oy && sx < g_csm.ox + 5 * CSM_SQ && sy < g_csm.oy + 5 * CSM_SQ) {
        return word_at(sx - dx * 3 / 4 + a->w * 3 / 8, sy - dy * 3 / 4 + a->h * 3 / 8);
    }
    return word_at(sx - dx + a->w / 2, sy - dy + a->h / 2);
}

void pmod_test_csm(int on, int32_t ox, int32_t oy)
{
    csm_forget();                                   /* as csm_take: the old box and the new */
    csw_forget();
    memset(&g_csm, 0, sizeof g_csm);
    memset(&g_csw, 0, sizeof g_csw);
    g_csm.on = on != 0;
    g_csm.ox = ox;
    g_csm.oy = oy;
    if (on) {                                       /* MODERN-47: the client, 512 x 320, the box at (214, 44) in it */
        g_csw.on = 1;
        g_csw.vis.n = 1;
        g_csw.vis.r[0].l = (int16_t)(ox - CSM_X);
        g_csw.vis.r[0].t = (int16_t)(oy - CSM_Y);
        g_csw.vis.r[0].r = (int16_t)(ox - CSM_X + 512);
        g_csw.vis.r[0].b = (int16_t)(oy - CSM_Y + 320);
    }
    csm_forget();
    csw_forget();
    fw_take();
}

static void csm_take(void)
{
    int ok = 1;
    int on = 0;
    int32_t ox = 0;
    int32_t oy = 0;
    int32_t col = 0;
    int32_t row = 0;
    W16qRgn vis;
    memset(&vis, 0, sizeof vis);
    if (w16q_rd16(VA_CITY_SCREEN_ACTIVE, &ok) != 0u && w16q_rd16(VA_CITY_MAP_MODE, &ok) != 0u && ok) {
        vptr_t wp = (vptr_t)w16q_rd32(VA_CITY_SCREEN_WINDOW, &ok);
        uint16_t hwnd = ok && wp != 0u ? w16q_rd16(wp, &ok) : 0u;
        int32_t cx = 0;
        int32_t cy = 0;
        int16_t ci = (int16_t)w16q_rd16(VA_CURRENT_CITY, &ok);
        if (ok && ci >= 0 && ci < 128) {
            col = (int32_t)w16q_rd8(VA_CITY_RECORDS + 28u * (vptr_t)ci + 4u, &ok) - 2;
            row = (int32_t)w16q_rd8(VA_CITY_RECORDS + 28u * (vptr_t)ci + 5u, &ok) - 2;
        } else {
            ok = 0;
        }
        if (ok && hwnd != 0u && w16q_wnd_client_vis(hwnd, &cx, &cy, &vis) == 0 && vis.n > 0) {
            on = 1;
            ox = cx + CSM_X;
            oy = cy + CSM_Y;
        }
    }
    if (!on) {
        col = 0;
        row = 0;
        memset(&vis, 0, sizeof vis);
    }
    {
        /* MODERN-47: the city window's client whatever its map box shows (g_csw, fw_hide) */
        int wok = 1;
        int won = 0;
        W16qRgn wvis;
        memset(&wvis, 0, sizeof wvis);
        if (w16q_rd16(VA_CITY_SCREEN_ACTIVE, &wok) != 0u && wok) {
            vptr_t wp = (vptr_t)w16q_rd32(VA_CITY_SCREEN_WINDOW, &wok);
            uint16_t hwnd = wok && wp != 0u ? w16q_rd16(wp, &wok) : 0u;
            int32_t cx = 0;
            int32_t cy = 0;
            if (wok && hwnd != 0u && w16q_wnd_client_vis(hwnd, &cx, &cy, &wvis) == 0 && wvis.n > 0) {
                won = 1;
            }
        }
        if (!won) {
            memset(&wvis, 0, sizeof wvis);
        }
        if (won != g_csw.on || wvis.n != g_csw.vis.n ||
            memcmp(wvis.r, g_csw.vis.r, (size_t)wvis.n * sizeof wvis.r[0]) != 0) {
            csw_forget();                           /* the old client */
            g_csw.on = won;
            g_csw.vis = wvis;
            csw_forget();                           /* the new */
        }
        fw_take();
    }
    if (on != g_csm.on || ox != g_csm.ox || oy != g_csm.oy || col != g_csm.col || row != g_csm.row ||
        vis.n != g_csm.vis.n || memcmp(vis.r, g_csm.vis.r, (size_t)vis.n * sizeof vis.r[0]) != 0) {
        csm_forget();                               /* MODERN-45: the old box */
        g_csm.on = on;
        g_csm.ox = ox;
        g_csm.oy = oy;
        g_csm.col = col;
        g_csm.row = row;
        g_csm.vis = vis;
        csm_forget();                               /* MODERN-45: the new box */
    }
}

/* a screen pixel of the city window's map, at (u, v) / 65536 in it: its world pixel and that place in it (16 bits) */
static int csm_world(int32_t sx, int32_t sy, uint32_t u, uint32_t v, int64_t *wx, int64_t *wy, uint32_t *wu,
                     uint32_t *wv)
{
    int32_t lx = sx - g_csm.ox;
    int32_t ly = sy - g_csm.oy;
    int32_t dx;
    int32_t dy;
    int64_t X;
    int64_t Y;
    int i;
    if (!g_csm.on || g_ncity == 0 || lx < 0 || ly < 0 || lx >= 5 * CSM_SQ || ly >= 5 * CSM_SQ) {
        return 0;
    }
    dx = lx / CSM_SQ;
    dy = ly / CSM_SQ;
    if ((dx == 0 || dx == 4) && (dy == 0 || dy == 4)) {
        return 0;                           /* not in the city's radius: not drawn */
    }
    for (i = 0; i < g_csm.vis.n; i++) {
        const W16Rect *r = &g_csm.vis.r[i];
        if (sx >= r->l && sx < r->r && sy >= r->t && sy < r->b) {
            break;
        }
    }
    if (i == g_csm.vis.n) {
        return 0;
    }
    X = ((int64_t)(lx - CSM_SQ * dx) * 65536 + (int64_t)u) * 32 / CSM_SQ;   /* the square's pixels, 16.16 */
    Y = ((int64_t)(ly - CSM_SQ * dy) * 65536 + (int64_t)v) * 32 / CSM_SQ;
    *wx = 32 * ((int64_t)g_csm.col + dx) + (X >> 16);
    *wy = 32 * ((int64_t)g_csm.row + dy) + (Y >> 16);
    *wu = (uint32_t)(X & 0xFFFF);
    *wv = (uint32_t)(Y & 0xFFFF);
    return 1;
}

/* a screen pixel of the map window or of the city window's map, at (u, v) / 65536 in it: its world pixel, that place
 * in it (*wu, *wv) and the world pixels per screen pixel (*k) */
static int city_world(int32_t sx, int32_t sy, uint32_t u, uint32_t v, int64_t *wx, int64_t *wy, uint32_t *wu,
                      uint32_t *wv, double *k)
{
    if (screen_world(sx, sy, wx, wy)) {
        *wu = u;
        *wv = v;
        *k = 1.0;
        return 1;
    }
    *k = 32.0 / CSM_SQ;
    return csm_world(sx, sy, u, v, wx, wy, wu, wv);
}

/* ---- MODERN-50: the city window's map box at 3/4 (see the declarations) ---- */
/* screen pixel (sx, sy) lies on a square the box draws (not its corners), in the window's visible part */
static int csm_on_square(int32_t sx, int32_t sy)
{
    int32_t lx = sx - g_csm.ox;
    int32_t ly = sy - g_csm.oy;
    int32_t dx;
    int32_t dy;
    int i;
    if (!g_csm.on || lx < 0 || ly < 0 || lx >= 5 * CSM_SQ || ly >= 5 * CSM_SQ) {
        return 0;
    }
    dx = lx / CSM_SQ;
    dy = ly / CSM_SQ;
    if ((dx == 0 || dx == 4) && (dy == 0 || dy == 4)) {
        return 0;
    }
    for (i = 0; i < g_csm.vis.n; i++) {
        const W16Rect *r = &g_csm.vis.r[i];
        if (sx >= r->l && sx < r->r && sy >= r->t && sy < r->b) {
            return 1;
        }
    }
    return 0;
}

/* asset a is one of the city screen's icons (pic200's icon rectangles: drawn at 1:1, over the box too) */
static int asset_icon(const PmodAsset *a)
{
    const char *name = pmod_file_name(a->e.file);
    return name != NULL && strstr(name, "__icon__") != NULL;
}

static int csm_scaled(const PmodAsset *a, int32_t sx, int32_t sy)
{
    return csm_on_square(sx, sy) && !asset_icon(a);
}

/* the box square's terrain under p (the snapshot's bare key, as city_base and sq_terrain): 1 with *c */
static int csm_terrain(const Px *p, uint32_t *c)
{
    const PmodPack *pk = pmod_pack();
    int64_t wx;
    int64_t wy;
    int64_t col;
    int32_t row;
    uint32_t wu;
    uint32_t wv;
    uint64_t next = UINT64_MAX;
    int i;
    if (!g_sq_valid || pk == NULL || pk->terrain.sheet < 0 ||
        !csm_world(p->sx, p->sy, p->u, p->v, &wx, &wy, &wu, &wv) || wy < 0 || wy >= 1600) {
        return 0;
    }
    col = wx >= 0 ? wx / 32 : -((-wx + 31) / 32);
    row = (int32_t)(wy / 32);
    i = (int)(((col % 80) + 80) % 80) * 50 + row;
    if (!terrain_art(g_sq_key[i], g_sq_ter[i], (double)(wx - 32 * col) + (double)wu / 65536.0,
                     (double)(wy - 32 * (int64_t)row) + (double)wv / 65536.0, p->fpx * 32.0 / CSM_SQ,
                     p->fpy * 32.0 / CSM_SQ, c, &next)) {
        return 0;
    }
    *c &= 0xFFFFFFu;
    if (next != UINT64_MAX) {
        anim_note(p->hx, p->hy, next);      /* composed again with the terrain's frames */
    }
    return 1;
}

/* a translucent icon claim w at p over a square of the box: the square's terrain and every instance over the pixel
 * but the icon's own (the square's pictures at 3/4: its railroad, its city, its unit; the icons below it) */
static int csm_under(const PmodPack *pk, uint32_t w, const Px *p, uint32_t *under)
{
    const PmodAsset *a;
    int32_t ai = -1;
    int32_t top_k;
    uint32_t c;
    if (!csm_on_square(p->sx, p->sy) ||
        (a = asset_of(pk, pmod_pic(w16q_prov_pic_id(w)), (int32_t)w16q_prov_pic_x(w), (int32_t)w16q_prov_pic_y(w),
                      &ai)) == NULL ||
        a->w == 0 || !asset_icon(a) || !csm_terrain(p, &c)) {
        return 0;
    }
    g_px_far = 1;                           /* MODERN-22: it read the square's other words (csq_build) */
    reach_at(p->sx, p->sy, 33);
    top_k = inst_index(pk, w, p);
    (void)cover_at_x(pk, p, &c, top_k, -1, NULL);
    *under = c;
    return 1;
}

/* cover_build's: each square of the box, its tile's placements (PmodTile.place: the pictures RenderTileFromKey's tile
 * kept, the square's railroad, road, irrigation, mine, coast pieces) as instances at 3/4, as claims of them would
 * make them (cover_take; the same instance found from a claim is the same entry) */
static void csq_build(const PmodPack *pk)
{
    int dx;
    int dy;
    if (!g_csm.on || M.top == NULL) {
        return;
    }
    for (dy = 0; dy < 5; dy++) {
        for (dx = 0; dx < 5; dx++) {
            int32_t qx = g_csm.ox + CSM_SQ * dx;
            int32_t qy = g_csm.oy + CSM_SQ * dy;
            uint32_t id = 0u;
            const PmodTile *t;
            int32_t x;
            int32_t y;
            int pl;
            int k;
            if (!csm_on_square(qx + CSM_SQ / 2, qy + CSM_SQ / 2)) {
                continue;
            }
            for (pl = 0; pl < 2 && id == 0u; pl++) {
                const uint32_t *plane = pl == 0 ? M.top : M.below;
                for (y = qy; plane != NULL && id == 0u && y < qy + CSM_SQ; y++) {
                    for (x = qx; id == 0u && x < qx + CSM_SQ; x++) {
                        uint32_t tw;
                        if (x < 0 || y < 0 || x >= M.w || y >= M.h) {
                            continue;
                        }
                        tw = plane[(size_t)y * (size_t)M.w + (size_t)x];
                        if (w16q_prov_kind(tw) == W16_PROV_TILE && (t = pmod_tile(w16q_prov_tile_dict(tw))) != NULL &&
                            t->bare_ok) {
                            id = w16q_prov_tile_dict(tw);
                        }
                    }
                }
            }
            t = id != 0u ? pmod_tile(id) : NULL;
            for (k = 0; t != NULL && k < (int)t->nplace; k++) {
                const PmodPlace *pp = &t->place[k];
                const PmodAsset *a;
                int32_t ai = -1;
                int32_t last = -1;
                int32_t ax;
                int32_t ay;
                CvClaim c;
                a = asset_of(pk, pmod_pic(pp->pic), (int32_t)pp->u + pp->dx, (int32_t)pp->v + pp->dy, &ai);
                if (a == NULL || a->w == 0) {
                    continue;
                }
                ax = a->x - pp->dx;             /* the asset's corner in the square's 32 pixels */
                ay = a->y - pp->dy;
                memset(&c, 0, sizeof c);
                c.sx = qx + CSM_SQ / 2;         /* the instance's window: the square's */
                c.sy = qy + CSM_SQ / 2;
                c.ai = ai;
                c.stx = 4;
                c.sty = 4;
                c.sdx = 3;
                c.sdy = 3;
                c.ox = qx + (ax >= 0 ? (3 * ax + 3) / 4 : -((-3 * ax + 3) / 4));
                c.oy = qy + (ay >= 0 ? (3 * ay + 3) / 4 : -((-3 * ay + 3) / 4));
                cover_take(pk, 0, &c, &last);
            }
        }
    }
}

/* the square's Modern terrain at its pixel (tu, tv) + (u, v) / 65536 */
static int city_base(int i, int32_t tu, int32_t tv, uint32_t u, uint32_t v, double fx, double fy, uint32_t *rgb)
{
    uint64_t next = UINT64_MAX;
    const PmodPack *pk = pmod_pack();
    if (!g_sq_valid || pk == NULL || pk->terrain.sheet < 0 ||
        !terrain_art(g_sq_key[i], g_sq_ter[i], (double)tu + (double)u / 65536.0, (double)tv + (double)v / 65536.0, fx,
                     fy, rgb, &next)) {
        return 0;
    }
    *rgb &= 0xFFFFFFu;
    if (next != UINT64_MAX) {
        g_px_time = 1;                      /* animated terrain: the memo does not keep it */
    }
    return 1;
}

/* the owner's tribe colour (its light colour, g_civLightColor), lifted (pmod_city_ink) */
static uint32_t city_ink(int owner)
{
    uint8_t ix = pmap_res.light[owner & 7];
    pal_note(ix);
    return pmod_city_ink(((uint32_t)M.rgb[3 * ix] << 16) | ((uint32_t)M.rgb[3 * ix + 1] << 8) | M.rgb[3 * ix + 2]);
}

/* the owner of the city whose label's text holds world pixel (wx, wy) (its row below the city, its span centred under
 * the square: mw_label), the nearest centre when two overlap; -1 for none */
static int label_owner(int64_t wx, int64_t wy)
{
    int64_t c0;
    int32_t row;
    int32_t off;
    int dc;
    int best = -1;
    int64_t bd = 0;
    if (g_cq == NULL || g_ncity == 0 || wy < 32 || wy >= 1600 + 32) {
        return -1;
    }
    row = (int32_t)((wy - 32) / 32);
    if (row < 0 || row >= 50) {
        return -1;
    }
    off = (int32_t)(wy - 32 * (int64_t)row);
    c0 = wx >= 0 ? wx / 32 : -((-wx + 31) / 32);
    for (dc = -6; dc <= 6; dc++) {
        int64_t col = c0 + dc;
        const CitySq *q = &g_cq[(int)(((col % 80) + 80) % 80) * 50 + row];
        int64_t d = wx - (col * 32 + 16);
        d = d < 0 ? -d : d;
        if (q->owner < 0 || q->lw <= 0 || off < q->lt - 1 || off > q->lt + q->lh || d > q->lw / 2 + 2) {
            continue;
        }
        if (best < 0 || d < bd) {
            best = q->owner;
            bd = d;
        }
    }
    return best;
}

/* palette index ix is the names' yellow (DrawTextInRect's ega 14; the world canvas's physical index) */
static int label_index(uint8_t ix)
{
    const PmapWinRes *r = &pmap_res;
    return r->ok && r->ega[14] != r->phys_black && (ix == r->ega[14] || ix == r->phys[r->ega[14]]);
}

static int label_ink(int32_t sx, int32_t sy, uint8_t ix, uint32_t *rgb)
{
    int64_t wx;
    int64_t wy;
    int owner;
    if (g_ncity == 0 || !label_index(ix) || !screen_world(sx, sy, &wx, &wy) || (owner = label_owner(wx, wy)) < 0) {
        return 0;
    }
    *rgb = city_ink(owner);
    return 1;
}

/* MODERN-51 (the user's report of 2026-11-13: "Still missing city name on gameplay maps"): the core names at most 32
 * cities of its view (CollectVisibleCityLabels 1208:1DD7: g_cityLabelCount < 0x20, column by column from the view's
 * left, every row of the view): a view of the whole world's width (a large window) gives its first 32 cities of the
 * western columns, all rows, their names and no other's; the Windows graphics lose the same names.  Modern draws every
 * known city's name (cq_build's cities, mw_city_marker's rule) from its own raster (lab_take: mw_label, the same box,
 * font, yellow and shadow as the core's): in the zoom layer always (map_city_b: the same raster as the core's), on the
 * screen where the core drew no name of that city (lab_scan: none of its label's yellow GLYPH words in the mirror),
 * the raster's pixels in the tribe's colour and its black shadow */
static uint8_t g_labcore[SQ];               /* per square: the core drew its city's name on the screen (lab_scan) */

/* the square index of the city whose label holds world pixel (wx, wy) (label_owner's rule), -1 none */
static int label_city(int64_t wx, int64_t wy)
{
    int64_t c0;
    int32_t row;
    int32_t off;
    int dc;
    int best = -1;
    int64_t bd = 0;
    if (g_cq == NULL || g_ncity == 0 || wy < 32 || wy >= 1600 + 32) {
        return -1;
    }
    row = (int32_t)((wy - 32) / 32);
    if (row < 0 || row >= 50) {
        return -1;
    }
    off = (int32_t)(wy - 32 * (int64_t)row);
    c0 = wx >= 0 ? wx / 32 : -((-wx + 31) / 32);
    for (dc = -6; dc <= 6; dc++) {
        int64_t col = c0 + dc;
        int i = (int)(((col % 80) + 80) % 80) * 50 + row;
        const CitySq *q = &g_cq[i];
        int64_t d = wx - (col * 32 + 16);
        d = d < 0 ? -d : d;
        if (q->owner < 0 || q->lw <= 0 || off < q->lt - 1 || off > q->lt + q->lh || d > q->lw / 2 + 2) {
            continue;
        }
        if (best < 0 || d < bd) {
            best = i;
            bd = d;
        }
    }
    return best;
}

/* the name's raster of the city at square index i (mw_label's: its 300 x LAB_H box, the box's corner at (0, 0)),
 * made when its name changes (cq_build, lab_take) */
#define LAB_W 300
#define LAB_H 24
typedef struct LabRas {
    char name[33];
    uint8_t bg;                     /* the raster's background value (neither the yellow nor the shadow's) */
    uint8_t px[LAB_W * LAB_H];
    /* MODERN-55: the raster's glyph words (mw_label_words: the text's and its shadow's GLYPH words, NONE elsewhere)
     * and per pixel 1 when a glyph word lies within one pixel (lab_zone: where the Modern glyphs may draw) */
    uint32_t pw[LAB_W * LAB_H];
    uint8_t nz[LAB_W * LAB_H];
} LabRas;
static LabRas *g_labras[SQ];

static void lab_take(int i, const char *name)
{
    const PmapWinRes *r = &pmap_res;
    LabRas *l = g_labras[i];
    W16Surf d;
    W16Rect clip;
    uint8_t y;
    if (!r->ok || r->mono) {
        return;
    }
    if (l == NULL) {
        l = (LabRas *)host_alloc(sizeof *l);
        if (l == NULL) {
            return;
        }
        memset(l, 0, sizeof *l);
        g_labras[i] = l;
    } else if (strncmp(l->name, name, 32) == 0 && l->name[0] != '\0') {
        return;
    }
    strncpy(l->name, name, 32);
    l->name[32] = '\0';
    y = r->phys[r->ega[14]];
    l->bg = (uint8_t)(y + 1u);
    if (l->bg == r->phys[0]) {
        l->bg = (uint8_t)(y + 2u);
    }
    memset(l->px, l->bg, sizeof l->px);
    memset(l->pw, 0, sizeof l->pw);         /* MODERN-55 */
    memset(l->nz, 0, sizeof l->nz);
    memset(&d, 0, sizeof d);
    d.px = l->px;
    d.w = LAB_W;
    d.h = LAB_H;
    d.stride = LAB_W;
    clip.l = 0;
    clip.t = 0;
    clip.r = LAB_W;
    clip.b = LAB_H;
    mw_label_words(l->name, 134, -32, &d, &clip, l->pw);   /* the box at (sx - 134, sy + 32): (0, 0) */
    {
        int32_t x;
        int32_t yy;
        for (yy = 0; yy < LAB_H; yy++) {     /* MODERN-55: lab_zone's pixels */
            for (x = 0; x < LAB_W; x++) {
                int32_t dx;
                int32_t dy;
                if (w16q_prov_kind(l->pw[yy * LAB_W + x]) != W16_PROV_GLYPH) {
                    continue;
                }
                for (dy = -1; dy <= 1; dy++) {
                    for (dx = -1; dx <= 1; dx++) {
                        if (x + dx >= 0 && x + dx < LAB_W && yy + dy >= 0 && yy + dy < LAB_H) {
                            l->nz[(yy + dy) * LAB_W + x + dx] = 1u;
                        }
                    }
                }
            }
        }
    }
}

/* the name's colour at world pixel (wx, wy) (the city: square index i, its label_city), 1 when a name's pixel */
static int lab_px(int64_t wx, int64_t wy, int i, uint32_t *rgb)
{
    const PmapWinRes *r = &pmap_res;
    const LabRas *l;
    int64_t col;
    int64_t lx;
    int64_t ly;
    uint8_t v;
    if (i < 0 || (l = g_labras[i]) == NULL || l->name[0] == '\0') {
        return 0;
    }
    col = i / 50;
    lx = wx - (col * 32 - 134);
    lx = ((lx % PMAP_WORLD_W) + PMAP_WORLD_W) % PMAP_WORLD_W;
    ly = wy - ((int64_t)(i % 50) * 32 + 32);
    if (lx >= LAB_W || ly < 0 || ly >= LAB_H) {
        return 0;
    }
    v = l->px[ly * LAB_W + lx];
    if (v == r->phys[r->ega[14]]) {
        *rgb = city_ink(g_cq[i].owner);
        return 1;
    }
    if (v == r->phys[0]) {
        *rgb = 0x000000u;                   /* its shadow (mw_label: black, one pixel down and right) */
        return 1;
    }
    return 0;
}

/* world pixel (wx, wy) may lie on a name (its row has a label below a city) */
static int lab_maybe(int64_t wx, int64_t wy)
{
    int32_t row;
    (void)wx;
    if (g_cq == NULL || g_ncity == 0 || wy < 32 || wy >= 1600 + 32) {
        return 0;
    }
    row = (int32_t)((wy - 32) / 32);
    return row >= 0 && row < 50 && g_lab_row[row] != 0u;
}

/* the cities of the view whose name the core drew on the screen: a yellow GLYPH word along their label's rows */
static void lab_scan(void)
{
    const PmapMap *m = &pmap_g.map;
    const PmapView *v = &pmap_g.view;
    int i;
    memset(g_labcore, 0, sizeof g_labcore);
    g_lab_any = 0;                              /* MODERN-55 */
    if (g_cq == NULL || g_ncity == 0 || M.top == NULL || !pmap_g.ready || m->hwnd == 0u || !m->shown || m->iconic) {
        return;
    }
    for (i = 0; i < SQ; i++) {
        const CitySq *q = &g_cq[i];
        int k;
        if (q->owner < 0 || q->lw <= 0) {
            continue;
        }
        for (k = -1; k <= 1 && !g_labcore[i]; k++) {
            int64_t cx = (int64_t)(i / 50) * 32 + 16 + (int64_t)k * PMAP_WORLD_W;
            int64_t y0 = (int64_t)(i % 50) * 32 + q->lt;
            int64_t wy;
            for (wy = y0; wy < y0 + q->lh && !g_labcore[i]; wy++) {
                int64_t wx;
                int32_t sy = m->cy + (int32_t)(wy - v->yv);
                if (wy < (int64_t)v->yv || wy >= (int64_t)v->yv + v->ch || sy < 0 || sy >= M.h) {
                    continue;
                }
                for (wx = cx - q->lw / 2; wx < cx + q->lw / 2 + 1; wx++) {
                    int32_t sx = m->cx + (int32_t)(wx - v->xv);
                    size_t si;
                    if (wx < (int64_t)v->xv || wx >= (int64_t)v->xv + v->cw || sx < 0 || sx >= M.w) {
                        continue;
                    }
                    si = (size_t)sy * (size_t)M.w + (size_t)sx;
                    if (w16q_prov_kind(M.top[si]) == W16_PROV_GLYPH && label_index(M.idx[si])) {
                        g_labcore[i] = 1;
                        break;
                    }
                }
            }
        }
    }
    for (i = 0; i < SQ && !g_lab_any; i++) {    /* MODERN-55: lab_zone has a name to look for */
        g_lab_any = g_cq[i].owner >= 0 && g_cq[i].lw > 0 && !g_labcore[i] && g_labras[i] != NULL;
    }
}

/* MODERN-51's map_label (a name the core did not draw, the raster's pixels on the screen) gave way to MODERN-55's
 * lab_zone and lab_ink */
/* MODERN-55 (the lead's open item of 2026-11-13: at zoom 0 the names Modern adds showed the classic raster font): the
 * names the core drew on the screen are GLYPH words, drawn in the pack's face (glyph_px, glyph_stack); a name the core
 * did not draw (MODERN-51) had only its raster's pixels (map_label, lab_px).  Now its glyph words (lab_take's pw) are
 * drawn as glyph_stack draws the core's over the map: each glyph instance within a pixel (the darker first: the
 * shadow), the shadow black, the text in the tribe's colour (city_ink, as label_ink), the pack glyph's ink over the
 * map pixel the compose made (compose_rows' last step, so a memo's or a terrain step's pixel gets it too).
 * lab_zone: 1 when screen pixel (sx, sy) (its word w, a map claim) lies within a pixel of such a name's glyph, with the
 * city's square index *ci and the raster's pixel (*lx, *ly) */
static int lab_zone(int32_t sx, int32_t sy, uint32_t w, int *ci, int32_t *lx, int32_t *ly)
{
    int64_t wx;
    int64_t wy;
    int64_t x;
    int64_t y;
    int i;
    const LabRas *l;
    uint32_t k = w16q_prov_kind(w);
    if (g_ncity == 0 || (k != W16_PROV_TILE && k != W16_PROV_PIC) || !screen_world(sx, sy, &wx, &wy) ||
        !lab_maybe(wx, wy) || (i = label_city(wx, wy)) < 0 || g_labcore[i] || (l = g_labras[i]) == NULL ||
        l->name[0] == '\0') {
        return 0;
    }
    x = wx - ((int64_t)(i / 50) * 32 - 134);
    x = ((x % PMAP_WORLD_W) + PMAP_WORLD_W) % PMAP_WORLD_W;
    y = wy - ((int64_t)(i % 50) * 32 + 32);
    if (x >= LAB_W || y < 0 || y >= LAB_H || !l->nz[y * LAB_W + x]) {
        return 0;
    }
    *ci = i;
    *lx = (int32_t)x;
    *ly = (int32_t)y;
    return 1;
}

static uint32_t lab_ink(const PmodPack *pk, int ci, int32_t lx, int32_t ly, uint32_t u, uint32_t v, double fp,
                        uint32_t base)
{
    static const int8_t d[9][2] = {{0, 0}, {-1, 0}, {1, 0}, {0, -1}, {0, 1}, {-1, -1}, {1, -1}, {-1, 1}, {1, 1}};
    const PmapWinRes *r = &pmap_res;
    const LabRas *l = g_labras[ci];
    struct {
        uint32_t w;
        int32_t ox, oy;
        uint32_t text;
    } g[9];
    int n = 0;
    int i;
    uint32_t cur = base;
    if (l == NULL || pk == NULL || pk->nglyphs <= 0) {
        return base;
    }
    for (i = 0; i < 9; i++) {
        int32_t x = lx + d[i][0];
        int32_t y = ly + d[i][1];
        uint32_t w;
        int32_t ox;
        int32_t oy;
        int j;
        if (x < 0 || y < 0 || x >= LAB_W || y >= LAB_H) {
            continue;
        }
        w = l->pw[y * LAB_W + x];
        if (w16q_prov_kind(w) != W16_PROV_GLYPH) {
            continue;
        }
        ox = x - (int32_t)w16q_prov_glyph_x(w);
        oy = y - (int32_t)w16q_prov_glyph_y(w);
        for (j = 0; j < n; j++) {
            if (g[j].ox == ox && g[j].oy == oy && w16q_prov_glyph_face(g[j].w) == w16q_prov_glyph_face(w) &&
                w16q_prov_glyph_char(g[j].w) == w16q_prov_glyph_char(w)) {
                break;
            }
        }
        if (j < n) {
            continue;
        }
        g[n].w = w;
        g[n].ox = ox;
        g[n].oy = oy;
        /* the text's yellow, else its black shadow (mw_label: the shadow a pixel down and right, drawn first) */
        g[n].text = l->px[y * LAB_W + x] == r->phys[r->ega[14]] ? city_ink(g_cq[ci].owner) : 0x000000u;
        n++;
    }
    for (i = 1; i < n; i++) {               /* the darker first (glyph_stack's order, stable): the shadow first */
        int j;
        for (j = i; j > 0 && luma(g[j - 1].text) > luma(g[j].text); j--) {
            uint32_t tw = g[j].w;
            int32_t tx = g[j].ox;
            int32_t ty = g[j].oy;
            uint32_t tt = g[j].text;
            g[j].w = g[j - 1].w;
            g[j].ox = g[j - 1].ox;
            g[j].oy = g[j - 1].oy;
            g[j].text = g[j - 1].text;
            g[j - 1].w = tw;
            g[j - 1].ox = tx;
            g[j - 1].oy = ty;
            g[j - 1].text = tt;
        }
    }
    for (i = 0; i < n; i++) {
        uint32_t a;
        double gx = (double)(lx - g[i].ox) + (double)u / 65536.0;
        double gy = (double)(ly - g[i].oy) + (double)v / 65536.0;
        if (pmod_ui_glyph(pk, g[i].w, gx, gy, fp, &a) && (a >> 24) != 0u) {
            cur = mix(cur, ink(g[i].text, a), a >> 24);
        }
    }
    return cur & 0xFFFFFFu;
}

static int city_in(const Px *p)
{
    int64_t wx;
    int64_t wy;
    int32_t tu;
    int32_t tv;
    uint32_t wu;
    uint32_t wv;
    double k;
    return g_ncity > 0 && city_world(p->sx, p->sy, p->u, p->v, &wx, &wy, &wu, &wv, &k) &&
           city_sq(wx, wy, &tu, &tv, NULL) != NULL;
}

/* MODERN-50: special_split at screen pixel p (the map's or the city map box's square under it) */
static int screen_special(const Px *p, uint32_t with, uint32_t *base, uint32_t *sp)
{
    int64_t wx;
    int64_t wy;
    int64_t col;
    int32_t row;
    uint32_t wu;
    uint32_t wv;
    uint64_t nx;
    double k;
    int i;
    if (!g_sq_valid || !city_world(p->sx, p->sy, p->u, p->v, &wx, &wy, &wu, &wv, &k) || wy < 0 || wy >= 1600) {
        return 0;
    }
    col = wx >= 0 ? wx / 32 : -((-wx + 31) / 32);
    row = (int32_t)(wy / 32);
    i = (int)(((col % 80) + 80) % 80) * 50 + row;
    if (!special_split(g_sq_key[i], g_sq_ter[i], (double)(wx - 32 * col) + (double)wu / 65536.0,
                       (double)(wy - 32 * (int64_t)row) + (double)wv / 65536.0, p->fpx * k, p->fpy * k, with, base, sp,
                       &nx)) {
        return 0;
    }
    if (nx != UINT64_MAX) {
        anim_note(p->hx, p->hy, nx);
    }
    return 1;
}

static int city_under_at(int32_t sx, int32_t sy, const Px *p, uint32_t *rgb)
{
    int64_t wx;
    int64_t wy;
    int32_t tu;
    int32_t tv;
    uint32_t wu;
    uint32_t wv;
    double k;
    int i;
    int self = sx == p->sx && sy == p->sy;
    if (g_ncity == 0 ||
        !city_world(sx, sy, self ? p->u : 32768u, self ? p->v : 32768u, &wx, &wy, &wu, &wv, &k) ||
        city_sq(wx, wy, &tu, &tv, &i) == NULL) {
        return 0;
    }
    if (!city_base(i, tu, tv, wu, wv, p->fpx * k, p->fpy * k, rgb)) {
        return 0;
    }
    {
        /* MODERN-51: the square's roads and railroads (crd_build's pieces, the neighbours' margins) over its terrain */
        const PmodPack *pk = pmod_pack();
        Px q = *p;
        int n0 = g_cv_n;
        int a0 = g_cv_anim;
        int b0 = g_cv_blend;
        uint32_t r0 = g_cv_art;
        int sp0 = g_sp_post;
        uint32_t sa0 = g_sp_art;
        if (pk != NULL) {
            q.sx = sx;
            q.sy = sy;
            if (!self) {
                q.u = 32768u;
                q.v = 32768u;
            }
            g_cv_low = 1;
            (void)cover_at(pk, &q, rgb);
            g_cv_low = 0;
            *rgb &= 0xFFFFFFu;
        }
        g_cv_n = n0;
        g_cv_anim = a0;
        g_cv_blend = b0;
        g_cv_art = r0;
        g_sp_post = sp0;
        g_sp_art = sa0;
    }
    return 1;
}

/* the size number over c at screen pixel p (square pixel (tu, tv)): the core's black digits (GLYPH words inside the
 * number's box, two pixels around) in the tribe's colour, with a dark outline one logical pixel wide */
static uint32_t city_digits(const PmodPack *pk, const Px *p, const CitySq *q, int32_t tu, int32_t tv, uint32_t c)
{
    int32_t ox[6];
    int32_t oy[6];
    uint32_t ow[6];
    int n = 0;
    int dx;
    int dy;
    int j;
    uint32_t A = 0u;
    uint32_t O = 0u;
    for (dy = -2; dy <= 2; dy++) {
        for (dx = -2; dx <= 2; dx++) {
            int32_t x = p->sx + dx;
            int32_t y = p->sy + dy;
            uint32_t gw = word_at(x, y);
            uint8_t gix;
            int32_t cx0;
            int32_t cy0;
            int k;
            if (w16q_prov_kind(gw) != W16_PROV_GLYPH || tu + dx < q->dl || tu + dx >= q->dr || tv + dy < q->dt ||
                tv + dy >= q->db) {
                continue;
            }
            gix = M.idx[(size_t)y * (size_t)M.w + (size_t)x];
            if (luma(((uint32_t)M.rgb[3 * gix] << 16) | ((uint32_t)M.rgb[3 * gix + 1] << 8) | M.rgb[3 * gix + 2]) >
                64u) {
                continue;                   /* the number is black */
            }
            cx0 = x - (int32_t)w16q_prov_glyph_x(gw);
            cy0 = y - (int32_t)w16q_prov_glyph_y(gw);
            for (k = 0; k < n && (ox[k] != cx0 || oy[k] != cy0); k++) {
            }
            if (k == n && n < 6) {
                ox[n] = cx0;
                oy[n] = cy0;
                ow[n] = gw;
                n++;
            }
        }
    }
    for (j = 0; j < n; j++) {
        double gx = (double)(p->sx - ox[j]) + (double)p->u / 65536.0;
        double gy = (double)(p->sy - oy[j]) + (double)p->v / 65536.0;
        uint32_t a = 0u;
        int ex;
        int ey;
        if (pmod_ui_glyph(pk, ow[j], gx, gy, p->fpx, &a) && (a >> 24) > A) {
            A = a >> 24;
        }
        for (ey = -1; ey <= 1; ey++) {
            for (ex = -1; ex <= 1; ex++) {
                if ((ex != 0 || ey != 0) && pmod_ui_glyph(pk, ow[j], gx + ex, gy + ey, p->fpx, &a) && (a >> 24) > O) {
                    O = a >> 24;
                }
            }
        }
    }
    if (A == 0u && O == 0u) {
        return c;
    }
    c = mix(c, CITY_DARK, O * 220u / 255u);
    return mix(c, city_ink(q->owner), A);
}

static int city_screen(const PmodPack *pk, uint32_t w, const Px *p, uint32_t *out)
{
    int64_t wx;
    int64_t wy;
    int32_t tu;
    int32_t tv;
    int i;
    int zone;
    uint32_t k = w16q_prov_kind(w);
    uint32_t c;
    uint32_t wu;
    uint32_t wv;
    double sc;
    const CitySq *q;
    int t0 = g_px_time;
    int u0 = pmod_time_used;
    int tb;
    int t1;
    int u1;
    if (!city_world(p->sx, p->sy, p->u, p->v, &wx, &wy, &wu, &wv, &sc) ||
        (q = city_sq(wx, wy, &tu, &tv, &i)) == NULL) {
        return 0;
    }
    /* the size number: the map's (the city window's map draws none) */
    zone = sc == 1.0 && q->digits && tu >= q->dl - 2 && tu < q->dr + 2 && tv >= q->dt - 2 && tv < q->db + 2;
    if (k == W16_PROV_TILE || k == W16_PROV_CHROME || ((k == W16_PROV_PIC || k == W16_PROV_GLYPH) && !zone) ||
        !city_base(i, tu, tv, wu, wv, p->fpx * sc, p->fpy * sc, &c)) {
        return 0;                           /* the usual rules (a claim's under: stack_under, the terrain here) */
    }
    /* MODERN-22: the square's terrain read the time (animated terrain: the pixel is not kept); where the city's art
     * covers it wholly the pixel does not show it.  Each step below is monotone in the colour under it, so the pixel is
     * the same over every terrain colour when it is the same over black and over white. */
    t1 = g_px_time;
    u1 = pmod_time_used;
    tb = (t1 && !t0) || (u1 && !u0);
    if (tb) {
        g_px_time = t0;
        pmod_time_used = u0;
    }
    if (k == W16_PROV_PIC || k == W16_PROV_GLYPH) {
        uint32_t aw = k == W16_PROV_PIC ? w
                      : (M.below != NULL ? M.below[(size_t)p->sy * (size_t)M.w + (size_t)p->sx] : W16_PROV_NONE);
        g_cv_low = 1;
        (void)cover_at(pk, p, &c);          /* MODERN-51: the square's roads and railroads under the city's art */
        g_cv_low = 0;
        if (w16q_prov_kind(aw) == W16_PROV_PIC) {
            Px q2 = *p;
            int ok = 0;
            int bl = PMOD_BLEND_NORMAL;
            uint32_t a;
            if (k == W16_PROV_GLYPH) {
                q2.subst = 0;
                g_step_below = 1;
            }
            a = art_of(pk, aw, &q2, &ok, &bl);
            g_step_below = 0;
            if (ok) {
                if (tb && (over(a, 0u, bl) & 0xFFFFFFu) == (over(a, 0xFFFFFFu, bl) & 0xFFFFFFu)) {
                    tb = 0;
                }
                c = over(a, c, bl) & 0xFFFFFFu;
            }
        }
    } else {
        (void)cover_at(pk, p, &c);          /* the city's art where it covers its rectangle */
        if (tb) {
            uint32_t lo = 0u;
            uint32_t hi = 0xFFFFFFu;
            (void)cover_at(pk, p, &lo);
            (void)cover_at(pk, p, &hi);
            tb = (lo & 0xFFFFFFu) != (hi & 0xFFFFFFu);
        }
    }
    if (tb) {
        g_px_time |= t1;                    /* it shows the terrain: as city_base noted */
        pmod_time_used |= u1;
    }
    if (zone) {
        c = city_digits(pk, p, q, tu, tv, c);
    }
    *out = c & 0xFFFFFFu;
    return 1;
}

/* the zoom layer: a black digit of the size number at square pixel (tu, tv) (a classic pixel: not a sprite's claim) */
static int map_digit(const CitySq *q, int32_t tu, int32_t tv, int64_t wx, int64_t wy, PmodWorldAt at)
{
    uint32_t w;
    uint8_t ix;
    if (tu < q->dl || tu >= q->dr || tv < q->dt || tv >= q->db || !at(wx, wy, &w, &ix) ||
        w16q_prov_kind(w) == W16_PROV_PIC) {
        return 0;
    }
    return luma(((uint32_t)M.rgb[3 * ix] << 16) | ((uint32_t)M.rgb[3 * ix + 1] << 8) | M.rgb[3 * ix + 2]) <= 64u;
}

static int map_city_b(uint32_t word, uint8_t index, int64_t wx, int64_t wy, uint32_t u, uint32_t v, double fp,
                      PmodWorldAt at, uint32_t *rgb)
{
    int32_t tu;
    int32_t tv;
    int i;
    int owner;
    uint32_t k = w16q_prov_kind(word);
    uint32_t c;
    const CitySq *q;
    if (!pmod_map_on() || g_ncity == 0) {
        return 0;
    }
    q = city_sq(wx, wy, &tu, &tv, &i);
    if (q != NULL) {
        int zone = q->digits && tu >= q->dl - 1 && tu < q->dr + 1 && tv >= q->dt - 1 && tv < q->db + 1;
        uint32_t a;
        if ((k == W16_PROV_PIC && !zone) || k == W16_PROV_TILE || !city_base(i, tu, tv, u, v, fp, fp, &c)) {
            return 0;
        }
        if (k == W16_PROV_PIC) {
            if (at != NULL) {
                g_mc_low = 1;                   /* MODERN-51: the square's roads and railroads under the city's art */
                if (pmod_map_cover(wx, wy, u, v, fp, at, c, &a)) {
                    c = a;
                }
                g_mc_low = 0;
            }
            if (pmod_map_sprite(word, index, wx, wy, at, u, v, fp, c, &a)) {
                c = a;
            }
        } else if (at != NULL && pmod_map_cover(wx, wy, u, v, fp, at, c, &a)) {
            c = a;
        }
        if (zone && at != NULL) {
            if (map_digit(q, tu, tv, wx, wy, at)) {
                c = city_ink(q->owner);
            } else {
                int dx;
                int dy;
                int hit = 0;
                for (dy = -1; dy <= 1 && !hit; dy++) {
                    for (dx = -1; dx <= 1 && !hit; dx++) {
                        hit = (dx != 0 || dy != 0) && map_digit(q, tu + dx, tv + dy, wx + dx, wy + dy, at);
                    }
                }
                if (hit) {
                    c = mix(c, CITY_DARK, 220u);
                }
            }
        }
        *rgb = c & 0xFFFFFFu;
        return 1;
    }
    if (k != W16_PROV_PIC && label_index(index) && (owner = label_owner(wx, wy)) >= 0) {
        *rgb = city_ink(owner);
        return 1;
    }
    if (lab_maybe(wx, wy) && lab_px(wx, wy, label_city(wx, wy), rgb)) {
        return 1;                           /* MODERN-51: every known city's name (lab_take's raster) */
    }
    return 0;
}

/* MODERN-42: map_in, map_out around it */
int pmod_map_city(uint32_t word, uint8_t index, int64_t wx, int64_t wy, uint32_t u, uint32_t v, double fp, PmodWorldAt at,
                  uint32_t *rgb)
{
    int r;
    map_in();
    r = map_city_b(word, index, wx, wy, u, v, fp, at, rgb);
    map_out();
    return r;
}

/* MODERN-31 (pmod.h) */
void pmod_test_square(int col, int row, uint32_t bare_key, int terrain)
{
    if (col < 0) {
        g_sq_valid = 0;
        return;
    }
    if (g_sq_ref == NULL) {
        g_sq_ref = (uint8_t (*)[32 * 32])host_alloc((size_t)SQ * 32u * 32u);
        g_sq_key = (uint32_t *)host_alloc((size_t)SQ * sizeof(uint32_t));
        g_sq_ter = (int8_t *)host_alloc((size_t)SQ);
    }
    if (col >= 80 || row < 0 || row >= 50) {
        return;
    }
    g_sq_key[col * 50 + row] = bare_key;
    g_sq_ter[col * 50 + row] = (int8_t)terrain;
    g_sq_valid = 1;
}

void pmod_test_city(int col, int row, int owner, int dl, int dt, int dr, int db, int lw, int lt, int lh)
{
    int i;
    if (g_cq == NULL) {
        g_cq = (CitySq *)host_alloc((size_t)SQ * sizeof(CitySq));
        if (g_cq == NULL) {
            return;
        }
        for (i = 0; i < SQ; i++) {
            g_cq[i].owner = -1;
        }
        g_ncity = 0;
    }
    if (col < 0) {
        for (i = 0; i < SQ; i++) {
            g_cq[i].owner = -1;
        }
        g_ncity = 0;
        return;
    }
    if (col >= 80 || row < 0 || row >= 50) {
        return;
    }
    i = col * 50 + row;
    if (g_cq[i].owner >= 0) {
        g_ncity--;
    }
    memset(&g_cq[i], 0, sizeof g_cq[i]);
    g_cq[i].owner = (int8_t)owner;
    if (owner >= 0) {
        g_cq[i].digits = (uint8_t)(dr > dl);
        g_cq[i].dl = (int8_t)dl;
        g_cq[i].dt = (int8_t)dt;
        g_cq[i].dr = (int8_t)dr;
        g_cq[i].db = (int8_t)db;
        g_cq[i].lw = (int16_t)lw;
        g_cq[i].lt = (int8_t)lt;
        g_cq[i].lh = (int8_t)lh;
        g_ncity++;
    }
}

/* MODERN-50: the zoom layer animates at next (map_world_b's note) */
static void map_anim_at(uint64_t next)
{
    if (next != UINT64_MAX && next < *(volatile uint64_t *)&g_map_anim_next) {
        if (g_map_par) {
            host_par_lock(PM_LK_MAP);
        }
        g_map_anim_next = next < g_map_anim_next ? next : g_map_anim_next;
        if (g_map_par) {
            host_par_unlock(PM_LK_MAP);
        }
    }
}

static int map_world_b(int64_t wx, int64_t wy, uint32_t u, uint32_t v, double fp, const uint8_t nb[5], uint32_t *rgb)
{
    int64_t col;
    int32_t row;
    int32_t tu;
    int32_t tv;
    int i;
    uint64_t next = UINT64_MAX;
    const uint8_t *ref;
    int bare;
    g_lw.valid = 0;
    if (!pmod_map_on() || !g_sq_valid || pmod_pack()->terrain.sheet < 0 || wy < 0 || wy >= 1600) {
        return 0;
    }
    col = wx >= 0 ? wx / 32 : -((-wx + 31) / 32);
    tu = (int32_t)(wx - 32 * col);
    col = ((col % 80) + 80) % 80;
    row = (int32_t)(wy / 32);
    tv = (int32_t)(wy - 32 * row);
    i = (int)col * 50 + row;
    ref = g_sq_ref[i];
    /* the world pixel and its four neighbours (centre, left, right, up, down): a pixel is terrain when it equals the
     * bare tile, unless both neighbours along a line are not (a sprite pixel of the terrain's colour) */
    bare = nb[0] == ref[tv * 32 + tu];
    if (bare && tu > 0 && tu < 31 && nb[1] != ref[tv * 32 + tu - 1] && nb[2] != ref[tv * 32 + tu + 1]) {
        bare = 0;
    }
    if (bare && tv > 0 && tv < 31 && nb[3] != ref[(tv - 1) * 32 + tu] && nb[4] != ref[(tv + 1) * 32 + tu]) {
        bare = 0;
    }
    if (!bare) {
        return 0;
    }
    if (!terrain_art(g_sq_key[i], g_sq_ter[i], (double)tu + (double)u / 65536.0, (double)tv + (double)v / 65536.0, fp,
                     fp, rgb, &next)) {
        return 0;
    }
    *rgb &= 0xFFFFFFu;
    if (next != UINT64_MAX) {
        if (next < *(volatile uint64_t *)&g_map_anim_next) {   /* MODERN-06: the layer animates */
            if (g_map_par) {
                host_par_lock(PM_LK_MAP);       /* MODERN-42 */
            }
            g_map_anim_next = next < g_map_anim_next ? next : g_map_anim_next;
            if (g_map_par) {
                host_par_unlock(PM_LK_MAP);
            }
        }
        g_lw.valid = 1;
        g_lw.i = i;
        g_lw.x = (double)tu + (double)u / 65536.0;
        g_lw.y = (double)tv + (double)v / 65536.0;
        g_lw.fp = fp;
    }
    return 1;
}

/* MODERN-42: map_in, map_out around it */
int pmod_map_world(int64_t wx, int64_t wy, uint32_t u, uint32_t v, double fp, const uint8_t nb[5], uint32_t *rgb)
{
    int r;
    map_in();
    r = map_world_b(wx, wy, u, v, fp, nb, rgb);
    map_out();
    return r;
}

/* ---- MODERN-06: covering in the zoom layer (design correction 10.19, the A2 defect, 2026-11-02 UTC) -----------------
 * The layer drew a sprite's art only at its classic claims, over the classic pixel: a fog edge's dither of black claims
 * among bare terrain pixels showed as a dither of fog art over black between pixels of Modern terrain (the classic
 * dither), and a unit's art lay over its classic box.  As on the screen, a drawn instance now covers its whole
 * rectangle (and margin): every instance found among a square's PIC claims (and its neighbours' when a margin can
 * reach) is drawn in `layer` order over the square's Modern terrain, at bare pixels and at the instances' own claims.
 * The instances of a square are found once per put of the layer (pmod_map_cover_begin) from the words the layer's
 * reader gives (the screen's planes in view, the world canvas's plane elsewhere). */
#define MC_N 16                             /* MODERN-51: 8 before (a city's square has up to 8 pieces more) */
typedef struct MapCov {
    int32_t ai;                     /* the asset */
    int16_t dx, dy;                 /* its rectangle's corner less the square's corner, world pixels */
    uint8_t pid;                    /* the picture table index of its claims */
} MapCov;
typedef struct MapSq {
    uint32_t gen;
    int64_t ucol;                   /* MODERN-18: the copy of the square it was read at (the world's column, unwrapped) */
    uint8_t n;
    MapCov c[MC_N];
} MapSq;
/* MODERN-18 (the user's report of 2026-11-03: zoomed in, a unit's Modern art over its Windows box, a fog edge's
 * Windows dither): a square was read at its wrapped column (0..79) while the layer's pixels are unwrapped, as the
 * core's view is (32 VIEW_LEFT + the scroll, up to 2560 + the view's width): a view across the world's east-west seam
 * read the squares east of it at their wrapped column, outside the view, from the world canvas, which the layer keeps
 * at levels below 0 only (no words: no instance, the classic pixel kept).  A square is now read at the copy the layer
 * draws; MC_COPIES slots per square (by the copy's number) keep up to that many copies a zoomed-out row shows. */
#define MC_COPIES 4
static MapSq *g_mc;                 /* SQ x MC_COPIES squares (host_alloc at first use) */
static uint32_t g_mc_gen = 1u;

static void cq_free(void)
{
    host_free(g_cq);
    g_cq = NULL;
    g_ncity = 0;
    g_cq_hash = 0u;
}

static void ring_free(void);        /* MODERN-18 (D4): the ring's buffer (defined with it below) */

static void mc_free(void)
{
    ring_free();
    cq_free();
    host_free(g_mc);
    g_mc = NULL;
    pmod_map_cover_begin();             /* MODERN-42: each thread's kept squares (g_mcn, g_mcu) made again */
}

void pmod_map_cover_begin(void)
{
    if (++g_mc_gen == 0u) {
        g_mc_gen = 1u;
    }
}

/* MODERN-42 (pmod.h): what the zoom layer's functions would make at first use on any thread, made now, as the
 * compose's bands have it (par_begin: the pack's cache pinned, the composites' and samples' tables, the plates'
 * masks); the squares' instances are found under PM_LK_MAP (mc_square, mcn_take), the rest is per thread (g_mcn,
 * g_mcu, g_lw, g_tm, g_wciv, g_no_anim) or read only.  The marks' plane is made here for the client cw x ch; while the
 * rows run anim_row and anim_mark neither make nor free it (lp_fit_par) and write only their own rows. */
static int lp_fit(int32_t cw, int32_t ch, int make);

int pmod_map_put_par_begin(const PresentRect *r, int n, int32_t cw, int32_t ch)
{
    const PmodPack *pk = pmod_pack();
    (void)r;
    (void)n;
    if (g_map_par || pmod_par || pk == NULL || host_par_threads() < 2 || host_par_busy() || cw <= 0 || ch <= 0 ||
        !lp_fit(cw, ch, 1)) {
        return 0;
    }
    if (g_mc == NULL) {
        g_mc = (MapSq *)host_alloc((size_t)SQ * MC_COPIES * sizeof(MapSq));
        if (g_mc == NULL) {
            return 0;
        }
        memset(g_mc, 0, (size_t)SQ * MC_COPIES * sizeof(MapSq));
    }
    par_begin(pk, g_ac_fpx, g_ac_fpy);          /* (the screen's footprint: its picture cache kept) */
    g_map_par = 1;
    return 1;
}

void pmod_map_put_par_end(void)
{
    if (!g_map_par) {
        return;
    }
    g_map_par = 0;
    par_end();
}

/* MODERN-32: 1 when instance i of square (ucol, row) lies over instance j of the same asset: in the overlap of their
 * rectangles the first claim of that asset met (row by row) is i's; 0 when it is j's, or none is, or they do not
 * overlap */
static int mc_above(const PmodPack *pk, const MapSq *e, int32_t i, int32_t j, int64_t ucol, int row, PmodWorldAt at)
{
    const PmodAsset *a = &pk->assets[e->c[i].ai];
    int32_t x0 = e->c[i].dx > e->c[j].dx ? e->c[i].dx : e->c[j].dx;
    int32_t y0 = e->c[i].dy > e->c[j].dy ? e->c[i].dy : e->c[j].dy;
    int32_t x1 = (e->c[i].dx < e->c[j].dx ? e->c[i].dx : e->c[j].dx) + a->w;
    int32_t y1 = (e->c[i].dy < e->c[j].dy ? e->c[i].dy : e->c[j].dy) + a->h;
    int32_t xx;
    int32_t yy;
    for (yy = y0; yy < y1; yy++) {
        for (xx = x0; xx < x1; xx++) {
            uint32_t w;
            uint8_t ix;
            int32_t px;
            int32_t py;
            int32_t dx;
            int32_t dy;
            if (!at(ucol * 32 + xx, (int64_t)row * 32 + yy, &w, &ix) || w16q_prov_kind(w) != W16_PROV_PIC ||
                w16q_prov_pic_id(w) != e->c[i].pid) {
                continue;
            }
            px = (int32_t)w16q_prov_pic_x(w);
            py = (int32_t)w16q_prov_pic_y(w);
            if (px < a->x || px >= a->x + a->w || py < a->y || py >= a->y + a->h) {
                continue;
            }
            dx = xx - (px - a->x);
            dy = yy - (py - a->y);
            if (dx == e->c[i].dx && dy == e->c[i].dy) {
                return 1;
            }
            if (dx == e->c[j].dx && dy == e->c[j].dy) {
                return 0;
            }
        }
    }
    return 0;
}

static const MapSq *mc_square_b(const PmodPack *pk, int64_t ucol, int row, PmodWorldAt at);
static void mc_build(const PmodPack *pk, int64_t ucol, int row, PmodWorldAt at, MapSq *e);
static void mc_publish(MapSq *dst, const MapSq *t);
static MapSq *mc_slot(int64_t ucol, int row);
static const MapSq *mc_peek(int64_t ucol, int row);

/* the instances of square (ucol, row), ucol the world's column unwrapped (the copy the layer draws).  MODERN-42: while
 * a put's rows run on several threads, read without the lock once made; found by any thread on its own and published
 * by one under PM_LK_MAP (an entry made in a put is not made again in it: the copies a put shows never share a slot,
 * MC_COPIES) */
static const MapSq *mc_square(const PmodPack *pk, int64_t ucol, int row, PmodWorldAt at)
{
    const MapSq *e;
    MapSq tmp;
    if (!pmod_par) {
        return mc_square_b(pk, ucol, row, at);
    }
    if ((e = mc_peek(ucol, row)) != NULL) {
        return e;
    }
    mc_build(pk, ucol, row, at, &tmp);         /* (two threads may both find it: the same instances) */
    host_par_lock(PM_LK_MAP);
    if ((e = mc_peek(ucol, row)) == NULL) {
        MapSq *dst = mc_slot(ucol, row);
        mc_publish(dst, &tmp);
        e = dst;
    }
    host_par_unlock(PM_LK_MAP);
    return e;
}

/* MODERN-42: square (ucol, row)'s instances found into *e (no shared state written) */
static void mc_build(const PmodPack *pk, int64_t ucol, int row, PmodWorldAt at, MapSq *e)
{
    int32_t xx;
    int32_t yy;
    e->gen = g_mc_gen;
    e->ucol = ucol;
    e->n = 0u;
    for (yy = 0; yy < 32; yy++) {
        for (xx = 0; xx < 32; xx++) {
            uint32_t w;
            uint8_t ix;
            const PmodAsset *a;
            int32_t ai = -1;
            int32_t px;
            int32_t py;
            int16_t dx;
            int16_t dy;
            int k;
            if (!at(ucol * 32 + xx, (int64_t)row * 32 + yy, &w, &ix) || w16q_prov_kind(w) != W16_PROV_PIC) {
                continue;
            }
            px = (int32_t)w16q_prov_pic_x(w);
            py = (int32_t)w16q_prov_pic_y(w);
            a = asset_of(pk, pmod_pic(w16q_prov_pic_id(w)), px, py, &ai);
            if (a == NULL || a->w == 0 || !pmod_verify(w, ix, NULL)) {
                continue;
            }
            dx = (int16_t)(xx - (px - a->x));
            dy = (int16_t)(yy - (py - a->y));
            for (k = 0; k < e->n; k++) {
                if (e->c[k].ai == ai && e->c[k].dx == dx && e->c[k].dy == dy) {
                    break;
                }
            }
            if (k == e->n && e->n < MC_N) {
                e->c[e->n].ai = ai;
                e->c[e->n].dx = dx;
                e->c[e->n].dy = dy;
                e->c[e->n].pid = (uint8_t)w16q_prov_pic_id(w);
                e->n++;
            }
        }
    }
    {
        /* MODERN-51: a city's square: its tile's road and railroad pieces (city_tile) */
        int col = (int)(((ucol % 80) + 80) % 80);
        const PmodTile *t = row >= 0 && row < 50 ? city_tile(col * 50 + row) : NULL;
        int k;
        for (k = 0; t != NULL && k < (int)t->nplace && e->n < MC_N; k++) {
            const PmodPlace *pl = &t->place[k];
            int32_t ai = -1;
            const PmodAsset *a = asset_of(pk, pmod_pic(pl->pic), (int32_t)pl->u + pl->dx, (int32_t)pl->v + pl->dy, &ai);
            if (a == NULL || a->w == 0 || !spill_layer(a)) {
                continue;
            }
            e->c[e->n].ai = ai;
            e->c[e->n].dx = (int16_t)(a->x - pl->dx);
            e->c[e->n].dy = (int16_t)(a->y - pl->dy);
            e->c[e->n].pid = (uint8_t)pl->pic;
            e->n++;
        }
    }
    /* MODERN-32: a stack's shapes in the core's drawing order.  DrawUnit 1110:0F70 draws the unit's plain sprite two
     * pixels down and right, then DrawUnitAt 1110:0FE1 the unit over it (greyed when sentried); the scan above meets
     * the upper-left one first and pmod_map_cover's sort keeps the scan's order within one asset, so the lower shape
     * was drawn over the unit.  Of two instances of one asset whose rectangles overlap, the one whose claims show in the
     * overlap now comes after the other (is drawn over it). */
    for (yy = 0; yy + 1 < (int32_t)e->n; yy++) {
        for (xx = yy + 1; xx < (int32_t)e->n; xx++) {
            if (e->c[yy].ai == e->c[xx].ai && mc_above(pk, e, yy, xx, ucol, row, at)) {
                MapCov t = e->c[yy];
                e->c[yy] = e->c[xx];
                e->c[xx] = t;
            }
        }
    }
}

/* MODERN-42: *t published as the entry dst (a reader without the lock sees it whole or not at all: mc_peek) */
static void mc_publish(MapSq *dst, const MapSq *t)
{
    *(volatile uint32_t *)&dst->gen = 0u;
    dst->ucol = t->ucol;
    dst->n = t->n;
    memcpy(dst->c, t->c, sizeof t->c);
    *(volatile uint32_t *)&dst->gen = t->gen;
}

static MapSq *mc_slot(int64_t ucol, int row)
{
    int64_t copy = ucol >= 0 ? ucol / 80 : -((-ucol + 79) / 80);
    int col = (int)(ucol - 80 * copy);
    if (g_mc == NULL) {
        g_mc = (MapSq *)host_alloc((size_t)SQ * MC_COPIES * sizeof(MapSq));
        memset(g_mc, 0, (size_t)SQ * MC_COPIES * sizeof(MapSq));
    }
    return &g_mc[((size_t)(copy & (MC_COPIES - 1)) * SQ) + (size_t)(col * 50 + row)];
}

static const MapSq *mc_square_b(const PmodPack *pk, int64_t ucol, int row, PmodWorldAt at)
{
    MapSq *dst = mc_slot(ucol, row);
    MapSq tmp;
    if (dst->gen == g_mc_gen && dst->ucol == ucol) {
        return dst;
    }
    mc_build(pk, ucol, row, at, &tmp);
    mc_publish(dst, &tmp);
    return dst;
}

/* MODERN-42: square (ucol, row)'s instances when made in this put, without the lock (NULL: not yet) */
static const MapSq *mc_peek(int64_t ucol, int row)
{
    int64_t copy = ucol >= 0 ? ucol / 80 : -((-ucol + 79) / 80);
    int col = (int)(ucol - 80 * copy);
    const MapSq *e;
    if (g_mc == NULL) {
        return NULL;
    }
    e = &g_mc[((size_t)(copy & (MC_COPIES - 1)) * SQ) + (size_t)(col * 50 + row)];
    return *(const volatile uint32_t *)&e->gen == g_mc_gen && e->ucol == ucol ? e : NULL;
}

typedef struct MapHit {
    int32_t ai;
    int64_t ox, oy;
    uint8_t pid;
} MapHit;

/* MODERN-42 (the profile of the user's zoom +1 clicks: pmod_map_cover 61 per cent of a put, world_civ 31): every
 * terrain pixel looked up the nine squares around its square (mc_square), tested each of their instances and, for a
 * tinted one, found the instance's civ colour again (world_civ: a reader of the world pixel and a verification at
 * least).  Per thread, the instances of the nine squares around the last square asked about are kept in the order
 * pmod_map_cover draws them (by layer and asset, the squares' scan order kept: the insertion sort's stable order), with
 * each instance's bounds and, once found, its civ colour (one put: the same words, the same colour); a pixel then only
 * tests the bounds.  More than 16 instances at one pixel (the cap of the scan's order) takes the old way. */
#define MCN_N (9 * MC_N)
typedef struct McInst {
    int32_t ai;
    int64_t ox, oy;                 /* the rectangle's corner */
    int64_t x0, y0, x1, y1;         /* the rectangle with its margin */
    uint8_t pid;
    int8_t civ_st;                  /* 0 not found yet, 1 none, 2 *civ, grey */
    int8_t grey;
    uint32_t civ;
} McInst;
static PM_TLS struct {
    uint32_t gen;                   /* g_mc_gen when made, 0 never */
    const PmodPack *pk;
    PmodWorldAt at;
    int64_t col;
    int32_t row;
    int n;
    McInst c[MCN_N];
} g_mcn;

/* the instances around square (col, row) (g_mcn), made when another square, put, pack or reader asks */
static void mcn_take(const PmodPack *pk, int64_t col, int32_t row, PmodWorldAt at)
{
    int reach;
    int dc;
    int dr;
    int i;
    if (g_mcn.gen == g_mc_gen && g_mcn.pk == pk && g_mcn.at == at && g_mcn.col == col && g_mcn.row == row) {
        return;
    }
    g_mcn.gen = g_mc_gen;
    g_mcn.pk = pk;
    g_mcn.at = at;
    g_mcn.col = col;
    g_mcn.row = row;
    g_mcn.n = 0;
    reach = pk->max_overflow > 0 ? 1 : 0;
    for (dr = -reach; dr <= reach; dr++) {
        for (dc = -reach; dc <= reach; dc++) {
            const MapSq *e;
            int r = row + dr;
            int k;
            if (r < 0 || r >= 50) {
                continue;
            }
            e = pmod_par ? mc_peek(col + dc, r) : NULL;   /* made: read without the lock */
            if (e == NULL) {
                e = mc_square(pk, col + dc, r, at);
            }
            for (k = 0; k < e->n && g_mcn.n < MCN_N; k++) {
                const PmodAsset *a = &pk->assets[e->c[k].ai];
                McInst *m = &g_mcn.c[g_mcn.n++];
                m->ai = e->c[k].ai;
                m->ox = (col + dc) * 32 + e->c[k].dx;
                m->oy = (int64_t)r * 32 + e->c[k].dy;
                m->x0 = m->ox - a->overflow;
                m->x1 = m->ox + a->w + a->overflow;
                m->y0 = m->oy - a->overflow;
                m->y1 = m->oy + a->h + a->overflow;
                m->pid = e->c[k].pid;
                m->civ_st = 0;
                m->grey = 0;
                m->civ = 0u;
            }
        }
    }
    for (i = 1; i < g_mcn.n; i++) {             /* by (layer, entry), stable: pmod_map_cover's order */
        int j = i;
        McInst t = g_mcn.c[i];
        while (j > 0) {
            const PmodAsset *pa = &pk->assets[g_mcn.c[j - 1].ai];
            const PmodAsset *pb = &pk->assets[t.ai];
            if (pa->layer < pb->layer || (pa->layer == pb->layer && g_mcn.c[j - 1].ai <= t.ai)) {
                break;
            }
            g_mcn.c[j] = g_mcn.c[j - 1];
            j--;
        }
        g_mcn.c[j] = t;
    }
}

static int cover_slow(int64_t wx, int64_t wy, uint32_t u, uint32_t v, double fp, PmodWorldAt at, uint32_t under,
                      uint32_t *rgb);

static int map_cover_b(int64_t wx, int64_t wy, uint32_t u, uint32_t v, double fp, PmodWorldAt at, uint32_t under,
                       uint32_t *rgb)
{
    const PmodPack *pk = pmod_pack();
    McInst *hit[16];
    int nh = 0;
    int i;
    int spp = 0;                                /* MODERN-50: the special to draw over the roads (spa) */
    uint32_t spa = 0u;
    uint32_t c;
    if (!present_modern_active() || pk == NULL || pk->nassets <= 0 || at == NULL || wy < 0 || wy >= 1600) {
        return 0;
    }
    mcn_take(pk, wx >= 0 ? wx / 32 : -((-wx + 31) / 32), (int32_t)(wy / 32), at);
    for (i = 0; i < g_mcn.n; i++) {
        McInst *m = &g_mcn.c[i];
        if (wx < m->x0 || wx >= m->x1 || wy < m->y0 || wy >= m->y1) {
            continue;
        }
        if (g_mc_low && !spill_layer(&pk->assets[m->ai])) {
            continue;                           /* MODERN-51: the roads alone (under a city's art) */
        }
        if (nh == 16) {
            return cover_slow(wx, wy, u, v, fp, at, under, rgb);   /* the scan's first 16 */
        }
        hit[nh++] = m;
    }
    if (nh == 0) {
        return 0;
    }
    c = under;
    if (spill_layer(&pk->assets[hit[0]->ai]) && g_sq_valid) {
        /* MODERN-50: the square's special over its roads and railroads (special_split) */
        int64_t col = wx >= 0 ? wx / 32 : -((-wx + 31) / 32);
        int32_t tu = (int32_t)(wx - 32 * col);
        int32_t row = (int32_t)(wy / 32);
        int32_t tv = (int32_t)(wy - 32 * (int64_t)row);
        int si = (int)(((col % 80) + 80) % 80) * 50 + row;
        uint32_t base;
        uint64_t nx;
        if (special_split(g_sq_key[si], g_sq_ter[si], (double)tu + (double)u / 65536.0, (double)tv + (double)v / 65536.0,
                          fp, fp, under, &base, &spa, &nx)) {
            c = base;
            spp = 1;
            map_anim_at(nx);
        }
    }
    for (i = 0; i < nh; i++) {
        McInst *m = hit[i];
        const PmodAsset *a = &pk->assets[m->ai];
        int32_t aw = a->w + 2 * a->overflow;
        if (spp && !spill_layer(a)) {
            c = over(spa, c, PMOD_BLEND_NORMAL);
            spp = 0;
        }
        int32_t ah = a->h + 2 * a->overflow;
        double fx = (double)(wx - m->ox) + (double)u / 65536.0 + a->overflow;
        double fy = (double)(wy - m->oy) + (double)v / 65536.0 + a->overflow;
        PmodImg im;
        PmodImg im1;
        const uint8_t *cutm;
        uint32_t w256;
        uint32_t art;
        int cut;
        cutm = plate_cut(a) ? plate_mask(a) : NULL;    /* MODERN-31 (B3): before the frames */
        cut = cutm != NULL;
        if (entry_imgs(&a->e, 0u, &im, &im1, &w256) != 0) {
            continue;
        }
        art = cut ? asset_cut(a, &im, cutm, aw, ah, fx, fy, fp, fp) : asset_px(a, &im, aw, ah, fx, fy, fp, fp);
        if (w256 != 0u) {
            art = lerp_pm(art, cut ? asset_cut(a, &im1, cutm, aw, ah, fx, fy, fp, fp)
                                   : asset_px(a, &im1, aw, ah, fx, fy, fp, fp), w256);
        }
        if (cut) {
            /* MODERN-31: the plate is not drawn */
        } else if (a->e.tint >= 0) {
            PmodImg tm;
            if (m->civ_st == 0) {
                Px q;
                uint32_t civ = 0u;
                int grey = 0;
                memset(&q, 0, sizeof q);
                q.sx = -1;
                q.sy = -1;
                q.wat = at;                     /* 10.17: the civ colour of the sprite's rectangle */
                q.wx = m->ox;
                q.wy = m->oy;
                m->civ_st = inst_civ(a, m->ai, w16q_prov_pic(m->pid, (uint32_t)a->x, (uint32_t)a->y), &q, &civ, &grey)
                                ? 2
                                : 1;
                m->civ = civ;
                m->grey = (int8_t)grey;
            }
            if (m->civ_st == 2 && pmod_img_get(a->e.tint, &tm) == 0) {
                double ts = (double)tm.w / (double)aw;
                uint32_t mk = sample(tm.px, tm.w, tm.h, fx * ts, fy * ((double)tm.h / (double)ah), 1.0, 1.0) >> 16 &
                              255u;
                if (mk != 0u) {
                    pal_note(-1);                   /* MODERN-15 */
                    art = tint(art, m->civ, mk);
                }
            }
            if (m->grey) {
                art = pmod_sentry_look(art);        /* MODERN-32 */
            }
        }
        c = over(art, c, a->e.blend);
    }
    if (spp) {
        c = over(spa, c, PMOD_BLEND_NORMAL);
    }
    *rgb = c & 0xFFFFFFu;
    return 1;
}

/* MODERN-42: map_in, map_out around it */
int pmod_map_cover(int64_t wx, int64_t wy, uint32_t u, uint32_t v, double fp, PmodWorldAt at, uint32_t under,
                   uint32_t *rgb)
{
    int r;
    map_in();
    r = map_cover_b(wx, wy, u, v, fp, at, under, rgb);
    map_out();
    return r;
}

/* the way before MODERN-42 (more than 16 instances at the pixel) */
static int cover_slow(int64_t wx, int64_t wy, uint32_t u, uint32_t v, double fp, PmodWorldAt at, uint32_t under,
                      uint32_t *rgb)
{
    const PmodPack *pk = pmod_pack();
    MapHit hit[16];
    int nh = 0;
    int64_t col;
    int32_t row;
    int reach;
    int dc;
    int dr;
    int i;
    uint32_t c;
    col = wx >= 0 ? wx / 32 : -((-wx + 31) / 32);
    row = (int32_t)(wy / 32);
    reach = pk->max_overflow > 0 ? 1 : 0;
    for (dr = -reach; dr <= reach; dr++) {
        for (dc = -reach; dc <= reach; dc++) {
            const MapSq *e;
            int r = row + dr;
            int k;
            if (r < 0 || r >= 50) {
                continue;
            }
            e = mc_square(pk, col + dc, r, at);
            for (k = 0; k < e->n && nh < 16; k++) {
                const PmodAsset *a = &pk->assets[e->c[k].ai];
                int64_t ox = (col + dc) * 32 + e->c[k].dx;
                int64_t oy = (int64_t)r * 32 + e->c[k].dy;
                if (wx < ox - a->overflow || wx >= ox + a->w + a->overflow || wy < oy - a->overflow ||
                    wy >= oy + a->h + a->overflow) {
                    continue;
                }
                if (g_mc_low && !spill_layer(a)) {
                    continue;                   /* MODERN-51: as map_cover_b */
                }
                hit[nh].ai = e->c[k].ai;
                hit[nh].ox = ox;
                hit[nh].oy = oy;
                hit[nh].pid = e->c[k].pid;
                nh++;
            }
        }
    }
    if (nh == 0) {
        return 0;
    }
    for (i = 1; i < nh; i++) {                  /* by (layer, entry): lower first */
        int j = i;
        MapHit t = hit[i];
        while (j > 0) {
            const PmodAsset *pa = &pk->assets[hit[j - 1].ai];
            const PmodAsset *pb = &pk->assets[t.ai];
            if (pa->layer < pb->layer || (pa->layer == pb->layer && hit[j - 1].ai <= t.ai)) {
                break;
            }
            hit[j] = hit[j - 1];
            j--;
        }
        hit[j] = t;
    }
    c = under;
    for (i = 0; i < nh; i++) {
        const PmodAsset *a = &pk->assets[hit[i].ai];
        int32_t aw = a->w + 2 * a->overflow;
        int32_t ah = a->h + 2 * a->overflow;
        double fx = (double)(wx - hit[i].ox) + (double)u / 65536.0 + a->overflow;
        double fy = (double)(wy - hit[i].oy) + (double)v / 65536.0 + a->overflow;
        PmodImg im;
        PmodImg im1;
        const uint8_t *cutm;
        uint32_t w256;
        uint32_t art;
        int cut;
        cutm = plate_cut(a) ? plate_mask(a) : NULL;    /* MODERN-31 (B3): before the frames */
        cut = cutm != NULL;
        if (entry_imgs(&a->e, 0u, &im, &im1, &w256) != 0) {
            continue;
        }
        art = cut ? asset_cut(a, &im, cutm, aw, ah, fx, fy, fp, fp) : asset_px(a, &im, aw, ah, fx, fy, fp, fp);
        if (w256 != 0u) {
            art = lerp_pm(art, cut ? asset_cut(a, &im1, cutm, aw, ah, fx, fy, fp, fp)
                                   : asset_px(a, &im1, aw, ah, fx, fy, fp, fp), w256);
        }
        if (cut) {
            /* MODERN-31: the plate is not drawn */
        } else if (a->e.tint >= 0) {
            PmodImg tm;
            Px q;
            uint32_t civ;
            int grey = 0;
            memset(&q, 0, sizeof q);
            q.sx = -1;
            q.sy = -1;
            q.wat = at;                         /* 10.17: the civ colour of the sprite's rectangle */
            q.wx = hit[i].ox;
            q.wy = hit[i].oy;
            if (inst_civ(a, hit[i].ai, w16q_prov_pic(hit[i].pid, (uint32_t)a->x, (uint32_t)a->y), &q, &civ, &grey) &&
                pmod_img_get(a->e.tint, &tm) == 0) {
                double ts = (double)tm.w / (double)aw;
                uint32_t m = sample(tm.px, tm.w, tm.h, fx * ts, fy * ((double)tm.h / (double)ah), 1.0, 1.0) >> 16 &
                             255u;
                if (m != 0u) {
                    pal_note(-1);                   /* MODERN-15 */
                    art = tint(art, civ, m);
                }
            }
            if (grey) {
                art = pmod_sentry_look(art);        /* MODERN-32 */
            }
        }
        c = over(art, c, a->e.blend);
    }
    *rgb = c & 0xFFFFFFu;
    return 1;
}

/* 1 when pmod_map_cover draws the instance of asset ai whose rectangle's corner is world pixel (ox, oy) at world pixel
 * (wx, wy): it is among the instances of the squares pmod_map_cover reads there */
static int mc_drawn(const PmodPack *pk, int32_t ai, int64_t ox, int64_t oy, int64_t wx, int64_t wy, PmodWorldAt at)
{
    int k;
    mcn_take(pk, wx >= 0 ? wx / 32 : -((-wx + 31) / 32), (int32_t)(wy / 32), at);   /* MODERN-42 */
    for (k = 0; k < g_mcn.n; k++) {
        if (g_mcn.c[k].ai == ai && g_mcn.c[k].ox == ox && g_mcn.c[k].oy == oy) {
            return 1;
        }
    }
    return 0;
}

/* what lies under the PIC claim `word` at world pixel (wx, wy), as the screen's stack_under finds it (10.20): when
 * the first pixel holding no PIC or GLYPH claim is a MATERIAL fill in all four directions (within a square: the
 * sprite lies in a city's box) the nearest one's palette colour, else the square's Modern terrain (a fog edge's
 * claims border the black of unexplored land on one side only).  A TILE claim the layer did not draw as bare terrain
 * (the dither of a fog edge's tile) lies on the square's Modern terrain, the edge's soft art drawn over it.  0 for a word of another kind (a glyph, a fill...: the
 * layer keeps its classic pixel, as at zoom 0).
 * MODERN-06 (design correction 10.24, the blinking unit on a city): where `below_at` gives the claim's below word (the
 * screen's below plane inside the core's view) it decides, as on the screen: a claim drawn over a fill lies on that
 * fill's palette colour; a claim drawn over another claim or a label (the city's picture and size under the unit) is
 * walked as above with the below words read through the picture claims (the unit hides the box's top and left frame,
 * so the top words alone ran out of the square onto the terrain), the below claim's art drawn over it when no
 * instance of the square draws it. */
/* MODERN-42: per thread, what pmod_map_under's walk found at a world pixel in this put (the host pixels of one world
 * pixel, at zoom levels above 0, walk once): direct-mapped by the pixel's column and row's parity */
typedef struct McUnder {
    uint32_t gen;                   /* g_mc_gen, 0 none */
    int64_t wx, wy;
    uint32_t word;
    PmodWorldAt at, below_at;
    int kind;                       /* 1 over a fill (mat, nothing else), 2 enclosed by a fill (mat), 3 the terrain */
    uint32_t mat;
    uint32_t bw;                    /* the below word read */
} McUnder;
static PM_TLS McUnder g_mcu[1024];

static void mcu_keep(McUnder *ce, int64_t wx, int64_t wy, uint32_t word, PmodWorldAt at, PmodWorldAt below_at,
                     int kind, uint32_t mat, uint32_t bw)
{
    ce->gen = g_mc_gen;
    ce->wx = wx;
    ce->wy = wy;
    ce->word = word;
    ce->at = at;
    ce->below_at = below_at;
    ce->kind = kind;
    ce->mat = mat;
    ce->bw = bw;
}

/* pmod_map_under's last part: the hidden below claim bw's art over *rgb (MODERN-42: apart, for its cache); 1 */
static int under_hidden(const PmodPack *pk, uint32_t bw, int64_t wx, int64_t wy, uint32_t u, uint32_t v, double fp,
                        PmodWorldAt at, uint32_t *rgb)
{
    if (w16q_prov_kind(bw) == W16_PROV_PIC && pk->nassets > 0) {
        /* the hidden claim's art (the city's picture under the unit), unless its instance is drawn over this pixel */
        int32_t ai = -1;
        int32_t px = (int32_t)w16q_prov_pic_x(bw);
        int32_t py = (int32_t)w16q_prov_pic_y(bw);
        const PmodAsset *a = asset_of(pk, pmod_pic(w16q_prov_pic_id(bw)), px, py, &ai);
        if (a != NULL && (a->w == 0 || !mc_drawn(pk, ai, wx - (px - a->x), wy - (py - a->y), wx, wy, at))) {
            int ok = 0;
            int blend = PMOD_BLEND_NORMAL;
            uint32_t art;
            Px p;
            memset(&p, 0, sizeof p);
            p.sx = -1;                          /* no neighbouring words: the draw's step is 1 */
            p.sy = -1;
            p.u = u;
            p.v = v;
            p.fpx = fp;
            p.fpy = fp;
            p.wat = at;
            p.wx = wx;
            p.wy = wy;
            g_no_anim = 1;
            art = art_of(pk, bw, &p, &ok, &blend);
            g_no_anim = 0;
            if (ok) {
                *rgb = over(art, *rgb, blend) & 0xFFFFFFu;
            }
        }
    }
    return 1;
}

/* MODERN-51: on a city's square, its roads and railroads (mc_build's city_tile pieces, the neighbours' margins) */
static void city_roads_map(int64_t wx, int64_t wy, uint32_t u, uint32_t v, double fp, PmodWorldAt at, uint32_t *rgb)
{
    int32_t tu;
    int32_t tv;
    uint32_t a;
    if (g_ncity == 0 || at == NULL || city_sq(wx, wy, &tu, &tv, NULL) == NULL) {
        return;
    }
    g_mc_low = 1;
    if (map_cover_b(wx, wy, u, v, fp, at, *rgb, &a)) {
        *rgb = a & 0xFFFFFFu;
    }
    g_mc_low = 0;
}

static int map_under_b(uint32_t word, int64_t wx, int64_t wy, uint32_t u, uint32_t v, double fp, PmodWorldAt at,
                       PmodWorldAt below_at, uint32_t *rgb)
{
    static const int8_t dir[4][2] = {{-1, 0}, {1, 0}, {0, -1}, {0, 1}};
    const PmodPack *pk = pmod_pack();
    int64_t col;
    int32_t row;
    int32_t tu;
    int32_t tv;
    int i;
    int d;
    int k;
    int best = 0;
    int thru = 0;
    uint32_t mat = 0u;
    uint32_t bw = W16_PROV_NONE;
    uint8_t bix = 0u;
    uint64_t next = UINT64_MAX;
    int incity;
    McUnder *ce;
    if (!pmod_map_on() || wy < 0 || wy >= 1600 ||
        (w16q_prov_kind(word) != W16_PROV_PIC && w16q_prov_kind(word) != W16_PROV_TILE) || at == NULL) {
        return 0;
    }
    ce = &g_mcu[((size_t)((uint64_t)wy & 1u) << 9) | (size_t)((uint64_t)wx & 511u)];   /* MODERN-42 */
    if (ce->gen == g_mc_gen && ce->wx == wx && ce->wy == wy && ce->word == word && ce->at == at &&
        ce->below_at == below_at) {
        bw = ce->bw;
        if (ce->kind == 1) {
            *rgb = ce->mat;
            return 1;
        }
        if (ce->kind == 2) {
            *rgb = ce->mat;
        } else {
            if (!g_sq_valid || pk->terrain.sheet < 0) {
                return 0;
            }
            col = wx >= 0 ? wx / 32 : -((-wx + 31) / 32);
            tu = (int32_t)(wx - 32 * col);
            col = ((col % 80) + 80) % 80;
            row = (int32_t)(wy / 32);
            tv = (int32_t)(wy - 32 * row);
            i = (int)col * 50 + row;
            if (!terrain_art(g_sq_key[i], g_sq_ter[i], (double)tu + (double)u / 65536.0,
                             (double)tv + (double)v / 65536.0, fp, fp, rgb, &next)) {
                return 0;
            }
            *rgb &= 0xFFFFFFu;
            city_roads_map(wx, wy, u, v, fp, at, rgb);   /* MODERN-51 */
        }
        return under_hidden(pk, bw, wx, wy, u, v, fp, at, rgb);
    }
    ce->gen = 0u;
    {
        int32_t ctu;
        int32_t ctv;
        incity = city_sq(wx, wy, &ctu, &ctv, NULL) != NULL;   /* MODERN-17: no box: the square's terrain */
    }
    if (w16q_prov_kind(word) == W16_PROV_PIC && below_at != NULL && below_at(wx, wy, &bw, &bix)) {
        if (w16q_prov_kind(bw) == W16_PROV_MATERIAL && !incity) {
            uint32_t mi = w16q_prov_material_index(bw) & 255u;
            *rgb = ((uint32_t)M.rgb[3 * mi] << 16) | ((uint32_t)M.rgb[3 * mi + 1] << 8) | M.rgb[3 * mi + 2];
            mcu_keep(ce, wx, wy, word, at, below_at, 1, *rgb, bw);
            return 1;                   /* drawn over a fill: a city's box */
        }
        thru = w16q_prov_kind(bw) == W16_PROV_PIC || w16q_prov_kind(bw) == W16_PROV_GLYPH;
    }
    for (k = w16q_prov_kind(word) == W16_PROV_TILE || incity ? 5 : 0; k < 4; k++) {
        int hit = 0;
        for (d = 1; d <= 32 && !hit; d++) {
            uint32_t w;
            uint8_t ix;
            uint32_t mi;
            if (!at(wx + dir[k][0] * d, wy + dir[k][1] * d, &w, &ix)) {
                continue;
            }
            mi = ix;
            if (thru && w16q_prov_kind(w) == W16_PROV_PIC) {
                uint8_t bi;
                if (!below_at(wx + dir[k][0] * d, wy + dir[k][1] * d, &w, &bi)) {
                    w = W16_PROV_NONE;
                }
                mi = w16q_prov_material_index(w) & 255u;   /* a below fill's own colour, not the claim's pixel */
            }
            if (w16q_prov_kind(w) == W16_PROV_PIC || w16q_prov_kind(w) == W16_PROV_GLYPH) {
                continue;               /* a sprite or a label over it: further */
            }
            hit = 1;
            if (w16q_prov_kind(w) == W16_PROV_MATERIAL && (k == 0 || d < best)) {
                best = d;
                mat = ((uint32_t)M.rgb[3 * mi] << 16) | ((uint32_t)M.rgb[3 * mi + 1] << 8) | M.rgb[3 * mi + 2];
            } else if (w16q_prov_kind(w) != W16_PROV_MATERIAL) {
                k = 5;                  /* open on that side: the terrain */
            }
        }
        if (!hit) {
            k = 5;
        }
    }
    mcu_keep(ce, wx, wy, word, at, below_at, k == 4 ? 2 : 3, mat, bw);   /* MODERN-42 */
    if (k == 4) {
        *rgb = mat;                     /* enclosed by a fill on all four sides: a city's box */
    } else {
        if (!g_sq_valid || pk->terrain.sheet < 0) {
            return 0;
        }
        col = wx >= 0 ? wx / 32 : -((-wx + 31) / 32);
        tu = (int32_t)(wx - 32 * col);
        col = ((col % 80) + 80) % 80;
        row = (int32_t)(wy / 32);
        tv = (int32_t)(wy - 32 * row);
        i = (int)col * 50 + row;
        if (!terrain_art(g_sq_key[i], g_sq_ter[i], (double)tu + (double)u / 65536.0, (double)tv + (double)v / 65536.0,
                         fp, fp, rgb, &next)) {
            return 0;
        }
        *rgb &= 0xFFFFFFu;
        city_roads_map(wx, wy, u, v, fp, at, rgb);   /* MODERN-51 */
    }
    return under_hidden(pk, bw, wx, wy, u, v, fp, at, rgb);
}

/* MODERN-42: map_in, map_out around it */
int pmod_map_under(uint32_t word, int64_t wx, int64_t wy, uint32_t u, uint32_t v, double fp, PmodWorldAt at,
                   PmodWorldAt below_at, uint32_t *rgb)
{
    int r;
    map_in();
    r = map_under_b(word, wx, wy, u, v, fp, at, below_at, rgb);
    map_out();
    return r;
}

/* MODERN-60 (the user's report of 2026-11-14: "City names are not drawn using modern graphics's font, rather Windows
 * font, thus resulting unwanted pixelation under modern graphics while zoomed in/out"): at zoom levels other than 0
 * the layer showed every city's name as the classic raster (the world canvas's or the screen's label pixels, recoloured
 * by map_city_b, and lab_px), magnified with the map.  Now each name's glyph words (lab_take's pw: mw_label's text and
 * shadow, at the label's world place) are drawn in the pack's face at the host pixel's footprint, as lab_ink draws the
 * names MODERN-55 adds at zoom 0 (the shadow black, the text in the tribe's colour).  A pixel the classic name inked
 * (its text or its shadow, in any name's raster there) shows what lies under the name instead of the classic pixel: in
 * a city's square the layer's own colour (the city's art, map_city_b), on an unexplored square the fog (or black),
 * else the square's Modern terrain with the instances over it (map_cover_b: roads, units).  Names over one another are
 * drawn west to east (the core's column order).  With *rgb when the pixel lies near a name (no animated terrain is
 * kept there then): 1 drawn over *rgb, 2 over what lies under the name, 3 over the fog (host space); else 0 and *rgb
 * as it was */
static int map_label_b(int64_t wx, int64_t wy, uint32_t u, uint32_t v, double fp, int32_t hx, int32_t hy,
                       PmodWorldAt at, uint32_t *rgb)
{
    const PmapWinRes *r = &pmap_res;
    const PmodPack *pk = pmod_pack();
    int ci[13];
    int32_t cx[13];
    int n = 0;
    int ink = 0;
    int k;
    int32_t row;
    int32_t ly;
    int64_t c0;
    uint32_t c;
    int32_t qu;
    int32_t qv;
    int under = 1;                          /* the return: 1 over *rgb, 2 over what lies under the name, 3 the fog */
    if (!pmod_map_on() || pk == NULL || pk->nglyphs <= 0 || !r->ok || r->mono || !lab_maybe(wx, wy)) {
        return 0;
    }
    row = (int32_t)((wy - 32) / 32);
    ly = (int32_t)(wy - ((int64_t)row * 32 + 32));
    c0 = wx >= 0 ? wx / 32 : -((-wx + 31) / 32);
    if (ly < 0 || ly >= LAB_H || !g_lab_cov[row * 80 + (int)(((c0 % 80) + 80) % 80)]) {
        return 0;
    }
    for (k = -6; k <= 6; k++) {
        int64_t col = c0 + k;
        int i = (int)(((col % 80) + 80) % 80) * 50 + row;
        int64_t lx = wx - (col * 32 - 134);
        const LabRas *l = g_labras[i];
        uint8_t px;
        if (lx < 0 || lx >= LAB_W || g_cq[i].owner < 0 || g_cq[i].lw <= 0 || l == NULL || l->name[0] == '\0' ||
            !l->nz[ly * LAB_W + lx]) {
            continue;
        }
        px = l->px[ly * LAB_W + lx];
        ink |= px == r->phys[r->ega[14]] || px == r->phys[0];
        ci[n] = i;
        cx[n] = (int32_t)lx;
        n++;
    }
    if (n == 0) {
        return 0;
    }
    c = *rgb & 0xFFFFFFu;
    if (ink && city_sq(wx, wy, &qu, &qv, NULL) == NULL) {
        /* under the classic name: the square's bottom row tells an unexplored square (no name reaches it) */
        uint32_t w = 0u;
        uint8_t ix = 0u;
        int64_t sy = (wy / 32) * 32 + 31;
        if (at != NULL && at(wx, sy, &w, &ix) && pmod_map_unexplored(w, ix)) {
            under = 3;
            if (!pmod_map_fog(hx, hy, &c)) {
                c = ((uint32_t)M.rgb[3 * PMAP_BLACK] << 16) | ((uint32_t)M.rgb[3 * PMAP_BLACK + 1] << 8) |
                    M.rgb[3 * PMAP_BLACK + 2];
            }
        } else if (g_sq_valid && pk->terrain.sheet >= 0 && wy >= 0 && wy < 1600) {
            int64_t col = ((c0 % 80) + 80) % 80;
            int32_t tv = (int32_t)(wy - 32 * (wy / 32));
            int i = (int)col * 50 + (int)(wy / 32);
            uint64_t next = UINT64_MAX;
            uint32_t t;
            uint32_t a;
            if (terrain_art(g_sq_key[i], g_sq_ter[i], (double)(wx - 32 * c0) + (double)u / 65536.0,
                            (double)tv + (double)v / 65536.0, fp, fp, &t, &next)) {
                t &= 0xFFFFFFu;
                if (at != NULL && map_cover_b(wx, wy, u, v, fp, at, t, &a)) {
                    t = a & 0xFFFFFFu;
                }
                c = t;
                under = 2;
            }
        }
    }
    for (k = 0; k < n; k++) {
        c = lab_ink(pk, ci[k], cx[k], ly, u, v, fp, c);
    }
    if (!ink && c == (*rgb & 0xFFFFFFu)) {
        return 0;
    }
    *rgb = c & 0xFFFFFFu;
    return under;
}

/* MODERN-60: map_in, map_out around it */
int pmod_map_label(int64_t wx, int64_t wy, uint32_t u, uint32_t v, double fp, int32_t hx, int32_t hy, PmodWorldAt at,
                   uint32_t *rgb)
{
    int r;
    map_in();
    r = map_label_b(wx, wy, u, v, fp, hx, hy, at, rgb);
    map_out();
    return r;
}

/* ---- MODERN-06: the zoom layer's animated terrain, sampled again without a put of the layer ---------------------- */
static int lp_fit(int32_t cw, int32_t ch, int make)
{
    if (g_lp != NULL && (g_lp_w != cw || g_lp_h != ch)) {
        host_free(g_lp);
        g_lp = NULL;
    }
    if (g_lp == NULL && make && cw > 0 && ch > 0) {
        g_lp = (APx *)host_alloc((size_t)cw * (size_t)ch * sizeof(APx));
        memset(g_lp, 0, (size_t)cw * (size_t)ch * sizeof(APx));
        g_lp_w = cw;
        g_lp_h = ch;
        g_lp_gen++;                             /* MODERN-44 */
    }
    return g_lp != NULL;
}

/* MODERN-42: lp_fit, while a put's rows run on several threads without making or freeing (pmod_map_put_par_begin
 * made the plane) */
static int lp_fit_par(int32_t cw, int32_t ch, int make)
{
    if (g_map_par) {
        return g_lp != NULL && g_lp_w == cw && g_lp_h == ch;
    }
    return lp_fit(cw, ch, make);
}

void pmod_map_anim_row(int32_t hy, int32_t l, int32_t r, int32_t cw, int32_t ch)
{
    if (!lp_fit_par(cw, ch, 0) || hy < 0 || hy >= ch) {
        return;
    }
    l = l < 0 ? 0 : l;
    r = r > cw ? cw : r;
    if (l < r) {
        memset(g_lp + (size_t)hy * (size_t)cw + (size_t)l, 0, (size_t)(r - l) * sizeof(APx));
    }
}

void pmod_map_anim_mark(int32_t hx, int32_t hy, int32_t cw, int32_t ch)
{
    APx *a;
    if (!g_lw.valid || hx < 0 || hy < 0 || hx >= cw || hy >= ch || !lp_fit_par(cw, ch, 1)) {
        return;
    }
    a = &g_lp[(size_t)hy * (size_t)cw + (size_t)hx];
    a->e = (uint16_t)(g_lw.i + 1);
    a->x = ap_coord(g_lw.x);
    a->y = ap_coord(g_lw.y);
    a->cov = 0u;                                /* MODERN-44: put afresh, not a step's sample (g_lk) */
    if (!g_map_par) {
        g_lp_fp = g_lw.fp;
    } else if (g_lp_fp != g_lw.fp) {
        host_par_lock(PM_LK_MAP);               /* MODERN-42: one put's footprint, the same on every thread */
        g_lp_fp = g_lw.fp;
        host_par_unlock(PM_LK_MAP);
    }
}

/* MODERN-42 (pmod.h) */
void pmod_map_anim_shift(const PresentRect *box, int32_t dx, int32_t dy, int32_t cw, int32_t ch)
{
    int32_t l;
    int32_t t;
    int32_t r;
    int32_t b;
    int32_t y;
    int32_t y0;
    int32_t y1;
    int32_t st;
    if (box == NULL || !lp_fit(cw, ch, 0)) {
        return;
    }
    l = box->l < 0 ? 0 : box->l;
    t = box->t < 0 ? 0 : box->t;
    r = box->r > cw ? cw : box->r;
    b = box->b > ch ? ch : box->b;
    if (l >= r || t >= b) {
        return;
    }
    /* rows in the order that reads each source row before it is written: bottom-up when moving down */
    y0 = dy > 0 ? b - 1 : t;
    y1 = dy > 0 ? t - 1 : b;
    st = dy > 0 ? -1 : 1;
    for (y = y0; y != y1; y += st) {
        APx *d = g_lp + (size_t)y * (size_t)cw;
        int32_t sy = y - dy;            /* the row whose marks land on row y */
        int32_t xl = l + dx > l ? l + dx : l;        /* destination columns that receive a mark of the box */
        int32_t xr = r + dx < r ? r + dx : r;
        if (sy < t || sy >= b || xl >= xr) {
            memset(d + l, 0, (size_t)(r - l) * sizeof(APx));
            continue;
        }
        memmove(d + xl, g_lp + (size_t)sy * (size_t)cw + (size_t)(xl - dx), (size_t)(xr - xl) * sizeof(APx));
        if (xl > l) {
            memset(d + l, 0, (size_t)(xl - l) * sizeof(APx));
        }
        if (xr < r) {
            memset(d + xr, 0, (size_t)(r - xr) * sizeof(APx));
        }
    }
}

/* MODERN-43 (the idle profile: pmod_map_anim_put about a quarter of the main thread, every animated pixel of the whole
 * layer sampled again at each terrain step or palette frame): the rows of a large step in bands on the pool, in two
 * rounds.  The first lists the squares each band's marks name, in its rows' order (rectangle, row, column), each once.
 * This thread then makes the step's composites (prep_get) in the one pass's order: rectangle by rectangle, band by band,
 * a square at its first use.  That order matters twice: prep_get makes nothing more once the table is three quarters
 * full (the squares met later keep their pixels until the next step), and an entry whose composite fails gives NULL at
 * its first call and the last step's composite at its later ones (g_apj.nf: the band whose first run of the square
 * takes that NULL).  The second round samples, each band reading the composite of a square from the table without a
 * lock.  A band takes rows [t, b) of every rectangle; the bands' damage and next boundary are joined after them (a union
 * and a minimum: the same as one pass).  The verify mode compares the whole step with one pass (ap_verify_*) */
#define AP_MEMO 256
#define AP_SQW ((SQ + 31) / 32)                 /* SQ squares' bits */
#define AP_BANDS 64
typedef char ap_sq_fits[SQ <= 4096 ? 1 : -1];   /* a list entry: rectangle << 12 | square */
/* MODERN-44 (the audit's F3, docs/modern-performance-audit-20261108.md): the zoom layer copies its kept pixels back
 * (pmap_layer.c put_modern_kept: a palette step, the scaler's damage) and sampled every animated pixel of what it copied
 * again (pmod_map_anim_put: a new step at the copy's time, about a quarter of the anim_put's cost at idle).  Now a
 * step also writes each sample into the layer's kept pixels (pmod_map_anim_keep) and stamps its mark (APx.cov, unused by
 * the layer's plane) with g_lk.cur; a put afresh clears the stamp (pmod_map_anim_row, pmod_map_anim_mark).  A kept pixel
 * copied back with a current stamp so already holds the step's sample; pmod_map_anim_restore samples only the others,
 * at the step's time (g_lk.t) from the step's composites (remade at that time when a compose stepped the table since).
 * The animation's rate stays the steps'; a copied pixel shows the last step's frame, not a frame of the copy's time.
 * Stamps change (none current) at every step and whenever the kept pixels' buffer or place changes. */
static struct {
    uint32_t *mm;                               /* the layer's kept pixels, NULL none */
    int32_t w, h, ox, oy;                       /* view pixel (hx, hy) is mm[(hy - oy) * w + hx - ox] */
    uint16_t ctr;                               /* the last stamp given (0 never: unstamped) */
    uint16_t cur;                               /* the stamp of a sample at g_lk.t kept in mm */
    int have;                                   /* a step happened: t and gstep valid */
    uint32_t lpgen;                             /* g_lp_gen at the step (another plane: no step of it yet) */
    uint64_t t;                                 /* the step's time (g_now_ms) */
    uint32_t gstep;                             /* g_step of the step's composites (the table still its while equal) */
} g_lk;

static uint16_t lk_next(void)
{
    if (++g_lk.ctr == 0u) {
        size_t i;
        size_t n = g_lp != NULL ? (size_t)g_lp_w * (size_t)g_lp_h : 0u;
        g_lk.ctr = 1u;                          /* wrapped: no old stamp may equal a new one */
        for (i = 0u; i < n; i++) {
            g_lp[i].cov = 0u;
        }
    }
    return g_lk.ctr;
}

typedef struct ApBand {
    int32_t t, b;
    int j;                                      /* its index in g_apj.band */
    PresentRect out;
    int any;
    uint64_t next;
    uint32_t sq[AP_SQW];                        /* the squares met: the first round's list, the second's g_apj.nf */
    int32_t nf;
    uint32_t fl[SQ];                            /* the first round: the squares in the order first met */
} ApBand;
static struct {
    uint32_t *view;
    int32_t cw;
    const PresentRect *rects;
    int n;
    int level;
    int round;                                  /* 0 one pass (prep_get as met), 1 the lists, 2 from the table */
    int skip;                                   /* MODERN-44: a restore: pixels stamped g_lk.cur left as they are */
    int wr;                                     /* MODERN-44: each sample stamped g_lk.cur and kept in g_lk.mm */
    const Prep *sq[SQ];                         /* the second round's prepared composite per square met */
    uint8_t nf[SQ];                             /* per square met: the band (+ 1) whose first run takes NULL, 0 none */
    int32_t nnull, nquirk;                      /* ap_make: the squares without a composite, those with g_apj.nf */
    ApBand band[AP_BANDS];
} g_apj;

static const Prep *ap_prep(ApBand *B, int i, int level, uint16_t *mk, const Prep **mp)
{
    const Prep *pr;
    int m = i & (AP_MEMO - 1);
    if (g_apj.round == 2) {
        if (g_apj.nf[i] == (uint8_t)(B->j + 1) && (B->sq[i >> 5] & (1u << (i & 31))) == 0u) {
            B->sq[i >> 5] |= 1u << (i & 31);
            return NULL;                        /* the entry's first call: its composite failed */
        }
        return g_apj.sq[i];
    }
    if (mk != NULL && mk[m] == (uint16_t)(i + 1)) {
        return mp[m];
    }
    pr = prep_get(g_sq_key[i], g_sq_ter[i], level);
    if (mk != NULL && pr != NULL) {             /* (none: asked again, as each run of the one pass asked) */
        mk[m] = (uint16_t)(i + 1);
        mp[m] = pr;
    }
    return pr;
}

static void ap_rows(ApBand *B)
{
    uint16_t mk[AP_MEMO];
    const Prep *mp[AP_MEMO];
    int32_t cw = g_apj.cw;
    int k;
    int skip = g_apj.skip;                      /* MODERN-44 (g_lk) */
    int wr = g_apj.wr && g_lk.mm != NULL;
    uint16_t st = g_lk.cur;
    memset(mk, 0, sizeof mk);
    memset(&B->out, 0, sizeof B->out);
    B->any = 0;
    B->next = UINT64_MAX;
    if (g_apj.round == 1) {
        memset(B->sq, 0, sizeof B->sq);
        B->nf = 0;
    }
    for (k = 0; k < g_apj.n; k++) {
        PresentRect r = g_apj.rects[k];
        int32_t hx;
        int32_t hy;
        int32_t t;
        int32_t b;
        present_rect_clip(&r, cw, g_lp_h);
        t = r.t > B->t ? r.t : B->t;
        b = r.b < B->b ? r.b : B->b;
        for (hy = t; hy < b; hy++) {
            APx *a = g_lp + (size_t)hy * (size_t)cw;
            uint32_t *line = g_apj.view + (size_t)hy * (size_t)cw;
            uint32_t *mrow = NULL;              /* MODERN-44: the layer's kept row (g_lk.mm[(hy - oy) * w + hx - ox]) */
            int32_t l = -1;
            int32_t rr = -1;
            uint16_t le = 0u;
            const Prep *pr = NULL;
            int32_t f = 0;
            if (wr && hy >= g_lk.oy && hy - g_lk.oy < g_lk.h) {
                mrow = g_lk.mm + (size_t)(hy - g_lk.oy) * (size_t)g_lk.w;
            }
            if (g_apj.round == 1) {
                for (hx = r.l; hx < r.r; hx++) {
                    uint32_t i;
                    /* (a pixel the restore leaves is passed over as an unmarked one, in every round) */
                    if (a[hx].e == 0u || (skip && a[hx].cov == st) || a[hx].e == le) {
                        continue;
                    }
                    le = a[hx].e;
                    i = le - 1u;
                    if ((B->sq[i >> 5] & (1u << (i & 31u))) == 0u) {
                        B->sq[i >> 5] |= 1u << (i & 31u);
                        B->fl[B->nf++] = (uint32_t)k << 12 | i;
                    }
                }
                continue;
            }
            for (hx = r.l; hx < r.r; hx++) {
                uint32_t v;
                if (a[hx].e == 0u || (skip && a[hx].cov == st)) {
                    continue;
                }
                if (a[hx].e != le) {
                    le = a[hx].e;
                    pr = ap_prep(B, a[hx].e - 1, g_apj.level, mk, mp);
                    if (pr != NULL) {
                        f = (int32_t)(g_lp_fp * pr->cell / 32.0 * 65536.0);
                    }
                }
                if (pr == NULL) {
                    continue;
                }
                v = fsample(pr->px, pr->cell, (int32_t)a[hx].x * pr->cell, (int32_t)a[hx].y * pr->cell, f, f) &
                    0xFFFFFFu;
                line[hx] = v;
                if (wr) {
                    a[hx].cov = st;             /* MODERN-44: this step's sample, kept as the layer keeps its pixel */
                    if (mrow != NULL && (uint32_t)(hx - g_lk.ox) < (uint32_t)g_lk.w) {
                        mrow[hx - g_lk.ox] = v;
                    }
                }
                if (pr->next < B->next) {
                    B->next = pr->next;
                }
                if (l < 0) {
                    l = hx;
                }
                rr = hx + 1;
            }
            if (l >= 0) {
                PresentRect w;
                w.l = l;
                w.t = hy;
                w.r = rr;
                w.b = hy + 1;
                present_rect_union(&B->out, &w);
                B->any = 1;
            }
        }
    }
}

static void ap_band_fn(void *arg, int i)
{
    (void)arg;
    ap_rows(&g_apj.band[i]);
}

/* between the rounds: the squares' composites made in the one pass's order (rectangle, band, the band's list) */
static void ap_make(int nb)
{
    static uint32_t seen[AP_SQW];
    int32_t at[AP_BANDS];
    int k;
    int j;
    memset(seen, 0, sizeof seen);
    memset(at, 0, sizeof at);
    g_apj.nnull = 0;
    g_apj.nquirk = 0;
    for (k = 0; k < g_apj.n; k++) {
        for (j = 0; j < nb; j++) {
            ApBand *B = &g_apj.band[j];
            while (at[j] < B->nf && (int)(B->fl[at[j]] >> 12) == k) {
                uint32_t i = B->fl[at[j]++] & 4095u;
                const Prep *pr;
                if (seen[i >> 5] & (1u << (i & 31u))) {
                    continue;
                }
                seen[i >> 5] |= 1u << (i & 31u);
                pr = prep_get(g_sq_key[i], g_sq_ter[i], g_apj.level);
                g_apj.nf[i] = 0u;
                if (pr == NULL) {
                    pr = prep_get(g_sq_key[i], g_sq_ter[i], g_apj.level);   /* a later call: only looks */
                    if (pr != NULL) {
                        g_apj.nf[i] = (uint8_t)(j + 1);
                        g_apj.nquirk++;
                    } else {
                        g_apj.nnull++;
                    }
                }
                g_apj.sq[i] = pr;
            }
        }
    }
    for (j = 0; j < nb; j++) {
        memset(g_apj.band[j].sq, 0, sizeof g_apj.band[j].sq);
    }
}

/* MODERN-43, the verify mode (present_verify_on): before the bands, the step made in one pass on this thread into a
 * copy of the view's rows [t, b), from the same table (its entries' state kept and put back after; the composites'
 * pixels stay: remade alike); after them the marked pixels compared (an X line with stale 5) and the table's entries,
 * their count, the damage and the next boundary (stale 6, PREP_N + 3 items; its l: the table's entries after the step,
 * fx: the squares met without a composite, fy: those whose first run took NULL (g_apj.nf): the order's cases met) */
typedef struct ApMeta {
    uint32_t key;
    uint32_t step;
    int16_t ter;
    uint8_t level;
    uint8_t used;
} ApMeta;
static struct {
    uint32_t *tmp;
    size_t n;
    int on;
    int n0, n1;
    ApMeta m0[PREP_N], m1[PREP_N];
    ApBand one;
} g_apvf;

static void ap_meta_get(ApMeta *m, int *np)
{
    int i;
    memset(m, 0, (size_t)PREP_N * sizeof *m);
    *np = g_nprep;
    for (i = 0; g_prep != NULL && i < PREP_N; i++) {
        m[i].key = g_prep[i].key;
        m[i].step = g_prep[i].step;
        m[i].ter = g_prep[i].ter;
        m[i].level = g_prep[i].level;
        m[i].used = g_prep[i].used;
    }
}

static void ap_meta_set(const ApMeta *m, int np)
{
    int i;
    g_nprep = np;
    for (i = 0; g_prep != NULL && i < PREP_N; i++) {
        g_prep[i].key = m[i].key;
        g_prep[i].step = m[i].step;
        g_prep[i].ter = m[i].ter;
        g_prep[i].level = m[i].level;
        g_prep[i].used = m[i].used;
    }
}

static void ap_verify_before(const uint32_t *view, int32_t cw, int32_t ch, int32_t t, int32_t b)
{
    size_t need = (size_t)cw * (size_t)ch;
    g_apvf.on = 0;
    if (need > g_apvf.n) {
        host_free(g_apvf.tmp);
        g_apvf.tmp = (uint32_t *)host_alloc(need * sizeof(uint32_t));
        g_apvf.n = g_apvf.tmp != NULL ? need : 0u;
    }
    if (g_apvf.tmp == NULL) {
        return;
    }
    /* (a marked pixel without a prepared composite keeps its pixel in both) */
    memcpy(g_apvf.tmp + (size_t)t * (size_t)cw, view + (size_t)t * (size_t)cw,
           (size_t)(b - t) * (size_t)cw * sizeof(uint32_t));
    ap_meta_get(g_apvf.m0, &g_apvf.n0);
    g_apj.view = g_apvf.tmp;
    g_apj.round = 0;
    g_apvf.one.t = t;
    g_apvf.one.b = b;
    g_apvf.one.j = 0;
    {
        int wr = g_apj.wr;
        g_apj.wr = 0;                           /* MODERN-44: the copy's samples neither stamped nor kept */
        ap_rows(&g_apvf.one);
        g_apj.wr = wr;
    }
    g_apj.view = (uint32_t *)view;
    ap_meta_get(g_apvf.m1, &g_apvf.n1);
    ap_meta_set(g_apvf.m0, g_apvf.n0);
    g_apvf.on = 1;
}

static void ap_verify_after(const uint32_t *view, int32_t cw, int32_t ch, int32_t t, int32_t b, const PresentRect *out,
                            int any, uint64_t next)
{
    const uint32_t *tmp = g_apvf.tmp;
    uint64_t nd = 0u;
    uint64_t npx = 0u;
    uint64_t nm = 0u;
    int32_t fx = -1;
    int32_t fy = -1;
    int k;
    ApMeta m2[1];
    if (!g_apvf.on) {
        return;
    }
    g_apvf.on = 0;
    for (k = 0; k < g_apj.n; k++) {
        PresentRect r = g_apj.rects[k];
        int32_t x;
        int32_t y;
        present_rect_clip(&r, cw, ch);
        for (y = r.t; y < r.b; y++) {
            const APx *a = g_lp + (size_t)y * (size_t)cw;
            for (x = r.l; x < r.r; x++) {
                size_t o = (size_t)y * (size_t)cw + (size_t)x;
                if (a[x].e == 0u) {
                    continue;
                }
                npx++;
                if (tmp[o] != view[o] && nd++ == 0u) {
                    fx = x;
                    fy = y;
                }
            }
        }
    }
    pspeed_verify(nd, npx, 0, t, cw, b, fx, fy, 5);
    for (k = 0; k < PREP_N; k++) {
        const ApMeta *s = &g_apvf.m1[k];
        memset(m2, 0, sizeof m2);
        if (g_prep != NULL) {
            m2[0].key = g_prep[k].key;
            m2[0].step = g_prep[k].step;
            m2[0].ter = g_prep[k].ter;
            m2[0].level = g_prep[k].level;
            m2[0].used = g_prep[k].used;
        }
        if (s->used != m2[0].used || (s->used && (s->key != m2[0].key || s->ter != m2[0].ter ||
                                                  s->level != m2[0].level || s->step != m2[0].step))) {
            nm++;
        }
    }
    nm += g_apvf.n1 != g_nprep;
    nm += (g_apvf.one.any != any) ||
          (any && (g_apvf.one.out.l != out->l || g_apvf.one.out.t != out->t || g_apvf.one.out.r != out->r ||
                   g_apvf.one.out.b != out->b));
    nm += g_apvf.one.next != next;
    pspeed_verify(nm, (uint64_t)PREP_N + 3u, g_nprep, t, cw, b, g_apj.nnull, g_apj.nquirk, 6);
}

/* one pass over the marked pixels inside the n rectangles (mode 0: a step, every one sampled; 1: a restore, those
 * stamped g_lk.cur left; 2: the verify mode's reference, every one sampled into view, nothing stamped or kept), from the
 * table as it is (the caller stepped it): 1 when it wrote, *out the pixels, *next the samples' least next boundary */
static int ap_pass(uint32_t *view, int32_t cw, int32_t ch, const PresentRect *rects, int n, int mode, PresentRect *out,
                   uint64_t *next)
{
    int any = 0;
    int k;
    int nb = 1;
    uint64_t area = 0u;
    int32_t top = INT32_MAX;
    int32_t bot = INT32_MIN;
    *next = UINT64_MAX;
    g_apj.view = view;
    g_apj.cw = cw;
    g_apj.rects = rects;
    g_apj.n = n;
    g_apj.level = terrain_level(&pmod_pack()->terrain, g_lp_fp * pmod_pack()->terrain.cell / 32.0);
    g_apj.round = 0;
    g_apj.skip = mode == 1 && g_lk.mm != NULL;
    g_apj.wr = mode != 2 && g_lk.mm != NULL;
    for (k = 0; k < n; k++) {
        PresentRect r = rects[k];
        present_rect_clip(&r, cw, ch);
        if (!present_rect_empty(&r)) {
            area += (uint64_t)(r.r - r.l) * (uint64_t)(r.b - r.t);
            top = r.t < top ? r.t : top;
            bot = r.b > bot ? r.b : bot;
        }
    }
    if (mode != 2 && area >= 65536u && n < (1 << 20) && host_par_threads() > 1 && !pmod_par && !host_par_busy() &&
        !g_map_par && bot - top >= 8) {
        nb = host_par_threads() * 2;
        nb = nb > AP_BANDS ? AP_BANDS : nb;
        nb = nb > (bot - top) / 4 ? (bot - top) / 4 : nb;
    }
    if (nb > 1) {
        int32_t rows = bot - top;
        if (present_verify_on) {
            ap_verify_before(view, cw, ch, top, bot);
        }
        for (k = 0; k < nb; k++) {
            g_apj.band[k].t = top + (int32_t)((int64_t)rows * k / nb);
            g_apj.band[k].b = top + (int32_t)((int64_t)rows * (k + 1) / nb);
            g_apj.band[k].j = k;
        }
        g_apj.round = 1;
        host_par_run(nb, ap_band_fn, NULL);
        ap_make(nb);
        g_apj.round = 2;
        host_par_run(nb, ap_band_fn, NULL);
        g_apj.round = 0;
    } else {
        g_apj.band[0].t = 0;
        g_apj.band[0].b = ch;
        g_apj.band[0].j = 0;
        ap_rows(&g_apj.band[0]);
    }
    for (k = 0; k < nb; k++) {
        if (g_apj.band[k].any) {
            present_rect_union(out, &g_apj.band[k].out);
            any = 1;
        }
        if (g_apj.band[k].next < *next) {
            *next = g_apj.band[k].next;
        }
    }
    if (nb > 1 && present_verify_on) {
        ap_verify_after(view, cw, ch, top, bot, out, any, *next);
    }
    g_apj.skip = 0;
    g_apj.wr = 0;
    return any;
}

int pmod_map_anim_put(uint32_t *view, int32_t cw, int32_t ch, const PresentRect *rects, int n, PresentRect *out)
{
    int any;
    uint64_t t0;
    uint64_t next = UINT64_MAX;
    memset(out, 0, sizeof *out);
    if (view == NULL || !lp_fit(cw, ch, 0) || !pmod_map_on() || !g_sq_valid || pmod_pack()->terrain.sheet < 0) {
        return 0;
    }
    t0 = host_now_us();
    prep_step();
    g_lk.cur = lk_next();                       /* MODERN-44: a step: the samples of its time are current */
    g_lk.t = g_now_ms;
    g_lk.gstep = g_step;
    g_lk.have = 1;
    g_lk.lpgen = g_lp_gen;
    any = ap_pass(view, cw, ch, rects, n, 0, out, &next);
    if (next < g_map_anim_next) {
        g_map_anim_next = next;
    }
    if (g_map_anim_next != UINT64_MAX) {
        g_map_anim_next = step_next(g_map_anim_next, t0);
    }
    return any;
}

void pmod_map_anim_keep(uint32_t *mm, int32_t w, int32_t h, int32_t ox, int32_t oy)
{
    if (mm == NULL || w <= 0 || h <= 0) {
        mm = NULL;
        w = 0;
        h = 0;
        ox = 0;
        oy = 0;
    }
    if (mm != g_lk.mm || w != g_lk.w || h != g_lk.h || ox != g_lk.ox || oy != g_lk.oy) {
        g_lk.mm = mm;
        g_lk.w = w;
        g_lk.h = h;
        g_lk.ox = ox;
        g_lk.oy = oy;
        g_lk.cur = lk_next();                   /* the stamps name another buffer's pixels: none current */
    }
}

/* MODERN-44, the verify mode: after a restore (mode 1), every marked pixel of the rectangles sampled in one pass at the
 * step's time into a copy of the view (mode 2: nothing stamped or kept; the table's entries' state put back after, as
 * ap_verify_before does) and compared with the view: an X line with stale 10 (fx, fy: the first difference) */
static void lk_verify(const uint32_t *view, int32_t cw, int32_t ch, const PresentRect *rects, int n)
{
    static ApBand one;
    static ApMeta m0[PREP_N];
    size_t need = (size_t)cw * (size_t)ch;
    uint64_t nd = 0u;
    uint64_t npx = 0u;
    int32_t fx = -1;
    int32_t fy = -1;
    int32_t top = INT32_MAX;
    int32_t bot = INT32_MIN;
    int n0 = 0;
    int k;
    for (k = 0; k < n; k++) {
        PresentRect r = rects[k];
        present_rect_clip(&r, cw, ch);
        if (!present_rect_empty(&r)) {
            top = r.t < top ? r.t : top;
            bot = r.b > bot ? r.b : bot;
        }
    }
    if (top >= bot) {
        return;
    }
    if (need > g_apvf.n) {
        host_free(g_apvf.tmp);
        g_apvf.tmp = (uint32_t *)host_alloc(need * sizeof(uint32_t));
        g_apvf.n = g_apvf.tmp != NULL ? need : 0u;
    }
    if (g_apvf.tmp == NULL) {
        return;
    }
    memcpy(g_apvf.tmp + (size_t)top * (size_t)cw, view + (size_t)top * (size_t)cw,
           (size_t)(bot - top) * (size_t)cw * sizeof(uint32_t));
    ap_meta_get(m0, &n0);
    g_apj.view = g_apvf.tmp;
    g_apj.cw = cw;
    g_apj.rects = rects;
    g_apj.n = n;
    g_apj.round = 0;
    g_apj.skip = 0;
    g_apj.wr = 0;
    one.t = top;
    one.b = bot;
    one.j = 0;
    ap_rows(&one);
    g_apj.view = (uint32_t *)view;
    ap_meta_set(m0, n0);
    for (k = 0; k < n; k++) {
        PresentRect r = rects[k];
        int32_t x;
        int32_t y;
        present_rect_clip(&r, cw, ch);
        for (y = r.t; y < r.b; y++) {
            const APx *a = g_lp + (size_t)y * (size_t)cw;
            for (x = r.l; x < r.r; x++) {
                size_t o = (size_t)y * (size_t)cw + (size_t)x;
                if (a[x].e == 0u) {
                    continue;
                }
                npx++;
                if (g_apvf.tmp[o] != view[o] && nd++ == 0u) {
                    fx = x;
                    fy = y;
                }
            }
        }
    }
    pspeed_verify(nd, npx, 0, top, cw, bot, fx, fy, 10);
}

int pmod_map_anim_restore(uint32_t *view, int32_t cw, int32_t ch, const PresentRect *rects, int n, int all,
                          PresentRect *out)
{
    int any;
    uint64_t t0;
    uint64_t now;
    uint64_t next = UINT64_MAX;
    memset(out, 0, sizeof *out);
    if (view == NULL || !lp_fit(cw, ch, 0) || !pmod_map_on() || !g_sq_valid || pmod_pack()->terrain.sheet < 0) {
        return 0;
    }
    if (!g_lk.have || g_lk.lpgen != g_lp_gen) {
        if (all) {
            prep_step();                        /* (a reference without a step: the present time's, nothing noted) */
            return ap_pass(view, cw, ch, rects, n, 2, out, &next);
        }
        return pmod_map_anim_put(view, cw, ch, rects, n, out);   /* no step yet: one now */
    }
    t0 = host_now_us();
    now = g_now_ms;
    g_now_ms = g_lk.t;                          /* the composites of the step's time (composite reads it) */
    if (g_step != g_lk.gstep) {
        prep_step();                            /* a compose stepped the table since: made again at the step's time */
        g_lk.gstep = g_step;
    }
    any = ap_pass(view, cw, ch, rects, n, all ? 2 : 1, out, &next);
    if (!all && present_verify_on) {
        lk_verify(view, cw, ch, rects, n);
    }
    g_now_ms = now;
    if (!all && g_map_anim_next == UINT64_MAX && next != UINT64_MAX) {
        g_map_anim_next = step_next(next, t0);  /* (no step to come: the restored pixels' next one) */
    }
    return any;
}
/* ---- MODERN-18 (MODERN-19's D8, pmod.h pmod_map_fog): the zoom layer's fog --------------------------------------------
 * At zoom 0 the core's black in the map window (MATERIAL 0, class CIV) takes the pack's rule (pmod_ui_rule: the
 * smoky fog, a texture tiled in host space).  The layer draws the unexplored area itself, so it takes the same rule
 * here with the same arithmetic: a pixel shows the same fog at every level, and the texture neither seams at squares
 * nor moves with the layer's panning (as at zoom 0, where it stays while the core scrolls). */
static struct {
    const PmodRule *r;
    const PmodPack *pk;
    double fpx, fpy;                /* the layout's logical pixels per host pixel (pmod_compose's fpx, fpy) */
    double kx, ky;                  /* texture pixels per host pixel */
    int32_t file;                   /* the texture's file kept in px (one frame), -1 none */
    uint32_t *px;                   /* its pixels over black (a private copy: the put reads it per pixel and the
                                     * cache may evict between two reads) */
    int32_t w, h;
} g_fog = {NULL, NULL, 0.0, 0.0, 0.0, 0.0, -1, NULL, 0, 0};

int pmod_map_unexplored(uint32_t word, uint8_t index)
{
    return index == PMAP_BLACK &&
           (word == 0u || (w16q_prov_kind(word) == W16_PROV_MATERIAL && w16q_prov_material_index(word) == 0u));
}

void pmod_map_fog_begin(const struct PresentLayout *L)
{
    const PmodPack *pk = pmod_pack();
    int32_t i;
    g_fog.r = NULL;
    g_fog.pk = pk;
    if (pk == NULL || L == NULL || L->sw <= 0 || L->sh <= 0 || L->w <= 0 || L->h <= 0 || pk->material_of[0] >= 0) {
        return;                                 /* a material for index 0 wins at zoom 0 (art_of before the rules) */
    }
    for (i = 0; i < pk->nrules; i++) {
        const PmodRule *r = &pk->rules[i];
        if ((r->kind >= 0 && (uint32_t)r->kind != W16_PROV_MATERIAL) || (r->index >= 0 && r->index != 0) ||
            (r->window_class[0] != '\0' && strcmp(r->window_class, "CIV") != 0)) {
            continue;                           /* pmod_ui_rule's first match for MATERIAL 0 in the map window */
        }
        g_fog.fpx = (double)L->w / (double)L->sw;
        g_fog.fpy = (double)L->h / (double)L->sh;
        g_fog.kx = r->e.sx > 0.0 ? r->e.sx * g_fog.fpx : 1.0;
        g_fog.ky = r->e.sy > 0.0 ? r->e.sy * g_fog.fpy : 1.0;
        if (r->e.fr.n <= 1 && g_fog.file != r->e.file) {
            /* the texture once, over black (the compose's `over` of the rule's texel over the core's black) */
            PmodImg im;
            size_t n;
            size_t k;
            host_free(g_fog.px);
            g_fog.px = NULL;
            g_fog.file = -1;
            if (pmod_img_get(r->e.file, &im) != 0 || im.w < 1 || im.h < 1) {
                return;
            }
            n = (size_t)im.w * (size_t)im.h;
            g_fog.px = (uint32_t *)host_alloc(n * sizeof(uint32_t));
            if (g_fog.px == NULL) {
                return;
            }
            for (k = 0u; k < n; k++) {
                uint32_t c = im.px[k];
                uint32_t a = c >> 24;
                if (a < 255u) {
                    c = ((((c >> 16) & 255u) * a + 127u) / 255u) << 16 | ((((c >> 8) & 255u) * a + 127u) / 255u) << 8 |
                        (((c & 255u) * a + 127u) / 255u);
                }
                g_fog.px[k] = c & 0xFFFFFFu;
            }
            g_fog.w = im.w;
            g_fog.h = im.h;
            g_fog.file = r->e.file;
        }
        g_fog.r = r;
        return;
    }
}

int pmod_map_fog(int32_t hx, int32_t hy, uint32_t *rgb)
{
    const PmodRule *r = g_fog.r;
    PmodImg im;
    double tx;
    double ty;
    uint32_t c;
    uint32_t a;
    if (r == NULL || g_fog.pk != pmod_pack()) {
        return 0;
    }
    if (r->e.fr.n <= 1 && g_fog.px != NULL && g_fog.file == r->e.file) {
        /* MODERN-18: the kept copy, the same texel as below */
        tx = (double)hx * g_fog.kx;
        ty = (double)hy * g_fog.ky;
        tx -= (double)g_fog.w * (double)(int64_t)(tx / g_fog.w);
        ty -= (double)g_fog.h * (double)(int64_t)(ty / g_fog.h);
        *rgb = g_fog.px[(size_t)((int32_t)ty % g_fog.h) * (size_t)g_fog.w + (size_t)((int32_t)tx % g_fog.w)];
        return 1;
    }
    if (pmod_img_get(r->e.fr.n > 1 ? pmod_frame_at(&r->e.fr, r->e.file, pmod_now_ms(), 0u) : r->e.file, &im) != 0 ||
        im.w < 1 || im.h < 1) {
        return 0;
    }
    /* pmod_ui_rule's texture coordinates (texture pixels per logical pixel times the logical pixels per host pixel) */
    tx = (double)hx * (r->e.sx > 0.0 ? r->e.sx * g_fog.fpx : 1.0);
    ty = (double)hy * (r->e.sy > 0.0 ? r->e.sy * g_fog.fpy : 1.0);
    tx -= (double)im.w * (double)(int64_t)(tx / im.w);
    ty -= (double)im.h * (double)(int64_t)(ty / im.h);
    c = im.px[(size_t)((int32_t)ty % im.h) * (size_t)im.w + (size_t)((int32_t)tx % im.w)];
    a = c >> 24;
    if (a < 255u) {                             /* over the core's black, as the compose's `over` */
        c = ((((c >> 16) & 255u) * a + 127u) / 255u) << 16 | ((((c >> 8) & 255u) * a + 127u) / 255u) << 8 |
            (((c & 255u) * a + 127u) / 255u);
    }
    *rgb = c & 0xFFFFFFu;
    return 1;
}

/* ---- MODERN-18 (MODERN-19's D4, pmod.h pmod_ring_compose): the active unit's ring -------------------------------------
 * The ring lies on the ground under the unit's figure: its width four fifths of the instance's, half as tall, its
 * middle at four fifths of the instance's height (the figures' feet); the figure's own coverage stays over it.  The
 * ring image is thin (5 of its 256 columns): reduced to the host's size it is drawn at twice its coverage. */
#define RING_WF 0.8
#define RING_YF 0.82
#define RING_GAIN 2.0
static struct {
    int test;                       /* pmod_test_ring: 1 on, 0 off, -1 pmap's probe state */
    int32_t tqx, tqy;
    int on;                         /* the ring is drawn */
    int32_t qx, qy;                 /* the square's top left (screen) */
    int32_t ai;                     /* the unit's instance: its asset */
    uint32_t pic;                   /* its picture's id */
    int32_t ox, oy;                 /* its picture's origin (screen) */
    double rl, rt, rw, rh;          /* the ring's rectangle (screen) */
    const PmodPack *pk;
    int32_t file;                   /* the pack's "style/ring", -1 none */
    int64_t sdx, sdy;               /* screen minus world at the take (the square's copy in the core's view): the
                                     * zoom layer and its damage place the ring by the world, not by the view now */
} g_ring = {-1, 0, 0, 0, 0, 0, -1, 0u, 0, 0, 0.0, 0.0, 0.0, 0.0, NULL, -1, 0, 0};

static int32_t ring_file(void)
{
    const PmodPack *pk = pmod_pack();
    if (pk != g_ring.pk) {
        g_ring.pk = pk;
        g_ring.file = pk != NULL ? pmod_startup_image("style/ring") : -1;
    }
    return g_ring.file;
}

/* the square of the human's unit the core waits on, in the core's view (screen; *sdx, *sdy: screen minus world): 1,
 * else 0 */
static int ring_square(int32_t *qx, int32_t *qy, int64_t *sdx, int64_t *sdy)
{
    const PmapMap *m = &pmap_g.map;
    int64_t wx;
    int64_t wy;
    int n;
    *sdx = 0;
    *sdy = 0;
    if (g_ring.test >= 0) {
        *qx = g_ring.tqx;
        *qy = g_ring.tqy;
        return g_ring.test;
    }
    if (!pmap_g.ready || !pmap_g.ublink || m->hwnd == 0u || !m->shown || m->iconic) {
        return 0;
    }
    wy = (int64_t)pmap_g.uby * 32;
    for (n = -1; n <= 2; n++) {                 /* the copy of the square in the (unwrapped) view */
        wx = (int64_t)pmap_g.ubx * 32 + (int64_t)n * PMAP_WORLD_W;
        if (pmap_in_view(wx, wy)) {
            *qx = (int32_t)(m->cx + (wx - pmap_g.view.xv));
            *qy = (int32_t)(m->cy + (wy - pmap_g.view.yv));
            *sdx = (int64_t)*qx - wx;
            *sdy = (int64_t)*qy - wy;
            return 1;
        }
    }
    return 0;
}

/* 1 when asset ai is a unit's figure (its file names a unit) */
static int ring_unit_asset(const PmodPack *pk, int32_t ai)
{
    const char *name = ai >= 0 && ai < pk->nassets ? pmod_file_name(pk->assets[ai].e.file) : NULL;
    return name != NULL && strstr(name, "__unit__") != NULL;
}

/* the screen rectangle of instance (ai, ox, oy) grown by 2: what a change of the ring composes again */
static void ring_redo(const PmodPack *pk, int32_t ai, uint32_t pic, int32_t ox, int32_t oy, int64_t sdx, int64_t sdy)
{
    const PmodAsset *a = &pk->assets[ai];
    const PmodPic *pp = pmod_pic(pic);
    PresentRect s;
    s.l = ox + a->x - a->overflow - 2;
    s.t = oy + a->y - a->overflow - 2;
    s.r = ox + a->x + (a->w != 0 ? a->w : (pp != NULL ? pp->w : 32)) + a->overflow + 2;
    s.b = oy + a->y + (a->h != 0 ? a->h : (pp != NULL ? pp->h : 32)) + a->overflow + 2;
    rect_list_add(g_cds, &g_ncds, &s);          /* zoom 0: with the due rectangles (pmod_take_due_n) */
    if (pmap_g.ready && pmap_g.active && pmap_g.level != 0) {
        pmap_layer_damage_world((int64_t)s.l - sdx, (int64_t)s.t - sdy, (int64_t)s.r - sdx, (int64_t)s.b - sdy);
    }
}

static void ring_take(void)
{
    const PmodPack *pk = pmod_pack();
    int32_t qx = 0;
    int32_t qy = 0;
    int32_t ai = -1;
    int32_t ox = 0;
    int32_t oy = 0;
    uint32_t pic = 0u;
    int64_t sdx = 0;
    int64_t sdy = 0;
    int on = 0;
    if (pk != NULL && M.valid && M.top != NULL && ring_file() >= 0 && ring_square(&qx, &qy, &sdx, &sdy)) {
        int32_t y;
        for (y = 0; y < 32 && !on; y++) {
            int32_t x;
            int32_t sy = qy + y;
            if (sy < 0 || sy >= M.h) {
                continue;
            }
            for (x = 0; x < 32 && !on; x++) {
                int32_t sx = qx + x;
                uint32_t w;
                int32_t k = -1;
                if (sx < 0 || sx >= M.w) {
                    continue;
                }
                w = M.top[(size_t)sy * (size_t)M.w + (size_t)sx];
                if (w16q_prov_kind(w) != W16_PROV_PIC ||
                    asset_of(pk, pmod_pic(w16q_prov_pic_id(w)), (int32_t)w16q_prov_pic_x(w),
                             (int32_t)w16q_prov_pic_y(w), &k) == NULL || !ring_unit_asset(pk, k)) {
                    continue;
                }
                ox = sx - (int32_t)w16q_prov_pic_x(w);
                oy = sy - (int32_t)w16q_prov_pic_y(w);
                if (ox + pk->assets[k].x < qx - 8 || ox + pk->assets[k].x > qx + 8 ||
                    oy + pk->assets[k].y < qy - 8 || oy + pk->assets[k].y > qy + 8) {
                    continue;                   /* another unit's figure reaching into the square, or the view and
                                                 * the mirror not yet the same core frame: not this unit */
                }
                on = 1;                         /* the core shows the unit there (its blink's shown phase) */
                ai = k;
                pic = w16q_prov_pic_id(w);
            }
        }
    }
    if (!on) {
        qx = 0;
        qy = 0;
        ai = -1;
        pic = 0u;
        ox = 0;
        oy = 0;
        sdx = 0;
        sdy = 0;
    }
    if (on == g_ring.on && qx == g_ring.qx && qy == g_ring.qy && ai == g_ring.ai && pic == g_ring.pic &&
        ox == g_ring.ox && oy == g_ring.oy && sdx == g_ring.sdx && sdy == g_ring.sdy) {
        return;
    }
    if (g_ring.on && pk != NULL && g_ring.ai < pk->nassets) {
        /* the old ring's pixels composed again, at the place it was drawn */
        ring_redo(pk, g_ring.ai, g_ring.pic, g_ring.ox, g_ring.oy, g_ring.sdx, g_ring.sdy);
    }
    g_ring.on = on;
    g_ring.qx = qx;
    g_ring.qy = qy;
    g_ring.ai = ai;
    g_ring.pic = pic;
    g_ring.ox = ox;
    g_ring.oy = oy;
    g_ring.sdx = sdx;
    g_ring.sdy = sdy;
    if (on) {
        const PmodAsset *a = &pk->assets[ai];
        const PmodPic *pp = pmod_pic(pic);
        double aw = (double)(a->w != 0 ? a->w : (pp != NULL ? pp->w : 32));
        double ah = (double)(a->h != 0 ? a->h : (pp != NULL ? pp->h : 32));
        g_ring.rw = aw * RING_WF;
        g_ring.rh = g_ring.rw / 2.0;
        g_ring.rl = (double)(ox + a->x) + (aw - g_ring.rw) / 2.0;
        g_ring.rt = (double)(oy + a->y) + ah * RING_YF - g_ring.rh / 2.0;
        ring_redo(pk, ai, pic, ox, oy, sdx, sdy);
    }
}

void pmod_test_ring(int on, int32_t qx, int32_t qy)
{
    g_ring.test = on < 0 ? -1 : on != 0;
    g_ring.tqx = qx;
    g_ring.tqy = qy;
    if (on >= 0) {
        ring_take();
    }
}

int pmod_ring_shown(int32_t *ai)
{
    if (ai != NULL) {
        *ai = g_ring.on ? g_ring.ai : -1;
    }
    return g_ring.on;
}

/* the ring over colour *c at screen point (fx, fy) (a host pixel's centre), fp logical pixels per host pixel: 1 when
 * it changed *c.  rim: the ring image at a level near the host's size; fim: the unit's art */
static int ring_over(const PmodImg *rim, double rk, const PmodAsset *a, const PmodImg *fim, int32_t faw, int32_t fah,
                     double fx, double fy, double fp, uint32_t *c)
{
    double rx = (fx - g_ring.rl) / g_ring.rw;
    double ry = (fy - g_ring.rt) / g_ring.rh;
    double ra;
    double cov = 0.0;
    uint32_t k;
    uint32_t o = *c;
    if (rx < 0.0 || ry < 0.0 || rx >= 1.0 || ry >= 1.0) {
        return 0;
    }
    ra = (double)(sample(rim->px, rim->w, rim->h, rx * rim->w, ry * rim->h, rk, rk) >> 24) / 255.0 * RING_GAIN;
    if (ra <= 0.0) {
        return 0;
    }
    ra = ra > 1.0 ? 1.0 : ra;
    if (fim != NULL) {
        /* the figure's coverage there, as the compose samples its art (asset_px, file coordinates over the margin) */
        double lx = fx - (double)(g_ring.ox + a->x - a->overflow);
        double ly = fy - (double)(g_ring.oy + a->y - a->overflow);
        if (lx >= 0.0 && ly >= 0.0 && lx < (double)faw && ly < (double)fah) {
            cov = (double)(asset_px(a, fim, faw, fah, lx, ly, fp, fp) >> 24) / 255.0;
        }
    }
    ra *= 1.0 - cov;
    k = (uint32_t)(ra * 255.0 + 0.5);
    if (k == 0u) {
        return 0;
    }
    {
        uint32_t rc = sample(rim->px, rim->w, rim->h, rx * rim->w, ry * rim->h, rk, rk);
        uint32_t r = (((rc >> 16) & 255u) * k + ((o >> 16) & 255u) * (255u - k) + 127u) / 255u;
        uint32_t g = (((rc >> 8) & 255u) * k + ((o >> 8) & 255u) * (255u - k) + 127u) / 255u;
        uint32_t b = ((rc & 255u) * k + (o & 255u) * (255u - k) + 127u) / 255u;
        *c = (r << 16) | (g << 8) | b;
    }
    return 1;
}

/* floor and ceil of a double to int32 (no math.h here) */
static int32_t ring_floor(double x)
{
    int32_t i = (int32_t)x;
    return (double)i > x ? i - 1 : i;
}

static int32_t ring_ceil(double x)
{
    int32_t i = (int32_t)x;
    return (double)i < x ? i + 1 : i;
}

/* r := r and c; 0 when empty */
static int ring_and(PresentRect *r, const PresentRect *c)
{
    r->l = r->l > c->l ? r->l : c->l;
    r->t = r->t > c->t ? r->t : c->t;
    r->r = r->r < c->r ? r->r : c->r;
    r->b = r->b < c->b ? r->b : c->b;
    return r->r > r->l && r->b > r->t;
}

/* the host pixels the ring was drawn into last, by its rectangle and geometry: a pixel whose colour is still the one
 * drawn is not drawn again (an alpha ring drawn twice would brighten), any other is (composed or put since) */
typedef struct RingKey {
    PresentRect h;
    int layer;
    int32_t ai, ox, oy;
    int64_t g0, g1, g2, g3;
    int64_t l0, l1;
} RingKey;
static struct {
    RingKey k;
    uint32_t *outc;
    uint8_t *ok;
    size_t cap;
} g_rb;

/* the pack changed (pmod_comp_reset through mc_free): the ring and the fog name the old pack's entries; pmod_pack()
 * is the same address for every pack, so the ring's image is looked up again */
static void ring_free(void)
{
    host_free(g_rb.outc);
    host_free(g_rb.ok);
    memset(&g_rb, 0, sizeof g_rb);
    g_ring.pk = NULL;
    g_ring.file = -1;
    g_ring.on = 0;
    g_ring.ai = -1;
    g_fog.r = NULL;
    g_fog.pk = NULL;
    host_free(g_fog.px);
    g_fog.px = NULL;
    g_fog.file = -1;
}

/* the buffer for the ring's whole host rectangle h in geometry (layer, a0..a7): kept while they stay, else empty */
static int ring_keep(const PresentRect *h, int layer, int64_t a0, int64_t a1, int64_t a2, int64_t a3, int64_t a4,
                     int64_t a5, int64_t a6, int64_t a7)
{
    size_t n = (size_t)(h->r - h->l) * (size_t)(h->b - h->t);
    RingKey k;
    memset(&k, 0, sizeof k);
    k.h = *h;
    k.layer = layer;
    k.ai = g_ring.ai;
    k.ox = g_ring.ox;
    k.oy = g_ring.oy;
    k.g0 = a0;
    k.g1 = a1;
    k.g2 = a2 + a6;
    k.g3 = a3 + a7;
    k.l0 = a4;
    k.l1 = a5;
    if (memcmp(&k, &g_rb.k, sizeof g_rb.k) == 0 && g_rb.ok != NULL) {
        return 1;
    }
    if (n > g_rb.cap) {
        host_free(g_rb.outc);
        host_free(g_rb.ok);
        g_rb.outc = (uint32_t *)host_alloc(n * sizeof(uint32_t));
        g_rb.ok = (uint8_t *)host_alloc(n);
        g_rb.cap = n;
    }
    memset(g_rb.ok, 0, n);
    g_rb.k = k;
    return 1;
}

/* host pixel (hx, hy) at screen point (fx, fy): the ring over it unless it shows what was drawn there */
static void ring_px(uint32_t *view, int32_t cw, int32_t hx, int32_t hy, double fx, double fy, const PmodImg *rim,
                    double rk, const PmodAsset *a, const PmodImg *fim, int32_t faw, int32_t fah, double fp,
                    PresentRect *wrote)
{
    uint32_t *d = view + (size_t)hy * (size_t)cw + (size_t)hx;
    size_t i = (size_t)(hy - g_rb.k.h.t) * (size_t)(g_rb.k.h.r - g_rb.k.h.l) + (size_t)(hx - g_rb.k.h.l);
    uint32_t c = *d & 0xFFFFFFu;
    if (g_rb.ok[i] && g_rb.outc[i] == c) {
        return;
    }
    if (ring_over(rim, rk, a, fim, faw, fah, fx, fy, fp, &c)) {
        *d = c;
        grow_px(wrote, hx, hy);
    }
    g_rb.outc[i] = c;
    g_rb.ok[i] = 1u;
}

void pmod_ring_compose(uint32_t *view, int32_t cw, int32_t ch, const struct PresentLayout *L, PresentRect *out)
{
    const PmodPack *pk = pmod_pack();
    const PmodAsset *a;
    const PmodPic *pp;
    PmodImg rim;
    PmodImg fim;
    const PmodImg *fp_im = NULL;
    PresentRect h;
    PresentRect wrote;
    int32_t faw;
    int32_t fah;
    int layer;
    int level = 0;
    double fp;
    double rk;
    int32_t hx;
    int32_t hy;
    if (!g_ring.on || pk == NULL || view == NULL || out == NULL || L == NULL || L->sw <= 0 || L->sh <= 0 ||
        L->w <= 0 || L->h <= 0 || present_rect_empty(out) || g_ring.ai < 0 || g_ring.ai >= pk->nassets ||
        ring_file() < 0 || !present_modern_active() || pwl_showing()) {
        return;
    }
    layer = pmap_g.ready && pmap_g.active && pmap_g.level != 0 && pmap_g.geo.valid &&
            pmap_g.lprof == PRESENT_PROFILE_WINDOWS && cw == pmap_g.geo.L.cw && ch == pmap_g.geo.L.ch;
    a = &pk->assets[g_ring.ai];
    pp = pmod_pic(g_ring.pic);
    faw = (a->w != 0 ? a->w : (pp != NULL ? pp->w : 32)) + 2 * a->overflow;
    fah = (a->h != 0 ? a->h : (pp != NULL ? pp->h : 32)) + 2 * a->overflow;
    if (pmod_img_get(a->e.file, &fim) == 0 && fim.w > 0 && fim.h > 0) {
        fp_im = &fim;
    }
    fp = layer ? (double)pmap_g.geo.nx / (double)pmap_g.geo.dx : (double)L->w / (double)L->sw;
    /* the ring image's level: about two image pixels a host pixel at most */
    rk = 256.0 / g_ring.rw * fp;
    while (rk > 2.0 && level < PMOD_LEVELS - 1) {
        rk /= 2.0;
        level++;
    }
    if (pmod_img_level(g_ring.file, level, &rim) != 0 || rim.w < 1 || rim.h < 1) {
        return;
    }
    rk = (double)rim.w / g_ring.rw * fp;
    memset(&wrote, 0, sizeof wrote);
    if (!layer) {
        /* zoom 0: the frame's layout */
        h.l = L->ox + ring_floor(g_ring.rl * L->sw / L->w) - 1;
        h.t = L->oy + ring_floor(g_ring.rt * L->sh / L->h) - 1;
        h.r = L->ox + ring_ceil((g_ring.rl + g_ring.rw) * L->sw / L->w) + 1;
        h.b = L->oy + ring_ceil((g_ring.rt + g_ring.rh) * L->sh / L->h) + 1;
        present_rect_clip(&h, cw, ch);
        if (present_rect_empty(&h) || !ring_keep(&h, 0, L->ox, L->oy, L->sw, L->sh, L->w, L->h, 0, 0) ||
            !ring_and(&h, out)) {
            return;
        }
        for (hy = h.t; hy < h.b; hy++) {
            double fy = ((double)(hy - L->oy) + 0.5) * L->h / L->sh;
            int32_t sy = ring_floor(fy);
            for (hx = h.l; hx < h.r; hx++) {
                double fx = ((double)(hx - L->ox) + 0.5) * L->w / L->sw;
                int32_t sx = ring_floor(fx);
                uint32_t w;
                if (sx < 0 || sy < 0 || sx >= M.w || sy >= M.h) {
                    continue;
                }
                w = M.top[(size_t)sy * (size_t)M.w + (size_t)sx];
                if ((w16q_prov_kind(w) != W16_PROV_TILE && w16q_prov_kind(w) != W16_PROV_PIC) ||
                    (g_ring.test < 0 && !pmap_point_own(sx, sy))) {
                    continue;                   /* the map's own pixel only (no window, menu or text over it; MODERN-46:
                                                   nor a frameless window's frame rows, pmap_point_own) */
                }
                ring_px(view, cw, hx, hy, fx, fy, &rim, rk, a, fp_im, faw, fah, fp, &wrote);
            }
        }
    } else {
        /* the zoom layer: its geometry (world pixels per host pixel nx / dx); the ring in the world, the square's copy
         * in the core's view at the take (the screen point of a world point: plus sdx, sdy) */
        const PmapGeo *g = &pmap_g.geo;
        double wl = g_ring.rl - (double)g_ring.sdx;
        double wt = g_ring.rt - (double)g_ring.sdy;
        int i;
        h.l = g->rc.l + ring_floor((wl - g->xo) * (double)g->dx / (double)g->nx) - 1;
        h.t = g->rc.t + ring_floor((wt - g->yo) * (double)g->dy / (double)g->ny) - 1;
        h.r = g->rc.l + ring_ceil((wl + g_ring.rw - g->xo) * (double)g->dx / (double)g->nx) + 1;
        h.b = g->rc.t + ring_ceil((wt + g_ring.rh - g->yo) * (double)g->dy / (double)g->ny) + 1;
        present_rect_clip(&h, cw, ch);
        if (present_rect_empty(&h) ||
            !ring_keep(&h, 1, g->xo, g->yo, (int32_t)g->rc.l, (int32_t)g->rc.t, g_ring.sdx, g_ring.sdy,
                       g->nx * 65536 + g->dx, g->ny * 65536 + g->dy) ||
            !ring_and(&h, out)) {
            return;
        }
        for (i = 0; i < pmap_g.nrects; i++) {
            PresentRect p = h;
            if (!ring_and(&p, &pmap_g.rects[i])) {
                continue;                       /* the layer's visible parts only */
            }
            for (hy = p.t; hy < p.b; hy++) {
                double wy = (double)g->yo + ((double)(hy - g->rc.t) + 0.5) * (double)g->ny / (double)g->dy;
                double fy = wy + (double)g_ring.sdy;
                for (hx = p.l; hx < p.r; hx++) {
                    double wx = (double)g->xo + ((double)(hx - g->rc.l) + 0.5) * (double)g->nx / (double)g->dx;
                    double fx = wx + (double)g_ring.sdx;
                    ring_px(view, cw, hx, hy, fx, fy, &rim, rk, a, fp_im, faw, fah, fp, &wrote);
                }
            }
        }
    }
    if (!present_rect_empty(&wrote)) {
        present_rect_union(out, &wrote);
    }
}
#endif /* CIV_OBSERVER */

/* MODERN-03c: a zoom-layer pixel drawn from a shape block whose bytes carried PIC claims (pmap_win.c) */
static int map_sprite_b(uint32_t word, uint8_t index, int64_t wx, int64_t wy, PmodWorldAt at, uint32_t u, uint32_t v,
                        double fp, uint32_t under, uint32_t *rgb)
{
    const PmodPack *pk = pmod_pack();
    int subst = 0;
    int ok = 0;
    int blend = PMOD_BLEND_NORMAL;
    uint32_t art;
    Px p;
    if (!present_modern_active() || pk == NULL || pk->nassets <= 0 || w16q_prov_kind(word) != W16_PROV_PIC ||
        !pmod_verify(word, index, &subst)) {
        return 0;
    }
    memset(&p, 0, sizeof p);
    p.sx = -1;                                  /* no neighbouring words: the draw's step is 1 */
    p.sy = -1;
    p.u = u;
    p.v = v;
    p.fpx = fp;
    p.fpy = fp;
    p.civ = ((uint32_t)M.rgb[3 * index] << 16) | ((uint32_t)M.rgb[3 * index + 1] << 8) | M.rgb[3 * index + 2];
    p.civ_i1 = (int16_t)(index + 1);
    p.subst = subst;
    p.wat = at;                                 /* 10.17: the sprite's civ colour from the world canvas */
    p.wx = wx;
    p.wy = wy;
    g_no_anim = 1;                              /* the zoom layer redraws on its own damage, not the view's */
    art = art_of(pk, word, &p, &ok, &blend);
    g_no_anim = 0;
    if (!ok) {
        return 0;
    }
    *rgb = over(art, under, blend);
    return 1;
}

/* MODERN-42: map_in, map_out around it */
int pmod_map_sprite(uint32_t word, uint8_t index, int64_t wx, int64_t wy, PmodWorldAt at, uint32_t u, uint32_t v,
                    double fp, uint32_t under, uint32_t *rgb)
{
    int r;
    map_in();
    r = map_sprite_b(word, index, wx, wy, at, u, v, fp, under, rgb);
    map_out();
    return r;
}
