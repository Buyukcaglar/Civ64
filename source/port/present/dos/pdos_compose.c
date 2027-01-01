/*
 * pdos_compose.c - the N and A canvases (pdos_compose.h; extension D4a; ext-d1-draft-B.md 6).
 * Portable C; reads no emulation.
 */
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "host.h"
#include "pdos_common.h"
#include "pdos_compose.h"
#include "pdos_scene.h"
#include "pspeed.h"                             /* PERF-68: the damage check */

static int g_init;
static PdosMach g_mn, g_ma;
static PdosPlay g_play;
static PdosElem g_elem[PDOS_ELEM_MAX];
static uint32_t g_elem_gen[PDOS_ELEM_MAX];      /* the element's table generation at its last composition */
static int g_nelem;
static PresentFrame g_nf;                       /* the N frame, 320 x 200 (640 x 400 with the PC-98 driver) */
static int32_t g_nk = 1;                        /* OPT-GFX-PC98-03: N frame pixels per N canvas unit (fit_n) */
static PresentFrame g_af;                       /* the A frame when elements are set */
static int g_af_ready;
static uint8_t g_nrgb[768];                     /* the N machine's DAC through pdos_v8 */
static uint32_t g_nrgb_gen;
static uint32_t g_arg_gen;                      /* the play table's generation at the last composition */
static PresentRect g_dirty[3];                  /* [canvas]: changed, not yet composed */
static PresentRect g_pending[3];                /* [canvas]: composed, not yet taken */
static PresentRect g_core_dmg;                  /* core present rectangles since the last take */
static int g_a_all;                             /* the next A frame is wholly damaged */
static int g_started;                           /* a core present or an N drawing has happened */
static int g_wover;
static int g_handoff_n;
static uint32_t g_n_gen0;
static uint8_t g_ibuf[4 * PDOS_N_W * PDOS_N_H]; /* the N canvas with its overlays, for the dumps (at 2 x 2 for the
                                                   PC-98 driver) */
static PresentRect g_hold[PDOS_HOLD_MAX];       /* extension D6fS-a: the A frame's held rectangles */
static int g_nhold;
static PresentRect g_held;                      /* changed inside them, not yet composed */
static const PresentFrame *g_last_core;         /* the core frame of the last frame composed */
static const PresentFrame *g_core_src;          /* the core frame named by the profile (pdos_compose_set_core) */
/* ---- PERF-68 (step 3): the A composition by what is not under an opaque element and an exact list.  The boxes
 * (g_dirty, g_pending, the damage returned) stay as they were; inside the box refresh_a composes only (1) its pixels
 * that no visible opaque A element covers (uncovered: the core frame shows there, and its changes are not listed) and
 * (2) the list of what changed in the elements (g_xl: every union into g_dirty[A] but the core's, an element's old
 * area, and a play palette's change as the tiles whose pixels hold a changed index).  A pixel under a cover depends
 * on the elements alone, so it is composed when one of them changed there: the frame is what composing the whole box
 * leaves.  What was composed goes to the profile with the frame taken (pdos_compose_frame_parts), and from it to the
 * scaler (present.h present_frame_parts). ---- */
static PresentRect g_xl[PRESENT_PARTS_MAX];     /* A: what changed in the elements, not yet composed */
static int g_xln;
static PresentRect g_xc[PRESENT_PARTS_MAX];     /* A: the rectangles composed, not yet taken */
static int g_xcn;
static PresentRect g_xt[PRESENT_PARTS_MAX];     /* those taken with the last frame (g_xtn -1: not known) */
static int g_xtn = -1;
static PresentRect g_elem_was[PDOS_ELEM_MAX];   /* an A element's area when last seen (a surface resized in place) */
static uint8_t g_ptab_was[768];                 /* the play table at the last composition that saw it change */
static int g_ptab_ok;
static int g_fine = 1;                          /* 0: refresh_a composes its rectangle whole (pdos_compose_set_fine) */
#define PDOS_UNC_MAX 64                         /* uncovered rectangles at most (more: the box whole) */
#define PDOS_CYC_T 16                           /* a palette step's tiles: 16 x 16 frame pixels */
#define PDOS_CYC_TW 256                         /* (frames up to 4096 x 2560) */
#define PDOS_CYC_TH 160
#define PDOS_CYC_CHG_MAX 48                     /* more table entries changed: the elements' areas whole */
#define PDOS_CYC_RECTS 128                      /* tile rows' runs at most (more: coarser tiles, up to 128 pixels) */
static uint8_t g_cyc[PDOS_CYC_TH][PDOS_CYC_TW];
/* PARITY-WM (pdos_compose.h pdos_compose_under_want): the boxes' rectangles, whether each matched an A element's area
 * at the last composition, the elements so matched (left out of the under pixels) and the under pixels themselves (the
 * A frame's size; only the wanted rectangles are kept current) */
static PresentRect g_uw[PDOS_UNDER_MAX];
static uint8_t g_uok[PDOS_UNDER_MAX];
static int g_uwn;
static int g_u_all = 1;                         /* the wanted rectangles are composed whole at the next composition */
static uint8_t g_uskip[PDOS_ELEM_MAX];
static PresentFrame g_au;
static int g_au_ready;

static void ensure(void)
{
    if (!g_init) {
        pdos_mach_init(&g_mn);
        pdos_mach_init(&g_ma);
        pdos_mach_set_driver(&g_ma);                 /* OPT-GFX-EGA-05: the DOS shadows draw by the program's driver */
        present_frame_init(&g_nf, PDOS_N_W, PDOS_N_H);
        g_init = 1;
    }
}

static PresentRect whole(int32_t w, int32_t h)
{
    PresentRect r;
    r.l = 0;
    r.t = 0;
    r.r = w;
    r.b = h;
    return r;
}

static PresentRect empty_rect(void)
{
    PresentRect r;
    r.l = r.t = r.r = r.b = 0;
    return r;
}

/* the page area B's screen shows: page 0 on VGA (G#31 copies into it), the CRT controller's page on EGA (E#31 flips;
 * OPT-GFX-EGA-03) */
static PdosSurf *shown_n(void)
{
    return &g_mn.page[g_mn.shown < PDOS_PAGES ? g_mn.shown : 0u];
}

/* OPT-GFX-PC98-03 (docs/pc98-graphics-record.md 7 item 6): the N frame has the N machine's page size, 640 x 400 with
 * the PC-98 driver (pdos_mach_set_p98), whose pages hold 2 x 2 pixels a DOS pixel; the N canvas's units (the elements'
 * positions, pdos_compose_n_read) stay DOS pixels.  A new size damages the frame whole. */
static int32_t n_scale(void)
{
    return g_mn.page[0].k == 2u ? 2 : 1;
}

static void fit_n(void)
{
    int32_t k = n_scale();
    if (k != g_nk || g_nf.w != PDOS_N_W * k || g_nf.h != PDOS_N_H * k) {
        g_nk = k;
        present_frame_free(&g_nf);
        present_frame_init(&g_nf, PDOS_N_W * k, PDOS_N_H * k);
        g_dirty[PDOS_CV_N] = whole(PDOS_N_W * k, PDOS_N_H * k);
        g_pending[PDOS_CV_N] = whole(PDOS_N_W * k, PDOS_N_H * k);
    }
}

int pdos_compose_n_scale(void)
{
    ensure();
    return (int)n_scale();
}

void pdos_compose_reset(void)
{
    ensure();
    pdos_mach_reset(&g_mn);
    pdos_mach_reset(&g_ma);
    pdos_play_reset(&g_play);
    memset(g_elem, 0, sizeof g_elem);
    memset(g_elem_gen, 0, sizeof g_elem_gen);
    g_nelem = 0;
    if (g_af_ready) {
        present_frame_free(&g_af);
        g_af_ready = 0;
    }
    g_nk = n_scale();
    present_frame_free(&g_nf);
    present_frame_init(&g_nf, PDOS_N_W * g_nk, PDOS_N_H * g_nk);
    g_nrgb_gen = ~0u;
    g_arg_gen = ~0u;
    g_dirty[PDOS_CV_N] = whole(g_nf.w, g_nf.h);
    g_dirty[PDOS_CV_A] = empty_rect();
    g_pending[PDOS_CV_N] = whole(g_nf.w, g_nf.h);
    g_pending[PDOS_CV_A] = empty_rect();
    g_core_dmg = empty_rect();
    g_a_all = 1;
    g_started = 0;
    g_wover = 0;
    g_handoff_n = 0;
    g_n_gen0 = g_mn.page[0].gen;
    memset(g_hold, 0, sizeof g_hold);           /* extension D6fS-a */
    g_nhold = 0;
    g_held = empty_rect();
    g_last_core = NULL;
    g_core_src = NULL;
    g_xln = 0;                                  /* PERF-68 (step 3) */
    g_xcn = 0;
    g_xtn = -1;
    g_ptab_ok = 0;
    memset(g_elem_was, 0, sizeof g_elem_was);
    g_uwn = 0;                                  /* PARITY-WM */
    g_u_all = 1;
    memset(g_uok, 0, sizeof g_uok);
    memset(g_uskip, 0, sizeof g_uskip);
}

