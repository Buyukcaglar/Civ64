/*
 * test_crt.c - the "CRT scanlines" filter (extension CRT, present/crt.h; docs/ext-CRT-record.md; extension CRT2,
 * docs/ext-CRT2-record.md: no resampling, the sharpness and the time checks): the scan levels of a row centre and of
 * the rows between, the filter's
 * fixed points (black and white at a row centre), the darker gap between rows, the border copied, the reach of a
 * change (a damaged update equals the whole picture filtered again), a golden hash of a synthetic frame, and the
 * presentation's option (present_set_crt): on filters the client, off gives the unfiltered picture back exactly, a
 * core present's damage under the filter equals a whole redraw.  Extension CRT3 (docs/ext-WL4CRT3-record.md): the
 * double-scanned modes' scanlines (DOSBox Pure Unleashed's "Aspect Ratio Correction: On (double-scan when
 * applicable)"): a 200-line mode gets 400 scanlines, so a DOS picture has twice as many, half as thick, gaps; the
 * Windows screen keeps one per row.  Extension CRT4 (docs/ext-CRT4-record.md): double-scanned everywhere, the Windows
 * screen's 480 rows give 960 scanlines.  Extension CRT5 (docs/ext-CRT5-record.md): a gap in every source row at the
 * output scales where CRT4's sampling showed none (the Windows screen at 2x, 4x and 1080-line fit, the game screen, a
 * DOS frame at P 2), CRT4's levels unchanged where its gaps showed.  Extension CRT6 (docs/ext-CRT6WL6-record.md): the
 * gameplay's frames (the Windows game screen and windowless canvas, the DOS frames in play) have the title's scanlines
 * on the same monitor (period, depth, rows), the accepted screens theirs.  No original data.
 *
 * Usage: test_crt <gamedata> <outdir>
 */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "../platform/w16/sha256.h"
#include "../present/crt.h"
#include "../present/frame.h"
#include "../present/present.h"
#include "../present/profile.h"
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

static uint32_t g_src[CW * CH];
static uint32_t g_dst[CW * CH];
static uint32_t g_dst2[CW * CH];

/* a 180 x 120 frame scaled by 5 x 5 nearest into a 1000 x 700 client (the image 900 x 600 at 50, 50): each source
 * pixel a whole block of the clean image, its colour a function of (x, y) */
static uint32_t pat(int32_t x, int32_t y)
{
    return ((uint32_t)(x * 37 + y * 11) & 0xFFu) << 16 | ((uint32_t)(x * 5 + y * 23) & 0xFFu) << 8 |
           ((uint32_t)(x * y + 7) & 0xFFu);
}

static void clean(uint32_t (*f)(int32_t, int32_t), const PresentLayout *L)
{
    int32_t x;
    int32_t y;
    for (y = 0; y < CH; y++) {
        for (x = 0; x < CW; x++) {
            int32_t d = x - L->ox;
            int32_t e = y - L->oy;
            g_src[y * CW + x] = (d < 0 || e < 0 || d >= L->sw || e >= L->sh) ? 0x00123456u
                                                                              : f(d / L->kx, e / L->ky);
        }
    }
}

static uint32_t white(int32_t x, int32_t y)
{
    (void)x;
    (void)y;
    return 0x00FFFFFFu;
}

static uint32_t black(int32_t x, int32_t y)
{
    (void)x;
    (void)y;
    return 0u;
}

static uint32_t grey(int32_t x, int32_t y)
{
    (void)x;
    (void)y;
    return 0x00808080u;
}

/* extension CRT2: every output pixel of the image depends on its own clean pixel only (no horizontal or vertical
 * resampling): one changed clean pixel changes exactly one output pixel, and equal clean pixels in a row give equal
 * output */
static int changed_pixels(void)
{
    int n = 0;
    int i;
    for (i = 0; i < CW * CH; i++) {
        n += g_dst[i] != g_dst2[i];
    }
    return n;
}

