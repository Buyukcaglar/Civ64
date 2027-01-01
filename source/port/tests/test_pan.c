/*
 * test_pan.c - MODERN-43 (the user's report of 2026-11-08: "I could not pan map at the beginning, there is a map pan
 * problem, cursor needs to be far right or left to pan map"; Modern, windowless play, 1:1, maximized on 2560 x 1528,
 * map zoom +1): the map layer's panning and its input mapping (present/map/pmap_zoom.c, pmap_input.c).
 *  - pan_copy: a game view of 75 columns (the user's 2400-pixel map client) at +1: after the game centres its view on
 *    a clicked square, the active-unit rule (pmap_follow_square, pmap_centre_unit) takes the unit's copy nearest to
 *    the view's centre, so a unit in the view's east part leaves the layer centred on the clicked square (it threw the
 *    layer to the view's west edge, 12 columns west of the click).
 *  - pan_hold: the game's own view request (pmap_centre_square, a click that pans) stands while the active unit stays
 *    on its square; the rule follows again when the unit moves, a different unit becomes active, a turn passes or the
 *    level changes.
 *  - pan_edges: the host -> virtual-screen mapping (pmap_layer_point) at the layer's four edges and one pixel beyond
 *    them, at +1, +2, -1 and -2, in the user's frame (1:1), the clamped point of a ring or pole pixel, and presses
 *    there.
 *  - pan_wl: the same on the windowless canvas (the map piece moved by M's translation, the World Map and Status
 *    column on its left): the layer's edges on the canvas, the column outside the layer, a press at each edge.
 * MODERN-44 (the audit of 2026-11-08, F7's verification list):
 *  - pan_wrap: every place of a 75-column view (left 0..79) and every column it shows: the follow rule and
 *    pmap_centre_unit give one origin for the unit's copies col - 80, col, col + 80, the unit inside the layer (with
 *    the margin where the view allows) and the layer inside the view; a unit across the date line (79 -> 80 -> 0 and
 *    back) without a jump; the unit's square compared wrapped by the hold.
 *  - pan_poles: clicks and units on the poles' rows: clamped inside the view, the unit inside the layer, the hold.
 *  - pan_wheel: the wheel's anchor stands at the unchanged unit's next input wait; the unit moving, a turn passing
 *    and a zoom by the keys show the unit again.
 *  - pan_world: input to world: a grid of host points over the layer at +1, +2, -1 and -2, views at the date line and
 *    at both poles: the core's click square (viewLeft + x / 32 wrapped, viewTop + y / 32) of pmap_layer_point's point
 *    is the world square the layer shows there; ring and pole points; the direction cursors' 32-pixel zone
 *    (UpdateMapMoveCursor 1208:1229) is 48 host pixels at +1 1:1.  No edge scrolling (the user, 2026-11-08).
 * The emulation is never read (pmap_test_map; pwl_test_scene).  Portable C (prompt 1).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../platform/w16/vm.h"
#include "../present/frame.h"
#include "../present/input.h"
#include "../present/map/pmap.h"
#include "../present/present.h"
#include "../present/wl.h"
#include "headless/host_headless.h"
#if CIV_OBSERVER
#include "../present/map/pmap_int.h"
#endif

static int g_checks;
static int g_fail;

#define CHECK(c, ...)                                                                              \
    do {                                                                                           \
        g_checks++;                                                                                \
        if (!(c)) {                                                                                \
            g_fail++;                                                                              \
            printf("FAIL line %d: ", __LINE__);                                                    \
            printf(__VA_ARGS__);                                                                   \
            printf("\n");                                                                          \
        }                                                                                          \
    } while (0)

#if CIV_OBSERVER
enum { T_MKL = 1 };

/* the user's frame: 2560 x 1530, the map client 2400 x 1490 at (160, 40) (75 x 46 squares), shown 1:1 */
enum { FW = 2560, FH = 1530, UCX = 160, UCY = 40, UCW = 2400, UCH = 1490 };

static uint32_t *g_vbuf;
static int32_t g_cw, g_ch;
static uint8_t *g_screen;
static uint8_t g_rgb[768];

static PmapMap map_of(int32_t cx, int32_t cy, int32_t cw, int32_t ch)
{
    PmapMap m;
    memset(&m, 0, sizeof m);
    m.hwnd = 0x1234u;
    m.shown = 1u;
    m.cx = cx;
    m.cy = cy;
    m.cw = cw;
    m.ch = ch;
    m.nvis = 1;
    m.vis[0].l = cx;
    m.vis[0].t = cy;
    m.vis[0].r = cx + cw;
    m.vis[0].b = cy + ch;
    return m;
}

static PmapView view_of(int32_t xv, int32_t yv, int32_t cw, int32_t ch)
{
    PmapView v;
    memset(&v, 0, sizeof v);
    v.xv = xv;
    v.yv = yv;
    v.cw = cw;
    v.ch = ch;
    v.cols = cw / 32;
    v.rows = ch / 32;
    v.hwnd = 0x1234u;
    v.gen = 1u;
    return v;
}

static int overlay(void)
{
    PresentRect d;
    memset(&d, 0, sizeof d);
    pmap_overlay(g_vbuf, g_cw, g_ch, &d);
    return pmap_active();
}

/* unit ZF: the sizes these tests were written for, half, three quarters, one and a half and double (-2, -1, 1, 2), as
 * the levels they are now; 3 and -3: past the last ones */
static int lv(int size)
{
    static const int l[7] = {PMAP_ZOOM_OUT - 1, PMAP_ZOOM_OUT, PMAP_ZOOM_3_4, 0, PMAP_ZOOM_3_2, PMAP_ZOOM_IN,
                             PMAP_ZOOM_IN + 1};
    return l[size + 3];
}

static int zoom(int level)
{
    const char *why = "";
    int r = pmap_request_zoom(lv(level), 0, 0, 0, &why);
    (void)overlay();
    return r;
}

