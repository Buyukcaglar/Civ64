/*
 * ppop.c - MODERN-47: the popup layer's transform (ppop.h).  Pure; portable C (DESIGN.md 1).
 */
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "ppop.h"
#include "scale.h"

static int r_and(PresentRect *o, const PresentRect *a, const PresentRect *b)
{
    o->l = a->l > b->l ? a->l : b->l;
    o->t = a->t > b->t ? a->t : b->t;
    o->r = a->r < b->r ? a->r : b->r;
    o->b = a->b < b->b ? a->b : b->b;
    return o->l < o->r && o->t < o->b;
}

static int32_t clamp32(int32_t v, int32_t lo, int32_t hi)
{
    return v < lo ? lo : v > hi ? hi : v;
}

/* floor(a / n) for n >= 1 */
static int32_t fdiv(int32_t a, int32_t n)
{
    return a >= 0 ? a / n : -((-a + n - 1) / n);
}

/* one axis: [l, r) about anchor a at factor k inside [0, c): the magnified start */
static int32_t axis_at(int32_t l, int32_t r, int32_t a, int32_t k, int32_t c)
{
    int32_t d = a - (k - 1) / 2 - k * (a - l);
    int32_t w = k * (r - l);
    if (d < 0) {
        d = 0;
    }
    if (d + w > c) {
        d = c - w;
    }
    return d;
}

void ppop_fit(PpopXf *xf, const PresentRect *b, int32_t ax, int32_t ay, int32_t cw, int32_t ch, int n)
{
    PresentRect s;
    PresentRect c;
    int k;
    memset(xf, 0, sizeof *xf);
    xf->n = 1;
    c.l = 0;
    c.t = 0;
    c.r = cw;
    c.b = ch;
    if (b == NULL || !r_and(&s, b, &c)) {
        return;
    }
    xf->src = s;
    xf->dst = s;
    if (n > PPOP_SCALE_MAX) {
        n = PPOP_SCALE_MAX;
    }
    ax = clamp32(ax, s.l, s.r - 1);
    ay = clamp32(ay, s.t, s.b - 1);
    for (k = n; k > 1; k--) {
        int64_t w = (int64_t)k * (s.r - s.l);
        int64_t h = (int64_t)k * (s.b - s.t);
        if (w > cw || h > ch) {
            continue;
        }
        xf->n = k;
        xf->dst.l = axis_at(s.l, s.r, ax, k, cw);
        xf->dst.t = axis_at(s.t, s.b, ay, k, ch);
        xf->dst.r = xf->dst.l + (int32_t)w;
        xf->dst.b = xf->dst.t + (int32_t)h;
        return;
    }
}

/* ---- MODERN-56 (ppop.h ppop_fit_tools) ---- */
/* one tool window at exactly factor k from its corner nearest the client's like corner (that corner kept), moved the
 * least into the client: 1, else the identity: 0 */
static int tool_at(PpopXf *xf, const PresentRect *b, int32_t cw, int32_t ch, int k)
{
    int64_t w = (int64_t)k * (b->r - b->l);
    int64_t h = (int64_t)k * (b->b - b->t);
    ppop_fit(xf, b, 0, 0, cw, ch, 1);
    if (k <= 1 || w > cw || h > ch) {
        return 0;
    }
    xf->n = k;
    xf->dst.l = (int64_t)b->l + b->r < (int64_t)cw ? b->l : b->r - (int32_t)w;
    xf->dst.t = (int64_t)b->t + b->b < (int64_t)ch ? b->t : b->b - (int32_t)h;
    xf->dst.l = clamp32(xf->dst.l, 0, cw - (int32_t)w);
    xf->dst.t = clamp32(xf->dst.t, 0, ch - (int32_t)h);
    xf->dst.r = xf->dst.l + (int32_t)w;
    xf->dst.b = xf->dst.t + (int32_t)h;
    return 1;
}

