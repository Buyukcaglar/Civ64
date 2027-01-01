/*
 * wl.c - the windowless play mode (extension WL; wl.h; docs/verify/BRIEF-wl.md, docs/ext-WL-record.md).
 *
 * The scene is read inside the observer's guard (pwl_read) through the query only: the three windows' ports
 * (g_mapWindowPort 12B0:0004, g_worldMapWindowPort 12B0:001C, g_statusWindowPort 12B0:0034: +0 the window handle;
 * pmap_inview.c, pdos_aplay.c), their rectangles and visible regions, the map window's menu bar (w16q_menu_bar), the
 * other top-level windows, the menu loop's popups (w16q_menu_saved), the move or size outline (w16q_sys_track) and,
 * in the DOS graphics, the windows they hide and the re-skins' A rectangles (pdos_reskin.h).  The arrangement
 * (pwl_arrange) is pure; the canvas is composed from the visible profile's frame where it changed (the frame's damage
 * through the pieces and floats, and what a new arrangement changed).  P0: only this module's memory is written, no
 * random number is drawn, nothing is presented or delayed.  Extension WL4 (docs/ext-WL4CRT3-record.md): in the
 * Windows graphics the canvas's menu bar is the Status window's panel gray and its menu popups have the Status
 * window's background tile (PwlScene.skin; compose).  Extension WL5 (docs/ext-WL5-record.md): the user's menu image
 * (pwl_menu_png), when given, takes the tile's place.  Extension WL6 (docs/ext-CRT6WL6-record.md): a popup's grayed
 * (disabled) item text, which matched the tile, is a checker of two dark grays.  Portable C (DESIGN.md 1).
 */
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "dos/pdos_reskin.h"
#include "pmap.h"                        /* extension WLM: M for the covered parts of the map piece */
#include "pmod.h"                        /* DISPLAY-69 (M): present_modern_active */
#include "psnes_play.h"                  /* OPT-GFX-SNES-04: the SNES map's covered parts */
#include "png.h"
#include "profile.h"
#include "present.h"
#include "input.h"
#include "w16_obs.h"
#include "wl.h"
#include "dosx/pdosx_route.h"            /* MODERN-52: the DOS profile's instances (after the DOS headers) */

#define VA_MAP_PORT 0x12B00004u          /* g_mapWindowPort: +0 hwnd */
#define VA_SM_PORT 0x12B0001Cu           /* g_worldMapWindowPort: +0 hwnd */
#define VA_STATUS_PORT 0x12B00034u       /* g_statusWindowPort: +0 hwnd */
#define VA_UI_COLORS 0x12D845EEu         /* extension WL4: g_uiColors (16 palette indices) */
#define UI_PANEL 13                      /* g_uiColors[13]: the Status window's sunken panel (RedrawStatusWindow
                                            1218:08AA..08B7, DrawSunkenPanel's FillRect 11F8:02AB) */
#define VA_WHOLE_TILES 0x142098AEu       /* extension WL4: g_wholeTileShapes (11 TileBlock handles) */
#define TILE_STATUS 9                    /* g_wholeTileShapes[9]: the Status window's background (RedrawStatusWindow's
                                            TileShapeInPort 1218:0891 over the whole back port) */
#define SKIN_WHITE 0xFFFFFFu             /* extension WL4: w16's menu white (user_menutrack.c RGB_WHITE) */
#define SKIN_HILITE 0x000080u            /* w16's COLOR_HIGHLIGHT (0, 0, 128) as XRGB */
#define SKIN_GRAY 0xC0C0C0u              /* the gray without a readable g_uiColors */
#define SKIN_GRAYTEXT 0x808080u          /* extension WL6: w16's grayed menu text (user_menutrack.c RGB_DKGRAY) */
#define SKIN_DIS_DARK 0x202020u          /* extension WL6: a disabled item's checker of two dark grays */
#define SKIN_DIS_LIGHT 0x505050u
#define WS_MINIMIZE_BIT 0x20000000u
#define BAR_ITEMS 16

static int g_on;
static PwlScene g_sc;                    /* the scene of the arrangement in use */
static int32_t g_bar_want = 1;           /* DISPLAY-69 (N): pwl_set_bar_scale */
static int g_sc_set;
static const PwlScene *g_test;
static PwlScene g_test_sc;
static PwlArr g_arr;
static PwlScene g_core_geo;           /* underlying window bounds, independent of native composition */
static PwlArr g_core_arr;
static int g_core_geo_set;
static PresentFrame g_cv;                /* the canvas */
static int g_full;                       /* the whole canvas is composed at the next pwl_frame */
static PresentRect g_dmg;                /* canvas damage of arrangement changes */
static const PresentFrame *g_src;        /* the frame the canvas was last composed from */
static int g_showing;
static int g_read_due;                   /* the option was switched on: a read is due */
static uint32_t g_shows, g_pauses, g_arranges;
static uint32_t g_img[PWL_IMG_MAX * PWL_IMG_MAX];   /* extension WL5: the user's menu image in game pixels */
static int32_t g_img_w, g_img_h;                    /* its size (0: none, the game's tile) */

/* ---- rectangles ------------------------------------------------------------------------------------------- */
static int r_empty(const PresentRect *r)
{
    return r->r <= r->l || r->b <= r->t;
}

static int r_and(PresentRect *o, const PresentRect *a, const PresentRect *b)
{
    o->l = a->l > b->l ? a->l : b->l;
    o->t = a->t > b->t ? a->t : b->t;
    o->r = a->r < b->r ? a->r : b->r;
    o->b = a->b < b->b ? a->b : b->b;
    if (r_empty(o)) {
        memset(o, 0, sizeof *o);
        return 0;
    }
    return 1;
}

static PresentRect r_move(const PresentRect *a, int32_t dx, int32_t dy)
{
    PresentRect o;
    o.l = a->l + dx;
    o.t = a->t + dy;
    o.r = a->r + dx;
    o.b = a->b + dy;
    return o;
}

static int r_has(const PresentRect *r, int32_t x, int32_t y)
{
    return x >= r->l && x < r->r && y >= r->t && y < r->b;
}

static int r_eq(const PresentRect *a, const PresentRect *b)
{
    return a->l == b->l && a->t == b->t && a->r == b->r && a->b == b->b;
}

static void r_unite(PresentRect *u, const PresentRect *a)
{
    if (!r_empty(a)) {
        present_rect_union(u, a);
    }
}

/* ---- the arrangement (pure; BRIEF-wl.md 4 and 5) ------------------------------------------------------------ */
void pwl_arrange(const PwlScene *sc, PwlArr *a)
{
    const PwlWin *m = &sc->win[PWL_M];
    PresentRect frame;
    int32_t mw;
    int32_t barh = 0;
    int32_t barw = 0;
    int32_t nb = 1;                         /* DISPLAY-69 (N) */
    int32_t colw = 0;
    int32_t colh = 0;
    int32_t mx;
    int32_t y;
    int order[2];
    int n = 0;
    int i;
    int64_t sum = 0;
    memset(a, 0, sizeof *a);
    frame.l = 0;
    frame.t = 0;
    frame.r = sc->fw;
    frame.b = sc->fh;
    if (!m->ok || r_empty(&m->cr) || sc->fw < 1 || sc->fh < 1) {
        return;
    }
    a->active = 1;
    /* extension WL2: M is the client alone; the bar (the map window's menu bar, directly above the client as w16
     * draws it) is its own piece B at the canvas's top left, above the column and M */
    a->p[PWL_M].on = 1;
    a->p[PWL_M].src = m->cr;
    (void)r_and(&a->p[PWL_M].src, &a->p[PWL_M].src, &frame);
    mw = a->p[PWL_M].src.r - a->p[PWL_M].src.l;
    if (!r_empty(&sc->bar) && sc->bar.b <= m->cr.t && sc->bar.l <= m->cr.l && sc->bar.r > m->cr.l &&
        r_and(&a->p[PWL_B].src, &sc->bar, &frame)) {
        a->p[PWL_B].on = 1;
        barw = a->p[PWL_B].src.r - a->p[PWL_B].src.l;
        barh = a->p[PWL_B].src.b - a->p[PWL_B].src.t;
        nb = sc->bar_n > 1 ? sc->bar_n : 1;
    }
    a->bar_n = nb;
    a->drop_n = nb;
    barh *= nb;                             /* DISPLAY-69 (N): the room the magnified bar takes */
    /* the column: W and S shown, on the side of their windows' centres, ordered by their windows' tops */
    for (i = PWL_W; i <= PWL_S; i++) {
        const PwlWin *w = &sc->win[i];
        PresentRect c;
        if (!w->ok || !r_and(&c, &w->cr, &frame)) {
            continue;
        }
        a->p[i].on = 1;
        a->p[i].src = c;
        if (c.r - c.l > colw) {
            colw = c.r - c.l;
        }
        sum += (int64_t)w->wr.l + w->wr.r;
        order[n++] = i;
    }
    a->left = 1;
    if (n > 0) {
        /* the mean of the column windows' centres against the map window's centre (in doubled coordinates) */
        a->left = (uint8_t)(sum < (int64_t)n * ((int64_t)m->wr.l + m->wr.r));
        if (n == 2 && sc->win[order[1]].wr.t < sc->win[order[0]].wr.t) {
            int t = order[0];
            order[0] = order[1];
            order[1] = t;
        }
    }
    mx = (a->left && n > 0) ? colw : 0;
    a->p[PWL_M].dx = mx - a->p[PWL_M].src.l;
    a->p[PWL_M].dy = barh - a->p[PWL_M].src.t;
    /* PARITY-WM (wl.h PwlArr.s_xl): S as wide as W while both are shown and S is the narrower */
    if (a->p[PWL_W].on && a->p[PWL_S].on) {
        int32_t xw = (a->p[PWL_W].src.r - a->p[PWL_W].src.l) - (a->p[PWL_S].src.r - a->p[PWL_S].src.l);
        if (xw > 0) {
            a->s_xl = xw / 2;
            a->s_xr = xw - a->s_xl;
        }
    }
    y = barh;
    for (i = 0; i < n; i++) {
        PwlPiece *p = &a->p[order[i]];
        int32_t x0 = (a->left ? 0 : mw) + (order[i] == PWL_S ? a->s_xl : 0);
        p->dx = x0 - p->src.l;
        p->dy = y - p->src.t;
        y += p->src.b - p->src.t;
    }
    colh = y - barh;
    a->cw = (n > 0 ? colw : 0) + mw;
    if (a->p[PWL_B].on) {
        a->p[PWL_B].dx = 0 - a->p[PWL_B].src.l;
        a->p[PWL_B].dy = 0 - a->p[PWL_B].src.t;
        if (barw > a->cw) {
            a->cw = barw;
        }
    }
    a->ch = barh + (colh > a->p[PWL_M].src.b - a->p[PWL_M].src.t ? colh : a->p[PWL_M].src.b - a->p[PWL_M].src.t);
    if (a->cw < 1 || a->ch < 1) {
        memset(a, 0, sizeof *a);
        return;
    }
    /* extension WL2: S, the column's last piece, reaches the canvas's bottom: s_ext rows inserted at frame row s_cut
     * (PWL_FOOT rows above the client's bottom), filled with the band of PWL_BAND rows above the cut (the panel's
     * background), the rows below the cut moved down */
    a->s_cut = a->p[PWL_S].src.b;
    if (n > 0 && order[n - 1] == PWL_S && a->p[PWL_S].src.b + a->p[PWL_S].dy < a->ch &&
        a->p[PWL_S].src.b - a->p[PWL_S].src.t >= 2 * (PWL_FOOT + PWL_BAND)) {
        a->s_ext = a->ch - (a->p[PWL_S].src.b + a->p[PWL_S].dy);
        a->s_cut = a->p[PWL_S].src.b - PWL_FOOT;
    }
    /* the floats: anchored at the piece whose window holds the anchor rectangle's centre (W and S first, they lie
     * above M), else M; extension WL2: a menu popup or DOS drop-down (flbar) at the bar; moved by its translation,
     * then clamped inside the canvas; larger than the canvas: paused */
    for (i = 0; i < sc->nfloat && a->nfloat < PWL_FLOATS; i++) {
        PwlFloat *f = &a->f[a->nfloat];
        PresentRect s;
        int32_t cx2;
        int32_t cy2;
        int k;
        int anchor = PWL_M;
        if (!r_and(&s, &sc->fl[i], &frame)) {
            continue;
        }
        cx2 = sc->fla[i].l + sc->fla[i].r;
        cy2 = sc->fla[i].t + sc->fla[i].b;
        for (k = PWL_W; k <= PWL_S; k++) {
            const PresentRect *wr = &sc->win[k].wr;
            if (a->p[k].on && 2 * wr->l <= cx2 && cx2 < 2 * wr->r && 2 * wr->t <= cy2 && cy2 < 2 * wr->b) {
                anchor = k;
                break;
            }
        }
        if (sc->flbar[i] && a->p[PWL_B].on) {
            anchor = PWL_B;
        }
        f->src = s;
        f->box = sc->flbox[i];                    /* extension D7g3 */
        f->bar = sc->flbar[i];                    /* MODERN-47 */
        f->pop = (uint8_t)(!sc->flbar[i] && r_eq(&sc->fla[i], &sc->fl[i]));   /* MODERN-47: not an outline strip */
        if (sc->skin && sc->flbar[i]) {
            f->menu = sc->flin[i];                /* extension WL4 */
        }
        f->anchor = anchor;
        f->dx = a->p[anchor].dx;
        f->dy = a->p[anchor].dy;
        a->nfloat++;
    }
    if (nb > 1) {
        /* DISPLAY-69 (N): the menu popups anchored at B moved together (a cascade keeps its 1:1 offsets, which the
         * presentation magnifies about their bounding box's corner): that corner at nb times its 1:1 place (B at the
         * canvas's origin, under the magnified title), moved the least so that the box nb times larger fits below
         * the magnified bar; drop_n 1 when it cannot (the popups then 1:1 at the moved place) */
        PresentRect bb;
        int any = 0;
        int32_t x;
        int32_t py;
        int32_t tx;
        int32_t ty;
        memset(&bb, 0, sizeof bb);
        for (i = 0; i < a->nfloat; i++) {
            PresentRect r;
            if (a->f[i].anchor != PWL_B) {
                continue;
            }
            r = r_move(&a->f[i].src, a->f[i].dx, a->f[i].dy);
            if (!any) {
                bb = r;
                any = 1;
            } else {
                bb.l = r.l < bb.l ? r.l : bb.l;
                bb.t = r.t < bb.t ? r.t : bb.t;
                bb.r = r.r > bb.r ? r.r : bb.r;
                bb.b = r.b > bb.b ? r.b : bb.b;
            }
        }
        if (any) {
            int32_t w = bb.r - bb.l;
            int32_t h = bb.b - bb.t;
            x = nb * bb.l;
            py = nb * bb.t;
            if (x + nb * w > a->cw) {
                x = a->cw - nb * w;
            }
            if (py < barh) {
                py = barh;                       /* (a popup overlaps the bar's bottom edge by a row at 1:1) */
            }
            if (x < 0 || py + nb * h > a->ch) {
                a->drop_n = 1;
                x = x < 0 ? 0 : x;
            }
            tx = x - bb.l;
            ty = py - bb.t;
            for (i = 0; i < a->nfloat; i++) {
                if (a->f[i].anchor == PWL_B) {
                    a->f[i].dx += tx;
                    a->f[i].dy += ty;
                }
            }
        }
    }
    /* extension WL2: the cut lies below every float over S's band (so the band is the panel's background), at most
     * up to S's middle; then S's floats below the cut move down with the rows below it */
    if (a->s_ext > 0) {
        int32_t lo = a->p[PWL_S].src.t + (a->p[PWL_S].src.b - a->p[PWL_S].src.t) / 2 + PWL_BAND;
        int32_t c = a->s_cut;
        int clean = 0;
        while (!clean && c >= lo) {
            PresentRect band = a->p[PWL_S].src;
            PresentRect t;
            band.t = c - PWL_BAND;
            band.b = c;
            clean = 1;
            for (i = 0; i < a->nfloat && clean; i++) {
                clean = !r_and(&t, &a->f[i].src, &band);
            }
            if (!clean) {
                c -= 2;                           /* even steps: the DOS graphics' 2x rows stay paired */
            }
        }
        if (clean) {
            a->s_cut = c;
        }
        for (i = 0; i < a->nfloat; i++) {
            if (a->f[i].anchor == PWL_S && a->f[i].src.t >= a->s_cut) {
                a->f[i].dy += a->s_ext;
            }
        }
    }
    for (i = 0; i < a->nfloat; i++) {
        PwlFloat *f = &a->f[i];
        const PresentRect s = f->src;
        if (s.r - s.l > a->cw || s.b - s.t > a->ch) {
            a->paused = 1;
        }
        if (s.r + f->dx > a->cw) {
            f->dx = a->cw - s.r;
        }
        if (s.l + f->dx < 0) {
            f->dx = -s.l;
        }
        if (s.b + f->dy > a->ch) {
            f->dy = a->ch - s.b;
        }
        if (s.t + f->dy < 0) {
            f->dy = -s.t;
        }
    }
}

