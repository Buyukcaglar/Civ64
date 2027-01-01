/*
 * psmooth.c - FILTER-65: the smoothing filters of the host presentation (psmooth.h; docs/ext-FILTER65-record.md).
 * Portable C (DESIGN.md 1).
 */
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "host.h"
#include "psmooth.h"

/* a rectangle of this many client pixels or more is filtered on the host's pool */
#define PSMOOTH_PAR_AREA 65536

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

static void stage_free(PsmoothStage *t)
{
    if (t->xl != NULL) {
        host_free(t->xl);
    }
    if (t->xr != NULL) {
        host_free(t->xr);
    }
    if (t->yu != NULL) {
        host_free(t->yu);
    }
    if (t->yd != NULL) {
        host_free(t->yd);
    }
    if (t->u != NULL) {
        host_free(t->u);
    }
    if (t->v != NULL) {
        host_free(t->v);
    }
    memset(t, 0, sizeof *t);
}

void psmooth_free(Psmooth *s)
{
    int i;
    for (i = 0; i < PSMOOTH_STAGES; i++) {
        stage_free(&s->st[i]);
    }
    for (i = 0; i < 2; i++) {
        if (s->buf[i] != NULL) {
            host_free(s->buf[i]);
        }
    }
    memset(s, 0, sizeof *s);
}

/* the box of num / den client pixels along one axis (psmooth.h): 1 when it is wider than a pixel (a stage) */
static int box_stage(PsmoothStage *t, int kind, int64_t num, int64_t den)
{
    int64_t w = (num * 65536) / den;
    int64_t d;
    if (w > PSMOOTH_MAX_BOX) {
        w = PSMOOTH_MAX_BOX;
    }
    w &= ~(int64_t)1;                           /* the two ends take the same part */
    if (w <= 65536) {
        return 0;
    }
    d = (w - 65536 + 131071) / 131072;          /* the ends lie d pixels from the centre */
    memset(t, 0, sizeof *t);
    t->kind = kind;
    t->d = (int32_t)d;
    t->e = (uint32_t)((w - (2 * d - 1) * 65536) / 2);
    t->w = (uint32_t)w;
    t->m = (((uint64_t)1 << 40) / (uint64_t)w) + 1u;
    if (kind == PSMOOTH_ST_ROWS) {
        t->rx = (int32_t)d;
    } else {
        t->ry = (int32_t)d;
    }
    return 1;
}

/* One axis of a Scale-N pass: for the image's pixels i0 .. i1 - 1 (client coordinates; the image's origin org, its
 * cells num / den pixels: cell j is [org + ceil(j num / den), org + ceil((j + 1) num / den)), the pixels nearest
 * neighbour gives art pixel j), the centres of the two neighbouring cells (within the image) and the pixel's part of
 * its cell, 0 .. n - 1 */
static void nx_axis(int32_t *lo, int32_t *hi, uint8_t *part, int32_t i0, int32_t i1, int32_t org, int64_t num,
                    int64_t den, int64_t off, int n)
{
    int32_t x;
    for (x = i0; x < i1; x++) {
        int64_t j = fdiv(((int64_t)x - org) * den + off, num);
        int64_t a = org + cdiv(j * num - off, den);
        int64_t b = org + cdiv((j + 1) * num - off, den);
        int64_t l = fdiv(org + cdiv((j - 1) * num - off, den) + a, 2);
        int64_t r = fdiv(b + org + cdiv((j + 2) * num - off, den), 2);
        int64_t p = b > a ? ((2 * ((int64_t)x - a) + 1) * n) / (2 * (b - a)) : 0;   /* uneven parts: symmetric */
        l = l < i0 ? i0 : (l > i1 - 1 ? i1 - 1 : l);
        r = r < i0 ? i0 : (r > i1 - 1 ? i1 - 1 : r);
        p = p < 0 ? 0 : (p > n - 1 ? n - 1 : p);
        lo[x - i0] = (int32_t)l;
        hi[x - i0] = (int32_t)r;
        part[x - i0] = (uint8_t)p;
    }
}

