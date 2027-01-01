/*
 * test_ppop.c - MODERN-47's popup layer (present/ppop.h; docs/ext-POPUP-record.md): the transform's fit (the largest
 * factor up to the option's at which the popups' rectangle fits the client, scaled about the anchor and moved the
 * least into the client: the magnified rectangle always contains the 1:1 one), its inverse (every magnified pixel
 * maps back into the block it belongs to), the view rectangles of the OS native windows, the copy into the window's
 * picture (identity outside, the nearest-neighbour magnification inside, the exclusions 1:1 above it, the held pixels
 * left), the damage (a change of the 1:1 picture copied through its pieces equals the whole copy again), and the
 * presentation's option (present_set_popup_scale's range; the input left alone while the layer is off).  Synthetic
 * pictures only; no original data.
 *
 * Usage: test_ppop <gamedata> <outdir>
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../present/frame.h"
#include "../present/ppop.h"
#include "../present/present.h"
#include "../present/scale.h"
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

#define CW 320
#define CH 200

static uint32_t g_rng = 12345u;

static uint32_t rnd(void)
{
    g_rng = g_rng * 1103515245u + 12345u;
    return (g_rng >> 8) & 0xFFFFFFu;
}

static int32_t rnd_in(int32_t lo, int32_t hi)        /* [lo, hi) */
{
    return hi <= lo ? lo : lo + (int32_t)(rnd() % (uint32_t)(hi - lo));
}

static PresentRect rc(int32_t l, int32_t t, int32_t r, int32_t b)
{
    PresentRect x;
    x.l = l;
    x.t = t;
    x.r = r;
    x.b = b;
    return x;
}

static int inside(const PresentRect *a, const PresentRect *b)   /* a within b */
{
    return a->l >= b->l && a->t >= b->t && a->r <= b->r && a->b <= b->b;
}

static int eq(const PresentRect *a, const PresentRect *b)
{
    return a->l == b->l && a->t == b->t && a->r == b->r && a->b == b->b;
}