/* ---- extension WL3: the game screen that the canvas fills (the user's direction of 2026-10-19) ------------------ */
int pwl_screen_of(const PwlScene *sc, const PwlArr *a, int32_t vw, int32_t vh, int32_t *gw, int32_t *gh)
{
    const PwlWin *m = &sc->win[PWL_M];
    const PwlPiece *pm = &a->p[PWL_M];
    int32_t barh = a->p[PWL_B].on ? (a->p[PWL_B].src.b - a->p[PWL_B].src.t) * a->bar_n : 0;   /* DISPLAY-69 (N) */
    if (!a->active || a->cw < 1 || a->ch < 1 || sc->fw < 1 || sc->fh < 1) {
        return 0;
    }
    *gw = vw;
    *gh = vh;
    if (m->wr.r >= sc->fw && pm->src.r >= m->cr.r) {
        *gw = vw + (sc->fw - a->cw);
    }
    if (m->wr.b >= sc->fh && pm->src.b >= m->cr.b && a->ch == barh + (pm->src.b - pm->src.t)) {
        *gh = vh + (sc->fh - a->ch);
    }
    return 1;
}

static void remember_core_geometry(const PwlScene *sc)
{
    g_core_geo.fw=sc->fw;g_core_geo.fh=sc->fh;g_core_geo.bar=sc->bar;
    memcpy(g_core_geo.win,sc->win,sizeof g_core_geo.win);
    pwl_arrange(&g_core_geo,&g_core_arr);
    g_core_geo_set=g_core_arr.active;
}

int pwl_core_map_origin(int32_t *x)
{
    if(!x||!g_on||!g_core_geo_set)return 0;
    *x=g_core_arr.p[PWL_M].src.l+g_core_arr.p[PWL_M].dx;return 1;
}

/* DISPLAY-69 (FIDELITY F359, amended): the left edge that F359's windowless 1:1 fill gives the map window. Its client
 * begins right of the World Map / Status column's windows: the map window's left frame lies on their right frame, as
 * in F103's default layout (165 for the column's 166-pixel windows). F359 took the canvas's map origin (the column's
 * client width, 160) as a screen x and left the map client's first six columns under the column's right frames: a
 * strip of classic map at the Modern map's left edge at zoom 0, a black block at the bar's left, columns that took no
 * click. 0 without a column or with the column on the right (unchanged). One rule for w16's fill
 * (windowless_map_left) and the presentation's wait (pwl_core_geometry_pending), so the two cannot disagree. */
int32_t pwl_map_left_of(const PwlScene *sc, const PwlArr *a)
{
    int32_t right = 0;
    int i;
    if (sc == NULL || a == NULL || !a->active || !a->left) {
        return 0;
    }
    for (i = PWL_W; i <= PWL_S; i++) {
        if (a->p[i].on && sc->win[i].wr.r > right) {
            right = sc->win[i].wr.r;
        }
    }
    return right > 0 ? right - 1 : 0;
}

int pwl_core_map_left(int32_t *left)
{
    if (left == NULL || !g_on || !g_core_geo_set) {
        return 0;
    }
    *left = pwl_map_left_of(&g_core_geo, &g_core_arr);
    return 1;
}

int pwl_core_geometry_pending(int32_t screen_w,int32_t screen_h)
{
    const PwlWin *m=&g_core_geo.win[PWL_M];int32_t left;
    if(!g_on||!g_core_geo_set)return 0;
    if(g_core_geo.fw!=screen_w||g_core_geo.fh!=screen_h)return 1;
    /* Maximized windows retain the window manager's own outer rectangle. */
    if(m->wr.l<=0&&m->wr.t<=0&&m->wr.r>=screen_w&&m->wr.b>=screen_h)return 0;
    left=pwl_map_left_of(&g_core_geo,&g_core_arr);     /* DISPLAY-69: w16's windowless_map_left's rule */
    if(left<0)left=0;if(left>screen_w-160)left=screen_w-160;
    return m->wr.l!=left||m->wr.t!=0||m->wr.r!=screen_w||m->wr.b!=screen_h;
}

int pwl_screen_for_view(int32_t vw, int32_t vh, int32_t *gw, int32_t *gh)
{
    if(g_on&&g_core_geo_set)return pwl_screen_of(&g_core_geo,&g_core_arr,vw,vh,gw,gh);
    if (!g_on || !g_sc_set) {
        return 0;
    }
    return pwl_screen_of(&g_sc, &g_arr, vw, vh, gw, gh);
}

/* ---- extension WL2: the pieces' maps (the bar piece's fill, S's inserted rows) ---------------------------------- */
/* the bar's visible part holds frame point (fx, fy) */
static int bar_vis(const PwlScene *sc, int32_t fx, int32_t fy)
{
    int i;
    if (sc->nbarvis < 0) {
        return r_has(&sc->bar, fx, fy);
    }
    for (i = 0; i < sc->nbarvis; i++) {
        if (r_has(&sc->barvis[i], fx, fy)) {
            return 1;
        }
    }
    return 0;
}

/* piece k's canvas rectangle: S with its inserted rows and added columns, the bar across the canvas's width */
static PresentRect piece_cv(const PwlArr *a, int k)
{
    PresentRect c = r_move(&a->p[k].src, a->p[k].dx, a->p[k].dy);
    if (k == PWL_S) {
        c.b += a->s_ext;
        c.l -= a->s_xl;                           /* PARITY-WM: the added columns */
        c.r += a->s_xr;
    } else if (k == PWL_B) {
        c.l = 0;
        c.r = a->cw;
    }
    return c;
}

/* the frame point a canvas point of piece k shows (inside piece_cv): S's inserted rows show the band's rows, its
 * added columns (PARITY-WM) its first or last column, the bar's fill its last column */
static void cv_to_frame(const PwlArr *a, int k, int32_t cx, int32_t cy, int32_t *fx, int32_t *fy)
{
    const PwlPiece *p = &a->p[k];
    *fx = cx - p->dx;
    *fy = cy - p->dy;
    if (k == PWL_S && a->s_xl + a->s_xr > 0) {    /* PARITY-WM: the added columns show S's first or last column */
        *fx = *fx < p->src.l ? p->src.l : (*fx >= p->src.r ? p->src.r - 1 : *fx);
    }
    if (k == PWL_S && a->s_ext > 0 && *fy >= a->s_cut) {
        if (*fy - a->s_ext >= a->s_cut) {
            *fy -= a->s_ext;                      /* below the inserted rows */
        } else {
            *fy = a->s_cut - PWL_BAND + (*fy - a->s_cut) % PWL_BAND;   /* the band, repeated */
        }
    } else if (k == PWL_B && *fx >= p->src.r) {
        *fx = p->src.r - 1;                       /* the bar's fill: its last column */
    }
}

/* PARITY-WM: canvas rectangle m shows S's frame columns [fl, fr): with S's first or last column in them, the added
 * columns beside it too */
static void s_widen(const PwlArr *a, int32_t fl, int32_t fr, PresentRect *m)
{
    const PwlPiece *p = &a->p[PWL_S];
    if (fl <= p->src.l && fr > p->src.l) {
        m->l -= a->s_xl;
    }
    if (fr >= p->src.r && fl < p->src.r) {
        m->r += a->s_xr;
    }
}

/* frame rectangle d (changed) to the canvas rectangle it shows through piece k, united into *u */
static void dmg_piece(const PwlArr *a, int k, const PresentRect *d, PresentRect *u)
{
    const PwlPiece *p = &a->p[k];
    PresentRect s;
    PresentRect m;
    if (!p->on || !r_and(&s, d, &p->src)) {
        return;
    }
    if (k == PWL_S && a->s_ext > 0) {
        PresentRect up = s;
        PresentRect lo = s;
        PresentRect band = p->src;
        up.b = up.b < a->s_cut ? up.b : a->s_cut;
        lo.t = lo.t > a->s_cut ? lo.t : a->s_cut;
        if (!r_empty(&up)) {
            m = r_move(&up, p->dx, p->dy);
            s_widen(a, up.l, up.r, &m);
            r_unite(u, &m);
        }
        if (!r_empty(&lo)) {
            m = r_move(&lo, p->dx, p->dy + a->s_ext);
            s_widen(a, lo.l, lo.r, &m);
            r_unite(u, &m);
        }
        band.t = a->s_cut - PWL_BAND;
        band.b = a->s_cut;
        if (r_and(&band, &band, &s)) {
            m = r_move(&p->src, p->dx, p->dy);    /* the inserted rows */
            m.t = a->s_cut + p->dy;
            m.b = m.t + a->s_ext;
            m.l = band.l + p->dx;
            m.r = band.r + p->dx;
            s_widen(a, band.l, band.r, &m);
            r_unite(u, &m);
        }
        return;
    }
    m = r_move(&s, p->dx, p->dy);
    if (k == PWL_S) {
        s_widen(a, s.l, s.r, &m);
    }
    if (k == PWL_B && s.r == p->src.r) {
        m.r = a->cw;                              /* the last column: the fill too */
    }
    r_unite(u, &m);
}

/* ---- reading the scene (inside the observer's guard) ---------------------------------------------------- */
#if CIV_OBSERVER
static PresentRect from_w16(const W16Rect *r)
{
    PresentRect o;
    o.l = r->l;
    o.t = r->t;
    o.r = r->r;
    o.b = r->b;
    return o;
}

static int name_is(const char *a, const char *b)
{
    while (*a != '\0' && *b != '\0') {
        char x = *a++;
        char y = *b++;
        if (x >= 'a' && x <= 'z') {
            x = (char)(x - 32);
        }
        if (y >= 'a' && y <= 'z') {
            y = (char)(y - 32);
        }
        if (x != y) {
            return 0;
        }
    }
    return *a == '\0' && *b == '\0';
}

static uint16_t port_hwnd(uint32_t va)
{
    uint8_t b[2] = {0u, 0u};
    if (w16q_read((vptr_t)va, b, 2u) != 2u) {
        return 0u;
    }
    return (uint16_t)(b[0] | (b[1] << 8));
}

/* the region r (screen) into out[], clipped to clip; the count, -1 when more than PWL_RECTS */
static int region(const W16qRgn *rgn, const PresentRect *clip, PresentRect *out)
{
    int n = 0;
    int i;
    for (i = 0; i < rgn->n; i++) {
        PresentRect r = from_w16(&rgn->r[i]);
        PresentRect c;
        if (!r_and(&c, &r, clip)) {
            continue;
        }
        if (n >= PWL_RECTS) {
            return -1;
        }
        out[n++] = c;
    }
    return n;
}

static void read_win(PwlWin *o, uint32_t va, const char *cls, const uint16_t *skip, int nskip, int dos)
{
    static W16qWnd w;
    static W16qRgn rgn;
    int32_t cx = 0;
    int32_t cy = 0;
    uint16_t h = port_hwnd(va);
    int rc;
    memset(o, 0, sizeof *o);
    if (h == 0u || w16q_wnd(h, &w) != 1 || !name_is(w.cls, cls)) {
        return;
    }
    o->hwnd = h;
    o->ok = (uint8_t)(w.shown && (w.style & WS_MINIMIZE_BIT) == 0u);
    o->wr = from_w16(&w.wr);
    o->cr = from_w16(&w.cr);
    rc = dos ? w16q_wnd_client_vis_skip(h, skip, nskip, &cx, &cy, &rgn) : w16q_wnd_client_vis(h, &cx, &cy, &rgn);
    o->nvis = rc == 0 ? region(&rgn, &o->cr, o->vis) : 0;
}

static void push_float(PwlScene *sc, const PresentRect *r, const PresentRect *anchor)
{
    if (sc->nfloat < PWL_FLOATS && !r_empty(r)) {
        sc->fl[sc->nfloat] = *r;
        sc->fla[sc->nfloat] = *anchor;
        sc->nfloat++;
    }
}

/* extension WL4: the Windows graphics' menu skin: the Status window's panel gray (g_uiColors[13]) and background tile
 * (g_wholeTileShapes[9]'s TileBlock: width, height, then its rows of palette indices; the port's and the screen's
 * bytes are those indices, so the system palette gives the colours the Status window shows) */