/* a fresh presentation of the user's frame (1:1 on a FW x FH view) with map window m and view v */
static void setup(const PmapMap *m, const PmapView *v)
{
    int i;
    present_reset();
    pmap_reset();
    pmap_test_smmap(NULL);
    pmap_test_map(m, v, -1);
    pmap_test_m_origin(v->xv, v->yv);           /* MODERN-44: M drawn for the view (complete) */
    present_set_options(PRESENT_INTEGER, PRESENT_NEAREST, PRESENT_SQUARE);
    free(g_vbuf);
    g_vbuf = (uint32_t *)calloc((size_t)FW * (size_t)FH, sizeof(uint32_t));
    g_cw = FW;
    g_ch = FH;
    present_set_view(g_vbuf, FW, FH);
    if (g_screen == NULL) {
        g_screen = (uint8_t *)calloc((size_t)FW * (size_t)FH, 1);
    }
    for (i = 0; i < 768; i++) {
        g_rgb[i] = (uint8_t)(i * 7);
    }
    present_core(g_screen, FW, FH, g_rgb, 0, 0, FW, FH);
}

/* the game's view centred on square (col, row) as CenterMapViewOn sets it (left = col - cols / 2, the east-west
 * wrap; the rows as given): the view snapshot's origin */
static void game_view_on(int32_t col, int32_t top)
{
    int32_t left = ((col - pmap_g.view.cols / 2) % 80 + 80) % 80;
    pmap_g.view.xv = 32 * left;
    pmap_g.view.yv = 32 * top;
    pmap_g.view.gen++;
    pmap_test_m_origin(pmap_g.view.xv, pmap_g.view.yv);   /* MODERN-44: the game's redraw: M complete */
}

/* the world pixel at the layer's host centre (the user's eye) less square (col, row)'s centre, x across the date line */
static int64_t sq_off_x(int32_t col)
{
    const PmapGeo *g = &pmap_g.geo;
    int64_t d = pmap_geo_x(g, (g->rc.l + g->rc.r) / 2) - (32 * (int64_t)col + 16);
    d %= 2560;
    return d >= 1280 ? d - 2560 : (d < -1280 ? d + 2560 : d);
}

static int64_t sq_off_y(int32_t row)
{
    const PmapGeo *g = &pmap_g.geo;
    return pmap_geo_y(g, (g->rc.t + g->rc.b) / 2) - (32 * (int64_t)row + 16);
}

/* square (col, row) shown with the one-square margin (the follow rule's aim), its copy nearest to the layer */
static int shown(int32_t col, int32_t row)
{
    const PmapGeo *g = &pmap_g.geo;
    int64_t x = 32 * (int64_t)col;
    int64_t mid = (int64_t)g->xo + g->wl / 2;
    int64_t y = 32 * (int64_t)row;
    while (x < mid - 1280) {
        x += 2560;
    }
    while (x >= mid + 1280) {
        x -= 2560;
    }
    return x - 32 >= g->xo && x + 64 <= (int64_t)g->xo + g->wl && y - 32 >= g->yo && y + 64 <= (int64_t)g->yo + g->hl;
}

/* ---- the copy nearest to the view's centre ------------------------------------------------------------------- */
static void pan_copy(void)
{
    PmapMap m = map_of(UCX, UCY, UCW, UCH);
    PmapView v = view_of(1952, 0, UCW, UCH);      /* columns 61..80 and 0..55 (the user's view at the load) */
    const PmapGeo *g = &pmap_g.geo;
    int32_t c;
    int bad = 0;
    setup(&m, &v);
    CHECK(zoom(1) == 0 && overlay() && pmap_level() == lv(1) && g->wl == 1600 && g->hl == 994 && g->xo == 1952 + 400,
          "+1 at 1:1 on the user's 2400-pixel client: 50 of the view's 75 columns, centred (wl %d hl %d xo %d)",
          (int)g->wl, (int)g->hl, (int)g->xo);
    /* the player clicks square c (the game centres its view there, the layer on it), then the active unit's input
     * wait: the unit 3..20 columns east of the click (in the view's east part, 1280 or more pixels east of its west
     * edge for 3 and more) */
    for (c = 0; c < 80 && bad < 3; c += 7) {
        int32_t d;
        for (d = -20; d <= 20; d++) {
            int32_t u = ((c + d) % 80 + 80) % 80;
            game_view_on(c, 1);
            (void)pmap_centre_square(c, 20);
            pmap_g.n_turns++;                   /* the follow rule unheld (another turn) */
            pmap_follow_square(u, 20);
            if (sq_off_x(c) != 0 || g->xo < pmap_g.view.xv || g->xo + g->wl > pmap_g.view.xv + UCW) {
                bad++;
                printf("  click %d unit %d: off %lld xo %d view %d\n", (int)c, (int)u, (long long)sq_off_x(c),
                       (int)g->xo, (int)pmap_g.view.xv);
            }
            if (pmap_centre_unit(u, 20) != 0 || sq_off_x(c) != 0) {
                bad++;
                printf("  click %d unit %d: centre_unit moved (off %lld)\n", (int)c, (int)u,
                       (long long)sq_off_x(c));
            }
        }
    }
    CHECK(bad == 0, "a click's square stays at the layer's centre when the active unit lies within 20 columns of it, "
          "either side, at any place of the world (the unit's copy nearest to the view's centre)");
    /* the user's case in the video (video 9.1 s: a click at the centre, the unit east of it; the layer went 12 columns
     * west): the click on square 40 with the unit on square 46 */
    game_view_on(40, 1);
    (void)pmap_centre_square(40, 20);
    pmap_g.n_turns++;
    pmap_follow_square(46, 20);
    CHECK(sq_off_x(40) == 0 && sq_off_y(20) == 0 && g->xo != pmap_g.view.xv && shown(46, 20),
          "the click on square 40, the unit 6 columns east: centred on 40, not thrown to the view's west edge "
          "(xo %d, view %d)", (int)g->xo, (int)pmap_g.view.xv);
    /* a unit beyond the layer east: the least pan shows it at the east edge (one square inside), still in the view */
    pmap_g.n_turns++;
    pmap_follow_square(40 + 30, 20);
    CHECK(shown(70, 20) && g->xo + g->wl == 32 * 70 + 64 && g->xo >= pmap_g.view.xv,
          "a unit 30 columns east: the least pan east (xo %d)", (int)g->xo);
    pmap_g.n_turns++;
    pmap_follow_square(40 - 30, 20);
    CHECK(shown(10, 20) && g->xo == 32 * 10 - 32, "a unit 30 columns west: the least pan west (xo %d)", (int)g->xo);
    present_reset();
    pmap_reset();
}

