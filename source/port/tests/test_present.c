/*
 * test_present.c - the presentation layer's scaler (extension prompt 7.1; DESIGN.md 12): golden
 * hashes of hand-written synthetic frames scaled by every policy, filter and aspect into the
 * client sizes of 7.1 and odd sizes; the inverse mapping's properties; damage rendering equal to a
 * whole rendering; the integer policy's 6/5 pairs; the Windows profile's frame equal to the RGB
 * conversion of an indexed screen.  Extension D3 (ext-d1-draft-A.md 13.4): the profiles through a
 * test profile in the DOS slot: the tick's throttle, the switch at the next tick, the show reasons,
 * refused requests, the samples, present_core's host_present once whatever the profile with the
 * Windows frame current before on_core_present, the re-layout on a frame-size change, the 4:3 aspect
 * on 320x200 frames only, present_shown_indexed, the game screen independent of the profile and the
 * cursor route.  Extensions UX1, UX1b: the DOS pointer's factors (present_pointer_factors_of) at the 7.1
 * sizes for every combo and frame kind, and present_pointer_factors through the facade.  No original
 * data.
 *
 * Usage: test_present <gamedata> <outdir>   (outdir receives present-goldens.txt, every case)
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "../platform/w16/sha256.h"
#include "../present/frame.h"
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

static const int32_t g_sizes[][2] = {
    {640, 480},   {800, 600},   {1024, 768},  {1280, 720},  {1366, 768},  {1920, 1080},
    {2560, 1440}, {3840, 2160}, {641, 481},   {1001, 703},  {1599, 1199}, {600, 400},
};
#define NSIZES ((int)(sizeof g_sizes / sizeof g_sizes[0]))

/* the synthetic frames: a hand-written pattern, never original data */
static void pattern(uint32_t *px, int32_t w, int32_t h, uint32_t salt)
{
    int32_t x;
    int32_t y;
    for (y = 0; y < h; y++) {
        for (x = 0; x < w; x++) {
            uint32_t r = ((uint32_t)x * 7u + (uint32_t)y * 13u + salt) & 0xFFu;
            uint32_t g = ((uint32_t)x ^ (uint32_t)y ^ (salt >> 8)) & 0xFFu;
            uint32_t b = ((uint32_t)x * (uint32_t)y + salt) & 0xFFu;
            px[(size_t)y * (size_t)w + (size_t)x] = (r << 16) | (g << 8) | b;
        }
    }
}

static void hex_of(const uint8_t d[32], char out[65])
{
    static const char hx[] = "0123456789abcdef";
    int i;
    for (i = 0; i < 32; i++) {
        out[2 * i] = hx[d[i] >> 4];
        out[2 * i + 1] = hx[d[i] & 15u];
    }
    out[64] = '\0';
}

static void hash_pixels(Sha256 *c, const uint32_t *px, size_t n)
{
    size_t i;
    for (i = 0; i < n; i++) {
        uint8_t b[4];
        b[0] = (uint8_t)(px[i] & 0xFFu);
        b[1] = (uint8_t)((px[i] >> 8) & 0xFFu);
        b[2] = (uint8_t)((px[i] >> 16) & 0xFFu);
        b[3] = (uint8_t)(px[i] >> 24);
        sha256_update(c, b, 4u);
    }
}

typedef struct Combo {
    const char *name;
    int policy, filter;
} Combo;

static const Combo g_combos[] = {
    {"integer", PRESENT_INTEGER, PRESENT_NEAREST},
    {"fit-nearest", PRESENT_FIT, PRESENT_NEAREST},
    {"fit-sharp", PRESENT_FIT, PRESENT_SHARP},
};
#define NCOMBOS ((int)(sizeof g_combos / sizeof g_combos[0]))

typedef struct FrameKind {
    const char *name;
    int32_t w, h;
    int aspect;
} FrameKind;

static const FrameKind g_kinds[] = {
    {"640x480", 640, 480, PRESENT_SQUARE},
    {"320x200", 320, 200, PRESENT_SQUARE},
    {"320x200-4:3", 320, 200, PRESENT_ASPECT_4_3},
};
#define NKINDS ((int)(sizeof g_kinds / sizeof g_kinds[0]))

/* golden hashes of each (combo, frame kind) over all client sizes, in g_sizes order: the digest of
 * every case's digest (recorded 2026-10-10; per-case digests in <outdir>/present-goldens.txt).
 * Integer 640x480 re-recorded 2026-10-10 for F105 (DESIGN.md 12.4): its 600x400 case, a client
 * smaller than the frame, is now fit's 533x400 at 33,0 instead of a 640x480 block cut at -20,-40;
 * every other case's digest is unchanged.  The stretch groups went with the policy (phase G). */
static const char *const g_golden[NCOMBOS][NKINDS] = {
    {"b8d1d77cfca4ee65b711f5720967bad435b855113ae0649243b18a85b04002cf",
     "137d78587104e3d060efcfb393b8f74be2e42d49940da293ef563681cbec0d10",
     "9ff732bcc1980e7e00cbe360b1cdacebb6d49c347cf7a911ab32c6785bfb6784"},
    {"df904d21b6a2c1a0858db50bc2862fdea5854cf424fffa291ff60dc8cd40068e",
     "9add56b6dca7f8fa2146c22059c077b7a943b46941c5f46c3025455b2c475b63",
     "9f32164175805b38c4ec6f1b16939b407ffb8b026a42e94d864dc9de332f961f"},
    {"f57dbe2275dca316e6aaf11e431ee8819302b936401ad4aacfab4c83329e6c20",
     "c79455eb25957c1a3372b490db6500d5703f2263393adb2c233159fa5fef21ee",
     "9adde317c91ecd86a4765299e3bded6b91034bba5acdc7e53bc41a2f51840015"},
};

/* properties of one layout: every client pixel maps into the frame; on the image the mapping is
 * the nearest filter's sample; under integer every pixel of a block maps back to its pixel */
static void check_mapping(const PresentLayout *L, const PresentScaler *s, const char *what)
{
    int32_t step = (L->cw > 1000 || L->ch > 1000) ? 7 : 1;
    int32_t hx;
    int32_t hy;
    int bad = 0;
    for (hy = -3; hy < L->ch + 3 && !bad; hy += step) {
        for (hx = -3; hx < L->cw + 3 && !bad; hx += step) {
            int32_t lx;
            int32_t ly;
            int on = present_map_point(L, hx, hy, &lx, &ly);
            int img = hx >= L->ox && hx < L->ox + L->sw && hy >= L->oy && hy < L->oy + L->sh;
            if (lx < 0 || lx >= L->w || ly < 0 || ly >= L->h || on != img) {
                bad = 1;
            } else if (img && L->policy == PRESENT_INTEGER) {
                bad = lx != (hx - L->ox) / L->kx || ly != (hy - L->oy) / L->ky;
            } else if (img && L->filter == PRESENT_NEAREST && s->col != NULL) {
                bad = lx != s->col[hx - L->ox] || ly != s->row[hy - L->oy];
            }
            if (bad) {
                CHECK(0, "%s: client (%d,%d) maps to (%d,%d) on=%d image=%d", what, (int)hx,
                      (int)hy, (int)lx, (int)ly, on, img);
            }
        }
    }
    CHECK(!bad, "%s: mapping", what);
}

/* ---- PERF-68: the region (frame.h) and the scale that writes only what differs (scale.h) ---- */
static uint32_t g_rnd = 0x1234ABCDu;
static uint32_t rnd(uint32_t n)
{
    g_rnd = g_rnd * 1664525u + 1013904223u;
    return (g_rnd >> 8) % n;
}

/* a region's shape: its spans ascending, apart, inside the box's columns (rows 1); 1 when it holds */
static int region_shape(const PresentRegion *g)
{
    int32_t y;
    if (!g->rows) {
        return 1;
    }
    for (y = g->box.t; y < g->box.b; y++) {
        const PresentSpan *sp = NULL;
        PresentSpan one;
        int32_t n = present_region_row(g, y, &sp, &one);
        int32_t i;
        for (i = 0; i < n; i++) {
            if (sp[i].l >= sp[i].r || sp[i].l < g->box.l || sp[i].r > g->box.r || (i > 0 && sp[i].l <= sp[i - 1].r)) {
                return 0;
            }
        }
    }
    return 1;
}

/* 1 when pixel (x, y) lies in the region */
static int region_has(const PresentRegion *g, int32_t x, int32_t y)
{
    const PresentSpan *sp = NULL;
    PresentSpan one;
    int32_t n = present_region_row(g, y, &sp, &one);
    int32_t i;
    for (i = 0; i < n; i++) {
        if (x >= sp[i].l && x < sp[i].r) {
            return 1;
        }
    }
    return 0;
}

/* every client pixel where the pictures a and b (cw x ch) differ lies in the region; 1 when it holds */
static int region_covers(const PresentRegion *g, const uint32_t *a, const uint32_t *b, int32_t cw, int32_t ch)
{
    int32_t x;
    int32_t y;
    for (y = 0; y < ch; y++) {
        const uint32_t *p = a + (size_t)y * (size_t)cw;
        const uint32_t *q = b + (size_t)y * (size_t)cw;
        if (memcmp(p, q, (size_t)cw * 4u) == 0) {
            continue;
        }
        for (x = 0; x < cw; x++) {
            if (p[x] != q[x] && !region_has(g, x, y)) {
                return 0;
            }
        }
    }
    return 1;
}

/* the builder against a bitmap model: random boxes and spans (touching, overlapping, outside the box), the copy,
 * the row access, the whole region and the overflow */
static void region_cases(void)
{
    enum { MW = 96, MH = 40 };
    static uint8_t model[MH][MW];
    PresentRegion g;
    PresentRegion c;
    PresentRect box;
    int t;
    memset(&g, 0, sizeof g);
    memset(&c, 0, sizeof c);
    for (t = 0; t < 400; t++) {
        int32_t x;
        int32_t y;
        int64_t area = 0;
        int bad = 0;
        box.l = (int32_t)rnd(30);
        box.t = (int32_t)rnd(12);
        box.r = box.l + (int32_t)rnd(60);          /* (sometimes empty) */
        box.b = box.t + (int32_t)rnd(26);
        memset(model, 0, sizeof model);
        present_region_begin(&g, &box);
        for (y = box.t - 2; y < box.b + 2; y++) {
            int32_t at = box.l - 5;
            int k;
            int ns = (int)rnd(6);
            if (rnd(4) == 0u) {
                continue;                          /* a row without spans */
            }
            for (k = 0; k < ns; k++) {
                int32_t l = at + (int32_t)rnd(12);
                int32_t r = l + (int32_t)rnd(14);  /* (sometimes empty) */
                present_region_span(&g, y, l, r);
                for (x = l; x < r; x++) {
                    if (y >= box.t && y < box.b && x >= box.l && x < box.r) {
                        model[y][x] = 1;
                    }
                }
                at = l + (int32_t)rnd(4);          /* the next: ascending, may touch or overlap this one */
            }
        }
        present_region_end(&g);
        present_region_copy(&c, &g);
        CHECK(g.rows == 1 && region_shape(&g), "region %d: shape", t);
        CHECK(c.rows == 1 && c.n == g.n && memcmp(&c.box, &g.box, sizeof g.box) == 0 && region_shape(&c),
              "region %d: copy", t);
        for (y = 0; y < MH; y++) {
            for (x = 0; x < MW; x++) {
                if (region_has(&g, x, y) != model[y][x] || region_has(&c, x, y) != model[y][x]) {
                    bad++;
                }
                area += model[y][x];
            }
        }
        CHECK(bad == 0, "region %d: %d pixels differ from the model", t, bad);
        CHECK(present_region_area(&g) == area && present_region_area(&c) == area, "region %d: area", t);
        /* the box whole */
        present_region_whole(&c, &box);
        bad = 0;
        for (y = 0; y < MH; y++) {
            for (x = 0; x < MW; x++) {
                int in = x >= box.l && x < box.r && y >= box.t && y < box.b;
                if (region_has(&c, x, y) != in) {
                    bad++;
                }
            }
        }
        CHECK(bad == 0 && c.rows == 0, "region %d: whole", t);
        CHECK(present_region_area(&c) == (box.r > box.l && box.b > box.t ? (int64_t)(box.r - box.l) * (box.b - box.t)
                                                                         : 0), "region %d: whole area", t);
    }
    {
        /* more spans than PRESENT_REGION_SPANS: the box whole; one fewer row: kept */
        int32_t x;
        int32_t y;
        box.l = 0;
        box.t = 0;
        box.r = 1200;
        box.b = 500;
        present_region_begin(&g, &box);
        for (y = box.t; y < box.b; y++) {
            for (x = 0; x < 1200; x += 2) {
                present_region_span(&g, y, x, x + 1);     /* 600 a row: 300,000 */
            }
        }
        present_region_end(&g);
        CHECK(g.rows == 0 && present_region_area(&g) == 1200 * 500, "region: overflow gives the box");
        present_region_copy(&c, &g);
        CHECK(c.rows == 0 && memcmp(&c.box, &box, sizeof box) == 0, "region: overflow copied");
        box.b = 436;                                      /* 261,600 spans */
        present_region_begin(&g, &box);
        for (y = box.t; y < box.b; y++) {
            for (x = 0; x < 1200; x += 2) {
                present_region_span(&g, y, x, x + 1);
            }
        }
        present_region_end(&g);
        CHECK(g.rows == 1 && g.n == 600 * 436 && region_shape(&g) && present_region_area(&g) == 600 * 436,
              "region: under the cap");
        present_region_copy(&c, &g);
        CHECK(c.rows == 1 && c.n == g.n && region_has(&c, 1198, 435) && !region_has(&c, 1199, 435),
              "region: large copy");
    }
    present_region_free(&g);
    present_region_free(&c);
    CHECK(g.sp == NULL && g.row == NULL && c.cap == 0, "region: freed");
}

/* ---- PERF-68 (step 2): lists of rectangles (frame.h present_parts_add, present_region_of_rects) ---- */
enum { PM_W = 96, PM_H = 64 };

static PresentRect rc4(int32_t l, int32_t t, int32_t r, int32_t b)
{
    PresentRect q;
    q.l = l;
    q.t = t;
    q.r = r;
    q.b = b;
    return q;
}