static void read_skin(PwlScene *sc)
{
    static uint8_t px[PWL_TEX_MAX * PWL_TEX_MAX];
    const uint8_t *rgb = w16q_system_rgb();
    uint8_t hd[4];
    vptr_t base = 0;
    uint32_t size = 0u;
    int ok = 0;
    uint8_t gi;
    uint16_t hs;
    int32_t i;
    sc->skin = 1u;
    sc->skin_gray = SKIN_GRAY;
    gi = w16q_rd8((vptr_t)(VA_UI_COLORS + UI_PANEL), &ok);
    if (ok && rgb != NULL) {
        sc->skin_gray = ((uint32_t)rgb[3u * gi] << 16) | ((uint32_t)rgb[3u * gi + 1u] << 8) | rgb[3u * gi + 2u];
    }
    ok = 0;
    hs = w16q_rd16((vptr_t)(VA_WHOLE_TILES + 2u * TILE_STATUS), &ok);
    if (!ok || hs == 0u || rgb == NULL || w16q_block(hs, &base, &size) != 1 || size < 4u ||
        w16q_read(base, hd, 4u) != 4u) {
        return;
    }
    sc->tex_w = (int32_t)(int16_t)(uint16_t)(hd[0] | (hd[1] << 8));
    sc->tex_h = (int32_t)(int16_t)(uint16_t)(hd[2] | (hd[3] << 8));
    if (sc->tex_w < 1 || sc->tex_h < 1 || sc->tex_w > PWL_TEX_MAX || sc->tex_h > PWL_TEX_MAX ||
        size < 4u + (uint32_t)(sc->tex_w * sc->tex_h) ||
        w16q_read(base + 4u, px, (uint32_t)(sc->tex_w * sc->tex_h)) != (uint32_t)(sc->tex_w * sc->tex_h)) {
        sc->tex_w = 0;
        sc->tex_h = 0;
        return;
    }
    for (i = 0; i < sc->tex_w * sc->tex_h; i++) {
        const uint8_t *c = rgb + 3u * px[i];
        sc->tex[i] = ((uint32_t)c[0] << 16) | ((uint32_t)c[1] << 8) | c[2];
    }
}

/* Native profiles own their displayed canvas, but the hidden core still needs
   complete windowless sizing before a later switch. Bounds only: no artwork,
   visible-region walks, floats or skin decoding on this path. */
static void read_core_geometry(PwlScene *sc)
{
    static const uint32_t ports[PWL_PIECES]={VA_MAP_PORT,VA_SM_PORT,VA_STATUS_PORT};
    static const char *const names[PWL_PIECES]={"CIV","WdwSmMap","WdwStatus"};
    W16qWnd w;W16Rect bar,item;uint16_t menu=0;int i;
    memset(sc,0,sizeof *sc);
    if(w16q_screen(&sc->fw,&sc->fh)==NULL)return;
    for(i=0;i<PWL_PIECES;i++) {
        uint16_t h=port_hwnd(ports[i]);
        if(h&&w16q_wnd(h,&w)&&name_is(w.cls,names[i])) {
            sc->win[i].hwnd=h;sc->win[i].ok=(uint8_t)(w.shown&&!(w.style&WS_MINIMIZE_BIT));
            sc->win[i].wr=from_w16(&w.wr);sc->win[i].cr=from_w16(&w.cr);sc->win[i].nvis=-1;
        }
    }
    sc->nbarvis=-1;
    if(sc->win[PWL_M].ok&&w16q_menu_bar(sc->win[PWL_M].hwnd,&menu,&bar,&item,1)>0)
        sc->bar=from_w16(&bar);
}

static void read_scene(PwlScene *sc, int prof)
{
    static W16qWnd w;
    static W16qRgn rgn;
    static PresentRect tops[PWL_FLOATS];
    uint16_t skip[PDOS_R_COVERS];
    W16Rect items[BAR_ITEMS];
    W16Rect bar;
    W16qMenu ms;
    uint16_t hmenu = 0u;
    int dos = prof == PRESENT_PROFILE_DOS;
    int nskip = dos ? pdos_reskin_hidden_wnds(skip, PDOS_R_COVERS) : 0;
    int ntop = 0;
    int i;
    uint16_t h;
    int32_t sw = 0;
    int32_t shh = 0;
    PresentRect scr;
    memset(sc, 0, sizeof *sc);
    sc->dos = (uint8_t)dos;                    /* unit MACB1 */
    sc->snes = (uint8_t)(prof == PRESENT_PROFILE_SNES);   /* OPT-GFX-SNES-04 */
    if (w16q_screen(&sw, &shh) == NULL) {
        return;
    }
    sc->fw = sw;
    sc->fh = shh;
    scr.l = 0;
    scr.t = 0;
    scr.r = sw;
    scr.b = shh;
    read_win(&sc->win[PWL_M], VA_MAP_PORT, "CIV", skip, nskip, dos);
    if (sc->win[PWL_M].hwnd == 0u) {
        return;
    }
    read_win(&sc->win[PWL_W], VA_SM_PORT, "WdwSmMap", skip, nskip, dos);
    read_win(&sc->win[PWL_S], VA_STATUS_PORT, "WdwStatus", skip, nskip, dos);
    /* DISPLAY-69 (M; the user's report of 2026-11-26: "menu backgrounds on modern are totally wrong"): the Modern
     * graphics compose the pack's own menu bar and popups (chrome menubar, popup, popup.item, ...); WL4's Windows skin
     * (the Status window's gray stone tile over every popup) covered them, so it is the Windows graphics' alone */
    if (!dos && !sc->snes && !present_modern_active()) {
        read_skin(sc);                         /* extension WL4 */
    }
    /* the menu bar and the map window's visible part of it */
    if (w16q_menu_bar(sc->win[PWL_M].hwnd, &hmenu, &bar, items, BAR_ITEMS) > 0) {
        sc->bar = from_w16(&bar);
        /* Translate the complete bar to the canvas edge. MENU_PAD belongs to
           each native Windows item, not to the window's external origin. */
        (void)r_and(&sc->bar, &sc->bar, &scr);
        if ((dos ? w16q_wnd_vis_skip(sc->win[PWL_M].hwnd, skip, nskip, &rgn) : w16q_wnd_vis(sc->win[PWL_M].hwnd, &rgn)) ==
            0) {
            sc->nbarvis = region(&rgn, &sc->bar, sc->barvis);
        }
    }
    /* the other shown top-level windows, by their visible regions' bounds (topmost first; kept bottom to top) */
    for (h = w16q_wnd_first(w16q_desktop()); h != 0u && ntop < PWL_FLOATS; h = w16q_wnd_next(h)) {
        PresentRect bb;
        int k;
        int hidden = 0;
        if (h == sc->win[PWL_M].hwnd || h == sc->win[PWL_W].hwnd || h == sc->win[PWL_S].hwnd) {
            continue;
        }
        for (k = 0; k < nskip; k++) {
            hidden = hidden || skip[k] == h;
        }
        if (hidden || w16q_wnd(h, &w) != 1 || !w.shown) {
            continue;
        }
        if ((dos ? w16q_wnd_vis_skip(h, skip, nskip, &rgn) : w16q_wnd_vis(h, &rgn)) != 0 || rgn.n == 0) {
            continue;
        }
        bb = from_w16(&rgn.r[0]);
        for (k = 1; k < rgn.n; k++) {
            PresentRect r = from_w16(&rgn.r[k]);
            present_rect_union(&bb, &r);
        }
        tops[ntop++] = bb;
    }
    for (i = ntop - 1; i >= 0; i--) {
        push_float(sc, &tops[i], &tops[i]);
    }
    /* the menu loop's popups with their shadows (the DOS graphics: those their drop-downs do not replace) */
    if (w16q_menu_state(&ms) == 1) {
        int lv;
        for (lv = 1; lv <= ms.depth && lv < W16Q_MENU_LEVELS; lv++) {
            W16Rect r;
            const uint8_t *px = NULL;
            PresentRect p;
            if (dos && pdos_reskin_popup_hidden(lv)) {
                continue;
            }
            if (w16q_menu_saved(lv, &r, &px) == 1) {
                int before = sc->nfloat;
                p = from_w16(&r);
                push_float(sc, &p, &p);
                if (sc->nfloat > before) {
                    sc->flbar[before] = 1u;       /* extension WL2: with the bar */
                    sc->flin[before] = from_w16(&ms.lv[lv].frame);   /* extension WL4 */
                }
            }
        }
    }
    /* the move or size outline: its four strips, anchored by the whole outline */
    {
        W16Rect o;
        int bw = 0;
        if (w16q_sys_track(&o, &bw) && bw > 0) {
            PresentRect a = from_w16(&o);
            PresentRect s[4];
            int k;
            s[0] = a;
            s[0].b = a.t + bw;
            s[1] = a;
            s[1].t = a.b - bw;
            s[2] = a;
            s[2].r = a.l + bw;
            s[3] = a;
            s[3].l = a.r - bw;
            for (k = 0; k < 4; k++) {
                push_float(sc, &s[k], &a);
            }
        }
    }
    /* the DOS graphics' re-skins over the windows (the boxes, the drop-downs; the bar lies in M) */
    if (dos) {
        PresentRect ar[PWL_FLOATS];
        uint8_t drop[PWL_FLOATS];
        int na = pdos_reskin_a_rects_drop(ar, drop, PWL_FLOATS);
        for (i = 0; i < na; i++) {
            int before = sc->nfloat;
            if (!r_empty(&sc->bar) && ar[i].t >= sc->bar.t && ar[i].b <= sc->bar.b) {
                continue;                      /* the DOS menu bar: inside M's bar rows */
            }
            push_float(sc, &ar[i], &ar[i]);
            if (sc->nfloat > before) {
                sc->flbox[before] = 1u;           /* extension D7g3: drawn into the frame (compose) */
                sc->flbar[before] = drop[i];      /* extension WL2: a drop-down with the bar */
            }
        }
    }
    {
        /* PARITY-WM (pdos_compose.h pdos_compose_under_want): the boxes' rectangles, whose under pixels put_under
         * shows where a piece moved otherwise lies under a box (none outside the DOS graphics) */
        PresentRect ub[PWL_FLOATS];
        int nu = 0;
        for (i = 0; i < sc->nfloat; i++) {
            if (sc->flbox[i]) {
                ub[nu++] = sc->fl[i];
            }
        }
        pdos_compose_under_want(ub, nu);
    }
}

/* MODERN-47 (wl.h pwl_popup_read): the popups of the frame of the core screen's size, read_scene's floats without the
 * menu loop's popups, the DOS drop-downs and the move or size outline: the shown top-level windows other than the map
 * window, the World Map and the Status window, by their visible regions' bounds (a frameless window of the OS native
 * windows within its body: the back end draws its frame and caption), and in the DOS graphics the re-skinned boxes
 * instead of the windows they hide.  Bottom to top. */
int pwl_popup_read(int prof, PresentRect *pop, int maxpop, PresentRect *ex, int maxex, int *nex)
{
    static W16qWnd w;
    static W16qRgn rgn;
    PresentRect tops[PWL_FLOATS];
    uint16_t skip[PDOS_R_COVERS];
    W16qMenu ms;
    W16Rect barr;
    W16Rect item;
    uint16_t hmenu = 0u;
    uint16_t m;
    uint16_t sm;
    uint16_t st;
    uint16_t h;
    int dos = prof == PRESENT_PROFILE_DOS;
    int nskip = dos ? pdos_reskin_hidden_wnds(skip, PDOS_R_COVERS) : 0;
    int ntop = 0;
    int n = 0;
    int i;
    PresentRect bar;
    *nex = 0;
    memset(&bar, 0, sizeof bar);
    m = port_hwnd(VA_MAP_PORT);
    sm = port_hwnd(VA_SM_PORT);
    st = port_hwnd(VA_STATUS_PORT);
    if (m == 0u) {
        return 0;
    }
    for (h = w16q_wnd_first(w16q_desktop()); h != 0u && ntop < PWL_FLOATS; h = w16q_wnd_next(h)) {
        PresentRect bb;
        int k;
        int hidden = 0;
        if (h == m || h == sm || h == st) {
            continue;
        }
        for (k = 0; k < nskip; k++) {
            hidden = hidden || skip[k] == h;
        }
        if (hidden || w16q_wnd(h, &w) != 1 || !w.shown || (w.style & WS_MINIMIZE_BIT) != 0u) {
            continue;
        }
        if ((dos ? w16q_wnd_vis_skip(h, skip, nskip, &rgn) : w16q_wnd_vis(h, &rgn)) != 0 || rgn.n == 0) {
            continue;
        }
        bb = from_w16(&rgn.r[0]);
        for (k = 1; k < rgn.n; k++) {
            PresentRect r = from_w16(&rgn.r[k]);
            present_rect_union(&bb, &r);
        }
        if (w.frameless) {
            PresentRect body = from_w16(&w.body);
            if (!r_and(&bb, &bb, &body)) {
                continue;
            }
        }
        tops[ntop++] = bb;
    }
    for (i = ntop - 1; i >= 0 && n < maxpop; i--) {
        pop[n++] = tops[i];
    }
    if (w16q_menu_state(&ms) == 1) {
        int lv;
        for (lv = 1; lv <= ms.depth && lv < W16Q_MENU_LEVELS && *nex < maxex; lv++) {
            W16Rect r;
            const uint8_t *px = NULL;
            if (w16q_menu_saved(lv, &r, &px) == 1) {
                ex[(*nex)++] = from_w16(&r);
            }
        }
    }
    if (dos) {
        PresentRect ar[PWL_FLOATS];
        uint8_t drop[PWL_FLOATS];
        int na = pdos_reskin_a_rects_drop(ar, drop, PWL_FLOATS);
        const PdosRBar *db = pdos_reskin_bar(NULL, NULL, NULL);
        PresentRect dbar;
        memset(&dbar, 0, sizeof dbar);
        if (db != NULL) {
            dbar = from_w16(&db->bar);         /* the DOS bar drawn on A (also with the OS native menu) */
        }
        if (w16q_menu_bar(m, &hmenu, &barr, &item, 1) > 0) {
            bar = from_w16(&barr);
        }
        for (i = 0; i < na; i++) {
            if (!r_empty(&bar) && ar[i].t >= bar.t && ar[i].b <= bar.b) {
                continue;                      /* the DOS menu bar */
            }
            if (!r_empty(&dbar) && ar[i].t >= dbar.t && ar[i].b <= dbar.b) {
                continue;
            }
            if (drop[i]) {
                if (*nex < maxex) {
                    ex[(*nex)++] = ar[i];
                }
            } else if (n < maxpop) {
                pop[n++] = ar[i];
            }
        }
    }
    return n;
}

