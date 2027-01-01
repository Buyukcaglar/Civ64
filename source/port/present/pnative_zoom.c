/*
 * pnative_zoom.c - unit ZF: the zoomed map of the Amiga and Atari ST play pages at the host's resolution
 * (pnative_zoom.h).  Portable C.
 */
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "host.h"
#include "pnative_zoom.h"

#define PNZ_BANDS 64
#define PNZ_PAR_PX 65536

typedef struct PnzJob {
    const PNativeZoom *z;
    const PresentLayout *L;
    uint32_t *view;
    PresentRect r;             /* client */
    PresentTaps tx, ty;        /* field pixels, relative to (x0, y0) */
    const uint8_t *ok;         /* page pixels that show the map (z->page_w a row) */
    int nb;
} PnzJob;

static void band(void *arg, int k)
{
    const PnzJob *p = (const PnzJob *)arg;
    const PNativeZoom *z = p->z;
    const PresentLayout *L = p->L;
    int32_t h = p->r.b - p->r.t;
    int32_t hy = p->r.t + (int32_t)((int64_t)h * k / p->nb);
    int32_t b = p->r.t + (int32_t)((int64_t)h * (k + 1) / p->nb);
    for (; hy < b; hy++) {
        const uint8_t *ok = p->ok + (size_t)((int64_t)(hy - L->oy) * L->h / L->sh) * (size_t)z->page_w;
        uint32_t *d = p->view + (size_t)hy * (size_t)L->cw;
        int32_t dy = hy - p->r.t;
        int32_t hx;
        for (hx = p->r.l; hx < p->r.r; hx++) {
            int32_t dx = hx - p->r.l;
            uint64_t cr = 0u;
            uint64_t cg = 0u;
            uint64_t cb = 0u;
            int32_t i;
            int32_t j;
            if (!ok[(int64_t)(hx - L->ox) * L->w / L->sw]) {
                continue;
            }
            for (j = p->ty.off[dy]; j < p->ty.off[dy + 1]; j++) {
                int32_t fy = z->y0 + p->ty.idx[j];
                const uint8_t *s;
                fy = fy < 0 ? 0 : (fy >= z->field_h ? z->field_h - 1 : fy);
                s = z->field + (size_t)fy * (size_t)z->field_w;
                for (i = p->tx.off[dx]; i < p->tx.off[dx + 1]; i++) {
                    int32_t fx = z->x0 + p->tx.idx[i];
                    uint64_t w = (uint64_t)p->tx.wt[i] * p->ty.wt[j];
                    uint32_t c;
                    fx = fx < 0 ? 0 : (fx >= z->field_w ? z->field_w - 1 : fx);
                    c = z->pal[s[fx]];
                    cr += w * ((c >> 16) & 0xFFu);
                    cg += w * ((c >> 8) & 0xFFu);
                    cb += w * (c & 0xFFu);
                }
            }
            d[hx] = (uint32_t)(((cr + 0x80000000u) >> 32) << 16) | (uint32_t)(((cg + 0x80000000u) >> 32) << 8) |
                    (uint32_t)((cb + 0x80000000u) >> 32);
        }
    }
}

/* ok[y][x] for the page rows [t, b): the page pixel and those around it (inside the map) show the zoomed map's */
static void shows_map(const PNativeZoom *z, const PresentFrame *f, uint8_t *eq, uint8_t *ok, int32_t t, int32_t b)
{
    int32_t w = z->page_w;
    int32_t t1 = t - 1 < z->map_y ? z->map_y : t - 1;
    int32_t b1 = b + 1 > z->page_h ? z->page_h : b + 1;
    int32_t x;
    int32_t y;
    for (y = t1; y < b1; y++) {
        const uint32_t *px = f->px + (size_t)y * (size_t)w;
        const uint8_t *pg = z->page + (size_t)y * (size_t)w;
        uint8_t *e = eq + (size_t)y * (size_t)w;
        for (x = z->map_x; x < w; x++) {
            e[x] = (uint8_t)(((px[x] ^ z->pal[pg[x]]) & 0xFFFFFFu) == 0u);
        }
    }
    for (y = t; y < b; y++) {
        int32_t y0 = y > t1 ? y - 1 : y;
        int32_t y1 = y + 1 < b1 ? y + 1 : y;
        const uint8_t *e0 = eq + (size_t)y0 * (size_t)w;
        const uint8_t *e1 = eq + (size_t)y * (size_t)w;
        const uint8_t *e2 = eq + (size_t)y1 * (size_t)w;
        uint8_t *o = ok + (size_t)y * (size_t)w;
        memset(o, 0, (size_t)z->map_x);
        for (x = z->map_x; x < w; x++) {
            int32_t l = x > z->map_x ? x - 1 : x;
            int32_t r = x + 1 < w ? x + 1 : x;
            o[x] = (uint8_t)(e0[l] & e0[x] & e0[r] & e1[l] & e1[x] & e1[r] & e2[l] & e2[x] & e2[r]);
        }
    }
}