static void tables(void)
{
    PresentLayout L;
    PresentCrt c;
    PresentRect all = {0, 0, CW, CH};
    PresentRect r;
    PresentRect o;
    char hex[65];
    int32_t x;
    int ok = 1;
    memset(&c, 0, sizeof c);
    present_layout_compute(&L, CW, CH, 180, 120, PRESENT_INTEGER, PRESENT_NEAREST, PRESENT_SQUARE);
    CHECK(L.kx == 5 && L.ky == 5 && L.sw == 900 && L.sh == 600 && L.ox == 50 && L.oy == 50,
          "the layout: 5x5, 900x600 at 50,50");
    present_crt_set(&c, &L, 180, 120);
    CHECK(c.valid && c.gw == 180 && c.gh == 120, "the tables made");
    /* image row 2 is source row 0's centre (scan weight 1); rows 0 and 4 lie 0.4 source rows from it (the shader's
     * own + neighbour weights 0.468 + 0.115), rows 1 and 3 0.2 */
    CHECK(present_crt_level(&c, 2) == 255 && present_crt_level(&c, 0) == present_crt_level(&c, 4) &&
              present_crt_level(&c, 1) == present_crt_level(&c, 3) && present_crt_level(&c, 0) >= 145 &&
              present_crt_level(&c, 0) <= 152 && present_crt_level(&c, 1) > present_crt_level(&c, 0) &&
              present_crt_level(&c, 1) < 255 && present_crt_level(&c, 7) == 255,
          "the scan levels: 255 at the row centres, %d and %d off them", present_crt_level(&c, 0),
          present_crt_level(&c, 1));
    /* the fixed points at a row centre, the gap darker, the border copied */
    clean(white, &L);
    present_crt_apply(&c, g_src, g_dst, &all);
    CHECK(g_dst[(L.oy + 2) * CW + L.ox + 2] == 0x00FFFFFFu, "white at a row centre stays white (%06X)",
          (unsigned)g_dst[(L.oy + 2) * CW + L.ox + 2]);
    CHECK((g_dst[(L.oy + 5) * CW + L.ox + 2] & 0xFFu) < 0xE0u, "white between two rows is darker (%06X)",
          (unsigned)g_dst[(L.oy + 5) * CW + L.ox + 2]);
    CHECK(g_dst[0] == 0x00123456u && g_dst[(L.oy + 2) * CW + 10] == 0x00123456u &&
              g_dst[(CH - 1) * CW + CW - 1] == 0x00123456u,
          "the border is copied unchanged");
    clean(black, &L);
    present_crt_apply(&c, g_src, g_dst, &all);
    /* the shader's sRGB pair maps 0 to 0.00083 and back; its tonal gain (1.22 there) lifts that to 1/255 */
    CHECK((g_dst[(L.oy + 2) * CW + L.ox + 2] & 0x00FEFEFEu) == 0u && (g_dst[(L.oy + 5) * CW + L.ox + 2] & 0x00FEFEFEu) == 0u,
          "black stays black within one step (%06X)", (unsigned)g_dst[(L.oy + 2) * CW + L.ox + 2]);
    clean(grey, &L);
    present_crt_apply(&c, g_src, g_dst, &all);
    CHECK((g_dst[(L.oy + 2) * CW + L.ox + 2] & 0xFFu) > 0x80u,
          "mid grey at a row centre is brighter (the tonal curve makes up for the gaps: %06X)",
          (unsigned)g_dst[(L.oy + 2) * CW + L.ox + 2]);
    /* sharpness (CRT2): a row of the pattern has the same output wherever the clean pixel is the same; one changed
     * clean pixel changes exactly that output pixel */
    clean(pat, &L);
    present_crt_apply(&c, g_src, g_dst, &all);
    for (x = L.ox + 1; x < L.ox + L.sw; x++) {
        int32_t y = L.oy + 13;
        if (g_src[y * CW + x] == g_src[y * CW + x - 1]) {
            ok &= g_dst[y * CW + x] == g_dst[y * CW + x - 1];
        }
    }
    CHECK(ok, "equal clean pixels in a row give equal output (no horizontal filtering)");
    sha256_hex((const uint8_t *)g_dst, sizeof g_dst, hex);
    printf("golden crt2-pattern-1000x700-5x5 %s\n", hex);
    CHECK(strcmp(hex, "8419f79352773008d3334eed47d089ed6d68ac36ea13637be393981fe119b921") == 0, "the pattern's golden: %s", hex);
    memcpy(g_dst2, g_dst, sizeof g_dst);
    g_src[(L.oy + 31) * CW + L.ox + 61] ^= 0x00FFFFFFu;   /* one clean pixel inside source pixel (12, 6) */
    r.l = L.ox + 61;
    r.t = L.oy + 31;
    r.r = r.l + 1;
    r.b = r.t + 1;
    present_crt_expand(&c, &r, &o);
    CHECK(o.l == r.l && o.t == r.t && o.r == r.r && o.b == r.b, "no reach: the rectangle itself");
    present_crt_apply(&c, g_src, g_dst2, &o);
    CHECK(changed_pixels() == 1, "one changed clean pixel changes exactly one output pixel (no blending): %d",
          changed_pixels());
    present_crt_apply(&c, g_src, g_dst, &all);
    CHECK(memcmp(g_dst, g_dst2, sizeof g_dst) == 0, "the rectangle's update equals the whole filtered again");
    present_crt_free(&c);
    /* a fit layout with a 6/5 aspect (the 4:3 items): one level per image row */
    present_layout_compute(&L, CW, CH, 320, 200, PRESENT_FIT, PRESENT_SHARP, PRESENT_ASPECT_4_3);
    present_crt_set(&c, &L, 320, 200);
    CHECK(c.valid && L.an == 6 && present_crt_level(&c, 0) >= 0 && present_crt_level(&c, L.sh - 1) >= 0 &&
              present_crt_level(&c, L.sh) == -1,
          "fit 4:3: a level for every image row");
    present_crt_free(&c);
}

/* extension CRT2 (the user's report: "extreme slowdown"): a whole 3840x2160 client of a 320x200 picture at 4:3 fit
 * filtered in a bounded time (CRT's resampling took about 50 ns a pixel, some 400 ms here; the bound is generous for
 * a loaded host and a Checked build) */
static uint32_t g_big_src[3840 * 2160];
static uint32_t g_big_dst[3840 * 2160];

