/*
 * test_wl.c - the windowless play mode (extension WL; present/wl.h; docs/ext-WL-record.md).  Synthetic scenes (the
 * civ64 start-up layout at 640x480 of FIDELITY F103 as w16 draws it: map window 165,0..640,480, client 168,40..621,461,
 * menu bar 168,22..637,40; World Map 0,0..166,127, client 3,22..163,124; Status 0,126..166,458, client 3,148..163,455)
 * and hand-written frames, never original data:
 *  - the arrangement: the column left or right, its order, a hidden or iconic window, no column, no map window, the
 *    canvas's size, the bar wider than the client;
 *  - the floats: the anchor by the centre, the clamp, the pause for a float larger than the canvas;
 *  - the composition: every canvas pixel against an independent model of the definition (pieces' visible parts,
 *    floats over them, black elsewhere), the damage through the pieces and floats, a new arrangement composed whole,
 *    pwl_check;
 *  - the inverse map: pieces, floats, black parts and gaps (0, the nearest piece), a latched part;
 *  - the facade (present.h): the canvas shown and laid out, present_view_point through it, the option off again,
 *    the game screen independent of the option (P0), the canvas only for frames of the scene's size;
 *  - under CIV_OBSERVER 0 the option is refused;
 *  - extension D7g3: a DOS re-skin float (PwlScene.flbox) over two pieces is shown once, by the float: the piece it
 *    is not moved with leaves its part black (no second box; the science advisor's recommendation, D7g2-9);
 *  - extension WL2: the bar piece at the canvas's top left across its width (its last column repeated), the column
 *    and M below it, menu popups with the bar (flbar), S grown to the canvas's bottom (its band repeated into the
 *    inserted rows, the rows below the cut and their floats moved down, the cut above a float over the band).
 *  - extension WL5: the menu image from synthetic PNG files' bytes (refused files keep WL4's tile; an accepted one
 *    is the popups' background at 4 file pixels a game pixel; forgotten, the tile again).
 *  - extension WL6: a popup's disabled item text a checker of two dark grays on the tile and the image; highlighted,
 *    the bar, the shadow and without the skin unchanged.
 *  - extension CUR1: the cursor choice over the menu areas (present_menu_at): the menu bar and an open popup give the
 *    torch, the map and the World Map not, windowed and on the windowless canvas (its bar piece with its filled
 *    width, the popup float, the pieces), also while a press that started on the World Map is latched (a captured
 *    drag: the game still gets the drag's points as before); the torch kept, the areas' generation.
 *  - PARITY-WM (NW-09c's rule on the canvas): a Status client narrower than the World Map's (157 of 160 after the
 *    core's own track limit; 157 of 162 with a civ.prf of another frame width) is shown as wide as the World Map's:
 *    centred, its first and last column repeated in the added columns, points there its first or last column, their
 *    damage, a covered part and a re-skin box black there too, the tool rectangles equal in width; the World Map
 *    never widened, a narrower or hidden World Map leaves the Status piece alone, the canvas and M unchanged.
 *
 * Usage: test_wl <gamedata> <outdir>   (neither is read)
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../platform/w16/vm.h"
#include "../present/frame.h"
#include "../present/input.h"
#include "../present/present.h"
#include "../present/profile.h"
#include "../present/scale.h"
#include "../present/wl.h"
#include "../res/zip.h"
#include "headless/host_headless.h"

static int g_checks;
static int g_fail;

#define CHECK(c, ...)                                                                              \
    do {                                                                                           \
        g_checks++;                                                                                \
        if (!(c)) {                                                                                \
            g_fail++;                                                                              \
            printf("FAIL: ");                                                                      \
            printf(__VA_ARGS__);                                                                   \
            printf("\n");                                                                          \
        }                                                                                          \
    } while (0)

static PresentRect R(int32_t l, int32_t t, int32_t r, int32_t b)
{
    PresentRect o;
    o.l = l;
    o.t = t;
    o.r = r;
    o.b = b;
    return o;
}

static void win(PwlWin *w, PresentRect wr, PresentRect cr)
{
    memset(w, 0, sizeof *w);
    w->ok = 1u;
    w->hwnd = 1u;
    w->wr = wr;
    w->cr = cr;
    w->nvis = 1;
    w->vis[0] = cr;
}

/* the civ64 start-up layout at 640x480 */
static void scene_default(PwlScene *s)
{
    memset(s, 0, sizeof *s);
    s->fw = 640;
    s->fh = 480;
    win(&s->win[PWL_M], R(165, 0, 640, 480), R(168, 40, 621, 461));
    win(&s->win[PWL_W], R(0, 0, 166, 127), R(3, 22, 163, 124));
    win(&s->win[PWL_S], R(0, 126, 166, 458), R(3, 148, 163, 455));
    s->win[PWL_W].hwnd = 2u;
    s->win[PWL_S].hwnd = 3u;
    s->bar = R(168, 22, 637, 40);
    s->nbarvis = 1;
    s->barvis[0] = s->bar;
}

static void add_float(PwlScene *s, PresentRect r)
{
    s->fl[s->nfloat] = r;
    s->fla[s->nfloat] = r;
    s->nfloat++;
}

static void arrangement(void)
{
    PwlScene s;
    PwlArr a;
    scene_default(&s);
    pwl_arrange(&s, &a);
    CHECK(a.active && !a.paused && a.left, "default: active, column at the left");
    CHECK(a.cw == 160 + 453 && a.ch == 439, "default canvas 613x439 (%dx%d)", (int)a.cw, (int)a.ch);
    CHECK(a.p[PWL_M].on && a.p[PWL_M].src.l == 168 && a.p[PWL_M].src.t == 40 && a.p[PWL_M].src.r == 621 &&
              a.p[PWL_M].src.b == 461 && a.p[PWL_M].dx == -8 && a.p[PWL_M].dy == -22,
          "default M: the client, at (160, 18) below the bar");
    CHECK(a.p[PWL_B].on && a.p[PWL_B].src.l == 168 && a.p[PWL_B].src.t == 22 && a.p[PWL_B].src.r == 637 &&
              a.p[PWL_B].src.b == 40 && a.p[PWL_B].dx == -168 && a.p[PWL_B].dy == -22,
          "default B: the bar at the canvas's top left (0, 0)");
    CHECK(a.p[PWL_W].dx == -3 && a.p[PWL_W].dy == 18 - 22, "default W at (0, 18), below the bar");
    CHECK(a.p[PWL_S].dx == -3 && a.p[PWL_S].dy == 18 + 102 - 148, "default S at (0, 120), abutting W");
    CHECK(a.s_ext == 439 - (455 - 28) && a.s_cut == 455 - PWL_FOOT, "default S grown by %d rows at its cut %d",
          (int)a.s_ext, (int)a.s_cut);
    /* the bar no wider than the client: M at the client's width */
    s.bar = R(168, 22, 600, 40);
    s.barvis[0] = s.bar;
    pwl_arrange(&s, &a);
    CHECK(a.cw == 160 + 453, "a bar inside the client's width keeps M at the client's width");
    /* the column at the right of the map window */
    memset(&s, 0, sizeof s);
    s.fw = 640;
    s.fh = 480;
    win(&s.win[PWL_M], R(0, 0, 475, 480), R(3, 40, 456, 461));
    win(&s.win[PWL_W], R(474, 0, 640, 127), R(477, 22, 637, 124));
    win(&s.win[PWL_S], R(474, 126, 640, 458), R(477, 148, 637, 455));
    s.bar = R(3, 22, 472, 40);
    s.nbarvis = -1;
    pwl_arrange(&s, &a);
    CHECK(a.active && !a.left && a.p[PWL_M].dx == -3 && a.p[PWL_M].dy == -22, "column right: M at (0, 18)");
    CHECK(a.p[PWL_W].dx == 453 - 477 && a.p[PWL_W].dy == 18 - 22, "column right: W at (453, 18)");
    CHECK(a.p[PWL_B].dx == -3 && a.p[PWL_B].dy == -22, "column right: the bar still at the top left");
    /* Status above the World Map: Status first */
    s.win[PWL_W].wr = R(474, 300, 640, 427);
    s.win[PWL_W].cr = R(477, 322, 637, 424);
    s.win[PWL_S].wr = R(474, 0, 640, 300);
    s.win[PWL_S].cr = R(477, 22, 637, 297);
    pwl_arrange(&s, &a);
    CHECK(a.p[PWL_S].dy == 18 - 22 && a.p[PWL_W].dy == 18 + (297 - 22) - 322 && a.s_ext == 0,
          "order by the windows' tops: S, then W (S not last: not grown)");
    /* a hidden World Map, then no column, then no map window */
    scene_default(&s);
    s.win[PWL_W].ok = 0u;
    pwl_arrange(&s, &a);
    CHECK(!a.p[PWL_W].on && a.p[PWL_S].on && a.p[PWL_S].dy == 18 - 148 && a.ch == 439 && a.s_ext == 439 - 325,
          "hidden W: S below the bar, grown to the bottom");
    s.win[PWL_S].ok = 0u;
    pwl_arrange(&s, &a);
    CHECK(a.active && a.cw == 469 && a.ch == 439 && a.p[PWL_M].dx == -168,
          "no column: the canvas is M below the bar, the bar's width");
    s.win[PWL_M].ok = 0u;
    pwl_arrange(&s, &a);
    CHECK(!a.active && a.cw == 0, "no map window (or iconic): inactive");
}

/* DISPLAY-69 (F359 amended): the map window's left edge for windowless 1:1: its client right of the column's windows */
static void map_left(void)
{
    PwlScene s;
    PwlArr a;
    int32_t l;
    scene_default(&s);
    pwl_arrange(&s, &a);
    l = pwl_map_left_of(&s, &a);
    CHECK(l == 165, "map left: on the column's right frame, as the default layout (165, got %d)", (int)l);
    /* F359's placement: the map window at 157, its client at the column's client width (160), under the right frames */
    win(&s.win[PWL_M], R(157, 0, 640, 480), R(160, 40, 621, 461));
    s.bar = R(160, 22, 637, 40);
    s.barvis[0] = s.bar;
    pwl_arrange(&s, &a);
    l = pwl_map_left_of(&s, &a);
    CHECK(a.p[PWL_M].dx == 0 && l == 165, "map left: from F359's 157 the rule asks 165 (dx %d, got %d)",
          (int)a.p[PWL_M].dx, (int)l);
    /* a hidden World Map beside a 163-wide Status: Status's right frame */
    scene_default(&s);
    s.win[PWL_W].ok = 0u;
    s.win[PWL_S].wr = R(0, 126, 163, 458);
    s.win[PWL_S].cr = R(3, 148, 160, 455);
    s.win[PWL_S].vis[0] = s.win[PWL_S].cr;
    pwl_arrange(&s, &a);
    l = pwl_map_left_of(&s, &a);
    CHECK(l == 162, "map left: World Map hidden, Status 163 wide (162, got %d)", (int)l);
    /* the column moved right of the screen's left edge: its windows' right edges */
    scene_default(&s);
    s.win[PWL_W].wr = R(50, 0, 216, 127);
    s.win[PWL_W].cr = R(53, 22, 213, 124);
    s.win[PWL_W].vis[0] = s.win[PWL_W].cr;
    s.win[PWL_S].wr = R(50, 126, 216, 458);
    s.win[PWL_S].cr = R(53, 148, 213, 455);
    s.win[PWL_S].vis[0] = s.win[PWL_S].cr;
    pwl_arrange(&s, &a);
    l = pwl_map_left_of(&s, &a);
    CHECK(a.left && l == 215, "map left: a column at x 50 (215, got %d)", (int)l);
    /* the column at the right, and no column: 0 (unchanged) */
    memset(&s, 0, sizeof s);
    s.fw = 640;
    s.fh = 480;
    win(&s.win[PWL_M], R(0, 0, 475, 480), R(3, 40, 456, 461));
    win(&s.win[PWL_W], R(474, 0, 640, 127), R(477, 22, 637, 124));
    win(&s.win[PWL_S], R(474, 126, 640, 458), R(477, 148, 637, 455));
    s.bar = R(3, 22, 472, 40);
    s.nbarvis = -1;
    pwl_arrange(&s, &a);
    l = pwl_map_left_of(&s, &a);
    CHECK(!a.left && l == 0, "map left: column at the right: 0 (got %d)", (int)l);
    scene_default(&s);
    s.win[PWL_W].ok = 0u;
    s.win[PWL_S].ok = 0u;
    pwl_arrange(&s, &a);
    l = pwl_map_left_of(&s, &a);
    CHECK(a.active && l == 0, "map left: no column: 0 (got %d)", (int)l);
    s.win[PWL_M].ok = 0u;
    pwl_arrange(&s, &a);
    CHECK(pwl_map_left_of(&s, &a) == 0, "map left: no arrangement: 0");
}

static void floats(void)
{
    PwlScene s;
    PwlArr a;
    scene_default(&s);
    add_float(&s, R(170, 140, 470, 340));      /* centred on the screen: M */
    add_float(&s, R(20, 200, 150, 260));       /* over Status: S */
    add_float(&s, R(400, 400, 640, 480));      /* at the bottom right: clamped */
    pwl_arrange(&s, &a);
    CHECK(a.nfloat == 3 && !a.paused, "three floats");
    CHECK(a.f[0].anchor == PWL_M && a.f[0].dx == -8 && a.f[0].dy == -22, "a centred dialog moves with M");
    CHECK(a.f[1].anchor == PWL_S && a.f[1].dx == -3 && a.f[1].dy == -28, "a dialog over Status moves with S");
    CHECK(a.f[2].dx == 613 - 640 && a.f[2].dy == 439 - 480, "clamped inside the canvas (%d, %d)", (int)a.f[2].dx,
          (int)a.f[2].dy);
    add_float(&s, R(0, 0, 640, 470));          /* wider than the canvas */
    pwl_arrange(&s, &a);
    CHECK(a.paused, "a float larger than the canvas pauses");
}

/* an independent model of a canvas pixel (BRIEF-wl.md 4, 5): the topmost float, else the piece whose canvas rectangle
 * holds it, showing the frame where the piece's visible parts are, black elsewhere */
static uint32_t model(const PwlScene *s, const PwlArr *a, const PresentFrame *src, int32_t x, int32_t y)
{
    int i;
    int k;
    for (i = a->nfloat - 1; i >= 0; i--) {
        const PwlFloat *f = &a->f[i];
        int32_t fx = x - f->dx;
        int32_t fy = y - f->dy;
        if (fx >= f->src.l && fx < f->src.r && fy >= f->src.t && fy < f->src.b) {
            return src->px[(size_t)fy * (size_t)src->w + (size_t)fx];
        }
    }
    for (k = 0; k < PWL_PIECES + 1; k++) {      /* extension WL2: + the bar piece B */
        const PwlPiece *p = &a->p[k];
        int32_t fx = x - p->dx;
        int32_t fy = y - p->dy;
        int32_t ddy = p->dy;
        int32_t top = p->src.t + p->dy;
        int32_t bot = p->src.b + p->dy + (k == PWL_S ? a->s_ext : 0);
        int32_t lft = k == PWL_B ? 0 : p->src.l + p->dx - (k == PWL_S ? a->s_xl : 0);   /* PARITY-WM: S's added */
        int32_t rgt = k == PWL_B ? a->cw : p->src.r + p->dx + (k == PWL_S ? a->s_xr : 0);   /* columns */
        int fill = 0;
        const PresentRect *vr = k == PWL_B ? s->barvis : s->win[k].vis;
        int nv = k == PWL_B ? s->nbarvis : s->win[k].nvis;
        if (!p->on || x < lft || x >= rgt || y < top || y >= bot) {
            continue;
        }
        if (k == PWL_S && a->s_ext > 0 && fy >= a->s_cut) {
            if (fy - a->s_ext >= a->s_cut) {
                fy -= a->s_ext;                   /* below the inserted rows */
            } else {
                fy = a->s_cut - PWL_BAND + (fy - a->s_cut) % PWL_BAND;   /* the band repeated */
            }
            ddy = y - fy;
        }
        if (k == PWL_B && fx >= p->src.r) {
            fx = p->src.r - 1;                    /* the bar's fill: its last column */
            fill = 1;
        }
        if (k == PWL_S) {                         /* PARITY-WM: the added columns show its first or last column */
            fx = fx < p->src.l ? p->src.l : (fx >= p->src.r ? p->src.r - 1 : fx);
        }
        for (i = 0; i < a->nfloat && !fill; i++) {   /* extension D7g3: a DOS re-skin moved otherwise: black */
            const PwlFloat *f = &a->f[i];
            if (f->box && (f->dx != p->dx || f->dy != ddy) && fx >= f->src.l && fx < f->src.r && fy >= f->src.t &&
                fy < f->src.b) {
                return 0u;
            }
        }
        for (i = 0; i < nv; i++) {
            if (fx >= vr[i].l && fx < vr[i].r && fy >= vr[i].t && fy < vr[i].b) {
                return src->px[(size_t)fy * (size_t)src->w + (size_t)fx];
            }
        }
        return 0u;
    }
    return 0u;
}

