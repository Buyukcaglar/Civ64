/*
 * pmap_names.c - FORUM-63: the city names the core's 32-label list leaves out (pmap_int.h).  Portable C (prompt 1).
 *
 * The core names at most 32 cities of its map view: CollectVisibleCityLabels 1208:1DD7 walks the view column by
 * column from its left and stops adding once g_cityLabelCount 1408:0000 is 0x20; DrawCityLabels 1208:1F64 draws that
 * list.  A large map window (1:1 on a wide screen) shows more cities, and the later ones in that order (the eastern
 * columns) have no name: the original game's limit, in every graphics that takes the names from the core's list.
 *
 * This file keeps the rest of the list (presentation only; the core, its list and its frames are untouched, P0):
 * * The rule (pmap_names_scan, pmap_names_extra).  At every CollectVisibleCityLabels entry (pmap_model.c's probe) the
 *   same walk is made over the live state without the cap: every city the core would add, in the core's order, with
 *   the core's pixel place of its square (the top row clamped, the pixel origin with it: FORUM-67's core fix).  The
 *   extra names are those cities the core's list does not hold, and only while that list is full (32) and every city
 *   of it is found by the walk at the core's own place; otherwise there are none.
 * * The DOS graphics (pmap_model.c labels_dos): the DOS rule set draws the core's list by the DOS label rule at each
 *   DrawCityLabels and each square's flush; it draws the extra names after it by the same rule, so they behave as
 *   the core's own (drawn over a redrawn square, covered by a unit drawn after them).
 * * The Windows graphics (pmap_names_present).  The list shown on the map client is taken when the core finished a
 *   view (DrawTilesToPort and RedrawMapRect exits, with the view snapshot).  Each extra name is rendered once by the
 *   Windows rules (mw_label: DrawCityLabels' box and place, the names' font, yellow and black shadow) into its own
 *   raster and written at every core present over the map client's own region of the Windows profile's frame (g_win,
 *   as the World Map's zoom rectangle is, pmap_smrect.c) and into M, the zoom layer's and the windowless canvas's copy
 *   of the client.  So the windowed presentation, the OS native windows, windowless play and the zoom levels all
 *   show them.  Not while Modern composes (it draws every name in its own face, pmod_comp.c) and not for the other
 *   graphics (their own maps).  A name the core drew is never in the extra list, so nothing is drawn twice.
 */
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "dos/pdos_compose.h"
#include "host.h"
#include "pmap_int.h"
#include "pmod.h"
#include "present.h"
#include "profile.h"
#include "ptrace.h"
#include "w16_obs.h"

#if CIV_OBSERVER

#define VA_LABEL_COUNT 0x14080000u         /* g_cityLabelCount, ids[32] +4, y[32] +0x44, x[32] +0x84 */
#define LABEL_BYTES 0xC4u
#define RAS_W 300                          /* DrawCityLabels' box: (x - 134, y + 32), 300 wide */
#define RAS_H 24                           /* 20 rows and the shadow's (pmod_comp.c lab_take's) */

/* ---- the rule ------------------------------------------------------------------------------------------------ */
int pmap_names_scan(const PmapSrc *s, int left, int top, int right, int bottom, int scroll_x, int scroll_y,
                    PmapName *out)
{
    int top0;                               /* FORUM-67: the top row of the labels' pixel origin */
    static uint8_t rec[128][28];
    int32_t key[PMAP_NAMES_MAX];
    int n = 0;
    int ci;
    if (s == NULL || s->draw_mode != 0) {
        return 0;                           /* 1208:1E4E  g_mapDrawMode == 0 */
    }
    if (bottom > 50) {
        bottom = 50;                        /* 1208:1DF2 */
    }
    top0 = top;                             /* FORUM-67: the unclamped top row: the core's pixel origin (V23) */
    if (top < 0) {
        top = 0;                            /* 1208:1DFD */
    }
    for (ci = 0; ci < 128; ci++) {
        memcpy(rec[ci], s->city(s, ci), 28u);
    }
    for (ci = 0; ci < 128; ci++) {
        const uint8_t *c = rec[ci];
        int x = c[4];
        int y = c[5];
        int col;
        int j;
        int32_t k;
        if (c[6] == 0xFFu || x >= 80 || y >= 50 || y < top || y >= bottom) {
            continue;
        }
        col = left + ((((x - left) % 80) + 80) % 80);   /* the first column of the walk that WrapMapX maps to x */
        if (col >= right) {
            continue;
        }
        for (j = 0; j < ci && (rec[j][6] == 0xFFu || rec[j][4] != x || rec[j][5] != y); j++) {
        }
        if (j < ci || !(mw_known(s, x, y) & 1)) {
            continue;                       /* FindCityAt's first record; the known city bit (1208:1E39) */
        }
        if ((int8_t)c[0x0B] != s->human && c[8] == 0u) {
            continue;                       /* 1208:1E6D  the human's, or a known size */
        }
        k = (int32_t)col * 64 + y;          /* column-major */
        for (j = n; j > 0 && key[j - 1] > k; j--) {
            key[j] = key[j - 1];
            out[j] = out[j - 1];
        }
        key[j] = k;
        out[j].ci = (int16_t)ci;
        out[j].x = (int16_t)(32 * (col - left) - scroll_x);
        out[j].y = (int16_t)(32 * (y - top0) - scroll_y);
        n++;
    }
    return n;
}