static void timing(void)
{
    PresentLayout L;
    PresentCrt c;
    PresentRect all = {0, 0, 3840, 2160};
    clock_t t0;
    double ms;
    int i;
    int k;
    memset(&c, 0, sizeof c);
    for (i = 0; i < 3840 * 2160; i++) {
        g_big_src[i] = ((uint32_t)(i % 3840) / 12u * 2654435761u) & 0x00FFFFFFu;   /* 12-pixel runs, many colours */
    }
    present_layout_compute(&L, 3840, 2160, 320, 200, PRESENT_FIT, PRESENT_NEAREST, PRESENT_ASPECT_4_3);
    present_crt_set(&c, &L, 320, 400);                   /* extension CRT3: the DOS grid's 400 scanlines */
    present_crt_apply(&c, g_big_src, g_big_dst, &all);   /* the tables warm */
    t0 = clock();
    for (k = 0; k < 4; k++) {
        present_crt_apply(&c, g_big_src, g_big_dst, &all);
    }
    ms = (double)(clock() - t0) * 1000.0 / (double)CLOCKS_PER_SEC / 4.0;
    printf("timing crt2 3840x2160 whole client %.1f ms\n", ms);
    CHECK(ms < 120.0, "a whole 3840x2160 client filtered in %.1f ms (bound 120)", ms);
    present_crt_free(&c);
}

/* extension CRT3: the gaps (image rows darker than the row above and not brighter than the row below) of a 320 x 200
 * picture at 4:3 fit in a 3840x2160 client, over `lines` scanlines */
static int gaps(int32_t lines)
{
    PresentLayout L;
    PresentCrt c;
    int32_t e;
    int n = 0;
    memset(&c, 0, sizeof c);
    present_layout_compute(&L, 3840, 2160, 320, 200, PRESENT_FIT, PRESENT_NEAREST, PRESENT_ASPECT_4_3);
    present_crt_set(&c, &L, 320, lines);
    for (e = 1; e + 1 < L.sh; e++) {
        int a = present_crt_level(&c, e - 1);
        int b = present_crt_level(&c, e);
        int d = present_crt_level(&c, e + 1);
        n += b < a && b <= d;
    }
    present_crt_free(&c);
    return n;
}

static void doublescan(void)
{
    int g2 = gaps(present_crt_scanlines(200));
    int g1 = gaps(200);
    CHECK(present_crt_scanlines(200) == 400 && present_crt_scanlines(240) == 480,
          "the 200- and 240-line modes double-scanned: %d, %d scanlines", (int)present_crt_scanlines(200),
          (int)present_crt_scanlines(240));
    /* extension CRT4: every mode double-scanned (CRT3 kept 350 lines and more single-scanned) */
    CHECK(present_crt_scanlines(350) == 700 && present_crt_scanlines(400) == 800 &&
              present_crt_scanlines(480) == 960 && present_crt_scanlines(613) == 1226,
          "extension CRT4: the 350-, 400- and 480-line modes (the Windows screen) and a larger canvas double-scanned");
    CHECK(g2 == 399 && g1 == 199, "a DOS picture's gaps: %d between its 400 scanlines (one-gap-per-row: %d)", g2, g1);
}

/* the presentation's option through the Windows profile: a 640x480 indexed screen in a 1920x1440 view (3x3) */
static uint32_t g_view[1920 * 1440];
static uint32_t g_plain[1920 * 1440];
static uint32_t g_whole[1920 * 1440];

static void option(void)
{
    static uint8_t screen[640 * 480];
    static uint8_t rgb[768];
    int i;
    present_reset();
    for (i = 0; i < 256; i++) {
        rgb[i * 3] = (uint8_t)i;
        rgb[i * 3 + 1] = (uint8_t)(255 - i);
        rgb[i * 3 + 2] = (uint8_t)(i * 7);
    }
    for (i = 0; i < 640 * 480; i++) {
        screen[i] = (uint8_t)((i % 640) / 8 + (i / 640) / 4);
    }
    present_set_options(PRESENT_INTEGER, PRESENT_NEAREST, PRESENT_SQUARE);
    CHECK(present_set_crt(0) == 0 && present_crt() == 0, "the option off");
    present_set_view(g_view, 1920, 1440);
    present_core(screen, 640, 480, rgb, 0, 0, 640, 480);
    memcpy(g_plain, g_view, sizeof g_view);
    CHECK(present_set_crt(1) == 1 && present_crt() == 1, "the option on");
    CHECK(memcmp(g_plain, g_view, sizeof g_view) != 0, "on: the view is filtered at once");
    CHECK(present_crt_rows() == 960, "extension CRT4: the Windows screen's scanlines two per row: %d",
          (int)present_crt_rows());
    /* a core present's damage while on equals the whole picture filtered again */
    for (i = 0; i < 40; i++) {
        screen[(200 + i) * 640 + 300 + i] = (uint8_t)(200 + i);
    }
    present_core(screen, 640, 480, rgb, 300, 200, 340, 240);
    memcpy(g_whole, g_view, sizeof g_view);
    present_set_options(PRESENT_INTEGER, PRESENT_NEAREST, PRESENT_SQUARE);   /* the whole client again */
    CHECK(memcmp(g_whole, g_view, sizeof g_view) == 0, "a damaged core present under the filter equals a whole redraw");
    CHECK(present_set_crt(0) == 0, "off again");
    present_set_options(PRESENT_INTEGER, PRESENT_NEAREST, PRESENT_SQUARE);
    present_set_crt(1);
    present_set_crt(0);
    for (i = 0; i < 40; i++) {
        screen[(200 + i) * 640 + 300 + i] = (uint8_t)(200 + i);
    }
    memcpy(g_whole, g_view, sizeof g_view);
    present_set_options(PRESENT_INTEGER, PRESENT_NEAREST, PRESENT_SQUARE);
    CHECK(memcmp(g_whole, g_view, sizeof g_view) == 0, "off: the unfiltered picture exactly");
    present_reset();
}