PdosMach *pdos_mn(void)
{
    ensure();
    return &g_mn;
}

PdosMach *pdos_ma(void)
{
    ensure();
    return &g_ma;
}

PdosPlay *pdos_play(void)
{
    ensure();
    return &g_play;
}

uint32_t pdos_compose_n_dac_gen(void)
{
    ensure();
    return g_mn.dac.gen;
}

/* ---- elements ------------------------------------------------------------------------------------ */
/* OPT-GFX-PC98-05: the element's surface pixels a DOS pixel (a surface of k 2 is the PC-98's resolution) */
static int32_t surf_k(const PdosElem *e)
{
    return e->s != NULL && e->s->k == 2u ? 2 : 1;
}

/* surface pixels v of the element in canvas units times m (m frame pixels a unit), rounded down or up */
static int32_t to_units(const PdosElem *e, int32_t v, int32_t m, int up)
{
    int32_t n = v * (int32_t)e->k * m;
    int32_t d = surf_k(e);
    return up ? (n + d - 1) / d : n / d;
}

static PresentRect elem_area(const PdosElem *e)
{
    PresentRect r;
    r.l = e->x;
    r.t = e->y;
    r.r = e->x + (e->s != NULL ? to_units(e, e->s->w, 1, 1) : 0);
    r.b = e->y + (e->s != NULL ? to_units(e, e->s->h, 1, 1) : 0);
    return r;
}

/* the surface rectangle sd in canvas units, rounded outward */
static PresentRect elem_rect(const PdosElem *e, PresentRect sd)
{
    PresentRect c;
    c.l = e->x + to_units(e, sd.l, 1, 0);
    c.t = e->y + to_units(e, sd.t, 1, 0);
    c.r = e->x + to_units(e, sd.r, 1, 1);
    c.b = e->y + to_units(e, sd.b, 1, 1);
    return c;
}

/* PERF-68 (step 3): r to the A canvas's damage and to its list of what changed in the elements */
static void dirty_a(PresentRect r)
{
    present_rect_union(&g_dirty[PDOS_CV_A], &r);
    g_xln = present_parts_add(g_xl, g_xln, PRESENT_PARTS_MAX, &r);
}

/* PERF-68 (step 3): r to the list alone (an area no damage holds: the box stays as it was) */
static void list_a(PresentRect r)
{
    g_xln = present_parts_add(g_xl, g_xln, PRESENT_PARTS_MAX, &r);
}

/* r in the canvas's units; the N canvas's damage is kept in frame pixels (OPT-GFX-PC98-03) */
static void damage_canvas(int canvas, PresentRect r)
{
    if (canvas == PDOS_CV_N && g_nk != 1) {
        r.l *= g_nk;
        r.t *= g_nk;
        r.r *= g_nk;
        r.b *= g_nk;
    }
    if (canvas == PDOS_CV_A) {
        dirty_a(r);                             /* PERF-68 (step 3) */
        return;
    }
    present_rect_union(&g_dirty[canvas], &r);
}

static int elem_set_at(const PdosElem *e, int under)
{
    int i;
    int at;
    ensure();
    if (e->s == NULL || e->k < 1u || e->k > 2u || (e->canvas != PDOS_CV_N && e->canvas != PDOS_CV_A)) {
        return -1;
    }
    for (i = 0; i < g_nelem; i++) {
        if (g_elem[i].id == e->id && g_elem[i].canvas == e->canvas) {
            /* (PERF-68, a note: the old area is the old place at the surface's size of NOW.  A surface resized in
             * place since the last composition, a window's shadow at its window's new size, gives only its new
             * extent here and in its own damage, so the rest of the area composed last keeps its older pixels until
             * the core frame is presented there or the composition is made anew: the damage check's g_vac, below) */
            PresentRect old = elem_area(&g_elem[i]);
            if (e->canvas == PDOS_CV_A) {
                list_a(g_elem_was[i]);          /* PERF-68 (step 3): its area when last seen (the note above) */
            }
            damage_canvas(e->canvas, old);
            g_elem[i] = *e;
            g_elem_gen[i] = ~0u;
            g_elem_was[i] = elem_area(&g_elem[i]);
            damage_canvas(e->canvas, elem_area(&g_elem[i]));
            return 0;
        }
    }
    if (g_nelem >= PDOS_ELEM_MAX) {
        pdos_diag_note(PDOS_DIAG_ELEM_FULL);
        return -1;
    }
    if (e->canvas == PDOS_CV_A && pdos_compose_elem_count(PDOS_CV_A) == 0) {
        g_a_all = 1;                    /* the A frame becomes a private composition */
    }
    at = g_nelem;
    if (under) {
        at = 0;                         /* extension D6fS-a: below the canvas's elements (the slots are in z order) */
        memmove(&g_elem[1], &g_elem[0], (size_t)g_nelem * sizeof g_elem[0]);
        memmove(&g_elem_gen[1], &g_elem_gen[0], (size_t)g_nelem * sizeof g_elem_gen[0]);
        memmove(&g_elem_was[1], &g_elem_was[0], (size_t)g_nelem * sizeof g_elem_was[0]);   /* PERF-68 */
    }
    g_elem[at] = *e;
    g_elem_gen[at] = ~0u;
    g_elem_was[at] = elem_area(&g_elem[at]);    /* PERF-68 (step 3) */
    damage_canvas(e->canvas, elem_area(&g_elem[at]));
    g_nelem++;
    return 0;
}

int pdos_compose_elem_set(const PdosElem *e)
{
    return elem_set_at(e, 0);
}

int pdos_compose_elem_set_under(const PdosElem *e)
{
    return elem_set_at(e, 1);
}

void pdos_compose_elem_remove(uint16_t id, int canvas)
{
    int i;
    ensure();
    for (i = 0; i < g_nelem; i++) {
        if (g_elem[i].id == id && g_elem[i].canvas == canvas) {
            if (canvas == PDOS_CV_A) {
                list_a(g_elem_was[i]);          /* PERF-68 (step 3): its area when last seen */
            }
            damage_canvas(canvas, elem_area(&g_elem[i]));
            memmove(&g_elem[i], &g_elem[i + 1], (size_t)(g_nelem - i - 1) * sizeof g_elem[0]);
            memmove(&g_elem_gen[i], &g_elem_gen[i + 1], (size_t)(g_nelem - i - 1) * sizeof g_elem_gen[0]);
            memmove(&g_elem_was[i], &g_elem_was[i + 1], (size_t)(g_nelem - i - 1) * sizeof g_elem_was[0]);
            g_nelem--;
            memset(&g_elem[g_nelem], 0, sizeof g_elem[0]);
            if (canvas == PDOS_CV_A && pdos_compose_elem_count(PDOS_CV_A) == 0) {
                g_a_all = 1;            /* back to the core frame itself */
            }
            return;
        }
    }
}

int pdos_compose_elem_count(int canvas)
{
    int i, n = 0;
    for (i = 0; i < g_nelem; i++) {
        n += g_elem[i].canvas == canvas;
    }
    return n;
}

void pdos_compose_elem_damage(uint16_t id, int canvas, PresentRect r)
{
    int i;
    for (i = 0; i < g_nelem; i++) {
        if (g_elem[i].id == id && g_elem[i].canvas == canvas) {
            damage_canvas(canvas, elem_rect(&g_elem[i], r));
            return;
        }
    }
}

/* ---- composition ---------------------------------------------------------------------------------- */
static uint32_t xrgb_of(const uint8_t *tab, uint8_t idx)
{
    return ((uint32_t)tab[3u * idx] << 16) | ((uint32_t)tab[3u * idx + 1u] << 8) | tab[3u * idx + 2u];
}

static int in_clip(const PdosElem *e, int32_t x, int32_t y)
{
    int i;
    /* ---- extension D6c: the exclusions (pdos_compose.h PdosElem.excl) ---- */
    for (i = 0; i < e->nexcl && i < PDOS_EXCL_MAX; i++) {
        if (x >= e->excl[i].l && x < e->excl[i].r && y >= e->excl[i].t && y < e->excl[i].b) {
            return 0;
        }
    }
    /* ---- end of extension D6c ---- */
    if (e->nclip <= 0) {
        return 1;
    }
    for (i = 0; i < e->nclip && i < PDOS_CLIP_MAX; i++) {
        if (x >= e->clip[i].l && x < e->clip[i].r && y >= e->clip[i].t && y < e->clip[i].b) {
            return 1;
        }
    }
    return 0;
}

