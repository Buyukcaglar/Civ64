/*
 * frame.c - logical frames (frame.h; extension prompt 5.3).  Portable C (prompt 1).
 */
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "host.h"
#include "frame.h"

int present_rect_empty(const PresentRect *r)
{
    return r->r <= r->l || r->b <= r->t;
}

void present_rect_union(PresentRect *r, const PresentRect *a)
{
    if (present_rect_empty(a)) {
        return;
    }
    if (present_rect_empty(r)) {
        *r = *a;
        return;
    }
    if (a->l < r->l) {
        r->l = a->l;
    }
    if (a->t < r->t) {
        r->t = a->t;
    }
    if (a->r > r->r) {
        r->r = a->r;
    }
    if (a->b > r->b) {
        r->b = a->b;
    }
}

void present_rect_clip(PresentRect *r, int32_t w, int32_t h)
{
    if (r->l < 0) {
        r->l = 0;
    }
    if (r->t < 0) {
        r->t = 0;
    }
    if (r->r > w) {
        r->r = w;
    }
    if (r->b > h) {
        r->b = h;
    }
}

static int cmp_i32(const void *x, const void *y)
{
    int32_t a = *(const int32_t *)x, b = *(const int32_t *)y;
    return a < b ? -1 : a > b ? 1 : 0;
}

/* (l, r) pairs by l */
static int cmp_span(const void *x, const void *y)
{
    return cmp_i32(x, y);
}

static void grow(PresentRect *u, int32_t l, int32_t t, int32_t r, int32_t b)
{
    PresentRect g;
    g.l = l;
    g.t = t;
    g.r = r;
    g.b = b;
    present_rect_union(u, &g);
}

int present_rect_uncovered(const PresentRect *a, const PresentRect *cov, int32_t n, PresentRect *u)
{
    int32_t *ys;
    int32_t *sp;
    int32_t ny = 0;
    int32_t j, k;
    memset(u, 0, sizeof *u);
    if (present_rect_empty(a)) {
        return 1;
    }
    if (n < 0) {
        n = 0;
    }
    ys = (int32_t *)host_alloc(sizeof(int32_t) * (2u * (size_t)n + 2u));
    sp = (int32_t *)host_alloc(sizeof(int32_t) * (2u * (size_t)n + 2u));
    if (ys == NULL || sp == NULL) {
        host_free(ys);
        host_free(sp);
        *u = *a;
        return 0;
    }
    /* the rows where a rectangle meeting a begins or ends: between two of them each rectangle holds whole columns */
    ys[ny++] = a->t;
    ys[ny++] = a->b;
    for (k = 0; k < n; k++) {
        const PresentRect *c = &cov[k];
        if (present_rect_empty(c) || c->r <= a->l || c->l >= a->r || c->b <= a->t || c->t >= a->b) {
            continue;
        }
        if (c->t > a->t) {
            ys[ny++] = c->t;
        }
        if (c->b < a->b) {
            ys[ny++] = c->b;
        }
    }
    qsort(ys, (size_t)ny, sizeof *ys, cmp_i32);
    for (j = 0; j + 1 < ny; j++) {
        int32_t y0 = ys[j], y1 = ys[j + 1], ns = 0, x;
        if (y1 <= y0) {
            continue;
        }
        for (k = 0; k < n; k++) {
            const PresentRect *c = &cov[k];
            if (present_rect_empty(c) || c->t > y0 || c->b < y1 || c->r <= a->l || c->l >= a->r) {
                continue;
            }
            sp[2 * ns] = c->l > a->l ? c->l : a->l;
            sp[2 * ns + 1] = c->r < a->r ? c->r : a->r;
            ns++;
        }
        qsort(sp, (size_t)ns, 2u * sizeof *sp, cmp_span);
        x = a->l;
        for (k = 0; k < ns && x < a->r; k++) {
            if (sp[2 * k] > x) {
                grow(u, x, y0, sp[2 * k], y1);     /* a gap between the spans */
            }
            if (sp[2 * k + 1] > x) {
                x = sp[2 * k + 1];
            }
        }
        if (x < a->r) {
            grow(u, x, y0, a->r, y1);
        }
    }
    host_free(ys);
    host_free(sp);
    return 1;
}

