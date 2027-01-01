/*
 * pmap_input.c - input over the map layer (pmap.h; extension M, claude/port/docs/verify/ext-d1-draft-D.md
 * 12, Z-3; decision C6).  Portable C (prompt 1).
 *
 * Mapping at arrival (12.1; the arrival stage present/arrive.c asks through pi_set_layer): a host
 * point in the layer's clip shows world pixel (X, Y).  In view with the client pixel visible: the
 * virtual-screen point (cx + X - Xv, cy + Y - Yv), proportional within the square, exact integers.
 * In view but covered (possible at +1 and -1): the nearest point of the client's visible region.
 * Ring (level -1) and beyond the poles: the nearest point of the view, then the nearest visible
 * client point (so the direction cursors behave); a ring square carries its column and row.  The
 * same clamped point is given for every host point, off the layer too, because the parts of a held
 * view press follow it wherever the pointer goes (RV2-3).
 *
 * A press outside the view (12.2, "proven equivalent", C6): the left press on a ring square arrives
 * as frame 4 with the square; at the sync point pmap_filter_ring turns it into the small-map click
 * that recentres the map there (PollMouseClick 1108:0000 -> CenterMapOnSmMapClick 1210:056E:
 * deltaX = ((frame.left + frame.right) / 2 - clickX) / g_smMapScale, signed and truncating, then
 * SetMapViewAndRedraw(human, viewLeft - deltaX, viewTop - deltaY)).  The target view is the one
 * CenterMapViewOn (1110:03AE) gives: left' = col - cols / 2, top' = row - rows / 2; deltaX =
 * viewLeft - left' taken modulo 80 into the representative that puts the click inside the small
 * map's visible client, and clickX = centreX - deltaX * scale, which the core's division maps back
 * exactly (y without the wrap).  Not delivered (press and release consumed) when the small map is
 * hidden (its window, or the data block's visible flag that CenterMapOnSmMapClick tests), iconic or
 * disabled, captured by another window, or the point is covered; a right press on the ring never is.
 * The small map is read through w16q_* inside the filter stage's guard.
 *
 * The wheel (12.3) is the arrival stage's: pmap_hit decides where it zooms.
 */
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "input.h"
#include "pmap_int.h"
#include "present.h"
#include "pamiga_profile.h"
#include "patari.h"
#include "w16_obs.h"
#include "wl.h"                          /* extension WL */

#if CIV_OBSERVER

#define VA_SM_WINDOW_PORT 0x12B0001Cu      /* g_worldMapWindowPort: +0 hwnd */
#define VA_SM_DATA 0x142048FAu             /* g_hWorldMapWindowData: +0x2C visible */
#define VA_SM_FRAME 0x1420B3CCu            /* g_smMapViewFrame (RECT) */
#define VA_SM_SCALE 0x14100000u            /* g_smMapScale */
#define VA_VIEW_TOP 0x1330400Eu            /* g_mapViewTop */
#define VA_VIEW_LEFT 0x13304010u           /* g_mapViewLeft */
#define VA_VIEW_ROWS 0x140800C8u           /* g_mapViewRows */
#define VA_VIEW_COLS 0x140800CAu           /* g_mapViewCols */
#define WS_MINIMIZE_BIT 0x20000000u
#define MK_LBUTTON_BIT 0x0001u
#define MK_RBUTTON_BIT 0x0002u

/* ---- 12.1 --------------------------------------------------------------------------------------- */
static int in_clip(int32_t hx, int32_t hy)
{
    int i;
    for (i = 0; i < pmap_g.nrects; i++) {
        const PresentRect *r = &pmap_g.rects[i];
        if (hx >= r->l && hx < r->r && hy >= r->t && hy < r->b) {
            return 1;
        }
    }
    return 0;
}

