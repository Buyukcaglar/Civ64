/*
 * pmap_zoom.c - the zoom state, its levels and geometry, the anchors, clamps and the active-unit
 * rule, requests and refusals (pmap.h; extension M, claude/port/docs/verify/ext-d1-draft-D.md 4, 11,
 * 13; decision C1).  Portable C (prompt 1).
 *
 * Levels (4.1, C1; unit ZF, the user's request of 2026-12-22, docs/ext-ZF-record.md): level l shows s_l = (SW / W) * z_l
 * host pixels per map pixel horizontally and t_l = (SH / H) * z_l vertically, z_l = p_l / q_l the table g_z's exact
 * rationals (1/2 at -7, 3/4 at -3, 1, 3/2 at +4, 2 at +7): under integer k * z_l, under fit the frame's own factor
 * times z_l.  The texts below that say +1 or -1 hold for every level in or out.  Host
 * column hx of the client's inner host rectangle Rc shows world column Xo + floor((hx - Rc.l) * nx / dx) with
 * nx / dx = q_l W / (p_l SW) (4.2; W / (2 SW) at +7, 2 W / SW at -7), in 64-bit integers.  The layer's extent is Wl = ceil((Rc.r - Rc.l) * nx / dx) by Hl.
 *
 * Anchors (11.1): a new level keeps the client's centre at the layer's centre, the wheel the world
 * pixel under the mouse; a resize or layout change keeps the world pixel at the layer's host centre;
 * a new view keeps the layer's place on the client in (pmap_layer.c) and, extension MZ, centres the
 * layer on the view out (pmap_geo_centre: the game's centring and scrolling put the view's centre at
 * the client's centre; a wheel's or a menu zoom's anchor holds until the next view).  Extension MZI: at +1
 * the game's setting of its view (SetMapViewAndRedraw: its centring on a unit, C, a World Map click, the
 * scroll keys) centres the layer on the middle square of the request (pmap_centre_square), even when the
 * view does not move; a wheel's or a menu zoom's anchor holds until then.  Clamps (11.2): at
 * +1 the layer lies inside the view (no ring); at -1 the whole view stays visible, vertically with the fewest
 * rows beyond the poles (the world centred when Hl > 1600), the origin even.  The active unit (11.3):
 * at +1 the layer pans the least that shows the human's unit with a one-square margin; extension MZI: when a
 * different unit becomes active and the layer would have to pan, it is centred on it (pmap_centre_unit).
 * Requests (4.3, 13): +1 needs 3 x 3 squares in the layer ("map window too small"); without a map
 * window the level is kept until one exists.  Nothing here reads the emulation.
 *
 * Extension D6d: the same levels, anchors, clamps and follow rule for the DOS profile's layer (4.1, 4.2: m = 2 s_l
 * host pixels per DOS art pixel, at -1 the even origin makes every DOS pixel k x k host pixels under integer k); the
 * active-unit rule and the wheel's anchor use the live geometry, drawn or not, so the layer evolves alike whichever
 * profile is visible (7.4).
 */
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "host.h"
#include "input.h"
#include "pmap_int.h"
#include "present.h"
#include "pamiga_profile.h"
#include "patari.h"
#include "w16_obs.h"

/* unit ZF: z_l = p_l / q_l for l = -7..+7, seven steps of 8 to 12 per cent each way.  In thirty-seconds: 16 18 20 22 24
 * 26 29 | 32 | 35 39 43 48 53 58 64, a map square's host pixels at a frame scale of 1.  So every square is drawn at the
 * same phase, and a scroll by whole squares moves the picture by whole host pixels (pmap_layer.c layer_shift) */
static const int8_t g_z[PMAP_ZOOM_IN - PMAP_ZOOM_OUT + 1][2] = {
    {1, 2},   {9, 16},  {5, 8},   {11, 16}, {3, 4},   {13, 16}, {29, 32}, {1, 1},
    {35, 32}, {39, 32}, {43, 32}, {3, 2},   {53, 32}, {29, 16}, {2, 1}};

void pmap_zoom_ratio(int level, int32_t *p, int32_t *q)
{
    int i = level < PMAP_ZOOM_OUT || level > PMAP_ZOOM_IN ? -PMAP_ZOOM_OUT : level - PMAP_ZOOM_OUT;
    *p = g_z[i][0];
    *q = g_z[i][1];
}

#if CIV_OBSERVER

PmapState pmap_g;

static void pan_reset(void);                    /* MODERN-43 (below) */

int64_t pmap_fdiv(int64_t a, int64_t b)
{
    int64_t q = a / b;
    if (a % b != 0 && (a < 0) != (b < 0)) {
        q--;
    }
    return q;
}