/* extension D5b (draft B 6.1): the composition of refresh_n and pdos_compose_indexed, read for a part */
void pdos_compose_n_read(PresentRect r, uint16_t below, uint8_t *dst, int32_t pitch)
{
    PresentRect c = r;
    const PdosSurf *p0;
    int top = -1;
    int i;
    int32_t x, y;
    ensure();
    present_rect_clip(&c, PDOS_N_W, PDOS_N_H);
    if (present_rect_empty(&c) || dst == NULL) {
        return;
    }
    p0 = shown_n();
    for (y = c.t; y < c.b; y++) {
        if (p0->k == 2u) {                          /* OPT-GFX-PC98-03: each DOS pixel's top-left pixel */
            const uint8_t *src = p0->px + (size_t)(2 * y) * (size_t)p0->stride;
            uint8_t *row = dst + (size_t)(y - r.t) * (size_t)pitch;
            for (x = c.l; x < c.r; x++) {
                row[x - r.l] = src[2 * x];
            }
            continue;
        }
        memcpy(dst + (size_t)(y - r.t) * (size_t)pitch + (size_t)(c.l - r.l),
               p0->px + (size_t)y * (size_t)p0->stride + (size_t)c.l, (size_t)(c.r - c.l));
    }
    for (i = 0; i < g_nelem && top < 0; i++) {
        if (g_elem[i].canvas == PDOS_CV_N && g_elem[i].id == below) {
            top = i;                                /* the elements before it are below it */
        }
    }
    if (top < 0) {
        top = g_nelem;
    }
    for (i = 0; i < top; i++) {
        const PdosElem *e = &g_elem[i];
        PresentRect a;
        if (e->canvas != PDOS_CV_N || !e->visible || e->s == NULL || e->k == 0u) {
            continue;
        }
        a = elem_area(e);
        a.l = a.l > c.l ? a.l : c.l;
        a.t = a.t > c.t ? a.t : c.t;
        a.r = a.r < c.r ? a.r : c.r;
        a.b = a.b < c.b ? a.b : c.b;
        for (y = a.t; y < a.b; y++) {
            const uint8_t *src = e->s->px + (size_t)((y - e->y) * surf_k(e) / e->k) * (size_t)e->s->stride;
            uint8_t *row = dst + (size_t)(y - r.t) * (size_t)pitch;
            for (x = a.l; x < a.r; x++) {
                uint8_t idx = src[(x - e->x) * surf_k(e) / e->k];
                if ((idx != 0u || e->opaque) && in_clip(e, x, y)) {
                    row[x - r.l] = idx;
                }
            }
        }
    }
}

void pdos_compose_n_read2(PresentRect r, uint16_t below, uint8_t *dst, int32_t pitch)
{
    PresentRect c = r;
    const PdosSurf *p0;
    int top = -1;
    int i;
    int32_t x, y;
    ensure();
    present_rect_clip(&c, PDOS_N_W, PDOS_N_H);
    p0 = shown_n();
    if (present_rect_empty(&c) || dst == NULL || p0->k != 2u) {
        return;
    }
    for (y = 2 * c.t; y < 2 * c.b && y < p0->h; y++) {
        memcpy(dst + (size_t)(y - 2 * r.t) * (size_t)pitch + (size_t)(2 * (c.l - r.l)),
               p0->px + (size_t)y * (size_t)p0->stride + (size_t)(2 * c.l), (size_t)(2 * (c.r - c.l)));
    }
    for (i = 0; i < g_nelem && top < 0; i++) {
        if (g_elem[i].canvas == PDOS_CV_N && g_elem[i].id == below) {
            top = i;
        }
    }
    if (top < 0) {
        top = g_nelem;
    }
    for (i = 0; i < top; i++) {
        const PdosElem *e = &g_elem[i];
        PresentRect a;
        int32_t ek, sk;
        if (e->canvas != PDOS_CV_N || !e->visible || e->s == NULL || e->k == 0u) {
            continue;
        }
        a = elem_area(e);
        a.l = a.l > c.l ? a.l : c.l;
        a.t = a.t > c.t ? a.t : c.t;
        a.r = a.r < c.r ? a.r : c.r;
        a.b = a.b < c.b ? a.b : c.b;
        ek = 2 * (int32_t)e->k;
        sk = surf_k(e);
        for (y = 2 * a.t; y < 2 * a.b; y++) {
            int32_t sy = (y - 2 * e->y) * sk / ek;
            const uint8_t *src;
            uint8_t *row = dst + (size_t)(y - 2 * r.t) * (size_t)pitch;
            if (sy < 0 || sy >= e->s->h) {
                continue;
            }
            src = e->s->px + (size_t)sy * (size_t)e->s->stride;
            for (x = 2 * a.l; x < 2 * a.r; x++) {
                int32_t sx = (x - 2 * e->x) * sk / ek;
                uint8_t idx;
                if (sx < 0 || sx >= e->s->w) {
                    continue;
                }
                idx = src[sx];
                if ((idx != 0u || e->opaque) && in_clip(e, x / 2, y / 2)) {
                    row[x - 2 * r.l] = idx;
                }
            }
        }
    }
}

/* PERF-67: draw_elem's mask, a chunk of a row at a time (no allocation in present/dos) */
#define PDOS_MASK_CHUNK 4096

/* mask (frame columns c0..c1) set to v over frame columns [l, r) */
static void mask_span(uint8_t *mask, int32_t c0, int32_t c1, int32_t l, int32_t r, uint8_t v)
{
    if (l < c0) {
        l = c0;
    }
    if (r > c1) {
        r = c1;
    }
    if (l < r) {
        memset(mask + (l - c0), v, (size_t)(r - l));
    }
}

/* the element's pixels inside r (frame pixels, nk of them a canvas unit: OPT-GFX-PC98-03) written to the frame */
static void draw_elem(const PdosElem *e, PresentFrame *f, PresentRect r, const uint8_t *def_tab, int32_t nk)
{
    const uint8_t *tab = e->rgb8 != NULL ? e->rgb8 : def_tab;
    PresentRect a = elem_area(e);
    int32_t x, y;
    int32_t ex = e->x * nk;
    int32_t ey = e->y * nk;
    int32_t ek = (int32_t)e->k * nk;                     /* frame pixels for sk surface pixels */
    int32_t sk = surf_k(e);
    if (!e->visible || e->s == NULL) {
        return;
    }
    a.l *= nk;
    a.t *= nk;
    a.r *= nk;
    a.b *= nk;
    if (r.l < a.l) {
        r.l = a.l;
    }
    if (r.t < a.t) {
        r.t = a.t;
    }
    if (r.r > a.r) {
        r.r = a.r;
    }
    if (r.b > a.b) {
        r.b = a.b;
    }
    present_rect_clip(&r, f->w, f->h);
    if (r.r <= r.l || r.b <= r.t) {
        return;
    }
    /* PERF-67: the same pixels as a per-pixel in_clip and xrgb_of, faster: the colours of the 256 indices once, the
     * row's clip and exclusion rectangles once per chunk of the row as a mask (x / nk in [l, r) is x in
     * [l * nk, r * nk) for x >= 0), and no division while the element is not scaled ((v * k) / k is v) */
    {
        static uint8_t mask[PDOS_MASK_CHUNK];
        uint32_t lut[256];
        int32_t nclip = e->nclip < PDOS_CLIP_MAX ? e->nclip : PDOS_CLIP_MAX;
        int32_t nexcl = e->nexcl < PDOS_EXCL_MAX ? e->nexcl : PDOS_EXCL_MAX;
        int use_mask = nclip > 0 || nexcl > 0;
        int same = sk == ek;
        int i;
        for (i = 0; i < 256; i++) {
            lut[i] = xrgb_of(tab, (uint8_t)i);
        }
        for (y = r.t; y < r.b; y++) {
            uint32_t *row = f->px + (size_t)y * (size_t)f->w;
            int32_t sy = same ? y - ey : (y - ey) * sk / ek;
            const uint8_t *src = e->s->px + (size_t)sy * (size_t)e->s->stride;
            int32_t cy = y / nk;
            int32_t c0;
            for (c0 = r.l; c0 < r.r; c0 += PDOS_MASK_CHUNK) {
                int32_t c1 = r.r - c0 > PDOS_MASK_CHUNK ? c0 + PDOS_MASK_CHUNK : r.r;
                if (use_mask) {
                    memset(mask, nclip > 0 ? 0 : 1, (size_t)(c1 - c0));
                    for (i = 0; i < nclip; i++) {
                        const PresentRect *c = &e->clip[i];
                        if (cy >= c->t && cy < c->b) {
                            mask_span(mask, c0, c1, c->l * nk, c->r * nk, 1u);
                        }
                    }
                    for (i = 0; i < nexcl; i++) {
                        const PresentRect *c = &e->excl[i];
                        if (cy >= c->t && cy < c->b) {
                            mask_span(mask, c0, c1, c->l * nk, c->r * nk, 0u);
                        }
                    }
                }
                for (x = c0; x < c1; x++) {
                    uint8_t idx = same ? src[x - ex] : src[(x - ex) * sk / ek];
                    if ((idx == 0u && !e->opaque) || (use_mask && mask[x - c0] == 0u)) {
                        continue;
                    }
                    row[x] = lut[idx];
                }
            }
        }
    }
}

