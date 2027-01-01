/*
 * scale.c - host scaling of logical frames (scale.h; extension prompt 5.7), and the factors of the
 * host cursor and of a profile's own pointer (extensions UX1, UX1b).  Portable C (prompt 1).
 */
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "host.h"
#include "pspeed.h"                             /* MODERN-23: the speed log */
#include "scale.h"

/* floor(a / b) and ceil(a / b) for b > 0 */
static int64_t fdiv(int64_t a, int64_t b)
{
    int64_t q = a / b;
    if (a % b != 0 && a < 0) {
        q--;
    }
    return q;
}

static int64_t cdiv(int64_t a, int64_t b)
{
    return -fdiv(-a, b);
}

static int64_t iabs64(int64_t v)
{
    return v < 0 ? -v : v;
}

void present_layout_compute(PresentLayout *L, int32_t cw, int32_t ch, int32_t w, int32_t h,
                            int policy, int filter, int aspect)
{
    memset(L, 0, sizeof *L);
    L->cw = cw < 1 ? 1 : cw;
    L->ch = ch < 1 ? 1 : ch;
    L->w = w < 1 ? 1 : w;
    L->h = h < 1 ? 1 : h;
    L->an = 1;
    L->ad = 1;
    if (policy == PRESENT_ONE) {
        aspect = PRESENT_SQUARE;               /* experimental 1:1: one host pixel per logical pixel, square */
    }
    if (((aspect & PRESENT_ASPECT_4_3) != 0 && L->w == 320 && L->h == 200) || (aspect & PRESENT_ASPECT_PLAY) != 0) {
        L->an = 6;                             /* extension A43: the PLAY bit for a frame of any size */
        L->ad = 5;
    }
    L->policy = policy == PRESENT_FIT ? PRESENT_FIT : PRESENT_INTEGER;
    L->filter = filter == PRESENT_SHARP ? PRESENT_SHARP : PRESENT_NEAREST;
    if (L->policy == PRESENT_INTEGER && (L->cw < L->w || L->ch < L->h)) {
        /* no whole factor fits (a game screen larger than the client, FIDELITY F105): the
         * picture is scaled down to fit, with the current filter, rather than cut */
        L->policy = PRESENT_FIT;
    }
    if (policy == PRESENT_ONE && L->policy == PRESENT_INTEGER) {
        L->kx = 1;                             /* experimental 1:1 (scale.h PRESENT_ONE) */
        L->ky = 1;
    } else if (L->policy == PRESENT_INTEGER) {
        int32_t mx = L->cw / L->w;
        int32_t my = L->ch / L->h;
        mx = mx < 1 ? 1 : mx;
        my = my < 1 ? 1 : my;
        L->kx = mx < my ? mx : my;
        L->ky = L->kx;
        if (L->an != L->ad) {
            int32_t bx = 0;
            int32_t by = 0;
            int64_t be = 0;
            int32_t kx;
            int32_t ky;
            for (kx = 1; kx <= mx; kx++) {
                for (ky = 1; ky <= my; ky++) {
                    /* |ky/kx - an/ad| <= (an/ad) / 20, in integers */
                    int64_t e = iabs64((int64_t)ky * L->ad - (int64_t)kx * L->an);
                    if (e * PRESENT_ASPECT_TOLERANCE_DIV > (int64_t)kx * L->an) {
                        continue;
                    }
                    if (bx == 0 || (int64_t)kx * ky > (int64_t)bx * by ||
                        ((int64_t)kx * ky == (int64_t)bx * by && e * bx < be * kx)) {
                        bx = kx;
                        by = ky;
                        be = e;
                    }
                }
            }
            if (bx != 0) {
                L->kx = bx;
                L->ky = by;
            } else if ((aspect & PRESENT_ASPECT_PLAY) != 0) {
                /* extension A43: no whole 6/5 pair (the game screen at its usual scales): the gameplay keeps its
                 * 4:3 shape by fit, as a frame larger than the client does (F105) */
                L->policy = PRESENT_FIT;
                L->kx = 0;
                L->ky = 0;
            }
        }
    }
    if (L->policy == PRESENT_INTEGER) {
        L->sw = L->w * L->kx;
        L->sh = L->h * L->ky;
    } else {
        int64_t a = (int64_t)L->cw * L->h * L->an;
        int64_t b = (int64_t)L->ch * L->w * L->ad;
        if (a <= b) {
            L->sw = L->cw;
            L->sh = (int32_t)(a / ((int64_t)L->w * L->ad));
        } else {
            L->sh = L->ch;
            L->sw = (int32_t)(b / ((int64_t)L->h * L->an));
        }
    }
    L->sw = L->sw < 1 ? 1 : L->sw;
    L->sh = L->sh < 1 ? 1 : L->sh;
    L->ox = (int32_t)fdiv((int64_t)L->cw - L->sw, 2);
    L->oy = (int32_t)fdiv((int64_t)L->ch - L->sh, 2);
}

void present_layout_compute_k(PresentLayout *L, int32_t cw, int32_t ch, int32_t w, int32_t h, int filter, int32_t k)
{
    present_layout_compute(L, cw, ch, w, h, PRESENT_ONE, filter, PRESENT_SQUARE);
    if (L->policy != PRESENT_INTEGER) {
        return;                                /* larger than the client even at 1: fit */
    }
    while (k > 1 && ((int64_t)L->w * k > L->cw || (int64_t)L->h * k > L->ch)) {
        k--;                                   /* the largest factor up to k that fits */
    }
    k = k < 1 ? 1 : k;
    L->kx = k;
    L->ky = k;
    L->sw = L->w * k;
    L->sh = L->h * k;
    L->ox = (int32_t)fdiv((int64_t)L->cw - L->sw, 2);
    L->oy = (int32_t)fdiv((int64_t)L->ch - L->sh, 2);
}

