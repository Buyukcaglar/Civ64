/*
 * pmap_smrect.c - the World Map's view rectangle at map zoom levels -1 and +1 (extension MZW, the user's request of
 * 2026-10-16 on D6d-6: "the world map's coverage area rectangle shall change along with the zoom level also";
 * ext-MZW-record.md).  Portable C (prompt 1).
 *
 * The core's World Map (DrawSmTiles 1210:09B4; nothing while its data's visible flag is 0, 1210:0A00) copies its
 * image to the window, with the east-west wrap copy 80 s to one side (1210:0F42), and frames the main map's view
 * with a white brush (0xFFFFFF, 1210:1092) by FrameRect (1210:10C1) of g_smMapViewFrame 1420:B3CC widened by 2 to the
 * right and the bottom (1210:108A); PlotSmMapSquare 1210:07AE blits single squares (the blink, a moved unit's
 * squares).  All of it goes straight to the window, so the pixels under the frame are lost on the
 * virtual screen.  At levels -1 and +1 the map window shows another area than the core's view (the layer:
 * Xo..Xo+Wl, Yo..Yo+Hl, pmap_layer.c), and the rectangle is to show that area instead (larger at -1, smaller at +1);
 * at level 0 nothing here acts.
 *
 * Method (presentation only; the core, its window and the virtual screen are untouched, P0):
 * * Under (the pixels without the core's frame).  At every OBS_DRAW event on the World Map window's client (its
 *   DC's window, on the screen) except FrameRect, the changed pixels are copied from the virtual screen into a
 *   client-sized index image, `under`, and marked known and not framed; at a FrameRect event the border pixels of its
 *   rectangle that now hold the brush's colour (the ink) are marked framed (the core's frame is their last writer),
 *   and `under` keeps what was there before.  So `under` holds the World Map as the core drew it without its frames.
 * * The patch.  At levels -1 and +1 while the layer is live, every visible client pixel of the World Map (its
 *   visible region, less what menus' popups and a move or size outline cover, as the layer's) is written into the
 *   Windows profile's frame (S1's g_win, XRGB through the core palette): the zoom rectangle's border in the ink,
 *   else `under` where framed and known, else the virtual screen's own pixel (a copy of the client kept at the draws
 *   and the core presents).  The DOS profile's A frame copies g_win (pdos_compose), so both profiles show it (until
 *   D6e draws the World Map in DOS art: rebase note).  The frame's damage, the DOS composition's core damage and the
 *   layer's restore rectangle (re-scaled at the next show) cover the client.  A patch is made at a core present
 *   whose rectangle meets the client, and whenever the rectangle, the level or the World Map's geometry changed (a
 *   zoom, a view, a resize); leaving -1 or +1 writes the screen's pixels back once.  So g_win is the RGB conversion
 *   of the virtual screen (S1's relation) except the pixels the patch replaces (pmap_smrect_owns: the harness's
 *   relation check admits exactly those).
 * * The rectangle.  The World Map's image origin is ox = fl - viewLeft * s, oy = ft - viewTop * s (DrawSmTiles
 *   1210:0EBD); world pixel X lies at ox + X s / 32.  The layer's area [Xo, Xo + Wl) x [Yo, Yo + Hl) becomes
 *   [l, r) x [t, b) (floor, ceil; rows clipped to the world's 50), framed as the core frames its view: FrameRect of
 *   (l, t, r + 2, b + 2), i.e. the border at x = l, x = r + 1, y = t, y = b + 1 (1210:108A..10C1).  At level 0 that
 *   formula gives the core's own frame.  East-west each border pixel is drawn at x and x +- 80 s (the image's wrap).
 *
 * Every read is a w16q_* query inside the observer's guard: the small map (pmap_smmap_read) and the virtual screen at
 * the World Map's draw events and at every core present, kept for pmap_layer_update's evaluation (pmap_layer.c reads
 * nothing of the emulation; a zoom by key, wheel or menu is shown at the next show with the kept small map, which
 * every change of the World Map or of what covers it refreshes through a core present).  Nothing is written to the
 * emulation and no random number is drawn.
 */
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "dos/pdos_aplay.h"                /* extension D6e: the DOS small map's zoom area */
#include "dos/pdos_compose.h"
#include "host.h"
#include "observe.h"
#include "pmap_int.h"
#include "present.h"
#include "w16_obs.h"
#include "dosx/pdosx_route.h"            /* MODERN-52: the DOS profile's instances (after the DOS headers) */