int pmap_layer_point(int32_t hx, int32_t hy, PmapPt *out)
{
    const PmapGeo *g = &pmap_g.geo;
    const PmapView *v = &pmap_g.view;
    const PmapMap *m = &pmap_g.map;
    int64_t x;
    int64_t y;
    int32_t sx;
    int32_t sy;
    int inview;
    int vis = 0;
    memset(out, 0, sizeof *out);
    if ((present_profile_visible() == PRESENT_PROFILE_AMIGA && present_input_frame() == PI_FRAME_AMIGA)||
        (present_profile_visible()==PRESENT_PROFILE_ATARI_ST&&present_input_frame()==PI_FRAME_ATARI_ST)) return 0;
    if (!pmap_g.ready || !pmap_g.active || !g->valid) {
        return 0;
    }
    pmap_layer_shown_xy(hx, hy, &x, &y);        /* MODERN-44: the world pixel the picture on the screen shows (F1) */
    inview = pmap_in_view(x, y);
    if (inview) {
        sx = (int32_t)(m->cx + (x - v->xv));    /* proportional within the square (4.2) */
        sy = (int32_t)(m->cy + (y - v->yv));
        vis = pmap_point_visible(sx, sy);
    } else {
        /* the nearest point of the view (5.8) */
        int64_t cx = x < v->xv ? v->xv : (x >= (int64_t)v->xv + v->cw ? (int64_t)v->xv + v->cw - 1 : x);
        int64_t cy = y < v->yv ? v->yv : (y >= (int64_t)v->yv + v->ch ? (int64_t)v->yv + v->ch - 1 : y);
        sx = (int32_t)(m->cx + (cx - v->xv));
        sy = (int32_t)(m->cy + (cy - v->yv));
    }
    if (!vis) {
        (void)pmap_nearest_visible(&sx, &sy);   /* then the nearest visible client point */
    }
    out->sx = sx;
    out->sy = sy;
    if (!in_clip(hx, hy)) {
        out->kind = PMAP_PT_NONE;               /* the base frame shows something else there */
        return 0;
    }
    if (inview) {
        out->kind = vis ? PMAP_PT_VIEW : PMAP_PT_COVERED;
    } else if (y < 0 || y >= PMAP_WORLD_H) {
        out->kind = PMAP_PT_POLE;
    } else {
        int64_t wx = x % PMAP_WORLD_W;
        wx = wx < 0 ? wx + PMAP_WORLD_W : wx;
        out->kind = PMAP_PT_RING;
        out->col = (int16_t)(wx / 32);
        out->row = (int16_t)(y / 32);
    }
    return 1;
}

int pmap_hit(int32_t hx, int32_t hy)
{
    const PmapMap *m = &pmap_g.map;
    const PresentLayout *L;
    int i;
    if(present_profile_visible()==PRESENT_PROFILE_ATARI_ST&&present_input_frame()==PI_FRAME_ATARI_ST)
        return patari_map_hit(hx,hy);
    if (present_profile_visible() == PRESENT_PROFILE_AMIGA && present_input_frame() == PI_FRAME_AMIGA)
        return pamiga_view()==PAMIGA_VIEW_PLAY&&pamiga_play_hit(pamiga_play(),hx,hy);
    if (!pmap_g.ready) {
        return 0;
    }
    if (pmap_g.active) {
        return in_clip(hx, hy);
    }
    L = present_view_layout();
    if (L == NULL || m->hwnd == 0u || !m->shown || m->iconic) {
        return 0;
    }
    for (i = 0; i < m->nvis; i++) {
        PresentRect h;
        PresentRect vw = m->vis[i];
        int32_t dx = 0;
        int32_t dy = 0;
        if (pwl_map_offset(&dx, &dy)) {         /* extension WL: on the windowless canvas */
            vw.l += dx;
            vw.t += dy;
            vw.r += dx;
            vw.b += dy;
        }
        present_host_rect_inner(L, &vw, &h);
        if (hx >= h.l && hx < h.r && hy >= h.t && hy < h.b) {
            return 1;
        }
    }
    return 0;
}

/* the arrival stage's classification (input.h PiLayerFn): PmapPt in PiLayerPt's form */
static void layer_fn(int32_t hx, int32_t hy, PiLayerPt *pt)
{
    PmapPt p;
    (void)pmap_layer_point(hx, hy, &p);
    pt->kind = pmap_active() ? p.kind : PI_LAYER_GONE;   /* PMAP_PT_* has PI_LAYER_*'s values */
    pt->sx = p.sx;
    pt->sy = p.sy;
    pt->col = p.col;
    pt->row = p.row;
}