/* ---- the game's view request stands while the unit stays --------------------------------------------------- */
static void pan_hold(void)
{
    PmapMap m = map_of(UCX, UCY, UCW, UCH);
    PmapView v = view_of(1952, 0, UCW, UCH);
    const PmapGeo *g = &pmap_g.geo;
    int32_t xo;
    setup(&m, &v);
    CHECK(zoom(1) == 0 && overlay(), "+1");
    /* the active unit (square 30, row 20) waits for input: the layer shows it */
    pmap_follow_square(30, 20);
    CHECK(shown(30, 20), "the unit's input wait: shown");
    /* the player clicks square 0, 30 columns west of the unit: the game centres its view there, the layer on it */
    game_view_on(0, 4);
    CHECK(pmap_centre_square(0, 20) == 1 && sq_off_x(0) == 0 && sq_off_y(20) == 0 && !shown(30, 20),
          "the click 30 columns west: the layer centred on it, the unit out of the layer");
    /* the unit's next input wait (it has not moved): the pan stands (it was pulled back to show the unit) */
    pmap_follow_square(30, 20);
    CHECK(sq_off_x(0) == 0 && sq_off_y(20) == 0, "the unit's next input wait: the pan stands (off %lld, %lld)",
          (long long)sq_off_x(0), (long long)sq_off_y(20));
    pmap_follow_square(30, 20);
    CHECK(sq_off_x(0) == 0, "and the one after");
    /* another click (square 60, the unit 30 columns west of it, in the game's view): the new request stands as well */
    game_view_on(60, 4);
    (void)pmap_centre_square(60, 30);
    pmap_follow_square(30, 20);
    CHECK(sq_off_x(60) == 0 && sq_off_y(30) == 0 && !shown(30, 20), "a second pan stands (off %lld, %lld)",
          (long long)sq_off_x(60), (long long)sq_off_y(30));
    /* the unit moves (AnimateUnitMove follows its two squares): the layer shows it again */
    pmap_follow_square(31, 20);
    CHECK(shown(31, 20), "the unit moved: the layer follows it");
    xo = g->xo;
    pmap_follow_square(31, 20);
    CHECK(g->xo == xo && shown(31, 20), "its input wait: unchanged");
    /* a pan, then a different unit becomes active where the layer would have to pan: shown (pmap_centre_unit) */
    game_view_on(0, 4);
    (void)pmap_centre_square(0, 20);
    CHECK(!shown(24, 25) && pmap_centre_unit(24, 25) == 1 && shown(24, 25), "a different unit off the layer: shown");
    pmap_follow_square(24, 25);
    CHECK(shown(24, 25), "and followed");
    /* a pan, then a different unit on the square of the last follow: the rule again (centre_unit ends the hold) */
    game_view_on(0, 4);
    (void)pmap_centre_square(0, 20);
    pmap_follow_square(24, 25);
    CHECK(sq_off_x(0) == 0 && !shown(24, 25), "the pan stands in its turn");
    CHECK(pmap_centre_unit(24, 25) == 1 && shown(24, 25), "a different unit on the followed square: shown");
    /* a pan, then a turn passes: the rule again */
    game_view_on(0, 4);
    (void)pmap_centre_square(0, 20);
    pmap_follow_square(24, 25);
    CHECK(sq_off_x(0) == 0 && !shown(24, 25), "the pan stands in its turn");
    pmap_g.n_turns++;
    pmap_follow_square(24, 25);
    CHECK(shown(24, 25), "a turn later: the unit shown again");
    /* a pan, then another level: the rule again */
    game_view_on(0, 4);
    (void)pmap_centre_square(0, 20);
    CHECK(zoom(2) == 0 && overlay() && pmap_level() == lv(2), "+2");
    pmap_follow_square(24, 25);
    CHECK(shown(24, 25), "at another level: the unit shown");
    /* level 0: nothing moves, nothing held */
    CHECK(zoom(0) == 0 && !pmap_active(), "level 0");
    xo = g->xo;
    pmap_follow_square(60, 25);
    CHECK(g->xo == xo, "level 0: the rule does nothing (zoom 0 unchanged)");
    present_reset();
    pmap_reset();
}

/* ---- the input mapping at the layer's edges ------------------------------------------------------------------ */
/* what pmap_layer_point must give for host point (hx, hy): the client point of the world pixel shown, clamped into
 * the view (D 12.1); kind by the view, the ring and the poles; 1 when (p, ret) agrees */