int present_layout_equal(const PresentLayout *a, const PresentLayout *b)
{
    return a->cw == b->cw && a->ch == b->ch && a->w == b->w && a->h == b->h && a->an == b->an &&
           a->ad == b->ad && a->sw == b->sw && a->sh == b->sh && a->ox == b->ox &&
           a->oy == b->oy && a->kx == b->kx && a->ky == b->ky && a->policy == b->policy &&
           a->filter == b->filter && a->border == b->border;
}

static void taps_free(PresentTaps *t)
{
    if (t->off != NULL) {
        host_free(t->off);
    }
    if (t->idx != NULL) {
        host_free(t->idx);
    }
    if (t->wt != NULL) {
        host_free(t->wt);
    }
    memset(t, 0, sizeof *t);
}

void present_axis_taps(PresentTaps *t, int64_t num, int64_t den, int32_t first, int32_t n)
{
    present_axis_taps_at(t, num, den, first * num, n);
}

void present_axis_taps_at(PresentTaps *t, int64_t num, int64_t den, int64_t first, int32_t n)
{
    int32_t d;
    int64_t total = 0;
    int32_t k = 0;
    for (d = 0; d < n; d++) {
        int64_t lo = first + d * num;
        total += cdiv(lo + num, den) - fdiv(lo, den);
    }
    t->n = n;
    t->off = (int32_t *)host_alloc(((size_t)n + 1u) * sizeof(int32_t));
    t->idx = (int32_t *)host_alloc(((size_t)total + 1u) * sizeof(int32_t));
    t->wt = (uint32_t *)host_alloc(((size_t)total + 1u) * sizeof(uint32_t));
    for (d = 0; d < n; d++) {
        int64_t lo = first + d * num;           /* [lo, lo + num) in units of 1/den source */
        int64_t hi = lo + num;
        int64_t i;
        int32_t from = k;
        int32_t big = k;
        uint32_t sum = 0u;
        t->off[d] = k;
        for (i = fdiv(lo, den); i < cdiv(hi, den); i++) {
            int64_t a = i * den > lo ? i * den : lo;
            int64_t b = (i + 1) * den < hi ? (i + 1) * den : hi;
            if (b > a) {
                /* the overlap (b - a, of num in all) in 1/65536: rounded to nearest */
                t->idx[k] = (int32_t)i;
                t->wt[k] = (uint32_t)(((b - a) * PRESENT_SHARP_ONE + num / 2) / num);
                sum += t->wt[k];
                if (t->wt[k] > t->wt[big]) {
                    big = k;
                }
                k++;
            }
        }
        /* the weights of one destination sum to exactly 65536: the first largest takes the rest */
        if (k > from) {
            t->wt[big] = (uint32_t)((int64_t)t->wt[big] + (int64_t)PRESENT_SHARP_ONE - (int64_t)sum);
        }
    }
    t->off[n] = k;
}

void present_taps_free(PresentTaps *t)
{
    taps_free(t);
}

/* the area weights of one axis: n destinations over `src` sources */
static void taps_make(PresentTaps *t, int32_t n, int32_t src)
{
    present_axis_taps(t, src, n, 0, n);
}

void present_scaler_free(PresentScaler *s)
{
    if (s->col != NULL) {
        host_free(s->col);
    }
    if (s->row != NULL) {
        host_free(s->row);
    }
    if (s->acc != NULL) {
        host_free(s->acc);
    }
    if (s->pair != NULL) {
        host_free(s->pair);
    }
    if (s->pair_wt != NULL) {
        host_free(s->pair_wt);
    }
    if (s->line != NULL) {
        host_free(s->line);                    /* PERF-68 */
    }
    if (s->xinv != NULL) {
        host_free(s->xinv);                    /* PERF-68 (main2) */
    }
    if (s->yinv != NULL) {
        host_free(s->yinv);
    }
    if (s->runs != NULL) {
        host_free(s->runs);
    }
    taps_free(&s->tx);
    taps_free(&s->ty);
    memset(s, 0, sizeof *s);
}

void present_scaler_set(PresentScaler *s, const PresentLayout *L)
{
    int32_t i;
    if (s->valid && present_layout_equal(&s->L, L)) {
        return;
    }
    present_scaler_free(s);
    s->L = *L;
    s->valid = 1;
    s->line = (uint32_t *)host_alloc((size_t)(L->cw > 0 ? L->cw : 1) * sizeof(uint32_t));   /* PERF-68 */
    if (L->policy == PRESENT_INTEGER || L->filter == PRESENT_NEAREST) {
        /* PERF-68 (main2): present_scale_source's tables: the first image column (row) whose source is a or more,
         * ceil(a * sw / w) (integer: a * kx; the nearest filter's col[i] = floor(i * w / sw) is a or more from
         * there), and its runs */
        s->xinv = (int32_t *)host_alloc((size_t)(L->w + 1) * sizeof(int32_t));
        s->yinv = (int32_t *)host_alloc((size_t)(L->h + 1) * sizeof(int32_t));
        s->runs = (PresentSpan *)host_alloc((size_t)(L->w + 1) * sizeof(PresentSpan));
        if (s->xinv != NULL && s->yinv != NULL) {
            for (i = 0; i <= L->w; i++) {
                s->xinv[i] = L->ox + (int32_t)cdiv((int64_t)i * L->sw, L->w);
            }
            for (i = 0; i <= L->h; i++) {
                s->yinv[i] = L->oy + (int32_t)cdiv((int64_t)i * L->sh, L->h);
            }
        }
    }
    if (L->policy == PRESENT_INTEGER) {
        return;
    }
    if (L->filter == PRESENT_NEAREST) {
        s->col = (int32_t *)host_alloc((size_t)L->sw * sizeof(int32_t));
        s->row = (int32_t *)host_alloc((size_t)L->sh * sizeof(int32_t));
        for (i = 0; i < L->sw; i++) {
            s->col[i] = (int32_t)fdiv((int64_t)i * L->w, L->sw);
        }
        for (i = 0; i < L->sh; i++) {
            s->row[i] = (int32_t)fdiv((int64_t)i * L->h, L->sh);
        }
    } else {
        taps_make(&s->tx, L->sw, L->w);
        taps_make(&s->ty, L->sh, L->h);
        s->acc = (uint32_t *)host_alloc(3u * (size_t)L->w * sizeof(uint32_t));
        /* MODERN-17: at most two column taps everywhere (any enlargement): each column's pair, read without the
         * tap lists' indirection (the same sums, the same rounding) */
        for (i = 0; i < L->sw && s->tx.off[i + 1] - s->tx.off[i] >= 1 && s->tx.off[i + 1] - s->tx.off[i] <= 2;
             i++) {
        }
        if (i == L->sw) {
            s->pair = (int32_t *)host_alloc(2u * (size_t)L->sw * sizeof(int32_t));
            s->pair_wt = (uint32_t *)host_alloc((size_t)L->sw * sizeof(uint32_t));
            for (i = 0; i < L->sw; i++) {
                int32_t a0 = s->tx.off[i];
                int two = s->tx.off[i + 1] - a0 == 2;
                s->pair[2 * i] = s->tx.idx[a0];
                s->pair[2 * i + 1] = s->tx.idx[two ? a0 + 1 : a0];
                s->pair_wt[i] = two ? s->tx.wt[a0 + 1] : 0u;
            }
        }
    }
}