/* ---- extension CRT5 (the user's report of 2026-10-21: the scanlines not applied properly to the Windows graphics;
 * docs/ext-CRT5-record.md) ---- */

/* the source row of image row e (scale.h: nearest, and the integer factors) */
static int32_t src_row(const PresentLayout *L, int32_t e)
{
    return (int32_t)(((int64_t)e * L->h) / L->sh);
}

/* the source rows of a layout without a visible gap: no image row of the row at most 0.85 of its brightest level
 * (frame w x h, q source pixels a frame pixel as crt_sync: the DOS A frame 2) */
static int flat_rows(int32_t cw, int32_t ch, int32_t w, int32_t h, int policy, int aspect, int32_t q, int *grid)
{
    PresentLayout L;
    PresentCrt c;
    int32_t e;
    int32_t i = -1;
    int mn = 255;
    int mx = 0;
    int flat = 0;
    memset(&c, 0, sizeof c);
    present_layout_compute(&L, cw, ch, w, h, policy, PRESENT_NEAREST, aspect);
    present_crt_set(&c, &L, w / q, present_crt_scanlines(h / q));
    *grid = c.grid;
    for (e = 0; e <= L.sh; e++) {
        int32_t r = e < L.sh ? src_row(&L, e) / q : -2;
        if (r != i) {
            if (i >= 0) {
                flat += mn * 100 > mx * 85;
            }
            i = r;
            mn = 255;
            mx = 0;
        }
        if (e < L.sh) {
            int v = present_crt_level(&c, e);
            mn = v < mn ? v : mn;
            mx = v > mx ? v : mx;
        }
    }
    present_crt_free(&c);
    return flat;
}

/* CRT4's level of image row e (the sampling CRT5 keeps where its gaps show) */
static int crt4_level(const PresentLayout *L, int32_t lines, int32_t e)
{
    double py = ((double)e + 0.5) * (double)lines / (double)L->sh;
    double a = fabs(py - (floor(py) + 0.5));
    double x1 = a * 0.65;
    double x2 = (1.0 - a) * 0.65;
    double wt = cos((x1 < 0.5 ? x1 : 0.5) * 6.28318530717958) * 0.5 + 0.5 +
                cos((x2 < 0.5 ? x2 : 0.5) * 6.28318530717958) * 0.5 + 0.5;
    return (int)floor((wt > 1.0 ? 1.0 : wt) * 255.0 + 0.5);
}

static int same_as_crt4(int32_t cw, int32_t ch, int32_t w, int32_t h, int policy, int aspect, int32_t q)
{
    PresentLayout L;
    PresentCrt c;
    int32_t e;
    int32_t lines = present_crt_scanlines(h / q);
    int ok = 1;
    memset(&c, 0, sizeof c);
    present_layout_compute(&L, cw, ch, w, h, policy, PRESENT_NEAREST, aspect);
    present_crt_set(&c, &L, w / q, lines);
    for (e = 0; e < L.sh; e++) {
        ok &= present_crt_level(&c, e) == crt4_level(&L, lines, e);
    }
    ok &= !c.grid;
    present_crt_free(&c);
    return ok;
}

static uint32_t g_v2[1280 * 960];