static int edge_ok(int32_t hx, int32_t hy, const PmapMap *m, int on_layer, const char *what)
{
    const PmapGeo *g = &pmap_g.geo;
    const PmapView *v = &pmap_g.view;
    PmapPt p;
    int64_t x = pmap_geo_x(g, hx);
    int64_t y = pmap_geo_y(g, hy);
    int in = x >= v->xv && x < (int64_t)v->xv + v->cw && y >= v->yv && y < (int64_t)v->yv + v->ch;
    int64_t cx = x < v->xv ? v->xv : (x >= (int64_t)v->xv + v->cw ? (int64_t)v->xv + v->cw - 1 : x);
    int64_t cy = y < v->yv ? v->yv : (y >= (int64_t)v->yv + v->ch ? (int64_t)v->yv + v->ch - 1 : y);
    int kind = !on_layer ? PMAP_PT_NONE : in ? PMAP_PT_VIEW : (y < 0 || y >= 1600) ? PMAP_PT_POLE : PMAP_PT_RING;
    int r = pmap_layer_point(hx, hy, &p);
    int ok = r == on_layer && p.kind == kind && p.sx == m->cx + (cx - v->xv) && p.sy == m->cy + (cy - v->yv);
    if (!ok) {
        printf("  %s (%d, %d): ret %d kind %d point (%d, %d); want %d %d (%lld, %lld)\n", what, (int)hx, (int)hy, r,
               p.kind, (int)p.sx, (int)p.sy, on_layer, kind, (long long)(m->cx + (cx - v->xv)),
               (long long)(m->cy + (cy - v->yv)));
    }
    return ok;
}

/* the four edges of the layer's clip box and one host pixel beyond each (beyond: off the layer, the same clamped
 * point); ret 1 when all agree */
static int edges(const PmapMap *m, int beyond_on_image)
{
    const PresentRect *b = &pmap_g.box;
    int32_t mx = (b->l + b->r) / 2;
    int32_t my = (b->t + b->b) / 2;
    int ok = 1;
    ok = edge_ok(b->l, my, m, 1, "west edge") && ok;
    ok = edge_ok(b->r - 1, my, m, 1, "east edge") && ok;
    ok = edge_ok(mx, b->t, m, 1, "north edge") && ok;
    ok = edge_ok(mx, b->b - 1, m, 1, "south edge") && ok;
    ok = edge_ok(b->l, b->t, m, 1, "north-west corner") && ok;
    ok = edge_ok(b->r - 1, b->b - 1, m, 1, "south-east corner") && ok;
    ok = edge_ok(mx, my, m, 1, "centre") && ok;
    if (beyond_on_image) {
        ok = edge_ok(b->l - 1, my, m, 0, "beyond the west edge") && ok;
    }
    return ok;
}

/* a press and release at host (hx, hy) on the layer: frame 3 at pmap_layer_point's point */
static int press_ok(int32_t hx, int32_t hy)
{
    PmapPt p;
    PiOut o;
    int ok;
    (void)pmap_layer_point(hx, hy, &p);
    pi_arrive_mouse(HOST_EV_LBUTTONDOWN, hx, hy, T_MKL, &o);
    ok = p.kind == PMAP_PT_VIEW && o.n == 1 && o.ev[0].frame == PI_FRAME_LAYER && o.ev[0].x == p.sx &&
         o.ev[0].y == p.sy;
    pi_arrive_mouse(HOST_EV_LBUTTONUP, hx, hy, 0, &o);
    return ok && o.n == 1 && o.ev[0].x == p.sx && o.ev[0].y == p.sy;
}

static void pan_edges(void)
{
    static const int levels[4] = {1, 2, -1, -2};
    PmapMap m = map_of(UCX, UCY, UCW, UCH);
    PmapView v = view_of(1952, 0, UCW, UCH);
    const PmapGeo *g = &pmap_g.geo;
    int i;
    for (i = 0; i < 4; i++) {
        setup(&m, &v);
        CHECK(zoom(levels[i]) == 0 && overlay() && pmap_level() == lv(levels[i]), "level %d", levels[i]);
        CHECK(edges(&m, 1), "level %d: the layer's edges map to the client points of the world pixels shown, the "
              "ring and poles to the view's nearest point, one pixel beyond to none", levels[i]);
        if (levels[i] > 0) {
            /* in: the layer lies inside the view, its edges are the view's own pixels (never ring) */
            CHECK(pmap_layer_point(g->rc.l, (g->rc.t + g->rc.b) / 2, &(PmapPt){0}) &&
                      press_ok(pmap_g.box.l, (pmap_g.box.t + pmap_g.box.b) / 2) &&
                      press_ok(pmap_g.box.r - 1, (pmap_g.box.t + pmap_g.box.b) / 2) &&
                      press_ok((pmap_g.box.l + pmap_g.box.r) / 2, pmap_g.box.t) &&
                      press_ok((pmap_g.box.l + pmap_g.box.r) / 2, pmap_g.box.b - 1),
                  "level %d: a press at each edge: frame 3 at its point", levels[i]);
            /* after a click's pan near the date line the edges still map exactly */
            game_view_on(2, 1);
            (void)pmap_centre_square(2, 20);
            (void)overlay();                    /* MODERN-44: published (the mapping is the picture's) */
            CHECK(edges(&m, 1), "level %d: the edges after a pan across the date line", levels[i]);
        }
    }
    /* level 0 unchanged: no layer, nothing mapped by it */
    setup(&m, &v);
    {
        PmapPt p;
        CHECK(zoom(0) == 0 && !pmap_active() && !pmap_layer_point(UCX + 5, UCY + 5, &p) && p.kind == PMAP_PT_NONE,
              "level 0: the layer maps nothing (the frame's own mapping applies)");
    }
    present_reset();
    pmap_reset();
}