/* the fit: the examples worked by hand, then a sweep of the invariants */
static void fit(void)
{
    PpopXf x;
    PresentRect b = rc(400, 300, 500, 350);
    PresentRect c = rc(0, 0, 1000, 700);
    int i;
    ppop_fit(&x, &b, 450, 325, 1000, 700, 2);
    CHECK(x.n == 2 && eq(&x.src, &b) && x.dst.l == 350 && x.dst.t == 275 && x.dst.r == 550 && x.dst.b == 375,
          "2x about the centre: dst %d,%d,%d,%d", (int)x.dst.l, (int)x.dst.t, (int)x.dst.r, (int)x.dst.b);
    ppop_fit(&x, &b, 450, 325, 1000, 700, 3);
    CHECK(x.n == 3 && x.dst.l == 299 && x.dst.t == 249 && x.dst.r == 599 && x.dst.b == 399,
          "3x about the centre: dst %d,%d,%d,%d", (int)x.dst.l, (int)x.dst.t, (int)x.dst.r, (int)x.dst.b);
    b = rc(100, 100, 500, 400);                        /* 400 x 300: 3x is 1200 wide, 2x fits */
    ppop_fit(&x, &b, 300, 250, 1000, 700, 3);
    CHECK(x.n == 2 && x.dst.r - x.dst.l == 800 && x.dst.b - x.dst.t == 600 && inside(&x.dst, &c) && inside(&b, &x.dst),
          "the largest factor that fits: 2 (n %d)", x.n);
    b = rc(100, 100, 700, 500);                        /* 600 x 400: no factor fits */
    ppop_fit(&x, &b, 400, 300, 1000, 700, 3);
    CHECK(x.n == 1 && eq(&x.dst, &b) && eq(&x.src, &b), "nothing fits: the layer off (n %d)", x.n);
    b = rc(0, 0, 100, 100);                            /* at the corner: moved the least into the client */
    ppop_fit(&x, &b, 50, 50, 1000, 700, 3);
    CHECK(x.n == 3 && x.dst.l == 0 && x.dst.t == 0 && x.dst.r == 300 && x.dst.b == 300, "the top left corner");
    b = rc(900, 600, 1000, 700);
    ppop_fit(&x, &b, 950, 650, 1000, 700, 3);
    CHECK(x.n == 3 && x.dst.r == 1000 && x.dst.b == 700 && x.dst.l == 700 && x.dst.t == 400, "the bottom right corner");
    b = rc(-50, -20, 80, 60);                          /* partly off the client: clipped first */
    ppop_fit(&x, &b, 10, 10, 1000, 700, 2);
    CHECK(x.n == 2 && x.src.l == 0 && x.src.t == 0 && x.src.r == 80 && x.src.b == 60 && inside(&x.src, &x.dst),
          "clipped to the client");
    ppop_fit(&x, NULL, 0, 0, 1000, 700, 3);
    CHECK(x.n == 1, "no popups: off");
    b = rc(400, 300, 500, 350);
    ppop_fit(&x, &b, 0, 0, 1000, 700, 2);              /* the anchor clamped into b */
    CHECK(x.n == 2 && inside(&b, &x.dst), "an anchor outside clamped into the popups");
    ppop_fit(&x, &b, 450, 325, 1000, 700, 9);
    CHECK(x.n == PPOP_SCALE_MAX, "the factor at most PPOP_SCALE_MAX");
    for (i = 0; i < 20000; i++) {                       /* the invariants */
        int32_t cw = rnd_in(40, 1200);
        int32_t ch = rnd_in(40, 900);
        int32_t l = rnd_in(-20, cw);
        int32_t t = rnd_in(-20, ch);
        int32_t r = l + rnd_in(1, cw / 2 + 2);
        int32_t bb = t + rnd_in(1, ch / 2 + 2);
        int n = (int)rnd_in(1, 4);
        PresentRect cl;
        PresentRect s;
        int ok;
        b = rc(l, t, r, bb);
        cl = rc(0, 0, cw, ch);
        ppop_fit(&x, &b, rnd_in(l - 5, r + 5), rnd_in(t - 5, bb + 5), cw, ch, n);
        s = b;
        present_rect_clip(&s, cw, ch);
        if (present_rect_empty(&s)) {
            ok = x.n == 1;
        } else {
            ok = eq(&x.src, &s) && x.n >= 1 && x.n <= n && inside(&x.src, &x.dst) && inside(&x.dst, &cl) &&
                 x.dst.r - x.dst.l == x.n * (s.r - s.l) && x.dst.b - x.dst.t == x.n * (s.b - s.t);
            /* the largest factor: one more would not fit */
            ok = ok && (x.n == n || (int64_t)(x.n + 1) * (s.r - s.l) > cw || (int64_t)(x.n + 1) * (s.b - s.t) > ch);
        }
        if (!ok) {
            CHECK(0, "sweep %d: b %d,%d,%d,%d client %dx%d n %d: got n %d dst %d,%d,%d,%d", i, (int)l, (int)t, (int)r,
                  (int)bb, (int)cw, (int)ch, n, x.n, (int)x.dst.l, (int)x.dst.t, (int)x.dst.r, (int)x.dst.b);
            break;
        }
    }
    CHECK(i == 20000, "the fit's invariants over 20000 cases");
    {
        PpopXf z;
        PpopXf one;
        PpopXf two;
        PresentRect pb = rc(10, 10, 50, 30);
        memset(&z, 0, sizeof z);              /* a cleared transform (n 0) */
        ppop_fit(&one, NULL, 0, 0, CW, CH, 2);
        ppop_fit(&two, &pb, 30, 20, CW, CH, 2);
        CHECK(!ppop_differ(&z, &one) && !ppop_differ(&one, &z) && ppop_differ(&one, &two) && ppop_differ(&z, &two) &&
                  !ppop_differ(&two, &two),
              "differ: the identities equal (n 0 or 1), a magnifying transform differs from them");
    }
}