int pmap_names_extra(const PmapName *all, int n, int core_n, const int16_t *ids, const int16_t *xs, const int16_t *ys,
                     PmapName *out)
{
    uint8_t in_core[128];
    int i;
    int j;
    int m = 0;
    if (core_n < 32 || n <= 0) {
        return 0;                           /* the core's list is not full: it holds every name */
    }
    memset(in_core, 0, sizeof in_core);
    for (i = 0; i < 32; i++) {
        if (ids[i] < 0 || ids[i] > 127) {
            continue;                       /* FindCityAt's -1 (findings U1): the core's own entry, not ours */
        }
        for (j = 0; j < n && all[j].ci != ids[i]; j++) {
        }
        if (j == n || all[j].x != xs[i] || all[j].y != ys[i]) {
            return 0;                       /* not the list of this walk: no extra names */
        }
        in_core[ids[i]] = 1u;
    }
    for (j = 0; j < n; j++) {
        if (!in_core[all[j].ci]) {
            out[m++] = all[j];
        }
    }
    return m;
}

/* ---- the state ------------------------------------------------------------------------------------------------ */
typedef struct Shown {
    PmapName nm;                            /* the city and its square's client pixel */
    char name[33];
    int16_t l, t, r, b;                     /* the ink's bounds in the raster (r <= l: none) */
    uint8_t *px;                            /* RAS_W x RAS_H: the name's indices (mw_label), `bg` elsewhere */
    uint8_t bg;
} Shown;

static struct {
    PmapName all[PMAP_NAMES_MAX];           /* the walk of the last CollectVisibleCityLabels */
    int nall;
    uint32_t gen;                           /* its count */
    /* pmap_names_cur's memo: the core's list it was made from */
    uint32_t cur_gen;
    int cur_set;
    uint8_t cur_core[LABEL_BYTES];
    PmapName cur[PMAP_NAMES_MAX];
    int ncur;
    /* the Windows graphics: the list shown on the map client and what is written of it */
    Shown sh[PMAP_NAMES_MAX];
    int nsh;
    int hidden;                             /* a dissolve is being drawn: nothing shown until its end */
    uint32_t sh_gen;                        /* changes with the list, its places and hidden */
    int32_t vx, vy;                         /* the view origin the places belong to */
    uint32_t put_gen;                       /* sh_gen written last */
    int put_on;                             /* ... into g_win and M */
    int32_t put_cx, put_cy, put_cw, put_ch; /* ... for this client */
    PresentRect put[PMAP_NAMES_MAX];        /* ... each name's ink (client coordinates) */
    int nput;
    PmapNamesDiag d;
} g_n;

const PmapNamesDiag *pmap_names_diag(void)
{
    return &g_n.d;
}

void pmap_names_reset(void)
{
    int i;
    for (i = 0; i < PMAP_NAMES_MAX; i++) {
        host_free(g_n.sh[i].px);
    }
    memset(&g_n, 0, sizeof g_n);
}

void pmap_names_collect(const PmapSrc *s, int left, int top, int right, int bottom, int scroll_x, int scroll_y)
{
    g_n.nall = pmap_names_scan(s, left, top, right, bottom, scroll_x, scroll_y, g_n.all);
    g_n.gen++;
    g_n.cur_set = 0;
    g_n.d.collects++;
}