static void robust(void)
{
    static const struct {
        int32_t cw, ch, w, h;
        int policy, aspect;
        int32_t q;
        const char *what;
    } bad[] = {
        {1280, 960, 640, 480, PRESENT_INTEGER, PRESENT_SQUARE, 1, "Windows 640x480 at 2x (1280x960, P 1)"},
        {1920, 1080, 960, 540, PRESENT_INTEGER, PRESENT_SQUARE, 1, "the game screen 960x540 at 2x (1920x1080)"},
        {3840, 2160, 640, 480, PRESENT_INTEGER, PRESENT_SQUARE, 1, "Windows 640x480 at 4x (2560x1920, P 2)"},
        {3840, 2160, 960, 540, PRESENT_INTEGER, PRESENT_SQUARE, 1, "the game screen 960x540 at 4x (3840x2160)"},
        {1920, 1080, 640, 480, PRESENT_FIT, PRESENT_SQUARE, 1, "Windows 640x480 at fit 1440x1080 (P 1.125)"},
        {1904, 1001, 640, 480, PRESENT_FIT, PRESENT_SQUARE, 1, "Windows 640x480 at fit 1334x1001 (P 1.043)"},
        {1280, 960, 320, 200, PRESENT_INTEGER, PRESENT_ASPECT_4_3, 1, "DOS 320x200 at 4x (1280x800, P 2)"},
        {1904, 1001, 640, 480, PRESENT_FIT, PRESENT_SQUARE, 2, "a DOS A frame at fit 1334x1001 (P 2.085)"},
    };
    static const struct {
        int32_t cw, ch, w, h;
        int policy, aspect;
        int32_t q;
    } kept[] = {
        {3840, 2160, 320, 200, PRESENT_FIT, PRESENT_ASPECT_4_3, 1},     /* P 5.4 */
        {1920, 1080, 320, 200, PRESENT_INTEGER, PRESENT_ASPECT_4_3, 1}, /* P 2.5 */
        {1920, 1080, 320, 200, PRESENT_FIT, PRESENT_ASPECT_4_3, 1},     /* P 2.7 */
        {2560, 1440, 640, 480, PRESENT_INTEGER, PRESENT_SQUARE, 1},     /* P 1.5 */
        {3840, 2160, 640, 480, PRESENT_FIT, PRESENT_SQUARE, 1},         /* P 2.25 */
        {2560, 1920, 320, 200, PRESENT_INTEGER, PRESENT_SQUARE, 1},     /* P 4 */
    };
    static uint8_t screen[640 * 480];
    static uint8_t rgb[768];
    size_t k;
    int i;
    int ok = 1;
    for (k = 0; k < sizeof bad / sizeof bad[0]; k++) {
        int grid = 0;
        int n = flat_rows(bad[k].cw, bad[k].ch, bad[k].w, bad[k].h, bad[k].policy, bad[k].aspect, bad[k].q, &grid);
        CHECK(n == 0 && grid, "extension CRT5: %s: every source row has a scanline gap (%d without one)", bad[k].what,
              n);
    }
    for (k = 0; k < sizeof kept / sizeof kept[0]; k++) {
        ok &= same_as_crt4(kept[k].cw, kept[k].ch, kept[k].w, kept[k].h, kept[k].policy, kept[k].aspect, kept[k].q);
    }
    CHECK(ok, "extension CRT5: where CRT4's scanlines showed (P 1.5, 2.25, 2.5, 2.7, 4, 5.4) its levels are unchanged");
    CHECK(present_crt_grid_rule(960, 960) && present_crt_grid_rule(1920, 960) && present_crt_grid_rule(1080, 960) &&
              !present_crt_grid_rule(1440, 960) && !present_crt_grid_rule(2160, 960) &&
              !present_crt_grid_rule(1000, 400) && present_crt_grid_rule(800, 400),
          "extension CRT5: the rule: the two-row grid at P 1, 2, 1.125 and 2; CRT4's at P 1.5, 2.25 and 2.5");
    /* through the presentation: the Windows screen (one colour) in the default window's 1280 x 960 client */
    present_reset();
    memset(rgb, 0, sizeof rgb);
    rgb[3] = 0xC0;
    rgb[4] = 0xC0;
    rgb[5] = 0xC0;                                   /* index 1: Windows 3.1's light gray */
    memset(screen, 1, sizeof screen);
    present_set_options(PRESENT_INTEGER, PRESENT_NEAREST, PRESENT_SQUARE);
    present_set_view(g_v2, 1280, 960);
    present_set_crt(1);
    present_core(screen, 640, 480, rgb, 0, 0, 640, 480);
    ok = 1;
    for (i = 0; i < 480; i++) {
        uint32_t top = g_v2[(size_t)(2 * i) * 1280 + 640] & 0xFFu;
        uint32_t bot = g_v2[(size_t)(2 * i + 1) * 1280 + 640] & 0xFFu;
        ok &= bot * 100u <= top * 85u;
    }
    CHECK(ok, "extension CRT5: the Windows screen at 2x shows a darker scanline gap under every pixel row (row 0: %06X "
              "over %06X)",
          (unsigned)g_v2[640], (unsigned)g_v2[1280 + 640]);
    present_reset();
}

/* ---- extension CRT5b (the user's addition of 2026-10-21 about 00:30 UTC: in a window the scanlines shrank with the
 * picture; they shall look as full screen) ---- */
static uint32_t g_fsv[2560 * 1440];

/* a white w x h screen through the Windows profile into a cw x ch view on a monitor of mw x mh: the image rows'
 * brightness (the centre column) into b, the image rows returned */
static int32_t shown_rows(int32_t w, int32_t h, int aspect, int32_t cw, int32_t ch, int32_t mw, int32_t mh,
                          uint32_t *view, uint8_t *b, int32_t *period)
{
    static uint8_t screen[640 * 480];
    static uint8_t rgb[768];
    const PresentLayout *L;
    int32_t e;
    int32_t sh = 0;
    memset(rgb, 0xFF, sizeof rgb);
    memset(screen, 1, sizeof screen);
    present_reset();
    present_set_options(PRESENT_INTEGER, PRESENT_NEAREST, aspect);
    present_set_view(view, cw, ch);
    present_set_screen(mw, mh);
    present_set_crt(1);
    present_core(screen, w, h, rgb, 0, 0, w, h);
    L = present_view_layout();
    if (L != NULL) {
        sh = L->sh;
        for (e = 0; e < sh; e++) {
            b[e] = (uint8_t)(view[(size_t)(L->oy + e) * cw + L->ox + L->sw / 2] & 0xFFu);
        }
    }
    *period = present_crt_period_rows();
    present_reset();
    return sh;
}

