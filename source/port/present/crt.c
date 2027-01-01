/*
 * crt.c - the "CRT scanlines" filter (crt.h; extension CRT, docs/ext-CRT-record.md; extension CRT2,
 * docs/ext-CRT2-record.md: no resampling, one scan weight per image row, table-driven).  The math follows DOSBox Pure
 * Unleashed's CRT fragment shader with the user's settings (crt.h has the formulas and the attribution); the code is
 * civ64's own.  Extension CRT3: the double-scanned modes' scanlines (present_crt_scanlines; docs/ext-WL4CRT3-record.md);
 * extension CRT4: double-scanned everywhere (docs/ext-CRT4-record.md); extension CRT5: the scanlines robust at every
 * output scale (present_crt_grid_rule; docs/ext-CRT5-record.md).
 * Portable C (DESIGN.md 1).
 */
#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "crt.h"
#include "host.h"

#define CRT_T 0.65                /* ScanlineThinness: 0.5 + 0.05 x "Normal gaps" (3) */
#define CRT_PI2 6.28318530717958

static int g_luts;
static uint16_t g_dec[256];       /* sRGB byte -> linear, 0..65535 */
static uint8_t g_enc[65536];      /* linear -> sRGB byte */
/* the factor (16.16) of a pixel at scan weight level / 255 whose brightest channel is the byte m: w * f(p) / p with
 * p = w * linear(m), the tonal curve's gain */
static uint32_t g_fac[PRESENT_CRT_LEVELS][256];

static double from_srgb(double c)
{
    return pow((c + 0.055) / 1.055, 2.4);
}

static double to_srgb(double c)
{
    return 1.055 * pow(c, 1.0 / 2.4) - 0.055;
}

static void luts(void)
{
    double mid_out = 0.18 / (1.5 - CRT_T);     /* the scanlines mode's tone mask is 1 */
    double mid_in = 0.18;                      /* pow(0.18, contrast 1) */
    double ty = (mid_out - mid_in) / ((1.0 - mid_in) * mid_out);
    double tz = (mid_in - mid_in * mid_out) / (mid_out - mid_in * mid_out);
    int i;
    int m;
    if (g_luts) {
        return;
    }
    for (i = 0; i < 256; i++) {
        double v = floor(from_srgb((double)i / 255.0) * 65535.0 + 0.5);
        g_dec[i] = (uint16_t)(v < 0.0 ? 0.0 : (v > 65535.0 ? 65535.0 : v));
    }
    for (i = 0; i < 65536; i++) {
        double v = floor(to_srgb((double)i / 65535.0) * 255.0 + 0.5);
        g_enc[i] = (uint8_t)(v < 0.0 ? 0.0 : (v > 255.0 ? 255.0 : v));
    }
    for (i = 0; i < PRESENT_CRT_LEVELS; i++) {
        double w = (double)i / (double)(PRESENT_CRT_LEVELS - 1);
        for (m = 0; m < 256; m++) {
            double p = w * (double)g_dec[m] / 65535.0;
            double g;
            p = p > 1.0 / (256.0 * 65536.0) ? p : 1.0 / (256.0 * 65536.0);
            g = w / (p * ty + tz);                 /* w * f(p) / p */
            g_fac[i][m] = (uint32_t)floor(g * 65536.0 + 0.5);
        }
    }
    g_luts = 1;
}

void present_crt_free(PresentCrt *c)
{
    if (c->lvl != NULL) {
        host_free(c->lvl);
    }
    memset(c, 0, sizeof *c);
}

static double scan(double x)
{
    return cos((x < 0.5 ? x : 0.5) * CRT_PI2) * 0.5 + 0.5;
}

/* the scan weight's level at distance a (0 .. 0.5 scanlines) from a scanline's centre */
static uint8_t level(double a)
{
    double w = scan(a * CRT_T) + scan((1.0 - a) * CRT_T);
    return (uint8_t)floor((w > 1.0 ? 1.0 : w) * (double)(PRESENT_CRT_LEVELS - 1) + 0.5);
}

int present_crt_grid_rule(int32_t sh, int32_t lines)
{
    int64_t s = sh;
    int64_t n = lines < 1 ? 1 : lines;
    /* the output rows per scanline P = sh / lines: kept at P >= 2.25 and 1.4 <= P < 1.75 */
    if (4 * s >= 9 * n || (5 * s >= 7 * n && 4 * s < 7 * n)) {
        return 0;
    }
    return 1;
}

