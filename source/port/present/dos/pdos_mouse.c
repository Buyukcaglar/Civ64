/*
 * pdos_mouse.c - the DOS profile's mouse conversion (pdos_mouse.h; extension D4c1; design
 * docs/verify/ext-d1-draft-C.md C.14).  Pure arithmetic, and the window reads through w16q_* only (under
 * CIV_OBSERVER; P0: nothing is written to the emulation).  Portable C.
 */
#include <stddef.h>
#include <stdint.h>

#include "pdos_mouse.h"
#include "w16_obs.h"

int32_t pdos_mouse_ceil16(int32_t l)
{
    /* ceil(16 L / 10) = ceil(8 L / 5) = floor((8 L + 4) / 5) for L >= 0 (C.14.2 class P) */
    return l < 0 ? -1 : (8 * l + 4) / 5;
}

int32_t pdos_mouse_scale(int32_t l)
{
    /* ScaleLogicalX / Y 11E8:0D81 / 0DA8: (long) v * 160 / 100 (idiv; v >= 0 here, so the floor) */
    return l < 0 ? -1 : (int32_t)(((int64_t)l * 160) / 100);
}

int32_t pdos_mouse_back_p(int32_t d)
{
    /* PollMouseClick 1108:0169..018F: (int16)(LOWORD(lParam) * 10), then idiv by 16 (truncating to 0) */
    int16_t v = (int16_t)(uint16_t)((uint32_t)d * 10u);
    return (int32_t)v / 16;
}

int32_t pdos_mouse_back_w(int32_t d)
{
    /* WaitForKeyOrClick 1038:0CB6..0CE2: (uint16)(LOWORD(lParam) * 10) >> 4 */
    uint16_t v = (uint16_t)((uint32_t)d * 10u);
    return (int32_t)(v >> 4);
}

int32_t pdos_mouse_device(int cls, int32_t l)
{
    switch (cls) {
    case PDOS_I5_P:
    case PDOS_I5_W:
        return pdos_mouse_ceil16(l);
    case PDOS_I5_S:
        return pdos_mouse_scale(l);
    default:
        return -1;
    }
}

int pdos_mouse_centre(const PdosMRect *r, int n, int32_t *x, int32_t *y)
{
    int i;
    int best = -1;
    int64_t area = 0;
    for (i = 0; i < n; i++) {
        int64_t a;
        if (r[i].r <= r[i].l || r[i].b <= r[i].t) {
            continue;
        }
        a = (int64_t)(r[i].r - r[i].l) * (int64_t)(r[i].b - r[i].t);
        if (a > area) {
            area = a;
            best = i;
        }
    }
    if (best < 0) {
        return 0;
    }
    *x = r[best].l + (r[best].r - r[best].l) / 2;
    *y = r[best].t + (r[best].b - r[best].t) / 2;
    return 1;
}

int pdos_mouse_in(const PdosMRect *r, int n, int32_t x, int32_t y)
{
    int i;
    for (i = 0; i < n; i++) {
        if (x >= r[i].l && x < r[i].r && y >= r[i].t && y < r[i].b) {
            return 1;
        }
    }
    return 0;
}

int pdos_mouse_sub(PdosMRect *r, int n, int cap, const PdosMRect *s)
{
    static PdosMRect t[PDOS_MRECTS];
    int m = 0;
    int i;
    if (cap > PDOS_MRECTS) {
        cap = PDOS_MRECTS;
    }
    for (i = 0; i < n; i++) {
        PdosMRect a = r[i];
        PdosMRect p[4];
        int k = 0;
        int j;
        if (a.r <= a.l || a.b <= a.t) {
            continue;                                       /* empty: nothing to keep */
        }
        if (s->r <= s->l || s->b <= s->t || s->r <= a.l || s->l >= a.r || s->b <= a.t || s->t >= a.b) {
            p[k++] = a;                                     /* apart */
        } else {
            int32_t t0 = s->t > a.t ? s->t : a.t;
            int32_t b0 = s->b < a.b ? s->b : a.b;
            if (s->t > a.t) {                               /* above s */
                p[k] = a;
                p[k].b = s->t;
                k++;
            }
            if (s->b < a.b) {                               /* below s */
                p[k] = a;
                p[k].t = s->b;
                k++;
            }
            if (s->l > a.l) {                               /* left of s, beside it */
                p[k].l = a.l;
                p[k].r = s->l;
                p[k].t = t0;
                p[k].b = b0;
                k++;
            }
            if (s->r < a.r) {                               /* right of s */
                p[k].l = s->r;
                p[k].r = a.r;
                p[k].t = t0;
                p[k].b = b0;
                k++;
            }
        }
        for (j = 0; j < k && m < cap; j++) {
            t[m++] = p[j];
        }
    }
    for (i = 0; i < m; i++) {
        r[i] = t[i];
    }
    return m;
}

