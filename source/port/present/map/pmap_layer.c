/*
 * pmap_layer.c - the map layer's clip, index image, composition into the view and damage
 * (pmap.h; extension M, claude/port/docs/verify/ext-d1-draft-D.md 5, 17 A-1, A-2).  Portable C
 * (prompt 1).
 *
 * The layer is active when (5.1): the level is not 0; a profile that can show it is visible (the
 * Windows profile; from D6d also the DOS profile, below); the host view has a layout; the map
 * window exists, is shown and not iconic; its client's visible region has 1..64 rectangles; the view
 * snapshot's client size equals the window's (between a host resize and the core's WM_SIZE handling
 * they differ).  Each inactive reason is a counter, never an error.
 *
 * Clip (5.2): the visible region's rectangles in host pixels (present_host_rect_inner), less the
 * move or size outline's band while it is shown.  Composition (5.3): an index image over the clip's
 * bounding box; each host pixel shows world pixel (X(hx), Y(hy)): in view the mirror M, beyond the
 * poles black, else the ring (the world canvas, pmap_world.c).  Under fit with the sharp filter (5.4) the image is
 * XRGB with area weights over world pixels.  pmap_overlay writes it into the view inside the clip
 * only: where the scaler just wrote (re-overlay) and where the layer itself changed (damage, 5.5).
 * A clip that changes, or a layer that goes, gives its old area back to the base frame
 * (pmap_restore), which present.c scales before the overlay.  Nothing here reads the emulation:
 * pmap_on_core_present (pmap_inview.c) read it inside the guard.
 *
 * Extension D6d (draft D 5 with the DOS source, 6.2, 14.7, 14.9; A-6): the layer serves both profiles.  The
 * geometry and the clip ("live") depend only on the map window, the view, the level and the layout of a frame of
 * the core's size in the view (pmap_core_layout, whatever frame is shown), and are evaluated at every core present
 * and every tick in every profile (pmap_inview.c), besides every show, so they evolve alike whichever profile is
 * visible (7.4).  The image is drawn ("active") for the visible profile when the view is laid out for that frame:
 * the Windows profile with M, G_win and the core's palette; the DOS profile while it presents its A frame
 * (pmap_dos_frame_ok) with M_dos, G_dos and the play palette (pdos_play_rgb8), converted again at each of the
 * palette's steps (14.7; under fit sharp the XRGB image is rendered again, M's deviation).  A change of the drawn
 * profile renders the whole clip.  pmap_layer_sample renders a profile's layer on demand for profiles.log's
 * per-profile `map` hashes, whichever profile is visible.
 *
 * Extension SNZ (OPT-GFX-SNES-04, docs/snes-graphics-record.md 15): the SNES profile's layer while its play frame
 * sets its sources (pmap_snes_source): the frame's client mirror in its extent, black beyond the poles, the SNES
 * world canvas else, with the SNES palette (converted again at each of the waves' steps, as the DOS palette's).
 */
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "dos/pdos_compose.h"                  /* extension D6fS-a: PDOS_EXCL_MAX */
#include "host.h"
#include "input.h"
#include "pmap_int.h"
#include "pmod.h"                              /* MODERN-03b */
#include "present.h"
#include "prov.h"                              /* MODERN-18: W16_PROV_TILE */
#include "pspeed.h"                            /* MODERN-41: the verify mode's X lines */
#include "ptrace.h"                            /* MODERN-44: the verify mode's notes of a kept pixel's difference */
#include "w16_obs.h"
#include "wl.h"                          /* extension WL */

#if CIV_OBSERVER

static int rect_empty(const PresentRect *r)
{
    return r->r <= r->l || r->b <= r->t;
}

static int rect_and(PresentRect *out, const PresentRect *a, const PresentRect *b)
{
    out->l = a->l > b->l ? a->l : b->l;
    out->t = a->t > b->t ? a->t : b->t;
    out->r = a->r < b->r ? a->r : b->r;
    out->b = a->b < b->b ? a->b : b->b;
    return !rect_empty(out);
}

/* MODERN-44 (the trace's diagnosis): r's pixels (0: empty) */
static int64_t rect_area(const PresentRect *r)
{
    return rect_empty(r) ? 0 : (int64_t)(r->r - r->l) * (int64_t)(r->b - r->t);
}

static int rect_eq(const PresentRect *a, const PresentRect *b)
{
    return a->l == b->l && a->t == b->t && a->r == b->r && a->b == b->b;
}

static void geo_free(PmapGeo *g)
{
    if (g->col != NULL) {
        host_free(g->col);
    }
    if (g->row != NULL) {
        host_free(g->row);
    }
    present_taps_free(&g->tx);
    present_taps_free(&g->ty);
    memset(g, 0, sizeof *g);
}

/* ---- MODERN-41 (docs/modern-performance.md 20): the Modern put's pixels kept ----------------------------------------
 * put_modern draws every host pixel of the layer again from the pack (the terrain, the cities, the covers, the
 * sprites, the fog), one at a time on the game's thread; every show that wrote over the layer (the whole view at a
 * compose) put it again: about 2.4 s a show at zoom +1 on a 2560 x 1528 screen (the user's video of 2026-11-07).
 * The put's result is a function of the image's pixels (made again by render: their rectangle forgotten here), the
 * pack's state (pmod_map_epoch) and, for the pixels left classic or drawn over the classic pixel, the palette (a
 * reconvert forgets those). A kept pixel is copied; the animated terrain over it is sampled again afterwards at its
 * present frame (pmod_map_anim_put over the rectangles copied), as its marks stay from the put that kept it. */
static uint32_t *g_mm;                  /* the box's pixels as put_modern left them (img_w x img_h) */
static uint8_t *g_mmf;                  /* MM_* per pixel */
static int32_t g_mm_w;
static int32_t g_mm_h;
static uint32_t g_mm_epoch;
static int g_mm_live;                   /* the flags describe the present image */
static PresentRect g_mm_copied;         /* the host pixels copied by this overlay's puts */
/* MM_CLASSIC: kept, made of the classic pixel (palette); MODERN-42: MM_FOG: kept, the fog's texture, which lies in host
 * space (a shift forgets it) */
enum { MM_NONE = 0, MM_KEPT = 1, MM_CLASSIC = 2, MM_FOG = 3 };
/* MODERN-44 (F1 of the audit docs/modern-performance-audit-20261108.md; pmap_overlay): the picture published from a
 * complete source, kept while the source is not complete */
static int g_pub;                       /* the image (and g_mm) hold a complete published picture for the box */
static int g_holding;                   /* the overlay running keeps the last complete picture */
static uint8_t *g_mmp;                  /* 1: the kept pixel forgotten at the next publication (g_mm_w x g_mm_h) */
static int g_mmp_any;
static int g_fg_all;                    /* every kept pixel forgotten at the next publication */
static int g_geo_pend;                  /* the geometry changed: moved (or rendered whole) at the next publication */
static const char *g_geo_why;           /* its F-line cause (NULL: by the geometry) */
static int g_geo_content;               /* the content changed (a cause named): rendered whole, never shifted */
static int g_vk_stale;                  /* pmap_layer_verify_kept's request (0: none) */
static int g_hold_ep;                   /* a hold (the source not complete) since g_hold_t0 */
static int g_hold_late;
static uint64_t g_hold_t0;
static uint64_t g_holds;                /* the holds begun (a count for tests) */
static uint64_t g_n_hold_ovl;           /* the overlays that kept the picture (a count for tests) */
static uint64_t g_stale13;              /* the completed-source check's bad pixels (a count for tests) */
static struct {
    int set;
    int32_t l;
    int32_t t;
    int32_t xo;
    int32_t yo;
    int64_t nx;
    int64_t dx;
    int64_t ny;
    int64_t dy;
} g_shown;                              /* the published geometry (pmap_layer_shown_xy) */

static void mm_free(void)
{
    host_free(g_mm);
    host_free(g_mmf);
    host_free(g_mmp);                   /* MODERN-44 */
    g_mmp = NULL;
    g_mmp_any = 0;
    g_fg_all = 0;
    g_mm = NULL;
    g_mmf = NULL;
    g_mm_w = 0;
    g_mm_h = 0;
    g_mm_live = 0;
}

/* the kept pixels of box rectangle r forgotten (all of them: r NULL) */
static void mm_forget(const PresentRect *r)
{
    int32_t y;
    if (g_mmf == NULL || !g_mm_live) {
        return;
    }
    if (r == NULL) {
        memset(g_mmf, MM_NONE, (size_t)g_mm_w * (size_t)g_mm_h);
        return;
    }
    for (y = r->t; y < r->b; y++) {
        int32_t by = y - pmap_g.box.t;
        int32_t l = r->l - pmap_g.box.l;
        int32_t rr = r->r - pmap_g.box.l;
        l = l < 0 ? 0 : l;
        rr = rr > g_mm_w ? g_mm_w : rr;
        if (by >= 0 && by < g_mm_h && l < rr) {
            memset(g_mmf + (size_t)by * (size_t)g_mm_w + (size_t)l, MM_NONE, (size_t)(rr - l));
        }
    }
}

/* a palette step (a reconvert): the pixels made of the classic pixel forgotten */
static void mm_forget_classic(void)
{
    size_t i;
    size_t n = (size_t)g_mm_w * (size_t)g_mm_h;
    if (g_mmf == NULL || !g_mm_live) {
        return;
    }
    for (i = 0; i < n; i++) {
        if (g_mmf[i] == MM_CLASSIC) {
            g_mmf[i] = MM_NONE;
        }
    }
}

/* MODERN-44 (F1): a damage's kept pixels (all: r NULL) forgotten; while the layer keeps its last complete picture (one
 * published, the source not complete: pmap_src_ready 0) marked instead, forgotten at the next publication (fg_apply,
 * before it moves the picture): the overlays that keep the picture copy them as published */
static void mm_forget_defer(const PresentRect *r)
{
    int32_t y;
    if (g_mmf == NULL || !g_mm_live) {
        return;
    }
    if (!g_pub || pmap_src_ready()) {
        mm_forget(r);
        return;
    }
    if (r == NULL) {
        g_fg_all = 1;
        return;
    }
    if (g_mmp == NULL) {
        g_mmp = (uint8_t *)host_alloc((size_t)g_mm_w * (size_t)g_mm_h);
        if (g_mmp == NULL) {
            mm_forget(r);
            return;
        }
        memset(g_mmp, 0, (size_t)g_mm_w * (size_t)g_mm_h);
    }
    for (y = r->t; y < r->b; y++) {
        int32_t by = y - pmap_g.box.t;
        int32_t l = r->l - pmap_g.box.l;
        int32_t rr = r->r - pmap_g.box.l;
        l = l < 0 ? 0 : l;
        rr = rr > g_mm_w ? g_mm_w : rr;
        if (by >= 0 && by < g_mm_h && l < rr) {
            memset(g_mmp + (size_t)by * (size_t)g_mm_w + (size_t)l, 1, (size_t)(rr - l));
            g_mmp_any = 1;
        }
    }
}

/* MODERN-44: the forgets marked while the picture was kept, made */
static void fg_apply(void)
{
    size_t n = (size_t)g_mm_w * (size_t)g_mm_h;
    size_t i;
    if (g_fg_all) {
        mm_forget(NULL);
    } else if (g_mmp_any && g_mmp != NULL && g_mmf != NULL && g_mm_live) {
        for (i = 0; i < n; i++) {
            if (g_mmp[i]) {
                g_mmf[i] = MM_NONE;
            }
        }
    }
    if (g_mmp_any && g_mmp != NULL) {
        memset(g_mmp, 0, n);
    }
    g_mmp_any = 0;
    g_fg_all = 0;
}

/* at a Modern put: the kept pixels for the present image and pack (made, or forgotten), 1 when they may be used */
static int mm_ready(void)
{
    if (g_mm == NULL || g_mm_w != pmap_g.img_w || g_mm_h != pmap_g.img_h) {
        size_t n = (size_t)pmap_g.img_w * (size_t)pmap_g.img_h;
        mm_free();
        if (n == 0u) {
            return 0;
        }
        g_mm = (uint32_t *)host_alloc(n * sizeof(uint32_t));
        g_mmf = (uint8_t *)host_alloc(n);
        if (g_mm == NULL || g_mmf == NULL) {
            mm_free();
            return 0;
        }
        g_mm_w = pmap_g.img_w;
        g_mm_h = pmap_g.img_h;
        memset(g_mmf, MM_NONE, n);
        g_mm_epoch = pmod_map_epoch();
        g_mm_live = 1;
        return 1;
    }
    if (g_holding && g_mm_live) {
        return 1;                       /* MODERN-44: the kept picture stays (a new pack: at the next publication) */
    }
    if (!g_mm_live || g_mm_epoch != pmod_map_epoch()) {
        ptrace_note("mm-clr", g_mm_live, (int32_t)g_mm_epoch, (int32_t)pmod_map_epoch(), 0);   /* MODERN-44 (trace) */
        memset(g_mmf, MM_NONE, (size_t)g_mm_w * (size_t)g_mm_h);
        g_mm_epoch = pmod_map_epoch();
        g_mm_live = 1;
    }
    return 1;
}
/* ---- unit ZF (docs/ext-ZF-record.md): the levels whose world pixels are not whole numbers of host pixels ----
 * Nearest pixels would be uneven there (some one host pixel wider than others), and at a scale below one would leave
 * world pixels out.  So the layer is put with area weights, the sharp filter's rule (scale.h): a host pixel is the
 * average of the world pixels it covers, so every world pixel has the same size and only host pixels on a boundary
 * are mixed.  The index image stays the nearest one (the clip, the palette's steps, the shift, the Modern put and the
 * logs work on it); beside it the world image g_wm holds the indices of the world pixels the box shows, rendered with
 * it, moved with it and, while the source is not complete, kept with it: the put never reads the sources.
 * Not mixed (g_mix 0): the Modern put, which samples its own art at any scale, and Scale2x / Scale3x where a pixel of
 * the art has parts to give (their rules compare exact colours). */
static uint8_t *g_wm;                   /* g_ww x g_wh indices; world column xo + g_wc + x, row yo + g_wr + y */
static int32_t g_wc;
static int32_t g_wr;
static int32_t g_ww;
static int32_t g_wh;
static int g_mix;                       /* the layer is put with the weights (evaluated by each publishing overlay) */

static void wm_free(void)
{
    host_free(g_wm);
    g_wm = NULL;
    g_ww = 0;
    g_wh = 0;
}

static int mix_on(void)
{
    const PmapGeo *g = &pmap_g.geo;
    int32_t q = pmap_g.lprof == PRESENT_PROFILE_DOS ? 2 : 1;    /* world pixels per art pixel */
    int policy = 0;
    int filter = 0;
    int aspect = 0;
    if (!g->mix || (pmap_g.lprof == PRESENT_PROFILE_WINDOWS && pmod_map_on())) {
        return 0;
    }
    present_get_options(&policy, &filter, &aspect);
    return !(filter == PRESENT_SCALENX && q * g->dx >= 2 * g->nx && q * g->dy >= 2 * g->ny);
}
/* ---- (its render and put below) ---- */

static const uint32_t *palette_of(int prof);
static void put_base(uint32_t *d, int32_t hy, int32_t l, int32_t r, const uint32_t *pal);
static void put_modern(uint32_t *d, uint8_t *f, int32_t hy, int32_t l, int32_t r, int32_t cw);
/* MODERN-44 (the verify mode's diagnosis, the trace's mmv notes): while mm_verify puts its reference, put_modern's
 * branch for each pixel of the row it puts (MMB_*); NULL otherwise (the overlay's puts, the pool's bands) */
static uint8_t *g_mm_br;
enum { MMB_NONE = 0, MMB_CITY, MMB_WORLD, MMB_COVER, MMB_UCOVER, MMB_SPRITE, MMB_TILE, MMB_FOG, MMB_CLASSIC, MMB_N };