/* the inverse, the rectangles both ways, the view rectangles */
static void inverse(void)
{
    PpopXf x;
    PresentRect b = rc(37, 41, 91, 77);
    PresentRect v;
    PresentRect m;
    int32_t hx = 0;
    int32_t hy = 0;
    int bad = 0;
    int32_t sx = -1;
    int32_t sy = -1;
    ppop_fit(&x, &b, 60, 60, CW, CH, 3);
    CHECK(x.n == 3, "the inverse's transform at 3x");
    for (hy = 0; hy < CH && !bad; hy++) {
        for (hx = 0; hx < CW && !bad; hx++) {
            int in = hx >= x.dst.l && hx < x.dst.r && hy >= x.dst.t && hy < x.dst.b;
            int k = ppop_inv(&x, hx, hy, &sx, &sy, 0);
            if (k != in) {
                bad = 1;
            } else if (in) {
                PresentRect p = rc(sx, sy, sx + 1, sy + 1);
                ppop_fwd_rect(&x, &p, &m);
                bad = sx < b.l || sx >= b.r || sy < b.t || sy >= b.b || hx < m.l || hx >= m.r || hy < m.t ||
                      hy >= m.b || m.r - m.l != 3 || m.b - m.t != 3;
            }
        }
    }
    CHECK(!bad, "every magnified pixel back into its block (bad at %d,%d)", (int)hx, (int)hy);
    CHECK(ppop_inv(&x, x.dst.l - 4, x.dst.t - 7, &sx, &sy, 1) && sx == b.l - 2 && sy == b.t - 3,
          "always: a point left of and above dst (a latched drag): %d,%d", (int)sx, (int)sy);
    CHECK(!ppop_inv(&x, x.dst.l - 1, x.dst.t, &sx, &sy, 0), "outside dst: not mapped");
    v = rc(40, 50, 60, 70);
    ppop_inv_rect(&x, &x.dst, &m);
    CHECK(eq(&m, &b), "the inverse of dst: src");
    m = v;
    CHECK(ppop_view_rect(&x, &m) && m.l == x.dst.l + 9 && m.t == x.dst.t + 27 && m.r == x.dst.l + 69 &&
              m.b == x.dst.t + 87, "a body in src: its magnified place");
    m = rc(30, 50, 60, 70);
    CHECK(!ppop_view_rect(&x, &m) && m.l == 30, "a rectangle beyond src: unchanged");
    ppop_fit(&x, NULL, 0, 0, CW, CH, 3);
    CHECK(!ppop_inv(&x, 10, 10, &sx, &sy, 1) && !ppop_view_rect(&x, &v), "off: no mapping");
}

/* the whole copy, by the definition */
static void copy_ref(const PpopXf *x, const PresentRect *ex, int nex, const uint32_t *work, uint32_t *view)
{
    int32_t hx;
    int32_t hy;
    for (hy = 0; hy < CH; hy++) {
        for (hx = 0; hx < CW; hx++) {
            int32_t sx = hx;
            int32_t sy = hy;
            int e = 0;
            int i;
            for (i = 0; i < nex; i++) {
                e = e || (hx >= ex[i].l && hx < ex[i].r && hy >= ex[i].t && hy < ex[i].b);
            }
            if (!e) {
                (void)ppop_inv(x, hx, hy, &sx, &sy, 0);
            }
            view[hy * CW + hx] = work[sy * CW + sx];
        }
    }
}

static void copy(void)
{
    static uint32_t work[CW * CH];
    static uint32_t view[CW * CH];
    static uint32_t want[CW * CH];
    PpopXf x;
    PresentRect b = rc(70, 50, 150, 110);
    PresentRect all = rc(0, 0, CW, CH);
    PresentRect ex[2];
    PresentRect hold = rc(80, 60, 110, 70);             /* (meets the drop-down too) */
    int i;
    int bad;
    for (i = 0; i < CW * CH; i++) {
        work[i] = rnd();
    }
    ex[0] = rc(100, 40, 130, 90);                        /* a drop-down over the magnified popup */
    ex[1] = rc(5, 5, 20, 20);                             /* one outside dst: no effect */
    ppop_fit(&x, &b, 110, 80, CW, CH, 2);
    CHECK(x.n == 2, "the copy's transform at 2x");
    memset(view, 0, sizeof view);
    ppop_copy(&x, ex, 2, work, view, CW, CH, &all, NULL);
    copy_ref(&x, ex, 1, work, want);
    CHECK(memcmp(view, want, sizeof view) == 0, "the whole copy: identity outside, magnified inside, the drop-down 1:1");
    /* held pixels: those whose source lies in hold stay as they were */
    for (i = 0; i < CW * CH; i++) {
        view[i] = 0xABCDEFu;
    }
    ppop_copy(&x, ex, 1, work, view, CW, CH, &all, &hold);
    bad = 0;
    for (i = 0; i < CW * CH && !bad; i++) {
        int32_t hx = i % CW;
        int32_t hy = i / CW;
        int32_t sx = hx;
        int32_t sy = hy;
        int e = hx >= ex[0].l && hx < ex[0].r && hy >= ex[0].t && hy < ex[0].b;
        int held;
        if (!e) {
            (void)ppop_inv(&x, hx, hy, &sx, &sy, 0);
        }
        held = sx >= hold.l && sx < hold.r && sy >= hold.t && sy < hold.b;
        bad = held ? view[i] != 0xABCDEFu : view[i] != work[sy * CW + sx];
    }
    CHECK(!bad, "the held pixels' sources left as they were");
    /* off: the identity */
    ppop_fit(&x, NULL, 0, 0, CW, CH, 2);
    memset(view, 0, sizeof view);
    ppop_copy(&x, NULL, 0, work, view, CW, CH, &all, NULL);
    CHECK(memcmp(view, work, sizeof view) == 0, "off: the identity copy");
}