/* the n rectangles' pixels set in the bitmap m (PM_W x PM_H; cut to it, and to box when not NULL) */
static void rects_paint(uint8_t m[PM_H][PM_W], const PresentRect *r, int n, const PresentRect *box)
{
    int i;
    for (i = 0; i < n; i++) {
        int32_t x;
        int32_t y;
        for (y = r[i].t; y < r[i].b; y++) {
            for (x = r[i].l; x < r[i].r; x++) {
                if (x >= 0 && x < PM_W && y >= 0 && y < PM_H &&
                    (box == NULL || (x >= box->l && x < box->r && y >= box->t && y < box->b))) {
                    m[y][x] = 1;
                }
            }
        }
    }
}

/* PERF-68 (step 3): present_bytes_in_range against a plain loop: every lo <= hi with every byte value at positions 0, 3
 * and 7 among fillers outside the range, then random buffers of odd lengths and random ranges */
static int range_plain(const uint8_t *p, size_t n, int lo, int hi)
{
    size_t i;
    for (i = 0; i < n; i++) {
        if (p[i] >= lo && p[i] <= hi) {
            return 1;
        }
    }
    return 0;
}

static void range_cases(void)
{
    static const int pos[3] = {0, 3, 7};
    uint8_t b[48];
    uint32_t rng = 12345u;
    long bad = 0;
    long n = 0;
    int lo;
    int hi;
    int k;
    int v;
    for (lo = 0; lo < 256; lo++) {
        for (hi = lo; hi < 256; hi++) {
            int fill = hi < 255 ? hi + 1 : lo - 1;       /* (lo 0, hi 255: every byte in range) */
            for (k = 0; k < 3; k++) {
                for (v = 0; v < 256; v++) {
                    memset(b, fill & 255, 11u);
                    b[pos[k]] = (uint8_t)v;
                    bad += present_bytes_in_range(b, 11u, (uint8_t)lo, (uint8_t)hi) != range_plain(b, 11u, lo, hi);
                    n++;
                }
            }
        }
    }
    for (k = 0; k < 200000; k++) {
        size_t len;
        size_t i;
        rng = rng * 1103515245u + 12345u;
        len = (size_t)((rng >> 16) % 48u);
        for (i = 0; i < len; i++) {
            rng = rng * 1103515245u + 12345u;
            b[i] = (uint8_t)(rng >> 16);
        }
        rng = rng * 1103515245u + 12345u;
        lo = (int)((rng >> 16) & 255u);
        rng = rng * 1103515245u + 12345u;
        hi = (int)((rng >> 16) & 255u);
        bad += present_bytes_in_range(b, len, (uint8_t)lo, (uint8_t)hi) != range_plain(b, len, lo, hi);
        n++;
    }
    CHECK(bad == 0, "present_bytes_in_range: %ld of %ld differ from a plain loop", bad, n);
}

/* PERF-68 (main2): present_frame_from_palette_step against a whole conversion: random pictures (with rectangles of
 * the changed entries) and palettes whose changed entries are one entry, a run, scattered, more than 128 apart, all
 * 256, or none; rectangles of odd widths and places; the frame the whole conversion's, its damage r, and the region
 * exactly the converted pixels (those whose entry changed) */
static void step_cases(void)
{
    enum { SW = 83, SH = 29 };
    static uint8_t pic[SH * SW];
    static uint8_t was[768];
    static uint8_t now[768];
    PresentFrame f;
    PresentFrame g;
    PresentRegion rg;
    uint32_t rng = 777u;
    long bad = 0;
    long badr = 0;
    long badn = 0;
    long bad_rects = 0;
    int t;
    memset(&rg, 0, sizeof rg);
    present_frame_init(&f, SW, SH);
    present_frame_init(&g, SW, SH);
    for (t = 0; t < 600; t++) {
        PresentRect r;
        PresentRect all;
        int kind = t % 6;
        int i;
        int32_t x;
        int32_t y;
        int64_t want = 0;
        int64_t got;
        uint8_t chg[256];
        for (i = 0; i < 768; i++) {
            rng = rng * 1103515245u + 12345u;
            was[i] = (uint8_t)(rng >> 16);
            now[i] = was[i];
        }
        memset(chg, 0, sizeof chg);
        for (i = 0; i < 256; i++) {
            int c;
            rng = rng * 1103515245u + 12345u;
            c = kind == 0 ? i == 77 : kind == 1 ? (i >= 224 && i < 240) : kind == 2 ? ((rng >> 16) % 9u == 0u)
              : kind == 3 ? (i == 3 || i == 250) : kind == 4 ? 1 : 0;
            if (c) {
                now[3 * i + (int)((rng >> 20) % 3u)] ^= (uint8_t)(1u + ((rng >> 8) & 0x7Fu));
                chg[i] = 1;
            }
        }
        for (i = 0; i < SW * SH; i++) {
            rng = rng * 1103515245u + 12345u;
            pic[i] = (uint8_t)(rng >> 16);
            if (kind == 1 && (rng >> 28) < 4u) {
                pic[i] = (uint8_t)(224u + ((rng >> 8) & 15u));   /* (runs of the changed entries) */
            }
        }
        all.l = 0;
        all.t = 0;
        all.r = SW;
        all.b = SH;
        present_frame_from_indexed(&f, pic, SW, was, all);
        rng = rng * 1103515245u + 12345u;
        r.l = (int32_t)((rng >> 16) % 40u) - 3;
        rng = rng * 1103515245u + 12345u;
        r.t = (int32_t)((rng >> 16) % 14u) - 2;
        rng = rng * 1103515245u + 12345u;
        r.r = r.l + 1 + (int32_t)((rng >> 16) % 60u);
        rng = rng * 1103515245u + 12345u;
        r.b = r.t + 1 + (int32_t)((rng >> 16) % 20u);
        memcpy(g.px, f.px, (size_t)SW * SH * 4u);
        present_frame_from_indexed(&g, pic, SW, now, r);   /* the whole conversion of r */
        memset(&f.damage, 0, sizeof f.damage);
        got = present_frame_from_palette_step(&f, pic, SW, was, now, r, &rg);
        bad += memcmp(f.px, g.px, (size_t)SW * SH * 4u) != 0;
        {
            PresentRect c = r;
            present_rect_clip(&c, SW, SH);
            bad += !present_rect_empty(&c) && memcmp(&f.damage, &c, sizeof c) != 0;
            for (y = 0; y < SH; y++) {
                for (x = 0; x < SW; x++) {
                    int in = !present_rect_empty(&c) && x >= c.l && x < c.r && y >= c.t && y < c.b &&
                             chg[pic[y * SW + x]];
                    want += in;
                    badr += in != (rg.rows ? region_has(&rg, x, y) : 0);
                }
            }
        }
        badn += want != got;
        {
            /* present_region_rects: at most max rectangles holding every pixel of the region (max 1, 5 and 40) */
            static const int mx[3] = {1, 5, 40};
            PresentRect rr[40];
            int q;
            for (q = 0; q < 3; q++) {
                int nr = present_region_rects(&rg, 1 + t % 9, 1 + t % 13, rr, mx[q]);
                bad_rects += nr < 0 || nr > mx[q] || (want > 0 && nr == 0);
                for (y = 0; y < SH; y++) {
                    for (x = 0; x < SW; x++) {
                        if (rg.rows && region_has(&rg, x, y)) {
                            int j;
                            int in = 0;
                            for (j = 0; j < nr; j++) {
                                in |= x >= rr[j].l && x < rr[j].r && y >= rr[j].t && y < rr[j].b;
                            }
                            bad_rects += !in;
                        }
                    }
                }
            }
        }
    }
    CHECK(bad == 0 && badr == 0 && badn == 0, "palette step: %ld frames, %ld region pixels, %ld counts differ", bad,
          badr, badn);
    CHECK(bad_rects == 0, "present_region_rects: %ld pixels or counts wrong", bad_rects);
    present_region_free(&rg);
    present_frame_free(&f);
    present_frame_free(&g);
}

static void parts_cases(void)
{
    enum { LN = 6 };
    static uint8_t was[PM_H][PM_W];
    static uint8_t now[PM_H][PM_W];
    PresentRect l[LN + 1];
    PresentRect keep[LN + 1];
    PresentRect a;
    PresentRegion g;
    int n = 0;
    int t;
    memset(&g, 0, sizeof g);
    memset(l, 0, sizeof l);
    /* an empty one, one inside another: nothing; room: appended, in order */
    a = rc4(10, 10, 30, 30);
    n = present_parts_add(l, n, LN, &a);
    CHECK(n == 1 && memcmp(&l[0], &a, sizeof a) == 0, "parts: the first");
    a = rc4(12, 12, 20, 20);
    n = present_parts_add(l, n, LN, &a);
    a = rc4(10, 10, 30, 30);
    n = present_parts_add(l, n, LN, &a);
    CHECK(n == 1 && memcmp(&l[0], &a, sizeof a) == 0, "parts: one inside another adds nothing");
    a = rc4(5, 5, 5, 9);
    n = present_parts_add(l, n, LN, &a);
    a = rc4(40, 9, 50, 2);
    n = present_parts_add(l, n, LN, &a);
    CHECK(n == 1, "parts: an empty one adds nothing");
    a = rc4(25, 25, 35, 35);                              /* overlaps the first, not inside it: its own entry */
    n = present_parts_add(l, n, LN, &a);
    CHECK(n == 2 && memcmp(&l[1], &a, sizeof a) == 0 && l[0].r == 30, "parts: appended");
    a = rc4(30, 10, 40, 30);                              /* touches the first: still its own entry (never merged
                                                             while there is room) */
    n = present_parts_add(l, n, LN, &a);
    CHECK(n == 3 && memcmp(&l[2], &a, sizeof a) == 0, "parts: a touching one appended");
    /* full: united with the one that grows least */
    l[0] = rc4(0, 0, 10, 10);
    l[1] = rc4(50, 50, 60, 60);
    a = rc4(12, 0, 14, 10);
    n = present_parts_add(l, 2, 2, &a);
    a = rc4(0, 0, 14, 10);
    CHECK(n == 2 && memcmp(&l[0], &a, sizeof a) == 0 && l[1].l == 50 && l[1].b == 60, "parts: full, the nearer grows");
    a = rc4(58, 58, 70, 61);
    n = present_parts_add(l, 2, 2, &a);
    a = rc4(50, 50, 70, 61);
    CHECK(n == 2 && memcmp(&l[1], &a, sizeof a) == 0 && l[0].r == 14, "parts: full, the other grows");
    /* random lists that fill: what the list held and the new rectangle are inside what it holds after */
    for (t = 0; t < 300; t++) {
        int max = 1 + (int)rnd(LN);
        int k;
        n = 0;
        for (k = 0; k < 24; k++) {
            int32_t x;
            int32_t y;
            int was_n = n;
            int lost = 0;
            a.l = (int32_t)rnd(PM_W) - 4;
            a.t = (int32_t)rnd(PM_H) - 4;
            a.r = a.l + (int32_t)rnd(20) - 2;              /* (sometimes empty) */
            a.b = a.t + (int32_t)rnd(16) - 2;
            memset(was, 0, sizeof was);
            memset(now, 0, sizeof now);
            rects_paint(was, l, n, NULL);
            rects_paint(was, &a, 1, NULL);
            memcpy(keep, l, sizeof keep);
            n = present_parts_add(l, n, max, &a);
            rects_paint(now, l, n, NULL);
            for (y = 0; y < PM_H; y++) {
                for (x = 0; x < PM_W; x++) {
                    lost += was[y][x] && !now[y][x];
                }
            }
            CHECK(lost == 0, "parts %d.%d: %d pixels dropped", t, k, lost);
            CHECK(n >= was_n && n <= max && n <= was_n + 1, "parts %d.%d: count %d after %d (max %d)", t, k, n, was_n,
                  max);
            if (n == was_n + 1) {
                CHECK(memcmp(l, keep, (size_t)was_n * sizeof l[0]) == 0 && memcmp(&l[was_n], &a, sizeof a) == 0,
                      "parts %d.%d: an append changed the list", t, k);
            }
        }
    }
    /* the region of rectangles against a bitmap: any order, overlapping, touching, empty, outside the box */
    for (t = 0; t < 400; t++) {
        PresentRect r[14];
        PresentRect box;
        int32_t x;
        int32_t y;
        int64_t area = 0;
        int bad = 0;
        int k;
        n = (int)rnd(15);
        box.l = (int32_t)rnd(30);
        box.t = (int32_t)rnd(20);
        box.r = box.l + (int32_t)rnd(66);                  /* (sometimes empty) */
        box.b = box.t + (int32_t)rnd(44);
        for (k = 0; k < n; k++) {
            if (k > 0 && rnd(4) == 0u) {
                r[k] = rc4(r[k - 1].r, r[k - 1].t + (int32_t)rnd(3), r[k - 1].r + (int32_t)rnd(9),
                           r[k - 1].b + (int32_t)rnd(5));   /* touches the one before */
            } else {
                r[k].l = (int32_t)rnd(PM_W + 8) - 8;
                r[k].t = (int32_t)rnd(PM_H + 8) - 8;
                r[k].r = r[k].l + (int32_t)rnd(40) - 2;
                r[k].b = r[k].t + (int32_t)rnd(30) - 2;
            }
        }
        memset(now, 0, sizeof now);
        rects_paint(now, r, n, &box);
        present_region_of_rects(&g, &box, r, n);
        CHECK(g.rows == 1 && memcmp(&g.box, &box, sizeof box) == 0 && region_shape(&g), "rects %d: shape", t);
        for (y = 0; y < PM_H; y++) {
            for (x = 0; x < PM_W; x++) {
                bad += region_has(&g, x, y) != now[y][x];
                area += now[y][x];
            }
        }
        CHECK(bad == 0, "rects %d: %d pixels differ from the model", t, bad);
        CHECK(present_region_area(&g) == area, "rects %d: area", t);
        if (n == 0) {
            CHECK(g.n == 0, "rects %d: none", t);
        }
    }
    {
        /* more rectangles than PRESENT_PARTS_MAX (the list made on the heap): 300 columns two apart, 40 rows, and
         * one row across them all in the middle */
        static PresentRect many[601];
        PresentRect box = rc4(0, 0, 1200, 500);
        int32_t y;
        int k;
        int bad = 0;
        for (k = 0; k < 300; k++) {
            many[k] = rc4(4 * k, 100, 4 * k + 2, 140);
        }
        many[300] = rc4(-5, 120, 2000, 121);
        present_region_of_rects(&g, &box, many, 301);
        CHECK(g.rows == 1 && region_shape(&g) && present_region_area(&g) == 300 * 2 * 39 + 1200, "rects: many");
        for (y = 0; y < 500; y++) {
            const PresentSpan *sp = NULL;
            PresentSpan one;
            int32_t ns = present_region_row(&g, y, &sp, &one);
            bad += ns != (y == 120 ? 1 : y >= 100 && y < 140 ? 300 : 0);
        }
        CHECK(bad == 0 && region_has(&g, 1199, 120) && !region_has(&g, 1199, 119) && region_has(&g, 1197, 139) &&
              !region_has(&g, 1198, 139), "rects: many rows (%d)", bad);
        /* more spans than PRESENT_REGION_SPANS (600 columns, 500 rows): the box whole */
        for (k = 0; k < 600; k++) {
            many[k] = rc4(2 * k, 0, 2 * k + 1, 500);
        }
        present_region_of_rects(&g, &box, many, 600);
        CHECK(g.rows == 0 && memcmp(&g.box, &box, sizeof box) == 0 && present_region_area(&g) == 1200 * 500,
              "rects: overflow gives the box");
        /* none, and an empty box: rows 1, no pixel */
        present_region_of_rects(&g, &box, many, 0);
        CHECK(g.rows == 1 && g.n == 0 && present_region_area(&g) == 0 && !region_has(&g, 10, 10), "rects: none");
        box = rc4(7, 7, 7, 30);
        present_region_of_rects(&g, &box, many, 600);
        CHECK(g.rows == 1 && g.n == 0 && present_region_area(&g) == 0, "rects: empty box");
    }
    present_region_free(&g);
}