int64_t pmap_cdiv(int64_t a, int64_t b)
{
    return -pmap_fdiv(-a, b);
}

void pmap_reset(void)
{
    pmap_smrect_reset();                        /* extension MZW */
    pmap_names_reset();                         /* FORUM-63: the extra city names */
    pmap_layer_free();
    pmap_world_free();
    pmap_dos_inview_free();                     /* extension D6d: M_dos */
    pmap_snap_reset();
    if (pmap_g.m != NULL) {
        host_free(pmap_g.m);
    }
    host_free(pmap_g.m_top);                    /* MODERN-34: M's words */
    host_free(pmap_g.m_below);
    memset(&pmap_g, 0, sizeof pmap_g);
    pmap_g.ready = 1;
    pmap_g.force_prof = -1;                     /* extension D6d: the visible profile's layer (pmap_test_dos) */
    pmap_g.ucur = -1;                           /* extension MZI: no blinking unit yet */
    pan_reset();                                /* MODERN-43 */
    pmap_input_reset();
    /* extension D6a: the map display model's owner, macros and hooks in area B's shadow engine (D 9.4) */
    (void)pmap_model_register(0);
}

int pmap_level(void)
{
    return pmap_g.level;
}

/* ---- geometry (4.1, 4.2) ------------------------------------------------------------------------ */
int pmap_geo_frame(PmapGeo *g, int level, const PresentLayout *L, const PresentRect *c)
{
    PresentRect rc;
    int32_t zp;
    int32_t zq;
    g->level = level;
    g->L = *L;
    g->client = *c;
    /* the client's inner host rectangle as present_host_rect_inner gives it, without the clip to
     * the image and the client: the mapping's origin stays the client's own edge */
    if (L->policy == PRESENT_INTEGER) {
        rc.l = L->ox + c->l * L->kx;
        rc.r = L->ox + c->r * L->kx;
        rc.t = L->oy + c->t * L->ky;
        rc.b = L->oy + c->b * L->ky;
    } else {
        rc.l = L->ox + (int32_t)pmap_cdiv((int64_t)c->l * L->sw, L->w);
        rc.t = L->oy + (int32_t)pmap_cdiv((int64_t)c->t * L->sh, L->h);
        if (L->filter == PRESENT_NEAREST) {
            rc.r = L->ox + (int32_t)pmap_cdiv((int64_t)c->r * L->sw, L->w);
            rc.b = L->oy + (int32_t)pmap_cdiv((int64_t)c->b * L->sh, L->h);
        } else {
            rc.r = L->ox + (int32_t)pmap_fdiv((int64_t)c->r * L->sw, L->w);
            rc.b = L->oy + (int32_t)pmap_fdiv((int64_t)c->b * L->sh, L->h);
        }
    }
    if (rc.r <= rc.l || rc.b <= rc.t || level == 0) {
        return 0;
    }
    if (level < PMAP_ZOOM_OUT || level > PMAP_ZOOM_IN) {
        return 0;
    }
    pmap_zoom_ratio(level, &zp, &zq);
    g->rc = rc;
    g->nx = zq * (int64_t)L->w;
    g->dx = zp * (int64_t)L->sw;
    g->ny = zq * (int64_t)L->h;
    g->dy = zp * (int64_t)L->sh;
    g->wl = (int32_t)pmap_cdiv((int64_t)(rc.r - rc.l) * g->nx, g->dx);
    g->hl = (int32_t)pmap_cdiv((int64_t)(rc.b - rc.t) * g->ny, g->dy);
    g->sharp = L->policy == PRESENT_FIT && L->filter == PRESENT_SHARP;
    g->mix = !g->sharp && (g->dx % g->nx != 0 || g->dy % g->ny != 0);   /* unit ZF */
    return 1;
}

static int64_t clamp64(int64_t v, int64_t lo, int64_t hi)
{
    return v < lo ? lo : (v > hi ? hi : v);
}

