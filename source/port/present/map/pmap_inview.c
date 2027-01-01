/*
 * pmap_inview.c - the Windows in-view source M, the map window as the layer sees it, the view
 * snapshot and the observer's listener (pmap.h; extension M, claude/port/docs/verify/ext-d1-draft-D.md
 * 6.1, 7.1 (the view part), 8, 11.3).  Portable C (prompt 1).
 *
 * M (6.1) is a client-sized index image of the core's map client, kept at every core present in
 * every profile, whatever the level: client pixels in the changed rectangle that the client's visible
 * region shows are copied from the virtual screen (the core's own pixels, animations included);
 * covered or off-screen ones from the map port's bitmap (g_mapOffscreenPort 12D8:4542, bitmap 12D8:455C,
 * which WdwMapProc's WM_PAINT copies to the client at the same coordinates).  OBS_BITMAP damage on
 * that bitmap waits for the next core present, so M changes only at core presents.  Extension MZS (the
 * user's MZW-8 report of 2026-10-16: a black block in the layer at -1 and +1 under an open menu or dialog with
 * civ64's layout, where the port's bitmap is 454 x 421 and the client 453 x 421): a port bitmap of another size
 * than the client gives the covered pixels it has, the overlap at the same client coordinates (as WM_PAINT's
 * BitBlt copies no source pixel outside the bitmap); a covered pixel the bitmap does not have, or every one
 * without a usable bitmap, keeps M's previous pixel (map_port_size counts those presents); black only where M
 * never had one (M is black when allocated).  The move or size outline's band (an XOR drawn on the screen over
 * the windows, user_syscmd.c outline(), which the visible region does not exclude) is taken as covered: the port's
 * pixels, never the band's, so the layer shows no ghost of the outline.  Recorded: the move
 * and combat frames go from the scratch port to the window, not to the map port, so a unit moving
 * under a dialog is missing from M's covered part.
 *
 * The view snapshot (7.1, 8) is taken at the exits of DrawTilesToPort (1208:1866, the port argument
 * &g_mapOffscreenPort) and RedrawMapRect (1208:1534, the window argument &g_mapWindowPort), not while
 * g_mapWindowLocked (12B0:0000) is set or g_cityScreenMapMode (1330:0000) is not 0.  The state
 * state snapshot of the same triggers and the others of 7.1 is pmap_snap.c's (Mb1).
 *
 * Every read is a w16q_* query inside the observer's guard (the listener, pmap_on_core_present);
 * nothing is written to the emulation.
 *
 * Extension D6d (draft D 6.2, 7.4): at every core present M_dos is taken as well (pmap_dos.c), and at every core
 * present and every tick, whichever profile is visible, the layer's geometry and clip are evaluated
 * (pmap_layer_update), without taking the next show's evaluation request.  M's changes and the core's palette damage
 * the layer only while it shows the Windows profile's sources.
 *
 * Extension DBL (pmap_int.h; docs/ext-DBL-record.md): BlinkActiveUnitUntilInput's entry begins the DOS blink of the
 * unit's square, the map's redraws (DrawTilesToPort's and RedrawMapRect's exits) have its pictures drawn again, and at
 * every core present and every tick the DOS clock's phase is written into Wn_dos (M_dos follows at the tick).
 */
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "dos/pdos_reskin.h"                   /* extension D6fS-a: pdos_reskin_hidden_wnds */
#include "host.h"
#include "observe.h"
#include "pmap_int.h"
#include "pmod.h"                              /* MODERN-03b */
#include "present.h"
#include "prov.h"                              /* MODERN-34: W16_PROV_NONE */
#include "pspeed.h"                            /* MODERN-44: the speed log's F line */
#include "ptrace.h"                            /* MODERN-46: the own region's notes */
#include "w16_obs.h"
#include "wl.h"                                /* MODERN-43: present_core_index_rect */
#include "dosx/pdosx_route.h"            /* MODERN-52: the DOS profile's instances (after the DOS headers) */

#if CIV_OBSERVER

/* the core's globals (claude/src; core/gen/civ_layout.h) */
#define VA_MAP_WINDOW_LOCKED 0x12B00000u   /* g_mapWindowLocked */
#define VA_MAP_WINDOW_PORT 0x12B00004u     /* g_mapWindowPort: +0 hwnd, +0x0A rect (GetClientRect) */
#define VA_MAP_PORT 0x12D84542u            /* g_mapOffscreenPort (GrPort) */
#define VA_MAP_PORT_BITMAP 0x12D8455Cu     /* its graf's hBitmap (GrPort +0x16 +0x04) */
#define VA_HUMAN 0x12D84300u               /* g_humanPlayer */
#define VA_CITY_MAP_MODE 0x13300000u       /* g_cityScreenMapMode */
#define VA_VIEW_TOP 0x1330400Eu            /* g_mapViewTop */
#define VA_VIEW_LEFT 0x13304010u           /* g_mapViewLeft */
#define VA_SCROLL_Y 0x140800C4u            /* g_mapScrollY */
#define VA_SCROLL_X 0x140800C6u            /* g_mapScrollX */
#define VA_VIEW_ROWS 0x140800C8u           /* g_mapViewRows */
#define VA_VIEW_COLS 0x140800CAu           /* g_mapViewCols */
#define VA_VIEWER_MASK 0x140800CCu         /* g_mapViewerCivMask */
#define VA_UNITS 0x142062FCu               /* g_units[8][128], 12-byte records: +1 x, +2 y */
#define VA_DIR_DX 0x12C80000u              /* g_dirDX[] (int) */
#define VA_DIR_DY 0x12D00000u              /* g_dirDY[] (int) */
#define WS_MINIMIZE_BIT 0x20000000u

/* reads that leave *ok 0 once any of them failed (w16q_rd* set it per read) */
static uint8_t rd8u(vptr_t p, int *ok)
{
    int k = 1;
    uint8_t v = w16q_rd8(p, &k);
    *ok = *ok && k;
    return v;
}

static uint16_t rd16u(vptr_t p, int *ok)
{
    int k = 1;
    uint16_t v = w16q_rd16(p, &k);
    *ok = *ok && k;
    return v;
}

static int16_t rd16s(vptr_t p, int *ok)
{
    return (int16_t)rd16u(p, ok);
}

static int class_civ(const char *c)
{
    return (c[0] == 'C' || c[0] == 'c') && (c[1] == 'I' || c[1] == 'i') &&
           (c[2] == 'V' || c[2] == 'v') && c[3] == '\0';
}

/* MODERN-46: rectangles out[0, n) (disjoint) less rectangle v, in place: the new count (they stay disjoint), -1 when
 * more than max (max at most PMAP_OWN_MAX) */
static int rects_less(PresentRect *out, int n, int max, const PresentRect *v)
{
    static PresentRect tmp[PMAP_OWN_MAX];
    int k = 0;
    int j;
    for (j = 0; j < n; j++) {
        const PresentRect *r = &out[j];
        PresentRect c;
        c.l = r->l > v->l ? r->l : v->l;
        c.t = r->t > v->t ? r->t : v->t;
        c.r = r->r < v->r ? r->r : v->r;
        c.b = r->b < v->b ? r->b : v->b;
        if (k + 4 > max) {
            return -1;
        }
        if (c.l >= c.r || c.t >= c.b) {
            tmp[k++] = *r;
            continue;
        }
        if (r->t < c.t) {
            tmp[k].l = r->l, tmp[k].t = r->t, tmp[k].r = r->r, tmp[k].b = c.t, k++;
        }
        if (c.b < r->b) {
            tmp[k].l = r->l, tmp[k].t = c.b, tmp[k].r = r->r, tmp[k].b = r->b, k++;
        }
        if (r->l < c.l) {
            tmp[k].l = r->l, tmp[k].t = c.t, tmp[k].r = c.l, tmp[k].b = c.b, k++;
        }
        if (c.r < r->r) {
            tmp[k].l = c.r, tmp[k].t = c.t, tmp[k].r = r->r, tmp[k].b = c.b, k++;
        }
    }
    memcpy(out, tmp, (size_t)k * sizeof tmp[0]);
    return k;
}

/* MODERN-46: the client's own region (PmapMap.own) of map window h: its visible region less the window rectangle of
 * each shown frameless top-level window above h's top-level window (desktop children from the top, until it); the
 * trace mode notes it when it changes (m46-own: the visible and own counts, the windows cut, the first one's handle;
 * m46-cut: that window's rectangle) */