#if CIV_OBSERVER

#define F_KNOWN 1u                         /* under holds the pixel */
#define F_FRAMED 2u                        /* the core's FrameRect is its last writer */

static struct {
    int32_t cw, ch;                        /* the buffers' client size */
    uint8_t *under;
    uint8_t *flags;
    uint8_t *out;                          /* scratch: the zoom rectangle's border pixels */
    uint8_t *scr;                          /* the client's pixels on the virtual screen as last taken */
    int32_t sw, sh;                        /* the virtual screen's size then (0: not taken) */
    int ink_set;
    uint8_t ink;                           /* the core's frame colour (the index its white brush drew) */
    /* the last patch: whether it drew, and what it drew from */
    int patched;
    PresentRect rect;                      /* the zoom rectangle (client: l, t, r + 2, b + 2) */
    int32_t cx, cy;                        /* the client's screen origin */
    int level;
    PmapSmMap sm;                          /* the small map as last read (inside the guard) */
    int sm_ok;
    const uint8_t *test_screen;            /* pmap_smrect_test_screen */
    int32_t test_w, test_h;
    PmapSmRectDiag d;
} g_s;

void pmap_smrect_reset(void)
{
    host_free(g_s.under);
    host_free(g_s.flags);
    host_free(g_s.out);
    host_free(g_s.scr);
    memset(&g_s, 0, sizeof g_s);
}

void pmap_smrect_test_screen(const uint8_t *px, int32_t w, int32_t h)
{
    g_s.test_screen = px;
    g_s.test_w = w;
    g_s.test_h = h;
}

const PmapSmRectDiag *pmap_smrect_diag(void)
{
    return &g_s.d;
}

static const uint8_t *screen_now(int32_t *w, int32_t *h)
{
    if (g_s.test_screen != NULL) {
        *w = g_s.test_w;
        *h = g_s.test_h;
        return g_s.test_screen;
    }
    return w16q_screen(w, h);
}

/* the buffers for a cw x ch client (a new size: nothing known) */
static int buffers(int32_t cw, int32_t ch)
{
    size_t n;
    if (cw == g_s.cw && ch == g_s.ch && g_s.under != NULL) {
        return 1;
    }
    host_free(g_s.under);
    host_free(g_s.flags);
    host_free(g_s.out);
    host_free(g_s.scr);
    g_s.under = NULL;
    g_s.flags = NULL;
    g_s.out = NULL;
    g_s.scr = NULL;
    g_s.cw = 0;
    g_s.ch = 0;
    g_s.sw = 0;
    g_s.sh = 0;
    if (cw < 1 || ch < 1 || cw > 4096 || ch > 4096) {
        return 0;
    }
    n = (size_t)cw * (size_t)ch;
    g_s.under = (uint8_t *)host_alloc(n);
    g_s.flags = (uint8_t *)host_alloc(n);
    g_s.out = (uint8_t *)host_alloc(n);
    g_s.scr = (uint8_t *)host_alloc(n);
    memset(g_s.flags, 0, n);
    g_s.cw = cw;
    g_s.ch = ch;
    return 1;
}

static void take_smmap(void);

/* the client rectangle c (client coordinates, inside the client and the screen) of the screen into g_s.scr */
static void keep_screen(const uint8_t *scr, int32_t sw, int32_t sh, const PresentRect *c)
{
    int32_t y;
    for (y = c->t; y < c->b; y++) {
        memcpy(g_s.scr + (size_t)y * (size_t)g_s.cw + (size_t)c->l,
               scr + (size_t)(y + g_s.sm.cy) * (size_t)sw + (size_t)(c->l + g_s.sm.cx), (size_t)(c->r - c->l));
    }
    g_s.sw = sw;
    g_s.sh = sh;
}