const PmapName *pmap_names_cur(const uint8_t *core, int *n)
{
    *n = 0;
    if (core == NULL || g_n.nall <= 32) {
        return g_n.cur;                     /* the walk found no more than the core holds */
    }
    if (!g_n.cur_set || g_n.cur_gen != g_n.gen || memcmp(core, g_n.cur_core, LABEL_BYTES) != 0) {
        int16_t ids[32];
        int16_t xs[32];
        int16_t ys[32];
        int i;
        for (i = 0; i < 32; i++) {
            ids[i] = (int16_t)(core[4 + 2 * i] | (core[5 + 2 * i] << 8));
            ys[i] = (int16_t)(core[0x44 + 2 * i] | (core[0x45 + 2 * i] << 8));
            xs[i] = (int16_t)(core[0x84 + 2 * i] | (core[0x85 + 2 * i] << 8));
        }
        memcpy(g_n.cur_core, core, LABEL_BYTES);
        g_n.cur_gen = g_n.gen;
        g_n.cur_set = 1;
        g_n.ncur = pmap_names_extra(g_n.all, g_n.nall, (int16_t)(core[0] | (core[1] << 8)), ids, xs, ys, g_n.cur);
        if (g_n.ncur == 0) {
            g_n.d.refused++;                /* more cities than 32 in the walk, yet no extra list */
        }
    }
    *n = g_n.ncur;
    return g_n.cur;
}

/* ---- the Windows graphics ------------------------------------------------------------------------------------- */
/* s's raster for its name (mw_label at the box's corner, as pmod_comp.c lab_take) and the ink's bounds */
static void render(Shown *s)
{
    const PmapWinRes *r = &pmap_res;
    W16Surf d;
    W16Rect clip;
    uint8_t y;
    int32_t x;
    int32_t yy;
    s->l = 0;
    s->r = 0;
    s->t = 0;
    s->b = 0;
    if (!r->ok || s->name[0] == '\0') {
        return;
    }
    if (s->px == NULL) {
        s->px = (uint8_t *)host_alloc((size_t)RAS_W * RAS_H);
        if (s->px == NULL) {
            return;
        }
    }
    y = r->phys[r->ega[14]];
    s->bg = (uint8_t)(y + 1u);
    if (s->bg == r->phys[0]) {
        s->bg = (uint8_t)(y + 2u);
    }
    memset(s->px, s->bg, (size_t)RAS_W * RAS_H);
    memset(&d, 0, sizeof d);
    d.px = s->px;
    d.w = RAS_W;
    d.h = RAS_H;
    d.stride = RAS_W;
    clip.l = 0;
    clip.t = 0;
    clip.r = RAS_W;
    clip.b = RAS_H;
    mw_label(s->name, 134, -32, &d, &clip);
    s->l = RAS_W;
    s->t = RAS_H;
    for (yy = 0; yy < RAS_H; yy++) {
        for (x = 0; x < RAS_W; x++) {
            if (s->px[yy * RAS_W + x] != s->bg) {
                s->l = (int16_t)(x < s->l ? x : s->l);
                s->r = (int16_t)(x + 1 > s->r ? x + 1 : s->r);
                s->t = (int16_t)(yy < s->t ? yy : s->t);
                s->b = (int16_t)(yy + 1);
            }
        }
    }
    g_n.d.renders++;
}

void pmap_names_hide(void)
{
    if (!g_n.hidden && g_n.nsh > 0) {
        g_n.hidden = 1;
        g_n.sh_gen++;
    }
}