/* ---- PERF-68 (begin): the region (frame.h) ---- */
void present_region_free(PresentRegion *g)
{
    if (g->row != NULL) {
        host_free(g->row);
    }
    if (g->sp != NULL) {
        host_free(g->sp);
    }
    memset(g, 0, sizeof *g);
}

void present_region_whole(PresentRegion *g, const PresentRect *box)
{
    g->box = *box;
    g->rows = 0;
    g->over = 0;
    g->n = 0;
    g->at = 0;
}

/* the box's rows (0 for an empty box) */
static int32_t region_h(const PresentRegion *g)
{
    return present_rect_empty(&g->box) ? 0 : g->box.b - g->box.t;
}

/* room for `rows` row offsets and `spans` spans, what is there kept (grow: allocate, copy, free) */
static void region_room(PresentRegion *g, int32_t rows, int32_t spans)
{
    if (rows > g->rcap) {
        int32_t *p = (int32_t *)host_alloc((size_t)rows * sizeof(int32_t));
        if (g->row != NULL) {
            memcpy(p, g->row, (size_t)g->rcap * sizeof(int32_t));
            host_free(g->row);
        }
        g->row = p;
        g->rcap = rows;
    }
    if (spans > g->cap) {
        int32_t c = g->cap < 256 ? 256 : g->cap;
        PresentSpan *p;
        while (c < spans) {
            c *= 2;
        }
        p = (PresentSpan *)host_alloc((size_t)c * sizeof(PresentSpan));
        if (g->sp != NULL) {
            memcpy(p, g->sp, (size_t)g->cap * sizeof(PresentSpan));
            host_free(g->sp);
        }
        g->sp = p;
        g->cap = c;
    }
}

void present_region_begin(PresentRegion *g, const PresentRect *box)
{
    g->box = *box;
    g->rows = 1;
    g->over = 0;
    g->n = 0;
    g->at = 0;
    region_room(g, region_h(g) + 1, 1);    /* (sp never NULL once begun) */
}

void present_region_span(PresentRegion *g, int32_t y, int32_t l, int32_t r)
{
    int32_t k;
    if (!g->rows || g->over || y < g->box.t || y >= g->box.b) {
        return;
    }
    if (l < g->box.l) {
        l = g->box.l;
    }
    if (r > g->box.r) {
        r = g->box.r;
    }
    if (l >= r) {
        return;
    }
    k = y - g->box.t;
    if (k + 1 < g->at) {
        g->over = 1;                           /* (a row before the last one begun: not the builder's order) */
        return;
    }
    while (g->at <= k) {
        g->row[g->at++] = g->n;                /* the rows skipped hold no span; row k begins here */
    }
    if (g->n > g->row[k]) {
        PresentSpan *q = &g->sp[g->n - 1];
        if (l < q->l) {
            g->over = 1;                       /* (not ascending) */
            return;
        }
        if (l <= q->r) {
            if (r > q->r) {
                q->r = r;                      /* touches or overlaps the row's last: joined */
            }
            return;
        }
    }
    if (g->n >= PRESENT_REGION_SPANS) {
        g->over = 1;
        return;
    }
    region_room(g, 0, g->n + 1);
    g->sp[g->n].l = l;
    g->sp[g->n].r = r;
    g->n++;
}

void present_region_end(PresentRegion *g)
{
    int32_t h = region_h(g);
    if (!g->rows) {
        return;
    }
    if (g->over) {
        present_region_whole(g, &g->box);
        return;
    }
    while (g->at <= h) {
        g->row[g->at++] = g->n;
    }
}