/* ---- 12.2 --------------------------------------------------------------------------------------- */
enum { RING_NONE = 0, RING_DELIVERED, RING_CONSUMED };
typedef struct RingPress {
    uint8_t state;
    int16_t sx, sy;                             /* the small-map point (virtual screen) */
} RingPress;
static RingPress g_ring[2];                     /* left, right */
static PmapSmMap g_sm;                          /* pmap_test_smmap's */
static int g_sm_test;

void pmap_input_reset(void)
{
    memset(g_ring, 0, sizeof g_ring);
    pi_set_layer(layer_fn);
}

void pmap_test_smmap(const PmapSmMap *s)
{
    g_sm_test = s != NULL;
    if (s != NULL) {
        g_sm = *s;
    }
}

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

/* the small map as CenterMapOnSmMapClick and the window manager would see a click on it now */
static int read_smmap(PmapSmMap *o)
{
    static W16qWnd w;
    static W16qRgn rgn;
    int ok = 1;
    uint16_t h;
    uint16_t hd;
    vptr_t base = 0u;
    uint32_t size = 0u;
    int32_t cx = 0;
    int32_t cy = 0;
    int i;
    if (g_sm_test) {
        *o = g_sm;
        return 1;
    }
    memset(o, 0, sizeof *o);
    h = rd16u(VA_SM_WINDOW_PORT, &ok);
    if (!ok || h == 0u || w16q_wnd(h, &w) != 1) {
        return 0;
    }
    o->usable = (uint8_t)(w.shown && w.enabled && (w.style & WS_MINIMIZE_BIT) == 0u &&
                          (w16q_capture() == 0u || w16q_capture() == h));
    o->hwnd = h;                                /* extension MZW */
    o->drawn = (uint8_t)(w.shown && (w.style & WS_MINIMIZE_BIT) == 0u);
    hd = rd16u(VA_SM_DATA, &ok);
    if (!ok || hd == 0u || !w16q_block(hd, &base, &size) || size <= 0x2Cu ||
        rd8u(base + 0x2Cu, &ok) == 0u) {
        o->usable = 0u;                         /* CenterMapOnSmMapClick ignores a hidden small map */
        o->drawn = 0u;                          /* extension MZW: DrawSmTiles 1210:0A00 draws nothing */
    }
    o->cx = w.cr.l;
    o->cy = w.cr.t;
    o->cw = w.cr.r - w.cr.l;
    o->ch = w.cr.b - w.cr.t;
    if (w16q_wnd_client_vis(h, &cx, &cy, &rgn) == 0) {
        o->nvis = rgn.n > PMAP_VIS_MAX ? PMAP_VIS_MAX : rgn.n;
        for (i = 0; i < o->nvis; i++) {
            o->vis[i].l = rgn.r[i].l;
            o->vis[i].t = rgn.r[i].t;
            o->vis[i].r = rgn.r[i].r;
            o->vis[i].b = rgn.r[i].b;
        }
    }
    o->fl = rd16s(VA_SM_FRAME, &ok);
    o->ft = rd16s(VA_SM_FRAME + 2u, &ok);
    o->fr = rd16s(VA_SM_FRAME + 4u, &ok);
    o->fb = rd16s(VA_SM_FRAME + 6u, &ok);
    o->scale = rd16s(VA_SM_SCALE, &ok);
    o->view_left = rd16s(VA_VIEW_LEFT, &ok);
    o->view_top = rd16s(VA_VIEW_TOP, &ok);
    o->cols = rd16s(VA_VIEW_COLS, &ok);
    o->rows = rd16s(VA_VIEW_ROWS, &ok);
    if (!ok) {
        pmap_g.n_bad_read++;
        return 0;
    }
    return 1;
}

/* ---- extension MZW: the small map for pmap_smrect.c ---- */
int pmap_smmap_read(PmapSmMap *o)
{
    return read_smmap(o);
}