void present_host_rect(const PresentLayout *L, const PresentRect *r, PresentRect *out)
{
    PresentRect c = *r;
    present_rect_clip(&c, L->w, L->h);
    if (present_rect_empty(&c)) {
        memset(out, 0, sizeof *out);
        return;
    }
    if (L->policy == PRESENT_INTEGER) {
        out->l = L->ox + c.l * L->kx;
        out->r = L->ox + c.r * L->kx;
        out->t = L->oy + c.t * L->ky;
        out->b = L->oy + c.b * L->ky;
    } else {
        out->l = L->ox + (int32_t)fdiv((int64_t)c.l * L->sw, L->w);
        out->r = L->ox + (int32_t)cdiv((int64_t)c.r * L->sw, L->w);
        out->t = L->oy + (int32_t)fdiv((int64_t)c.t * L->sh, L->h);
        out->b = L->oy + (int32_t)cdiv((int64_t)c.b * L->sh, L->h);
    }
    /* within the image and the client */
    if (out->l < L->ox) {
        out->l = L->ox;
    }
    if (out->t < L->oy) {
        out->t = L->oy;
    }
    if (out->r > L->ox + L->sw) {
        out->r = L->ox + L->sw;
    }
    if (out->b > L->oy + L->sh) {
        out->b = L->oy + L->sh;
    }
    present_rect_clip(out, L->cw, L->ch);
    if (present_rect_empty(out)) {
        memset(out, 0, sizeof *out);
    }
}

void present_host_rect_inner(const PresentLayout *L, const PresentRect *r, PresentRect *out)
{
    PresentRect c = *r;
    present_rect_clip(&c, L->w, L->h);
    if (present_rect_empty(&c)) {
        memset(out, 0, sizeof *out);
        return;
    }
    if (L->policy == PRESENT_INTEGER) {
        out->l = L->ox + c.l * L->kx;
        out->r = L->ox + c.r * L->kx;
        out->t = L->oy + c.t * L->ky;
        out->b = L->oy + c.b * L->ky;
    } else if (L->filter == PRESENT_NEAREST) {
        /* image pixel x shows source floor(x * w / sw): those in [c.l, c.r) */
        out->l = L->ox + (int32_t)cdiv((int64_t)c.l * L->sw, L->w);
        out->r = L->ox + (int32_t)cdiv((int64_t)c.r * L->sw, L->w);
        out->t = L->oy + (int32_t)cdiv((int64_t)c.t * L->sh, L->h);
        out->b = L->oy + (int32_t)cdiv((int64_t)c.b * L->sh, L->h);
    } else {
        /* image pixel x covers [x * w / sw, (x + 1) * w / sw): wholly inside [c.l, c.r) */
        out->l = L->ox + (int32_t)cdiv((int64_t)c.l * L->sw, L->w);
        out->r = L->ox + (int32_t)fdiv((int64_t)c.r * L->sw, L->w);
        out->t = L->oy + (int32_t)cdiv((int64_t)c.t * L->sh, L->h);
        out->b = L->oy + (int32_t)fdiv((int64_t)c.b * L->sh, L->h);
    }
    if (out->l < L->ox) {
        out->l = L->ox;
    }
    if (out->t < L->oy) {
        out->t = L->oy;
    }
    if (out->r > L->ox + L->sw) {
        out->r = L->ox + L->sw;
    }
    if (out->b > L->oy + L->sh) {
        out->b = L->oy + L->sh;
    }
    present_rect_clip(out, L->cw, L->ch);
    if (present_rect_empty(out)) {
        memset(out, 0, sizeof *out);
    }
}

/* The sharp filter's image row iy, client columns [x0, x1), separably: first the row taps per
 * source column (acc: fy-weighted sums per channel, < 2^24), then the column taps (64-bit sums
 * < 2^40), rounded and shifted by 32 (scale.h).  MODERN-27: acc the caller's (3 x w; the scaler's,
 * or a thread's own: present_scale_rows) */