/* PERF-68: the damage check's (below): the elements' areas at this composition, and the rectangle composed */
static void check_look(int canvas, int32_t nk, int32_t fw, int32_t fh);
static void check_composed(int canvas, const PresentRect *r, int32_t fw, int32_t fh);

/* the N canvas: the DAC table, then the damage of page 0 and of the N elements, then the frame */
static void refresh_n(void)
{
    int i;
    PresentRect r;
    fit_n();
    if (g_mn.dac.gen != g_nrgb_gen) {
        pdos_dac_to_rgb8(&g_mn.dac, g_nrgb);
        g_nrgb_gen = g_mn.dac.gen;
        g_dirty[PDOS_CV_N] = whole(g_nf.w, g_nf.h);            /* any DAC change damages the frame */
    }
    r = pdos_surf_take_damage(shown_n());
    present_rect_union(&g_dirty[PDOS_CV_N], &r);
    for (i = 0; i < g_nelem; i++) {
        PdosElem *e = &g_elem[i];
        PresentRect sd;
        if (e->canvas != PDOS_CV_N || e->s == NULL) {
            continue;
        }
        sd = pdos_surf_take_damage(e->s);
        if (!present_rect_empty(&sd)) {
            damage_canvas(PDOS_CV_N, elem_rect(e, sd));
        }
        if (e->rgb8 != NULL && e->rgb_gen != g_elem_gen[i]) {
            g_elem_gen[i] = e->rgb_gen;
            damage_canvas(PDOS_CV_N, elem_area(e));
        }
    }
    if (pspeed_check_on) {
        check_look(PDOS_CV_N, g_nk, g_nf.w, g_nf.h);            /* PERF-68: the damage check (a test aid) */
    }
    r = g_dirty[PDOS_CV_N];
    present_rect_clip(&r, g_nf.w, g_nf.h);
    if (!present_rect_empty(&r)) {
        int32_t x, y;
        const PdosSurf *p0 = shown_n();
        for (y = r.t; y < r.b; y++) {
            uint32_t *row = g_nf.px + (size_t)y * (size_t)g_nf.w;
            const uint8_t *src = p0->px + (size_t)y * (size_t)p0->stride;
            for (x = r.l; x < r.r; x++) {
                row[x] = xrgb_of(g_nrgb, src[x]);
            }
        }
        for (i = 0; i < g_nelem; i++) {
            if (g_elem[i].canvas == PDOS_CV_N) {
                draw_elem(&g_elem[i], &g_nf, r, g_nrgb, g_nk);
            }
        }
        if (pspeed_check_on) {
            check_composed(PDOS_CV_N, &r, g_nf.w, g_nf.h);      /* PERF-68: the damage check (a test aid) */
        }
        present_rect_union(&g_pending[PDOS_CV_N], &r);
    }
    g_dirty[PDOS_CV_N] = empty_rect();
}

/* the A canvas: the core frame itself while no element is set; else the private composition */
/* the base and the A elements over rectangle r of the private A composition */
static void compose_a(const PresentFrame *core, PresentRect r, const uint8_t *ptab)
{
    int32_t y;
    int i;
    for (y = r.t; y < r.b; y++) {
        memcpy(g_af.px + (size_t)y * (size_t)g_af.w + (size_t)r.l, core->px + (size_t)y * (size_t)core->w + (size_t)r.l,
               (size_t)(r.r - r.l) * sizeof(uint32_t));
    }
    for (i = 0; i < g_nelem; i++) {
        if (g_elem[i].canvas == PDOS_CV_A) {
            draw_elem(&g_elem[i], &g_af, r, ptab, 1);
        }
    }
}

/* extension D6fS-a: rectangle r composed but for its held pixels (pdos_compose_hold), which are noted in g_held: row by
 * row, the runs between the held rectangles */
static void compose_a_held(const PresentFrame *core, PresentRect r, const uint8_t *ptab)
{
    int32_t y;
    int i;
    for (i = 0; i < g_nhold; i++) {
        PresentRect h = g_hold[i];
        h.l = h.l > r.l ? h.l : r.l;
        h.t = h.t > r.t ? h.t : r.t;
        h.r = h.r < r.r ? h.r : r.r;
        h.b = h.b < r.b ? h.b : r.b;
        if (h.r > h.l && h.b > h.t) {
            present_rect_union(&g_held, &h);
        }
    }
    for (y = r.t; y < r.b; y++) {
        int32_t x = r.l;
        while (x < r.r) {
            int32_t end = x;
            int32_t next = r.r;
            for (i = 0; i < g_nhold; i++) {
                const PresentRect *h = &g_hold[i];
                if (y >= h->t && y < h->b && h->l <= x && h->r > end) {
                    end = h->r;                 /* x is held: to the end of the held run */
                }
            }
            if (end > x) {
                x = end < r.r ? end : r.r;
                continue;
            }
            for (i = 0; i < g_nhold; i++) {
                const PresentRect *h = &g_hold[i];
                if (y >= h->t && y < h->b && h->l > x && h->l < next) {
                    next = h->l;                /* the free run: up to the nearest held rectangle */
                }
            }
            {
                PresentRect run;
                run.l = x;
                run.t = y;
                run.r = next;
                run.b = y + 1;
                compose_a(core, run, ptab);
            }
            x = next;
        }
    }
}

/* ---- PERF-68 (step 3, begin): refresh_a's parts (the statics' note at g_xl) ---- */
static int64_t rect_area(const PresentRect *r)
{
    return present_rect_empty(r) ? 0 : ((int64_t)r->r - r->l) * ((int64_t)r->b - r->t);
}

static PresentRect rect_cut(PresentRect a, const PresentRect *b)
{
    a.l = a.l > b->l ? a.l : b->l;
    a.t = a.t > b->t ? a.t : b->t;
    a.r = a.r < b->r ? a.r : b->r;
    a.b = a.b < b->b ? a.b : b->b;
    return a;
}

/* a's pixels outside b, as at most four rectangles; their number */
static int rect_minus(PresentRect a, PresentRect b, PresentRect out[4])
{
    PresentRect c;
    int n = 0;
    if (present_rect_empty(&a)) {
        return 0;
    }
    c = rect_cut(b, &a);
    if (c.r <= c.l || c.b <= c.t) {
        out[0] = a;
        return 1;
    }
    if (c.t > a.t) {                            /* above b, a's whole width */
        out[n] = a;
        out[n++].b = c.t;
    }
    if (c.b < a.b) {                            /* below it */
        out[n] = a;
        out[n++].t = c.b;
    }
    if (c.l > a.l) {                            /* beside it, b's rows */
        out[n] = c;
        out[n].l = a.l;
        out[n++].r = c.l;
    }
    if (c.r < a.r) {
        out[n] = c;
        out[n].l = c.r;
        out[n++].r = a.r;
    }
    return n;
}

/* the pixels of r (frame pixels, clipped) that no visible opaque A element covers: r less, for each such element, each
 * of its clip rectangles cut to its area (its area when unclipped), then every A element's exclusions cut to r added
 * back (an excluded pixel shows what is below; a pixel covered more than once is counted out once: never too few).
 * Their number in out, or -1 when more than max */
static int uncovered(PresentRect r, int32_t fw, int32_t fh, PresentRect *out, int max)
{
    PresentRect nx[PDOS_UNC_MAX];
    PresentRect fr = whole(fw, fh);
    int n = 1;
    int i, j, k, m, q;
    if (max > PDOS_UNC_MAX) {
        max = PDOS_UNC_MAX;
    }
    out[0] = r;
    for (i = 0; i < g_nelem && n > 0; i++) {
        const PdosElem *e = &g_elem[i];
        PresentRect a;
        int nc;
        if (e->canvas != PDOS_CV_A || !e->visible || !e->opaque || e->s == NULL) {
            continue;
        }
        a = elem_area(e);
        a = rect_cut(a, &fr);
        if (present_rect_empty(&a)) {
            continue;
        }
        nc = e->nclip <= 0 ? 1 : (e->nclip < PDOS_CLIP_MAX ? e->nclip : PDOS_CLIP_MAX);
        for (j = 0; j < nc && n > 0; j++) {
            PresentRect c = e->nclip <= 0 ? a : rect_cut(e->clip[j], &a);
            if (present_rect_empty(&c)) {
                continue;
            }
            m = 0;
            for (k = 0; k < n; k++) {
                PresentRect part[4];
                int np = rect_minus(out[k], c, part);
                for (q = 0; q < np; q++) {
                    if (m >= max) {
                        return -1;
                    }
                    nx[m++] = part[q];
                }
            }
            memcpy(out, nx, (size_t)m * sizeof nx[0]);
            n = m;
        }
    }
    for (i = 0; i < g_nelem; i++) {
        const PdosElem *e = &g_elem[i];
        int nx_e = e->nexcl < PDOS_EXCL_MAX ? e->nexcl : PDOS_EXCL_MAX;
        if (e->canvas != PDOS_CV_A) {
            continue;
        }
        for (j = 0; j < nx_e; j++) {
            PresentRect c = rect_cut(e->excl[j], &r);
            if (present_rect_empty(&c)) {
                continue;
            }
            if (n >= max) {
                return -1;
            }
            out[n++] = c;
        }
    }
    return n;
}