const char *pdos_mouse_class_name(int cls)
{
    switch (cls) {
    case PDOS_I5_X:
        return "position irrelevant";
    case PDOS_I5_C:
        return "control rectangle";
    case PDOS_I5_P:
        return "ceil(16L/10), signed";
    case PDOS_I5_W:
        return "ceil(16L/10), unsigned";
    case PDOS_I5_S:
        return "floor(1.6L)";
    case PDOS_I5_A:
        return "virtual-screen point";        /* extension D6f */
    default:
        return "-";
    }
}

#if CIV_OBSERVER
static W16qRgn g_rgn;                /* about 4 KB: kept off the stack */
static PdosMRect g_rect[PDOS_MRECTS];

static int rects(void)
{
    int i;
    int n = g_rgn.n < 0 ? 0 : (g_rgn.n > PDOS_MRECTS ? PDOS_MRECTS : g_rgn.n);
    for (i = 0; i < n; i++) {
        g_rect[i].l = g_rgn.r[i].l;
        g_rect[i].t = g_rgn.r[i].t;
        g_rect[i].r = g_rgn.r[i].r;
        g_rect[i].b = g_rgn.r[i].b;
    }
    return n;
}

static int out16(int32_t x, int32_t y, int16_t *sx, int16_t *sy)
{
    if (x < INT16_MIN || x > INT16_MAX || y < INT16_MIN || y > INT16_MAX) {
        return 0;
    }
    *sx = (int16_t)x;
    *sy = (int16_t)y;
    return 1;
}

/* class C: the region less the windows above hwnd at each level, its higher siblings and then its
 * ancestors' (vis_region keeps a child's higher siblings unless WS_CLIPSIBLINGS; the hit test takes the
 * topmost window at a point) */
static int above(uint16_t hwnd, int n)
{
    uint16_t c = hwnd;
    uint16_t desk = w16q_desktop();
    int depth = 0;
    while (c != 0u && c != desk && n > 0 && depth++ < 32) {
        W16qWnd w;
        uint16_t s;
        int k = 0;
        if (!w16q_wnd(c, &w)) {
            break;
        }
        for (s = w16q_wnd_first(w.parent); s != 0u && s != c && k < 4096; s = w16q_wnd_next(s), k++) {
            W16qWnd sw;
            if (w16q_wnd(s, &sw) && sw.visible) {
                PdosMRect q;
                q.l = sw.wr.l;
                q.t = sw.wr.t;
                q.r = sw.wr.r;
                q.b = sw.wr.b;
                n = pdos_mouse_sub(g_rect, n, PDOS_MRECTS, &q);
            }
        }
        c = w.parent;
    }
    return n;
}
#endif

int pdos_mouse_point(int cls, uint16_t hwnd, int32_t lx, int32_t ly, int16_t *sx, int16_t *sy)
{
#if CIV_OBSERVER
    int32_t ox = 0;
    int32_t oy = 0;
    int32_t x;
    int32_t y;
    int n;
    if (hwnd == 0u) {
        return 0;
    }
    if (cls == PDOS_I5_C) {
        if (w16q_wnd_vis(hwnd, &g_rgn) != 0) {
            return 0;
        }
        n = above(hwnd, rects());
        return pdos_mouse_centre(g_rect, n, &x, &y) && out16(x, y, sx, sy);
    }
    if (w16q_wnd_client_vis(hwnd, &ox, &oy, &g_rgn) != 0) {
        return 0;
    }
    n = rects();
    if (cls == PDOS_I5_X) {
        W16qWnd w;
        if (!w16q_wnd(hwnd, &w)) {
            return 0;
        }
        x = w.cr.l + (w.cr.r - w.cr.l) / 2;
        y = w.cr.t + (w.cr.b - w.cr.t) / 2;
        if (!pdos_mouse_in(g_rect, n, x, y) && !pdos_mouse_centre(g_rect, n, &x, &y)) {
            return 0;
        }
        return out16(x, y, sx, sy);
    }
    x = pdos_mouse_device(cls, lx);
    y = pdos_mouse_device(cls, ly);
    if (x < 0 || y < 0) {
        return 0;
    }
    x += ox;
    y += oy;
    return pdos_mouse_in(g_rect, n, x, y) && out16(x, y, sx, sy);
#else
    (void)cls;
    (void)hwnd;
    (void)lx;
    (void)ly;
    (void)sx;
    (void)sy;
    return 0;
#endif
}