static void windowed(void)
{
    static const struct {
        int32_t w, h;
        int aspect;
        int32_t cw, ch, mw, mh, fs_rows;
        const char *what;
    } cases[] = {
        {320, 200, PRESENT_ASPECT_4_3, 1280, 960, 1920, 1080, 1000, "320x200 at 4:3 in a 1280x960 window, 1080p"},
        {640, 480, PRESENT_SQUARE, 1280, 960, 2560, 1440, 1440, "640x480 in a 1280x960 window, 1440p"},
        {640, 480, PRESENT_SQUARE, 1280, 960, 1920, 1080, 960, "640x480 in a 1280x960 window, 1080p"},
        {320, 200, PRESENT_ASPECT_4_3, 1000, 700, 2560, 1440, 1400, "320x200 at 4:3 in a 1000x700 window, 1440p"},
    };
    static uint8_t fs[1440];
    static uint8_t win[1440];
    size_t k;
    for (k = 0; k < sizeof cases / sizeof cases[0]; k++) {
        int32_t pf = 0;
        int32_t pw = 0;
        int32_t nf = shown_rows(cases[k].w, cases[k].h, cases[k].aspect, cases[k].mw, cases[k].mh, cases[k].mw,
                                cases[k].mh, g_fsv, fs, &pf);
        int32_t nw = shown_rows(cases[k].w, cases[k].h, cases[k].aspect, cases[k].cw, cases[k].ch, cases[k].mw,
                                cases[k].mh, g_v2, win, &pw);
        int32_t e;
        int same = nf == cases[k].fs_rows && pf == nf && pw == nf && nw > 0 && nw <= nf;
        int gaps = 0;
        for (e = 0; same && e < nw; e++) {
            same &= win[e] == fs[e];
            gaps += e > 0 && e + 1 < nw && win[e] < win[e - 1] && win[e] <= win[e + 1];
        }
        CHECK(same && gaps * 3 >= nw / 2,
              "extension CRT5b: %s: the window's rows have the full screen's scanlines (period rows %d/%d, full screen "
              "image %d rows, window %d, gaps %d)",
              cases[k].what, (int)pw, (int)pf, (int)nf, (int)nw, gaps);
    }
    {
        int32_t p = 0;
        int32_t n = shown_rows(640, 480, PRESENT_SQUARE, 1280, 960, 0, 0, g_v2, win, &p);
        CHECK(n == 960 && p == 960 && win[0] != win[1], "extension CRT5b: no monitor (headless): the window's own image "
                                                        "rows (%d), CRT5's grid", (int)p);
    }
}

/* ---- extension CRT6 (the user's report of 2026-10-22: the gameplay's scanlines super-fine, the intro, title, Birth
 * and setup screens' accepted; the filter consistent on every screen) ---- */
static PresentFrame g_tf;
static uint8_t g_tq = 2u;
static int g_tplay;

static int tp_available(const char **reason)
{
    (void)reason;
    return 1;
}

static int tp_shows_core(void)
{
    return 0;
}

static const PresentFrame *tp_frame(PresentRect *damage)
{
    *damage = g_tf.damage;
    memset(&g_tf.damage, 0, sizeof g_tf.damage);
    return &g_tf;
}

static const PresentFrame *tp_peek(void)
{
    return &g_tf;
}

static int tp_cursor(PresentCursor *out, int *changed)
{
    (void)out;
    *changed = 0;
    return 0;
}

static uint8_t tp_input_frame(void)
{
    return g_tq;
}

static int tp_in_play(void)
{
    return g_tplay;
}

/* a stand-in for the DOS profile: its frame (q 1: an N frame, 2: an A frame), in play or not */
static const PresentProfile g_tp = {"test", tp_available, NULL, NULL, NULL, NULL, NULL, tp_shows_core, tp_frame,
                                    tp_peek, tp_cursor, NULL, tp_input_frame, NULL, tp_in_play};

static uint32_t g_v6[2560 * 1600];

typedef struct Shown {
    int32_t sh;                      /* image rows */
    int32_t lines, ph;               /* the filter's scanlines and period rows */
    int32_t gaps;                    /* rows darker than both neighbours */
    double per, depth;               /* image rows per gap; 1 - darkest / brightest */
    uint8_t b[1600];                 /* the image rows' brightness (the centre column) */
} Shown;

/* a white frame shown with "CRT scanlines" on: dos 0 the Windows profile's w x h virtual screen; dos 1 the stand-in's
 * frame (input frame q, in play or not); policy pol, aspect items asp, a cw x ch view on a monitor mw x mh (0: none) */