void present_region_copy(PresentRegion *g, const PresentRegion *a)
{
    int32_t h;
    if (g == a) {
        return;
    }
    if (!a->rows) {
        present_region_whole(g, &a->box);
        return;
    }
    g->box = a->box;
    g->rows = 1;
    g->over = 0;
    g->n = 0;                                  /* (nothing of g's own to keep in the room made) */
    h = region_h(g);
    region_room(g, h + 1, a->n > 0 ? a->n : 1);
    memcpy(g->row, a->row, (size_t)(h + 1) * sizeof(int32_t));
    if (a->n > 0) {
        memcpy(g->sp, a->sp, (size_t)a->n * sizeof(PresentSpan));
    }
    g->n = a->n;
    g->at = h + 1;
}

int32_t present_region_row(const PresentRegion *g, int32_t y, const PresentSpan **sp, PresentSpan *one)
{
    int32_t k;
    if (present_rect_empty(&g->box) || y < g->box.t || y >= g->box.b) {
        return 0;
    }
    if (!g->rows) {
        one->l = g->box.l;
        one->r = g->box.r;
        *sp = one;
        return 1;
    }
    k = y - g->box.t;
    *sp = g->sp + g->row[k];
    return g->row[k + 1] - g->row[k];
}

int64_t present_region_area(const PresentRegion *g)
{
    int64_t a = 0;
    int32_t i;
    if (present_rect_empty(&g->box)) {
        return 0;
    }
    if (!g->rows) {
        return (int64_t)(g->box.r - g->box.l) * (int64_t)(g->box.b - g->box.t);
    }
    for (i = 0; i < g->n; i++) {
        a += g->sp[i].r - g->sp[i].l;
    }
    return a;
}
/* ---- PERF-68 (end of the region) ---- */

/* ---- PERF-68 (step 2, begin): lists of rectangles (frame.h) ---- */
static int64_t rect_area(const PresentRect *r)
{
    return present_rect_empty(r) ? 0 : ((int64_t)r->r - r->l) * ((int64_t)r->b - r->t);
}

int present_parts_add(PresentRect *l, int n, int max, const PresentRect *r)
{
    int64_t least = 0;
    int at = -1;
    int i;
    if (present_rect_empty(r) || max < 1) {
        return n;
    }
    for (i = 0; i < n; i++) {
        if (r->l >= l[i].l && r->t >= l[i].t && r->r <= l[i].r && r->b <= l[i].b) {
            return n;                          /* inside one already */
        }
    }
    if (n < max) {
        l[n] = *r;
        return n + 1;
    }
    for (i = 0; i < n; i++) {
        PresentRect u = l[i];
        int64_t more;
        present_rect_union(&u, r);
        more = rect_area(&u) - rect_area(&l[i]);
        if (at < 0 || more < least) {
            at = i;
            least = more;
        }
    }
    present_rect_union(&l[at], r);             /* (no room: the one that grows least holds r too) */
    return n;
}

/* PERF-68 (main2): frame.h */
int present_region_rects(const PresentRegion *g, int32_t bandh, int32_t cellw, PresentRect *out, int max)
{
    uint8_t cell[1024];
    PresentRect b = g->box;
    int32_t w = b.r - b.l;
    int32_t y0;
    int n = 0;
    if (present_rect_empty(&b) || max < 1) {
        return 0;
    }
    if (!g->rows) {
        out[0] = b;
        return 1;
    }
    bandh = bandh < 1 ? 1 : bandh;
    cellw = cellw < 1 ? 1 : cellw;
    if ((w + cellw - 1) / cellw > 1024) {
        cellw = (w + 1023) / 1024;
    }
    for (y0 = b.t; y0 < b.b; y0 += bandh) {
        int32_t y1 = b.b - y0 > bandh ? y0 + bandh : b.b;
        int32_t nc = (w + cellw - 1) / cellw;
        int32_t top = -1;
        int32_t bot = -1;
        int32_t y;
        int32_t c;
        memset(cell, 0, (size_t)nc);
        for (y = y0; y < y1; y++) {
            const PresentSpan *sp = NULL;
            PresentSpan one;
            int32_t ns = present_region_row(g, y, &sp, &one);
            int32_t i;
            for (i = 0; i < ns; i++) {
                int32_t a = (sp[i].l - b.l) / cellw;
                int32_t e = (sp[i].r - 1 - b.l) / cellw;
                for (c = a; c <= e; c++) {
                    cell[c] = 1u;
                }
            }
            if (ns > 0) {
                top = top < 0 ? y : top;
                bot = y + 1;
            }
        }
        for (c = 0; c < nc && top >= 0; c++) {
            if (cell[c]) {
                PresentRect r;
                int32_t e = c;
                while (e < nc && cell[e]) {
                    e++;
                }
                r.l = b.l + c * cellw;
                r.r = b.l + e * cellw < b.r ? b.l + e * cellw : b.r;
                r.t = top;
                r.b = bot;
                n = present_parts_add(out, n, max, &r);
                c = e;
            }
        }
    }
    return n;
}