/* the verify mode (present.h present_verify_on, a diagnosis): the n rectangles the overlay copied kept pixels into
 * (the animated terrain sampled again) put afresh into a copy and compared with the view: an X line with stale 2;
 * MODERN-44: with stale `stale` (pmap_layer_verify_kept's code for the whole layer); the animated terrain's reference
 * is putcost's pmod_map_anim_restore (all), every marked pixel at the last step */
static void mm_verify(const uint32_t *view, int32_t cw, int32_t ch, const PresentRect *cr, int n, int stale)
{
    static uint32_t *tmp;
    static size_t tmp_n;
    size_t need = (size_t)cw * (size_t)ch;
    uint64_t ndiff = 0u;
    uint64_t npx = 0u;
    int32_t fx = -1;
    int32_t fy = -1;
    int32_t kinds[5] = {0, 0, 0, 0, 0};         /* MODERN-44: the differing pixels by their flag (MM_*; 4: none) */
    static uint8_t *br;                         /* MODERN-44: the reference's put_modern branch per pixel (MMB_*) */
    static size_t br_n;
    int32_t bk[MMB_N];                          /* the differing pixels by that branch */
    int32_t bx_[MMB_N];                         /* each branch's first differing pixel */
    int32_t by_[MMB_N];
    uint64_t ndiff0 = 0u;                       /* the differing pixels before the animated terrain's restore */
    PresentRect all;
    PresentRect fa;
    int k;
    if (need > tmp_n) {
        host_free(tmp);
        tmp = (uint32_t *)host_alloc(need * sizeof(uint32_t));
        tmp_n = tmp != NULL ? need : 0u;
    }
    if (tmp == NULL) {
        return;
    }
    if (ptrace_on && need > br_n) {
        host_free(br);
        br = (uint8_t *)host_alloc(need);
        br_n = br != NULL ? need : 0u;
    }
    memset(bk, 0, sizeof bk);
    memset(bx_, 0, sizeof bx_);
    memset(by_, 0, sizeof by_);
    memset(&all, 0, sizeof all);
    pmod_map_cover_begin();
    pmod_map_fog_begin(&pmap_g.geo.L);
    for (k = 0; k < n; k++) {
        int32_t hy;
        for (hy = cr[k].t; hy < cr[k].b; hy++) {
            uint32_t *d = tmp + (size_t)hy * (size_t)cw + (size_t)cr[k].l;
            put_base(d, hy, cr[k].l, cr[k].r, palette_of(pmap_g.lprof));
            if (ptrace_on && br != NULL) {
                g_mm_br = br + (size_t)hy * (size_t)cw + (size_t)cr[k].l;
                memset(g_mm_br, MMB_NONE, (size_t)(cr[k].r - cr[k].l));
            }
            put_modern(d, NULL, hy, cr[k].l, cr[k].r, cw);
            g_mm_br = NULL;
        }
        present_rect_union(&all, &cr[k]);
    }
    if (ptrace_on) {
        for (k = 0; k < n; k++) {               /* MODERN-44: before the restore (the trace's mmv-r) */
            int32_t hy;
            for (hy = cr[k].t; hy < cr[k].b; hy++) {
                int32_t hx;
                for (hx = cr[k].l; hx < cr[k].r; hx++) {
                    size_t o = (size_t)hy * (size_t)cw + (size_t)hx;
                    ndiff0 += ((tmp[o] ^ view[o]) & 0xFFFFFFu) != 0u;
                }
            }
        }
    }
    (void)pmod_map_anim_restore(tmp, cw, ch, cr, n, 1, &fa);   /* MODERN-44 (putcost's F3) */
    for (k = 0; k < n; k++) {
        int32_t hy;
        for (hy = cr[k].t; hy < cr[k].b; hy++) {
            int32_t hx;
            for (hx = cr[k].l; hx < cr[k].r; hx++) {
                size_t o = (size_t)hy * (size_t)cw + (size_t)hx;
                npx++;
                if (((tmp[o] ^ view[o]) & 0xFFFFFFu) != 0u) {
                    int32_t bx = hx - pmap_g.box.l;
                    int32_t by = hy - pmap_g.box.t;
                    int fk = 4;
                    if (ndiff == 0u) {
                        fx = hx;
                        fy = hy;
                    }
                    ndiff++;
                    if (g_mmf != NULL && g_mm_live && bx >= 0 && by >= 0 && bx < g_mm_w && by < g_mm_h) {
                        fk = g_mmf[(size_t)by * (size_t)g_mm_w + (size_t)bx] & 3;
                    }
                    kinds[fk]++;
                    if (ptrace_on && br != NULL) {
                        int b = br[o] < MMB_N ? br[o] : MMB_NONE;
                        if (bk[b]++ == 0) {
                            bx_[b] = hx;
                            by_[b] = hy;
                        }
                    }
                }
            }
        }
    }
    pspeed_verify(ndiff, npx, all.l, all.t, all.r, all.b, fx, fy, stale);
    if (ndiff > 0u) {                           /* MODERN-44: the trace's notes (--trace): the first, the kinds */
        size_t o = (size_t)fy * (size_t)cw + (size_t)fx;
        ptrace_note("mmv", fx, fy, (int32_t)(view[o] & 0xFFFFFFu), (int32_t)(tmp[o] & 0xFFFFFFu));
        ptrace_note("mmv-k", kinds[MM_NONE], kinds[MM_KEPT], kinds[MM_CLASSIC], kinds[MM_FOG]);
        ptrace_note("mmv-b", (int32_t)g_holding, (int32_t)g_pub, pmap_g.lprof, n);
        if (br != NULL) {
            /* MODERN-44 (putcost's request): the reference's branch of the differing pixels (mmv-br0: none, city,
             * world, world under a cover; mmv-br1: under a claim with a cover, sprite, a tile claim, fog; mmv-br2:
             * classic, the count before the restore), then each branch's first: mmv-e branch x y flag, mmv-v view
             * fresh (the view's flag: MM_*, 4 none) */
            int b;
            ptrace_note("mmv-br0", bk[MMB_NONE], bk[MMB_CITY], bk[MMB_WORLD], bk[MMB_COVER]);
            ptrace_note("mmv-br1", bk[MMB_UCOVER], bk[MMB_SPRITE], bk[MMB_TILE], bk[MMB_FOG]);
            ptrace_note("mmv-br2", bk[MMB_CLASSIC], (int32_t)(ndiff0 > 0x7FFFFFFFu ? 0x7FFFFFFFu : ndiff0), 0, 0);
            for (b = 0; b < MMB_N; b++) {
                if (bk[b] > 0) {
                    size_t q = (size_t)by_[b] * (size_t)cw + (size_t)bx_[b];
                    int32_t ex = bx_[b] - pmap_g.box.l;
                    int32_t ey = by_[b] - pmap_g.box.t;
                    int32_t fl = 4;
                    if (g_mmf != NULL && g_mm_live && ex >= 0 && ey >= 0 && ex < g_mm_w && ey < g_mm_h) {
                        fl = g_mmf[(size_t)ey * (size_t)g_mm_w + (size_t)ex] & 3;
                    }
                    ptrace_note("mmv-e", b, bx_[b], by_[b], fl);
                    ptrace_note("mmv-v", (int32_t)(view[q] & 0xFFFFFFu), (int32_t)(tmp[q] & 0xFFFFFFu), 0, 0);
                }
            }
        }
    }
}
/* ---- end of MODERN-41 ---- */

static void img_free(void)
{
    mm_free();                          /* MODERN-41 */
    if (pmap_g.img != NULL) {
        host_free(pmap_g.img);
    }
    if (pmap_g.img32 != NULL) {
        host_free(pmap_g.img32);
    }
    wm_free();                          /* unit ZF */
    pmap_g.img = NULL;
    pmap_g.img32 = NULL;
    pmap_g.img_w = 0;
    pmap_g.img_h = 0;
    g_pub = 0;                          /* MODERN-44: no published picture */
    g_shown.set = 0;
}

void pmap_layer_free(void)
{
    geo_free(&pmap_g.geo);
    mm_free();                                  /* MODERN-41 */
    img_free();
    pmap_g.nrects = 0;
    memset(&pmap_g.box, 0, sizeof pmap_g.box);
    memset(&pmap_g.dmg, 0, sizeof pmap_g.dmg);
    pmap_g.active = 0;
    g_geo_pend = 0;                             /* MODERN-44 */
    g_geo_why = NULL;
    g_geo_content = 0;
    g_vk_stale = 0;
    g_hold_ep = 0;
}

int64_t pmap_geo_x(const PmapGeo *g, int32_t hx)
{
    return g->xo + pmap_fdiv(((int64_t)hx - g->rc.l) * g->nx, g->dx);
}

int64_t pmap_geo_y(const PmapGeo *g, int32_t hy)
{
    return g->yo + pmap_fdiv(((int64_t)hy - g->rc.t) * g->ny, g->dy);
}

/* ---- extension SNZ: the SNES profile's index of world pixel (x, y): in the client mirror's extent its pixel, beyond
 * the poles black, else the SNES world (black while not drawn) ---- */
static uint8_t snes_px(int64_t x, int64_t y)
{
    const PmapSnesSrc *e = &pmap_g.snes;
    int64_t wx;
    if (e->m != NULL && x >= e->mxv && x < (int64_t)e->mxv + e->mw && y >= e->myv && y < (int64_t)e->myv + e->mh) {
        return e->m[(size_t)(y - e->myv) * (size_t)e->mw + (size_t)(x - e->mxv)];
    }
    if (y < 0 || y >= PMAP_WORLD_H || e->ring == NULL) {
        return e->black;
    }
    wx = x % PMAP_WORLD_W;
    return e->ring[(size_t)y * PMAP_WORLD_W + (size_t)(wx < 0 ? wx + PMAP_WORLD_W : wx)];
}

/* the index of world pixel (x, y): in view the core's pixel, beyond the poles black, else ring; extension D6d: for
 * the DOS profile M_dos (6.2), DOS 0 and G_dos (14.9); extension SNZ: for the SNES profile snes_px */
static uint8_t sample(int prof, int64_t x, int64_t y)
{
    int64_t wx;
    if (prof == PRESENT_PROFILE_SNES) {
        return snes_px(x, y);
    }
    if (prof == PRESENT_PROFILE_DOS) {
        if (pmap_dos_in_view(x, y)) {
            return pmap_dos_m_px(x, y);
        }
    } else if (pmap_m_in(x, y)) {
        return pmap_m_at(x, y);                 /* MODERN-42: at M's own origin */
    }
    if (y < 0 || y >= PMAP_WORLD_H) {
        return prof == PRESENT_PROFILE_DOS ? (uint8_t)PMAP_DOS_BLACK : (uint8_t)PMAP_BLACK;
    }
    wx = x % PMAP_WORLD_W;
    if (prof == PRESENT_PROFILE_DOS) {
        return pmap_ring_px_dos((int32_t)(wx < 0 ? wx + PMAP_WORLD_W : wx), (int32_t)y);
    }
    return pmap_ring_px((int32_t)(wx < 0 ? wx + PMAP_WORLD_W : wx), (int32_t)y);
}

/* ---- extension D6d ---- */
/* the layout of a frame of the core's size in the view (the client, the options): the geometry's, whatever frame
 * the visible profile shows now, so that the layer's geometry is the same in every profile (7.4); NULL without a view */
const PresentLayout *pmap_core_layout(void)
{
    static PresentLayout cl;
    const PresentLayout *v = present_view_layout();
    const PresentFrame *c = present_core_xrgb();
    int policy = 0;
    int filter = 0;
    int aspect = 0;
    int32_t w;
    int32_t h;
    if (v == NULL || c == NULL || c->w < 1 || c->h < 1) {
        return NULL;
    }
    w = c->w;
    h = c->h;
    if (pwl_geo_active()) {
        w = pwl_arr()->cw;                      /* extension WL: the windowless canvas, in every profile alike */
        h = pwl_arr()->ch;
    }
    present_get_options(&policy, &filter, &aspect);
    (void)policy;                               /* experimental 1:1: present_layout_frame lays it out as the view */
    (void)filter;
    /* extension A43: the aspect the view lays such a frame out with (the DOS gameplay's 4:3 item in play) */
    present_layout_frame(&cl, v->cw, v->ch, w, h);
    return &cl;
}

/* ---- extension WL (begin): a frame rectangle on the windowless canvas (M's translation, wl.h); unchanged while the
 * canvas is not arranged ---- */
static PresentRect wl_rect(const PresentRect *r)
{
    PresentRect o = *r;
    int32_t dx = 0;
    int32_t dy = 0;
    if (pwl_map_offset(&dx, &dy)) {
        o.l += dx;
        o.t += dy;
        o.r += dx;
        o.b += dy;
    }
    return o;
}
/* ---- extension WL (end) ---- */

int pmap_layer_profile(void)
{
    if (pmap_g.force_prof >= 0) {
        return pmap_g.force_prof;               /* the test seam (pmap_test_dos) */
    }
    if (present_profile_visible() == PRESENT_PROFILE_SNES && pmap_g.snes_set) {
        return PRESENT_PROFILE_SNES;            /* extension SNZ: the SNES graphics' play frame is shown */
    }
    return present_profile_visible() == PRESENT_PROFILE_DOS ? PRESENT_PROFILE_DOS : PRESENT_PROFILE_WINDOWS;
}

/* the palette of prof's indices as XRGB */
static const uint32_t *palette_of(int prof)
{
    uint32_t g = 0u;
    if (prof == PRESENT_PROFILE_SNES && pmap_g.snes.pal != NULL) {
        return pmap_g.snes.pal;                 /* extension SNZ */
    }
    return prof == PRESENT_PROFILE_DOS ? pmap_dos_xrgb(&g) : pmap_g.pal;
}

/* the DOS palette stepped since the image was converted (14.7): the whole clip converted again */
static void dos_palette(void)
{
    PmapState *s = &pmap_g;
    uint32_t g = 0u;
    if (!s->active || s->lprof != PRESENT_PROFILE_DOS) {
        return;
    }
    (void)pmap_dos_xrgb(&g);
    if (g != s->dpal_gen) {
        s->dpal_gen = g;
        s->n_dos_reconverts++;
        pmap_layer_damage_all(1);
    }
}
/* ---- end of extension D6d ---- */

/* extension SNZ: the SNES palette stepped (the waves) since the image was converted: the whole clip converted again */
static void snes_palette(void)
{
    PmapState *s = &pmap_g;
    if (s->active && s->lprof == PRESENT_PROFILE_SNES && s->snes.pal_gen != s->spal_gen) {
        s->spal_gen = s->snes.pal_gen;
        s->n_snes_reconverts++;
        pmap_layer_damage_all(1);
    }
}

/* the column and row tables (nearest) or the area weights (sharp) of a new geometry */
static void geo_tables(PmapGeo *g)
{
    int32_t n = g->rc.r - g->rc.l;
    int32_t m = g->rc.b - g->rc.t;
    int32_t i;
    if (g->sharp || g->mix) {                   /* unit ZF: mix has both */
        present_axis_taps(&g->tx, g->nx, g->dx, 0, n);
        present_axis_taps(&g->ty, g->ny, g->dy, 0, m);
    }
    if (g->sharp) {
        return;
    }
    g->col = (int32_t *)host_alloc((size_t)n * sizeof(int32_t));
    g->row = (int32_t *)host_alloc((size_t)m * sizeof(int32_t));
    for (i = 0; i < n; i++) {
        g->col[i] = (int32_t)pmap_fdiv((int64_t)i * g->nx, g->dx);
    }
    for (i = 0; i < m; i++) {
        g->row[i] = (int32_t)pmap_fdiv((int64_t)i * g->ny, g->dy);
    }
}