static void crt6_show(int dos, int32_t w, int32_t h, int q, int play, int pol, int asp, int32_t cw, int32_t ch,
                      int32_t mw, int32_t mh, Shown *o)
{
    /* the largest game screen (host.h: 2726 x 1600); unit MAC0: it was 1280 x 800, smaller than the 1706 x 1066
     * windowless case, whose rows were read past its end (clang's AddressSanitizer, test_crt; MSVC's did not see it) */
    static uint8_t screen[2726 * 1600];
    static uint8_t rgb[768];
    const PresentLayout *L;
    int32_t e;
    int mx = 0;
    int mn = 255;
    memset(o, 0, sizeof *o);
    memset(rgb, 0xFF, sizeof rgb);
    memset(screen, 1, sizeof screen);
    present_reset();
    present_set_options(pol, PRESENT_NEAREST, asp);
    if (dos) {
        int32_t i;
        present_frame_init(&g_tf, w, h);
        for (i = 0; i < w * h; i++) {
            g_tf.px[i] = 0x00FFFFFFu;
        }
        g_tq = (uint8_t)q;
        g_tplay = play;
        present_profile_register(PRESENT_PROFILE_DOS, &g_tp);
        (void)present_start_profile(PRESENT_PROFILE_DOS, NULL);
    }
    present_set_view(g_v6, cw, ch);
    present_set_screen(mw, mh);
    present_set_crt(1);
    if (!dos) {
        present_core(screen, w, h, rgb, 0, 0, w, h);
    }
    L = present_view_layout();
    if (L != NULL) {
        o->sh = L->sh < 1600 ? L->sh : 1600;
        for (e = 0; e < o->sh; e++) {
            o->b[e] = (uint8_t)(g_v6[(size_t)(L->oy + e) * (size_t)cw + (size_t)(L->ox + L->sw / 2)] & 0xFFu);
            mx = o->b[e] > mx ? o->b[e] : mx;
            mn = o->b[e] < mn ? o->b[e] : mn;
        }
        for (e = 1; e + 1 < o->sh; e++) {
            o->gaps += o->b[e] < o->b[e - 1] && o->b[e] <= o->b[e + 1];
        }
    }
    o->lines = present_crt_rows();
    o->ph = present_crt_period_rows();
    o->per = o->gaps > 0 ? (double)o->sh / (double)o->gaps : 0.0;
    o->depth = mx > 0 ? (double)(mx - mn) / (double)mx : 0.0;
    if (dos) {
        (void)present_start_profile(PRESENT_PROFILE_WINDOWS, NULL);
        present_profile_register(PRESENT_PROFILE_DOS, NULL);
        present_frame_free(&g_tf);
    }
    present_reset();
}

/* the gameplay's rows equal the title's first rows (so the same period, depth and phase), period and depth checked */
static int same_look(const Shown *g, const Shown *t)
{
    int32_t n = g->sh < t->sh ? g->sh : t->sh;
    int32_t e;
    int ok = n > 100 && g->gaps > 0 && t->gaps > 0;
    for (e = 0; ok && e < n; e++) {
        ok &= g->b[e] == t->b[e];
    }
    return ok && fabs(g->per - t->per) < 0.02 && fabs(g->depth - t->depth) < 0.005;
}