static void sharp_row(const PresentScaler *s, const uint32_t *src, uint32_t *d, int32_t iy,
                      int32_t x0, int32_t x1, uint32_t *acc)
{
    const PresentLayout *L = &s->L;
    const PresentTaps *tx = &s->tx;
    const PresentTaps *ty = &s->ty;
    int32_t b0 = ty->off[iy];
    int32_t b1 = ty->off[iy + 1];
    int32_t i0 = tx->idx[tx->off[x0 - L->ox]];
    int32_t i1 = tx->idx[tx->off[x1 - L->ox] - 1] + 1;
    uint32_t *ar = acc;
    uint32_t *ag = ar + L->w;
    uint32_t *ab = ag + L->w;
    const uint32_t *one = src + (size_t)ty->idx[b0] * (size_t)L->w;
    int32_t i;
    int32_t j;
    int32_t x;
    if (b1 - b0 == 1) {
        /* MODERN-17: one row tap (its weight is 2^16): acc would be 2^16 times the source, so the sum
         * (sum wx * 2^16 * c + 2^31) >> 32 is (sum wx * c + 2^15) >> 16, the same value from the row itself
         * (sums < 2^24); about two rows in three at Modern's 1.5 (1280 x 800 in 1920 x 1200) */
        if (s->pair != NULL) {
            const int32_t *pc = s->pair + 2 * (x0 - L->ox);
            const uint32_t *pw = s->pair_wt + (x0 - L->ox);
            for (x = x0; x < x1; x++, pc += 2, pw++) {
                uint64_t w1 = *pw;
                uint64_t w0 = (uint64_t)PRESENT_SHARP_ONE - w1;
                uint32_t p = one[pc[0]];
                uint32_t q = one[pc[1]];
                /* red and blue in one 64-bit sum, 32 bits apart (each lane below 2^24: no carry between) */
                uint64_t rb = w0 * (((uint64_t)(p & 0xFF0000u) << 16) | (p & 0xFFu)) +
                              w1 * (((uint64_t)(q & 0xFF0000u) << 16) | (q & 0xFFu)) + 0x0000800000008000u;
                uint32_t g = (uint32_t)w0 * ((p >> 8) & 0xFFu) + (uint32_t)w1 * ((q >> 8) & 0xFFu) + 0x8000u;
                d[x] = (uint32_t)(((rb >> 48) & 0xFFu) << 16) | ((g >> 16) << 8) | (uint32_t)((rb >> 16) & 0xFFu);
            }
            return;
        }
        for (x = x0; x < x1; x++) {
            int32_t a0 = tx->off[x - L->ox];
            int32_t a1 = tx->off[x - L->ox + 1];
            uint32_t r = 0u;
            uint32_t g = 0u;
            uint32_t b = 0u;
            if (a1 - a0 == 1) {
                d[x] = one[tx->idx[a0]] & 0x00FFFFFFu;
                continue;
            }
            for (i = a0; i < a1; i++) {
                uint32_t wx = tx->wt[i];
                uint32_t p = one[tx->idx[i]];
                r += wx * ((p >> 16) & 0xFFu);
                g += wx * ((p >> 8) & 0xFFu);
                b += wx * (p & 0xFFu);
            }
            d[x] = (((r + 0x8000u) >> 16) << 16) | (((g + 0x8000u) >> 16) << 8) | ((b + 0x8000u) >> 16);
        }
        return;
    }
    if (b1 - b0 == 2) {
        /* MODERN-17: two row taps in one pass (the same sums) */
        const uint32_t *l0 = one;
        const uint32_t *l1 = src + (size_t)ty->idx[b0 + 1] * (size_t)L->w;
        uint32_t w0 = ty->wt[b0];
        uint32_t w1 = ty->wt[b0 + 1];
        for (i = i0; i < i1; i++) {
            uint32_t p = l0[i];
            uint32_t q = l1[i];
            ar[i] = w0 * ((p >> 16) & 0xFFu) + w1 * ((q >> 16) & 0xFFu);
            ag[i] = w0 * ((p >> 8) & 0xFFu) + w1 * ((q >> 8) & 0xFFu);
            ab[i] = w0 * (p & 0xFFu) + w1 * (q & 0xFFu);
        }
    } else {
        for (i = i0; i < i1; i++) {
            ar[i] = 0u;
            ag[i] = 0u;
            ab[i] = 0u;
        }
        for (j = b0; j < b1; j++) {
            const uint32_t *line = src + (size_t)ty->idx[j] * (size_t)L->w;
            uint32_t wy = ty->wt[j];
            for (i = i0; i < i1; i++) {
                uint32_t p = line[i];
                ar[i] += wy * ((p >> 16) & 0xFFu);
                ag[i] += wy * ((p >> 8) & 0xFFu);
                ab[i] += wy * (p & 0xFFu);
            }
        }
    }
    if (s->pair != NULL) {
        const int32_t *pc = s->pair + 2 * (x0 - L->ox);
        const uint32_t *pw = s->pair_wt + (x0 - L->ox);
        for (x = x0; x < x1; x++, pc += 2, pw++) {
            uint64_t w1 = *pw;
            uint64_t w0 = (uint64_t)PRESENT_SHARP_ONE - w1;
            int32_t k0 = pc[0];
            int32_t k1 = pc[1];
            uint64_t r = (w0 * ar[k0] + w1 * ar[k1] + 0x80000000u) >> 32;
            uint64_t g = (w0 * ag[k0] + w1 * ag[k1] + 0x80000000u) >> 32;
            uint64_t b = (w0 * ab[k0] + w1 * ab[k1] + 0x80000000u) >> 32;
            d[x] = (uint32_t)((r << 16) | (g << 8) | b);
        }
        return;
    }
    for (x = x0; x < x1; x++) {
        int32_t a0 = tx->off[x - L->ox];
        int32_t a1 = tx->off[x - L->ox + 1];
        uint64_t r = 0u;
        uint64_t g = 0u;
        uint64_t b = 0u;
        if (a1 - a0 == 1) {
            /* one column tap (2^16): (2^16 * acc + 2^31) >> 32 is (acc + 2^15) >> 16 (MODERN-17) */
            int32_t k = tx->idx[a0];
            d[x] = (((ar[k] + 0x8000u) >> 16) << 16) | (((ag[k] + 0x8000u) >> 16) << 8) | ((ab[k] + 0x8000u) >> 16);
            continue;
        }
        for (i = a0; i < a1; i++) {
            uint64_t wx = tx->wt[i];
            int32_t k = tx->idx[i];
            r += wx * ar[k];
            g += wx * ag[k];
            b += wx * ab[k];
        }
        r = (r + 0x80000000u) >> 32;
        g = (g + 0x80000000u) >> 32;
        b = (b + 0x80000000u) >> 32;
        d[x] = (uint32_t)((r << 16) | (g << 8) | b);
    }
}