void pmap_geo_clamp(PmapGeo *g)
{
    const PmapView *v = &pmap_g.view;
    int64_t xo = g->xo;
    int64_t yo = g->yo;
    if (g->level > 0) {
        /* in: a part of the view, never a ring */
        xo = clamp64(xo, v->xv, v->xv + v->cw - g->wl < v->xv ? v->xv : v->xv + v->cw - g->wl);
        yo = clamp64(yo, v->yv, v->yv + v->ch - g->hl < v->yv ? v->yv : v->yv + v->ch - g->hl);
    } else {
        /* out: the whole view visible */
        int64_t xlo = v->xv + v->cw - g->wl;
        int64_t xhi = v->xv;
        int64_t ylo = v->yv + v->ch - g->hl;
        int64_t yhi = v->yv;
        if (xlo > xhi) {
            xlo = xhi;
        }
        if (ylo > yhi) {
            ylo = yhi;
        }
        xo = clamp64(xo, xlo, xhi);
        if (g->hl > PMAP_WORLD_H) {
            yo = pmap_fdiv(PMAP_WORLD_H - (int64_t)g->hl, 2);     /* the world centred */
        } else {
            /* the fewest rows beyond the poles: inside [0, 1600 - Hl] where the view allows, else
             * the allowed position nearest to it */
            int64_t a = ylo > 0 ? ylo : 0;
            int64_t b = yhi < PMAP_WORLD_H - g->hl ? yhi : PMAP_WORLD_H - g->hl;
            if (a <= b) {
                yo = clamp64(yo, a, b);
            } else {
                yo = yhi < 0 ? yhi : ylo;
            }
        }
        yo = clamp64(yo, ylo, yhi);
        /* the even origin (4.2): down, or up when down would cut the view's far edge */
        if ((xo & 1) != 0) {
            xo = xo - 1 >= xlo ? xo - 1 : xo + 1;
        }
        if ((yo & 1) != 0) {
            yo = (yo - 1 >= ylo || yo + 1 > yhi) ? yo - 1 : yo + 1;
        }
    }
    g->xo = (int32_t)xo;
    g->yo = (int32_t)yo;
    g->vxv = v->xv;
    g->vyv = v->yv;
}

/* the client's centre at the layer's host centre: the view's centre, in world pixels, at the client's centre */
static void centre_on_view(PmapGeo *g)
{
    const PmapView *v = &pmap_g.view;
    int64_t hw = (int64_t)g->rc.r - g->rc.l;
    int64_t hh = (int64_t)g->rc.b - g->rc.t;
    g->xo = (int32_t)(v->xv + v->cw / 2 - pmap_fdiv(hw * g->nx, 2 * g->dx));
    g->yo = (int32_t)(v->yv + v->ch / 2 - pmap_fdiv(hh * g->ny, 2 * g->dy));
}

void pmap_geo_centre(PmapGeo *g)
{
    centre_on_view(g);
    pmap_geo_clamp(g);
}

void pmap_geo_origin(PmapGeo *g, const PmapGeo *old)
{
    int64_t hw = (int64_t)g->rc.r - g->rc.l;
    int64_t hh = (int64_t)g->rc.b - g->rc.t;
    int64_t xo;
    int64_t yo;
    if (pmap_g.anchor == PMAP_ANCHOR_WHEEL) {
        /* the world pixel under the mouse stays under it */
        xo = pmap_g.ax - pmap_fdiv(((int64_t)pmap_g.ahx - g->rc.l) * g->nx, g->dx);
        yo = pmap_g.ay - pmap_fdiv(((int64_t)pmap_g.ahy - g->rc.t) * g->ny, g->dy);
    } else if (pmap_g.anchor == PMAP_ANCHOR_CENTRE || old == NULL || !old->valid) {
        /* the client's centre at the layer's host centre */
        centre_on_view(g);
        xo = g->xo;
        yo = g->yo;
    } else {
        /* a resize or a layout change: the world pixel at the layer's host centre stays */
        int64_t cx = old->xo + pmap_fdiv(((int64_t)old->rc.r - old->rc.l) * old->nx, 2 * old->dx);
        int64_t cy = old->yo + pmap_fdiv(((int64_t)old->rc.b - old->rc.t) * old->ny, 2 * old->dy);
        xo = cx - pmap_fdiv(hw * g->nx, 2 * g->dx);
        yo = cy - pmap_fdiv(hh * g->ny, 2 * g->dy);
    }
    g->xo = (int32_t)xo;
    g->yo = (int32_t)yo;
    pmap_geo_clamp(g);
}