/* the runs of flagged tiles of g_cyc (tw x th of them) at f x f tiles a cell, as frame rectangles (fw x fh) in out;
 * their number, or -1 when more than max */
static int cyc_runs(int f, int tw, int th, int32_t fw, int32_t fh, PresentRect *out, int max)
{
    int n = 0;
    int cw = (tw + f - 1) / f;
    int ch = (th + f - 1) / f;
    int32_t px = (int32_t)f * PDOS_CYC_T;
    int cy, cx, ty, tx;
    for (cy = 0; cy < ch; cy++) {
        int run = -1;
        for (cx = 0; cx <= cw; cx++) {
            int on = 0;
            for (ty = cy * f; cx < cw && ty < cy * f + f && ty < th && !on; ty++) {
                for (tx = cx * f; tx < cx * f + f && tx < tw && !on; tx++) {
                    on = g_cyc[ty][tx] != 0u;
                }
            }
            if (on && run < 0) {
                run = cx;
            } else if (!on && run >= 0) {
                if (n >= max) {
                    return -1;
                }
                out[n].l = run * px;
                out[n].t = cy * px;
                out[n].r = cx * px < fw ? cx * px : fw;
                out[n].b = (cy + 1) * px < fh ? (cy + 1) * px : fh;
                n++;
                run = -1;
            }
        }
    }
    return n;
}

/* a play palette's change (chg[i]: entry i differs; nchg of them, the first lo, the last hi; ok: the table before
 * is known) to the list: where an A element on the play palette has one of those indices, as runs of 16 x 16 frame
 * pixel tiles (clips, exclusions and the order left aside: more tiles, never fewer); its area whole when it is drawn
 * at another ratio, when too many entries changed or the tiles would be too many */
static void cyc_list(const uint8_t chg[256], int nchg, uint8_t lo, uint8_t hi, int ok, int32_t fw, int32_t fh)
{
    PresentRect fr = whole(fw, fh);
    PresentRect runs[PDOS_CYC_RECTS];
    int tw = (int)((fw + PDOS_CYC_T - 1) / PDOS_CYC_T);
    int th = (int)((fh + PDOS_CYC_T - 1) / PDOS_CYC_T);
    int scan = g_fine && ok && nchg <= PDOS_CYC_CHG_MAX && tw <= PDOS_CYC_TW && th <= PDOS_CYC_TH;
    int any = 0;
    int i, f, n;
    if (scan) {
        for (i = 0; i < th; i++) {
            memset(g_cyc[i], 0, (size_t)tw);
        }
    }
    for (i = 0; i < g_nelem; i++) {
        const PdosElem *e = &g_elem[i];
        PresentRect a;
        int32_t x, y;
        if (e->canvas != PDOS_CV_A || e->rgb8 != NULL || !e->visible || e->s == NULL) {
            continue;                           /* (an element not drawn shows no index) */
        }
        a = rect_cut(elem_area(e), &fr);
        if (present_rect_empty(&a)) {
            continue;
        }
        if (!scan || surf_k(e) != (int32_t)e->k) {
            list_a(a);                          /* (draw_elem's `same` false: a surface pixel is not a frame pixel) */
            continue;
        }
        any = 1;
        for (y = a.t; y < a.b; y++) {
            const uint8_t *src = e->s->px + (size_t)(y - e->y) * (size_t)e->s->stride;   /* (frame x: x - e->x) */
            uint8_t *trow = g_cyc[y / PDOS_CYC_T];
            for (x = a.l; x < a.r;) {
                int32_t tx = x / PDOS_CYC_T;
                int32_t x1 = (tx + 1) * PDOS_CYC_T < a.r ? (tx + 1) * PDOS_CYC_T : a.r;
                if (trow[tx] == 0u && present_bytes_in_range(src + (x - e->x), (size_t)(x1 - x), lo, hi)) {
                    int32_t k;
                    for (k = x - e->x; k < x1 - e->x; k++) {
                        if (chg[src[k]]) {
                            trow[tx] = 1u;
                            break;
                        }
                    }
                }
                x = x1;
            }
        }
    }
    if (!any) {
        return;
    }
    for (f = 1; f <= 8; f *= 2) {
        n = cyc_runs(f, tw, th, fw, fh, runs, PDOS_CYC_RECTS);
        if (n >= 0) {
            for (i = 0; i < n; i++) {
                list_a(runs[i]);
            }
            return;
        }
    }
    for (i = 0; i < g_nelem; i++) {
        const PdosElem *e = &g_elem[i];
        if (e->canvas == PDOS_CV_A && e->rgb8 == NULL && e->visible && e->s != NULL && surf_k(e) == (int32_t)e->k) {
            list_a(rect_cut(elem_area(e), &fr));        /* (too many tiles: the areas scanned whole) */
        }
    }
}

/* rectangle q of the private A composition composed, noted as composed */
static void compose_part(const PresentFrame *core, PresentRect q, const uint8_t *ptab)
{
    compose_a(core, q, ptab);
    g_xcn = present_parts_add(g_xc, g_xcn, PRESENT_PARTS_MAX, &q);
    if (pspeed_check_on) {
        check_composed(PDOS_CV_A, &q, core->w, core->h);        /* PERF-68: the damage check (a test aid) */
    }
}

/* after a composition of r: what the list holds outside r (and inside the frame) is kept for the next one (an
 * element's old area outside the box: composed when a box reaches it, as before) */
static void list_keep_outside(PresentRect r, int32_t fw, int32_t fh)
{
    PresentRect keep[PRESENT_PARTS_MAX];
    PresentRect fr = whole(fw, fh);
    int n = 0;
    int i, q;
    for (i = 0; i < g_xln; i++) {
        PresentRect part[4];
        int np = rect_minus(rect_cut(g_xl[i], &fr), r, part);
        for (q = 0; q < np; q++) {
            n = present_parts_add(keep, n, PRESENT_PARTS_MAX, &part[q]);
        }
    }
    memcpy(g_xl, keep, (size_t)n * sizeof keep[0]);
    g_xln = n;
}
/* ---- PERF-68 (step 3, end) ---- */

/* PARITY-WM: the under pixels over rectangle q (inside the frame): the base and every A element but those left out */
static void compose_under(const PresentFrame *core, PresentRect q, const uint8_t *ptab, const uint8_t *skip)
{
    int32_t y;
    int i;
    for (y = q.t; y < q.b; y++) {
        memcpy(g_au.px + (size_t)y * (size_t)g_au.w + (size_t)q.l, core->px + (size_t)y * (size_t)core->w + (size_t)q.l,
               (size_t)(q.r - q.l) * sizeof(uint32_t));
    }
    for (i = 0; i < g_nelem; i++) {
        if (g_elem[i].canvas == PDOS_CV_A && !skip[i]) {
            draw_elem(&g_elem[i], &g_au, q, ptab, 1);
        }
    }
}

static int rect_same(const PresentRect *a, const PresentRect *b)
{
    return a->l == b->l && a->t == b->t && a->r == b->r && a->b == b->b;
}

/* PARITY-WM: after a composition of the A frame whose damage box is r (clipped; empty: none): the wanted rectangles'
 * matches and their under pixels where r reaches them (whole after a new list, a new frame size or other matches) */
static void under_refresh(const PresentFrame *core, const PresentRect *r, const uint8_t *ptab)
{
    uint8_t skip[PDOS_ELEM_MAX];
    int i;
    int j;
    int all = g_u_all;
    if (g_uwn <= 0) {
        g_u_all = 0;
        return;
    }
    if (!g_au_ready || g_au.w != core->w || g_au.h != core->h) {
        if (g_au_ready) {
            present_frame_free(&g_au);
        }
        present_frame_init(&g_au, core->w, core->h);
        g_au_ready = 1;
        all = 1;
    }
    memset(skip, 0, sizeof skip);
    for (j = 0; j < g_uwn; j++) {
        uint8_t ok = 0u;
        for (i = 0; i < g_nelem; i++) {
            const PdosElem *e = &g_elem[i];
            PresentRect a;
            if (e->canvas != PDOS_CV_A || !e->visible || e->s == NULL) {
                continue;
            }
            a = elem_area(e);
            if (rect_same(&a, &g_uw[j])) {
                skip[i] = 1u;
                ok = 1u;
            }
        }
        g_uok[j] = ok;
    }
    if (memcmp(skip, g_uskip, sizeof skip) != 0) {
        memcpy(g_uskip, skip, sizeof skip);
        all = 1;                                /* other elements left out: every wanted rectangle anew */
    }
    for (j = 0; j < g_uwn; j++) {
        PresentRect q = g_uw[j];
        present_rect_clip(&q, core->w, core->h);
        if (!g_uok[j]) {
            continue;
        }
        if (!all) {
            q = rect_cut(q, r);
        }
        if (!present_rect_empty(&q)) {
            compose_under(core, q, ptab, skip);
        }
    }
    g_u_all = 0;
}