/* ---- MODERN-42 (docs/modern-performance.md 21): a view move shifts what is drawn ---------------------------------------
 * A view move (the game's centring at a map click, its scroll, the layer following the active unit) changes only the
 * layer's origin: host pixel hx shows world pixel xo + floor((hx - rc.l) nx / dx) at the sub-pixel phase of the
 * remainder.  When the origin moves by whole world pixels that are a whole number of host pixels (dxw dx / nx and
 * dyw dy / ny exact) every host pixel of the new picture shows the world pixel, at the same phase, that host pixel
 * (hx + sx, hy + sy) showed: the image, the kept Modern pixels and the animated terrain's marks are moved, and only
 * the strips the move uncovers are rendered and put.  Not moved: the fog (tiled in host space: MM_FOG forgotten) and
 * a margin of SHIFT_MARGIN world pixels inside the strips' edges (a pixel's art reads the squares around it, whose
 * changes beyond the old picture gave no damage).  The picture moved, so the whole box is put (kept pixels copied).
 * The image, the kept pixels and the damage are laid out for the origin g_ixo, g_iyo. */
#define SHIFT_MARGIN 64
static int32_t g_ixo;
static int32_t g_iyo;
static int g_iset;
static uint64_t g_n_shifts;             /* the shifts made (a count for tests) */
static int g_put_all;                   /* the whole box put at the next overlay (a shift moved the picture) */

/* everything rendered and put again for the present geometry */
static void whole_damage(const char *why)
{
    ptrace_note("lay-whole", g_mm_live, g_pub, (int32_t)g_holding, 0);  /* MODERN-44 (the trace's diagnosis) */
    present_rect_union(&pmap_g.dmg, &pmap_g.box);
    if (g_mm_live && pspeed_on) {
        pspeed_forget(why);                     /* the speed log's F line */
    }
    mm_forget_defer(NULL);                      /* MODERN-44: marked while the picture is kept */
    g_ixo = pmap_g.geo.xo;
    g_iyo = pmap_g.geo.yo;
    g_iset = pmap_g.geo.valid;
}

/* a w x h buffer of es-byte elements moved so that element (x, y) takes (x + sx, y + sy)'s (|sx| < w, |sy| < h); the
 * elements with no source keep what they had */
static void shift_buf(uint8_t *p, size_t es, int32_t w, int32_t h, int32_t sx, int32_t sy)
{
    int32_t xl = sx > 0 ? 0 : -sx;
    int32_t xr = sx > 0 ? w - sx : w;
    size_t n = (size_t)(xr - xl) * es;
    int32_t y;
    if (sy >= 0) {
        for (y = 0; y + sy < h; y++) {
            memmove(p + ((size_t)y * (size_t)w + (size_t)xl) * es,
                    p + ((size_t)(y + sy) * (size_t)w + (size_t)(xl + sx)) * es, n);
        }
    } else {
        for (y = h - 1; y + sy >= 0; y--) {
            memmove(p + ((size_t)y * (size_t)w + (size_t)xl) * es,
                    p + ((size_t)(y + sy) * (size_t)w + (size_t)(xl + sx)) * es, n);
        }
    }
}

/* the strip [a, b) of one axis (host), and its forget widened by m into the kept part, as rectangles of the box */
static void shift_strip(int horiz, int32_t a, int32_t b, int32_t fa, int32_t fb)
{
    PmapState *s = &pmap_g;
    PresentRect st = s->box;
    PresentRect fg = s->box;
    PresentRect c;
    if (horiz) {
        st.l = a;
        st.r = b;
        fg.l = fa;
        fg.r = fb;
    } else {
        st.t = a;
        st.b = b;
        fg.t = fa;
        fg.b = fb;
    }
    if (rect_and(&c, &st, &s->box)) {
        present_rect_union(&s->dmg, &c);       /* rendered: no image pixel moved there */
    }
    if (rect_and(&c, &fg, &s->box)) {
        mm_forget(&c);
    }
}

/* the origin moved since the image was laid out: shifted when exact (1), else 0 (the caller renders it whole) */
static int layer_shift(void)
{
    PmapState *s = &pmap_g;
    const PmapGeo *g = &s->geo;
    int32_t w = s->img_w;
    int32_t h = s->img_h;
    int64_t wdx;
    int64_t wdy;
    int64_t sx;
    int64_t sy;
    int32_t mx;
    int32_t my;
    PresentRect d;
    if (!g_iset || !s->active || !g->valid || g->sharp || s->img == NULL || w <= 0 || h <= 0 ||
        s->box.r - s->box.l != w || s->box.b - s->box.t != h || g->nx <= 0 || g->ny <= 0) {
        return 0;
    }
    /* MODERN-44 (F8): the world wraps east-west: the old picture's nearest copy (the core's origin 79 -> 0 is a move
     * of one square, not of 79): every source is periodic (M at its label, the ring, the Modern pack's squares) */
    wdx = pmap_wrap_d((int64_t)g->xo - g_ixo);
    wdy = (int64_t)g->yo - g_iyo;
    if ((wdx == 0 && wdy == 0) || (wdx * g->dx) % g->nx != 0 || (wdy * g->dy) % g->ny != 0) {
        return 0;                               /* not moved (another cause), or a new sub-pixel phase */
    }
    sx = wdx * g->dx / g->nx;
    sy = wdy * g->dy / g->ny;
    if (sx <= -(int64_t)w || sx >= w || sy <= -(int64_t)h || sy >= h) {
        return 0;                               /* nothing of the old picture stays */
    }
    mx = (int32_t)pmap_cdiv((int64_t)SHIFT_MARGIN * g->dx, g->nx);
    my = (int32_t)pmap_cdiv((int64_t)SHIFT_MARGIN * g->dy, g->ny);
    shift_buf(s->img, 1u, w, h, (int32_t)sx, (int32_t)sy);
    if (g_wm != NULL && wdx > -(int64_t)g_ww && wdx < g_ww && wdy > -(int64_t)g_wh && wdy < g_wh) {
        shift_buf(g_wm, 1u, g_ww, g_wh, (int32_t)wdx, (int32_t)wdy);    /* unit ZF: the strips rendered below */
    }
    if (g_mm != NULL && g_mm_live && g_mm_w == w && g_mm_h == h) {
        size_t i;
        size_t n = (size_t)w * (size_t)h;
        shift_buf((uint8_t *)g_mm, sizeof(uint32_t), w, h, (int32_t)sx, (int32_t)sy);
        shift_buf(g_mmf, 1u, w, h, (int32_t)sx, (int32_t)sy);
        for (i = 0; i < n; i++) {
            if (g_mmf[i] == MM_FOG) {
                g_mmf[i] = MM_NONE;             /* the fog stays in host space */
            }
        }
    }
    pmod_map_anim_shift(&s->box, (int32_t)-sx, (int32_t)-sy, g->L.cw, g->L.ch);
    if (!rect_empty(&s->dmg)) {                 /* the pending damage moves with the picture */
        d = s->dmg;
        d.l -= (int32_t)sx;
        d.r -= (int32_t)sx;
        d.t -= (int32_t)sy;
        d.b -= (int32_t)sy;
        if (!rect_and(&s->dmg, &d, &s->box)) {
            memset(&s->dmg, 0, sizeof s->dmg);
        }
    }
    if (sx > 0) {
        shift_strip(1, s->box.r - (int32_t)sx, s->box.r, s->box.r - (int32_t)sx - mx, s->box.r);
    } else if (sx < 0) {
        shift_strip(1, s->box.l, s->box.l - (int32_t)sx, s->box.l, s->box.l - (int32_t)sx + mx);
    }
    if (sy > 0) {
        shift_strip(0, s->box.b - (int32_t)sy, s->box.b, s->box.b - (int32_t)sy - my, s->box.b);
    } else if (sy < 0) {
        shift_strip(0, s->box.t, s->box.t - (int32_t)sy, s->box.t, s->box.t - (int32_t)sy + my);
    }
    g_ixo = g->xo;
    g_iyo = g->yo;
    g_put_all = 1;
    g_n_shifts++;
    return 1;
}

/* the cause the next whole damage names in its F line (a constant string; NULL: by the geometry) */
static const char *g_dwhy;

void pmap_layer_damage_why(const char *why)
{
    g_dwhy = why;
}

void pmap_layer_damage_all(int reconvert)
{
    const char *why = g_dwhy;
    g_dwhy = NULL;
    if (reconvert && !pmap_g.geo.sharp) {
        pmap_g.reconvert = 1;                   /* indices kept, written again in the new colours */
        return;
    }
    if (!reconvert) {
        /* MODERN-44 (F1): the geometry (or everything) changed: moved (MODERN-42's shift) or rendered whole at the next
         * publishing overlay (publish_begin), with its render and put, never between two overlays */
        g_geo_pend = 1;
        if (why != NULL) {
            g_geo_why = why;
            g_geo_content = 1;                  /* MODERN-44: pmod's mirror or images: the content changed */
        }
        return;
    }
    whole_damage(why != NULL ? why : "zoom layer palette");
}

/* MODERN-44 (pmap_int.h): a whole damage following the view's move (the ring re-centred): a shift may stand for it */
void pmap_layer_damage_follow(const char *why)
{
    g_geo_pend = 1;
    if (why != NULL && !g_geo_content) {
        g_geo_why = why;
    }
}

/* MODERN-44: at a publishing overlay: the forgets marked while the picture was kept, then the pending geometry */
static void publish_begin(void)
{
    const char *why = g_geo_why;
    int content = g_geo_content;
    fg_apply();
    if (!g_geo_pend) {
        return;
    }
    g_geo_pend = 0;
    g_geo_why = NULL;
    g_geo_content = 0;
    /* MODERN-44: a content change (pmap_layer_damage_all(0) with a cause: pmod's mirror or images) is rendered whole
     * even when the origin moved meanwhile: a shift would keep the old content's pixels (MODERN-42 shifted at the
     * damage's own time, before any move) */
    if (!content && layer_shift()) {
        return;                                 /* MODERN-42 */
    }
    if (why == NULL) {
        why = g_iset && (pmap_g.geo.xo != g_ixo || pmap_g.geo.yo != g_iyo) ? "zoom layer moved" : "zoom layer whole";
    }
    whole_damage(why);
}
/* ---- end of MODERN-42 ---- */

/* world rectangle [x0, x1) x [y0, y1) as host damage of the image laid out for origin (xo, yo) */
static void damage_one(int64_t x0, int64_t y0, int64_t x1, int64_t y1, int64_t xo, int64_t yo)
{
    const PmapGeo *g = &pmap_g.geo;
    PresentRect h;
    PresentRect c;
    /* the host columns whose world column lies in [x0, x1): X(hx) >= x0 <=> hx >= rc.l +
     * ceil((x0 - xo) * dx / nx) */
    h.l = (int32_t)(g->rc.l + pmap_cdiv((x0 - xo) * g->dx, g->nx));
    h.r = (int32_t)(g->rc.l + pmap_cdiv((x1 - xo) * g->dx, g->nx));
    h.t = (int32_t)(g->rc.t + pmap_cdiv((y0 - yo) * g->dy, g->ny));
    h.b = (int32_t)(g->rc.t + pmap_cdiv((y1 - yo) * g->dy, g->ny));
    if (g->sharp || g_mix) {                    /* a host pixel's weights reach one pixel further */
        h.l--;
        h.t--;
        h.r++;
        h.b++;
    }
    if (rect_and(&c, &h, &pmap_g.box)) {
        present_rect_union(&pmap_g.dmg, &c);
        mm_forget_defer(&c);                    /* MODERN-42: where the damage arose, not its bounding rectangle */
    }
}

/* MODERN-44: in the image's layout (the origin it was laid out for: the published picture while a move waits for its
 * publication); F8 (copies): every copy of [x0, x1) that meets the image's world extent [xo, xo + wl) (M's refill
 * gives its damage at M's own copy, the image may show another one); else the literal rectangle (SNZ's mirror, which
 * has one copy) */
static void damage_world(int64_t x0, int64_t y0, int64_t x1, int64_t y1, int copies)
{
    const PmapGeo *g = &pmap_g.geo;
    int64_t xo;
    int64_t yo;
    int64_t k;
    int64_t k1;
    if (!pmap_g.active || !g->valid || x1 <= x0 || y1 <= y0) {
        return;
    }
    xo = g_iset ? g_ixo : g->xo;
    yo = g_iset ? g_iyo : g->yo;
    if (!copies) {
        damage_one(x0, y0, x1, y1, xo, yo);
        return;
    }
    k = pmap_fdiv(xo - x1, PMAP_WORLD_W);
    k1 = pmap_fdiv(xo + g->wl - x0, PMAP_WORLD_W);
    for (; k <= k1; k++) {
        damage_one(x0 + k * PMAP_WORLD_W, y0, x1 + k * PMAP_WORLD_W, y1, xo, yo);
    }
}

void pmap_layer_damage_world(int64_t x0, int64_t y0, int64_t x1, int64_t y1)
{
    damage_world(x0, y0, x1, y1, 1);
}

/* r := r less the cut c, as pieces appended to out (at most 4) */
static int cut(const PresentRect *r, const PresentRect *c, PresentRect *out)
{
    PresentRect i;
    int n = 0;
    if (!rect_and(&i, r, c)) {
        out[n++] = *r;
        return n;
    }
    if (r->t < i.t) {
        PresentRect a = {r->l, r->t, r->r, i.t};
        out[n++] = a;
    }
    if (i.b < r->b) {
        PresentRect a = {r->l, i.b, r->r, r->b};
        out[n++] = a;
    }
    if (r->l < i.l) {
        PresentRect a = {r->l, i.t, i.l, i.b};
        out[n++] = a;
    }
    if (i.r < r->r) {
        PresentRect a = {i.r, i.t, r->r, i.b};
        out[n++] = a;
    }
    return n;
}

/* extension D6fS-a: the client's visible region the layer is clipped to for profile prof: the DOS profile's is the A
 * canvas's (pmap_a_vis: the popups and windows the DOS graphics hide are left in, the DOS art of the map shows there),
 * the other profiles' the window's; its count (-1: more than PMAP_VIS_MAX rectangles) */
static const PresentRect *layer_vis(int prof, int *n)
{
    const PmapMap *m = &pmap_g.map;
    if (prof == PRESENT_PROFILE_DOS) {
        return pmap_a_vis(m, n);
    }
    *n = m->nvis;
    return m->vis;
}

/* the clip (5.2): the visible region in host pixels, less the outline's band; its count, -1 when
 * it would exceed PMAP_RECTS_MAX.  Extension D6fS-a: for profile prof (layer_vis); the DOS profile's also less the
 * popups it does not hide (the system menu's, frame and shadow: pmap_screen_exclusions_a, as the map element) */