static int against_model(const PwlScene *s, const PresentFrame *src, const PresentFrame *cv)
{
    PwlArr a;
    int32_t x;
    int32_t y;
    int bad = 0;
    pwl_arrange(s, &a);
    if (cv->w != a.cw || cv->h != a.ch) {
        return -1;
    }
    for (y = 0; y < cv->h; y++) {
        for (x = 0; x < cv->w; x++) {
            bad += cv->px[(size_t)y * (size_t)cv->w + (size_t)x] != model(s, &a, src, x, y);
        }
    }
    return bad;
}

static void fill_src(PresentFrame *f, uint32_t salt)
{
    int32_t x;
    int32_t y;
    for (y = 0; y < f->h; y++) {
        for (x = 0; x < f->w; x++) {
            uint32_t v = ((uint32_t)x * 2654435761u) ^ ((uint32_t)y * 40503u) ^ salt;
            f->px[(size_t)y * (size_t)f->w + (size_t)x] = (v & 0x00FFFFFFu) | 0x00010101u;   /* never black */
        }
    }
}

static void composition(void)
{
    PwlScene s;
    PresentFrame src;
    PresentRect d;
    const PresentFrame *cv;
    int32_t fx = 0;
    int32_t fy = 0;
    int part = -9;
    present_reset();
    present_frame_init(&src, 640, 480);
    fill_src(&src, 7u);
    scene_default(&s);
    /* the Status client partly covered (a dialog anchored at M covers its right part) */
    add_float(&s, R(120, 200, 420, 300));
    s.win[PWL_S].nvis = 2;
    s.win[PWL_S].vis[0] = R(3, 148, 163, 200);
    s.win[PWL_S].vis[1] = R(3, 300, 163, 455);
    s.win[PWL_M].nvis = 2;
    s.win[PWL_M].vis[0] = R(168, 40, 621, 200);
    s.win[PWL_M].vis[1] = R(168, 300, 621, 461);
    s.win[PWL_M].vis[1].t = 300;
    CHECK(pwl_set(1) == 1, "the option on");
    pwl_test_scene(&s);
    pwl_read(PRESENT_PROFILE_WINDOWS);
    memset(&d, 0, sizeof d);
    cv = pwl_frame(&src, &d);
    CHECK(cv != &src && pwl_showing() && cv->w == 613 && cv->h == 439, "the canvas is the frame");
    CHECK(d.l == 0 && d.t == 0 && d.r == 613 && d.b == 439, "a new arrangement: the whole canvas damaged");
    CHECK(against_model(&s, &src, cv) == 0, "every canvas pixel as the definition");
    CHECK(pwl_check(cv) == 0u, "pwl_check: no mismatch");
    /* the covered Status part beside the dialog: the dialog's rows 200..300 in Status (dy -28) lie at canvas
     * 172..272, the dialog (dy -22, dx -8) at 112..412 x 178..278 */
    CHECK(cv->px[175 * 613 + 100] == 0u, "a covered Status part next to a float is black");
    CHECK(pwl_point(100, 175, -1, &fx, &fy, &part) == 0 && part == -1, "a black part maps to no part (0)");
    /* a changed pixel in M's client and one in W: their canvas damage */
    src.px[350 * 640 + 300] ^= 0x00FFFFFFu;
    d = R(300, 350, 301, 351);
    cv = pwl_frame(&src, &d);
    CHECK(d.l == 292 && d.t == 328 && d.r == 293 && d.b == 329, "M damage at (292, 328)");
    CHECK(cv->px[328 * 613 + 292] == src.px[350 * 640 + 300], "the changed pixel shown");
    src.px[30 * 640 + 10] ^= 0x00FFFFFFu;
    d = R(10, 30, 11, 31);
    cv = pwl_frame(&src, &d);
    CHECK(d.l == 7 && d.t == 26 && d.r == 8 && d.b == 27, "W damage at (7, 26)");
    /* a pixel under the float: its damage through the float (and the piece, where it shows) */
    src.px[250 * 640 + 300] ^= 0x00FFFFFFu;
    d = R(300, 250, 301, 251);
    cv = pwl_frame(&src, &d);
    CHECK(d.l <= 292 && d.r >= 293 && d.t <= 228 && d.b >= 229, "float damage at (292, 228)");
    CHECK(against_model(&s, &src, cv) == 0, "the canvas after the damage");
    /* the floats change: their footprints are composed */
    s.nfloat = 0;
    s.win[PWL_S].nvis = 1;
    s.win[PWL_S].vis[0] = s.win[PWL_S].cr;
    s.win[PWL_M].nvis = 1;
    s.win[PWL_M].vis[0] = s.win[PWL_M].cr;
    pwl_test_scene(&s);
    pwl_read(PRESENT_PROFILE_WINDOWS);
    CHECK(pwl_pending(), "a change of the floats is pending");
    memset(&d, 0, sizeof d);
    cv = pwl_frame(&src, &d);
    CHECK(!pwl_pending() && d.r > d.l, "composed where the floats were");
    CHECK(against_model(&s, &src, cv) == 0, "the canvas after the float went");
    /* the user's direction of 2026-10-18 about 06:20 UTC: no scroll bars in windowless play.  The map window's
     * vertical bar (621..637 x 40..461), horizontal bar (168..621 x 461..477) and their corner box are painted with a
     * colour fill_src never gives (green bit clear); no canvas pixel may carry it, and no canvas point maps there
     * (the bar's part above the vertical bar, 621..637 x 22..40, is the menu bar's and stays) */
    {
        const uint32_t sb = 0x00000001u;
        uint32_t seen = 0u;
        int32_t x;
        int32_t y;
        for (y = 40; y < 477; y++) {
            for (x = (y < 461 ? 621 : 168); x < 637; x++) {
                src.px[(size_t)y * 640u + (size_t)x] = sb;
            }
        }
        d = R(0, 0, 640, 480);
        cv = pwl_frame(&src, &d);
        for (y = 0; y < cv->h; y++) {
            for (x = 0; x < cv->w; x++) {
                int32_t px = 0;
                int32_t py = 0;
                int pp = -1;
                seen += cv->px[(size_t)y * (size_t)cv->w + (size_t)x] == sb ? 1u : 0u;
                if (pwl_point(x, y, -1, &px, &py, &pp) == 1 && ((px >= 621 && px < 637 && py >= 40) || py >= 461)) {
                    seen++;
                }
            }
        }
        CHECK(seen == 0u, "no scroll bar pixel on the canvas, no canvas point on a scroll bar (%u)", (unsigned)seen);
        CHECK(cv->w == 160 + 453, "the canvas ends at the client's right side (no strip where the bar was)");
        CHECK(against_model(&s, &src, cv) == 0, "the canvas with the scroll bars painted");
    }
    /* the play map moves by a World Map click and by a left click on the play map (the same 06:20 direction):
     * ext_wl.py's points, the World Map (83, 73) and the play map (190, 250), reach their windows' clients */
    CHECK(pwl_point(80, 69, -1, &fx, &fy, &part) == 1 && fx == 83 && fy == 73 && part == PWL_W,
          "a World Map click at canvas (80, 69) is the World Map's (83, 73)");
    CHECK(pwl_point(182, 228, -1, &fx, &fy, &part) == 1 && fx == 190 && fy == 250 && part == PWL_M,
          "a play-map left click at canvas (182, 228) is the map's (190, 250)");
    /* the inverse map */
    CHECK(pwl_point(5, 23, -1, &fx, &fy, &part) == 1 && fx == 8 && fy == 27 && part == PWL_W, "W point");
    CHECK(pwl_point(5, 5, -1, &fx, &fy, &part) == 1 && fx == 173 && fy == 27 && part == PWL_PART_BAR,
          "a bar point at the canvas's top left (%d, %d)", (int)fx, (int)fy);
    CHECK(pwl_point(600, 5, -1, &fx, &fy, &part) == 1 && fx == 636 && fy == 27 && part == PWL_PART_BAR,
          "the bar's fill maps to its last column (%d, %d)", (int)fx, (int)fy);
    CHECK(pwl_point(5, 30, PWL_PART_BAR, &fx, &fy, &part) == 1 && fx == 173 && fy == 52 && part == PWL_PART_BAR,
          "a latched bar press maps through the bar beyond it");
    CHECK(pwl_point(200, 100, -1, &fx, &fy, &part) == 1 && fx == 208 && fy == 122 && part == PWL_M, "M point");
    CHECK(pwl_point(10, 438, -1, &fx, &fy, &part) == 1 && fx == 13 && fy == 454 && part == PWL_S,
          "S reaches the canvas's bottom: its last row (%d, %d)", (int)fx, (int)fy);
    CHECK(pwl_point(10, 420, -1, &fx, &fy, &part) == 1 && fx == 13 && fy == 443 - PWL_BAND + 5 && part == PWL_S,
          "S's inserted rows show its band (%d, %d)", (int)fx, (int)fy);
    CHECK(pwl_point(620, 400, -1, &fx, &fy, &part) == 0, "beyond the canvas: 0");
    CHECK(pwl_point(100, 50, PWL_M, &fx, &fy, &part) == 1 && fx == 108 && fy == 72 && part == PWL_M,
          "a latched press maps through its part beyond it");
    /* a frame of another size (an N frame): the frame itself */
    {
        PresentFrame n;
        present_frame_init(&n, 320, 200);
        d = R(0, 0, 320, 200);
        CHECK(pwl_frame(&n, &d) == &n && !pwl_showing() && d.r == 320, "an N frame is shown as it is");
        present_frame_free(&n);
    }
    pwl_test_scene(NULL);
    (void)pwl_set(0);
    present_frame_free(&src);
    present_reset();
}

/* extension D7g3: the DOS graphics' re-skinned box drawn into the frame over the Status client and the map client
 * (the recommendation of D7g2-9's screenshot, beside the Status window's right edge): anchored at M by its centre, it
 * is shown once at M's translation; S's copy of its part is black, not a second box */
static void dos_box(void)
{
    PwlScene s;
    PresentFrame src;
    PresentRect d;
    const PresentFrame *cv;
    PwlArr a;
    int32_t x;
    int32_t y;
    uint32_t ghost = 0u;
    uint32_t shown = 0u;
    present_reset();
    present_frame_init(&src, 640, 480);
    fill_src(&src, 11u);
    scene_default(&s);
    add_float(&s, R(60, 400, 300, 450));
    s.flbox[0] = 1u;
    pwl_arrange(&s, &a);
    CHECK(a.nfloat == 1 && a.f[0].box == 1u && a.f[0].anchor == PWL_M, "the box float, anchored at M");
    CHECK(pwl_set(1) == 1, "the option on");
    pwl_test_scene(&s);
    pwl_read(PRESENT_PROFILE_DOS);
    memset(&d, 0, sizeof d);
    cv = pwl_frame(&src, &d);
    CHECK(cv != &src && pwl_showing(), "the canvas is the frame");
    /* the box's part over the Status client (60..163 x 400..450) at S's translation */
    for (y = 400; y < 450; y++) {
        for (x = 60; x < 163; x++) {
            int32_t cx = x + a.p[PWL_S].dx;
            int32_t cy = y + a.p[PWL_S].dy + (y >= a.s_cut ? a.s_ext : 0);   /* extension WL2: S's rows moved */
            int32_t mx = cx - a.f[0].dx;
            int32_t my = cy - a.f[0].dy;
            if (mx >= 60 && mx < 300 && my >= 400 && my < 450) {
                continue;                         /* the float itself lies here */
            }
            ghost += cv->px[(size_t)cy * (size_t)cv->w + (size_t)cx] != 0u ? 1u : 0u;
        }
    }
    for (y = 400; y < 450; y++) {
        for (x = 60; x < 300; x++) {
            shown += cv->px[(size_t)(y + a.f[0].dy) * (size_t)cv->w + (size_t)(x + a.f[0].dx)] ==
                             src.px[(size_t)y * 640u + (size_t)x] ? 1u : 0u;
        }
    }
    CHECK(ghost == 0u, "no second box: S's part of the box is black (%u pixels not)", (unsigned)ghost);
    CHECK(shown == 240u * 50u, "the box shown whole at the float's place (%u)", (unsigned)shown);
    CHECK(against_model(&s, &src, cv) == 0, "every canvas pixel as the definition");
    CHECK(pwl_check(cv) == 0u, "pwl_check: no mismatch");
    /* the box goes: S's part composed again from the frame */
    s.nfloat = 0;
    pwl_test_scene(&s);
    pwl_read(PRESENT_PROFILE_DOS);
    memset(&d, 0, sizeof d);
    cv = pwl_frame(&src, &d);
    CHECK(cv->px[(size_t)(420 + a.p[PWL_S].dy) * (size_t)cv->w + (size_t)(100 + a.p[PWL_S].dx)] ==
              src.px[420u * 640u + 100u], "the Status part shown again after the box went");
    CHECK(against_model(&s, &src, cv) == 0, "the canvas after the box went");
    pwl_test_scene(NULL);
    (void)pwl_set(0);
    present_frame_free(&src);
    present_reset();
}

/* extension WL2 (the user's direction of 2026-10-18 about 23:20 UTC): the bar across the top, a popup with it, S grown
 * to the canvas's bottom keeping its look (its band repeated, its foot and a float there moved down) */
/* DISPLAY-69 (N; wl.h PwlArr.bar_n): the menu bar at 2x in 1:1 Modern: the canvas makes room below the bar, a menu
 * popup stands at twice its 1:1 place (under its magnified title); a press latched on the bar maps a point over the
 * moved popup to the popup's frame point; a map point whose frame point lies under the popup's 1:1 place is moved
 * beside it */