static void goldens(const char *outdir)
{
    char path[1024];
    FILE *f;
    int c;
    int k;
    int i;
    uint32_t *src = (uint32_t *)malloc(640u * 480u * 4u);
    uint32_t *src2 = (uint32_t *)malloc(640u * 480u * 4u);
    uint32_t *dst = (uint32_t *)malloc((size_t)3840 * 2160 * 4);
    uint32_t *dst2 = (uint32_t *)malloc((size_t)3840 * 2160 * 4);
    uint32_t *dst3 = (uint32_t *)malloc((size_t)3840 * 2160 * 4);   /* PERF-68: the picture before the change */
    PresentRegion rg;
    PresentRegion wr;
    long lone_stale = 0;                       /* PERF-68 (step 2): client pixels left stale on purpose (below) */
    memset(&rg, 0, sizeof rg);
    memset(&wr, 0, sizeof wr);
    snprintf(path, sizeof path, "%s/present-goldens.txt", outdir);
    f = fopen(path, "w");
    if (src == NULL || src2 == NULL || dst == NULL || dst2 == NULL || dst3 == NULL) {
        CHECK(0, "memory");
        return;
    }
    for (c = 0; c < NCOMBOS; c++) {
        for (k = 0; k < NKINDS; k++) {
            const FrameKind *fk = &g_kinds[k];
            Sha256 all;
            uint8_t d[32];
            char hx[65];
            sha256_init(&all);
            pattern(src, fk->w, fk->h, 0x5A3Cu);
            for (i = 0; i < NSIZES; i++) {
                PresentLayout L;
                PresentScaler s;
                PresentRect out;
                PresentRect dmg;
                Sha256 one;
                char what[96];
                int32_t cw = g_sizes[i][0];
                int32_t ch = g_sizes[i][1];
                size_t n = (size_t)cw * (size_t)ch;
                int32_t x;
                int32_t y;
                memset(&s, 0, sizeof s);
                snprintf(what, sizeof what, "%s %s %dx%d", g_combos[c].name, fk->name, (int)cw,
                         (int)ch);
                present_layout_compute(&L, cw, ch, fk->w, fk->h, g_combos[c].policy,
                                       g_combos[c].filter, fk->aspect);
                present_scaler_set(&s, &L);
                memset(dst, 0xEE, n * 4u);
                present_scale(&s, src, dst, NULL, &out);
                CHECK(out.l == 0 && out.t == 0 && out.r == cw && out.b == ch, "%s: whole rect", what);
                sha256_init(&one);
                hash_pixels(&one, dst, n);
                sha256_final(&one, d);
                hex_of(d, hx);
                sha256_update(&all, d, 32u);
                if (f != NULL) {
                    fprintf(f, "%s %s %dx%d sw %d sh %d ox %d oy %d kx %d ky %d sha256 %s\n",
                            g_combos[c].name, fk->name, (int)cw, (int)ch, (int)L.sw, (int)L.sh,
                            (int)L.ox, (int)L.oy, (int)L.kx, (int)L.ky, hx);
                }
                /* borders black, nothing left unwritten */
                for (y = 0; y < ch; y += 5) {
                    for (x = 0; x < cw; x += 3) {
                        uint32_t p = dst[(size_t)y * (size_t)cw + (size_t)x];
                        int img = x >= L.ox && x < L.ox + L.sw && y >= L.oy && y < L.oy + L.sh;
                        if ((!img && p != 0u) || (p >> 24) != 0u) {
                            CHECK(0, "%s: pixel (%d,%d) = %08X", what, (int)x, (int)y,
                                  (unsigned)p);
                            x = cw;
                            y = ch;
                        }
                    }
                }
                /* damage: change a rectangle, render only its damage; equal to a whole render */
                memcpy(src2, src, (size_t)fk->w * (size_t)fk->h * 4u);
                dmg.l = fk->w / 3;
                dmg.t = fk->h / 4;
                dmg.r = dmg.l + 37;
                dmg.b = dmg.t + 23;
                for (y = dmg.t; y < dmg.b; y++) {
                    for (x = dmg.l; x < dmg.r; x++) {
                        src2[(size_t)y * (size_t)fk->w + (size_t)x] ^= 0x00A5C3E1u;
                    }
                }
                memcpy(dst2, dst, n * 4u);
                present_scale(&s, src2, dst2, &dmg, &out);
                present_scale(&s, src2, dst, NULL, NULL);
                CHECK(memcmp(dst, dst2, n * 4u) == 0, "%s: damage render differs from whole",
                      what);
                CHECK(!present_rect_empty(&out), "%s: damage rect empty", what);
                {
                    /* PERF-68: present_scale_changed (dst: src2 scaled whole; out: present_scale's of dmg).  Into
                     * the picture of src (dst3): the result src2's whole scale, the rectangle present_scale's, the
                     * region's box the rectangle and its spans every pixel that changed */
                    PresentRect out2;
                    PresentRect fall;
                    present_scale(&s, src, dst3, NULL, NULL);
                    memcpy(dst2, dst3, n * 4u);
                    present_scale_changed(&s, src2, dst2, &dmg, NULL, &rg, &out2);
                    CHECK(memcmp(dst, dst2, n * 4u) == 0, "%s: changed render differs from whole", what);
                    CHECK(memcmp(&out2, &out, sizeof out) == 0, "%s: changed rect", what);
                    CHECK(memcmp(&rg.box, &out2, sizeof out2) == 0, "%s: region box", what);
                    CHECK(region_shape(&rg), "%s: region shape", what);
                    CHECK(region_covers(&rg, dst3, dst, cw, ch), "%s: a changed pixel outside the region", what);
                    CHECK(rg.rows == 0 || present_region_area(&rg) > 0, "%s: region empty", what);
                    /* the candidates (within): the region just found; the same result from the old picture */
                    present_region_copy(&wr, &rg);
                    memcpy(dst2, dst3, n * 4u);
                    present_scale_changed(&s, src2, dst2, &dmg, &wr, &rg, &out2);
                    CHECK(memcmp(dst, dst2, n * 4u) == 0, "%s: within render differs from whole", what);
                    CHECK(memcmp(&rg.box, &out, sizeof out) == 0 && region_shape(&rg) &&
                          region_covers(&rg, dst3, dst, cw, ch), "%s: within region", what);
                    /* nothing changed: no span */
                    present_scale_changed(&s, src2, dst2, &dmg, NULL, &rg, &out2);
                    CHECK(memcmp(dst, dst2, n * 4u) == 0, "%s: unchanged render", what);
                    CHECK(rg.rows == 1 && rg.n == 0 && memcmp(&rg.box, &out, sizeof out) == 0 &&
                          present_region_area(&rg) == 0, "%s: unchanged region", what);
                    /* the rectangle holding other pixels altogether: still the whole scale's */
                    for (y = out.t; y < out.b; y++) {
                        for (x = out.l; x < out.r; x++) {
                            dst2[(size_t)y * (size_t)cw + (size_t)x] = 0xEEEEEEEEu;
                        }
                    }
                    present_scale_changed(&s, src2, dst2, &dmg, NULL, &rg, &out2);
                    CHECK(memcmp(dst, dst2, n * 4u) == 0, "%s: filled render differs from whole", what);
                    CHECK(memcmp(&rg.box, &out, sizeof out) == 0 && region_shape(&rg) &&
                          (rg.rows == 0 || present_region_area(&rg) == (int64_t)(out.r - out.l) * (out.b - out.t)),
                          "%s: filled region", what);
                    /* every pixel of the frame changed: it gives up (the rectangle whole) and equals the whole */
                    for (y = 0; y < fk->h; y++) {
                        for (x = 0; x < fk->w; x++) {
                            src2[(size_t)y * (size_t)fk->w + (size_t)x] ^= 0x00FFFFFFu;
                        }
                    }
                    fall.l = 0;
                    fall.t = 0;
                    fall.r = fk->w;
                    fall.b = fk->h;
                    present_scale(&s, src2, dst, NULL, NULL);
                    memcpy(dst2, dst3, n * 4u);
                    present_scale_changed(&s, src2, dst2, &fall, NULL, &rg, &out2);
                    CHECK(memcmp(dst, dst2, n * 4u) == 0, "%s: all-changed render differs from whole", what);
                    present_host_rect(&L, &fall, &out);
                    CHECK(memcmp(&out2, &out, sizeof out) == 0 && memcmp(&rg.box, &out, sizeof out) == 0 &&
                          rg.rows == 0, "%s: all-changed region (rows %d)", what, rg.rows);
                    /* the frame's lower half changed alone: it gives up there (the rows above compared) */
                    memcpy(src2, src, (size_t)fk->w * (size_t)(fk->h / 2) * 4u);
                    present_scale(&s, src2, dst, NULL, NULL);
                    memcpy(dst2, dst3, n * 4u);
                    present_scale_changed(&s, src2, dst2, &fall, NULL, &rg, &out2);
                    CHECK(memcmp(dst, dst2, n * 4u) == 0, "%s: half-changed render differs from whole", what);
                    CHECK(memcmp(&rg.box, &out, sizeof out) == 0 && rg.rows == 0, "%s: half-changed region (rows %d)",
                          what, rg.rows);
                }
                {
                    /* PERF-68 (step 2): the frame's parts, as present.c scale_fine uses them.  A frame changed in
                     * three places inside one damage rectangle; `within`: the client pixels that show the three
                     * rectangles (present_host_rect of each, present_region_of_rects).  The result is the whole
                     * scale's.  Then one more changed pixel that no part holds: it is NOT drawn, every other pixel
                     * is: `within` is trusted, which is why a profile's parts must hold every changed pixel
                     * (present.h present_frame_parts) */
                    PresentRect part[3];
                    PresentRect hp[3];
                    PresentRect big;
                    PresentRect ho;
                    PresentRect hl;
                    PresentRect lone;
                    PresentRect out2;
                    int j;
                    int bad = 0;
                    int out_of = 0;
                    big.l = fk->w / 8;
                    big.t = fk->h / 8;
                    big.r = fk->w - fk->w / 8;
                    big.b = fk->h - fk->h / 8;
                    part[0].l = big.l;
                    part[0].t = big.t;
                    part[0].r = big.l + 9;
                    part[0].b = big.t + 5;
                    part[1].l = fk->w / 2;
                    part[1].t = fk->h / 2;
                    part[1].r = fk->w / 2 + 21;
                    part[1].b = fk->h / 2 + 3;
                    part[2].l = big.r - 4;
                    part[2].t = big.b - 11;
                    part[2].r = big.r;
                    part[2].b = big.b;
                    lone.l = fk->w / 4;                    /* (far from the three) */
                    lone.t = 3 * fk->h / 4;
                    lone.r = lone.l + 1;
                    lone.b = lone.t + 1;
                    memcpy(src2, src, (size_t)fk->w * (size_t)fk->h * 4u);
                    for (j = 0; j < 3; j++) {
                        for (y = part[j].t; y < part[j].b; y++) {
                            for (x = part[j].l; x < part[j].r; x++) {
                                src2[(size_t)y * (size_t)fk->w + (size_t)x] ^= 0x00C35A17u;
                            }
                        }
                        present_host_rect(&L, &part[j], &hp[j]);
                    }
                    present_host_rect(&L, &big, &ho);
                    present_host_rect(&L, &lone, &hl);
                    present_region_of_rects(&wr, &ho, hp, 3);
                    present_scale(&s, src, dst3, NULL, NULL);
                    present_scale(&s, src2, dst, NULL, NULL);
                    memcpy(dst2, dst3, n * 4u);
                    present_scale_changed(&s, src2, dst2, &big, &wr, &rg, &out2);
                    CHECK(memcmp(dst, dst2, n * 4u) == 0, "%s: parts render differs from whole", what);
                    CHECK(memcmp(&out2, &ho, sizeof ho) == 0 && memcmp(&rg.box, &ho, sizeof ho) == 0 &&
                          region_shape(&rg) && region_covers(&rg, dst3, dst, cw, ch), "%s: parts region", what);
                    for (y = ho.t; y < ho.b && rg.rows && wr.rows; y++) {
                        const PresentSpan *sp = NULL;
                        PresentSpan row1;
                        int32_t ns = present_region_row(&rg, y, &sp, &row1);
                        for (j = 0; j < ns; j++) {
                            out_of += !region_has(&wr, sp[j].l, y) || !region_has(&wr, sp[j].r - 1, y);
                        }
                    }
                    CHECK(out_of == 0, "%s: parts: %d spans written outside the candidates", what, out_of);
                    /* the lone pixel: the frame's truth has it, the candidates do not */
                    src2[(size_t)lone.t * (size_t)fk->w + (size_t)lone.l] ^= 0x00FFFFFFu;
                    present_scale(&s, src2, dst, NULL, NULL);
                    memcpy(dst2, dst3, n * 4u);
                    present_scale_changed(&s, src2, dst2, &big, &wr, &rg, &out2);
                    for (y = 0; y < ch; y++) {
                        for (x = 0; x < cw; x++) {
                            size_t o = (size_t)y * (size_t)cw + (size_t)x;
                            if (x >= hl.l && x < hl.r && y >= hl.t && y < hl.b) {
                                bad += dst2[o] != dst3[o];     /* left as it was */
                                lone_stale += dst2[o] != dst[o];
                            } else {
                                bad += dst2[o] != dst[o];      /* the whole scale's */
                            }
                        }
                    }
                    CHECK(bad == 0, "%s: parts: %d pixels wrong around a change outside the candidates", what, bad);
                }
                {
                    /* PERF-68 (main2): present_scale_source.  The shadow holds src, the picture src's whole scale
                     * (dst3); src2 differs in scattered pixels and runs inside `big`; the result is src2's whole
                     * scale, the shadow src2, the region's box the rectangle and its spans every changed pixel; then
                     * the same with `within` the frame region of the changed rectangles; layouts the source compare
                     * does not take (1:1, sharp) behave as present_scale_changed */
                    PresentRect big;
                    PresentRect ho;
                    PresentRect out2;
                    PresentRect pr[24];
                    uint32_t *sh = (uint32_t *)malloc((size_t)fk->w * (size_t)fk->h * 4u);
                    uint32_t seed = 0x13579BDFu ^ (uint32_t)(i * 7 + c * 131 + k * 17);
                    int j;
                    int np = 0;
                    if (sh == NULL) {
                        CHECK(0, "memory");
                        continue;
                    }
                    big.l = fk->w / 8;
                    big.t = fk->h / 8;
                    big.r = fk->w - fk->w / 8;
                    big.b = fk->h - fk->h / 8;
                    present_host_rect(&L, &big, &ho);
                    memcpy(src2, src, (size_t)fk->w * (size_t)fk->h * 4u);
                    for (j = 0; j < 24; j++) {
                        int32_t px;
                        int32_t py;
                        int32_t len;
                        seed = seed * 1103515245u + 12345u;
                        px = big.l + (int32_t)((seed >> 8) % (uint32_t)(big.r - big.l));
                        seed = seed * 1103515245u + 12345u;
                        py = big.t + (int32_t)((seed >> 8) % (uint32_t)(big.b - big.t));
                        len = j % 3 == 0 ? 1 : (int32_t)(1 + (seed >> 20) % 40u);
                        if (px + len > big.r) {
                            len = big.r - px;
                        }
                        for (x = px; x < px + len; x++) {
                            src2[(size_t)py * (size_t)fk->w + (size_t)x] ^= j == 5 ? 0xFF000000u : 0x00396A15u;
                        }
                        pr[np].l = px;
                        pr[np].t = py;
                        pr[np].r = px + len;
                        pr[np].b = py + 1;
                        np++;
                    }
                    present_scale(&s, src, dst3, NULL, NULL);
                    present_scale(&s, src2, dst, NULL, NULL);
                    memcpy(sh, src, (size_t)fk->w * (size_t)fk->h * 4u);
                    memcpy(dst2, dst3, n * 4u);
                    present_scale_source(&s, src2, sh, dst2, &big, NULL, &rg, &out2);
                    CHECK(memcmp(dst, dst2, n * 4u) == 0, "%s: source render differs from whole", what);
                    CHECK(memcmp(&out2, &ho, sizeof ho) == 0 && memcmp(&rg.box, &ho, sizeof ho) == 0 &&
                          region_shape(&rg) && region_covers(&rg, dst3, dst, cw, ch), "%s: source region", what);
                    if (present_scale_by_source(&s)) {
                        CHECK(memcmp(sh, src2, (size_t)fk->w * (size_t)fk->h * 4u) == 0, "%s: source shadow", what);
                        CHECK(rg.rows == 1, "%s: source region by spans", what);
                    }
                    /* within: the changed rectangles' frame region */
                    present_region_of_rects(&wr, &big, pr, np);
                    memcpy(sh, src, (size_t)fk->w * (size_t)fk->h * 4u);
                    memcpy(dst2, dst3, n * 4u);
                    present_scale_source(&s, src2, sh, dst2, &big, &wr, &rg, &out2);
                    CHECK(memcmp(dst, dst2, n * 4u) == 0, "%s: source within render differs from whole", what);
                    CHECK(memcmp(&rg.box, &ho, sizeof ho) == 0 && region_shape(&rg) &&
                          region_covers(&rg, dst3, dst, cw, ch), "%s: source within region", what);
                    /* nothing changed: no span (the shadow is src2 now) */
                    if (present_scale_by_source(&s)) {
                        present_scale_source(&s, src2, sh, dst2, &big, NULL, &rg, &out2);
                        CHECK(memcmp(dst, dst2, n * 4u) == 0 && rg.rows == 1 && rg.n == 0,
                              "%s: source unchanged region", what);
                    }
                    free(sh);
                }
                check_mapping(&L, &s, what);
                present_scaler_free(&s);
            }
            sha256_final(&all, d);
            hex_of(d, hx);
            if (f != NULL) {
                fprintf(f, "GROUP %s %s sha256 %s\n", g_combos[c].name, fk->name, hx);
            }
            printf("group %s %s %s\n", g_combos[c].name, fk->name, hx);
            if (g_golden[c][k] != NULL) {
                CHECK(strcmp(hx, g_golden[c][k]) == 0, "golden %s %s: %s", g_combos[c].name,
                      fk->name, hx);
            }
        }
    }
    /* PERF-68 (step 2): (the change no part held stayed undrawn: stale pixels, seen in the cases above) */
    CHECK(lone_stale > 0, "parts: a change outside the candidates was drawn");
    if (f != NULL) {
        fclose(f);
    }
    free(src);
    free(src2);
    free(dst);
    free(dst2);
    free(dst3);
    present_region_free(&rg);
    present_region_free(&wr);
}