static void refresh_a(const PresentFrame *core)
{
    int i;
    int fresh;
    PresentRect r;
    uint32_t gen;
    const uint8_t *ptab;
    if (pdos_compose_elem_count(PDOS_CV_A) == 0) {
        if (g_a_all) {
            g_core_dmg = whole(core->w, core->h);
            g_a_all = 0;
        }
        return;
    }
    if (!g_af_ready || g_af.w != core->w || g_af.h != core->h) {
        if (g_af_ready) {
            present_frame_free(&g_af);
        }
        present_frame_init(&g_af, core->w, core->h);
        g_af_ready = 1;
        g_a_all = 1;
    }
    ptab = pdos_play_rgb8(&g_play, &g_ma.dac, &gen);
    if (gen != g_arg_gen) {
        /* PERF-68 (step 3): the entries that changed since the composition before (the list: cyc_list) */
        uint8_t chg[256];
        int nchg = 0;
        int ok = g_ptab_ok;
        uint8_t lo = 255u;
        uint8_t hi = 0u;
        for (i = 0; i < 256; i++) {
            chg[i] = (uint8_t)(memcmp(g_ptab_was + 3 * i, ptab + 3 * i, 3u) != 0);
            if (chg[i]) {
                nchg++;
                lo = (uint8_t)(i < lo ? i : lo);
                hi = (uint8_t)i;
            }
        }
        memcpy(g_ptab_was, ptab, sizeof g_ptab_was);
        g_ptab_ok = 1;
        g_arg_gen = gen;
        for (i = 0; i < g_nelem; i++) {
            if (g_elem[i].canvas == PDOS_CV_A && g_elem[i].rgb8 == NULL) {
                r = elem_area(&g_elem[i]);
                present_rect_union(&g_dirty[PDOS_CV_A], &r);    /* (the box as before; the list below) */
            }
        }
        if (nchg > 0) {
            cyc_list(chg, nchg, lo, hi, ok, core->w, core->h);
        }
    }
    for (i = 0; i < g_nelem; i++) {
        PdosElem *e = &g_elem[i];
        PresentRect sd;
        if (e->canvas != PDOS_CV_A || e->s == NULL) {
            continue;
        }
        r = elem_area(e);                       /* PERF-68 (step 3): a surface resized in place since last seen */
        if (memcmp(&r, &g_elem_was[i], sizeof r) != 0) {
            list_a(g_elem_was[i]);
            list_a(r);
            g_elem_was[i] = r;
        }
        sd = pdos_surf_take_damage(e->s);
        if (!present_rect_empty(&sd)) {
            sd = elem_rect(e, sd);
            dirty_a(sd);                        /* PERF-68 (step 3): and the list */
        }
        if (e->rgb8 != NULL && e->rgb_gen != g_elem_gen[i]) {
            g_elem_gen[i] = e->rgb_gen;
            r = elem_area(e);
            dirty_a(r);
        }
    }
    if (pspeed_check_on) {
        check_look(PDOS_CV_A, 1, core->w, core->h);             /* PERF-68: the damage check (a test aid) */
    }
    r = g_dirty[PDOS_CV_A];
    present_rect_union(&r, &g_core_dmg);
    fresh = g_a_all;
    if (g_a_all) {
        r = whole(core->w, core->h);
        g_a_all = 0;
    }
    present_rect_clip(&r, core->w, core->h);
    if (!present_rect_empty(&r)) {
        /* PERF-68 (step 3): the uncovered pixels and the list (the statics' note at g_xl), unless it is the whole
         * box anyway, the composition is made anew, or pixels are held */
        PresentRect u[PDOS_UNC_MAX];
        int nu = g_fine && !fresh && g_nhold == 0 ? uncovered(r, core->w, core->h, u, PDOS_UNC_MAX) : -1;
        if (nu >= 0) {
            int64_t sum = 0;
            for (i = 0; i < nu; i++) {
                sum += rect_area(&u[i]);
            }
            for (i = 0; i < g_xln; i++) {
                PresentRect q = rect_cut(g_xl[i], &r);
                sum += rect_area(&q);
            }
            if (sum >= rect_area(&r)) {
                nu = -1;
            }
        }
        if (nu >= 0) {
            for (i = 0; i < nu; i++) {
                compose_part(core, u[i], ptab);
            }
            for (i = 0; i < g_xln; i++) {
                PresentRect q = rect_cut(g_xl[i], &r);
                if (!present_rect_empty(&q)) {
                    compose_part(core, q, ptab);
                }
            }
        } else {
            if (g_nhold > 0 && !fresh) {
                compose_a_held(core, r, ptab);  /* extension D6fS-a (a composition made anew holds nothing) */
            } else {
                compose_a(core, r, ptab);
            }
            g_xcn = present_parts_add(g_xc, g_xcn, PRESENT_PARTS_MAX, &r);   /* PERF-68 (step 3) */
            if (pspeed_check_on) {
                check_composed(PDOS_CV_A, &r, core->w, core->h);    /* PERF-68: the damage check (a test aid) */
            }
        }
        present_rect_union(&g_pending[PDOS_CV_A], &r);
    }
    under_refresh(core, &r, ptab);              /* PARITY-WM */
    g_dirty[PDOS_CV_A] = empty_rect();
    g_core_dmg = empty_rect();
    if (fresh) {
        g_xln = 0;                              /* PERF-68 (step 3): (everything composed) */
    } else {
        list_keep_outside(r, core->w, core->h);
    }
}

/* ---- PERF-68: the damage check (pspeed.h PSC_DOS_A, PSC_DOS_N; a test aid, off unless the back end opened its
 * file).  The frame as refresh_a or refresh_n left it against the same frame composed whole from the core frame or
 * the shown page and every element as they are now, in a frame of the check's own: a pixel that differs is one whose
 * change no damage held (a surface's, a table's, the core frame's).  The A composition's held rectangles keep older
 * pixels by intent (compose_a_held) and are left out, and so is what a surface resized in place has left (g_vac).  At a
 * frame taken with damage, and twice a second otherwise. */
static PresentFrame g_chk;
static int g_chk_ready;

/* What a surface resized in place has left.  An element names its surface by pointer, and a window's shadow takes
 * its window's new size at once (pdos_shadow.c's resize, pdos_surf_resize: the same surface, black, wholly damaged at
 * its new size), before the element's owner sets it again at the next core present (pmap_dos_present).  From then the
 * composition knows the element's area only at the new size: the surface's damage (refresh_a, refresh_n) and
 * elem_set_at's old area are both taken with it.  So when the surface became smaller, the part of the area composed
 * last that it no longer covers is damaged by neither, and the kept frame shows the older picture there (the DOS map
 * as it was) until the core frame is presented there or the composition is made anew (a new screen size: within
 * a few milliseconds when the window leaves full screen or is made smaller, whose core present brings both).  A whole
 * composition of that moment has the core frame's own pixels there (the Windows map, for the frames between): the
 * kept pixels are the better picture and the picture of every release, so they stay, and the check leaves them out
 * as it does the held rectangles.  g_vac[canvas] holds them, in frame pixels: from the composition that finds a
 * surface of another size than at the one before (check_look: the area composed last, but for the old place at the
 * new size, which is what the two damages cover) until a composition covers them (check_composed).  Nothing else is
 * left out: an element set at another place or removed has to damage its old area, and is compared. */
#define PDOS_VAC_MAX 16
typedef struct CheckElem {
    int used;
    int seen;                           /* at this look */
    uint16_t id;
    const PdosSurf *s;
    int32_t sw, sh;                     /* the surface's size at the last composition */
    int32_t x, y;                       /* the element's place and scale then */
    uint8_t k;
    PresentRect area;                   /* its area then, frame pixels (empty: not visible) */
} CheckElem;
static CheckElem g_cke[3][PDOS_ELEM_MAX];       /* [canvas] */
static PresentRect g_vac[3][PDOS_VAC_MAX];      /* [canvas]: left by a surface, not composed since */
static int g_nvac[3];
static int g_vac_over[3];                       /* more than g_vac holds: no comparison until a whole composition */

/* the element's area in frame pixels (nk of them a canvas unit) */
static PresentRect check_area(const PdosElem *e, int32_t nk)
{
    PresentRect a = elem_area(e);
    a.l *= nk;
    a.t *= nk;
    a.r *= nk;
    a.b *= nk;
    return a;
}