/* the damage: the pieces of a change copied again give the whole copy of the changed picture */
static void damage(void)
{
    static uint32_t work[CW * CH];
    static uint32_t view[CW * CH];
    static uint32_t want[CW * CH];
    PresentRect all = rc(0, 0, CW, CH);
    PresentRect ex[1];
    int i;
    int t;
    int bad = 0;
    for (i = 0; i < CW * CH; i++) {
        work[i] = rnd();
    }
    for (t = 0; t < 300 && !bad; t++) {
        PpopXf x;
        PresentRect b;
        PresentRect o;
        PresentRect parts[5 + 1];
        int np;
        int32_t l = rnd_in(0, CW - 10);
        int32_t tp = rnd_in(0, CH - 10);
        int nex = (int)(rnd() & 1u);
        int32_t y;
        b = rc(l, tp, l + rnd_in(4, 90), tp + rnd_in(4, 60));
        ppop_fit(&x, &b, rnd_in(b.l, b.r), rnd_in(b.t, b.b), CW, CH, (int)rnd_in(1, 4));
        ex[0] = rc(rnd_in(0, CW), rnd_in(0, CH), 0, 0);
        ex[0].r = ex[0].l + rnd_in(1, 60);
        ex[0].b = ex[0].t + rnd_in(1, 60);
        if (x.n > 1 && !(ex[0].l < x.dst.r && x.dst.l < ex[0].r && ex[0].t < x.dst.b && x.dst.t < ex[0].b)) {
            nex = 0;                                      /* (pop_target keeps the ones that meet dst) */
        }
        ppop_copy(&x, ex, nex, work, view, CW, CH, &all, NULL);
        o = rc(rnd_in(-10, CW), rnd_in(-10, CH), 0, 0);
        o.r = o.l + rnd_in(1, 120);
        o.b = o.t + rnd_in(1, 90);
        present_rect_clip(&o, CW, CH);
        for (y = o.t; y < o.b; y++) {                     /* the 1:1 picture changes in o */
            int32_t xx;
            for (xx = o.l; xx < o.r; xx++) {
                work[y * CW + xx] = rnd();
            }
        }
        np = ppop_damage(&x, ex, nex, &o, parts);
        for (i = 0; i < np; i++) {
            ppop_copy(&x, ex, nex, work, view, CW, CH, &parts[i], NULL);
        }
        copy_ref(&x, ex, nex, work, want);
        bad = memcmp(view, want, sizeof view) != 0 || np > 5 + nex;
        if (bad) {
            printf("  damage case %d: n %d dst %d,%d,%d,%d o %d,%d,%d,%d nex %d\n", t, x.n, (int)x.dst.l,
                   (int)x.dst.t, (int)x.dst.r, (int)x.dst.b, (int)o.l, (int)o.t, (int)o.r, (int)o.b, nex);
        }
    }
    CHECK(!bad, "a change's damage pieces copied give the whole copy (300 cases)");
}