/* ---- the windowless canvas ----------------------------------------------------------------------------------- */
static void pan_wl(void)
{
    static PwlScene s;
    static const int levels[4] = {1, 2, -1, -2};
    PmapMap m = map_of(UCX, UCY, UCW, UCH);
    PmapView v = view_of(1952, 0, UCW, UCH);
    const PmapGeo *g = &pmap_g.geo;
    int32_t dx = 0;
    int32_t dy = 0;
    int i;
    for (i = 0; i < 4; i++) {
        int k;
        setup(&m, &v);
        memset(&s, 0, sizeof s);
        s.fw = FW;
        s.fh = FH;
        s.win[PWL_M].ok = 1u;
        s.win[PWL_M].hwnd = m.hwnd;
        s.win[PWL_M].wr = (PresentRect){UCX - 3, 0, UCX + UCW, UCY + UCH};
        s.win[PWL_M].cr = (PresentRect){UCX, UCY, UCX + UCW, UCY + UCH};
        s.win[PWL_M].nvis = 1;
        s.win[PWL_M].vis[0] = s.win[PWL_M].cr;
        for (k = PWL_W; k <= PWL_S; k++) {
            PwlWin *w = &s.win[k];
            w->ok = 1u;
            w->hwnd = (uint16_t)(k + 1);
            w->wr = k == PWL_W ? (PresentRect){0, 0, UCX - 3, 127} : (PresentRect){0, 126, UCX - 3, 458};
            w->cr = k == PWL_W ? (PresentRect){3, 22, UCX - 6, 124} : (PresentRect){3, 148, UCX - 6, 455};
            w->nvis = 1;
            w->vis[0] = w->cr;
        }
        s.bar = (PresentRect){UCX, 22, UCX + UCW, UCY};
        s.nbarvis = 1;
        s.barvis[0] = s.bar;
        pwl_test_scene(&s);
        CHECK(present_set_windowless(1) == 1, "windowless play on");
        present_core(g_screen, FW, FH, g_rgb, 0, 0, FW, FH);
        CHECK(pwl_geo_active() && pwl_map_offset(&dx, &dy), "the canvas arranged (M's translation %d, %d)", (int)dx,
              (int)dy);
        CHECK(zoom(levels[i]) == 0 && overlay() && pmap_level() == lv(levels[i]), "windowless: level %d", levels[i]);
        CHECK(g->client.l == UCX + dx && g->client.t == UCY + dy && g->rc.l == pmap_g.box.l &&
                  pmap_g.box.r == g->rc.r && pmap_g.box.t == g->rc.t && pmap_g.box.b == g->rc.b,
              "windowless: level %d: the layer covers the map piece's place on the canvas (client %d, %d; rc %d..%d "
              "x %d..%d; box %d..%d x %d..%d)", levels[i], (int)g->client.l, (int)g->client.t, (int)g->rc.l,
              (int)g->rc.r, (int)g->rc.t, (int)g->rc.b, (int)pmap_g.box.l, (int)pmap_g.box.r, (int)pmap_g.box.t,
              (int)pmap_g.box.b);
        CHECK(edges(&m, 1), "windowless: level %d: the edges on the canvas map to the core's client points",
              levels[i]);
        CHECK(!pmap_hit(pmap_g.box.l - 1, (pmap_g.box.t + pmap_g.box.b) / 2) &&
                  pmap_hit(pmap_g.box.l, (pmap_g.box.t + pmap_g.box.b) / 2),
              "windowless: level %d: the column west of the map piece is not the layer's, the piece's first column is",
              levels[i]);
        if (levels[i] > 0) {
            CHECK(press_ok(pmap_g.box.l, (pmap_g.box.t + pmap_g.box.b) / 2) &&
                      press_ok(pmap_g.box.r - 1, (pmap_g.box.t + pmap_g.box.b) / 2) &&
                      press_ok((pmap_g.box.l + pmap_g.box.r) / 2, pmap_g.box.t) &&
                      press_ok((pmap_g.box.l + pmap_g.box.r) / 2, pmap_g.box.b - 1),
                  "windowless: level %d: a press at each edge: frame 3 at its point", levels[i]);
            /* the user's click at the centre of the visible map pans there: the layer centres on that square */
            {
                PmapPt p;
                int32_t hx = (pmap_g.box.l + pmap_g.box.r) / 2;
                int32_t hy = (pmap_g.box.t + pmap_g.box.b) / 2;
                int32_t col;
                int32_t row;
                CHECK(pmap_layer_point(hx + 300, hy, &p) && p.kind == PMAP_PT_VIEW, "windowless: a point east");
                col = (int32_t)(((pmap_g.view.xv + (p.sx - m.cx)) / 32) % 80);
                row = (pmap_g.view.yv + (p.sy - m.cy)) / 32;
                pmap_follow_square(col - 5, row);     /* the active unit 5 columns west, shown */
                game_view_on(col, row - 23 < 0 ? 0 : (row - 23 > 4 ? 4 : row - 23));   /* SetMapViewOrigin's rows */
                (void)pmap_centre_square(col, row);
                pmap_follow_square(col - 5, row);
                (void)overlay();                      /* MODERN-44: published */
                CHECK(sq_off_x(col) == 0 && pmap_layer_point(hx, hy, &p) && p.kind == PMAP_PT_VIEW &&
                          (pmap_g.view.xv + (p.sx - m.cx)) / 32 % 80 == col,
                      "windowless: level %d: a click east of the centre pans its square to the centre (off %lld)",
                      levels[i], (long long)sq_off_x(col));
                pmap_follow_square(col + 6, row);     /* the unit 6 columns east of it (the copy rule) */
                CHECK(sq_off_x(col) == 0, "windowless: level %d: and stays with the unit 6 columns east (off %lld)",
                      levels[i], (long long)sq_off_x(col));
            }
        }
        (void)present_set_windowless(0);
        pwl_test_scene(NULL);
    }
    present_reset();
    pmap_reset();
}

/* ---- MODERN-44: F7's verification list ----------------------------------------------------------------------- */
/* square (col, row) inside the layer (no margin), its copy nearest to the layer */
static int in_layer(int32_t col, int32_t row)
{
    const PmapGeo *g = &pmap_g.geo;
    int64_t x = 32 * (int64_t)col;
    int64_t mid = (int64_t)g->xo + g->wl / 2;
    int64_t y = 32 * (int64_t)row;
    while (x < mid - 1280) {
        x += 2560;
    }
    while (x >= mid + 1280) {
        x -= 2560;
    }
    return x >= g->xo && x + 32 <= (int64_t)g->xo + g->wl && y >= g->yo && y + 32 <= (int64_t)g->yo + g->hl;
}