static void own_region(PmapMap *n, uint16_t h)
{
    static W16qWnd o;
    static int32_t last[8];
    uint16_t d = w16q_desktop();
    uint16_t top = h;
    uint16_t s;
    int32_t v[8] = { 0 };
    int k;
    n->own_set = 1u;
    n->nown = n->nvis;
    if (n->nvis > 0) {
        memcpy(n->own, n->vis, (size_t)n->nvis * sizeof n->vis[0]);
    }
    for (k = 0; k < 64 && w16q_wnd(top, &o) == 1 && o.parent != d && o.parent != 0u; k++) {
        top = o.parent;                         /* the map's top-level window */
    }
    for (s = w16q_wnd_first(d), k = 0; s != 0u && s != top && k < 4096; s = w16q_wnd_next(s), k++) {
        PresentRect cut;
        if (w16q_wnd(s, &o) != 1 || !o.shown || !o.frameless) {
            continue;
        }
        cut.l = o.wr.l;
        cut.t = o.wr.t;
        cut.r = o.wr.r;
        cut.b = o.wr.b;
        if (v[2]++ == 0) {
            v[3] = s;
            v[4] = cut.l, v[5] = cut.t, v[6] = cut.r, v[7] = cut.b;
        }
        if (n->nown > 0) {
            n->nown = rects_less(n->own, n->nown, PMAP_OWN_MAX, &cut);
        }
    }
    v[0] = n->nvis;
    v[1] = n->nown;
    if (ptrace_on && memcmp(v, last, sizeof v) != 0) {
        memcpy(last, v, sizeof v);
        ptrace_note("m46-own", v[0], v[1], v[2], v[3]);
        ptrace_note("m46-cut", v[4], v[5], v[6], v[7]);
    }
}

/* the map window: its client, visible region and the move/size outline (inside the guard) */
static void read_map(void)
{
    static W16qWnd w;
    static W16qRgn rgn;
    PmapMap *n = &pmap_g.map;
    int ok = 1;
    uint16_t h = rd16u(VA_MAP_WINDOW_PORT, &ok);
    memset(n, 0, sizeof *n);
    if (!ok || h == 0u || w16q_wnd(h, &w) != 1 || !class_civ(w.cls)) {
        return;                                 /* no map window (title, setup, before WdwMapOpen) */
    }
    n->hwnd = h;
    n->shown = w.shown;
    n->iconic = (w.style & WS_MINIMIZE_BIT) != 0u;
    n->cx = w.cr.l;
    n->cy = w.cr.t;
    n->cw = w.cr.r - w.cr.l;
    n->ch = w.cr.b - w.cr.t;
    {
        int32_t cx = 0;
        int32_t cy = 0;
        if (w16q_wnd_client_vis(h, &cx, &cy, &rgn) == 0) {
            int i;
            n->nvis = rgn.n > PMAP_VIS_MAX ? -1 : rgn.n;
            for (i = 0; i < rgn.n && i < PMAP_VIS_MAX; i++) {
                n->vis[i].l = rgn.r[i].l;
                n->vis[i].t = rgn.r[i].t;
                n->vis[i].r = rgn.r[i].r;
                n->vis[i].b = rgn.r[i].b;
            }
            own_region(n, h);                   /* MODERN-46 */
        }
    }
    {
        /* extension D6fS-a: the A canvas's region, without the popups and the windows the DOS graphics hide */
        uint16_t skip[PDOS_R_COVERS];
        int nskip = pdos_reskin_hidden_wnds(skip, PDOS_R_COVERS);
        int32_t cx = 0;
        int32_t cy = 0;
        if (w16q_wnd_client_vis_skip(h, skip, nskip, &cx, &cy, &rgn) == 0) {
            int i;
            n->a_set = 1u;
            n->navis = rgn.n > PMAP_VIS_MAX ? -1 : rgn.n;
            for (i = 0; i < rgn.n && i < PMAP_VIS_MAX; i++) {
                n->avis[i].l = rgn.r[i].l;
                n->avis[i].t = rgn.r[i].t;
                n->avis[i].r = rgn.r[i].r;
                n->avis[i].b = rgn.r[i].b;
            }
        }
    }
    {
        W16Rect b;
        int bw = 0;
        if (w16q_sys_track(&b, &bw)) {
            n->band = 1;
            n->band_outer.l = b.l;
            n->band_outer.t = b.t;
            n->band_outer.r = b.r;
            n->band_outer.b = b.b;
            n->band_w = bw;
        }
    }
    pmap_g.port_bmp = rd16u(VA_MAP_PORT_BITMAP, &ok);
}

int pmap_in_view(int64_t x, int64_t y)
{
    const PmapView *v = &pmap_g.view;
    return x >= v->xv && x < (int64_t)v->xv + v->cw && y >= v->yv && y < (int64_t)v->yv + v->ch &&
           pmap_g.m != NULL && v->cw == pmap_g.mw && v->ch == pmap_g.mh;
}

uint8_t pmap_m_px(int64_t x, int64_t y)
{
    return pmap_g.m[(size_t)(y - pmap_g.view.yv) * (size_t)pmap_g.mw + (size_t)(x - pmap_g.view.xv)];
}

uint32_t pmap_m_word(int64_t x, int64_t y, int below)
{
    const uint32_t *p = below ? pmap_g.m_below : pmap_g.m_top;
    return p != NULL ? p[(size_t)(y - pmap_g.view.yv) * (size_t)pmap_g.mw + (size_t)(x - pmap_g.view.xv)]
                     : W16_PROV_NONE;
}

int pmap_point_visible(int32_t sx, int32_t sy)
{
    const PmapMap *m = &pmap_g.map;
    int i;
    for (i = 0; i < m->nvis; i++) {
        if (sx >= m->vis[i].l && sx < m->vis[i].r && sy >= m->vis[i].t && sy < m->vis[i].b) {
            return 1;
        }
    }
    return 0;
}

/* MODERN-46: the own region's rectangles (the visible region's for a test's map); *n -1: more than kept */
static const PresentRect *own_rects(const PmapMap *m, int *n)
{
    if (m->own_set) {
        *n = m->nown;
        return m->own;
    }
    *n = m->nvis;
    return m->vis;
}

int pmap_point_own(int32_t sx, int32_t sy)
{
    int n = 0;
    const PresentRect *v = own_rects(&pmap_g.map, &n);
    int i;
    for (i = 0; i < n; i++) {
        if (sx >= v[i].l && sx < v[i].r && sy >= v[i].t && sy < v[i].b) {
            return 1;
        }
    }
    return 0;
}

int pmap_nearest_visible(int32_t *sx, int32_t *sy)
{
    const PmapMap *m = &pmap_g.map;
    int64_t best = -1;
    int32_t bx = *sx;
    int32_t by = *sy;
    int i;
    for (i = 0; i < m->nvis; i++) {
        const PresentRect *r = &m->vis[i];
        int32_t x = *sx < r->l ? r->l : (*sx >= r->r ? r->r - 1 : *sx);
        int32_t y = *sy < r->t ? r->t : (*sy >= r->b ? r->b - 1 : *sy);
        int64_t d = ((int64_t)x - *sx) * ((int64_t)x - *sx) + ((int64_t)y - *sy) * ((int64_t)y - *sy);
        if (r->r <= r->l || r->b <= r->t) {
            continue;
        }
        if (best < 0 || d < best) {             /* the first rectangle wins a tie */
            best = d;
            bx = x;
            by = y;
        }
    }
    *sx = bx;
    *sy = by;
    return best >= 0;
}

/* ---- M (6.1) ------------------------------------------------------------------------------------ */
/* extension MZS: the screen's columns [l, r) of client row y (inside the screen) into M's row, less the move or size
 * outline's band strips (PmapMap.band, screen coordinates), whose pixels stay the port's */
static void copy_less_band(const PmapMap *m, uint8_t *dst, const uint8_t *src_row, int32_t y, int32_t l, int32_t r)
{
    const PresentRect *o = &m->band_outer;
    int32_t xl[2];
    int32_t xr[2];
    int32_t sy = y + m->cy;
    int n = 0;
    int i;
    if (m->band && m->band_w > 0 && sy >= o->t && sy < o->b) {
        if (sy < o->t + m->band_w || sy >= o->b - m->band_w) {
            xl[0] = o->l - m->cx;               /* the top or bottom strip */
            xr[0] = o->r - m->cx;
            n = 1;
        } else {
            xl[0] = o->l - m->cx;               /* the left and right strips */
            xr[0] = o->l + m->band_w - m->cx;
            xl[1] = o->r - m->band_w - m->cx;
            xr[1] = o->r - m->cx;
            n = 2;
        }
    }
    for (i = 0; i <= n; i++) {
        int32_t a = i == 0 ? l : xr[i - 1];
        int32_t z = i == n ? r : xl[i];
        a = a < l ? l : a;
        z = z > r ? r : z;
        if (a < z) {
            memcpy(dst + a, src_row + (a + m->cx), (size_t)(z - a));
        }
    }
}

/* MODERN-34: n words of a bitmap plane (NULL: none, NONE) into M's plane */
static void copy_words(uint32_t *dst, const uint32_t *src, size_t n)
{
    if (src != NULL) {
        memcpy(dst, src, n * sizeof *dst);
    } else {
        memset(dst, 0, n * sizeof *dst);        /* W16_PROV_NONE */
    }
}