/* the presentation's option: its range, and the input left alone while the layer is off */
static void option(void)
{
    int32_t sx = 7;
    int32_t sy = 9;
    PresentRect v = rc(1, 2, 3, 4);
    CHECK(present_popup_scale() == 1, "the option starts at 1x");
    CHECK(present_set_popup_scale(2) == 2 && present_popup_scale() == 2, "2x");
    CHECK(present_set_popup_scale(5) == 3 && present_set_popup_scale(0) == 1, "the range 1..3");
    (void)present_set_popup_scale(3);
    CHECK(!present_pop_point(100, 100, &sx, &sy, 0) && !present_pop_point(100, 100, &sx, &sy, 1) && sx == 7 &&
              sy == 9 && !present_pop_tracking() && !present_pop_view_rect(&v) && v.l == 1,
          "no view, no popups: the input and the native windows as they are");
    present_pop_raw(1);
    present_pop_raw(0);
    present_pop_raw(0);                                   /* (never below none) */
    (void)present_set_popup_scale(1);
}

/* MODERN-48: the magnified layout (every client pixel of dst shows the frame point its src pixel showed, at n times
 * the scale), the frame rectangle under a client rectangle, and the copy less the exclusions */
static int32_t fcol(const PresentLayout *L, int32_t x, int32_t w, int32_t sw, int32_t o)
{
    int64_t a = (int64_t)(x - o) * w;
    (void)L;
    return (int32_t)(a >= 0 ? a / sw : -((-a + sw - 1) / sw));
}

static void sharp(void)
{
    int t;
    int bad = 0;
    int badr = 0;
    int badc = 0;
    static uint32_t from[CW * CH];
    static uint32_t view[CW * CH];
    static uint32_t want[CW * CH];
    for (t = 0; t < 2000 && !bad; t++) {
        PresentLayout L;
        PresentLayout Lp;
        PpopXf x;
        PresentRect b;
        int32_t k = rnd_in(1, 3);
        int32_t hx;
        int32_t hy;
        memset(&L, 0, sizeof L);
        L.cw = CW;
        L.ch = CH;
        L.w = rnd_in(40, CW / k + 1);
        L.h = rnd_in(30, CH / k + 1);
        L.sw = L.w * k;
        L.sh = L.h * k;
        L.ox = rnd_in(-20, CW - L.sw + 1);
        L.oy = rnd_in(-20, CH - L.sh + 1);
        L.kx = k;
        L.ky = k;
        L.an = L.ad = 1;
        b = rc(rnd_in(0, CW - 10), rnd_in(0, CH - 10), 0, 0);
        b.r = b.l + rnd_in(1, 90);
        b.b = b.t + rnd_in(1, 70);
        ppop_fit(&x, &b, rnd_in(b.l, b.r), rnd_in(b.t, b.b), CW, CH, rnd_in(1, 4));
        ppop_layout(&x, &L, &Lp);
        if (x.n <= 1) {
            bad = memcmp(&L, &Lp, sizeof L) != 0;
            continue;
        }
        bad = Lp.sw != L.sw * x.n || Lp.sh != L.sh * x.n || Lp.kx != k * x.n || Lp.w != L.w;
        for (hy = x.dst.t; hy < x.dst.b && !bad; hy++) {
            for (hx = x.dst.l; hx < x.dst.r && !bad; hx++) {
                int32_t sx;
                int32_t sy;
                (void)ppop_inv(&x, hx, hy, &sx, &sy, 0);
                bad = fcol(&Lp, hx, Lp.w, Lp.sw, Lp.ox) != fcol(&L, sx, L.w, L.sw, L.ox) ||
                      fcol(&Lp, hy, Lp.h, Lp.sh, Lp.oy) != fcol(&L, sy, L.h, L.sh, L.oy);
            }
        }
        if (!bad) {
            /* the frame rectangle of a client rectangle in dst: every pixel's frame point in it, its edges reached */
            PresentRect c = rc(rnd_in(x.dst.l, x.dst.r), rnd_in(x.dst.t, x.dst.b), 0, 0);
            PresentRect fr;
            int32_t mnx = 1 << 30, mxx = -(1 << 30), mny = 1 << 30, mxy = -(1 << 30);
            c.r = c.l + rnd_in(1, x.dst.r - c.l + 1);
            c.b = c.t + rnd_in(1, x.dst.b - c.t + 1);
            if (ppop_frame_rect(&Lp, &c, &fr)) {
                for (hy = c.t; hy < c.b; hy++) {
                    for (hx = c.l; hx < c.r; hx++) {
                        int32_t fx = fcol(&Lp, hx, Lp.w, Lp.sw, Lp.ox);
                        int32_t fy = fcol(&Lp, hy, Lp.h, Lp.sh, Lp.oy);
                        if (fx < 0 || fy < 0 || fx >= L.w || fy >= L.h) {
                            continue;
                        }
                        mnx = fx < mnx ? fx : mnx;
                        mxx = fx > mxx ? fx : mxx;
                        mny = fy < mny ? fy : mny;
                        mxy = fy > mxy ? fy : mxy;
                    }
                }
                badr = mnx != fr.l || mxx + 1 != fr.r || mny != fr.t || mxy + 1 != fr.b;
                if (badr) {
                    printf("  frame rect case %d: fr %d,%d,%d,%d seen %d,%d,%d,%d\n", t, (int)fr.l, (int)fr.t,
                           (int)fr.r, (int)fr.b, (int)mnx, (int)mny, (int)mxx + 1, (int)mxy + 1);
                    bad = 1;
                }
            }
        }
        if (bad && !badr) {
            printf("  layout case %d: n %d k %d dst %d,%d,%d,%d\n", t, x.n, (int)k, (int)x.dst.l, (int)x.dst.t,
                   (int)x.dst.r, (int)x.dst.b);
        }
    }
    CHECK(!bad, "the magnified layout shows each src pixel's frame point at dst; the frame rectangles exact (2000)");
    for (t = 0; t < 300 && !badc; t++) {
        PresentRect ex[3];
        PresentRect q = rc(rnd_in(-10, CW), rnd_in(-10, CH), 0, 0);
        int nex = rnd_in(0, 4);
        int i;
        int32_t xx;
        int32_t y;
        q.r = q.l + rnd_in(1, 150);
        q.b = q.t + rnd_in(1, 100);
        for (i = 0; i < CW * CH; i++) {
            from[i] = rnd();
            view[i] = want[i] = rnd();
        }
        for (i = 0; i < nex; i++) {
            ex[i] = rc(rnd_in(0, CW), rnd_in(0, CH), 0, 0);
            ex[i].r = ex[i].l + rnd_in(1, 60);
            ex[i].b = ex[i].t + rnd_in(1, 60);
        }
        for (y = 0; y < CH; y++) {
            for (xx = 0; xx < CW; xx++) {
                int in = xx >= q.l && xx < q.r && y >= q.t && y < q.b;
                for (i = 0; i < nex && in; i++) {
                    in = !(xx >= ex[i].l && xx < ex[i].r && y >= ex[i].t && y < ex[i].b);
                }
                if (in) {
                    want[y * CW + xx] = from[y * CW + xx];
                }
            }
        }
        ppop_copy_less(from, view, CW, CH, &q, ex, nex);
        badc = memcmp(view, want, sizeof view) != 0;
    }
    CHECK(!badc, "the copy less the exclusions (300 cases)");
}