/* Extensions UX1 and UX1b (scale.h present_pointer_factors_of): the DOS pointer's factors at the
 * 7.1 client sizes, written by hand from the layout rules (the Windows frame 640x480 in the same
 * client: integer min(cw/640, ch/480), fit its exact size, factors the nearest whole number with a
 * half up), per combo and frame kind in g_sizes order (the first 8 sizes): UX1b's mean, a half up,
 * of UX1's factors (the Windows cursor's, the vertical one at the visible image's pixel aspect with
 * a half toward the Windows factor) and the factors before UX1 (the 320x200 frame's own; on 640x480
 * twice the Windows cursor's, the old 2x image).  Properties at all 12 sizes: kx is that mean of the
 * Windows cursor's and the old factor, ky is on square pixels and at 4:3 is the mean of the old
 * factor and a whole number within a half of kyW x aspect, and the pointer is never larger than
 * before UX1 and never smaller than UX1's on square pixels. */
static const int g_ptr_golden[NCOMBOS][NKINDS][8][2] = {
    {{{2, 2}, {2, 2}, {2, 2}, {2, 2}, {2, 2}, {3, 3}, {5, 5}, {6, 6}},
     {{2, 2}, {2, 2}, {2, 2}, {2, 2}, {2, 2}, {4, 4}, {5, 5}, {7, 7}},
     {{2, 2}, {2, 2}, {2, 2}, {2, 2}, {2, 2}, {3, 4}, {5, 5}, {6, 8}}},
    {{{2, 2}, {2, 2}, {3, 3}, {3, 3}, {3, 3}, {3, 3}, {5, 5}, {8, 8}},
     {{2, 2}, {2, 2}, {3, 3}, {3, 3}, {3, 3}, {4, 4}, {5, 5}, {8, 8}},
     {{2, 2}, {2, 2}, {3, 3}, {3, 3}, {3, 3}, {4, 4}, {5, 6}, {7, 9}}},
    {{{2, 2}, {2, 2}, {3, 3}, {3, 3}, {3, 3}, {3, 3}, {5, 5}, {8, 8}},
     {{2, 2}, {2, 2}, {3, 3}, {3, 3}, {3, 3}, {4, 4}, {5, 5}, {8, 8}},
     {{2, 2}, {2, 2}, {3, 3}, {3, 3}, {3, 3}, {4, 4}, {5, 6}, {7, 9}}},
};

static void pointer_factors(void)
{
    int c;
    int k;
    int i;
    int ox;
    int oy;
    for (c = 0; c < NCOMBOS; c++) {
        for (k = 0; k < NKINDS; k++) {
            const FrameKind *fk = &g_kinds[k];
            for (i = 0; i < NSIZES; i++) {
                PresentLayout v;
                PresentLayout w;
                int kx = 0;
                int ky = 0;
                int wx = 0;
                int wy = 0;
                int vx = 0;
                int vy = 0;
                int64_t num;
                int64_t den;
                int64_t d;
                int32_t cw = g_sizes[i][0];
                int32_t ch = g_sizes[i][1];
                present_layout_compute(&v, cw, ch, fk->w, fk->h, g_combos[c].policy, g_combos[c].filter, fk->aspect);
                present_layout_compute(&w, cw, ch, 640, 480, g_combos[c].policy, g_combos[c].filter, fk->aspect);
                present_pointer_factors_of(&v, &w, &kx, &ky);
                present_cursor_factors_of(&w, &wx, &wy);
                present_cursor_factors_of(&v, &vx, &vy);
                if (fk->w == 640) {
                    CHECK(vx == wx && vy == wy, "UX1b pointer %s 640x480 %dx%d: the frame is the Windows layout",
                          g_combos[c].name, (int)cw, (int)ch);
                    ox = 2 * wx;                     /* before UX1: the 2x image at the Windows cursor's factors */
                    oy = 2 * wy;
                } else {
                    ox = vx;                         /* before UX1: the 1x image at the frame's factors */
                    oy = vy;
                }
                if (i < 8) {
                    CHECK(kx == g_ptr_golden[c][k][i][0] && ky == g_ptr_golden[c][k][i][1],
                          "UX1b pointer %s %s %dx%d: %dx%d, golden %dx%d (Windows cursor %dx%d, before UX1 %dx%d)",
                          g_combos[c].name, fk->name, (int)cw, (int)ch, kx, ky, g_ptr_golden[c][k][i][0],
                          g_ptr_golden[c][k][i][1], wx, wy, ox, oy);
                }
                num = (int64_t)wy * v.sh * v.w;     /* kyW x the visible pixel aspect = num / den */
                den = (int64_t)v.h * v.sw;
                d = 2 * (int64_t)ky - oy;           /* UX1's vertical factor: d - 1 or d */
                CHECK(kx == (ox + wx + 1) / 2 && ky >= 1 && ky <= 16 && 2 * (d - 1) * den <= 2 * num + den &&
                          2 * d * den >= 2 * num - den,
                      "UX1b pointer %s %s %dx%d: kx %d the mean of %d and the Windows cursor's %d, ky %d the mean "
                      "of %d and a whole number within a half of %d x the pixel aspect",
                      g_combos[c].name, fk->name, (int)cw, (int)ch, kx, ox, wx, ky, oy, wy);
                if (fk->aspect == PRESENT_SQUARE) {
                    CHECK(ky == (oy + wy + 1) / 2 && kx >= wx && ky >= wy,
                          "UX1b pointer %s %s %dx%d: square pixels, ky %d the mean of %d and %d, never below UX1's",
                          g_combos[c].name, fk->name, (int)cw, (int)ch, ky, oy, wy);
                }
                CHECK(kx <= ox && ky <= oy, "UX1b pointer %s %s %dx%d: %dx%d, never larger than before (%dx%d)",
                      g_combos[c].name, fk->name, (int)cw, (int)ch, kx, ky, ox, oy);
            }
        }
    }
    {
        /* the 5.7 cursor rule moved into scale.c unchanged: halves up, 1..16 */
        PresentLayout L;
        int kx = 0;
        int ky = 0;
        memset(&L, 0, sizeof L);
        L.w = 640;
        L.h = 480;
        L.sw = 960;                                  /* 1.5 */
        L.sh = 1199;                                 /* 2.497... */
        present_cursor_factors_of(&L, &kx, &ky);
        CHECK(kx == 2 && ky == 2, "cursor factors: 1.5 gives 2, 2.497 gives 2 (%dx%d)", kx, ky);
        L.sw = 300;
        L.sh = 20000;
        present_cursor_factors_of(&L, &kx, &ky);
        CHECK(kx == 1 && ky == 16, "cursor factors: clamped to 1..16 (%dx%d)", kx, ky);
        present_cursor_factors_of(NULL, &kx, &ky);
        CHECK(kx == 1 && ky == 1, "cursor factors without a layout: 1x1");
    }
}