/* MODERN-34: M's words made (want, M allocated) or freed (!want); 1 when they were just made (all NONE: the caller
 * takes the whole client again) */
static int m_words(int want)
{
    PmapState *s = &pmap_g;
    size_t n = (size_t)s->mw * (size_t)s->mh;
    if (want && s->m_top == NULL && s->m != NULL && n > 0u) {
        s->m_top = (uint32_t *)host_alloc(n * sizeof(uint32_t));
        s->m_below = (uint32_t *)host_alloc(n * sizeof(uint32_t));
        if (s->m_top != NULL && s->m_below != NULL) {
            memset(s->m_top, 0, n * sizeof(uint32_t));
            memset(s->m_below, 0, n * sizeof(uint32_t));
            return 1;
        }
        want = 0;                               /* both or neither */
    }
    if (!want && (s->m_top != NULL || s->m_below != NULL)) {
        host_free(s->m_top);
        host_free(s->m_below);
        s->m_top = NULL;
        s->m_below = NULL;
    }
    return 0;
}

/* the client rectangle u (client coordinates, non-empty, inside the client) taken again: the port's
 * bitmap (bits, bw x bh, top-down; NULL: none) where it has the pixel, then the screen where the client is
 * visible (less the outline's band); M keeps the rest (extension MZS).  MODERN-34: beside the bitmap's pixels its
 * words (ptop, pbelow: bw x bh, NULL: none) into M's words when M has them.  MODERN-46: visible means in the own
 * region (PmapMap.own): a frameless window's frame and caption rows keep the bitmap's pixels */
static void fill_m(const PresentRect *u, const uint8_t *screen, int32_t w, int32_t h, const uint8_t *bits,
                   const uint32_t *ptop, const uint32_t *pbelow, int32_t bw, int32_t bh)
{
    PmapState *s = &pmap_g;
    const PmapMap *m = &s->map;
    int nv = 0;
    const PresentRect *v = own_rects(m, &nv);   /* MODERN-46: the screen's pixels in the own region only */
    int32_t y;
    int i;
    if (bits != NULL && bw > 0 && bh > 0) {
        int32_t r = u->r < bw ? u->r : bw;      /* the overlap at the same client coordinates */
        int32_t bt = u->b < bh ? u->b : bh;
        if (bw != m->cw || bh != m->ch) {
            s->n_port_size++;                   /* the rest kept (6.1 "Sizes", extension MZS) */
        }
        for (y = u->t; y < bt && u->l < r; y++) {
            size_t o = (size_t)y * (size_t)s->mw + (size_t)u->l;
            size_t bo = (size_t)y * (size_t)bw + (size_t)u->l;
            memcpy(s->m + o, bits + bo, (size_t)(r - u->l));
            if (s->m_top != NULL) {
                copy_words(s->m_top + o, ptop != NULL ? ptop + bo : NULL, (size_t)(r - u->l));
                copy_words(s->m_below + o, pbelow != NULL ? pbelow + bo : NULL, (size_t)(r - u->l));
            }
        }
    } else {
        s->n_port_size++;                       /* no bitmap: every covered pixel kept */
    }
    for (i = 0; i < nv; i++) {
        /* the own rectangle, in client coordinates, within u and the screen */
        int32_t l = v[i].l - m->cx;
        int32_t t = v[i].t - m->cy;
        int32_t r = v[i].r - m->cx;
        int32_t bt = v[i].b - m->cy;
        l = l < u->l ? u->l : l;
        t = t < u->t ? u->t : t;
        r = r > u->r ? u->r : r;
        bt = bt > u->b ? u->b : bt;
        l = l < -m->cx ? -m->cx : l;
        t = t < -m->cy ? -m->cy : t;
        r = r > w - m->cx ? w - m->cx : r;
        bt = bt > h - m->cy ? h - m->cy : bt;
        for (y = t; y < bt && l < r; y++) {
            copy_less_band(m, s->m + (size_t)y * (size_t)s->mw, screen + (size_t)(y + m->cy) * (size_t)w, y, l, r);
        }
    }
}

/* ---- MODERN-41 (docs/modern-performance.md 20): the part of M a refill changed --------------------------------------
 * A present names a rectangle (a palette step: the whole screen), not what changed in it; the zoom layer took all of
 * it as new world pixels and put its Modern pixels again. M's pixels and words of the refilled rectangle are kept
 * before the refill and compared after it: the layer's damage is the bounding rectangle of what changed. */
static uint8_t *g_snap;                         /* the rectangle's pixels, then its top and below words */
static size_t g_snap_cap;

static int snap_take(const PresentRect *u)
{
    const PmapState *s = &pmap_g;
    size_t uw = (size_t)(u->r - u->l);
    size_t uh = (size_t)(u->b - u->t);
    size_t need = uw * uh * (1u + (s->m_top != NULL ? 2u * sizeof(uint32_t) : 0u));
    uint8_t *p;
    int32_t y;
    if (need > g_snap_cap) {
        host_free(g_snap);
        g_snap = (uint8_t *)host_alloc(need);
        g_snap_cap = g_snap != NULL ? need : 0u;
    }
    if (g_snap == NULL || s->m == NULL) {
        return 0;
    }
    p = g_snap;
    for (y = u->t; y < u->b; y++) {
        size_t o = (size_t)y * (size_t)s->mw + (size_t)u->l;
        memcpy(p, s->m + o, uw);
        p += uw;
        if (s->m_top != NULL) {
            memcpy(p, s->m_top + o, uw * sizeof(uint32_t));
            p += uw * sizeof(uint32_t);
            memcpy(p, s->m_below + o, uw * sizeof(uint32_t));
            p += uw * sizeof(uint32_t);
        }
    }
    return 1;
}

/* ---- MODERN-42 (docs/modern-performance.md 21): the refill's damage anchored in the world, by squares ---------------
 * M's pixel (x, y) is world pixel (g_mox + x, g_moy + y): the view at M's last refill (pmap_m_in and its readers below;
 * the view snapshot of a redraw is taken before its present, so between the two M still shows the old view).  At a
 * refill under a new view the whole client is compared (the snapshot then holds it whole): a pixel whose world pixel
 * M held before is compared with that pixel, any other is changed.  The changes are given to the layer by client
 * tiles of 16 x 16 widened by DMG_PAD world pixels (a pixel's neighbours, an instance's overflow),
 * not as one bounding rectangle: a view move's new strip and a blinking unit elsewhere stay two damages. */
#define DMG_TILE 16
#define DMG_PAD 4
static int32_t g_mox;                           /* M's world origin (valid while g_mo_set) */
static int32_t g_moy;
static int g_mo_set;
static uint8_t *g_dt;                           /* the changed tiles of a diff */
static size_t g_dt_cap;

static void m_origin(int32_t *x, int32_t *y)
{
    *x = g_mo_set ? g_mox : pmap_g.view.xv;
    *y = g_mo_set ? g_moy : pmap_g.view.yv;
}

int pmap_m_in(int64_t x, int64_t y)
{
    int32_t ox;
    int32_t oy;
    m_origin(&ox, &oy);
    return x >= ox && x < (int64_t)ox + pmap_g.mw && y >= oy && y < (int64_t)oy + pmap_g.mh && pmap_g.m != NULL &&
           pmap_g.view.cw == pmap_g.mw && pmap_g.view.ch == pmap_g.mh;
}

uint8_t pmap_m_at(int64_t x, int64_t y)
{
    int32_t ox;
    int32_t oy;
    m_origin(&ox, &oy);
    return pmap_g.m[(size_t)(y - oy) * (size_t)pmap_g.mw + (size_t)(x - ox)];
}

uint32_t pmap_m_word_at(int64_t x, int64_t y, int below)
{
    const uint32_t *p = below ? pmap_g.m_below : pmap_g.m_top;
    int32_t ox;
    int32_t oy;
    m_origin(&ox, &oy);
    return p != NULL ? p[(size_t)(y - oy) * (size_t)pmap_g.mw + (size_t)(x - ox)] : W16_PROV_NONE;
}

void pmap_m_origin(int32_t *x, int32_t *y)
{
    m_origin(x, y);
}