/* a's pixels outside b, as at most four rectangles; their number */
static int check_minus(PresentRect a, PresentRect b, PresentRect out[4])
{
    PresentRect c;
    int n = 0;
    if (present_rect_empty(&a)) {
        return 0;
    }
    c.l = b.l > a.l ? b.l : a.l;
    c.t = b.t > a.t ? b.t : a.t;
    c.r = b.r < a.r ? b.r : a.r;
    c.b = b.b < a.b ? b.b : a.b;
    if (c.r <= c.l || c.b <= c.t) {
        out[0] = a;
        return 1;
    }
    if (c.t > a.t) {                            /* above b, a's whole width */
        out[n] = a;
        out[n++].b = c.t;
    }
    if (c.b < a.b) {                            /* below it */
        out[n] = a;
        out[n++].t = c.b;
    }
    if (c.l > a.l) {                            /* beside it, b's rows */
        out[n] = c;
        out[n].l = a.l;
        out[n++].r = c.l;
    }
    if (c.r < a.r) {
        out[n] = c;
        out[n].l = c.r;
        out[n++].r = a.r;
    }
    return n;
}

static void check_vacate(int canvas, PresentRect r, int32_t fw, int32_t fh)
{
    present_rect_clip(&r, fw, fh);
    if (present_rect_empty(&r)) {
        return;
    }
    if (g_nvac[canvas] >= PDOS_VAC_MAX) {
        g_vac_over[canvas] = 1;
        return;
    }
    g_vac[canvas][g_nvac[canvas]++] = r;
}

/* at a composition of the canvas, before it: each element's area against its area at the one before */
static void check_look(int canvas, int32_t nk, int32_t fw, int32_t fh)
{
    CheckElem *tab = g_cke[canvas];
    int i, j;
    for (j = 0; j < PDOS_ELEM_MAX; j++) {
        tab[j].seen = 0;
    }
    for (i = 0; i < g_nelem; i++) {
        const PdosElem *e = &g_elem[i];
        CheckElem *t = NULL;
        if (e->canvas != canvas || e->s == NULL) {
            continue;
        }
        for (j = 0; j < PDOS_ELEM_MAX && t == NULL; j++) {
            if (tab[j].used && tab[j].id == e->id) {
                t = &tab[j];
            }
        }
        if (t != NULL && t->s == e->s && (t->sw != e->s->w || t->sh != e->s->h)) {
            PdosElem o = *e;                    /* the element as composed last, its surface as it is now */
            PresentRect part[4];
            int n, m;
            o.x = t->x;
            o.y = t->y;
            o.k = t->k;
            n = check_minus(t->area, check_area(&o, nk), part);
            for (m = 0; m < n; m++) {
                check_vacate(canvas, part[m], fw, fh);
            }
        }
        for (j = 0; j < PDOS_ELEM_MAX && t == NULL; j++) {
            if (!tab[j].used) {
                t = &tab[j];                    /* (a canvas has at most PDOS_ELEM_MAX elements: one is free) */
            }
        }
        if (t == NULL) {
            continue;
        }
        t->used = 1;
        t->seen = 1;
        t->id = e->id;
        t->s = e->s;
        t->sw = e->s->w;
        t->sh = e->s->h;
        t->x = e->x;
        t->y = e->y;
        t->k = e->k;
        t->area = e->visible ? check_area(e, nk) : empty_rect();
    }
    for (j = 0; j < PDOS_ELEM_MAX; j++) {
        if (!tab[j].seen) {
            tab[j].used = 0;                    /* removed: its area was damaged, or the comparison says so */
        }
    }
}

/* at a composition of the canvas, after it: rectangle r (frame pixels, clipped) is composed as the check composes it,
 * but for the A composition's held pixels, which are left out while held and composed after */
static void check_composed(int canvas, const PresentRect *r, int32_t fw, int32_t fh)
{
    PresentRect nv[PDOS_VAC_MAX];
    int n = 0;
    int i, m;
    if (r->l <= 0 && r->t <= 0 && r->r >= fw && r->b >= fh) {
        g_nvac[canvas] = 0;                     /* whole (made anew: of another size, too) */
        g_vac_over[canvas] = 0;
        return;
    }
    for (i = 0; i < g_nvac[canvas]; i++) {
        PresentRect part[4];
        int np = check_minus(g_vac[canvas][i], *r, part);
        for (m = 0; m < np; m++) {
            if (n >= PDOS_VAC_MAX) {
                g_vac_over[canvas] = 1;
            } else {
                nv[n++] = part[m];
            }
        }
    }
    memcpy(g_vac[canvas], nv, (size_t)n * sizeof nv[0]);
    g_nvac[canvas] = n;
}

static int check_due(int stage, const PresentRect *taken)
{
    return pspeed_check_on && (!present_rect_empty(taken) || pspeed_check_due(stage, 500000u));
}

/* the check's frame of f's size; 0 without memory */
static int check_frame(const PresentFrame *f)
{
    if (!g_chk_ready || g_chk.w != f->w || g_chk.h != f->h) {
        if (g_chk_ready) {
            present_frame_free(&g_chk);
        }
        present_frame_init(&g_chk, f->w, f->h);
        g_chk_ready = 1;
    }
    return g_chk.px != NULL;
}