static int make_clip(const PresentLayout *L, PresentRect *rects, int prof)
{
    static PresentRect tmp[PMAP_RECTS_MAX];
    const PmapMap *m = &pmap_g.map;
    PresentRect cuts[PDOS_EXCL_MAX + PWL_FLOATS];
    int nc = 0;
    int nv = 0;
    const PresentRect *v = layer_vis(prof, &nv);
    int n = 0;
    int i;
    int c;
    if (pwl_geo_active() && prof != PRESENT_PROFILE_DOS) {
        /* DEF-2 (extension WL): the canvas shows M's whole client (wl.c put_mirror: the parts the core's windows cover
         * there, from the client mirror); the windows over it are the floats, cut below at their canvas places.  The
         * visible region's holes lie at the core's places, moved by M's translation, not the floats' (a menu popup
         * moves with the bar), so they are not the clip's */
        v = &pwl_arr()->p[PWL_M].src;
        nv = 1;
    }
    for (i = 0; i < nv; i++) {
        PresentRect h;
        PresentRect vw = wl_rect(&v[i]);        /* extension WL: on the windowless canvas */
        present_host_rect_inner(L, &vw, &h);
        if (!rect_empty(&h)) {
            rects[n++] = h;
        }
    }
    if (pwl_geo_active()) {
        nc = pwl_float_rects(cuts, PDOS_EXCL_MAX + PWL_FLOATS);   /* extension WL: every float stays over the layer */
    } else if (prof == PRESENT_PROFILE_DOS) {
        nc = pmap_screen_exclusions_a(m, cuts, PDOS_EXCL_MAX);
    } else if (m->band && m->band_w > 0) {
        const PresentRect *o = &m->band_outer;
        cuts[0].l = o->l;                       /* the XOR band of user_syscmd.c outline() */
        cuts[0].t = o->t;
        cuts[0].r = o->r;
        cuts[0].b = o->t + m->band_w;
        cuts[1].l = o->l;
        cuts[1].t = o->b - m->band_w;
        cuts[1].r = o->r;
        cuts[1].b = o->b;
        cuts[2].l = o->l;
        cuts[2].t = o->t;
        cuts[2].r = o->l + m->band_w;
        cuts[2].b = o->b;
        cuts[3].l = o->r - m->band_w;
        cuts[3].t = o->t;
        cuts[3].r = o->r;
        cuts[3].b = o->b;
        nc = 4;
    }
    for (c = 0; c < nc; c++) {
        PresentRect hc;
        int k = 0;
        present_host_rect(L, &cuts[c], &hc);    /* every host pixel the band (or the popup) reaches */
        if (rect_empty(&hc)) {
            continue;
        }
        for (i = 0; i < n; i++) {
            if (k + 4 > PMAP_RECTS_MAX) {
                return -1;
            }
            k += cut(&rects[i], &hc, tmp + k);
        }
        memcpy(rects, tmp, (size_t)k * sizeof tmp[0]);
        n = k;
    }
    return n;
}

/* the layer goes (or its clip changes): the old client is given back to the base frame */
static void give_back(void)
{
    if (pmap_g.active) {
        if (pmap_g.restore_set) {
            present_rect_union(&pmap_g.restore, &pmap_g.geo.client);
        } else {
            pmap_g.restore = pmap_g.geo.client;
            pmap_g.restore_set = 1;
        }
    }
}

/* ---- MODERN-45 (the user's speed log of 2026-11-09: "F zoom layer clip", 300 to 480 ms of overlay and often a
 * compose of 190 to 266 ms, 13 times in 171 s): a clip change that keeps the image is local ----
 * A float appearing, vanishing or moving (windowless: the city window, a popup; windowed: the map window's visible
 * region) changed the clip, and the layer gave the whole client back to the base frame (composed whole) and rendered
 * and put its whole box afresh (every kept pixel forgotten).  While the box, the image's size and the geometry stay
 * (windowless: the box is M's whole client), the image stays: only the pixels the layer no longer covers are given
 * back (the bounding rectangle of old clip less new, in the frame's logical pixels, widened by one for the filtered
 * policies), and only those it covers anew are rendered and put (the bounding rectangle of new less old: their kept
 * pixels forgotten there, as the pixels outside the old clip were not put since).  The rest of the picture stays as
 * shown; F1's complete-picture rule holds (a hold renders nothing; the damage waits for the publication).  The verify
 * mode: at the next publishing Modern overlay every pixel of the new clip put afresh into a copy and compared with the
 * view (mm_verify over the clip): an X line with stale 14 */
#define CLIP_LESS_MAX 64
static uint64_t g_n_clip_local;         /* the local clip changes (a count for tests) */
static uint64_t g_n_clip_whole;         /* the whole ones */
static int g_clip_vfy;                  /* the verify mode: the next publishing overlay checks the clip (stale 14) */
static uint32_t g_clip_gen;             /* MODERN-47 (popup): each change of the clip drawn (local, whole, drawn, not) */
static uint32_t g_pub_gen;              /* MODERN-47 (popup): g_clip_gen at the last overlay that published */

/* the bounding rectangle of the na rectangles a less the nb rectangles b (empty: none); a rectangle whose pieces
 * would exceed CLIP_LESS_MAX counts whole */
static PresentRect rects_less_bb(const PresentRect *a, int na, const PresentRect *b, int nb)
{
    static PresentRect cur[CLIP_LESS_MAX];
    static PresentRect nxt[CLIP_LESS_MAX];
    PresentRect bb;
    int i;
    memset(&bb, 0, sizeof bb);
    for (i = 0; i < na; i++) {
        int nc = 1;
        int j;
        cur[0] = a[i];
        for (j = 0; j < nb && nc > 0; j++) {
            int nn = 0;
            int k;
            for (k = 0; k < nc; k++) {
                if (nn + 4 > CLIP_LESS_MAX) {
                    nn = -1;
                    break;
                }
                nn += cut(&cur[k], &b[j], nxt + nn);
            }
            if (nn < 0) {
                cur[0] = a[i];
                nc = 1;
                break;
            }
            memcpy(cur, nxt, (size_t)nn * sizeof cur[0]);
            nc = nn;
        }
        for (j = 0; j < nc; j++) {
            present_rect_union(&bb, &cur[j]);
        }
    }
    return bb;
}

/* host rectangle h as the frame's logical rectangle that shows it (every logical pixel a host pixel of h reads, the
 * filtered policies' neighbours included), inside the client; 0: none */
static int logical_of(const PresentLayout *L, const PresentRect *h, PresentRect *out)
{
    PresentRect lr;
    int32_t x0;
    int32_t y0;
    int32_t x1;
    int32_t y1;
    if (L == NULL || rect_empty(h)) {
        return 0;
    }
    (void)present_map_point(L, h->l, h->t, &x0, &y0);
    (void)present_map_point(L, h->r - 1, h->b - 1, &x1, &y1);
    lr.l = x0 - 1;
    lr.t = y0 - 1;
    lr.r = x1 + 2;
    lr.b = y1 + 2;
    return rect_and(out, &lr, &pmap_g.geo.client);
}

/* the clip changed from the no rectangles o to the nn rectangles nw with the image kept: the pixels given back, the
 * pixels covered anew damaged (rendered and put at the next publication) and their kept pixels forgotten */
static void clip_local(const PresentLayout *L, const PresentRect *o, int no, const PresentRect *nw, int nn)
{
    PmapState *s = &pmap_g;
    PresentRect gone = rects_less_bb(o, no, nw, nn);
    PresentRect anew = rects_less_bb(nw, nn, o, no);
    PresentRect lr = {0, 0, 0, 0};              /* (nothing given back: the trace shows 0) */
    PresentRect c;
    if (logical_of(L, &gone, &lr)) {
        if (s->restore_set) {
            present_rect_union(&s->restore, &lr);
        } else {
            s->restore = lr;
            s->restore_set = 1;
        }
    }
    if (rect_and(&c, &anew, &s->box)) {
        present_rect_union(&s->dmg, &c);
        mm_forget_defer(&c);
    }
    g_n_clip_local++;
    if (present_verify_on) {
        g_clip_vfy = 1;
    }
    if (pspeed_on) {
        /* MODERN-45 (lead): a local change writes no F line; the speed log's C line shows it */
        int32_t g4[4] = {lr.l, lr.t, lr.r, lr.b};
        int32_t d4[4] = {0, 0, 0, 0};
        if (rect_and(&c, &anew, &s->box)) {
            d4[0] = c.l;
            d4[1] = c.t;
            d4[2] = c.r;
            d4[3] = c.b;
        }
        pspeed_clip(no, nn, g4, d4);
    }
    if (ptrace_on) {
        ptrace_note("clip-l", (int32_t)(rect_area(&gone) / 1000), (int32_t)(rect_area(&anew) / 1000), no, nn);
        ptrace_note("clip-g", lr.l, lr.t, lr.r, lr.b);
        ptrace_note("clip-n", anew.l, anew.t, anew.r, anew.b);
    }
}

uint64_t pmap_test_layer_clip_local(void)
{
    return g_n_clip_local;
}

uint64_t pmap_test_layer_clip_whole(void)
{
    return g_n_clip_whole;
}

/* the trace's: what changed the clip (windowless: the floats' canvas rectangles; windowed: the visible region's
 * count) */
static void clip_why_note(int prof)
{
    if (!ptrace_on) {
        return;
    }
    if (pwl_geo_active() && prof != PRESENT_PROFILE_DOS) {
        PresentRect f[PWL_FLOATS];
        int nf = pwl_float_rects(f, PWL_FLOATS);
        int i;
        ptrace_note("clip-wl", nf, 0, 0, 0);
        for (i = 0; i < nf && i < 6; i++) {
            ptrace_note("clip-f", f[i].l, f[i].t, f[i].r, f[i].b);
        }
    } else {
        int nv = 0;
        const PresentRect *v = layer_vis(prof, &nv);
        int i;
        ptrace_note("clip-vis", nv, (int32_t)pmap_g.map.band, 0, 0);
        for (i = 0; v != NULL && i < nv && i < 6; i++) {
            ptrace_note("clip-v", v[i].l, v[i].t, v[i].r, v[i].b);
        }
    }
}
/* ---- end of MODERN-45 (helpers) ---- */

static void deactivate(void)
{
    pspeed_map_held(0);                         /* MODERN-44: the speed log's held state ends with the layer */
    give_back();
    g_clip_gen += pmap_g.active ? 1u : 0u;      /* MODERN-47 (popup) */
    pmap_g.active = 0;
    pmap_g.live = 0;                            /* extension D6d */
    pmap_g.nrects = 0;
    memset(&pmap_g.box, 0, sizeof pmap_g.box);
    memset(&pmap_g.dmg, 0, sizeof pmap_g.dmg);
    if (pmap_g.level == 0) {
        geo_free(&pmap_g.geo);                  /* a new level anchors afresh */
        img_free();
    }
}

/* extension D6d: the geometry and the clip stay current, the image is not drawn (the visible profile cannot show it
 * now): the client goes back to the base frame */
static void undraw(void)
{
    pspeed_map_held(0);                         /* MODERN-44 */
    give_back();
    g_clip_gen += pmap_g.active ? 1u : 0u;      /* MODERN-47 (popup) */
    pmap_g.active = 0;
}

static void layer_update(void);

void pmap_layer_update(void)
{
    layer_update();
    pmap_smrect_update();                       /* extension MZW: the World Map's rectangle follows */
}

/* ---- MODERN-43 (the user's video of 2026-11-08, glitch A), MODERN-44 (F1 of the audit): the layer publishes only
 * from a complete source ----
 * The view snapshot (DrawTilesToPort's or RedrawMapRect's exit) comes before the redraw's present, which refills M at
 * the new view (pmap_inview.c core_present); a present during the redraw takes a mix of the two views (M's generation
 * incomplete).  Laid out or moved before M is complete, the layer showed the pixels outside the old M from the ring (at
 * +1 not kept: fog with the classic cities' boxes) or the mix.  So while the source is not complete (pmap_src_ready:
 * M's generation complete for the snapshot; the ring is shown at level < 0 only, kept there) nothing is computed from
 * it: a new level, anchor, layout or client, and the game's view moves wait (here; pan's follow and centre: queued in
 * pmap_inview.c), and the overlays keep the last complete picture (pmap_overlay).  MODERN-43's one-second bound is
 * gone: no bound ever publishes an incomplete source (a view draw open too long is no longer believed open:
 * pmap_inview.c view_open). */
#define M44_LATE_US 2000000u

/* a hold (begun, or going on): looked at again at the next update; one F line when it lasts M44_LATE_US */
static void hold_begin(void)
{
    uint64_t now = pmap_wall_us();
    pmap_g.recheck = 1;
    if (!g_hold_ep) {
        g_hold_ep = 1;
        g_hold_late = 0;
        g_hold_t0 = now;
        g_holds++;
    } else if (!g_hold_late && now - g_hold_t0 >= M44_LATE_US) {
        g_hold_late = 1;
        if (pspeed_on) {
            pspeed_forget("zoom layer held 2 s");
        }
    }
}

uint64_t pmap_test_layer_holds(void)
{
    return g_holds;
}
/* ---- end of MODERN-44 ---- */