/* the image row iy, client columns [x0, x1), into d (the client row); acc: sharp_row's */
static void scale_row(const PresentScaler *s, const uint32_t *src, uint32_t *d, int32_t iy,
                      int32_t x0, int32_t x1, uint32_t *acc)
{
    const PresentLayout *L = &s->L;
    int32_t x;
    if (L->policy == PRESENT_INTEGER && L->kx == 1) {
        /* PERF-67: one screen pixel a source pixel (1:1, the gameplay's original pixel density): the row's run copied
         * (the loop below's pixels, without its phase) */
        const uint32_t *line = src + (size_t)(iy / L->ky) * (size_t)L->w + (x0 - L->ox);
        uint32_t *o = d + x0;
        int32_t n = x1 - x0;
        for (x = 0; x < n; x++) {
            o[x] = line[x] & 0x00FFFFFFu;
        }
    } else if (L->policy == PRESENT_INTEGER) {
        /* each source pixel kx times, from the phase of x0 */
        const uint32_t *line = src + (size_t)(iy / L->ky) * (size_t)L->w;
        int32_t sx = (x0 - L->ox) / L->kx;
        int32_t ph = (x0 - L->ox) % L->kx;
        uint32_t p = line[sx] & 0x00FFFFFFu;
        for (x = x0; x < x1; x++) {
            d[x] = p;
            if (++ph == L->kx) {
                ph = 0;
                sx++;
                if (x + 1 < x1) {
                    p = line[sx] & 0x00FFFFFFu;
                }
            }
        }
    } else if (L->filter == PRESENT_NEAREST) {
        const uint32_t *line = src + (size_t)s->row[iy] * (size_t)L->w;
        for (x = x0; x < x1; x++) {
            d[x] = line[s->col[x - L->ox]] & 0x00FFFFFFu;
        }
    } else {
        sharp_row(s, src, d, iy, x0, x1, acc);
    }
}

/* 1 when image rows a and b show the same source content (the row may be copied) */
static int same_row(const PresentScaler *s, int32_t a, int32_t b)
{
    const PresentLayout *L = &s->L;
    if (L->policy == PRESENT_INTEGER) {
        return a / L->ky == b / L->ky;
    }
    if (L->filter == PRESENT_NEAREST) {
        return s->row[a] == s->row[b];
    }
    {
        int32_t a0 = s->ty.off[a];
        int32_t b0 = s->ty.off[b];
        int32_t n = s->ty.off[a + 1] - a0;
        int32_t k;
        if (n != s->ty.off[b + 1] - b0) {
            return 0;
        }
        for (k = 0; k < n; k++) {
            if (s->ty.idx[a0 + k] != s->ty.idx[b0 + k] || s->ty.wt[a0 + k] != s->ty.wt[b0 + k]) {
                return 0;
            }
        }
        return 1;
    }
}

static void border_fill(uint32_t *d, size_t n, uint32_t c)
{
    size_t i;
    if (c == 0u) {
        memset(d, 0, n * sizeof(uint32_t));
        return;
    }
    for (i = 0; i < n; i++) {
        d[i] = c;
    }
}

static void scale_body(const PresentScaler *s, const uint32_t *src, uint32_t *dst, const PresentRect *damage,
                       PresentRect *out);

/* MODERN-27 (scale.h) */
void present_scale_rows(const PresentScaler *s, const uint32_t *src, uint32_t *dst, int32_t l, int32_t r,
                        int32_t y0, int32_t y1, uint32_t *acc)
{
    const PresentLayout *L = &s->L;
    int32_t y;
    if (!s->valid || l >= r) {
        return;
    }
    for (y = y0; y < y1; y++) {
        uint32_t *d = dst + (size_t)y * (size_t)L->cw;
        int32_t iy = y - L->oy;
        if (y > y0 && same_row(s, iy, iy - 1)) {
            memcpy(d + l, d - L->cw + l, (size_t)(r - l) * sizeof(uint32_t));
        } else {
            scale_row(s, src, d, iy, l, r, acc != NULL ? acc : s->acc);
        }
    }
}

void present_scale(const PresentScaler *s, const uint32_t *src, uint32_t *dst,
                   const PresentRect *damage, PresentRect *out)
{
    uint64_t psp0 = pspeed_on ? host_now_us() : 0u;   /* MODERN-23: the speed log */
    scale_body(s, src, dst, damage, out);
    pspeed_add(PSP_SCALE, psp0);
}