void pmap_names_commit(void)
{
    static Shown old[PMAP_NAMES_MAX];
    uint8_t core[LABEL_BYTES];
    const PmapName *cur;
    const PmapSrc *s;
    int n = 0;
    int nold = g_n.nsh;
    int same;
    int i;
    int j;
    int changed = 0;
    if (w16q_read((vptr_t)VA_LABEL_COUNT, core, LABEL_BYTES) < LABEL_BYTES) {
        pmap_g.n_bad_read++;
        return;
    }
    cur = pmap_names_cur(core, &n);
    if (ptrace_on) {
        ptrace_note("names63", g_n.nall, (int16_t)(core[0] | (core[1] << 8)), n, nold);   /* the walk, the core's, extra */
    }
    if (n == 0 && nold == 0) {
        g_n.hidden = 0;
        return;                             /* the usual case: the core's list holds every name */
    }
    if (n > 0 && mw_res_load()) {
        changed = 1;                        /* the rules' font or colours: every raster again */
    }
    s = pmap_src_live();
    memcpy(old, g_n.sh, sizeof old);
    same = n == nold && !g_n.hidden && !changed && g_n.vx == pmap_g.view.xv && g_n.vy == pmap_g.view.yv;
    for (i = 0; i < n; i++) {
        Shown *d = &g_n.sh[i];
        char name[33];
        memset(name, 0, sizeof name);
        strncpy(name, s->name(s, s->city(s, cur[i].ci)[0x16]), 32);
        same = same && old[i].nm.ci == cur[i].ci && old[i].nm.x == cur[i].x && old[i].nm.y == cur[i].y &&
               strcmp(old[i].name, name) == 0;
        memset(d, 0, sizeof *d);
        d->nm = cur[i];
        memcpy(d->name, name, sizeof d->name);
        for (j = 0; j < nold; j++) {        /* a raster of the same name, kept */
            if (old[j].px != NULL && strcmp(old[j].name, name) == 0) {
                d->px = old[j].px;
                d->bg = old[j].bg;
                d->l = old[j].l;
                d->t = old[j].t;
                d->r = old[j].r;
                d->b = old[j].b;
                old[j].px = NULL;
                break;
            }
        }
        if (j == nold || changed) {
            render(d);
        }
    }
    for (j = 0; j < nold; j++) {
        host_free(old[j].px);               /* (NULL when taken over) */
    }
    for (i = n; i < PMAP_NAMES_MAX; i++) {
        memset(&g_n.sh[i], 0, sizeof g_n.sh[i]);
    }
    g_n.nsh = n;
    g_n.hidden = 0;
    g_n.vx = pmap_g.view.xv;
    g_n.vy = pmap_g.view.yv;
    if (!same) {
        g_n.sh_gen++;
    }
    g_n.d.commits++;
    g_n.d.shown = (uint32_t)n;
}

/* 1 while the extra names are written into the Windows profile's frame and M */
static int gate(void)
{
    return present_profile_visible() == PRESENT_PROFILE_WINDOWS && !present_modern_active();
}

static int list_n(void)
{
    return g_n.hidden ? 0 : g_n.nsh;
}