/* ---- MODERN-44 (F1 of the audit docs/modern-performance-audit-20261108.md): M's generation -------------------------
 * The view snapshot is taken at the exit of the redraw that drew a new view (DrawTilesToPort's, RedrawMapRect's), its
 * origin is set before (SetMapViewOrigin), and a present can come between the two: SetMapViewAndRedraw's dissolve
 * draws the new view tile by tile (RedrawMapWindow mode 1), a scroll moves the client before RedrawMapRect draws the
 * strip.  A refill then takes a mix of the old view's and the new view's tiles under the old snapshot's label.  Such a
 * view draw is open while the live view origin (VA_VIEW_LEFT, VA_VIEW_TOP and the scroll, read inside the guard as
 * read_map) is not the snapshot's, outside ProcessCity's temporary view (the window locked or the city map mode:
 * take_view's own exclusion, never a snapshot).  A refill while one is open leaves M incomplete (g_m_ok 0); the next
 * refill with none open completes it (labelled for the snapshot: every pixel the draw changed was taken by one of the
 * refills).  An open state older than M44_OPEN_US is no longer believed (the live origin is then not being drawn, so
 * the screen, and M, are the snapshot's): one F line.  The layer publishes only from a complete generation
 * (pmap_layer.c pmap_src_ready) */
#define M44_OPEN_US 2000000u
static int g_m_ok = 1;                          /* M's last refill was not taken while a view draw was open */
static int g_m_test_open;                       /* tests: a view draw open (pmap_test_m_open) */
static int g_open_on;                           /* open since g_open_t0 (wall clock) */
static int g_open_late;                         /* the F line of this open state given */
static uint64_t g_open_t0;

/* 1 while a view draw is open (inside the guard: reads the core's view origin) */
static int view_open(void)
{
    int ok = 1;
    int32_t xv;
    int32_t yv;
    uint64_t now;
    if (pmap_g.map_test) {
        return g_m_test_open;
    }
    if (pmap_g.view.gen == 0u || rd16u(VA_MAP_WINDOW_LOCKED, &ok) != 0u || rd16u(VA_CITY_MAP_MODE, &ok) != 0u) {
        g_open_on = 0;
        return 0;
    }
    xv = 32 * (int32_t)rd16s(VA_VIEW_LEFT, &ok) + rd16s(VA_SCROLL_X, &ok);
    yv = 32 * (int32_t)rd16s(VA_VIEW_TOP, &ok) + rd16s(VA_SCROLL_Y, &ok);
    if (!ok || (xv == pmap_g.view.xv && yv == pmap_g.view.yv)) {
        g_open_on = 0;
        return 0;
    }
    now = pmap_wall_us();
    if (!g_open_on) {
        g_open_on = 1;
        g_open_late = 0;
        g_open_t0 = now;
    }
    if (now - g_open_t0 >= M44_OPEN_US) {
        if (!g_open_late && pspeed_on) {
            pspeed_forget("zoom layer view draw open 2 s");
        }
        g_open_late = 1;
        return 0;
    }
    return 1;
}

int pmap_m_complete(void)
{
    const PmapState *s = &pmap_g;
    int32_t ox;
    int32_t oy;
    if (s->m == NULL || s->mw != s->view.cw || s->mh != s->view.ch) {
        return 0;
    }
    m_origin(&ox, &oy);
    return g_m_ok && ox == s->view.xv && oy == s->view.yv;
}

void pmap_test_m_open(int open)
{
    g_m_test_open = open != 0;
    g_m_ok = !g_m_test_open;
}

/* ---- pan's follow and centre operations wait for a complete source ----
 * The probe handler's pmap_follow_square and pmap_centre_unit (pmap_zoom.c) compute the layer's new origin from the
 * view snapshot and the layer's geometry; computed while the source is not complete they would move the layer where M
 * is not drawn yet.  Then they are queued (their arguments as at the probe, in order; at most FOPS_MAX, the oldest
 * dropped) and replayed in order after the layer's update that runs once the source is complete (a core present's
 * evaluation, a tick's, or the next such probe before its own operations): the order of MODERN-42 (the layer's view
 * move, then the follow).  They change only the layer's own state (its geometry, pan's statics): the core is only
 * read here, and a click on the layer maps through the picture shown (pmap_layer_shown_xy) */
#define FOPS_MAX 16
enum { FOP_FOLLOW = 1, FOP_CENTRE = 2 };
typedef struct Fop {
    int op;
    int32_t x;
    int32_t y;
} Fop;
static Fop g_fops[FOPS_MAX];
static int g_nfops;
static uint64_t g_fops_dropped;                 /* the operations dropped (a diagnosis) */

static void fop_run(int op, int32_t x, int32_t y)
{
    if (op == FOP_FOLLOW) {
        pmap_follow_square(x, y);
    } else {
        (void)pmap_centre_unit(x, y);
    }
}

/* the queued operations replayed, when the source is complete */
static void fops_replay(void)
{
    Fop q[FOPS_MAX];
    int n = g_nfops;
    int i;
    if (n == 0 || !pmap_src_ready()) {
        return;
    }
    memcpy(q, g_fops, (size_t)n * sizeof q[0]);
    g_nfops = 0;
    for (i = 0; i < n; i++) {
        fop_run(q[i].op, q[i].x, q[i].y);
    }
}

/* an operation run now (the source complete, nothing queued before it) or queued */
static void fop(int op, int32_t x, int32_t y)
{
    if (g_nfops == 0 && pmap_src_ready()) {
        fop_run(op, x, y);
        return;
    }
    if (g_nfops == FOPS_MAX) {
        memmove(g_fops, g_fops + 1, (size_t)(FOPS_MAX - 1) * sizeof g_fops[0]);
        g_nfops--;
        g_fops_dropped++;
    }
    g_fops[g_nfops].op = op;
    g_fops[g_nfops].x = x;
    g_fops[g_nfops].y = y;
    g_nfops++;
}
/* ---- end of MODERN-44 ---- */

/* world rectangle [x0, x1) x [y0, y1) widened by DMG_PAD to the layer */
static void dmg_world(int64_t x0, int64_t y0, int64_t x1, int64_t y1)
{
    /* the squares it touches and their neighbours: a square's instances are found from its claims and its neighbours'
     * (pmod_map_cover: a rectangle and margin beyond the changed pixels), its terrain's blends read the neighbours */
    x0 = 32 * pmap_fdiv(x0 - DMG_PAD, 32) - 32;
    y0 = 32 * pmap_fdiv(y0 - DMG_PAD, 32) - 32;
    x1 = 32 * pmap_cdiv(x1 + DMG_PAD, 32) + 32;
    y1 = 32 * pmap_cdiv(y1 + DMG_PAD, 32) + 32;
    pmap_layer_damage_world(x0, y0, x1, y1);
}

/* 1 when n elements of size es at a and b differ */
static int seg_diff(const uint8_t *a, const uint8_t *b, size_t n, size_t es)
{
    return memcmp(a, b, n * es) != 0;
}

/* after the refill: the snapshot holds R (client coordinates) of M before it; client pixel (x, y) now shows the world
 * pixel M's pixel (x + ddx, y + ddy) showed before; every client pixel of R whose world pixel changed (or was not in
 * the snapshot) given to the layer as damage, by tiles; the world origin now is (nx0, ny0) */
static void snap_damage(const PresentRect *R, int32_t ddx, int32_t ddy, int32_t nx0, int32_t ny0)
{
    const PmapState *s = &pmap_g;
    size_t uw = (size_t)(R->r - R->l);
    int words = s->m_top != NULL;
    size_t rs = uw * (1u + (words ? 2u * sizeof(uint32_t) : 0u));
    int32_t ntx = (s->mw + DMG_TILE - 1) / DMG_TILE;
    int32_t nty = (s->mh + DMG_TILE - 1) / DMG_TILE;
    size_t nt = (size_t)ntx * (size_t)nty;
    int32_t y;
    int32_t ty;
    if (nt > g_dt_cap) {
        host_free(g_dt);
        g_dt = (uint8_t *)host_alloc(nt);
        g_dt_cap = g_dt != NULL ? nt : 0u;
    }
    if (g_dt == NULL) {
        dmg_world((int64_t)nx0 + R->l, (int64_t)ny0 + R->t, (int64_t)nx0 + R->r, (int64_t)ny0 + R->b);
        return;
    }
    memset(g_dt, 0, nt);
    for (y = R->t; y < R->b; y++) {
        int32_t ys = y + ddy;
        uint8_t *trow = g_dt + (size_t)(y / DMG_TILE) * (size_t)ntx;
        const uint8_t *p = ys >= R->t && ys < R->b ? g_snap + (size_t)(ys - R->t) * rs : NULL;
        int32_t a;
        for (a = R->l; a < R->r;) {
            int32_t tx = a / DMG_TILE;
            int32_t b = (tx + 1) * DMG_TILE < R->r ? (tx + 1) * DMG_TILE : R->r;
            if (!trow[tx]) {
                size_t o = (size_t)y * (size_t)s->mw + (size_t)a;
                size_t n = (size_t)(b - a);
                int32_t as = a + ddx;
                if (p == NULL || as < R->l || as + (int32_t)n > R->r) {
                    trow[tx] = 1;
                } else {
                    size_t so = (size_t)(as - R->l);
                    if (seg_diff(p + so, s->m + o, n, 1u) ||
                        (words && (seg_diff(p + uw + so * sizeof(uint32_t), (const uint8_t *)(s->m_top + o), n,
                                            sizeof(uint32_t)) ||
                                   seg_diff(p + uw + uw * sizeof(uint32_t) + so * sizeof(uint32_t),
                                            (const uint8_t *)(s->m_below + o), n, sizeof(uint32_t))))) {
                        trow[tx] = 1;
                    }
                }
            }
            a = b;
        }
    }
    for (ty = 0; ty < nty; ty++) {
        const uint8_t *trow = g_dt + (size_t)ty * (size_t)ntx;
        int32_t tx = 0;
        while (tx < ntx) {
            int32_t e;
            if (!trow[tx]) {
                tx++;
                continue;
            }
            for (e = tx; e < ntx && trow[e]; e++) {
            }
            {
                int32_t l = tx * DMG_TILE;
                int32_t t = ty * DMG_TILE;
                int32_t r = e * DMG_TILE < s->mw ? e * DMG_TILE : s->mw;
                int32_t b = t + DMG_TILE < s->mh ? t + DMG_TILE : s->mh;
                l = l < R->l ? R->l : l;
                t = t < R->t ? R->t : t;
                r = r > R->r ? R->r : r;
                b = b > R->b ? R->b : b;
                if (l < r && t < b) {
                    dmg_world((int64_t)nx0 + l, (int64_t)ny0 + t, (int64_t)nx0 + r, (int64_t)ny0 + b);
                }
            }
            tx = e;
        }
    }
}

