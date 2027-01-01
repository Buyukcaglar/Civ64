/*
 * test_pal_scan.c - PERF-68 (pal_rect's scan, platform/w16/pal_scan.h): the scan eight pixels at a time against the
 * byte-by-byte scan it replaced in platform/w16/gdi_pal.c (pal_rect's row loop, pr_add, pr_scan and pr_row of 1.3.2,
 * copied below unchanged as the reference), on random frames: the bounding rectangle r (from an empty or a dirty
 * one), every region's rectangle (g_prb) and the rest's (g_prest) must be identical.
 *  - words: the two word tests exhaustively per byte (every byte value against every range start and length), and
 *    on random words (a byte's test never depends on its neighbours' values);
 *  - first / last: random rows of every width 0..80 and random [l, r), against a direct search;
 *  - frames: random screens (widths not multiple of 8 among them, down to 1 pixel) under random sets of changed
 *    entries (none, one, a narrow range, one of exactly 128 values, one wider than 128 (the byte scan), sparse sets,
 *    all 256), with sparse, clustered and dense changed pixels, 0..12 regions (overlapping, touching, empty, partly
 *    outside the row's changed span) and an empty or a dirty starting rectangle.
 * Portable C (prompt 1).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../platform/w16/pal_scan.h"

static int g_checks;
static int g_fail;

#define CHECK(c, ...)                                                                              \
    do {                                                                                           \
        g_checks++;                                                                                \
        if (!(c)) {                                                                                \
            if (g_fail++ < 20) {                                                                   \
                printf("FAIL line %d: ", __LINE__);                                                \
                printf(__VA_ARGS__);                                                               \
                printf("\n");                                                                      \
            }                                                                                      \
        }                                                                                          \
    } while (0)

static uint64_t g_rng = 0x9E3779B97F4A7C15ull;

static uint32_t rnd(void)
{
    g_rng ^= g_rng << 13;
    g_rng ^= g_rng >> 7;
    g_rng ^= g_rng << 17;
    return (uint32_t)(g_rng >> 16);
}

static int32_t rndn(int32_t n)
{
    return n <= 0 ? 0 : (int32_t)(rnd() % (uint32_t)n);
}

/* ---- the reference: gdi_pal.c of 1.3.2 (pal_rect's loop, pr_add, pr_scan, pr_row), its globals as parameters ---- */
static const uint8_t *g_pal_chg;
static PresentRect *g_prg;
static PresentRect *g_prb;
static PresentRect *g_prest_p;
static int g_prn;
#define PR_MAX 12

static void pr_add(PresentRect *b, int32_t l, int32_t y, int32_t r)
{
    if (b->r <= b->l || b->b <= b->t) {
        b->l = l;
        b->t = y;
        b->r = r;
        b->b = y + 1;
        return;
    }
    b->l = l < b->l ? l : b->l;
    b->t = y < b->t ? y : b->t;
    b->r = r > b->r ? r : b->r;
    b->b = y + 1 > b->b ? y + 1 : b->b;
}

static void pr_scan(const uint8_t *s, int32_t y, int32_t l, int32_t r, PresentRect *b)
{
    int32_t x;
    int32_t f = -1;
    for (x = l; x < r; x++) {
        if (g_pal_chg[s[x]]) {
            f = x;
            break;
        }
    }
    if (f < 0) {
        return;
    }
    for (x = r - 1; x > f && !g_pal_chg[s[x]]; x--) {
    }
    pr_add(b, f, y, x + 1);
}

static void pr_row(const uint8_t *s, int32_t y, int32_t a, int32_t b)
{
    int32_t il[PR_MAX];
    int32_t ir[PR_MAX];
    int32_t x = a;
    int ni = 0;
    int k;
    for (k = 0; k < g_prn; k++) {
        const PresentRect *g = &g_prg[k];
        int32_t l = g->l > a ? g->l : a;
        int32_t r = g->r < b ? g->r : b;
        int j;
        if (y < g->t || y >= g->b || l >= r) {
            continue;
        }
        pr_scan(s, y, l, r, &g_prb[k]);
        for (j = ni++; j > 0 && il[j - 1] > l; j--) {
            il[j] = il[j - 1];
            ir[j] = ir[j - 1];
        }
        il[j] = l;
        ir[j] = r;
    }
    for (k = 0; k <= ni && x < b; k++) {
        int32_t e = k < ni ? il[k] : b;
        if (e > x) {
            pr_scan(s, y, x, e, g_prest_p);
        }
        if (k < ni && ir[k] > x) {
            x = ir[k];
        }
    }
}