static void layer_update(void)
{
    static PresentRect rects[PMAP_RECTS_MAX];
    PmapState *s = &pmap_g;
    const PmapMap *m = &s->map;
    const PresentLayout *L;
    PresentRect client;
    PresentRect box;
    int n;
    int i;
    int same;
    int prof;
    int nv = 0;
    int ready;                                  /* MODERN-44 */
    if (s->force_prof < 0 && ((present_profile_visible() == PRESENT_PROFILE_AMIGA &&
        present_input_frame() == PI_FRAME_AMIGA)||(present_profile_visible()==PRESENT_PROFILE_ATARI_ST&&
        present_input_frame()==PI_FRAME_ATARI_ST))) { deactivate(); return; }
    if (!s->recheck) {
        return;
    }
    s->recheck = 0;
    if (s->level == 0) {
        deactivate();
        return;
    }
    L = pmap_core_layout();                     /* extension D6d: was present_view_layout() */
    prof = pmap_layer_profile();
    (void)layer_vis(prof, &nv);                 /* extension D6fS-a: the profile's region */
    if (L == NULL || m->hwnd == 0u || !m->shown || m->iconic || nv == 0 || s->view.gen == 0u) {
        s->n_no_view++;
        deactivate();
        return;
    }
    if (nv < 0) {
        s->n_rgn_overflow++;                    /* more than 64 rectangles: off for this show */
        deactivate();
        return;
    }
    if (s->view.cw != m->cw || s->view.ch != m->ch || s->mw != m->cw || s->mh != m->ch) {
        s->n_size_wait++;                       /* the core has not handled the new size yet */
        deactivate();
        return;
    }
    client.l = m->cx;
    client.t = m->cy;
    client.r = m->cx + m->cw;
    client.b = m->cy + m->ch;
    client = wl_rect(&client);                  /* extension WL: on the windowless canvas */
    ready = pmap_src_ready();                   /* MODERN-44 (F1) */
    if (ready) {
        g_hold_ep = 0;
    }
    if (!ready && (!s->geo.valid || s->geo.level != s->level || s->anchor != PMAP_ANCHOR_KEEP ||
                   !present_layout_equal(&s->geo.L, L) || !rect_eq(&s->geo.client, &client))) {
        /* MODERN-44: a new geometry is laid out from a complete source only: the old picture stays (none: the layer
         * waits) */
        hold_begin();
        if (!s->geo.valid) {
            deactivate();
            return;
        }
    } else if (!s->geo.valid || s->geo.level != s->level || s->anchor != PMAP_ANCHOR_KEEP ||
        !present_layout_equal(&s->geo.L, L) || !rect_eq(&s->geo.client, &client)) {
        PmapGeo g;
        memset(&g, 0, sizeof g);
        if (!pmap_geo_frame(&g, s->level, L, &client)) {
            s->n_no_view++;
            deactivate();
            return;
        }
        if (s->level > 0 && (g.wl < PMAP_MIN_LAYER || g.hl < PMAP_MIN_LAYER)) {
            s->n_too_small++;                   /* below 3 x 3 squares in: level 0 (4.3) */
            s->level = 0;
            deactivate();
            return;
        }
        pmap_geo_origin(&g, s->geo.valid ? &s->geo : NULL);
        geo_tables(&g);
        g.valid = 1;
        give_back();                            /* the old client, if the layer was shown */
        geo_free(&s->geo);
        s->geo = g;
        s->anchor = PMAP_ANCHOR_KEEP;
        s->nrects = 0;                          /* the clip below counts as changed */
        s->creq = s->creq == 2 ? 0 : s->creq;   /* extension MZI: a new level's or a wheel's anchor first */
    } else if (!ready && (s->geo.vxv != s->view.xv || s->geo.vyv != s->view.yv || s->creq == 2)) {
        hold_begin();                           /* MODERN-43, MODERN-44: M not complete for the new view: it waits */
    } else if (s->geo.vxv != s->view.xv || s->geo.vyv != s->view.yv || s->creq == 2) {
        if (s->level < 0) {
            /* extension MZ (the user's report of 2026-10-16): out (-1 then) a new view (the game's centring, its
             * automatic centring or scroll) puts the view's centre at the client's centre, then the clamps (the
             * pole rule 11.2 alone keeps it off the centre); never from the last clamped place (no ratchet) */
            pmap_geo_centre(&s->geo);
        } else if (s->creq == 2) {
            /* extension MZI (the user's report of 2026-10-16): in (+1 then) the game set its view (its centring on a unit,
             * C, a World Map click, the scroll keys; pmap_inview.c): the middle square of its request (the unit's)
             * at the client's centre, then the clamps (inside the view: the edge limit), moved or not */
            (void)pmap_centre_square(s->ccol, s->crow);
            s->n_centre_view++;
        } else {
            /* in: the layer keeps its place on the client (11.3), then the clamps and the active-unit rule */
            s->geo.xo += s->view.xv - s->geo.vxv;
            s->geo.yo += s->view.yv - s->geo.vyv;
            s->geo.vxv = s->view.xv;
            s->geo.vyv = s->view.yv;
            pmap_geo_clamp(&s->geo);
        }
        s->creq = s->creq == 2 ? 0 : s->creq;   /* extension MZI: taken */
        if (!g_iset || s->geo.xo != g_ixo || s->geo.yo != g_iyo) {
            /* MODERN-42: moved (shifted, or drawn whole); a new view the clamps or the centring leave the layer's
             * origin unchanged at needs nothing here: M is read at its own origin and its refill's damage is the
             * world's change (pmap_inview.c) */
            pmap_layer_damage_all(0);
        }
    }
    n = make_clip(L, rects, prof);
    if (n <= 0) {
        if (n < 0) {
            s->n_rgn_overflow++;
        } else {
            s->n_no_view++;
        }
        deactivate();
        return;
    }
    same = s->live && n == s->nrects;           /* extension D6d: live, drawn or not */
    for (i = 0; same && i < n; i++) {
        same = rect_eq(&rects[i], &s->rects[i]);
    }
    if (!same) {
        static PresentRect orects[PMAP_RECTS_MAX];  /* MODERN-45: the old clip */
        int on = s->live && s->active ? s->nrects : 0;  /* (a new geometry set nrects 0: whole) */
        g_clip_gen++;                           /* MODERN-47 (popup) */
        if (on > 0) {
            memcpy(orects, s->rects, (size_t)on * sizeof orects[0]);
        }
        box = rects[0];
        for (i = 1; i < n; i++) {
            present_rect_union(&box, &rects[i]);
        }
        clip_why_note(prof);
        if (on > 0 && rect_eq(&box, &s->box) && box.r - box.l == s->img_w && box.b - box.t == s->img_h &&
            (s->geo.sharp ? s->img32 != NULL : s->img != NULL)) {
            memcpy(s->rects, rects, (size_t)n * sizeof rects[0]);
            s->nrects = n;
            clip_local(L, orects, on, rects, n);    /* MODERN-45: the image stays */
        } else {
            g_n_clip_whole++;                   /* MODERN-45 */
            give_back();                        /* 5.2: the old clip, then the new one whole */
            memcpy(s->rects, rects, (size_t)n * sizeof rects[0]);
            s->nrects = n;
            if (box.r - box.l != s->img_w || box.b - box.t != s->img_h ||
                (s->geo.sharp ? s->img32 == NULL : s->img == NULL)) {
                size_t px = (size_t)(box.r - box.l) * (size_t)(box.b - box.t);
                img_free();
                if (s->geo.sharp) {
                    s->img32 = (uint32_t *)host_alloc(px * sizeof(uint32_t));
                } else {
                    s->img = (uint8_t *)host_alloc(px);
                }
                s->img_w = box.r - box.l;
                s->img_h = box.b - box.t;
            }
            s->box = box;
            s->dmg = box;                       /* rendered whole at the next overlay */
            whole_damage("zoom layer clip");    /* MODERN-42 */
            s->reconvert = 0;
        }
        s->live = 1;
    }
    /* ---- extension D6d: drawn for the visible profile when it shows a frame of the core's size in the core's
     * layout (the DOS profile: its A frame, B 6.3; an N frame or a view not yet laid out for the frame is another
     * picture) and its in-view source is there (the DOS profile: M_dos taken at a core present since the level left
     * 0); otherwise live, not drawn ---- */
    if (s->force_prof < 0 && prof == PRESENT_PROFILE_DOS && !pmap_dos_frame_ok()) {
        s->n_dos_frame++;
        undraw();
        return;
    }
    if (s->force_prof < 0 && !present_layout_equal(present_view_layout(), L)) {
        s->n_layout_wait++;
        undraw();
        return;
    }
    if (prof == PRESENT_PROFILE_DOS && !pmap_dos_inview_ready()) {
        s->n_dos_wait++;
        undraw();
        return;
    }
    if (prof == PRESENT_PROFILE_SNES && (s->snes.m == NULL || s->snes.mw != m->cw || s->snes.mh != m->ch)) {
        s->n_snes_wait++;                       /* extension SNZ: no client mirror of the client's size yet */
        undraw();
        return;
    }
    if (!s->active || s->lprof != prof) {
        g_clip_gen++;                           /* MODERN-47 (popup) */
        s->dmg = s->box;                        /* another profile's sources, or drawn again: the whole clip */
        g_pub = 0;                              /* MODERN-44: nothing published of this showing */
        g_shown.set = 0;
        whole_damage("zoom layer shown");       /* MODERN-42 */
        s->reconvert = 0;
        s->lprof = prof;
        if (prof == PRESENT_PROFILE_DOS) {
            (void)pmap_dos_xrgb(&s->dpal_gen);
        }
        s->spal_gen = s->snes.pal_gen;          /* extension SNZ */
    }
    s->active = 1;
    /* ---- end of extension D6d ---- */
}

/* the layer's pixels of host rectangle r (inside the box b) of profile prof rendered into img (nearest) or img32
 * (sharp), img_w pixels a row (extension D6d: the profile and the target are parameters, for pmap_layer_sample) */
static void render_to(const PresentRect *r, int prof, const PresentRect *b, uint8_t *img, uint32_t *img32,
                      int32_t img_w)
{
    const PmapGeo *g = &pmap_g.geo;
    const uint32_t *pal = img32 != NULL ? palette_of(prof) : NULL;  /* unit ZF: by the target, not the geometry */
    int32_t hy;
    for (hy = r->t; hy < r->b; hy++) {
        int32_t hx;
        if (img32 == NULL) {
            int64_t y = g->yo + g->row[hy - g->rc.t];
            uint8_t *d = img + (size_t)(hy - b->t) * (size_t)img_w + (size_t)(r->l - b->l);
            for (hx = r->l; hx < r->r; hx++) {
                *d++ = sample(prof, g->xo + g->col[hx - g->rc.l], y);
            }
        } else {
            /* the frame's sharp rule (scale.h): sum of wx * wy * c, rounded, >> 32 */
            const PresentTaps *ty = &g->ty;
            const PresentTaps *tx = &g->tx;
            int32_t dy = hy - g->rc.t;
            uint32_t *d = img32 + (size_t)(hy - b->t) * (size_t)img_w + (size_t)(r->l - b->l);
            for (hx = r->l; hx < r->r; hx++) {
                int32_t dx = hx - g->rc.l;
                uint64_t cr = 0u;
                uint64_t cg = 0u;
                uint64_t cb = 0u;
                int32_t j;
                for (j = ty->off[dy]; j < ty->off[dy + 1]; j++) {
                    int64_t y = g->yo + ty->idx[j];
                    int32_t i;
                    for (i = tx->off[dx]; i < tx->off[dx + 1]; i++) {
                        uint64_t w = (uint64_t)tx->wt[i] * ty->wt[j];
                        uint32_t c = pal[sample(prof, g->xo + tx->idx[i], y)];
                        cr += w * ((c >> 16) & 0xFFu);
                        cg += w * ((c >> 8) & 0xFFu);
                        cb += w * (c & 0xFFu);
                    }
                }
                *d++ = (uint32_t)(((cr + 0x80000000u) >> 32) << 16) |
                       (uint32_t)(((cg + 0x80000000u) >> 32) << 8) | (uint32_t)((cb + 0x80000000u) >> 32);
            }
        }
    }
}

/* ---- unit ZF: the world image ---- */
#define WM_PAR_BANDS 64
#define WM_PAR_PX 262144
typedef struct WmFill {
    int32_t l, t, r, b;                 /* of g_wm */
    int nb;
} WmFill;

static void wm_band(void *arg, int i)
{
    const WmFill *f = (const WmFill *)arg;
    int32_t h = f->b - f->t;
    int32_t y = f->t + (int32_t)((int64_t)h * i / f->nb);
    int32_t e = f->t + (int32_t)((int64_t)h * (i + 1) / f->nb);
    int64_t wx = (int64_t)pmap_g.geo.xo + g_wc;
    for (; y < e; y++) {
        uint8_t *d = g_wm + (size_t)y * (size_t)g_ww;
        int64_t wy = (int64_t)pmap_g.geo.yo + g_wr + y;
        int32_t x;
        for (x = f->l; x < f->r; x++) {
            d[x] = sample(pmap_g.lprof, wx + x, wy);
        }
    }
}

/* the world pixels under host rectangle r (inside the box) taken from the sources; all of them when the world image is
 * another box's.  0: none (not a mixed geometry, or no memory) */
static int wm_render(const PresentRect *r)
{
    const PmapGeo *g = &pmap_g.geo;
    const PresentRect *b = &pmap_g.box;
    WmFill f;
    int32_t c = (int32_t)pmap_fdiv((int64_t)(b->l - g->rc.l) * g->nx, g->dx);
    int32_t t = (int32_t)pmap_fdiv((int64_t)(b->t - g->rc.t) * g->ny, g->dy);
    int32_t w = (int32_t)pmap_cdiv((int64_t)(b->r - g->rc.l) * g->nx, g->dx) - c;
    int32_t h = (int32_t)pmap_cdiv((int64_t)(b->b - g->rc.t) * g->ny, g->dy) - t;
    if (!g->mix || w < 1 || h < 1) {
        wm_free();
        return 0;
    }
    f.l = (int32_t)pmap_fdiv((int64_t)(r->l - g->rc.l) * g->nx, g->dx) - c;
    f.t = (int32_t)pmap_fdiv((int64_t)(r->t - g->rc.t) * g->ny, g->dy) - t;
    f.r = (int32_t)pmap_cdiv((int64_t)(r->r - g->rc.l) * g->nx, g->dx) - c;
    f.b = (int32_t)pmap_cdiv((int64_t)(r->b - g->rc.t) * g->ny, g->dy) - t;
    if (g_wm == NULL || g_ww != w || g_wh != h || g_wc != c || g_wr != t) {
        if (g_wm == NULL || g_ww != w || g_wh != h) {
            wm_free();
            g_wm = (uint8_t *)host_alloc((size_t)w * (size_t)h);
            if (g_wm == NULL) {
                return 0;
            }
        }
        g_ww = w;
        g_wh = h;
        g_wc = c;
        g_wr = t;
        f.l = 0;
        f.t = 0;
        f.r = w;
        f.b = h;
    }
    f.nb = 1;
    if (host_par_threads() > 1 && (int64_t)(f.r - f.l) * (f.b - f.t) >= WM_PAR_PX) {
        f.nb = host_par_threads() * 2;
        f.nb = f.nb > WM_PAR_BANDS ? WM_PAR_BANDS : f.nb;
        f.nb = f.nb > f.b - f.t ? f.b - f.t : f.nb;
        host_par_run(f.nb, wm_band, &f);        /* (the readers only read, as put_par's) */
    } else {
        wm_band(&f, 0);
    }
    return 1;
}

/* the layer's pixels of host rectangle r (inside the box) rendered into the image */
static void render(const PresentRect *r)
{
    if (wm_render(r)) {                         /* unit ZF: the nearest image out of the world image */
        const PmapGeo *g = &pmap_g.geo;
        int32_t hy;
        for (hy = r->t; hy < r->b; hy++) {
            const uint8_t *w = g_wm + (size_t)(g->row[hy - g->rc.t] - g_wr) * (size_t)g_ww;
            uint8_t *d = pmap_g.img + (size_t)(hy - pmap_g.box.t) * (size_t)pmap_g.img_w;
            int32_t hx;
            for (hx = r->l; hx < r->r; hx++) {
                d[hx - pmap_g.box.l] = w[g->col[hx - g->rc.l] - g_wc];
            }
        }
    } else {
        render_to(r, pmap_g.lprof, &pmap_g.box, pmap_g.img, pmap_g.img32, pmap_g.img_w);
    }
    /* MODERN-42: the kept pixels were forgotten where the damage arose (pmap_layer_damage_world, whole_damage, a
     * shift's strips), not over the bounding rectangle of the damages rendered here */
    pmap_g.n_renders++;
    pmap_g.render_px += (uint64_t)(r->r - r->l) * (uint64_t)(r->b - r->t);
}

/* MODERN-03c: a world pixel's PIC word (the screen's planes inside the core's view, else the world canvas's plane);
 * MODERN-34: an in-view pixel the screen does not show (a window over the client, or the client off the screen) has
 * M's word, the port bitmap's, as M has that bitmap's pixel there (the screen's word is the covering window's, or
 * none); MODERN-46: shows means in the own region (pmap_point_own: not a frameless window's frame and caption rows,
 * where the screen keeps the frame w16 drew) */
static uint32_t sprite_word(int64_t wx, int64_t wy)
{
    if (pmap_m_in(wx, wy)) {
        int32_t ox;
        int32_t oy;
        int32_t sx;
        int32_t sy;
        pmap_m_origin(&ox, &oy);                /* MODERN-42: M's origin, as the screen's at its present */
        sx = (int32_t)(pmap_g.map.cx + (wx - ox));
        sy = (int32_t)(pmap_g.map.cy + (wy - oy));
        return pmap_point_own(sx, sy) ? pmod_mirror_word_at(sx, sy) : pmap_m_word_at(wx, wy, 0);   /* MODERN-46 */
    } else {
        int64_t rx = wx % PMAP_WORLD_W;
        return wy >= 0 && wy < PMAP_WORLD_H ? pmap_ring_word((int32_t)(rx < 0 ? rx + PMAP_WORLD_W : rx), (int32_t)wy)
                                            : 0u;
    }
}

/* MODERN-06 (pmod.h PmodWorldAt): a world pixel's word and index, for a sprite's civ colour */
static int world_at(int64_t wx, int64_t wy, uint32_t *word, uint8_t *index)
{
    if (wy < 0 || wy >= PMAP_WORLD_H) {
        return 0;
    }
    *word = sprite_word(wx, wy);
    *index = sample(PRESENT_PROFILE_WINDOWS, wx, wy);
    return 1;
}

/* MODERN-06 (design correction 10.24): a world pixel's below word, inside the core's view only (the screen's below
 * plane; the world canvas keeps one plane): what a unit blinking on a city was drawn over */
static int world_below_at(int64_t wx, int64_t wy, uint32_t *word, uint8_t *index)
{
    int32_t sx;
    int32_t sy;
    int32_t ox;
    int32_t oy;
    if (wy < 0 || wy >= PMAP_WORLD_H || !pmap_m_in(wx, wy)) {
        return 0;
    }
    pmap_m_origin(&ox, &oy);                    /* MODERN-42 */
    sx = (int32_t)(pmap_g.map.cx + (wx - ox));
    sy = (int32_t)(pmap_g.map.cy + (wy - oy));
    *word = pmap_point_own(sx, sy) ? pmod_mirror_below_at(sx, sy) : pmap_m_word_at(wx, wy, 1);   /* MODERN-34, 46 */
    *index = 0u;
    return 1;
}

/* MODERN-03b (pmod.h pmod_map_world; design 5 "Zoom levels other than 0"): the Windows layer's bare terrain pixels
 * of host row hy, columns [l, r), drawn again from the Modern pack's terrain. MODERN-41: f (NULL: none) takes each
 * pixel's MM_KEPT, or MM_CLASSIC where it is the classic pixel or drawn over it */