/* ---- MODERN-43 (the user's report of 2026-11-08: "I could not pan map at the beginning ... cursor needs to be far
 * right or left to pan map"; Modern, windowless, 1:1, maximized on 2560 x 1528, +1) ----
 * The player pans the map with a click on a square that holds no unit or city of theirs: the game centres its view on
 * it (MoveCivUnits 11F0:0C49 CenterMapViewOn, then SetMapViewAndRedraw; the original has no edge-scroll zones, its
 * direction cursors 0x88..0x8F are UpdateMapMoveCursor 1208:1229's, within 32 pixels of the active unit, and a click
 * there moves the unit).  At +1 the layer centres on that square (extension MZI), then at the unit's next input wait
 * the active-unit rule (pmap_follow_square) ran.  Two faults there undid the pan:
 *  1. The rule took the unit's copy "nearest to the view" as the one within half a world of the view's west edge.  A
 *     view of 75 columns (this screen) holds squares up to 2400 pixels east of that edge, so a unit in the view's
 *     east part was taken 2560 pixels west, outside the view, and the clamp threw the layer to the view's west edge:
 *     12 columns west of the clicked square (the layer is 50 of the view's 75 columns) whenever the active unit lay 3
 *     or more columns east of it.  The copy is now the one nearest to the view's centre, as pmap_centre_square's.
 *  2. The rule then pulled the layer back to show the unit whenever the clicked square was far from it, while the game
 *     itself lets its view leave the active unit (11F0:04FD recentres on the unit only once, allowRecentre).  Now the
 *     game's own setting of its view (pmap_centre_square, the request's centring) stands until the unit moves to
 *     another square, a different unit becomes active (pmap_centre_unit), the level changes or a turn passes.
 * MODERN-44 (the audit of 2026-11-08, F7): the unit's square is compared east-west wrapped (AnimateUnitMove passes its
 * destination unwrapped: -1 or 80 at the date line), and a wheel's zoom stands like the game's request (its anchor,
 * the world pixel under the mouse, holds until the game's next view, 11.1): a new level ends the hold, a level the
 * wheel anchored starts it at that level (pmap_request_zoom).  A zoom by the keys or the menu (anchored on the view's
 * centre) keeps the follow rule: the unit is shown at its next input wait.  No edge scrolling (the user, 2026-11-08). */
static struct {
    int set;                                    /* the request's centring stands (the follow rule waits) */
    int level;                                  /* at this level */
    uint32_t turn;                              /* in this turn (pmap_g.n_turns) */
} g_req_hold;
static int g_fol_set;                           /* the square the follow rule last took (its column wrapped) */
static int32_t g_fol_col, g_fol_row;

static void pan_reset(void)
{
    memset(&g_req_hold, 0, sizeof g_req_hold);
    g_fol_set = 0;
}

/* MODERN-44: column col east-west wrapped into 0..79 */
static int32_t wrap_col(int32_t col)
{
    const int32_t n = PMAP_WORLD_W / 32;
    return (col % n + n) % n;
}

/* MODERN-44: the request's hold armed at level (the game's view request, a wheel's anchored level) */
static void hold_arm(int level)
{
    g_req_hold.set = 1;
    g_req_hold.level = level;
    g_req_hold.turn = pmap_g.n_turns;
}

/* world pixel column x's copy nearest to the view's centre: the view (narrower than the world) lies inside the half
 * world around its centre, so a point of the view is taken in the view */
static int64_t near_view(int64_t x)
{
    const PmapView *v = &pmap_g.view;
    int64_t mid = (int64_t)v->xv + v->cw / 2;
    while (x < mid - PMAP_WORLD_W / 2) {
        x += PMAP_WORLD_W;
    }
    while (x >= mid + PMAP_WORLD_W / 2) {
        x -= PMAP_WORLD_W;
    }
    return x;
}

void pmap_follow_square(int32_t col, int32_t row)
{
    PmapGeo *g = &pmap_g.geo;
    int64_t x;
    int64_t y = 32 * (int64_t)row;
    int32_t xo = g->xo;
    int32_t yo = g->yo;
    if (pmap_g.level <= 0 || !g->valid || !pmap_g.live) {
        return;                                 /* extension D6d: live, drawn or not (7.4) */
    }
    if (g_req_hold.set && g_req_hold.level == pmap_g.level && g_req_hold.turn == pmap_g.n_turns && g_fol_set &&
        wrap_col(col) == g_fol_col && row == g_fol_row) {
        return;                                 /* MODERN-43: the game's view request stands (the unit stayed) */
    }
    g_req_hold.set = 0;
    g_fol_set = 1;
    g_fol_col = wrap_col(col);                  /* MODERN-44: wrapped */
    g_fol_row = row;
    x = near_view(32 * (int64_t)col + 16) - 16; /* MODERN-43: the copy nearest to the view's centre */
    if (x - 32 < g->xo) {
        g->xo = (int32_t)(x - 32);
    } else if (x + 64 > (int64_t)g->xo + g->wl) {
        g->xo = (int32_t)(x + 64 - g->wl);
    }
    if (y - 32 < g->yo) {
        g->yo = (int32_t)(y - 32);
    } else if (y + 64 > (int64_t)g->yo + g->hl) {
        g->yo = (int32_t)(y + 64 - g->hl);
    }
    pmap_geo_clamp(g);
    if (g->xo != xo || g->yo != yo) {
        pmap_g.n_follow++;
        pmap_layer_damage_all(0);
    }
}