static void pairs(void)
{
    PresentLayout L;
    /* 320x200 at 4:3 in 1920x1080: kx <= 6, ky <= 5; (4,5) is the largest pair within 5 % */
    present_layout_compute(&L, 1920, 1080, 320, 200, PRESENT_INTEGER, PRESENT_NEAREST,
                           PRESENT_ASPECT_4_3);
    CHECK(L.kx == 4 && L.ky == 5 && L.sw == 1280 && L.sh == 1000, "4:3 1920x1080: %d,%d",
          (int)L.kx, (int)L.ky);
    present_layout_compute(&L, 1600, 1200, 320, 200, PRESENT_INTEGER, PRESENT_NEAREST,
                           PRESENT_ASPECT_4_3);
    CHECK(L.kx == 5 && L.ky == 6, "4:3 1600x1200: %d,%d", (int)L.kx, (int)L.ky);
    /* no pair qualifies (only kx = ky = 1..3 fit 640x480 at 320x200... (1,1) fails): square */
    present_layout_compute(&L, 640, 480, 320, 200, PRESENT_INTEGER, PRESENT_NEAREST,
                           PRESENT_ASPECT_4_3);
    CHECK(L.kx == 2 && L.ky == 2, "4:3 640x480 falls back to square: %d,%d", (int)L.kx,
          (int)L.ky);
    /* 640x480 frames keep square pixels whatever the aspect option */
    present_layout_compute(&L, 3840, 2160, 640, 480, PRESENT_INTEGER, PRESENT_NEAREST,
                           PRESENT_ASPECT_4_3);
    CHECK(L.an == 1 && L.ad == 1 && L.kx == 4 && L.ky == 4 && L.ox == 640 && L.oy == 120,
          "640x480 in 3840x2160: k %d,%d o %d,%d", (int)L.kx, (int)L.ky, (int)L.ox, (int)L.oy);
    /* experimental 1:1: one host pixel per pixel, centred and square whatever the aspect; a larger frame by fit */
    present_layout_compute(&L, 1920, 1080, 640, 480, PRESENT_ONE, PRESENT_NEAREST, PRESENT_ASPECT_PLAY);
    CHECK(L.policy == PRESENT_INTEGER && L.kx == 1 && L.ky == 1 && L.an == 1 && L.ad == 1 && L.sw == 640 &&
          L.sh == 480 && L.ox == 640 && L.oy == 300, "1:1 640x480 in 1920x1080: k %d,%d o %d,%d", (int)L.kx,
          (int)L.ky, (int)L.ox, (int)L.oy);
    present_layout_compute(&L, 1000, 600, 1280, 720, PRESENT_ONE, PRESENT_NEAREST, PRESENT_SQUARE);
    CHECK(L.policy == PRESENT_FIT && L.sw == 1000 && L.sh == 562, "1:1 larger than the client by fit: %dx%d",
          (int)L.sw, (int)L.sh);
    /* 1:1 beyond the threshold: the whole step k, or the largest smaller one at which the frame fits */
    present_layout_compute_k(&L, 3840, 2160, 1920, 1080, PRESENT_NEAREST, 2);
    CHECK(L.policy == PRESENT_INTEGER && L.kx == 2 && L.ky == 2 && L.sw == 3840 && L.ox == 0 && L.oy == 0,
          "1:1 at k 2: 1920x1080 in 3840x2160: k %d", (int)L.kx);
    present_layout_compute_k(&L, 3840, 2160, 2726, 1600, PRESENT_NEAREST, 2);
    CHECK(L.kx == 1 && L.sw == 2726 && L.ox == 557, "1:1 at k 2, a frame too large for 2: k %d at %d", (int)L.kx,
          (int)L.ox);
    /* fit: 640x480 in 1920x1080 is 1440x1080 at x 240 */
    present_layout_compute(&L, 1920, 1080, 640, 480, PRESENT_FIT, PRESENT_SHARP, PRESENT_SQUARE);
    CHECK(L.sw == 1440 && L.sh == 1080 && L.ox == 240 && L.oy == 0, "fit 1920x1080: %dx%d at %d",
          (int)L.sw, (int)L.sh, (int)L.ox);
    /* fit at 4:3: 320x200 in 1920x1080: s = min(6, 1080/240 = 4.5): 1440 x 1080 */
    present_layout_compute(&L, 1920, 1080, 320, 200, PRESENT_FIT, PRESENT_NEAREST,
                           PRESENT_ASPECT_4_3);
    CHECK(L.sw == 1440 && L.sh == 1080, "fit 4:3 1920x1080: %dx%d", (int)L.sw, (int)L.sh);
}

/* the facade: the Windows profile's frame is the RGB conversion of the virtual screen, at every
 * present, and the view shows it scaled */
static void facade(void)
{
    static uint8_t screen[640 * 480];
    static uint8_t rgb[768];
    static uint32_t view[1280 * 960];
    const PresentFrame *f;
    int i;
    int bad = 0;
    int32_t lx;
    int32_t ly;
    for (i = 0; i < 640 * 480; i++) {
        screen[i] = (uint8_t)((i * 31) ^ (i >> 9));
    }
    for (i = 0; i < 768; i++) {
        rgb[i] = (uint8_t)(i * 5 + 3);
    }
    present_reset();
    present_set_options(PRESENT_INTEGER, PRESENT_NEAREST, PRESENT_SQUARE);
    present_set_view(view, 1280, 960);
    present_core(screen, 640, 480, rgb, 0, 0, 640, 480);
    screen[100 * 640 + 200] = 7;
    present_core(screen, 640, 480, rgb, 200, 100, 201, 101);
    f = present_shown_frame();
    for (i = 0; i < 640 * 480 && !bad; i++) {
        const uint8_t *c = rgb + 3 * screen[i];
        uint32_t want = ((uint32_t)c[0] << 16) | ((uint32_t)c[1] << 8) | c[2];
        bad = f->px[i] != want;
    }
    CHECK(f->w == 640 && f->h == 480 && !bad, "the shown frame is the RGB conversion");
    CHECK(view[(100 * 2) * 1280 + 400] == f->px[100 * 640 + 200] &&
              view[(100 * 2 + 1) * 1280 + 401] == f->px[100 * 640 + 200],
          "the view shows the changed pixel as a 2x2 block");
    CHECK(present_view_point(401, 201, &lx, &ly) == 1 && lx == 200 && ly == 100, "view point");
    CHECK(present_view_point(-5, 2000, &lx, &ly) == 0 && lx == 0 && ly == 479, "clamped point");
    present_reset();
}

static void timing(void)
{
    uint32_t *src = (uint32_t *)malloc(640u * 480u * 4u);
    uint32_t *dst = (uint32_t *)malloc((size_t)3840 * 2160 * 4);
    int c;
    if (src == NULL || dst == NULL) {
        return;
    }
    pattern(src, 640, 480, 1u);
    for (c = 0; c < NCOMBOS; c++) {
        PresentLayout L;
        PresentScaler s;
        clock_t t0;
        clock_t t1;
        int r;
        memset(&s, 0, sizeof s);
        present_layout_compute(&L, 3840, 2160, 640, 480, g_combos[c].policy, g_combos[c].filter,
                               PRESENT_SQUARE);
        present_scaler_set(&s, &L);
        t0 = clock();
        for (r = 0; r < 10; r++) {
            present_scale(&s, src, dst, NULL, NULL);
        }
        t1 = clock();
        printf("timing %s 640x480 -> 3840x2160 whole: %.2f ms (informational)\n", g_combos[c].name,
               (double)(t1 - t0) * 1000.0 / CLOCKS_PER_SEC / 10.0);
        present_scaler_free(&s);
    }
    free(src);
    free(dst);
}

/* F105 (DESIGN.md 12.4): the game screen's size for a view, and a present at a new screen size */
/* F110: while the game runs the game screen follows the view at the scale of the game's start
 * (present_game_screen records it; present_reset forgets it) */
static void game_screen_follow(void)
{
    static uint32_t view[2560 * 1600];
    int32_t w = 0;
    int32_t h = 0;
    present_reset();
    CHECK(present_game_screen_follow(2726, 1600, &w, &h) == 0, "follow: no view, no game screen");
    present_set_options(PRESENT_INTEGER, PRESENT_NEAREST, PRESENT_SQUARE);
    present_set_view(view, 1920, 1440);
    CHECK(present_game_screen_follow(2726, 1600, &w, &h) == 1 && w == 640 && h == 480,
          "follow without a recorded scale: as at the game's start (k 3): %dx%d", (int)w, (int)h);
    present_set_view(view, 2560, 1529);
    CHECK(present_game_screen_follow(2726, 1600, &w, &h) == 1 && w == 853 && h == 509,
          "a larger view at k 3: %dx%d", (int)w, (int)h);
    present_set_view(view, 2400, 1300);
    CHECK(present_game_screen_follow(2726, 1600, &w, &h) == 1 && w == 1200 && h == 650,
          "2400x1300 cannot hold 640x480 at k 3: k 2, %dx%d", (int)w, (int)h);
    present_set_view(view, 1919, 1439);
    CHECK(present_game_screen_follow(2726, 1600, &w, &h) == 1 && w == 959 && h == 719,
          "just below 1920x1440: k 2, %dx%d", (int)w, (int)h);
    present_set_view(view, 2000, 1000);
    CHECK(present_game_screen_follow(2726, 1600, &w, &h) == 1 && w == 1000 && h == 500,
          "2000x1000: k 2, %dx%d", (int)w, (int)h);
    CHECK(present_game_screen(2726, 1600, &w, &h) == 1 && w == 1000 && h == 500,
          "a game's start in 2000x1000 records k 2: %dx%d", (int)w, (int)h);
    present_set_view(view, 2560, 1529);
    CHECK(present_game_screen_follow(2726, 1600, &w, &h) == 1 && w == 1280 && h == 764,
          "then 2560x1529 at k 2, never above the game's scale: %dx%d", (int)w, (int)h);
    present_set_options(PRESENT_FIT, PRESENT_NEAREST, PRESENT_SQUARE);
    present_set_view(view, 1000, 700);
    CHECK(present_game_screen_follow(2726, 1600, &w, &h) == 1 && w >= 684 && w <= 687 && h == 480,
          "fit, 1000x700 cannot hold 640x480 at 2x: its fit scale 1.46, %dx%d", (int)w, (int)h);
    present_set_options(PRESENT_INTEGER, PRESENT_NEAREST, PRESENT_SQUARE);
    present_set_view(view, 0, 0);
    CHECK(present_game_screen_follow(2726, 1600, &w, &h) == 0, "no client (minimized): kept");
    present_reset();
    present_set_view(view, 1280, 960);
    CHECK(present_game_screen_follow(2726, 1600, &w, &h) == 1 && w == 640 && h == 480,
          "after a reset the scale is recorded again (k 2): %dx%d", (int)w, (int)h);
    present_set_view(view, 1920, 1080);
    CHECK(present_game_screen_follow(2726, 1600, &w, &h) == 1 && w == 960 && h == 540,
          "1920x1080 at k 2: %dx%d", (int)w, (int)h);
    present_reset();
}

static void game_screen(void)
{
    static uint8_t screen[960 * 540];
    static uint8_t rgb[768];
    static uint32_t view[1920 * 1080];
    const PresentFrame *f;
    const PresentLayout *L;
    int32_t w = 0;
    int32_t h = 0;
    int i;
    int bad = 0;
    present_reset();
    CHECK(present_game_screen(2726, 1600, &w, &h) == 0, "no view: no game screen");
    present_set_options(PRESENT_INTEGER, PRESENT_NEAREST, PRESENT_SQUARE);
    present_set_view(view, 1920, 1080);
    CHECK(present_game_screen(2726, 1600, &w, &h) == 1 && w == 960 && h == 540,
          "integer 1920x1080 (k 2): game screen %dx%d", (int)w, (int)h);
    present_set_view(view, 1280, 960);
    CHECK(present_game_screen(2726, 1600, &w, &h) == 1 && w == 640 && h == 480,
          "integer 1280x960 (k 2): game screen %dx%d", (int)w, (int)h);
    present_set_view(view, 1919, 1079);
    CHECK(present_game_screen(2726, 1600, &w, &h) == 1 && w == 959 && h == 539,
          "integer 1919x1079 (k 2): game screen %dx%d", (int)w, (int)h);
    present_set_view(view, 700, 500);
    CHECK(present_game_screen(2726, 1600, &w, &h) == 1 && w == 700 && h == 500,
          "integer 700x500 (k 1): game screen %dx%d", (int)w, (int)h);
    present_set_options(PRESENT_FIT, PRESENT_SHARP, PRESENT_SQUARE);
    present_set_view(view, 1920, 1080);
    CHECK(present_game_screen(2726, 1600, &w, &h) == 1 && w == 853 && h == 480,
          "fit 1920x1080 (1440x1080): game screen %dx%d", (int)w, (int)h);
    CHECK(present_game_screen(800, 1600, &w, &h) == 1 && w == 800 && h == 480,
          "clamped to the largest width: %dx%d", (int)w, (int)h);
    present_set_options(PRESENT_INTEGER, PRESENT_NEAREST, PRESENT_SQUARE);
    present_set_view(view, 1920, 1080);
    for (i = 0; i < 768; i++) {
        rgb[i] = (uint8_t)(i * 7 + 1);
    }
    for (i = 0; i < 960 * 540; i++) {
        screen[i] = (uint8_t)((i * 13) ^ (i >> 7));
    }
    present_core(screen, 640, 480, rgb, 0, 0, 640, 480);
    L = present_view_layout();
    CHECK(L != NULL && L->kx == 2 && L->ox == 320 && L->oy == 60, "640x480 at k 2 in 1920x1080");
    present_core(screen, 960, 540, rgb, 0, 0, 1, 1);    /* a new size: the whole screen */
    f = present_shown_frame();
    L = present_view_layout();
    for (i = 0; i < 960 * 540 && !bad; i++) {
        const uint8_t *c = rgb + 3 * screen[i];
        bad = f->px[i] != (((uint32_t)c[0] << 16) | ((uint32_t)c[1] << 8) | c[2]);
    }
    CHECK(f->w == 960 && f->h == 540 && !bad, "a new screen size: a frame of that size, all converted");
    CHECK(L != NULL && L->kx == 2 && L->sw == 1920 && L->sh == 1080 && L->ox == 0 && L->oy == 0,
          "960x540 at k 2 fills 1920x1080");
    CHECK(view[0] == f->px[0] && view[1079 * 1920 + 1919] == f->px[959 + 539 * 960],
          "the view shows the new frame's corners");
    present_set_view(view, 1280, 720);
    L = present_view_layout();
    CHECK(L != NULL && L->kx == 1 && L->sw == 960 && L->sh == 540, "960x540 at k 1 in 1280x720");
    present_set_view(view, 800, 600);                     /* smaller than the frame: fit */
    L = present_view_layout();
    CHECK(L != NULL && L->policy == PRESENT_FIT && L->kx == 0 && L->sw == 800 && L->sh == 450 &&
              L->ox == 0 && L->oy == 75, "960x540 in 800x600: integer falls back to fit, 800x450");
    present_reset();
    f = present_shown_frame();
    CHECK(f->w == 640 && f->h == 480, "a reset returns to 640x480");
    present_reset();
    /* MODERN-35: whether the game's windows are made (present_game_screen), for Modern's load page kept through a
     * load (pmst_view.c): under the host clock only; the virtual and every-tick clocks (the headless and review runs)
     * never hold, so their outputs stay as they were */
    CHECK(present_game_made() == -1, "MODERN-35: the virtual clock: not reported (-1)");
    present_set_tick_clock(PRESENT_TICK_HOST, PRESENT_TICK_PERIOD_US);
    CHECK(present_game_made() == 0, "MODERN-35: the host clock, before the game's windows: 0");
    CHECK(present_game_screen(2726, 1600, &w, &h) == 0 && present_game_made() == 1,
          "MODERN-35: the game's windows made (no view yet): 1");
    CHECK(present_picture_held() == 0, "MODERN-35: no view: no picture held");
    present_set_tick_clock(PRESENT_TICK_EVERY, 0u);
    CHECK(present_game_made() == -1, "MODERN-35: every tick (the review runs): -1");
    present_reset();
    present_set_tick_clock(PRESENT_TICK_HOST, PRESENT_TICK_PERIOD_US);
    CHECK(present_game_made() == 0, "MODERN-35: a reset forgets the game's windows");
    present_reset();
}