static void bar69(void)
{
    PwlScene s;
    PwlArr a;
    PwlArr a1;
    int32_t fx = 0;
    int32_t fy = 0;
    int part = -1;
    int32_t cx;
    int32_t cy;
    present_reset();
    scene_default(&s);
    add_float(&s, R(300, 40, 420, 200));       /* a menu popup under the bar's middle */
    s.flbar[0] = 1u;
    pwl_arrange(&s, &a1);
    s.bar_n = 2;
    pwl_arrange(&s, &a);
    CHECK(a1.bar_n == 1 && a.bar_n == 2 && a.drop_n == 2, "DISPLAY-69 (N): the factors (%d, %d %d)", (int)a1.bar_n,
          (int)a.bar_n, (int)a.drop_n);
    CHECK(a.p[PWL_M].dy == a1.p[PWL_M].dy + 18 && a.ch == a1.ch + 18 && a.p[PWL_B].dy == a1.p[PWL_B].dy,
          "DISPLAY-69 (N): M and the canvas one bar height down (M dy %d, was %d; canvas %d, was %d)",
          (int)a.p[PWL_M].dy, (int)a1.p[PWL_M].dy, (int)a.ch, (int)a1.ch);
    CHECK(300 + a.f[0].dx == 2 * (300 + a1.f[0].dx) && 40 + a.f[0].dy == 36,
          "DISPLAY-69 (N): the popup at twice its 1:1 place (%d, %d; 1:1 %d, %d)", (int)(300 + a.f[0].dx),
          (int)(40 + a.f[0].dy), (int)(300 + a1.f[0].dx), (int)(40 + a1.f[0].dy));
    CHECK(pwl_set(1) == 1, "DISPLAY-69 (N): the option on");
    pwl_test_scene(&s);
    pwl_read(PRESENT_PROFILE_WINDOWS);
    cx = 300 + a.f[0].dx + 30;
    cy = 40 + a.f[0].dy + 60;
    CHECK(pwl_point(cx, cy, PWL_PART_BAR, &fx, &fy, &part) == 1 && fx == 330 && fy == 100 && part == PWL_PIECES,
          "DISPLAY-69 (N): a press latched on the bar, over the moved popup: its frame point (%d, %d, part %d)",
          (int)fx, (int)fy, part);
    cx = 415 + a.p[PWL_M].dx;
    cy = 195 + a.p[PWL_M].dy;
    (void)pwl_point(cx, cy, -1, &fx, &fy, &part);
    CHECK(!(fx >= 300 && fx < 420 && fy >= 40 && fy < 200),
          "DISPLAY-69 (N): a map point over the popup's 1:1 place, not the popup: beside it (%d, %d)", (int)fx,
          (int)fy);
    pwl_test_scene(NULL);
    (void)pwl_set(0);
    present_reset();
}

static void wl2(void)
{
    PwlScene s;
    PresentFrame src;
    PresentRect d;
    const PresentFrame *cv;
    PwlArr a;
    int32_t x;
    int32_t y;
    uint32_t bad = 0u;
    present_reset();
    present_frame_init(&src, 640, 480);
    fill_src(&src, 23u);
    scene_default(&s);
    add_float(&s, R(300, 40, 420, 200));       /* a menu popup under the bar's middle */
    s.flbar[0] = 1u;
    add_float(&s, R(3, 430, 163, 455));        /* a box on the Status client's bottom (D7g3's recommendation) */
    s.flbox[1] = 1u;
    pwl_arrange(&s, &a);
    CHECK(a.f[0].anchor == PWL_B && a.f[0].dx == -168 && a.f[0].dy == -22, "a popup moves with the bar");
    CHECK(a.f[1].anchor == PWL_S && a.s_ext == 12 && a.s_cut <= 430 && a.s_cut > 430 - 2 * 4 &&
              a.f[1].dy == -28 + 12, "the cut above the box (%d); the box moved down with S's foot (%d)", (int)a.s_cut,
          (int)a.f[1].dy);
    CHECK(pwl_set(1) == 1, "the option on");
    pwl_test_scene(&s);
    pwl_read(PRESENT_PROFILE_DOS);
    memset(&d, 0, sizeof d);
    cv = pwl_frame(&src, &d);
    CHECK(cv != &src && cv->w == 613 && cv->h == 439, "the canvas");
    /* the bar's rows: its pixels from (0, 0), then its last column to the canvas's right side */
    for (y = 0; y < 18; y++) {
        for (x = 0; x < 613; x++) {
            int32_t fx = x < 469 ? 168 + x : 636;
            if (x >= 300 - 168 && x < 420 - 168) {
                continue;                         /* the popup */
            }
            bad += cv->px[(size_t)y * 613u + (size_t)x] != src.px[(size_t)(y + 22) * 640u + (size_t)fx] ? 1u : 0u;
        }
    }
    CHECK(bad == 0u, "the bar across the top, filled by its last column (%u pixels off)", (unsigned)bad);
    /* S: its band repeated in the inserted rows, the box at the canvas's bottom */
    bad = 0u;
    for (y = a.s_cut - 28; y < a.s_cut - 28 + a.s_ext; y++) {
        int32_t fy = a.s_cut - PWL_BAND + (y - (a.s_cut - 28)) % PWL_BAND;
        for (x = 0; x < 160; x++) {
            bad += cv->px[(size_t)y * 613u + (size_t)x] != src.px[(size_t)fy * 640u + (size_t)(x + 3)] ? 1u : 0u;
        }
    }
    CHECK(bad == 0u, "S's inserted rows repeat its band (%u pixels off)", (unsigned)bad);
    CHECK(cv->px[438u * 613u + 10u] == src.px[454u * 640u + 13u], "S's last row at the canvas's bottom");
    CHECK(against_model(&s, &src, cv) == 0, "every canvas pixel as the definition");
    CHECK(pwl_check(cv) == 0u, "pwl_check: no mismatch");
    /* damage in the band: the inserted rows composed again */
    src.px[(size_t)(a.s_cut - 4) * 640u + 50u] ^= 0x00FFFFFFu;
    d = R(50, a.s_cut - 4, 51, a.s_cut - 3);
    cv = pwl_frame(&src, &d);
    CHECK(d.t <= a.s_cut - 28 && d.b >= a.s_cut - 28 + a.s_ext, "band damage reaches the inserted rows");
    CHECK(against_model(&s, &src, cv) == 0, "the canvas after the band's damage");
    pwl_test_scene(NULL);
    (void)pwl_set(0);
    present_frame_free(&src);
    present_reset();
}

static void facade(void)
{
    static uint8_t screen[640 * 480];
    static uint8_t rgb[768];
    static uint32_t view[1280 * 960];
    PwlScene s;
    int32_t lx = 0;
    int32_t ly = 0;
    int32_t gw0 = 0;
    int32_t gh0 = 0;
    int32_t gw1 = 0;
    int32_t gh1 = 0;
    int i;
    const PresentLayout *L;
    for (i = 0; i < 640 * 480; i++) {
        screen[i] = (uint8_t)((i * 31) ^ (i >> 9));
    }
    for (i = 0; i < 768; i++) {
        rgb[i] = (uint8_t)(i * 5 + 3);
    }
    present_reset();
    present_set_options(PRESENT_INTEGER, PRESENT_NEAREST, PRESENT_SQUARE);
    present_set_view(view, 1280, 960);
    (void)present_game_screen(2726, 1600, &gw0, &gh0);
    scene_default(&s);
    pwl_test_scene(&s);
    CHECK(present_set_windowless(1) == 1 && present_windowless(), "present_set_windowless(1)");
    present_core(screen, 640, 480, rgb, 0, 0, 640, 480);
    CHECK(present_windowless_showing() && present_shown_frame()->w == 613 && present_shown_frame()->h == 439,
          "the canvas shown after a core present");
    L = present_view_layout();
    CHECK(L != NULL && L->w == 613 && L->kx == 2 && L->ox == 27 && L->oy == 41, "the canvas laid out at 2x");
    CHECK(present_view_point(27 + 400, 41 + 200, &lx, &ly) == 1 && lx == 208 && ly == 122,
          "a host point to the map client's frame point (%d, %d)", (int)lx, (int)ly);
    CHECK(present_view_point(27 + 20, 41 + 900, &lx, &ly) == 0, "a host point below the canvas: not on a piece");
    (void)present_game_screen(2726, 1600, &gw1, &gh1);
    CHECK(gw0 == gw1 && gh0 == gh1, "the game screen does not depend on the option (P0)");
    CHECK(present_core_xrgb()->w == 640, "the Windows frame stays the virtual screen's");
    CHECK(present_set_windowless(0) == 1 && !present_windowless_showing() && present_shown_frame()->w == 640,
          "off: the frame again at once");
    pwl_test_scene(NULL);
    present_reset();
}

/* extension WL3: the start-up layout on a game screen grown by (dw, dh): the map window by its size (F110) */
static void scene_grown(PwlScene *s, int32_t dw, int32_t dh)
{
    scene_default(s);
    s->fw += dw;
    s->fh += dh;
    s->win[PWL_M].wr.r += dw;
    s->win[PWL_M].wr.b += dh;
    s->win[PWL_M].cr.r += dw;
    s->win[PWL_M].cr.b += dh;
    s->win[PWL_M].vis[0] = s->win[PWL_M].cr;
    s->bar.r += dw;
    s->barvis[0] = s->bar;
}

/* extension WL3 (the user's direction of 2026-10-19): the game screen that makes the canvas fill the view */
static void wl3_pure(void)
{
    PwlScene s;
    PwlArr a;
    int32_t gw = 0;
    int32_t gh = 0;
    scene_default(&s);
    pwl_arrange(&s, &a);
    CHECK(pwl_screen_of(&s, &a, 640, 480, &gw, &gh) == 1 && gw == 640 + 27 && gh == 480 + 41,
          "WL3: the screen grows by the chrome the canvas leaves out (%dx%d)", (int)gw, (int)gh);
    scene_grown(&s, 27, 41);
    pwl_arrange(&s, &a);
    CHECK(a.cw == 640 && a.ch == 480, "WL3: on the grown screen the canvas is the view's size (%dx%d)", (int)a.cw,
          (int)a.ch);
    CHECK(a.p[PWL_S].on && a.p[PWL_S].src.b + a.p[PWL_S].dy + a.s_ext == 480, "WL3: S still reaches the bottom");
    CHECK(pwl_screen_of(&s, &a, 640, 480, &gw, &gh) == 1 && gw == 667 && gh == 521, "WL3: a fixed point");
    CHECK(pwl_screen_of(&s, &a, 950, 661, &gw, &gh) == 1 && gw == 950 + 27 && gh == 661 + 41,
          "WL3: another view, the same chrome");
    /* the map window off the screen's right edge (it would not follow by its size): that side keeps the view's */
    scene_default(&s);
    s.win[PWL_M].wr.r = 600;
    pwl_arrange(&s, &a);
    CHECK(pwl_screen_of(&s, &a, 640, 480, &gw, &gh) == 1 && gw == 640 && gh == 521,
          "WL3: the map window inside the screen: the width the view's (%dx%d)", (int)gw, (int)gh);
    /* a column taller than the map client: the height the view's */
    scene_default(&s);
    s.win[PWL_M].cr.b = 300;
    s.win[PWL_M].vis[0] = s.win[PWL_M].cr;
    pwl_arrange(&s, &a);
    CHECK(pwl_screen_of(&s, &a, 640, 480, &gw, &gh) == 1 && gw == 667 && gh == 480,
          "WL3: the column the tallest piece: the height the view's (%dx%d)", (int)gw, (int)gh);
    memset(&a, 0, sizeof a);
    CHECK(pwl_screen_of(&s, &a, 640, 480, &gw, &gh) == 0, "WL3: no canvas, no screen");
}

#if CIV_OBSERVER
/* extension WL3: the facade: the following game screen grows while the option is on; the canvas fills the client */
static void wl3_facade(void)
{
    static uint8_t screen[667 * 521];
    static uint8_t rgb[768];
    static uint32_t view[1280 * 960];
    PwlScene s;
    int32_t gw = 0;
    int32_t gh = 0;
    int i;
    const PresentLayout *L;
    for (i = 0; i < 667 * 521; i++) {
        screen[i] = (uint8_t)((i * 29) ^ (i >> 8));
    }
    for (i = 0; i < 768; i++) {
        rgb[i] = (uint8_t)(i * 7 + 1);
    }
    present_reset();
    present_set_options(PRESENT_INTEGER, PRESENT_NEAREST, PRESENT_SQUARE);
    present_set_view(view, 1280, 960);
    (void)present_game_screen(2726, 1600, &gw, &gh);
    CHECK(present_game_screen_follow(2726, 1600, &gw, &gh) == 1 && gw == 640 && gh == 480,
          "WL3: the option off: the view's screen");
    scene_default(&s);
    pwl_test_scene(&s);
    CHECK(present_set_windowless(1) == 1, "WL3: the option on");
    present_core(screen, 640, 480, rgb, 0, 0, 640, 480);
    CHECK(present_game_screen_follow(2726, 1600, &gw, &gh) == 1 && gw == 667 && gh == 521,
          "WL3: the following screen grows by the chrome (%dx%d)", (int)gw, (int)gh);
    scene_grown(&s, 27, 41);
    pwl_test_scene(&s);
    present_core(screen, 667, 521, rgb, 0, 0, 667, 521);
    L = present_view_layout();
    CHECK(present_windowless_showing() && present_shown_frame()->w == 640 && present_shown_frame()->h == 480,
          "WL3: the canvas is the view's size");
    CHECK(L != NULL && L->kx == 2 && L->ox == 0 && L->oy == 0, "WL3: the canvas fills the client, no border");
    CHECK(present_game_screen_follow(2726, 1600, &gw, &gh) == 1 && gw == 667 && gh == 521, "WL3: stable");
    CHECK(present_set_windowless(0) == 1 && present_game_screen_follow(2726, 1600, &gw, &gh) == 1 && gw == 640 &&
              gh == 480,
          "WL3: the option off: the screen back to the view's (%dx%d)", (int)gw, (int)gh);
    pwl_test_scene(NULL);
    present_reset();
}
#endif

/* extension WL4 (the user's direction of 2026-10-20; docs/ext-WL4CRT3-record.md): the Windows graphics' menu skin.
 * The bar's white becomes the panel gray, a menu popup's white the Status tile (origin the popup's top-left); black
 * text, the gray text (extension WL6: in a popup patterned dark gray, wl6), the border, the shadow and a highlighted
 * item's or title's white text stay; a damaged part
 * composes as the whole canvas (pwl_check); without the skin (the DOS graphics) the white stays. */
#define WL4_WHITE 0xFFFFFFu
#define WL4_NAVY 0x000080u
#define WL4_GRAY 0x404040u

static void wl4_paint(PresentFrame *f, PresentRect r, uint32_t v)
{
    int32_t x;
    int32_t y;
    for (y = r.t; y < r.b; y++) {
        for (x = r.l; x < r.r; x++) {
            f->px[(size_t)y * (size_t)f->w + (size_t)x] = v;
        }
    }
}

static uint32_t wl4_at(const PresentFrame *cv, int32_t fx, int32_t fy)
{
    return cv->px[(size_t)(fy - 22) * (size_t)cv->w + (size_t)(fx - 168)] & 0xFFFFFFu;
}