/* ---- extension MZI (the user's report of 2026-10-16: at +1 the game's centring left the unit off the centre) ---- */
static int centre_square(int32_t col, int32_t row)
{
    PmapGeo *g = &pmap_g.geo;
    int64_t x = near_view(32 * (int64_t)col + 16);   /* the square's centre, the copy nearest to the view's centre */
    int64_t y = 32 * (int64_t)row + 16;
    int32_t xo = g->xo;
    int32_t yo = g->yo;
    if (pmap_g.level <= 0 || !g->valid) {
        return 0;
    }
    /* the client's centre (the world pixel at the layer's host centre, centre_on_view's) on the square's centre */
    g->xo = (int32_t)(x - pmap_fdiv(((int64_t)g->rc.r - g->rc.l) * g->nx, 2 * g->dx));
    g->yo = (int32_t)(y - pmap_fdiv(((int64_t)g->rc.b - g->rc.t) * g->ny, 2 * g->dy));
    pmap_geo_clamp(g);                          /* +1: inside the view (the edge limit) */
    return g->xo != xo || g->yo != yo;
}

int pmap_centre_square(int32_t col, int32_t row)
{
    int r = centre_square(col, row);
    if (pmap_g.level > 0 && pmap_g.geo.valid) {
        hold_arm(pmap_g.level);                 /* MODERN-43: the game's view request stands (pmap_follow_square) */
    }
    return r;
}

int pmap_centre_unit(int32_t col, int32_t row)
{
    const PmapGeo *g = &pmap_g.geo;
    int64_t x;
    int64_t y = 32 * (int64_t)row;
    if (pmap_g.level <= 0 || !g->valid || !pmap_g.live) {
        return 0;
    }
    g_req_hold.set = 0;                         /* MODERN-43: a different unit: the follow rule again */
    x = near_view(32 * (int64_t)col + 16) - 16; /* MODERN-43: the copy pmap_follow_square takes */
    if (x - 32 >= g->xo && x + 64 <= (int64_t)g->xo + g->wl && y - 32 >= g->yo && y + 64 <= (int64_t)g->yo + g->hl) {
        return 0;                               /* shown with the one-square margin: the layer stays */
    }
    if (!centre_square(col, row)) {
        return 0;
    }
    pmap_g.n_centre_unit++;
    pmap_layer_damage_all(0);
    return 1;
}
/* ---- end of extension MZI ---- */

/* ---- requests (4.3, 11.1, 13) -------------------------------------------------------------------- */
/* 1 when level (> 0) would be refused now: below 3 x 3 squares in the layer */
static int refused_at(int level)
{
    const PmapMap *m = &pmap_g.map;
    const PresentLayout *L;
    PmapGeo g;
    PresentRect c;
    int32_t zp;
    int32_t zq;
    if (m->hwnd == 0u || m->cw < 1 || m->ch < 1) {
        return 0;                               /* no map window: the level waits for one */
    }
    L = pmap_core_layout();                     /* extension D6d: the same in every profile (7.4) */
    c.l = m->cx;
    c.t = m->cy;
    c.r = m->cx + m->cw;
    c.b = m->cy + m->ch;
    memset(&g, 0, sizeof g);
    if (L == NULL || !pmap_geo_frame(&g, level, L, &c)) {
        /* no layout: the client's own pixels at the level's factor */
        pmap_zoom_ratio(level, &zp, &zq);
        return (int64_t)m->cw * zq < (int64_t)PMAP_MIN_LAYER * zp ||
               (int64_t)m->ch * zq < (int64_t)PMAP_MIN_LAYER * zp;
    }
    return g.wl < PMAP_MIN_LAYER || g.hl < PMAP_MIN_LAYER;
}

int pmap_in_refused(void)
{
    if (pmap_g.level >= PMAP_ZOOM_IN) {
        return 1;                               /* no level further in */
    }
    return pmap_g.level >= 0 && refused_at(pmap_g.level + 1);
}

/* the wheel's anchor: the world pixel under host point (hx, hy) now; 0 when the point shows none */
static int wheel_anchor(int32_t hx, int32_t hy)
{
    const PmapGeo *g = &pmap_g.geo;
    const PmapMap *m = &pmap_g.map;
    const PresentLayout *L;
    int32_t lx = 0;
    int32_t ly = 0;
    if (pmap_g.live && g->valid && hx >= g->rc.l && hx < g->rc.r && hy >= g->rc.t && hy < g->rc.b) {
        pmap_layer_shown_xy(hx, hy, &pmap_g.ax, &pmap_g.ay);   /* MODERN-44: the pixel the player sees (F1) */
    } else {
        L = present_view_layout();
        if (L == NULL || pmap_g.view.gen == 0u || m->hwnd == 0u ||
            !(present_windowless_showing() ? present_view_point(hx, hy, &lx, &ly)   /* extension WL */
                                           : present_map_point(L, hx, hy, &lx, &ly)) ||
            lx < m->cx || lx >= m->cx + m->cw ||
            ly < m->cy || ly >= m->cy + m->ch) {
            return 0;
        }
        pmap_g.ax = pmap_g.view.xv + (lx - m->cx);   /* level 0: the base frame's pixel */
        pmap_g.ay = pmap_g.view.yv + (ly - m->cy);
    }
    pmap_g.ahx = hx;
    pmap_g.ahy = hy;
    return 1;
}