/* the client rectangle c (client coordinates) clipped to the client and to a sw x sh screen */
static void clip_client(PresentRect *c, int32_t sw, int32_t sh)
{
    const PmapSmMap *sm = &g_s.sm;
    present_rect_clip(c, sm->cw, sm->ch);
    if (c->l < -sm->cx) {
        c->l = -sm->cx;
    }
    if (c->t < -sm->cy) {
        c->t = -sm->cy;
    }
    if (c->r > sw - sm->cx) {
        c->r = sw - sm->cx;
    }
    if (c->b > sh - sm->cy) {
        c->b = sh - sm->cy;
    }
}

/* ---- the events: under and the framed pixels ------------------------------------------------------ */
void pmap_smrect_event(const ObsEvent *e)
{
    const ObsDraw *d;
    const PmapSmMap *sm = &g_s.sm;
    const uint8_t *scr;
    int32_t sw = 0;
    int32_t sh = 0;
    PresentRect c;
    int32_t x;
    int32_t y;
    if (e->type != OBS_DRAW || (d = e->u.draw) == NULL || !d->screen || e->hwnd == 0u ||
        e->hwnd != pmap_smmap_hwnd()) {
        return;
    }
    take_smmap();
    if (!g_s.sm_ok || !buffers(sm->cw, sm->ch) || (scr = screen_now(&sw, &sh)) == NULL) {
        return;
    }
    /* the changed pixels, client coordinates, within the client and the screen */
    c.l = d->changed.l - sm->cx;
    c.t = d->changed.t - sm->cy;
    c.r = d->changed.r - sm->cx;
    c.b = d->changed.b - sm->cy;
    clip_client(&c, sw, sh);
    if (present_rect_empty(&c)) {
        return;
    }
    keep_screen(scr, sw, sh, &c);
    if (d->op == OBS_OP_FRAMERECT) {
        /* the border of the rectangle (DC = client coordinates) where the brush now shows: the ink is the colour
         * most of its border pixels in the changed area hold (a covered part keeps another window's pixels) */
        static uint32_t count[256];
        int32_t l = d->rect.l;
        int32_t t = d->rect.t;
        int32_t r = d->rect.r - 1;
        int32_t b = d->rect.b - 1;
        uint32_t best = 0u;
        int pass;
        int i;
        uint8_t ink = 0u;
        memset(count, 0, sizeof count);
        for (pass = 0; pass < 2; pass++) {
            for (y = c.t; y < c.b; y++) {
                for (x = c.l; x < c.r; x++) {
                    uint8_t v;
                    if (!(x == l || x == r || y == t || y == b) || x < l || x > r || y < t || y > b) {
                        continue;
                    }
                    v = scr[(size_t)(y + sm->cy) * (size_t)sw + (size_t)(x + sm->cx)];
                    if (pass == 0) {
                        count[v]++;
                    } else if (v == ink) {
                        g_s.flags[(size_t)y * (size_t)sm->cw + (size_t)x] |= F_FRAMED;
                    }
                }
            }
            for (i = 0; pass == 0 && i < 256; i++) {
                if (count[i] > best) {
                    best = count[i];
                    ink = (uint8_t)i;
                }
            }
            if (best == 0u) {
                return;                        /* none of the border in the changed area */
            }
        }
        g_s.ink = ink;
        g_s.ink_set = 1;
        g_s.d.frames++;
        return;
    }
    for (y = c.t; y < c.b; y++) {
        memcpy(g_s.under + (size_t)y * (size_t)sm->cw + (size_t)c.l,
               scr + (size_t)(y + sm->cy) * (size_t)sw + (size_t)(c.l + sm->cx), (size_t)(c.r - c.l));
        memset(g_s.flags + (size_t)y * (size_t)sm->cw + (size_t)c.l, (int)F_KNOWN, (size_t)(c.r - c.l));
    }
    g_s.d.draws++;
}

