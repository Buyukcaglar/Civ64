/*
 * test_psmooth.c - FILTER-65: the smoothing filters of the host presentation (present/psmooth.h;
 * docs/ext-FILTER65-record.md).  The box filter is bilinear interpolation of the art at a whole scale, keeps a flat
 * colour and the border, and a part filtered alone equals the same part of the whole; the Scale-N rules on known
 * patterns; the stages chosen per scale; a whole 3840x2160 client in a bounded time.
 *
 * Usage: test_psmooth
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "../present/frame.h"
#include "../present/psmooth.h"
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

#define CW 1000
#define CH 700
#define FW 180
#define FH 120
#define BORDER 0x00123456u

static uint32_t g_art[FW * FH];
static uint32_t g_src[CW * CH];
static uint32_t g_dst[CW * CH];
static uint32_t g_dst2[CW * CH];

static uint32_t pat(int32_t x, int32_t y)
{
    return ((uint32_t)(x * 37 + y * 11) & 0xFFu) << 16 | ((uint32_t)(x * 5 + y * 23) & 0xFFu) << 8 |
           ((uint32_t)(x * y + 7) & 0xFFu);
}

/* the art scaled by nearest neighbour into the clean image, the border outside */
static void clean(const PresentLayout *L)
{
    int32_t x;
    int32_t y;
    for (y = 0; y < CH; y++) {
        for (x = 0; x < CW; x++) {
            int32_t d = x - L->ox;
            int32_t e = y - L->oy;
            g_src[y * CW + x] = (d < 0 || e < 0 || d >= L->sw || e >= L->sh) ? BORDER
                                                                              : g_art[(e / L->ky) * FW + d / L->kx];
        }
    }
}

static int chan(uint32_t p, int c)
{
    return (int)((p >> (16 - 8 * c)) & 0xFFu);
}

/* bilinear interpolation of the art at image pixel (d, e) of a k x k scale, channel c, in 1 / (4 k k): the art's
 * pixel centres at (i + 0.5) k, samples outside the art its edge */
static int bilinear(int32_t d, int32_t e, int32_t k, int c)
{
    int32_t px = 2 * d + 1 - k;                 /* twice the offset from pixel 0's centre, in client pixels */
    int32_t py = 2 * e + 1 - k;
    int32_t i = px < 0 ? -1 : px / (2 * k);
    int32_t j = py < 0 ? -1 : py / (2 * k);
    int32_t fx = px - 2 * k * i;                /* 0 .. 2k */
    int32_t fy = py - 2 * k * j;
    int32_t i0 = i < 0 ? 0 : i;
    int32_t j0 = j < 0 ? 0 : j;
    int32_t i1 = i + 1 > FW - 1 ? FW - 1 : i + 1;
    int32_t j1 = j + 1 > FH - 1 ? FH - 1 : j + 1;
    int64_t v = (int64_t)(2 * k - fx) * (2 * k - fy) * chan(g_art[j0 * FW + i0], c) +
                (int64_t)fx * (2 * k - fy) * chan(g_art[j0 * FW + i1], c) +
                (int64_t)(2 * k - fx) * fy * chan(g_art[j1 * FW + i0], c) +
                (int64_t)fx * fy * chan(g_art[j1 * FW + i1], c);
    return (int)((v + 2 * k * k) / ((int64_t)4 * k * k));
}