/* rectangles by their left edge */
static int cmp_rect_l(const void *x, const void *y)
{
    const PresentRect *a = (const PresentRect *)x;
    const PresentRect *b = (const PresentRect *)y;
    return a->l < b->l ? -1 : a->l > b->l ? 1 : 0;
}

void present_region_of_rects(PresentRegion *g, const PresentRect *box, const PresentRect *r, int n)
{
    PresentRect own[PRESENT_PARTS_MAX];
    PresentRect *c = own;                      /* the rectangles cut to the box, the empty ones dropped, by l */
    int32_t m = 0;
    int32_t next;                              /* the next row at which one of them begins or ends */
    int32_t p0 = 0;                            /* the spans of the row before: sp[p0 .. p1 - 1] */
    int32_t p1 = 0;
    int32_t y;
    int32_t k;
    int i;
    if (present_rect_empty(box) || n <= 0) {
        present_region_begin(g, box);
        present_region_end(g);
        return;
    }
    if (n > PRESENT_PARTS_MAX) {
        c = (PresentRect *)host_alloc((size_t)n * sizeof(PresentRect));
        if (c == NULL) {
            present_region_whole(g, box);      /* (memory short: every pixel of the box) */
            return;
        }
    }
    for (i = 0; i < n; i++) {
        PresentRect q = r[i];
        if (q.l < box->l) {
            q.l = box->l;
        }
        if (q.t < box->t) {
            q.t = box->t;
        }
        if (q.r > box->r) {
            q.r = box->r;
        }
        if (q.b > box->b) {
            q.b = box->b;
        }
        if (!present_rect_empty(&q)) {
            c[m++] = q;
        }
    }
    qsort(c, (size_t)m, sizeof *c, cmp_rect_l);
    present_region_begin(g, box);
    next = box->t;
    for (y = box->t; y < box->b && !g->over; y++) {
        int32_t q0 = g->n;
        if (y < next) {
            /* no rectangle begins or ends at this row: the spans of the row before again */
            for (k = p0; k < p1; k++) {
                PresentSpan v = g->sp[k];      /* (a copy: the builder may move its spans to grow) */
                present_region_span(g, y, v.l, v.r);
            }
        } else {
            /* the rectangles over this row, by l: the builder joins those that touch or overlap */
            next = box->b;
            for (k = 0; k < m; k++) {
                if (c[k].t > y) {
                    if (c[k].t < next) {
                        next = c[k].t;
                    }
                } else if (c[k].b > y) {
                    if (c[k].b < next) {
                        next = c[k].b;
                    }
                    present_region_span(g, y, c[k].l, c[k].r);
                }
            }
        }
        p0 = q0;
        p1 = g->n;
    }
    present_region_end(g);
    if (c != own) {
        host_free(c);
    }
}
/* ---- PERF-68 (step 2, end) ---- */

/* ---- PERF-68 (step 3, begin): a byte range test (frame.h) ----
 * Eight bytes at a time: t holds each byte less lo (modulo 256, no borrow between the bytes), and a byte lies in
 * [lo, hi] when its t is below m = hi - lo + 1: for m up to 128 when t's high bit is clear and t's low seven bits
 * plus 128 - m stay below 128; above 128 when t's high bit is clear, or its low seven bits plus 256 - m stay below
 * 128 (no sum carries out of its byte) */