/* ---- the rectangle --------------------------------------------------------------------------------- */
/* the zoom rectangle (client; l, t, r + 2, b + 2 as FrameRect's), 0 when there is none */
static int zoom_rect(const PmapSmMap *sm, PresentRect *o)
{
    const PmapGeo *g = &pmap_g.geo;
    int64_t s = sm->scale == 1 ? 1 : 2;
    int64_t ox = (int64_t)sm->fl - (int64_t)sm->view_left * s;   /* 1210:0EBD: the image's origin */
    int64_t oy = (int64_t)sm->ft - (int64_t)sm->view_top * s;
    int64_t l;
    int64_t t;
    int64_t r;
    int64_t b;
    if (pmap_g.level == 0 || !pmap_g.live || !g->valid || sm->scale < 1 || sm->scale > 2) {
        return 0;
    }
    l = ox + pmap_fdiv((int64_t)g->xo * s, 32);
    r = ox + pmap_cdiv(((int64_t)g->xo + g->wl) * s, 32);
    t = oy + pmap_fdiv((int64_t)g->yo * s, 32);
    b = oy + pmap_cdiv(((int64_t)g->yo + g->hl) * s, 32);
    if (t < oy) {
        t = oy;                                /* no rows beyond the poles */
    }
    if (b > oy + 50 * s) {
        b = oy + 50 * s;
    }
    if (r - l > 80 * s) {
        l = ox;                                /* wider than the world: the whole width */
        r = ox + 80 * s;
    }
    if (r <= l || b <= t) {
        return 0;
    }
    o->l = (int32_t)l;
    o->t = (int32_t)t;
    o->r = (int32_t)r + 2;                     /* 1210:108A: the frame widened by 2 */
    o->b = (int32_t)b + 2;
    return 1;
}

/* the border of o into g_s.out (1), with its copies 80 s to either side (the image's east-west wrap) */
static void border(const PresentRect *o, int32_t period)
{
    int32_t k;
    int32_t x;
    int32_t y;
    memset(g_s.out, 0, (size_t)g_s.cw * (size_t)g_s.ch);
    for (k = -1; k <= 1; k++) {
        int32_t dx = k * period;
        for (y = o->t; y < o->b; y++) {
            if (y < 0 || y >= g_s.ch) {
                continue;
            }
            for (x = o->l; x < o->r; x++) {
                int32_t xx = x + dx;
                if (xx < 0 || xx >= g_s.cw || !(x == o->l || x == o->r - 1 || y == o->t || y == o->b - 1)) {
                    continue;
                }
                g_s.out[(size_t)y * (size_t)g_s.cw + (size_t)xx] = 1u;
            }
        }
    }
}

/* the colour nearest white in the core palette (the ink before the core's first frame) */
static uint8_t white(void)
{
    int best = 0;
    int bd = 1 << 30;
    int i;
    for (i = 0; i < 256; i++) {
        int dr = 255 - pmap_g.rgb[3 * i];
        int dg = 255 - pmap_g.rgb[3 * i + 1];
        int db = 255 - pmap_g.rgb[3 * i + 2];
        int dd = dr * dr + dg * dg + db * db;
        if (dd < bd) {
            bd = dd;
            best = i;
        }
    }
    return (uint8_t)best;
}

static int excluded(const PresentRect *ex, int n, int32_t x, int32_t y)
{
    int i;
    for (i = 0; i < n; i++) {
        if (x >= ex[i].l && x < ex[i].r && y >= ex[i].t && y < ex[i].b) {
            return 1;
        }
    }
    return 0;
}

/* writes the World Map's visible client into g_win (want: the zoom rectangle o drawn, the core's frames hidden;
 * else the screen's pixels) and damages it */