uint16_t pmap_smmap_hwnd(void)
{
    int ok = 1;
    uint16_t h;
    if (g_sm_test) {
        return g_sm.hwnd;
    }
    h = rd16u(VA_SM_WINDOW_PORT, &ok);
    return ok ? h : 0u;
}
/* ---- end of extension MZW ---- */

static int sm_visible(const PmapSmMap *s, int32_t x, int32_t y)
{
    int i;
    for (i = 0; i < s->nvis; i++) {
        if (x >= s->vis[i].l && x < s->vis[i].r && y >= s->vis[i].t && y < s->vis[i].b) {
            return 1;
        }
    }
    return 0;
}

/* the small-map point (virtual screen) whose click recentres the view on square (col, row): 1, or 0
 * when no representative lies in the small map's visible client */
static int sm_point(const PmapSmMap *s, int32_t col, int32_t row, int32_t *sx, int32_t *sy)
{
    static const int32_t reps[5] = {0, -80, 80, -160, 160};
    int32_t centre_x = (s->fl + s->fr) / 2;     /* the core's (signed, truncating) halves */
    int32_t centre_y = (s->ft + s->fb) / 2;
    int32_t dx0 = s->view_left - (col - s->cols / 2);
    int32_t dy = s->view_top - (row - s->rows / 2);
    int32_t cy = centre_y - dy * s->scale;
    int k;
    if (!s->usable || s->scale < 1) {
        return 0;
    }
    dx0 = ((dx0 + 40) % 80 + 80) % 80 - 40;    /* the representative nearest 0, then +-80 */
    for (k = 0; k < 5; k++) {
        int32_t cx = centre_x - (dx0 + reps[k]) * s->scale;
        if (cx >= 0 && cx < s->cw && cy >= 0 && cy < s->ch && sm_visible(s, s->cx + cx, s->cy + cy)) {
            *sx = s->cx + cx;
            *sy = s->cy + cy;
            return 1;
        }
    }
    return 0;
}

int pmap_filter_ring(const HostEvent *ev, HostEvent *out, int max)
{
    int b = (ev->type == HOST_EV_RBUTTONDOWN || ev->type == HOST_EV_RBUTTONUP) ? 1 : 0;
    if (ev->type == HOST_EV_LBUTTONDOWN || ev->type == HOST_EV_RBUTTONDOWN) {
        PmapSmMap s;
        int32_t sx = 0;
        int32_t sy = 0;
        g_ring[b].state = RING_CONSUMED;
        if (b == 1 || max < 2 || !read_smmap(&s) || !sm_point(&s, ev->x, ev->y, &sx, &sy)) {
            pmap_g.n_ring_refused++;
            return 0;                           /* no equivalent click: the press and its release go */
        }
        g_ring[b].state = RING_DELIVERED;
        g_ring[b].sx = (int16_t)sx;
        g_ring[b].sy = (int16_t)sy;
        pmap_g.n_ring_press++;
        out[0] = *ev;
        out[0].type = HOST_EV_MOUSEMOVE;        /* the pointer goes there first */
        out[0].x = g_ring[b].sx;
        out[0].y = g_ring[b].sy;
        out[0].buttons = (uint16_t)(ev->buttons & ~MK_LBUTTON_BIT);   /* only this press's */
        out[0].frame = PI_FRAME_WINDOWS;
        out[1] = *ev;
        out[1].x = g_ring[b].sx;
        out[1].y = g_ring[b].sy;
        out[1].frame = PI_FRAME_WINDOWS;
        return 2;
    }
    if (ev->type == HOST_EV_LBUTTONUP || ev->type == HOST_EV_RBUTTONUP) {
        int was = g_ring[b].state;
        g_ring[b].state = RING_NONE;
        if (was != RING_DELIVERED || max < 1) {
            return 0;                           /* its press was not delivered */
        }
        out[0] = *ev;
        out[0].x = g_ring[b].sx;
        out[0].y = g_ring[b].sy;
        out[0].frame = PI_FRAME_WINDOWS;
        return 1;
    }
    return 0;                                   /* moves while held belong to the press */
}

#endif /* CIV_OBSERVER */