/* the Status window's transform x at factor k cut to the rows that fit the client below its top (at least
 * PPOP_TOOL_MIN_ROWS of its source, or all of a shorter one): 1, else 0 */
static int tool_crop(PpopXf *x, int k, int32_t ch)
{
    int32_t rows = (ch - x->dst.t) / k;
    int32_t h = x->src.b - x->src.t;
    if (x->dst.b <= ch) {
        return 1;
    }
    if (rows < 1 || (rows < PPOP_TOOL_MIN_ROWS && rows < h)) {
        return 0;
    }
    x->src.b = x->src.t + rows;
    x->dst.b = x->dst.t + k * rows;
    return 1;
}

void ppop_fit_tools(PpopXf xf[2], const PresentRect src[2], int32_t cw, int32_t ch, int n)
{
    PresentRect c;
    PresentRect s[2];
    int on[2];
    int k;
    int i;
    c.l = 0;
    c.t = 0;
    c.r = cw;
    c.b = ch;
    for (i = 0; i < 2; i++) {
        on[i] = src != NULL && r_and(&s[i], &src[i], &c);
        ppop_fit(&xf[i], on[i] ? &s[i] : NULL, 0, 0, cw, ch, 1);
    }
    if (n > PPOP_SCALE_MAX) {
        n = PPOP_SCALE_MAX;
    }
    for (k = n; k > 1; k--) {
        PpopXf x[2];
        int ok = 1;
        ppop_fit(&x[0], on[0] ? &s[0] : NULL, 0, 0, cw, ch, 1);
        ppop_fit(&x[1], on[1] ? &s[1] : NULL, 0, 0, cw, ch, 1);
        if (on[0] && !tool_at(&x[0], &s[0], cw, ch, k)) {
            ok = 0;
        }
        if (ok && on[1]) {
            /* the Status window: its width must fit; its height may be cut below (tool_crop) */
            PresentRect top = s[1];
            if ((int64_t)k * (top.b - top.t) > ch) {
                top.b = top.t + ch / k;         /* (placed as a window that fits, then cut) */
            }
            if (!tool_at(&x[1], &top, cw, ch, k)) {
                ok = 0;
            } else {
                x[1].src = s[1];
                x[1].dst.b = x[1].dst.t + k * (s[1].b - s[1].t);
            }
        }
        if (ok && on[0] && on[1] && s[0].l < s[1].r && s[1].l < s[0].r && x[0].dst.l < x[1].dst.r &&
            x[1].dst.l < x[0].dst.r && x[0].dst.t < x[1].dst.b && x[1].dst.t < x[0].dst.b) {
            int32_t h = x[1].dst.b - x[1].dst.t;
            if ((int64_t)s[1].t + s[1].b >= (int64_t)s[0].t + s[0].b) {      /* the Status window below */
                int32_t gap = s[1].t > s[0].b ? s[1].t - s[0].b : 0;
                x[1].dst.t = x[0].dst.b + gap;          /* (the gap as at 1:1: the OS native frames between) */
                x[1].dst.b = x[1].dst.t + h;
            } else {                                                           /* above */
                int32_t gap = s[0].t > s[1].b ? s[0].t - s[1].b : 0;
                x[1].dst.t = x[0].dst.t - gap - h;
                x[1].dst.b = x[1].dst.t + h;
                ok = x[1].dst.t >= 0;
            }
        }
        if (ok && on[1]) {
            ok = x[1].dst.t >= 0 && tool_crop(&x[1], k, ch);
        }
        if (ok) {
            xf[0] = x[0];
            xf[1] = x[1];
            return;
        }
    }
    for (k = n; on[0] && k > 1; k--) {
        if (tool_at(&xf[0], &s[0], cw, ch, k)) {
            return;                                                            /* the World Map alone */
        }
    }
}