void present_crt_set(PresentCrt *c, const PresentLayout *L, int32_t gw, int32_t gh)
{
    present_crt_set_period(c, L, gw, gh, L->sh);
}

void present_crt_set_period(PresentCrt *c, const PresentLayout *L, int32_t gw, int32_t gh, int32_t ph)
{
    int32_t e;
    present_crt_free(c);
    luts();
    c->L = *L;
    c->gw = gw < 1 ? 1 : gw;
    c->gh = gh < 1 ? 1 : gh;
    c->ph = ph < 1 ? L->sh : ph;                     /* extension CRT5b: the rows the scanlines are spaced over */
    c->grid = present_crt_grid_rule(c->ph, c->gh);   /* extension CRT5 */
    c->lvl = (uint8_t *)host_alloc((size_t)L->sh);
    for (e = 0; e < L->sh; e++) {
        double py = ((double)e + 0.5) * (double)c->gh / (double)c->ph;
        double a = fabs(py - (floor(py) + 0.5));   /* from its own source row's centre, 0 .. 0.5 */
        if (c->grid) {
            a = (e & 1) != 0 ? 0.5 : 0.0;          /* CRT5: a scanline every two output rows, its centre on even */
        }
        c->lvl[e] = level(a);
    }
    c->valid = 1;
}

int32_t present_crt_scanlines(int32_t rows)
{
    return 2 * rows;                              /* extension CRT4: double-scanned everywhere (CRT3: below 350 lines) */
}

int present_crt_level(const PresentCrt *c, int32_t e)
{
    return c->valid && e >= 0 && e < c->L.sh ? (int)c->lvl[e] : -1;
}

void present_crt_expand(const PresentCrt *c, const PresentRect *r, PresentRect *out)
{
    memset(out, 0, sizeof *out);
    if (!c->valid || present_rect_empty(r)) {
        return;
    }
    *out = *r;
    present_rect_clip(out, c->L.cw, c->L.ch);
}

void present_crt_apply(const PresentCrt *c, const uint32_t *src, uint32_t *dst, const PresentRect *r)
{
    const PresentLayout *L = &c->L;
    PresentRect o = *r;
    int32_t y;
    size_t cw = (size_t)L->cw;
    int32_t il;
    int32_t ir;
    if (!c->valid) {
        return;
    }
    present_rect_clip(&o, L->cw, L->ch);
    if (present_rect_empty(&o)) {
        return;
    }
    il = o.l > L->ox ? o.l : L->ox;                /* the image part of each row */
    ir = o.r < L->ox + L->sw ? o.r : L->ox + L->sw;
    for (y = o.t; y < o.b; y++) {
        int32_t e = y - L->oy;
        uint32_t *drow = dst + (size_t)y * cw;
        const uint32_t *srow = src + (size_t)y * cw;
        const uint32_t *fac;
        uint32_t last_in;
        uint32_t last_out;
        int32_t x;
        if (e < 0 || e >= L->sh || il >= ir) {
            memcpy(drow + o.l, srow + o.l, (size_t)(o.r - o.l) * sizeof(uint32_t));
            continue;
        }
        if (o.l < il) {
            memcpy(drow + o.l, srow + o.l, (size_t)(il - o.l) * sizeof(uint32_t));
        }
        if (ir < o.r) {
            memcpy(drow + ir, srow + ir, (size_t)(o.r - ir) * sizeof(uint32_t));
        }
        fac = g_fac[c->lvl[e]];
        last_in = srow[il] ^ 1u;                   /* differs from the first pixel */
        last_out = 0u;
        for (x = il; x < ir; x++) {
            uint32_t p = srow[x];
            if (p != last_in) {
                uint32_t rr = (p >> 16) & 0xFFu;
                uint32_t gg = (p >> 8) & 0xFFu;
                uint32_t bb = p & 0xFFu;
                uint32_t m = rr > gg ? rr : gg;
                uint32_t f;
                uint32_t v;
                m = m > bb ? m : bb;
                f = fac[m];
                v = (uint32_t)(((uint64_t)g_dec[rr] * f) >> 16);
                rr = g_enc[v > 65535u ? 65535u : v];
                v = (uint32_t)(((uint64_t)g_dec[gg] * f) >> 16);
                gg = g_enc[v > 65535u ? 65535u : v];
                v = (uint32_t)(((uint64_t)g_dec[bb] * f) >> 16);
                bb = g_enc[v > 65535u ? 65535u : v];
                last_in = p;
                last_out = (rr << 16) | (gg << 8) | bb;
            }
            drow[x] = last_out;
        }
    }
}