static void nx_stage(PsmoothStage *t, const Psmooth *s, int n, int64_t numx, int64_t denx, int64_t offx,
                     int64_t numy, int64_t deny, int64_t offy)
{
    size_t iw = (size_t)(s->img.r - s->img.l);
    size_t ih = (size_t)(s->img.b - s->img.t);
    memset(t, 0, sizeof *t);
    t->kind = PSMOOTH_ST_NX;
    t->n = n;
    t->rx = (int32_t)(2 * cdiv(numx, denx));
    t->ry = (int32_t)(2 * cdiv(numy, deny));
    t->xl = (int32_t *)host_alloc((iw + 1u) * sizeof(int32_t));
    t->xr = (int32_t *)host_alloc((iw + 1u) * sizeof(int32_t));
    t->u = (uint8_t *)host_alloc(iw + 1u);
    t->yu = (int32_t *)host_alloc((ih + 1u) * sizeof(int32_t));
    t->yd = (int32_t *)host_alloc((ih + 1u) * sizeof(int32_t));
    t->v = (uint8_t *)host_alloc(ih + 1u);
    nx_axis(t->xl, t->xr, t->u, s->img.l, s->img.r, s->g.ox, numx, denx, offx, n);
    nx_axis(t->yu, t->yd, t->v, s->img.t, s->img.b, s->g.oy, numy, deny, offy, n);
}

void psmooth_geo_layout(PsmoothGeo *g, const PresentLayout *L, int32_t q)
{
    memset(g, 0, sizeof *g);
    q = q < 1 ? 1 : q;
    g->cw = L->cw;
    g->ch = L->ch;
    g->zone.l = L->ox;
    g->zone.t = L->oy;
    g->zone.r = L->ox + L->sw;
    g->zone.b = L->oy + L->sh;
    g->ox = L->ox;
    g->oy = L->oy;
    g->numx = (int64_t)q * L->sw;               /* an art pixel is numx / denx by numy / deny client pixels */
    g->denx = L->w;
    g->numy = (int64_t)q * L->sh;
    g->deny = L->h;
}

int psmooth_same_geo(const Psmooth *s, int mode, const PsmoothGeo *g)
{
    const PsmoothGeo *a = &s->g;
    return s->valid && s->mode == mode && a->cw == g->cw && a->ch == g->ch && a->zone.l == g->zone.l &&
           a->zone.t == g->zone.t && a->zone.r == g->zone.r && a->zone.b == g->zone.b && a->ox == g->ox &&
           a->oy == g->oy && a->numx == g->numx && a->denx == g->denx && a->offx == g->offx && a->numy == g->numy &&
           a->deny == g->deny && a->offy == g->offy;
}

int psmooth_same(const Psmooth *s, int mode, const PresentLayout *L, int32_t q)
{
    PsmoothGeo g;
    psmooth_geo_layout(&g, L, q);
    return psmooth_same_geo(s, mode, &g);
}

void psmooth_set(Psmooth *s, int mode, const PresentLayout *L, int32_t q)
{
    PsmoothGeo g;
    psmooth_geo_layout(&g, L, q);
    psmooth_set_geo(s, mode, &g);
}