/* MODERN-56 (wl.h pwl_tool_read): the World Map's and the Status window's rectangles (their window rectangles; a
 * frameless window of the OS native windows its body), clipped to the frame of the core screen's size */
int pwl_tool_read(int prof, PresentRect tf[2])
{
    static W16qWnd w;
    static const uint32_t ports[2] = {VA_SM_PORT, VA_STATUS_PORT};
    const PresentFrame *core = pwin_frame();
    PresentRect fr;
    int n = 0;
    int i;
    (void)prof;
    memset(tf, 0, 2 * sizeof tf[0]);
    if (core == NULL || core->w < 1 || core->h < 1) {
        return 0;
    }
    fr.l = 0;
    fr.t = 0;
    fr.r = core->w;
    fr.b = core->h;
    for (i = 0; i < 2; i++) {
        uint16_t h = port_hwnd(ports[i]);
        PresentRect r;
        if (h == 0u || w16q_wnd(h, &w) != 1 || !w.shown || (w.style & WS_MINIMIZE_BIT) != 0u) {
            continue;
        }
        r = w.frameless ? from_w16(&w.body) : from_w16(&w.wr);
        if (r_and(&tf[i], &r, &fr)) {
            n++;
        } else {
            memset(&tf[i], 0, sizeof tf[i]);
        }
    }
    return n;
}
#else
int pwl_tool_read(int prof, PresentRect tf[2])
{
    (void)prof;
    memset(tf, 0, 2 * sizeof tf[0]);
    return 0;
}

int pwl_popup_read(int prof, PresentRect *pop, int maxpop, PresentRect *ex, int maxex, int *nex)
{
    (void)prof;
    (void)pop;
    (void)maxpop;
    (void)ex;
    (void)maxex;
    *nex = 0;
    return 0;
}
#endif

/* MODERN-47 (wl.h pwl_popup_canvas): the arrangement's popup floats in canvas coordinates, bottom to top; its menu
 * floats into ex */
int pwl_popup_canvas(PresentRect *pop, int maxpop, PresentRect *ex, int maxex, int *nex)
{
    int n = 0;
    int i;
    *nex = 0;
    if (!pwl_geo_active()) {
        return 0;
    }
    for (i = 0; i < g_arr.nfloat; i++) {
        PresentRect r = r_move(&g_arr.f[i].src, g_arr.f[i].dx, g_arr.f[i].dy);
        if (g_arr.f[i].pop) {
            if (n < maxpop) {
                pop[n++] = r;
            }
        } else if (g_arr.f[i].bar && *nex < maxex) {
            ex[(*nex)++] = r;
        }
    }
    return n;
}

/* DISPLAY-69 (N; wl.h pwl_set_bar_scale) */
void pwl_set_bar_scale(int n)
{
    n = n < 1 ? 1 : (n > 3 ? 3 : n);
    if (n != g_bar_want) {
        g_bar_want = n;
        g_read_due = 1;                        /* the next read arranges again */
    }
}

int pwl_bar_canvas(PresentRect *bar, int32_t *bar_n, int32_t *drop_n)
{
    const PwlPiece *b = &g_arr.p[PWL_B];
    if (!pwl_geo_active() || !b->on || g_arr.bar_n <= 1) {
        return 0;
    }
    *bar = r_move(&b->src, b->dx, b->dy);
    *bar_n = g_arr.bar_n;
    *drop_n = g_arr.drop_n;
    return 1;
}

/* ---- the option and the state ----------------------------------------------------------------------------- */
/* MODERN-56 (wl.h pwl_tool_canvas): the W and S pieces' canvas rectangles (S with its inserted rows and, PARITY-WM,
 * its added columns) */
int pwl_tool_canvas(PresentRect tf[2])
{
    int n = 0;
    int i;
    memset(tf, 0, 2 * sizeof tf[0]);
    if (!pwl_geo_active()) {
        return 0;
    }
    for (i = 0; i < 2; i++) {
        const PwlPiece *p = &g_arr.p[i == 0 ? PWL_W : PWL_S];
        if (p->on && !r_empty(&p->src)) {
            tf[i] = r_move(&p->src, p->dx, p->dy);
            if (i == 1) {
                tf[i].b += g_arr.s_ext;        /* (S's inserted rows: magnified with it, cut at the client's bottom) */
                tf[i].l -= g_arr.s_xl;         /* PARITY-WM: and its added columns (as wide as W at every factor) */
                tf[i].r += g_arr.s_xr;
                if (!g_arr.p[PWL_W].on || tf[i].t >= tf[0].b) {
                    n |= PWL_TOOL_S_FOOT;      /* the column's foot: the client's rows below it are the column's */
                }
            }
            n++;
        }
    }
    return n;
}

int pwl_set(int on)
{
#if !CIV_OBSERVER
    if (on) {
        return 0;                              /* the scene needs the query */
    }
#endif
    if (on && !g_on) {
        g_read_due = 1;
        g_full = 1;
    }
    g_on = on != 0;
    if (!g_on) {
        g_showing = 0;
    }
    return 1;
}

int pwl_get(void)
{
    return g_on;
}

void pwl_reset(void)
{
    present_frame_free(&g_cv);
    memset(&g_cv, 0, sizeof g_cv);
    memset(&g_sc, 0, sizeof g_sc);
    memset(&g_arr, 0, sizeof g_arr);
    memset(&g_core_geo,0,sizeof g_core_geo);memset(&g_core_arr,0,sizeof g_core_arr);g_core_geo_set=0;
    memset(&g_dmg, 0, sizeof g_dmg);
    g_sc_set = 0;
    g_full = 1;
    g_src = NULL;
    g_showing = 0;
    g_read_due = g_on;
    g_shows = 0u;
    g_pauses = 0u;
    g_arranges = 0u;
}

void pwl_test_scene(const PwlScene *sc)
{
    if (sc == NULL) {
        g_test = NULL;
        return;
    }
    g_test_sc = *sc;
    g_test = &g_test_sc;
}

/* ---- extension WL5: the user's menu image ----------------------------------------------------------------- */
int pwl_menu_png(const uint8_t *data, uint32_t size)
{
    PngImage im;
    int32_t x;
    int32_t y;
    if (g_img_w > 0) {
        g_full = 1;                               /* the popups change back to the tile */
    }
    g_img_w = 0;
    g_img_h = 0;
    if (data == NULL || png_decode(data, size, PWL_IMG_MAX * PWL_IMG_SCALE, &im, NULL, 0u) != 0) {
        return 0;
    }
    if (im.w % PWL_IMG_SCALE != 0 || im.h % PWL_IMG_SCALE != 0) {
        png_free(&im);
        return 0;
    }
    for (y = 0; y < im.h / PWL_IMG_SCALE; y++) {
        for (x = 0; x < im.w / PWL_IMG_SCALE; x++) {
            uint32_t s[3] = {0u, 0u, 0u};
            int32_t i;
            int32_t j;
            int c;
            for (j = 0; j < PWL_IMG_SCALE; j++) {
                const uint32_t *p = im.px + (size_t)(y * PWL_IMG_SCALE + j) * (size_t)im.w + (size_t)(x * PWL_IMG_SCALE);
                for (i = 0; i < PWL_IMG_SCALE; i++) {
                    s[0] += (p[i] >> 16) & 0xFFu;
                    s[1] += (p[i] >> 8) & 0xFFu;
                    s[2] += p[i] & 0xFFu;
                }
            }
            for (c = 0; c < 3; c++) {
                s[c] = (s[c] + PWL_IMG_SCALE * PWL_IMG_SCALE / 2u) / (PWL_IMG_SCALE * PWL_IMG_SCALE);
            }
            g_img[(size_t)y * (size_t)(im.w / PWL_IMG_SCALE) + (size_t)x] = (s[0] << 16) | (s[1] << 8) | s[2];
        }
    }
    g_img_w = im.w / PWL_IMG_SCALE;
    g_img_h = im.h / PWL_IMG_SCALE;
    png_free(&im);
    g_full = 1;
    return 1;
}

int pwl_menu_image(int32_t *w, int32_t *h)
{
    if (w != NULL) {
        *w = g_img_w;
    }
    if (h != NULL) {
        *h = g_img_h;
    }
    return g_img_w > 0;
}

/* the canvas rectangles a float changes: its own, and where it lies over each piece (what the piece leaves black or
 * shows there) */
static void float_footprint(const PwlArr *a, const PwlFloat *f, PresentRect *u)
{
    int k;
    PresentRect c = r_move(&f->src, f->dx, f->dy);
    r_unite(u, &c);
    for (k = 0; k < PWL_PIECES + 1; k++) {
        dmg_piece(a, k, &f->src, u);              /* extension WL2: the bar piece and S's rows too */
    }
}

static int vis_eq(const PwlWin *a, const PwlWin *b)
{
    return a->nvis == b->nvis &&
           (a->nvis <= 0 || memcmp(a->vis, b->vis, (size_t)a->nvis * sizeof a->vis[0]) == 0);
}

/* the arrangement of scene sc taken: what changed becomes canvas damage (or the whole canvas) */
static void take(const PwlScene *sc)
{
    PwlArr na;
    int k;
    int geo;
    pwl_arrange(sc, &na);
    if (sc->skin != g_sc.skin || sc->dos != g_sc.dos || sc->snes != g_sc.snes || sc->skin_gray != g_sc.skin_gray ||
        sc->tex_w != g_sc.tex_w || sc->tex_h != g_sc.tex_h ||
        memcmp(sc->tex, g_sc.tex, (size_t)(sc->tex_w * sc->tex_h) * sizeof sc->tex[0]) != 0) {
        g_full = 1;                               /* extension WL4: the skin's colours changed */
    }
    geo = na.active != g_arr.active || na.paused != g_arr.paused || na.cw != g_arr.cw || na.ch != g_arr.ch ||
          na.left != g_arr.left || na.s_cut != g_arr.s_cut || na.s_ext != g_arr.s_ext ||   /* extension WL2 */
          na.s_xl != g_arr.s_xl || na.s_xr != g_arr.s_xr ||                                /* PARITY-WM */
          na.bar_n != g_arr.bar_n || na.drop_n != g_arr.drop_n;                            /* DISPLAY-69 (N) */
    for (k = 0; !geo && k < PWL_PIECES + 1; k++) {
        geo = na.p[k].on != g_arr.p[k].on || !r_eq(&na.p[k].src, &g_arr.p[k].src) || na.p[k].dx != g_arr.p[k].dx ||
              na.p[k].dy != g_arr.p[k].dy;
    }
    if (na.paused && !g_arr.paused) {
        g_pauses++;
    }
    if (geo) {
        g_full = 1;
        g_arranges++;
    } else if (na.active) {
        int same = na.nfloat == g_arr.nfloat;
        int i;
        for (i = 0; same && i < na.nfloat; i++) {
            same = r_eq(&na.f[i].src, &g_arr.f[i].src) && na.f[i].dx == g_arr.f[i].dx && na.f[i].dy == g_arr.f[i].dy;
        }
        if (!same) {
            for (i = 0; i < g_arr.nfloat; i++) {
                float_footprint(&g_arr, &g_arr.f[i], &g_dmg);
            }
            for (i = 0; i < na.nfloat; i++) {
                float_footprint(&na, &na.f[i], &g_dmg);
            }
        }
        for (k = 0; k < PWL_PIECES; k++) {
            int changed = !vis_eq(&sc->win[k], &g_sc.win[k]);
            if (changed && na.p[k].on) {
                PresentRect m = piece_cv(&na, k);
                r_unite(&g_dmg, &m);
            }
        }
    }
    if (!geo && na.active && na.p[PWL_B].on &&     /* extension WL2: the bar's visible part */
        (sc->nbarvis != g_sc.nbarvis ||
         (sc->nbarvis > 0 && memcmp(sc->barvis, g_sc.barvis, (size_t)sc->nbarvis * sizeof sc->barvis[0]) != 0))) {
        PresentRect m = piece_cv(&na, PWL_B);
        r_unite(&g_dmg, &m);
    }
    g_arr = na;
    g_sc = *sc;
    g_sc_set = 1;
}

void pwl_read(int prof)
{
    static PwlScene sc;
    if (!g_on) {
        return;
    }
    g_read_due = 0;
    if (g_test != NULL) {
        remember_core_geometry(g_test);
        take(g_test);
        return;
    }
#if CIV_OBSERVER
    if ((prof == PRESENT_PROFILE_AMIGA && present_input_frame() == PI_FRAME_AMIGA)||
        (prof == PRESENT_PROFILE_ATARI_ST && present_input_frame() == PI_FRAME_ATARI_ST) ||
        (prof == PRESENT_PROFILE_SNES && present_input_frame() == PI_FRAME_SNES)) {   /* its own pages */
        read_core_geometry(&sc);remember_core_geometry(&sc);
        memset(&sc, 0, sizeof sc); take(&sc); return;
    }
    read_scene(&sc, prof);
    sc.bar_n = g_bar_want;                     /* DISPLAY-69 (N) */
    remember_core_geometry(&sc);
    take(&sc);
#else
    (void)prof;
    (void)sc;
#endif
}

/* ---- composition ------------------------------------------------------------------------------------------ */
static void fill_black(PresentFrame *cv, const PresentRect *r)
{
    int32_t y;
    for (y = r->t; y < r->b; y++) {
        memset(cv->px + (size_t)y * (size_t)cv->w + (size_t)r->l, 0, (size_t)(r->r - r->l) * sizeof(uint32_t));
    }
}

/* the frame rectangle fr (moved by dx, dy) into the canvas, clipped to the canvas rectangle clip */
static void copy_rect(PresentFrame *cv, const PresentFrame *src, const PresentRect *fr, int32_t dx, int32_t dy,
                      const PresentRect *clip)
{
    PresentRect fs;
    PresentRect c;
    PresentRect whole;
    int32_t y;
    whole.l = 0;
    whole.t = 0;
    whole.r = src->w;
    whole.b = src->h;
    if (!r_and(&fs, fr, &whole)) {
        return;
    }
    c = r_move(&fs, dx, dy);
    if (!r_and(&c, &c, clip)) {
        return;
    }
    for (y = c.t; y < c.b; y++) {
        memcpy(cv->px + (size_t)y * (size_t)cv->w + (size_t)c.l,
               src->px + (size_t)(y - dy) * (size_t)src->w + (size_t)(c.l - dx), (size_t)(c.r - c.l) * sizeof(uint32_t));
    }
}