/* ---- PERF-68 (begin): the scale that writes only what differs (scale.h present_scale_changed) ----
 * A palette step's damage is the whole map with under 2 % of its pixels changed, a blink's the box around the unit and
 * its World Map dot: the rows are scaled into one line (in the cache) and compared with the picture the destination
 * holds, CHG_CHUNK pixels at a time; a chunk that differs is compared again in pieces of CHG_PIECE pixels and the
 * pieces that differ are written and noted.  With one screen pixel a source pixel (1:1) the source row itself is
 * compared, without the line.  The compares are in line (a memcmp call a chunk cost a tenth more).  Rows that mostly
 * differ (a scroll, a new screen, the part of the map being drawn again) are seen at the end of CHG_ROWS rows: the
 * rows left are scaled straight into the destination, as present_scale does, and the region is the rectangle whole.
 * Measured (a scratch benchmark, Apple M4, 2560 x 1560 at 1:1, a palette step's 2,044 runs): 0.37 ms against
 * present_scale's 0.30 to 0.34; chunks of 32 or 128 and pieces of 4 or 16 pixels were within 5 % of 64 and 8, pieces
 * of 16 with 1.8 times the pixels noted */
#define CHG_CHUNK 64
#define CHG_PIECE 8
#define CHG_ROWS 16

/* 1 when the n pixels a are the pixels b (a piece: a few words, compared in line) */
static int same_pixels(const uint32_t *a, const uint32_t *b, int32_t n)
{
    uint32_t acc = 0u;
    int32_t i;
    for (i = 0; i < n; i++) {
        acc |= a[i] ^ b[i];
    }
    return acc == 0u;
}

/* 1 when the n source pixels a, as the scaler writes them (the X byte cleared), are the destination's d */
static int same_as_source(const uint32_t *a, const uint32_t *d, int32_t n)
{
    uint32_t acc = 0u;
    int32_t i;
    for (i = 0; i < n; i++) {
        acc |= (a[i] & 0x00FFFFFFu) ^ d[i];
    }
    return acc == 0u;
}

/* the line's columns [l, r) against the destination's row d (client row y): the pieces that differ written into d
 * and noted in g; the pixels written */
static int32_t changed_run(const uint32_t *line, uint32_t *d, int32_t l, int32_t r, int32_t y, PresentRegion *g)
{
    int32_t x = l;
    int32_t wrote = 0;
    while (x < r) {
        int32_t e = r - x > CHG_CHUNK ? x + CHG_CHUNK : r;
        if (!same_pixels(line + x, d + x, e - x)) {
            int32_t p = x;
            int32_t run = -1;                  /* the first of the differing pieces in a row (-1: none open) */
            while (p < e) {
                int32_t q = e - p > CHG_PIECE ? p + CHG_PIECE : e;
                if (!same_pixels(line + p, d + p, q - p)) {
                    memcpy(d + p, line + p, (size_t)(q - p) * sizeof(uint32_t));
                    wrote += q - p;
                    if (run < 0) {
                        run = p;
                    }
                } else if (run >= 0) {
                    present_region_span(g, y, run, p);
                    run = -1;
                }
                p = q;
            }
            if (run >= 0) {
                present_region_span(g, y, run, e);   /* (the next chunk's first piece joins it in the builder) */
            }
        }
        x = e;
    }
    return wrote;
}

/* changed_run for one screen pixel a source pixel (scale_row's first case), without the line: a holds the source
 * pixels of client columns l onwards (a[x - l]: column x's); the source row's chunks and pieces against the
 * destination's, the pieces that differ written as scale_row writes them */
static int32_t changed_run_one(const uint32_t *a, uint32_t *d, int32_t l, int32_t r, int32_t y, PresentRegion *g)
{
    int32_t x = l;
    int32_t wrote = 0;
    while (x < r) {
        int32_t e = r - x > CHG_CHUNK ? x + CHG_CHUNK : r;
        if (!same_as_source(a + (x - l), d + x, e - x)) {
            int32_t p = x;
            int32_t run = -1;
            while (p < e) {
                int32_t q = e - p > CHG_PIECE ? p + CHG_PIECE : e;
                if (!same_as_source(a + (p - l), d + p, q - p)) {
                    int32_t i;
                    for (i = p; i < q; i++) {
                        d[i] = a[i - l] & 0x00FFFFFFu;
                    }
                    wrote += q - p;
                    if (run < 0) {
                        run = p;
                    }
                } else if (run >= 0) {
                    present_region_span(g, y, run, p);
                    run = -1;
                }
                p = q;
            }
            if (run >= 0) {
                present_region_span(g, y, run, e);
            }
        }
        x = e;
    }
    return wrote;
}

void present_scale_changed(const PresentScaler *s, const uint32_t *src, uint32_t *dst, const PresentRect *damage,
                           const PresentRegion *within, PresentRegion *changed, PresentRect *out)
{
    uint64_t psp0 = pspeed_on ? host_now_us() : 0u;   /* the speed log's scale= (present_scale's) */
    const PresentLayout *L = &s->L;
    PresentRect hr;
    int64_t seen = 0;                          /* the pixels looked at and written in the CHG_ROWS rows under way */
    int64_t wrote = 0;
    int32_t y;
    int one;
    memset(&hr, 0, sizeof hr);
    if (!s->valid) {
        *out = hr;
        present_region_whole(changed, &hr);
        return;
    }
    present_host_rect(L, damage, &hr);
    *out = hr;                                 /* (the region's box is the rectangle whole: never trimmed) */
    if (within != NULL && !within->rows) {
        within = NULL;
    }
    one = L->policy == PRESENT_INTEGER && L->kx == 1;
    present_region_begin(changed, &hr);
    for (y = hr.t; y < hr.b && !present_rect_empty(&hr); y++) {
        uint32_t *d = dst + (size_t)y * (size_t)L->cw;
        int32_t iy = y - L->oy;
        if (within != NULL) {
            /* the candidates only: each of the row's spans scaled by itself */
            const PresentSpan *sp = NULL;
            PresentSpan whole;
            int32_t n = present_region_row(within, y, &sp, &whole);
            int32_t i;
            for (i = 0; i < n; i++) {
                int32_t a = sp[i].l > hr.l ? sp[i].l : hr.l;
                int32_t b = sp[i].r < hr.r ? sp[i].r : hr.r;
                if (a < b) {
                    scale_row(s, src, s->line, iy, a, b, s->acc);
                    (void)changed_run(s->line, d, a, b, y, changed);
                }
            }
            continue;
        }
        if (one) {
            /* (scale_row's line: the source row of image row iy, from the pixel of client column hr.l) */
            const uint32_t *a = src + (size_t)(iy / L->ky) * (size_t)L->w + (hr.l - L->ox);
            wrote += changed_run_one(a, d, hr.l, hr.r, y, changed);
        } else {
            if (y == hr.t || !same_row(s, iy, iy - 1)) {
                scale_row(s, src, s->line, iy, hr.l, hr.r, s->acc);   /* (else the line holds this row's pixels) */
            }
            wrote += changed_run(s->line, d, hr.l, hr.r, y, changed);
        }
        seen += hr.r - hr.l;
        if ((y - hr.t + 1) % CHG_ROWS == 0) {
            if (wrote * 2 > seen) {
                /* these rows mostly changed: the rows left straight into the destination; the region the rectangle
                 * whole */
                present_scale_rows(s, src, dst, hr.l, hr.r, y + 1, hr.b, s->acc);
                present_region_whole(changed, &hr);
                pspeed_add(PSP_SCALE, psp0);
                return;
            }
            seen = 0;
            wrote = 0;
        }
    }
    present_region_end(changed);
    pspeed_add(PSP_SCALE, psp0);
}