int pmap_names_refill(void)
{
    const PmapMap *m = &pmap_g.map;
    int on = gate() && list_n() > 0;
    if (!g_n.put_on && !on) {
        return 0;
    }
    /* M holds names of another list, place or client, or shall hold none: taken whole again at this present */
    return on != g_n.put_on || g_n.put_gen != g_n.sh_gen || g_n.put_cx != m->cx || g_n.put_cy != m->cy ||
           g_n.put_cw != m->cw || g_n.put_ch != m->ch;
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

/* g_win's pixels of screen rectangle c from the screen's indices again (a name that is no longer written) */
static void restore(PresentFrame *f, const uint8_t *screen, int32_t w, int32_t h, PresentRect c)
{
    int32_t x;
    int32_t y;
    present_rect_clip(&c, w, h);
    present_rect_clip(&c, f->w, f->h);
    for (y = c.t; y < c.b; y++) {
        for (x = c.l; x < c.r; x++) {
            f->px[(size_t)y * (size_t)f->w + (size_t)x] = pmap_g.pal[screen[(size_t)y * (size_t)w + (size_t)x]];
        }
    }
}

void pmap_names_present(const uint8_t *screen, int32_t w, int32_t h)
{
    static PresentRect ex[PDOS_EXCL_MAX];
    PmapState *st = &pmap_g;
    const PmapMap *m = &st->map;
    PresentFrame *f = pwin_frame();
    int on = gate() && list_n() > 0 && m->hwnd != 0u && m->shown && !m->iconic;
    int anew = on != g_n.put_on || g_n.put_gen != g_n.sh_gen || g_n.put_cx != m->cx || g_n.put_cy != m->cy ||
               g_n.put_cw != m->cw || g_n.put_ch != m->ch;
    PresentRect dmg;
    int nx;
    int i;
    if (!on && !g_n.put_on) {
        return;
    }
    memset(&dmg, 0, sizeof dmg);
    if (anew && g_n.put_on && f->px != NULL && screen != NULL && f->w == w && f->h == h) {
        for (i = 0; i < g_n.nput; i++) {    /* the names written before: the screen's pixels again */
            PresentRect c = g_n.put[i];
            c.l += g_n.put_cx;
            c.r += g_n.put_cx;
            c.t += g_n.put_cy;
            c.b += g_n.put_cy;
            restore(f, screen, w, h, c);
            present_rect_union(&dmg, &c);
            if (st->view.gen != 0u) {
                pmap_layer_damage_world((int64_t)st->view.xv + g_n.put[i].l, (int64_t)st->view.yv + g_n.put[i].t,
                                        (int64_t)st->view.xv + g_n.put[i].r, (int64_t)st->view.yv + g_n.put[i].b);
            }
        }
    }
    if (anew) {
        g_n.nput = 0;
    }
    g_n.put_on = on;
    g_n.put_gen = g_n.sh_gen;
    g_n.put_cx = m->cx;
    g_n.put_cy = m->cy;
    g_n.put_cw = m->cw;
    g_n.put_ch = m->ch;
    if (on) {
        int in_m = st->m != NULL && st->mw == m->cw && st->mh == m->ch;
        int in_f = f->px != NULL && f->w == w && f->h == h;
        nx = pmap_screen_exclusions(m, ex, PDOS_EXCL_MAX);
        for (i = 0; i < g_n.nsh; i++) {
            const Shown *s = &g_n.sh[i];
            int32_t bx = s->nm.x - 134;     /* the box's corner on the client */
            int32_t by = s->nm.y + 32;
            int32_t x;
            int32_t y;
            PresentRect ink;
            if (s->px == NULL || s->r <= s->l) {
                continue;
            }
            ink.l = bx + s->l;
            ink.t = by + s->t;
            ink.r = bx + s->r;
            ink.b = by + s->b;
            for (y = s->t; y < s->b; y++) {
                int32_t py = by + y;
                if (py < 0 || py >= m->ch) {
                    continue;
                }
                for (x = s->l; x < s->r; x++) {
                    int32_t px = bx + x;
                    uint8_t v = s->px[y * RAS_W + x];
                    int32_t sx = m->cx + px;
                    int32_t sy = m->cy + py;
                    if (v == s->bg || px < 0 || px >= m->cw) {
                        continue;
                    }
                    if (in_m) {
                        st->m[(size_t)py * (size_t)st->mw + (size_t)px] = v;
                    }
                    if (in_f && sx >= 0 && sy >= 0 && sx < w && sy < h && pmap_point_own(sx, sy) &&
                        !excluded(ex, nx, sx, sy)) {
                        f->px[(size_t)sy * (size_t)w + (size_t)sx] = st->pal[v];
                    }
                }
            }
            if (anew) {
                PresentRect c = ink;
                g_n.put[g_n.nput++] = ink;
                c.l += m->cx;
                c.r += m->cx;
                c.t += m->cy;
                c.b += m->cy;
                present_rect_union(&dmg, &c);
                if (st->view.gen != 0u) {
                    pmap_layer_damage_world((int64_t)st->view.xv + ink.l, (int64_t)st->view.yv + ink.t,
                                            (int64_t)st->view.xv + ink.r, (int64_t)st->view.yv + ink.b);
                }
            }
        }
        g_n.d.puts++;
    }
    present_rect_clip(&dmg, f->w, f->h);
    if (!present_rect_empty(&dmg)) {
        present_rect_union(&f->damage, &dmg);           /* as pmap_smrect.c's patch */
        pdos_compose_core_present(dmg);
        pmap_mirror_damage_add(&dmg);                   /* the windowless canvas's copy of M */
        if (st->restore_set) {
            present_rect_union(&st->restore, &dmg);
        } else {
            st->restore = dmg;
            st->restore_set = 1;
        }
    }
}

int pmap_names_owns(int32_t x, int32_t y)
{
    int i;
    int32_t px = x - g_n.put_cx;
    int32_t py = y - g_n.put_cy;
    if (!g_n.put_on) {
        return 0;
    }
    for (i = 0; i < g_n.nput; i++) {
        if (px >= g_n.put[i].l && px < g_n.put[i].r && py >= g_n.put[i].t && py < g_n.put[i].b) {
            return 1;
        }
    }
    return 0;
}

int pmap_names_shown(int ci)
{
    int i;
    for (i = 0; i < g_n.nsh; i++) {
        if (g_n.sh[i].nm.ci == ci) {
            return 1;
        }
    }
    return 0;
}

#else /* CIV_OBSERVER 0: no map layer, no names */

int pmap_names_owns(int32_t x, int32_t y)
{
    (void)x;
    (void)y;
    return 0;
}

#endif /* CIV_OBSERVER */