/* extension WLM (the user's report of 2026-10-26: in 1:1, World Map and Status windows moved over the map before
 * Windowless play is turned on leave black rectangles on the map): the Windows graphics' map piece, rows fr (frame)
 * moved by (dx, dy) and clipped to clip (canvas), first taken whole from pmap's M (pmap.h pmap_client_mirror: the map
 * port's bitmap where a window covers the client), so that the windows the canvas moves away leave the map behind
 * them; the visible pixels are then copied from the frame as before.  Without M the covered parts stay black. */
static int g_m_full;                     /* MODERN-42: put_mirror converts every pixel (pwl_check's reference) */

static void put_mirror(PresentFrame *cv, const PwlScene *sc, const PresentRect *fr, int32_t dx, int32_t dy,
                       const PresentRect *clip)
{
    PmapMirror mm;
    PresentRect cr;
    PresentRect c;
    int32_t y;
    int32_t x;
    if (sc->snes) {
        /* OPT-GFX-SNES-04: the SNES squares (the play frame's mirror of the client) */
        const uint32_t *px = NULL;
        int32_t cw = 0;
        int32_t ch = 0;
        if (!psnes_play_mirror(sc->win[PWL_M].hwnd, &cr.l, &cr.t, &cw, &ch, &px)) {
            return;
        }
        cr.r = cr.l + cw;
        cr.b = cr.t + ch;
        {
            int32_t ox = cr.l;
            int32_t oy = cr.t;
            if (!r_and(&cr, &cr, fr)) {
                return;
            }
            c = r_move(&cr, dx, dy);
            if (!r_and(&c, &c, clip)) {
                return;
            }
            for (y = c.t; y < c.b; y++) {
                memcpy(cv->px + (size_t)y * (size_t)cv->w + (size_t)c.l,
                       px + (size_t)(y - dy - oy) * (size_t)cw + (size_t)(c.l - dx - ox),
                       (size_t)(c.r - c.l) * sizeof *cv->px);
            }
        }
        return;
    }
    if (sc->dos || !pmap_client_mirror(sc->win[PWL_M].hwnd, &mm)) {
        return;
    }
    cr.l = mm.cx;
    cr.t = mm.cy;
    cr.r = mm.cx + mm.cw;
    cr.b = mm.cy + mm.ch;
    if (!r_and(&cr, &cr, fr)) {
        return;
    }
    {
        /* MODERN-42: one visible rectangle holds all of it (the map window uncovered): put_part's copy of the frame
         * writes every pixel this would, so M's conversion is left out (each of the palette's steps converted the
         * whole map piece, about 3.6 million pixels at 1:1 on 2560 x 1528, and copied it again) */
        const PwlWin *w = &sc->win[PWL_M];
        PresentRect fb;
        PresentRect in;
        int i;
        fb.l = 0;
        fb.t = 0;
        fb.r = sc->fw;
        fb.b = sc->fh;
        if (!g_m_full && r_and(&in, &cr, &fb) && r_eq(&in, &cr)) {
            if (w->nvis < 0) {
                if (r_and(&in, &w->cr, &cr) && r_eq(&in, &cr)) {
                    return;
                }
            }
            for (i = 0; i < w->nvis; i++) {
                if (r_and(&in, &w->vis[i], &cr) && r_eq(&in, &cr)) {
                    return;
                }
            }
        }
    }
    c = r_move(&cr, dx, dy);
    if (!r_and(&c, &c, clip)) {
        return;
    }
    for (y = c.t; y < c.b; y++) {
        /* MODERN-42: per row only the pixels no visible rectangle's copy (put_part) writes over afterwards: the
         * visible spans of this frame row (canvas columns, as copy_rect clips them), sorted, the gaps between them
         * converted */
        const PwlWin *w = &sc->win[PWL_M];
        int32_t sl[PWL_RECTS + 1];
        int32_t sr[PWL_RECTS + 1];
        int ns = 0;
        int i;
        int32_t fy = y - dy;
        int32_t x0;
        for (i = 0; !g_m_full && i < (w->nvis < 0 ? 1 : w->nvis); i++) {
            const PresentRect *v = w->nvis < 0 ? &w->cr : &w->vis[i];
            int32_t l = v->l > fr->l ? v->l : fr->l;
            int32_t r = v->r < fr->r ? v->r : fr->r;
            int j;
            if (fy < v->t || fy >= v->b || fy < fr->t || fy >= fr->b || fy < 0 || fy >= sc->fh) {
                continue;
            }
            l = (l > 0 ? l : 0) + dx;
            r = (r < sc->fw ? r : sc->fw) + dx;
            if (r <= l) {
                continue;
            }
            for (j = ns; j > 0 && sl[j - 1] > l; j--) {
                sl[j] = sl[j - 1];
                sr[j] = sr[j - 1];
            }
            sl[j] = l;
            sr[j] = r;
            ns++;
        }
        x0 = c.l;
        for (i = 0; i <= ns && x0 < c.r; i++) {
            int32_t x1 = i < ns ? (sl[i] < c.r ? sl[i] : c.r) : c.r;
            if (x1 > x0) {
                const uint8_t *s = mm.m + (size_t)(fy - mm.cy) * (size_t)mm.cw + (size_t)(x0 - dx - mm.cx);
                uint32_t *d = cv->px + (size_t)y * (size_t)cv->w + (size_t)x0;
                for (x = x0; x < x1; x++) {
                    *d++ = mm.pal[*s++];
                }
            }
            if (i < ns && sr[i] > x0) {
                x0 = sr[i];
            }
        }
    }
}

/* PARITY-WM (the user's decision of 2026-11-25, "fix": the black block right of the DOS GAME menu in windowless play):
 * where a part of a piece shown at (dx, dy) lies under box, a DOS re-skin float moved otherwise (canvas rectangle c,
 * already black), the part's visible frame pixels vr[0..nv) there show the A frame without the boxes
 * (pdos_compose_under: the map, the World Map or Status that is really there), not the box a second time.  Without
 * those pixels (no DOS frame, a box that matched no element) c stays black, as extension D7g3 left it */
static void put_under(PresentFrame *cv, const PresentFrame *src, const PwlScene *sc, const PresentRect *box,
                      const PresentRect *vr, int nv, const PresentRect *c, int32_t dx, int32_t dy)
{
    const uint32_t *u;
    int32_t pitch = 0;
    PresentRect fs;
    int i;
    if (!sc->dos || (u = pdos_compose_under(src, box, &pitch)) == NULL) {
        return;
    }
    fs = r_move(c, -dx, -dy);                     /* c's frame pixels (inside box) */
    for (i = 0; i < nv; i++) {
        PresentRect v;
        int32_t y;
        if (!r_and(&v, &vr[i], &fs) || !r_and(&v, &v, box)) {
            continue;
        }
        for (y = v.t; y < v.b; y++) {
            memcpy(cv->px + (size_t)(y + dy) * (size_t)cv->w + (size_t)(v.l + dx),
                   u + (size_t)(y - box->t) * (size_t)pitch + (size_t)(v.l - box->l),
                   (size_t)(v.r - v.l) * sizeof(uint32_t));
        }
    }
}

/* one part of piece k: its visible frame pixels in rows fr (frame) moved by (dx, dy), clipped to clip (canvas);
 * extension D7g3: a DOS re-skin float moved otherwise than this part is not shown here a second time (the float alone
 * shows it): the part shows what lies under it (PARITY-WM, put_under), else black (as the windows above it) */
static void put_part(PresentFrame *cv, const PresentFrame *src, const PwlArr *a, const PwlScene *sc, int k,
                     const PresentRect *fr, int32_t dx, int32_t dy, const PresentRect *clip)
{
    const PresentRect *vr;
    PresentRect one;
    int nv;
    int i;
    if (k == PWL_B) {
        one = sc->bar;
        vr = sc->nbarvis < 0 ? &one : sc->barvis;
        nv = sc->nbarvis < 0 ? 1 : sc->nbarvis;
    } else {
        one = sc->win[k].cr;
        vr = sc->win[k].nvis < 0 ? &one : sc->win[k].vis;
        nv = sc->win[k].nvis < 0 ? 1 : sc->win[k].nvis;
        if (k == PWL_M) {
            put_mirror(cv, sc, fr, dx, dy, clip);   /* extension WLM: the covered parts from M */
        }
    }
    for (i = 0; i < nv; i++) {
        PresentRect v;
        if (r_and(&v, &vr[i], fr)) {
            copy_rect(cv, src, &v, dx, dy, clip);
        }
    }
    for (i = 0; i < a->nfloat; i++) {
        PresentRect s;
        PresentRect c;
        if (!a->f[i].box || (dx == a->f[i].dx && dy == a->f[i].dy) || !r_and(&s, &a->f[i].src, fr)) {
            continue;
        }
        c = r_move(&s, dx, dy);
        if (r_and(&c, &c, clip)) {
            fill_black(cv, &c);
            put_under(cv, src, sc, &a->f[i].src, vr, nv, &c, dx, dy);   /* PARITY-WM */
        }
    }
}

/* extension WL4: the skin over canvas rectangle clip (already composed) of a region shown at (dx, dy): sr (frame) is
 * the bar or a popup without its shadow; each row's runs of white frame pixels in sr become gray (tex 0) or the tile
 * (origin sr's top-left), unless both the run's neighbours in sr are the highlight (a highlighted item's or title's
 * white text); a canvas pixel only where it still shows that white (not black: hidden; not a float over the bar).
 * ext: the bar's canvas columns right of sr (its last column repeated, compose) follow the run that ends at sr's
 * right.  Extension WL6 (the user's direction of 2026-10-22: the disabled menu items were not visible on the tile;
 * patterned dark gray, easily told from black): in a popup (tex) a row's run of w16's grayed text (SKIN_GRAYTEXT) next
 * to the popup's white (an unhighlighted disabled item's letters, its tick) becomes a checker of SKIN_DIS_DARK and
 * SKIN_DIS_LIGHT, its phase from sr's top-left (as the tile's origin); a highlighted disabled item (the run between
 * highlight pixels) keeps its gray, the enabled black text, the highlight, the border and the shadow are unchanged.
 * Decided from the frame alone, so a damaged part composes as the whole canvas does (pwl_check). */
static void skin(PresentFrame *cv, const PresentFrame *src, const PwlScene *sc, const PresentRect *clip, int32_t dx,
                 int32_t dy, const PresentRect *sr, int tex, int ext)
{
    PresentRect s;
    PresentRect whole;
    int32_t y;
    const uint32_t *tp = g_img_w > 0 ? g_img : sc->tex;   /* extension WL5: the user's image, else the game's tile */
    int32_t tw = g_img_w > 0 ? g_img_w : sc->tex_w;
    int32_t th = g_img_w > 0 ? g_img_h : sc->tex_h;
    whole.l = 0;
    whole.t = 0;
    whole.r = src->w;
    whole.b = src->h;
    if (!r_and(&s, sr, &whole)) {
        return;
    }
    tex = tex && tw > 0 && th > 0;
    for (y = clip->t; y < clip->b; y++) {
        int32_t fy = y - dy;
        const uint32_t *row;
        uint32_t *out;
        int32_t a;
        if (fy < s.t || fy >= s.b) {
            continue;
        }
        row = src->px + (size_t)fy * (size_t)src->w;
        out = cv->px + (size_t)y * (size_t)cv->w;
        for (a = s.l; a < s.r;) {
            int32_t b = a;
            int32_t x0;
            int32_t x1;
            int32_t x;
            if (tex && (row[a] & 0xFFFFFFu) == SKIN_GRAYTEXT) {
                /* extension WL6: a disabled item's text on the popup's white */
                while (b < s.r && (row[b] & 0xFFFFFFu) == SKIN_GRAYTEXT) {
                    b++;
                }
                if ((a > s.l && (row[a - 1] & 0xFFFFFFu) == SKIN_WHITE) ||
                    (b < s.r && (row[b] & 0xFFFFFFu) == SKIN_WHITE)) {
                    x0 = a + dx > clip->l ? a + dx : clip->l;
                    x1 = b + dx < clip->r ? b + dx : clip->r;
                    for (x = x0; x < x1; x++) {
                        if ((out[x] & 0xFFFFFFu) == SKIN_GRAYTEXT) {
                            out[x] = (((x - dx - sr->l) + (fy - sr->t)) & 1) == 0 ? SKIN_DIS_DARK : SKIN_DIS_LIGHT;
                        }
                    }
                }
                a = b;
                continue;
            }
            if ((row[a] & 0xFFFFFFu) != SKIN_WHITE) {
                a++;
                continue;
            }
            while (b < s.r && (row[b] & 0xFFFFFFu) == SKIN_WHITE) {
                b++;
            }
            if (a > s.l && b < s.r && (row[a - 1] & 0xFFFFFFu) == SKIN_HILITE && (row[b] & 0xFFFFFFu) == SKIN_HILITE) {
                a = b;                         /* highlight text */
                continue;
            }
            x0 = a + dx > clip->l ? a + dx : clip->l;
            x1 = (ext && b == s.r) ? clip->r : (b + dx < clip->r ? b + dx : clip->r);
            for (x = x0; x < x1; x++) {
                if ((out[x] & 0xFFFFFFu) != SKIN_WHITE) {
                    continue;
                }
                if (tex) {
                    int32_t u = (x - dx - sr->l) % tw;
                    int32_t v = (fy - sr->t) % th;
                    u = u < 0 ? u + tw : u;
                    v = v < 0 ? v + th : v;
                    out[x] = tp[(size_t)v * (size_t)tw + (size_t)u];
                } else {
                    out[x] = sc->skin_gray;
                }
            }
            a = b;
        }
    }
}

/* PARITY-WM (wl.h PwlArr.s_xl): S's added columns in canvas rectangle pr (inside piece_cv, already clipped): each
 * pixel is what put_part gives the pixel of S's first (left of S) or last (right of S) column in its row: the frame's
 * where S's client is visible there and no re-skin float moved otherwise lies over it, else black.  Taken from the
 * frame, not from the canvas, so a rectangle that holds only added columns is composed alike. */