int pmap_request_zoom(int level, int anchored, int32_t hx, int32_t hy, const char **reason)
{
    if (level < PMAP_ZOOM_OUT || level > PMAP_ZOOM_IN) {
        if (reason != NULL) {
            *reason = "there is no such zoom level";
        }
        return -1;
    }
    if (level < 0 && present_one_to_one_active()) {
        if (reason != NULL) {
            *reason = "no zoom out beyond normal in 1:1 mode";   /* experimental 1:1 (present.h) */
        }
        return -1;
    }
    if (level > 0 && refused_at(level)) {
        pmap_g.n_too_small++;
        if (reason != NULL) {
            *reason = "map window too small";
        }
        return -1;
    }
    if (level == pmap_g.level) {
        return 0;
    }
    if(present_profile_visible()==PRESENT_PROFILE_AMIGA&&pamiga_view()==PAMIGA_VIEW_PLAY) {
        pamiga_play_zoom(pamiga_play(),level,anchored,hx,hy);
        pmap_g.anchor=PMAP_ANCHOR_CENTRE;
    } else if(present_profile_visible()==PRESENT_PROFILE_ATARI_ST&&patari_native_play()) {
        patari_map_zoom(level,anchored,hx,hy);
        pmap_g.anchor=PMAP_ANCHOR_CENTRE;
    } else pmap_g.anchor = (anchored && level != 0 && wheel_anchor(hx, hy)) ? PMAP_ANCHOR_WHEEL
                                                                      : PMAP_ANCHOR_CENTRE;
    g_req_hold.set = 0;                         /* MODERN-44: a new level: the follow rule again, */
    if (pmap_g.anchor == PMAP_ANCHOR_WHEEL && level > 0) {
        hold_arm(level);                        /* but the wheel's anchor stands while the unit stays (F7) */
    }
    pmap_g.level = level;
    pmap_g.recheck = 1;
    return 0;
}

int pmap_zoom_command(int cmd, int steps, int at, int32_t hx, int32_t hy, const char **reason)
{
    int to = pmap_g.level;
    steps = steps < 1 ? 1 : steps;
    if (cmd == PI_CMD_ZOOM_IN) {
        to += steps;
    } else if (cmd == PI_CMD_ZOOM_OUT) {
        to -= steps;
    } else if (cmd == PI_CMD_ZOOM_RESET) {
        to = 0;
    } else {
        return 1;
    }
    to = to < PMAP_ZOOM_OUT ? PMAP_ZOOM_OUT : (to > PMAP_ZOOM_IN ? PMAP_ZOOM_IN : to);
    if (to < 0 && present_one_to_one_active()) {
        to = 0;                                 /* experimental 1:1: normal is the last level out */
    }
    if (to == pmap_g.level) {
        return 1;                               /* the wheel, chords and menu items clamp to the levels (12.3) */
    }
    while (to > pmap_g.level + 1 && to > 1 && refused_at(to)) {
        to--;                                   /* unit ZF: several steps in: as far as the map window allows */
    }
    return pmap_request_zoom(to, at, hx, hy, reason);
}

/* ---- diagnostics ------------------------------------------------------------------------------- */
static char *put_str(char *s, const char *a)
{
    while (*a != '\0') {
        *s++ = *a++;
    }
    return s;
}

static char *put_num(char *s, const char *name, uint64_t v)
{
    char t[24];
    int n = 0;
    s = put_str(s, " ");
    s = put_str(s, name);
    s = put_str(s, " ");
    do {
        t[n++] = (char)('0' + (int)(v % 10u));
        v /= 10u;
    } while (v != 0u);
    while (n > 0) {
        *s++ = t[--n];
    }
    return s;
}

/* " v": a signed value */
static char *put_val(char *s, int64_t v)
{
    char t[24];
    int n = 0;
    uint64_t u = v < 0 ? (uint64_t)(-(v + 1)) + 1u : (uint64_t)v;
    *s++ = ' ';
    if (v < 0) {
        *s++ = '-';
    }
    do {
        t[n++] = (char)('0' + (int)(u % 10u));
        u /= 10u;
    } while (u != 0u);
    while (n > 0) {
        *s++ = t[--n];
    }
    return s;
}