/* f against the check's frame, outside the nhold rectangles hold (held, or left by a surface: g_vac) */
static void check_compare(int stage, const PresentFrame *f, const PresentRect *hold, int nhold)
{
    PresentRect box = empty_rect();
    uint64_t nd = 0u;
    uint64_t npx = 0u;
    int32_t x, y;
    int i;
    for (y = 0; y < f->h; y++) {
        const uint32_t *a = f->px + (size_t)y * (size_t)f->w;
        const uint32_t *b = g_chk.px + (size_t)y * (size_t)f->w;
        int held = 0;                           /* a held rectangle has a part of this row */
        for (i = 0; i < nhold; i++) {
            held |= y >= hold[i].t && y < hold[i].b;
        }
        if (!held) {
            npx += (uint64_t)f->w;
            if (memcmp(a, b, (size_t)f->w * sizeof(uint32_t)) == 0) {
                continue;
            }
        }
        for (x = 0; x < f->w; x++) {
            int in = 0;
            for (i = 0; held && i < nhold && !in; i++) {
                in = y >= hold[i].t && y < hold[i].b && x >= hold[i].l && x < hold[i].r;
            }
            if (in) {
                continue;
            }
            npx += held ? 1u : 0u;
            if (a[x] != b[x]) {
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
    pspeed_check(stage, nd, npx, box.l, box.t, box.r, box.b);
}

/* the A composition (refresh_a has just run: nothing is left to compose but the held pixels) */
static void check_a(const PresentFrame *core)
{
    uint32_t gen;
    const uint8_t *ptab = pdos_play_rgb8(&g_play, &g_ma.dac, &gen);
    PresentRect out[PDOS_HOLD_MAX + PDOS_VAC_MAX];      /* left out: held, and left by a surface (g_vac) */
    int nout = 0;
    int32_t y;
    int i;
    if (!g_af_ready || g_af.px == NULL || g_af.w != core->w || g_af.h != core->h || g_vac_over[PDOS_CV_A] ||
        !check_frame(&g_af)) {
        pspeed_check_skip(PSC_DOS_A);
        return;
    }
    for (y = 0; y < core->h; y++) {
        memcpy(g_chk.px + (size_t)y * (size_t)core->w, core->px + (size_t)y * (size_t)core->w,
               (size_t)core->w * sizeof(uint32_t));
    }
    for (i = 0; i < g_nelem; i++) {
        if (g_elem[i].canvas == PDOS_CV_A) {
            draw_elem(&g_elem[i], &g_chk, whole(g_chk.w, g_chk.h), ptab, 1);
        }
    }
    for (i = 0; i < g_nhold; i++) {
        out[nout++] = g_hold[i];
    }
    for (i = 0; i < g_nvac[PDOS_CV_A]; i++) {
        out[nout++] = g_vac[PDOS_CV_A][i];
    }
    check_compare(PSC_DOS_A, &g_af, out, nout);
}

/* the N frame (refresh_n has just run) */
static void check_n(void)
{
    const PdosSurf *p0 = shown_n();
    int32_t x, y;
    int i;
    if (g_nf.px == NULL || g_vac_over[PDOS_CV_N] || !check_frame(&g_nf)) {
        pspeed_check_skip(PSC_DOS_N);
        return;
    }
    for (y = 0; y < g_nf.h; y++) {
        uint32_t *row = g_chk.px + (size_t)y * (size_t)g_nf.w;
        const uint8_t *src = p0->px + (size_t)y * (size_t)p0->stride;
        for (x = 0; x < g_nf.w; x++) {
            row[x] = xrgb_of(g_nrgb, src[x]);
        }
    }
    for (i = 0; i < g_nelem; i++) {
        if (g_elem[i].canvas == PDOS_CV_N) {
            draw_elem(&g_elem[i], &g_chk, whole(g_chk.w, g_chk.h), g_nrgb, g_nk);
        }
    }
    check_compare(PSC_DOS_N, &g_nf, g_vac[PDOS_CV_N], g_nvac[PDOS_CV_N]);
}

/* ---- the frame ------------------------------------------------------------------------------------ */
void pdos_compose_core_present(PresentRect r)
{
    ensure();
    present_rect_union(&g_core_dmg, &r);
    g_started = 1;
}

void pdos_compose_note_n_drawn(void)
{
    ensure();
    g_started = 1;
}

void pdos_compose_set_wover(int n)
{
    ensure();
    if (n > 0 && g_wover == 0 && pdos_scene_wants_n()) {
        pdos_diag_note(PDOS_DIAG_W_OVER_N);                 /* the first case of a run of them */
    }
    g_wover = n > 0 ? n : 0;
}

int pdos_compose_wover(void)
{
    return g_wover;
}

void pdos_compose_set_handoff_n(int on)
{
    ensure();
    if(g_handoff_n!=(on!=0))g_pending[PDOS_CV_N]=whole(g_nf.w,g_nf.h);
    g_handoff_n=on!=0;
}

int pdos_compose_kind(void)
{
    ensure();
    if (!g_started && g_mn.page[0].gen == g_n_gen0) {
        return PDOS_FRAME_N;                                /* 6.3 item 1: nothing drawn yet */
    }
    if ((pdos_scene_wants_n() || g_handoff_n) && g_wover == 0) {
        return PDOS_FRAME_N;                                /* item 2 */
    }
    return PDOS_FRAME_A;                                    /* item 3 */
}

void pdos_compose_set_core(const PresentFrame *core)
{
    g_core_src = core;
}

void pdos_compose_hold(const PresentRect *r, int n)
{
    const PresentFrame *c = g_last_core != NULL ? g_last_core : g_core_src;
    int i;
    ensure();
    if (n < 0 || r == NULL) {
        n = 0;
    }
    if (n > PDOS_HOLD_MAX) {
        n = PDOS_HOLD_MAX;
    }
    if (n == g_nhold && (n == 0 || memcmp(r, g_hold, (size_t)n * sizeof r[0]) == 0)) {
        return;
    }
    /* what changed so far composed first (the held pixels are those of this moment, shown or not), then the old held
       area given back to the composition */
    if (c != NULL && c->px != NULL && c->w >= 1 && c->h >= 1 && pdos_compose_elem_count(PDOS_CV_A) > 0) {
        refresh_a(c);
        g_last_core = c;
    }
    if (!present_rect_empty(&g_held)) {
        dirty_a(g_held);                        /* PERF-68 (step 3): and the list */
        g_held = empty_rect();
    }
    g_nhold = 0;
    for (i = 0; i < n; i++) {
        if (r[i].r > r[i].l && r[i].b > r[i].t) {
            g_hold[g_nhold++] = r[i];
        }
    }
}

static const PresentFrame *frame_of(const PresentFrame *core, PresentRect *damage, int take)
{
    int kind = pdos_compose_kind();
    ensure();
    g_last_core = core;                         /* extension D6fS-a: pdos_compose_hold's */
    if (kind == PDOS_FRAME_N) {
        refresh_n();
        g_nf.damage = g_pending[PDOS_CV_N];
        if (damage != NULL) {
            *damage = g_pending[PDOS_CV_N];
        }
        if (take && check_due(PSC_DOS_N, &g_pending[PDOS_CV_N])) {
            check_n();                          /* PERF-68: the damage check (a test aid) */
        }
        if (take) {
            g_pending[PDOS_CV_N] = empty_rect();
            g_nf.damage = empty_rect();
            g_xtn = -1;                         /* PERF-68 (step 3): (g_xc stays with g_pending[A]) */
        }
        return &g_nf;
    }
    refresh_a(core);
    if (pdos_compose_elem_count(PDOS_CV_A) == 0) {
        PresentRect d = g_core_dmg;
        present_rect_clip(&d, core->w, core->h);
        if (damage != NULL) {
            *damage = d;
        }
        if (take) {
            g_core_dmg = empty_rect();
            g_xtn = -1;                         /* PERF-68 (step 3): (the next A frame is composed anew) */
            g_xcn = 0;
        }
        return core;
    }
    if (damage != NULL) {
        *damage = g_pending[PDOS_CV_A];
    }
    g_af.damage = g_pending[PDOS_CV_A];
    if (take && check_due(PSC_DOS_A, &g_pending[PDOS_CV_A])) {
        check_a(core);                          /* PERF-68: the damage check (a test aid) */
    }
    if (take) {
        g_pending[PDOS_CV_A] = empty_rect();
        g_af.damage = empty_rect();
        memcpy(g_xt, g_xc, (size_t)g_xcn * sizeof g_xc[0]);    /* PERF-68 (step 3): what this frame changed */
        g_xtn = g_xcn;
        g_xcn = 0;
    }
    return &g_af;
}

const PresentFrame *pdos_compose_frame(const PresentFrame *core, PresentRect *damage)
{
    return frame_of(core, damage, 1);
}

const PresentFrame *pdos_compose_peek(const PresentFrame *core)
{
    PresentRect d;
    return frame_of(core, &d, 0);
}

int pdos_compose_indexed(const uint8_t **px, int32_t *w, int32_t *h, uint8_t rgb768[768])
{
    int i, any = 0;
    int32_t nk, nw, nh;
    ensure();
    if (pdos_compose_kind() != PDOS_FRAME_N) {
        return 0;
    }
    for (i = 0; i < g_nelem; i++) {
        any |= g_elem[i].canvas == PDOS_CV_N && g_elem[i].visible;
    }
    nk = n_scale();
    nw = PDOS_N_W * nk;
    nh = PDOS_N_H * nk;
    if (!any) {
        *px = shown_n()->px;                                /* the shown page itself, stride 320 (640: PC-98) */
    } else {
        int32_t x, y;
        memcpy(g_ibuf, shown_n()->px, (size_t)nw * (size_t)nh);
        for (i = 0; i < g_nelem; i++) {
            const PdosElem *e = &g_elem[i];
            int32_t ek;
            if (e->canvas != PDOS_CV_N || !e->visible || e->s == NULL) {
                continue;
            }
            ek = (int32_t)e->k * nk;
            for (y = 0; y < to_units(e, e->s->h, nk, 1); y++) {
                for (x = 0; x < to_units(e, e->s->w, nk, 1); x++) {
                    int32_t cx = e->x * nk + x;
                    int32_t cy = e->y * nk + y;
                    uint8_t idx;
                    if (cx < 0 || cy < 0 || cx >= nw || cy >= nh) {
                        continue;
                    }
                    idx = e->s->px[(size_t)(y * surf_k(e) / ek) * (size_t)e->s->stride +
                                   (size_t)(x * surf_k(e) / ek)];
                    if ((idx != 0u || e->opaque) && in_clip(e, cx / nk, cy / nk)) {
                        g_ibuf[cy * nw + cx] = idx;
                    }
                }
            }
        }
        *px = g_ibuf;
    }
    *w = nw;
    *h = nh;
    pdos_dac_to_rgb8(&g_mn.dac, rgb768);
    return 1;
}

/* ---- PERF-68 (step 3) ---- */
int pdos_compose_frame_parts(PresentRect *out, int max)
{
    if (g_xtn < 0 || g_xtn > max || (g_xtn > 0 && out == NULL)) {
        return -1;
    }
    if (g_xtn > 0) {
        memcpy(out, g_xt, (size_t)g_xtn * sizeof g_xt[0]);
    }
    return g_xtn;
}

void pdos_compose_set_fine(int on)
{
    g_fine = on != 0;
}

void pdos_compose_under_want(const PresentRect *r, int n)
{
    int i;
    if (r == NULL || n < 0) {
        n = 0;
    }
    n = n < PDOS_UNDER_MAX ? n : PDOS_UNDER_MAX;
    if (n != g_uwn || (n > 0 && memcmp(r, g_uw, (size_t)n * sizeof r[0]) != 0)) {
        for (i = 0; i < n; i++) {
            g_uw[i] = r[i];
            g_uok[i] = 0u;                      /* (not composed yet) */
        }
        g_uwn = n;
        g_u_all = 1;
    }
}

const uint32_t *pdos_compose_under(const PresentFrame *a, const PresentRect *box, int32_t *pitch)
{
    int j;
    if (a == NULL || a != &g_af || !g_af_ready || !g_au_ready || g_u_all || box == NULL || g_au.w != g_af.w ||
        g_au.h != g_af.h || box->l < 0 || box->t < 0 || box->r > g_au.w || box->b > g_au.h || box->r <= box->l ||
        box->b <= box->t) {
        return NULL;
    }
    for (j = 0; j < g_uwn; j++) {
        if (g_uok[j] && rect_same(&g_uw[j], box)) {
            if (pitch != NULL) {
                *pitch = g_au.w;
            }
            return g_au.px + (size_t)box->t * (size_t)g_au.w + (size_t)box->l;
        }
    }
    return NULL;
}

uint8_t pdos_compose_input_frame(void)
{
    return pdos_compose_kind() == PDOS_FRAME_N ? 1u : 2u;
}
