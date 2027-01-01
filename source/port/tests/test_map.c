/*
 * test_map.c - the map layer's unit tests (present/map, extension M; claude/port/docs/verify/
 * ext-d1-draft-D.md 16.1): the geometry for k = 1..4 and fit factors, the anchors and clamps (+1
 * inside the view, -1 the whole view visible, the poles, Hl > 1600, the wrap), the limits (+1 below
 * 3 x 3 squares refused, a resize below it drops to 0), the input mapping (in view, covered, ring,
 * poles; presses not delivered), the frame-4 translation into a small-map click (scales 1 and 2,
 * both wrap representatives, odd frame widths, the hidden or covered small map), pmap_filter_ring's
 * sequences and the wheel's accumulation.  The emulation is never read: the map window, the view
 * and the small map are the test seams pmap_test_map and pmap_test_smmap.  Under CIV_OBSERVER 0:
 * the refusal only.  Portable C (prompt 1).
 * Extension D6a: the map display model (pmap_model.c) on synthetic event and probe streams through area B's
 * shadow engine with injected queries (DrawMapTile with and without the flush, DrawUnit with DrawUnitAt
 * muted inside it, DrawUnitAt alone and into a dialog, a black fill, an unexplained pixel, DrawTile frames
 * inside AnimateUnitMove and outside the contexts, the scaled port) and the present comparison (10.1).
 * Extension D6c: the DOS rule set (pmap_dos.c; draft D 14.0..14.6, 16.1 "DOS composition order on a synthetic
 * square set"): every layer of 14.2 in its order with its family and DOS index (a trace seam), the 2x placement,
 * the page-2 rectangles, the cities of 14.4, the units and marks of 14.3, the labels of 14.5, the move and combat
 * shapes; and through the model: the DOS macros, fills, copies, raw bits, DrawTile frames and the map element on
 * the A canvas with its exclusions.  The art is the test's own (no DOS byte).
 * Extension D6cF (G2): a step of the play palette composes the map element again.
 * Extension D6d: the DOS profile's layer (draft D 4.1, 4.2 with m = 2 s_l, 5.3..5.5, 6.2, 14.7, 14.9; Z-1..Z-3 for
 * DOS): the Windows layer's geometry, DOS pixels k x k at -1 and 4k x 4k at +1 under integer k, M_dos in view, fit
 * nearest and sharp drawn as the sample, the wheel anchor, the pole clamp and the wrapped ring square, the +1 limit;
 * the play palette's step converting the drawn layer again (nearest: indices kept; sharp: rendered); the samples of
 * both profiles independent of the drawn one and a DOS layer waiting for M_dos while its geometry stays live
 * (7.4, A-6); G_dos's squares equal to the k = 2 model's pixels halved, its labels at 14.5's ring position and
 * wrapping east-west.  costs() adds the DOS layer's palette step under fit sharp.
 * Extension MZW (pmap_smrect.c; ext-MZW-record.md): the World Map's rectangle follows the level: at 0 the core's own
 * World Map; at -1 a larger and at +1 a smaller rectangle of the layer's area in the core's frame colour, the core's
 * frame hidden by the pixels its draws left under it (a plotted square too), a frame never seen without kept; the
 * east-west wrap copy, the visible region, a hidden World Map and the way back to 0; presents that miss the client
 * patch nothing.
 * Extension D6fS-a: under a closing cover (a hidden window gone, the map window being repainted there) M_dos keeps
 * P_dos's pixels though the client is visible, Wn_dos's once the cover is released.
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "../platform/w16/vm.h"
#include "../present/frame.h"
#include "../present/input.h"
#include "../present/map/pmap.h"
#include "../present/present.h"
#include "../present/wl.h"                     /* DEF-2 */
#include "headless/host_headless.h"
#if CIV_OBSERVER
#include "../present/dos/pdos_assets.h"
#include "../present/dos/pdos_common.h"
#include "../present/dos/pdos_compose.h"
#include "../present/dos/pdos_font.h"
#include "../present/dos/pdos_glyph.h"
#include "../present/dos/pdos_pal.h"                /* extension D6cF, D6d: the play palette */
#include "../present/dos/pdos_reskin.h"             /* extension D6fS-a: the covers */
#include "../present/dos/pdos_shadow.h"
#include "../present/dos/pdos_shapes98.h"
#include "../present/map/pmap_int.h"
#include "../present/pmod.h"                        /* MODERN-34: the mirror's words */
#include "../core/seakey.h"                         /* F360 */
#include "pdos_obs.h"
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

/* unit ZF: the sizes these tests were written for, half, three quarters, one and a half and double (-2, -1, 1, 2), as
 * the levels they are now; 3 and -3: past the last ones */
static int lv(int size)
{
    static const int l[7] = {PMAP_ZOOM_OUT - 1, PMAP_ZOOM_OUT, PMAP_ZOOM_3_4, 0, PMAP_ZOOM_3_2, PMAP_ZOOM_IN,
                             PMAP_ZOOM_IN + 1};
    return l[size + 3];
}

#if CIV_OBSERVER
enum { T_MKL = 1, T_MKR = 2 };

static uint32_t *g_vbuf;
static int32_t g_cw, g_ch;

/* the map client (virtual screen) used by most cases: 480 x 400 at (160, 40) */
enum { MCX = 160, MCY = 40, MCW = 480, MCH = 400 };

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

/* a fresh presentation with a cw x ch view, the map layer reset and the map window m with view v */
static void setup(int32_t cw, int32_t ch, int policy, int filter, const PmapMap *m, const PmapView *v)
{
    present_reset();
    pmap_reset();
    pmap_test_smmap(NULL);
    pmap_test_map(m, v, -1);
    present_set_options(policy, filter, PRESENT_SQUARE);
    free(g_vbuf);
    g_vbuf = (uint32_t *)calloc((size_t)cw * (size_t)ch, sizeof(uint32_t));
    g_cw = cw;
    g_ch = ch;
    present_set_view(g_vbuf, cw, ch);
}

/* the overlay as the tick draws it: 1 when the layer is drawn */
static int overlay(void)
{
    PresentRect d;
    memset(&d, 0, sizeof d);
    pmap_overlay(g_vbuf, g_cw, g_ch, &d);
    return pmap_active();
}

static int zoom(int level)
{
    const char *why = "";
    int r = pmap_request_zoom(lv(level), 0, 0, 0, &why);
    (void)overlay();
    return r;
}

/* ---- geometry (4.1, 4.2) ----------------------------------------------------------------------- */
static void geometry(void)
{
    PmapMap m = map_of(MCX, MCY, MCW, MCH);
    PmapView v = view_of(640, 320, MCW, MCH);
    int32_t k;
    for (k = 1; k <= 4; k++) {
        const PmapGeo *g = &pmap_g.geo;
        int32_t hx;
        int ok = 1;
        setup(640 * k, 480 * k, PRESENT_INTEGER, PRESENT_NEAREST, &m, &v);
        CHECK(zoom(2) == 0 && pmap_active() && g->rc.l == MCX * k && g->rc.t == MCY * k,
              "k %d: +1 active over the client's host rectangle", (int)k);
        /* +1: W / (2 SW) = 1 / 2k; 240 x 200 world pixels; centred: 640 + 240 - 120, 320 + 200 - 100 */
        CHECK(g->wl == 240 && g->hl == 200 && g->xo == 760 && g->yo == 420,
              "k %d: +1 extent %d x %d, origin %d, %d", (int)k, (int)g->wl, (int)g->hl, (int)g->xo,
              (int)g->yo);
        for (hx = g->rc.l; hx < g->rc.r; hx++) {
            int64_t x = pmap_geo_x(g, hx);
            ok = ok && x == 760 + (hx - g->rc.l) / (2 * k) && x >= g->xo && x < g->xo + g->wl;
        }
        CHECK(ok, "k %d: +1 blocks are 2k = %d host pixels wide, inside [Xo, Xo + Wl)", (int)k,
              (int)(2 * k));
        CHECK(zoom(-2) == 0 && pmap_active(), "k %d: -1 active", (int)k);
        /* -1: 2W / SW = 2 / k; 960 x 800; centred 880 - 480 = 400, 520 - 400 = 120 (even) */
        CHECK(g->wl == 960 && g->hl == 800 && g->xo == 400 && g->yo == 120,
              "k %d: -1 extent %d x %d, origin %d, %d", (int)k, (int)g->wl, (int)g->hl, (int)g->xo,
              (int)g->yo);
        ok = 1;
        for (hx = g->rc.l; hx + k < g->rc.r; hx++) {
            int64_t x = pmap_geo_x(g, hx);
            ok = ok && pmap_geo_x(g, hx + k) == x + 2 && x >= g->xo && x < g->xo + g->wl;
            if (k == 1) {
                ok = ok && (x & 1) == 0;       /* the half level picks the even world pixels */
            }
        }
        CHECK(ok && (g->xo & 1) == 0 && (g->yo & 1) == 0,
              "k %d: -1 world pairs are k host pixels wide, the origin even", (int)k);
        CHECK(g->xo <= v.xv && g->xo + g->wl >= v.xv + v.cw && g->yo <= v.yv &&
                  g->yo + g->hl >= v.yv + v.ch,
              "k %d: -1 shows the whole view", (int)k);
        /* the in-between levels (the user's request of 2026-10-24): +1 = 3/2: 2W / (3 SW) = 2 / 3k; 320 x 267;
         * centred 880 - 160 = 720, 520 - 133 = 387 */
        CHECK(zoom(1) == 0 && pmap_active() && g->wl == 320 && g->hl == 267 && g->xo == 720 && g->yo == 387,
              "k %d: +1 (3/2) extent %d x %d, origin %d, %d", (int)k, (int)g->wl, (int)g->hl, (int)g->xo,
              (int)g->yo);
        ok = 1;
        for (hx = g->rc.l; hx < g->rc.r; hx++) {
            int64_t x = pmap_geo_x(g, hx);
            ok = ok && x == 720 + (2 * (hx - g->rc.l)) / (3 * k) && x >= g->xo && x < g->xo + g->wl;
        }
        CHECK(ok && g->xo >= v.xv && g->xo + g->wl <= v.xv + v.cw, "k %d: +1 (3/2) inside the view, 3k host pixels "
              "a world pair", (int)k);
        /* -1 = 3/4: 4W / (3 SW) = 4 / 3k; 640 x 534; centred 880 - 320 = 560, 520 - 266 = 254 (even) */
        CHECK(zoom(-1) == 0 && pmap_active() && g->wl == 640 && g->hl == 534 && g->xo == 560 && g->yo == 254,
              "k %d: -1 (3/4) extent %d x %d, origin %d, %d", (int)k, (int)g->wl, (int)g->hl, (int)g->xo,
              (int)g->yo);
        ok = 1;
        for (hx = g->rc.l; hx < g->rc.r; hx++) {
            int64_t x = pmap_geo_x(g, hx);
            ok = ok && x == 560 + (4 * (hx - g->rc.l)) / (3 * k) && x >= g->xo && x < g->xo + g->wl;
        }
        CHECK(ok && g->xo <= v.xv && g->xo + g->wl >= v.xv + v.cw && g->yo <= v.yv && g->yo + g->hl >= v.yv + v.ch,
              "k %d: -1 (3/4) shows the whole view, 3k host pixels four world pixels", (int)k);
    }
    {
        /* fit factors: every host pixel inside [Xo, Xo + Wl), monotone, the extent's ends reached */
        static const int32_t sizes[3][2] = {{1366, 768}, {1000, 700}, {2560, 1600}};
        int i;
        for (i = 0; i < 3; i++) {
            int f = i == 2 ? PRESENT_SHARP : PRESENT_NEAREST;
            int level;
            setup(sizes[i][0], sizes[i][1], PRESENT_FIT, f, &m, &v);
            for (level = -2; level <= 2; level += level == -1 ? 2 : 1) {   /* every level but 0 */
                const PmapGeo *g = &pmap_g.geo;
                int32_t hx;
                int ok = zoom(level) == 0 && pmap_active();
                int64_t last = 0;
                for (hx = g->rc.l; ok && hx < g->rc.r; hx++) {
                    int64_t x = pmap_geo_x(g, hx);
                    ok = x >= g->xo && x < g->xo + g->wl && (hx == g->rc.l || x >= last);
                    last = x;
                }
                CHECK(ok && pmap_geo_x(g, g->rc.l) == g->xo &&
                          last >= g->xo + g->wl - 2 - g->nx / g->dx && g->sharp == (f == PRESENT_SHARP),
                      "fit %dx%d %s level %d: monotone inside [Xo, Xo + Wl)", (int)sizes[i][0],
                      (int)sizes[i][1], f == PRESENT_SHARP ? "sharp" : "nearest", level);
            }
        }
    }
}

/* ---- anchors and clamps (11) ------------------------------------------------------------------- */
static void anchors(void)
{
    PmapMap m = map_of(MCX, MCY, MCW, MCH);
    PmapView v = view_of(640, 320, MCW, MCH);
    const PmapGeo *g = &pmap_g.geo;
    const char *why = "";
    int32_t hx = 2 * (MCX + 250) + 1;          /* k = 2: a host point near the client's centre */
    int32_t hy = 2 * (MCY + 180);
    int64_t ax = v.xv + 250;                   /* the world pixel there at level 0 */
    int64_t ay = v.yv + 180;
    setup(1280, 960, PRESENT_INTEGER, PRESENT_NEAREST, &m, &v);
    CHECK(pmap_request_zoom(lv(2), 1, hx, hy, &why) == 0 && overlay() && pmap_geo_x(g, hx) == ax &&
              pmap_geo_y(g, hy) == ay,
          "the wheel anchor keeps the world pixel under the mouse at +1 (%lld, %lld)",
          (long long)pmap_geo_x(g, hx), (long long)pmap_geo_y(g, hy));
    CHECK(pmap_request_zoom(lv(-2), 1, hx, hy, &why) == 0 && overlay() &&
              llabs(pmap_geo_x(g, hx) - ax) <= 1 && llabs(pmap_geo_y(g, hy) - ay) <= 1,
          "and from +1 to -1 within one world pixel pair (%lld, %lld)", (long long)pmap_geo_x(g, hx),
          (long long)pmap_geo_y(g, hy));
    /* +1 at the client's left edge: clamped inside the view (no ring) */
    setup(1280, 960, PRESENT_INTEGER, PRESENT_NEAREST, &m, &v);
    CHECK(pmap_request_zoom(lv(2), 1, 2 * MCX + 1, 2 * MCY + 1, &why) == 0 && overlay() &&
              g->xo == v.xv && g->yo == v.yv,
          "+1 at the client's corner: clamped to the view's corner (%d, %d)", (int)g->xo, (int)g->yo);
    /* -1 near the north pole: the fewest pole rows (0 rather than the centred -200) */
    v = view_of(640, 0, MCW, MCH);
    setup(640, 480, PRESENT_INTEGER, PRESENT_NEAREST, &m, &v);
    CHECK(zoom(-2) == 0 && g->yo == 0, "-1 at the north pole: no pole rows (yo %d)", (int)g->yo);
    v = view_of(640, 1600 - MCH, MCW, MCH);
    setup(640, 480, PRESENT_INTEGER, PRESENT_NEAREST, &m, &v);
    CHECK(zoom(-2) == 0 && g->yo + g->hl == 1600, "-1 at the south pole: no pole rows (yo %d)",
          (int)g->yo);
    {
        /* Hl > 1600: the world centred (11.2), checked on the clamp itself */
        PmapGeo t;
        v = view_of(640, 300, MCW, 900);
        pmap_test_map(&m, &v, 0);
        memset(&t, 0, sizeof t);
        t.level = -2;
        t.wl = 960;
        t.hl = 1800;
        t.xo = 401;
        t.yo = 7;
        pmap_geo_clamp(&t);
        CHECK(t.yo == -100 && t.xo == 400, "Hl 1800 > 1600: yo -100 (the world centred), xo even %d",
              (int)t.xo);
    }
    /* the wrap: a view at the world's west edge puts the ring at X < 0, squares 72..79 */
    v = view_of(0, 320, MCW, MCH);
    setup(640, 480, PRESENT_INTEGER, PRESENT_NEAREST, &m, &v);
    {
        PmapPt p;
        memset(&p, 0, sizeof p);
        CHECK(zoom(-2) == 0 && g->xo == -240 && pmap_layer_point(MCX + 2, MCY + 200, &p) &&
                  p.kind == PMAP_PT_RING && p.col == (2560 - 240 + 4) / 32,
              "the wrap: X %lld is ring square %d", (long long)pmap_geo_x(g, MCX + 2), (int)p.col);
    }
}

/* ---- extension MZ: a new view at -1 centres the layer on it (the user's report of 2026-10-16) ------------ */
/* the core's view moves to (xv, yv), as the game's centring or scroll moves it, and the layer sees it */
static PmapSmMap sm_of(int32_t fr, int32_t scale);

static void move_view(int32_t xv, int32_t yv)
{
    pmap_g.view.xv = xv;
    pmap_g.view.yv = yv;
    pmap_g.view.gen++;
    pmap_g.recheck = 1;
    (void)overlay();
}

/* the view's centre less the world pixel at the client's centre (0, 0: centred; the even origin may leave 1) */
static int64_t off_x(void)
{
    return pmap_g.view.xv + pmap_g.view.cw / 2 - pmap_geo_x(&pmap_g.geo, 2 * (MCX + MCW / 2));
}

static int64_t off_y(void)
{
    return pmap_g.view.yv + pmap_g.view.ch / 2 - pmap_geo_y(&pmap_g.geo, 2 * (MCY + MCH / 2));
}

static void view_changes(void)
{
    PmapMap m = map_of(MCX, MCY, MCW, MCH);
    PmapView v = view_of(640, 1200, MCW, MCH);   /* the view at the south pole: rows 37..49 */
    const PmapGeo *g = &pmap_g.geo;
    const char *why = "";
    int32_t xo;
    setup(1280, 960, PRESENT_INTEGER, PRESENT_NEAREST, &m, &v);   /* k = 2: Wl 960, Hl 800 at -1 */
    CHECK(zoom(-2) == 0 && pmap_active() && g->yo == 800 && off_y() == 200 && off_x() == 0,
          "MZ: -1 at the south pole: the pole rule keeps the view 200 world pixels south of the centre (yo %d, "
          "off %lld)", (int)g->yo, (long long)off_y());
    move_view(640, 576);
    CHECK(pmap_active() && g->yo == 376 && off_y() == 0 && off_x() == 0,
          "MZ: the game centres a unit away from the pole: the view's centre at the client's centre (yo %d, off %lld; "
          "the ratchet kept 200)", (int)g->yo, (long long)off_y());
    move_view(1600, 704);
    CHECK(g->xo == 1360 && g->yo == 504 && off_x() == 0 && off_y() == 0,
          "MZ: the key C (another view): centred again (%d, %d)", (int)g->xo, (int)g->yo);
    move_view(1600, 0);
    CHECK(g->yo == 0 && off_y() == -200, "MZ: the north pole: the pole rule alone keeps it off the centre (off %lld)",
          (long long)off_y());
    move_view(1600, 1200);
    CHECK(g->yo == 800 && off_y() == 200, "MZ: straight to the south pole (off %lld)", (long long)off_y());
    move_view(1600, 512);
    CHECK(g->yo == 312 && off_y() == 0 && off_x() == 0, "MZ: from pole to pole and back: no ratchet (yo %d)",
          (int)g->yo);
    move_view(1600, 514);
    CHECK(g->yo == 314 && off_y() == 0, "MZ: a scroll of 2 world pixels: centred (yo %d)", (int)g->yo);
    move_view(1600, 515);
    CHECK((g->yo & 1) == 0 && llabs(off_y()) <= 1, "MZ: an odd view: the even origin within one pixel (yo %d, off %lld)",
          (int)g->yo, (long long)off_y());
    move_view(2560 - 32, 512);
    move_view(32, 512);
    CHECK(g->xo == 32 + 240 - 480 && off_x() == 0, "MZ: across the date line: centred (xo %d)", (int)g->xo);
    /* a wheel's anchor holds until the next view */
    move_view(1600, 512);
    CHECK(zoom(0) == 0 && !pmap_active(), "MZ: level 0");
    CHECK(pmap_request_zoom(lv(-2), 1, 2 * (MCX + 60), 2 * (MCY + 50), &why) == 0 && overlay() &&
              pmap_geo_x(g, 2 * (MCX + 60)) == 1600 + 60 && pmap_geo_y(g, 2 * (MCY + 50)) == 512 + 50 && off_x() != 0,
          "MZ: the wheel at -1 keeps the world pixel under the mouse (off %lld, %lld; M-2)", (long long)off_x(),
          (long long)off_y());
    pmap_g.recheck = 1;
    (void)overlay();
    CHECK(pmap_geo_x(g, 2 * (MCX + 60)) == 1600 + 60 && pmap_geo_y(g, 2 * (MCY + 50)) == 512 + 50,
          "MZ: the anchor holds while the view stays");
    move_view(1632, 512);
    CHECK(off_x() == 0 && off_y() == 0, "MZ: the next view centres it (off %lld, %lld)", (long long)off_x(),
          (long long)off_y());
    /* +1: a new view keeps the layer's place on the client (11.3), as before */
    CHECK(zoom(0) == 0 && pmap_request_zoom(lv(2), 1, 2 * (MCX + 100), 2 * (MCY + 200), &why) == 0 && overlay(),
          "MZ: +1 by the wheel");
    xo = g->xo;
    move_view(1632 + 64, 512);
    CHECK(pmap_active() && g->xo == xo + 64 && g->xo != 1632 + 64 + 120,
          "MZ: +1 unchanged: the layer keeps its place on the client (xo %d from %d)", (int)g->xo, (int)xo);
}

/* ---- extension MZI: the game's centring at +1 (pmap_centre_square, pmap_centre_unit; pmap_layer.c) ------------ */
/* square (col, row)'s centre less the world pixel at the client's centre (0, 0: centred), x across the date line */
static int64_t sq_off_x(int32_t col)
{
    int64_t d = 32 * (int64_t)col + 16 - pmap_geo_x(&pmap_g.geo, 2 * (MCX + MCW / 2));
    d %= 2560;
    return d >= 1280 ? d - 2560 : (d < -1280 ? d + 2560 : d);
}

static int64_t sq_off_y(int32_t row)
{
    return 32 * (int64_t)row + 16 - pmap_geo_y(&pmap_g.geo, 2 * (MCY + MCH / 2));
}

/* the game sets its view (left, top) centring square (col, row), as pmap_inview.c takes it with the view snapshot */
static void game_centres(int32_t col, int32_t row, int32_t xv, int32_t yv)
{
    pmap_g.ccol = col;
    pmap_g.crow = row;
    pmap_g.creq = 2;
    move_view(xv, yv);
}

static int inside_view(void)
{
    const PmapGeo *g = &pmap_g.geo;
    const PmapView *v = &pmap_g.view;
    return g->xo >= v->xv && g->xo + g->wl <= v->xv + v->cw && g->yo >= v->yv && g->yo + g->hl <= v->yv + v->ch;
}

static void mzi_centring(void)
{
    PmapMap m = map_of(MCX, MCY, MCW, MCH);
    PmapView v = view_of(1600, 512, MCW, MCH);   /* columns 50..64, rows 16..28 */
    const PmapGeo *g = &pmap_g.geo;
    const char *why = "";
    int32_t xo;
    int32_t yo;
    setup(1280, 960, PRESENT_INTEGER, PRESENT_NEAREST, &m, &v);   /* k = 2: Wl 240, Hl 200 at +1 */
    CHECK(pmap_request_zoom(lv(2), 1, 2 * (MCX + 20), 2 * (MCY + 20), &why) == 0 && overlay() && g->wl == 240 &&
              g->hl == 200 && g->xo == 1610 && g->yo == 522,
          "MZI: +1 by the wheel near the client's top left: the layer near the view's top left (%d, %d, %d x %d)",
          (int)g->xo, (int)g->yo, (int)g->wl, (int)g->hl);
    /* the game centres its view on square 55,22 (CenterMapViewOn: left 55 - 7, top 22 - 6) */
    game_centres(55, 22, 1536, 512);
    CHECK(pmap_active() && g->xo == 1656 && g->yo == 620 && sq_off_x(55) == 0 && sq_off_y(22) == 0 && inside_view() &&
              pmap_g.creq == 0 && pmap_g.n_centre_view == 1u,
          "MZI: the game's centring: the unit's square at the client's centre (xo %d yo %d, off %lld, %lld; the old rule "
          "kept the wheel's place)", (int)g->xo, (int)g->yo, (long long)sq_off_x(55), (long long)sq_off_y(22));
    /* the key C on the same unit: the game's view does not move, its request still centres */
    CHECK(zoom(0) == 0 && pmap_request_zoom(lv(2), 1, 2 * (MCX + MCW - 20), 2 * (MCY + MCH - 20), &why) == 0 && overlay() &&
              (sq_off_x(55) != 0 || sq_off_y(22) != 0),
          "MZI: the wheel again (near the client's bottom right): the anchor holds, the unit off the centre (%lld, %lld)",
          (long long)sq_off_x(55), (long long)sq_off_y(22));
    pmap_g.recheck = 1;
    (void)overlay();
    CHECK(sq_off_x(55) != 0 || sq_off_y(22) != 0, "MZI: the anchor holds while nothing happens");
    game_centres(55, 22, 1536, 512);
    CHECK(sq_off_x(55) == 0 && sq_off_y(22) == 0 && pmap_g.n_centre_view == 2u,
          "MZI: C with the view unchanged: centred (off %lld, %lld)", (long long)sq_off_x(55), (long long)sq_off_y(22));
    /* a view change without a request (the scroll bars): the layer keeps its place on the client (11.3) */
    xo = g->xo;
    move_view(1536 + 64, 512);
    CHECK(g->xo == xo + 64 && pmap_g.n_centre_view == 2u, "MZI: a view without the game's request keeps the place (xo %d)",
          (int)g->xo);
    /* a request awaiting its view snapshot does nothing yet */
    xo = g->xo;
    pmap_g.creq = 1;
    pmap_g.ccol = 60;
    pmap_g.crow = 20;
    move_view(1536 + 96, 512);
    CHECK(g->xo == xo + 32 && pmap_g.creq == 1, "MZI: before the snapshot the request waits (xo %d)", (int)g->xo);
    pmap_g.creq = 0;
    /* the edge limit: the game's view stops at the north pole (advance 8), the unit on row 1 */
    game_centres(55, 1, 1536, 0);
    CHECK(g->yo == 0 && sq_off_y(1) == 48 - 100 && sq_off_x(55) == 0 && inside_view(),
          "MZI: the edge limit at the game's pole stop: the layer at the view's top, the unit %lld world pixels north "
          "(yo %d)", (long long)sq_off_y(1), (int)g->yo);
    game_centres(55, 3, 1536, 0);
    CHECK(g->yo == 12 && sq_off_y(3) == 0, "MZI: row 3 is centred again (yo %d)", (int)g->yo);
    /* the date line: the game's view crosses it, the request's square is column 80 (= 0), then 0, then 91 (= 11) */
    game_centres(80, 25, 2272, 608);
    CHECK(g->xo == 2456 && sq_off_x(80) == 0 && sq_off_y(25) == 0 && inside_view(),
          "MZI: across the date line: column 80 at the client's centre (xo %d)", (int)g->xo);
    game_centres(0, 25, 2272, 608);
    CHECK(g->xo == 2456 && sq_off_x(0) == 0 && inside_view(),
          "MZI: column 0: the copy nearest to the view, no jump of a world width (xo %d)", (int)g->xo);
    game_centres(91, 37, 64, 992);
    CHECK(g->xo == 248 && g->yo == 1100 && sq_off_x(11) == 0 && sq_off_y(37) == 0 && inside_view(),
          "MZI: the requested column 91 (left 82 before the wrap): column 11 centred (xo %d yo %d)", (int)g->xo,
          (int)g->yo);
    /* a new active unit: centred when the layer would have to pan, never beyond the game's view */
    game_centres(55, 22, 1536, 512);
    xo = g->xo;
    yo = g->yo;
    CHECK(pmap_centre_unit(57, 23) == 0 && g->xo == xo && g->yo == yo,
          "MZI: a new unit shown with the one-square margin: the layer stays");
    CHECK(pmap_centre_unit(58, 20) == 1 && sq_off_x(58) == 0 && sq_off_y(20) == 0 && pmap_g.n_centre_unit == 1u,
          "MZI: a new unit the layer would have to pan to: centred (off %lld, %lld)", (long long)sq_off_x(58),
          (long long)sq_off_y(20));
    CHECK(pmap_centre_unit(49, 22) == 1 && g->xo == 1536 && 32 * 49 - g->xo == 32 && sq_off_y(22) == 0 &&
              sq_off_x(49) == 1584 - (1536 + 120),
          "MZI: one column inside the game's view (w to Legion 2): the edge limit, the layer at the view's west edge with "
          "the unit one square inside it (xo %d, off %lld)", (int)g->xo, (long long)sq_off_x(49));
    xo = g->xo;
    pmap_follow_square(49, 25);
    CHECK(g->xo == xo && g->yo == 25 * 32 + 64 - 200, "MZI: the same unit moving: the least pan (D6d-3; yo %d)",
          (int)g->yo);
    /* -1 unchanged: a request there is MZ's centring on the view */
    CHECK(zoom(-2) == 0 && pmap_active(), "MZI: -1");
    game_centres(55, 22, 1600, 576);
    CHECK(off_x() == 0 && off_y() == 0 && pmap_g.creq == 0 && pmap_g.n_centre_view == 8u,
          "MZI: -1 unchanged: the view's centre at the client's centre (off %lld, %lld)", (long long)off_x(),
          (long long)off_y());
    /* a wheel's anchor first when a request is pending at a new level */
    CHECK(zoom(0) == 0, "MZI: level 0");
    pmap_g.ccol = 60;
    pmap_g.crow = 20;
    pmap_g.creq = 2;
    CHECK(pmap_request_zoom(lv(2), 1, 2 * (MCX + 40), 2 * (MCY + 40), &why) == 0 && overlay() &&
              pmap_geo_x(g, 2 * (MCX + 40)) == 1600 + 40 && pmap_geo_y(g, 2 * (MCY + 40)) == 576 + 40 && pmap_g.creq == 0,
          "MZI: the wheel's anchor at a new level, the pending request dropped");
}

/* ---- extension MZW: the World Map's rectangle at -1 and +1 (pmap_smrect.c) ---------------------------------- */
enum { ZS_W = 640, ZS_H = 480, ZS_X = 0, ZS_Y = 300, ZS_CW = 160, ZS_CH = 100, ZS_HWND = 0x2222, ZS_INK = 250 };
static uint8_t g_zscr[ZS_W * ZS_H];            /* the virtual screen */
static uint8_t g_zimg[ZS_CW * ZS_CH];          /* the World Map's image without the core's frame */
static uint8_t g_zrgb[768];

static uint8_t zs_pat(int32_t x, int32_t y)
{
    return (uint8_t)(1 + (x * 7 + y * 3) % 50);
}

/* the World Map at scale 2 (client 160 x 100 at (0, 300)) with frame left fl over the view (left, top), 15 x 12 */
static PmapSmMap zs_map(int32_t fl, int32_t left, int32_t top)
{
    PmapSmMap s = sm_of(fl + 30, 2);
    s.hwnd = ZS_HWND;
    s.drawn = 1u;
    s.fl = fl;
    s.ft = 2 * top;
    s.fr = fl + 30;
    s.fb = 2 * top + 24;
    s.view_left = left;
    s.view_top = top;
    return s;
}

/* a draw event on the World Map's client (client coordinates; the screen's changed rectangle likewise) */
static void zs_event(uint16_t op, int32_t l, int32_t t, int32_t r, int32_t b)
{
    ObsDraw d;
    ObsEvent e;
    memset(&d, 0, sizeof d);
    memset(&e, 0, sizeof e);
    d.op = op;
    d.hdc = 0x77u;
    d.screen = 1u;
    d.rect.l = (int16_t)l;
    d.rect.t = (int16_t)t;
    d.rect.r = (int16_t)r;
    d.rect.b = (int16_t)b;
    d.changed.l = (int16_t)(ZS_X + (l < 0 ? 0 : l));
    d.changed.t = (int16_t)(ZS_Y + t);
    d.changed.r = (int16_t)(ZS_X + (r > ZS_CW ? ZS_CW : r));
    d.changed.b = (int16_t)(ZS_Y + b);
    e.type = OBS_DRAW;
    e.hwnd = ZS_HWND;
    e.u.draw = &d;
    pmap_smrect_event(&e);
}

/* a core present of the screen rectangle: g_win converted first (pwin_core), then the map layer's (present.c) */
static void zs_present(int32_t l, int32_t t, int32_t r, int32_t b)
{
    PresentRect pr;
    pr.l = l;
    pr.t = t;
    pr.r = r;
    pr.b = b;
    (void)pwin_core(g_zscr, ZS_W, ZS_H, g_zrgb, &pr);
    pmap_on_core_present(g_zscr, ZS_W, ZS_H, g_zrgb, pr);
}

/* DrawSmTiles: the image (an event), the view's white frame (fl, ft, fr + 2, fb + 2) when `frame` (an event), and
 * the core present of the client; `events` 0: the image without its event (never seen) */
static void zs_draw(const PmapSmMap *s, int frame, int events)
{
    int32_t x;
    int32_t y;
    for (y = 0; y < ZS_CH; y++) {
        for (x = 0; x < ZS_CW; x++) {
            g_zimg[y * ZS_CW + x] = zs_pat(x, y);
            g_zscr[(ZS_Y + y) * ZS_W + ZS_X + x] = zs_pat(x, y);
        }
    }
    if (events) {
        zs_event(OBS_OP_BITBLT, 0, 0, ZS_CW, ZS_CH);
    }
    if (frame) {
        int32_t l = s->fl;
        int32_t t = s->ft;
        int32_t r = s->fr + 2;
        int32_t b = s->fb + 2;
        for (y = t; y < b; y++) {
            for (x = l; x < r; x++) {
                if ((x == l || x == r - 1 || y == t || y == b - 1) && x >= 0 && x < ZS_CW) {
                    g_zscr[(ZS_Y + y) * ZS_W + ZS_X + x] = ZS_INK;
                }
            }
        }
        zs_event(OBS_OP_FRAMERECT, l, t, r, b);
    }
    zs_present(ZS_X, ZS_Y, ZS_X + ZS_CW, ZS_Y + ZS_CH);
}

/* PlotSmMapSquare: a 2 x 2 square of colour c at (x, y), its event and present */
static void zs_plot(int32_t x, int32_t y, uint8_t c)
{
    int32_t i;
    int32_t j;
    for (j = y; j < y + 2; j++) {
        for (i = x; i < x + 2; i++) {
            g_zimg[j * ZS_CW + i] = c;
            g_zscr[(ZS_Y + j) * ZS_W + ZS_X + i] = c;
        }
    }
    zs_event(OBS_OP_BITBLT, x, y, x + 2, y + 2);
    zs_present(ZS_X + x, ZS_Y + y, ZS_X + x + 2, ZS_Y + y + 2);
}

static int64_t zs_floor16(int64_t a)
{
    return a >= 0 ? a / 16 : -((-a + 15) / 16);
}

/* the rectangle expected for the layer's area (scale 2: world pixel X at ox + X / 16), framed as the core frames */
static PresentRect zs_expect(const PmapSmMap *s)
{
    const PmapGeo *g = &pmap_g.geo;
    int64_t ox = s->fl - 2 * s->view_left;
    int64_t oy = s->ft - 2 * s->view_top;
    int64_t l = ox + zs_floor16(g->xo);
    int64_t r = ox - zs_floor16(-((int64_t)g->xo + g->wl));
    int64_t t = oy + zs_floor16(g->yo);
    int64_t b = oy - zs_floor16(-((int64_t)g->yo + g->hl));
    PresentRect o;
    if (t < oy) {
        t = oy;
    }
    if (b > oy + 100) {
        b = oy + 100;
    }
    o.l = (int32_t)l;
    o.t = (int32_t)t;
    o.r = (int32_t)r + 2;
    o.b = (int32_t)b + 2;
    return o;
}

static int zs_on(const PresentRect *o, int32_t x, int32_t y)
{
    int32_t k;
    for (k = -1; k <= 1; k++) {
        int32_t xx = x - 160 * k;
        if (xx >= o->l && xx < o->r && y >= o->t && y < o->b &&
            (xx == o->l || xx == o->r - 1 || y == o->t || y == o->b - 1)) {
            return 1;
        }
    }
    return 0;
}

/* the World Map's pixels of g_win (columns < x_end) that differ from: o's border in the ink over the image without
 * the core's frame (o != NULL), or the screen (o == NULL) */
static int32_t zs_diff(const PresentRect *o, int32_t x_end)
{
    const PresentFrame *f = pwin_frame();
    int32_t n = 0;
    int32_t x;
    int32_t y;
    for (y = 0; y < ZS_CH; y++) {
        for (x = 0; x < x_end; x++) {
            size_t sp = (size_t)(ZS_Y + y) * ZS_W + (size_t)(ZS_X + x);
            uint8_t want = o == NULL ? g_zscr[sp] : zs_on(o, x, y) ? (uint8_t)ZS_INK : g_zimg[y * ZS_CW + x];
            n += f->px[sp] != pmap_g.pal[want];
        }
    }
    return n;
}

static uint32_t zs_px(int32_t x, int32_t y)
{
    return pwin_frame()->px[(size_t)(ZS_Y + y) * ZS_W + (size_t)(ZS_X + x)];
}

static int zs_covers(const PresentRect *a)
{
    return a->l <= ZS_X && a->t <= ZS_Y && a->r >= ZS_X + ZS_CW && a->b >= ZS_Y + ZS_CH;
}

/* S1's relation (the harness's --presented check): the g_win pixels that are not the RGB conversion of the screen
 * and that the patch does not own (pmap_smrect_owns) */
static uint32_t zs_relation(void)
{
    const PresentFrame *f = pwin_frame();
    uint32_t bad = 0u;
    int32_t x;
    int32_t y;
    for (y = 0; y < ZS_H; y++) {
        for (x = 0; x < ZS_W; x++) {
            const uint8_t *c = g_zrgb + 3u * g_zscr[y * ZS_W + x];
            uint32_t want = ((uint32_t)c[0] << 16) | ((uint32_t)c[1] << 8) | c[2];
            if (f->px[(size_t)y * ZS_W + (size_t)x] != want && !pmap_smrect_owns(x, y)) {
                bad++;
            }
        }
    }
    return bad;
}

static void world_map_rect(void)
{
    PmapMap m = map_of(MCX, MCY, MCW, MCH);
    PmapView v = view_of(1600, 512, MCW, MCH);   /* view left 50, top 16 */
    PmapSmMap s = zs_map(66, 50, 16);            /* the core's frame (66, 32, 98, 58) */
    PmapSmMap s2;
    PresentRect o;
    PresentRect e;
    const PmapSmRectDiag *dg;
    uint32_t n;
    int i;
    for (i = 0; i < 256; i++) {
        g_zrgb[3 * i] = (uint8_t)i;
        g_zrgb[3 * i + 1] = (uint8_t)(255 - i);
        g_zrgb[3 * i + 2] = (uint8_t)(i * 3);
    }
    memset(g_zscr, 0, sizeof g_zscr);
    setup(1280, 960, PRESENT_INTEGER, PRESENT_NEAREST, &m, &v);   /* k = 2: Wl 960, Hl 800 at -1 */
    pmap_test_smmap(&s);
    pmap_smrect_test_screen(g_zscr, ZS_W, ZS_H);
    zs_present(0, 0, ZS_W, ZS_H);
    zs_draw(&s, 1, 1);
    dg = pmap_smrect_diag();
    CHECK(dg->draws == 1u && dg->frames == 1u && dg->patches == 0u && !pmap_smrect_rect(&o) &&
              zs_diff(NULL, ZS_CW) == 0 && zs_px(66, 40) == pmap_g.pal[ZS_INK],
          "MZW: level 0: the core's World Map with its own frame (draws %u frames %u patches %u)", (unsigned)dg->draws,
          (unsigned)dg->frames, (unsigned)dg->patches);
    /* -1: larger */
    CHECK(zoom(-2) == 0 && pmap_active(), "MZW: -1");
    e = zs_expect(&s);
    CHECK(pmap_smrect_rect(&o) && memcmp(&o, &e, sizeof o) == 0 && o.l == 51 && o.t == 19 && o.r == 113 && o.b == 72 &&
              memcmp(&dg->rect, &o, sizeof o) == 0,
          "MZW: -1: the layer's area (xo %d yo %d) as FrameRect (51, 19, 113, 72): (%d, %d, %d, %d)",
          (int)pmap_g.geo.xo, (int)pmap_g.geo.yo, (int)o.l, (int)o.t, (int)o.r, (int)o.b);
    CHECK(o.l < 66 && o.t < 32 && o.r > 98 && o.b > 58, "MZW: -1: larger than the core's frame (66, 32, 98, 58)");
    CHECK(dg->patches == 1u && zs_diff(&e, ZS_CW) == 0 && zs_px(66, 40) == pmap_g.pal[zs_pat(66, 40)] &&
              zs_px(51, 40) == pmap_g.pal[ZS_INK] && zs_px(112, 71) == pmap_g.pal[ZS_INK],
          "MZW: -1: the rectangle drawn in the core's frame colour, the core's frame hidden (patches %u, %d differ)",
          (unsigned)dg->patches, (int)zs_diff(&e, ZS_CW));
    CHECK(dg->ink_px == 2u * 62u + 2u * 53u - 4u && dg->hidden_px == 2u * 32u + 2u * 26u - 4u &&
              dg->frame.l == 66 && dg->frame.b == 56 && dg->ox == -34 && dg->oy == 0 && dg->scale == 2,
          "MZW: -1: the whole border drawn (%u), the whole core's frame hidden (%u); the diagnostics' World Map",
          (unsigned)dg->ink_px, (unsigned)dg->hidden_px);
    CHECK(zs_covers(&pwin_frame()->damage) && pmap_g.restore_set && zs_covers(&pmap_g.restore),
          "MZW: the Windows frame's damage and the layer's restore cover the World Map");
    CHECK(zs_relation() == 0u && pmap_smrect_owns(ZS_X + 51, ZS_Y + 40) && pmap_smrect_owns(ZS_X + 66, ZS_Y + 40) &&
              !pmap_smrect_owns(ZS_X + 80, ZS_Y + 45) && !pmap_smrect_owns(ZS_X + 200, ZS_Y + 40),
          "MZW: -1: g_win is the screen's RGB but for the pixels the patch owns (the border, the hidden frame)");
    /* presents: one over the core's frame patches again, one beside the World Map patches nothing */
    zs_present(ZS_X + 66, ZS_Y + 32, ZS_X + 70, ZS_Y + 33);
    CHECK(dg->patches == 2u && zs_diff(&e, ZS_CW) == 0, "MZW: a present over the client: patched again (%u)",
          (unsigned)dg->patches);
    zs_present(400, 0, 410, 10);
    CHECK(dg->patches == 2u, "MZW: a present beside the World Map: nothing (%u)", (unsigned)dg->patches);
    pmap_smrect_update();
    CHECK(dg->patches == 2u, "MZW: the layer's update without a change: nothing (%u)", (unsigned)dg->patches);
    /* a square plotted over the core's frame (a blink): the square, not the frame */
    zs_plot(70, 32, 77u);
    CHECK(zs_diff(&e, ZS_CW) == 0 && zs_px(70, 32) == pmap_g.pal[77] && zs_px(71, 33) == pmap_g.pal[77],
          "MZW: a plotted square over the core's frame shows as plotted");
    /* back to 0: the screen, the core's frame again */
    n = dg->patches;
    CHECK(zoom(0) == 0 && dg->patches == n + 1u && zs_diff(NULL, ZS_CW) == 0 && !pmap_smrect_rect(&o) &&
              zs_px(66, 40) == pmap_g.pal[ZS_INK],
          "MZW: back to 0: the core's World Map as drawn (patches %u)", (unsigned)dg->patches);
    zs_present(ZS_X, ZS_Y, ZS_X + ZS_CW, ZS_Y + ZS_CH);
    CHECK(dg->patches == n + 1u, "MZW: at 0 a present patches nothing");
    CHECK(zs_relation() == 0u && !pmap_smrect_owns(ZS_X + 51, ZS_Y + 40) && !pmap_smrect_owns(ZS_X + 66, ZS_Y + 40),
          "MZW: at 0 the patch owns no pixel, g_win is the screen's RGB");
    /* +1: smaller */
    CHECK(zoom(2) == 0 && pmap_active(), "MZW: +1");
    e = zs_expect(&s);
    CHECK(pmap_smrect_rect(&o) && memcmp(&o, &e, sizeof o) == 0 && o.l >= 66 && o.t >= 32 && o.r <= 98 &&
              o.b <= 58 && o.r - o.l < 32 && o.b - o.t < 26 && zs_diff(&e, ZS_CW) == 0 &&
              zs_px(66, 40) == pmap_g.pal[zs_pat(66, 40)],
          "MZW: +1: a smaller rectangle inside the core's frame (%d, %d, %d, %d), the core's frame hidden", (int)o.l,
          (int)o.t, (int)o.r, (int)o.b);
    /* -1 at another World Map: the rectangle across the image's east-west edge (the wrap copy) */
    CHECK(zoom(-2) == 0 && pmap_active(), "MZW: -1 again");
    s2 = zs_map(10, 50, 16);                     /* the core's frame (10, 32, 42, 58): the image's origin -90 */
    pmap_test_smmap(&s2);
    zs_draw(&s2, 1, 1);
    e = zs_expect(&s2);
    CHECK(pmap_smrect_rect(&o) && memcmp(&o, &e, sizeof o) == 0 && o.l == -5 && o.r == 57 &&
              zs_diff(&e, ZS_CW) == 0 && zs_px(155, 40) == pmap_g.pal[ZS_INK] &&
              zs_px(10, 40) == pmap_g.pal[zs_pat(10, 40)],
          "MZW: -1 across the edge: the border at x -5 shows at 155 (%d, %d, %d, %d)", (int)o.l, (int)o.t, (int)o.r,
          (int)o.b);
    /* a window over the right half: only the visible region is written */
    s2.vis[0].r = 80;
    pmap_test_smmap(&s2);
    zs_present(ZS_X, ZS_Y, ZS_X + ZS_CW, ZS_Y + ZS_CH);
    CHECK(zs_diff(&e, 80) == 0 && zs_px(155, 40) == pmap_g.pal[g_zscr[(ZS_Y + 40) * ZS_W + ZS_X + 155]],
          "MZW: the visible region only: the covered part keeps the screen's pixels");
    /* the World Map no longer drawn (hidden, data->visible 0): the screen once, then nothing */
    s2.vis[0].r = 160;
    s2.drawn = 0u;
    pmap_test_smmap(&s2);
    n = dg->patches;
    zs_present(ZS_X, ZS_Y, ZS_X + ZS_CW, ZS_Y + ZS_CH);
    zs_present(ZS_X, ZS_Y, ZS_X + ZS_CW, ZS_Y + ZS_CH);
    CHECK(dg->patches == n + 1u && zs_diff(NULL, ZS_CW) == 0, "MZW: not drawn: the screen once (patches %u from %u)",
          (unsigned)dg->patches, (unsigned)n);
    /* a frame never seen without the core's frame (no image event): kept, counted */
    setup(1280, 960, PRESENT_INTEGER, PRESENT_NEAREST, &m, &v);
    pmap_test_smmap(&s);
    pmap_smrect_test_screen(g_zscr, ZS_W, ZS_H);
    zs_present(0, 0, ZS_W, ZS_H);
    zs_draw(&s, 1, 0);
    CHECK(zoom(-2) == 0 && dg->draws == 0u && dg->frames == 1u && dg->unknown > 0u &&
              zs_px(70, 32) == pmap_g.pal[ZS_INK] && zs_px(51, 40) == pmap_g.pal[ZS_INK],
          "MZW: the core's frame over pixels never seen is kept (unknown %u)", (unsigned)dg->unknown);
    pmap_test_smmap(NULL);
    pmap_smrect_test_screen(NULL, 0, 0);
}

/* ---- limits (4.3) ------------------------------------------------------------------------------ */
static void limits(void)
{
    PmapMap m = map_of(MCX, MCY, 180, MCH);
    PmapView v = view_of(640, 320, 180, MCH);
    const char *why = "";
    setup(640, 480, PRESENT_INTEGER, PRESENT_NEAREST, &m, &v);
    CHECK(pmap_request_zoom(lv(2), 0, 0, 0, &why) == -1 && strcmp(why, "map window too small") == 0 &&
              pmap_level() == 0,
          "+2 refused below 192 client pixels at k = 1: %s", why);
    CHECK(!pmap_in_refused() && zoom(1) == 0 && pmap_level() == lv(1) && pmap_active() && !pmap_in_refused(),
          "+1 (3/2) at 180 wide (120 world pixels): one more step in (+2) refused");
    CHECK(zoom(0) == 0 && pmap_zoom_command(PI_CMD_ZOOM_IN, 9, 0, 0, 0, &why) == 0 && pmap_level() == PMAP_ZOOM_IN - 1 &&
              pmap_in_refused() && pmap_zoom_command(PI_CMD_ZOOM_IN, 1, 0, 0, 0, &why) == -1 &&
              pmap_level() == PMAP_ZOOM_IN - 1,
          "the steps in from 0 at 180 wide: +1, then +2 refused (%s)", why);
    (void)zoom(0);
    CHECK(pmap_request_zoom(lv(3), 0, 0, 0, &why) == -1 && strcmp(why, "there is no such zoom level") == 0 &&
              pmap_request_zoom(lv(-3), 0, 0, 0, &why) == -1,
          "levels 3 and -3 refused: %s", why);
    m = map_of(MCX, MCY, 120, MCH);
    v = view_of(640, 320, 120, MCH);
    setup(640, 480, PRESENT_INTEGER, PRESENT_NEAREST, &m, &v);
    CHECK(!pmap_in_refused() && pmap_request_zoom(lv(1), 0, 0, 0, &why) == -1 && pmap_level() == 0,
          "3/2 refused below 144 client pixels at k = 1, one step in not: %s", why);
    m = map_of(MCX, MCY, 100, MCH);
    v = view_of(640, 320, 100, MCH);
    setup(640, 480, PRESENT_INTEGER, PRESENT_NEAREST, &m, &v);
    CHECK(pmap_in_refused() && pmap_zoom_command(PI_CMD_ZOOM_IN, 1, 0, 0, 0, &why) == -1 && pmap_level() == 0,
          "ZF: the first step in refused below 105 client pixels at k = 1: %s", why);
    m = map_of(MCX, MCY, MCW, MCH);
    v = view_of(640, 320, MCW, MCH);
    setup(640, 480, PRESENT_INTEGER, PRESENT_NEAREST, &m, &v);
    CHECK(!pmap_in_refused() && zoom(2) == 0 && pmap_active(), "+1 at 480 x 400");
    m = map_of(MCX, MCY, 150, MCH);
    v = view_of(640, 320, 150, MCH);
    pmap_test_map(&m, &v, -1);
    CHECK(!overlay() && pmap_level() == 0, "a resize below 192 drops +1 to 0");
    {
        /* the restore: the base frame is given back where the layer was */
        PresentRect r;
        CHECK(pmap_restore(&r) == 0 || (r.l == MCX && r.r == MCX + MCW),
              "the base frame given back over the old client");
    }
}

/* ---- input (12.1) ------------------------------------------------------------------------------ */
static void input(void)
{
    PmapMap m = map_of(MCX, MCY, MCW, MCH);
    PmapView v = view_of(640, 320, MCW, MCH);
    const PmapGeo *g = &pmap_g.geo;
    PmapPt p;
    PiOut o;
    int32_t hx;
    int ok = 1;
    memset(&p, 0, sizeof p);
    setup(640, 480, PRESENT_INTEGER, PRESENT_NEAREST, &m, &v);
    CHECK(zoom(2) == 0, "+1");
    /* exact at square edges: the host pixels of world column 768 (a square's first) and 767 */
    for (hx = g->rc.l; hx < g->rc.r; hx++) {
        int64_t x = pmap_geo_x(g, hx);
        ok = ok && pmap_layer_point(hx, MCY + 100, &p) && p.kind == PMAP_PT_VIEW &&
             p.sx == MCX + (x - v.xv);
        if (x == 768) {
            ok = ok && p.sx == MCX + 128;
        }
    }
    CHECK(ok, "+1: every host column's point is the client pixel of its world pixel, exact at the "
              "square edges");
    /* covered: the client's left 200 pixels visible only; at +1 host 320..359 show client 200..219 */
    m = map_of(MCX, MCY, MCW, MCH);
    m.vis[0].r = MCX + 200;
    setup(640, 480, PRESENT_INTEGER, PRESENT_NEAREST, &m, &v);
    CHECK(zoom(2) == 0 && pmap_layer_point(340, MCY + 100, &p) && p.kind == PMAP_PT_COVERED &&
              p.sx == MCX + 199,
          "+1: a covered point clamps to the nearest visible client pixel (%d)", (int)p.sx);
    pi_arrive_mouse(HOST_EV_LBUTTONDOWN, 340, MCY + 100, T_MKL, &o);
    CHECK(o.n == 0 && o.capture == PI_CAPTURE_TAKE, "a press on a covered point is not delivered");
    pi_arrive_mouse(HOST_EV_LBUTTONUP, 340, MCY + 100, 0, &o);
    CHECK(o.n == 0, "nor its release");
    pi_arrive_mouse(HOST_EV_LBUTTONDOWN, 200, MCY + 100, T_MKL, &o);
    CHECK(o.n == 1 && o.ev[0].frame == PI_FRAME_LAYER && pmap_layer_point(200, MCY + 100, &p) &&
              o.ev[0].x == p.sx && o.ev[0].y == p.sy,
          "a press in view: frame 3 at the client point");
    pi_arrive_mouse(HOST_EV_LBUTTONUP, 200, MCY + 100, 0, &o);
    /* -1: the ring left of the view; moves clamp to the view's nearest client point */
    m = map_of(MCX, MCY, MCW, MCH);
    setup(640, 480, PRESENT_INTEGER, PRESENT_NEAREST, &m, &v);
    CHECK(zoom(-2) == 0 && pmap_layer_point(MCX + 10, MCY + 200, &p) && p.kind == PMAP_PT_RING &&
              p.sx == MCX && p.sy == MCY + 200 && p.col == (400 + 20) / 32 && p.row == (120 + 400) / 32,
          "-1: a ring square (%d, %d), its point clamped to the client's edge %d", (int)p.col,
          (int)p.row, (int)p.sx);
    pi_arrive_mouse(HOST_EV_LBUTTONDOWN, MCX + 10, MCY + 200, T_MKL, &o);
    CHECK(o.n == 1 && o.ev[0].frame == PI_FRAME_RING && o.ev[0].x == p.col && o.ev[0].y == p.row,
          "a left press on the ring: frame 4 with the square");
    pi_arrive_mouse(HOST_EV_MOUSEMOVE, 300, 200, T_MKL, &o);
    CHECK(o.n == 1 && o.ev[0].frame == PI_FRAME_RING, "its moves: frame 4");
    pi_arrive_mouse(HOST_EV_LBUTTONUP, 300, 200, 0, &o);
    CHECK(o.n == 1 && o.ev[0].frame == PI_FRAME_RING && o.ev[0].type == HOST_EV_LBUTTONUP,
          "its release: frame 4");
    pi_arrive_mouse(HOST_EV_RBUTTONDOWN, MCX + 10, MCY + 200, T_MKR, &o);
    CHECK(o.n == 0, "a right press on the ring is not delivered");
    pi_arrive_mouse(HOST_EV_RBUTTONUP, MCX + 10, MCY + 200, 0, &o);
    /* poles: a view at the north pole and a layer taller than the world */
    {
        PmapGeo *wg = &pmap_g.geo;
        wg->yo = -64;                          /* two pole rows above (a synthetic origin) */
        CHECK(pmap_layer_point(MCX + 200, MCY, &p) && p.kind == PMAP_PT_POLE,
              "beyond the poles: kind pole");
        pi_arrive_mouse(HOST_EV_LBUTTONDOWN, MCX + 200, MCY, T_MKL, &o);
        CHECK(o.n == 0, "a press beyond the poles is not delivered");
        pi_arrive_mouse(HOST_EV_LBUTTONUP, MCX + 200, MCY, 0, &o);
    }
    CHECK(!pmap_layer_point(5, 5, &p) && p.kind == PMAP_PT_NONE, "off the layer: none");
    /* capture loss with one button latched on the view and the other off the layer: each release
     * keeps its own action's point and frame (D3b2 review finding 10, for M) */
    setup(640, 480, PRESENT_INTEGER, PRESENT_NEAREST, &m, &v);
    CHECK(zoom(2) == 0 && pmap_layer_point(200, MCY + 100, &p) && p.kind == PMAP_PT_VIEW, "+1 again");
    pi_arrive_mouse(HOST_EV_LBUTTONDOWN, 200, MCY + 100, T_MKL, &o);
    pi_arrive_mouse(HOST_EV_RBUTTONDOWN, 5, 5, T_MKL | T_MKR, &o);
    CHECK(o.n == 1 && o.ev[0].frame == PI_FRAME_WINDOWS && o.ev[0].x == 5, "a right press off the layer");
    pi_arrive_capture_lost(&o);
    CHECK(o.n == 2 && o.ev[0].type == HOST_EV_LBUTTONUP && o.ev[0].frame == PI_FRAME_LAYER &&
              o.ev[0].x == p.sx && o.ev[0].y == p.sy && o.ev[1].type == HOST_EV_RBUTTONUP &&
              o.ev[1].frame == PI_FRAME_WINDOWS && o.ev[1].x == 5 && o.ev[1].y == 5,
          "capture loss: the left release at its view point (frame 3), the right at its own (frame 0)");
    /* the layer goes during a held view press: the remaining parts take the visible frame's point */
    setup(640, 480, PRESENT_INTEGER, PRESENT_NEAREST, &m, &v);
    CHECK(zoom(2) == 0, "+1 once more");
    pi_arrive_mouse(HOST_EV_LBUTTONDOWN, 200, MCY + 100, T_MKL, &o);
    CHECK(o.n == 1 && o.ev[0].frame == PI_FRAME_LAYER, "a view press");
    CHECK(zoom(0) == 0 && !pmap_active(), "the layer goes (level 0)");
    pi_arrive_mouse(HOST_EV_MOUSEMOVE, 210, MCY + 110, T_MKL, &o);
    CHECK(o.n == 1 && o.ev[0].frame == PI_FRAME_WINDOWS && o.ev[0].x == 210 && o.ev[0].y == MCY + 110,
          "its move: the base frame's point (%d, %d), frame %d", (int)o.ev[0].x, (int)o.ev[0].y,
          (int)o.ev[0].frame);
    pi_arrive_mouse(HOST_EV_LBUTTONUP, 210, MCY + 110, 0, &o);
    CHECK(o.n == 1 && o.ev[0].frame == PI_FRAME_WINDOWS && o.ev[0].x == 210, "its release too");
    /* a show that is not a core present evaluates the layer again (5.2): the options change */
    CHECK(zoom(2) == 0 && pmap_g.geo.L.policy == PRESENT_INTEGER, "+1 under integer");
    present_set_options(PRESENT_FIT, PRESENT_NEAREST, PRESENT_SQUARE);
    CHECK(pmap_active() && pmap_g.geo.L.policy == PRESENT_FIT,
          "a policy change makes the geometry again at its own show");
}

/* ---- the frame-4 translation (12.2) ------------------------------------------------------------ */
static PmapSmMap sm_of(int32_t fr, int32_t scale)
{
    PmapSmMap s;
    memset(&s, 0, sizeof s);
    s.usable = 1u;
    s.cx = 0;
    s.cy = 300;
    s.cw = 160;
    s.ch = 100;
    s.nvis = 1;
    s.vis[0].l = 0;
    s.vis[0].t = 300;
    s.vis[0].r = 160;
    s.vis[0].b = 400;
    s.fl = 0;
    s.ft = 0;
    s.fr = fr;
    s.fb = 100;
    s.scale = scale;
    s.view_left = 10;
    s.view_top = 20;
    s.cols = 15;
    s.rows = 12;
    return s;
}

static HostEvent ring_ev(uint16_t type, int16_t col, int16_t row, uint16_t buttons)
{
    HostEvent e;
    memset(&e, 0, sizeof e);
    e.type = type;
    e.x = col;
    e.y = row;
    e.buttons = buttons;
    e.frame = PI_FRAME_RING;
    return e;
}

/* the core's CenterMapOnSmMapClick: the view it sets for a click at client (x, y) */
static void core_click(const PmapSmMap *s, int32_t x, int32_t y, int32_t *left, int32_t *top)
{
    int32_t dx = ((s->fl + s->fr) / 2 - x) / s->scale;
    int32_t dy = ((s->ft + s->fb) / 2 - y) / s->scale;
    *left = ((s->view_left - dx) % 80 + 80) % 80;
    *top = s->view_top - dy;
}

static void translation(void)
{
    static const int32_t cases[][4] = {
        /* frame right, scale, col, row */
        {160, 1, 30, 25}, {160, 2, 30, 25}, {101, 1, 47, 22}, {101, 2, 3, 30}, {100, 2, 47, 26},
        {160, 1, 77, 20}, {160, 2, 0, 27}};
    HostEvent out[PI_MAX_OUT];
    HostEvent e;
    PmapSmMap s;
    size_t i;
    pmap_reset();
    for (i = 0; i < sizeof cases / sizeof cases[0]; i++) {
        int n;
        int32_t left = 0;
        int32_t top = 0;
        s = sm_of(cases[i][0], cases[i][1]);
        pmap_test_smmap(&s);
        e = ring_ev(HOST_EV_LBUTTONDOWN, (int16_t)cases[i][2], (int16_t)cases[i][3], T_MKL);
        n = pmap_filter_ring(&e, out, PI_MAX_OUT);
        if (n == 2) {
            core_click(&s, out[1].x - s.cx, out[1].y - s.cy, &left, &top);
        }
        CHECK(n == 2 && out[0].type == HOST_EV_MOUSEMOVE && out[1].type == HOST_EV_LBUTTONDOWN &&
                  out[0].x == out[1].x && out[0].y == out[1].y && out[0].frame == 0 &&
                  out[1].frame == 0 && (out[0].buttons & T_MKL) == 0 && out[1].x >= s.cx &&
                  out[1].x < s.cx + s.cw && out[1].y >= s.cy && out[1].y < s.cy + s.ch &&
                  left == (cases[i][2] - s.cols / 2 + 80) % 80 && top == cases[i][3] - s.rows / 2,
              "frame %d scale %d square (%d, %d): the click (%d, %d) recentres at left %d top %d",
              (int)cases[i][0], (int)cases[i][1], (int)cases[i][2], (int)cases[i][3],
              n == 2 ? (int)out[1].x : -1, n == 2 ? (int)out[1].y : -1, (int)left, (int)top);
        e.type = HOST_EV_LBUTTONUP;
        e.buttons = 0;
        (void)pmap_filter_ring(&e, out, PI_MAX_OUT);
    }
    {
        /* both representatives: frame 0..100, scale 2: deltaX 30 is outside (50 - 60 < 0), so the
         * representative -50 (50 + 100 = 150) is used */
        int n;
        int32_t left = 0;
        int32_t top = 0;
        s = sm_of(100, 2);
        pmap_test_smmap(&s);
        e = ring_ev(HOST_EV_LBUTTONDOWN, (int16_t)(10 + 7 - 30), 26, T_MKL);
        e.x = (int16_t)((e.x + 80) % 80);
        n = pmap_filter_ring(&e, out, PI_MAX_OUT);
        if (n == 2) {
            core_click(&s, out[1].x - s.cx, out[1].y - s.cy, &left, &top);
        }
        CHECK(n == 2 && out[1].x == 150 && left == (e.x - 7 + 80) % 80,
              "the second representative: click x %d, left %d", n == 2 ? (int)out[1].x : -1,
              (int)left);
        e.type = HOST_EV_LBUTTONUP;
        (void)pmap_filter_ring(&e, out, PI_MAX_OUT);
    }
    /* the hidden and the covered small map: consumed */
    s = sm_of(160, 2);
    s.usable = 0u;
    pmap_test_smmap(&s);
    e = ring_ev(HOST_EV_LBUTTONDOWN, 30, 25, T_MKL);
    CHECK(pmap_filter_ring(&e, out, PI_MAX_OUT) == 0, "a hidden small map: the press consumed");
    e.type = HOST_EV_LBUTTONUP;
    CHECK(pmap_filter_ring(&e, out, PI_MAX_OUT) == 0, "and its release");
    s = sm_of(160, 2);
    s.vis[0].r = 10;                           /* only its left 10 pixels visible */
    pmap_test_smmap(&s);
    e = ring_ev(HOST_EV_LBUTTONDOWN, 30, 25, T_MKL);
    CHECK(pmap_filter_ring(&e, out, PI_MAX_OUT) == 0, "a covered small-map point: consumed");
    e.type = HOST_EV_LBUTTONUP;
    (void)pmap_filter_ring(&e, out, PI_MAX_OUT);
    /* pmap_filter_ring's sequence (RV2-3, RV2-6) */
    s = sm_of(160, 2);
    pmap_test_smmap(&s);
    e = ring_ev(HOST_EV_LBUTTONDOWN, 30, 25, T_MKL);
    {
        int16_t px;
        int16_t py;
        CHECK(pmap_filter_ring(&e, out, PI_MAX_OUT) == 2, "a ring press: the move and the press");
        px = out[1].x;
        py = out[1].y;
        e.type = HOST_EV_MOUSEMOVE;
        CHECK(pmap_filter_ring(&e, out, PI_MAX_OUT) == 0, "its frame-4 moves give nothing");
        e.type = HOST_EV_LBUTTONUP;
        e.x = 79;                              /* the release from anywhere: its square is the press's */
        e.buttons = 0;
        CHECK(pmap_filter_ring(&e, out, PI_MAX_OUT) == 1 && out[0].type == HOST_EV_LBUTTONUP &&
                  out[0].x == px && out[0].y == py && out[0].frame == 0,
              "its release at the press's small-map point");
        CHECK(pmap_filter_ring(&e, out, PI_MAX_OUT) == 0, "a release without a delivered press: nothing");
    }
    e = ring_ev(HOST_EV_LBUTTONDOWN, 30, 25, T_MKL | T_MKR);
    CHECK(pmap_filter_ring(&e, out, PI_MAX_OUT) == 2 && out[0].buttons == T_MKR &&
              out[1].buttons == (T_MKL | T_MKR),
          "a ring press with the right button held: the move keeps it, without the left");
    e.type = HOST_EV_LBUTTONUP;
    e.buttons = T_MKR;
    (void)pmap_filter_ring(&e, out, PI_MAX_OUT);
    e = ring_ev(HOST_EV_RBUTTONDOWN, 30, 25, T_MKR);
    CHECK(pmap_filter_ring(&e, out, PI_MAX_OUT) == 0, "a right press: never delivered");
    e.type = HOST_EV_RBUTTONUP;
    CHECK(pmap_filter_ring(&e, out, PI_MAX_OUT) == 0, "nor its release");
    pmap_test_smmap(NULL);
}

/* ---- the wheel (12.3) and the chords (13) ------------------------------------------------------ */
static void wheel(void)
{
    static const int16_t deltas[] = {40, 40, 40, 120, -240, 80, -40, 80, 360};
    static const int cmds[] = {PI_CMD_NONE, PI_CMD_NONE, PI_CMD_ZOOM_IN, PI_CMD_ZOOM_IN,
                               PI_CMD_ZOOM_OUT, PI_CMD_NONE, PI_CMD_NONE, PI_CMD_ZOOM_IN,
                               PI_CMD_ZOOM_IN};
    static const int steps[] = {0, 0, 1, 1, 2, 0, 0, 1, 3};
    PmapMap m = map_of(MCX, MCY, MCW, MCH);
    PmapView v = view_of(640, 320, MCW, MCH);
    PiOut o;
    size_t i;
    int ok = 1;
    setup(640, 480, PRESENT_INTEGER, PRESENT_NEAREST, &m, &v);
    CHECK(pmap_hit(MCX + 5, MCY + 5) && !pmap_hit(5, 5), "level 0: the map client's host region hits");
    for (i = 0; i < sizeof deltas / sizeof deltas[0]; i++) {
        pi_arrive_wheel(MCX + 100, MCY + 100, deltas[i], &o);
        ok = ok && o.n == 0 && o.cmd == cmds[i] && (o.cmd == PI_CMD_NONE || (o.cmd_steps == steps[i] &&
                                                     o.cmd_at && o.cmd_hx == MCX + 100));
    }
    CHECK(ok, "the wheel: 40, 40, 40 one step in; 120 in; -240 two out; 80, -40, 80 one in; 360 "
              "three; forward zooms in, the anchor the wheel's point, never an event");
    pi_arrive_wheel(MCX + 100, MCY + 100, 80, &o);
    pi_arrive_wheel(5, 5, 80, &o);
    CHECK(o.cmd == PI_CMD_NONE, "elsewhere: ignored");
    pi_arrive_wheel(MCX + 100, MCY + 100, 80, &o);
    CHECK(o.cmd == PI_CMD_NONE, "and the sum cleared (80 alone)");
    {
        const char *why = "";
        int l;
        int okl = pmap_zoom_command(PI_CMD_ZOOM_IN, 20, 1, MCX + 100, MCY + 100, &why) == 0 &&
                  pmap_level() == PMAP_ZOOM_IN && pmap_zoom_command(PI_CMD_ZOOM_IN, 1, 0, 0, 0, &why) == 1;
        for (l = PMAP_ZOOM_IN - 1; l >= PMAP_ZOOM_OUT; l--) {
            okl = okl && pmap_zoom_command(PI_CMD_ZOOM_OUT, 1, 0, 0, 0, &why) == 0 && pmap_level() == l;
        }
        CHECK(okl && pmap_zoom_command(PI_CMD_ZOOM_OUT, 1, 0, 0, 0, &why) == 1 && pmap_level() == PMAP_ZOOM_OUT &&
                  pmap_zoom_command(PI_CMD_ZOOM_IN, 9, 0, 0, 0, &why) == 0 && pmap_level() == PMAP_ZOOM_OUT + 9 &&
                  pmap_zoom_command(PI_CMD_ZOOM_RESET, 1, 0, 0, 0, &why) == 0 && pmap_level() == 0,
              "one step a command, repeatable each way; the steps clamp to -7..+7; an unchanged level answers 1");
    }
    {
        /* the chords: Ctrl+Shift+Plus / Minus / 0 (main row and keypad), a repeat gives no command,
         * nothing reaches the game */
        static const unsigned vks[] = {0xBBu, 0x6Bu, 0xBDu, 0x6Du, 0x30u, 0x60u};
        static const int want[] = {PI_CMD_ZOOM_IN, PI_CMD_ZOOM_IN, PI_CMD_ZOOM_OUT, PI_CMD_ZOOM_OUT,
                                   PI_CMD_ZOOM_RESET, PI_CMD_ZOOM_RESET};
        PiKey k;
        int okc = 1;
        for (i = 0; i < 6; i++) {
            memset(&k, 0, sizeof k);
            k.down = 1u;
            k.vk = 0x11u;
            k.scan = 0x1Du;
            pi_arrive_key(&k, &o);
            okc = okc && o.n == 0;
            k.vk = 0x10u;
            k.scan = 0x2Au;
            k.mods = PI_CTRL;
            pi_arrive_key(&k, &o);
            okc = okc && o.n == 0;
            k.vk = (uint16_t)vks[i];
            k.scan = 0x0Du;
            k.mods = PI_CTRL | PI_SHIFT;
            pi_arrive_key(&k, &o);
            okc = okc && o.n == 0 && o.cmd == want[i] && o.cmd_steps == 1 && !o.cmd_at;
            k.repeat = 1u;
            pi_arrive_key(&k, &o);
            okc = okc && o.n == 0 && o.cmd == PI_CMD_NONE;
            k.down = 0u;
            k.repeat = 0u;
            pi_arrive_key(&k, &o);
            okc = okc && o.n == 0;
            k.vk = 0x10u;
            k.scan = 0x2Au;
            pi_arrive_key(&k, &o);
            okc = okc && o.n == 0;
            k.vk = 0x11u;
            k.scan = 0x1Du;
            pi_arrive_key(&k, &o);
            okc = okc && o.n == 0;
        }
        CHECK(okc, "the zoom chords: a command each, repeats none, no event reaches the game");
        memset(&k, 0, sizeof k);
        k.down = 1u;
        k.vk = 0xBBu;
        k.scan = 0x0Du;
        pi_arrive_key(&k, &o);
        CHECK(o.n == 1 && o.ev[0].type == HOST_EV_KEYDOWN && o.ev[0].vk == 0xBBu && o.cmd == PI_CMD_NONE,
              "a plain = reaches the game");
        k.down = 0u;
        pi_arrive_key(&k, &o);
        CHECK(o.n == 1 && o.ev[0].type == HOST_EV_KEYUP, "and its release");
    }
}

/* ---- the Windows rules on synthetic snapshots (Mb1; draft D 16.1, the last items) -------------- */
static PmapSnap g_sn;
static PmapSrc g_src;

/* terrain t at square (x, y): the terrain layer holds the colour, g_terrainByMapColor maps colour t
 * to terrain t here */
static void put_terrain(int x, int y, int t)
{
    g_sn.scr[y * 320 + x] = (uint8_t)t;
}

/* the human's known improvements (x + 80: low nibble at y + 100, high at y + 150) */
static void put_known(int x, int y, int bits)
{
    g_sn.scr[(y + 100) * 320 + x + 80] = (uint8_t)(bits & 15);
    g_sn.scr[(y + 150) * 320 + x + 80] = (uint8_t)(bits >> 4);
}

static void put_unit(int civ, int u, int x, int y, int type, int status, int next)
{
    uint8_t *r = g_sn.units + 12 * (128 * civ + u);
    r[0] = (uint8_t)status;
    r[1] = (uint8_t)x;
    r[2] = (uint8_t)y;
    r[3] = (uint8_t)type;
    r[6] = 0xFFu;
    r[9] = (uint8_t)(1u << civ);
    r[10] = (uint8_t)next;
    r[11] = 0xFFu;
}

static void put_type(int type, int domain, int defense)
{
    g_sn.unit_types[22 * type + 2] = (uint8_t)domain;
    g_sn.unit_types[22 * type + 0x0A] = (uint8_t)defense;
}

static void snap_reset(int fill)
{
    static const int16_t dx[9] = {0, 0, 1, 1, 1, 0, -1, -1, -1};
    static const int16_t dy[9] = {0, -1, -1, 0, 1, 1, 1, 0, -1};
    int i;
    int x;
    int y;
    memset(&g_sn, 0, sizeof g_sn);
    for (i = 0; i < 256; i++) {
        g_sn.tbm[i] = (int16_t)i;
    }
    memcpy(g_sn.dir_dx, dx, sizeof dx);
    memcpy(g_sn.dir_dy, dy, sizeof dy);
    for (x = 0; x < 80; x++) {
        for (y = 0; y < 50; y++) {
            put_terrain(x, y, fill);
        }
    }
    for (i = 0; i < 128; i++) {
        g_sn.cities[28 * i + 6] = 0xFFu;            /* free city slots */
    }
    for (i = 0; i < 8 * 128; i++) {
        g_sn.units[12 * i + 3] = 0xFFu;             /* free unit slots */
    }
    for (i = 0; i < 24; i++) {
        g_sn.terrain_types[8 * i + 1] = 2;          /* defence x1 */
    }
    memset(g_sn.vis, 0xFF, sizeof g_sn.vis);
    g_sn.gen = 1u;
    pmap_src_snap(&g_src, &g_sn);
}

static int special_at(int seed, int x, int y)
{
    int v = seed + (x >> 2) * 13 + (y >> 2) * 11;
    return y > 1 && y < 48 && ((x & 3) << 2) + (y & 3) == (v & 15);
}

static void rules(void)
{
    uint32_t k;
    int x;
    int y;
    int civ = -1;
    /* ocean, no land around: bit 30, no pattern, no mask (seed 0: no special at (10, 10)) */
    snap_reset(10);
    CHECK(mw_terrain(&g_src, 10, 10) == 10 && mw_key(&g_src, 10, 10) == 0x40000000u,
          "open ocean key %08x", mw_key(&g_src, 10, 10));
    /* the whole-tile coast patterns: land E, SE, S -> mask 0x1C -> pattern 1 */
    put_terrain(11, 10, 2);
    put_terrain(11, 11, 2);
    put_terrain(10, 11, 2);
    k = mw_key(&g_src, 10, 10);
    CHECK(k == (9u << 27), "coast pattern 1 key %08x", k);
    /* one land neighbour (E): mask 0x04, no pattern, the 9-bit circular mask 0x10 */
    snap_reset(10);
    put_terrain(11, 10, 2);
    k = mw_key(&g_src, 10, 10);
    CHECK(k == 0x40000100u, "coast mask key %08x", k);
    /* land rows beyond the poles do not count (IsOnMap(0, y)); a river mouth (N) does */
    snap_reset(10);
    put_terrain(10, 9, 11);
    k = mw_key(&g_src, 10, 10);
    CHECK(k == ((0x88u << 23) | 0x40u), "river mouth N (and the N land bit) key %08x", k);
    CHECK((mw_key(&g_src, 10, 0) & 0x0FFFFFF0u) == 0u, "the row above the map is ocean, not land");
    /* a river with river neighbours N and S and the variant bit (pixel (x, y + 150) bit 3) */
    snap_reset(2);
    put_terrain(10, 10, 11);
    put_terrain(10, 9, 11);
    put_terrain(10, 11, 10);
    g_sn.scr[(10 + 150) * 320 + 10] = 8u;
    k = mw_key(&g_src, 10, 10);
    CHECK(k == (0x35u << 23), "river index with the 0x10 bit key %08x", k);
    /* grassland with all four same-terrain neighbours and the shield ((7x + 11y) & 2 == 0) */
    snap_reset(2);
    k = mw_key(&g_src, 10, 10);
    CHECK(k == (31u << 23), "grassland mask and shield key %08x", k);
    /* road and railroad, linked by rail to N only */
    put_known(10, 10, 0x18);
    put_known(10, 9, 0x18);
    k = mw_key(&g_src, 10, 10);
    CHECK(k == (((251u << 16) | (3u << 14)) << 4), "road links key %08x", k);
    /* a road neighbour without rail: the road bit only */
    put_known(10, 9, 0x08);
    k = mw_key(&g_src, 10, 10);
    CHECK(k == (((251u << 16) | (2u << 14)) << 4), "road link key %08x", k);
    /* mine, pollution, fortress; the mine and irrigation only in draw mode 0 */
    put_known(10, 9, 0);
    put_known(10, 10, 0x04 | 0x40 | 0x20 | 0x02);
    k = mw_key(&g_src, 10, 10);
    CHECK(k == (((((31u + 0x40u) << 3) + 4u) << 20) | 9u), "mine/pollution/fortress key %08x", k);
    g_sn.draw_mode = 1;
    pmap_src_snap(&g_src, &g_sn);
    k = mw_key(&g_src, 10, 10);
    CHECK(k == ((((31u << 3) + 4u) << 20) | 1u), "draw mode 1: no mine, no irrigation key %08x", k);
    /* the special resource and the hut by the seed (rows 2..47) */
    snap_reset(2);
    g_sn.seed = 5;
    pmap_src_snap(&g_src, &g_sn);
    for (x = 0, y = 2; x < 80 && !special_at(5, x, y); x++) {
    }
    CHECK(x < 80 && (mw_key(&g_src, x, y) & 4u) != 0u && mw_special(&g_src, x, y),
          "special at (%d, %d)", x, y);
    CHECK(!mw_special(&g_src, x, 1) && !mw_special(&g_src, x, 48), "no special at rows 1 and 48");
    memset(g_sn.vis, 0xFE, sizeof g_sn.vis);       /* bit 0 clear: no hut entered */
    for (x = 0, y = 10; x < 80 && !mw_hut(&g_src, 2, x, y); x++) {
    }
    CHECK(x < 80 && (mw_key(&g_src, x, y) & 2u) != 0u, "hut at (%d, %d)", x, y);
    if (x < 80) {
        g_sn.vis[x * 50 + y + 1] = 0xFFu;           /* bit 0: the hut was entered */
        CHECK(!mw_hut(&g_src, 2, x, y) && (mw_key(&g_src, x, y) & 2u) == 0u, "an entered hut");
        g_sn.vis[x * 50 + y + 1] = 0xFEu;
        CHECK(!mw_hut(&g_src, 10, x, y), "no hut at sea");
    }
    /* the fog index at the poles reads the bytes before and after the array */
    snap_reset(2);
    g_sn.vis[0] = 0x5Au;
    g_sn.vis[4001] = 0xA5u;
    CHECK(g_src.vis(&g_src, -1) == 0x5Au && g_src.vis(&g_src, 4000) == 0xA5u &&
              g_src.vis(&g_src, 0) == 0xFFu,
          "visibility -1 and 4000 read the bytes around the array");
    {
        /* the edge shapes drawn where the human has not seen the neighbour: (0, 0)'s N is -1 */
        static uint8_t edge[4][32 * 32];
        static uint8_t cv[64 * 64];
        W16Surf d;
        int e;
        memset(&pmap_res, 0, sizeof pmap_res);
        for (e = 0; e < 4; e++) {
            memset(edge[e], 0x70 + e, sizeof edge[e]);
            edge[e][0] = 0x01u;                     /* the top-left pixel is transparent */
            pmap_res.sh[MW_SH_EDGE + e].w = 32;
            pmap_res.sh[MW_SH_EDGE + e].h = 32;
            pmap_res.sh[MW_SH_EDGE + e].px = edge[e];
        }
        pmap_res.ok = 1;
        d.px = cv;
        d.w = 64;
        d.h = 64;
        d.stride = 64;
        d.mono = 0;
        g_sn.human = 3;
        g_sn.vis[0] = 0x00u;                        /* index -1: not seen by civ 3 */
        pmap_src_snap(&g_src, &g_sn);
        memset(cv, 0xEE, sizeof cv);
        mw_square(&g_src, 0, 0, &d, 16, 16);
        CHECK(cv[17 * 64 + 17] == 0x70u && cv[15 * 64 + 15] == 0xEEu && cv[48 * 64 + 48] == 0xEEu,
              "the north edge at the pole (%02x)", cv[17 * 64 + 17]);
        g_sn.vis[0] = 0x08u;
        g_sn.vis[4001] = 0x00u;                     /* (79, 49)'s S is index 4000 */
        pmap_src_snap(&g_src, &g_sn);
        memset(cv, 0xEE, sizeof cv);
        mw_square(&g_src, 0, 0, &d, 16, 16);
        CHECK(cv[17 * 64 + 17] == 0x00u, "seen: no edge (%02x)", cv[17 * 64 + 17]);
        mw_square(&g_src, 79, 49, &d, 16, 16);
        CHECK(cv[17 * 64 + 17] == 0x72u, "the south edge at the pole (%02x)", cv[17 * 64 + 17]);
        memset(&pmap_res, 0, sizeof pmap_res);
    }
    /* the top unit: the rating's ties go to the first, veterans +50 %, at most 10 members */
    snap_reset(2);
    put_type(1, 0, 2);
    put_unit(2, 0, 10, 10, 1, 0, 1);
    put_unit(2, 1, 10, 10, 1, 0, 0);
    g_sn.scr[10 * 320 + 10 + 160] = 8u | 2u;        /* occupancy: units of civ 2 */
    g_sn.human = 2;
    pmap_src_snap(&g_src, &g_sn);
    CHECK(mw_best_defender(&g_src, 2, 0) == 0 && mw_best_defender(&g_src, 2, 1) == 1,
          "a tie goes to the first unit of the ring");
    CHECK(mw_unit_at(&g_src, 10, 10, &civ) == 0 && civ == 2 && mw_top_unit(&g_src, 10, 10, &civ) == 0,
          "the top unit of the stack");
    put_unit(2, 1, 10, 10, 1, 0x20, 0);
    CHECK(mw_best_defender(&g_src, 2, 0) == 1, "a veteran wins");
    put_unit(2, 1, 10, 10, 1, 0x08, 0);
    CHECK(mw_best_defender(&g_src, 2, 0) == 1, "a fortified unit wins (x3 against x2)");
    {
        int u;
        for (u = 0; u < 12; u++) {
            put_unit(2, u, 10, 10, 1, u == 10 ? 0x20 : 0, (u + 1) % 12);
        }
        CHECK(mw_best_defender(&g_src, 2, 0) == 0, "the 11th member is never rated");
        put_unit(2, 9, 10, 10, 1, 0x20, 10);
        CHECK(mw_best_defender(&g_src, 2, 0) == 9, "the 10th member is");
    }
    /* at sea a land unit's stack shows its ship; a city hides the units; an unseen foreign unit */
    snap_reset(10);
    put_type(1, 0, 2);
    put_type(2, 2, 1);
    put_unit(2, 0, 10, 10, 1, 0, 1);
    put_unit(2, 1, 10, 10, 2, 0, 0);
    g_sn.scr[10 * 320 + 10 + 160] = 8u | 2u;
    g_sn.human = 2;
    pmap_src_snap(&g_src, &g_sn);
    CHECK(mw_top_unit(&g_src, 10, 10, &civ) == 1, "the ship of a stack at sea");
    g_sn.human = 4;
    pmap_src_snap(&g_src, &g_sn);
    CHECK(mw_top_unit(&g_src, 10, 10, &civ) == -1, "a foreign unit the human has not seen");
    g_sn.units[12 * (128 * 2 + 0) + 9] |= 1u << 4;
    CHECK(mw_top_unit(&g_src, 10, 10, &civ) == 1, "seen by the human");
    g_sn.scr[(10 + 100) * 320 + 10] = 1u;           /* the real city bit */
    CHECK(mw_top_unit(&g_src, 10, 10, &civ) == -1, "a city hides the units");
    snap_reset(2);
    CHECK(pmap_ring_px(100, 100) == PMAP_BLACK, "the ring is black before the canvas");
    memset(&g_sn, 0, sizeof g_sn);
}

/* ---- F360: roads and railroads on Ocean squares (core/seakey.h; docs/FIDELITY.md F360) ------------------------ */
/* The original game lets a unit build them at sea (a well known bug, kept playable); its key stored the road pairs
 * where an Ocean key keeps the coast's quarter sets, and the coast pieces drawn were chosen by the roads.  The mirror
 * draws the square's own coast with the roads over it, as the core does since F360 (test_tilekey runs the core on
 * the same cases).  Synthetic shapes: the coast's quarter piece (set n, quarter q) all 0x20 + 4n + q, the
 * whole-square coast d all 0x50 + d, road/rail piece i transparent (0xFE) but its pixel (i, 30) 0xA0 + i. */
static uint8_t g_sea_q[8][4][16 * 16];
static uint8_t g_sea_w[7][32 * 32];
static uint8_t g_sea_r[24][32 * 32];

static void sea_shapes(void)
{
    int n;
    int q;
    int i;
    memset(&pmap_res, 0, sizeof pmap_res);
    pmap_res.ok = 1;
    pmap_res.transparent = 0xFEu;
    for (n = 0; n < 8; n++) {
        for (q = 0; q < 4; q++) {
            MwShape *s = &pmap_res.sh[MW_SH_COAST + 4 * n + q];
            memset(g_sea_q[n][q], 0x20 + 4 * n + q, sizeof g_sea_q[n][q]);
            s->w = 16;
            s->h = 16;
            s->px = g_sea_q[n][q];
        }
    }
    for (n = 1; n < 7; n++) {
        MwShape *s = &pmap_res.sh[MW_SH_WHOLE + n];
        memset(g_sea_w[n], 0x50 + n, sizeof g_sea_w[n]);
        s->w = 32;
        s->h = 32;
        s->px = g_sea_w[n];
    }
    for (i = 0; i < 24; i++) {
        MwShape *s = &pmap_res.sh[MW_SH_ROAD + i];
        memset(g_sea_r[i], 0xFE, sizeof g_sea_r[i]);
        g_sea_r[i][30 * 32 + i] = (uint8_t)(0xA0 + i);
        s->w = 32;
        s->h = 32;
        s->px = g_sea_r[i];
    }
}

/* the quarter pieces' colours at the quarters' centres (NW, NE, SE, SW) */
static int sea_quarters(const uint8_t *t, int n0, int n1, int n2, int n3)
{
    return t[8 * 32 + 8] == 0x20 + 4 * n0 + 0 && t[8 * 32 + 24] == 0x20 + 4 * n1 + 1 &&
           t[24 * 32 + 24] == 0x20 + 4 * n2 + 2 && t[24 * 32 + 8] == 0x20 + 4 * n3 + 3;
}

static void sea_roads(void)
{
    static uint8_t t[32 * 32];
    uint32_t k;
    uint32_t k2;
    sea_shapes();
    /* next to land E, a railroad joined to a railroad on that land: the coast of land mask 0x04 (quarter sets
     * 0, 4, 1, 0) and the rail piece E (index 3 + 15) over it; the original drew quarter sets 0, 0, 0, 0 */
    snap_reset(10);
    put_terrain(11, 10, 2);
    put_known(10, 10, 0x18);
    put_known(11, 10, 0x18);
    k = mw_key(&g_src, 10, 10);
    CHECK(k == 0x4021E604u && seakey_classic(k) == 0x4030C000u, "Ocean rail next to land: key %08x", k);
    mw_render_key(k, 10, t);
    CHECK(sea_quarters(t, 0, 4, 1, 0) && t[30 * 32 + 18] == 0xB2u && t[30 * 32 + 2] == 0x23u &&
              t[15 * 32 + 15] == 0x20u,
          "the coast of land E, the rail piece E (%02x %02x %02x %02x; %02x)", t[8 * 32 + 8], t[8 * 32 + 24],
          t[24 * 32 + 24], t[24 * 32 + 8], t[30 * 32 + 18]);
    /* the land square keeps the original's key, with the rail link W to the sea */
    k2 = mw_key(&g_src, 11, 10);
    CHECK(!seakey_is(k2) && (k2 & 0x40000000u) == 0u && (k2 & 0x00300000u) == 0x00300000u && ((k2 >> 6) & 3u) == 3u,
          "the land square's key %08x", k2);
    /* a lone railroad: the dot in colour 0; a road: colour 6 */
    put_known(11, 10, 0);
    k = mw_key(&g_src, 10, 10);
    CHECK(k == (0x40200000u | (SEAKEY_RAIL_DOT << 8) | 0x04u), "a lone Ocean railroad: key %08x", k);
    mw_render_key(k, 10, t);
    CHECK(sea_quarters(t, 0, 4, 1, 0) && t[15 * 32 + 15] == 0u && t[13 * 32 + 13] == 0x20u,
          "its coast and the railroad dot (%02x)", t[15 * 32 + 15]);
    put_known(10, 10, 0x08);
    k = mw_key(&g_src, 10, 10);
    CHECK(k == 0x40200004u, "a lone Ocean road: key %08x", k);
    mw_render_key(k, 10, t);
    CHECK(sea_quarters(t, 0, 4, 1, 0) && t[15 * 32 + 15] == 6u, "its coast and the road dot (%02x)", t[15 * 32 + 15]);
    /* the same road with land W: the original key is the same, the extended key is not; quarter sets 1, 0, 0, 4 */
    snap_reset(10);
    put_terrain(9, 10, 2);
    put_known(10, 10, 0x08);
    k2 = mw_key(&g_src, 10, 10);
    CHECK(k2 == 0x40200040u && k2 != k && seakey_classic(k2) == seakey_classic(k), "the road with land W: key %08x",
          k2);
    mw_render_key(k2, 10, t);
    CHECK(sea_quarters(t, 1, 0, 0, 4), "the coast of land W (%02x %02x %02x %02x)", t[8 * 32 + 8], t[8 * 32 + 24],
          t[24 * 32 + 24], t[24 * 32 + 8]);
    /* open sea, railroads S and W of a railroad: the rail pieces S and W over open water (the original read quarter
     * sets 0xCC from the road bits: 4, 3, 4, 3, slivers of land in the sea) */
    snap_reset(10);
    put_known(40, 20, 0x18);
    put_known(40, 21, 0x18);
    put_known(39, 20, 0x18);
    k = mw_key(&g_src, 40, 20);
    CHECK(k == (0x40200000u | (60u << 8)) && ((seakey_classic(k) >> 4) & 0x1FFu) == 0xCCu,
          "open-sea rails S and W: key %08x", k);
    mw_render_key(k, 10, t);
    CHECK(sea_quarters(t, 0, 0, 0, 0) && t[30 * 32 + 20] == 0xB4u && t[30 * 32 + 22] == 0xB6u &&
              t[15 * 32 + 15] == 0x20u,
          "open water and the rail pieces S and W (%02x %02x %02x %02x)", t[8 * 32 + 8], t[8 * 32 + 24],
          t[24 * 32 + 24], t[24 * 32 + 8]);
    /* a whole-square coast (land E, SE, S: pattern 1) under a road */
    snap_reset(10);
    put_terrain(11, 10, 2);
    put_terrain(11, 11, 2);
    put_terrain(10, 11, 2);
    put_known(10, 10, 0x08);
    k = mw_key(&g_src, 10, 10);
    CHECK(k == 0x4020001Cu, "a whole-square coast with a road: key %08x", k);
    mw_render_key(k, 10, t);
    CHECK(t[8 * 32 + 8] == 0x51u && t[24 * 32 + 24] == 0x51u && t[15 * 32 + 15] == 6u,
          "the whole-square coast 1 and the road dot (%02x %02x)", t[8 * 32 + 8], t[15 * 32 + 15]);
    /* a river mouth N, pollution and a fortress with a road (land mask 0x01: the river N is land) */
    snap_reset(10);
    put_terrain(10, 9, 11);
    put_known(10, 10, 0x08 | 0x40 | 0x20);
    k = mw_key(&g_src, 10, 10);
    CHECK(k == 0x64600001u && seakey_classic(k) == 0x44600001u, "mouth, pollution, fortress, road: key %08x", k);
    /* an Ocean square without roads keeps the original's key and picture */
    snap_reset(10);
    put_terrain(11, 10, 2);
    k = mw_key(&g_src, 10, 10);
    mw_render_key(k, 10, t);
    CHECK(k == 0x40000100u && sea_quarters(t, 0, 4, 1, 0), "an Ocean square without roads: key %08x", k);
    memset(&pmap_res, 0, sizeof pmap_res);
    memset(&g_sn, 0, sizeof g_sn);
}

/* ---- extension D6a: the map display model (pmap_model.c; draft D 9.1..9.4, 10.1, draft B 7.5) ------------- */
/* Synthetic event and probe streams through area B's shadow engine (dos/pdos_shadow.h) and the model, both with
 * injected queries: a sparse emulation memory (the core's globals and segment 0x3000 for the probes' arguments
 * and the blocks), three memory DCs, the map window.  The Windows rule set's macros are checked against M's
 * rules drawn directly (pmap_win.c) on synthetic shapes; the black fill, the DrawTile frames inside and outside
 * the contexts, the copies and the unexplained counts; the present comparison on small screens.  No emulation
 * runs and no DOS byte is held. */
enum { M_HDC_P = 0x0100, M_HDC_S = 0x0110, M_HDC_W = 0x0120, M_HDC_X = 0x0130, M_HDC_B = 0x0140,
       M_BMP_P = 0x0200, M_BMP_S = 0x0210, M_BMP_X = 0x0220, M_BMP_B = 0x0230,
       M_WN = 0x0050, M_TILE = 0x0300, M_WDATA = 0x0310 };
enum { M_PW = 256, M_PH = 160, M_SW = 64, M_SH = 64 };
#define M_ARGS 0x30000010u
#define M_TILE_BASE 0x30001000u
#define M_WDATA_BASE 0x30002000u
#define M_SRCCOPY 0x00CC0020u
static uint8_t g_fseg[0x10000];             /* segment 0x3000 */
static struct {
    uint32_t va;
    uint8_t v;
} g_fm[160];
static int g_nfm;
static uint32_t g_tile_size;
static char g_mlog[4096];
static int g_mlines;

static void fm_put8(uint32_t va, uint8_t v)
{
    int i;
    if ((va >> 16) == 0x3000u) {
        g_fseg[va & 0xFFFFu] = v;
        return;
    }
    for (i = 0; i < g_nfm; i++) {
        if (g_fm[i].va == va) {
            g_fm[i].v = v;
            return;
        }
    }
    if (g_nfm < (int)(sizeof g_fm / sizeof g_fm[0])) {
        g_fm[g_nfm].va = va;
        g_fm[g_nfm].v = v;
        g_nfm++;
    }
}

static void fm_put16(uint32_t va, uint16_t v)
{
    fm_put8(va, (uint8_t)v);
    fm_put8((va & 0xFFFF0000u) | ((va + 1u) & 0xFFFFu), (uint8_t)(v >> 8));
}

static void fm_put32(uint32_t va, uint32_t v)
{
    fm_put16(va, (uint16_t)v);
    fm_put16((va & 0xFFFF0000u) | ((va + 2u) & 0xFFFFu), (uint16_t)(v >> 16));
}

static uint32_t fm_read(uint32_t vptr, void *dst, uint32_t n)
{
    uint8_t *o = (uint8_t *)dst;
    uint32_t i;
    for (i = 0; i < n; i++) {
        uint32_t va = (vptr & 0xFFFF0000u) | ((vptr + i) & 0xFFFFu);
        uint8_t v = 0u;
        int k;
        if ((va >> 16) == 0x3000u) {
            v = g_fseg[va & 0xFFFFu];
        } else {
            for (k = 0; k < g_nfm; k++) {
                if (g_fm[k].va == va) {
                    v = g_fm[k].v;
                    break;
                }
            }
        }
        o[i] = v;
    }
    return n;
}

static uint16_t m_bitmap_of(uint16_t hdc)
{
    switch (hdc) {
    case M_HDC_P: return M_BMP_P;
    case M_HDC_S: return M_BMP_S;
    case M_HDC_X: return M_BMP_X;
    case M_HDC_B: return M_BMP_B;
    default: return 0u;
    }
}

static int me_dc_target(uint16_t hdc, uint8_t *kind, uint16_t *key)
{
    uint16_t b = m_bitmap_of(hdc);
    if (b == 0u) {
        return 0;
    }
    *kind = PDOS_SK_BITMAP;
    *key = b;
    return 1;
}

static int me_wnd_client(uint16_t hwnd, int32_t *w, int32_t *h)
{
    if (hwnd != M_WN) {
        return 0;
    }
    *w = M_PW;
    *h = M_PH;
    return 1;
}

static int mm_dc(uint16_t hdc, W16qDc *out)
{
    memset(out, 0, sizeof *out);
    out->bitmap = m_bitmap_of(hdc);
    return hdc != 0u;
}

static int mm_block(uint16_t h, uint32_t *base, uint32_t *size)
{
    if (h == M_TILE) {
        *base = M_TILE_BASE;
        *size = g_tile_size;
        return 1;
    }
    if (h == M_WDATA) {
        *base = M_WDATA_BASE;
        *size = 12u;
        return 1;
    }
    return 0;
}

static uint8_t g_realp[M_PW * M_PH];        /* the core's map port bitmap (bevel_fix reads it) */

static int mm_bitmap(uint16_t h, W16qBitmap *out)
{
    if (h != M_BMP_P) {
        return 0;
    }
    memset(out, 0, sizeof *out);
    out->w = M_PW;
    out->h = M_PH;
    out->bpp = 8u;
    out->bits = g_realp;
    return 1;
}

static const PmapSrc *mm_src(void)
{
    return &g_src;
}

static int mm_res(void)
{
    return 0;
}

enum { M_ORG_X = 100, M_ORG_Y = 50 };       /* the map window's client origin on the screen */

static int mm_origin(uint16_t hwnd, int32_t *x, int32_t *y)
{
    if (hwnd != M_WN) {
        return 0;
    }
    *x = M_ORG_X;
    *y = M_ORG_Y;
    return 1;
}

static void m_log(void *ctx, const char *text)
{
    size_t n = strlen(g_mlog);
    (void)ctx;
    g_mlines++;
    if (n + strlen(text) + 2u < sizeof g_mlog) {
        memcpy(g_mlog + n, text, strlen(text));
        g_mlog[n + strlen(text)] = '\n';
        g_mlog[n + strlen(text) + 1u] = '\0';
    }
}

static void m_probe(uint16_t id, int phase, uint32_t ra)
{
    ObsProbe p = pdos_mkprobe(id, phase, ra, 0u);
    p.arg_base = M_ARGS;
    pdos_shadow_on_probe(&p);
    pmap_model_probe(&p);
}

static void m_args(int n, const int16_t *a)
{
    int i;
    for (i = 0; i < n; i++) {
        fm_put16(M_ARGS + 2u * (uint32_t)i, (uint16_t)a[i]);
    }
}

static void m_event(ObsEvent *e)
{
    pdos_shadow_on_event(e);
    pmap_model_event(e);
}

static void m_draw(ObsDraw *d, uint16_t hwnd)
{
    ObsEvent e = pdos_mkevent(OBS_DRAW, hwnd, 0u);
    e.u.draw = d;
    m_event(&e);
}

static void m_bitmap(uint16_t op, uint16_t h, int16_t w, int16_t ht)
{
    ObsEvent e = pdos_mkevent(OBS_BITMAP, 0u, 0u);
    e.u.bmp.op = op;
    e.u.bmp.hbmp = h;
    e.u.bmp.w = w;
    e.u.bmp.h = ht;
    e.u.bmp.bpp = 8u;
    e.u.bmp.r.r = w;
    e.u.bmp.r.b = ht;
    m_event(&e);
}

/* a BitBlt (SRCCOPY) into a memory bitmap or the map window from a memory DC */
static void m_blt(uint16_t hdc, uint16_t hwnd, int16_t l, int16_t t, int16_t r, int16_t b, uint16_t src_hdc,
                  int16_t sx, int16_t sy)
{
    ObsDraw d;
    memset(&d, 0, sizeof d);
    d.op = OBS_OP_BITBLT;
    d.hdc = hdc;
    d.screen = (uint8_t)(hwnd != 0u);
    d.hbmp = hwnd != 0u ? 0u : m_bitmap_of(hdc);
    d.rect.l = l;
    d.rect.t = t;
    d.rect.r = r;
    d.rect.b = b;
    d.changed = d.rect;                     /* surface coordinates: the screen's for the window */
    if (hwnd != 0u) {
        d.changed.l = (int16_t)(d.changed.l + M_ORG_X);
        d.changed.t = (int16_t)(d.changed.t + M_ORG_Y);
        d.changed.r = (int16_t)(d.changed.r + M_ORG_X);
        d.changed.b = (int16_t)(d.changed.b + M_ORG_Y);
    }
    d.src_hdc = src_hdc;
    d.src_hbmp = m_bitmap_of(src_hdc);
    d.sx = sx;
    d.sy = sy;
    d.rop = M_SRCCOPY;
    m_draw(&d, hwnd);
}

static PdosSurf *m_surf(uint8_t kind, uint16_t key, int rs)
{
    PdosShadow *s = pdos_shadow_find(kind, key, rs);
    return s != NULL ? pdos_shadow_surf(s) : NULL;
}

/* the first pixel where the shadow and the reference differ, -1 when equal */
static int32_t m_diff(const PdosSurf *s, const uint8_t *ref, int32_t w, int32_t h)
{
    int32_t y;
    int32_t x;
    if (s == NULL || s->w != w || s->h != h) {
        return -2;
    }
    for (y = 0; y < h; y++) {
        for (x = 0; x < w; x++) {
            if (s->px[(size_t)y * (size_t)s->stride + (size_t)x] != ref[(size_t)y * (size_t)w + (size_t)x]) {
                return y * w + x;
            }
        }
    }
    return -1;
}

static void model_globals(void)
{
    g_nfm = 0;
    memset(g_fseg, 0, sizeof g_fseg);
    fm_put16(0x12B00004u, M_WN);                /* g_mapWindowPort +0 hwnd */
    fm_put16(0x12B0009Au, 0u);                  /* g_autoFlushToWindow */
    fm_put16(0x12D844BCu, M_HDC_S);             /* g_offscreenPort.graf.hdc */
    fm_put16(0x12D844BEu, M_BMP_S);             /* .hBitmap */
    fm_put16(0x12D8455Au, M_HDC_P);             /* g_mapOffscreenPort.graf.hdc */
    fm_put16(0x12D8455Cu, M_BMP_P);             /* .hBitmap */
    fm_put16(0x1330400Eu, 10u);                 /* g_mapViewTop */
    fm_put16(0x13304010u, 8u);                  /* g_mapViewLeft */
    fm_put16(0x13A00000u, 1u);                  /* g_tileScaleNum */
    fm_put16(0x13A00002u, 1u);                  /* g_tileScaleDen */
    fm_put16(0x14080000u, 0u);                  /* g_cityLabelCount */
    fm_put16(0x140800C4u, 0u);                  /* g_mapScrollY */
    fm_put16(0x140800C6u, 0u);                  /* g_mapScrollX */
    fm_put16(0x142017A8u, 0u);                  /* g_is16ColorDisplay */
    fm_put32(0x142017CCu, 0u);                  /* g_currentGrPort */
    fm_put16(0x1420485Au, M_WDATA);             /* g_hMapWindowData */
    fm_put32(0x14209948u, 0u);                  /* g_currentDialogPort */
    fm_put32(0x14209960u, 0u);                  /* g_graf */
    fm_put16(0x1420B3C2u, 0u);                  /* g_mapClientBounds */
    fm_put16(0x1420B3C4u, 0u);
    fm_put16(0x1420B3C6u, M_PW);
    fm_put16(0x1420B3C8u, M_PH);
    fm_put16(M_WDATA_BASE + 4u, 0u);            /* the window data's client rectangle */
    fm_put16(M_WDATA_BASE + 6u, 0u);
    fm_put16(M_WDATA_BASE + 8u, M_PW);
    fm_put16(M_WDATA_BASE + 10u, M_PH);
}

/* the DrawTile shape block: 20 x 20, a border of colour 5 around a gradient */
static void model_tile_block(void)
{
    int r;
    int k;
    fm_put16(M_TILE_BASE, 20u);
    fm_put16(M_TILE_BASE + 2u, 20u);
    for (r = 0; r < 20; r++) {
        for (k = 0; k < 20; k++) {
            int border = r == 0 || k == 0 || r == 19 || k == 19;
            g_fseg[(M_TILE_BASE & 0xFFFFu) + 4u + (uint32_t)(r * 20 + k)] =
                (uint8_t)(border ? 0x05 : 0x40 + ((r + k) & 15));
        }
    }
    g_tile_size = 4u + 400u;
}

/* DrawTile(hTile, port, x, y, tc) at its entry (the frames' own drawing follows: the back buffer, its bits and
 * the copy into the port) */
static void model_draw_tile(uint32_t port, int16_t x, int16_t y, uint8_t tc, uint16_t port_hdc)
{
    int16_t a[6];
    a[0] = (int16_t)M_TILE;
    a[1] = (int16_t)(uint16_t)port;
    a[2] = (int16_t)(uint16_t)(port >> 16);
    a[3] = x;
    a[4] = y;
    a[5] = (int16_t)tc;
    m_args(6, a);
    m_probe(OBS_P_DrawTile, OBS_ENTER, 0x11C02F08u);
    m_bitmap(OBS_BMP_CREATE, M_BMP_B, 20, 20);
    m_blt(M_HDC_B, 0u, 0, 0, 20, 20, port_hdc, x, y);
    m_bitmap(OBS_BMP_BITS, M_BMP_B, 20, 20);
    m_blt(port_hdc, 0u, x, y, (int16_t)(x + 20), (int16_t)(y + 20), M_HDC_B, 0, 0);
    m_bitmap(OBS_BMP_DELETE, M_BMP_B, 0, 0);
}

static void model(void)
{
    static uint8_t tile_px[32 * 32];
    static uint8_t sprite_px[32 * 32];
    static uint8_t ref[M_PW * M_PH];
    static uint8_t sref[M_SW * M_SH];
    PdosShadowQ eq;
    PmapModelQ mq;
    W16Surf rw;
    W16Rect all = {0, 0, M_PW, M_PH};
    const PmapModelDiag *dg;
    PdosSurf *ps;
    PdosSurf *ws;
    PdosSurf *ss;
    uint32_t u0;
    uint32_t ud0;
    int32_t y;
    int32_t x;
    int i;
    int nz;
    int ok;
    int16_t a[4];
    W16qOp cop;
    uint8_t black;

    /* M's shapes: every terrain and whole tile one 32 x 32 pattern, the unit sprite a framed square */
    for (i = 0; i < 32 * 32; i++) {
        tile_px[i] = (uint8_t)(0x10 + ((i * 7) & 63));
        sprite_px[i] = (uint8_t)((i % 32) < 4 || (i % 32) >= 28 || i < 4 * 32 || i >= 28 * 32 ? 0 : 0x90 + (i & 7));
    }
    memset(&pmap_res, 0, sizeof pmap_res);
    pmap_res.ok = 1;
    for (i = MW_SH_WHOLE; i < MW_SH_WHOLE + 11; i++) {
        pmap_res.sh[i].w = 32;
        pmap_res.sh[i].h = 32;
        pmap_res.sh[i].px = tile_px;
    }
    for (i = MW_SH_TERRAIN; i < MW_SH_TERRAIN + 192; i++) {
        pmap_res.sh[i].w = 32;
        pmap_res.sh[i].h = 32;
        pmap_res.sh[i].px = tile_px;
    }
    pmap_res.sh[MW_SH_MAP + 64 + 32 * 1 + 2].w = 32;     /* civ 1, unit type 2 */
    pmap_res.sh[MW_SH_MAP + 64 + 32 * 1 + 2].h = 32;
    pmap_res.sh[MW_SH_MAP + 64 + 32 * 1 + 2].px = sprite_px;
    snap_reset(2);
    put_type(2, 0, 1);
    put_unit(1, 0, 12, 11, 2, 0, 3);            /* (12, 11): the square (128, 32) of the window; a stack */

    memset(&eq, 0, sizeof eq);
    eq.dc_target = me_dc_target;
    eq.wnd_client = me_wnd_client;
    eq.read = fm_read;
    memset(&mq, 0, sizeof mq);
    mq.read = fm_read;
    mq.dc_bitmap = m_bitmap_of;
    mq.dc = mm_dc;
    mq.block = mm_block;
    mq.bitmap = mm_bitmap;
    mq.src = mm_src;
    mq.res_load = mm_res;
    mq.client_origin = mm_origin;
    pdos_shadow_set_query(&eq);
    pmap_model_set_query(&mq);
    model_globals();
    model_tile_block();
    pdos_shadow_reset();
    CHECK(pmap_model_register(0) == 0 && pmap_model_register(1) == 0 && pdos_shadow_macro_count() >= 6 &&
              pdos_diag_count(PDOS_DIAG_MACRO_CONFIG) == 0u,
          "model: the six macros and the hooks registered (%d macros, macro_config %u)", pdos_shadow_macro_count(),
          pdos_diag_count(PDOS_DIAG_MACRO_CONFIG));
    g_mlog[0] = '\0';
    g_mlines = 0;
    pmap_model_set_log(m_log, NULL);
    m_bitmap(OBS_BMP_CREATE, M_BMP_P, M_PW, M_PH);
    m_bitmap(OBS_BMP_CREATE, M_BMP_S, M_SW, M_SH);
    m_bitmap(OBS_BMP_CREATE, M_BMP_X, 32, 32);
    u0 = pdos_shadow_unexplained_rs(PDOS_RS_WIN);
    ud0 = pdos_shadow_unexplained_rs(PDOS_RS_DOS);
    memset(ref, 0, sizeof ref);
    rw.px = ref;
    rw.w = M_PW;
    rw.h = M_PH;
    rw.stride = M_PW;
    rw.mono = 0;

    /* DrawMapTile(10, 10, 64, 32): the square drawn at the entry, the core's tile copy inside dropped */
    a[0] = 10;
    a[1] = 10;
    a[2] = 64;
    a[3] = 32;
    m_args(4, a);
    m_probe(OBS_P_DrawMapTile, OBS_ENTER, 0x11101111u);
    m_blt(M_HDC_P, 0u, 64, 32, 96, 64, M_HDC_X, 0, 0);
    m_probe(OBS_P_DrawMapTile, OBS_EXIT, 0x11101111u);
    mw_square_clip(&g_src, 10, 10, &rw, 64, 32, &all, MW_PART_TILE);
    for (i = 0, nz = 0; i < M_PW * M_PH; i++) {
        nz += ref[i] != 0u;
    }
    ps = m_surf(PDOS_SK_BITMAP, M_BMP_P, PDOS_RS_WIN);
    dg = pmap_model_diag();
    CHECK(nz > 0 && m_diff(ps, ref, M_PW, M_PH) == -1 && dg->squares == 1u &&
              m_surf(PDOS_SK_BITMAP, M_BMP_P, PDOS_RS_DOS) != NULL,
          "model: DrawMapTile drawn by M's rules at its entry (%d reference pixels, diff %d, squares %u)", nz,
          (int)m_diff(ps, ref, M_PW, M_PH), dg->squares);

    /* DrawMapTile(11, 10, 96, 32) with g_autoFlushToWindow: the flush's copy P -> Wn inside the bracket is the
     * engine's copy of the model's square (copies) */
    fm_put16(0x12B0009Au, 1u);
    a[0] = 11;
    a[2] = 96;
    m_args(4, a);
    m_probe(OBS_P_DrawMapTile, OBS_ENTER, 0x11101111u);
    m_blt(M_HDC_P, 0u, 96, 32, 128, 64, M_HDC_X, 0, 0);
    m_blt(M_HDC_W, M_WN, 96, 32, 128, 64, M_HDC_P, 96, 32);
    m_probe(OBS_P_DrawMapTile, OBS_EXIT, 0x11101111u);
    fm_put16(0x12B0009Au, 0u);
    mw_square_clip(&g_src, 11, 10, &rw, 96, 32, &all, MW_PART_TILE);
    ps = m_surf(PDOS_SK_BITMAP, M_BMP_P, PDOS_RS_WIN);
    ws = m_surf(PDOS_SK_WINDOW, M_WN, PDOS_RS_WIN);
    ok = ws != NULL && ps != NULL;
    for (y = 32; ok && y < 64; y++) {
        for (x = 0; x < M_PW; x++) {
            uint8_t want = x >= 96 && x < 128 ? ref[y * M_PW + x] : 0u;
            if (ws->px[(size_t)y * (size_t)ws->stride + (size_t)x] != want) {
                ok = 0;
            }
        }
    }
    CHECK(m_diff(ps, ref, M_PW, M_PH) == -1 && ok && dg->squares == 2u && dg->copies == 1u &&
              pdos_shadow_unexplained_rs(PDOS_RS_WIN) == u0,
          "model: the flush copies the model's square into Wn (squares %u copies %u unexplained %u)", dg->squares,
          dg->copies, pdos_shadow_unexplained_rs(PDOS_RS_WIN) - u0);

    /* a paint's erase of the whole client that reached only part of it (the update region of a closed dialog,
     * ObsDraw.changed in screen coordinates), then one that reached nothing: only the part is black */
    {
        ObsDraw d;
        memset(&d, 0, sizeof d);
        d.op = OBS_OP_FILLRECT;
        d.hdc = M_HDC_W;
        d.screen = 1u;
        d.rect.r = M_PW;
        d.rect.b = M_PH;
        m_draw(&d, M_WN);                       /* changed empty: nothing reached */
        d.changed.l = M_ORG_X + 100;
        d.changed.t = M_ORG_Y + 40;
        d.changed.r = M_ORG_X + 120;
        d.changed.b = M_ORG_Y + 50;
        m_draw(&d, M_WN);
    }
    ok = ws != NULL;
    for (y = 0; ok && y < M_PH; y++) {
        for (x = 0; x < M_PW; x++) {
            uint8_t want = x >= 100 && x < 120 && y >= 40 && y < 50
                               ? 0u
                               : (y >= 32 && y < 64 && x >= 96 && x < 128 ? ref[y * M_PW + x] : 0u);
            if (ws->px[(size_t)y * (size_t)ws->stride + (size_t)x] != want) {
                ok = 0;
            }
        }
    }
    CHECK(ok && dg->nothing == 1u && dg->clipped == 1u && dg->fills == 1u &&
              pdos_shadow_unexplained_rs(PDOS_RS_WIN) == u0,
          "model: a window fill drawn where it reached the client (nothing %u, clipped %u, fills %u)", dg->nothing,
          dg->clipped, dg->fills);

    /* a black fill outside the macros (an unseen square, 9.4): drawn and explained */
    memset(&cop, 0, sizeof cop);
    cop.op = W16Q_OP_COLOR;
    cop.colorref = 0u;
    (void)w16q_draw_on(NULL, &cop);
    black = (uint8_t)cop.result;
    {
        ObsDraw d;
        memset(&d, 0, sizeof d);
        d.op = OBS_OP_FILLRECT;
        d.hdc = M_HDC_P;
        d.hbmp = M_BMP_P;
        d.rect.l = 64;
        d.rect.t = 32;
        d.rect.r = 96;
        d.rect.b = 64;
        d.changed = d.rect;
        m_draw(&d, 0u);
    }
    for (y = 32; y < 64; y++) {
        memset(ref + y * M_PW + 64, black, 32u);
    }
    CHECK(m_diff(ps, ref, M_PW, M_PH) == -1 && dg->fills == 2u && pdos_shadow_unexplained_rs(PDOS_RS_WIN) == u0,
          "model: a black fill explained (fills %u, diff %d)", dg->fills, (int)m_diff(ps, ref, M_PW, M_PH));

    /* a pixel outside the macros: not replayed, unexplained by the Windows rule set; extension D6c: unexplained by
     * the DOS rule set too (D6a's DOS set absorbed it as dos_deferred) */
    {
        ObsDraw d;
        memset(&d, 0, sizeof d);
        d.op = OBS_OP_SETPIXEL;
        d.hdc = M_HDC_P;
        d.hbmp = M_BMP_P;
        d.x = 5;
        d.y = 5;
        d.rect.l = 5;
        d.rect.t = 5;
        d.rect.r = 6;
        d.rect.b = 6;
        d.changed = d.rect;
        m_draw(&d, 0u);
    }
    CHECK(pdos_shadow_unexplained_rs(PDOS_RS_WIN) == u0 + 1u && dg->replays == 1u &&
              pdos_shadow_unexplained_rs(PDOS_RS_DOS) == ud0 + 1u && dg->dos_deferred == 0u &&
              dg->dos_unexplained == 1u && strstr(g_mlog, "unexplained dos-draw") != NULL &&
              strstr(g_mlog, "unexplained draw") != NULL && strstr(g_mlog, "surface P op 6") != NULL,
          "model: an unexplained pixel (Windows %u, DOS %u, replays %u, log '%s')",
          pdos_shadow_unexplained_rs(PDOS_RS_WIN) - u0, pdos_shadow_unexplained_rs(PDOS_RS_DOS) - ud0, dg->replays,
          g_mlog);

    /* DrawUnit(1, 0): the stack's unit at its square by M's rules; DrawUnitAt inside it is muted, the frames'
     * DrawTile and copy into P are the bracket's */
    a[0] = 1;
    a[1] = 0;
    m_args(2, a);
    m_probe(OBS_P_DrawUnit, OBS_ENTER, 0x11102222u);
    a[2] = 264;
    a[3] = 24;
    m_args(4, a);
    m_probe(OBS_P_DrawUnitAt, OBS_ENTER, 0x11103333u);
    model_draw_tile(0x12D84542u, 128, 32, 0u, M_HDC_P);
    m_probe(OBS_P_DrawUnitAt, OBS_EXIT, 0x11103333u);
    m_probe(OBS_P_DrawUnit, OBS_EXIT, 0x11102222u);
    mw_unit(&g_src, 1, 0, &rw, 128, 32, &all, MW_UNIT_STACK);
    CHECK(m_diff(ps, ref, M_PW, M_PH) == -1 && dg->units == 1u && dg->tiles == 0u && dg->tiles_outside == 0u &&
              pdos_shadow_unexplained_rs(PDOS_RS_WIN) == u0 + 1u,
          "model: DrawUnit drawn once at its square (units %u, tiles %u/%u, diff %d)", dg->units, dg->tiles,
          dg->tiles_outside, (int)m_diff(ps, ref, M_PW, M_PH));

    /* DrawUnitAt(1, 0, 280, 40) alone: the port position (160, 64) */
    a[2] = 280;
    a[3] = 40;
    m_args(4, a);
    m_probe(OBS_P_DrawUnitAt, OBS_ENTER, 0x11103333u);
    m_probe(OBS_P_DrawUnitAt, OBS_EXIT, 0x11103333u);
    mw_unit(&g_src, 1, 0, &rw, 160, 64, &all, MW_UNIT_AT);
    CHECK(m_diff(ps, ref, M_PW, M_PH) == -1 && dg->units == 2u,
          "model: DrawUnitAt at MapLogicalPointToPort's position (units %u, diff %d)", dg->units,
          (int)m_diff(ps, ref, M_PW, M_PH));

    /* AnimateUnitMove: a frame's DrawTile into S (transparent 0: the top-left pixel) drawn at its entry, its last
     * copy explained */
    memset(sref, 0, sizeof sref);
    m_probe(OBS_P_AnimateUnitMove, OBS_ENTER, 0x11C04444u);
    model_draw_tile(0x12D844A4u, 4, 4, 0u, M_HDC_S);
    m_probe(OBS_P_AnimateUnitMove, OBS_EXIT, 0x11C04444u);
    for (y = 1; y < 19; y++) {
        for (x = 1; x < 19; x++) {
            sref[(4 + y) * M_SW + 4 + x] = (uint8_t)(0x40 + ((y + x) & 15));
        }
    }
    ss = m_surf(PDOS_SK_BITMAP, M_BMP_S, PDOS_RS_WIN);
    CHECK(m_diff(ss, sref, M_SW, M_SH) == -1 && dg->tiles == 1u && dg->tiles_outside == 0u &&
              pdos_shadow_unexplained_rs(PDOS_RS_WIN) == u0 + 1u && dg->unexplained == 0u,
          "model: a move frame's DrawTile into S (diff %d, tiles %u, unexplained %u)",
          (int)m_diff(ss, sref, M_SW, M_SH), dg->tiles, pdos_shadow_unexplained_rs(PDOS_RS_WIN) - u0);

    /* outside the contexts (an opaque tile, even width: every pixel): drawn, counted unexplained (D5) */
    model_draw_tile(0x12D844A4u, 30, 30, 0xFFu, M_HDC_S);
    for (y = 0; y < 20; y++) {
        for (x = 0; x < 20; x++) {
            int border = y == 0 || x == 0 || y == 19 || x == 19;
            sref[(30 + y) * M_SW + 30 + x] = (uint8_t)(border ? 0x05 : 0x40 + ((y + x) & 15));
        }
    }
    CHECK(m_diff(ss, sref, M_SW, M_SH) == -1 && dg->tiles == 1u && dg->tiles_outside == 1u &&
              dg->unexplained == 1u && pdos_shadow_unexplained_rs(PDOS_RS_WIN) == u0 + 1u &&
              strstr(g_mlog, "unexplained tile") != NULL && strstr(g_mlog, "surface S op 0 rect 30 30 50 50") != NULL,
          "model: a DrawTile outside the contexts (diff %d, outside %u, unexplained %u)",
          (int)m_diff(ss, sref, M_SW, M_SH), dg->tiles_outside, dg->unexplained);

    /* the scaled map port: DrawTile is not drawn (scaled), its copy unexplained */
    fm_put16(0x13A00000u, 2u);
    model_draw_tile(0x12D844A4u, 8, 8, 0u, M_HDC_S);
    fm_put16(0x13A00000u, 1u);
    CHECK(dg->scaled == 1u && pdos_shadow_unexplained_rs(PDOS_RS_WIN) == u0 + 2u && g_mlines >= 3,
          "model: a scaled DrawTile (scaled %u, unexplained %u)", dg->scaled,
          pdos_shadow_unexplained_rs(PDOS_RS_WIN) - u0);

    /* a dialog current: DrawUnitAt is not the map's (no bracket, nothing drawn by the model) */
    fm_put32(0x14209948u, 0x12345678u);
    m_probe(OBS_P_DrawUnitAt, OBS_ENTER, 0x11103333u);
    m_probe(OBS_P_DrawUnitAt, OBS_EXIT, 0x11103333u);
    fm_put32(0x14209948u, 0u);
    CHECK(dg->units == 2u && pdos_shadow_depth() == 0, "model: DrawUnitAt into a dialog is not the map's (%u)",
          dg->units);

    /* a city of a civ whose dark colour is 10 (GetColorIndexRGB's undefined value): its square by M's rules, the
     * bevel's pixels taken from the core's map port at the bracket's end, then with the flush before its copy */
    {
        uint8_t *c = g_sn.cities;               /* city 0 at (14, 10), owner 2, size 3 */
        uint8_t keep;
        int nb = 0;
        c[4] = 14;
        c[5] = 10;
        c[6] = 0;
        c[7] = 3;
        c[8] = 3;
        c[0x0B] = 2;
        c[0x1A] = 0xFFu;
        put_known(14, 10, 1);
        pmap_res.dark[2] = 10u;
        pmap_res.light[2] = 0x33u;
        keep = pmap_res.phys[10];
        memcpy(g_realp, ref, sizeof g_realp);   /* the core's port: its bevel in 0x77 */
        rw.px = g_realp;
        pmap_res.phys[10] = 0x77u;
        mw_square_clip(&g_src, 14, 10, &rw, 160, 32, &all, MW_PART_TILE);
        pmap_res.phys[10] = keep;
        rw.px = ref;
        mw_square_clip(&g_src, 14, 10, &rw, 160, 32, &all, MW_PART_TILE);
        for (i = 0; i < M_PW * M_PH; i++) {
            nb += ref[i] != g_realp[i];
        }
        a[0] = 14;
        a[1] = 10;
        a[2] = 160;
        a[3] = 32;
        m_args(4, a);
        m_probe(OBS_P_DrawMapTile, OBS_ENTER, 0x11101111u);
        m_probe(OBS_P_DrawMapTile, OBS_EXIT, 0x11101111u);
        CHECK(nb > 0 && m_diff(ps, g_realp, M_PW, M_PH) == -1 && dg->bevels == 1u,
              "model: the undefined bevel colour from the core's port (%d pixels, diff %d, bevels %u)", nb,
              (int)m_diff(ps, g_realp, M_PW, M_PH), dg->bevels);
        /* again with the flush: the copy into Wn carries the core's bevel */
        fm_put16(0x12B0009Au, 1u);
        m_probe(OBS_P_DrawMapTile, OBS_ENTER, 0x11101111u);
        m_blt(M_HDC_W, M_WN, 160, 32, 192, 64, M_HDC_P, 160, 32);
        m_probe(OBS_P_DrawMapTile, OBS_EXIT, 0x11101111u);
        fm_put16(0x12B0009Au, 0u);
        ok = ws != NULL;
        for (y = 32; ok && y < 64; y++) {
            for (x = 160; x < 192; x++) {
                if (ws->px[(size_t)y * (size_t)ws->stride + (size_t)x] != g_realp[y * M_PW + x]) {
                    ok = 0;
                }
            }
        }
        CHECK(ok && dg->bevels == 2u && m_diff(ps, g_realp, M_PW, M_PH) == -1,
              "model: the flush's copy after the core's bevel (bevels %u)", dg->bevels);
        memcpy(ref, g_realp, sizeof g_realp);
        memset(c, 0, 28u);
        c[6] = 0xFFu;
    }

    /* the present comparison (10.1): a 16 x 10 screen, the client 8 x 6 at (4, 2) */
    {
        static uint8_t scr[16 * 10];
        static uint8_t sh[8 * 6];
        PmapMap m = map_of(4, 2, 8, 6);
        PresentRect rc = {0, 0, 16, 10};
        PresentRect ex = {5, 3, 8, 4};
        int32_t fx = -1;
        int32_t fy = -1;
        uint32_t cv = 0u;
        uint32_t ov = 0u;
        uint32_t n = 0u;
        uint32_t bad;
        memset(scr, 0x33, sizeof scr);
        for (y = 2; y < 8; y++) {
            memset(scr + y * 16 + 4, 0x11, 8u);
        }
        memset(sh, 0x11, sizeof sh);
        bad = pmap_present_compare(&m, &rc, NULL, 0, scr, 16, 10, sh, 8, 8, 6, &fx, &fy, &cv, &ov, &n);
        CHECK(bad == 0u && n == 48u, "present: equal (%u bad, %u pixels)", bad, n);
        scr[3 * 16 + 6] = 0x22;
        bad = pmap_present_compare(&m, &rc, NULL, 0, scr, 16, 10, sh, 8, 8, 6, &fx, &fy, &cv, &ov, &n);
        CHECK(bad == 1u && fx == 6 && fy == 3 && cv == 0x22u && ov == 0x11u,
              "present: one mismatch (%u at %d, %d: %02x %02x)", bad, fx, fy, cv, ov);
        bad = pmap_present_compare(&m, &rc, &ex, 1, scr, 16, 10, sh, 8, 8, 6, &fx, &fy, &cv, &ov, &n);
        CHECK(bad == 0u && n == 45u, "present: the mismatch under an exclusion (%u bad, %u pixels)", bad, n);
        bad = pmap_present_compare(&m, &rc, NULL, 0, scr, 16, 10, sh, 8, 6, 6, &fx, &fy, &cv, &ov, &n);
        CHECK(bad == 13u && fx == 10 && fy == 2 && ov == 0x100u,
              "present: a smaller shadow (%u bad, first %d, %d ours %x)", bad, fx, fy, ov);
        m.nvis = 2;
        m.vis[0].r = 8;
        m.vis[1] = m.vis[0];
        m.vis[1].l = 10;
        m.vis[1].r = 12;
        rc.r = 6;
        rc.b = 4;
        bad = pmap_present_compare(&m, &rc, NULL, 0, scr, 16, 10, sh, 8, 8, 6, &fx, &fy, &cv, &ov, &n);
        CHECK(bad == 0u && n == 4u, "present: two visible rectangles and the present rectangle (%u bad, %u)", bad,
              n);
    }

    pmap_model_set_log(NULL, NULL);
    pmap_model_set_query(NULL);
    pdos_shadow_set_query(NULL);
    pdos_shadow_reset();
    memset(&pmap_res, 0, sizeof pmap_res);
    memset(&g_sn, 0, sizeof g_sn);
}

/* ---- extension D6c: the DOS rule set (draft D 14.0..14.6; 16.1 "DOS composition order on a synthetic square
 * set", the layer order of 14.2 per layer).  The art is the test's own (pmap_dos_set_res: shapes of 4 x 4 DOS pixels
 * in one colour each, a page-2 picture of a gradient, civilisation colours, a font): no DOS bytes. ---- */
typedef struct DTr {
    int layer, step;
    int32_t x, y;
} DTr;
static DTr g_dtr[256];
static int g_ndtr;
static uint32_t g_dreq[PDOS_SH_COUNT][320];
static uint8_t g_dpx[PDOS_SH_COUNT][320][16];
static PdosShape g_dsh[PDOS_SH_COUNT][320];
static uint8_t g_p2[320 * 200];
static PdosPic g_p2pic;
static uint8_t g_dfont[12 + 6 * 190];
static PdosFontSet g_dfs;
static PdosSurf g_ds;                       /* 256 x 160 map pixels */
static char g_dmsg[2048];

static uint8_t d_code(int family, int index)
{
    if (family == PDOS_SH_ICON && index >= 64) {
        return 5u;                              /* the units' shapes: colour 5 (the sentry's recolour) */
    }
    return (uint8_t)(100 + (family * 31 + index) % 120);
}

static const PdosShape *d_shape(int family, int index)
{
    if (family < 0 || family >= PDOS_SH_COUNT || index < 0 || index >= 320) {
        return NULL;
    }
    g_dreq[family][index]++;
    if (g_dsh[family][index].px == NULL) {
        memset(g_dpx[family][index], d_code(family, index), 16u);
        g_dsh[family][index].w = 4u;
        g_dsh[family][index].h = 4u;
        g_dsh[family][index].px = g_dpx[family][index];
    }
    return &g_dsh[family][index];
}

static const PdosPic *d_page2(void)
{
    return &g_p2pic;
}

/* the low byte is the colour (the high bytes test that rule): main 5 for civ 0 (the city's recolour), else 50 + c;
 * the second 60 + c */
static uint16_t d_colour(int table, uint32_t i)
{
    if (table == PDOS_T_CIV_MAIN_COLOUR) {
        return (uint16_t)(i == 0u ? 0x1205u : 0x1200u + 50u + i);
    }
    return (uint16_t)(0x3400u + 60u + i);
}

static void d_trace(void *ctx, int layer, int step, int32_t x, int32_t y)
{
    (void)ctx;
    if (g_ndtr < (int)(sizeof g_dtr / sizeof g_dtr[0])) {
        g_dtr[g_ndtr].layer = layer;
        g_dtr[g_ndtr].step = step;
        g_dtr[g_ndtr].x = x;
        g_dtr[g_ndtr].y = y;
    }
    g_ndtr++;
}

/* the seam; the font: one font, ' '..'~', two bytes a row, fixed width 4, height 5, spacing 1, line spacing 1, every
 * glyph but the space four columns solid */
static void d_seam(void)
{
    PmapDosRes r;
    int g;
    int y;
    int x;
    memset(g_dsh, 0, sizeof g_dsh);
    memset(g_dreq, 0, sizeof g_dreq);
    for (y = 0; y < 200; y++) {
        for (x = 0; x < 320; x++) {
            g_p2[y * 320 + x] = (uint8_t)(20 + (x * 3 + y * 5) % 200);
        }
    }
    memset(&g_p2pic, 0, sizeof g_p2pic);
    g_p2pic.w = 320u;
    g_p2pic.h = 200u;
    g_p2pic.px = g_p2;
    memset(g_dfont, 0, sizeof g_dfont);
    g_dfont[0] = 1u;
    g_dfont[2] = 12u;
    g_dfont[4] = 0x20u;
    g_dfont[5] = 0x7Eu;
    g_dfont[6] = 2u;
    g_dfont[7] = 4u;
    g_dfont[8] = 5u;
    g_dfont[9] = 1u;
    g_dfont[10] = 1u;
    for (y = 0; y < 5; y++) {
        for (g = 1; g < 95; g++) {
            g_dfont[12 + y * 190 + g * 2] = 0xF0u;
        }
    }
    CHECK(pdos_font_parse(g_dfont, (uint32_t)sizeof g_dfont, &g_dfs) == PDOS_D_OK, "dos: the synthetic font parses");
    pdos_glyph_fonts(&g_dfs);
    memset(&r, 0, sizeof r);
    r.shape = d_shape;
    r.page2 = d_page2;
    r.colour = d_colour;
    r.trace = d_trace;
    pmap_dos_set_res(&r);
}

static void d_begin(uint8_t bg)
{
    g_ndtr = 0;
    memset(g_ds.px, bg, (size_t)g_ds.stride * (size_t)g_ds.h);
}

static uint8_t d_px(int32_t x, int32_t y)
{
    return g_ds.px[(size_t)y * (size_t)g_ds.stride + (size_t)x];
}

/* the trace equals want[0..n); g_dmsg holds the trace */
static int d_is(const DTr *want, int n)
{
    int i;
    size_t k = 0;
    int ok = g_ndtr == n;
    g_dmsg[0] = '\0';
    for (i = 0; i < g_ndtr && i < (int)(sizeof g_dtr / sizeof g_dtr[0]); i++) {
        int w;
        if (i < n && (g_dtr[i].layer != want[i].layer || g_dtr[i].step != want[i].step || g_dtr[i].x != want[i].x ||
                      g_dtr[i].y != want[i].y)) {
            ok = 0;
        }
        w = snprintf(g_dmsg + k, sizeof g_dmsg - k, "%d.%d@%d,%d ", g_dtr[i].layer, g_dtr[i].step, (int)g_dtr[i].x,
                     (int)g_dtr[i].y);
        if (w < 0 || (size_t)w >= sizeof g_dmsg - k) {
            break;
        }
        k += (size_t)w;
    }
    return ok;
}

/* the 2 x 2 block of DOS pixel (i, j) of the pen at map pixel (sx, sy) has colour c */
static int d_block(int32_t sx, int32_t sy, int i, int j, uint8_t c)
{
    int32_t x = sx + 2 * i;
    int32_t y = sy + 2 * j;
    return d_px(x, y) == c && d_px(x + 1, y) == c && d_px(x, y + 1) == c && d_px(x + 1, y + 1) == c;
}

static void put_city(int i, int x, int y, int owner, int size, int known, int status, int imp, int stored, int name)
{
    uint8_t *c = g_sn.cities + 28 * i;
    c[0] = (uint8_t)imp;
    c[4] = (uint8_t)x;
    c[5] = (uint8_t)y;
    c[6] = (uint8_t)status;
    c[7] = (uint8_t)size;
    c[8] = (uint8_t)known;
    c[0x0B] = (uint8_t)owner;
    c[0x16] = (uint8_t)name;
    c[0x1A] = (uint8_t)stored;
}

static void dos_squares(void)
{
    W16Rect all = {0, 0, 256, 160};
    W16Rect none = {0, 0, 0, 0};
    const PmapDosDiag *dd = pmap_dos_diag();
    uint32_t sq0;
    uint32_t na0 = dd->no_art;                  /* the D6a model cases drew without a store (no art) */
    int ok;
    int i;
    int j;
    pdos_surf_init(&g_ds, 256, 160, 0);

    /* ocean (14.2 layer 1): the N neighbour land, mask 01h, m9 4: the quarters D294[16], [5], [2], [3] at (0, 0),
     * (8, 0), (8, 8), (0, 8) */
    snap_reset(10);
    put_terrain(20, 19, 2);
    d_begin(0u);
    pmap_dos_square(&g_src, 20, 20, &g_ds, 64, 32, &all);
    {
        static const DTr w[4] = {{PMAP_DL_OCEAN, 16, 32, 16}, {PMAP_DL_OCEAN, 5, 40, 16}, {PMAP_DL_OCEAN, 2, 40, 24},
                                 {PMAP_DL_OCEAN, 3, 32, 24}};
        CHECK(d_is(w, 4), "dos: the ocean quarters by the land mask (%s)", g_dmsg);
    }
    CHECK(d_block(64, 32, 0, 0, d_code(PDOS_SH_COAST, 16)) && d_block(64, 32, 3, 3, d_code(PDOS_SH_COAST, 16)) &&
              d_block(64, 32, 8, 0, d_code(PDOS_SH_COAST, 5)) && d_block(64, 32, 8, 8, d_code(PDOS_SH_COAST, 2)) &&
              d_block(64, 32, 0, 8, d_code(PDOS_SH_COAST, 3)) && d_block(64, 32, 4, 0, 0u),
          "dos: the quarters at 2x, DOS pixel (i, j) the map block (sx + 2i, sy + 2j)");
    /* the row check: row 0's northern neighbours are off the map (no land bit) */
    snap_reset(10);
    d_begin(0u);
    pmap_dos_square(&g_src, 10, 0, &g_ds, 64, 32, &all);
    {
        static const DTr w[4] = {{PMAP_DL_OCEAN, 0, 32, 16}, {PMAP_DL_OCEAN, 1, 40, 16}, {PMAP_DL_OCEAN, 2, 40, 24},
                                 {PMAP_DL_OCEAN, 3, 32, 24}};
        CHECK(d_is(w, 4), "dos: row 0, the rows off the map are not land (%s)", g_dmsg);
    }
    /* layers 1a and 1b: E, SE land and a S river, mask 1Ch: the quarters D294[0], [17], [30], [7], the whole coast
     * from page 2 (E0h, 64h), the mouth D2D4[2] */
    snap_reset(10);
    put_terrain(51, 30, 2);
    put_terrain(51, 31, 2);
    put_terrain(50, 31, 11);
    d_begin(0u);
    pmap_dos_square(&g_src, 50, 30, &g_ds, 96, 64, &all);
    {
        static const DTr w[6] = {{PMAP_DL_OCEAN, 0, 48, 32},  {PMAP_DL_OCEAN, 17, 56, 32}, {PMAP_DL_OCEAN, 30, 56, 40},
                                 {PMAP_DL_OCEAN, 7, 48, 40},  {PMAP_DL_COAST, 0xE0, 48, 32}, {PMAP_DL_MOUTH, 2, 48, 32}};
        CHECK(d_is(w, 6), "dos: a whole-square coast after the quarters, then the mouth (%s)", g_dmsg);
    }
    ok = 1;
    for (j = 0; j < 16; j++) {
        for (i = 0; i < 16; i++) {
            if ((i >= 4 || j >= 4) && !d_block(96, 64, i, j, g_p2[(0x64 + j) * 320 + 0xE0 + i])) {
                ok = 0;
            }
        }
    }
    CHECK(ok && d_block(96, 64, 0, 0, d_code(PDOS_SH_MOUTH, 2)),
          "dos: the coast is page 2's (E0h, 64h, 16 x 16) at 2x, opaque; the mouth over it");

    /* a land square with every layer but the river, the hut and the city (14.2 layers 2..12), in order: grassland
     * (23, 17) (the grass marker: (7x + 11y) & 2 = 0; HasSpecialResource with seed 0), irrigation, mine, road,
     * fortress, pollution, a road to the N, the W neighbour unexplored */
    snap_reset(2);
    put_known(23, 17, 0x6E);
    put_known(23, 16, 0x08);
    g_sn.vis[1 + 22 * 50 + 17] = 0xFEu;
    pmap_src_snap(&g_src, &g_sn);
    d_begin(0u);
    pmap_dos_square(&g_src, 23, 17, &g_ds, 64, 32, &all);
    {
        static const DTr w[10] = {{PMAP_DL_BASE, 0x100, 32, 16}, {PMAP_DL_IRRIGATION, 4, 32, 16},
                                  {PMAP_DL_LAND, 47, 32, 16},    {PMAP_DL_GRASS, 0, 36, 20},
                                  {PMAP_DL_POLLUTION, 6, 32, 16}, {PMAP_DL_ROAD, 0, 32, 16},
                                  {PMAP_DL_MINE, 5, 32, 16},     {PMAP_DL_SPECIAL, 18, 32, 16},
                                  {PMAP_DL_FORTRESS, 30, 32, 16}, {PMAP_DL_EDGE, 3, 32, 16}};
        CHECK(d_is(w, 10), "dos: the land layers in the order of 14.2 (%s)", g_dmsg);
        CHECK(g_dreq[PDOS_SH_ROAD][0] == 1u && g_dreq[PDOS_SH_RAIL][0] == 0u && g_dreq[PDOS_SH_TERRAIN][47] == 1u &&
                  g_dreq[PDOS_SH_ICON][18] == 1u && g_dreq[PDOS_SH_EDGE][3] == 1u,
              "dos: their families (road B27A, terrain B886, icons D4CE, edges 7EEC)");
    }
    /* DCFC set (the core's draw mode not 0): no irrigation, no mine; draw mode 2 or the city screen: no edges */
    g_src.draw_mode = 1;
    d_begin(0u);
    pmap_dos_square(&g_src, 23, 17, &g_ds, 64, 32, &all);
    {
        static const DTr w[8] = {{PMAP_DL_BASE, 0x100, 32, 16},  {PMAP_DL_LAND, 47, 32, 16},
                                 {PMAP_DL_GRASS, 0, 36, 20},     {PMAP_DL_POLLUTION, 6, 32, 16},
                                 {PMAP_DL_ROAD, 0, 32, 16},      {PMAP_DL_SPECIAL, 18, 32, 16},
                                 {PMAP_DL_FORTRESS, 30, 32, 16}, {PMAP_DL_EDGE, 3, 32, 16}};
        CHECK(d_is(w, 8), "dos: DCFC set: no irrigation and no mine (%s)", g_dmsg);
    }
    g_src.draw_mode = 2;
    d_begin(0u);
    pmap_dos_square(&g_src, 23, 17, &g_ds, 64, 32, &all);
    CHECK(g_ndtr == 7 && g_dtr[6].layer == PMAP_DL_FORTRESS, "dos: draw mode 2: no edges (%d)", g_ndtr);
    g_src.draw_mode = 0;
    g_src.city_mode = 1;
    d_begin(0u);
    pmap_dos_square(&g_src, 23, 17, &g_ds, 64, 32, &all);
    CHECK(g_ndtr == 9 && g_dtr[8].layer == PMAP_DL_FORTRESS, "dos: the city screen's map: no edges (%d)", g_ndtr);
    g_src.city_mode = 0;

    /* road and railroad (layer 7): rail to the E (both 11h), road to the N; a lone road: the dot, colour 6; a lone
     * railroad: colour 0 */
    snap_reset(2);
    put_known(30, 40, 0x18);
    put_known(31, 40, 0x18);
    put_known(30, 39, 0x08);
    put_known(34, 40, 0x08);
    put_known(36, 40, 0x18);
    memset(g_dreq, 0, sizeof g_dreq);
    d_begin(0u);
    pmap_dos_square(&g_src, 30, 40, &g_ds, 64, 32, &all);
    {
        static const DTr w[4] = {{PMAP_DL_BASE, 0x100, 32, 16}, {PMAP_DL_LAND, 47, 32, 16}, {PMAP_DL_ROAD, 0, 32, 16},
                                 {PMAP_DL_ROAD, 2, 32, 16}};
        CHECK(d_is(w, 4) && g_dreq[PDOS_SH_ROAD][0] == 1u && g_dreq[PDOS_SH_RAIL][2] == 1u &&
                  g_dreq[PDOS_SH_ROAD][2] == 0u && d_block(64, 32, 0, 0, d_code(PDOS_SH_RAIL, 2)),
              "dos: B27A[0] to the road, B29A[2] to the railroad (%s)", g_dmsg);
    }
    d_begin(0u);
    pmap_dos_square(&g_src, 34, 40, &g_ds, 64, 32, &all);
    {
        static const DTr w[3] = {{PMAP_DL_BASE, 0x100, 32, 16}, {PMAP_DL_LAND, 47, 32, 16}, {PMAP_DL_DOT, 6, 39, 23}};
        CHECK(d_is(w, 3) && d_block(64, 32, 7, 7, 6u) && d_block(64, 32, 8, 8, 6u) &&
                  d_block(64, 32, 9, 9, g_p2[(0x78 + 9) * 320 + 0x100 + 9]),
              "dos: a lone road: the 2 x 2 dot at (7, 7), colour 6 (%s)", g_dmsg);
    }
    d_begin(0u);
    pmap_dos_square(&g_src, 36, 40, &g_ds, 64, 32, &all);
    {
        static const DTr w[4] = {{PMAP_DL_BASE, 0x100, 32, 16}, {PMAP_DL_LAND, 47, 32, 16}, {PMAP_DL_GRASS, 0, 36, 20},
                                 {PMAP_DL_DOT, 0, 39, 23}};
        CHECK(d_is(w, 4) && d_block(64, 32, 7, 7, 0u) && d_block(64, 32, 6, 6, d_code(PDOS_SH_GRASS, 0)),
              "dos: a lone railroad: the dot in colour 0, over the grass marker (%s)", g_dmsg);
    }
    /* the land base is page 2's (100h, 78h) at 2x */
    ok = 1;
    for (j = 4; j < 16; j++) {
        for (i = 4; i < 16; i++) {
            if (!(i >= 4 && i < 8 && j >= 4 && j < 8) && !(i >= 7 && i < 9 && j >= 7 && j < 9) &&
                !d_block(64, 32, i, j, g_p2[(0x78 + j) * 320 + 0x100 + i])) {
                ok = 0;
            }
        }
    }
    CHECK(ok, "dos: the land base, page 2 (100h, 78h, 16 x 16) at 2x");

    /* river (layer 4): N ocean and E river, mask 3: 6DFE[3]; + 16 with the page-2 bit (VGA, R:1AEA:086A): [19]; a lone
     * river, 6DFE[0] or [16], is not drawn (not cut) */
    snap_reset(2);
    put_terrain(30, 30, 11);
    put_terrain(30, 29, 10);
    put_terrain(31, 30, 11);
    put_terrain(40, 20, 11);
    memset(g_dreq, 0, sizeof g_dreq);
    d_begin(0u);
    pmap_dos_square(&g_src, 30, 30, &g_ds, 64, 32, &all);
    {
        static const DTr w[2] = {{PMAP_DL_BASE, 0x100, 32, 16}, {PMAP_DL_RIVER, 3, 32, 16}};
        CHECK(d_is(w, 2), "dos: the river set by the core's terrain, without the page-2 bit (%s)", g_dmsg);
    }
    g_sn.scr[(30 + 150) * 320 + 30] = 8u;
    d_begin(0u);
    pmap_dos_square(&g_src, 30, 30, &g_ds, 64, 32, &all);
    CHECK(g_ndtr == 2 && g_dtr[1].layer == PMAP_DL_RIVER && g_dtr[1].step == 19,
          "dos: with the page-2 bit 8: + 16, [19] (%s)", (d_is(NULL, 0), g_dmsg));
    d_begin(0u);
    pmap_dos_square(&g_src, 40, 20, &g_ds, 64, 32, &all);
    CHECK(g_ndtr == 2 && g_dtr[1].layer == PMAP_DL_RIVER && g_dtr[1].step == 0 && g_dreq[PDOS_SH_RIVER][0] == 0u,
          "dos: a lone river: 6DFE[0] is not cut, nothing drawn (%u)", g_dreq[PDOS_SH_RIVER][0]);

    /* a hut (layer 10): (20, 20) with seed 0, not visited */
    snap_reset(2);
    g_sn.vis[1 + 20 * 50 + 20] = 0xFEu;
    pmap_src_snap(&g_src, &g_sn);
    d_begin(0u);
    pmap_dos_square(&g_src, 20, 20, &g_ds, 64, 32, &all);
    {
        static const DTr w[4] = {{PMAP_DL_BASE, 0x100, 32, 16}, {PMAP_DL_LAND, 47, 32, 16}, {PMAP_DL_GRASS, 0, 36, 20},
                                 {PMAP_DL_HUT, 31, 32, 16}};
        CHECK(d_is(w, 4), "dos: a hut, D4CE[1Fh] (%s)", g_dmsg);
    }

    /* cities (layer 13; 14.4): the human's city 0 (size 12, walls, a stored unit); a foreign city of known size 0
     * (skipped); a foreign city of known size 2 (real 7); the human's city in disorder */
    snap_reset(2);
    put_city(0, 60, 30, 0, 12, 5, 0x00, 0x80, 3, 0);
    put_city(1, 62, 30, 3, 4, 0, 0x00, 0x00, 0xFF, 1);
    put_city(2, 64, 30, 2, 7, 2, 0x00, 0x00, 0xFF, 2);
    put_city(3, 68, 30, 0, 3, 3, 0x01, 0x00, 0xFF, 3);
    put_known(60, 30, 1);
    put_known(62, 30, 1);
    put_known(64, 30, 1);
    put_known(68, 30, 1);
    memset(g_dreq, 0, sizeof g_dreq);
    d_begin(0u);
    pmap_dos_square(&g_src, 60, 30, &g_ds, 128, 64, &all);
    {
        static const DTr w[10] = {{PMAP_DL_BASE, 0x100, 64, 32}, {PMAP_DL_LAND, 47, 64, 32}, {PMAP_DL_CITY, 101, 65, 33},
                                  {PMAP_DL_CITY, 102, 66, 33},   {PMAP_DL_CITY, 103, 66, 34}, {PMAP_DL_CITY, 28, 65, 33},
                                  {PMAP_DL_CITY, 104, 66, 34},   {PMAP_DL_CITY, 105, 67, 37}, {PMAP_DL_CITY, 106, 64, 32},
                                  {PMAP_DL_CITY, 29, 65, 33}};
        CHECK(d_is(w, 10), "dos: the city's steps (R:1AEA:0C38..0DE7) (%s)", g_dmsg);
    }
    CHECK(d_block(128, 64, 10, 10, 60u) && d_block(128, 64, 1, 8, 15u) && d_block(128, 64, 14, 8, 60u) &&
              d_block(128, 64, 0, 8, 0u) && d_block(128, 64, 15, 8, 0u) && d_block(128, 64, 3, 5, 0u) &&
              d_block(128, 64, 8, 9, 0u) && d_block(128, 64, 7, 5, 60u),
          "dos: the city's pixels: the outlines 15 and 1956, the 1946 fill recoloured 5 -> 1956, the size '12' in 0 at "
          "(3, 5), the unit outline 0");
    d_begin(0u);
    pmap_dos_square(&g_src, 62, 30, &g_ds, 128, 64, &all);
    CHECK(g_ndtr == 3 && g_dtr[2].layer == PMAP_DL_GRASS, "dos: a foreign city of known size 0 is not drawn (%s)",
          (d_is(NULL, 0), g_dmsg));
    d_begin(0u);
    pmap_dos_square(&g_src, 64, 30, &g_ds, 128, 64, &all);
    {
        static const DTr w[8] = {{PMAP_DL_BASE, 0x100, 64, 32}, {PMAP_DL_LAND, 47, 64, 32}, {PMAP_DL_CITY, 101, 65, 33},
                                 {PMAP_DL_CITY, 102, 66, 33},   {PMAP_DL_CITY, 103, 66, 34}, {PMAP_DL_CITY, 28, 65, 33},
                                 {PMAP_DL_CITY, 104, 66, 34},   {PMAP_DL_CITY, 105, 70, 37}};
        CHECK(d_is(w, 8) && d_block(128, 64, 10, 10, 52u) && d_block(128, 64, 6, 5, 0u) && d_block(128, 64, 11, 5, 52u),
              "dos: a foreign city: its known size '2' at (6, 5), its colours (%s)", g_dmsg);
    }
    d_begin(0u);
    pmap_dos_square(&g_src, 68, 30, &g_ds, 128, 64, &all);
    CHECK(g_ndtr == 8 && g_dtr[7].layer == PMAP_DL_CITY && g_dtr[7].step == 4 && g_dtr[7].x == 69 &&
              g_dtr[7].y == 34 && g_dreq[PDOS_SH_CITIZEN][4] == 1u,
          "dos: civil disorder: 6E9E at (5, 2) instead of the size (%s)", (d_is(NULL, 0), g_dmsg));

    /* units (14.3): R:1AEA:0E29's stack shadow and carried rule, R:1AEA:0FB3's marks */
    snap_reset(2);
    put_terrain(40, 40, 10);
    put_type(0, 0, 1);
    put_type(2, 0, 1);
    put_type(3, 0, 1);
    put_type(5, 1, 1);
    put_type(6, 2, 1);
    put_unit(1, 0, 12, 11, 2, 0x08, 3);
    d_begin(0u);
    pmap_dos_unit(&g_src, 1, 0, &g_ds, 64, 32, &all, MW_UNIT_STACK);
    {
        static const DTr w[3] = {{PMAP_DL_STACK, 98, 33, 17}, {PMAP_DL_UNIT, 98, 32, 16}, {PMAP_DL_FORTIFIED, 29, 32, 16}};
        CHECK(d_is(w, 3) && d_block(64, 32, 0, 0, d_code(PDOS_SH_ICON, 29)) && d_block(64, 32, 4, 4, 5u),
              "dos: a stack: D4CE[40h + 20h c + t] at (1, 1), then at (0, 0); fortified D4CE[1Dh] (%s)", g_dmsg);
    }
    put_unit(0, 1, 12, 11, 3, 0x04, 0xFF);
    g_sn.units[12 * 1 + 6] = 5u;
    d_begin(0x55u);
    pmap_dos_unit(&g_src, 0, 1, &g_ds, 64, 32, &all, MW_UNIT_STACK);
    {
        static const DTr w[3] = {{PMAP_DL_UNIT, 67, 32, 16}, {PMAP_DL_LETTER, 'F', 36, 23}, {PMAP_DL_LETTER, 'G', 36, 23}};
        CHECK(d_is(w, 3) && d_block(64, 32, 4, 7, 15u) && d_block(64, 32, 4, 12, 0u) && d_block(64, 32, 4, 13, 0x55u),
              "dos: fortifying 'F', the player's goto 'G', shadowed in 15 (%s)", g_dmsg);
    }
    put_unit(1, 1, 12, 11, 3, 0x04, 0xFF);
    d_begin(0x55u);
    pmap_dos_unit(&g_src, 1, 1, &g_ds, 64, 32, &all, MW_UNIT_STACK);
    CHECK(g_ndtr == 2 && d_block(64, 32, 4, 7, 9u), "dos: civilisation 1's letters in 9 (%d)", g_ndtr);
    {
        static const struct {
            int type, fl, ch;
        } v[8] = {{0, 0x40, 'I'}, {3, 0x40, '?'}, {3, 0x80, 'M'}, {3, 0xC0, 'F'},
                  {3, 0x82, 'P'}, {3, 0xC2, 'P'}, {3, 0x02, 'R'}, {5, 0x02, 0}};
        int k;
        ok = 1;
        for (k = 0; k < 8; k++) {
            put_unit(0, 2, 12, 11, v[k].type, v[k].fl, 0xFF);
            d_begin(0x55u);
            pmap_dos_unit(&g_src, 0, 2, &g_ds, 64, 32, &all, MW_UNIT_STACK);
            if (v[k].ch != 0) {
                ok = ok && g_ndtr == 2 && g_dtr[1].layer == PMAP_DL_LETTER && g_dtr[1].step == v[k].ch &&
                     d_block(64, 32, -1, 8, 7u) && d_block(64, 32, 14, 8, 7u);
            } else {
                ok = ok && g_ndtr == 1;         /* an air unit: no letter */
            }
        }
        CHECK(ok, "dos: the work letters R, I/?, M, F, P and their outline in 7; none for an air unit");
    }
    put_unit(2, 0, 12, 11, 2, 0x01, 0xFF);
    d_begin(0x55u);
    for (j = 0; j < 2; j++) {
        for (i = 0; i < 2; i++) {
            g_ds.px[(60 + j) * g_ds.stride + 90 + i] = 8u;
            g_ds.px[(60 + j) * g_ds.stride + 96 + i] = 8u;
        }
    }
    pmap_dos_unit(&g_src, 2, 0, &g_ds, 64, 32, &all, MW_UNIT_STACK);
    {
        static const DTr w[2] = {{PMAP_DL_UNIT, 130, 32, 16}, {PMAP_DL_SENTRY, 0, 32, 16}};
        CHECK(d_is(w, 2) && d_block(64, 32, 0, 0, 7u) && d_block(64, 32, 13, 14, 7u) && d_block(64, 32, 16, 14, 8u),
              "dos: a sentry: 5 -> 7, then 8 -> 7 over the 16 x 16 square (%s)", g_dmsg);
    }
    put_unit(3, 0, 40, 40, 2, 0x01, 0xFF);
    put_unit(3, 1, 40, 40, 6, 0x01, 0xFF);
    d_begin(0u);
    pmap_dos_unit(&g_src, 3, 0, &g_ds, 64, 32, &all, MW_UNIT_STACK);
    CHECK(g_ndtr == 0, "dos: a sentried land unit on the ocean is carried: not drawn (%d)", g_ndtr);
    pmap_dos_unit(&g_src, 3, 0, &g_ds, 64, 32, &all, MW_UNIT_AT);
    pmap_dos_unit(&g_src, 3, 1, &g_ds, 64, 32, &all, MW_UNIT_STACK);
    {
        static const DTr w[4] = {{PMAP_DL_UNIT, 162, 32, 16}, {PMAP_DL_SENTRY, 0, 32, 16}, {PMAP_DL_UNIT, 166, 32, 16},
                                 {PMAP_DL_SENTRY, 0, 32, 16}};
        CHECK(d_is(w, 4), "dos: DrawUnitAt draws it; a sentried ship is drawn (%s)", g_dmsg);
    }

    /* labels (14.5): the clamp, the bottom rule, the truncation to 147h - px, the box */
    {
        W16Rect box;
        int r1 = pmap_dos_label_box("ROME", 64, 32, &all, &box);
        CHECK(r1 && box.l == 48 && box.t == 64 && box.r == 88 && box.b == 78,
              "dos: a label box: (px - 16, py + 32), 2 x the width, 2 x (line height + 1) (%d: %d %d %d %d)", r1, box.l,
              box.t, box.r, box.b);
        r1 = pmap_dos_label_box("ROME", 8, 32, &all, &box);
        CHECK(r1 && box.l == 0, "dos: clamped at the client's left edge (%d)", box.l);
        CHECK(!pmap_dos_label_box("ROME", 64, 128, &all, &box) && pmap_dos_label_box("ROME", 64, 126, &all, &box),
              "dos: the bottom rule (py < B8h): not drawn when its top is not inside the client");
        r1 = pmap_dos_label_box("ATHENS", 220, 32, &all, &box);
        CHECK(r1 && box.l == 204 && box.r - box.l == 50, "dos: truncated to 25 DOS pixels: 'ATH.N' (%d %d)", box.l,
              box.r);
        d_begin(0x55u);
        pmap_dos_label("ATHENS", 220, 32, &g_ds, &all, &all);
        CHECK(g_ndtr == 1 && g_dtr[0].layer == PMAP_DL_LABEL && g_dtr[0].step == 5 && g_dtr[0].x == 102 &&
                  g_dtr[0].y == 32,
              "dos: the drawn label is the truncated one (%s)", (d_is(NULL, 0), g_dmsg));
        d_begin(0x55u);
        pmap_dos_label("ROME", 64, 32, &g_ds, &all, &all);
        CHECK(d_block(48, 64, 0, 0, 11u) && d_block(48, 64, 0, 4, 11u) && d_block(48, 64, 0, 5, 0u) &&
                  d_block(48, 64, 0, 6, 0x55u) && d_block(48, 64, 4, 0, 0x55u),
              "dos: the label shadowed in 0, the text in 0Bh, at 2x");
    }

    /* the move and combat frames' shapes; an odd position; the left clip; nothing for an empty clip */
    d_begin(0x55u);
    pmap_dos_sprite(98, &g_ds, 4, 4, &all);
    CHECK(g_ndtr == 1 && g_dtr[0].layer == PMAP_DL_SPRITE && g_dtr[0].step == 98 && d_block(4, 4, 0, 0, 5u) &&
              d_block(4, 4, 3, 3, 5u) && d_block(4, 4, 4, 4, 0x55u),
          "dos: D4CE[98] at (4, 4), 4 x 4 DOS pixels at 2x");
    snap_reset(2);
    d_begin(0x55u);
    i = (int)dd->odd;
    pmap_dos_square(&g_src, 30, 40, &g_ds, 65, 32, &all);
    CHECK(dd->odd == (uint32_t)i + 1u && d_px(65, 32) == d_code(PDOS_SH_TERRAIN, 47) && d_px(72, 39) ==
              d_code(PDOS_SH_TERRAIN, 47) && d_px(64, 32) == 0x55u,
          "dos: an odd position (counted) starts at its own map pixel");
    d_begin(0x55u);
    pmap_dos_square(&g_src, 30, 40, &g_ds, -16, 32, &all);
    CHECK(d_px(0, 32) == g_p2[0x78 * 320 + 0x100 + 8] && d_px(1, 33) == g_p2[0x78 * 320 + 0x100 + 8] &&
              d_px(14, 32) == g_p2[0x78 * 320 + 0x100 + 15] && d_px(16, 32) == 0x55u,
          "dos: a square cut by the client's left edge");
    sq0 = dd->squares;
    pmap_dos_square(&g_src, 30, 40, &g_ds, 64, 32, &none);
    CHECK(dd->squares == sq0 && dd->no_art == na0, "dos: an empty clip draws nothing; all art found (%u)",
          dd->no_art - na0);
    pdos_surf_free(&g_ds);
}

/* OPT-GFX-EGA-04: R:1AEA:03BA's EGA branches (docs/dos/EGA-BRANCHES.md 5) on the test's art, page 3 a gradient of
 * EGA colours 1..15 (a picture without E0: its pixels as they are) */
static uint8_t g_p3[320 * 200];
static PdosPic g_p3pic;

static const PdosPic *d_page3(void)
{
    return &g_p3pic;
}

static int d_ega_on(void)
{
    return 1;
}

static void dos_squares_ega(void)
{
    W16Rect all = {0, 0, 256, 160};
    PmapDosRes r;
    int ok;
    int i;
    int j;
    for (j = 0; j < 200; j++) {
        for (i = 0; i < 320; i++) {
            g_p3[j * 320 + i] = (uint8_t)(1 + (i + 2 * j) % 15);
        }
    }
    memset(&g_p3pic, 0, sizeof g_p3pic);
    g_p3pic.w = 320u;
    g_p3pic.h = 200u;
    g_p3pic.px = g_p3;
    memset(&r, 0, sizeof r);
    r.shape = d_shape;
    r.page2 = d_page2;
    r.page3 = d_page3;
    r.ega = d_ega_on;
    r.colour = d_colour;
    r.trace = d_trace;
    pmap_dos_set_res(&r);
    pdos_surf_init(&g_ds, 256, 160, 0);

    /* ocean: N and W land and a S river (land too): mask 13, one copy from page 3 (D0h, 40h); no quarters, coast or
     * mouth */
    snap_reset(10);
    put_terrain(20, 19, 2);
    put_terrain(19, 20, 2);
    put_terrain(20, 21, 11);
    d_begin(0u);
    pmap_dos_square(&g_src, 20, 20, &g_ds, 64, 32, &all);
    {
        static const DTr w[1] = {{PMAP_DL_OCEAN, 0xD0, 32, 16}};
        CHECK(d_is(w, 1), "dos EGA: an ocean square is one page-3 copy by its N, E, S, W land mask (%s)", g_dmsg);
    }
    ok = 1;
    for (j = 0; j < 16; j++) {
        for (i = 0; i < 16; i++) {
            ok &= d_block(64, 32, i, j, g_p3[(0x40 + j) * 320 + 0xD0 + i]);
        }
    }
    CHECK(ok, "dos EGA: the ocean square is page 3's (16 mask, 40h, 16 x 16) at 2x");
    /* the row check: row 0's N neighbour is off the map; the E neighbour land: mask 2 */
    snap_reset(10);
    put_terrain(11, 0, 2);
    d_begin(0u);
    pmap_dos_square(&g_src, 10, 0, &g_ds, 64, 32, &all);
    CHECK(g_ndtr == 1 && g_dtr[0].step == 0x20, "dos EGA: row 0, the row off the map is not land (%s)",
          (d_is(NULL, 0), g_dmsg));

    /* land: Grassland (23, 17), (11y + 7x) & 2 = 0: variant 0, B886[32], no marker; the base page 3's (0, 50h);
     * pollution as the four recolours, after the terrain shape */
    snap_reset(2);
    put_known(23, 17, 0x40);
    d_begin(0u);
    pmap_dos_square(&g_src, 23, 17, &g_ds, 64, 32, &all);
    {
        static const DTr w[7] = {{PMAP_DL_BASE, 0, 32, 16},         {PMAP_DL_LAND, 32, 32, 16},
                                 {PMAP_DL_POLLUTION, 0x20, 32, 16}, {PMAP_DL_POLLUTION, 0xAF, 32, 16},
                                 {PMAP_DL_POLLUTION, 0x98, 32, 16}, {PMAP_DL_POLLUTION, 0xB0, 32, 16},
                                 {PMAP_DL_SPECIAL, 18, 32, 16}};
        CHECK(d_is(w, 7), "dos EGA: base, variant 0, no Grassland marker, the pollution recolours (%s)", g_dmsg);
    }
    ok = 1;
    for (j = 0; j < 16; j++) {
        for (i = 0; i < 16; i++) {
            uint8_t v = g_p3[(0x50 + j) * 320 + i];
            uint8_t want = v == 2u ? 0u : v == 10u ? 15u : v == 9u ? 8u : v == 11u ? 0u : v;
            if (i >= 4 || j >= 4) {
                ok &= d_block(64, 32, i, j, want);
            }
        }
    }
    CHECK(ok, "dos EGA: the base at 2x with 2 -> 0, 10 -> 15, 9 -> 8, 11 -> 0 (recoloured in that order)");
    /* (24, 17): (11y + 7x) & 2 = 2, variant 1; plains (25, 17): (x + y) & 1 = 0, plains (26, 17): 1 */
    d_begin(0u);
    pmap_dos_square(&g_src, 24, 17, &g_ds, 64, 32, &all);
    CHECK(g_ndtr >= 2 && g_dtr[1].layer == PMAP_DL_LAND && g_dtr[1].step == 33, "dos EGA: Grassland variant 1 (%s)",
          (d_is(NULL, 0), g_dmsg));
    put_terrain(25, 17, 1);
    put_terrain(26, 17, 1);
    pmap_src_snap(&g_src, &g_sn);
    d_begin(0u);
    pmap_dos_square(&g_src, 25, 17, &g_ds, 64, 32, &all);
    ok = g_ndtr >= 2 && g_dtr[1].step == 16;
    d_begin(0u);
    pmap_dos_square(&g_src, 26, 17, &g_ds, 64, 32, &all);
    CHECK(ok && g_ndtr >= 2 && g_dtr[1].step == 17, "dos EGA: other land, variant (x + y) & 1 (%s)",
          (d_is(NULL, 0), g_dmsg));

    /* river: N ocean and E river: mask 3, + 16 always (no page-2 bit): [19] */
    snap_reset(2);
    put_terrain(30, 30, 11);
    put_terrain(30, 29, 10);
    put_terrain(31, 30, 11);
    d_begin(0u);
    pmap_dos_square(&g_src, 30, 30, &g_ds, 64, 32, &all);
    {
        static const DTr w[2] = {{PMAP_DL_BASE, 0, 32, 16}, {PMAP_DL_RIVER, 19, 32, 16}};
        CHECK(d_is(w, 2), "dos EGA: the river's second set without the page-2 bit (%s)", g_dmsg);
    }
    pdos_surf_free(&g_ds);
    d_seam();                                   /* the VGA rules again for the tests that follow */
}

/* OPT-GFX-PC98-04: the PC-98 driver's squares (docs/pc98-graphics-record.md 4.5): R:1AEA:03BA's 256-colour path
 * without its page copies (the PC-98 root 2016:046E..0D36), the land base the river table's entry 0 */
static void dos_squares_p98(void)
{
    W16Rect all = {0, 0, 256, 160};
    PmapDosRes r;
    uint32_t base0;
    memset(&r, 0, sizeof r);
    r.shape = d_shape;
    r.page2 = d_page2;
    r.page3 = d_page3;
    r.ega = d_ega_on;
    r.p98 = d_ega_on;
    r.colour = d_colour;
    r.trace = d_trace;
    pmap_dos_set_res(&r);
    pdos_surf_init(&g_ds, 256, 160, 0);

    /* ocean, E, SE land and a S river, mask 1Ch: the quarters and the mouth as on VGA, no whole-square coast */
    snap_reset(10);
    put_terrain(51, 30, 2);
    put_terrain(51, 31, 2);
    put_terrain(50, 31, 11);
    d_begin(0u);
    pmap_dos_square(&g_src, 50, 30, &g_ds, 96, 64, &all);
    {
        static const DTr w[5] = {{PMAP_DL_OCEAN, 0, 48, 32}, {PMAP_DL_OCEAN, 17, 56, 32}, {PMAP_DL_OCEAN, 30, 56, 40},
                                 {PMAP_DL_OCEAN, 7, 48, 40}, {PMAP_DL_MOUTH, 2, 48, 32}};
        CHECK(d_is(w, 5), "dos PC-98: an ocean square's quarters and mouth, no page-2 coast (2016:05EA..06A5; %s)",
              g_dmsg);
    }

    /* land: Grassland (23, 17) with pollution: the base 6DFE[0] (7ED4[0]), the terrain by its 16 masks, the marker,
     * pollution icon 6 (no recolours) */
    snap_reset(2);
    put_known(23, 17, 0x40);
    base0 = g_dreq[PDOS_SH_RIVER][0];
    d_begin(0u);
    pmap_dos_square(&g_src, 23, 17, &g_ds, 64, 32, &all);
    {
        static const DTr w[5] = {{PMAP_DL_BASE, 0, 32, 16}, {PMAP_DL_LAND, 47, 32, 16}, {PMAP_DL_GRASS, 0, 36, 20},
                                 {PMAP_DL_POLLUTION, 6, 32, 16}, {PMAP_DL_SPECIAL, 18, 32, 16}};
        CHECK(d_is(w, 5) && g_dreq[PDOS_SH_RIVER][0] == base0 + 1u,
              "dos PC-98: the land base the river table's entry 0, terrain mask 15, the marker, pollution icon 6 "
              "(2016:06C0, 07F1; %s)", g_dmsg);
    }

    /* a lone road and a lone railroad: the dot in D:1AE2[6] = 3 and D:1AE2[0] = 0 of the map's palette */
    {
        int rail;
        for (rail = 0; rail < 2; rail++) {
            snap_reset(2);
            put_known(23, 17, rail ? 0x18 : 8);
            d_begin(0u);
            pmap_dos_square(&g_src, 23, 17, &g_ds, 64, 32, &all);
            CHECK(d_px(64 + 14, 32 + 14) == PDOS_P98_MAP_DAC + (rail ? 0u : 3u),
                  "dos PC-98: a lone %s's dot (1016:0963..097F)", rail ? "railroad" : "road");
        }
    }

    /* an isolated river (no river or ocean neighbour): its entry 16 + 0 is drawn (7EF4 = 7ED4: the base again) */
    snap_reset(2);
    put_terrain(30, 30, 11);
    d_begin(0u);
    pmap_dos_square(&g_src, 30, 30, &g_ds, 64, 32, &all);
    {
        static const DTr w[2] = {{PMAP_DL_BASE, 0, 32, 16}, {PMAP_DL_RIVER, 16, 32, 16}};
        CHECK(d_is(w, 2), "dos PC-98: a river of mask 0 draws its entry (2016:0756; %s)", g_dmsg);
    }

    /* the city box (2016:0B28..0CEA): the human's city 0 (size 12, walls, a stored unit) at map pixel (128, 64) */
    snap_reset(2);
    put_city(0, 60, 30, 0, 12, 5, 0x00, 0x80, 3, 0);
    put_known(60, 30, 1);
    d_begin(0u);
    pmap_dos_square(&g_src, 60, 30, &g_ds, 128, 64, &all);
    {
        static const DTr w[7] = {{PMAP_DL_BASE, 0, 64, 32},  {PMAP_DL_LAND, 47, 64, 32},  {PMAP_DL_CITY, 111, 66, 34},
                                 {PMAP_DL_CITY, 28, 64, 32}, {PMAP_DL_CITY, 115, 67, 37}, {PMAP_DL_CITY, 116, 64, 32},
                                 {PMAP_DL_CITY, 29, 65, 33}};
        int32_t i;
        int32_t white = 0;
        for (i = 0; i < 32 * 32; i++) {
            white += d_px(128 + i % 32, 64 + i / 32) == PDOS_P98_MAP_DAC + 15u;
        }
        CHECK(d_is(w, 7), "dos PC-98: the city box's steps, icon 1Ch at (x, y), no recolour (%s)", g_dmsg);
        CHECK(d_px(128 + 27, 64 + 26) == PDOS_P98_MAP_DAC + 4u && d_px(128 + 28, 64 + 16) == PDOS_P98_MAP_DAC &&
                  d_px(128 + 29, 64 + 16) == PDOS_P98_MAP_DAC + 13u && d_px(128 + 2, 64 + 16) == PDOS_P98_MAP_DAC + 13u &&
                  d_px(128 + 30, 64 + 16) == PDOS_P98_MAP_DAC && d_px(128 + 0, 64 + 16) == PDOS_P98_MAP_DAC &&
                  d_px(128 + 31, 64 + 16) != PDOS_P98_MAP_DAC && white > 0,
              "dos PC-98: the city box's pixels: 1A2A[0] = 4 inside, the black and two white single lines, the unit's "
              "frame one pixel wide, the size's white copy (%d)", (int)white);
    }

    /* a label (2016:0124..01C8): light yellow (5) over a white (13) copy one pixel right, at (x - 8, y + 30) */
    {
        W16Rect box;
        int32_t i;
        int32_t yel = 0;
        int32_t wh = 0;
        int32_t cyan = 0;
        int32_t left = 255;
        memset(g_ds.px, 0, (size_t)g_ds.stride * (size_t)g_ds.h);
        pmap_dos_label("Rome", 64, 32, &g_ds, &all, &all);
        for (i = 0; i < 256 * 160; i++) {
            uint8_t v = d_px(i % 256, i / 256);
            yel += v == PDOS_P98_MAP_DAC + 5u;
            wh += v == PDOS_P98_MAP_DAC + 13u;
            cyan += v == 11u;
            if (v != 0u && i % 256 < left) {
                left = i % 256;
            }
        }
        CHECK(yel > 0 && wh > 0 && cyan == 0 && left == 56 && pmap_dos_label_box("Rome", 64, 32, &all, &box) &&
                  box.l == 56 && box.t == 62,
              "dos PC-98: a label in 5 over 13, from (56, 62) (%d, %d, %d, %d)", (int)yel, (int)wh, (int)cyan, (int)left);
    }
    pdos_surf_free(&g_ds);
    d_seam();
}

/* the DOS rule set through the model: the macros, the fills, copies, raw bits and DrawTile (9.3, 14.6), and the map
 * element (draft B 6.2) with its exclusions */
static void m_probe_at(uint16_t id, int phase, uint32_t ra, uint32_t base)
{
    ObsProbe p = pdos_mkprobe(id, phase, ra, 0u);
    p.arg_base = base;
    pdos_shadow_on_probe(&p);
    pmap_model_probe(&p);
}

static void dos_model(void)
{
    static uint8_t sref[M_SW * M_SH];
    PdosShadowQ eq;
    PmapModelQ mq;
    PdosSurf rs;
    PdosSurf rss;
    W16Rect all = {0, 0, M_PW, M_PH};
    W16Rect sall = {0, 0, M_SW, M_SH};
    const PmapModelDiag *dg = pmap_model_diag();
    const PmapDosDiag *dd = pmap_dos_diag();
    PdosSurf *ps;
    PdosSurf *ws;
    PdosSurf *ss;
    uint32_t ud0;
    int16_t a[4];
    int32_t y;
    int32_t x;
    int ok;

    d_seam();
    snap_reset(2);
    put_type(2, 0, 1);
    put_unit(1, 0, 12, 11, 2, 0, 3);
    put_city(0, 13, 10, 0, 4, 4, 0, 0, 0xFF, 7);
    memcpy(g_sn.names + 32 * 7, "ROME", 5u);
    memset(&eq, 0, sizeof eq);
    eq.dc_target = me_dc_target;
    eq.wnd_client = me_wnd_client;
    eq.read = fm_read;
    memset(&mq, 0, sizeof mq);
    mq.read = fm_read;
    mq.dc_bitmap = m_bitmap_of;
    mq.dc = mm_dc;
    mq.block = mm_block;
    mq.bitmap = mm_bitmap;
    mq.src = mm_src;
    mq.res_load = mm_res;
    mq.client_origin = mm_origin;
    pdos_shadow_set_query(&eq);
    pmap_model_set_query(&mq);
    model_globals();
    model_tile_block();
    pdos_compose_reset();
    pdos_shadow_reset();
    CHECK(pmap_model_register(0) == 0, "dos model: registered (the DOS rule set alone)");
    g_mlog[0] = '\0';
    g_mlines = 0;
    pmap_model_set_log(m_log, NULL);
    m_bitmap(OBS_BMP_CREATE, M_BMP_P, M_PW, M_PH);
    m_bitmap(OBS_BMP_CREATE, M_BMP_S, M_SW, M_SH);
    m_bitmap(OBS_BMP_CREATE, M_BMP_X, 32, 32);
    ud0 = pdos_shadow_unexplained_rs(PDOS_RS_DOS);
    pdos_surf_init(&rs, M_PW, M_PH, 0);
    pdos_surf_init(&rss, M_SW, M_SH, 0);

    /* DrawMapTile(10, 10, 64, 32): the DOS square at the entry, the core's copy inside dropped */
    a[0] = 10;
    a[1] = 10;
    a[2] = 64;
    a[3] = 32;
    m_args(4, a);
    m_probe(OBS_P_DrawMapTile, OBS_ENTER, 0x11101111u);
    m_blt(M_HDC_P, 0u, 64, 32, 96, 64, M_HDC_X, 0, 0);
    m_probe(OBS_P_DrawMapTile, OBS_EXIT, 0x11101111u);
    pmap_dos_square(&g_src, 10, 10, &rs, 64, 32, &all);
    ps = m_surf(PDOS_SK_BITMAP, M_BMP_P, PDOS_RS_DOS);
    CHECK(ps != NULL && m_diff(ps, rs.px, M_PW, M_PH) == -1 && dg->dos_squares == 1u &&
              pdos_shadow_unexplained_rs(PDOS_RS_DOS) == ud0,
          "dos model: DrawMapTile drawn by the DOS rules at its entry (diff %d, squares %u)",
          (int)m_diff(ps, rs.px, M_PW, M_PH), dg->dos_squares);

    /* with g_autoFlushToWindow: the flush's copy P -> Wn is a copy between the DOS shadows */
    fm_put16(0x12B0009Au, 1u);
    a[0] = 11;
    a[2] = 96;
    m_args(4, a);
    m_probe(OBS_P_DrawMapTile, OBS_ENTER, 0x11101111u);
    m_blt(M_HDC_P, 0u, 96, 32, 128, 64, M_HDC_X, 0, 0);
    m_blt(M_HDC_W, M_WN, 96, 32, 128, 64, M_HDC_P, 96, 32);
    m_probe(OBS_P_DrawMapTile, OBS_EXIT, 0x11101111u);
    fm_put16(0x12B0009Au, 0u);
    pmap_dos_square(&g_src, 11, 10, &rs, 96, 32, &all);
    ws = m_surf(PDOS_SK_WINDOW, M_WN, PDOS_RS_DOS);
    ok = ws != NULL;
    for (y = 0; ok && y < M_PH; y++) {
        for (x = 0; x < M_PW; x++) {
            uint8_t want = x >= 96 && x < 128 && y >= 32 && y < 64 ? rs.px[y * M_PW + x] : 0u;
            if (ws->px[(size_t)y * (size_t)ws->stride + (size_t)x] != want) {
                ok = 0;
            }
        }
    }
    CHECK(ok && m_diff(ps, rs.px, M_PW, M_PH) == -1 && dg->dos_squares == 2u && dg->dos_copies == 1u &&
              pdos_shadow_unexplained_rs(PDOS_RS_DOS) == ud0,
          "dos model: the flush copies the DOS square into Wn_dos (copies %u)", dg->dos_copies);

    /* a black fill outside the macros: DOS colour 0; a pixel: unexplained, nothing drawn */
    {
        ObsDraw d;
        memset(&d, 0, sizeof d);
        d.op = OBS_OP_FILLRECT;
        d.hdc = M_HDC_P;
        d.hbmp = M_BMP_P;
        d.rect.l = 64;
        d.rect.t = 32;
        d.rect.r = 96;
        d.rect.b = 64;
        d.changed = d.rect;
        m_draw(&d, 0u);
        for (y = 32; y < 64; y++) {
            memset(rs.px + y * M_PW + 64, 0, 32u);
        }
        CHECK(m_diff(ps, rs.px, M_PW, M_PH) == -1 && dg->dos_fills == 1u && pdos_shadow_unexplained_rs(PDOS_RS_DOS) == ud0,
              "dos model: a black fill is DOS colour 0 (fills %u)", dg->dos_fills);
        memset(&d, 0, sizeof d);
        d.op = OBS_OP_SETPIXEL;
        d.hdc = M_HDC_P;
        d.hbmp = M_BMP_P;
        d.x = 100;
        d.y = 40;
        d.rect.l = 100;
        d.rect.t = 40;
        d.rect.r = 101;
        d.rect.b = 41;
        d.changed = d.rect;
        m_draw(&d, 0u);
        CHECK(m_diff(ps, rs.px, M_PW, M_PH) == -1 && dg->dos_unexplained == 1u &&
                  pdos_shadow_unexplained_rs(PDOS_RS_DOS) == ud0 + 1u && strstr(g_mlog, "unexplained dos-draw") != NULL,
              "dos model: a pixel outside the macros is unexplained, not drawn (%u, log '%s')", dg->dos_unexplained,
              g_mlog);
    }

    /* DrawUnit(1, 0): R:1AEA:0E29 at the core's square (128, 32); DrawUnitAt and the frames inside are muted */
    a[0] = 1;
    a[1] = 0;
    m_args(2, a);
    m_probe(OBS_P_DrawUnit, OBS_ENTER, 0x11102222u);
    a[2] = 264;
    a[3] = 24;
    m_args(4, a);
    m_probe(OBS_P_DrawUnitAt, OBS_ENTER, 0x11103333u);
    model_draw_tile(0x12D84542u, 128, 32, 0u, M_HDC_P);
    m_probe(OBS_P_DrawUnitAt, OBS_EXIT, 0x11103333u);
    m_probe(OBS_P_DrawUnit, OBS_EXIT, 0x11102222u);
    pmap_dos_unit(&g_src, 1, 0, &rs, 128, 32, &all, MW_UNIT_STACK);
    CHECK(m_diff(ps, rs.px, M_PW, M_PH) == -1 && dg->dos_units == 1u && dg->dos_tiles == 0u &&
              dg->dos_tiles_outside == 0u && pdos_shadow_unexplained_rs(PDOS_RS_DOS) == ud0 + 1u,
          "dos model: DrawUnit by the DOS rules (units %u, diff %d)", dg->dos_units, (int)m_diff(ps, rs.px, M_PW, M_PH));
    /* DrawUnitAt(1, 0, 280, 40) alone: R:1AEA:0FB3 at (160, 64) */
    a[2] = 280;
    a[3] = 40;
    m_args(4, a);
    m_probe(OBS_P_DrawUnitAt, OBS_ENTER, 0x11103333u);
    m_probe(OBS_P_DrawUnitAt, OBS_EXIT, 0x11103333u);
    pmap_dos_unit(&g_src, 1, 0, &rs, 160, 64, &all, MW_UNIT_AT);
    CHECK(m_diff(ps, rs.px, M_PW, M_PH) == -1 && dg->dos_units == 2u, "dos model: DrawUnitAt (units %u)", dg->dos_units);

    /* DrawCityLabels(&rect): the core's list by the DOS label rule */
    fm_put16(0x14080000u, 1u);                  /* g_cityLabelCount, ids, y, x */
    fm_put16(0x14080004u, 0u);
    fm_put16(0x14080044u, 64u);
    fm_put16(0x14080084u, 96u);
    fm_put32(0x14209960u, 0x30003000u);         /* g_graf: a port on the map port's DC */
    fm_put16(0x30003002u, M_HDC_P);
    fm_put16(0x30003100u, 0u);
    fm_put16(0x30003102u, 0u);
    fm_put16(0x30003104u, M_PW);
    fm_put16(0x30003106u, M_PH);
    a[0] = 0x3100;
    a[1] = 0x3000;
    m_args(2, a);
    m_probe(OBS_P_DrawCityLabels, OBS_ENTER, 0x12084444u);
    m_probe(OBS_P_DrawCityLabels, OBS_EXIT, 0x12084444u);
    fm_put32(0x14209960u, 0u);
    fm_put16(0x14080000u, 0u);
    pmap_dos_label("ROME", 96, 64, &rs, &all, &all);
    CHECK(m_diff(ps, rs.px, M_PW, M_PH) == -1 && dg->dos_label_calls == 1u && dd->labels >= 2u,
          "dos model: DrawCityLabels by the DOS label rule (calls %u, labels %u, diff %d)", dg->dos_label_calls,
          dd->labels, (int)m_diff(ps, rs.px, M_PW, M_PH));

    /* AnimateUnitMove (civ 1, unit 0): a frame's DrawTile of g_mapSprites[98]'s handle is D4CE[98] at its entry,
     * the frame's last copy explained */
    fm_put16(0x14209350u + 2u * 98u, M_TILE);
    fm_put16(0x30000100u, 1u);
    fm_put16(0x30000102u, 0u);
    fm_put16(0x30000104u, 3u);
    m_probe_at(OBS_P_AnimateUnitMove, OBS_ENTER, 0x11C04444u, 0x30000100u);
    model_draw_tile(0x12D844A4u, 4, 4, 0u, M_HDC_S);
    ss = m_surf(PDOS_SK_BITMAP, M_BMP_S, PDOS_RS_DOS);
    pmap_dos_sprite(98, &rss, 4, 4, &sall);
    for (y = 0; y < M_SH; y++) {
        memcpy(sref + y * M_SW, rss.px + (size_t)y * (size_t)rss.stride, (size_t)M_SW);
    }
    CHECK(ss != NULL && m_diff(ss, sref, M_SW, M_SH) == -1 && dg->dos_tiles == 1u && dg->dos_tile_ctx == 0u &&
              pdos_shadow_unexplained_rs(PDOS_RS_DOS) == ud0 + 1u && dg->dos_unexplained == 1u,
          "dos model: a move frame's DrawTile by its g_mapSprites index (tiles %u, diff %d)", dg->dos_tiles,
          (int)m_diff(ss, sref, M_SW, M_SH));
    /* a handle not in g_mapSprites (a grey copy): the context's unit, D4CE[64 + 32 civ + type] */
    fm_put16(0x14209350u + 2u * 98u, 0u);
    model_draw_tile(0x12D844A4u, 20, 20, 0u, M_HDC_S);
    m_probe_at(OBS_P_AnimateUnitMove, OBS_EXIT, 0x11C04444u, 0x30000100u);
    pmap_dos_sprite(98, &rss, 20, 20, &sall);
    for (y = 0; y < M_SH; y++) {
        memcpy(sref + y * M_SW, rss.px + (size_t)y * (size_t)rss.stride, (size_t)M_SW);
    }
    CHECK(m_diff(ss, sref, M_SW, M_SH) == -1 && dg->dos_tiles == 2u && dg->dos_tile_ctx == 1u &&
              dg->dos_tile_unknown == 0u && dg->dos_unexplained == 1u,
          "dos model: a temporary shape by the context's unit (ctx %u)", dg->dos_tile_ctx);
    /* outside the contexts: unexplained (D5), nothing drawn for an unknown handle */
    model_draw_tile(0x12D844A4u, 30, 30, 0xFFu, M_HDC_S);
    CHECK(m_diff(ss, sref, M_SW, M_SH) == -1 && dg->dos_tiles_outside == 1u && dg->dos_tile_unknown == 1u &&
              dg->dos_unexplained == 2u && strstr(g_mlog, "unexplained dos-tile") != NULL &&
              strstr(g_mlog, "surface S op 0 rect 30 30 62 62") != NULL,
          "dos model: a DrawTile outside the contexts (outside %u, unknown %u)", dg->dos_tiles_outside,
          dg->dos_tile_unknown);
    /* the scaled port: not drawn */
    fm_put16(0x13A00000u, 2u);
    model_draw_tile(0x12D844A4u, 8, 8, 0u, M_HDC_S);
    fm_put16(0x13A00000u, 1u);
    CHECK(dg->dos_scaled == 1u, "dos model: a scaled DrawTile (scaled %u)", dg->dos_scaled);
    /* raw bits into P outside the macros: unexplained, never pasted (B7) */
    ud0 = pdos_shadow_unexplained_rs(PDOS_RS_DOS);
    memset(g_realp, 0x77, sizeof g_realp);
    m_bitmap(OBS_BMP_BITS, M_BMP_P, M_PW, M_PH);
    CHECK(m_diff(ps, rs.px, M_PW, M_PH) == -1 && dg->dos_bits == 1u && pdos_shadow_unexplained_rs(PDOS_RS_DOS) == ud0 + 1u &&
              strstr(g_mlog, "unexplained dos-bits") != NULL,
          "dos model: raw bits are unexplained and not pasted (bits %u)", dg->dos_bits);
    memset(g_realp, 0, sizeof g_realp);

    /* the map element: Wn_dos at the client on the A canvas, clipped to the visible region less the move outline */
    {
        PresentFrame core;
        PresentRect dmg;
        PresentRect ex[PDOS_EXCL_MAX];
        const PresentFrame *f;
        uint32_t green = 0x0000FF00u;
        uint32_t sets;
        present_frame_init(&core, 400, 260);
        for (y = 0; y < 400 * 260; y++) {
            core.px[y] = 0x00112233u;
        }
        memset(ws->px, 7, (size_t)ws->stride * (size_t)ws->h);
        pdos_surf_dirty(ws, 0, 0, ws->w, ws->h);
        pdos_dac_set(&pdos_ma()->dac, 7, 0, 63, 0);
        pmap_g.map = map_of(M_ORG_X, M_ORG_Y, M_PW, M_PH);
        pmap_g.map.hwnd = M_WN;
        pmap_dos_present();
        sets = dd->elem_sets;
        pmap_dos_present();
        CHECK(pdos_compose_elem_count(PDOS_CV_A) == 1 && sets == 1u && dd->elem_sets == 1u,
              "dos model: the map element set once (%u sets)", dd->elem_sets);
        pdos_compose_core_present((PresentRect){0, 0, 400, 260});
        f = pdos_compose_frame(&core, &dmg);
        CHECK(f != &core && f->px[(M_ORG_Y + 5) * 400 + M_ORG_X + 5] == green &&
                  f->px[(M_ORG_Y + M_PH - 1) * 400 + M_ORG_X + M_PW - 1] == green && f->px[10 * 400 + 10] == 0x00112233u &&
                  f->px[(M_ORG_Y + M_PH) * 400 + M_ORG_X] == 0x00112233u,
              "dos model: the A frame: the core frame with Wn_dos over the client (%06X)",
              f->px[(M_ORG_Y + 5) * 400 + M_ORG_X + 5]);
        pmap_g.map.band = 1u;
        pmap_g.map.band_outer.l = M_ORG_X + 10;
        pmap_g.map.band_outer.t = M_ORG_Y + 10;
        pmap_g.map.band_outer.r = M_ORG_X + 50;
        pmap_g.map.band_outer.b = M_ORG_Y + 40;
        pmap_g.map.band_w = 3;
        CHECK(pmap_screen_exclusions(&pmap_g.map, ex, PDOS_EXCL_MAX) == 4 && ex[0].b == M_ORG_Y + 13 &&
                  ex[3].l == M_ORG_X + 47,
              "dos model: the move outline's four strips are the exclusions");
        pmap_dos_present();
        f = pdos_compose_frame(&core, &dmg);
        CHECK(dd->elem_sets == 2u && f->px[(M_ORG_Y + 11) * 400 + M_ORG_X + 20] == 0x00112233u &&
                  f->px[(M_ORG_Y + 20) * 400 + M_ORG_X + 11] == 0x00112233u &&
                  f->px[(M_ORG_Y + 20) * 400 + M_ORG_X + 20] == green && f->px[(M_ORG_Y + 9) * 400 + M_ORG_X + 20] == green,
              "dos model: the outline's strips show the core frame, the rest the element (sets %u)", dd->elem_sets);
        pmap_g.map.band = 0u;
        pmap_g.map.shown = 0u;
        pmap_dos_present();
        f = pdos_compose_frame(&core, &dmg);
        CHECK(pdos_compose_elem_count(PDOS_CV_A) == 0 && dd->elem_removes == 1u && f == &core,
              "dos model: a hidden map window: no element, the core frame (removes %u)", dd->elem_removes);
        pmap_g.map.shown = 1u;
        pmap_g.map.nvis = -1;
        pmap_dos_present();
        CHECK(pdos_compose_elem_count(PDOS_CV_A) == 0 && dd->clip_over == 1u,
              "dos model: a visible region past the element's rectangles: no element (clip_over %u)", dd->clip_over);
        pmap_g.map.nvis = 1;
        pmap_dos_present();
        /* ---- extension D6cF (G2): a step of the play palette (CyclePaletteColors' entry probe, pdos_play_cycle)
         * composes the map element again in the new colours (refresh_a: rgb8 NULL elements on a new gen) ---- */
        {
            uint32_t c0;
            uint32_t c1;
            int j;
            for (j = 0; j < 8; j++) {
                pdos_dac_set(&pdos_ma()->dac, 0x60 + j, (uint8_t)(4 + 4 * j), 0, 0);   /* slot 1: v8 16, 32, ... */
            }
            pdos_play_slots_setup(pdos_play(), &pdos_ma()->dac);
            memset(ws->px, 0x61, (size_t)ws->stride * (size_t)ws->h);
            pdos_surf_dirty(ws, 0, 0, ws->w, ws->h);
            f = pdos_compose_frame(&core, &dmg);
            c0 = f->px[(M_ORG_Y + 5) * 400 + M_ORG_X + 5];
            (void)pdos_compose_frame(&core, &dmg);
            CHECK(c0 == 0x00200000u && present_rect_empty(&dmg),
                  "dos model D6cF: the element shows play entry 61h (%06X), then nothing to compose", c0);
            pdos_play_cycle(pdos_play(), &pdos_ma()->dac);
            f = pdos_compose_frame(&core, &dmg);
            c1 = f->px[(M_ORG_Y + 5) * 400 + M_ORG_X + 5];
            CHECK(c1 == 0x00100000u && dmg.l <= M_ORG_X && dmg.t <= M_ORG_Y && dmg.r >= M_ORG_X + M_PW &&
                      dmg.b >= M_ORG_Y + M_PH && f->px[10 * 400 + 10] == 0x00112233u,
                  "dos model D6cF: one step: entry 61h shows 60h's colour (%06X), the element composed again", c1);
        }
        /* ---- end of extension D6cF ---- */
        pmap_dos_surface_freed(ws);
        CHECK(pdos_compose_elem_count(PDOS_CV_A) == 0 && dd->elem_sets == 3u && dd->elem_removes == 2u,
              "dos model: Wn_dos freed: its element goes first (sets %u removes %u)", dd->elem_sets, dd->elem_removes);
        memset(&pmap_g.map, 0, sizeof pmap_g.map);
        present_frame_free(&core);
    }

    pmap_model_set_log(NULL, NULL);
    pmap_model_set_query(NULL);
    pdos_shadow_set_query(NULL);
    pdos_compose_reset();
    pdos_shadow_reset();
    pmap_dos_set_res(NULL);
    pdos_glyph_fonts(NULL);
    pdos_surf_free(&rs);
    pdos_surf_free(&rss);
    memset(&g_sn, 0, sizeof g_sn);
}

static void dos_rules(void)
{
    d_seam();
    dos_squares();
    dos_squares_ega();
    dos_squares_p98();
    dos_model();
}
/* ---- end of extension D6c ---- */

/* ---- extension D6d: the DOS profile's layer (draft D 4.1, 4.2 with m = 2 s_l; 5.3..5.5 with M_dos and G_dos; 6.2;
 * 14.7; 14.9; 16.1 Z-1..Z-3 for DOS; 7.4) ---------------------------------------------------------------------- */
/* pmap_test_dos's M_dos pattern at world pixel (x, y): the DOS pixel (x / 2, y / 2)'s index */
static uint8_t dpat(int64_t x, int64_t y)
{
    return (uint8_t)((pmap_fdiv(x, 2) + 3 * pmap_fdiv(y, 2)) & 0xFF);
}

/* the A machine's DAC: a ramp (every index its own colour), the play slots set up from it */
static void dos_dac_ramp(void)
{
    int i;
    for (i = 0; i < 256; i++) {
        pdos_dac_set(&pdos_ma()->dac, i, (uint8_t)(i & 63), (uint8_t)((i >> 2) & 63), (uint8_t)(i >> 6));
    }
    pdos_play_slots_setup(pdos_play(), &pdos_ma()->dac);
}

/* the view's pixels inside the layer's clip against the XRGB image px (box-sized): the count that differ */
static int32_t view_vs(const uint32_t *px)
{
    const PresentRect *b = &pmap_g.box;
    int32_t bad = 0;
    int i;
    for (i = 0; i < pmap_g.nrects; i++) {
        const PresentRect *r = &pmap_g.rects[i];
        int32_t y;
        int32_t x;
        for (y = r->t; y < r->b; y++) {
            for (x = r->l; x < r->r; x++) {
                bad += g_vbuf[(size_t)y * (size_t)g_cw + (size_t)x] !=
                       px[(size_t)(y - b->t) * (size_t)(b->r - b->l) + (size_t)(x - b->l)];
            }
        }
    }
    return bad;
}

/* the layer of prof sampled now, copied (NULL: none) */
static uint32_t *sample_copy(int prof, int32_t *w, int32_t *h)
{
    const uint32_t *s = pmap_layer_sample(prof, w, h);
    uint32_t *c;
    if (s == NULL) {
        return NULL;
    }
    c = (uint32_t *)malloc((size_t)*w * (size_t)*h * sizeof(uint32_t));
    if (c != NULL) {
        memcpy(c, s, (size_t)*w * (size_t)*h * sizeof(uint32_t));
    }
    return c;
}

static int same_px(const uint32_t *a, const uint32_t *b, int32_t w, int32_t h)
{
    return a != NULL && b != NULL && memcmp(a, b, (size_t)w * (size_t)h * sizeof(uint32_t)) == 0;
}

/* Z-1 for DOS: the DOS layer's geometry is the Windows layer's; at -1 under integer k every DOS art pixel is k x k
 * host pixels (the even origin), at +1 4k x 4k; the image shows M_dos in view and DOS 0 beyond (no G_dos here) */
static void dos_geometry(void)
{
    PmapMap m = map_of(MCX, MCY, MCW, MCH);
    PmapView v = view_of(640, 320, MCW, MCH);
    const PmapGeo *g = &pmap_g.geo;
    int32_t k;
    for (k = 1; k <= 4; k++) {
        int level;
        for (level = -2; level <= 2; level += 4) {
            PmapGeo wg;
            const uint8_t *img;
            const uint32_t *pal;
            uint32_t pg = 0u;
            int32_t w = 0;
            int32_t h = 0;
            int32_t hx;
            int32_t hy;
            int32_t badb = 0;
            int32_t badi = 0;
            int32_t badv = 0;
            setup(640 * k, 480 * k, PRESENT_INTEGER, PRESENT_NEAREST, &m, &v);
            (void)zoom(level);
            wg = *g;
            setup(640 * k, 480 * k, PRESENT_INTEGER, PRESENT_NEAREST, &m, &v);
            dos_dac_ramp();
            pmap_test_dos(PRESENT_PROFILE_DOS, -1);
            CHECK(zoom(level) == 0 && pmap_active() && pmap_g.lprof == PRESENT_PROFILE_DOS && g->xo == wg.xo &&
                      g->yo == wg.yo && g->wl == wg.wl && g->hl == wg.hl && g->rc.l == wg.rc.l && g->rc.t == wg.rc.t &&
                      g->rc.r == wg.rc.r && g->rc.b == wg.rc.b,
                  "D6d k %d level %+d: the DOS layer drawn with the Windows layer's geometry (origin %d, %d)", (int)k,
                  level, (int)g->xo, (int)g->yo);
            img = pmap_layer_image(&w, &h);
            pal = pmap_dos_xrgb(&pg);
            for (hy = pmap_g.box.t; img != NULL && hy < pmap_g.box.b; hy++) {
                int64_t y = pmap_geo_y(g, hy);
                for (hx = pmap_g.box.l; hx < pmap_g.box.r; hx++) {
                    int64_t x = pmap_geo_x(g, hx);
                    int in = x >= v.xv && x < (int64_t)v.xv + v.cw && y >= v.yv && y < (int64_t)v.yv + v.ch;
                    uint8_t want = in ? dpat(x, y) : (uint8_t)PMAP_DOS_BLACK;
                    uint8_t got = img[(size_t)(hy - pmap_g.box.t) * (size_t)w + (size_t)(hx - pmap_g.box.l)];
                    int64_t dc;
                    int64_t dr;
                    if (level < 0) {
                        dc = g->xo / 2 + (hx - g->rc.l) / k;            /* k host pixels a DOS pixel */
                        dr = g->yo / 2 + (hy - g->rc.t) / k;
                    } else {
                        dc = pmap_fdiv(g->xo + (hx - g->rc.l) / (2 * k), 2);   /* 4k (2k a world pixel) */
                        dr = pmap_fdiv(g->yo + (hy - g->rc.t) / (2 * k), 2);
                    }
                    badb += pmap_fdiv(x, 2) != dc || pmap_fdiv(y, 2) != dr;
                    badi += got != want;
                    badv += g_vbuf[(size_t)hy * (size_t)g_cw + (size_t)hx] != pal[got];
                }
            }
            CHECK(img != NULL && badb == 0 && badi == 0 && badv == 0 && (level > 0 || ((g->xo | g->yo) & 1) == 0),
                  "D6d k %d level %+d: DOS pixels %d x %d host pixels, M_dos in view, DOS 0 beyond, the play palette "
                  "(%d %d %d differ)",
                  (int)k, level, (int)(level < 0 ? k : 4 * k), (int)(level < 0 ? k : 4 * k), (int)badb, (int)badi,
                  (int)badv);
        }
    }
    {
        /* fit: nearest and sharp; the drawn pixels are the sample's (render_to and put agree) */
        static const int32_t sizes[2][2] = {{1366, 768}, {2560, 1600}};
        int i;
        for (i = 0; i < 2; i++) {
            int f = i == 1 ? PRESENT_SHARP : PRESENT_NEAREST;
            int level;
            for (level = -2; level <= 2; level += 4) {
                uint32_t *s;
                int32_t w = 0;
                int32_t h = 0;
                setup(sizes[i][0], sizes[i][1], PRESENT_FIT, f, &m, &v);
                dos_dac_ramp();
                pmap_test_dos(PRESENT_PROFILE_DOS, -1);
                (void)zoom(level);
                s = sample_copy(PRESENT_PROFILE_DOS, &w, &h);
                CHECK(pmap_active() && pmap_g.lprof == PRESENT_PROFILE_DOS && g->sharp == (f == PRESENT_SHARP) &&
                          s != NULL && w == pmap_g.box.r - pmap_g.box.l && view_vs(s) == 0,
                      "D6d fit %dx%d %s level %+d: the DOS layer drawn as its sample", (int)sizes[i][0],
                      (int)sizes[i][1], f == PRESENT_SHARP ? "sharp" : "nearest", level);
                free(s);
            }
        }
    }
}

/* Z-2, Z-3 for DOS: the wheel's anchor, the clamps, the +1 limit and the ring's input mapping are the geometry's */
static void dos_anchors_limits(void)
{
    PmapMap m = map_of(MCX, MCY, MCW, MCH);
    PmapView v = view_of(640, 320, MCW, MCH);
    const PmapGeo *g = &pmap_g.geo;
    const char *why = "";
    int32_t hx = 2 * (MCX + 250) + 1;
    int32_t hy = 2 * (MCY + 180);
    PmapPt pw;
    PmapPt pd;
    int64_t wx;
    int64_t wy;
    setup(1280, 960, PRESENT_INTEGER, PRESENT_NEAREST, &m, &v);
    pmap_test_dos(PRESENT_PROFILE_DOS, -1);
    CHECK(pmap_request_zoom(lv(2), 1, hx, hy, &why) == 0 && overlay() && pmap_g.lprof == PRESENT_PROFILE_DOS &&
              pmap_geo_x(g, hx) == v.xv + 250 && pmap_geo_y(g, hy) == v.yv + 180,
          "D6d: the wheel anchor keeps the world pixel under the mouse in the DOS layer (%lld, %lld)",
          (long long)pmap_geo_x(g, hx), (long long)pmap_geo_y(g, hy));
    v = view_of(0, 0, MCW, MCH);
    setup(640, 480, PRESENT_INTEGER, PRESENT_NEAREST, &m, &v);
    pmap_test_dos(PRESENT_PROFILE_DOS, -1);
    memset(&pd, 0, sizeof pd);
    CHECK(zoom(-2) == 0 && pmap_g.lprof == PRESENT_PROFILE_DOS && g->yo == 0 && g->xo == -240 &&
              pmap_layer_point(MCX + 2, MCY + 200, &pd) && pd.kind == PMAP_PT_RING && pd.col == (2560 - 240 + 4) / 32,
          "D6d: -1 in the DOS layer: the pole clamp and the wrapped ring square %d", (int)pd.col);
    wx = g->xo;
    wy = g->yo;
    setup(640, 480, PRESENT_INTEGER, PRESENT_NEAREST, &m, &v);
    memset(&pw, 0, sizeof pw);
    CHECK(zoom(-2) == 0 && g->xo == wx && g->yo == wy && pmap_layer_point(MCX + 2, MCY + 200, &pw) &&
              pw.kind == pd.kind && pw.col == pd.col && pw.row == pd.row && pw.sx == pd.sx && pw.sy == pd.sy,
          "D6d: the same point in the Windows layer maps alike (frame 4's input)");
    m = map_of(MCX, MCY, 80, 64);
    v = view_of(640, 320, 80, 64);
    setup(640, 480, PRESENT_INTEGER, PRESENT_NEAREST, &m, &v);
    pmap_test_dos(PRESENT_PROFILE_DOS, -1);
    CHECK(pmap_request_zoom(lv(2), 0, 0, 0, &why) == -1 && strcmp(why, "map window too small") == 0 && pmap_level() == 0,
          "D6d: +1 below 3 x 3 squares is refused in the DOS profile too (%s)", why);
}

/* 14.7: a step of the play palette converts the drawn DOS layer again: nearest keeps its indices, sharp renders */
static void dos_palette_steps(void)
{
    PmapMap m = map_of(MCX, MCY, MCW, MCH);
    PmapView v = view_of(640, 320, MCW, MCH);
    int f;
    for (f = 0; f < 2; f++) {
        uint32_t r0;
        uint32_t c0;
        uint32_t c1;
        uint32_t g1 = 0u;
        uint32_t *s0;
        uint32_t *s1;
        int32_t w = 0;
        int32_t h = 0;
        int32_t hx = -1;
        int32_t hy = -1;
        int32_t x;
        int32_t y;
        if (f == 0) {
            setup(1280, 960, PRESENT_INTEGER, PRESENT_NEAREST, &m, &v);
        } else {
            setup(2560, 1600, PRESENT_FIT, PRESENT_SHARP, &m, &v);
        }
        dos_dac_ramp();
        pmap_test_dos(PRESENT_PROFILE_DOS, 0x61);       /* M_dos all play entry 61h */
        (void)zoom(-2);
        (void)overlay();
        for (y = pmap_g.box.t; hy < 0 && y < pmap_g.box.b; y++) {
            for (x = pmap_g.box.l; x < pmap_g.box.r; x++) {
                if (pmap_dos_in_view(pmap_geo_x(&pmap_g.geo, x) - 2, pmap_geo_y(&pmap_g.geo, y) - 2) &&
                    pmap_dos_in_view(pmap_geo_x(&pmap_g.geo, x) + 2, pmap_geo_y(&pmap_g.geo, y) + 2)) {
                    hx = x;                     /* inside the view, away from its edges (sharp's weights) */
                    hy = y;
                    break;
                }
            }
        }
        if (hx < 0) {
            CHECK(0, "D6d 14.7 %s: an in-view host pixel", f ? "sharp" : "nearest");
            continue;
        }
        r0 = pmap_g.n_renders;
        c0 = g_vbuf[(size_t)hy * (size_t)g_cw + (size_t)hx];
        s0 = sample_copy(PRESENT_PROFILE_DOS, &w, &h);
        CHECK(!pmap_pending(), "D6d 14.7 %s: nothing pending before the step", f ? "sharp" : "nearest");
        pdos_play_cycle(pdos_play(), &pdos_ma()->dac);   /* CyclePaletteColors' entry probe */
        CHECK(pmap_pending(), "D6d 14.7 %s: the step makes the layer pending", f ? "sharp" : "nearest");
        (void)overlay();
        c1 = g_vbuf[(size_t)hy * (size_t)g_cw + (size_t)hx];
        s1 = sample_copy(PRESENT_PROFILE_DOS, &w, &h);
        CHECK(pmap_g.n_dos_reconverts == 1u && pmap_g.n_renders == r0 + (uint32_t)f && c1 != c0 &&
                  c1 == pmap_dos_xrgb(&g1)[0x61] && s1 != NULL && view_vs(s1) == 0 && !same_px(s0, s1, w, h) &&
                  !pmap_pending(),
              "D6d 14.7 %s: one step: converted again (reconverts %u, renders %u more), 61h shows 60h's colour %06X",
              f ? "sharp (rendered again)" : "nearest (indices kept)", pmap_g.n_dos_reconverts,
              pmap_g.n_renders - r0, c1);
        free(s0);
        free(s1);
    }
}

/* ---- extension SNZ: the SNES profile's layer (pmap_snes_source; docs/snes-graphics-record.md 15) ---------------- */
static uint8_t g_snes_m[MCW * MCH];
static uint32_t g_snes_pal[256];

/* the client mirror of view v: (x + 7 y) mod 100 at world pixel (x, y) */
static void snes_src(PmapSnesSrc *src, const PmapView *v, const uint8_t *ring, uint32_t pal_gen)
{
    int32_t x;
    int32_t y;
    for (y = 0; y < MCH; y++) {
        for (x = 0; x < MCW; x++) {
            g_snes_m[y * MCW + x] = (uint8_t)(((int64_t)v->xv + x + 7 * ((int64_t)v->yv + y)) % 100);
        }
    }
    memset(src, 0, sizeof *src);
    src->m = g_snes_m;
    src->mxv = v->xv;
    src->myv = v->yv;
    src->mw = MCW;
    src->mh = MCH;
    src->ring = ring;
    src->pal = g_snes_pal;
    src->pal_gen = pal_gen;
    src->black = 250u;
}

/* the SNES colour of world pixel (x, y): the mirror in its extent, the world beyond, black off the world's rows */
static const uint8_t *g_snes_ring;
static uint32_t snes_px(int64_t x, int64_t y)
{
    const PmapView *v = &pmap_g.view;
    uint8_t i;
    if (x >= v->xv && x < (int64_t)v->xv + MCW && y >= v->yv && y < (int64_t)v->yv + MCH) {
        i = (uint8_t)((x + 7 * y) % 100);
    } else if (y < 0 || y >= PMAP_WORLD_H) {
        i = 250u;
    } else {
        i = g_snes_ring[(size_t)y * PMAP_WORLD_W + (size_t)(((x % PMAP_WORLD_W) + PMAP_WORLD_W) % PMAP_WORLD_W)];
    }
    return g_snes_pal[i];
}

static int64_t zf_area_diff(uint32_t (*px)(int64_t, int64_t), int core, int64_t *seen);  /* unit ZF, below */

/* every level: the mirror's indices in its extent, the world's beyond (wrapped east-west), the SNES palette */
static void snes_layer(void)
{
    PmapMap m = map_of(MCX, MCY, MCW, MCH);
    PmapView views[2];
    const PmapGeo *g = &pmap_g.geo;
    PmapSnesSrc src;
    uint8_t *ring = (uint8_t *)malloc((size_t)PMAP_WORLD_W * PMAP_WORLD_H);
    int32_t x;
    int32_t y;
    int i;
    int k;
    int level;
    views[0] = view_of(640, 320, MCW, MCH);
    views[1] = view_of(0, 0, MCW, MCH);
    if (ring == NULL) {
        CHECK(0, "SNZ: the world's memory");
        return;
    }
    for (y = 0; y < PMAP_WORLD_H; y++) {
        for (x = 0; x < PMAP_WORLD_W; x++) {
            ring[(size_t)y * PMAP_WORLD_W + (size_t)x] = (uint8_t)(100 + (x / 8 + 5 * (y / 8)) % 100);
        }
    }
    for (i = 0; i < 256; i++) {
        g_snes_pal[i] = 0x00400000u ^ (0x00010203u * (uint32_t)i);
    }
    for (k = 0; k < 2; k++) {
        for (level = -2; level <= 2; level++) {
            const PmapView *v = &views[k];
            const uint8_t *img;
            int32_t w = 0;
            int32_t h = 0;
            int32_t hx;
            int32_t hy;
            int32_t badi = 0;
            int32_t badv = 0;
            int32_t nin = 0;
            int32_t nring = 0;
            int32_t nwrap = 0;
            if (level == 0) {
                continue;
            }
            setup(1280, 960, PRESENT_INTEGER, PRESENT_NEAREST, &m, v);
            pmap_g.force_prof = PRESENT_PROFILE_SNES;
            snes_src(&src, v, ring, 1u);
            pmap_snes_source(&src);
            CHECK(zoom(level) == 0 && pmap_active() && pmap_g.lprof == PRESENT_PROFILE_SNES && !pmap_world_stale(),
                  "SNZ view %d level %+d: the SNES layer drawn (no Windows or DOS canvas wanted)", k, level);
            img = pmap_layer_image(&w, &h);
            for (hy = pmap_g.box.t; img != NULL && hy < pmap_g.box.b; hy++) {
                int64_t wy = pmap_geo_y(g, hy);
                for (hx = pmap_g.box.l; hx < pmap_g.box.r; hx++) {
                    int64_t wx = pmap_geo_x(g, hx);
                    uint8_t got = img[(size_t)(hy - pmap_g.box.t) * (size_t)w + (size_t)(hx - pmap_g.box.l)];
                    uint8_t want;
                    if (wx >= v->xv && wx < (int64_t)v->xv + MCW && wy >= v->yv && wy < (int64_t)v->yv + MCH) {
                        want = (uint8_t)((wx + 7 * wy) % 100);
                        nin++;
                    } else if (wy < 0 || wy >= PMAP_WORLD_H) {
                        want = 250u;
                    } else {
                        int64_t rx = ((wx % PMAP_WORLD_W) + PMAP_WORLD_W) % PMAP_WORLD_W;
                        want = ring[(size_t)wy * PMAP_WORLD_W + (size_t)rx];
                        nring++;
                        nwrap += wx < 0;
                    }
                    badi += got != want;
                    badv += !g->mix && g_vbuf[(size_t)hy * (size_t)g_cw + (size_t)hx] != g_snes_pal[got];
                }
            }
            if (g->mix) {                       /* unit ZF: 3/4 at k 2: put with the area weights */
                int64_t seen = 0;
                g_snes_ring = ring;
                badv = (int32_t)zf_area_diff(snes_px, 0, &seen);
                if (seen == 0) {
                    badv = -1;
                }
            }
            CHECK(img != NULL && badi == 0 && badv == 0 && nin > 0 && (level > 0 ? nring == 0 : nring > 0) &&
                      (k == 0 || level > 0 || nwrap > 0),
                  "SNZ view %d level %+d: the mirror in its extent (%d), the world beyond (%d, %d wrapped), the SNES "
                  "palette (%d %d differ)",
                  k, level, (int)nin, (int)nring, (int)nwrap, (int)badi, (int)badv);
        }
    }
    {
        /* view (0, 0) at -2: a palette step converts again (nearest: indices kept); the world's damage reaches its
         * east-west copy; the mirror's does not; a mirror of another size waits, live, not drawn */
        const PmapView *v = &views[1];
        uint32_t r0;
        uint32_t w0;
        int32_t hx;
        int32_t hy;
        int32_t iw = 0;
        int32_t ih = 0;
        setup(1280, 960, PRESENT_INTEGER, PRESENT_NEAREST, &m, v);
        pmap_g.force_prof = PRESENT_PROFILE_SNES;
        snes_src(&src, v, ring, 1u);
        pmap_snes_source(&src);
        (void)zoom(-2);
        (void)overlay();
        hx = pmap_g.box.l + 2;
        hy = pmap_g.box.t + 2;
        r0 = pmap_g.n_renders;
        CHECK(!pmap_pending(), "SNZ: nothing pending before the palette's step");
        for (i = 0; i < 256; i++) {
            g_snes_pal[i] ^= 0x00FF0000u;
        }
        src.pal_gen = 2u;
        pmap_snes_source(&src);
        CHECK(pmap_pending(), "SNZ: the step makes the layer pending");
        (void)overlay();
        CHECK(pmap_g.n_snes_reconverts == 1u && pmap_g.n_renders == r0 &&
                  g_vbuf[(size_t)hy * (size_t)g_cw + (size_t)hx] ==
                      g_snes_pal[pmap_layer_image(&iw, &ih)[(size_t)(hy - pmap_g.box.t) * (size_t)iw +
                                                            (size_t)(hx - pmap_g.box.l)]] &&
                  !pmap_pending(),
              "SNZ: one step converted again in the new colours (reconverts %u, renders %u more)",
              pmap_g.n_snes_reconverts, pmap_g.n_renders - r0);
        pmap_snes_damage(PMAP_WORLD_W - 32, 64, PMAP_WORLD_W, 96, 0);
        CHECK(present_rect_empty(&pmap_g.dmg) && g->xo < -32,
              "SNZ: the mirror's damage at the world's east edge only (not its copy west of 0: xo %d)", (int)g->xo);
        pmap_snes_damage(PMAP_WORLD_W - 32, 64, PMAP_WORLD_W, 96, 1);
        CHECK(!present_rect_empty(&pmap_g.dmg) && pmap_pending(), "SNZ: the world's damage reaches its copy");
        (void)overlay();
        w0 = pmap_g.n_snes_wait;
        src.mw = MCW - 32;
        pmap_snes_source(&src);
        (void)overlay();
        CHECK(!pmap_active() && pmap_g.live && pmap_g.n_snes_wait > w0,
              "SNZ: a mirror of another size than the client's: live, not drawn (the base frame shows)");
        pmap_snes_source(NULL);
        pmap_g.force_prof = -1;
        pmap_g.recheck = 1;
        (void)overlay();
        CHECK(pmap_layer_profile() != PRESENT_PROFILE_SNES,
              "SNZ: without the sources the layer is not the SNES profile's");
    }
    free(ring);
}
/* ---- end of extension SNZ ---- */

/* 7.4, A-6: the layer's geometry and clip are evaluated alike whichever profile draws it; each profile's sample is
 * from its own sources whatever is drawn; a DOS layer without M_dos waits (live, not drawn) */
static void dos_independence(void)
{
    PmapMap m = map_of(MCX, MCY, MCW, MCH);
    PmapView v = view_of(640, 320, MCW, MCH);
    uint32_t *a;
    uint32_t *b;
    uint32_t *c;
    uint32_t *d;
    int32_t w = 0;
    int32_t h = 0;
    int32_t w2 = 0;
    int32_t h2 = 0;
    int i;
    int32_t xw;
    setup(1280, 960, PRESENT_INTEGER, PRESENT_NEAREST, &m, &v);
    for (i = 0; i < 256; i++) {
        pmap_g.pal[i] = 0x00010203u * (uint32_t)i;
    }
    dos_dac_ramp();
    pmap_test_dos(PRESENT_PROFILE_WINDOWS, -1);
    (void)zoom(-2);
    a = sample_copy(PRESENT_PROFILE_WINDOWS, &w, &h);
    b = sample_copy(PRESENT_PROFILE_DOS, &w2, &h2);
    CHECK(pmap_active() && pmap_g.lprof == PRESENT_PROFILE_WINDOWS && a != NULL && b != NULL && w == w2 && h == h2 &&
              view_vs(a) == 0 && !same_px(a, b, w, h),
          "D6d A-6: the Windows layer drawn; both profiles sampled from their own sources");
    pmap_test_dos(PRESENT_PROFILE_DOS, -1);
    (void)overlay();
    c = sample_copy(PRESENT_PROFILE_WINDOWS, &w, &h);
    d = sample_copy(PRESENT_PROFILE_DOS, &w, &h);
    CHECK(pmap_active() && pmap_g.lprof == PRESENT_PROFILE_DOS && view_vs(b) == 0 && same_px(a, c, w, h) &&
              same_px(b, d, w, h),
          "D6d A-6: drawn for DOS: the view shows the DOS sample; the samples do not depend on the drawn profile");
    free(c);
    free(d);
    /* a DOS layer without M_dos: live (the geometry follows a new view), not drawn, the client given back */
    pmap_test_dos(PRESENT_PROFILE_DOS, -2);
    pmap_g.view.xv += 64;
    pmap_g.view.gen++;
    pmap_g.recheck = 1;
    (void)overlay();
    xw = pmap_g.geo.xo;
    c = sample_copy(PRESENT_PROFILE_WINDOWS, &w, &h);
    CHECK(!pmap_active() && pmap_g.live && pmap_g.n_dos_wait >= 1u &&
              pmap_layer_sample(PRESENT_PROFILE_DOS, &w2, &h2) == NULL && c != NULL,
          "D6d 7.4: no M_dos: live, not drawn (dos_wait %u), the DOS sample absent, the Windows one there",
          pmap_g.n_dos_wait);
    free(c);
    /* the same in the Windows layer: the same origin */
    setup(1280, 960, PRESENT_INTEGER, PRESENT_NEAREST, &m, &v);
    pmap_test_dos(PRESENT_PROFILE_WINDOWS, -1);
    (void)zoom(-2);
    pmap_g.view.xv += 64;
    pmap_g.view.gen++;
    pmap_g.recheck = 1;
    (void)overlay();
    CHECK(pmap_active() && pmap_g.geo.xo == xw, "D6d 7.4: the Windows layer took the same origin (%d, %d)",
          (int)pmap_g.geo.xo, (int)xw);
    free(a);
    free(b);
}

/* 14.9: G_dos, the DOS ring: each square the DOS rules' drawing at k = 1 (the k = 2 model's pixels halved), the
 * labels at 14.5's ring position, wrapping east-west */
static void dos_ring(void)
{
    static const W16Rect cell2 = {0, 0, 32, 32};
    static const int sq[3][2] = {{5, 5}, {20, 30}, {13, 10}};
    const PmapDosDiag *dd = pmap_dos_diag();
    PdosSurf ref;
    W16Rect sp;
    uint32_t rs0;
    uint32_t ru0;
    int i;
    int32_t x;
    int32_t y;
    int32_t bad = 0;
    int32_t lab = 0;
    int32_t wrap = 0;
    d_seam();
    snap_reset(2);
    g_sn.viewer_mask = 0xFF;
    put_type(2, 0, 1);
    put_unit(0, 0, 20, 30, 2, 0, 0xFF);           /* the human's unit, on the occupancy layer (x + 160) */
    g_sn.scr[30 * 320 + 20 + 160] = 8u;
    put_city(0, 13, 10, 0, 4, 4, 0, 0, 0xFF, 7);
    put_known(13, 10, 1);
    put_city(1, 79, 20, 0, 4, 4, 0, 0, 0xFF, 8);
    put_known(79, 20, 1);
    memcpy(g_sn.names + 32 * 7, "ROME", 5u);
    memcpy(g_sn.names + 32 * 8, "ODESSA", 7u);
    pmap_src_snap(&g_src, &g_sn);
    present_reset();
    pmap_reset();
    pmap_g.level = PMAP_ZOOM_OUT;
    rs0 = dd->ring_squares;
    ru0 = dd->ring_units;
    pmap_test_world_dos(&g_src);
    pdos_surf_init(&ref, 32, 32, 0);
    for (i = 0; i < 3; i++) {
        int civ = 0;
        int u;
        pdos_surf_clear(&ref);
        pmap_dos_square(&g_src, sq[i][0], sq[i][1], &ref, 0, 0, &cell2);
        u = mw_top_unit(&g_src, sq[i][0], sq[i][1], &civ);
        if (u != -1) {
            pmap_dos_unit(&g_src, civ, u, &ref, 0, 0, &cell2, MW_UNIT_STACK);
        }
        for (y = 0; y < 32; y++) {
            for (x = 0; x < 32; x++) {
                bad += pmap_ring_px_dos(32 * sq[i][0] + x, 32 * sq[i][1] + y) !=
                       ref.px[(size_t)y * (size_t)ref.stride + (size_t)x];
            }
        }
    }
    CHECK(bad == 0 && dd->ring_squares - rs0 == 4000u && dd->ring_units - ru0 == 1u,
          "D6d 14.9: G_dos's squares are the k = 2 model's pixels halved (%d differ; squares %u, units %u)", (int)bad,
          dd->ring_squares - rs0, dd->ring_units - ru0);
    /* ROME at (13, 10): (16 x - 8, 16 y + 16) in DOS pixels, colour 0Bh */
    memset(&sp, 0, sizeof sp);
    if (pmap_dos_ring_label("ROME", 16 * 13, 16 * 10, NULL, NULL, &sp)) {
        for (y = sp.t; y < sp.b; y++) {
            for (x = sp.l; x < sp.r; x++) {
                lab += pmap_ring_px_dos(2 * x, 2 * y) == 11u;
            }
        }
    }
    CHECK(sp.l == 16 * 13 - 8 && sp.t == 16 * 10 + 16 && lab > 0, "D6d 14.5: ROME's ring label at (%d, %d), %d pixels",
          (int)sp.l, (int)sp.t, (int)lab);
    /* ODESSA at (79, 20): past the east edge, its rest at the west */
    memset(&sp, 0, sizeof sp);
    if (pmap_dos_ring_label("ODESSA", 16 * 79, 16 * 20, NULL, NULL, &sp) && sp.r > PMAP_DOS_W) {
        for (y = sp.t; y < sp.b; y++) {
            for (x = 0; x < sp.r - PMAP_DOS_W; x++) {
                wrap += pmap_ring_px_dos(2 * x, 2 * y) == 11u;
            }
        }
    }
    CHECK(sp.r > PMAP_DOS_W && wrap > 0, "D6d 14.9: a label past the east edge wraps to the west (%d pixels)",
          (int)wrap);
    pdos_surf_free(&ref);
    pmap_reset();
    pmap_dos_set_res(NULL);
    pdos_glyph_fonts(NULL);
    memset(&g_sn, 0, sizeof g_sn);
}

static void dos_layer(void)
{
    pdos_compose_reset();
    dos_geometry();
    dos_anchors_limits();
    dos_palette_steps();
    dos_independence();
    snes_layer();                       /* extension SNZ */
    dos_ring();
    pdos_compose_reset();
}
/* ---- end of extension D6d ---- */

/* ---- extension MZS: the in-view sources under an open menu or dialog (draft D 6.1, 6.2 "Sizes"; the user's MZW-8
 * report: a black block in the layer at -1 and +1 with civ64's layout, whose map port bitmap is 454 x 421 for a
 * 453 x 421 client) ---------------------------------------------------------------------------------------------- */
enum { MZS_CX = 168, MZS_CY = 40, MZS_CW = 453, MZS_CH = 421, MZS_SW = 640, MZS_SH = 480, MZS_KEPT = 99,
       MZS_MENU = 230 };
static uint8_t g_mscr[MZS_SW * MZS_SH];        /* the virtual screen */
static uint8_t g_mbits[(MZS_CW + 1) * MZS_CH]; /* the port's bitmap (P_dos's pixels likewise) */
static uint8_t g_mws[MZS_CW * MZS_CH];         /* Wn_dos's pixels */

/* the map's pixel at client (x, y), one value per 2 x 2 (a DOS pixel): never 0 (PMAP_BLACK, PMAP_DOS_BLACK), never
 * the kept or the menu's value */
static uint8_t mzs_map(int32_t x, int32_t y)
{
    return (uint8_t)(10 + ((x / 2) * 5 + (y / 2) * 11) % 200);
}

static void mzs_add(PmapMap *m, int32_t l, int32_t t, int32_t r, int32_t b)
{
    m->vis[m->nvis].l = l;
    m->vis[m->nvis].t = t;
    m->vis[m->nvis].r = r;
    m->vis[m->nvis].b = b;
    m->nvis++;
}

/* the map window with popup p (screen coordinates; empty: none) over its client: the visible region less it */
static PmapMap mzs_window(const PresentRect *p)
{
    PmapMap m = map_of(MZS_CX, MZS_CY, MZS_CW, MZS_CH);
    PresentRect c = m.vis[0];
    PresentRect i;
    if (p == NULL || p->r <= p->l || p->b <= p->t) {
        return m;
    }
    i.l = p->l > c.l ? p->l : c.l;
    i.t = p->t > c.t ? p->t : c.t;
    i.r = p->r < c.r ? p->r : c.r;
    i.b = p->b < c.b ? p->b : c.b;
    m.nvis = 0;
    if (i.t > c.t) {
        mzs_add(&m, c.l, c.t, c.r, i.t);       /* above */
    }
    if (i.l > c.l) {
        mzs_add(&m, c.l, i.t, i.l, i.b);       /* left */
    }
    if (i.r < c.r) {
        mzs_add(&m, i.r, i.t, c.r, i.b);       /* right */
    }
    if (i.b < c.b) {
        mzs_add(&m, c.l, i.b, c.r, c.b);       /* below */
    }
    return m;
}

/* the screen: the map in the client, the popup p (NULL: none) drawn over it; the bitmap of bw x bh (the map) */
static void mzs_scene(const PresentRect *p, int32_t bw, int32_t bh)
{
    int32_t x;
    int32_t y;
    for (y = 0; y < MZS_SH; y++) {
        for (x = 0; x < MZS_SW; x++) {
            int in = x >= MZS_CX && x < MZS_CX + MZS_CW && y >= MZS_CY && y < MZS_CY + MZS_CH;
            int pop = p != NULL && x >= p->l && x < p->r && y >= p->t && y < p->b;
            g_mscr[y * MZS_SW + x] = (uint8_t)(pop ? MZS_MENU : in ? mzs_map(x - MZS_CX, y - MZS_CY) : 7);
        }
    }
    for (y = 0; y < bh; y++) {
        for (x = 0; x < bw; x++) {
            g_mbits[y * bw + x] = mzs_map(x, y);
        }
    }
}

static PresentRect mzs_rect(int32_t l, int32_t t, int32_t r, int32_t b)
{
    PresentRect o;
    o.l = l;
    o.t = t;
    o.r = r;
    o.b = b;
    return o;
}

/* M against the expectation: the map where the bitmap (bw x bh) has the pixel or the client is visible, the kept
 * value elsewhere; the band's strips (band: 1) count as covered.  The count that differ, and the black ones */
static int32_t mzs_check_m(const PmapMap *m, int32_t bw, int32_t bh, int32_t *black)
{
    int32_t bad = 0;
    int32_t x;
    int32_t y;
    *black = 0;
    for (y = 0; y < MZS_CH; y++) {
        for (x = 0; x < MZS_CW; x++) {
            int32_t sx = x + MZS_CX;
            int32_t sy = y + MZS_CY;
            int vis = 0;
            int i;
            uint8_t got = pmap_g.m[(size_t)y * (size_t)pmap_g.mw + (size_t)x];
            for (i = 0; i < m->nvis; i++) {
                vis |= sx >= m->vis[i].l && sx < m->vis[i].r && sy >= m->vis[i].t && sy < m->vis[i].b;
            }
            if (m->band && sx >= m->band_outer.l && sx < m->band_outer.r && sy >= m->band_outer.t &&
                sy < m->band_outer.b &&
                (sx < m->band_outer.l + m->band_w || sx >= m->band_outer.r - m->band_w ||
                 sy < m->band_outer.t + m->band_w || sy >= m->band_outer.b - m->band_w)) {
                vis = 0;
            }
            bad += got != (vis || (x < bw && y < bh) ? mzs_map(x, y) : (uint8_t)MZS_KEPT);
            *black += got == (uint8_t)PMAP_BLACK;
        }
    }
    return bad;
}

/* the layer's in-view pixels (its index image) against the map: the count that differ, and the black ones */
static int32_t mzs_check_layer(const PmapView *v, int32_t *black, int32_t *in_view)
{
    const PmapGeo *g = &pmap_g.geo;
    const uint8_t *img;
    int32_t w = 0;
    int32_t h = 0;
    int32_t hx;
    int32_t hy;
    int32_t bad = 0;
    *black = 0;
    *in_view = 0;
    img = pmap_layer_image(&w, &h);
    for (hy = pmap_g.box.t; img != NULL && hy < pmap_g.box.b; hy++) {
        int64_t y = pmap_geo_y(g, hy);
        for (hx = pmap_g.box.l; hx < pmap_g.box.r; hx++) {
            int64_t x = pmap_geo_x(g, hx);
            uint8_t got;
            if (x < v->xv || x >= (int64_t)v->xv + v->cw || y < v->yv || y >= (int64_t)v->yv + v->ch) {
                continue;
            }
            got = img[(size_t)(hy - pmap_g.box.t) * (size_t)w + (size_t)(hx - pmap_g.box.l)];
            (*in_view)++;
            bad += got != mzs_map((int32_t)(x - v->xv), (int32_t)(y - v->yv));
            *black += got == 0u;
        }
    }
    return img == NULL ? -1 : bad;
}

static PdosSurf mzs_surf(uint8_t *px, int32_t w, int32_t h, uint32_t gen)
{
    PdosSurf s;
    int32_t x;
    int32_t y;
    memset(&s, 0, sizeof s);
    s.px = px;
    s.w = w;
    s.h = h;
    s.stride = w;
    s.gen = gen;
    for (y = 0; y < h; y++) {
        for (x = 0; x < w; x++) {
            px[y * w + x] = mzs_map(x, y);
        }
    }
    return s;
}

/* M_dos against the expectation (as mzs_check_m, P_dos pw x ph, Wn_dos ww x wh; fresh: never had a pixel) */
static int32_t mzs_check_md(const PmapMap *m, const PmapView *v, int32_t pw, int32_t ph, int32_t ww, int32_t wh,
                            int fresh, int32_t *black)
{
    int32_t bad = 0;
    int32_t x;
    int32_t y;
    *black = 0;
    for (y = 0; y < MZS_CH; y++) {
        for (x = 0; x < MZS_CW; x++) {
            int32_t sx = x + MZS_CX;
            int32_t sy = y + MZS_CY;
            int vis = 0;
            int i;
            uint8_t got = pmap_dos_m_px((int64_t)v->xv + x, (int64_t)v->yv + y);
            uint8_t want;
            for (i = 0; i < m->nvis; i++) {
                vis |= sx >= m->vis[i].l && sx < m->vis[i].r && sy >= m->vis[i].t && sy < m->vis[i].b;
            }
            if ((vis && x < ww && y < wh) || (x < pw && y < ph)) {
                want = mzs_map(x, y);
            } else {
                want = fresh ? (uint8_t)PMAP_DOS_BLACK : (uint8_t)MZS_KEPT;
            }
            bad += got != want;
            *black += got == (uint8_t)PMAP_DOS_BLACK;
        }
    }
    return bad;
}

static void mzs_sources(void)
{
    const PresentRect menu = mzs_rect(300, 40, 520, 160);      /* the Advisors popup with its shadow (civ64's layout) */
    const PresentRect corner = mzs_rect(520, 380, 621, 461);   /* a popup over the client's bottom right corner */
    const PresentRect dialog = mzs_rect(250, 150, 560, 380);   /* a dialog in the client's middle */
    PmapView v = view_of(1600, 576, MZS_CW, MZS_CH);
    PresentRect all = mzs_rect(0, 0, MZS_CW, MZS_CH);
    PmapMap m;
    int32_t bad;
    int32_t black;
    int32_t inv;
    int level;
    int k;

    /* M: the user's case, a 454 x 421 bitmap under the menu: the covered pixels are the port's (no black) */
    m = mzs_window(&menu);
    pmap_reset();
    pmap_test_map(&m, &v, MZS_KEPT);
    mzs_scene(&menu, MZS_CW + 1, MZS_CH);
    pmap_test_refill(&all, g_mscr, MZS_SW, MZS_SH, g_mbits, MZS_CW + 1, MZS_CH);
    bad = mzs_check_m(&m, MZS_CW + 1, MZS_CH, &black);
    CHECK(bad == 0 && black == 0 && pmap_g.n_port_size == 1u,
          "MZS: a 454 x 421 port bitmap for a 453 x 421 client under an open menu: the covered pixels from the bitmap at "
          "the same coordinates, the visible ones from the screen (%d differ, %d black, port_size %u)", (int)bad,
          (int)black, (unsigned)pmap_g.n_port_size);
    /* a smaller bitmap: its overlap; the covered pixels it does not have keep M's previous ones */
    m = mzs_window(&corner);
    pmap_test_map(&m, &v, MZS_KEPT);
    mzs_scene(&corner, MZS_CW - 1, MZS_CH - 1);
    pmap_test_refill(&all, g_mscr, MZS_SW, MZS_SH, g_mbits, MZS_CW - 1, MZS_CH - 1);
    bad = mzs_check_m(&m, MZS_CW - 1, MZS_CH - 1, &black);
    CHECK(bad == 0 && black == 0 && pmap_g.m[(size_t)(MZS_CH - 1) * (size_t)MZS_CW + MZS_CW - 1] == MZS_KEPT &&
              pmap_g.m[(size_t)(MZS_CH - 2) * (size_t)MZS_CW + MZS_CW - 2] == mzs_map(MZS_CW - 2, MZS_CH - 2),
          "MZS: a 452 x 420 bitmap under a popup at the client's corner: its overlap, M's previous pixels beyond it "
          "(%d differ, %d black)", (int)bad, (int)black);
    /* no bitmap: every covered pixel kept, the visible ones from the screen */
    m = mzs_window(&dialog);
    pmap_test_map(&m, &v, MZS_KEPT);
    mzs_scene(&dialog, 0, 0);
    pmap_test_refill(&all, g_mscr, MZS_SW, MZS_SH, NULL, 0, 0);
    bad = mzs_check_m(&m, 0, 0, &black);
    CHECK(bad == 0 && black == 0, "MZS: no port bitmap under a dialog: M's previous pixels kept (%d differ, %d black)",
          (int)bad, (int)black);
    /* the move or size outline's band: an XOR on the screen, taken from the port (no ghost of the outline) */
    m = mzs_window(NULL);
    m.band = 1u;
    m.band_outer = mzs_rect(250, 100, 450, 260);
    m.band_w = 3;
    pmap_test_map(&m, &v, MZS_KEPT);
    mzs_scene(NULL, MZS_CW + 1, MZS_CH);
    {
        int32_t x;
        int32_t y;
        for (y = m.band_outer.t; y < m.band_outer.b; y++) {
            for (x = m.band_outer.l; x < m.band_outer.r; x++) {
                if (x < m.band_outer.l + 3 || x >= m.band_outer.r - 3 || y < m.band_outer.t + 3 || y >= m.band_outer.b - 3) {
                    g_mscr[y * MZS_SW + x] ^= 0xFFu;            /* user_syscmd.c outline(): the XOR band */
                }
            }
        }
    }
    pmap_test_refill(&all, g_mscr, MZS_SW, MZS_SH, g_mbits, MZS_CW + 1, MZS_CH);
    bad = mzs_check_m(&m, MZS_CW + 1, MZS_CH, &black);
    CHECK(bad == 0 && black == 0, "MZS: the outline's band over the client: its pixels from the port, the rest from "
          "the screen (%d differ)", (int)bad);
    pmap_test_map(&m, &v, MZS_KEPT);
    pmap_test_refill(&all, g_mscr, MZS_SW, MZS_SH, NULL, 0, 0);
    bad = mzs_check_m(&m, 0, 0, &black);
    CHECK(bad == 0, "MZS: the band without a port bitmap: M's previous pixels there (%d differ)", (int)bad);

    /* the layer at -1 and +1 (k 3, the user's 1920 x 1440) with the menu, then the dialog, open and after they close:
     * every in-view pixel is the map's, none black */
    for (level = -2; level <= 2; level += 4) {
        for (k = 0; k < 2; k++) {
            const PresentRect *p = k == 0 ? &menu : &dialog;
            m = mzs_window(p);
            setup(1920, 1440, PRESENT_INTEGER, PRESENT_NEAREST, &m, &v);
            mzs_scene(p, MZS_CW + 1, MZS_CH);
            pmap_test_refill(&all, g_mscr, MZS_SW, MZS_SH, g_mbits, MZS_CW + 1, MZS_CH);
            CHECK(zoom(level) == 0 && pmap_active(), "MZS level %+d: the layer drawn", level);
            bad = mzs_check_layer(&v, &black, &inv);
            CHECK(bad == 0 && black == 0 && inv > 0,
                  "MZS level %+d: the %s open: the layer's %d in-view pixels are the map's (%d differ, %d black)", level,
                  k == 0 ? "menu" : "dialog", (int)inv, (int)bad, (int)black);
            m = mzs_window(NULL);
            pmap_g.map = m;
            mzs_scene(NULL, MZS_CW + 1, MZS_CH);
            pmap_test_refill(&all, g_mscr, MZS_SW, MZS_SH, g_mbits, MZS_CW + 1, MZS_CH);
            pmap_layer_damage_all(0);
            (void)overlay();
            bad = mzs_check_layer(&v, &black, &inv);
            CHECK(bad == 0 && black == 0 && inv > 0,
                  "MZS level %+d: the %s closed: the layer intact (%d differ, %d black)", level,
                  k == 0 ? "menu" : "dialog", (int)bad, (int)black);
        }
    }

    /* M_dos: P_dos 454 x 421 and Wn_dos 453 x 421 under the menu; then Wn_dos one column narrower; a smaller P_dos
     * at the corner; a new M_dos without P_dos (DOS black where it never had a pixel) */
    {
        static uint8_t pspx[(MZS_CW + 1) * MZS_CH];
        PdosSurf ws;
        PdosSurf ps;
        m = mzs_window(&menu);
        setup(1920, 1440, PRESENT_INTEGER, PRESENT_NEAREST, &m, &v);
        dos_dac_ramp();
        pmap_test_dos(PRESENT_PROFILE_DOS, MZS_KEPT);
        ws = mzs_surf(g_mws, MZS_CW, MZS_CH, 1u);
        ps = mzs_surf(pspx, MZS_CW + 1, MZS_CH, 1u);
        pmap_test_dos_fill(&ws, &ps, 1);
        bad = mzs_check_md(&m, &v, MZS_CW + 1, MZS_CH, MZS_CW, MZS_CH, 0, &black);
        CHECK(bad == 0 && black == 0, "MZS: M_dos with a 454 x 421 P_dos under the menu: P_dos's overlap where covered, "
              "Wn_dos where visible (%d differ, %d black)", (int)bad, (int)black);
        ws = mzs_surf(g_mws, MZS_CW - 1, MZS_CH, 2u);
        pmap_test_dos(PRESENT_PROFILE_DOS, MZS_KEPT);
        pmap_test_dos_fill(&ws, &ps, 1);
        bad = mzs_check_md(&m, &v, MZS_CW + 1, MZS_CH, MZS_CW - 1, MZS_CH, 0, &black);
        CHECK(bad == 0 && black == 0, "MZS: M_dos with a Wn_dos one column narrower: P_dos there (%d differ)", (int)bad);
        m = mzs_window(&corner);
        pmap_g.map = m;
        ws = mzs_surf(g_mws, MZS_CW, MZS_CH, 3u);
        ps = mzs_surf(pspx, MZS_CW - 1, MZS_CH - 1, 3u);
        pmap_test_dos(PRESENT_PROFILE_DOS, MZS_KEPT);
        pmap_test_dos_fill(&ws, &ps, 1);
        bad = mzs_check_md(&m, &v, MZS_CW - 1, MZS_CH - 1, MZS_CW, MZS_CH, 0, &black);
        CHECK(bad == 0 && black == 0, "MZS: M_dos with a 452 x 420 P_dos at the corner: its overlap, M_dos's previous "
              "pixels beyond it (%d differ)", (int)bad);
        pmap_test_dos(PRESENT_PROFILE_DOS, MZS_KEPT);
        pmap_test_dos_fill(&ws, NULL, 0);
        bad = mzs_check_md(&m, &v, 0, 0, MZS_CW, MZS_CH, 1, &black);
        CHECK(bad == 0 && black > 0, "MZS: a new M_dos without P_dos: DOS black only where it never had a pixel (%d "
              "differ, %d black)", (int)bad, (int)black);
        /* extension D6fS-a: a closing cover over the dialog's place: P_dos's pixels there, Wn_dos's (7) elsewhere;
           released: Wn_dos's everywhere */
        {
            W16Rect d = {250, 150, 560, 380};
            int32_t x;
            int32_t y;
            int32_t under = 0;
            int32_t bad2 = 0;
            m = mzs_window(NULL);
            pmap_g.map = m;
            ws = mzs_surf(g_mws, MZS_CW, MZS_CH, 5u);
            memset(g_mws, 7, sizeof g_mws);
            ps = mzs_surf(pspx, MZS_CW + 1, MZS_CH, 5u);
            CHECK(pdos_r_cover_open(0, 0x2FF0u, 0u, &d, NULL, 0, NULL, MZS_SW, MZS_SH) == 0, "D6fS-a: a window's cover");
            pdos_r_cover_close(0, 0x2FF0u, 0u);
            pmap_test_dos(PRESENT_PROFILE_DOS, MZS_KEPT);
            pmap_test_dos_fill(&ws, &ps, 1);
            for (y = 0; y < MZS_CH; y++) {
                for (x = 0; x < MZS_CW; x++) {
                    int in = x + MZS_CX >= d.l && x + MZS_CX < d.r && y + MZS_CY >= d.t && y + MZS_CY < d.b;
                    uint8_t got = pmap_dos_m_px((int64_t)v.xv + x, (int64_t)v.yv + y);
                    under += in;
                    bad2 += got != (in ? mzs_map(x, y) : 7u);
                }
            }
            CHECK(under > 0 && bad2 == 0, "D6fS-a: M_dos under a closing cover: P_dos's %d pixels there, Wn_dos's elsewhere "
                  "(%d differ)", (int)under, (int)bad2);
            CHECK(pdos_r_cover_release(NULL) == 1, "D6fS-a: released");
            ws.gen = 6u;
            pmap_test_dos_fill(&ws, &ps, 1);
            bad2 = 0;
            for (y = 0; y < MZS_CH; y++) {
                for (x = 0; x < MZS_CW; x++) {
                    bad2 += pmap_dos_m_px((int64_t)v.xv + x, (int64_t)v.yv + y) != 7u;
                }
            }
            CHECK(bad2 == 0, "D6fS-a: released: Wn_dos's pixels everywhere (%d differ)", (int)bad2);
            pdos_reskin_reset();
            pdos_compose_reset();               /* the A composition the covers' hold made */
        }
        /* the DOS layer at -1 and +1 with the menu, then the dialog, open and after they close */
        for (level = -2; level <= 2; level += 4) {
            for (k = 0; k < 2; k++) {
                const PresentRect *p = k == 0 ? &menu : &dialog;
                m = mzs_window(p);
                setup(1920, 1440, PRESENT_INTEGER, PRESENT_NEAREST, &m, &v);
                dos_dac_ramp();
                pmap_test_dos(PRESENT_PROFILE_DOS, MZS_KEPT);
                ws = mzs_surf(g_mws, MZS_CW, MZS_CH, 4u);
                ps = mzs_surf(pspx, MZS_CW + 1, MZS_CH, 4u);
                pmap_test_dos_fill(&ws, &ps, 0);
                CHECK(zoom(level) == 0 && pmap_active() && pmap_g.lprof == PRESENT_PROFILE_DOS,
                      "MZS DOS level %+d: the DOS layer drawn", level);
                bad = mzs_check_layer(&v, &black, &inv);
                CHECK(bad == 0 && black == 0 && inv > 0,
                      "MZS DOS level %+d: the %s open: the layer's %d in-view pixels are the map's (%d differ, %d black)",
                      level, k == 0 ? "menu" : "dialog", (int)inv, (int)bad, (int)black);
                pmap_g.map = mzs_window(NULL);
                pmap_test_dos_fill(&ws, &ps, 1);
                pmap_layer_damage_all(0);
                (void)overlay();
                bad = mzs_check_layer(&v, &black, &inv);
                CHECK(bad == 0 && black == 0 && inv > 0, "MZS DOS level %+d: the %s closed: the layer intact (%d differ)",
                      level, k == 0 ? "menu" : "dialog", (int)bad);
            }
        }
        pdos_compose_reset();
    }
    present_reset();
    pmap_reset();
}
/* ---- end of extension MZS ---- */

/* ---- MODERN-34: M's words where the screen does not show the client (the user-build zoom -1 strip near Dubai: the
 * map client's part off the screen kept its classic pixels, rails and a Battleship's box, as the layer took the
 * screen's word there: none, or a covering window's) -------------------------------------------------------------- */
static uint32_t g_m34_top[(MZS_CW + 1) * MZS_CH];
static uint32_t g_m34_below[(MZS_CW + 1) * MZS_CH];

/* the port bitmap's word at (x, y) of generation gen (1..15; a PIC word, distinct per plane and generation) */
static uint32_t m34_word(int32_t x, int32_t y, int below, uint32_t gen)
{
    return (1u << 29) | ((uint32_t)below << 28) | (gen << 24) | ((uint32_t)y << 10) | (uint32_t)x;
}

static void m34_planes(int32_t bw, int32_t bh, uint32_t gen)
{
    int32_t x;
    int32_t y;
    for (y = 0; y < bh; y++) {
        for (x = 0; x < bw; x++) {
            g_m34_top[y * bw + x] = m34_word(x, y, 0, gen);
            g_m34_below[y * bw + x] = m34_word(x, y, 1, gen);
        }
    }
}

/* the layer's words of every in-view pixel against the expectation: where the screen shows the client the mirror's,
 * else the bitmap's (bw x bh) of generation gen (0: the bitmap had no planes, NONE), beyond it generation kept (0:
 * NONE); the count that differ, *covered the pixels the screen does not show */
static int32_t m34_check(const PmapMap *m, const PmapView *v, int32_t bw, int32_t bh, uint32_t gen, uint32_t kept,
                         int32_t *covered)
{
    int32_t bad = 0;
    int32_t x;
    int32_t y;
    *covered = 0;
    for (y = 0; y < m->ch; y++) {
        for (x = 0; x < m->cw; x++) {
            int32_t sx = x + m->cx;
            int32_t sy = y + m->cy;
            int vis = 0;
            int below;
            int i;
            for (i = 0; i < m->nvis; i++) {
                vis |= sx >= m->vis[i].l && sx < m->vis[i].r && sy >= m->vis[i].t && sy < m->vis[i].b;
            }
            for (below = 0; below < 2; below++) {
                uint32_t got = pmap_test_sprite_word((int64_t)v->xv + x, (int64_t)v->yv + y, below);
                uint32_t want;
                if (vis) {
                    want = below ? pmod_mirror_below_at(sx, sy) : pmod_mirror_word_at(sx, sy);
                } else if (x < bw && y < bh) {
                    want = gen != 0u ? m34_word(x, y, below, gen) : 0u;
                } else {
                    want = kept != 0u ? m34_word(x, y, below, kept) : 0u;
                }
                bad += got != want;
            }
            *covered += !vis;
        }
    }
    return bad;
}

static void m34_words(void)
{
    const PresentRect menu = mzs_rect(300, 40, 520, 160);
    const PresentRect corner = mzs_rect(520, 380, 621, 461);
    const PresentRect dialog = mzs_rect(250, 150, 560, 380);
    PmapView v = view_of(1600, 576, MZS_CW, MZS_CH);
    PresentRect all = mzs_rect(0, 0, MZS_CW, MZS_CH);
    PmapMap m;
    int32_t bad;
    int32_t black;
    int32_t cov;

    /* under the menu: the covered pixels' words are the bitmap's, M's pixels as before */
    m = mzs_window(&menu);
    pmap_reset();
    pmap_test_map(&m, &v, MZS_KEPT);
    CHECK(pmap_g.m_top == NULL && pmap_m_word((int64_t)v.xv + 200, (int64_t)v.yv + 50, 0) == 0u,
          "MODERN-34: a new M has no words (NONE)");
    mzs_scene(&menu, MZS_CW + 1, MZS_CH);
    m34_planes(MZS_CW + 1, MZS_CH, 1u);
    pmap_test_refill_prov(&all, g_mscr, MZS_SW, MZS_SH, g_mbits, g_m34_top, g_m34_below, MZS_CW + 1, MZS_CH);
    bad = m34_check(&m, &v, MZS_CW + 1, MZS_CH, 1u, 0u, &cov);
    CHECK(bad == 0 && cov == 220 * 120 && mzs_check_m(&m, MZS_CW + 1, MZS_CH, &black) == 0,
          "MODERN-34: under an open menu the layer's words are the port bitmap's where the client is covered (%d "
          "pixels), the screen's where it is visible (%d differ; M's pixels unchanged)", (int)cov, (int)bad);
    /* a smaller bitmap under a popup at the corner: its overlap; beyond it M's previous words, as its pixels */
    m = mzs_window(&corner);
    pmap_g.map = m;
    mzs_scene(&corner, MZS_CW - 1, MZS_CH - 1);
    m34_planes(MZS_CW - 1, MZS_CH - 1, 2u);
    pmap_test_refill_prov(&all, g_mscr, MZS_SW, MZS_SH, g_mbits, g_m34_top, g_m34_below, MZS_CW - 1, MZS_CH - 1);
    bad = m34_check(&m, &v, MZS_CW - 1, MZS_CH - 1, 2u, 1u, &cov);
    CHECK(bad == 0 && cov > 0, "MODERN-34: a 452 x 420 bitmap under a corner popup: its words in its overlap, M's "
          "previous words beyond (%d differ, %d covered)", (int)bad, (int)cov);
    /* a bitmap without planes: NONE where M takes it */
    m = mzs_window(&dialog);
    pmap_g.map = m;
    mzs_scene(&dialog, MZS_CW + 1, MZS_CH);
    pmap_test_refill_prov(&all, g_mscr, MZS_SW, MZS_SH, g_mbits, NULL, NULL, MZS_CW + 1, MZS_CH);
    bad = m34_check(&m, &v, MZS_CW + 1, MZS_CH, 0u, 0u, &cov);
    CHECK(bad == 0 && cov == 310 * 230, "MODERN-34: a port bitmap without planes under a dialog: NONE where M takes "
          "the bitmap (%d differ)", (int)bad);
    /* the user's case: the client running off the screen's right edge (the visible region ends at the screen): the
     * part off the screen has the bitmap's words */
    m = map_of(300, MZS_CY, MZS_CW, MZS_CH);
    m.vis[0].r = MZS_SW;
    pmap_g.map = m;
    mzs_scene(NULL, MZS_CW + 1, MZS_CH);
    m34_planes(MZS_CW + 1, MZS_CH, 3u);
    pmap_test_refill_prov(&all, g_mscr, MZS_SW, MZS_SH, g_mbits, g_m34_top, g_m34_below, MZS_CW + 1, MZS_CH);
    bad = m34_check(&m, &v, MZS_CW + 1, MZS_CH, 3u, 0u, &cov);
    CHECK(bad == 0 && cov == (300 + MZS_CW - MZS_SW) * MZS_CH,
          "MODERN-34: the client running %d columns off the screen: the bitmap's words there (%d differ)",
          300 + MZS_CW - MZS_SW, (int)bad);
    /* a new M (another size) drops the words */
    pmap_test_map(&m, &v, MZS_KEPT);
    CHECK(pmap_g.m_top == NULL && pmap_g.m_below == NULL, "MODERN-34: a new M drops its words");
    present_reset();
    pmap_reset();
}

/* ---- MODERN-46: a frameless window over the map (NW-09d; the user's report of 2026-11-09 UTC: a black outline over
 * the zoomed map, about 6 host pixels thick, while a city window, a dialog or a message box is open, at 1.52 and 2.04
 * times the window's place).  Its frame and caption rows are in the client's visible region, but the screen keeps the
 * frame w16 drew there (black, CHROME words) until the map paints them again; M and the layer's words take the screen
 * only in the own region (the visible region less the window's rectangle) ------------------------------------------ */
/* the scene with frameless window wr (body: its body, drawn as the menu's value; the ring black) and m's own region:
 * the visible region less wr */
static PmapMap m46_window(const PresentRect *wr, const PresentRect *body, int own)
{
    PmapMap m = mzs_window(body);
    PmapMap o = mzs_window(wr);
    int32_t x;
    int32_t y;
    mzs_scene(body, MZS_CW + 1, MZS_CH);
    for (y = wr->t; y < wr->b; y++) {
        for (x = wr->l; x < wr->r; x++) {
            if (x < body->l || x >= body->r || y < body->t || y >= body->b) {
                g_mscr[y * MZS_SW + x] = (uint8_t)PMAP_BLACK;  /* the stale frame */
            }
        }
    }
    if (own) {
        m.own_set = 1u;
        m.nown = o.nvis;
        memcpy(m.own, o.vis, (size_t)o.nvis * sizeof o.vis[0]);
    }
    return m;
}

static void m46_own(void)
{
    const PresentRect body = mzs_rect(250, 150, 560, 380);
    const PresentRect wr = mzs_rect(244, 126, 566, 386);         /* 6 pixels of frame, a 24-pixel caption */
    PmapView v = view_of(1600, 576, MZS_CW, MZS_CH);
    PresentRect all = mzs_rect(0, 0, MZS_CW, MZS_CH);
    PmapMap m;
    int32_t bad = 0;
    int32_t black;
    int32_t ring = 0;
    int32_t x;
    int32_t y;

    /* the case is real: with the visible region alone (own_set 0) M takes the black frame */
    m = m46_window(&wr, &body, 0);
    pmap_reset();
    pmap_test_map(&m, &v, MZS_KEPT);
    m34_planes(MZS_CW + 1, MZS_CH, 1u);
    pmap_test_refill_prov(&all, g_mscr, MZS_SW, MZS_SH, g_mbits, g_m34_top, g_m34_below, MZS_CW + 1, MZS_CH);
    (void)mzs_check_m(&m, MZS_CW + 1, MZS_CH, &black);
    CHECK(black > 0, "MODERN-46: without the own region M takes the frameless window's stale frame (%d black)",
          (int)black);
    /* the own region: M has the port bitmap's pixels and words in the ring; the screen's elsewhere */
    m = m46_window(&wr, &body, 1);
    pmap_reset();
    pmap_test_map(&m, &v, MZS_KEPT);
    CHECK(pmap_point_visible(wr.l + 2, 200) && !pmap_point_own(wr.l + 2, 200) && !pmap_point_visible(300, 200) &&
              !pmap_point_own(300, 200) && pmap_point_visible(200, 100) && pmap_point_own(200, 100) &&
              pmap_point_visible(400, wr.t + 3) && !pmap_point_own(400, wr.t + 3),
          "MODERN-46: the frame and caption rows are visible but not own, the body neither, the rest both");
    m34_planes(MZS_CW + 1, MZS_CH, 2u);
    pmap_test_refill_prov(&all, g_mscr, MZS_SW, MZS_SH, g_mbits, g_m34_top, g_m34_below, MZS_CW + 1, MZS_CH);
    for (y = 0; y < MZS_CH; y++) {
        for (x = 0; x < MZS_CW; x++) {
            int32_t sx = x + MZS_CX;
            int32_t sy = y + MZS_CY;
            int in_wr = sx >= wr.l && sx < wr.r && sy >= wr.t && sy < wr.b;
            int in_body = sx >= body.l && sx < body.r && sy >= body.t && sy < body.b;
            int below;
            bad += pmap_g.m[(size_t)y * (size_t)pmap_g.mw + (size_t)x] != mzs_map(x, y);
            for (below = 0; below < 2; below++) {
                uint32_t got = pmap_test_sprite_word((int64_t)v.xv + x, (int64_t)v.yv + y, below);
                uint32_t want = in_wr ? m34_word(x, y, below, 2u)
                                      : below ? pmod_mirror_below_at(sx, sy) : pmod_mirror_word_at(sx, sy);
                bad += got != want;
            }
            ring += in_wr && !in_body;
        }
    }
    (void)mzs_check_m(&m, MZS_CW + 1, MZS_CH, &black);
    CHECK(bad == 0 && black == 0 && ring == 322 * 260 - 310 * 230,
          "MODERN-46: the own region: M's pixels and the layer's words in the frame and caption rows (%d pixels) are "
          "the port bitmap's, the screen's elsewhere (%d differ, %d black)", (int)ring, (int)bad, (int)black);
    present_reset();
    pmap_reset();
}

/* ---- DEF-2 (extension WL): the layer's clip on the windowless canvas (an open menu at a level out showed a strip of
 * the default-size picture: the client's visible region has the popup's hole at its core place, moved by M's
 * translation, while the popup moves with the bar; the canvas shows the client there, wl.c put_mirror) ---------- */
/* host pixels of h inside the layer's clip */
static int64_t clip_px(const PresentRect *h)
{
    int64_t n = 0;
    int32_t x;
    int32_t y;
    for (y = h->t; y < h->b; y++) {
        for (x = h->l; x < h->r; x++) {
            int i;
            for (i = 0; i < pmap_g.nrects; i++) {
                const PresentRect *r = &pmap_g.rects[i];
                if (x >= r->l && x < r->r && y >= r->t && y < r->b) {
                    n++;
                    break;
                }
            }
        }
    }
    return n;
}

static void wl_clip(void)
{
    static PwlScene s;
    static uint8_t screen[640 * 480];
    static uint8_t rgb[768];
    PmapMap m = map_of(MCX, MCY, MCW, MCH);
    PmapView v = view_of(640, 320, MCW, MCH);
    const PresentRect pop = {200, MCY, 330, 220};      /* the Orders popup (frame) over the client's left part */
    const PresentLayout *L;
    const PwlArr *a;
    PresentRect hole;
    PresentRect flt;
    PresentRect mp;
    PresentRect h;
    int32_t dx = 0;
    int32_t dy = 0;
    int i;
    for (i = 0; i < 768; i++) {
        rgb[i] = (uint8_t)(i * 7);
    }
    /* the client's visible region without the popup (banded, as w16's) */
    m.nvis = 3;
    m.vis[0] = (PresentRect){MCX, MCY, pop.l, pop.b};
    m.vis[1] = (PresentRect){pop.r, MCY, MCX + MCW, pop.b};
    m.vis[2] = (PresentRect){MCX, pop.b, MCX + MCW, MCY + MCH};
    setup(1280, 960, PRESENT_INTEGER, PRESENT_NEAREST, &m, &v);
    memset(&s, 0, sizeof s);
    s.fw = 640;
    s.fh = 480;
    s.win[PWL_M].ok = 1u;
    s.win[PWL_M].hwnd = m.hwnd;
    s.win[PWL_M].wr = (PresentRect){MCX - 3, 0, MCX + MCW, MCY + MCH + 3};
    s.win[PWL_M].cr = (PresentRect){MCX, MCY, MCX + MCW, MCY + MCH};
    s.win[PWL_M].nvis = m.nvis;
    for (i = 0; i < m.nvis; i++) {
        s.win[PWL_M].vis[i] = m.vis[i];
    }
    for (i = PWL_W; i <= PWL_S; i++) {
        PwlWin *w = &s.win[i];
        w->ok = 1u;
        w->hwnd = (uint16_t)(i + 1);
        w->wr = i == PWL_W ? (PresentRect){0, 0, MCX - 3, 127} : (PresentRect){0, 126, MCX - 3, 458};
        w->cr = i == PWL_W ? (PresentRect){3, 22, MCX - 6, 124} : (PresentRect){3, 148, MCX - 6, 455};
        w->nvis = 1;
        w->vis[0] = w->cr;
    }
    s.bar = (PresentRect){MCX, 22, MCX + MCW, MCY};
    s.nbarvis = 1;
    s.barvis[0] = s.bar;
    s.fl[0] = pop;
    s.fla[0] = pop;
    s.flbar[0] = 1u;
    s.nfloat = 1;
    pwl_test_scene(&s);
    CHECK(present_set_windowless(1) == 1, "DEF-2: windowless play on");
    present_core(screen, 640, 480, rgb, 0, 0, 640, 480);
    a = pwl_arr();
    CHECK(pwl_geo_active() && pwl_map_offset(&dx, &dy) && a->nfloat == 1 && a->f[0].anchor == PWL_B &&
              a->f[0].dx != dx,
          "DEF-2: the canvas arranged, the popup moved with the bar (%d) not with M (%d)", (int)a->f[0].dx, (int)dx);
    CHECK(zoom(-2) == 0 && pmap_active(), "DEF-2: -1 active on the canvas");
    L = pmap_core_layout();
    /* the popup's core place moved by M's translation (the visible region's hole): the canvas shows the client */
    hole = (PresentRect){pop.l + dx, pop.t + dy, pop.r + dx, pop.b + dy};
    present_host_rect_inner(L, &hole, &h);
    CHECK(L != NULL && h.r > h.l && h.b > h.t &&
              clip_px(&h) == (int64_t)(h.r - h.l) * (int64_t)(h.b - h.t),
          "DEF-2: the visible region's hole on the canvas is the layer's (%lld of %lld host pixels)",
          (long long)clip_px(&h), (long long)(h.r - h.l) * (long long)(h.b - h.t));
    /* the popup's canvas place over M's piece: the canvas's */
    flt = (PresentRect){pop.l + a->f[0].dx, pop.t + a->f[0].dy, pop.r + a->f[0].dx, pop.b + a->f[0].dy};
    mp = (PresentRect){MCX + dx, MCY + dy, MCX + MCW + dx, MCY + MCH + dy};
    flt.l = flt.l > mp.l ? flt.l : mp.l;
    present_host_rect(L, &flt, &h);
    CHECK(flt.l < flt.r && clip_px(&h) == 0, "DEF-2: the popup's canvas place over the map is not the layer's (%lld)",
          (long long)clip_px(&h));
    /* the rest of M's piece is the layer's (its bottom band, below the popup) */
    h = mp;
    h.t = pop.b + dy;
    present_host_rect_inner(L, &h, &h);
    CHECK(clip_px(&h) == (int64_t)(h.r - h.l) * (int64_t)(h.b - h.t), "DEF-2: the client below the popup is the "
          "layer's");
    (void)present_set_windowless(0);
    pwl_test_scene(NULL);
    present_reset();
    pmap_reset();
}

/* ---- costs (draft D 18; informational, printed, never checked) --------------------------------- */
/* ---- MODERN-42: a view move at +1 shifts the drawn layer: the moved picture equals one rendered whole ------------- */
/* M as the game would draw it under view (xv, yv): a pattern of the world pixel, so that a move keeps world pixels */
static uint8_t sh_px(int64_t x, int64_t y)
{
    x = ((x % 2560) + 2560) % 2560;             /* the world wraps east-west */
    return (uint8_t)((x * 7 + y * 13 + (x >> 5) * 3) & 0xFF);
}

/* MODERN-44: every index its own colour (pmap_reset clears the palette: without it every picture compared is black,
 * and equal whatever its indices) */
static void sh_pal(void)
{
    int i;
    for (i = 0; i < 256; i++) {
        pmap_g.pal[i] = 0x00400000u | ((uint32_t)(255 - i) << 8) | (uint32_t)i;
    }
}

static void sh_fill(void)
{
    int32_t x;
    int32_t y;
    for (y = 0; y < pmap_g.mh; y++) {
        for (x = 0; x < pmap_g.mw; x++) {
            pmap_g.m[(size_t)y * (size_t)pmap_g.mw + (size_t)x] = sh_px((int64_t)pmap_g.view.xv + x,
                                                                          (int64_t)pmap_g.view.yv + y);
        }
    }
}

/* the view moved to (xv, yv) with M drawn for it; then the picture the shift left compared with one rendered whole */
static int sh_step(int32_t xv, int32_t yv, uint64_t *shifts, int64_t *diff)
{
    size_t n = (size_t)g_cw * (size_t)g_ch;
    uint32_t *a = (uint32_t *)malloc(n * sizeof(uint32_t));
    uint64_t s0 = pmap_test_layer_shifts();
    size_t i;
    pmap_g.view.xv = xv;
    pmap_g.view.yv = yv;
    pmap_g.view.gen++;
    pmap_g.recheck = 1;
    sh_fill();
    (void)overlay();
    *shifts = pmap_test_layer_shifts() - s0;
    memcpy(a, g_vbuf, n * sizeof(uint32_t));
    pmap_layer_damage_all(0);                   /* not moved: rendered and put whole */
    (void)overlay();
    *diff = 0;
    for (i = 0; i < n; i++) {
        *diff += a[i] != g_vbuf[i];
    }
    free(a);
    return pmap_active();
}

static void layer_shift(void)
{
    PmapMap m = map_of(MCX, MCY, MCW, MCH);
    PmapView v = view_of(1600, 512, MCW, MCH);
    const char *why = "";
    uint64_t sh = 0;
    int64_t d = 0;
    setup(1280, 960, PRESENT_INTEGER, PRESENT_NEAREST, &m, &v);   /* k = 2: +1 shows 240 x 200 world pixels */
    sh_pal();                                   /* MODERN-44: distinct colours (a reset leaves them 0) */
    sh_fill();
    CHECK(pmap_request_zoom(lv(2), 1, 2 * (MCX + 100), 2 * (MCY + 100), &why) == 0 && overlay(), "MODERN-42: +1");
    CHECK(sh_step(1600 + 32, 512, &sh, &d) && sh == 1u && d == 0,
          "MODERN-42: a scroll east by a square at +1: shifted (%llu), the picture as rendered whole (%lld differ)",
          (unsigned long long)sh, (long long)d);
    CHECK(sh_step(1600 + 32 - 3, 512 + 5, &sh, &d) && sh == 1u && d == 0,
          "MODERN-42: a diagonal move of odd world pixels: shifted (%llu), %lld differ", (unsigned long long)sh,
          (long long)d);
    CHECK(sh_step(1600, 512 - 64, &sh, &d) && sh == 1u && d == 0,
          "MODERN-42: north by two squares: shifted (%llu), %lld differ", (unsigned long long)sh, (long long)d);
    pmap_g.ccol = 55;
    pmap_g.crow = 22;
    pmap_g.creq = 2;
    CHECK(sh_step(1536, 512, &sh, &d) && sh == 1u && d == 0,
          "MODERN-42: the game's centring (MZI): shifted (%llu), %lld differ", (unsigned long long)sh, (long long)d);
    CHECK(sh_step(1536 + 64 - 2560, 512, &sh, &d) && sh == 1u && d == 0,
          "MODERN-44 (F8): a view across the date line (its origin a world's width less 64 away): shifted by the "
          "nearest copy (%llu shifts), %lld differ", (unsigned long long)sh, (long long)d);
    /* MODERN-44: a content change named (pmod's mirror resync) waiting with a move: rendered whole, never shifted (a
     * shift would keep the old content's pixels); a whole damage following the view (the ring re-centred): shifted */
    pmap_layer_damage_why("test content");
    pmap_layer_damage_all(0);
    CHECK(sh_step(1536 + 64 - 2560 + 32, 512, &sh, &d) && sh == 0u && d == 0,
          "MODERN-44: a content change with a move: rendered whole (%llu shifts), %lld differ", (unsigned long long)sh,
          (long long)d);
    pmap_layer_damage_follow("test follow");
    CHECK(sh_step(1536 + 64 - 2560 + 64, 512, &sh, &d) && sh == 1u && d == 0,
          "MODERN-44: a damage following the move: shifted (%llu), %lld differ", (unsigned long long)sh, (long long)d);
    CHECK(sh_step(1536 + 1000, 512, &sh, &d) && sh == 0u && d == 0,
          "MODERN-42: a move wider than the layer: rendered whole (%llu shifts), %lld differ", (unsigned long long)sh,
          (long long)d);
}

/* MODERN-43 (glitch A of the user's video of 2026-11-08): a view snapshot ahead of M's refill keeps the old picture
 * (none of the ring's pixels outside the old M shown); the refill's present then moves it, as rendered whole */
static int64_t picture_diff(const uint32_t *a)
{
    size_t n = (size_t)g_cw * (size_t)g_ch;
    size_t i;
    int64_t d = 0;
    for (i = 0; i < n; i++) {
        d += a[i] != g_vbuf[i];
    }
    return d;
}

static void layer_hold(void)
{
    PmapMap m = map_of(MCX, MCY, MCW, MCH);
    PmapView v = view_of(1600, 512, MCW, MCH);
    const char *why = "";
    size_t n = (size_t)g_cw * (size_t)g_ch;
    uint32_t *a;
    uint64_t h0;
    uint64_t s0;
    int64_t d;
    int step;
    setup(1280, 960, PRESENT_INTEGER, PRESENT_NEAREST, &m, &v);
    sh_pal();                                   /* MODERN-44: distinct colours (a reset leaves them 0) */
    n = (size_t)g_cw * (size_t)g_ch;
    a = (uint32_t *)malloc(n * sizeof(uint32_t));
    sh_fill();
    pmap_test_m_origin(1600, 512);              /* M drawn for this view */
    CHECK(a != NULL && pmap_request_zoom(lv(2), 1, 2 * (MCX + 100), 2 * (MCY + 100), &why) == 0 && overlay(),
          "MODERN-43: +1");
    for (step = 0; a != NULL && step < 2; step++) {
        int32_t xv = step == 0 ? 1600 + 32 : 1600 - 32;    /* east a square and south one; then west two */
        int32_t yv = step == 0 ? 512 + 32 : 512 + 32;
        int32_t oxv = pmap_g.view.xv;
        int32_t oyv = pmap_g.view.yv;
        memcpy(a, g_vbuf, n * sizeof(uint32_t));
        h0 = pmap_test_layer_holds();
        s0 = pmap_test_layer_shifts();
        pmap_g.view.xv = xv;                    /* the snapshot of the redraw; M still the old view's */
        pmap_g.view.yv = yv;
        pmap_g.view.gen++;
        pmap_g.recheck = 1;
        (void)overlay();
        (void)overlay();
        d = picture_diff(a);
        CHECK(pmap_active() && pmap_test_layer_holds() - h0 == 1u && pmap_test_layer_shifts() == s0 && d == 0 &&
              pmap_g.geo.vxv == oxv && pmap_g.geo.vyv == oyv,
              "MODERN-43: step %d: a view ahead of M's refill: held (%llu), the old picture kept (%lld differ)", step,
              (unsigned long long)(pmap_test_layer_holds() - h0), (long long)d);
        sh_fill();                              /* the redraw's present: M refilled for the view */
        pmap_test_m_origin(xv, yv);
        pmap_g.recheck = 1;
        (void)overlay();
        memcpy(a, g_vbuf, n * sizeof(uint32_t));
        CHECK(pmap_test_layer_shifts() - s0 == 1u && pmap_g.geo.vxv == xv && pmap_g.geo.vyv == yv,
              "MODERN-43: step %d: moved at the refill (shifted %llu)", step,
              (unsigned long long)(pmap_test_layer_shifts() - s0));
        pmap_layer_damage_all(0);               /* not moved: rendered and put whole */
        (void)overlay();
        d = picture_diff(a);
        CHECK(d == 0, "MODERN-43: step %d: after the refill the picture as rendered whole (%lld differ)", step,
              (long long)d);
    }
    free(a);
}

/* MODERN-43: a palette step puts again only the layer pixels of the entries it changed, as rendered whole */
static void palette_step(void)
{
    PmapMap m = map_of(MCX, MCY, MCW, MCH);
    PmapView v = view_of(1600, 512, MCW, MCH);
    const char *why = "";
    size_t n;
    uint32_t *a;
    uint32_t keep9;
    uint32_t keep200;
    uint64_t p0;
    int64_t d;
    PresentRect dm;
    int32_t x;
    int32_t y;
    setup(1280, 960, PRESENT_INTEGER, PRESENT_NEAREST, &m, &v);
    n = (size_t)g_cw * (size_t)g_ch;
    a = (uint32_t *)malloc(n * sizeof(uint32_t));
    for (y = 0; y < pmap_g.mh; y++) {
        for (x = 0; x < pmap_g.mw; x++) {
            pmap_g.m[(size_t)y * (size_t)pmap_g.mw + (size_t)x] = (uint8_t)(x >= 100 && x < 104 && y >= 80 && y < 84
                                                                              ? 9 : 5);
        }
    }
    keep9 = pmap_g.pal[9];
    keep200 = pmap_g.pal[200];
    CHECK(a != NULL && pmap_request_zoom(lv(2), 1, 2 * (MCX + 100), 2 * (MCY + 100), &why) == 0 && overlay(),
          "MODERN-43: +1 for the palette step");
    pmap_layer_damage_all(0);
    (void)overlay();
    if (a == NULL) {
        return;
    }
    p0 = pmap_test_layer_palette_px();
    pmap_g.pal[9] ^= 0x00FF00u;                 /* the block's entry */
    pmap_layer_damage_all(1);
    memset(&dm, 0, sizeof dm);
    pmap_overlay(g_vbuf, g_cw, g_ch, &dm);
    memcpy(a, g_vbuf, n * sizeof(uint32_t));
    pmap_layer_damage_all(0);
    (void)overlay();
    d = picture_diff(a);
    /* +1 at k = 2: a world pixel 4 x 4 host pixels; the block 16 x 16, in at most two bands of 32 rows */
    CHECK(pmap_test_layer_palette_px() - p0 >= 256u && pmap_test_layer_palette_px() - p0 <= 2u * 16u * 32u &&
              d == 0 && dm.r - dm.l <= 16 && dm.b - dm.t <= 64,
          "MODERN-43: a step of the block's entry: %llu pixels put again (damage %d x %d), %lld differ from whole",
          (unsigned long long)(pmap_test_layer_palette_px() - p0), (int)(dm.r - dm.l), (int)(dm.b - dm.t),
          (long long)d);
    p0 = pmap_test_layer_palette_px();
    pmap_g.pal[200] ^= 0x0000FFu;               /* an entry no pixel shows */
    pmap_layer_damage_all(1);
    memset(&dm, 0, sizeof dm);
    pmap_overlay(g_vbuf, g_cw, g_ch, &dm);
    CHECK(pmap_test_layer_palette_px() == p0 && dm.r <= dm.l,
          "MODERN-43: a step of an entry not shown: nothing put (%llu pixels)",
          (unsigned long long)(pmap_test_layer_palette_px() - p0));
    pmap_g.pal[9] = keep9;
    pmap_g.pal[200] = keep200;
    free(a);
}

/* ---- MODERN-44 (F1 of the audit docs/modern-performance-audit-20261108.md: only a completed M generation is
 * published; F8: period-aware moves) ---- */
/* the overlay as a show draws it after the scaler wrote the whole view (its base frame: a colour the layer never has):
 * every layer pixel put again, from what the layer holds */
static void overlay_in(void)
{
    PresentRect d;
    size_t n = (size_t)g_cw * (size_t)g_ch;
    size_t i;
    for (i = 0; i < n; i++) {
        g_vbuf[i] = 0x00FE01FEu;
    }
    d.l = 0;
    d.t = 0;
    d.r = g_cw;
    d.b = g_ch;
    pmap_overlay(g_vbuf, g_cw, g_ch, &d);
}

/* M's rows [y0, y1) as the game draws view (xv, yv) of a world whose rows [c0, c1) changed (the value ^ 0x5A) */
static void m44_fill(int32_t xv, int32_t yv, int32_t y0, int32_t y1, int64_t c0, int64_t c1)
{
    int32_t x;
    int32_t y;
    for (y = y0; y < y1 && y < pmap_g.mh; y++) {
        for (x = 0; x < pmap_g.mw; x++) {
            int64_t wy = (int64_t)yv + y;
            uint8_t v = sh_px((int64_t)xv + x, wy);
            pmap_g.m[(size_t)y * (size_t)pmap_g.mw + (size_t)x] = (uint8_t)(wy >= c0 && wy < c1 ? v ^ 0x5Au : v);
        }
    }
}

/* the picture now equals the one rendered and put whole (the layer damaged whole, then the overlay) */
static int64_t m44_whole_diff(uint32_t *a)
{
    size_t n = (size_t)g_cw * (size_t)g_ch;
    overlay_in();
    memcpy(a, g_vbuf, n * sizeof(uint32_t));
    pmap_layer_damage_all(0);
    overlay_in();
    return picture_diff(a);
}

static void layer_complete(void)
{
    PmapMap m = map_of(MCX, MCY, MCW, MCH);
    PmapView v = view_of(1600, 512, MCW, MCH);
    const char *why = "";
    size_t n;
    uint32_t *a;
    uint32_t *b;
    uint64_t h0;
    uint64_t s0;
    uint64_t o0;
    uint64_t b0;
    int64_t d;
    int64_t sx;
    int64_t sy;
    int64_t gx;
    int64_t gy;
    int32_t col;
    int32_t lvl;
    setup(1280, 960, PRESENT_INTEGER, PRESENT_NEAREST, &m, &v);
    sh_pal();                                   /* MODERN-44: distinct colours (a reset leaves them 0) */
    n = (size_t)g_cw * (size_t)g_ch;
    a = (uint32_t *)malloc(n * sizeof(uint32_t));
    b = (uint32_t *)malloc(n * sizeof(uint32_t));
    sh_fill();
    pmap_test_m_origin(1600, 512);
    CHECK(a != NULL && b != NULL && pmap_request_zoom(lv(2), 1, 2 * (MCX + 100), 2 * (MCY + 100), &why) == 0 &&
              overlay(),
          "MODERN-44: +1");
    if (a == NULL || b == NULL) {
        free(a);
        free(b);
        return;
    }
    b0 = pmap_test_layer_stale13();
    /* 1. a delayed and partial refill: the view snapshot moves, M is refilled late and first in part (a present
     * during the redraw's dissolve) */
    overlay_in();
    memcpy(a, g_vbuf, n * sizeof(uint32_t));
    h0 = pmap_test_layer_holds();
    s0 = pmap_test_layer_shifts();
    o0 = pmap_test_layer_hold_overlays();
    pmap_g.view.xv = 1600 + 32;
    pmap_g.view.yv = 512 + 32;
    pmap_g.view.gen++;
    pmap_g.recheck = 1;
    overlay_in();
    d = picture_diff(a);
    CHECK(d == 0 && pmap_test_layer_shifts() == s0 && pmap_g.geo.vxv == 1600,
          "MODERN-44: a view ahead of M's refill: the last complete picture kept (%lld differ)", (long long)d);
    pmap_test_m_open(1);                        /* the redraw still drawing: half of M of the new view */
    m44_fill(1632, 544, 0, MCH / 2, 0, 0);
    pmap_test_m_origin(1632, 544);
    pmap_layer_damage_world(1632, 544, 1632 + MCW, 544 + MCH / 2);
    overlay_in();
    overlay_in();
    d = picture_diff(a);
    CHECK(d == 0 && pmap_test_layer_shifts() == s0 && pmap_g.geo.vxv == 1600 && !pmap_src_ready() &&
              pmap_test_layer_holds() - h0 == 1u && pmap_test_layer_hold_overlays() - o0 == 3u,
          "MODERN-44: M refilled in part (a view draw open): the picture kept (%lld differ, %llu holds, %llu kept "
          "overlays)", (long long)d, (unsigned long long)(pmap_test_layer_holds() - h0),
          (unsigned long long)(pmap_test_layer_hold_overlays() - o0));
    pmap_test_m_open(0);                        /* the redraw's last present: M complete for the new view */
    sh_fill();
    pmap_test_m_origin(1632, 544);
    pmap_g.recheck = 1;
    overlay_in();
    CHECK(pmap_src_ready() && pmap_test_layer_shifts() - s0 == 1u && pmap_g.geo.vxv == 1632,
          "MODERN-44: M complete: moved at once (shifted %llu)", (unsigned long long)(pmap_test_layer_shifts() - s0));
    d = m44_whole_diff(a);
    CHECK(d == 0, "MODERN-44: after the delayed refill the picture as rendered whole (%lld differ)", (long long)d);
    /* 2. a view draw open at the same view (the core draws M again), with a whole damage and a world damage meanwhile:
     * nothing published until it closes; then the new rows shown */
    overlay_in();
    memcpy(a, g_vbuf, n * sizeof(uint32_t));
    pmap_test_m_open(1);
    m44_fill(1632, 544, 100, 120, 644, 684);    /* rows 100..119 drawn of the new world, 120..139 not yet */
    pmap_layer_damage_world(1632, 644, 1632 + MCW, 684);
    pmap_layer_damage_why("zoom layer test");
    pmap_layer_damage_all(0);
    overlay_in();
    overlay_in();
    d = picture_diff(a);
    CHECK(d == 0, "MODERN-44: a view draw open at the same view: the picture kept (%lld differ)", (long long)d);
    pmap_test_m_open(0);
    m44_fill(1632, 544, 0, MCH, 644, 684);
    pmap_layer_damage_world(1632, 644, 1632 + MCW, 684);
    o0 = pmap_g.n_renders;
    overlay_in();
    memcpy(b, g_vbuf, n * sizeof(uint32_t));
    d = picture_diff(a);
    CHECK(d > 0, "MODERN-44: the draw closed: its rows published (%lld differ from the kept picture; ready %d, "
          "layer rows %lld..%lld, %llu renders)", (long long)d, pmap_src_ready(), (long long)pmap_g.geo.yo,
          (long long)(pmap_g.geo.yo + pmap_g.geo.hl), (unsigned long long)(pmap_g.n_renders - o0));
    pmap_layer_damage_all(0);
    overlay_in();
    d = picture_diff(b);
    CHECK(d == 0, "MODERN-44: ... as rendered whole (%lld differ)", (long long)d);
    /* 3. pan's follow while M is not complete: the geometry moves, its publication waits; a click maps through the
     * picture shown */
    overlay_in();
    memcpy(a, g_vbuf, n * sizeof(uint32_t));
    s0 = pmap_test_layer_shifts();
    pmap_test_m_open(1);
    col = (int32_t)((pmap_g.geo.xo + pmap_g.geo.wl + 40) / 32);
    pmap_layer_shown_xy(pmap_g.geo.rc.l, pmap_g.geo.rc.t, &sx, &sy);
    pmap_follow_square(col, (int32_t)((pmap_g.geo.yo + pmap_g.geo.hl / 2) / 32));
    gx = pmap_geo_x(&pmap_g.geo, pmap_g.geo.rc.l);
    gy = pmap_geo_y(&pmap_g.geo, pmap_g.geo.rc.t);
    overlay_in();
    overlay_in();
    d = picture_diff(a);
    {
        int64_t tx;
        int64_t ty;
        pmap_layer_shown_xy(pmap_g.geo.rc.l, pmap_g.geo.rc.t, &tx, &ty);
        CHECK(d == 0 && gx != sx && tx == sx && ty == sy && pmap_test_layer_shifts() == s0,
              "MODERN-44: a follow while M is not complete: moved (%lld -> %lld), not shown (%lld differ), clicks "
              "map to the shown picture (%lld)", (long long)sx, (long long)gx, (long long)d, (long long)tx);
    }
    (void)gy;
    pmap_test_m_open(0);
    overlay_in();
    CHECK(pmap_test_layer_shifts() - s0 == 1u, "MODERN-44: published at the completion (shifted %llu)",
          (unsigned long long)(pmap_test_layer_shifts() - s0));
    d = m44_whole_diff(a);
    CHECK(d == 0, "MODERN-44: ... as rendered whole (%lld differ)", (long long)d);
    /* 4. a new level while M is not complete: laid out at the completion only */
    overlay_in();
    memcpy(a, g_vbuf, n * sizeof(uint32_t));
    lvl = pmap_g.geo.level;
    pmap_test_m_open(1);
    CHECK(pmap_request_zoom(lvl - 1, 0, 0, 0, &why) == 0, "MODERN-44: a level requested (%s)", why);
    overlay_in();
    overlay_in();
    d = picture_diff(a);
    CHECK(d == 0 && pmap_g.geo.level == lvl, "MODERN-44: a new level while M is not complete: the old picture "
          "(%lld differ, level %d)", (long long)d, (int)pmap_g.geo.level);
    pmap_test_m_open(0);
    overlay_in();
    CHECK(pmap_g.geo.level == lvl - 1, "MODERN-44: the new level at the completion (%d)", (int)pmap_g.geo.level);
    d = m44_whole_diff(a);
    CHECK(d == 0 && pmap_test_layer_stale13() == b0,
          "MODERN-44: ... as rendered whole (%lld differ); no pixel from an incomplete source (stale 13: %llu)",
          (long long)d, (unsigned long long)(pmap_test_layer_stale13() - b0));
    /* 5. the check's own test: a clip of another size while M is not complete leaves no picture to keep: published,
     * and counted */
    pmap_test_m_open(1);
    pmap_g.map.vis[0].r -= 64;
    pmap_g.recheck = 1;
    overlay_in();
    CHECK(pmap_test_layer_stale13() > b0, "MODERN-44: stale 13 counts a publication from an incomplete source (%llu)",
          (unsigned long long)(pmap_test_layer_stale13() - b0));
    pmap_g.map.vis[0].r += 64;
    pmap_test_m_open(0);
    free(a);
    free(b);
}

/* MODERN-44: sh_step with the refill's damage of a move at level < 0 (M's old and new extents: the pixels whose
 * source changes between M and the ring; pmap_inview.c snap_damage, left_damage), given at M's own copies */
static int wrap_step(int32_t xv, int32_t yv, uint64_t *shifts, int64_t *diff)
{
    int64_t ox = pmap_g.view.xv;
    int64_t oy = pmap_g.view.yv;
    pmap_layer_damage_world(ox, oy, ox + MCW, oy + MCH);
    pmap_layer_damage_world(xv, yv, (int64_t)xv + MCW, (int64_t)yv + MCH);
    return sh_step(xv, yv, shifts, diff);
}

/* MODERN-44 (F8): a view across the date line (the core's origin 79 -> 0 -> 79, the audit's seam run) is a move by
 * the nearest copy: shifted, as rendered whole; with a diagonal, and at -1 by the poles */
static void layer_wrap(void)
{
    PmapMap m = map_of(MCX, MCY, MCW, MCH);
    PmapView v = view_of(2528, 512, MCW, MCH);
    const char *why = "";
    uint64_t sh = 0;
    int64_t d = 0;
    setup(1280, 960, PRESENT_INTEGER, PRESENT_NEAREST, &m, &v);
    sh_pal();                                   /* MODERN-44: distinct colours (a reset leaves them 0) */
    sh_fill();
    CHECK(pmap_request_zoom(lv(2), 1, 2 * (MCX + 100), 2 * (MCY + 100), &why) == 0 && overlay(), "MODERN-44: +1");
    CHECK(sh_step(0, 512, &sh, &d) && sh == 1u && d == 0,
          "MODERN-44: the view 79 -> 0 (literal -2528): shifted (%llu), as rendered whole (%lld differ)",
          (unsigned long long)sh, (long long)d);
    CHECK(sh_step(2528, 512, &sh, &d) && sh == 1u && d == 0,
          "MODERN-44: back 0 -> 79: shifted (%llu), %lld differ", (unsigned long long)sh, (long long)d);
    CHECK(sh_step(32, 512 + 32, &sh, &d) && sh == 1u && d == 0,
          "MODERN-44: diagonal across the date line: shifted (%llu), %lld differ", (unsigned long long)sh,
          (long long)d);
    CHECK(sh_step(2560 - 64, 512 - 32, &sh, &d) && sh == 1u && d == 0,
          "MODERN-44: diagonal back: shifted (%llu), %lld differ", (unsigned long long)sh, (long long)d);
    CHECK(zoom(-2) == 0 && pmap_active(), "MODERN-44: -1");
    CHECK(wrap_step(2528, 0, &sh, &d) && d == 0, "MODERN-44: -1 by the north pole: %lld differ (%llu shifts)",
          (long long)d, (unsigned long long)sh);
    CHECK(wrap_step(0, 0, &sh, &d) && d == 0, "MODERN-44: -1 by the pole across the date line: %lld differ (%llu "
          "shifts)", (long long)d, (unsigned long long)sh);
    CHECK(wrap_step(2528, 32, &sh, &d) && d == 0, "MODERN-44: -1 back, diagonal: %lld differ (%llu shifts)",
          (long long)d, (unsigned long long)sh);
}
/* ---- end of MODERN-44 ---- */

/* ---- MODERN-45: a clip change that keeps the image is local: a window over the map's middle (the visible region
 * banded around it, w16's) given back alone, nothing rendered, the rest of the picture kept; the window gone: only its
 * pixels rendered and put, the picture as rendered whole; a window over the client's edge (the box smaller): whole */
static void clip_vis(const PresentRect *v, int nv)
{
    int i;
    pmap_g.map.nvis = nv;
    for (i = 0; i < nv; i++) {
        pmap_g.map.vis[i] = v[i];
    }
    pmap_g.recheck = 1;
}

static void layer_clip(void)
{
    PmapMap m = map_of(MCX, MCY, MCW, MCH);
    PmapView v = view_of(1600, 512, MCW, MCH);
    const PresentRect hole = {300, 150, 420, 250};
    const PresentRect whole = {MCX, MCY, MCX + MCW, MCY + MCH};
    const PresentRect band[4] = {{MCX, MCY, MCX + MCW, 150}, {MCX, 150, 300, 250}, {420, 150, MCX + MCW, 250},
                                 {MCX, 250, MCX + MCW, MCY + MCH}};
    const PresentRect edge = {MCX + 100, MCY, MCX + MCW, MCY + MCH};
    const char *why = "";
    size_t n;
    uint32_t *a;
    uint64_t l0;
    uint64_t w0;
    uint64_t px0;
    PresentRect r;
    int got;
    int64_t d;
    int32_t x;
    int32_t y;
    PresentRect pb;                             /* MODERN-47 (popup): pmap_layer_pop */
    uint32_t g0 = 0u;
    uint32_t g1 = 0u;
    int st;
    setup(1280, 960, PRESENT_INTEGER, PRESENT_NEAREST, &m, &v);
    sh_pal();                                   /* MODERN-44: distinct colours */
    sh_fill();
    n = (size_t)g_cw * (size_t)g_ch;
    a = (uint32_t *)malloc(n * sizeof(uint32_t));
    CHECK(a != NULL && pmap_request_zoom(lv(2), 1, 2 * (MCX + 100), 2 * (MCY + 100), &why) == 0 && overlay(),
          "MODERN-45: +1");
    if (a == NULL) {
        return;
    }
    (void)pmap_restore(&r);                     /* (taken) */
    memcpy(a, g_vbuf, n * sizeof(uint32_t));    /* the picture rendered whole */
    l0 = pmap_test_layer_clip_local();
    w0 = pmap_test_layer_clip_whole();
    px0 = pmap_g.render_px;
    st = pmap_layer_pop(&pb, &g0);
    CHECK(st == (1 | 2 | 4) && memcmp(&pb, &pmap_g.box, sizeof pb) == 0,
          "MODERN-47: pmap_layer_pop: drawn, nothing given back pending, published (%d)", st);
    clip_vis(band, 4);                          /* a window over the map's middle */
    (void)overlay();
    st = pmap_layer_pop(&pb, &g1);
    CHECK(g1 != g0 && st == (1 | 4),
          "MODERN-47: pmap_layer_pop: the window: the clip's generation moved, its pixels given back pending (%d)", st);
    CHECK(pmap_active() && pmap_test_layer_clip_local() - l0 == 1u && pmap_test_layer_clip_whole() == w0 &&
              pmap_g.render_px == px0,
          "MODERN-45: a window over the map: local (%llu), whole %llu, %llu pixels rendered",
          (unsigned long long)(pmap_test_layer_clip_local() - l0),
          (unsigned long long)(pmap_test_layer_clip_whole() - w0), (unsigned long long)(pmap_g.render_px - px0));
    memset(&r, 0, sizeof r);
    got = pmap_restore(&r);
    CHECK(got && r.l <= hole.l && r.t <= hole.t && r.r >= hole.r && r.b >= hole.b && r.l >= hole.l - 1 &&
              r.t >= hole.t - 1 && r.r <= hole.r + 1 && r.b <= hole.b + 1,
          "MODERN-45: the window's pixels alone given back (%d: %d,%d..%d,%d)", got, (int)r.l, (int)r.t, (int)r.r,
          (int)r.b);
    d = picture_diff(a);
    CHECK(d == 0, "MODERN-45: the rest of the picture kept (%lld differ)", (long long)d);
    g0 = g1;
    st = pmap_layer_pop(&pb, &g1);
    CHECK(g1 == g0 && st == (1 | 2 | 4), "MODERN-47: pmap_layer_pop: given back (%d)", st);
    {
        PresentRect cv[16];                     /* pmap_layer_covers: every clip rectangle, the largest for max 1 */
        PresentRect big;
        PresentRect one;
        int nc = pmap_layer_covers(g_cw, g_ch, cv, 16);
        int same = nc == pmap_g.nrects && nc == 4;
        int k;
        for (k = 0; same && k < nc; k++) {
            same = memcmp(&cv[k], &pmap_g.rects[k], sizeof cv[k]) == 0;
        }
        CHECK(same && pmap_layer_cover(g_cw, g_ch, &big) && pmap_layer_covers(g_cw, g_ch, &one, 1) == 1 &&
                  memcmp(&one, &big, sizeof one) == 0 && pmap_layer_covers(g_cw + 1, g_ch, cv, 16) == 0 &&
                  pmap_layer_covers(g_cw, g_ch, cv, 0) == 0,
              "MODERN-45: pmap_layer_covers: the clip's %d rectangles (of %d), the largest for max 1", nc,
              pmap_g.nrects);
    }
    for (y = 2 * hole.t; y < 2 * hole.b; y++) {
        for (x = 2 * hole.l; x < 2 * hole.r; x++) {
            g_vbuf[(size_t)y * (size_t)g_cw + (size_t)x] = 0x00DEADBEu;  /* the window's pixels (the base frame) */
        }
    }
    px0 = pmap_g.render_px;
    clip_vis(&whole, 1);                        /* the window gone */
    (void)overlay();
    g0 = g1;
    st = pmap_layer_pop(&pb, &g1);
    CHECK(g1 != g0 && st == (1 | 2 | 4), "MODERN-47: pmap_layer_pop: the window gone: a new generation, published (%d)",
          st);
    d = picture_diff(a);
    memset(&r, 0, sizeof r);
    got = pmap_restore(&r);
    CHECK(pmap_test_layer_clip_local() - l0 == 2u && pmap_test_layer_clip_whole() == w0 &&
              pmap_g.render_px - px0 == (uint64_t)(2 * (hole.r - hole.l)) * (uint64_t)(2 * (hole.b - hole.t)) &&
              !got && d == 0,
          "MODERN-45: the window gone: local, its %llu pixels rendered and put, nothing given back (%d), the picture "
          "as rendered whole (%lld differ)", (unsigned long long)(pmap_g.render_px - px0), got, (long long)d);
    clip_vis(&edge, 1);                         /* a window over the client's left edge: the box smaller */
    (void)overlay();
    CHECK(pmap_active() && pmap_test_layer_clip_whole() - w0 == 1u && pmap_test_layer_clip_local() - l0 == 2u,
          "MODERN-45: the box smaller: whole (%llu)", (unsigned long long)(pmap_test_layer_clip_whole() - w0));
    free(a);
}
/* ---- end of MODERN-45 ---- */

static void costs(void)
{
    /* the game's map client at 640x480 (171, 40, 624 x 427), host sizes of the user's case and
     * larger; a full render (the damage of a zoom or a pan) and a palette reconversion */
    static const struct {
        int32_t w, h;
        int policy, filter;
        const char *name;
    } hosts[] = {{1920, 1440, PRESENT_INTEGER, PRESENT_NEAREST, "1920x1440 integer"},
                 {3840, 2160, PRESENT_INTEGER, PRESENT_NEAREST, "3840x2160 integer"},
                 {2560, 1600, PRESENT_FIT, PRESENT_SHARP, "2560x1600 fit sharp"}};
    PmapMap m = map_of(171, 40, 624, 427);
    PmapView v = view_of(1696, 192, 624, 427);
    size_t i;
    for (i = 0; i < sizeof hosts / sizeof hosts[0]; i++) {
        int level;
        for (level = -2; level <= 2; level += 4) {
            const int reps = 10;
            clock_t t0;
            clock_t t1;
            clock_t t2;
            uint64_t px0;
            int r;
            setup(hosts[i].w, hosts[i].h, hosts[i].policy, hosts[i].filter, &m, &v);
            (void)zoom(level);
            px0 = pmap_g.render_px;
            t0 = clock();
            for (r = 0; r < reps; r++) {
                pmap_layer_damage_all(0);
                (void)overlay();
            }
            t1 = clock();
            for (r = 0; r < reps; r++) {
                pmap_layer_damage_all(1);
                (void)overlay();
            }
            t2 = clock();
            printf("test_map: cost %s level %+d: full render %llu host pixels, %.2f ms; palette "
                   "reconversion %.2f ms (mean of %d)\n",
                   hosts[i].name, level, (unsigned long long)((pmap_g.render_px - px0) / (uint64_t)reps),
                   1000.0 * (double)(t1 - t0) / CLOCKS_PER_SEC / reps,
                   1000.0 * (double)(t2 - t1) / CLOCKS_PER_SEC / reps, reps);
            /* ---- extension D6d: the DOS layer's play-palette step (14.7; under fit sharp a whole render) ---- */
            setup(hosts[i].w, hosts[i].h, hosts[i].policy, hosts[i].filter, &m, &v);
            dos_dac_ramp();
            pmap_test_dos(PRESENT_PROFILE_DOS, -1);
            (void)zoom(level);
            t0 = clock();
            for (r = 0; r < reps; r++) {
                pdos_play_cycle(pdos_play(), &pdos_ma()->dac);
                (void)overlay();
            }
            t1 = clock();
            printf("test_map: cost %s level %+d: DOS layer play-palette step %.2f ms (mean of %d, %s)\n",
                   hosts[i].name, level, 1000.0 * (double)(t1 - t0) / CLOCKS_PER_SEC / reps, reps,
                   pmap_g.geo.sharp ? "rendered again" : "converted again");
            /* ---- end of extension D6d ---- */
        }
    }
}

/* ---- FORUM-63: the city names the core's 32-label list leaves out (pmap_names.c) ---- */
static void n63_city(int i, int x, int y, int owner, int known_size)
{
    uint8_t *c = g_sn.cities + 28 * i;
    c[4] = (uint8_t)x;
    c[5] = (uint8_t)y;
    c[6] = 0u;
    c[7] = 3u;
    c[8] = (uint8_t)known_size;
    c[0x0B] = (uint8_t)owner;
    c[0x16] = (uint8_t)i;
    put_known(x, y, 1);
}

static void names_rule(void)
{
    PmapName all[PMAP_NAMES_MAX];
    PmapName ex[PMAP_NAMES_MAX];
    int16_t ids[32];
    int16_t xs[32];
    int16_t ys[32];
    uint8_t core[0xC4];
    const PmapName *cur;
    int n;
    int m;
    int i;
    int ok;
    snap_reset(2);
    g_sn.human = 1;
    n63_city(0, 75, 5, 1, 0);                   /* the human's: named without a known size */
    n63_city(1, 2, 10, 2, 4);                   /* foreign, known size 4 */
    n63_city(2, 71, 40, 1, 0);
    n63_city(3, 73, 7, 2, 0);                   /* foreign, known size 0: no name */
    n63_city(4, 74, 8, 1, 0);
    put_known(74, 8, 0);                        /* the city bit not known: no name */
    n63_city(5, 72, 49, 1, 0);                  /* below the walk's rows */
    n63_city(6, 60, 20, 1, 0);                  /* not in the walk's columns (70 .. 99) */
    pmap_src_snap(&g_src, &g_sn);
    n = pmap_names_scan(&g_src, 70, 3, 100, 49, 5, 7, all);
    CHECK(n == 3 && all[0].ci == 2 && all[1].ci == 0 && all[2].ci == 1 && all[0].x == 32 * 1 - 5 &&
              all[0].y == 32 * 37 - 7 && all[1].x == 32 * 5 - 5 && all[1].y == 32 * 2 - 7 &&
              all[2].x == 32 * 12 - 5 && all[2].y == 32 * 7 - 7,
          "names: the walk column by column from the left, across the date line (%d: %d %d %d)", n, all[0].ci,
          all[1].ci, all[2].ci);
    n = pmap_names_scan(&g_src, 70, -2, 100, 60, 0, 0, all);
    CHECK(n == 4 && all[1].ci == 5 && all[2].ci == 0 && all[2].y == 32 * (5 + 2),
          "names: the rows clamped to the map, the pixel origin at the unclamped top (FORUM-67) (%d)", n);
    n = pmap_names_scan(&g_src, 0, 0, 80, 50, 0, 0, all);
    CHECK(n == 5 && all[0].ci == 1 && all[1].ci == 6 && all[4].ci == 0, "names: the whole world from column 0 (%d)", n);
    n = pmap_names_scan(&g_src, 70, 0, 152, 50, 0, 0, all);
    CHECK(n == 5 && all[0].ci == 2 && all[4].ci == 6 && all[4].x == 32 * 70,
          "names: a walk wider than the world names each city once, at its first column (%d)", n);
    g_sn.draw_mode = 1;
    pmap_src_snap(&g_src, &g_sn);
    CHECK(pmap_names_scan(&g_src, 0, 0, 80, 50, 0, 0, all) == 0, "names: none in another map draw mode");
    /* 40 cities in one walk: the core's list holds the first 32, the extra names are the other 8 in order */
    snap_reset(2);
    g_sn.human = 1;
    for (i = 0; i < 40; i++) {
        n63_city(127 - i, 2 * i, (7 * i) % 50, 1, 0);
    }
    pmap_src_snap(&g_src, &g_sn);
    n = pmap_names_scan(&g_src, 0, 0, 80, 50, 3, 4, all);
    ok = n == 40;
    for (i = 0; i < n; i++) {
        ok = ok && all[i].ci == 127 - i && all[i].x == 64 * i - 3 && all[i].y == 32 * ((7 * i) % 50) - 4;
    }
    CHECK(ok, "names: 40 cities walked (%d)", n);
    for (i = 0; i < 32; i++) {
        ids[i] = all[i].ci;
        xs[i] = all[i].x;
        ys[i] = all[i].y;
    }
    m = pmap_names_extra(all, n, 32, ids, xs, ys, ex);
    ok = m == 8;
    for (i = 0; i < m; i++) {
        ok = ok && ex[i].ci == all[32 + i].ci && ex[i].x == all[32 + i].x && ex[i].y == all[32 + i].y;
    }
    CHECK(ok, "names: the cities after the core's 32 are the extra names (%d)", m);
    CHECK(pmap_names_extra(all, n, 31, ids, xs, ys, ex) == 0 && pmap_names_extra(all, 32, 32, ids, xs, ys, ex) == 0,
          "names: no extra name while the core's list is not full, or holds the whole walk");
    xs[5] = (int16_t)(xs[5] + 32);
    CHECK(pmap_names_extra(all, n, 32, ids, xs, ys, ex) == 0, "names: a core list of another view: no extra names");
    xs[5] = (int16_t)(xs[5] - 32);
    ids[9] = -1;                                /* FindCityAt's -1 in the core's list (findings U1) */
    m = pmap_names_extra(all, n, 32, ids, xs, ys, ex);
    CHECK(m == 9 && ex[0].ci == all[9].ci && ex[1].ci == all[32].ci,
          "names: a core entry without a city leaves that walk's city to the extra names (%d)", m);
    ids[9] = all[9].ci;
    /* the state: the walk taken at the collect, the extra names for the core's list as it is */
    memset(core, 0, sizeof core);
    core[0] = 32u;
    for (i = 0; i < 32; i++) {
        core[4 + 2 * i] = (uint8_t)(ids[i] & 0xFF);
        core[5 + 2 * i] = (uint8_t)((uint16_t)ids[i] >> 8);
        core[0x44 + 2 * i] = (uint8_t)(ys[i] & 0xFF);
        core[0x45 + 2 * i] = (uint8_t)((uint16_t)ys[i] >> 8);
        core[0x84 + 2 * i] = (uint8_t)(xs[i] & 0xFF);
        core[0x85 + 2 * i] = (uint8_t)((uint16_t)xs[i] >> 8);
    }
    pmap_names_reset();
    cur = pmap_names_cur(core, &m);
    CHECK(m == 0 && cur != NULL, "names: no extra names before a collect");
    pmap_names_collect(&g_src, 0, 0, 80, 50, 3, 4);
    cur = pmap_names_cur(core, &m);
    CHECK(m == 8 && cur[0].ci == all[32].ci && cur[7].ci == all[39].ci && pmap_names_diag()->collects == 1u,
          "names: the extra names of the collected walk (%d)", m);
    core[0] = 31u;
    (void)pmap_names_cur(core, &m);
    CHECK(m == 0, "names: none once the core's list is shorter");
    core[0] = 32u;
    pmap_names_collect(&g_src, 0, 0, 64, 50, 3, 4);     /* columns 0 .. 63: 32 cities, all in the core's list */
    (void)pmap_names_cur(core, &m);
    CHECK(m == 0 && !pmap_names_owns(10, 10) && !pmap_names_shown(all[35].ci),
          "names: a walk of 32 cities has no extra names, nothing is shown or owned");
    pmap_names_reset();
    snap_reset(2);
}
/* ---- end of FORUM-63 ---- */
/* ---- unit ZF (docs/ext-ZF-record.md): the levels -7..+7 and the area-weighted put ---- */
static uint32_t zf_win_px(int64_t x, int64_t y)
{
    return pmap_g.pal[sh_px(x, y)];
}

/* the layer's pixels (core: those whose world pixels all lie in the core's view) against the average of px over each
 * host pixel's area, computed here in floating point: the count more than 1 off in a channel */
static int64_t zf_area_diff(uint32_t (*px)(int64_t, int64_t), int core, int64_t *seen)
{
    const PmapGeo *g = &pmap_g.geo;
    int64_t bad = 0;
    int32_t hx;
    int32_t hy;
    *seen = 0;
    for (hy = pmap_g.box.t; hy < pmap_g.box.b; hy++) {
        double y0 = (double)g->yo + (double)(hy - g->rc.t) * (double)g->ny / (double)g->dy;
        double y1 = y0 + (double)g->ny / (double)g->dy;
        for (hx = pmap_g.box.l; hx < pmap_g.box.r; hx++) {
            double x0 = (double)g->xo + (double)(hx - g->rc.l) * (double)g->nx / (double)g->dx;
            double x1 = x0 + (double)g->nx / (double)g->dx;
            double c[3] = {0.0, 0.0, 0.0};
            uint32_t v = g_vbuf[(size_t)hy * (size_t)g_cw + (size_t)hx];
            int64_t x;
            int64_t y;
            int i;
            if (core && (x0 < pmap_g.view.xv || y0 < pmap_g.view.yv || x1 > pmap_g.view.xv + MCW ||
                         y1 > pmap_g.view.yv + MCH)) {
                continue;
            }
            for (y = (int64_t)floor(y0 + 1e-7); (double)y < y1 - 1e-7; y++) {
                double h = ((double)y + 1.0 < y1 ? (double)y + 1.0 : y1) - ((double)y > y0 ? (double)y : y0);
                for (x = (int64_t)floor(x0 + 1e-7); (double)x < x1 - 1e-7; x++) {
                    double w = ((double)x + 1.0 < x1 ? (double)x + 1.0 : x1) - ((double)x > x0 ? (double)x : x0);
                    uint32_t p = px(x, y);
                    for (i = 0; i < 3; i++) {
                        c[i] += w * h * (double)((p >> (8 * i)) & 0xFFu);
                    }
                }
            }
            (*seen)++;
            for (i = 0; i < 3; i++) {
                double e = c[i] / ((x1 - x0) * (y1 - y0)) - (double)((v >> (8 * i)) & 0xFFu);
                if (e > 1.0 || e < -1.0) {
                    bad++;
                    break;
                }
            }
        }
    }
    return bad;
}

static void zf_levels(void)
{
    PmapMap m = map_of(MCX, MCY, MCW, MCH);
    PmapView v = view_of(1600, 512, MCW, MCH);
    const PmapGeo *g = &pmap_g.geo;
    int32_t p;
    int32_t q;
    int32_t lp = 0;
    int32_t lq = 1;
    int ok = 1;
    int l;
    int32_t k;
    for (l = PMAP_ZOOM_OUT; l <= PMAP_ZOOM_IN; l++) {
        pmap_zoom_ratio(l, &p, &q);
        ok = ok && 32 % q == 0 && p * lq > lp * q && (l == PMAP_ZOOM_OUT || 100 * p * lq <= 114 * lp * q);
        lp = p;
        lq = q;
    }
    CHECK(ok, "ZF: each level larger than the one before, by 14 per cent at most, a map square whole pixels");
    pmap_zoom_ratio(PMAP_ZOOM_OUT, &p, &q);
    ok = 2 * p == q;
    pmap_zoom_ratio(PMAP_ZOOM_3_4, &p, &q);
    ok = ok && 4 * p == 3 * q;
    pmap_zoom_ratio(0, &p, &q);
    ok = ok && p == q;
    pmap_zoom_ratio(PMAP_ZOOM_3_2, &p, &q);
    ok = ok && 2 * p == 3 * q;
    pmap_zoom_ratio(PMAP_ZOOM_IN, &p, &q);
    CHECK(ok && p == 2 * q, "ZF: the sizes of the earlier builds are levels: 1/2, 3/4, 1, 3/2, 2");
    for (k = 1; k <= 3; k++) {
        for (l = PMAP_ZOOM_OUT; l <= PMAP_ZOOM_IN; l++) {
            const char *why = "";
            uint64_t sh = 0;
            int64_t d = 0;
            int64_t seen = 0;
            size_t n;
            uint32_t *a;
            uint32_t *s;
            int32_t w = 0;
            int32_t h = 0;
            uint32_t keep;
            if (l == 0) {
                continue;
            }
            setup(640 * k, 480 * k, PRESENT_INTEGER, PRESENT_NEAREST, &m, &v);
            sh_pal();
            sh_fill();
            pmap_zoom_ratio(l, &p, &q);
            CHECK(pmap_request_zoom(l, 0, 0, 0, &why) == 0 && overlay() && pmap_level() == l &&
                      g->nx * p * k == g->dx * q && g->mix == (p * k % q != 0),
                  "ZF k %d level %+d: %d / %d of the frame's scale (%s)", (int)k, l, (int)p, (int)q, why);
            d = zf_area_diff(zf_win_px, 1, &seen);
            CHECK(d == 0 && seen > 10000, "ZF k %d level %+d: %lld of %lld pixels are not their area's average", (int)k,
                  l, (long long)d, (long long)seen);
            s = sample_copy(PRESENT_PROFILE_WINDOWS, &w, &h);
            CHECK(s != NULL && view_vs(s) == 0, "ZF k %d level %+d: the put is the layer's sample", (int)k, l);
            free(s);
            /* a palette step narrowed = whole */
            n = (size_t)g_cw * (size_t)g_ch;
            a = (uint32_t *)malloc(n * sizeof(uint32_t));
            if (a == NULL) {
                return;
            }
            keep = pmap_g.pal[9];
            pmap_g.pal[9] ^= 0x00FF00u;
            pmap_layer_damage_all(1);
            (void)overlay();
            memcpy(a, g_vbuf, n * sizeof(uint32_t));
            pmap_layer_damage_all(0);
            (void)overlay();
            d = picture_diff(a);
            CHECK(d == 0, "ZF k %d level %+d: a palette step as rendered whole (%lld differ)", (int)k, l, (long long)d);
            pmap_g.pal[9] = keep;
            pmap_layer_damage_all(1);
            (void)overlay();
            /* M changed under a kept picture: only the damaged rows, and no other pixel, follow */
            CHECK((l < 0 ? wrap_step(1600 + 64, 512 + 32, &sh, &d) : sh_step(1600 + 64, 512 + 32, &sh, &d)) && d == 0,
                  "ZF k %d level %+d: a view move as rendered whole (%lld differ, %llu shifts)", (int)k, l,
                  (long long)d, (unsigned long long)sh);
            CHECK(l < 0 || sh == 1u, "ZF k %d level %+d: the move shifted the picture (%llu)", (int)k, l,
                  (unsigned long long)sh);
            /* a changed block of M, damaged in world pixels: as rendered whole */
            {
                int32_t x;
                int32_t y;
                for (y = 131; y < 144; y++) {
                    for (x = 203; x < 220; x++) {
                        pmap_g.m[(size_t)y * (size_t)pmap_g.mw + (size_t)x] ^= 0x55u;
                    }
                }
                pmap_layer_damage_world(pmap_g.view.xv + 203, pmap_g.view.yv + 131, pmap_g.view.xv + 220,
                                        pmap_g.view.yv + 144);
                (void)overlay();
                memcpy(a, g_vbuf, n * sizeof(uint32_t));
                pmap_layer_damage_all(0);
                (void)overlay();
                d = picture_diff(a);
                CHECK(d == 0, "ZF k %d level %+d: a changed block as rendered whole (%lld differ)", (int)k, l,
                      (long long)d);
            }
            /* M not complete: the picture is put again from what is kept, never from M */
            memcpy(a, g_vbuf, n * sizeof(uint32_t));
            pmap_test_m_open(1);
            memset(pmap_g.m, 0, (size_t)pmap_g.mw * (size_t)pmap_g.mh);
            pmap_layer_damage_all(0);
            overlay_in();
            {
                int32_t x;
                int32_t y;
                d = 0;
                for (y = pmap_g.box.t; y < pmap_g.box.b; y++) {
                    for (x = pmap_g.box.l; x < pmap_g.box.r; x++) {
                        d += g_vbuf[(size_t)y * (size_t)g_cw + (size_t)x] != a[(size_t)y * (size_t)g_cw + (size_t)x];
                    }
                }
            }
            CHECK(d == 0, "ZF k %d level %+d: M not complete: the picture kept (%lld differ)", (int)k, l, (long long)d);
            pmap_test_m_open(0);
            free(a);
        }
    }
}
#endif /* CIV_OBSERVER */

int main(int argc, char **argv)
{
    (void)argv;
    if (argc < 3) {
        fprintf(stderr, "usage: test_map <gamedata> <outdir>\n");
        return 2;
    }
#if CIV_OBSERVER
    geometry();
    anchors();
    view_changes();                 /* extension MZ */
    mzi_centring();                 /* extension MZI */
    world_map_rect();               /* extension MZW */
    limits();
    input();
    translation();
    wheel();
    rules();
    sea_roads();                    /* F360 */
    model();
    dos_rules();                    /* extension D6c */
    dos_layer();                    /* extension D6d */
    mzs_sources();                  /* extension MZS */
    m34_words();                    /* MODERN-34 */
    m46_own();                      /* MODERN-46 */
    wl_clip();                      /* DEF-2 */
    layer_shift();                  /* MODERN-42 */
    layer_hold();                   /* MODERN-43 */
    palette_step();                 /* MODERN-43 */
    layer_complete();               /* MODERN-44 */
    layer_wrap();                   /* MODERN-44 */
    layer_clip();                   /* MODERN-45 */
    names_rule();                   /* FORUM-63 */
    zf_levels();                    /* unit ZF */
    costs();
    present_reset();
    pmap_reset();
    free(g_vbuf);
    g_vbuf = NULL;
#else
    {
        /* draft D 1, 13: the CIV_OBSERVER 0 build has no layer and refuses every level */
        const char *why = "";
        CHECK(pmap_request_zoom(lv(2), 0, 0, 0, &why) == -1 && strstr(why, "CIV_OBSERVER 0") != NULL &&
                  pmap_request_zoom(lv(-2), 0, 0, 0, &why) == -1 && pmap_level() == 0 && !pmap_active() &&
                  !pmap_hit(10, 10) && !pmap_pending() && pmap_in_refused(),
              "CIV_OBSERVER 0: the zoom refused (%s)", why);
    }
#endif
    printf("test_map: %s (%d checks, %d failures)\n", g_fail ? "FAIL" : "PASS", g_checks, g_fail);
    return g_fail ? 1 : 0;
}