/* ---- PERF-68 (main2, begin): the scale compared at the frame's resolution (scale.h present_scale_source) ----
 * At whole factors k the frame has k^2 fewer pixels than its picture: a palette step's map box compared against the
 * frame shown (shadow) rather than against the client pixels costs a k^2-th of the reads, and the pieces that differ
 * are scaled straight into the destination (a frame pixel that changed changes every client pixel of its block: there
 * is nothing to compare there).  Runs of differing pieces closer than SRC_JOIN frame pixels are one run (its pixels
 * between scaled again: the same values) */
#define SRC_JOIN 8

int present_scale_by_source(const PresentScaler *s)
{
    const PresentLayout *L = &s->L;
    return s->valid && s->xinv != NULL && s->yinv != NULL && s->runs != NULL &&
           !(L->policy == PRESENT_INTEGER && L->kx == 1 && L->ky == 1);
}

/* the pieces of [l, r) where the frame row a differs from the shadow's row sh: copied into sh and added to the runs
 * (n so far; a run within SRC_JOIN of the last joins it); the new count */
static int32_t src_runs(const uint32_t *a, uint32_t *sh, int32_t l, int32_t r, PresentSpan *runs, int32_t n)
{
    int32_t x = l;
    while (x < r) {
        int32_t e = r - x > CHG_CHUNK ? x + CHG_CHUNK : r;
        if (!same_pixels(a + x, sh + x, e - x)) {
            int32_t p = x;
            while (p < e) {
                int32_t q = e - p > CHG_PIECE ? p + CHG_PIECE : e;
                if (!same_pixels(a + p, sh + p, q - p)) {
                    memcpy(sh + p, a + p, (size_t)(q - p) * sizeof(uint32_t));
                    if (n > 0 && p - runs[n - 1].r <= SRC_JOIN) {
                        runs[n - 1].r = q;
                    } else {
                        runs[n].l = p;
                        runs[n].r = q;
                        n++;
                    }
                }
                p = q;
            }
        }
        x = e;
    }
    return n;
}

void present_scale_source(const PresentScaler *s, const uint32_t *src, uint32_t *shadow, uint32_t *dst,
                          const PresentRect *damage, const PresentRegion *within, PresentRegion *changed,
                          PresentRect *out)
{
    uint64_t psp0;
    const PresentLayout *L = &s->L;
    PresentRect hr;
    PresentRect c;
    int32_t y;
    if (!present_scale_by_source(s) || shadow == NULL) {
        present_scale_changed(s, src, dst, damage, NULL, changed, out);
        return;
    }
    psp0 = pspeed_on ? host_now_us() : 0u;    /* the speed log's scale= (present_scale's) */
    present_host_rect(L, damage, &hr);
    *out = hr;
    present_region_begin(changed, &hr);
    c = *damage;
    present_rect_clip(&c, L->w, L->h);
    if (within != NULL && !within->rows) {
        within = NULL;
    }
    for (y = c.t; y < c.b && !present_rect_empty(&hr); y++) {
        const uint32_t *a = src + (size_t)y * (size_t)L->w;
        uint32_t *sh = shadow + (size_t)y * (size_t)L->w;
        int32_t y0 = s->yinv[y] > hr.t ? s->yinv[y] : hr.t;
        int32_t y1 = s->yinv[y + 1] < hr.b ? s->yinv[y + 1] : hr.b;
        int32_t n = 0;
        int32_t yy;
        int32_t i;
        if (within != NULL) {
            const PresentSpan *sp = NULL;
            PresentSpan one;
            int32_t ns = present_region_row(within, y, &sp, &one);
            for (i = 0; i < ns; i++) {
                int32_t l = sp[i].l > c.l ? sp[i].l : c.l;
                int32_t r = sp[i].r < c.r ? sp[i].r : c.r;
                if (l < r) {
                    n = src_runs(a, sh, l, r, s->runs, n);
                }
            }
        } else {
            n = src_runs(a, sh, c.l, c.r, s->runs, n);
        }
        if (n == 0 || y0 >= y1) {
            continue;                          /* (a frame row no image row shows: its pieces copied all the same) */
        }
        for (yy = y0; yy < y1; yy++) {
            uint32_t *d = dst + (size_t)yy * (size_t)L->cw;
            for (i = 0; i < n; i++) {
                int32_t l = s->xinv[s->runs[i].l] > hr.l ? s->xinv[s->runs[i].l] : hr.l;
                int32_t r = s->xinv[s->runs[i].r] < hr.r ? s->xinv[s->runs[i].r] : hr.r;
                if (l >= r) {
                    continue;
                }
                if (yy == y0) {
                    scale_row(s, src, d, yy - L->oy, l, r, s->acc);
                } else {
                    memcpy(d + l, d - L->cw + l, (size_t)(r - l) * sizeof(uint32_t));   /* (the same frame row) */
                }
                present_region_span(changed, yy, l, r);
            }
        }
    }
    present_region_end(changed);
    pspeed_add(PSP_SCALE, psp0);
}
/* ---- PERF-68 (main2, end) ---- */
/* ---- PERF-68 (end) ---- */