/* the world pixels M showed under the old origin (ox, oy) and does not show under the new one: the layer samples them
 * from the world canvas now */
static void left_damage(int32_t ox, int32_t oy, int32_t nx0, int32_t ny0)
{
    const PmapState *s = &pmap_g;
    int64_t ol = ox;
    int64_t ot = oy;
    int64_t orr = (int64_t)ox + s->mw;
    int64_t ob = (int64_t)oy + s->mh;
    int64_t il = nx0 > ol ? nx0 : ol;
    int64_t it = ny0 > ot ? ny0 : ot;
    int64_t ir = (int64_t)nx0 + s->mw < orr ? (int64_t)nx0 + s->mw : orr;
    int64_t ib = (int64_t)ny0 + s->mh < ob ? (int64_t)ny0 + s->mh : ob;
    if (il >= ir || it >= ib) {
        dmg_world(ol, ot, orr, ob);
        return;
    }
    if (ot < it) {
        dmg_world(ol, ot, orr, it);
    }
    if (ib < ob) {
        dmg_world(ol, ib, orr, ob);
    }
    if (ol < il) {
        dmg_world(ol, it, il, ib);
    }
    if (ir < orr) {
        dmg_world(ir, it, orr, ib);
    }
}

/* the client's parts outside its visible region (a window over the map), client coordinates: their count (at most
 * max), -1 when more.  MODERN-46: outside its own region (PmapMap.own), where M has the port bitmap's words */
#define COV_MAX 64
static int covered_parts(PresentRect *out, int max)
{
    const PmapMap *m = &pmap_g.map;
    int nv = 0;
    const PresentRect *vr = own_rects(m, &nv);
    int n = 1;
    int i;
    out[0].l = 0;
    out[0].t = 0;
    out[0].r = pmap_g.mw;
    out[0].b = pmap_g.mh;
    for (i = 0; i < nv && n > 0; i++) {
        PresentRect v;
        v.l = vr[i].l - m->cx;
        v.t = vr[i].t - m->cy;
        v.r = vr[i].r - m->cx;
        v.b = vr[i].b - m->cy;
        n = rects_less(out, n, max, &v);
    }
    return n;
}

/* a new view: the layer's sprite words of a world pixel come from the screen where its client point is visible, from
 * M's (the port bitmap's) words where it is covered, so a world pixel whose point changed between the two may change
 * without M changing: the covered parts' world pixels under the old and the new origin */
static void covered_damage(int32_t ox, int32_t oy, int32_t nx0, int32_t ny0)
{
    PresentRect p[COV_MAX];
    int n = covered_parts(p, COV_MAX);
    int i;
    if (n < 0) {
        p[0].l = 0;
        p[0].t = 0;
        p[0].r = pmap_g.mw;
        p[0].b = pmap_g.mh;
        n = 1;
    }
    for (i = 0; i < n; i++) {
        dmg_world((int64_t)nx0 + p[i].l, (int64_t)ny0 + p[i].t, (int64_t)nx0 + p[i].r, (int64_t)ny0 + p[i].b);
        dmg_world((int64_t)ox + p[i].l, (int64_t)oy + p[i].t, (int64_t)ox + p[i].r, (int64_t)oy + p[i].b);
    }
}
/* ---- end of MODERN-42 ---- */
/* ---- end of MODERN-41 ---- */

static void refill(const PresentRect *u, const uint8_t *screen, int32_t w, int32_t h)
{
    W16qBitmap b;
    if (pmap_g.port_bmp != 0u && w16q_bitmap(pmap_g.port_bmp, &b) == 1 && b.bpp == 8 && b.bits != NULL) {
        const uint32_t *pt = NULL;
        const uint32_t *pb = NULL;
        if (pmap_g.m_top != NULL) {
            (void)w16q_bitmap_prov(pmap_g.port_bmp, &pt, &pb);   /* MODERN-34 */
        }
        fill_m(u, screen, w, h, b.bits, pt, pb, b.w, b.h);
    } else {
        fill_m(u, screen, w, h, NULL, NULL, NULL, 0, 0);
    }
}

/* ---- extension D6d: the layer evaluated at a profile-independent instant (7.4); the show's request (recheck,
 * pmap_pending) is left as it was, so that the shows are those of D6c ---- */
static void evaluate(void)
{
    PmapState *s = &pmap_g;
    int rc = s->recheck;
    if (s->map_test || (s->level == 0 && !s->active)) {
        return;
    }
    s->recheck = 1;
    pmap_layer_update();
    s->recheck = rc;
}

static int win_drawn(void)
{
    return pmap_g.lprof == PRESENT_PROFILE_WINDOWS;
}
/* ---- end of extension D6d ---- */

/* ---- extension WLM (pmap.h): M for the windowless canvas ---- */
#define PMAP_PARTS_MAX 8                        /* MODERN-44: a core present's parts (wl.h: at most 8) */
static PresentRect g_mirror_dmg;                /* screen rectangle of M taken again, not yet given out */

static int g_cm_test;                           /* DISPLAY-69: pmap_test_client_mirror (M given under map_test) */

int pmap_client_mirror(uint16_t hwnd, PmapMirror *out)
{
    const PmapState *s = &pmap_g;
    const PmapMap *m = &s->map;
    if (!s->ready || (s->map_test && !g_cm_test) || hwnd == 0u || m->hwnd != hwnd || s->m == NULL ||
        s->mw != m->cw || s->mh != m->ch || m->cw < 1 || m->ch < 1) {
        return 0;
    }
    out->cx = m->cx;
    out->cy = m->cy;
    out->cw = m->cw;
    out->ch = m->ch;
    out->m = s->m;
    out->pal = s->pal;
    out->top = s->m_top;                        /* DISPLAY-69: both or neither (m_words) */
    out->below = s->m_top != NULL ? s->m_below : NULL;
    return 1;
}

int pmap_client_mirror_damage(PresentRect *screen)
{
    if (present_rect_empty(&g_mirror_dmg)) {
        return 0;
    }
    *screen = g_mirror_dmg;
    memset(&g_mirror_dmg, 0, sizeof g_mirror_dmg);
    return 1;
}

void pmap_mirror_damage_add(const PresentRect *r)   /* FORUM-63 (pmap_names.c) */
{
    present_rect_union(&g_mirror_dmg, r);
}
/* ---- end of extension WLM ---- */