static void gameplay(void)
{
    static const struct {
        int dos;
        int32_t w, h;                /* the gameplay frame */
        int32_t cw, ch;              /* the view (the monitor's size: full screen) */
        const char *what;
    } cases[] = {
        {0, 1280, 800, 2560, 1600, "Windows game screen 1280x800 (kept 2x) full screen"},
        {0, 853, 533, 2560, 1600, "Windows game screen 853x533 full screen"},
        {0, 1280, 760, 2560, 1520, "Windows game screen 1280x760 in a maximized 2560x1520 window"},
        {0, 1706, 1066, 2560, 1600, "a windowless canvas 1706x1066 (1.5x) full screen"},
        {0, 640, 480, 1280, 960, "Windows game screen 640x480 in a 1280x960 window"},
        {1, 1280, 800, 2560, 1600, "DOS A frame 1280x800 in play full screen"},
        {1, 853, 506, 2560, 1520, "DOS A frame 853x506 in play in a maximized window"},
        {1, 640, 480, 1280, 960, "DOS A frame 640x480 in play in a 1280x960 window"},
    };
    int pol;
    size_t k;
    Shown *t = (Shown *)calloc(1, sizeof(Shown));
    Shown *g = (Shown *)calloc(1, sizeof(Shown));
    if (t == NULL || g == NULL) {
        CHECK(0, "extension CRT6: memory");
        free(t);
        free(g);
        return;
    }
    for (pol = 0; pol < 2; pol++) {
        for (k = 0; k < sizeof cases / sizeof cases[0]; k++) {
            if (cases[k].dos) {
                crt6_show(1, 320, 200, 1, 0, pol, PRESENT_ASPECT_4_3 | PRESENT_ASPECT_PLAY, 2560, 1600, 2560, 1600, t);
                crt6_show(1, cases[k].w, cases[k].h, 2, 1, pol, PRESENT_ASPECT_4_3 | PRESENT_ASPECT_PLAY, cases[k].cw,
                          cases[k].ch, 2560, 1600, g);
            } else {
                crt6_show(0, 640, 480, 1, 0, pol, PRESENT_SQUARE, 2560, 1600, 2560, 1600, t);
                crt6_show(0, cases[k].w, cases[k].h, 1, 0, pol, PRESENT_SQUARE, cases[k].cw, cases[k].ch, 2560, 1600,
                          g);
            }
            CHECK(same_look(g, t) && g->lines == t->lines && g->ph == t->ph,
                  "extension CRT6: %s (%s) has the title's scanlines on the 2560x1600 monitor: a gap every %.3f rows, "
                  "depth %.3f, scanlines %d over %d rows (the title: %.3f, %.3f, %d over %d)",
                  cases[k].what, pol ? "fit" : "integer", g->per, g->depth, (int)g->lines, (int)g->ph, t->per,
                  t->depth, (int)t->lines, (int)t->ph);
        }
    }
    /* the accepted screens keep their own base: the Windows 640x480 screen, a DOS N frame and a DOS A frame before
     * play (two scanlines per source row over the frame's own full-screen rows, CRT5b) */
    crt6_show(0, 640, 480, 1, 0, PRESENT_INTEGER, PRESENT_SQUARE, 1280, 960, 2560, 1600, t);
    CHECK(t->lines == 960 && t->ph == 1440, "extension CRT6: the Windows screen keeps 960 scanlines over its 1440 "
                                            "full-screen rows (%d, %d)", (int)t->lines, (int)t->ph);
    crt6_show(1, 320, 200, 1, 0, PRESENT_FIT, PRESENT_ASPECT_4_3, 1280, 960, 1920, 1080, t);
    CHECK(t->lines == 400 && t->ph == 1080, "extension CRT6: the DOS title keeps 400 scanlines over its 1080 "
                                            "full-screen rows (%d, %d)", (int)t->lines, (int)t->ph);
    crt6_show(1, 640, 480, 2, 0, PRESENT_INTEGER, PRESENT_ASPECT_4_3, 1280, 960, 2560, 1600, t);
    CHECK(t->lines == 480 && t->ph == 1440, "extension CRT6: a DOS A frame before play keeps 480 scanlines over its "
                                            "1440 full-screen rows (%d, %d)", (int)t->lines, (int)t->ph);
    /* without a monitor (the headless host): the reference laid out in the client */
    crt6_show(0, 640, 480, 1, 0, PRESENT_INTEGER, PRESENT_SQUARE, 2560, 1600, 0, 0, t);
    crt6_show(0, 1280, 800, 1, 0, PRESENT_INTEGER, PRESENT_SQUARE, 2560, 1600, 0, 0, g);
    CHECK(same_look(g, t) && g->ph == 1440, "extension CRT6: without a monitor the game screen has the title's "
                                            "scanlines in the same client (period rows %d)", (int)g->ph);
    /* the start of play changes the base with the same layout: the whole client is filtered again (a small damage
     * then equals a whole redraw) */
    {
        static uint32_t part[1280 * 960];
        PresentRect d;
        int32_t i;
        present_reset();
        present_set_options(PRESENT_INTEGER, PRESENT_NEAREST, PRESENT_ASPECT_4_3);
        present_frame_init(&g_tf, 640, 480);
        for (i = 0; i < 640 * 480; i++) {
            g_tf.px[i] = 0x00C0C0C0u;
        }
        g_tq = 2u;
        g_tplay = 0;
        present_profile_register(PRESENT_PROFILE_DOS, &g_tp);
        (void)present_start_profile(PRESENT_PROFILE_DOS, NULL);
        present_set_view(g_v6, 1280, 960);
        present_set_screen(2560, 1600);
        present_set_crt(1);
        g_tplay = 1;
        g_tf.px[100 * 640 + 100] = 0x00FF0000u;
        d.l = 100;
        d.t = 100;
        d.r = 101;
        d.b = 101;
        present_frame_damage(&g_tf, d);
        present_tick_flush(1000000u);
        memcpy(part, g_v6, sizeof part);
        present_set_options(PRESENT_INTEGER, PRESENT_NEAREST, PRESENT_ASPECT_4_3);   /* the whole client again */
        CHECK(memcmp(part, g_v6, sizeof part) == 0 && present_crt_rows() == 400,
              "extension CRT6: at the start of play the whole picture takes the new base (%d scanlines)",
              (int)present_crt_rows());
        (void)present_start_profile(PRESENT_PROFILE_WINDOWS, NULL);
        present_profile_register(PRESENT_PROFILE_DOS, NULL);
        present_frame_free(&g_tf);
        present_reset();
    }
    free(t);
    free(g);
}

int main(int argc, char **argv)
{
    if (argc < 3) {
        fprintf(stderr, "usage: test_crt <gamedata> <outdir>\n");
        return 2;
    }
    (void)argv;
    tables();
    timing();
    doublescan();
    option();
    robust();                                    /* extension CRT5 */
    windowed();                                  /* extension CRT5b */
    gameplay();                                  /* extension CRT6 */
    printf("test_crt: %s (%d checks, %d failures)\n", g_fail ? "FAIL" : "PASS", g_checks, g_fail);
    return g_fail ? 1 : 0;
}