static void ref_loop(const uint8_t *g_screen, int32_t w, int32_t h, PresentRect *r)
{
    int32_t x;
    int32_t y;
    for (y = 0; y < h; y++) {
        const uint8_t *s = g_screen + (size_t)y * (size_t)w;
        int32_t a = -1;
        int32_t b = -1;
        for (x = 0; x < w; x++) {
            if (g_pal_chg[s[x]]) {
                a = x;
                break;
            }
        }
        if (a < 0) {
            continue;
        }
        for (x = w - 1; x >= a; x--) {
            if (g_pal_chg[s[x]]) {
                b = x + 1;
                break;
            }
        }
        if (r->r <= r->l || r->b <= r->t) {
            r->l = a;
            r->t = y;
            r->r = b;
            r->b = y + 1;
        } else {
            r->l = a < r->l ? a : r->l;
            r->t = y < r->t ? y : r->t;
            r->r = b > r->r ? b : r->r;
            r->b = y + 1 > r->b ? y + 1 : r->b;
        }
        if (g_prn > 0) {
            pr_row(s, y, a, b);
        }
    }
}
/* ---- (end of the reference) ---- */

static int same_rect(const PresentRect *a, const PresentRect *b)
{
    return a->l == b->l && a->t == b->t && a->r == b->r && a->b == b->b;
}

/* the word tests: per byte, exhaustively; the range test as the byte rule lo <= v < lo + n */
static void words(void)
{
    int lo;
    int n;
    int v;
    int i;
    int bad = 0;
    for (lo = 0; lo < 256; lo++) {
        for (n = 1; n <= 128; n++) {
            PalScan ps;
            uint8_t chg[256];
            memset(chg, 0, sizeof chg);
            chg[lo] = 1u;
            chg[(lo + n - 1) & 255] = 1u;
            if (lo + n - 1 > 255) {
                continue;                     /* (a range is never past 255) */
            }
            pal_scan_init(&ps, chg);
            for (v = 0; v < 256 && bad < 5; v++) {
                uint8_t row[8];
                int want = v >= lo && v < lo + n;
                int pos = (v * 7 + lo) & 7;
                memset(row, (lo + n < 256) ? lo + n : (lo > 0 ? lo - 1 : 0), sizeof row);   /* bytes outside */
                row[pos] = (uint8_t)v;
                if ((pal_scan_maybe(&ps, row) != 0u) != want) {
                    bad++;
                    printf("  word lo %d n %d v %d at %d: %d\n", lo, n, v, pos, want);
                }
            }
        }
    }
    CHECK(bad == 0, "the word test per byte (%d wrong)", bad);
    /* random words: nonzero exactly when some byte is in the range */
    for (i = 0; i < 200000 && bad == 0; i++) {
        PalScan ps;
        uint8_t chg[256];
        uint8_t row[8];
        int k;
        int want = 0;
        lo = rndn(256);
        n = 1 + rndn(lo + 128 <= 256 ? 128 : 256 - lo);
        memset(chg, 0, sizeof chg);
        chg[lo] = 1u;
        chg[lo + n - 1] = 1u;
        pal_scan_init(&ps, chg);
        for (k = 0; k < 8; k++) {
            row[k] = (uint8_t)rnd();
            want |= row[k] >= lo && row[k] < lo + n;
        }
        if ((pal_scan_maybe(&ps, row) != 0u) != want) {
            bad++;
        }
    }
    CHECK(bad == 0, "the word test on random words (%d wrong)", bad);
}

/* a random set of changed entries, of kind k */
static void chg_set(uint8_t *chg, int k)
{
    int i;
    int lo;
    int n;
    memset(chg, 0, 256);
    switch (k % 8) {
    case 0:                                   /* none */
        break;
    case 1:                                   /* one */
        chg[rndn(256)] = 1u;
        break;
    case 2:                                   /* a narrow range, every entry */
        lo = rndn(250);
        n = 1 + rndn(6);
        for (i = lo; i < lo + n && i < 256; i++) chg[i] = 1u;
        break;
    case 3:                                   /* exactly 128 values wide, a few inside */
        lo = rndn(129);
        chg[lo] = 1u;
        chg[lo + 127] = 1u;
        for (i = 0; i < 6; i++) chg[lo + rndn(128)] = 1u;
        break;
    case 4:                                   /* wider than 128: the byte scan */
        lo = rndn(100);
        chg[lo] = 1u;
        chg[lo + 129 + rndn(256 - lo - 129)] = 1u;
        break;
    case 5:                                   /* sparse in a range under 128 */
        lo = rndn(200);
        n = 1 + rndn(56);
        for (i = 0; i < 5; i++) chg[lo + rndn(n)] = 1u;
        break;
    case 6:                                   /* all */
        memset(chg, 1, 256);
        break;
    default:                                  /* random */
        for (i = 0; i < 256; i++) chg[i] = (uint8_t)(rndn(16) == 0);
        break;
    }
}