/* +1: the layer inside the game's view (the edge limit) */
static int inside_view(void)
{
    const PmapGeo *g = &pmap_g.geo;
    const PmapView *v = &pmap_g.view;
    return g->xo >= v->xv && (int64_t)g->xo + g->wl <= (int64_t)v->xv + v->cw && g->yo >= v->yv &&
           (int64_t)g->yo + g->hl <= (int64_t)v->yv + v->ch;
}

static void view_left(int32_t left)
{
    pmap_g.view.xv = 32 * left;
    pmap_g.view.gen++;
    pmap_test_m_origin(pmap_g.view.xv, pmap_g.view.yv);   /* MODERN-44: the game's redraw: M complete */
}

static void pan_wrap(void)
{
    PmapMap m = map_of(UCX, UCY, UCW, UCH);
    PmapView v = view_of(1952, 0, UCW, UCH);
    const PmapGeo *g = &pmap_g.geo;
    int32_t left;
    int32_t xo;
    int bad_f = 0;
    int bad_c = 0;
    int n = 0;
    setup(&m, &v);
    CHECK(zoom(1) == 0 && overlay(), "+1");
    for (left = 0; left < 80; left++) {
        int32_t k;
        for (k = 0; k < 75; k++) {
            int32_t u = (left + k) % 80;
            int32_t of[3];
            int32_t oc[3];
            int j;
            for (j = 0; j < 3; j++) {
                int32_t copy = u + 80 * (j - 1);
                view_left(left);
                (void)pmap_centre_square((left + 37) % 80, 20);   /* the layer on the view's centre */
                pmap_g.n_turns++;                                 /* the follow rule unheld */
                pmap_follow_square(copy, 20);
                of[j] = g->xo;
                if (!(k >= 1 && k <= 73 ? shown(u, 20) : in_layer(u, 20)) || !inside_view()) {
                    if (bad_f++ < 3) {
                        printf("  follow: left %d column %d (as %d): xo %d\n", (int)left, (int)u, (int)copy,
                               (int)g->xo);
                    }
                }
                (void)pmap_centre_square((left + 37) % 80, 20);
                (void)pmap_centre_unit(copy, 20);
                oc[j] = g->xo;
                if (!in_layer(u, 20) || !inside_view()) {
                    if (bad_c++ < 3) {
                        printf("  centre_unit: left %d column %d (as %d): xo %d\n", (int)left, (int)u, (int)copy,
                               (int)g->xo);
                    }
                }
                n++;
            }
            if (of[0] != of[1] || of[2] != of[1]) {
                bad_f++;
            }
            if (oc[0] != oc[1] || oc[2] != oc[1]) {
                bad_c++;
            }
        }
    }
    CHECK(bad_f == 0 && n == 3 * 80 * 75, "the follow rule at every view place (left 0..79) for every column shown and "
          "its copies col - 80, col, col + 80: one origin, the unit shown (with the margin where the view allows), the "
          "layer inside the view (%d bad of %d)", bad_f, n);
    CHECK(bad_c == 0, "pmap_centre_unit likewise (%d bad of %d)", bad_c, n);
    /* a unit crossing the date line east: AnimateUnitMove passes its destination unwrapped (80), then its input wait
     * there (0); the view shows columns 10..79 and 0..4, the unit at the layer's east margin */
    view_left(10);
    (void)pmap_centre_square(30, 20);
    pmap_g.n_turns++;
    pmap_follow_square(79, 20);
    xo = g->xo;
    CHECK(shown(79, 20) && inside_view() && g->xo + g->wl == 32 * 79 + 64,
          "the unit on column 79 (k 69): at the layer's east margin (xo %d)", (int)g->xo);
    pmap_follow_square(80, 20);
    CHECK(in_layer(0, 20) && inside_view() && g->xo - xo >= 0 && g->xo - xo <= 32,
          "it moves east across the date line (80, unwrapped): followed without a jump (xo %d -> %d)", (int)xo,
          (int)g->xo);
    xo = g->xo;
    pmap_follow_square(0, 20);
    CHECK(g->xo == xo, "its input wait on column 0: the same copy, the layer unmoved");
    /* a view request between the move and the wait (the game's centring elsewhere): the hold compares the square
     * wrapped (80 is 0) */
    pmap_follow_square(80, 20);
    game_view_on(40, 1);
    (void)pmap_centre_square(40, 20);
    pmap_follow_square(0, 20);
    CHECK(sq_off_x(40) == 0, "a request after the move to 80: the unit's wait on 0 (the same square) holds it "
          "(off %lld)", (long long)sq_off_x(40));
    /* back west across the date line: 0 -> -1 (unwrapped) -> 79; the view shows columns 60..79 and 0..54, the unit
     * at the layer's west margin */
    view_left(60);
    (void)pmap_centre_square(25, 20);
    pmap_g.n_turns++;
    pmap_follow_square(0, 20);
    xo = g->xo;
    CHECK(shown(0, 20) && inside_view() && g->xo == 2560 - 32, "the unit on column 0 at the layer's west margin "
          "(xo %d)", (int)g->xo);
    pmap_follow_square(-1, 20);
    CHECK(in_layer(79, 20) && inside_view() && xo - g->xo >= 0 && xo - g->xo <= 32,
          "it moves west across the date line (-1, unwrapped): followed without a jump (xo %d -> %d)", (int)xo,
          (int)g->xo);
    xo = g->xo;
    pmap_follow_square(79, 20);
    CHECK(g->xo == xo, "its input wait on column 79: unmoved");
    present_reset();
    pmap_reset();
}