static void put_s_cols(PresentFrame *cv, const PresentFrame *src, const PwlArr *a, const PwlScene *sc,
                       const PresentRect *pr)
{
    const PwlPiece *p = &a->p[PWL_S];
    const PwlWin *w = &sc->win[PWL_S];
    const int32_t sl = p->src.l + p->dx;          /* S's own canvas columns: [sl, sr) */
    const int32_t sr = p->src.r + p->dx;
    int32_t y;
    if (a->s_xl + a->s_xr <= 0 || (pr->l >= sl && pr->r <= sr)) {
        return;
    }
    for (y = pr->t; y < pr->b; y++) {
        int side;
        for (side = 0; side < 2; side++) {
            const int32_t x0 = side == 0 ? pr->l : (pr->l > sr ? pr->l : sr);
            const int32_t x1 = side == 0 ? (pr->r < sl ? pr->r : sl) : pr->r;
            int32_t fx;
            int32_t fy;
            int32_t x;
            uint32_t v = 0u;
            int shown = 0;
            int boxed = -1;
            int i;
            if (x0 >= x1) {
                continue;
            }
            cv_to_frame(a, PWL_S, x0, y, &fx, &fy);
            if (fx >= 0 && fx < src->w && fy >= 0 && fy < src->h) {
                if (w->nvis < 0) {
                    shown = r_has(&w->cr, fx, fy);
                }
                for (i = 0; !shown && i < w->nvis; i++) {
                    shown = r_has(&w->vis[i], fx, fy);
                }
                for (i = 0; shown && boxed < 0 && i < a->nfloat; i++) {
                    if (a->f[i].box && !(a->f[i].dx == p->dx && a->f[i].dy == y - fy) &&
                        r_has(&a->f[i].src, fx, fy)) {
                        boxed = i;                /* extension D7g3: the float alone shows it (put_part) */
                    }
                }
            }
            if (shown && boxed < 0) {
                v = src->px[(size_t)fy * (size_t)src->w + (size_t)fx];
            } else if (shown && sc->dos) {
                int32_t pitch = 0;               /* PARITY-WM (put_under): what lies under the box, else black */
                const PresentRect *bx = &a->f[boxed].src;
                const uint32_t *u = pdos_compose_under(src, bx, &pitch);
                if (u != NULL) {
                    v = u[(size_t)(fy - bx->t) * (size_t)pitch + (size_t)(fx - bx->l)];
                }
            }
            for (x = x0; x < x1; x++) {
                cv->px[(size_t)y * (size_t)cv->w + (size_t)x] = v;
            }
        }
    }
}

/* the pieces' visible parts and the floats over them, into canvas rectangle r of cv (already clipped) */
static void compose(PresentFrame *cv, const PresentFrame *src, const PwlArr *a, const PwlScene *sc,
                    const PresentRect *r)
{
    int k;
    int i;
    fill_black(cv, r);
    for (k = 0; k < PWL_PIECES + 1; k++) {
        const PwlPiece *p = &a->p[k];
        PresentRect pr;
        PresentRect fr;
        if (!p->on) {
            continue;
        }
        pr = piece_cv(a, k);
        if (!r_and(&pr, &pr, r)) {
            continue;
        }
        fr = p->src;
        if (k == PWL_S && a->s_ext > 0) {
            /* extension WL2: S's rows above the cut, the band repeated in the inserted rows, the rows below moved */
            PresentRect up = fr;
            PresentRect lo = fr;
            PresentRect band = fr;
            PresentRect gap;
            int32_t t;
            up.b = a->s_cut;
            lo.t = a->s_cut;
            band.t = a->s_cut - PWL_BAND;
            band.b = a->s_cut;
            put_part(cv, src, a, sc, k, &up, p->dx, p->dy, &pr);
            put_part(cv, src, a, sc, k, &lo, p->dx, p->dy + a->s_ext, &pr);
            gap = pr;
            gap.t = a->s_cut + p->dy > pr.t ? a->s_cut + p->dy : pr.t;
            gap.b = a->s_cut + p->dy + a->s_ext < pr.b ? a->s_cut + p->dy + a->s_ext : pr.b;
            for (t = 0; t < a->s_ext && gap.t < gap.b; t += PWL_BAND) {
                PresentRect g = gap;
                int32_t ty = a->s_cut + p->dy + t;    /* the canvas row of this repeat's first band row */
                g.t = ty > gap.t ? ty : gap.t;
                g.b = ty + PWL_BAND < gap.b ? ty + PWL_BAND : gap.b;
                if (g.t < g.b) {
                    put_part(cv, src, a, sc, k, &band, p->dx, ty - band.t, &g);
                }
            }
            put_s_cols(cv, src, a, sc, &pr);      /* PARITY-WM */
            continue;
        }
        put_part(cv, src, a, sc, k, &fr, p->dx, p->dy, &pr);
        if (k == PWL_S) {
            put_s_cols(cv, src, a, sc, &pr);      /* PARITY-WM */
        }
        if (k == PWL_B && p->src.r + p->dx < pr.r) {
            /* extension WL2: the bar's rows across the canvas: its last column repeated */
            int32_t y;
            int32_t x0 = p->src.r + p->dx > pr.l ? p->src.r + p->dx : pr.l;
            for (y = pr.t; y < pr.b; y++) {
                int32_t fy = y - p->dy;
                uint32_t v = 0u;
                int32_t x;
                if (bar_vis(sc, p->src.r - 1, fy) && fy >= 0 && fy < src->h && p->src.r - 1 < src->w) {
                    v = src->px[(size_t)fy * (size_t)src->w + (size_t)(p->src.r - 1)];
                }
                for (x = x0; x < pr.r; x++) {
                    uint32_t e = v;
                    /* unit MACB1: in the DOS graphics the DOS bar's own pixels (its titles at DOS's places), where the
                       bar's last column is visible */
                    if (sc->dos && bar_vis(sc, p->src.r - 1, fy) && !pdos_reskin_bar_ext(x - p->dx, fy, &e)) {
                        e = v;
                    }
                    cv->px[(size_t)y * (size_t)cv->w + (size_t)x] = e;
                }
            }
        }
        if (k == PWL_B && sc->skin) {
            skin(cv, src, sc, &pr, p->dx, p->dy, &p->src, 0, 1);   /* extension WL4: the bar gray */
        }
    }
    for (i = 0; i < a->nfloat; i++) {
        copy_rect(cv, src, &a->f[i].src, a->f[i].dx, a->f[i].dy, r);
        if (sc->skin && !r_empty(&a->f[i].menu)) {
            PresentRect c = r_move(&a->f[i].src, a->f[i].dx, a->f[i].dy);
            if (r_and(&c, &c, r)) {
                skin(cv, src, sc, &c, a->f[i].dx, a->f[i].dy, &a->f[i].menu, 1, 0);   /* extension WL4 */
            }
        }
    }
}

static int shows_for(const PresentFrame *src)
{
    return g_on && g_sc_set && g_arr.active && !g_arr.paused && src != NULL && src->w == g_sc.fw &&
           src->h == g_sc.fh && src->px != NULL;
}

static void size_canvas(void)
{
    if (g_cv.px == NULL || g_cv.w != g_arr.cw || g_cv.h != g_arr.ch) {
        present_frame_free(&g_cv);
        present_frame_init(&g_cv, g_arr.cw, g_arr.ch);
        g_full = 1;
    }
}

/* MODERN-43: a palette step's core present holds only the screen pixels whose entry changed (gdi_pal.c pal_rect);
 * the map piece's covered parts are M's (put_mirror: the map port's bitmap under a window), whose pixels are on no
 * screen pixel, so their colours changed without damage (the verify mode's stale 4: a pixel or so differing on the
 * first check).  M's palette (pmap's, of the latest core present) is compared with the one of the last frame; when an
 * entry changed, the client pixels of M holding one damage the map piece (their bounding rectangle) */
static uint32_t g_m_pal[256];
static int g_m_pal_ok;

static void m_pal_damage(int take)
{
    PmapMirror mm;
    uint8_t chg[256];
    int any = 0;
    int i;
    int32_t x;
    int32_t y;
    PresentRect u;
    if (g_sc.snes || g_sc.dos || !g_arr.active || !pmap_client_mirror(g_sc.win[PWL_M].hwnd, &mm) || mm.pal == NULL) {
        g_m_pal_ok = 0;                         /* the next M damaged whole (below) */
        return;
    }
    for (i = 0; i < 256; i++) {
        chg[i] = (uint8_t)(!g_m_pal_ok || g_m_pal[i] != mm.pal[i]);
        any |= chg[i];
    }
    memcpy(g_m_pal, mm.pal, sizeof g_m_pal);
    g_m_pal_ok = 1;
    if (!any || !take) {
        return;
    }
    memset(&u, 0, sizeof u);
    for (y = 0; y < mm.ch; y++) {
        /* only M's pixels no visible rectangle shows (put_mirror's gaps: the frame's pixels are the frame damage's) */
        const PwlWin *w = &g_sc.win[PWL_M];
        const uint8_t *m = mm.m + (size_t)y * (size_t)mm.cw;
        int32_t sy = mm.cy + y;
        int32_t sl[PWL_RECTS + 1];
        int32_t sr[PWL_RECTS + 1];
        int ns = 0;
        int32_t x0;
        for (i = 0; i < (w->nvis < 0 ? 1 : w->nvis); i++) {
            const PresentRect *v = w->nvis < 0 ? &w->cr : &w->vis[i];
            int32_t l = (v->l > 0 ? v->l : 0) - mm.cx;
            int32_t r = (v->r < g_sc.fw ? v->r : g_sc.fw) - mm.cx;
            int j;
            if (sy < v->t || sy >= v->b || sy < 0 || sy >= g_sc.fh || r <= l) {
                continue;
            }
            for (j = ns; j > 0 && sl[j - 1] > l; j--) {
                sl[j] = sl[j - 1];
                sr[j] = sr[j - 1];
            }
            sl[j] = l;
            sr[j] = r;
            ns++;
        }
        x0 = 0;
        for (i = 0; i <= ns && x0 < mm.cw; i++) {
            int32_t x1 = i < ns ? (sl[i] < mm.cw ? sl[i] : mm.cw) : mm.cw;
            int32_t a = -1;
            int32_t b = -1;
            for (x = x0 > 0 ? x0 : 0; x < x1; x++) {
                if (chg[m[x]]) {
                    a = a < 0 ? x : a;
                    b = x + 1;
                }
            }
            if (a >= 0) {
                PresentRect row;
                row.l = mm.cx + a;
                row.t = sy;
                row.r = mm.cx + b;
                row.b = sy + 1;
                r_unite(&u, &row);
            }
            if (i < ns && sr[i] > x0) {
                x0 = sr[i];
            }
        }
    }
    if (!r_empty(&u)) {
        dmg_piece(&g_arr, PWL_M, &u, &g_dmg);
    }
}

static PresentRect g_own;                /* MODERN-43: the last pwl_frame's own damage (pwl_frame_own) */
static int g_own_ok;
static PresentRect g_fpp[PWL_PARTS_MAX];  /* MODERN-43: the parts given for the next pwl_frame (pwl_frame_parts) */
static int g_fpt[PWL_PARTS_MAX];          /* MODERN-44: their regions (-1: any) */
static int g_fppn = -1;
static PresentRect g_fl[PWL_LIST_MAX];    /* MODERN-43: the last pwl_frame's damage listed (pwl_frame_list) */
static int g_fln = -1;
static PresentRect g_cvi[PRESENT_PARTS_MAX];   /* PERF-68 (step 4): the cover given for the next pwl_frame */
static int g_cvin = -1;
static PresentRect g_cl[PWL_COVER_MAX];   /* PERF-68 (step 4): the canvas rectangles the last pwl_frame composed */
static int g_cln = -1;

/* MODERN-43: the lists (wl.h pwl_list_add) */
static int64_t r_area(const PresentRect *r)
{
    return r_empty(r) ? 0 : (int64_t)(r->r - r->l) * (int64_t)(r->b - r->t);
}

/* MODERN-44 (F4): the pixels the union adds beyond the two's own counted once where they overlap (MODERN-43 counted
 * the overlap twice, so a palette step's one-tile ring row over the map's tiles, 144..2560 x 40..48 over
 * 160..2560 x 40..1504, joined them, and left out under the layer's cover a 16-pixel column the canvas high stayed) */
static int r_joins(const PresentRect *a, const PresentRect *b)
{
    PresentRect u = *a;
    PresentRect o;
    int64_t aa = r_area(a);
    int64_t ab = r_area(b);
    if (a->l > b->r || b->l > a->r || a->t > b->b || b->t > a->b) {
        return 0;
    }
    o.l = a->l > b->l ? a->l : b->l;
    o.t = a->t > b->t ? a->t : b->t;
    o.r = a->r < b->r ? a->r : b->r;
    o.b = a->b < b->b ? a->b : b->b;
    present_rect_union(&u, b);
    return 4 * (r_area(&u) - aa - ab + r_area(&o)) <= (aa < ab ? aa : ab);   /* a quarter of the smaller more */
}

int pwl_list_add(PresentRect *l, int n, int max, const PresentRect *r)
{
    int i;
    int j;
    if (r_empty(r) || max < 1) {
        return n;
    }
    for (i = 0; i < n; i++) {
        if (r->l >= l[i].l && r->t >= l[i].t && r->r <= l[i].r && r->b <= l[i].b) {
            return n;                           /* inside one already */
        }
    }
    for (i = 0; i < n && !r_joins(&l[i], r); i++) {
    }
    if (i == n && n < max) {
        l[n] = *r;
        return n + 1;
    }
    if (i == n) {
        int64_t best = 0;
        int k;
        for (k = 0; k < n; k++) {
            PresentRect u = l[k];
            int64_t g;
            present_rect_union(&u, r);
            g = r_area(&u) - r_area(&l[k]);
            if (k == 0 || g < best) {
                best = g;
                i = k;
            }
        }
    }
    present_rect_union(&l[i], r);
    for (j = 0; j < n; j++) {
        if (j != i && r_joins(&l[i], &l[j])) {
            present_rect_union(&l[i], &l[j]);  /* the grown one takes those it now joins */
            l[j] = l[--n];
            if (i == n) {
                i = j;
            }
            j = -1;
        }
    }
    return n;
}

void pwl_frame_parts(const PresentRect *parts, const int *tags, int n)
{
    int i;
    g_fppn = parts == NULL || n < 0 || n > PWL_PARTS_MAX ? -1 : n;
    for (i = 0; i < g_fppn; i++) {
        g_fpp[i] = parts[i];
        g_fpt[i] = tags != NULL ? tags[i] : -1;
    }
}

void pwl_frame_cover(const PresentRect *parts, int n)
{
    g_cvin = parts == NULL || n < 0 || n > PRESENT_PARTS_MAX ? -1 : n;
    if (g_cvin > 0) {
        memcpy(g_cvi, parts, (size_t)g_cvin * sizeof g_cvi[0]);
    }
}