static void wl4(void)
{
    static const uint32_t tex[4] = {0x102030u, 0x405060u, 0x708090u, 0xA0B0C0u};
    PwlScene s;
    PresentFrame src;
    PresentRect d;
    const PresentFrame *cv;
    int32_t x;
    int32_t y;
    uint32_t bad = 0u;
    present_reset();
    present_frame_init(&src, 640, 480);
    fill_src(&src, 41u);
    scene_default(&s);
    add_float(&s, R(300, 40, 420, 200));       /* a menu popup under the bar with its 2-pixel shadow */
    s.flbar[0] = 1u;
    s.flin[0] = R(300, 40, 418, 198);
    s.skin = 1u;
    s.skin_gray = WL4_GRAY;
    s.tex_w = 2;
    s.tex_h = 2;
    memcpy(s.tex, tex, sizeof tex);
    /* the bar: white, black text at (180, 30), a highlighted title 200..230 with white text at (210..211, 30) */
    wl4_paint(&src, R(168, 22, 637, 40), WL4_WHITE);
    wl4_paint(&src, R(180, 30, 182, 31), 0u);
    wl4_paint(&src, R(200, 23, 230, 38), WL4_NAVY);
    wl4_paint(&src, R(210, 30, 212, 31), WL4_WHITE);
    /* the popup: a black border, white inside, a highlighted item (rows 60..76) with white text at (350, 65), gray
     * text at (320, 100), black text at (330, 120), a dark gray shadow */
    wl4_paint(&src, R(300, 40, 418, 198), 0u);
    wl4_paint(&src, R(301, 41, 417, 197), WL4_WHITE);
    wl4_paint(&src, R(301, 60, 417, 76), WL4_NAVY);
    wl4_paint(&src, R(350, 65, 352, 66), WL4_WHITE);
    wl4_paint(&src, R(320, 100, 322, 101), 0x808080u);
    wl4_paint(&src, R(330, 120, 332, 121), 0u);
    wl4_paint(&src, R(418, 42, 420, 200), 0x808080u);
    wl4_paint(&src, R(302, 198, 420, 200), 0x808080u);
    CHECK(pwl_set(1) == 1, "the option on");
    pwl_test_scene(&s);
    pwl_read(PRESENT_PROFILE_WINDOWS);
    memset(&d, 0, sizeof d);
    cv = pwl_frame(&src, &d);
    CHECK(cv != &src && cv->w == 613, "the canvas");
    for (y = 22; y < 40; y++) {
        for (x = 168; x < 168 + 613; x++) {
            int32_t fx = x < 637 ? x : 636;
            uint32_t v = src.px[(size_t)y * 640u + (size_t)fx] & 0xFFFFFFu;
            uint32_t want = v == WL4_WHITE ? WL4_GRAY : v;
            if (x >= 300 && x < 420 && y >= 40) {
                continue;
            }
            if (y == 30 && (x == 210 || x == 211)) {
                want = WL4_WHITE;                 /* the highlighted title's text */
            }
            bad += wl4_at(cv, x, y) != want ? 1u : 0u;
        }
    }
    CHECK(bad == 0u, "the bar's white gray across the canvas, its text and highlighted title kept (%u off)",
          (unsigned)bad);
    CHECK(wl4_at(cv, 305, 45) == tex[1 * 2 + 1] && wl4_at(cv, 306, 45) == tex[1 * 2 + 0] &&
              wl4_at(cv, 306, 46) == tex[0 * 2 + 0] && wl4_at(cv, 340, 150) == tex[0 * 2 + 0],
          "the popup's white is the Status tile from its top-left");
    CHECK(wl4_at(cv, 350, 65) == WL4_WHITE && wl4_at(cv, 360, 65) == WL4_NAVY && wl4_at(cv, 320, 100) == 0x202020u &&
              wl4_at(cv, 330, 120) == 0u && wl4_at(cv, 300, 100) == 0u && wl4_at(cv, 419, 100) == 0x808080u &&
              wl4_at(cv, 350, 199) == 0x808080u,
          "the highlighted item's text, the black text, the border and the shadow kept (extension WL6: the gray text "
          "patterned dark gray)");
    CHECK(pwl_check(cv) == 0u, "pwl_check: no mismatch");
    /* the highlight moves down one item: the frame's damage composes as the whole canvas */
    wl4_paint(&src, R(301, 60, 417, 76), WL4_WHITE);
    wl4_paint(&src, R(301, 80, 417, 96), WL4_NAVY);
    wl4_paint(&src, R(350, 85, 352, 86), WL4_WHITE);
    d = R(301, 60, 417, 96);
    cv = pwl_frame(&src, &d);
    CHECK(wl4_at(cv, 350, 65) == tex[1 * 2 + 0] && wl4_at(cv, 350, 85) == WL4_WHITE && pwl_check(cv) == 0u,
          "the old item's white text is the tile, the new one's kept; damage as the whole canvas");
    /* without the skin (the DOS graphics, or the base): the white stays */
    s.skin = 0u;
    pwl_test_scene(&s);
    pwl_read(PRESENT_PROFILE_WINDOWS);
    memset(&d, 0, sizeof d);
    cv = pwl_frame(&src, &d);
    CHECK(wl4_at(cv, 190, 25) == WL4_WHITE && wl4_at(cv, 305, 45) == WL4_WHITE && pwl_check(cv) == 0u,
          "without the skin the bar and the popup stay white");
    pwl_test_scene(NULL);
    (void)pwl_set(0);
    present_frame_free(&src);
    present_reset();
}

/* extension WL5 (the user's direction of 2026-10-20 about 23:00 UTC; docs/ext-WL5-record.md): the menu image from a
 * PNG file's bytes.  Synthetic PNGs only (written here: stored deflate blocks, the five row filters, a 1-bit palette
 * image), never the user's file.  Refused bytes keep WL4's tile; an accepted image (each 4 x 4 block of file pixels one
 * game pixel, the mean rounded) is the popups' background from each popup's top-left; NULL brings the tile back. */
static size_t wl5_put32(uint8_t *p, size_t at, uint32_t v)
{
    p[at] = (uint8_t)(v >> 24);
    p[at + 1u] = (uint8_t)(v >> 16);
    p[at + 2u] = (uint8_t)(v >> 8);
    p[at + 3u] = (uint8_t)v;
    return at + 4u;
}

static size_t wl5_chunk(uint8_t *p, size_t at, const char *type, const uint8_t *d, uint32_t len)
{
    size_t s = at + 4u;
    at = wl5_put32(p, at, len);
    memcpy(p + at, type, 4u);
    if (len > 0u) {
        memcpy(p + at + 4u, d, len);
    }
    at += 4u + len;
    return wl5_put32(p, at, zip_crc32(0u, p + s, (size_t)len + 4u));
}

static uint8_t wl5_paeth(uint8_t a, uint8_t b, uint8_t c)
{
    int p = (int)a + (int)b - (int)c;
    int pa = abs(p - (int)a);
    int pb = abs(p - (int)b);
    int pc = abs(p - (int)c);
    return pa <= pb && pa <= pc ? a : (pb <= pc ? b : c);
}

/* a PNG of w x h pixels: colour type 2 (rgb: 0xRRGGBB each; row y filtered with type y % 5) or, pal != NULL, type 3
 * at bit depth 1 (rgb: the indices 0/1); its length */
static size_t wl5_png(uint8_t *out, int32_t w, int32_t h, const uint32_t *rgb, const uint32_t *pal)
{
    static const uint8_t sig[8] = {0x89u, 0x50u, 0x4Eu, 0x47u, 0x0Du, 0x0Au, 0x1Au, 0x0Au};
    static uint8_t raw[8192];
    static uint8_t z[8192];
    uint8_t hdr[13];
    uint8_t plte[6];
    size_t stride = pal != NULL ? ((size_t)w + 7u) / 8u : (size_t)w * 3u;
    size_t rl = (size_t)h * (stride + 1u);
    size_t at = 8u;
    size_t zl = 0u;
    uint32_t a = 1u;
    uint32_t b = 0u;
    size_t i;
    int32_t x;
    int32_t y;
    memcpy(out, sig, 8u);
    wl5_put32(hdr, 0u, (uint32_t)w);
    wl5_put32(hdr, 4u, (uint32_t)h);
    hdr[8] = pal != NULL ? 1u : 8u;
    hdr[9] = pal != NULL ? 3u : 2u;
    hdr[10] = 0u;
    hdr[11] = 0u;
    hdr[12] = 0u;
    at = wl5_chunk(out, at, "IHDR", hdr, 13u);
    if (pal != NULL) {
        for (i = 0; i < 2u; i++) {
            plte[3u * i] = (uint8_t)(pal[i] >> 16);
            plte[3u * i + 1u] = (uint8_t)(pal[i] >> 8);
            plte[3u * i + 2u] = (uint8_t)pal[i];
        }
        at = wl5_chunk(out, at, "PLTE", plte, 6u);
    }
    memset(raw, 0, rl);
    for (y = 0; y < h; y++) {
        uint8_t *row = raw + (size_t)y * (stride + 1u) + 1u;
        for (x = 0; x < w; x++) {
            uint32_t v = rgb[(size_t)y * (size_t)w + (size_t)x];
            if (pal != NULL) {
                row[(size_t)x / 8u] = (uint8_t)(row[(size_t)x / 8u] | ((v & 1u) << (7u - (unsigned)x % 8u)));
            } else {
                row[3 * x] = (uint8_t)(v >> 16);
                row[3 * x + 1] = (uint8_t)(v >> 8);
                row[3 * x + 2] = (uint8_t)v;
            }
        }
    }
    /* filter from the last row up, so that each row's predictor reads the unfiltered rows above it */
    for (y = h - 1; pal == NULL && y >= 0; y--) {
        uint8_t *row = raw + (size_t)y * (stride + 1u);
        const uint8_t *up = y > 0 ? raw + (size_t)(y - 1) * (stride + 1u) + 1u : NULL;
        uint8_t f = (uint8_t)(y % 5);
        for (i = stride; i-- > 0u;) {
            uint8_t ca = i >= 3u ? row[1u + i - 3u] : 0u;
            uint8_t cb = up != NULL ? up[i] : 0u;
            uint8_t cc = (up != NULL && i >= 3u) ? up[i - 3u] : 0u;
            uint8_t pr = f == 1u ? ca : f == 2u ? cb : f == 3u ? (uint8_t)(((unsigned)ca + cb) / 2u) :
                         f == 4u ? wl5_paeth(ca, cb, cc) : 0u;
            row[1u + i] = (uint8_t)(row[1u + i] - pr);
        }
        row[0] = f;
    }
    z[zl++] = 0x78u;                              /* zlib: deflate, 32K window, check bits */
    z[zl++] = 0x01u;
    z[zl++] = 0x01u;                              /* one final stored block */
    z[zl++] = (uint8_t)(rl & 0xFFu);
    z[zl++] = (uint8_t)(rl >> 8);
    z[zl++] = (uint8_t)(~rl & 0xFFu);
    z[zl++] = (uint8_t)((~rl >> 8) & 0xFFu);
    memcpy(z + zl, raw, rl);
    zl += rl;
    /* the Adler-32 of the filtered rows as stored (what inflates) */
    for (i = 0; i < rl; i++) {
        a = (a + raw[i]) % 65521u;
        b = (b + a) % 65521u;
    }
    zl = wl5_put32(z, zl, (b << 16) | a);
    at = wl5_chunk(out, at, "IDAT", z, (uint32_t)zl);
    return wl5_chunk(out, at, "IEND", NULL, 0u);
}

static void wl5(void)
{
    static const uint32_t tex[4] = {0x102030u, 0x405060u, 0x708090u, 0xA0B0C0u};
    static uint32_t img[8 * 8];
    static uint32_t idx[4 * 4];
    static const uint32_t pal[2] = {0x204060u, 0x406080u};
    static uint8_t png[16384];
    static const uint8_t junk[16] = {1u, 2u, 3u, 4u, 5u, 6u, 7u, 8u, 9u, 10u, 11u, 12u, 13u, 14u, 15u, 16u};
    PwlScene s;
    PresentFrame src;
    PresentRect d;
    const PresentFrame *cv;
    size_t n;
    int32_t x;
    int32_t y;
    int32_t iw = -1;
    int32_t ih = -1;
    present_reset();
    (void)pwl_menu_png(NULL, 0u);
    present_frame_init(&src, 640, 480);
    fill_src(&src, 43u);
    scene_default(&s);
    add_float(&s, R(300, 40, 420, 200));
    s.flbar[0] = 1u;
    s.flin[0] = R(300, 40, 418, 198);
    s.skin = 1u;
    s.skin_gray = WL4_GRAY;
    s.tex_w = 2;
    s.tex_h = 2;
    memcpy(s.tex, tex, sizeof tex);
    wl4_paint(&src, R(168, 22, 637, 40), WL4_WHITE);
    wl4_paint(&src, R(300, 40, 418, 198), 0u);
    wl4_paint(&src, R(301, 41, 417, 197), WL4_WHITE);
    wl4_paint(&src, R(301, 60, 417, 76), WL4_NAVY);
    wl4_paint(&src, R(350, 65, 352, 66), WL4_WHITE);
    CHECK(pwl_set(1) == 1, "the option on");
    pwl_test_scene(&s);
    pwl_read(PRESENT_PROFILE_WINDOWS);
    memset(&d, 0, sizeof d);
    /* no image (no file): WL4's tile */
    CHECK(pwl_menu_image(&iw, &ih) == 0 && iw == 0 && ih == 0, "no menu image at the start");
    cv = pwl_frame(&src, &d);
    CHECK(cv != &src && wl4_at(cv, 305, 45) == tex[3] && wl4_at(cv, 306, 46) == tex[0] && pwl_check(cv) == 0u,
          "without the image the popup has the game's tile");
    /* the image: 8 x 8 file pixels in four 4 x 4 blocks: one colour; half black, half 0x8090A0 (mean 0x404850);
     * one colour; one pixel 0x080808 in black (mean 0x010101, rounded) */
    for (y = 0; y < 8; y++) {
        for (x = 0; x < 8; x++) {
            uint32_t v;
            if (y < 4) {
                v = x < 4 ? 0x112233u : ((x + y) % 2 ? 0x8090A0u : 0u);
            } else {
                v = x < 4 ? 0xC0FFEEu : (x == 6 && y == 5 ? 0x080808u : 0u);
            }
            img[y * 8 + x] = v;
        }
    }
    n = wl5_png(png, 8, 8, img, NULL);
    /* refused: no bytes, not a PNG, a damaged CRC, a size not a multiple of 4, too large */
    CHECK(pwl_menu_png(NULL, 0u) == 0 && pwl_menu_png(junk, (uint32_t)sizeof junk) == 0 &&
              pwl_menu_png(png, (uint32_t)n - 1u) == 0 && pwl_menu_image(NULL, NULL) == 0,
          "no bytes, not a PNG, a cut PNG: refused");
    png[40] ^= 0x01u;
    CHECK(pwl_menu_png(png, (uint32_t)n) == 0, "a damaged PNG (its CRC): refused");
    png[40] ^= 0x01u;
    n = wl5_png(png, 6, 8, img, NULL);
    CHECK(pwl_menu_png(png, (uint32_t)n) == 0 && pwl_menu_image(NULL, NULL) == 0, "6 x 8 pixels: refused");
    n = wl5_png(png, 8, 8, img, NULL);
    png[16] = 0u;                                 /* IHDR's width 0x00000208 = 520 > 512 (its CRC made again) */
    png[18] = 0x02u;
    wl5_put32(png, 29u, zip_crc32(0u, png + 12u, 17u));
    CHECK(pwl_menu_png(png, (uint32_t)n) == 0, "520 pixels wide: refused");
    cv = pwl_frame(&src, &d);
    CHECK(wl4_at(cv, 305, 45) == tex[3] && pwl_check(cv) == 0u, "after refused files the game's tile");
    /* accepted */
    n = wl5_png(png, 8, 8, img, NULL);
    CHECK(pwl_menu_png(png, (uint32_t)n) == 1 && pwl_menu_image(&iw, &ih) == 1 && iw == 2 && ih == 2,
          "an 8 x 8 PNG (the five row filters): a 2 x 2 picture");
    memset(&d, 0, sizeof d);
    cv = pwl_frame(&src, &d);
    CHECK(wl4_at(cv, 302, 42) == 0x112233u && wl4_at(cv, 303, 42) == 0x404850u && wl4_at(cv, 302, 43) == 0xC0FFEEu &&
              wl4_at(cv, 301, 41) == 0x010101u && wl4_at(cv, 341, 151) == 0x010101u,
          "the popup's white is the image (block means) from the popup's top-left");
    CHECK(wl4_at(cv, 350, 65) == WL4_WHITE && wl4_at(cv, 360, 65) == WL4_NAVY && wl4_at(cv, 300, 100) == 0u &&
              wl4_at(cv, 190, 25) == WL4_GRAY && pwl_check(cv) == 0u,
          "the highlight, the border and the bar's gray as WL4; pwl_check 0");
    /* a palette image (1 bit): 4 x 4 indices alternating: one game pixel, the mean of the two colours */
    for (y = 0; y < 4; y++) {
        for (x = 0; x < 4; x++) {
            idx[y * 4 + x] = (uint32_t)((x + y) % 2);
        }
    }
    n = wl5_png(png, 4, 4, idx, pal);
    CHECK(pwl_menu_png(png, (uint32_t)n) == 1 && pwl_menu_image(&iw, &ih) == 1 && iw == 1 && ih == 1,
          "a 4 x 4 palette PNG: a 1 x 1 picture");
    memset(&d, 0, sizeof d);
    cv = pwl_frame(&src, &d);
    CHECK(wl4_at(cv, 302, 42) == 0x305070u && wl4_at(cv, 305, 45) == 0x305070u && pwl_check(cv) == 0u,
          "the palette image's mean colour");
    /* forgotten: the game's tile again */
    CHECK(present_set_menu_png(NULL, 0u) == 0 && pwl_menu_image(NULL, NULL) == 0, "the image forgotten");
    memset(&d, 0, sizeof d);
    cv = pwl_frame(&src, &d);
    CHECK(wl4_at(cv, 305, 45) == tex[3] && wl4_at(cv, 306, 46) == tex[0] && pwl_check(cv) == 0u,
          "the game's tile again");
    pwl_test_scene(NULL);
    (void)pwl_set(0);
    present_frame_free(&src);
    present_reset();
}