static void core_present(const uint8_t *screen, int32_t w, int32_t h, const uint8_t *rgb768, PresentRect r)
{
    PmapState *s = &pmap_g;
    const PmapMap *m = &s->map;
    PresentRect u;
    PresentRect ur = r;                         /* MODERN-43: the present's index changes */
    PresentRect pp[PMAP_PARTS_MAX + 1];         /* MODERN-44: the present's parts on the client, port_dirty last */
    int np;
    int i;
    int open;                                   /* MODERN-44: a view draw open at this refill */
    if (present_core_index_rect(&ur) == 0) {
        ur = r;
    }
    if (!s->map_test) {
        pmap_world_update();                    /* level -1: the ring follows the snapshot (7.4) */
        read_map();
        pmap_check_present(screen, w, h, &r);   /* extension D6a: the present check (--mirror 2; D 10.1) */
        (void)pmap_dos_blink_apply();           /* extension DBL: the blink's square on the DOS clock's phase */
        pmap_dos_present();                     /* extension D6c: the A canvas's map element (draft B 6.2) */
        pmap_dos_inview_present();              /* extension D6d: M_dos (6.2) */
    }
    if (memcmp(s->rgb, rgb768, sizeof s->rgb) != 0) {
        memcpy(s->rgb, rgb768, sizeof s->rgb);
        for (i = 0; i < 256; i++) {
            s->pal[i] = ((uint32_t)s->rgb[3 * i] << 16) | ((uint32_t)s->rgb[3 * i + 1] << 8) |
                        s->rgb[3 * i + 2];
        }
        if (win_drawn()) {
            pmap_layer_damage_all(1);           /* reconverted, not rendered again (5.3) */
        }
    }
    s->recheck = s->recheck || s->level != 0;
    pmap_smrect_present(r);                     /* extension MZW: g_win converted, the palette taken */
    if (m->hwnd == 0u || m->cw < 1 || m->ch < 1 || s->map_test) {
        return;
    }
    if (s->mw != m->cw || s->mh != m->ch || s->m == NULL) {
        if (s->m != NULL) {
            host_free(s->m);
        }
        (void)m_words(0);                       /* MODERN-34: made again for the new size below */
        s->m = (uint8_t *)host_alloc((size_t)m->cw * (size_t)m->ch);
        s->mw = m->cw;
        s->mh = m->ch;
        g_mo_set = 0;                           /* MODERN-42: the origin taken at the refill below */
        if (s->m != NULL) {
            memset(s->m, (int)PMAP_BLACK, (size_t)m->cw * (size_t)m->ch);   /* extension MZS: never had a pixel */
        }
        s->port_dirty.l = 0;                    /* refilled whole at this present */
        s->port_dirty.t = 0;
        s->port_dirty.r = m->cw;
        s->port_dirty.b = m->ch;
    }
    if (m_words(w16q_prov_on())) {
        s->port_dirty.l = 0;                    /* MODERN-34: new words, the whole client taken again */
        s->port_dirty.t = 0;
        s->port_dirty.r = m->cw;
        s->port_dirty.b = m->ch;
    }
    /* the present's rectangle on the client; MODERN-43 (the windowless agent's palette-step present): a palette
     * animation step's present (present_core_index_rect, wl.h) takes M again only where its indices may have changed
     * (the dirty rectangle, often empty): its other pixels changed colour alone, which M (indices) and the layer's
     * damage do not hold (the colours: rgb768 above, the layer's palette step).  MODERN-44 (the windowless agent's
     * present_core_parts_get): the present's parts (the pixels drawn; their bounding rectangle is the present's, a
     * palette step's index part too), each clipped to the client: a unit's blink is its square and the World Map's dot,
     * the latter off the client, so M is taken again (and the layer damaged, WLM's mirror damage given) at the square
     * alone, not at the bounding rectangle's 1480 x 873 host pixels.  No parts given: the rectangle as before */
    np = present_core_parts_get(pp, PMAP_PARTS_MAX);
    if (np < 0) {
        pp[0] = ur;
        np = 1;
    }
    memset(&u, 0, sizeof u);
    {
        int k = 0;
        for (i = 0; i < np; i++) {
            PresentRect c;
            c.l = pp[i].l - m->cx;
            c.t = pp[i].t - m->cy;
            c.r = pp[i].r - m->cx;
            c.b = pp[i].b - m->cy;
            present_rect_clip(&c, m->cw, m->ch);
            if (!present_rect_empty(&c)) {
                pp[k++] = c;
                present_rect_union(&u, &c);
            }
        }
        if (!present_rect_empty(&s->port_dirty)) {
            PresentRect c = s->port_dirty;
            present_rect_clip(&c, m->cw, m->ch);
            if (!present_rect_empty(&c)) {
                pp[k++] = c;
                present_rect_union(&u, &c);
            }
        }
        np = k;
    }
    memset(&s->port_dirty, 0, sizeof s->port_dirty);
    open = view_open();
    {
        /* MODERN-41: the layer's damage is what the refill changed (taken only while the layer draws from M);
         * MODERN-42: anchored in the world (a new view: the whole client compared), by tiles; MODERN-44: M's
         * generation complete when no view draw is open (view_open); a new view whose present took no pixel (its
         * pixels as the old view's) still takes the label (M is the screen); F8: the world wraps east-west: a view
         * across the date line (the core's origin 79 -> 0) is a move by the nearest copy's distance, not a new
         * client */
        int32_t ox;
        int32_t oy;
        int moved;
        int snapped;
        PresentRect R = u;
        m_origin(&ox, &oy);
        moved = ox != s->view.xv || oy != s->view.yv;
        if (present_rect_empty(&u) && !moved) {
            g_m_ok = !open;                     /* MODERN-44: nothing drawn since: M is the screen */
            return;
        }
        if (moved) {
            R.l = 0;
            R.t = 0;
            R.r = m->cw;
            R.b = m->ch;
        }
        snapped = s->view.gen != 0u && win_drawn() && s->active && s->level != 0 && snap_take(&R);
        for (i = 0; i < np; i++) {
            refill(&pp[i], screen, w, h);       /* MODERN-44: part by part (parts overlap rarely: taken twice) */
        }
        g_mox = s->view.xv;
        g_moy = s->view.yv;
        g_mo_set = 1;
        g_m_ok = !open;                         /* MODERN-44 */
        if (s->view.gen != 0u && win_drawn()) {
            if (snapped) {
                snap_damage(&R, (int32_t)pmap_wrap_d((int64_t)s->view.xv - ox), s->view.yv - oy, s->view.xv,
                            s->view.yv);
            } else if (moved) {
                dmg_world((int64_t)s->view.xv + R.l, (int64_t)s->view.yv + R.t, (int64_t)s->view.xv + R.r,
                          (int64_t)s->view.yv + R.b);
            } else {
                for (i = 0; i < np; i++) {      /* MODERN-44: the parts (the layer's damage is one rectangle) */
                    dmg_world((int64_t)s->view.xv + pp[i].l, (int64_t)s->view.yv + pp[i].t,
                              (int64_t)s->view.xv + pp[i].r, (int64_t)s->view.yv + pp[i].b);
                }
            }
            if (moved) {
                left_damage(s->view.xv + (int32_t)pmap_wrap_d((int64_t)ox - s->view.xv), oy, s->view.xv,
                            s->view.yv);
                covered_damage(ox, oy, s->view.xv, s->view.yv);
            }
        }
    }
    if (present_rect_empty(&u)) {
        return;
    }
    {
        PresentRect su = u;                     /* extension WLM: for the windowless canvas */
        su.l += m->cx;
        su.t += m->cy;
        su.r += m->cx;
        su.b += m->cy;
        present_rect_union(&g_mirror_dmg, &su);
    }
}

void pmap_on_core_present(const uint8_t *screen, int32_t w, int32_t h, const uint8_t *rgb768,
                          PresentRect r)
{
    if (!pmap_g.ready) {
        return;
    }
    if (!pmap_g.map_test && pmap_names_refill()) {
        /* FORUM-63: M holds extra city names of another list (pmap_names.c): the whole client taken again */
        pmap_g.port_dirty.l = 0;
        pmap_g.port_dirty.t = 0;
        pmap_g.port_dirty.r = pmap_g.map.cw > pmap_g.mw ? pmap_g.map.cw : pmap_g.mw;
        pmap_g.port_dirty.b = pmap_g.map.ch > pmap_g.mh ? pmap_g.map.ch : pmap_g.mh;
    }
    core_present(screen, w, h, rgb768, r);
    if (!pmap_g.map_test) {
        pmap_names_present(screen, w, h);       /* FORUM-63: the names the core's 32-label list leaves out */
    }
    pmod_map_update();                          /* MODERN-03b: the same for the Modern layer (pmod.h) */
    evaluate();                                 /* extension D6d (7.4) */
    fops_replay();                              /* MODERN-44: pan's operations that waited for the source */
}