static void patch(const PmapSmMap *sm, int want, const PresentRect *o)
{
    static PresentRect ex[PDOS_EXCL_MAX];
    PresentFrame *f = pwin_frame();
    int32_t sw = g_s.sw;
    int32_t sh = g_s.sh;
    uint8_t ink;
    int nx;
    int i;
    PresentRect box;
    if (sw < 1 || sh < 1 || f->px == NULL || f->w != sw || f->h != sh) {
        g_s.d.no_screen++;                     /* no screen taken, or g_win of another size */
        return;
    }
    nx = pmap_screen_exclusions(&pmap_g.map, ex, PDOS_EXCL_MAX);
    ink = g_s.ink_set ? g_s.ink : white();
    g_s.d.ink_px = 0u;
    g_s.d.hidden_px = 0u;
    if (want) {
        border(o, 80 * (sm->scale == 1 ? 1 : 2));
    }
    for (i = 0; i < sm->nvis && i < PMAP_VIS_MAX; i++) {
        PresentRect v = sm->vis[i];             /* screen coordinates */
        int32_t x;
        int32_t y;
        if (v.l < sm->cx) {
            v.l = sm->cx;
        }
        if (v.t < sm->cy) {
            v.t = sm->cy;
        }
        if (v.r > sm->cx + sm->cw) {
            v.r = sm->cx + sm->cw;
        }
        if (v.b > sm->cy + sm->ch) {
            v.b = sm->cy + sm->ch;
        }
        present_rect_clip(&v, sw, sh);
        for (y = v.t; y < v.b; y++) {
            for (x = v.l; x < v.r; x++) {
                size_t sp = (size_t)y * (size_t)sw + (size_t)x;
                size_t cp = (size_t)(y - sm->cy) * (size_t)g_s.cw + (size_t)(x - sm->cx);
                uint8_t val = g_s.scr[cp];
                if (want && !excluded(ex, nx, x, y)) {
                    if (g_s.out[cp]) {
                        val = ink;
                        g_s.d.ink_px++;
                    } else if ((g_s.flags[cp] & (F_KNOWN | F_FRAMED)) == (F_KNOWN | F_FRAMED)) {
                        val = g_s.under[cp];
                        g_s.d.hidden_px++;
                    } else if (g_s.flags[cp] & F_FRAMED) {
                        g_s.d.unknown++;            /* the core's frame over a pixel never seen: kept */
                    }
                }
                f->px[sp] = pmap_g.pal[val];
            }
        }
    }
    box.l = sm->cx;
    box.t = sm->cy;
    box.r = sm->cx + sm->cw;
    box.b = sm->cy + sm->ch;
    present_rect_clip(&box, sw, sh);
    if (!present_rect_empty(&box)) {
        present_rect_union(&f->damage, &box);           /* the Windows profile: shown at the next show */
        pdos_compose_core_present(box);                 /* the DOS profile's A frame copies g_win */
        if (pmap_g.restore_set) {
            present_rect_union(&pmap_g.restore, &box);  /* re-scaled at the next show (present.c layer) */
        } else {
            pmap_g.restore = box;
            pmap_g.restore_set = 1;
        }
    }
    g_s.patched = want;
    g_s.d.patches++;
}

/* the small map read (inside the guard), kept; its frame, image origin and scale for the diagnostics */
static void take_smmap(void)
{
    const PmapSmMap *sm = &g_s.sm;
    g_s.sm_ok = pmap_smmap_read(&g_s.sm);
    if (g_s.sm_ok) {
        int32_t s = sm->scale == 1 ? 1 : 2;
        g_s.d.frame.l = sm->fl;
        g_s.d.frame.t = sm->ft;
        g_s.d.frame.r = sm->fr;
        g_s.d.frame.b = sm->fb;
        g_s.d.ox = sm->fl - sm->view_left * s;
        g_s.d.oy = sm->ft - sm->view_top * s;
        g_s.d.scale = sm->scale;
    }
}

/* ---- extension D6e (rebase on MZW): the DOS profile's small map (pdos_aplay.c) outlines the same area ---- */
static void zoom_dos(void)
{
    PresentRect a;
    memset(&a, 0, sizeof a);
    if (g_s.sm_ok && g_s.sm.drawn && zoom_rect(&g_s.sm, &a)) {
        pdos_aplay_set_zoom_area(1, a.l, a.t, a.r - 2, a.b - 2);   /* the area: FrameRect's r - 2, b - 2 */
    } else {
        pdos_aplay_set_zoom_area(0, 0, 0, 0, 0);
    }
}
/* ---- end of extension D6e ---- */