void pnative_zoom_draw(const PNativeZoom *z, const PresentFrame *f, const PresentLayout *L, uint32_t *view,
                       const PresentRect *r)
{
    static uint8_t *mask;      /* two planes of the page's size */
    static size_t cap;
    size_t n = (size_t)z->page_w * (size_t)z->page_h;
    PresentRect m;
    PnzJob p;
    if (f == NULL || f->px == NULL || view == NULL || f->w != z->page_w || f->h != z->page_h || L->w != f->w ||
        L->h != f->h || L->sw < L->w || L->sh < L->h) {
        return;                /* (a page reduced to fit a small window stays as it is) */
    }
    m.l = z->map_x;
    m.t = z->map_y;
    m.r = z->page_w;
    m.b = z->page_h;
    present_host_rect_inner(L, &m, &p.r);
    p.r.l = p.r.l > r->l ? p.r.l : r->l;
    p.r.t = p.r.t > r->t ? p.r.t : r->t;
    p.r.r = p.r.r < r->r ? p.r.r : r->r;
    p.r.b = p.r.b < r->b ? p.r.b : r->b;
    if (present_rect_empty(&p.r)) {
        return;
    }
    if (2u * n > cap) {
        host_free(mask);
        mask = (uint8_t *)host_alloc(2u * n);
        cap = mask != NULL ? 2u * n : 0u;
        if (mask == NULL) {
            return;
        }
    }
    shows_map(z, f, mask, mask + n, (int32_t)((int64_t)(p.r.t - L->oy) * L->h / L->sh),
              (int32_t)((int64_t)(p.r.b - 1 - L->oy) * L->h / L->sh) + 1);
    p.z = z;
    p.L = L;
    p.view = view;
    p.ok = mask + n;
    /* client column hx covers the page's [(hx - ox) w / sw, (hx + 1 - ox) w / sw), so the field's
     * [((hx - ox) w - map_x sw) zq, ... + w zq) / (sw zp) from x0 on; likewise the rows */
    present_axis_taps_at(&p.tx, (int64_t)L->w * z->zq, (int64_t)L->sw * z->zp,
                         ((int64_t)(p.r.l - L->ox) * L->w - (int64_t)z->map_x * L->sw) * z->zq, p.r.r - p.r.l);
    present_axis_taps_at(&p.ty, (int64_t)L->h * z->zq, (int64_t)L->sh * z->zp,
                         ((int64_t)(p.r.t - L->oy) * L->h - (int64_t)z->map_y * L->sh) * z->zq, p.r.b - p.r.t);
    p.nb = 1;
    if (host_par_threads() > 1 && (int64_t)(p.r.r - p.r.l) * (p.r.b - p.r.t) >= PNZ_PAR_PX) {
        p.nb = host_par_threads() * 2;
        p.nb = p.nb > PNZ_BANDS ? PNZ_BANDS : p.nb;
        p.nb = p.nb > p.r.b - p.r.t ? p.r.b - p.r.t : p.nb;
        host_par_run(p.nb, band, &p);
    } else {
        band(&p, 0);
    }
    present_taps_free(&p.tx);
    present_taps_free(&p.ty);
}