int present_bytes_in_range(const uint8_t *p, size_t n, uint8_t lo, uint8_t hi)
{
    const uint64_t hb = 0x8080808080808080ull;
    const uint64_t ones = 0x0101010101010101ull;
    uint64_t lov;
    uint64_t add;
    unsigned m;
    size_t i = 0;
    if (n == 0u || lo > hi) {
        return 0;
    }
    m = (unsigned)hi - (unsigned)lo + 1u;
    if (m == 256u) {
        return 1;                              /* (every byte) */
    }
    lov = (uint64_t)lo * ones;
    add = (uint64_t)(m <= 128u ? 128u - m : 256u - m) * ones;
    for (; i + 8u <= n; i += 8u) {
        uint64_t v;
        uint64_t t;
        uint64_t hit;
        memcpy(&v, p + i, sizeof v);
        t = ((v | hb) - (lov & ~hb)) ^ ((v ^ ~lov) & hb);
        if (m <= 128u) {
            hit = ~((t & ~hb) + add) & ~t & hb;
        } else {
            hit = (~t | ~((t & ~hb) + add)) & hb;
        }
        if (hit != 0u) {
            return 1;
        }
    }
    for (; i < n; i++) {
        if (p[i] >= lo && p[i] <= hi) {
            return 1;
        }
    }
    return 0;
}
/* ---- PERF-68 (step 3, end) ---- */

/* ---- PERF-68 (main2, begin): a palette step's conversion (frame.h present_frame_from_palette_step) ----
 * A colour-cycling step changes a few entries (the map's water and coasts), held by 2 to 3 % of the map's pixels: the
 * whole map's conversion at each step (4.5 a second, 3 to 4 million pixels at 1:1 full screen) was the largest single
 * cost of the idle game whatever graphics are shown (g_win is converted for every profile).  The indices are tested
 * eight at a time against the range of the changed entries (present_bytes_in_range's test, giving the bytes), then
 * each candidate against the changed entries themselves */
int64_t present_frame_from_palette_step(PresentFrame *f, const uint8_t *idx, int32_t stride, const uint8_t *was,
                                        const uint8_t *rgb768, PresentRect r, PresentRegion *changed)
{
    const uint64_t hb = 0x8080808080808080ull;
    const uint64_t ones = 0x0101010101010101ull;
    uint32_t lut[256];
    uint8_t chg[256];
    uint64_t lov;
    uint64_t add;
    unsigned m;
    int64_t done = 0;
    int lo = 256;
    int hi = -1;
    int i;
    int32_t y;
    present_rect_clip(&r, f->w, f->h);
    if (present_rect_empty(&r)) {
        if (changed != NULL) {
            present_region_begin(changed, &r);
            present_region_end(changed);
        }
        return 0;
    }
    for (i = 0; i < 256; i++) {
        const uint8_t *c = rgb768 + 3 * i;
        const uint8_t *o = was + 3 * i;
        chg[i] = (uint8_t)(c[0] != o[0] || c[1] != o[1] || c[2] != o[2]);
        lut[i] = ((uint32_t)c[0] << 16) | ((uint32_t)c[1] << 8) | (uint32_t)c[2];
        if (chg[i]) {
            lo = lo < i ? lo : i;
            hi = i;
        }
    }
    if (changed != NULL) {
        present_region_begin(changed, &r);
    }
    present_rect_union(&f->damage, &r);
    if (hi < 0) {
        if (changed != NULL) {
            present_region_end(changed);
        }
        return 0;                              /* (no entry took another colour) */
    }
    m = (unsigned)hi - (unsigned)lo + 1u;
    lov = (uint64_t)(unsigned)lo * ones;
    add = (uint64_t)(m <= 128u ? 128u - m : 256u - m) * ones;
    for (y = r.t; y < r.b; y++) {
        const uint8_t *s = idx + (size_t)y * (size_t)stride;
        uint32_t *d = f->px + (size_t)y * (size_t)f->w;
        int32_t x = r.l;
        int32_t run = -1;                      /* the run of converted pixels open (its first), -1 none */
        int32_t end = -1;
        for (; x < r.r; x += 8) {
            int32_t n = r.r - x < 8 ? r.r - x : 8;
            int32_t j;
            if (n == 8 && m < 256u) {
                uint64_t v;
                uint64_t t;
                uint64_t hit;
                memcpy(&v, s + x, sizeof v);
                t = ((v | hb) - (lov & ~hb)) ^ ((v ^ ~lov) & hb);
                if (m <= 128u) {
                    hit = ~((t & ~hb) + add) & ~t & hb;
                } else {
                    hit = (~t | ~((t & ~hb) + add)) & hb;
                }
                if (hit == 0u) {
                    continue;                  /* (no index in the range) */
                }
            }
            for (j = 0; j < n; j++) {
                uint8_t v8 = s[x + j];
                if (chg[v8]) {
                    d[x + j] = lut[v8];
                    done++;
                    if (changed != NULL) {
                        if (run >= 0 && end == x + j) {
                            end++;
                        } else {
                            if (run >= 0) {
                                present_region_span(changed, y, run, end);
                            }
                            run = x + j;
                            end = run + 1;
                        }
                    }
                }
            }
        }
        if (run >= 0) {
            present_region_span(changed, y, run, end);
        }
    }
    if (changed != NULL) {
        present_region_end(changed);
    }
    return done;
}
/* ---- PERF-68 (main2, end) ---- */