static void smooth(void)
{
    PresentLayout L;
    Psmooth s;
    PresentRect all = {0, 0, CW, CH};
    PresentRect r;
    PresentRect o;
    int32_t x;
    int32_t y;
    int worst = 0;
    int bad = 0;
    int c;
    memset(&s, 0, sizeof s);
    for (y = 0; y < FH; y++) {
        for (x = 0; x < FW; x++) {
            g_art[y * FW + x] = pat(x, y);
        }
    }
    present_layout_compute(&L, CW, CH, FW, FH, PRESENT_INTEGER, PRESENT_NEAREST, PRESENT_SQUARE);
    CHECK(L.kx == 5 && L.ky == 5 && L.ox == 50 && L.oy == 50, "the layout: 5x5 at 50,50");
    clean(&L);
    psmooth_set(&s, PRESENT_SMOOTH, &L, 1);
    CHECK(s.ns == 2 && s.st[0].kind == PSMOOTH_ST_ROWS && s.st[1].kind == PSMOOTH_ST_COLS && s.st[0].d == 2 &&
              s.st[0].e == 65536u && s.rx == 2 && s.ry == 2,
          "Smooth at 5x: a box of five pixels along the rows, then the columns (%d stages, d %d)", s.ns,
          (int)s.st[0].d);
    memset(g_dst, 0xEE, sizeof g_dst);
    psmooth_apply(&s, g_src, g_dst, &all);
    for (y = 0; y < CH; y++) {
        for (x = 0; x < CW; x++) {
            int32_t d = x - L.ox;
            int32_t e = y - L.oy;
            if (d < 0 || e < 0 || d >= L.sw || e >= L.sh) {
                bad += g_dst[y * CW + x] != BORDER;
                continue;
            }
            for (c = 0; c < 3; c++) {
                int diff = abs(chan(g_dst[y * CW + x], c) - bilinear(d, e, 5, c));
                worst = diff > worst ? diff : worst;
            }
        }
    }
    CHECK(bad == 0, "the border is copied (%d pixels differ)", bad);
    CHECK(worst <= 1, "Smooth at 5x is bilinear interpolation of the art (worst channel difference %d)", worst);
    /* a part filtered alone: the same pixels as the whole's, nothing written outside it */
    r.l = 333;
    r.t = 211;
    r.r = 480;
    r.b = 402;
    memset(g_dst2, 0xEE, sizeof g_dst2);
    psmooth_apply(&s, g_src, g_dst2, &r);
    bad = 0;
    for (y = 0; y < CH; y++) {
        for (x = 0; x < CW; x++) {
            int in = x >= r.l && x < r.r && y >= r.t && y < r.b;
            bad += g_dst2[y * CW + x] != (in ? g_dst[y * CW + x] : 0xEEEEEEEEu);
        }
    }
    CHECK(bad == 0, "a part filtered alone equals the whole's part (%d pixels differ)", bad);
    /* one changed clean pixel changes the output only within the reach */
    r.l = 500;
    r.t = 300;
    r.r = 501;
    r.b = 301;
    psmooth_expand(&s, &r, &o);
    CHECK(o.l == 498 && o.r == 503 && o.t == 298 && o.b == 303, "the reach of one pixel at 5x: two pixels each way");
    memcpy(g_dst2, g_dst, sizeof g_dst2);
    g_src[300 * CW + 500] ^= 0x00FFFFFFu;
    psmooth_apply(&s, g_src, g_dst, &all);
    bad = 0;
    for (y = 0; y < CH; y++) {
        for (x = 0; x < CW; x++) {
            bad += g_dst[y * CW + x] != g_dst2[y * CW + x] && !(x >= o.l && x < o.r && y >= o.t && y < o.b);
        }
    }
    CHECK(bad == 0, "one changed pixel changes nothing outside its reach (%d pixels)", bad);
    /* a flat colour stays exactly */
    for (x = 0; x < FW * FH; x++) {
        g_art[x] = 0x00A1B2C3u;
    }
    clean(&L);
    psmooth_apply(&s, g_src, g_dst, &all);
    bad = 0;
    for (y = L.oy; y < L.oy + L.sh; y++) {
        for (x = L.ox; x < L.ox + L.sw; x++) {
            bad += g_dst[y * CW + x] != 0x00A1B2C3u;
        }
    }
    CHECK(bad == 0, "a flat colour stays that colour (%d pixels differ)", bad);
    /* the stages per scale */
    present_layout_compute(&L, 640, 480, 640, 480, PRESENT_INTEGER, PRESENT_NEAREST, PRESENT_SQUARE);
    psmooth_set(&s, PRESENT_SMOOTH, &L, 1);
    CHECK(s.ns == 0, "Smooth at 1x: no stage");
    psmooth_set(&s, PRESENT_SMOOTH, &L, 2);
    CHECK(s.ns == 2 && s.st[0].d == 1 && s.st[0].e == 32768u, "Smooth at 1x of art drawn at 2x: a box of two pixels");
    present_layout_compute(&L, 1920, 1200, 1280, 800, PRESENT_FIT, PRESENT_SHARP, PRESENT_SQUARE);
    psmooth_set(&s, PRESENT_SMOOTH, &L, 1);
    CHECK(s.ns == 2 && s.st[0].d == 1 && s.st[0].e == 16384u, "Smooth at 1.5x: a box of a pixel and a half");
    psmooth_set(&s, PRESENT_NEAREST, &L, 1);
    CHECK(s.ns == 0, "another filter: no stage");
    psmooth_free(&s);
}