/* " name a b c d" */
static char *put_rect(char *s, const char *name, int64_t a, int64_t b, int64_t c, int64_t d)
{
    s = put_str(s, " ");
    s = put_str(s, name);
    s = put_val(s, a);
    s = put_val(s, b);
    s = put_val(s, c);
    return put_val(s, d);
}

const char *pmap_diag(void)
{
    static char line[2048];                     /* extension D6d: 1024 before its fields */
    const PmapState *p = &pmap_g;
    char *s = put_str(line, "pmap");
    s = put_num(s, "level_plus7", (uint64_t)(p->level + 7));   /* unit ZF: the levels -7..+7 (was level_plus2) */
    s = put_num(s, "active", (uint64_t)p->active);
    s = put_num(s, "rgn_overflow", p->n_rgn_overflow);
    s = put_num(s, "size_wait", p->n_size_wait);
    s = put_num(s, "no_view", p->n_no_view);
    s = put_num(s, "port_size", p->n_port_size);
    s = put_num(s, "bad_read", p->n_bad_read);
    s = put_num(s, "too_small", p->n_too_small);
    s = put_num(s, "renders", p->n_renders);
    s = put_num(s, "render_px", p->render_px);
    s = put_num(s, "follow", p->n_follow);
    s = put_num(s, "ring_press", p->n_ring_press);
    s = put_num(s, "ring_refused", p->n_ring_refused);
    /* the snapshots and the world canvas (Mb1; D 18), Open D4 per turn (snap_us host time) */
    s = put_num(s, "map_no_memory", p->n_no_memory);
    s = put_num(s, "snaps", p->n_snaps);
    s = put_num(s, "snap_us", p->snap_us);
    s = put_num(s, "turns", p->n_turns);
    s = put_num(s, "sight_turn_max", p->sight_turn_max);
    s = put_num(s, "snap_turn_max", p->snap_turn_max);
    s = put_num(s, "snap_turn_max_us", p->snap_turn_max_us);
    s = put_num(s, "world_updates", p->n_world_updates);
    s = put_num(s, "world_squares", p->n_world_squares);
    s = put_num(s, "world_res", p->n_world_res);
    s = put_num(s, "world_us", p->world_us);
    s = put_num(s, "world_max_us", p->world_max_us);
    /* the map client (virtual screen: x y w h), the view (xv yv cw ch), the layer's host rectangle
     * and origin (0 while there is no geometry) */
    s = put_rect(s, "map", p->map.cx, p->map.cy, p->map.cw, p->map.ch);
    s = put_rect(s, "view", p->view.xv, p->view.yv, p->view.cw, p->view.ch);
    s = put_rect(s, "layer", p->geo.valid ? p->geo.rc.l : 0, p->geo.valid ? p->geo.rc.t : 0,
                 p->geo.valid ? p->geo.rc.r : 0, p->geo.valid ? p->geo.rc.b : 0);
    s = put_str(s, " origin");
    s = put_val(s, p->geo.valid ? p->geo.xo : 0);
    s = put_val(s, p->geo.valid ? p->geo.yo : 0);
    /* ---- extension D6d: the DOS profile's layer (draft D 6.2, 14.7, 14.9) ---- */
    s = put_num(s, "live", (uint64_t)p->live);
    s = put_num(s, "drawn_dos", (uint64_t)(p->active && p->lprof == PRESENT_PROFILE_DOS));
    s = put_num(s, "dos_frame", p->n_dos_frame);
    s = put_num(s, "dos_wait", p->n_dos_wait);
    s = put_num(s, "layout_wait", p->n_layout_wait);
    s = put_num(s, "dos_port_size", p->n_dos_port_size);
    s = put_num(s, "dos_fills", p->n_dos_fills);
    s = put_num(s, "dos_reconverts", p->n_dos_reconverts);
    s = put_num(s, "world_dos_updates", p->n_world_dos_updates);
    s = put_num(s, "world_dos_squares", p->n_world_dos_squares);
    s = put_num(s, "world_dos_us", p->world_dos_us);
    /* ---- end of extension D6d ---- */
    s = put_num(s, "drawn_snes", (uint64_t)(p->active && p->lprof == PRESENT_PROFILE_SNES));   /* extension SNZ */
    s = put_num(s, "snes_wait", p->n_snes_wait);
    s = put_num(s, "snes_reconverts", p->n_snes_reconverts);
    {
        /* ---- extension MZW: the World Map's rectangle (the last drawn; client coordinates) ---- */
        const PmapSmRectDiag *sd = pmap_smrect_diag();
        s = put_rect(s, "smrect", sd->rect.l, sd->rect.t, sd->rect.r, sd->rect.b);
        s = put_num(s, "smrect_patches", sd->patches);
        s = put_num(s, "smrect_frames", sd->frames);
        s = put_num(s, "smrect_unknown", sd->unknown);
        s = put_num(s, "smrect_no_screen", sd->no_screen);
        s = put_num(s, "smrect_ink", sd->ink_px);
        s = put_num(s, "smrect_hidden", sd->hidden_px);
        s = put_rect(s, "smframe", sd->frame.l, sd->frame.t, sd->frame.r, sd->frame.b);
        s = put_str(s, " smimage");
        s = put_val(s, sd->ox);
        s = put_val(s, sd->oy);
        s = put_val(s, sd->scale);
    }
    s = put_num(s, "centre_view", p->n_centre_view);      /* extension MZI */
    s = put_num(s, "centre_unit", p->n_centre_unit);
    *s = '\0';
    return line;
}