static void put_modern(uint32_t *d, uint8_t *f, int32_t hy, int32_t l, int32_t r, int32_t cw)
{
    const PmapGeo *g = &pmap_g.geo;
    int64_t i = hy - g->rc.t;
    int64_t wy = g->yo + pmap_fdiv(i * g->ny, g->dy);
    uint32_t v = (uint32_t)((((i * g->ny) - pmap_fdiv(i * g->ny, g->dy) * g->dy) * 65536 + g->ny * 32768) / g->dy);
    double fp = (double)g->nx / (double)g->dx;
    int32_t hx;
    v = v > 65535u ? 65535u : v;
    pmod_map_anim_row(hy, l, r, cw, pmap_g.geo.L.ch);   /* MODERN-06: the row's animated pixels kept afresh */
    for (hx = l; hx < r; hx++) {
        int64_t j = hx - g->rc.l;
        int64_t wx = g->xo + pmap_fdiv(j * g->nx, g->dx);
        uint32_t u = (uint32_t)((((j * g->nx) - pmap_fdiv(j * g->nx, g->dx) * g->dx) * 65536 + g->nx * 32768) / g->dx);
        uint8_t nb[5];
        uint32_t rgb;
        uint8_t kept = MM_KEPT;             /* MODERN-41 */
        uint8_t brn = MMB_NONE;             /* MODERN-44: the branch (g_mm_br, the verify's diagnosis) */
        nb[0] = sample(PRESENT_PROFILE_WINDOWS, wx, wy);
        nb[1] = sample(PRESENT_PROFILE_WINDOWS, wx - 1, wy);
        nb[2] = sample(PRESENT_PROFILE_WINDOWS, wx + 1, wy);
        nb[3] = sample(PRESENT_PROFILE_WINDOWS, wx, wy - 1);
        nb[4] = sample(PRESENT_PROFILE_WINDOWS, wx, wy + 1);
        if (pmod_map_city(sprite_word(wx, wy), nb[0], wx, wy, u > 65535u ? 65535u : u, v, fp, world_at, &rgb)) {
            d[hx - l] = rgb;                /* MODERN-17: a city's square without its box, a city's name */
            brn = MMB_CITY;
        } else if (pmod_map_world(wx, wy, u > 65535u ? 65535u : u, v, fp, nb, &rgb)) {
            uint32_t c;
            if (pmod_map_cover(wx, wy, u > 65535u ? 65535u : u, v, fp, world_at, rgb, &c)) {
                d[hx - l] = c;              /* MODERN-06: terrain under a rectangle's art (a fog edge, a unit...) */
                brn = MMB_COVER;
            } else {
                d[hx - l] = rgb;
                brn = MMB_WORLD;            /* MODERN-60: marked below unless a city's name lies over it */
            }
        } else {
            /* MODERN-03c: a sprite pixel (cities, units, fog edges, roads): its PIC word, from the screen's planes
             * inside the core's view, else from the world canvas's plane; MODERN-06: a PIC or TILE claim gets the
             * instances over what lies under it (the square's Modern terrain, a city box's fill), not over the
             * classic pixel; a glyph or a fill keeps its classic pixel as at zoom 0 */
            uint32_t w = sprite_word(wx, wy);
            uint32_t under = 0u;
            int hu = w != 0u && pmod_map_under(w, wx, wy, u > 65535u ? 65535u : u, v, fp, world_at, world_below_at,
                                               &under);
            if (hu && pmod_map_cover(wx, wy, u > 65535u ? 65535u : u, v, fp, world_at, under, &rgb)) {
                d[hx - l] = rgb;
                brn = MMB_UCOVER;
            } else if (w != 0u && pmod_map_sprite(w, nb[0], wx, wy, world_at, u > 65535u ? 65535u : u, v, fp,
                                                  hu ? under : d[hx - l], &rgb)) {
                d[hx - l] = rgb;            /* MODERN-18: over what lies under the claim, never its classic box */
                kept = hu ? MM_KEPT : MM_CLASSIC;
                brn = MMB_SPRITE;
            } else if (hu && w16q_prov_kind(w) == W16_PROV_TILE) {
                d[hx - l] = under;          /* MODERN-18: a fog edge's tile claim without its edge's art: the terrain */
                brn = MMB_TILE;
            } else if (pmod_map_unexplored(w, nb[0]) && pmod_map_fog(hx, hy, &rgb)) {
                d[hx - l] = rgb;            /* MODERN-18 (D8): the unexplored area's fog, as the rule draws it at zoom 0 */
                kept = MM_FOG;              /* MODERN-42: tiled in host space: not moved by a shift */
                brn = MMB_FOG;
            } else {
                kept = MM_CLASSIC;          /* MODERN-41: the classic pixel */
                brn = MMB_CLASSIC;
            }
        }
        {
            /* MODERN-60: the cities' names in the pack's face over what the rules above made */
            int lab = pmod_map_label(wx, wy, u > 65535u ? 65535u : u, v, fp, hx, hy, world_at, &d[hx - l]);
            if (lab != 0) {
                kept = lab == 3 ? MM_FOG : (lab == 2 ? MM_KEPT : kept);
                brn = MMB_CITY;
            } else if (brn == MMB_WORLD) {
                pmod_map_anim_mark(hx, hy, cw, pmap_g.geo.L.ch);
            }
        }
        if (f != NULL) {
            f[hx - l] = kept;
        }
        if (g_mm_br != NULL) {
            g_mm_br[hx - l] = brn;          /* MODERN-44: the verify's diagnosis only */
        }
    }
}

/* unit ZF: host row hy's pixels [l, r) out of the world image with the area weights (render_to's sharp rule) */
static void put_mix(uint32_t *d, int32_t hy, int32_t l, int32_t r, const uint32_t *pal)
{
    const PmapGeo *g = &pmap_g.geo;
    const PresentTaps *tx = &g->tx;
    const PresentTaps *ty = &g->ty;
    int32_t dy = hy - g->rc.t;
    int32_t j0 = ty->off[dy];
    int32_t j1 = ty->off[dy + 1];
    int32_t hx;
    for (hx = l; hx < r; hx++) {
        int32_t i0 = tx->off[hx - g->rc.l];
        int32_t i1 = tx->off[hx - g->rc.l + 1];
        size_t x = (size_t)(tx->idx[i0] - g_wc);    /* the taps of an axis are consecutive world pixels */
        const uint8_t *w = g_wm + (size_t)(ty->idx[j0] - g_wr) * (size_t)g_ww + x;
        uint8_t first = w[0];
        int same = 1;
        int32_t i;
        int32_t j;
        for (j = j0; j < j1 && same; j++, w += g_ww) {
            for (i = 0; i < i1 - i0; i++) {
                same &= w[i] == first;
            }
        }
        if (same) {
            *d++ = pal[first];
        } else {
            uint64_t cr = 0u;
            uint64_t cg = 0u;
            uint64_t cb = 0u;
            w = g_wm + (size_t)(ty->idx[j0] - g_wr) * (size_t)g_ww + x;
            for (j = j0; j < j1; j++, w += g_ww) {
                uint32_t rr = 0u;
                uint32_t rg = 0u;
                uint32_t rb = 0u;
                for (i = 0; i < i1 - i0; i++) {
                    uint32_t c = pal[w[i]];
                    uint32_t wt = tx->wt[i0 + i];
                    rr += wt * ((c >> 16) & 0xFFu);
                    rg += wt * ((c >> 8) & 0xFFu);
                    rb += wt * (c & 0xFFu);
                }
                cr += (uint64_t)rr * ty->wt[j];
                cg += (uint64_t)rg * ty->wt[j];
                cb += (uint64_t)rb * ty->wt[j];
            }
            *d++ = (uint32_t)(((cr + 0x80000000u) >> 32) << 16) | (uint32_t)(((cg + 0x80000000u) >> 32) << 8) |
                   (uint32_t)((cb + 0x80000000u) >> 32);
        }
    }
}

/* MODERN-41: host row hy's pixels [l, r) of the image (in the box) into d, in the drawn profile's colours */
static void put_base(uint32_t *d, int32_t hy, int32_t l, int32_t r, const uint32_t *pal)
{
    const PresentRect *b = &pmap_g.box;
    size_t o = (size_t)(hy - b->t) * (size_t)pmap_g.img_w + (size_t)(l - b->l);
    if (g_mix && g_wm != NULL) {
        put_mix(d, hy, l, r, pal);              /* unit ZF */
    } else if (pmap_g.geo.sharp) {
        memcpy(d, pmap_g.img32 + o, (size_t)(r - l) * sizeof(uint32_t));
    } else {
        const uint8_t *s = pmap_g.img + o;
        int32_t hx;
        for (hx = l; hx < r; hx++) {
            *d++ = pal[*s++];
        }
    }
}

/* MODERN-41: host row hy's pixels [l, r) put with the Modern pack: the kept ones copied, the others put (and kept) */
static void put_modern_kept(uint32_t *view, int32_t cw, int32_t hy, int32_t l, int32_t r, const uint32_t *pal,
                            PresentRect *cp)
{
    uint32_t *row = view + (size_t)hy * (size_t)cw;
    uint32_t *mrow = g_mm + (size_t)(hy - pmap_g.box.t) * (size_t)g_mm_w;   /* [hx - box.l]: the box's pixel */
    uint8_t *frow = g_mmf + (size_t)(hy - pmap_g.box.t) * (size_t)g_mm_w;
    int32_t bl = pmap_g.box.l;
    int32_t hx = l;
    int copied = 0;
    while (hx < r) {
        int32_t e = hx;
        if (frow[hx - bl] != MM_NONE) {
            while (e < r && frow[e - bl] != MM_NONE) {
                e++;
            }
            memcpy(row + hx, mrow + (hx - bl), (size_t)(e - hx) * sizeof(uint32_t));
            copied = 1;
        } else {
            while (e < r && frow[e - bl] == MM_NONE) {
                e++;
            }
            put_base(row + hx, hy, hx, e, pal);
            put_modern(row + hx, frow + (hx - bl), hy, hx, e, cw);
            memcpy(mrow + (hx - bl), row + hx, (size_t)(e - hx) * sizeof(uint32_t));
        }
        hx = e;
    }
    if (copied) {
        PresentRect c;
        c.l = l;
        c.t = hy;
        c.r = r;
        c.b = hy + 1;
        present_rect_union(cp, &c);             /* MODERN-42: the caller's (a band's own on the pool) */
    }
}

/* ---- MODERN-42: the put's rows in bands on the pool (host_par_run), when pmod_map_put_par_begin admits it: each band
 * writes only its own rows (the view's, the kept pixels', the animated marks') and its own copied rectangle, merged
 * after; the readers (sample, sprite_word, world_at, world_below_at, M, the world canvas, the clip) only read ---- */
#define PUT_PAR_BANDS 64
#define PUT_PAR_PX 65536
typedef struct PutPar {
    uint32_t *view;
    int32_t cw;
    PresentRect r;
    const uint32_t *pal;
    int nb;
    PresentRect cp[PUT_PAR_BANDS];
} PutPar;

static void put_band(void *arg, int i)
{
    PutPar *p = (PutPar *)arg;
    int32_t h = p->r.b - p->r.t;
    int32_t t = p->r.t + (int32_t)((int64_t)h * i / p->nb);
    int32_t b = p->r.t + (int32_t)((int64_t)h * (i + 1) / p->nb);
    int32_t hy;
    for (hy = t; hy < b; hy++) {
        put_modern_kept(p->view, p->cw, hy, p->r.l, p->r.r, p->pal, &p->cp[i]);
    }
}

/* 1 when rectangle r's kept put ran in bands on the pool */
static int put_par(uint32_t *view, int32_t cw, const PresentRect *r, const uint32_t *pal)
{
    static PutPar pp;
    int k;
    if (host_par_threads() < 2 || (int64_t)(r->r - r->l) * (int64_t)(r->b - r->t) < PUT_PAR_PX ||
        r->b - r->t < 2 || !pmod_map_put_par_begin(r, 1, cw, pmap_g.geo.L.ch)) {
        return 0;
    }
    pp.view = view;
    pp.cw = cw;
    pp.r = *r;
    pp.pal = pal;
    pp.nb = host_par_threads() * 2;
    pp.nb = pp.nb > PUT_PAR_BANDS ? PUT_PAR_BANDS : pp.nb;
    pp.nb = pp.nb > r->b - r->t ? r->b - r->t : pp.nb;
    memset(pp.cp, 0, sizeof pp.cp);
    host_par_run(pp.nb, put_band, &pp);
    pmod_map_put_par_end();
    for (k = 0; k < pp.nb; k++) {
        present_rect_union(&g_mm_copied, &pp.cp[k]);
    }
    return 1;
}
/* ---- end of MODERN-42 ---- */

/* unit ZF: a mixed layer's rows in bands on the pool */
static void mix_band(void *arg, int i)
{
    const PutPar *p = (const PutPar *)arg;
    int32_t h = p->r.b - p->r.t;
    int32_t hy = p->r.t + (int32_t)((int64_t)h * i / p->nb);
    int32_t b = p->r.t + (int32_t)((int64_t)h * (i + 1) / p->nb);
    for (; hy < b; hy++) {
        put_base(p->view + (size_t)hy * (size_t)p->cw + (size_t)p->r.l, hy, p->r.l, p->r.r, p->pal);
    }
}

static int mix_par(uint32_t *view, int32_t cw, const PresentRect *r, const uint32_t *pal)
{
    static PutPar pp;
    if (!g_mix || host_par_threads() < 2 || r->b - r->t < 2 ||
        (int64_t)(r->r - r->l) * (int64_t)(r->b - r->t) < PUT_PAR_PX) {
        return 0;
    }
    pp.view = view;
    pp.cw = cw;
    pp.r = *r;
    pp.pal = pal;
    pp.nb = host_par_threads() * 2;
    pp.nb = pp.nb > PUT_PAR_BANDS ? PUT_PAR_BANDS : pp.nb;
    pp.nb = pp.nb > r->b - r->t ? r->b - r->t : pp.nb;
    host_par_run(pp.nb, mix_band, &pp);
    return 1;
}

/* the image's pixels of host rectangle r (inside a clip rectangle) into the view */
static void put(uint32_t *view, int32_t cw, const PresentRect *r)
{
    const uint32_t *pal = palette_of(pmap_g.lprof);     /* extension D6d: the drawn profile's palette */
    int32_t hy;
    int modern = pmap_g.lprof == PRESENT_PROFILE_WINDOWS && pmod_map_on();
    int kept = 0;
    int based = 0;                              /* unit ZF: the base pixels put already */
    if (modern) {
        pmod_map_cover_begin();             /* MODERN-06: the squares' instances found afresh for this put */
        pmod_map_fog_begin(&pmap_g.geo.L);  /* MODERN-18 (D8): the fog's rule */
        kept = mm_ready();                  /* MODERN-41 */
        if (kept && !g_holding && g_iset && (pmap_g.geo.xo != g_ixo || pmap_g.geo.yo != g_iyo)) {
            whole_damage("zoom layer unmoved"); /* MODERN-42: an origin moved without its damage (never expected) */
        }
        if (kept && put_par(view, cw, r, pal)) {
            return;                             /* MODERN-42 */
        }
    } else {
        g_mm_live = 0;                      /* MODERN-41: another picture: nothing kept describes the image */
        based = mix_par(view, cw, r, pal);
    }
    for (hy = r->t; hy < r->b; hy++) {
        uint32_t *d = view + (size_t)hy * (size_t)cw + (size_t)r->l;
        if (kept) {
            put_modern_kept(view, cw, hy, r->l, r->r, pal, &g_mm_copied);   /* MODERN-41 */
            continue;
        }
        if (!based) {
            put_base(d, hy, r->l, r->r, pal);
        }
        if (modern) {
            put_modern(d, NULL, hy, r->l, r->r, cw);   /* MODERN-03b */
        } else {
            pmod_map_anim_row(hy, r->l, r->r, cw, pmap_g.geo.L.ch);   /* MODERN-06: nothing animated kept here */
        }
    }
}