void psmooth_set_geo(Psmooth *s, int mode, const PsmoothGeo *g)
{
    int64_t numx = g->numx;
    int64_t numy = g->numy;
    int64_t denx = g->denx;
    int64_t deny = g->deny;
    int i;
    psmooth_free(s);
    s->valid = 1;
    s->mode = mode;
    s->g = *g;
    s->img = g->zone;
    present_rect_clip(&s->img, g->cw, g->ch);
    if (present_rect_empty(&s->img) || numx < 1 || denx < 1 || numy < 1 || deny < 1) {
        memset(&s->img, 0, sizeof s->img);
        return;
    }
    if (mode == PRESENT_SMOOTH) {
        if (box_stage(&s->st[s->ns], PSMOOTH_ST_ROWS, numx, denx)) {
            s->ns++;
        }
        if (box_stage(&s->st[s->ns], PSMOOTH_ST_COLS, numy, deny)) {
            s->ns++;
        }
    } else if (mode == PRESENT_SCALENX) {
        if (numx % denx == 0 && numy % deny == 0 && g->offx % denx == 0 && g->offy % deny == 0) {
            int64_t cx = numx / denx;
            int64_t cy = numy / deny;
            while (s->ns < PSMOOTH_NX_PASSES && cx >= 2 && cy >= 2) {
                int even = 1;
                int n;
                if (cx % 3 == 0 && cy % 3 == 0) {
                    n = 3;
                } else if (cx % 2 == 0 && cy % 2 == 0) {
                    n = 2;
                } else {
                    n = cx >= 3 && cy >= 3 ? 3 : 2;    /* the last pass: parts as even as the cell allows */
                    even = 0;
                }
                nx_stage(&s->st[s->ns++], s, n, cx, 1, g->offx / denx, cy, 1, g->offy / deny);
                if (!even) {
                    break;
                }
                cx /= n;
                cy /= n;
            }
        } else if (numx >= 2 * denx && numy >= 2 * deny) {
            /* a fitted picture: its cells are uneven, one pass */
            nx_stage(&s->st[s->ns++], s, numx >= 3 * denx && numy >= 3 * deny ? 3 : 2, numx, denx, g->offx, numy, deny,
                     g->offy);
        }
    }
    for (i = 0; i < s->ns; i++) {
        s->rx += s->st[i].rx;
        s->ry += s->st[i].ry;
    }
    for (i = 0; i < 2 && i < s->ns - 1; i++) {
        s->buf[i] = (uint32_t *)host_alloc((size_t)g->cw * (size_t)g->ch * sizeof(uint32_t));
    }
}

void psmooth_expand(const Psmooth *s, const PresentRect *r, PresentRect *out)
{
    memset(out, 0, sizeof *out);
    if (present_rect_empty(r)) {
        return;
    }
    *out = *r;
    if (!s->valid) {
        return;
    }
    out->l -= s->rx;
    out->r += s->rx;
    out->t -= s->ry;
    out->b += s->ry;
    present_rect_clip(out, s->g.cw, s->g.ch);
    if (present_rect_empty(out)) {
        memset(out, 0, sizeof *out);
    }
}

/* ---- one stage over client rectangle o: rows [y0, y1) ---- */
typedef struct Job {
    const Psmooth *s;
    const PsmoothStage *t;
    const uint32_t *in;
    uint32_t *out;
    PresentRect o;
    int bands;
} Job;

static int32_t clampi(int32_t v, int32_t lo, int32_t hi)
{
    return v < lo ? lo : (v > hi ? hi : v);
}

/* a row's pixels outside the image's columns [xa, xb): copied */
static void copy_sides(const Job *J, int32_t y, int32_t xa, int32_t xb)
{
    size_t cw = (size_t)J->s->g.cw;
    const uint32_t *in = J->in + (size_t)y * cw;
    uint32_t *out = J->out + (size_t)y * cw;
    if (xa >= xb) {
        memcpy(out + J->o.l, in + J->o.l, (size_t)(J->o.r - J->o.l) * sizeof(uint32_t));
        return;
    }
    if (J->o.l < xa) {
        memcpy(out + J->o.l, in + J->o.l, (size_t)(xa - J->o.l) * sizeof(uint32_t));
    }
    if (xb < J->o.r) {
        memcpy(out + xb, in + xb, (size_t)(J->o.r - xb) * sizeof(uint32_t));
    }
}

/* (v + w / 2) / w for v < 2^32 by the reciprocal m: exact where v is a multiple of w (a flat colour) */
#define BOX_DIV(v, t) ((uint32_t)((((uint64_t)(v) + ((t)->w >> 1)) * (t)->m) >> 40))