/* extension WL6 (the user's direction of 2026-10-22: draw the unselectable disabled menu items in patterned dark gray,
 * easily told from black; docs/ext-CRT6WL6-record.md): on the skinned canvas a popup's grayed text next to its white is
 * a checker of two dark grays (phase from the popup's top-left), on the tile and on the user's image; a highlighted
 * disabled item's gray text, the black text, the highlight, the border, the shadow and the bar stay; damage composes as
 * the whole canvas; without the skin (the DOS graphics) the gray stays. */
#define WL6_GRAYTEXT 0x808080u
#define WL6_DARK 0x202020u
#define WL6_LIGHT 0x505050u

static void wl6(void)
{
    static const uint32_t tex[4] = {0x808080u, 0x606060u, 0x606060u, 0x808080u};   /* the stones' two grays */
    PwlScene s;
    PresentFrame src;
    PresentRect d;
    const PresentFrame *cv;
    int32_t x;
    int32_t y;
    uint32_t bad = 0u;
    uint32_t seen = 0u;
    present_reset();
    present_frame_init(&src, 640, 480);
    fill_src(&src, 41u);
    scene_default(&s);
    add_float(&s, R(300, 40, 420, 200));       /* a menu popup under the bar with its 2-pixel shadow */
    s.flbar[0] = 1u;
    s.flin[0] = R(300, 40, 418, 198);
    s.skin = 1u;
    s.skin_gray = WL4_GRAY;
    s.tex_w = 2;
    s.tex_h = 2;
    memcpy(s.tex, tex, sizeof tex);
    wl4_paint(&src, R(168, 22, 637, 40), WL4_WHITE);
    wl4_paint(&src, R(180, 30, 184, 32), WL6_GRAYTEXT);        /* a grayed title on the bar: as WL4 */
    /* the popup: border, white; a disabled item's letters (rows 100..109) as two 2-pixel stems and a bar; a disabled
     * item highlighted (rows 120..136) with gray letters; an enabled item's black letters; the dark gray shadow */
    wl4_paint(&src, R(300, 40, 418, 198), 0u);
    wl4_paint(&src, R(301, 41, 417, 197), WL4_WHITE);
    wl4_paint(&src, R(320, 100, 322, 110), WL6_GRAYTEXT);
    wl4_paint(&src, R(326, 100, 328, 110), WL6_GRAYTEXT);
    wl4_paint(&src, R(320, 104, 328, 105), WL6_GRAYTEXT);
    wl4_paint(&src, R(301, 120, 417, 136), WL4_NAVY);
    wl4_paint(&src, R(330, 125, 334, 130), WL6_GRAYTEXT);
    wl4_paint(&src, R(330, 160, 334, 170), 0u);
    wl4_paint(&src, R(418, 42, 420, 200), WL6_GRAYTEXT);
    wl4_paint(&src, R(302, 198, 420, 200), WL6_GRAYTEXT);
    CHECK(pwl_set(1) == 1, "WL6: the option on");
    pwl_test_scene(&s);
    pwl_read(PRESENT_PROFILE_WINDOWS);
    memset(&d, 0, sizeof d);
    cv = pwl_frame(&src, &d);
    for (y = 100; y < 110; y++) {
        for (x = 318; x < 330; x++) {
            uint32_t v = src.px[(size_t)y * 640u + (size_t)x] & 0xFFFFFFu;
            uint32_t want = v == WL6_GRAYTEXT ? ((((x - 300) + (y - 40)) & 1) == 0 ? WL6_DARK : WL6_LIGHT)
                                              : tex[((y - 40) % 2) * 2 + (x - 300) % 2];
            seen += v == WL6_GRAYTEXT ? 1u : 0u;
            bad += wl4_at(cv, x, y) != want ? 1u : 0u;
        }
    }
    CHECK(seen == 44u && bad == 0u,
          "WL6: a disabled item's letters are a checker of dark gray %06X and %06X on the tile (%u of %u off)",
          (unsigned)WL6_DARK, (unsigned)WL6_LIGHT, (unsigned)bad, (unsigned)seen);
    CHECK(WL6_DARK != 0u && WL6_LIGHT != 0u && (WL6_LIGHT & 0xFFu) + 0x10u <= (tex[1] & 0xFFu) &&
              wl4_at(cv, 320, 100) != wl4_at(cv, 321, 100) && wl4_at(cv, 321, 100) != tex[0] &&
              wl4_at(cv, 321, 100) != tex[1],
          "WL6: both grays differ from black and from the stones, the pattern alternates");
    CHECK(wl4_at(cv, 330, 125) == WL6_GRAYTEXT && wl4_at(cv, 340, 125) == WL4_NAVY && wl4_at(cv, 330, 160) == 0u &&
              wl4_at(cv, 300, 100) == 0u && wl4_at(cv, 419, 100) == WL6_GRAYTEXT &&
              wl4_at(cv, 350, 199) == WL6_GRAYTEXT && wl4_at(cv, 180, 30) == WL6_GRAYTEXT &&
              wl4_at(cv, 190, 30) == WL4_GRAY,
          "WL6: the highlighted disabled item, the black text, the border, the shadow and the bar unchanged");
    CHECK(pwl_check(cv) == 0u, "WL6: pwl_check: no mismatch");
    /* the highlight moves onto the disabled item: the frame's damage composes as the whole canvas */
    wl4_paint(&src, R(301, 120, 417, 136), WL4_WHITE);
    wl4_paint(&src, R(330, 125, 334, 130), WL6_GRAYTEXT);
    wl4_paint(&src, R(301, 98, 417, 112), WL4_NAVY);
    wl4_paint(&src, R(320, 100, 322, 110), WL6_GRAYTEXT);
    d = R(301, 98, 417, 136);
    cv = pwl_frame(&src, &d);
    CHECK(wl4_at(cv, 320, 100) == WL6_GRAYTEXT && wl4_at(cv, 330, 125) == WL6_LIGHT &&
              wl4_at(cv, 331, 125) == WL6_DARK && pwl_check(cv) == 0u,
          "WL6: highlighted the gray stays, unhighlighted the other item patterned; damage as the whole canvas");
    /* the user's menu image instead of the tile: the same pattern */
    {
        static uint32_t img8[8 * 8];
        static uint8_t png8[16384];
        size_t n;
        for (y = 0; y < 8; y++) {
            for (x = 0; x < 8; x++) {
                img8[y * 8 + x] = ((x / 4 + y / 4) & 1) != 0 ? 0x808080u : 0x606060u;   /* 2 x 2 game pixels */
            }
        }
        n = wl5_png(png8, 8, 8, img8, NULL);
        CHECK(pwl_menu_png(png8, (uint32_t)n) == 1, "WL6: a menu image");
        memset(&d, 0, sizeof d);
        cv = pwl_frame(&src, &d);
        CHECK(wl4_at(cv, 330, 125) == WL6_LIGHT && wl4_at(cv, 331, 125) == WL6_DARK &&
                  wl4_at(cv, 305, 45) == 0x606060u && wl4_at(cv, 306, 45) == 0x808080u && pwl_check(cv) == 0u,
              "WL6: on the user's image too");
        (void)pwl_menu_png(NULL, 0u);
    }
    /* without the skin (the DOS graphics): the gray stays */
    s.skin = 0u;
    pwl_test_scene(&s);
    pwl_read(PRESENT_PROFILE_WINDOWS);
    memset(&d, 0, sizeof d);
    cv = pwl_frame(&src, &d);
    CHECK(wl4_at(cv, 330, 125) == WL6_GRAYTEXT && wl4_at(cv, 305, 45) == WL4_WHITE && pwl_check(cv) == 0u,
          "WL6: without the skin the gray text and the white stay");
    pwl_test_scene(NULL);
    (void)pwl_set(0);
    present_frame_free(&src);
    present_reset();
}

#if CIV_OBSERVER
/* extension CUR1 (the user's direction of 2026-10-22 about 11:40 UTC): the Windows graphics' menu areas show the torch;
 * the host point of frame (or canvas) point (x, y) at factor 2 from the layout's origin */
#define CUR1_MK_LBUTTON 0x0001u

static int32_t cur1_hx(const PresentLayout *L, int32_t x)
{
    return L->ox + 2 * x + 1;
}

static int32_t cur1_hy(const PresentLayout *L, int32_t y)
{
    return L->oy + 2 * y + 1;
}

static void cur1(void)
{
    static uint8_t screen[640 * 480];
    static uint8_t rgb[768];
    static uint32_t view[1280 * 960];
    static const uint8_t torch[8] = {3, 0, 3, 0, 40, 0, 0, 0};
    const uint8_t *res = NULL;
    uint32_t len = 0u;
    PresentRect areas[2];
    PwlScene s;
    PiOut o;
    const PresentLayout *L;
    uint32_t g0;
    int i;
    for (i = 0; i < 640 * 480; i++) {
        screen[i] = (uint8_t)((i * 13) ^ (i >> 7));
    }
    for (i = 0; i < 768; i++) {
        rgb[i] = (uint8_t)(i * 3 + 1);
    }
    present_reset();
    present_set_options(PRESENT_INTEGER, PRESENT_NEAREST, PRESENT_SQUARE);
    present_set_view(view, 1280, 960);
    present_core(screen, 640, 480, rgb, 0, 0, 640, 480);
    L = present_view_layout();
    CHECK(L != NULL && L->kx == 2 && L->ky == 2 && L->ox == 0 && L->oy == 0, "CUR1: the frame at 2x");
    if (L == NULL) {
        present_reset();
        return;
    }
    CHECK(present_menu_at(cur1_hx(L, 400), cur1_hy(L, 30)) == 0 && present_menu_cursor(&res, &len) == 0 &&
              res == NULL,
          "CUR1: no menu areas kept and no torch yet: the game's cursor");
    areas[0] = R(168, 22, 637, 40);            /* the map window's menu bar */
    areas[1] = R(300, 40, 420, 200);           /* a popup open under it */
    g0 = present_menu_gen();
    present_menu_test(areas, 2, torch, sizeof torch);
    CHECK(present_menu_gen() != g0 && present_menu_cursor(&res, &len) == 1 && res == torch && len == sizeof torch,
          "CUR1: the areas' generation changed; the torch kept");
    CHECK(present_menu_at(cur1_hx(L, 400), cur1_hy(L, 30)) == 1, "CUR1: windowed: the menu bar gives the torch");
    CHECK(present_menu_at(cur1_hx(L, 168), cur1_hy(L, 22)) == 1 &&
              present_menu_at(cur1_hx(L, 636), cur1_hy(L, 39)) == 1,
          "CUR1: windowed: the bar's corners");
    CHECK(present_menu_at(cur1_hx(L, 167), cur1_hy(L, 30)) == 0 &&
              present_menu_at(cur1_hx(L, 400), cur1_hy(L, 40)) == 1 &&
              present_menu_at(cur1_hx(L, 500), cur1_hy(L, 40)) == 0,
          "CUR1: windowed: beside the bar the game's cursor; the popup's top row the torch, the map beside it not");
    CHECK(present_menu_at(cur1_hx(L, 350), cur1_hy(L, 150)) == 1, "CUR1: windowed: the open popup gives the torch");
    CHECK(present_menu_at(cur1_hx(L, 500), cur1_hy(L, 300)) == 0 &&
              present_menu_at(cur1_hx(L, 50), cur1_hy(L, 60)) == 0,
          "CUR1: windowed: the map and the World Map keep the game's cursor");
    /* a press on the World Map, then dragged onto the bar and into the popup: latched (the back end's capture) */
    pi_arrive_mouse(HOST_EV_LBUTTONDOWN, cur1_hx(L, 50), cur1_hy(L, 60), CUR1_MK_LBUTTON, &o);
    CHECK(o.n == 1 && o.ev[0].type == HOST_EV_LBUTTONDOWN && o.ev[0].x == 50 && o.ev[0].y == 60 &&
              o.capture == PI_CAPTURE_TAKE,
          "CUR1: windowed: the press on the World Map, the capture taken");
    pi_arrive_mouse(HOST_EV_MOUSEMOVE, cur1_hx(L, 400), cur1_hy(L, 30), CUR1_MK_LBUTTON, &o);
    CHECK(o.n == 1 && o.ev[0].type == HOST_EV_MOUSEMOVE && o.ev[0].x == 400 && o.ev[0].y == 30 &&
              present_menu_at(cur1_hx(L, 400), cur1_hy(L, 30)) == 1,
          "CUR1: windowed: dragged onto the bar: the move delivered as before, the torch shown");
    pi_arrive_mouse(HOST_EV_MOUSEMOVE, cur1_hx(L, 350), cur1_hy(L, 150), CUR1_MK_LBUTTON, &o);
    CHECK(o.n == 1 && present_menu_at(cur1_hx(L, 350), cur1_hy(L, 150)) == 1,
          "CUR1: windowed: dragged into the open popup: the torch");
    pi_arrive_mouse(HOST_EV_MOUSEMOVE, cur1_hx(L, 60), cur1_hy(L, 70), CUR1_MK_LBUTTON, &o);
    CHECK(present_menu_at(cur1_hx(L, 60), cur1_hy(L, 70)) == 0, "CUR1: windowed: back on the World Map: its cursor");
    pi_arrive_mouse(HOST_EV_LBUTTONUP, cur1_hx(L, 60), cur1_hy(L, 70), 0u, &o);
    CHECK(o.n == 1 && o.ev[0].type == HOST_EV_LBUTTONUP && o.capture == PI_CAPTURE_RELEASE,
          "CUR1: windowed: the release, the capture released");
    g0 = present_menu_gen();
    present_menu_test(areas, 1, torch, sizeof torch);
    CHECK(present_menu_gen() != g0 && present_menu_at(cur1_hx(L, 350), cur1_hy(L, 150)) == 0 &&
              present_menu_at(cur1_hx(L, 400), cur1_hy(L, 30)) == 1,
          "CUR1: the popup closed: a new generation, its place the game's cursor again, the bar still the torch");
    /* the windowless canvas: the bar piece (and its filled width), the popup float, the pieces */
    present_menu_test(areas, 2, torch, sizeof torch);
    scene_default(&s);
    add_float(&s, R(300, 40, 420, 200));
    s.flbar[0] = 1u;
    pwl_test_scene(&s);
    CHECK(present_set_windowless(1) == 1, "CUR1: windowless on");
    present_core(screen, 640, 480, rgb, 0, 0, 640, 480);
    L = present_view_layout();
    CHECK(present_windowless_showing() && L != NULL && L->kx == 2 && L->ox == 27 && L->oy == 41,
          "CUR1: the canvas shown at 2x");
    if (L != NULL) {
        CHECK(present_menu_at(cur1_hx(L, 100), cur1_hy(L, 5)) == 1, "CUR1: windowless: the bar piece gives the torch");
        CHECK(present_menu_at(cur1_hx(L, 600), cur1_hy(L, 5)) == 1,
              "CUR1: windowless: the bar's filled width beyond the bar gives the torch");
        CHECK(present_menu_at(cur1_hx(L, 200), cur1_hy(L, 100)) == 1,
              "CUR1: windowless: the popup float gives the torch");
        CHECK(present_menu_at(cur1_hx(L, 400), cur1_hy(L, 300)) == 0 &&
                  present_menu_at(cur1_hx(L, 50), cur1_hy(L, 50)) == 0,
              "CUR1: windowless: the map and the World Map pieces keep the game's cursor");
        pi_arrive_mouse(HOST_EV_LBUTTONDOWN, cur1_hx(L, 50), cur1_hy(L, 50), CUR1_MK_LBUTTON, &o);
        CHECK(o.n == 1 && o.ev[0].x == 53 && o.ev[0].y == 54 && o.capture == PI_CAPTURE_TAKE,
              "CUR1: windowless: the press on the World Map piece (%d, %d)", o.ev[0].x, o.ev[0].y);
        pi_arrive_mouse(HOST_EV_MOUSEMOVE, cur1_hx(L, 100), cur1_hy(L, 5), CUR1_MK_LBUTTON, &o);
        CHECK(o.n == 1 && o.ev[0].x == 103 && o.ev[0].y == 9 && present_menu_at(cur1_hx(L, 100), cur1_hy(L, 5)) == 1,
              "CUR1: windowless: dragged onto the bar: the move through the World Map's part as before (%d, %d), "
              "the torch shown",
              o.ev[0].x, o.ev[0].y);
        pi_arrive_mouse(HOST_EV_MOUSEMOVE, cur1_hx(L, 200), cur1_hy(L, 100), CUR1_MK_LBUTTON, &o);
        CHECK(present_menu_at(cur1_hx(L, 200), cur1_hy(L, 100)) == 1,
              "CUR1: windowless: dragged into the popup: the torch");
        pi_arrive_mouse(HOST_EV_LBUTTONUP, cur1_hx(L, 200), cur1_hy(L, 100), 0u, &o);
    }
    CHECK(present_set_windowless(0) == 1, "CUR1: windowless off");
    pwl_test_scene(NULL);
    present_menu_test(NULL, -1, NULL, 0u);
    CHECK(present_menu_cursor(&res, &len) == 0 && present_menu_at(1, 1) == 0, "CUR1: the tests' areas and torch gone");
    present_reset();
}
#endif