/* first / last against a direct search */
static void ends(void)
{
    uint8_t row[96];
    uint8_t chg[256];
    int i;
    int bad = 0;
    for (i = 0; i < 300000 && bad < 5; i++) {
        PalScan ps;
        int32_t w = rndn(81);
        int32_t l = rndn(w + 1);
        int32_t r = l + rndn(w - l + 1);
        int32_t x;
        int32_t f = -1;
        int32_t g = -1;
        chg_set(chg, i);
        pal_scan_init(&ps, chg);
        for (x = 0; x < w; x++) {
            row[x] = (uint8_t)(rndn(4) == 0 ? rnd() : (i & 1) ? 0x20 : rnd());
        }
        for (x = l; x < r; x++) {
            if (chg[row[x]]) {
                if (f < 0) f = x;
                g = x;
            }
        }
        if (pal_scan_first(&ps, row, l, r) != f || pal_scan_last(&ps, row, l, r) != g) {
            bad++;
            printf("  ends: w %d [%d, %d): first %d/%d last %d/%d\n", (int)w, (int)l, (int)r,
                   (int)pal_scan_first(&ps, row, l, r), (int)f, (int)pal_scan_last(&ps, row, l, r), (int)g);
        }
    }
    CHECK(bad == 0, "first and last columns (%d wrong)", bad);
}

/* whole frames, the reference against pal_scan_screen */
static void frames(void)
{
    static uint8_t screen[700 * 300];
    uint8_t chg[256];
    int i;
    int bad = 0;
    int nonempty = 0;
    int regioned = 0;
    for (i = 0; i < 6000 && bad < 5; i++) {
        PalScan ps;
        PresentRect prg[12];
        PresentRect prb_ref[12];
        PresentRect prb_new[12];
        PresentRect rest_ref;
        PresentRect rest_new;
        PresentRect r_ref;
        PresentRect r_new;
        int32_t w = 1 + rndn(i % 5 == 0 ? 17 : 700);
        int32_t h = 1 + rndn(300);
        int32_t x;
        int32_t y;
        int dens = rndn(5);
        int n = rndn(13);
        int k;
        uint8_t bg = (uint8_t)rnd();
        chg_set(chg, i / 3);
        for (y = 0; y < h; y++) {
            for (x = 0; x < w; x++) {
                uint8_t v;
                switch (dens) {
                case 0: v = bg; break;                                          /* one colour */
                case 1: v = (uint8_t)(rndn(500) == 0 ? rnd() : bg); break;      /* sparse */
                case 2: v = (uint8_t)((y / 7 + x / 13) % 3 == 0 ? rnd() : bg); break;   /* clusters */
                case 3: v = (uint8_t)(x * 3 + y); break;                        /* gradients */
                default: v = (uint8_t)rnd(); break;                             /* dense */
                }
                screen[(size_t)y * (size_t)w + (size_t)x] = v;
            }
        }
        for (k = 0; k < n; k++) {
            prg[k].l = rndn(w + 20) - 10;
            prg[k].t = rndn(h + 20) - 10;
            prg[k].r = prg[k].l + rndn(w);
            prg[k].b = prg[k].t + rndn(h);
            present_rect_clip(&prg[k], w, h);             /* (pal_rect clips them first) */
            memset(&prb_ref[k], 0, sizeof prb_ref[k]);
            memset(&prb_new[k], 0, sizeof prb_new[k]);
        }
        memset(&rest_ref, 0, sizeof rest_ref);
        memset(&rest_new, 0, sizeof rest_new);
        memset(&r_ref, 0, sizeof r_ref);
        if (rndn(3) == 0) {                               /* the dirty rectangle */
            r_ref.l = rndn(w);
            r_ref.t = rndn(h);
            r_ref.r = r_ref.l + 1 + rndn(w - r_ref.l);
            r_ref.b = r_ref.t + 1 + rndn(h - r_ref.t);
        }
        r_new = r_ref;
        g_pal_chg = chg;
        g_prg = prg;
        g_prb = prb_ref;
        g_prest_p = &rest_ref;
        g_prn = n;
        ref_loop(screen, w, h, &r_ref);
        pal_scan_init(&ps, chg);
        pal_scan_screen(&ps, screen, w, h, prg, n, &r_new, prb_new, &rest_new);
        k = same_rect(&r_ref, &r_new) && same_rect(&rest_ref, &rest_new);
        for (x = 0; x < n; x++) {
            k = k && same_rect(&prb_ref[x], &prb_new[x]);
            regioned += !present_rect_empty(&prb_ref[x]);
        }
        nonempty += !present_rect_empty(&r_ref);
        if (!k) {
            bad++;
            printf("  frame %d (%dx%d, set %d, dens %d, %d regions): r %d,%d,%d,%d / %d,%d,%d,%d\n", i, (int)w, (int)h,
                   (i / 3) % 8, dens, n, (int)r_ref.l, (int)r_ref.t, (int)r_ref.r, (int)r_ref.b, (int)r_new.l,
                   (int)r_new.t, (int)r_new.r, (int)r_new.b);
        }
    }
    CHECK(bad == 0, "frames: r, the regions' and the rest's rectangles (%d differ)", bad);
    CHECK(nonempty > 1000 && regioned > 1000, "frames exercised (%d with a rectangle, %d region rectangles)", nonempty,
          regioned);
}

int main(int argc, char **argv)
{
    (void)argc;
    (void)argv;
    words();
    ends();
    frames();
    printf("test_pal_scan: %s (%d checks, %d failures)\n", g_fail ? "FAIL" : "PASS", g_checks, g_fail);
    return g_fail ? 1 : 0;
}