/* the patch when it is due (the small map as last read): `meets` a core present's rectangle met the client */
static void evaluate_patch(int meets)
{
    const PmapSmMap *sm = &g_s.sm;
    PresentRect o;
    int want;
    memset(&o, 0, sizeof o);
    zoom_dos();                                /* extension D6e: whatever the patch below does */
    if ((pmap_g.level == 0 && !g_s.patched) || !g_s.sm_ok || sm->cw < 1 || sm->ch < 1 || !buffers(sm->cw, sm->ch)) {
        return;                                /* level 0 and nothing patched: the core's own World Map */
    }
    want = sm->drawn && zoom_rect(sm, &o);
    if (!want && !g_s.patched) {
        return;                                /* nothing drawn: the core's own World Map */
    }
    if (!meets && want == g_s.patched && g_s.level == pmap_g.level && g_s.cx == sm->cx && g_s.cy == sm->cy &&
        (!want || memcmp(&o, &g_s.rect, sizeof o) == 0)) {
        return;                                /* unchanged */
    }
    patch(sm, want, &o);
    g_s.rect = o;
    g_s.cx = sm->cx;
    g_s.cy = sm->cy;
    g_s.level = pmap_g.level;
    if (want) {
        g_s.d.rect = o;
    }
}

void pmap_smrect_present(PresentRect r)
{
    const PmapSmMap *sm = &g_s.sm;
    PresentRect c;
    const uint8_t *scr;
    int32_t sw = 0;
    int32_t sh = 0;
    take_smmap();                              /* every core present: a window over it, a move, a new frame */
    if (!g_s.sm_ok) {
        return;
    }
    if (buffers(sm->cw, sm->ch) && (scr = screen_now(&sw, &sh)) != NULL) {
        c.l = 0;                               /* the client's pixels as the core left them */
        c.t = 0;
        c.r = sm->cw;
        c.b = sm->ch;
        clip_client(&c, sw, sh);
        if (!present_rect_empty(&c)) {
            keep_screen(scr, sw, sh, &c);
        }
    }
    c.l = sm->cx;
    c.t = sm->cy;
    c.r = sm->cx + sm->cw;
    c.b = sm->cy + sm->ch;
    present_rect_clip(&r, 1 << 20, 1 << 20);
    evaluate_patch(!(r.r <= c.l || r.l >= c.r || r.b <= c.t || r.t >= c.b || present_rect_empty(&r)));
}

void pmap_smrect_update(void)
{
    evaluate_patch(0);
}

int pmap_smrect_rect(PresentRect *out)
{
    return g_s.sm_ok && zoom_rect(&g_s.sm, out);
}

/* pmap.h: a pixel the last patch drew as the zoom rectangle (out) or as a hidden core's frame (under), while it
 * draws (patched); the client's place of that patch (cx, cy) */
int pmap_smrect_owns(int32_t x, int32_t y)
{
    int32_t px = x - g_s.cx;
    int32_t py = y - g_s.cy;
    size_t cp;
    if (pmap_names_owns(x, y)) {
        return 1;                              /* FORUM-63: an extra city name's pixel (pmap_names.c) */
    }
    if (!g_s.patched || g_s.out == NULL || g_s.flags == NULL || px < 0 || py < 0 || px >= g_s.cw || py >= g_s.ch) {
        return 0;
    }
    cp = (size_t)py * (size_t)g_s.cw + (size_t)px;
    return g_s.out[cp] != 0u || (g_s.flags[cp] & (F_KNOWN | F_FRAMED)) == (F_KNOWN | F_FRAMED);
}

#else /* CIV_OBSERVER 0: no layer (pmap_zoom.c), no patch */

int pmap_smrect_owns(int32_t x, int32_t y)
{
    (void)x;
    (void)y;
    return 0;
}

#endif /* CIV_OBSERVER */