#if CIV_OBSERVER
/* MODERN-43: the lists and a core present's parts.  pwl_list_add keeps every rectangle added inside one of at most max
 * rectangles; pwl_frame with the present's parts composes each by itself (two pixels far apart, in M and in W: two
 * one-pixel canvas rectangles, the canvas as its definition); parts whose bounding rectangle does not hold the frame's
 * damage are not used (the damage whole, a pixel outside the parts composed too) */
static int m43_inside(const PresentRect *a, const PresentRect *l, int n)
{
    int k;
    for (k = 0; k < n; k++) {
        if (a->l >= l[k].l && a->t >= l[k].t && a->r <= l[k].r && a->b <= l[k].b) {
            return 1;
        }
    }
    return 0;
}

static void m43_parts(void)
{
    PwlScene s;
    PresentFrame src;
    PresentRect d;
    PresentRect l[PWL_LIST_MAX];
    PresentRect pp[2];
    PresentRect add[40];
    PresentRect u;
    const PresentFrame *cv;
    uint32_t seed = 12345u;
    int bad = 0;
    int n = 0;
    int i;
    int j;
    for (i = 0; i < 40; i++) {
        int32_t x;
        int32_t y;
        int32_t w;
        int32_t h;
        seed = seed * 1103515245u + 12345u;
        x = (int32_t)((seed >> 8) % 600u);
        seed = seed * 1103515245u + 12345u;
        y = (int32_t)((seed >> 8) % 440u);
        seed = seed * 1103515245u + 12345u;
        w = 1 + (int32_t)((seed >> 8) % 60u);
        seed = seed * 1103515245u + 12345u;
        h = 1 + (int32_t)((seed >> 8) % 60u);
        add[i] = R(x, y, x + w, y + h);
        n = pwl_list_add(l, n, 6, &add[i]);
        bad += n < 1 || n > 6;
        for (j = 0; j <= i; j++) {
            bad += !m43_inside(&add[j], l, n);
        }
    }
    CHECK(bad == 0, "MODERN-43: pwl_list_add keeps every rectangle inside one of at most max (%d)", bad);
    n = pwl_list_add(l, 0, 4, &add[0]);
    n = pwl_list_add(l, n, 4, &add[0]);
    CHECK(n == 1, "MODERN-43: a rectangle added twice is one");
    d = R(5, 5, 5, 9);
    CHECK(pwl_list_add(l, 0, 4, &d) == 0, "MODERN-43: an empty rectangle adds none");
    d = R(0, 0, 10, 10);
    n = pwl_list_add(l, 0, 4, &d);
    d = R(10, 0, 20, 10);
    n = pwl_list_add(l, n, 4, &d);
    d = R(300, 300, 310, 310);
    n = pwl_list_add(l, n, 4, &d);
    CHECK(n == 2 && l[0].l == 0 && l[0].r == 20 && l[1].l == 300, "MODERN-43: touching ones joined, a far one apart");
    /* MODERN-44 (F4): the overlap counted once: a palette step's one-tile ring row over the map's tiles stays apart
     * (the union would add a 16-pixel column the canvas high), a rectangle mostly over another still joins it */
    d = R(160, 40, 2560, 1504);
    n = pwl_list_add(l, 0, 4, &d);
    d = R(144, 40, 2560, 48);
    n = pwl_list_add(l, n, 4, &d);
    CHECK(n == 2 && l[0].l == 160 && l[0].t == 40 && l[1].l == 144 && l[1].b == 48,
          "MODERN-44: a ring row over the map's tiles stays apart (%d)", n);
    d = R(0, 0, 10, 10);
    n = pwl_list_add(l, 0, 4, &d);
    d = R(2, 2, 11, 10);
    n = pwl_list_add(l, n, 4, &d);
    CHECK(n == 1 && l[0].l == 0 && l[0].r == 11 && l[0].b == 10, "MODERN-44: one mostly over another joins it (%d)", n);

    present_reset();
    present_frame_init(&src, 640, 480);
    fill_src(&src, 9u);
    scene_default(&s);
    CHECK(pwl_set(1) == 1, "MODERN-43: the option on");
    pwl_test_scene(&s);
    pwl_read(PRESENT_PROFILE_WINDOWS);
    memset(&d, 0, sizeof d);
    cv = pwl_frame(&src, &d);
    CHECK(cv != &src && pwl_frame_list(l, PWL_LIST_MAX) < 0, "MODERN-43: the whole canvas is not listed");
    /* a pixel in M's client and one in W, the present's two parts */
    src.px[350 * 640 + 300] ^= 0x00FFFFFFu;
    src.px[30 * 640 + 10] ^= 0x00FFFFFFu;
    pp[0] = R(300, 350, 301, 351);
    pp[1] = R(10, 30, 11, 31);
    d = R(10, 30, 301, 351);
    pwl_frame_parts(pp, NULL, 2);
    cv = pwl_frame(&src, &d);
    n = pwl_frame_list(l, PWL_LIST_MAX);
    memset(&u, 0, sizeof u);
    bad = 0;
    for (i = 0; i < n; i++) {
        bad += l[i].r - l[i].l != 1 || l[i].b - l[i].t != 1;
        present_rect_union(&u, &l[i]);
    }
    CHECK(n == 2 && bad == 0 && u.l == d.l && u.t == d.t && u.r == d.r && u.b == d.b,
          "MODERN-43: two parts, two one-pixel canvas rectangles, their box the damage (%d)", n);
    CHECK(against_model(&s, &src, cv) == 0 && pwl_check(cv) == 0u, "MODERN-43: the canvas composed part by part");
    /* parts not holding the frame's damage: the damage whole (the pixel at (200, 200) outside the part composed) */
    src.px[350 * 640 + 300] ^= 0x00FFFFFFu;
    src.px[200 * 640 + 200] ^= 0x00FFFFFFu;
    pp[0] = R(300, 350, 301, 351);
    d = R(200, 200, 301, 351);
    pwl_frame_parts(pp, NULL, 1);
    cv = pwl_frame(&src, &d);
    n = pwl_frame_list(l, PWL_LIST_MAX);
    CHECK(n >= 1 && d.r - d.l > 1 && against_model(&s, &src, cv) == 0 && pwl_check(cv) == 0u,
          "MODERN-43: parts not holding the damage are not used (%d)", n);
    /* the parts are the next pwl_frame's alone */
    src.px[100 * 640 + 400] ^= 0x00FFFFFFu;
    pp[0] = R(300, 350, 301, 351);
    pwl_frame_parts(pp, NULL, 1);
    d = R(0, 0, 0, 0);
    (void)pwl_frame(&src, &d);
    d = R(400, 100, 401, 101);
    cv = pwl_frame(&src, &d);
    CHECK(against_model(&s, &src, cv) == 0, "MODERN-43: parts given once serve one pwl_frame");
    pwl_test_scene(NULL);
    (void)pwl_set(0);
    present_frame_free(&src);
    present_reset();
}

/* MODERN-44: the regions (the pieces' and floats' sources in their order) and a part tagged with one: a palette
 * step's colours on the map in a rectangle that also meets W's, S's and the bar's sources are mapped through M alone
 * (one canvas rectangle, M's), untagged through every piece they meet */
static void m44_regions(void)
{
    PwlScene s;
    PresentFrame src;
    PresentRect d;
    PresentRect rg[PWL_REGIONS];
    PresentRect l[PWL_LIST_MAX];
    PresentRect pp[1];
    PresentRect mc;
    const PresentFrame *cv;
    const PwlArr *a;
    int tg[1];
    int n;
    int k;
    int bad = 0;
    present_reset();
    present_frame_init(&src, 640, 480);
    fill_src(&src, 11u);
    scene_default(&s);
    CHECK(pwl_set(1) == 1, "MODERN-44: the option on");
    pwl_test_scene(&s);
    pwl_read(PRESENT_PROFILE_WINDOWS);
    memset(&d, 0, sizeof d);
    (void)pwl_frame(&src, &d);
    a = pwl_arr();
    n = pwl_regions(rg, PWL_REGIONS);
    for (k = 0; k < PWL_PIECES + 1 && n == PWL_PIECES + 1 + a->nfloat; k++) {
        bad += a->p[k].on ? memcmp(&rg[k], &a->p[k].src, sizeof rg[k]) != 0 : !present_rect_empty(&rg[k]);
    }
    CHECK(n == PWL_PIECES + 1 + a->nfloat && bad == 0, "MODERN-44: the regions, the pieces' sources (%d)", n);
    CHECK(pwl_regions(rg, PWL_PIECES) < 0, "MODERN-44: regions not fitting: none");
    /* one pixel of M changed; the part tagged M holds columns of W's, S's and the bar's sources too */
    src.px[350 * 640 + 300] ^= 0x00FFFFFFu;
    pp[0] = R(160, 30, 621, 461);
    tg[0] = PWL_M;
    d = pp[0];
    pwl_frame_parts(pp, tg, 1);
    cv = pwl_frame(&src, &d);
    n = pwl_frame_list(l, PWL_LIST_MAX);
    mc = R(a->p[PWL_M].src.l + a->p[PWL_M].dx, a->p[PWL_M].src.t + a->p[PWL_M].dy,
           a->p[PWL_M].src.r + a->p[PWL_M].dx, a->p[PWL_M].src.b + a->p[PWL_M].dy);
    bad = 0;
    for (k = 0; k < n; k++) {
        bad += l[k].l < mc.l || l[k].t < mc.t || l[k].r > mc.r || l[k].b > mc.b;
    }
    CHECK(n == 1 && bad == 0 && against_model(&s, &src, cv) == 0 && pwl_check(cv) == 0u,
          "MODERN-44: a part tagged M composed on M's canvas alone (%d)", n);
    /* untagged: through W, S and the bar too */
    src.px[350 * 640 + 300] ^= 0x00FFFFFFu;
    pp[0] = R(160, 30, 621, 461);
    d = pp[0];
    pwl_frame_parts(pp, NULL, 1);
    cv = pwl_frame(&src, &d);
    n = pwl_frame_list(l, PWL_LIST_MAX);
    CHECK(n > 1 && against_model(&s, &src, cv) == 0, "MODERN-44: untagged, every piece it meets (%d)", n);
    /* a tag outside the regions: not composed through any piece (the caller's error), nothing listed */
    tg[0] = PWL_REGIONS;
    d = R(300, 350, 301, 351);
    pp[0] = d;
    pwl_frame_parts(pp, tg, 1);
    (void)pwl_frame(&src, &d);
    CHECK(pwl_frame_list(l, PWL_LIST_MAX) < 0, "MODERN-44: an unknown region: the frame's damage as before");
    pwl_test_scene(NULL);
    (void)pwl_set(0);
    present_frame_free(&src);
    present_reset();
}

/* PERF-68 (step 4): the canvas composed by a cover (pwl_frame_cover): frame pixels changed at random (the map, the
 * World Map, the extended Status window, the bar, a float), the cover their one-pixel rectangles, the damage their
 * box: every canvas as the definition and as pwl_check's whole composition, the cover's list inside the damage and
 * narrower than it; MODERN-43's parts given too, the canvas whole or a later pwl_frame: no cover list; a cover that
 * leaves out a changed pixel of the map leaves it unlike the definition (the cover is trusted) */