/* a 4 x 4 art with a diagonal edge at k x k: the corner parts the rule fills */
static void scalenx(void)
{
    static const uint8_t art[4][4] = {{1, 1, 1, 1}, {0, 1, 1, 1}, {0, 0, 1, 1}, {0, 0, 0, 1}};
    static const int ks[] = {2, 3, 4, 5, 6, 12};
    PresentLayout L;
    Psmooth s;
    int t;
    memset(&s, 0, sizeof s);
    for (t = 0; t < 6; t++) {
        int k = ks[t];
        int32_t w = 4 * k;
        PresentRect all;
        int32_t x;
        int32_t y;
        int extra = 0;
        int news = 0;
        int ones = 0;
        int sym = 0;
        present_layout_compute(&L, w, w, 4, 4, PRESENT_INTEGER, PRESENT_NEAREST, PRESENT_SQUARE);
        for (y = 0; y < w; y++) {
            for (x = 0; x < w; x++) {
                g_src[y * w + x] = art[y / k][x / k] ? 0x00FFFFFFu : 0x00000080u;
            }
        }
        all.l = 0;
        all.t = 0;
        all.r = w;
        all.b = w;
        psmooth_set(&s, PRESENT_SCALENX, &L, 1);
        psmooth_apply(&s, g_src, g_dst, &all);
        for (y = 0; y < w; y++) {
            for (x = 0; x < w; x++) {
                uint32_t p = g_dst[y * w + x];
                news += p != 0x00FFFFFFu && p != 0x00000080u;
                extra += p != g_src[y * w + x];
                ones += p == 0x00FFFFFFu;
                sym += (p == 0x00FFFFFFu) == (g_dst[(w - 1 - x) * w + (w - 1 - y)] == 0x00FFFFFFu);
            }
        }
        CHECK(s.ns == (k == 2 || k == 3 || k == 5 ? 1 : k == 12 ? 3 : 2), "Scale-N at %dx: %d passes", k, s.ns);
        CHECK(news == 0, "Scale-N at %dx makes no new colour (%d pixels)", k, news);
        CHECK(extra > 0, "Scale-N at %dx rounds the diagonal's steps (%d pixels changed)", k, extra);
        CHECK(sym == w * w, "Scale-N at %dx keeps the diagonal's symmetry (%d of %d)", k, sym, (int)(w * w));
        (void)ones;
    }
    /* Scale2x at 2x on one step: the published rule's four parts.  E = (1,1) dark with B (above) and F (right)
     * light, D (left) and H (below) dark: only the top right part takes F */
    {
        static const uint8_t a3[3][3] = {{0, 1, 1}, {0, 0, 1}, {0, 0, 0}};
        PresentRect all = {0, 0, 6, 6};
        int32_t x;
        int32_t y;
        present_layout_compute(&L, 6, 6, 3, 3, PRESENT_INTEGER, PRESENT_NEAREST, PRESENT_SQUARE);
        for (y = 0; y < 6; y++) {
            for (x = 0; x < 6; x++) {
                g_src[y * 6 + x] = a3[y / 2][x / 2] ? 0x00FFFFFFu : 0x00000080u;
            }
        }
        psmooth_set(&s, PRESENT_SCALENX, &L, 1);
        psmooth_apply(&s, g_src, g_dst, &all);
        CHECK(g_dst[2 * 6 + 2] == 0x00000080u && g_dst[2 * 6 + 3] == 0x00FFFFFFu && g_dst[3 * 6 + 2] == 0x00000080u &&
                  g_dst[3 * 6 + 3] == 0x00000080u,
              "Scale2x: the centre cell's top right part takes the neighbours' colour, the others stay");
    }
    /* a fitted picture (uneven cells): one pass, no new colour */
    {
        PresentRect all = {0, 0, 500, 333};
        int32_t x;
        int32_t y;
        int news = 0;
        present_layout_compute(&L, 500, 333, FW, FH, PRESENT_FIT, PRESENT_NEAREST, PRESENT_SQUARE);
        for (y = 0; y < 333; y++) {
            for (x = 0; x < 500; x++) {
                int32_t d = x - L.ox;
                int32_t e = y - L.oy;
                g_src[y * 500 + x] = (d < 0 || e < 0 || d >= L.sw || e >= L.sh)
                                         ? BORDER
                                         : (((d * L.w / L.sw) + (e * L.h / L.sh)) % 7 < 3 ? 0x00FFFFFFu : 0x00000080u);
            }
        }
        psmooth_set(&s, PRESENT_SCALENX, &L, 1);
        psmooth_apply(&s, g_src, g_dst, &all);
        for (y = L.oy; y < L.oy + L.sh; y++) {
            for (x = L.ox; x < L.ox + L.sw; x++) {
                uint32_t p = g_dst[y * 500 + x];
                news += p != 0x00FFFFFFu && p != 0x00000080u;
            }
        }
        CHECK(s.ns == 1 && s.st[0].n == 2 && news == 0, "Scale-N on a fitted picture: one pass at 2, no new colour");
    }
    psmooth_free(&s);
}