int ppop_differ(const PpopXf *a, const PpopXf *b)
{
    if (a->n <= 1 && b->n <= 1) {
        return 0;                               /* both the identity (a cleared transform has n 0) */
    }
    if (a->n != b->n) {
        return 1;
    }
    return memcmp(&a->src, &b->src, sizeof a->src) != 0 || memcmp(&a->dst, &b->dst, sizeof a->dst) != 0;
}

int ppop_inv(const PpopXf *xf, int32_t hx, int32_t hy, int32_t *sx, int32_t *sy, int always)
{
    if (xf->n <= 1) {
        return 0;
    }
    if (!always && (hx < xf->dst.l || hx >= xf->dst.r || hy < xf->dst.t || hy >= xf->dst.b)) {
        return 0;
    }
    *sx = xf->src.l + fdiv(hx - xf->dst.l, xf->n);
    *sy = xf->src.t + fdiv(hy - xf->dst.t, xf->n);
    return 1;
}

void ppop_fwd_rect(const PpopXf *xf, const PresentRect *r, PresentRect *out)
{
    PresentRect s;
    memset(out, 0, sizeof *out);
    if (xf->n <= 1 || !r_and(&s, r, &xf->src)) {
        return;
    }
    out->l = xf->dst.l + xf->n * (s.l - xf->src.l);
    out->t = xf->dst.t + xf->n * (s.t - xf->src.t);
    out->r = xf->dst.l + xf->n * (s.r - xf->src.l);
    out->b = xf->dst.t + xf->n * (s.b - xf->src.t);
}

void ppop_inv_rect(const PpopXf *xf, const PresentRect *q, PresentRect *out)
{
    PresentRect d;
    memset(out, 0, sizeof *out);
    if (xf->n <= 1 || !r_and(&d, q, &xf->dst)) {
        return;
    }
    out->l = xf->src.l + (d.l - xf->dst.l) / xf->n;
    out->t = xf->src.t + (d.t - xf->dst.t) / xf->n;
    out->r = xf->src.l + (d.r - xf->dst.l + xf->n - 1) / xf->n;
    out->b = xf->src.t + (d.b - xf->dst.t + xf->n - 1) / xf->n;
}

int ppop_view_rect(const PpopXf *xf, PresentRect *v)
{
    PresentRect o;
    if (xf->n <= 1 || v->l >= v->r || v->t >= v->b || v->l < xf->src.l || v->t < xf->src.t || v->r > xf->src.r ||
        v->b > xf->src.b) {
        return 0;
    }
    ppop_fwd_rect(xf, v, &o);
    *v = o;
    return 1;
}

/* the identity copy of r less hold (up to 4 pieces) */
static void copy_id(const uint32_t *work, uint32_t *view, int32_t cw, const PresentRect *r, const PresentRect *hold)
{
    PresentRect p[4];
    int np = 0;
    int i;
    PresentRect h;
    if (r->l >= r->r || r->t >= r->b) {
        return;
    }
    if (hold == NULL || !r_and(&h, r, hold)) {
        p[np++] = *r;
    } else {
        if (r->t < h.t) {
            p[np] = *r;
            p[np++].b = h.t;
        }
        if (h.b < r->b) {
            p[np] = *r;
            p[np++].t = h.b;
        }
        if (r->l < h.l) {
            p[np] = h;
            p[np].l = r->l;
            p[np++].r = h.l;
        }
        if (h.r < r->r) {
            p[np] = h;
            p[np].l = h.r;
            p[np++].r = r->r;
        }
    }
    for (i = 0; i < np; i++) {
        int32_t y;
        for (y = p[i].t; y < p[i].b; y++) {
            size_t o = (size_t)y * (size_t)cw + (size_t)p[i].l;
            memcpy(view + o, work + o, (size_t)(p[i].r - p[i].l) * sizeof(uint32_t));
        }
    }
}

/* 1 when client point (x, y) lies in one of the exclusions */
static int in_ex(const PresentRect *ex, int nex, int32_t x, int32_t y)
{
    int i;
    for (i = 0; i < nex; i++) {
        if (x >= ex[i].l && x < ex[i].r && y >= ex[i].t && y < ex[i].b) {
            return 1;
        }
    }
    return 0;
}