static void rows_box(const Job *J, int32_t y0, int32_t y1, int32_t xa, int32_t xb)
{
    const PsmoothStage *t = J->t;
    const PresentRect *im = &J->s->img;
    size_t cw = (size_t)J->s->g.cw;
    int32_t d = t->d;
    int32_t len = xb - xa + 2 * d;              /* the pixels xa - d .. xb + d - 1 */
    uint32_t *pr = (uint32_t *)host_alloc(3u * ((size_t)len + 1u) * sizeof(uint32_t));
    uint32_t *pg = pr + len + 1;
    uint32_t *pb = pg + len + 1;
    int32_t y;
    for (y = y0; y < y1; y++) {
        const uint32_t *in = J->in + (size_t)y * cw;
        uint32_t *out = J->out + (size_t)y * cw;
        int32_t k;
        int32_t x;
        pr[0] = 0u;
        pg[0] = 0u;
        pb[0] = 0u;
        for (k = 0; k < len; k++) {             /* the sums of the pixels before each */
            uint32_t p = in[clampi(xa - d + k, im->l, im->r - 1)];
            pr[k + 1] = pr[k] + ((p >> 16) & 0xFFu);
            pg[k + 1] = pg[k] + ((p >> 8) & 0xFFu);
            pb[k + 1] = pb[k] + (p & 0xFFu);
        }
        for (x = xa; x < xb; x++) {
            /* pixel x is index k + d: whole x - d + 1 .. x + d - 1, the ends x - d and x + d */
            uint32_t r;
            uint32_t g;
            uint32_t b;
            k = x - xa;
            r = (pr[k + 2 * d] - pr[k + 1]) * 65536u + t->e * (pr[k + 1] - pr[k] + pr[k + 2 * d + 1] - pr[k + 2 * d]);
            g = (pg[k + 2 * d] - pg[k + 1]) * 65536u + t->e * (pg[k + 1] - pg[k] + pg[k + 2 * d + 1] - pg[k + 2 * d]);
            b = (pb[k + 2 * d] - pb[k + 1]) * 65536u + t->e * (pb[k + 1] - pb[k] + pb[k + 2 * d + 1] - pb[k + 2 * d]);
            out[x] = (BOX_DIV(r, t) << 16) | (BOX_DIV(g, t) << 8) | BOX_DIV(b, t);
        }
    }
    host_free(pr);
}

static void cols_add(uint32_t *ar, uint32_t *ag, uint32_t *ab, const uint32_t *row, int32_t n)
{
    int32_t i;
    for (i = 0; i < n; i++) {
        uint32_t p = row[i];
        ar[i] += (p >> 16) & 0xFFu;
        ag[i] += (p >> 8) & 0xFFu;
        ab[i] += p & 0xFFu;
    }
}

static void cols_sub(uint32_t *ar, uint32_t *ag, uint32_t *ab, const uint32_t *row, int32_t n)
{
    int32_t i;
    for (i = 0; i < n; i++) {
        uint32_t p = row[i];
        ar[i] -= (p >> 16) & 0xFFu;
        ag[i] -= (p >> 8) & 0xFFu;
        ab[i] -= p & 0xFFu;
    }
}

static void cols_box(const Job *J, int32_t y0, int32_t y1, int32_t xa, int32_t xb)
{
    const PsmoothStage *t = J->t;
    const PresentRect *im = &J->s->img;
    size_t cw = (size_t)J->s->g.cw;
    int32_t d = t->d;
    int32_t n = xb - xa;
    uint32_t *ar = (uint32_t *)host_alloc(3u * (size_t)n * sizeof(uint32_t));
    uint32_t *ag = ar + n;
    uint32_t *ab = ag + n;
    int32_t y;
    int32_t i;
    memset(ar, 0, 3u * (size_t)n * sizeof(uint32_t));
    for (i = -(d - 1); i <= d - 1; i++) {       /* the whole rows of the first row's box */
        cols_add(ar, ag, ab, J->in + (size_t)clampi(y0 + i, im->t, im->b - 1) * cw + xa, n);
    }
    for (y = y0; y < y1; y++) {
        const uint32_t *up = J->in + (size_t)clampi(y - d, im->t, im->b - 1) * cw + xa;
        const uint32_t *dn = J->in + (size_t)clampi(y + d, im->t, im->b - 1) * cw + xa;
        uint32_t *out = J->out + (size_t)y * cw + xa;
        for (i = 0; i < n; i++) {
            uint32_t p = up[i];
            uint32_t q = dn[i];
            uint32_t r = ar[i] * 65536u + t->e * (((p >> 16) & 0xFFu) + ((q >> 16) & 0xFFu));
            uint32_t g = ag[i] * 65536u + t->e * (((p >> 8) & 0xFFu) + ((q >> 8) & 0xFFu));
            uint32_t b = ab[i] * 65536u + t->e * ((p & 0xFFu) + (q & 0xFFu));
            out[i] = (BOX_DIV(r, t) << 16) | (BOX_DIV(g, t) << 8) | BOX_DIV(b, t);
        }
        if (y + 1 < y1) {                       /* the next row's box: row y + d enters, row y - d + 1 leaves */
            cols_add(ar, ag, ab, dn, n);
            cols_sub(ar, ag, ab, J->in + (size_t)clampi(y - d + 1, im->t, im->b - 1) * cw + xa, n);
        }
    }
    host_free(ar);
}

