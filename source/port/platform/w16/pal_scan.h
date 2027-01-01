/*
 * pal_scan.h - PERF-68 (pal_rect's scan): where an animation step's changed palette entries lie on the virtual screen
 * (gdi_pal.c pal_rect, MODERN-43/44), eight pixels at a time.  Header only (static functions, used by gdi_pal.c and
 * tests/test_pal_scan.c, which compares them with the byte-by-byte scan they replace on random frames).
 *
 * pal_rect read every pixel of every row through the 256-entry table g_pal_chg (about 12 ms a second: on the
 * windowless canvas the virtual screen is the window, 4 million pixels at 2560 x 1600, scanned at each of the map's
 * colour-cycling steps).  Here a word of eight pixels is first tested against the range [lo, lo + n) that holds
 * every changed entry (n <= 128, the range test's limit): a word with no byte in the range holds no changed entry and
 * is passed whole; a word with one is read byte by byte through the same table, in the same order.  The test can say
 * "maybe" for a word without a changed entry (a byte in the range whose entry did not change), never "no" for a word
 * with one, so every first and last changed column found is the byte scan's, and with it every rectangle (r, g_prb,
 * g_prest).  A step whose changed entries span more than 128 values scans byte by byte, as before.
 *
 * Word tests (bit tricks of the public domain "Bit Twiddling Hacks", checked exhaustively per byte by the test):
 *   per byte (x - lo) mod 256:  ((x | H) - (LO & ~H)) ^ ((x ^ ~LO) & H)
 *   some byte below n (n <= 128): ((y - N) & ~y & H) != 0
 * with H = 0x80 in every byte, LO = lo and N = n in every byte.  Portable C (no unaligned load: memcpy).
 */
#ifndef CIV_W16_PAL_SCAN_H
#define CIV_W16_PAL_SCAN_H

#include <stdint.h>
#include <string.h>

#include "frame.h"

#define PAL_SCAN_ONES 0x0101010101010101ull
#define PAL_SCAN_HIGH 0x8080808080808080ull

typedef struct PalScan {
    const uint8_t *chg;     /* 256 entries: nonzero = the entry changed */
    uint64_t lo;            /* the range's first value in every byte */
    uint64_t n;             /* the range's length in every byte (0: no word test, byte by byte) */
    int any;                /* some entry changed */
} PalScan;

/* the scan's state for the changed entries chg[256] */
static void pal_scan_init(PalScan *ps, const uint8_t *chg)
{
    int i;
    int lo = -1;
    int hi = -1;
    for (i = 0; i < 256; i++) {
        if (chg[i]) {
            if (lo < 0) {
                lo = i;
            }
            hi = i;
        }
    }
    ps->chg = chg;
    ps->any = lo >= 0;
    ps->lo = 0u;
    ps->n = 0u;
    if (lo >= 0 && hi - lo + 1 <= 128) {
        ps->lo = (uint64_t)lo * PAL_SCAN_ONES;
        ps->n = (uint64_t)(hi - lo + 1) * PAL_SCAN_ONES;
    }
}

/* nonzero when the eight bytes at s may hold a changed entry (zero: certainly none) */
static uint64_t pal_scan_maybe(const PalScan *ps, const uint8_t *s)
{
    uint64_t x;
    uint64_t y;
    memcpy(&x, s, sizeof x);
    y = ((x | PAL_SCAN_HIGH) - (ps->lo & ~PAL_SCAN_HIGH)) ^ ((x ^ ~ps->lo) & PAL_SCAN_HIGH);
    return (y - ps->n) & ~y & PAL_SCAN_HIGH;
}

/* the first column of [l, r) in row s holding a changed entry, or -1 */
static int32_t pal_scan_first(const PalScan *ps, const uint8_t *s, int32_t l, int32_t r)
{
    int32_t x = l;
    int32_t k;
    if (!ps->any) {
        return -1;
    }
    while (ps->n != 0u && r - x >= 8) {
        if (r - x >= 32 && (pal_scan_maybe(ps, s + x) | pal_scan_maybe(ps, s + x + 8) |
                            pal_scan_maybe(ps, s + x + 16) | pal_scan_maybe(ps, s + x + 24)) == 0u) {
            x += 32;                          /* (four words at once: none may hold one) */
            continue;
        }
        if (pal_scan_maybe(ps, s + x) != 0u) {
            for (k = 0; k < 8; k++) {
                if (ps->chg[s[x + k]]) {
                    return x + k;
                }
            }
        }
        x += 8;
    }
    for (; x < r; x++) {
        if (ps->chg[s[x]]) {
            return x;
        }
    }
    return -1;
}