/* ---- the view snapshot (7.1, 8) ---------------------------------------------------------------- */
static void take_view(void)
{
    PmapView v;
    int ok = 1;
    int16_t rl;
    int16_t rt;
    if (rd16u(VA_MAP_WINDOW_LOCKED, &ok) != 0u || rd16u(VA_CITY_MAP_MODE, &ok) != 0u) {
        pmap_g.creq = pmap_g.creq == 1 ? 0 : pmap_g.creq;   /* extension MZI: not a request for this view */
        return;                                 /* ProcessCity's temporary view (7.1) */
    }
    memset(&v, 0, sizeof v);
    v.xv = 32 * (int32_t)rd16s(VA_VIEW_LEFT, &ok) + rd16s(VA_SCROLL_X, &ok);
    v.yv = 32 * (int32_t)rd16s(VA_VIEW_TOP, &ok) + rd16s(VA_SCROLL_Y, &ok);
    v.cols = rd16s(VA_VIEW_COLS, &ok);
    v.rows = rd16s(VA_VIEW_ROWS, &ok);
    v.hwnd = rd16u(VA_MAP_WINDOW_PORT, &ok);
    rl = rd16s(VA_MAP_WINDOW_PORT + 0x0Au, &ok);
    rt = rd16s(VA_MAP_WINDOW_PORT + 0x0Cu, &ok);
    v.cw = rd16s(VA_MAP_WINDOW_PORT + 0x0Eu, &ok) - rl;
    v.ch = rd16s(VA_MAP_WINDOW_PORT + 0x10u, &ok) - rt;
    /* A resize or paint can redraw before SetMapViewAndRedraw initializes
     * the viewer.  Preserve only the same constructor-admitted map's origin
     * until an actual nonzero mask is observed; never infer it for other views. */
    if (pmap_g.view.constructor_initial && pmap_g.view.hwnd == v.hwnd) {
        v.constructor_initial = rd16u(VA_VIEWER_MASK, &ok) == 0u;
    }
    if (!ok) {
        pmap_g.n_bad_read++;
        return;
    }
    v.gen = pmap_g.view.gen + 1u;
    v.req = pmap_g.view.req;                    /* MODERN-49: the last request, kept */
    v.req_col = pmap_g.view.req_col;
    v.req_row = pmap_g.view.req_row;
    if (pmap_g.creq == 1) {
        v.req++;                                /* MODERN-49: this view is a request's (the native pages centre) */
        v.req_col = pmap_g.ccol;
        v.req_row = pmap_g.crow;
    }
    pmap_g.view = v;
    if (pmap_g.creq == 1) {
        pmap_g.creq = 2;                        /* extension MZI: the request's view: centre at the next update */
    }
    pmap_g.recheck = pmap_g.recheck || pmap_g.level != 0;
}

const PmapView *pmap_view_current(void)
{
    return &pmap_g.view;
}

const PmapMap *pmap_map_current(void)
{
    return &pmap_g.map;
}

int pmap_map_exclusions(PresentRect *excl, int max)
{
    return pmap_screen_exclusions(&pmap_g.map, excl, max);
}

/* WinMain's first ProcessGameTurn follows all three game-window constructors.
 * WdwMapOpen has already published the map port, client rect, view metrics and
 * SetMapViewOrigin(0,0).  An expanded viewport can contain the initial settler,
 * so MoveCivUnits skips CenterMapViewOn and reaches first-turn advice without
 * either redraw trigger above.  Publish that completed initial geometry with
 * the existing turn-state snapshot, never from an arbitrary poll or dialog.
 * This does not synthesize a core redraw or replace a view already observed. */
static void take_initial_view(void)
{
    W16qWnd w;
    int ok = 1;
    uint16_t h;
    uint16_t viewer;
    int32_t cw, ch;
    if (pmap_g.view.gen != 0u) return;
    h = rd16u(VA_MAP_WINDOW_PORT, &ok);
    cw = (int32_t)rd16s(VA_MAP_WINDOW_PORT + 0x0Eu, &ok) - rd16s(VA_MAP_WINDOW_PORT + 0x0Au, &ok);
    ch = (int32_t)rd16s(VA_MAP_WINDOW_PORT + 0x10u, &ok) - rd16s(VA_MAP_WINDOW_PORT + 0x0Cu, &ok);
    if (!ok || !h || cw <= 0 || ch <= 0 || !w16q_wnd(h, &w) || !class_civ(w.cls) ||
        !w.shown || !w.enabled || (w.style & WS_MINIMIZE_BIT) ||
        cw != w.cr.r - w.cr.l || ch != w.cr.b - w.cr.t ||
        rd16s(VA_VIEW_COLS, &ok) <= 0 || rd16s(VA_VIEW_ROWS, &ok) <= 0 || !ok) return;
    viewer = rd16u(VA_VIEWER_MASK, &ok);
    if (!ok) return;
    take_view();
    /* SetMapViewAndRedraw normally initializes g_mapViewerCivMask; the
     * constructor-only path has not called it yet.  Keep that distinction
     * separate from the untouched core-state snapshot for native renderers. */
    if (pmap_g.view.gen != 0u) pmap_g.view.constructor_initial = viewer == 0u;
}

void pmap_tick(void)
{
    if (pmap_g.ready && !pmap_g.map_test) {
        if (pmap_dos_blink_apply()) {
            pmap_dos_inview_present();          /* extension DBL: the DOS clock's phase between core presents */
        }
        pmap_world_update();
        pmod_map_update();                      /* MODERN-03b */
        evaluate();                             /* extension D6d (7.4) */
        fops_replay();                          /* MODERN-44 */
    }
}

void pmap_on_probe(const ObsProbe *p)
{
    int ok = 1;
    if (!pmap_g.ready) {
        return;
    }
    pmap_check_probe(p);                        /* the mirror checks (--mirror 1; D 10) */
    pmap_model_probe(p);                        /* extension D6a: the map display model's DrawTile (D 9.3) */
    if (p->id == OBS_P_BlinkActiveUnitUntilInput) {
        /* MODERN-18 (D4): the human's active unit while the core waits for its orders (the Modern ring, pmod_comp.c);
         * its square read only */
        if (p->phase == OBS_ENTER) {
            int civ = w16q_arg16(p, 0);
            int unit = w16q_arg16(p, 1);
            int ok2 = 1;
            pmap_g.ublink = 0;
            if (civ >= 0 && civ <= 7 && unit >= 0 && unit < 128 && civ == rd16s(VA_HUMAN, &ok2) && ok2) {
                vptr_t rec = VA_UNITS + (vptr_t)(12 * (128 * civ + unit));
                int32_t x = rd8u(rec + 1u, &ok2);
                int32_t y = rd8u(rec + 2u, &ok2);
                if (ok2 && x < 80 && y < 50) {
                    pmap_g.ublink = 1;
                    pmap_g.ubx = x;
                    pmap_g.uby = y;
                }
            }
        } else {
            OBS_AT_EXIT(OBS_P_BlinkActiveUnitUntilInput);
            pmap_g.ublink = 0;
        }
    }
    if (p->id == OBS_P_DrawTilesToPort && p->phase == OBS_EXIT) {
        OBS_AT_EXIT(OBS_P_DrawTilesToPort);
        pmap_dos_blink_stale();                 /* extension DBL: the map drawn again */
        if (w16q_argptr(p, 3) == VA_MAP_PORT && rd16u(VA_CITY_MAP_MODE, &ok) == 0u && ok) {
            pmap_snap_take(PMAP_TRIG_VIEW);     /* the state snapshot (7.1, Mb1) */
            take_view();
            pmap_names_commit();                /* FORUM-63: the extra city names of this view */
        }
    } else if (p->id == OBS_P_DrawTilesToPort && p->phase == OBS_ENTER) {
        /* FORUM-63: the dissolve (mode 1) shows its squares one by one: the old view's extra names go first */
        if (w16q_arg16(p, 2) == 1 && w16q_argptr(p, 3) == VA_MAP_PORT && rd16u(VA_CITY_MAP_MODE, &ok) == 0u && ok) {
            pmap_names_hide();
        }
    } else if (p->id == OBS_P_RedrawMapRect && p->phase == OBS_EXIT) {
        OBS_AT_EXIT(OBS_P_RedrawMapRect);
        pmap_dos_blink_stale();                 /* extension DBL */
        if (w16q_argptr(p, 0) == VA_MAP_WINDOW_PORT) {
            pmap_snap_take(PMAP_TRIG_VIEW);
            take_view();
            pmap_names_commit();                /* FORUM-63 */
        }
    } else if (p->id == OBS_P_SetMapViewAndRedraw && p->phase == OBS_ENTER) {
        /* extension MZI: the game sets its view (civ, left, top): CenterMapViewOn's request is left = x - cols / 2,
         * top = y - rows / 2 (1110:03AE, before SetMapViewOrigin's limits), so (left + cols / 2, top + rows / 2) is
         * the square it centres; at +1 the layer centres on it with the view snapshot of this redraw (take_view; not
         * ProcessCity's temporary view, 7.1) */
        pmap_g.creq = 0;
        if (pmap_g.level > 0) {
            int32_t left = w16q_arg16(p, 1);
            int32_t top = w16q_arg16(p, 2);
            int32_t cols = rd16s(VA_VIEW_COLS, &ok);
            int32_t rows = rd16s(VA_VIEW_ROWS, &ok);
            uint16_t held = (uint16_t)(rd16u(VA_MAP_WINDOW_LOCKED, &ok) | rd16u(VA_CITY_MAP_MODE, &ok));
            if (!ok) {
                pmap_g.n_bad_read++;
                return;
            }
            if (held != 0u) {
                return;
            }
            pmap_g.ccol = left + (int32_t)pmap_fdiv(cols, 2);   /* sar 1 */
            pmap_g.crow = top + (int32_t)pmap_fdiv(rows, 2);
            pmap_g.creq = 1;
        }
    } else if (p->id == OBS_P_UpdateUnitSightAndContacts && p->phase == OBS_EXIT) {
        OBS_AT_EXIT(OBS_P_UpdateUnitSightAndContacts);
        pmap_snap_take(PMAP_TRIG_SIGHT);        /* a unit has its new square and its sight */
    } else if (p->id == OBS_P_DeleteUnit && p->phase == OBS_EXIT) {
        OBS_AT_EXIT(OBS_P_DeleteUnit);
        pmap_snap_take(PMAP_TRIG_DELETE);
    } else if (p->id == OBS_P_ProcessGameTurn && p->phase == OBS_ENTER) {
        pmap_snap_take(PMAP_TRIG_TURN);         /* each turn */
        if (p->ra == 0x10080309u) take_initial_view(); /* completed WinMain game-window setup */
    } else if ((p->id == OBS_P_BlinkActiveUnitUntilInput || p->id == OBS_P_AnimateUnitMove) &&
               p->phase == OBS_ENTER) {
        /* 11.3: the human's active unit, and both squares of its animated move */
        int civ = w16q_arg16(p, 0);
        int unit = w16q_arg16(p, 1);
        vptr_t rec;
        int32_t x;
        int32_t y;
        int prev = pmap_g.ucur;
        if (p->id == OBS_P_BlinkActiveUnitUntilInput) {
            take_initial_view();                /* none yet: the settled input wait's geometry (gen 0 only) */
            pmap_dos_blink_begin(civ, unit);    /* extension DBL: the DOS clock's blink of this square (pmap_int.h) */
            pmap_snap_take(PMAP_TRIG_BLINK);    /* the human's settled input wait (7.1) */
            /* extension MZI: the blinking unit at every level (a zoom keeps its anchor for the same unit); a request
             * whose view snapshot never came does not outlive the input wait */
            pmap_g.ucur = civ >= 0 && civ <= 7 && unit >= 0 && unit < 128 ? 128 * civ + unit : -1;
            pmap_g.creq = pmap_g.creq == 1 ? 0 : pmap_g.creq;
        }
        if (pmap_g.level <= 0) {
            return;
        }
        if (civ < 0 || civ > 7 || unit < 0 || unit >= 128 || civ != rd16s(VA_HUMAN, &ok) || !ok) {
            return;                             /* unit 128 is "End of Turn" */
        }
        rec = VA_UNITS + (vptr_t)(12 * (128 * civ + unit));
        x = rd8u(rec + 1u, &ok);
        y = rd8u(rec + 2u, &ok);
        if (!ok) {
            pmap_g.n_bad_read++;
            return;
        }
        pmap_layer_update();
        fops_replay();                          /* MODERN-44: the operations that waited, first */
        if (p->id == OBS_P_AnimateUnitMove) {
            int dir = w16q_arg16(p, 2);
            if (dir >= 0 && dir <= 8) {
                int32_t dx = rd16s(VA_DIR_DX + 2u * (vptr_t)dir, &ok);
                int32_t dy = rd16s(VA_DIR_DY + 2u * (vptr_t)dir, &ok);
                if (ok) {
                    fop(FOP_FOLLOW, x + dx, y + dy);    /* MODERN-44: pmap_follow_square, now or queued */
                }
            }
        }
        if (p->id == OBS_P_BlinkActiveUnitUntilInput && pmap_g.ucur != prev) {
            /* extension MZI: a different unit became active: centred when the layer would have to pan to show it
             * (the game's own rule for its view, EnsureSquareInMapView 11C0:231D, at the layer's size) */
            fop(FOP_CENTRE, x, y);              /* MODERN-44: pmap_centre_unit, now or queued */
        }
        fop(FOP_FOLLOW, x, y);
    }
}