/* The EPX rules (psmooth.h).  The cell E with its neighbours
 *     A B C
 *     D E F
 *     G H I
 * Nothing changes unless B differs from H and D from F.  Scale2x: the part towards two equal neighbours takes their
 * colour (top left: D = B gives D; top right: B = F gives F; bottom left: D = H gives D; bottom right: H = F gives F).
 * Scale3x: the corners as Scale2x's; an edge's middle part takes the edge's neighbour when one of its two corners
 * does and E differs from the diagonal neighbour beyond the other (top: (D = B and E != C) or (B = F and E != A)
 * gives B; left: (D = B and E != G) or (D = H and E != A) gives D; right: (B = F and E != I) or (H = F and E != C)
 * gives F; bottom: (D = H and E != I) or (H = F and E != G) gives H); the centre stays E. */
static void rows_nx(const Job *J, int32_t y0, int32_t y1, int32_t xa, int32_t xb)
{
    const PsmoothStage *t = J->t;
    const PresentRect *im = &J->s->img;
    size_t cw = (size_t)J->s->g.cw;
    int32_t y;
    for (y = y0; y < y1; y++) {
        const uint32_t *re = J->in + (size_t)y * cw;
        const uint32_t *ru = J->in + (size_t)t->yu[y - im->t] * cw;
        const uint32_t *rd = J->in + (size_t)t->yd[y - im->t] * cw;
        uint32_t *out = J->out + (size_t)y * cw;
        int v = t->v[y - im->t];
        int32_t x;
        for (x = xa; x < xb; x++) {
            uint32_t E = re[x] & 0x00FFFFFFu;
            uint32_t B = ru[x] & 0x00FFFFFFu;
            uint32_t H = rd[x] & 0x00FFFFFFu;
            uint32_t D;
            uint32_t F;
            int32_t xl;
            int32_t xr;
            uint32_t c = E;
            if (B == H) {
                out[x] = E;
                continue;
            }
            xl = t->xl[x - im->l];
            xr = t->xr[x - im->l];
            D = re[xl] & 0x00FFFFFFu;
            F = re[xr] & 0x00FFFFFFu;
            if (D == F) {
                out[x] = E;
                continue;
            }
            if (t->n == 2) {
                switch (v * 2 + t->u[x - im->l]) {
                case 0:
                    c = D == B ? D : E;
                    break;
                case 1:
                    c = B == F ? F : E;
                    break;
                case 2:
                    c = D == H ? D : E;
                    break;
                default:
                    c = H == F ? F : E;
                    break;
                }
            } else {
                switch (v * 3 + t->u[x - im->l]) {
                case 0:
                    c = D == B ? D : E;
                    break;
                case 1:
                    c = (D == B && E != (ru[xr] & 0x00FFFFFFu)) || (B == F && E != (ru[xl] & 0x00FFFFFFu)) ? B : E;
                    break;
                case 2:
                    c = B == F ? F : E;
                    break;
                case 3:
                    c = (D == B && E != (rd[xl] & 0x00FFFFFFu)) || (D == H && E != (ru[xl] & 0x00FFFFFFu)) ? D : E;
                    break;
                case 4:
                    break;
                case 5:
                    c = (B == F && E != (rd[xr] & 0x00FFFFFFu)) || (H == F && E != (ru[xr] & 0x00FFFFFFu)) ? F : E;
                    break;
                case 6:
                    c = D == H ? D : E;
                    break;
                case 7:
                    c = (D == H && E != (rd[xr] & 0x00FFFFFFu)) || (H == F && E != (rd[xl] & 0x00FFFFFFu)) ? H : E;
                    break;
                default:
                    c = H == F ? F : E;
                    break;
                }
            }
            out[x] = c;
        }
    }
}