/* the magnified copy of client rectangle q (inside dst), but for the exclusions' pixels (the identity's, after it) and
 * those whose source lies in hold; a row like the one above it (the same source row, nothing left out of either) is
 * that row copied */
static void copy_mag(const PpopXf *xf, const PresentRect *ex, int nex, const uint32_t *work, uint32_t *view,
                     int32_t cw, const PresentRect *q, const PresentRect *hold)
{
    int32_t n = xf->n;
    int32_t y;
    int32_t prev_sy = -1;
    int prev_full = 0;
    int hrow = 0;
    int32_t hl = 0;
    int32_t hr = 0;
    for (y = q->t; y < q->b; y++) {
        int32_t sy = xf->src.t + (y - xf->dst.t) / n;
        uint32_t *drow = view + (size_t)y * (size_t)cw;
        int erow = 0;
        int i;
        for (i = 0; i < nex; i++) {
            erow = erow || (y >= ex[i].t && y < ex[i].b && ex[i].l < q->r && q->l < ex[i].r);
        }
        if (sy == prev_sy && prev_full && !erow) {
            memcpy(drow + q->l, drow - cw + q->l, (size_t)(q->r - q->l) * sizeof(uint32_t));
            continue;
        }
        prev_sy = sy;
        hrow = hold != NULL && hold->l < hold->r && sy >= hold->t && sy < hold->b;
        if (hrow) {
            hl = hold->l;
            hr = hold->r;
        }
        prev_full = !hrow && !erow;
        {
            const uint32_t *srow = work + (size_t)sy * (size_t)cw;
            int32_t x = q->l;
            int32_t rel = x - xf->dst.l;
            int32_t sx = xf->src.l + rel / n;
            int32_t ph = rel % n;              /* the pixel's place in its block */
            for (; x < q->r; x++) {
                if ((!hrow || sx < hl || sx >= hr) && (!erow || !in_ex(ex, nex, x, y))) {
                    drow[x] = srow[sx];
                }
                if (++ph == n) {
                    ph = 0;
                    sx++;
                }
            }
        }
    }
}

void ppop_copy(const PpopXf *xf, const PresentRect *ex, int nex, const uint32_t *work, uint32_t *view, int32_t cw,
               int32_t ch, const PresentRect *e, const PresentRect *hold)
{
    PresentRect r = *e;
    PresentRect q;
    PresentRect h;
    const PresentRect *hp = NULL;
    int i;
    present_rect_clip(&r, cw, ch);
    if (r.l >= r.r || r.t >= r.b || work == NULL || view == NULL) {
        return;
    }
    if (hold != NULL && hold->l < hold->r && hold->t < hold->b) {
        h = *hold;
        hp = &h;
    }
    if (xf->n <= 1 || !r_and(&q, &r, &xf->dst)) {
        copy_id(work, view, cw, &r, hp);
        return;
    }
    {
        PresentRect p;
        p = r;                                  /* above dst */
        p.b = q.t;
        copy_id(work, view, cw, &p, hp);
        p = r;                                  /* below */
        p.t = q.b;
        copy_id(work, view, cw, &p, hp);
        p = q;                                  /* beside, within its rows */
        p.l = r.l;
        p.r = q.l;
        copy_id(work, view, cw, &p, hp);
        p = q;
        p.l = q.r;
        p.r = r.r;
        copy_id(work, view, cw, &p, hp);
    }
    copy_mag(xf, ex, nex, work, view, cw, &q, hp);
    for (i = 0; i < nex; i++) {
        PresentRect x;
        if (r_and(&x, &q, &ex[i])) {
            copy_id(work, view, cw, &x, hp);
        }
    }
}