static void p68_cover(void)
{
    PwlScene s;
    PresentFrame src;
    PresentRect d;
    PresentRect pp[8];
    PresentRect cl[PWL_COVER_MAX];
    const PresentFrame *cv;
    uint32_t seed = 4242u;
    int bad = 0;
    int out = 0;
    int listed = 0;
    int narrow = 0;
    int it;
    int n;
    int i;
    present_reset();
    present_frame_init(&src, 640, 480);
    fill_src(&src, 21u);
    scene_default(&s);
    add_float(&s, R(400, 200, 500, 260));
    CHECK(pwl_set(1) == 1, "PERF-68: the option on");
    pwl_test_scene(&s);
    pwl_read(PRESENT_PROFILE_WINDOWS);
    memset(&d, 0, sizeof d);
    pwl_frame_cover(pp, 0);
    cv = pwl_frame(&src, &d);
    CHECK(cv != &src && pwl_frame_cover_list(cl, PWL_COVER_MAX) < 0, "PERF-68: the whole canvas: no cover list");
    for (it = 0; it < 150; it++) {
        int k;
        int64_t al = 0;
        seed = seed * 1103515245u + 12345u;
        k = 1 + (int)((seed >> 8) % 4u);
        memset(&d, 0, sizeof d);
        for (i = 0; i < k; i++) {
            int32_t x;
            int32_t y;
            seed = seed * 1103515245u + 12345u;
            x = (int32_t)((seed >> 8) % 640u);
            seed = seed * 1103515245u + 12345u;
            y = (int32_t)((seed >> 8) % 480u);
            src.px[(size_t)y * 640u + (size_t)x] ^= 0x00F0F0F0u;
            pp[i] = R(x, y, x + 1, y + 1);
            present_rect_union(&d, &pp[i]);
        }
        pwl_frame_cover(pp, k);
        cv = pwl_frame(&src, &d);
        bad += against_model(&s, &src, cv) != 0 || pwl_check(cv) != 0u;
        n = pwl_frame_cover_list(cl, PWL_COVER_MAX);
        listed += n >= 0;
        for (i = 0; i < n; i++) {
            out += cl[i].l < d.l || cl[i].t < d.t || cl[i].r > d.r || cl[i].b > d.b;
            al += (int64_t)(cl[i].r - cl[i].l) * (cl[i].b - cl[i].t);
        }
        narrow += n >= 0 && al < (int64_t)(d.r - d.l) * (d.b - d.t);
    }
    CHECK(bad == 0 && out == 0 && listed == 150 && narrow > 30,
          "PERF-68: composed by the cover: the definition in each (%d bad, %d outside, %d listed, %d narrower)", bad,
          out, listed, narrow);
    /* MODERN-43's parts given as well: they decide, no cover list */
    src.px[300 * 640 + 300] ^= 0x00F0F0F0u;
    pp[0] = R(300, 300, 301, 301);
    d = pp[0];
    pwl_frame_parts(pp, NULL, 1);
    pwl_frame_cover(pp, 1);
    cv = pwl_frame(&src, &d);
    CHECK(pwl_frame_cover_list(cl, PWL_COVER_MAX) < 0 && against_model(&s, &src, cv) == 0,
          "PERF-68: MODERN-43's parts given: no cover list");
    /* a cover serves one pwl_frame */
    src.px[310 * 640 + 310] ^= 0x00F0F0F0u;
    pp[0] = R(310, 310, 311, 311);
    pwl_frame_cover(pp, 1);
    d = R(0, 0, 0, 0);
    (void)pwl_frame(&src, &d);
    d = R(310, 310, 311, 311);
    cv = pwl_frame(&src, &d);
    CHECK(pwl_frame_cover_list(cl, PWL_COVER_MAX) < 0 && against_model(&s, &src, cv) == 0,
          "PERF-68: a cover given once serves one pwl_frame");
    /* a cover without a changed map pixel: trusted, the pixel stays as it was (the canvas stage's fault) */
    src.px[320 * 640 + 320] ^= 0x00F0F0F0u;
    src.px[330 * 640 + 330] ^= 0x00F0F0F0u;
    pp[0] = R(320, 320, 321, 321);
    d = R(320, 320, 331, 331);
    pwl_frame_cover(pp, 1);
    cv = pwl_frame(&src, &d);
    CHECK(against_model(&s, &src, cv) == 1 && pwl_check(cv) != 0u, "PERF-68: a cover missing a pixel is trusted");
    pwl_test_scene(NULL);
    (void)pwl_set(0);
    present_frame_free(&src);
    present_reset();
}

/* DISPLAY-69 (glitch B): the scene taken as the windowless canvas's, its hole rectangles (frame) into r */
static int hole69_take(const PwlScene *s, PresentRect *r)
{
    pwl_test_scene(s);
    pwl_read(PRESENT_PROFILE_WINDOWS);
    return pwl_hole_frame_rects(r, PWL_HOLE_MAX);
}

static int hole69_eq(const PresentRect *a, PresentRect b)
{
    return a->l == b.l && a->t == b.t && a->r == b.r && a->b == b.b;
}

/* the model: canvas point (x, y) shows the map piece's covered client (inside M's canvas rectangle, its frame point
 * in none of the client's visible rectangles, under no float; the Windows graphics' scene) */
static int hole69_in(const PwlScene *s, int32_t x, int32_t y)
{
    const PwlArr *a = pwl_arr();
    const PwlPiece *m = &a->p[PWL_M];
    int32_t fx = x - m->dx;
    int32_t fy = y - m->dy;
    int i;
    if (s->dos || s->snes || !a->active || a->paused || !m->on || s->win[PWL_M].nvis < 0 || fx < m->src.l ||
        fx >= m->src.r || fy < m->src.t || fy >= m->src.b) {
        return 0;
    }
    for (i = 0; i < s->win[PWL_M].nvis; i++) {
        const PresentRect *v = &s->win[PWL_M].vis[i];
        if (fx >= v->l && fx < v->r && fy >= v->t && fy < v->b) {
            return 0;
        }
    }
    for (i = 0; i < a->nfloat; i++) {
        const PwlFloat *f = &a->f[i];
        if (x - f->dx >= f->src.l && x - f->dx < f->src.r && y - f->dy >= f->src.t && y - f->dy < f->src.b) {
            return 0;
        }
    }
    return 1;
}

/* every canvas point against the model: pwl_point_hole (its frame point M's), pwl_point refusing each hole point as
 * before, the hole rectangles r[0 .. n) (frame) holding each hole point once and no other point; the points off,
 * the hole points into *nin */
static uint32_t hole69_points(const PwlScene *s, const PresentRect *r, int n, uint32_t *nin)
{
    const PwlArr *a = pwl_arr();
    uint32_t bad = 0u;
    int32_t x;
    int32_t y;
    *nin = 0u;
    for (y = 0; y < a->ch; y++) {
        for (x = 0; x < a->cw; x++) {
            int32_t fx = -1;
            int32_t fy = -1;
            int part = -1;
            int in = hole69_in(s, x, y);
            int got = pwl_point_hole(x, y, &fx, &fy);
            int cov = 0;
            int i;
            *nin += in ? 1u : 0u;
            if (got != in || (got && (fx != x - a->p[PWL_M].dx || fy != y - a->p[PWL_M].dy))) {
                bad++;
            }
            if (in && pwl_point(x, y, -1, &fx, &fy, &part) != 0) {
                bad++;                            /* pwl_point's contract unchanged: a covered point refused */
            }
            for (i = 0; i < n; i++) {
                int32_t px = x - a->p[PWL_M].dx;
                int32_t py = y - a->p[PWL_M].dy;
                cov += px >= r[i].l && px < r[i].r && py >= r[i].t && py < r[i].b ? 1 : 0;
            }
            if (cov != in) {
                bad++;
            }
        }
    }
    return bad;
}

/* DISPLAY-69 (glitch B, the user's report of 2026-11-26): a bar menu's popup over the map client in the start-up
 * layout (the column left): its hole in M's visible region is the canvas's at M's translation, one column width right
 * of the popup float; pwl_hole_frame_rects gives it (the popup's frame rectangle within the client), pwl_point_hole
 * maps exactly its canvas points, not the float's, the visible map's, the column's or the bar's; a float over part of
 * it leaves that part out; no hole with the column on the right or without it (the float covers its own hole), a
 * dialog anchored at M, the client wholly visible, the DOS or SNES scene */
static void hole69(void)
{
    PwlScene s;
    PresentRect r[PWL_HOLE_MAX];
    const PwlArr *a;
    int32_t fx = 0;
    int32_t fy = 0;
    uint32_t nin = 0u;
    uint32_t bad;
    int part = -1;
    int n;
    present_reset();
    CHECK(pwl_set(1) == 1, "hole: the option on");
    scene_default(&s);
    add_float(&s, R(300, 40, 420, 200));       /* the popup under its bar title, over the client's top */
    s.flbar[0] = 1u;
    s.win[PWL_M].nvis = 3;                     /* the client's visible region around it */
    s.win[PWL_M].vis[0] = R(168, 40, 300, 200);
    s.win[PWL_M].vis[1] = R(420, 40, 621, 200);
    s.win[PWL_M].vis[2] = R(168, 200, 621, 461);
    n = hole69_take(&s, r);
    a = pwl_arr();
    CHECK(pwl_geo_active() && a->p[PWL_M].dx == -8 && a->p[PWL_M].dy == -22 && a->f[0].anchor == PWL_B &&
              a->f[0].dx == -168 && a->f[0].dy == -22,
          "hole: M at (160, 18), the popup with the bar");
    CHECK(n == 1 && hole69_eq(&r[0], R(300, 40, 420, 200)), "hole: the popup's frame rectangle (%d: %d,%d..%d,%d)", n,
          n > 0 ? (int)r[0].l : 0, n > 0 ? (int)r[0].t : 0, n > 0 ? (int)r[0].r : 0, n > 0 ? (int)r[0].b : 0);
    bad = hole69_points(&s, r, n, &nin);
    CHECK(bad == 0u && nin == 120u * 160u,
          "hole: exactly its canvas points (%u), one column width right of the popup, pwl_point refusing them, the "
          "rectangles holding each once (%u off)", (unsigned)nin, (unsigned)bad);
    CHECK(pwl_point_hole(292, 18, &fx, &fy) && fx == 300 && fy == 40 && !pwl_point_hole(291, 18, &fx, &fy) &&
              !pwl_point_hole(412, 18, &fx, &fy) && !pwl_point_hole(300, 178, &fx, &fy),
          "hole: its corner the popup's frame corner, its edges");
    CHECK(!pwl_point_hole(200, 100, &fx, &fy) && pwl_point(200, 100, -1, &fx, &fy, &part) == 1 &&
              part == PWL_PIECES + 0,
          "hole: not the float's pixel over M");
    CHECK(!pwl_point_hole(200, 300, &fx, &fy) && pwl_point(200, 300, -1, &fx, &fy, &part) == 1 && part == PWL_M,
          "hole: not the visible map");
    CHECK(!pwl_point_hole(50, 300, &fx, &fy) && !pwl_point_hole(500, 5, &fx, &fy) &&
              !pwl_point_hole(140, 100, &fx, &fy),
          "hole: not the column, the bar or the float over the column");
    /* the popup's drawing at its core place (a highlight move): only the float's canvas rectangle, not M's covered
     * client (the canvas shows pmap's M there: wl.c hole_holds); damage reaching the visible map keeps M's too */
    {
        PresentRect cr[PWL_PIECES + 1 + PWL_FLOATS];
        int nc = pwl_frame_to_canvas(&(PresentRect){310, 60, 410, 80}, cr, PWL_PIECES + 1 + PWL_FLOATS);
        CHECK(nc == 1 && hole69_eq(&cr[0], R(142, 38, 242, 58)),
              "hole: a highlight move's damage only the float's (%d: %d,%d..%d,%d)", nc, nc > 0 ? (int)cr[0].l : 0,
              nc > 0 ? (int)cr[0].t : 0, nc > 0 ? (int)cr[0].r : 0, nc > 0 ? (int)cr[0].b : 0);
        nc = pwl_frame_to_canvas(&(PresentRect){290, 60, 410, 80}, cr, PWL_PIECES + 1 + PWL_FLOATS);
        CHECK(nc == 2 && hole69_eq(&cr[0], R(282, 38, 402, 58)),
              "hole: damage reaching the visible map: M's rectangle kept whole (%d: %d,%d..%d,%d)", nc,
              nc > 0 ? (int)cr[0].l : 0, nc > 0 ? (int)cr[0].t : 0, nc > 0 ? (int)cr[0].r : 0,
              nc > 0 ? (int)cr[0].b : 0);
    }
    /* a wider popup: its float covers the hole's left part (the canvas shows the float there) */
    s.fl[0] = R(300, 40, 520, 200);
    s.fla[0] = s.fl[0];
    s.win[PWL_M].vis[0] = R(168, 40, 300, 200);
    s.win[PWL_M].vis[1] = R(520, 40, 621, 200);
    n = hole69_take(&s, r);
    bad = hole69_points(&s, r, n, &nin);
    CHECK(n == 1 && hole69_eq(&r[0], R(360, 40, 520, 200)) && bad == 0u && nin == 160u * 160u,
          "hole: less the float over it (%d: %d..%d; %u points, %u off)", n, n > 0 ? (int)r[0].l : 0,
          n > 0 ? (int)r[0].r : 0, (unsigned)nin, (unsigned)bad);
    /* a cascade: the second popup's float lies over the first one's hole */
    s.fl[0] = R(300, 40, 420, 200);
    s.fla[0] = s.fl[0];
    add_float(&s, R(420, 100, 540, 180));
    s.flbar[1] = 1u;
    s.win[PWL_M].nvis = 5;
    s.win[PWL_M].vis[0] = R(168, 40, 300, 200);
    s.win[PWL_M].vis[1] = R(420, 40, 621, 100);
    s.win[PWL_M].vis[2] = R(540, 100, 621, 180);
    s.win[PWL_M].vis[3] = R(420, 180, 621, 200);
    s.win[PWL_M].vis[4] = R(168, 200, 621, 461);
    n = hole69_take(&s, r);
    bad = hole69_points(&s, r, n, &nin);
    CHECK(n == 3 && hole69_eq(&r[0], R(300, 40, 420, 100)) && hole69_eq(&r[1], R(380, 100, 540, 180)) &&
              hole69_eq(&r[2], R(300, 180, 420, 200)) && bad == 0u && nin == 22400u,
          "hole: a cascade's two popups, the second's float over the first's hole (%d rectangles, %u points, %u off)",
          n, (unsigned)nin, (unsigned)bad);
    CHECK(pwl_point_hole(292 + 120, 100 - 22, &fx, &fy) && fx == 420 && fy == 100 &&
              !pwl_point_hole(292 + 120, 99 - 22, &fx, &fy),
          "hole: the second popup's corner");
    CHECK(pwl_hole_frame_rects(r, 2) == -1, "hole: more rectangles than asked: -1");
    s.nfloat = 1;
    s.win[PWL_M].nvis = 3;
    s.win[PWL_M].vis[0] = R(168, 40, 300, 200);
    s.win[PWL_M].vis[1] = R(420, 40, 621, 200);
    s.win[PWL_M].vis[2] = R(168, 200, 621, 461);
    /* the DOS and SNES scenes: their covered parts are their own */
    s.dos = 1u;
    n = hole69_take(&s, r);
    CHECK(n == 0 && hole69_points(&s, r, n, &nin) == 0u && nin == 0u, "hole: none in the DOS scene");
    s.dos = 0u;
    s.snes = 1u;
    n = hole69_take(&s, r);
    CHECK(n == 0 && hole69_points(&s, r, n, &nin) == 0u && nin == 0u, "hole: none in the SNES scene");
    s.snes = 0u;
    /* no column: M and the bar move alike, the popup covers its own hole */
    s.win[PWL_W].ok = 0u;
    s.win[PWL_S].ok = 0u;
    n = hole69_take(&s, r);
    CHECK(pwl_geo_active() && pwl_arr()->p[PWL_M].dx == pwl_arr()->p[PWL_B].dx && n == 0 &&
              hole69_points(&s, r, n, &nin) == 0u && nin == 0u,
          "hole: none without the column (%d)", n);
    /* the client wholly visible (no popup over it) */
    scene_default(&s);
    n = hole69_take(&s, r);
    CHECK(n == 0 && hole69_points(&s, r, n, &nin) == 0u && nin == 0u, "hole: none, the client visible");
    s.win[PWL_M].nvis = -1;
    CHECK(hole69_take(&s, r) == 0, "hole: none, the client's region whole (nvis -1)");
    /* a dialog over the map anchored at M: it covers its own hole */
    scene_default(&s);
    add_float(&s, R(300, 250, 450, 350));
    s.win[PWL_M].nvis = 4;
    s.win[PWL_M].vis[0] = R(168, 40, 621, 250);
    s.win[PWL_M].vis[1] = R(168, 250, 300, 350);
    s.win[PWL_M].vis[2] = R(450, 250, 621, 350);
    s.win[PWL_M].vis[3] = R(168, 350, 621, 461);
    n = hole69_take(&s, r);
    CHECK(pwl_arr()->f[0].anchor == PWL_M && n == 0 && hole69_points(&s, r, n, &nin) == 0u && nin == 0u,
          "hole: none for a dialog anchored at M (%d)", n);
    /* the column on the right: the bar and M move alike */
    memset(&s, 0, sizeof s);
    s.fw = 640;
    s.fh = 480;
    win(&s.win[PWL_M], R(0, 0, 475, 480), R(3, 40, 456, 461));
    win(&s.win[PWL_W], R(474, 0, 640, 127), R(477, 22, 637, 124));
    win(&s.win[PWL_S], R(474, 126, 640, 458), R(477, 148, 637, 455));
    s.win[PWL_W].hwnd = 2u;
    s.win[PWL_S].hwnd = 3u;
    s.bar = R(3, 22, 472, 40);
    s.nbarvis = 1;
    s.barvis[0] = s.bar;
    add_float(&s, R(135, 40, 255, 200));
    s.flbar[0] = 1u;
    s.win[PWL_M].nvis = 3;
    s.win[PWL_M].vis[0] = R(3, 40, 135, 200);
    s.win[PWL_M].vis[1] = R(255, 40, 456, 200);
    s.win[PWL_M].vis[2] = R(3, 200, 456, 461);
    n = hole69_take(&s, r);
    CHECK(pwl_geo_active() && !pwl_arr()->left && n == 0 && hole69_points(&s, r, n, &nin) == 0u && nin == 0u,
          "hole: none with the column on the right (%d)", n);
    pwl_test_scene(NULL);
    (void)pwl_set(0);
    CHECK(pwl_hole_frame_rects(r, PWL_HOLE_MAX) == 0 && !pwl_point_hole(300, 100, &fx, &fy),
          "hole: none with the option off");
    pwl_reset();
    present_reset();
}
#endif