/* ---- extension D3: profiles, the tick, switching, the cursor route (ext-d1-draft-A.md 7, 8, 13.4)
 * A test profile in the DOS slot (present_profile_register) with a frame of its own (320x200 or
 * 640x480), its own pointer on demand and an 8-bit form; the headless back end's hooks count the
 * shows by reason, the core presents and the cursors issued. */
static PresentFrame g_tf;                 /* the test profile's frame */
static int g_tf_ready;
static int g_t_core_calls;
static int g_t_xrgb_ok;                   /* on_core_present saw the Windows frame current */
static const uint8_t *g_t_screen;         /* the screen and palette of the present under test */
static const uint8_t *g_t_rgb;
static int g_t_advances;
static int g_t_cursor_mode;               /* 1: the profile's own pointer */
static int g_t_cursor_changed;
static const uint32_t g_t_cursor_px[4] = {0xFF102030u, 0x00000000u, 0xFFFFFFFFu, 0xFF405060u};
static uint8_t g_t_idx[320 * 200];
static int g_t_indexed;

static PresentRect rect(int32_t l, int32_t t, int32_t r, int32_t b)
{
    PresentRect x;
    x.l = l;
    x.t = t;
    x.r = r;
    x.b = b;
    return x;
}

static void tf_size(int32_t w, int32_t h)
{
    if (g_tf_ready) {
        present_frame_free(&g_tf);
    }
    present_frame_init(&g_tf, w, h);      /* black, wholly damaged */
    pattern(g_tf.px, w, h, (uint32_t)w);
    g_tf_ready = 1;
}

static int t_available(const char **reason)
{
    (void)reason;
    return 1;
}

static void t_reset(void)
{
}

static void t_on_core(const uint8_t *screen, int32_t w, int32_t h, const uint8_t *rgb768,
                      PresentRect r)
{
    const PresentFrame *x = present_core_xrgb();
    int32_t i;
    int ok = x->w == w && x->h == h && screen == g_t_screen && rgb768 == g_t_rgb;
    (void)r;
    for (i = 0; ok && i < w * h; i++) {
        const uint8_t *c = rgb768 + 3 * screen[i];
        ok = x->px[i] == (((uint32_t)c[0] << 16) | ((uint32_t)c[1] << 8) | c[2]);
    }
    g_t_core_calls++;
    g_t_xrgb_ok = ok;
}

static void t_advance(uint64_t now_us)
{
    (void)now_us;
    g_t_advances++;
}

static int t_shows_core(void)
{
    return 0;
}

static const PresentFrame *t_frame(PresentRect *damage)
{
    *damage = g_tf.damage;
    memset(&g_tf.damage, 0, sizeof g_tf.damage);
    return &g_tf;
}

static const PresentFrame *t_peek(void)
{
    return &g_tf;
}

static int t_cursor(PresentCursor *out, int *changed)
{
    *changed = 0;
    if (!g_t_cursor_mode) {
        return 0;
    }
    out->argb = g_t_cursor_px;
    out->w = 2;
    out->h = 2;
    out->hx = 1;
    out->hy = 0;
    *changed = g_t_cursor_changed;
    g_t_cursor_changed = 0;
    return 1;
}

static int t_indexed(const uint8_t **px, int32_t *w, int32_t *h, uint8_t rgb768[768])
{
    int i;
    if (!g_t_indexed) {
        return 0;
    }
    *px = g_t_idx;
    *w = 320;
    *h = 200;
    for (i = 0; i < 768; i++) {
        rgb768[i] = (uint8_t)i;
    }
    return 1;
}

static uint8_t t_input_frame(void)
{
    return 1u;
}

/* extension UX3: the test profile's square_only (0 unless a test sets g_t_square), its calls counted */
static int g_t_square;
static int g_t_square_calls;
static int t_square_only(void)
{
    g_t_square_calls++;
    return g_t_square;
}

/* extension A43: the test profile's in_play (0 unless a test sets g_t_play) */
static int g_t_play;
static int t_in_play(void)
{
    return g_t_play;
}

static const PresentProfile g_tp = {"test", t_available, t_reset, NULL, NULL, t_on_core, t_advance,
                                    t_shows_core, t_frame, t_peek, t_cursor, t_indexed,
                                    t_input_frame, t_square_only, t_in_play};

static int g_reasons[4];
static void count_show(uint32_t index, const char *sha, int32_t w, int32_t h)
{
    int r = present_show_reason();
    (void)index;
    (void)sha;
    (void)w;
    (void)h;
    if (r >= 0 && r < 4) {
        g_reasons[r]++;
    }
}

static char g_cursor_desc[160];
static void record_cursor(const char *desc)
{
    snprintf(g_cursor_desc, sizeof g_cursor_desc, "%s", desc);
}

static int g_switches;
static int g_switch_from = -1;
static int g_switch_to = -1;
static void on_switch(uint64_t t_us, int from, int to)
{
    (void)t_us;
    g_switches++;
    g_switch_from = from;
    g_switch_to = to;
}

static uint64_t g_samples[8];
static int g_nsamples;
static void on_sample(uint64_t k, uint64_t t_us)
{
    (void)t_us;
    if (g_nsamples < 8) {
        g_samples[g_nsamples] = k;
    }
    g_nsamples++;
}

static void profiles_setup(void)
{
    present_reset();
    memset(g_reasons, 0, sizeof g_reasons);
    hh_show_fn = count_show;
    hh_cursor_fn = record_cursor;
    g_cursor_desc[0] = '\0';
    g_t_cursor_mode = 0;
    g_t_indexed = 0;
    g_t_square = 0;                       /* extension UX3 */
    g_t_square_calls = 0;
    g_t_play = 0;                         /* extension A43 */
    tf_size(320, 200);
    present_profile_register(PRESENT_PROFILE_DOS, &g_tp);
}

static void profiles_teardown(void)
{
    hh_show_fn = NULL;
    hh_cursor_fn = NULL;
    present_reset();
}

/* the tick (7.2): a switch at the next tick, its VIEW redraw, the throttle, the show reasons, every
 * profile advancing; present_core's host_present once whatever the profile; the Windows frame
 * current before on_core_present (A-B5); a refused and an unregistered profile; the samples */
static void profiles_tick(void)
{
    static uint8_t screen[640 * 480];
    static uint8_t rgb[768];
    static uint32_t view[1280 * 960];
    const char *why = NULL;
    uint32_t frames;
    PresentHooks hk;
    int i;
    for (i = 0; i < 640 * 480; i++) {
        screen[i] = (uint8_t)((i * 11) ^ (i >> 8));
    }
    for (i = 0; i < 768; i++) {
        rgb[i] = (uint8_t)(i * 3 + 1);
    }
    g_t_screen = screen;
    g_t_rgb = rgb;
    profiles_setup();
    memset(&hk, 0, sizeof hk);
    hk.on_switch = on_switch;
    hk.on_sample = on_sample;
    hk.sample_every_us = 50000u;
    present_set_hooks(&hk);
    g_switches = 0;
    g_nsamples = 0;
    present_set_options(PRESENT_INTEGER, PRESENT_NEAREST, PRESENT_SQUARE);
    present_set_view(view, 1280, 960);
    CHECK(g_reasons[PRESENT_SHOW_VIEW] == 1 && present_profile_visible() == PRESENT_PROFILE_WINDOWS,
          "a view attached: one VIEW show of the Windows frame");
    frames = hh_frame_count;
    g_t_core_calls = 0;
    present_core(screen, 640, 480, rgb, 0, 0, 640, 480);
    CHECK(hh_frame_count == frames + 1u && g_reasons[PRESENT_SHOW_CORE] == 1 && g_t_core_calls == 1 &&
              g_t_xrgb_ok, "Windows visible: host_present once, a CORE show, the test profile's "
                           "on_core_present with present_core_xrgb current");
    CHECK(present_request_profile(PRESENT_PROFILE_DOS, &why) == 0 &&
              present_profile_pending() == PRESENT_PROFILE_DOS &&
              present_profile_visible() == PRESENT_PROFILE_WINDOWS, "a request waits for the tick");
    present_tick_at(1000u);
    CHECK(present_profile_visible() == PRESENT_PROFILE_DOS && present_profile_pending() == -1 &&
              g_reasons[PRESENT_SHOW_VIEW] == 2 && g_switches == 1 && g_switch_from == 0 &&
              g_switch_to == 1, "the switch at the next tick: a VIEW redraw and the switch hook");
    CHECK(present_shown_frame() == &g_tf && present_core_xrgb() != &g_tf,
          "the shown frame is the profile's; present_core_xrgb stays the Windows frame");
    frames = hh_frame_count;
    screen[5] = (uint8_t)(screen[5] + 1u);
    present_core(screen, 640, 480, rgb, 5, 0, 6, 1);
    CHECK(hh_frame_count == frames + 1u && g_reasons[PRESENT_SHOW_CORE] == 1 && g_t_xrgb_ok,
          "the test profile visible: host_present once, no CORE show, the Windows frame current");
    present_frame_damage(&g_tf, rect(0, 0, 1, 1));
    i = g_t_advances;
    present_tick_at(1000u + 16000u);
    CHECK(g_reasons[PRESENT_SHOW_TICK] == 0 && g_t_advances == i + 1,
          "within the tick period: no TICK show; the profiles advanced");
    present_tick_at(1000u + 16667u);
    CHECK(g_reasons[PRESENT_SHOW_TICK] == 1, "the period passed: one TICK show of the damage");
    present_tick_at(1000u + 2u * 16667u);
    CHECK(g_reasons[PRESENT_SHOW_TICK] == 1, "no damage: no show");
    present_frame_damage(&g_tf, rect(10, 10, 20, 20));
    present_tick_at(1000u + 2u * 16667u + 100u);
    CHECK(g_reasons[PRESENT_SHOW_TICK] == 2, "damage after an idle period: shown at once");
    present_frame_damage(&g_tf, rect(10, 10, 20, 20));
    present_tick_at(1000u + 2u * 16667u + 200u);
    CHECK(g_reasons[PRESENT_SHOW_TICK] == 2, "and throttled again");
    /* MODERN-18: the budget (a show's cost widening the next gap) and Modern's deferral are the host clock's only:
     * under this clock every period is due, and with no Modern pack nothing is deferred or flushed */
    CHECK(present_show_due(), "MODERN-18: the fixed clock: every tick is a show's");
    present_set_modern_defer(1);
    present_flush_modern();
    present_set_modern_defer(0);
    CHECK(g_reasons[PRESENT_SHOW_TICK] == 2, "MODERN-18: the deferral without Modern: nothing deferred or flushed");
    /* extension D6fS-a: PRESENT_TICK_EVERY (the harness's --tick-period-us 0): every damaged tick shows */
    present_set_tick_clock(PRESENT_TICK_EVERY, 0u);
    present_tick_at(1000u + 2u * 16667u + 300u);
    CHECK(g_reasons[PRESENT_SHOW_TICK] == 3, "PRESENT_TICK_EVERY: the throttled damage shown at the next tick");
    present_frame_damage(&g_tf, rect(10, 10, 20, 20));
    present_tick_at(1000u + 2u * 16667u + 300u);
    CHECK(g_reasons[PRESENT_SHOW_TICK] == 4, "new damage: shown again at the same instant");
    present_tick_at(1000u + 2u * 16667u + 400u);
    CHECK(g_reasons[PRESENT_SHOW_TICK] == 4, "no damage: no show");
    present_set_tick_clock(PRESENT_TICK_VIRTUAL, PRESENT_TICK_PERIOD_US);
    present_frame_damage(&g_tf, rect(10, 10, 20, 20));
    present_tick_at(1000u + 2u * 16667u + 500u);
    CHECK(g_reasons[PRESENT_SHOW_TICK] == 5, "the virtual clock again (a new clock): the first damage shown at once");
    present_frame_damage(&g_tf, rect(10, 10, 20, 20));
    present_tick_at(1000u + 2u * 16667u + 600u);
    CHECK(g_reasons[PRESENT_SHOW_TICK] == 5, "and throttled again");
    /* samples at the first tick at or after 50,000, 100,000 and 150,000 us: ticks so far were all
     * before 50,000 */
    CHECK(g_nsamples == 0, "no sample before the first multiple");
    present_tick_at(50000u);
    present_tick_at(120000u);
    present_tick_at(130000u);
    present_tick_at(150000u);
    CHECK(g_nsamples == 3 && g_samples[0] == 1u && g_samples[1] == 2u && g_samples[2] == 3u,
          "samples k 1, 2, 3 (%d)", g_nsamples);
    /* refused requests: an unregistered profile, a slot out of range */
    present_profile_register(PRESENT_PROFILE_DOS, NULL);
    CHECK(present_profile_visible() == PRESENT_PROFILE_WINDOWS && present_profile(1) == NULL,
          "unregistering the visible profile shows Windows");
    why = NULL;
    CHECK(present_request_profile(PRESENT_PROFILE_DOS, &why) == -1 && why != NULL && why[0] != '\0' &&
              present_profile_pending() == -1, "a request for an unregistered profile is refused: %s",
          why != NULL ? why : "(none)");
    why = NULL;
    CHECK(present_start_profile(PRESENT_PROFILE_DOS, &why) == -1 && why != NULL &&
              present_profile_visible() == PRESENT_PROFILE_WINDOWS, "and so is the start profile");
    CHECK(present_request_profile(7, NULL) == -1 && present_request_profile(-1, NULL) == -1,
          "no such profile");
    CHECK(present_request_profile(PRESENT_PROFILE_WINDOWS, NULL) == 0, "the Windows profile always");
    present_tick_at(200000u);
    CHECK(g_switches == 2 && g_switch_from == 0 && g_switch_to == 0, "a request for the visible one");
    profiles_teardown();
}