int pwl_frame_cover_list(PresentRect *out, int max)
{
    if (g_cln < 0 || g_cln > max) {
        return -1;
    }
    if (g_cln > 0) {
        memcpy(out, g_cl, (size_t)g_cln * sizeof out[0]);
    }
    return g_cln;
}

/* PERF-68 (step 4): r cut to the canvas appended to g_cl (n in use): the new count, or -1 when full */
static int cl_add(int n, const PresentRect *r, const PresentRect *whole)
{
    PresentRect c;
    if (n < 0 || !r_and(&c, r, whole)) {
        return n;
    }
    if (n >= PWL_COVER_MAX) {
        return -1;
    }
    g_cl[n] = c;
    return n + 1;
}

/* PERF-68 (step 4): g_cl by the cover cv (nc parts) for frame damage d (clipped) and own damage own: its count, or -1
 * (the list would not fit).  The pieces M, W and an unextended S show each frame pixel moved by their offset (put_part,
 * copy_rect: the DOS graphics have no mirror, M's covered parts black; the Windows graphics' mirror is damaged as the
 * canvas's own), so a canvas pixel of theirs changes only with its frame pixel; the bar (its last column repeated, the
 * skin's runs), the floats (the skin's runs) and an extended S (the band repeated) are composed over d as before */
static int cover_build(const PresentRect *cv, int nc, const PresentRect *d, const PresentRect *own,
                       const PresentRect *whole)
{
    PresentRect u;
    int n = 0;
    int i;
    int j;
    n = cl_add(n, own, whole);
    memset(&u, 0, sizeof u);
    dmg_piece(&g_arr, PWL_B, d, &u);
    n = cl_add(n, &u, whole);
    for (i = 0; i < g_arr.nfloat; i++) {
        PresentRect s;
        if (r_and(&s, d, &g_arr.f[i].src)) {
            PresentRect m = r_move(&s, g_arr.f[i].dx, g_arr.f[i].dy);
            n = cl_add(n, &m, whole);
        }
    }
    if (g_arr.s_ext > 0) {
        memset(&u, 0, sizeof u);
        dmg_piece(&g_arr, PWL_S, d, &u);
        n = cl_add(n, &u, whole);
    }
    for (i = 0; i < g_arr.nfloat && n >= 0; i++) {
        /* PARITY-WM (put_under): under a DOS box the pieces show the A frame without it, whose changes there (the
         * core frame's under the box's opaque pixels too) are in the frame's damage d but not in the cover */
        PresentRect s;
        int k;
        if (!g_arr.f[i].box || !r_and(&s, d, &g_arr.f[i].src)) {
            continue;
        }
        for (k = 0; k < PWL_PIECES; k++) {
            memset(&u, 0, sizeof u);
            dmg_piece(&g_arr, k, &s, &u);
            n = cl_add(n, &u, whole);
        }
    }
    for (j = 0; j < nc && n >= 0; j++) {
        PresentRect q;
        if (!r_and(&q, &cv[j], d)) {
            continue;
        }
        memset(&u, 0, sizeof u);
        dmg_piece(&g_arr, PWL_M, &q, &u);
        n = cl_add(n, &u, whole);
        memset(&u, 0, sizeof u);
        dmg_piece(&g_arr, PWL_W, &q, &u);
        n = cl_add(n, &u, whole);
        if (g_arr.s_ext <= 0) {
            memset(&u, 0, sizeof u);
            dmg_piece(&g_arr, PWL_S, &q, &u);
            n = cl_add(n, &u, whole);
        }
    }
    return n;
}

int pwl_regions(PresentRect *out, int max)
{
    int k;
    int i;
    if (!g_arr.active || g_arr.paused || max < PWL_PIECES + 1 + g_arr.nfloat) {
        return -1;
    }
    for (k = 0; k < PWL_PIECES + 1; k++) {
        if (g_arr.p[k].on) {
            out[k] = g_arr.p[k].src;
        } else {
            memset(&out[k], 0, sizeof out[k]);
        }
    }
    for (i = 0; i < g_arr.nfloat; i++) {
        out[PWL_PIECES + 1 + i] = g_arr.f[i].src;
    }
    return PWL_PIECES + 1 + g_arr.nfloat;
}

/* MODERN-44: frame rectangle d through region t alone (pwl_regions' order) into out[0]: the count (0 or 1), -1 when
 * the arrangement is not active or t is no region */
static int hole_holds(const PresentRect *d);   /* DISPLAY-69 (after pwl_hole_frame_rects) */

static int region_to_canvas(int t, const PresentRect *d, PresentRect *out)
{
    PresentRect u;
    if (!g_arr.active || g_arr.paused || t < 0 || t >= PWL_PIECES + 1 + g_arr.nfloat) {
        return -1;
    }
    memset(&u, 0, sizeof u);
    if (t == PWL_M && hole_holds(d)) {
        return 0;                                 /* DISPLAY-69 (hole_holds) */
    }
    if (t < PWL_PIECES + 1) {
        dmg_piece(&g_arr, t, d, &u);
    } else if (r_and(&u, d, &g_arr.f[t - PWL_PIECES - 1].src)) {
        u = r_move(&u, g_arr.f[t - PWL_PIECES - 1].dx, g_arr.f[t - PWL_PIECES - 1].dy);
    }
    if (r_empty(&u)) {
        return 0;
    }
    out[0] = u;
    return 1;
}

int pwl_frame_list(PresentRect *out, int max)
{
    int i;
    if (g_fln < 0 || g_fln > max) {
        return -1;
    }
    for (i = 0; i < g_fln; i++) {
        out[i] = g_fl[i];
    }
    return g_fln;
}

int pwl_frame_own(PresentRect *out)
{
    if (!g_own_ok) {
        return 0;
    }
    *out = g_own;
    return 1;
}

const PresentFrame *pwl_frame(const PresentFrame *src, PresentRect *dmg)
{
    PresentRect r;
    PresentRect own;
    PresentRect whole;
    PresentRect pp[PWL_PARTS_MAX];
    int pt[PWL_PARTS_MAX];
    int np = g_fppn;
    int np_in = g_fppn;                         /* PERF-68 (step 4): MODERN-43's parts given (a cover: none) */
    int ncv = g_cvin;
    PresentRect dcv;                            /* PERF-68 (step 4): the frame's damage (clipped) */
    int k;
    int i;
    g_own_ok = 0;
    g_fln = -1;                                 /* MODERN-43 */
    g_fppn = -1;                                /* MODERN-43: the parts given are this call's alone */
    g_cvin = -1;                                /* PERF-68 (step 4): the cover too */
    g_cln = -1;
    memset(&dcv, 0, sizeof dcv);
    for (i = 0; i < np; i++) {
        pp[i] = g_fpp[i];
        pt[i] = g_fpt[i];                       /* MODERN-44 */
    }
    if (!shows_for(src)) {
        g_showing = 0;
        return src;
    }
    size_canvas();
    if (!g_showing || src != g_src) {
        g_full = 1;
    }
    whole.l = 0;
    whole.t = 0;
    whole.r = g_cv.w;
    whole.b = g_cv.h;
    memset(&r, 0, sizeof r);
    {
        /* extension WLM: M taken again (also where a window covers the client) damages the map piece */
        PresentRect md;
        if (pmap_client_mirror_damage(&md) && !g_full && !g_sc.dos) {
            dmg_piece(&g_arr, PWL_M, &md, &g_dmg);
        }
    }
    m_pal_damage(!g_full);                      /* MODERN-43: M's covered pixels in the new colours */
    own = g_dmg;
    if (g_full) {
        r = whole;
    } else {
        /* MODERN-43: the damage listed, each rectangle composed by itself: the own damage, then the frame's damage
         * through each piece and float (pwl_frame_to_canvas), part by part when the parts given hold it (a unit's
         * blink on the map and the World Map's dot: two small rectangles, not the box around both) */
        PresentRect d = *dmg;
        PresentRect cr[PWL_PIECES + 1 + PWL_FLOATS];
        PresentRect pb;
        int n = 0;
        int j;
        r = g_dmg;
        (void)r_and(&own, &own, &whole);
        n = pwl_list_add(g_fl, n, PWL_LIST_MAX, &own);
        present_rect_clip(&d, src->w, src->h);
        dcv = d;
        memset(&pb, 0, sizeof pb);
        for (j = 0; j < np; j++) {
            r_unite(&pb, &pp[j]);
        }
        if (np < 0 || d.l < pb.l || d.t < pb.t || d.r > pb.r || d.b > pb.b) {
            pp[0] = d;                          /* the frame's damage whole */
            pt[0] = -1;
            np = 1;
        }
        for (j = 0; j < np && !r_empty(&d); j++) {
            PresentRect q;
            int nc;
            if (!r_and(&q, &pp[j], &d)) {
                continue;
            }
            nc = pt[j] >= 0 ? region_to_canvas(pt[j], &q, cr)   /* MODERN-44: its region alone */
                            : pwl_frame_to_canvas(&q, cr, PWL_PIECES + 1 + PWL_FLOATS);
            if (nc < 0) {
                /* (not expected while the canvas shows) the frame's damage as before, not listed */
                for (k = 0; k < PWL_PIECES + 1; k++) {
                    dmg_piece(&g_arr, k, &d, &r);
                }
                for (i = 0; i < g_arr.nfloat; i++) {
                    PresentRect s;
                    if (r_and(&s, &d, &g_arr.f[i].src)) {
                        PresentRect m = r_move(&s, g_arr.f[i].dx, g_arr.f[i].dy);
                        r_unite(&r, &m);
                    }
                }
                n = -1;
                break;
            }
            for (k = 0; k < nc; k++) {
                if (r_and(&cr[k], &cr[k], &whole)) {
                    r_unite(&r, &cr[k]);
                    n = pwl_list_add(g_fl, n, PWL_LIST_MAX, &cr[k]);
                }
            }
        }
        (void)r_and(&r, &r, &whole);
        g_fln = n;
    }
    if (ncv >= 0 && !g_full && np_in < 0 && g_fln >= 0 && !g_sc.snes &&
        (g_cln = cover_build(g_cvi, ncv, &dcv, &own, &whole)) >= 0) {
        for (i = 0; i < g_cln; i++) {
            compose(&g_cv, src, &g_arr, &g_sc, &g_cl[i]);   /* PERF-68 (step 4) */
        }
    } else if (g_fln >= 0) {
        for (i = 0; i < g_fln; i++) {
            compose(&g_cv, src, &g_arr, &g_sc, &g_fl[i]);   /* MODERN-43 */
        }
    } else if (!r_empty(&r)) {
        compose(&g_cv, src, &g_arr, &g_sc, &r);
    }
    g_own = g_full ? whole : own;               /* MODERN-43: pwl_frame_own */
    g_own_ok = 1;
    g_full = 0;
    memset(&g_dmg, 0, sizeof g_dmg);
    g_src = src;
    g_showing = 1;
    g_shows++;
    *dmg = r;
    memset(&g_cv.damage, 0, sizeof g_cv.damage);
    return &g_cv;
}

const PresentFrame *pwl_peek(const PresentFrame *src)
{
    if (!shows_for(src)) {
        g_showing = 0;
        return src;
    }
    size_canvas();
    g_showing = 1;
    return &g_cv;
}

int pwl_pending(void)
{
    return g_on && (g_read_due || (g_arr.active && (g_full || !r_empty(&g_dmg))) || (g_showing && !g_arr.active) ||
                    (g_showing && g_arr.paused));
}

int pwl_showing(void)
{
    return g_showing;
}

int pwl_geo_active(void)
{
    return g_on && g_sc_set && g_arr.active && !g_arr.paused;
}

const PwlArr *pwl_arr(void)
{
    return &g_arr;
}

const PwlScene *pwl_scene(void)
{
    return &g_sc;
}

/* ---- the inverse map (BRIEF-wl.md 9) ----------------------------------------------------------------------- */
static int32_t clampi(int32_t v, int32_t lo, int32_t hi)
{
    return v < lo ? lo : (v > hi ? hi : v);
}

/* 1 when frame point (fx, fy) lies in piece k's visible parts */
static int piece_shows(int k, int32_t fx, int32_t fy)
{
    const PwlWin *w = &g_sc.win[k < PWL_PIECES ? k : PWL_M];
    int i;
    if (k == PWL_B) {
        return bar_vis(&g_sc, fx, fy);            /* extension WL2: the bar piece */
    }
    if (w->nvis < 0 && r_has(&w->cr, fx, fy)) {
        return 1;
    }
    for (i = 0; i < w->nvis; i++) {
        if (r_has(&w->vis[i], fx, fy)) {
            return 1;
        }
    }
    return 0;
}

/* DISPLAY-69 (N): over a bar factor above 1 the menu popups stand elsewhere on the canvas than over the frame points
 * they cover: a frame point (*fx, *fy) a piece's translation gave inside a menu popup's frame rectangle (not the popup's
 * own point) moved just beside it, so that the menu loop does not take it for the popup */
static void bar_ghost(const PwlArr *a, int32_t *fx, int32_t *fy)
{
    int i;
    int k;
    if (a->bar_n <= 1) {
        return;
    }
    for (k = 0; k < 2; k++) {
        for (i = 0; i < a->nfloat; i++) {
            const PresentRect *s = &a->f[i].src;
            if (a->f[i].anchor == PWL_B && r_has(s, *fx, *fy)) {
                *fx = s->l > 0 ? s->l - 1 : s->r;
            }
        }
    }
    (void)fy;
}