/* extension D6f (the zoom layer's z order, the orchestrator's direction of 2026-10-16): r put less the covers, the
 * re-skins on the A canvas (pmap_dos_cover), which the A frame below shows: a DOS menu box, drop-down or message box
 * is never covered by the layer (each cover cuts a piece into at most 4) */
static void put_open(uint32_t *view, int32_t cw, const PresentRect *r, const PresentRect *cov, int ncov)
{
    PresentRect piece[4];
    PresentRect i;
    int n;
    int k;
    if (ncov == 0) {
        put(view, cw, r);
        return;
    }
    if (!rect_and(&i, r, &cov[0])) {
        put_open(view, cw, r, cov + 1, ncov - 1);
        return;
    }
    n = cut(r, &cov[0], piece);
    for (k = 0; k < n; k++) {
        put_open(view, cw, &piece[k], cov + 1, ncov - 1);
    }
}

int pmap_pending(void)
{
    const PmapState *s = &pmap_g;
    if (!s->ready) {
        return 0;
    }
    /* ---- extension D6d: a step of the play palette while the DOS layer is drawn (14.7) ---- */
    if (s->level != 0 && s->active && s->lprof == PRESENT_PROFILE_DOS) {
        uint32_t g = 0u;
        (void)pmap_dos_xrgb(&g);
        if (g != s->dpal_gen) {
            return 1;
        }
    }
    /* ---- end of extension D6d ---- */
    if (s->level != 0 && s->active && s->lprof == PRESENT_PROFILE_SNES && s->snes.pal_gen != s->spal_gen) {
        return 1;                               /* extension SNZ: a step of the SNES palette */
    }
    if (s->level != 0 && (g_pub || !s->active) && !pmap_src_ready()) {
        return s->restore_set || pmap_world_stale();    /* MODERN-44: the layer waits for its source's completion */
    }
    return s->restore_set || pmap_world_stale() ||
           (s->level != 0 && (s->recheck || (s->active && (!rect_empty(&s->dmg) || s->reconvert))));
}

int pmap_restore(PresentRect *logical)
{
    if (!pmap_g.ready) {
        return 0;
    }
    if (pmap_g.level != 0 || pmap_g.active) {
        pmap_g.recheck = 1;                     /* every show (5.2): a switch, options, a layout */
    }
    pmap_layer_update();
    if (!pmap_g.restore_set) {
        return 0;
    }
    *logical = pmap_g.restore;
    pmap_g.restore_set = 0;
    return 1;
}

/* MODERN-45: pmap_layer_cover's and pmap_layer_covers' condition: the Windows graphics' layer drawn over a client of
 * cw x ch */
static int cover_on(int32_t cw, int32_t ch)
{
    const PmapState *s = &pmap_g;
    return s->ready && s->active && s->level != 0 && s->lprof == PRESENT_PROFILE_WINDOWS && cw == s->geo.L.cw &&
           ch == s->geo.L.ch;
}

int pmap_layer_cover(int32_t cw, int32_t ch, PresentRect *r)
{
    const PmapState *s = &pmap_g;
    int64_t best = 0;
    int i;
    if (!cover_on(cw, ch)) {
        return 0;
    }
    for (i = 0; i < s->nrects; i++) {
        int64_t a = (int64_t)(s->rects[i].r - s->rects[i].l) * (int64_t)(s->rects[i].b - s->rects[i].t);
        if (a > best) {
            best = a;
            *r = s->rects[i];
        }
    }
    return best > 0;
}

/* MODERN-45 (the lead's request for present.c's mjob_less_cover): every clip rectangle, not only the largest */
int pmap_layer_covers(int32_t cw, int32_t ch, PresentRect *out, int max)
{
    const PmapState *s = &pmap_g;
    int n = 0;
    int i;
    if (out == NULL || max <= 0 || !cover_on(cw, ch)) {
        return 0;
    }
    for (i = 0; i < s->nrects; i++) {
        const PresentRect *c = &s->rects[i];
        if (rect_empty(c)) {
            continue;
        }
        if (n < max) {
            out[n++] = *c;
        } else {
            int k;
            int m = 0;                          /* more than max: the smallest kept gives way to a larger one */
            for (k = 1; k < n; k++) {
                if (rect_area(&out[k]) < rect_area(&out[m])) {
                    m = k;
                }
            }
            if (rect_area(c) > rect_area(&out[m])) {
                out[m] = *c;
            }
        }
    }
    return n;
}

/* ---- MODERN-43 (the windowless agent's palette-step present, 2026-11-08): a palette step puts again only the layer
 * pixels whose colour it changed ----
 * A step (CyclePaletteColors, the DOS play palette's, the SNES waves') put the whole box again, about 7 times a second
 * at zoom != 0.  A nearest layer pixel's colour depends on the palette only through its own index: put_base writes
 * pal[img]; the Modern put keeps a pixel MM_KEPT or MM_FOG only when it is made without the classic pixel (MM_CLASSIC:
 * the classic pixel, or a sprite drawn over it; MM_NONE: not known, taken as classic).  So the pixels put again are
 * those whose index's entry differs from the palette of the last overlay (g_rpal: every pixel the layer showed then
 * is in its colours), less the MM_KEPT and MM_FOG ones; their MM_CLASSIC memo is forgotten.  They are gathered as
 * the extents of RPAL_BAND-row bands, merged.  Not known (the first overlay, another profile, the sharp filter, no
 * image): the whole box, as before.  A step the flag missed (a palette taken while the window was not drawn) is found
 * by the same comparison. */
#define RPAL_BAND 32
#define RPAL_MAX 64
static uint32_t g_rpal[256];
static int g_rpal_prof = -1;            /* the profile whose palette g_rpal holds (-1: none) */
static uint64_t g_rpal_px;              /* the pixels the narrowed steps put (a count for tests) */

/* the box's rectangles (at most max) to put again for the palette's change since the last overlay: their count, 0
 * when no entry changed, -1 when not known (the whole box) */
static int reconvert_parts(PresentRect *out, int max)
{
    PmapState *s = &pmap_g;
    const uint32_t *pal = palette_of(s->lprof);
    uint8_t chg[256];
    int any = 0;
    int modern;
    int n = 0;
    int32_t w = s->img_w;
    int32_t h = s->img_h;
    int32_t y0;
    int i;
    if (g_mix && (s->geo.nx > s->geo.dx || s->geo.ny > s->geo.dy)) {
        return -1;                              /* unit ZF: reduced: the image does not have every world pixel */
    }
    if (g_rpal_prof != s->lprof || s->geo.sharp || s->img == NULL || w <= 0 || h <= 0 ||
        s->box.r - s->box.l != w || s->box.b - s->box.t != h) {
        return -1;
    }
    for (i = 0; i < 256; i++) {
        chg[i] = (uint8_t)(((pal[i] ^ g_rpal[i]) & 0xFFFFFFu) != 0u);
        any |= chg[i];
    }
    if (!any) {
        return 0;
    }
    modern = s->lprof == PRESENT_PROFILE_WINDOWS && pmod_map_on() && g_mm_live && g_mmf != NULL && g_mm_w == w &&
             g_mm_h == h && g_mm_epoch == pmod_map_epoch();
    for (y0 = 0; y0 < h; y0 += RPAL_BAND) {
        int32_t y1 = y0 + RPAL_BAND < h ? y0 + RPAL_BAND : h;
        int32_t l = w;
        int32_t r = 0;
        int32_t y;
        for (y = y0; y < y1; y++) {
            const uint8_t *ip = s->img + (size_t)y * (size_t)w;
            uint8_t *fp = modern ? g_mmf + (size_t)y * (size_t)w : NULL;
            int32_t x;
            for (x = 0; x < w; x++) {
                if (chg[ip[x]] && (fp == NULL || (fp[x] != MM_KEPT && fp[x] != MM_FOG))) {
                    if (fp != NULL) {
                        fp[x] = MM_NONE;        /* MM_CLASSIC: made again in the new colours */
                    }
                    l = x < l ? x : l;
                    r = x + 1 > r ? x + 1 : r;
                }
            }
        }
        if (l < r) {
            PresentRect c;
            c.l = s->box.l + l;
            c.t = s->box.t + y0;
            c.r = s->box.l + r;
            c.b = s->box.t + y1;
            if (n > 0 && out[n - 1].b == c.t) {
                PresentRect u = out[n - 1];
                int64_t au;
                int64_t a1 = (int64_t)(u.r - u.l) * (u.b - u.t);
                int64_t a2 = (int64_t)(c.r - c.l) * (c.b - c.t);
                present_rect_union(&u, &c);
                au = (int64_t)(u.r - u.l) * (u.b - u.t);
                if (4 * au <= 5 * (a1 + a2) || n == max) {
                    out[n - 1] = u;             /* merged: at most a quarter more */
                    continue;
                }
            } else if (n == max) {
                present_rect_union(&out[n - 1], &c);
                continue;
            }
            out[n++] = c;
        }
    }
    for (i = 0; g_mix && i < n; i++) {          /* unit ZF: the pixels before a changed one take a part of it */
        out[i].l -= out[i].l > s->box.l ? 1 : 0;
        out[i].t -= out[i].t > s->box.t ? 1 : 0;
    }
    return n;
}

uint64_t pmap_test_layer_palette_px(void)
{
    return g_rpal_px;
}
/* ---- end of MODERN-43 ---- */

/* ---- MODERN-44 (F1): the completed-source check (stale 13; the verify mode, and always under the test seam) ----
 * The pixels an overlay made afresh from the sources (not copied from the kept picture): the rectangle render rendered
 * (indices) and, for the Modern put, the clip pixels it put while their kept flag was MM_NONE (the flags taken before
 * the puts, g_s13f).  Each one's own world source at the geometry used: beyond the poles fine; in M fine when M's
 * generation is complete (pmap_m_complete); else the ring, fine at level < 0 (kept there only).  The bad ones and the
 * checked ones in an X line with stale 13 (expected 0: a publication from an incomplete source shows there) */
static uint8_t *g_s13f;
static size_t g_s13n;
static int g_s13ok;

static void s13_begin(int modern)
{
    size_t n = (size_t)pmap_g.img_w * (size_t)pmap_g.img_h;
    g_s13ok = 0;
    if (!modern || n == 0u || !mm_ready() || g_mmf == NULL || g_mm_w != pmap_g.img_w || g_mm_h != pmap_g.img_h) {
        return;
    }
    if (n > g_s13n) {
        host_free(g_s13f);
        g_s13f = (uint8_t *)host_alloc(n);
        g_s13n = g_s13f != NULL ? n : 0u;
    }
    if (g_s13f != NULL) {
        memcpy(g_s13f, g_mmf, n);
        g_s13ok = 1;
    }
}

static int in_rect(const PresentRect *r, int32_t x, int32_t y)
{
    return x >= r->l && x < r->r && y >= r->t && y < r->b;
}

static void s13_end(const PresentRect *rend, const PresentRect *own, const PresentRect *in, const PresentRect *rp,
                    int nrp, int modern)
{
    PmapState *s = &pmap_g;
    const PmapGeo *g = &s->geo;
    int prof = s->lprof;
    int mc;
    int ring_ok;
    uint64_t bad = 0u;
    uint64_t npx = 0u;
    int32_t fx = -1;
    int32_t fy = -1;
    PresentRect bb;
    PresentRect all;
    int i;
    int k;
    if (prof == PRESENT_PROFILE_SNES) {
        return;                                 /* extension SNZ: its sources are its play frame's */
    }
    bb = *rend;
    if (modern) {
        present_rect_union(&bb, own);
        present_rect_union(&bb, in);
        for (k = 0; k < nrp; k++) {
            present_rect_union(&bb, &rp[k]);
        }
    }
    if (rect_empty(&bb)) {
        return;
    }
    mc = pmap_m_complete();
    ring_ok = s->level < 0;                     /* kept at level < 0 only (pmap_src_ready) */
    memset(&all, 0, sizeof all);
    for (i = 0; i < s->nrects; i++) {
        PresentRect c;
        int32_t hy;
        if (!rect_and(&c, &s->rects[i], &bb)) {
            continue;
        }
        for (hy = c.t; hy < c.b; hy++) {
            int64_t wy = pmap_geo_y(g, hy);
            const uint8_t *f = g_s13ok ? g_s13f + (size_t)(hy - s->box.t) * (size_t)s->img_w : NULL;
            int32_t hx;
            for (hx = c.l; hx < c.r; hx++) {
                int64_t wx;
                int ok;
                if (modern) {
                    int put = in_rect(own, hx, hy) || in_rect(in, hx, hy);
                    for (k = 0; !put && k < nrp; k++) {
                        put = in_rect(&rp[k], hx, hy);
                    }
                    if (!put || (f != NULL && f[hx - s->box.l] != MM_NONE)) {
                        continue;               /* not put, or copied from the kept picture */
                    }
                }
                npx++;
                if (wy < 0 || wy >= PMAP_WORLD_H) {
                    continue;                   /* beyond the poles: black */
                }
                wx = pmap_geo_x(g, hx);
                ok = (prof == PRESENT_PROFILE_DOS ? pmap_dos_in_view(wx, wy) : pmap_m_in(wx, wy)) ? mc : ring_ok;
                if (!ok) {
                    if (bad == 0u) {
                        fx = hx;
                        fy = hy;
                    }
                    bad++;
                }
            }
        }
        present_rect_union(&all, &c);
    }
    g_stale13 += bad;
    if (present_verify_on && npx > 0u) {
        pspeed_verify(bad, npx, all.l, all.t, all.r, all.b, fx, fy, 13);
    }
}
/* ---- end of MODERN-44 ---- */

/* MODERN-44 (F1): an overlay publishes (renders the damage, moves the picture, puts it) only from a complete source
 * (pmap_src_ready); otherwise, with a picture published, it keeps it: no render, no move, no palette step (all stay
 * pending), only the scaler's pieces put again (the kept pixels copied as published, the image's indices in the
 * present colours) */