/* the last column of [l, r) in row s holding a changed entry, or -1 */
static int32_t pal_scan_last(const PalScan *ps, const uint8_t *s, int32_t l, int32_t r)
{
    int32_t x = r;
    int32_t k;
    if (!ps->any) {
        return -1;
    }
    while (ps->n != 0u && x - l >= 8) {
        if (x - l >= 32 && (pal_scan_maybe(ps, s + x - 8) | pal_scan_maybe(ps, s + x - 16) |
                            pal_scan_maybe(ps, s + x - 24) | pal_scan_maybe(ps, s + x - 32)) == 0u) {
            x -= 32;
            continue;
        }
        if (pal_scan_maybe(ps, s + x - 8) != 0u) {
            for (k = 1; k <= 8; k++) {
                if (ps->chg[s[x - k]]) {
                    return x - k;
                }
            }
        }
        x -= 8;
    }
    for (x--; x >= l; x--) {
        if (ps->chg[s[x]]) {
            return x;
        }
    }
    return -1;
}

/* rectangle b grown to hold row y's columns [l, r) (gdi_pal.c pr_add's rule) */
static void pal_scan_add(PresentRect *b, int32_t l, int32_t y, int32_t r)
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

/* the changed columns of [l, r) in row s (y) into b (gdi_pal.c pr_scan's rule) */
static void pal_scan_span(const PalScan *ps, const uint8_t *s, int32_t y, int32_t l, int32_t r, PresentRect *b)
{
    int32_t f = pal_scan_first(ps, s, l, r);
    if (f < 0) {
        return;
    }
    pal_scan_add(b, f, y, pal_scan_last(ps, s, f, r) + 1);
}

/* row y's changed columns (all within [a, b)) by the n regions prg: each region's into prb, those in no region into
 * prest (gdi_pal.c pr_row's rule, MODERN-44); n <= PAL_SCAN_REGIONS */
#define PAL_SCAN_REGIONS 12
static void pal_scan_row(const PalScan *ps, const uint8_t *s, int32_t y, int32_t a, int32_t b, const PresentRect *prg,
                         int n, PresentRect *prb, PresentRect *prest)
{
    int32_t il[PAL_SCAN_REGIONS];
    int32_t ir[PAL_SCAN_REGIONS];
    int32_t x = a;
    int ni = 0;
    int k;
    for (k = 0; k < n && k < PAL_SCAN_REGIONS; k++) {
        const PresentRect *g = &prg[k];
        int32_t l = g->l > a ? g->l : a;
        int32_t r = g->r < b ? g->r : b;
        int j;
        if (y < g->t || y >= g->b || l >= r) {
            continue;
        }
        pal_scan_span(ps, s, y, l, r, &prb[k]);
        for (j = ni++; j > 0 && il[j - 1] > l; j--) {
            il[j] = il[j - 1];
            ir[j] = ir[j - 1];
        }
        il[j] = l;
        ir[j] = r;
    }
    for (k = 0; k <= ni && x < b; k++) {
        int32_t e = k < ni ? il[k] : b;       /* the gap before interval k (or the row's end) */
        if (e > x) {
            pal_scan_span(ps, s, y, x, e, prest);
        }
        if (k < ni && ir[k] > x) {
            x = ir[k];
        }
    }
}

/* the w x h screen's pixels holding a changed entry: their bounding rectangle united into r (gdi_pal.c pal_rect's
 * rule: r is the dirty rectangle or empty on entry), and with n > 0 regions also by the regions (prb[0..n), prest,
 * which the caller cleared) */
static void pal_scan_screen(const PalScan *ps, const uint8_t *screen, int32_t w, int32_t h, const PresentRect *prg,
                            int n, PresentRect *r, PresentRect *prb, PresentRect *prest)
{
    int32_t y;
    if (!ps->any) {
        return;                               /* (no row holds a changed entry) */
    }
    for (y = 0; y < h; y++) {
        const uint8_t *s = screen + (size_t)y * (size_t)w;
        int32_t a = pal_scan_first(ps, s, 0, w);
        int32_t b;
        if (a < 0) {
            continue;
        }
        b = pal_scan_last(ps, s, a, w) + 1;
        pal_scan_add(r, a, y, b);
        if (n > 0) {
            pal_scan_row(ps, s, y, a, b, prg, n, prb, prest);
        }
    }
}

#endif /* CIV_W16_PAL_SCAN_H */