static void pan_poles(void)
{
    PmapMap m = map_of(UCX, UCY, UCW, UCH);
    PmapView v = view_of(1952, 0, UCW, UCH);
    const PmapGeo *g = &pmap_g.geo;
    int32_t yo;
    setup(&m, &v);
    CHECK(zoom(1) == 0 && overlay(), "+1");
    /* north: the game's view on the top rows, a click on row 0: the layer at the view's top, the square shown */
    game_view_on(30, 0);
    (void)pmap_centre_square(30, 0);
    CHECK(g->yo == 0 && sq_off_x(30) == 0 && in_layer(30, 0) && inside_view(),
          "a click on row 0: the layer at the north edge (yo %d), centred east-west", (int)g->yo);
    pmap_g.n_turns++;
    pmap_follow_square(31, 0);
    CHECK(g->yo == 0 && in_layer(31, 0) && inside_view(), "a unit on row 0: inside the layer (yo %d)", (int)g->yo);
    /* south: the view's lowest place (top row 4: rows 4..50), a click on row 49 */
    game_view_on(30, 4);
    (void)pmap_centre_square(30, 49);
    yo = 128 + UCH - g->hl;
    CHECK(g->yo == yo && sq_off_x(30) == 0 && in_layer(30, 49) && inside_view(),
          "a click on row 49: the layer at the view's south edge (yo %d, want %d)", (int)g->yo, (int)yo);
    pmap_g.n_turns++;
    pmap_follow_square(32, 49);
    CHECK(g->yo == yo && in_layer(32, 49) && inside_view(), "a unit on row 49: inside the layer (yo %d)", (int)g->yo);
    /* a click north while that unit stays: the pan stands */
    game_view_on(60, 0);
    (void)pmap_centre_square(60, 0);
    pmap_follow_square(32, 49);
    CHECK(g->yo == 0 && sq_off_x(60) == 0 && !in_layer(32, 49),
          "a click on row 0, the unit on row 49 waits: the pan stands (yo %d)", (int)g->yo);
    /* the game's view on the south rows again (a scroll), the unit moves north: followed */
    game_view_on(60, 4);
    pmap_follow_square(32, 48);
    CHECK(in_layer(32, 48) && inside_view(), "the unit moves north: followed (yo %d)", (int)g->yo);
    present_reset();
    pmap_reset();
}

static void pan_wheel(void)
{
    PmapMap m = map_of(UCX, UCY, UCW, UCH);
    PmapView v = view_of(1952, 0, UCW, UCH);
    const PmapGeo *g = &pmap_g.geo;
    const char *why = "";
    int32_t hx;
    int32_t hy;
    int64_t ax;
    int64_t ay;
    setup(&m, &v);
    CHECK(zoom(1) == 0 && overlay() && g->xo == 2352, "+1 centred (xo %d)", (int)g->xo);
    pmap_follow_square(40, 20);                 /* the active unit in the view's east part (copy 3840) */
    CHECK(shown(40, 20) && g->xo == 2352, "the unit's input wait: shown, the layer unmoved");
    /* the wheel in at a point 300 host pixels inside the layer's west edge: that world pixel stays under the mouse */
    hx = g->rc.l + 300;
    hy = (g->rc.t + g->rc.b) / 2;
    ax = pmap_geo_x(g, hx);
    ay = pmap_geo_y(g, hy);
    CHECK(pmap_request_zoom(lv(2), 1, hx, hy, &why) == 0 && overlay() && pmap_level() == lv(2) && pmap_geo_x(g, hx) == ax &&
              pmap_geo_y(g, hy) == ay && !shown(40, 20),
          "the wheel to +2: the world pixel under the mouse kept (%lld, %lld), the unit out of the layer",
          (long long)ax, (long long)ay);
    pmap_follow_square(40, 20);
    CHECK(pmap_geo_x(g, hx) == ax && pmap_geo_y(g, hy) == ay,
          "the unit's next input wait (it stayed): the wheel's anchor stands (%lld, want %lld)",
          (long long)pmap_geo_x(g, hx), (long long)ax);
    pmap_g.n_turns++;
    pmap_follow_square(40, 20);
    CHECK(shown(40, 20), "a turn later: the unit shown again");
    /* the wheel out to +1 at the same point, the unit's wait, then it moves */
    (void)overlay();                            /* MODERN-44: published: the wheel takes the pixel shown */
    pmap_layer_shown_xy(hx, hy, &ax, &ay);
    CHECK(pmap_request_zoom(lv(1), 1, hx, hy, &why) == 0 && overlay() && pmap_level() == lv(1), "the wheel to +1");
    pmap_follow_square(40, 20);
    CHECK(pmap_geo_x(g, hx) == ax, "its wait: the anchor stands");
    pmap_follow_square(46, 20);
    CHECK(shown(46, 20), "the unit moves (to 46): followed");
    /* the keys' zoom (anchored on the view's centre): the follow rule at the unit's next wait */
    CHECK(zoom(2) == 0 && pmap_level() == lv(2) && !shown(46, 20), "+2 by the keys: centred on the view, the unit out");
    pmap_follow_square(46, 20);
    CHECK(shown(46, 20), "its wait: the unit shown");
    present_reset();
    pmap_reset();
}