static uint32_t g_big_src[3840 * 2160];
static uint32_t g_big_dst[3840 * 2160];

static void timing(void)
{
    static const int modes[] = {PRESENT_SMOOTH, PRESENT_SCALENX};
    PresentLayout L;
    Psmooth s;
    PresentRect all = {0, 0, 3840, 2160};
    int i;
    int m;
    memset(&s, 0, sizeof s);
    for (i = 0; i < 3840 * 2160; i++) {
        g_big_src[i] = (((uint32_t)(i % 3840) / 10u + (uint32_t)(i / 3840) / 10u * 977u) * 2654435761u) & 0x00FFFFFFu;
    }
    present_layout_compute(&L, 3840, 2160, 320, 200, PRESENT_INTEGER, PRESENT_NEAREST, PRESENT_SQUARE);
    for (m = 0; m < 2; m++) {
        clock_t t0;
        double ms;
        int k;
        psmooth_set(&s, modes[m], &L, 1);
        psmooth_apply(&s, g_big_src, g_big_dst, &all);
        t0 = clock();
        for (k = 0; k < 4; k++) {
            psmooth_apply(&s, g_big_src, g_big_dst, &all);
        }
        ms = (double)(clock() - t0) * 1000.0 / (double)CLOCKS_PER_SEC / 4.0;
        printf("timing %s 3840x2160 whole client, one thread: %.1f ms (%d stages)\n", m == 0 ? "smooth" : "scalenx", ms,
               s.ns);
        CHECK(ms < 600.0, "a whole 3840x2160 client filtered on one thread in %.1f ms (bound 600)", ms);
    }
    psmooth_free(&s);
}

int main(void)
{
    smooth();
    scalenx();
    timing();
    if (hh_live_allocs != 0) {
        printf("FAIL: %ld host allocations not freed\n", hh_live_allocs);
        g_fail++;
    }
    printf("test_psmooth: %s (%d checks, %d failures)\n", g_fail ? "FAIL" : "PASS", g_checks, g_fail);
    return g_fail ? 1 : 0;
}