#else /* CIV_OBSERVER: no layer (draft A 9, D 1) */

static const char g_not[] = "not in this build (CIV_OBSERVER 0)";

void pmap_reset(void)
{
}

void pmap_on_event(const struct ObsEvent *e)
{
    (void)e;
}

void pmap_on_probe(const struct ObsProbe *p)
{
    (void)p;
}

void pmap_on_core_present(const uint8_t *screen, int32_t w, int32_t h, const uint8_t *rgb768,
                          PresentRect r)
{
    (void)screen;
    (void)w;
    (void)h;
    (void)rgb768;
    (void)r;
}

int pmap_request_zoom(int level, int anchored, int32_t hx, int32_t hy, const char **reason)
{
    (void)level;
    (void)anchored;
    (void)hx;
    (void)hy;
    if (reason != NULL) {
        *reason = g_not;
    }
    return -1;
}

int pmap_zoom_command(int cmd, int steps, int at, int32_t hx, int32_t hy, const char **reason)
{
    (void)steps;
    if (cmd == PI_CMD_ZOOM_RESET) {
        return 1;                               /* already at the default */
    }
    return pmap_request_zoom(cmd == PI_CMD_ZOOM_IN ? 1 : -1, at, hx, hy, reason);
}

int pmap_level(void)
{
    return 0;
}

int pmap_in_refused(void)
{
    return 1;
}

int pmap_pending(void)
{
    return 0;
}

int pmap_restore(PresentRect *logical)
{
    (void)logical;
    return 0;
}

void pmap_overlay(uint32_t *view, int32_t cw, int32_t ch, PresentRect *host_damage)
{
    (void)view;
    (void)cw;
    (void)ch;
    (void)host_damage;
}

int pmap_active(void)
{
    return 0;
}

const uint8_t *pmap_layer_image(int32_t *w, int32_t *h)
{
    *w = 0;
    *h = 0;
    return NULL;
}

/* ---- extension D6d ---- */
const uint32_t *pmap_layer_sample(int prof, int32_t *w, int32_t *h)
{
    (void)prof;
    *w = 0;
    *h = 0;
    return NULL;
}
/* ---- end of extension D6d ---- */

int pmap_hit(int32_t hx, int32_t hy)
{
    (void)hx;
    (void)hy;
    return 0;
}

int pmap_layer_point(int32_t hx, int32_t hy, PmapPt *out)
{
    (void)hx;
    (void)hy;
    memset(out, 0, sizeof *out);
    return 0;
}

const PmapView *pmap_view_current(void)
{
    static const PmapView none = {0, 0, 0, 0, 0, 0, 0u, 0u, 0u};
    return &none;
}

const char *pmap_diag(void)
{
    return "pmap not in this build";
}

void pmap_snes_source(const PmapSnesSrc *src)
{
    (void)src;
}

void pmap_snes_damage(int64_t x0, int64_t y0, int64_t x1, int64_t y1, int copies)
{
    (void)x0;
    (void)y0;
    (void)x1;
    (void)y1;
    (void)copies;
}

void pmap_tick(void)
{
}

const PmapSrc *pmap_src_current(void)
{
    static PmapSrc none;                        /* never read: no snapshot in this build */
    return &none;
}

void pmap_test_map(const PmapMap *m, const PmapView *v, int fill)
{
    (void)m;
    (void)v;
    (void)fill;
}

void pmap_test_smmap(const PmapSmMap *s)
{
    (void)s;
}

int pmap_client_mirror(uint16_t hwnd, PmapMirror *out)    /* extension WLM: no M in this build */
{
    (void)hwnd;
    (void)out;
    return 0;
}

int pmap_client_mirror_damage(PresentRect *screen)
{
    (void)screen;
    return 0;
}

const PmapMap *pmap_map_current(void)          /* OPT-GFX-SNES-04: no map window in this build */
{
    static const PmapMap none = {0};
    return &none;
}

int pmap_map_exclusions(PresentRect *excl, int max)
{
    (void)excl;
    (void)max;
    return 0;
}

#endif /* CIV_OBSERVER */