static void stage_rows(const Job *J, int32_t y0, int32_t y1)
{
    const PresentRect *im = &J->s->img;
    int32_t xa = J->o.l > im->l ? J->o.l : im->l;
    int32_t xb = J->o.r < im->r ? J->o.r : im->r;
    int32_t ya = y0 > im->t ? y0 : im->t;
    int32_t yb = y1 < im->b ? y1 : im->b;
    int32_t y;
    if (xa >= xb || ya >= yb) {
        xa = 0;
        xb = 0;
        ya = y1;
        yb = y1;
    }
    for (y = y0; y < y1; y++) {
        copy_sides(J, y, y >= ya && y < yb ? xa : 0, y >= ya && y < yb ? xb : 0);
    }
    if (ya >= yb) {
        return;
    }
    if (J->t->kind == PSMOOTH_ST_ROWS) {
        rows_box(J, ya, yb, xa, xb);
    } else if (J->t->kind == PSMOOTH_ST_COLS) {
        cols_box(J, ya, yb, xa, xb);
    } else {
        rows_nx(J, ya, yb, xa, xb);
    }
}

static void band(void *arg, int i)
{
    const Job *J = (const Job *)arg;
    int64_t h = (int64_t)J->o.b - J->o.t;
    stage_rows(J, J->o.t + (int32_t)((h * i) / J->bands), J->o.t + (int32_t)((h * (i + 1)) / J->bands));
}

void psmooth_apply(Psmooth *s, const uint32_t *src, uint32_t *dst, const PresentRect *r)
{
    PresentRect q = *r;
    const uint32_t *in = src;
    int i;
    if (!s->valid) {
        return;
    }
    present_rect_clip(&q, s->g.cw, s->g.ch);
    if (present_rect_empty(&q)) {
        return;
    }
    if (s->ns == 0) {
        int32_t y;
        for (y = q.t; y < q.b; y++) {
            size_t o = (size_t)y * (size_t)s->g.cw + (size_t)q.l;
            memcpy(dst + o, src + o, (size_t)(q.r - q.l) * sizeof(uint32_t));
        }
        return;
    }
    for (i = 0; i < s->ns; i++) {
        Job J;
        int k;
        int64_t area;
        int threads;
        J.s = s;
        J.t = &s->st[i];
        J.in = in;
        J.out = i == s->ns - 1 ? dst : s->buf[i & 1];
        J.o = q;                                /* this stage's part: q grown by the later stages' reaches */
        for (k = i + 1; k < s->ns; k++) {
            J.o.l -= s->st[k].rx;
            J.o.r += s->st[k].rx;
            J.o.t -= s->st[k].ry;
            J.o.b += s->st[k].ry;
        }
        present_rect_clip(&J.o, s->g.cw, s->g.ch);
        area = (int64_t)(J.o.r - J.o.l) * (J.o.b - J.o.t);
        threads = area >= PSMOOTH_PAR_AREA && !host_par_busy() ? host_par_threads() : 1;
        J.bands = threads;
        if (J.bands > (J.o.b - J.o.t) / 8) {
            J.bands = (J.o.b - J.o.t) / 8;
        }
        if (J.bands > 1) {
            host_par_run(J.bands, band, &J);
        } else {
            stage_rows(&J, J.o.t, J.o.b);
        }
        in = J.out;
    }
}