/* input to world: host points over the layer at each level, views at the date line and the poles */
static void pan_world(void)
{
    static const int levels[4] = {1, 2, -1, -2};
    static const int32_t lefts[3] = {0, 61, 79};
    static const int32_t tops[2] = {0, 4};
    PmapMap m = map_of(UCX, UCY, UCW, UCH);
    const PmapGeo *g = &pmap_g.geo;
    const PresentRect *box = &pmap_g.box;
    int i;
    int a;
    int b;
    int bad = 0;
    int nview = 0;
    int nring = 0;
    int npole = 0;
    for (i = 0; i < 4; i++) {
        for (a = 0; a < 3; a++) {
            for (b = 0; b < 2; b++) {
                PmapView v = view_of(32 * lefts[a], 32 * tops[b], UCW, UCH);
                int sx;
                int sy;
                setup(&m, &v);
                if (zoom(levels[i]) != 0 || !overlay() || pmap_level() != lv(levels[i])) {
                    bad++;
                    continue;
                }
                if (levels[i] > 0) {
                    (void)pmap_centre_square((lefts[a] + 60) % 80, tops[b] == 0 ? 2 : 47);   /* a pan east, a pole */
                    (void)overlay();
                }
                for (sy = 0; sy <= 24; sy++) {
                    int32_t hy = box->t + (int32_t)(((int64_t)(box->b - 1 - box->t) * sy) / 24);
                    for (sx = 0; sx <= 40; sx++) {
                        int32_t hx = box->l + (int32_t)(((int64_t)(box->r - 1 - box->l) * sx) / 40);
                        PmapPt p;
                        int64_t x = pmap_geo_x(g, hx);
                        int64_t y = pmap_geo_y(g, hy);
                        int32_t wcol = (int32_t)((pmap_fdiv(x, 32) % 80 + 80) % 80);
                        int32_t wrow = (int32_t)pmap_fdiv(y, 32);
                        int ok;
                        if (!pmap_layer_point(hx, hy, &p)) {
                            ok = 0;
                        } else if (p.kind == PMAP_PT_VIEW) {
                            /* the core's click square: viewLeft + (x + scroll) / 32 wrapped (MoveCivUnits 11F0:0944) */
                            int32_t ccol = (lefts[a] + (p.sx - m.cx) / 32) % 80;
                            int32_t crow = tops[b] + (p.sy - m.cy) / 32;
                            ok = ccol == wcol && crow == wrow;
                            nview++;
                        } else if (p.kind == PMAP_PT_RING) {
                            ok = p.col == wcol && p.row == wrow && y >= 0 && y < 1600;
                            nring++;
                        } else if (p.kind == PMAP_PT_POLE) {
                            ok = y < 0 || y >= 1600;
                            npole++;
                        } else {
                            ok = 0;                 /* nothing covers the map here */
                        }
                        if (!ok && bad++ < 3) {
                            printf("  level %d view %d,%d host (%d, %d): ret kind %d point (%d, %d) col %d row %d; "
                                   "world (%lld, %lld)\n", levels[i], (int)lefts[a], (int)tops[b], (int)hx, (int)hy,
                                   p.kind, (int)p.sx, (int)p.sy, (int)p.col, (int)p.row, (long long)x, (long long)y);
                        }
                    }
                }
            }
        }
    }
    CHECK(bad == 0 && nview > 0 && nring > 0 && npole > 0,
          "input to world at +1, +2, -1, -2, views at columns 0, 61, 79 and top rows 0, 4: the core's click square of "
          "every view point is the world square shown there, ring points name it, pole points lie beyond the poles "
          "(%d bad; %d view, %d ring, %d pole points)", bad, nview, nring, npole);
    /* the direction cursors (UpdateMapMoveCursor: within 32 classic pixels of the active unit) at +1 1:1: 48 host
     * pixels.  The unit's square centred on the layer */
    {
        PmapView v = view_of(1952, 0, UCW, UCH);
        PmapPt p0 = {0};
        PmapPt p = {0};
        int32_t hx0 = -1;
        int32_t hy0 = -1;
        int32_t h;
        int okz = 1;
        setup(&m, &v);
        CHECK(zoom(1) == 0 && overlay(), "+1");
        (void)pmap_centre_square(40, 20);
        (void)overlay();
        for (h = box->l; h < box->r && hx0 < 0; h++) {
            if (pmap_geo_x(g, h) == 3840 + 16) {
                hx0 = h;
            }
        }
        for (h = box->t; h < box->b && hy0 < 0; h++) {
            if (pmap_geo_y(g, h) == 640 + 16) {
                hy0 = h;
            }
        }
        okz = hx0 >= 0 && hy0 >= 0 && pmap_layer_point(hx0, hy0, &p0) && p0.kind == PMAP_PT_VIEW;
        okz = okz && pmap_layer_point(hx0 + 47, hy0, &p) && p.sx - p0.sx <= 32;
        okz = okz && pmap_layer_point(hx0 - 47, hy0, &p) && p0.sx - p.sx <= 32;
        okz = okz && pmap_layer_point(hx0 + 50, hy0, &p) && p.sx - p0.sx >= 33;
        okz = okz && pmap_layer_point(hx0 - 50, hy0, &p) && p0.sx - p.sx >= 33;
        okz = okz && pmap_layer_point(hx0, hy0 + 47, &p) && p.sy - p0.sy <= 32;
        okz = okz && pmap_layer_point(hx0, hy0 - 47, &p) && p0.sy - p.sy <= 32;
        okz = okz && pmap_layer_point(hx0, hy0 + 50, &p) && p.sy - p0.sy >= 33;
        okz = okz && pmap_layer_point(hx0, hy0 - 50, &p) && p0.sy - p.sy >= 33;
        CHECK(okz, "+1: host points 47 pixels from the unit's centre map within the direction cursors' 32 core pixels, "
              "50 beyond them, all four ways (centre host %d, %d)", (int)hx0, (int)hy0);
    }
    present_reset();
    pmap_reset();
}
#endif /* CIV_OBSERVER */

int main(int argc, char **argv)
{
    (void)argv;
    if (argc < 3) {
        fprintf(stderr, "usage: test_pan <gamedata> <outdir>\n");
        return 2;
    }
#if CIV_OBSERVER
    pan_copy();
    pan_hold();
    pan_edges();
    pan_wl();
    pan_wrap();
    pan_poles();
    pan_wheel();
    pan_world();
    free(g_vbuf);
    g_vbuf = NULL;
    free(g_screen);
    g_screen = NULL;
#endif
    printf("test_pan: %s (%d checks, %d failures)\n", g_fail ? "FAIL" : "PASS", g_checks, g_fail);
    return g_fail ? 1 : 0;
}