/* PARITY-WM (wl.h PwlArr.s_xl; the user's direction of 2026-11-24, NW-09c's rule in windowless play): the Status
 * window after its first move (the core's track limit 1218:05D6: 163 wide, a 157-pixel client) beside the World Map's
 * 160-pixel client; and the layout of a civ.prf written with 4-pixel frames (World Map 168 wide: 162, Status 157) */
static void parity_wm(void)
{
    PwlScene s;
    PwlScene d0;
    PwlArr a;
    PwlArr b;
    PresentFrame src;
    PresentRect d;
    PresentRect tf[2];
    const PresentFrame *cv;
    int32_t fx = 0;
    int32_t fy = 0;
    int32_t y;
    int part = -9;
    int n;
    uint32_t bad = 0u;
    /* the arrangement */
    scene_default(&d0);
    pwl_arrange(&d0, &b);
    CHECK(b.s_xl == 0 && b.s_xr == 0, "equal clients: no added columns");
    scene_default(&s);
    win(&s.win[PWL_S], R(0, 126, 163, 458), R(3, 148, 160, 455));
    s.win[PWL_S].hwnd = 3u;
    pwl_arrange(&s, &a);
    CHECK(a.s_xl == 1 && a.s_xr == 2, "S 157 beside W 160: 1 column left, 2 right (%d, %d)", (int)a.s_xl, (int)a.s_xr);
    CHECK(a.p[PWL_S].dx == b.p[PWL_S].dx + 1 && a.p[PWL_S].dy == b.p[PWL_S].dy, "S stands 1 column into the column");
    CHECK(a.cw == b.cw && a.ch == b.ch && a.p[PWL_M].dx == b.p[PWL_M].dx && a.p[PWL_M].dy == b.p[PWL_M].dy &&
              a.p[PWL_W].dx == b.p[PWL_W].dx && a.p[PWL_W].dy == b.p[PWL_W].dy && a.s_ext == b.s_ext,
          "the canvas, M and W are as with equal clients");
    /* a float over S moves with it */
    add_float(&s, R(20, 300, 100, 340));
    pwl_arrange(&s, &a);
    CHECK(a.nfloat == 1 && a.f[0].anchor == PWL_S && a.f[0].dx == a.p[PWL_S].dx, "a float over S moves with S");
    s.nfloat = 0;
    /* the World Map narrower than Status, or hidden: Status at its own width, W never widened */
    {
        PwlScene t = s;
        PwlArr c;
        win(&t.win[PWL_W], R(0, 0, 150, 127), R(3, 22, 147, 124));
        t.win[PWL_W].hwnd = 2u;
        pwl_arrange(&t, &c);
        CHECK(c.s_xl == 0 && c.s_xr == 0 && c.p[PWL_S].dx == -3 && c.p[PWL_W].dx == -3 &&
                  c.p[PWL_M].dx == 157 - 168, "a narrower World Map: no added columns, the column S's width");
        t.win[PWL_W].ok = 0u;
        pwl_arrange(&t, &c);
        CHECK(c.s_xl == 0 && c.s_xr == 0 && c.p[PWL_S].dx == -3, "the World Map hidden: no added columns");
        /* a civ.prf of 4-pixel frames: World Map 168 wide (a 162-pixel client), Status 163 (157) */
        t = s;
        win(&t.win[PWL_W], R(0, 0, 168, 132), R(3, 22, 165, 129));
        t.win[PWL_W].hwnd = 2u;
        win(&t.win[PWL_M], R(168, 0, 640, 480), R(171, 40, 621, 461));
        t.bar = R(171, 22, 637, 40);
        t.barvis[0] = t.bar;
        pwl_arrange(&t, &c);
        CHECK(c.s_xl == 2 && c.s_xr == 3 && c.p[PWL_S].dx == -3 + 2 && c.p[PWL_M].dx == 162 - 171,
              "S 157 beside W 162: 2 columns left, 3 right (%d, %d)", (int)c.s_xl, (int)c.s_xr);
    }
    /* the composition */
    present_reset();
    present_frame_init(&src, 640, 480);
    fill_src(&src, 23u);
    CHECK(pwl_set(1) == 1, "the option on");
    pwl_test_scene(&s);
    pwl_read(PRESENT_PROFILE_WINDOWS);
    memset(&d, 0, sizeof d);
    cv = pwl_frame(&src, &d);
    pwl_arrange(&s, &a);
    CHECK(cv != &src && pwl_showing() && cv->w == 613 && cv->h == 439, "the canvas is the frame");
    CHECK(against_model(&s, &src, cv) == 0, "every canvas pixel as the definition");
    CHECK(pwl_check(cv) == 0u, "pwl_check: no mismatch");
    for (y = 120; y < 439; y++) {                 /* S's canvas rows: 120 .. the canvas's bottom */
        int32_t gx = 0;
        int32_t gy = 0;
        int gp = -1;
        if (pwl_point(1, y, -1, &gx, &gy, &gp) != 1 || gp != PWL_S || gx != 3) {
            bad++;
            continue;
        }
        bad += cv->px[(size_t)y * 613u + 0u] != src.px[(size_t)gy * 640u + 3u] ? 1u : 0u;
        bad += cv->px[(size_t)y * 613u + 1u] != src.px[(size_t)gy * 640u + 3u] ? 1u : 0u;
        bad += cv->px[(size_t)y * 613u + 157u] != src.px[(size_t)gy * 640u + 159u] ? 1u : 0u;
        bad += cv->px[(size_t)y * 613u + 158u] != src.px[(size_t)gy * 640u + 159u] ? 1u : 0u;
        bad += cv->px[(size_t)y * 613u + 159u] != src.px[(size_t)gy * 640u + 159u] ? 1u : 0u;
        bad += cv->px[(size_t)y * 613u + 0u] == 0u ? 1u : 0u;
    }
    CHECK(bad == 0u, "S's rows: column 0 its first column, columns 158 and 159 its last, none black (%u)", (unsigned)bad);
    /* points */
    CHECK(pwl_point(0, 200, -1, &fx, &fy, &part) == 1 && fx == 3 && fy == 228 && part == PWL_S,
          "a point in the added left column is S's first column (%d, %d)", (int)fx, (int)fy);
    CHECK(pwl_point(159, 200, -1, &fx, &fy, &part) == 1 && fx == 159 && fy == 228 && part == PWL_S,
          "a point in the added right columns is S's last column (%d, %d)", (int)fx, (int)fy);
    CHECK(pwl_point(1, 200, -1, &fx, &fy, &part) == 1 && fx == 3 && pwl_point(2, 200, -1, &fx, &fy, &part) == 1 &&
              fx == 4, "S's own columns follow, one to one");
    CHECK(pwl_point(160, 200, -1, &fx, &fy, &part) == 1 && part == PWL_M, "the map begins where it did");
    /* damage in S's first and last column reaches the added columns */
    for (y = 200; y < 210; y++) {
        src.px[(size_t)y * 640u + 3u] ^= 0x00FFFFFFu;
    }
    d = R(3, 200, 4, 210);
    cv = pwl_frame(&src, &d);
    CHECK(d.l == 0 && d.r == 2 && d.t == 172 && d.b == 182, "first column damage: canvas columns 0..1 (%d..%d)",
          (int)d.l, (int)d.r);
    CHECK(against_model(&s, &src, cv) == 0, "the canvas after the first column changed");
    for (y = 200; y < 210; y++) {
        src.px[(size_t)y * 640u + 159u] ^= 0x00FFFFFFu;
    }
    d = R(159, 200, 160, 210);
    cv = pwl_frame(&src, &d);
    CHECK(d.l == 157 && d.r == 160, "last column damage: canvas columns 157..159 (%d..%d)", (int)d.l, (int)d.r);
    CHECK(against_model(&s, &src, cv) == 0, "the canvas after the last column changed");
    for (y = 440; y < 443; y++) {                 /* the band (rows 411..442): the inserted rows follow */
        src.px[(size_t)y * 640u + 159u] ^= 0x00FFFFFFu;
    }
    d = R(159, 440, 160, 443);
    cv = pwl_frame(&src, &d);
    CHECK(d.r == 160 && against_model(&s, &src, cv) == 0, "the band's last column: the inserted rows' added columns");
    CHECK(pwl_check(cv) == 0u, "pwl_check after the damage");
    /* a window over S's right part: the covered rows are black in the added columns too */
    add_float(&s, R(120, 200, 420, 300));
    s.win[PWL_S].nvis = 3;
    s.win[PWL_S].vis[0] = R(3, 148, 160, 200);
    s.win[PWL_S].vis[1] = R(3, 300, 160, 455);
    s.win[PWL_S].vis[2] = R(3, 200, 120, 300);
    s.win[PWL_M].nvis = 2;
    s.win[PWL_M].vis[0] = R(168, 40, 621, 200);
    s.win[PWL_M].vis[1] = R(168, 300, 621, 461);
    pwl_test_scene(&s);
    pwl_read(PRESENT_PROFILE_WINDOWS);
    memset(&d, 0, sizeof d);
    cv = pwl_frame(&src, &d);
    CHECK(against_model(&s, &src, cv) == 0, "the canvas with a window over S's right part");
    CHECK(cv->px[175u * 613u + 1u] == src.px[(size_t)(175 + 28) * 640u + 3u] && cv->px[175u * 613u + 0u] ==
              cv->px[175u * 613u + 1u], "left of the covered part S's first column still shows");
    s.nfloat = 0;
    s.win[PWL_S].nvis = 1;
    s.win[PWL_S].vis[0] = s.win[PWL_S].cr;
    s.win[PWL_M].nvis = 1;
    s.win[PWL_M].vis[0] = s.win[PWL_M].cr;
    pwl_test_scene(&s);
    pwl_read(PRESENT_PROFILE_WINDOWS);
    memset(&d, 0, sizeof d);
    cv = pwl_frame(&src, &d);
    CHECK(against_model(&s, &src, cv) == 0, "the canvas after the window went");
    /* a DOS re-skin box over S's first columns, anchored at M (moved otherwise than S): black in the added column */
    add_float(&s, R(3, 300, 420, 350));
    s.flbox[0] = 1u;
    pwl_test_scene(&s);
    pwl_read(PRESENT_PROFILE_DOS);
    memset(&d, 0, sizeof d);
    cv = pwl_frame(&src, &d);
    pwl_arrange(&s, &a);
    CHECK(a.f[0].anchor == PWL_M && a.f[0].dx != a.p[PWL_S].dx, "the box is anchored at M (%d)", (int)a.f[0].anchor);
    CHECK(against_model(&s, &src, cv) == 0, "the canvas with a re-skin box over S's edge");
    CHECK(pwl_check(cv) == 0u, "pwl_check with the box");
    s.nfloat = 0;
    s.flbox[0] = 0u;
    pwl_test_scene(&s);
    pwl_read(PRESENT_PROFILE_WINDOWS);
    memset(&d, 0, sizeof d);
    cv = pwl_frame(&src, &d);
    CHECK(against_model(&s, &src, cv) == 0, "the canvas after the box went");
    /* the tool rectangles (MODERN-56): S as wide as W */
    n = pwl_tool_canvas(tf);
    CHECK((n & 0xFF) == 2 && tf[1].l == tf[0].l && tf[1].r == tf[0].r && tf[0].r - tf[0].l == 160,
          "the tool rectangles: S as wide as W (%d..%d, %d..%d)", (int)tf[0].l, (int)tf[0].r, (int)tf[1].l,
          (int)tf[1].r);
    /* the Status client as wide as the World Map's again: the columns go, composed whole */
    pwl_test_scene(&d0);
    pwl_read(PRESENT_PROFILE_WINDOWS);
    memset(&d, 0, sizeof d);
    cv = pwl_frame(&src, &d);
    CHECK(d.l == 0 && d.t == 0 && d.r == 613 && d.b == 439 && against_model(&d0, &src, cv) == 0,
          "equal clients again: the whole canvas composed, as the definition");
    pwl_test_scene(NULL);
    (void)pwl_set(0);
    present_frame_free(&src);
    present_reset();
}

int main(int argc, char **argv)
{
    (void)argv;
    if (argc < 3) {
        fprintf(stderr, "usage: test_wl <gamedata> <outdir>\n");
        return 2;
    }
    arrangement();
    map_left();                                   /* DISPLAY-69 (F359 amended) */
    floats();
    wl3_pure();                                   /* extension WL3 */
#if CIV_OBSERVER
    composition();
    m43_parts();                                  /* MODERN-43 */
    m44_regions();                                /* MODERN-44 */
    p68_cover();                                  /* PERF-68 (step 4) */
    hole69();                                     /* DISPLAY-69 (glitch B) */
    dos_box();                                    /* extension D7g3 */
    wl2();                                        /* extension WL2 */
    bar69();                                      /* DISPLAY-69 (N) */
    facade();
    wl3_facade();                                 /* extension WL3 */
    wl4();                                        /* extension WL4 */
    wl5();                                        /* extension WL5 */
    wl6();                                        /* extension WL6 */
    cur1();                                       /* extension CUR1 */
    parity_wm();                                  /* PARITY-WM */
#else
    CHECK(pwl_set(1) == 0 && present_set_windowless(1) == 0 && !present_windowless(),
          "CIV_OBSERVER 0 refuses the windowless play mode");
#endif
    printf("test_wl: %s (%d checks, %d failures)\n", g_fail ? "FAIL" : "PASS", g_checks, g_fail);
    return g_fail ? 1 : 0;
}