/* MODERN-56: the World Map's and the Status window's fit (ppop_fit_tools): the user's OS native layout (bodies 160 x
 * 102 and 160 x 307, 24 rows apart) at 3x, the Status window cut at the client's bottom, the shared factor falling to
 * 2, the World Map alone,
 * a window at the right and bottom, the option's range; a sweep of the invariants */
static void tools(void)
{
    PpopXf x[2];
    PresentRect s[2];
    int i;
    s[0] = rc(3, 22, 163, 124);
    s[1] = rc(3, 148, 163, 455);
    ppop_fit_tools(x, s, 2560, 1508, 3);
    CHECK(x[0].n == 3 && x[1].n == 3 && x[0].dst.l == 3 && x[0].dst.t == 22 && x[0].dst.r == 483 &&
              x[0].dst.b == 328 && x[1].dst.l == 3 && x[1].dst.t == 352 && x[1].dst.b == 352 + 921,
          "the user's layout at 3x: from the top left corners, the Status window below the World Map, the gap kept"
          " (%d,%d,%d,%d / %d,%d,%d,%d)", (int)x[0].dst.l, (int)x[0].dst.t, (int)x[0].dst.r, (int)x[0].dst.b,
          (int)x[1].dst.l, (int)x[1].dst.t, (int)x[1].dst.r, (int)x[1].dst.b);
    CHECK(eq(&x[0].src, &s[0]) && eq(&x[1].src, &s[1]), "their sources");
    ppop_fit_tools(x, s, 2560, 1100, 3);
    CHECK(x[0].n == 3 && x[1].n == 3 && x[1].dst.t == 352 && x[1].dst.b == 352 + 3 * 249 &&
              x[1].src.b == 148 + 249 && x[1].src.t == 148,
          "a shorter client: the Status window cut to the rows that fit below its top");
    ppop_fit_tools(x, s, 2560, 600, 3);
    CHECK(x[0].n == 2 && x[1].n == 2 && x[1].dst.t == x[0].dst.b + 24 && x[1].dst.b <= 600 &&
              x[1].src.b - x[1].src.t >= PPOP_TOOL_MIN_ROWS,
          "fewer than PPOP_TOOL_MIN_ROWS rows at 3x: both at 2x, cut (%d %d)", x[0].n, x[1].n);
    ppop_fit_tools(x, s, 2560, 360, 3);
    CHECK(x[0].n == 3 && x[1].n <= 1 && x[0].dst.t == 22, "the pair fits at no factor: the World Map alone (%d %d)",
          x[0].n, x[1].n);
    ppop_fit_tools(x, s, 2560, 1508, 1);
    CHECK(x[0].n <= 1 && x[1].n <= 1, "1x: both 1:1");
    s[0] = rc(2400, 1300, 2560, 1400);
    memset(&s[1], 0, sizeof s[1]);
    ppop_fit_tools(x, s, 2560, 1508, 2);
    CHECK(x[0].n == 2 && x[0].dst.r == 2560 && x[0].dst.b == 1400 && x[1].n <= 1,
          "a window at the bottom right grows left and up; no Status window");
    ppop_fit_tools(x, NULL, 2560, 1508, 3);
    CHECK(x[0].n <= 1 && x[1].n <= 1, "no windows");
    for (i = 0; i < 20000; i++) {
        int32_t cw = rnd_in(100, 3000);
        int32_t ch = rnd_in(100, 2000);
        int n = (int)rnd_in(1, 5);
        int k;
        int bad = 0;
        for (k = 0; k < 2; k++) {
            int32_t l = rnd_in(-50, cw);
            int32_t t = rnd_in(-50, ch);
            s[k] = rc(l, t, l + rnd_in(1, 600), t + rnd_in(1, 900));
        }
        ppop_fit_tools(x, s, cw, ch, n);
        for (k = 0; k < 2; k++) {
            PresentRect c = rc(0, 0, cw, ch);
            if (x[k].n > 1) {
                bad = bad || x[k].n > n || x[k].n > PPOP_SCALE_MAX || !inside(&x[k].dst, &c) ||
                      x[k].dst.r - x[k].dst.l != x[k].n * (x[k].src.r - x[k].src.l) ||
                      x[k].dst.b - x[k].dst.t != x[k].n * (x[k].src.b - x[k].src.t) || !inside(&x[k].src, &c) ||
                      !inside(&x[k].src, &s[k]);
            }
        }
        bad = bad || (x[0].n > 1 && x[1].n > 1 && x[0].n != x[1].n);
        if (bad) {
            CHECK(0, "tools sweep %d: client %dx%d n %d: %d %d", i, (int)cw, (int)ch, n, x[0].n, x[1].n);
            break;
        }
    }
    CHECK(i == 20000, "the tools' fit invariants over 20000 cases (inside the client, n times the size, one factor)");
    CHECK(present_tool_scale() == 1 && present_set_tool_scale(2) == 2 && present_set_tool_scale(7) == 3 &&
              present_set_tool_scale(0) == 1 && present_tool_scale() == 1,
          "the option: 1x at the start, the range 1..3");
}

int main(int argc, char **argv)
{
    if (argc < 3) {
        fprintf(stderr, "usage: test_ppop <gamedata> <outdir>\n");
        return 2;
    }
    (void)argv;
    fit();
    inverse();
    copy();
    damage();
    option();
    sharp();
    tools();
    printf("test_ppop: %s (%d checks, %d failures)\n", g_fail ? "FAIL" : "PASS", g_checks, g_fail);
    return g_fail ? 1 : 0;
}