int pwl_point(int32_t cx, int32_t cy, int part_in, int32_t *fx, int32_t *fy, int *part)
{
    const PwlArr *a = &g_arr;
    int32_t best = -1;
    int bk = -1;
    int i;
    int k;
    if (part != NULL) {
        *part = -1;
    }
    if (a->bar_n > 1 && (part_in == PWL_PART_BAR || (part_in >= PWL_PIECES && part_in < PWL_PIECES + a->nfloat &&
                                                     a->f[part_in - PWL_PIECES].anchor == PWL_B))) {
        /* DISPLAY-69 (N): a press on the bar or a menu popup drags between them (the menu loop tracks both) */
        for (i = a->nfloat - 1; i >= 0; i--) {
            PresentRect c = r_move(&a->f[i].src, a->f[i].dx, a->f[i].dy);
            if (a->f[i].anchor == PWL_B && r_has(&c, cx, cy)) {
                *fx = cx - a->f[i].dx;
                *fy = cy - a->f[i].dy;
                if (part != NULL) {
                    *part = PWL_PIECES + i;
                }
                return 1;
            }
        }
        if (r_has(&a->p[PWL_B].src, cx - a->p[PWL_B].dx, cy - a->p[PWL_B].dy)) {
            part_in = PWL_PART_BAR;
        } else {
            cv_to_frame(a, PWL_B, cx, cy, fx, fy);
            *fx = clampi(*fx, 0, g_sc.fw - 1);
            *fy = clampi(*fy, 0, g_sc.fh - 1);
            bar_ghost(a, fx, fy);
            if (part != NULL) {
                *part = part_in;
            }
            return 1;
        }
    }
    if ((part_in >= 0 && part_in < PWL_PIECES + a->nfloat && (part_in >= PWL_PIECES || a->p[part_in].on)) ||
        (part_in == PWL_PART_BAR && a->p[PWL_B].on)) {
        if (part_in < PWL_PIECES || part_in == PWL_PART_BAR) {
            cv_to_frame(a, part_in < PWL_PIECES ? part_in : PWL_B, cx, cy, fx, fy);   /* extension WL2 */
        } else {
            *fx = cx - a->f[part_in - PWL_PIECES].dx;
            *fy = cy - a->f[part_in - PWL_PIECES].dy;
        }
        *fx = clampi(*fx, 0, g_sc.fw - 1);
        *fy = clampi(*fy, 0, g_sc.fh - 1);
        if (part != NULL) {
            *part = part_in;
        }
        return 1;
    }
    for (i = a->nfloat - 1; i >= 0; i--) {
        PresentRect c = r_move(&a->f[i].src, a->f[i].dx, a->f[i].dy);
        if (r_has(&c, cx, cy)) {
            *fx = cx - a->f[i].dx;
            *fy = cy - a->f[i].dy;
            if (part != NULL) {
                *part = PWL_PIECES + i;
            }
            return 1;
        }
    }
    for (k = 0; k < PWL_PIECES + 1; k++) {
        PresentRect c;
        if (!a->p[k].on) {
            continue;
        }
        c = piece_cv(a, k);                       /* extension WL2: the bar piece, S's rows */
        if (r_has(&c, cx, cy)) {
            cv_to_frame(a, k, cx, cy, fx, fy);
            bar_ghost(a, fx, fy);                  /* DISPLAY-69 (N) */
            if (piece_shows(k, *fx, *fy)) {
                if (part != NULL) {
                    *part = k == PWL_B ? PWL_PART_BAR : k;
                }
                return 1;
            }
            return 0;                          /* a black part of the piece (covered, or beside the client) */
        }
    }
    /* elsewhere: the nearest pixel of the nearest piece */
    for (k = 0; k < PWL_PIECES + 1; k++) {
        PresentRect c;
        int32_t nx;
        int32_t ny;
        int32_t d;
        if (!a->p[k].on) {
            continue;
        }
        c = piece_cv(a, k);
        nx = clampi(cx, c.l, c.r - 1);
        ny = clampi(cy, c.t, c.b - 1);
        d = (nx > cx ? nx - cx : cx - nx) + (ny > cy ? ny - cy : cy - ny);
        if (best < 0 || d < best) {
            best = d;
            bk = k;
            cv_to_frame(a, k, nx, ny, fx, fy);
        }
    }
    if (bk < 0) {
        *fx = clampi(cx, 0, g_sc.fw > 0 ? g_sc.fw - 1 : 0);
        *fy = clampi(cy, 0, g_sc.fh > 0 ? g_sc.fh - 1 : 0);
    }
    return 0;
}

int pwl_map_offset(int32_t *dx, int32_t *dy)
{
    if (!pwl_geo_active()) {
        *dx = 0;
        *dy = 0;
        return 0;
    }
    *dx = g_arr.p[PWL_M].dx;
    *dy = g_arr.p[PWL_M].dy;
    return 1;
}

/* ---- DISPLAY-69 (wl.h): the map piece's covered client, for the Modern compose's hole pass ---------------------- */
/* the Windows graphics' map piece with a covered part: the arrangement made, not the DOS or SNES graphics (their
 * covered parts are their own frames' or the SNES mirror's, put_mirror) */
static int hole_scene(void)
{
    return pwl_geo_active() && !g_sc.dos && !g_sc.snes && g_arr.p[PWL_M].on && g_sc.win[PWL_M].nvis >= 0;
}

static PresentRect hole_r(int32_t l, int32_t t, int32_t r, int32_t b)
{
    PresentRect o;
    o.l = l;
    o.t = t;
    o.r = r;
    o.b = b;
    return o;
}

/* r[0 .. n) (disjoint) less rectangle c, each rectangle c meets cut into its parts above, below, left and right of c
 * (disjoint again); the count, -1 when more than max */
static int hole_less(PresentRect *r, int n, int max, const PresentRect *c)
{
    PresentRect t[PWL_HOLE_MAX];
    PresentRect a;
    int m = 0;
    int i;
    for (i = 0; i < n; i++) {
        PresentRect p[4];
        int np = 0;
        int k;
        a = r[i];
        if (!(c->l < a.r && a.l < c->r && c->t < a.b && a.t < c->b)) {
            p[np++] = a;                          /* apart from c */
        } else {
            int32_t t0 = c->t > a.t ? c->t : a.t;
            int32_t b0 = c->b < a.b ? c->b : a.b;
            if (c->t > a.t) {
                p[np++] = hole_r(a.l, a.t, a.r, c->t);
            }
            if (c->b < a.b) {
                p[np++] = hole_r(a.l, c->b, a.r, a.b);
            }
            if (c->l > a.l) {
                p[np++] = hole_r(a.l, t0, c->l, b0);
            }
            if (c->r < a.r) {
                p[np++] = hole_r(c->r, t0, a.r, b0);
            }
        }
        for (k = 0; k < np; k++) {
            if (m == max || m == PWL_HOLE_MAX) {
                return -1;
            }
            t[m++] = p[k];
        }
    }
    if (m > 0) {
        memcpy(r, t, (size_t)m * sizeof t[0]);
    }
    return m;
}

int pwl_hole_frame_rects(PresentRect *out, int max)
{
    const PwlWin *w = &g_sc.win[PWL_M];
    const PwlPiece *pm = &g_arr.p[PWL_M];
    PresentRect src;
    PresentRect v;
    int32_t ys[2 * PWL_RECTS + 2];
    int ny = 0;
    int n = 0;
    int i;
    int j;
    int b;
    if (!hole_scene() || max < 1) {
        return 0;
    }
    if (max > PWL_HOLE_MAX) {
        max = PWL_HOLE_MAX;
    }
    src = pm->src;                                /* the client within the frame (pwl_arrange) */
    if (r_empty(&src)) {
        return 0;
    }
    /* the bands: the rows between consecutive edges of the source and its visible rectangles (each visible rectangle
     * holds a band's rows wholly or none of them) */
    ys[ny++] = src.t;
    ys[ny++] = src.b;
    for (i = 0; i < w->nvis; i++) {
        if (r_and(&v, &w->vis[i], &src)) {
            ys[ny++] = v.t;
            ys[ny++] = v.b;
        }
    }
    for (i = 1; i < ny; i++) {
        int32_t y = ys[i];
        for (j = i; j > 0 && ys[j - 1] > y; j--) {
            ys[j] = ys[j - 1];
        }
        ys[j] = y;
    }
    for (b = 0; b + 1 < ny; b++) {
        int32_t y0 = ys[b];
        int32_t y1 = ys[b + 1];
        int32_t sl[PWL_RECTS];
        int32_t sr[PWL_RECTS];
        int ns = 0;
        int32_t x0;
        if (y1 <= y0) {
            continue;                             /* (an edge twice) */
        }
        /* the band's visible spans, sorted (put_mirror's per row) */
        for (i = 0; i < w->nvis; i++) {
            if (!r_and(&v, &w->vis[i], &src) || v.t > y0 || v.b < y1) {
                continue;
            }
            for (j = ns; j > 0 && sl[j - 1] > v.l; j--) {
                sl[j] = sl[j - 1];
                sr[j] = sr[j - 1];
            }
            sl[j] = v.l;
            sr[j] = v.r;
            ns++;
        }
        /* the gaps between them: a rectangle each, continued down when the band above had the same columns */
        x0 = src.l;
        for (i = 0; i <= ns && x0 < src.r; i++) {
            int32_t x1 = i < ns ? (sl[i] < src.r ? sl[i] : src.r) : src.r;
            if (x1 > x0) {
                for (j = 0; j < n && !(out[j].l == x0 && out[j].r == x1 && out[j].b == y0); j++) {
                }
                if (j < n) {
                    out[j].b = y1;
                } else if (n == max) {
                    return -1;
                } else {
                    out[n++] = hole_r(x0, y0, x1, y1);
                }
            }
            if (i < ns && sr[i] > x0) {
                x0 = sr[i];
            }
        }
    }
    /* less the floats' canvas rectangles over the piece (their frame place through M): the canvas shows the float
     * there (pwl_point's first), not the covered client (the column on the right: the popup over its own hole) */
    for (i = 0; i < g_arr.nfloat && n > 0; i++) {
        const PwlFloat *f = &g_arr.f[i];
        PresentRect c = r_move(&f->src, f->dx - pm->dx, f->dy - pm->dy);
        n = hole_less(out, n, max, &c);
    }
    return n;
}

int pwl_point_hole(int32_t cx, int32_t cy, int32_t *fx, int32_t *fy)
{
    const PwlArr *a = &g_arr;
    PresentRect c;
    int i;
    if (!hole_scene()) {
        return 0;
    }
    c = piece_cv(a, PWL_M);
    if (!r_has(&c, cx, cy)) {
        return 0;
    }
    for (i = 0; i < a->nfloat; i++) {
        PresentRect f = r_move(&a->f[i].src, a->f[i].dx, a->f[i].dy);
        if (r_has(&f, cx, cy)) {
            return 0;                             /* the float's pixel (pwl_point's first) */
        }
    }
    cv_to_frame(a, PWL_M, cx, cy, fx, fy);
    return !piece_shows(PWL_M, *fx, *fy);
}
/* ---- end of DISPLAY-69 ---- */

/* MODERN-42 (docs/modern-performance.md 21): pwl_frame's damage map (dmg_piece, the floats' moves) one rectangle per
 * piece and float instead of their union: every canvas point that pwl_point maps into frame rectangle d lies in one of
 * them (S's inserted rows, the bar's fill included).  Their count (the empty ones left out), -1 without an arrangement
 * or with max under PWL_PIECES + 1 + its floats */
/* DISPLAY-69 (the hole pass's cost): frame damage d meets the map piece only within its covered client the canvas
 * shows (pwl_hole_frame_rects).  The canvas shows pmap's M there (put_part: put_mirror; the frame's pixels only where
 * the client is visible), whose changes damage the piece by themselves (pwl_frame: pmap_client_mirror_damage), so
 * the frame's drawing there (a menu popup's highlight at its core place) changes nothing the canvas shows: the piece's
 * damage is left out (and with it the Modern compose's hole pass for it) */
static int hole_holds(const PresentRect *d)
{
    PresentRect h[PWL_HOLE_MAX];
    PresentRect s;
    int64_t in = 0;
    int n;
    int i;
    if (!r_and(&s, d, &g_arr.p[PWL_M].src)) {
        return 0;
    }
    n = pwl_hole_frame_rects(h, PWL_HOLE_MAX);
    for (i = 0; i < n; i++) {
        PresentRect v;
        if (r_and(&v, &s, &h[i])) {
            in += (int64_t)(v.r - v.l) * (v.b - v.t);   /* (the rectangles are disjoint) */
        }
    }
    return n > 0 && in == (int64_t)(s.r - s.l) * (s.b - s.t);
}

int pwl_frame_to_canvas(const PresentRect *d, PresentRect *out, int max)
{
    int n = 0;
    int k;
    int i;
    if (!g_arr.active || g_arr.paused || max < PWL_PIECES + 1 + g_arr.nfloat) {
        return -1;
    }
    for (k = 0; k < PWL_PIECES + 1; k++) {
        PresentRect u;
        if (k == PWL_M && hole_holds(d)) {
            continue;                             /* DISPLAY-69: the covered client shows M, not the frame */
        }
        memset(&u, 0, sizeof u);
        dmg_piece(&g_arr, k, d, &u);
        if (!r_empty(&u)) {
            out[n++] = u;
        }
    }
    for (i = 0; i < g_arr.nfloat; i++) {
        PresentRect s;
        if (r_and(&s, d, &g_arr.f[i].src)) {
            out[n++] = r_move(&s, g_arr.f[i].dx, g_arr.f[i].dy);
        }
    }
    return n;
}

int pwl_float_rects(PresentRect *out, int max)
{
    int n = 0;
    int i;
    if (!pwl_geo_active()) {
        return 0;
    }
    for (i = 0; i < g_arr.nfloat && n < max; i++) {
        out[n++] = r_move(&g_arr.f[i].src, g_arr.f[i].dx, g_arr.f[i].dy);
    }
    return n;
}

/* ---- the relation check and the counters ----------------------------------------------------------------- */
static int32_t g_chk_x = -1;              /* MODERN-43: pwl_check's first differing canvas pixel */
static int32_t g_chk_y = -1;

uint32_t pwl_check(const PresentFrame *canvas)
{
    PresentFrame ref;
    PresentRect whole;
    uint32_t bad = 0u;
    size_t i;
    size_t n;
    if (!g_showing || canvas != &g_cv || g_src == NULL || g_cv.px == NULL) {
        return 0u;
    }
    present_frame_init(&ref, g_cv.w, g_cv.h);
    whole.l = 0;
    whole.t = 0;
    whole.r = g_cv.w;
    whole.b = g_cv.h;
    g_m_full = 1;                               /* MODERN-42: the map piece's M converted whole, as before */
    compose(&ref, g_src, &g_arr, &g_sc, &whole);
    g_m_full = 0;
    n = (size_t)g_cv.w * (size_t)g_cv.h;
    g_chk_x = -1;
    g_chk_y = -1;
    for (i = 0; i < n; i++) {
        if (ref.px[i] != g_cv.px[i]) {
            if (bad == 0u) {
                g_chk_x = (int32_t)(i % (size_t)g_cv.w);   /* MODERN-43: the first one (pwl_check_first) */
                g_chk_y = (int32_t)(i / (size_t)g_cv.w);
            }
            bad++;
        }
    }
    present_frame_free(&ref);
    return bad;
}

void pwl_check_first(int32_t *x, int32_t *y)
{
    *x = g_chk_x;
    *y = g_chk_y;
}

void pwl_counts(uint32_t *shows, uint32_t *pauses, uint32_t *arranges)
{
    *shows = g_shows;
    *pauses = g_pauses;
    *arranges = g_arranges;
}
