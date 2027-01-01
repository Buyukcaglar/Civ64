/*
 * rgn.c - rectangles and rectangle-list regions of the Win16 emulation (portable C): visible
 * regions, update regions and clip regions (prompt 5.5 "Window model", "Device contexts").
 *
 * A region is a list of disjoint, non-empty half-open rectangles.  Union subtracts the new
 * rectangle from the list first, so the list stays disjoint.  A list that would exceed
 * W16_RGN_MAX rectangles is replaced by its bounding box, which is logged (choice: a superset,
 * so painting may cover more than the exact region; no run of the game has reached it).  Inside
 * the observer (an observer query's visible region, extension D3a) the replacement is counted in
 * the presentation diagnostics instead of logged (ext-d1-draft-A.md 5.3: no host_log).
 */
#include "host.h"
#include "w16_int.h"
#include "w16_obs.h"

int w16_rect_empty(const W16Rect *a)
{
    return a->l >= a->r || a->t >= a->b;
}

int w16_rect_intersect(W16Rect *out, const W16Rect *a, const W16Rect *b)
{
    W16Rect o;
    o.l = a->l > b->l ? a->l : b->l;
    o.t = a->t > b->t ? a->t : b->t;
    o.r = a->r < b->r ? a->r : b->r;
    o.b = a->b < b->b ? a->b : b->b;
    if (o.l >= o.r || o.t >= o.b) {
        o.l = o.t = o.r = o.b = 0;
        *out = o;
        return 0;
    }
    *out = o;
    return 1;
}

void w16_rect_read(vptr_t p, W16Rect *out)
{
    out->l = mem_rds16(p);
    out->t = mem_rds16(fp_add(p, 2u));
    out->r = mem_rds16(fp_add(p, 4u));
    out->b = mem_rds16(fp_add(p, 6u));
}

void w16_rect_write(vptr_t p, const W16Rect *r)
{
    mem_wr16(p, (uint16_t)r->l);
    mem_wr16(fp_add(p, 2u), (uint16_t)r->t);
    mem_wr16(fp_add(p, 4u), (uint16_t)r->r);
    mem_wr16(fp_add(p, 6u), (uint16_t)r->b);
}

void rgn_clear(W16Rgn *g)
{
    g->n = 0;
}

void rgn_set(W16Rgn *g, const W16Rect *r)
{
    g->n = 0;
    if (!w16_rect_empty(r)) {
        g->r[0] = *r;
        g->n = 1;
    }
}

void rgn_copy(W16Rgn *dst, const W16Rgn *src)
{
    int i;
    dst->n = src->n;
    for (i = 0; i < src->n; i++) {
        dst->r[i] = src->r[i];
    }
}

int rgn_empty(const W16Rgn *g)
{
    return g->n == 0;
}

void rgn_bounds(const W16Rgn *g, W16Rect *out)
{
    int i;
    W16Rect b;
    if (g->n == 0) {
        out->l = out->t = out->r = out->b = 0;
        return;
    }
    b = g->r[0];
    for (i = 1; i < g->n; i++) {
        if (g->r[i].l < b.l) {
            b.l = g->r[i].l;
        }
        if (g->r[i].t < b.t) {
            b.t = g->r[i].t;
        }
        if (g->r[i].r > b.r) {
            b.r = g->r[i].r;
        }
        if (g->r[i].b > b.b) {
            b.b = g->r[i].b;
        }
    }
    *out = b;
}

/* the list became too long: keep the bounding box */
static void overflow(W16Rgn *g)
{
    W16Rect b;
    rgn_bounds(g, &b);
#if CIV_OBSERVER
    if (w16_obs_depth != 0) {
        w16_obs_rgn_overflow();               /* a query's region: counted, not logged */
        rgn_set(g, &b);
        return;
    }
#endif
    host_log("w16: region exceeds 256 rectangles; replaced by its bounding box");
    rgn_set(g, &b);
}

static void push(W16Rgn *g, const W16Rect *r)
{
    if (w16_rect_empty(r)) {
        return;
    }
    if (g->n == W16_RGN_MAX) {
        overflow(g);
        /* the bounding box contains r's region of interest only if r lies inside it; grow it */
        if (g->n == 1) {
            W16Rect *b = &g->r[0];
            if (r->l < b->l) {
                b->l = r->l;
            }
            if (r->t < b->t) {
                b->t = r->t;
            }
            if (r->r > b->r) {
                b->r = r->r;
            }
            if (r->b > b->b) {
                b->b = r->b;
            }
            return;
        }
    }
    g->r[g->n++] = *r;
}

void rgn_and_rect(W16Rgn *g, const W16Rect *r)
{
    int i;
    int k = 0;
    for (i = 0; i < g->n; i++) {
        W16Rect o;
        if (w16_rect_intersect(&o, &g->r[i], r)) {
            g->r[k++] = o;
        }
    }
    g->n = k;
}

void rgn_and(W16Rgn *g, const W16Rgn *h)
{
    /* the pieces g[i] & h[j] are disjoint because both lists are */
    static W16Rgn out;
    int i;
    int j;
    out.n = 0;
    for (i = 0; i < g->n; i++) {
        for (j = 0; j < h->n; j++) {
            W16Rect o;
            if (w16_rect_intersect(&o, &g->r[i], &h->r[j])) {
                push(&out, &o);
            }
        }
    }
    rgn_copy(g, &out);
}

/* a minus r as up to four disjoint pieces appended to out */
static void cut(W16Rgn *out, const W16Rect *a, const W16Rect *r)
{
    W16Rect x;
    W16Rect p;
    if (!w16_rect_intersect(&x, a, r)) {
        push(out, a);
        return;
    }
    /* above */
    p.l = a->l;
    p.r = a->r;
    p.t = a->t;
    p.b = x.t;
    push(out, &p);
    /* below */
    p.t = x.b;
    p.b = a->b;
    push(out, &p);
    /* left and right of the intersection band */
    p.t = x.t;
    p.b = x.b;
    p.l = a->l;
    p.r = x.l;
    push(out, &p);
    p.l = x.r;
    p.r = a->r;
    push(out, &p);
}

void rgn_sub_rect(W16Rgn *g, const W16Rect *r)
{
    static W16Rgn out;
    int i;
    if (w16_rect_empty(r)) {
        return;
    }
    out.n = 0;
    for (i = 0; i < g->n; i++) {
        cut(&out, &g->r[i], r);
    }
    rgn_copy(g, &out);
}

void rgn_or_rect(W16Rgn *g, const W16Rect *r)
{
    if (w16_rect_empty(r)) {
        return;
    }
    rgn_sub_rect(g, r);
    push(g, r);
}

void rgn_offset(W16Rgn *g, int dx, int dy)
{
    int i;
    for (i = 0; i < g->n; i++) {
        g->r[i].l = (int16_t)(g->r[i].l + dx);
        g->r[i].r = (int16_t)(g->r[i].r + dx);
        g->r[i].t = (int16_t)(g->r[i].t + dy);
        g->r[i].b = (int16_t)(g->r[i].b + dy);
    }
}

int rgn_has_point(const W16Rgn *g, int x, int y)
{
    int i;
    for (i = 0; i < g->n; i++) {
        if (x >= g->r[i].l && x < g->r[i].r && y >= g->r[i].t && y < g->r[i].b) {
            return 1;
        }
    }
    return 0;
}