/* A-B6 and X3: the test profile's frame changes between 320x200 and 640x480 in a fixed 1280x960
 * client: a new layout, the whole client, a fixed client point mapping into each frame, the cursor
 * issued again; the 4:3 aspect acts on the 320x200 frame only; the view functions and the 8-bit form
 * follow the visible profile; the game screen does not */
static void profiles_layout(void)
{
    static uint32_t view[1920 * 1440];
    const PresentLayout *L;
    int32_t lx = 0;
    int32_t ly = 0;
    int32_t gw[4];
    int32_t gh[4];
    const uint8_t *px = NULL;
    int32_t w = 0;
    int32_t h = 0;
    static uint8_t tab[768];
    int views;
    int fx = 0;
    int fy = 0;
    int px1 = 0;
    int py1 = 0;
    profiles_setup();
    present_set_options(PRESENT_INTEGER, PRESENT_NEAREST, PRESENT_SQUARE);
    present_set_view(view, 1280, 960);
    CHECK(present_game_screen(2726, 1600, &gw[0], &gh[0]) == 1 &&
              present_game_screen_follow(2726, 1600, &gw[1], &gh[1]) == 1, "the game screen (Windows)");
    CHECK(present_shown_indexed(&px, &w, &h, tab) == 0, "the Windows profile has no 8-bit form");
    CHECK(present_start_profile(PRESENT_PROFILE_DOS, NULL) == 0 &&
              present_profile_visible() == PRESENT_PROFILE_DOS, "the start profile");
    L = present_view_layout();
    CHECK(L != NULL && L->w == 320 && L->h == 200 && L->kx == 4 && L->sh == 800 && L->oy == 80,
          "320x200 at k 4 in 1280x960");
    present_cursor_factors_of(L, &fx, &fy);
    present_pointer_factors(&px1, &py1);
    CHECK(fx == 4 && fy == 4 && px1 == 3 && py1 == 3,
          "UX1b: the frame's cursor factors %dx%d, the pointer's %dx%d (the mean of 4 and the Windows cursor's 2)",
          fx, fy, px1, py1);
    CHECK(present_view_point(640, 480, &lx, &ly) == 1 && lx == 160 && ly == 100,
          "the client point (640, 480) maps to (160, 100)");
    CHECK(present_game_screen(2726, 1600, &gw[2], &gh[2]) == 1 &&
              present_game_screen_follow(2726, 1600, &gw[3], &gh[3]) == 1 && gw[2] == gw[0] &&
              gh[2] == gh[0] && gw[3] == gw[1] && gh[3] == gh[1],
          "the game screen does not depend on the profile (%dx%d, %dx%d)", (int)gw[2], (int)gh[2],
          (int)gw[3], (int)gh[3]);
    g_t_indexed = 1;
    CHECK(present_shown_indexed(&px, &w, &h, tab) == 1 && px == g_t_idx && w == 320 && h == 200 &&
              tab[767] == 255u, "present_shown_indexed through the visible profile's indexed");
    g_t_indexed = 0;
    /* the frame becomes 640x480: at the next tick a new layout, the whole client, the cursor again */
    present_cursor(NULL, 0u, 32512u);
    g_cursor_desc[0] = '\0';
    tf_size(640, 480);
    views = g_reasons[PRESENT_SHOW_VIEW];
    present_tick_at(500000u);
    L = present_view_layout();
    CHECK(g_reasons[PRESENT_SHOW_VIEW] == views + 1 && L != NULL && L->w == 640 && L->kx == 2 &&
              L->sh == 960, "a frame-size change: re-layout and a VIEW show (640x480 at k 2)");
    CHECK(strcmp(g_cursor_desc, "idc 32512") == 0, "and the cursor issued again: %s", g_cursor_desc);
    CHECK(present_view_point(640, 480, &lx, &ly) == 1 && lx == 320 && ly == 240,
          "the same client point maps to (320, 240)");
    present_pointer_factors(&px1, &py1);
    CHECK(px1 == 3 && py1 == 3, "UX1b: a 640x480 frame, the pointer at 3x3, the mean of 2 x 2 and 2 (%dx%d)", px1,
          py1);
    tf_size(320, 200);
    present_tick_at(520000u);
    CHECK(present_view_point(640, 480, &lx, &ly) == 1 && lx == 160 && ly == 100,
          "back to 320x200: (160, 100) again");
    /* X3: the 4:3 aspect in 1920x1440: 320x200 takes 6 x 7 blocks, 640x480 stays square */
    present_set_options(PRESENT_INTEGER, PRESENT_NEAREST, PRESENT_ASPECT_4_3);
    present_set_view(view, 1920, 1440);
    L = present_view_layout();
    CHECK(L != NULL && L->an == 6 && L->ad == 5 && L->kx == 6 && L->ky == 7 && L->sh == 1400,
          "4:3: a 320x200 frame at 6 x 7 in 1920x1440");
    present_pointer_factors(&px1, &py1);
    CHECK(px1 == 5 && py1 == 5,
          "UX1b: the pointer at 5x5 there (the means of 6 and 3, of 7 and UX1's 3 x 7/6 = 3.5 to 3): %dx%d", px1,
          py1);
    present_set_options(PRESENT_INTEGER, PRESENT_NEAREST, PRESENT_SQUARE);
    L = present_view_layout();
    CHECK(L != NULL && L->an == 1 && L->kx == 6 && L->ky == 6 && L->sh == 1200, "square: 6 x 6");
    present_pointer_factors(&px1, &py1);
    CHECK(px1 == 5 && py1 == 5, "UX1b: square, the pointer at 5x5 (the mean of 6 and 3): %dx%d", px1, py1);
    tf_size(640, 480);
    present_set_options(PRESENT_INTEGER, PRESENT_NEAREST, PRESENT_ASPECT_4_3);
    L = present_view_layout();
    CHECK(L != NULL && L->an == 1 && L->kx == 3 && L->ky == 3, "4:3 leaves a 640x480 frame square");
    present_pointer_factors(&px1, &py1);
    CHECK(px1 == 5 && py1 == 5, "UX1b: a 640x480 frame under 4:3, the pointer at 5x5 (2 x 3 and 3): %dx%d", px1,
          py1);
    CHECK(present_request_profile(PRESENT_PROFILE_WINDOWS, NULL) == 0, "back to Windows");
    present_tick_at(600000u);
    L = present_view_layout();
    CHECK(L != NULL && L->w == 640 && L->an == 1 && L->kx == 3, "the Windows frame under 4:3: square");
    profiles_teardown();
}

/* the cursor route (8.5): the game's cursor while the visible profile has none of its own; the
 * profile's pixels while it has; the game's cursor again after a switch back; a changed pointer
 * re-issued at the tick, an unchanged one not */
static void profiles_cursor(void)
{
    static const uint8_t res[4] = {1, 2, 3, 4};
    static uint32_t view[640 * 480];
    uint32_t n;
    profiles_setup();
    g_t_cursor_mode = 1;
    present_set_options(PRESENT_INTEGER, PRESENT_NEAREST, PRESENT_SQUARE);
    present_set_view(view, 640, 480);
    present_cursor(res, 4u, 0u);
    CHECK(strncmp(g_cursor_desc, "game 4 sha256 ", 14) == 0, "the game's cursor: %s", g_cursor_desc);
    (void)present_request_profile(PRESENT_PROFILE_DOS, NULL);
    present_tick_at(1000u);
    CHECK(strncmp(g_cursor_desc, "pixels 2x2 hot 1,0 sha256 ", 26) == 0,
          "after the switch the profile's pointer: %s", g_cursor_desc);
    present_cursor(NULL, 0u, 32512u);
    CHECK(strncmp(g_cursor_desc, "pixels 2x2 ", 11) == 0, "a game cursor while the profile's "
                                                           "pointer shows: still the pointer");
    n = hh_cursor_count;
    present_tick_at(2000u);
    CHECK(hh_cursor_count == n, "an unchanged pointer is not issued again");
    g_t_cursor_changed = 1;
    present_tick_at(3000u);
    CHECK(hh_cursor_count == n + 1u, "a changed pointer is issued at the tick");
    (void)present_request_profile(PRESENT_PROFILE_WINDOWS, NULL);
    present_tick_at(4000u);
    CHECK(strcmp(g_cursor_desc, "idc 32512") == 0, "back to Windows: the game's last cursor: %s",
          g_cursor_desc);
    present_cursor(NULL, 0u, 0u);
    CHECK(strcmp(g_cursor_desc, "none") == 0, "no cursor: %s", g_cursor_desc);
    profiles_teardown();
    /* before the game sets a cursor: the pointer, then the arrow of the back ends again */
    profiles_setup();
    g_t_cursor_mode = 1;
    present_set_view(view, 640, 480);
    CHECK(present_start_profile(PRESENT_PROFILE_DOS, NULL) == 0 &&
              strncmp(g_cursor_desc, "pixels ", 7) == 0, "the start profile's pointer");
    (void)present_request_profile(PRESENT_PROFILE_WINDOWS, NULL);
    present_tick_at(1000u);
    CHECK(strcmp(g_cursor_desc, "idc 32512") == 0, "then the arrow: %s", g_cursor_desc);
    profiles_teardown();
}

/* ---- extension UX3 (begin; the user's direction of 2026-10-16 about 10:21) ----
 * profile.h square_only: under the 4:3 option a 320x200 frame of a profile whose square_only gives 1 keeps
 * square pixels; a change of square_only alone re-lays out at the next tick like a new frame size (the whole
 * client with the new borders, no stale letterbox; the cursor issued again at the new factors), and the
 * mapping of a client point and the pointer factors follow the shown layout under both shapes.  A change
 * that leaves the picture as it is (640x480 integer: 2x2 either way) draws nothing; a 640x480 frame and the
 * Windows profile never read it; under the square option it is never read. */
static uint32_t view_at(const uint32_t *v, int32_t cw, int32_t x, int32_t y)
{
    return v[(size_t)y * (size_t)cw + (size_t)x];
}