int ppop_damage(const PpopXf *xf, const PresentRect *ex, int nex, const PresentRect *o, PresentRect *out)
{
    int n = 0;
    int i;
    PresentRect q;
    if (o->l >= o->r || o->t >= o->b) {
        return 0;
    }
    if (xf->n <= 1 || !r_and(&q, o, &xf->dst)) {
        out[n++] = *o;
    } else {
        PresentRect p;
        p = *o;
        p.b = q.t;
        if (p.t < p.b) {
            out[n++] = p;
        }
        p = *o;
        p.t = q.b;
        if (p.t < p.b) {
            out[n++] = p;
        }
        p = q;
        p.l = o->l;
        p.r = q.l;
        if (p.l < p.r) {
            out[n++] = p;
        }
        p = q;
        p.l = q.r;
        p.r = o->r;
        if (p.l < p.r) {
            out[n++] = p;
        }
        for (i = 0; i < nex; i++) {
            PresentRect x;
            if (r_and(&x, &q, &ex[i])) {
                out[n++] = x;
            }
        }
    }
    if (xf->n > 1) {
        PresentRect m;
        ppop_fwd_rect(xf, o, &m);
        if (m.l < m.r && m.t < m.b) {
            out[n++] = m;
        }
    }
    return n;
}

/* ---- MODERN-48 (ppop.h) ---- */
void ppop_layout(const PpopXf *xf, const PresentLayout *L, PresentLayout *out)
{
    *out = *L;
    if (xf->n <= 1) {
        return;
    }
    out->sw = L->sw * xf->n;
    out->sh = L->sh * xf->n;
    out->ox = xf->dst.l + xf->n * (L->ox - xf->src.l);
    out->oy = xf->dst.t + xf->n * (L->oy - xf->src.t);
    out->kx = L->kx * xf->n;
    out->ky = L->ky * xf->n;
}

static int32_t floor_div64(int64_t a, int64_t b)
{
    return (int32_t)(a >= 0 ? a / b : -((-a + b - 1) / b));
}

int ppop_frame_rect(const PresentLayout *L, const PresentRect *c, PresentRect *fr)
{
    memset(fr, 0, sizeof *fr);
    if (L->sw <= 0 || L->sh <= 0 || c->l >= c->r || c->t >= c->b) {
        return 0;
    }
    fr->l = floor_div64((int64_t)(c->l - L->ox) * L->w, L->sw);
    fr->t = floor_div64((int64_t)(c->t - L->oy) * L->h, L->sh);
    fr->r = -floor_div64(-(int64_t)(c->r - L->ox) * L->w, L->sw);
    fr->b = -floor_div64(-(int64_t)(c->b - L->oy) * L->h, L->sh);
    present_rect_clip(fr, L->w, L->h);
    if (fr->l >= fr->r || fr->t >= fr->b) {
        memset(fr, 0, sizeof *fr);
        return 0;
    }
    return 1;
}

void ppop_copy_less(const uint32_t *from, uint32_t *view, int32_t cw, int32_t ch, const PresentRect *q,
                    const PresentRect *ex, int nex)
{
    PresentRect r = *q;
    int32_t y;
    present_rect_clip(&r, cw, ch);
    if (r.l >= r.r || r.t >= r.b || from == NULL || view == NULL) {
        return;
    }
    for (y = r.t; y < r.b; y++) {
        size_t o = (size_t)y * (size_t)cw;
        int erow = 0;
        int i;
        for (i = 0; i < nex; i++) {
            erow = erow || (y >= ex[i].t && y < ex[i].b && ex[i].l < r.r && r.l < ex[i].r);
        }
        if (!erow) {
            memcpy(view + o + r.l, from + o + r.l, (size_t)(r.r - r.l) * sizeof(uint32_t));
        } else {
            int32_t x;
            for (x = r.l; x < r.r; x++) {
                if (!in_ex(ex, nex, x, y)) {
                    view[o + (size_t)x] = from[o + (size_t)x];
                }
            }
        }
    }
}