void pmap_on_event(const ObsEvent *e)
{
    int ok = 1;
    uint16_t bmp;
    if (pmap_g.ready) {
        pmap_model_event(e);                    /* extension D6a: the map display model (D 9.4) */
        pmap_smrect_event(e);                   /* extension MZW: the World Map's draws */
    }
    if (!pmap_g.ready || e->type != OBS_BITMAP || pmap_g.map_test) {
        return;
    }
    bmp = rd16u(VA_MAP_PORT_BITMAP, &ok);
    if (!ok || bmp == 0u || e->u.bmp.hbmp != bmp) {
        return;
    }
    if (e->u.bmp.op == OBS_BMP_DAMAGE || e->u.bmp.op == OBS_BMP_BITS) {
        PresentRect r;
        r.l = e->u.bmp.r.l;
        r.t = e->u.bmp.r.t;
        r.r = e->u.bmp.r.r;
        r.b = e->u.bmp.r.b;
        if (e->u.bmp.op == OBS_BMP_BITS || present_rect_empty(&r)) {
            r.l = 0;                            /* SetBitmapBits: the whole bitmap */
            r.t = 0;
            r.r = 32767;
            r.b = 32767;
        }
        present_rect_union(&pmap_g.port_dirty, &r);
    } else {
        pmap_g.port_dirty.l = 0;                /* created or deleted: refilled whole */
        pmap_g.port_dirty.t = 0;
        pmap_g.port_dirty.r = 32767;
        pmap_g.port_dirty.b = 32767;
    }
}

/* ---- test seams ------------------------------------------------------------------------------- */
void pmap_test_map(const PmapMap *m, const PmapView *v, int fill)
{
    PmapState *s = &pmap_g;
    int32_t x;
    int32_t y;
    s->ready = 1;
    s->map_test = 1;
    s->map = *m;
    if (v != NULL) {
        s->view = *v;
        if (s->view.gen == 0u) {
            s->view.gen = 1u;
        }
    } else {
        memset(&s->view, 0, sizeof s->view);
    }
    if (s->m != NULL) {
        host_free(s->m);
        s->m = NULL;
    }
    (void)m_words(0);                           /* MODERN-34 */
    s->mw = m->cw;
    s->mh = m->ch;
    g_mo_set = 0;                               /* MODERN-42: M's origin is the view's */
    g_m_ok = 1;                                 /* MODERN-44: a complete generation, no operation waiting */
    g_m_test_open = 0;
    g_open_on = 0;
    g_nfops = 0;
    if (m->cw > 0 && m->ch > 0) {
        s->m = (uint8_t *)host_alloc((size_t)m->cw * (size_t)m->ch);
        for (y = 0; y < m->ch; y++) {
            for (x = 0; x < m->cw; x++) {
                s->m[(size_t)y * (size_t)m->cw + (size_t)x] = (uint8_t)(fill < 0 ? x : fill);
            }
        }
    }
    s->recheck = 1;
}

/* MODERN-43 (pmap.h) */
void pmap_test_m_origin(int32_t x, int32_t y)
{
    g_mox = x;
    g_moy = y;
    g_mo_set = 1;
    g_m_ok = !g_m_test_open;                    /* MODERN-44: a refill, complete unless a view draw is open */
}

/* extension MZS: M's rectangle u taken again from the given screen and port bitmap (pmap_int.h) */
void pmap_test_refill(const PresentRect *u, const uint8_t *screen, int32_t w, int32_t h, const uint8_t *bits,
                      int32_t bw, int32_t bh)
{
    const PmapState *s = &pmap_g;
    if (s->m != NULL && u->l >= 0 && u->t >= 0 && u->l < u->r && u->t < u->b && u->r <= s->mw && u->b <= s->mh) {
        fill_m(u, screen, w, h, bits, NULL, NULL, bw, bh);
    }
}

/* MODERN-34 (pmap_int.h) */
void pmap_test_refill_prov(const PresentRect *u, const uint8_t *screen, int32_t w, int32_t h, const uint8_t *bits,
                           const uint32_t *top, const uint32_t *below, int32_t bw, int32_t bh)
{
    const PmapState *s = &pmap_g;
    (void)m_words(1);
    if (s->m != NULL && u->l >= 0 && u->t >= 0 && u->l < u->r && u->t < u->b && u->r <= s->mw && u->b <= s->mh) {
        fill_m(u, screen, w, h, bits, top, below, bw, bh);
    }
}

/* DISPLAY-69 (pmap_int.h) */
void pmap_test_client_mirror(int on, const uint8_t *rgb768)
{
    PmapState *s = &pmap_g;
    int i;
    g_cm_test = on != 0;
    if (rgb768 != NULL) {
        memcpy(s->rgb, rgb768, sizeof s->rgb);
        for (i = 0; i < 256; i++) {
            s->pal[i] = ((uint32_t)s->rgb[3 * i] << 16) | ((uint32_t)s->rgb[3 * i + 1] << 8) | s->rgb[3 * i + 2];
        }
    }
}

#endif /* CIV_OBSERVER */