static void profiles_square_only(void)
{
    static uint32_t view[1920 * 1080];
    const PresentLayout *L;
    int32_t lx = 0;
    int32_t ly = 0;
    int kx = 0;
    int ky = 0;
    int views;
    int calls;
    uint32_t n;
    profiles_setup();
    g_t_cursor_mode = 1;
    present_set_options(PRESENT_INTEGER, PRESENT_NEAREST, PRESENT_SQUARE);
    present_set_view(view, 1920, 1080);
    CHECK(present_start_profile(PRESENT_PROFILE_DOS, NULL) == 0, "UX3: the test profile visible");
    g_t_square = 1;
    present_tick_at(10000u);
    CHECK(g_t_square_calls == 0, "UX3: under the square option square_only is never read (%d)", g_t_square_calls);
    /* the 4:3 option while the profile keeps the frame square (the DOS intro, title box, Birth) */
    present_set_options(PRESENT_INTEGER, PRESENT_NEAREST, PRESENT_ASPECT_4_3);
    L = present_view_layout();
    CHECK(L != NULL && L->an == 1 && L->ad == 1 && L->kx == 5 && L->ky == 5 && L->sw == 1600 && L->sh == 1000 &&
              L->ox == 160 && L->oy == 40, "UX3: 4:3 on, square_only 1: square 5x5, 1600x1000 at 160,40");
    CHECK(g_t_square_calls > 0, "UX3: under 4:3 a 320x200 frame reads square_only");
    CHECK(present_view_point(960, 540, &lx, &ly) == 1 && lx == 160 && ly == 100 &&
              present_view_point(210, 140, &lx, &ly) == 1 && lx == 10 && ly == 20 &&
              present_view_point(200, 540, &lx, &ly) == 1 && lx == 8,
          "UX3: square: the client points map through 5x5 (%d, %d)", (int)lx, (int)ly);
    present_pointer_factors(&kx, &ky);
    CHECK(kx == 4 && ky == 4, "UX3: square 5x5: the pointer at 4x4 (the means of 5 and 2): %dx%d", kx, ky);
    CHECK(view_at(view, 1920, 200, 540) == g_tf.px[100 * 320 + 8] &&
              view_at(view, 1920, 1700, 540) == g_tf.px[100 * 320 + 308],
          "UX3: square: the image covers x 160..1759");
    /* the scene changes (square_only 0) with no frame change: at the next tick 4:3 */
    views = g_reasons[PRESENT_SHOW_VIEW];
    n = hh_cursor_count;
    g_t_square = 0;
    present_tick_at(20000u);
    L = present_view_layout();
    CHECK(g_reasons[PRESENT_SHOW_VIEW] == views + 1 && hh_cursor_count == n + 1u,
          "UX3: square_only 1 -> 0: one VIEW show and the cursor issued again (%d, %u)",
          g_reasons[PRESENT_SHOW_VIEW] - views, (unsigned)(hh_cursor_count - n));
    CHECK(strncmp(g_cursor_desc, "pixels 2x2 ", 11) == 0, "UX3: the profile's pointer again: %s", g_cursor_desc);
    CHECK(L != NULL && L->an == 6 && L->ad == 5 && L->kx == 4 && L->ky == 5 && L->sw == 1280 && L->sh == 1000 &&
              L->ox == 320 && L->oy == 40, "UX3: 4:3: 4x5 blocks, 1280x1000 at 320,40");
    CHECK(view_at(view, 1920, 200, 540) == 0u && view_at(view, 1920, 1700, 540) == 0u &&
              view_at(view, 1920, 319, 1000) == 0u && view_at(view, 1920, 1600, 100) == 0u,
          "UX3: no stale letterbox: the old image's sides are border (black)");
    CHECK(view_at(view, 1920, 360, 140) == g_tf.px[20 * 320 + 10] && view_at(view, 1920, 1599, 1039) ==
                                                                          g_tf.px[199 * 320 + 319],
          "UX3: the image at 4x5 blocks");
    CHECK(present_view_point(960, 540, &lx, &ly) == 1 && lx == 160 && ly == 100 &&
              present_view_point(360, 140, &lx, &ly) == 1 && lx == 10 && ly == 20 &&
              present_view_point(200, 540, &lx, &ly) == 0 && lx == 0,
          "UX3: 4:3: the client points map through 4x5 (%d, %d)", (int)lx, (int)ly);
    present_pointer_factors(&kx, &ky);
    CHECK(kx == 3 && ky == 4, "UX3: 4:3 4x5: the pointer at 3x4 (the means of 4 and 2, of 5 and 2): %dx%d", kx, ky);
    views = g_reasons[PRESENT_SHOW_VIEW];
    present_tick_at(40000u);
    CHECK(g_reasons[PRESENT_SHOW_VIEW] == views, "UX3: no change, no VIEW show");
    /* and back (the title box drawn again over a branch's screen, a Birth's start) */
    n = hh_cursor_count;
    g_t_square = 1;
    present_tick_at(60000u);
    L = present_view_layout();
    CHECK(g_reasons[PRESENT_SHOW_VIEW] == views + 1 && hh_cursor_count == n + 1u && L != NULL && L->an == 1 &&
              L->kx == 5 && L->ox == 160, "UX3: square_only 0 -> 1: square again, one VIEW show, the cursor");
    CHECK(view_at(view, 1920, 200, 540) == g_tf.px[100 * 320 + 8], "UX3: the sides are image again");
    present_pointer_factors(&kx, &ky);
    CHECK(kx == 4 && ky == 4, "UX3: the pointer at 4x4 again: %dx%d", kx, ky);
    /* the square option: square_only changes nothing */
    present_set_options(PRESENT_INTEGER, PRESENT_NEAREST, PRESENT_SQUARE);
    views = g_reasons[PRESENT_SHOW_VIEW];
    calls = g_t_square_calls;
    g_t_square = 0;
    present_tick_at(80000u);
    CHECK(g_reasons[PRESENT_SHOW_VIEW] == views && g_t_square_calls == calls,
          "UX3: square option: no VIEW show, square_only not read");
    /* 640x480 integer under 4:3: no whole 6/5 pair, the square 2x2 either way: nothing drawn again */
    present_set_options(PRESENT_INTEGER, PRESENT_NEAREST, PRESENT_ASPECT_4_3);
    present_set_view(view, 640, 480);
    g_t_square = 1;
    present_tick_at(100000u);
    views = g_reasons[PRESENT_SHOW_VIEW];
    n = hh_cursor_count;
    g_t_square = 0;
    present_tick_at(120000u);
    L = present_view_layout();
    CHECK(g_reasons[PRESENT_SHOW_VIEW] == views && hh_cursor_count == n && L != NULL && L->an == 6 && L->kx == 2 &&
              L->ky == 2 && L->sh == 400 && L->oy == 40,
          "UX3: 640x480 integer: 2x2 at 0,40 either way, no VIEW show, the layout's aspect follows (%d/%d)",
          L != NULL ? (int)L->an : -1, L != NULL ? (int)L->ad : -1);
    /* 640x480 fit under 4:3: square 640x400, 4:3 the whole 640x480 */
    present_set_options(PRESENT_FIT, PRESENT_NEAREST, PRESENT_ASPECT_4_3);
    g_t_square = 1;
    present_tick_at(140000u);
    L = present_view_layout();
    CHECK(L != NULL && L->sw == 640 && L->sh == 400 && L->oy == 40, "UX3: fit, square_only 1: 640x400 at 0,40");
    views = g_reasons[PRESENT_SHOW_VIEW];
    g_t_square = 0;
    present_tick_at(160000u);
    L = present_view_layout();
    CHECK(g_reasons[PRESENT_SHOW_VIEW] == views + 1 && L != NULL && L->sw == 640 && L->sh == 480 && L->oy == 0,
          "UX3: fit, square_only 0: 640x480 at 0,0, one VIEW show");
    CHECK(present_view_point(320, 479, &lx, &ly) == 1 && lx == 160 && ly == 199,
          "UX3: fit 4:3: the bottom row maps to row 199 (%d)", (int)ly);
    /* a 640x480 frame (the A frame) never reads it */
    tf_size(640, 480);
    present_tick_at(180000u);
    calls = g_t_square_calls;
    views = g_reasons[PRESENT_SHOW_VIEW];
    g_t_square = 1;
    present_tick_at(200000u);
    CHECK(g_t_square_calls == calls && g_reasons[PRESENT_SHOW_VIEW] == views,
          "UX3: a 640x480 frame: square_only not read, nothing drawn again");
    /* the Windows profile: no square_only, its frame square */
    tf_size(320, 200);
    CHECK(present_request_profile(PRESENT_PROFILE_WINDOWS, NULL) == 0, "UX3: back to Windows");
    present_tick_at(220000u);
    calls = g_t_square_calls;
    g_t_square = 0;
    present_tick_at(240000u);
    L = present_view_layout();
    CHECK(L != NULL && L->w == 640 && L->an == 1 && g_t_square_calls == calls,
          "UX3: the Windows frame: square, the hidden profile's square_only not read");
    profiles_teardown();
}
/* ---- extension UX3 (end) ---- */

/* ---- extension A43 (begin; the user's request of 2026-10-17, docs/verify/BRIEF-extras.md) ----
 * The "4:3 aspect ratio for 320 x 200 DOS gameplay" item (the aspect bit PRESENT_ASPECT_PLAY): while the visible
 * profile is in play (profile.h in_play) every frame takes 6/5, by fit where the integer policy has no whole 6/5
 * pair (the A frame: 640x480 in 1920x1080 is 1200x1080 at 360,0); the in-play 320x200 frames follow this item and
 * not the intro item; out of play and in the Windows profile nothing changes; the game screen never follows it
 * (P0); a client point maps through the 4:3 layout; a change of in_play re-lays out at the next tick. */
static void profiles_in_play(void)
{
    static uint32_t view[1920 * 1080];
    PresentLayout F;
    const PresentLayout *L;
    int32_t lx = 0;
    int32_t ly = 0;
    int32_t gw0 = 0;
    int32_t gh0 = 0;
    int32_t gw1 = 0;
    int32_t gh1 = 0;
    int views;
    /* the layout alone: the PLAY bit for any frame size; integer without a pair is fit; 320x200 as UX3's */
    present_layout_compute(&F, 1920, 1080, 640, 480, PRESENT_INTEGER, PRESENT_SHARP, PRESENT_ASPECT_PLAY);
    CHECK(F.an == 6 && F.ad == 5 && F.policy == PRESENT_FIT && F.filter == PRESENT_SHARP && F.kx == 0 &&
              F.sw == 1200 && F.sh == 1080 && F.ox == 360 && F.oy == 0,
          "A43: 640x480 PLAY integer in 1920x1080: fit 1200x1080 at 360,0 (%dx%d at %d,%d)", (int)F.sw, (int)F.sh,
          (int)F.ox, (int)F.oy);
    present_layout_compute(&F, 1920, 1080, 640, 480, PRESENT_INTEGER, PRESENT_NEAREST, PRESENT_ASPECT_4_3);
    CHECK(F.an == 1 && F.policy == PRESENT_INTEGER && F.kx == 2 && F.sw == 1280,
          "A43: 640x480 with the intro bit only: square 2x2 as before");
    present_layout_compute(&F, 1920, 1080, 320, 200, PRESENT_INTEGER, PRESENT_NEAREST, PRESENT_ASPECT_PLAY);
    CHECK(F.an == 6 && F.policy == PRESENT_INTEGER && F.kx == 4 && F.ky == 5 && F.sw == 1280 && F.sh == 1000,
          "A43: 320x200 PLAY integer: UX3's 4x5 pair");
    present_layout_compute(&F, 1920, 1080, 960, 540, PRESENT_FIT, PRESENT_NEAREST, PRESENT_ASPECT_PLAY);
    CHECK(F.an == 6 && F.sw == 1600 && F.sh == 1080 && F.ox == 160,
          "A43: a 960x540 game screen PLAY fit: 1600x1080 at 160,0 (%dx%d)", (int)F.sw, (int)F.sh);
    profiles_setup();
    present_set_options(PRESENT_INTEGER, PRESENT_NEAREST, PRESENT_ASPECT_4_3);
    present_set_view(view, 1920, 1080);
    CHECK(present_game_screen(4096, 4096, &gw0, &gh0) == 1, "A43: the game screen without the item");
    CHECK(present_start_profile(PRESENT_PROFILE_DOS, NULL) == 0, "A43: the test profile visible");
    tf_size(640, 480);                    /* the A frame */
    g_t_play = 1;
    present_tick_at(10000u);
    L = present_view_layout();
    CHECK(L != NULL && L->an == 1 && L->kx == 2 && L->sw == 1280 && L->sh == 960,
          "A43: in play, the gameplay item off: the A frame square 2x2");
    present_set_options(PRESENT_INTEGER, PRESENT_NEAREST, PRESENT_ASPECT_4_3 | PRESENT_ASPECT_PLAY);
    L = present_view_layout();
    CHECK(L != NULL && L->an == 6 && L->ad == 5 && L->policy == PRESENT_FIT && L->sw == 1200 && L->sh == 1080 &&
              L->ox == 360 && L->oy == 0,
          "A43: in play, the gameplay item on: the A frame at 4:3, 1200x1080 at 360,0");
    CHECK(view_at(view, 1920, 359, 540) == 0u && view_at(view, 1920, 1560, 540) == 0u &&
              view_at(view, 1920, 360, 0) == g_tf.px[0] && view_at(view, 1920, 1559, 1079) == g_tf.px[479 * 640 + 639],
          "A43: the image covers x 360..1559 and every row; the sides are border");
    CHECK(present_view_point(960, 540, &lx, &ly) == 1 && lx == 320 && ly == 240 &&
              present_view_point(360, 1079, &lx, &ly) == 1 && lx == 0 && ly == 479 &&
              present_view_point(100, 540, &lx, &ly) == 0 && lx == 0,
          "A43: the client points map through the 4:3 layout (%d, %d)", (int)lx, (int)ly);
    CHECK(present_layout_aspect(640, 480) == PRESENT_ASPECT_PLAY && present_layout_aspect(1024, 768) ==
                                                                        PRESENT_ASPECT_PLAY,
          "A43: present_layout_aspect in play: PLAY for any size (the map layer's core layout)");
    CHECK(present_game_screen(4096, 4096, &gw1, &gh1) == 1 && gw1 == gw0 && gh1 == gh0,
          "A43: the game screen does not follow the gameplay item (P0): %dx%d", (int)gw1, (int)gh1);
    /* out of play (the start-up, the title, the setup): at the next tick square again */
    views = g_reasons[PRESENT_SHOW_VIEW];
    g_t_play = 0;
    present_tick_at(20000u);
    L = present_view_layout();
    CHECK(L != NULL && L->an == 1 && L->kx == 2 && g_reasons[PRESENT_SHOW_VIEW] == views + 1,
          "A43: in_play 1 -> 0: square again at the next tick, one VIEW show");
    /* an in-play 320x200 screen follows the gameplay item, not the intro item */
    tf_size(320, 200);
    g_t_play = 1;
    present_set_options(PRESENT_INTEGER, PRESENT_NEAREST, PRESENT_ASPECT_4_3);
    L = present_view_layout();
    CHECK(L != NULL && L->an == 1 && L->kx == 5, "A43: in play, the intro item alone: a 320x200 screen square");
    present_set_options(PRESENT_INTEGER, PRESENT_NEAREST, PRESENT_ASPECT_PLAY);
    L = present_view_layout();
    CHECK(L != NULL && L->an == 6 && L->kx == 4 && L->ky == 5, "A43: in play, the gameplay item alone: 4x5");
    g_t_play = 0;
    present_tick_at(40000u);
    L = present_view_layout();
    CHECK(L != NULL && L->an == 1 && L->kx == 5, "A43: out of play, the gameplay item alone: a 320x200 screen square");
    /* the Windows profile: no in_play, its frame square under both bits */
    present_set_options(PRESENT_INTEGER, PRESENT_NEAREST, PRESENT_ASPECT_4_3 | PRESENT_ASPECT_PLAY);
    g_t_play = 1;
    CHECK(present_request_profile(PRESENT_PROFILE_WINDOWS, NULL) == 0, "A43: back to Windows");
    present_tick_at(60000u);
    L = present_view_layout();
    CHECK(L != NULL && L->w == 640 && L->an == 1 && present_layout_aspect(640, 480) == PRESENT_SQUARE,
          "A43: the Windows frame: square");
    profiles_teardown();
}
/* ---- extension A43 (end) ---- */

int main(int argc, char **argv)
{
    if (argc < 3) {
        fprintf(stderr, "usage: test_present <gamedata> <outdir>\n");
        return 2;
    }
    pairs();
    pointer_factors();
    facade();
    game_screen();
    game_screen_follow();
    profiles_tick();
    profiles_layout();
    profiles_cursor();
    profiles_square_only();               /* extension UX3 */
    profiles_in_play();                   /* extension A43 */
    region_cases();                       /* PERF-68 */
    parts_cases();                        /* PERF-68 (step 2) */
    range_cases();                        /* PERF-68 (step 3) */
    step_cases();                         /* PERF-68 (main2) */
    goldens(argv[2]);
    timing();
    printf("test_present: %s (%d checks, %d failures)\n", g_fail ? "FAIL" : "PASS", g_checks,
           g_fail);
    return g_fail ? 1 : 0;
}