void present_frame_init(PresentFrame *f, int32_t w, int32_t h)
{
    f->w = w < 1 ? 1 : w;
    f->h = h < 1 ? 1 : h;
    f->px = (uint32_t *)host_alloc((size_t)f->w * (size_t)f->h * sizeof(uint32_t));
    f->damage.l = 0;
    f->damage.t = 0;
    f->damage.r = f->w;
    f->damage.b = f->h;
}

void present_frame_free(PresentFrame *f)
{
    if (f->px != NULL) {
        host_free(f->px);
    }
    f->px = NULL;
    f->w = 0;
    f->h = 0;
    memset(&f->damage, 0, sizeof f->damage);
}

void present_frame_damage(PresentFrame *f, PresentRect r)
{
    present_rect_clip(&r, f->w, f->h);
    present_rect_union(&f->damage, &r);
}

void present_frame_from_indexed(PresentFrame *f, const uint8_t *idx, int32_t stride,
                                const uint8_t *rgb768, PresentRect r)
{
    int32_t x;
    int32_t y;
    present_rect_clip(&r, f->w, f->h);
    if (present_rect_empty(&r)) {
        return;
    }
    if ((int64_t)(r.r - r.l) * (int64_t)(r.b - r.t) >= PRESENT_INDEXED_TABLE_PX) {
        /* PERF-68: the 256 colours converted once (the expression below), then one lookup a pixel: a whole map's
         * conversion at each palette step (pal_rect, 4.5 a second) took 5.5 to 5.8 ms.  A smaller rectangle (a
         * blink's square) as before, without the table's 256 conversions */
        uint32_t lut[256];
        int i;
        for (i = 0; i < 256; i++) {
            const uint8_t *c = rgb768 + 3 * i;
            lut[i] = ((uint32_t)c[0] << 16) | ((uint32_t)c[1] << 8) | (uint32_t)c[2];
        }
        for (y = r.t; y < r.b; y++) {
            const uint8_t *s = idx + (size_t)y * (size_t)stride;
            uint32_t *d = f->px + (size_t)y * (size_t)f->w;
            for (x = r.l; x < r.r; x++) {
                d[x] = lut[s[x]];
            }
        }
    } else {
        for (y = r.t; y < r.b; y++) {
            const uint8_t *s = idx + (size_t)y * (size_t)stride;
            uint32_t *d = f->px + (size_t)y * (size_t)f->w;
            for (x = r.l; x < r.r; x++) {
                const uint8_t *c = rgb768 + 3u * (uint32_t)s[x];
                d[x] = ((uint32_t)c[0] << 16) | ((uint32_t)c[1] << 8) | (uint32_t)c[2];
            }
        }
    }
    present_rect_union(&f->damage, &r);
}