void pmap_overlay(uint32_t *view, int32_t cw, int32_t ch, PresentRect *host_damage)
{
    PmapState *s = &pmap_g;
    PresentRect in = *host_damage;
    PresentRect own;
    PresentRect rend;                           /* MODERN-44: the rectangle rendered */
    PresentRect a;
    PresentRect cov[PMAP_COVER_MAX];            /* extension D6f */
    PresentRect rp[RPAL_MAX];                   /* MODERN-43: a palette step's pixels */
    int nrp = 0;
    int ncov = 0;
    int i;
    int k2;
    int hold;
    int modern;
    int check;
    int remix = 0;                              /* unit ZF */
    if (!s->ready) {
        return;
    }
    if (s->level != 0 || s->active) {
        s->recheck = 1;                         /* every show (5.2): a switch, options, a layout */
    }
    pmap_layer_update();
    dos_palette();                              /* extension D6d: the play palette's step (14.7) */
    snes_palette();                             /* extension SNZ: the waves' step */
    if (!s->active || view == NULL || cw != s->geo.L.cw || ch != s->geo.L.ch) {
        return;
    }
    hold = g_pub && !pmap_src_ready();          /* MODERN-44 */
    g_holding = hold;
    modern = s->lprof == PRESENT_PROFILE_WINDOWS && pmod_map_on();
    memset(&own, 0, sizeof own);
    memset(&rend, 0, sizeof rend);
    if (hold) {
        hold_begin();
        g_n_hold_ovl++;
    } else {
        publish_begin();
        g_hold_ep = 0;
        remix = g_mix != mix_on();
        if (remix) {
            g_mix = !g_mix;
            s->dmg = s->box;                    /* the world image whole: a nearest put's damage may leave some out */
        }
        if (rect_and(&a, &s->dmg, &s->box)) {
            render(&a);
            own = a;
            rend = a;
        }
        memset(&s->dmg, 0, sizeof s->dmg);
        if (g_put_all) {
            own = s->box;                       /* MODERN-42: a shift moved the picture: put whole (mostly copied) */
            g_put_all = 0;
        }
        if (remix) {
            own = s->box;                       /* unit ZF: put the other way (Modern on or off, a filter chosen) */
            mm_forget_classic();
        }
        if (g_vk_stale != 0 && present_verify_on && modern) {
            own = s->box;                       /* MODERN-44: the whole layer put (its kept pixels copied), verified */
        }
        if (s->reconvert || (g_rpal_prof == s->lprof && memcmp(g_rpal, palette_of(s->lprof), sizeof g_rpal) != 0)) {
            s->reconvert = 0;
            nrp = reconvert_parts(rp, RPAL_MAX);    /* MODERN-43: the pixels the step changed */
            if (nrp < 0) {
                nrp = 0;
                own = s->box;
                mm_forget_classic();            /* MODERN-41: the palette's pixels made again */
            }
        }
    }
    check = present_verify_on || s->map_test;   /* MODERN-44: stale 13 */
    if (check) {
        s13_begin(modern);
    }
    memset(&g_mm_copied, 0, sizeof g_mm_copied);
    if (s->lprof == PRESENT_PROFILE_DOS) {
        ncov = pmap_dos_cover(&s->geo.L, cov, PMAP_COVER_MAX);   /* extension D6f: the re-skins stay on top */
    }
    for (i = 0; i < s->nrects; i++) {
        PresentRect p;
        if (rect_and(&p, &s->rects[i], &own)) {
            put_open(view, cw, &p, cov, ncov);
        }
        if (rect_and(&p, &s->rects[i], &in)) {
            /* the scaler wrote there: the layer again; MODERN-42: less what the put above wrote (the same pixels) */
            PresentRect piece[4];
            int np = cut(&p, &own, piece);
            int k;
            for (k = 0; k < np; k++) {
                put_open(view, cw, &piece[k], cov, ncov);
            }
        }
        for (k2 = 0; k2 < nrp; k2++) {          /* MODERN-43: a palette step's pixels, less the put above */
            if (rect_and(&p, &s->rects[i], &rp[k2])) {
                PresentRect piece[4];
                int np = cut(&p, &own, piece);
                int k;
                for (k = 0; k < np; k++) {
                    put_open(view, cw, &piece[k], cov, ncov);
                    g_rpal_px += (uint64_t)(piece[k].r - piece[k].l) * (uint64_t)(piece[k].b - piece[k].t);
                }
            }
        }
    }
    for (i = 0; i < nrp; i++) {
        present_rect_union(host_damage, &rp[i]);
    }
    if (!hold) {
        memcpy(g_rpal, palette_of(s->lprof), sizeof g_rpal);    /* MODERN-43: the colours the layer now shows */
        g_rpal_prof = s->lprof;
    }
    if (check) {
        s13_end(&rend, &own, &in, rp, nrp, modern);
    }
    /* MODERN-44 (putcost's F3): the kept pixels registered for the animated terrain's samples */
    pmod_map_anim_keep(g_mm_live ? g_mm : NULL, g_mm_w, g_mm_h, s->box.l, s->box.t);
    if (s->lprof == PRESENT_PROFILE_WINDOWS && pmod_map_anim_take()) {
        PresentRect fa;                         /* MODERN-06: the Modern terrain's next frame, without a put */
        if (pmod_map_anim_put(view, cw, ch, s->rects, s->nrects, &fa)) {
            present_rect_union(host_damage, &fa);
        }
    } else {
        /* MODERN-41: the kept pixels copied carry the animated terrain's frame of their put: its present frame;
         * MODERN-44 (putcost's finding on windowless's stale 8): the pixels rendered afresh as well.  The put samples
         * the animated terrain with terrain_art (double precision, at the present time), a step with ap_rows (fixed
         * point, at the step's time): a pixel rendered here and copied by a later put (MM_KEPT, then restored) showed
         * two values (one unit of blue on the ocean).  So every pixel this overlay put is given the step's sample (the
         * restore's mode 1 skips those already stamped by the current step; the Modern put only) */
        static PresentRect cr[PMAP_RECTS_MAX];
        PresentRect fa;
        PresentRect pu = g_mm_copied;
        int n = 0;
        if (modern) {
            present_rect_union(&pu, &own);
            present_rect_union(&pu, &in);
            for (i = 0; i < nrp; i++) {
                present_rect_union(&pu, &rp[i]);
            }
        }
        for (i = 0; i < s->nrects && !rect_empty(&pu); i++) {
            if (rect_and(&cr[n], &s->rects[i], &pu)) {
                n++;
            }
        }
        if (n > 0) {
            int st = 2;
            (void)pmod_map_anim_restore(view, cw, ch, cr, n, 0, &fa);   /* MODERN-44 (putcost's F3) */
            if (g_vk_stale != 0 && !hold) {
                st = g_vk_stale;                /* MODERN-44: pmap_layer_verify_kept's whole-layer check */
                g_vk_stale = 0;
            }
            if (present_verify_on) {
                mm_verify(view, cw, ch, cr, n, st);
            }
        }
    }
    if (g_clip_vfy && !hold && modern && present_verify_on) {
        g_clip_vfy = 0;                         /* MODERN-45: the clip after a local change, as shown */
        mm_verify(view, cw, ch, s->rects, s->nrects, 14);
    }
    if (ptrace_on) {
        /* MODERN-44 (the trace's diagnosis): the overlay's puts: hold, then the pixels put (own), the scaler's (in)
         * and the kept ones copied, in thousands */
        ptrace_note("lay", hold, (int32_t)(rect_area(&own) / 1000), (int32_t)(rect_area(&in) / 1000),
                    (int32_t)(rect_area(&g_mm_copied) / 1000));
    }
    present_rect_union(host_damage, &own);
    if (!hold) {
        const PmapGeo *g = &s->geo;
        g_pub = 1;                              /* MODERN-44: published, from a complete source (or none to keep) */
        g_shown.set = 1;
        g_shown.l = g->rc.l;
        g_shown.t = g->rc.t;
        g_shown.xo = g->xo;
        g_shown.yo = g->yo;
        g_shown.nx = g->nx;
        g_shown.dx = g->dx;
        g_shown.ny = g->ny;
        g_shown.dy = g->dy;
        g_pub_gen = g_clip_gen;                 /* MODERN-47 (popup): this clip's pixels put */
    }
    g_holding = 0;
    pspeed_map_held(hold);                      /* MODERN-44: the speed log's complete-picture time */
}

int pmap_active(void)
{
    return pmap_g.ready && pmap_g.active;
}

/* FILTER-65 (pmap.h) */
int pmap_layer_lattice(PresentRect *box, const PresentRect **rects, int *n, int32_t *l, int32_t *t, int64_t *nx,
                       int64_t *dx, int64_t *ny, int64_t *dy, int32_t *xo, int32_t *yo)
{
    const PmapState *s = &pmap_g;
    const PmapGeo *g = &s->geo;
    if (!s->ready || !s->active || !g->valid || s->nrects < 1 || rect_empty(&s->box) || g->nx < 1 || g->dx < 1 ||
        g->ny < 1 || g->dy < 1) {
        return 0;
    }
    *box = s->box;
    *rects = s->rects;
    *n = s->nrects;
    *l = g->rc.l;
    *t = g->rc.t;
    *nx = g->nx;
    *dx = g->dx;
    *ny = g->ny;
    *dy = g->dy;
    *xo = g->xo;
    *yo = g->yo;
    return 1;
}

/* MODERN-47 (popup; pmap.h) */
int pmap_layer_pop(PresentRect *box, uint32_t *gen)
{
    const PmapState *s = &pmap_g;
    *gen = g_clip_gen;
    if (!s->ready || !s->active || s->lprof == PRESENT_PROFILE_DOS || rect_empty(&s->box)) {
        return 0;
    }
    *box = s->box;
    return 1 | (s->restore_set ? 0 : 2) | (g_pub_gen == g_clip_gen ? 4 : 0);
}

const uint8_t *pmap_layer_image(int32_t *w, int32_t *h)
{
    if (!pmap_active()) {
        *w = 0;
        *h = 0;
        return NULL;
    }
    *w = pmap_g.geo.sharp ? 4 * pmap_g.img_w : pmap_g.img_w;
    *h = pmap_g.img_h;
    return pmap_g.geo.sharp ? (const uint8_t *)pmap_g.img32 : pmap_g.img;
}

/* ---- extension D6d (A-6, draft D 16.3) ---- */
const uint32_t *pmap_layer_sample(int prof, int32_t *w, int32_t *h)
{
    static uint32_t *buf;
    static uint8_t *ibuf;
    static size_t cap;
    static size_t icap;
    PmapState *s = &pmap_g;
    size_t px;
    int32_t bw;
    *w = 0;
    *h = 0;
    if (!s->ready || s->level == 0 || !s->live || !s->geo.valid || rect_empty(&s->box) ||
        (prof != PRESENT_PROFILE_WINDOWS && prof != PRESENT_PROFILE_DOS)) {
        return NULL;
    }
    if (prof == PRESENT_PROFILE_DOS ? !pmap_dos_inview_ready() : (s->m == NULL || s->mw != s->view.cw ||
                                                                   s->mh != s->view.ch)) {
        return NULL;                            /* no in-view source for that profile yet */
    }
    if (s->level < 0) {
        pmap_world_update_prof(prof);           /* the canvas as at this instant (7.4) */
    }
    bw = s->box.r - s->box.l;
    px = (size_t)bw * (size_t)(s->box.b - s->box.t);
    if (px > cap) {
        if (buf != NULL) {
            host_free(buf);
        }
        buf = (uint32_t *)host_alloc(px * sizeof(uint32_t));
        cap = px;
    }
    if (s->geo.sharp || s->geo.mix) {           /* unit ZF: with the weights, as put */
        render_to(&s->box, prof, &s->box, NULL, buf, bw);
    } else {
        const uint32_t *pal = palette_of(prof);
        size_t i;
        if (px > icap) {
            if (ibuf != NULL) {
                host_free(ibuf);
            }
            ibuf = (uint8_t *)host_alloc(px);
            icap = px;
        }
        render_to(&s->box, prof, &s->box, ibuf, NULL, bw);
        for (i = 0; i < px; i++) {
            buf[i] = pal[ibuf[i]];              /* the colours as that profile shows them now */
        }
    }
    *w = bw;
    *h = s->box.b - s->box.t;
    return buf;
}
/* ---- end of extension D6d ---- */

/* ---- extension SNZ (pmap.h) ---- */
static void snes_damage_extent(const PmapSnesSrc *e)
{
    if (e->m != NULL) {
        pmap_layer_damage_world(e->mxv, e->myv, (int64_t)e->mxv + e->mw, (int64_t)e->myv + e->mh);
    }
}

void pmap_snes_source(const PmapSnesSrc *src)
{
    PmapState *s = &pmap_g;
    PmapSnesSrc o = s->snes;
    int was = s->snes_set;
    if (src == NULL) {
        memset(&s->snes, 0, sizeof s->snes);
        s->snes_set = 0;
    } else {
        s->snes = *src;
        s->snes_set = 1;
    }
    if (was != s->snes_set || o.m != s->snes.m || o.mw != s->snes.mw || o.mh != s->snes.mh) {
        s->recheck = 1;                         /* the layer's profile, or its in-view source's size */
    }
    if (!s->active || s->lprof != PRESENT_PROFILE_SNES) {
        return;
    }
    if (o.ring != s->snes.ring || o.black != s->snes.black) {
        pmap_layer_damage_follow("zoom layer snes");    /* MODERN-42; MODERN-44: follows the view */
    } else if (o.m != s->snes.m || o.mxv != s->snes.mxv || o.myv != s->snes.myv || o.mw != s->snes.mw ||
               o.mh != s->snes.mh) {
        snes_damage_extent(&o);                 /* the old extent shows the world now, the new one the mirror */
        snes_damage_extent(&s->snes);
    }
}

void pmap_snes_damage(int64_t x0, int64_t y0, int64_t x1, int64_t y1, int copies)
{
    const PmapGeo *g = &pmap_g.geo;
    int64_t k0;
    int64_t k1;
    int64_t k;
    if (!pmap_g.active || pmap_g.lprof != PRESENT_PROFILE_SNES || !g->valid || x1 <= x0 || y1 <= y0) {
        return;
    }
    if (!copies) {
        damage_world(x0, y0, x1, y1, 0);        /* MODERN-44: the mirror's one copy (F8's copies: the M layer's) */
        return;
    }
    /* every copy [x0 + k W, x1 + k W) that meets the layer's world extent [xo, xo + wl) */
    k0 = pmap_fdiv((int64_t)g->xo - x1, PMAP_WORLD_W);
    k1 = pmap_fdiv((int64_t)g->xo + g->wl - x0, PMAP_WORLD_W);
    for (k = k0; k <= k1; k++) {
        damage_world(x0 + k * PMAP_WORLD_W, y0, x1 + k * PMAP_WORLD_W, y1, 0);
    }
}
/* ---- end of extension SNZ ---- */

/* MODERN-42 (pmap.h) */
uint64_t pmap_test_layer_shifts(void)
{
    return g_n_shifts;
}

/* ---- MODERN-44 (pmap_int.h, pmap.h) ---- */
int64_t pmap_wrap_d(int64_t d)
{
    return d - PMAP_WORLD_W * pmap_fdiv(d + PMAP_WORLD_W / 2, PMAP_WORLD_W);
}

int pmap_src_ready(void)
{
    if (pmap_layer_profile() == PRESENT_PROFILE_SNES) {
        return 1;                               /* extension SNZ: its sources are its play frame's */
    }
    /* the ring: at level < 0 kept whole from each snapshot (pmap_world.c; a newer snapshot damages what it changes),
     * a complete picture at every instant; at +1 not kept, never shown (pan's clamp keeps the layer in the view) */
    return pmap_m_complete();
}

void pmap_layer_shown_xy(int32_t hx, int32_t hy, int64_t *x, int64_t *y)
{
    /* the published mapping while the geometry waits for its publication (a source not complete, or a move or layout
     * not yet published); else the geometry's (which then is the picture's) */
    if (!g_shown.set || !g_pub || (pmap_src_ready() && !g_geo_pend)) {
        *x = pmap_geo_x(&pmap_g.geo, hx);
        *y = pmap_geo_y(&pmap_g.geo, hy);
        return;
    }
    *x = g_shown.xo + pmap_fdiv(((int64_t)hx - g_shown.l) * g_shown.nx, g_shown.dx);
    *y = g_shown.yo + pmap_fdiv(((int64_t)hy - g_shown.t) * g_shown.ny, g_shown.dy);
}

void pmap_layer_verify_kept(int stale)
{
    if (present_verify_on && stale > 0) {
        g_vk_stale = stale;                     /* at the next publishing overlay of the Modern layer */
    }
}

uint64_t pmap_test_layer_stale13(void)
{
    return g_stale13;
}

uint64_t pmap_test_layer_hold_overlays(void)
{
    return g_n_hold_ovl;
}
/* ---- end of MODERN-44 ---- */

/* MODERN-34 (pmap_int.h): the Modern layer's word of world pixel (wx, wy), its top (sprite_word) or below
 * (world_below_at, NONE where that gives none) */
uint32_t pmap_test_sprite_word(int64_t wx, int64_t wy, int below)
{
    uint32_t w = 0u;
    uint8_t ix = 0u;
    if (!below) {
        return sprite_word(wx, wy);
    }
    return world_below_at(wx, wy, &w, &ix) ? w : 0u;
}

#else
typedef int pmap_layer_unused_t;               /* CIV_OBSERVER 0: no layer (pmap_zoom.c) */
#endif /* CIV_OBSERVER */