static void scale_body(const PresentScaler *s, const uint32_t *src, uint32_t *dst, const PresentRect *damage,
                       PresentRect *out)
{
    const PresentLayout *L = &s->L;
    PresentRect hr;
    int32_t y;
    if (!s->valid) {
        if (out != NULL) {
            memset(out, 0, sizeof *out);
        }
        return;
    }
    if (damage == NULL) {
        PresentRect all;
        all.l = 0;
        all.t = 0;
        all.r = L->w;
        all.b = L->h;
        /* the borders (black, or the layout's colour): the client outside the image */
        present_host_rect(L, &all, &hr);
        for (y = 0; y < L->ch; y++) {
            uint32_t *d = dst + (size_t)y * (size_t)L->cw;
            if (y < hr.t || y >= hr.b || present_rect_empty(&hr)) {
                border_fill(d, (size_t)L->cw, L->border);
            } else {
                border_fill(d, (size_t)hr.l, L->border);
                border_fill(d + hr.r, (size_t)(L->cw - hr.r), L->border);
            }
        }
    } else {
        present_host_rect(L, damage, &hr);
    }
    if (!present_rect_empty(&hr)) {
        for (y = hr.t; y < hr.b; y++) {
            uint32_t *d = dst + (size_t)y * (size_t)L->cw;
            int32_t iy = y - L->oy;
            if (y > hr.t && same_row(s, iy, iy - 1)) {
                memcpy(d + hr.l, d - L->cw + hr.l, (size_t)(hr.r - hr.l) * sizeof(uint32_t));
            } else {
                scale_row(s, src, d, iy, hr.l, hr.r, s->acc);
            }
        }
    }
    if (out != NULL) {
        if (damage == NULL) {
            out->l = 0;
            out->t = 0;
            out->r = L->cw;
            out->b = L->ch;
        } else {
            *out = hr;
        }
    }
}

int present_map_point(const PresentLayout *L, int32_t hx, int32_t hy, int32_t *lx, int32_t *ly)
{
    int64_t x = fdiv(((int64_t)hx - L->ox) * L->w, L->sw);
    int64_t y = fdiv(((int64_t)hy - L->oy) * L->h, L->sh);
    int inside = x >= 0 && x < L->w && y >= 0 && y < L->h;
    x = x < 0 ? 0 : (x >= L->w ? L->w - 1 : x);
    y = y < 0 ? 0 : (y >= L->h ? L->h - 1 : y);
    *lx = (int32_t)x;
    *ly = (int32_t)y;
    return inside;
}

/* ---- the cursor's and the pointer's factors (extension 5.7 "Cursor"; extensions UX1, UX1b) ------ */
static int clamp_factor(int64_t k)
{
    return k < 1 ? 1 : (k > 16 ? 16 : (int)k);
}

/* the whole number nearest to num / den (num >= 0, den > 0); a half goes to the side of `toward` */
static int64_t nearest_toward(int64_t num, int64_t den, int64_t toward)
{
    int64_t q = num / den;
    int64_t r2 = 2 * (num - q * den);
    if (r2 > den || (r2 == den && q < toward)) {
        q++;
    }
    return q;
}

void present_cursor_factors_of(const PresentLayout *L, int *kx, int *ky)
{
    int64_t x = 1;
    int64_t y = 1;
    if (L != NULL && L->w > 0 && L->h > 0) {
        x = (2 * (int64_t)L->sw + L->w) / (2 * (int64_t)L->w);
        y = (2 * (int64_t)L->sh + L->h) / (2 * (int64_t)L->h);
    }
    *kx = clamp_factor(x);
    *ky = clamp_factor(y);
}

void present_pointer_factors_of(const PresentLayout *v, const PresentLayout *w, int *kx, int *ky)
{
    int wx;
    int wy;
    int ux;
    int uy;
    int bx;
    int by;
    present_cursor_factors_of(w, &wx, &wy);
    *kx = wx;
    *ky = wy;
    if (v == NULL || v->w <= 0 || v->h <= 0 || v->sw <= 0 || v->sh <= 0) {
        return;
    }
    /* UX1: the Windows cursor's factors, the vertical one at the visible image's pixel aspect,
     * kyW x (sh / h) / (sw / w) (an exact 1 makes it kyW) */
    ux = wx;
    uy = clamp_factor(nearest_toward((int64_t)wy * v->sh * v->w, (int64_t)v->h * v->sw, wy));
    /* before UX1: the 1x image of the 320x200 frame at that frame's own cursor factors, the 2x image
     * of the A frame (the Windows layout) at the Windows cursor's factors */
    if (v->w == 320 && v->h == 200) {
        present_cursor_factors_of(v, &bx, &by);
    } else {
        bx = 2 * wx;
        by = 2 * wy;
    }
    /* UX1b: their mean, a half up */
    *kx = clamp_factor(((int64_t)bx + ux + 1) / 2);
    *ky = clamp_factor(((int64_t)by + uy + 1) / 2);
}
