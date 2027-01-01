/*
 * pmap_world.c - the world canvas, the ring's source (pmap.h; extension M, claude/port/docs/verify/
 * ext-d1-draft-D.md 7.4).  Portable C (prompt 1).
 *
 * G_win: 2560 x 1600 physical indices, the whole world drawn by the Windows rules (pmap_win.c) from
 * the latest state snapshot (pmap_snap.c), allocated at first need (calloc: a failure leaves the ring
 * black and counts map_no_memory).  One MapSqDesc per square holds the rule inputs last drawn; an
 * update (pmap_world_update, inside the observer's guard: the tick and the core presents, level -1
 * only) recomputes every descriptor when the snapshot's gen changed and renders the squares whose
 * inputs changed, then the labels that meet them, clipped to them, and damages the layer there.
 *
 * As DrawTilesToPort mode 0 (1208:1866): a square the viewers have not seen (g_mapViewerCivMask
 * 1408:00CC clear in its visibility byte) is black (BLACK_BRUSH); a seen one is RedrawMapSquare's
 * (the tile, fog edges, city marker, then the unit); the labels go over all squares.  Every city the
 * core would label (CollectVisibleCityLabels 1208:1DD7: the known city bit, map draw mode 0, own or
 * known size not 0) has its label, without the core's 32-label cap, in world column-major order, and
 * labels wrap east-west (7.4 "Choice").  A square is drawn clipped to its cell: the core's stack
 * shadow at (+2, +2) and the unit letters reach into the next square, which the core draws later in
 * the same pass and so covers.
 *
 * Extension D6d: G_dos (draft D 14.9), the DOS profile's ring, 1280 x 800 DOS indices drawn by the DOS rules
 * (pmap_dos.c) from the same snapshot, below.  pmap_world_update brings the canvas of the layer's profile up to
 * date; the other canvas follows when profiles.log samples that profile's layer (pmap_layer_sample).  The layer is
 * damaged only by the canvas it shows.
 */
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "dos/pdos_assets.h"
#include "dos/pdos_mach.h"
#include "pmap_int.h"
#include "pmod.h"                              /* MODERN-03c: pmod_map_on */
#include "present.h"
#include "w16_obs.h"
#include "dosx/pdosx_route.h"            /* MODERN-52: the DOS profile's instances (after the DOS headers) */

#if CIV_OBSERVER

#define SQ_COLS 80
#define SQ_ROWS 50
#define DAMAGE_ALL_AT 512                   /* more changed squares: the whole layer again */

/* the inputs of one square as last drawn (7.4) */
typedef struct MapSqDesc {
    uint32_t key;
    int16_t terrain;
    uint8_t black;                          /* not seen by the viewers */
    uint8_t fog;                            /* the four edge bits (draw mode != 2) */
    uint8_t city;                           /* 1 + the marker's inputs below */
    int8_t owner, size;
    uint8_t cflags;                         /* disorder, the inner frame, walls */
    uint8_t dark;                           /* the bevel pen's physical index (animated entries) */
    uint8_t ucivp1, utype, ustat, uflags;   /* the unit: civ + 1 (0 none), type, status, G and stack */
} MapSqDesc;

typedef struct Label {
    int16_t col, row;                       /* the city's square */
    int32_t l, r;                           /* the pixels it can touch (box and text), world */
    char name[33];
} Label;

static uint8_t *g_canvas;
static uint32_t *g_wprov;           /* MODERN-03c: the canvas's provenance words while pmod_map_on (pmap_int.h) */
static int g_valid;                         /* the canvas shows g_desc and g_lab */
static int g_tried;
static uint32_t g_res_seen;                 /* n_world_res last used (pmap_check.c loads too) */
static uint32_t g_gen;                      /* the snapshot drawn */
static MapSqDesc g_desc[SQ_COLS * SQ_ROWS];
static MapSqDesc g_new[SQ_COLS * SQ_ROWS];
static Label g_lab[128];
static Label g_lab_new[128];
static int g_nlab;
static int g_nlab_new;
static uint8_t g_dirty[SQ_COLS * SQ_ROWS];

/* ---- extension D6d: G_dos (14.9), 1280 x 800 DOS indices: one per DOS art pixel, which covers the world pixels
 * (2i, 2i + 1) x (2j, 2j + 1) (14.1); a square is the 16 x 16 cell at (16 x, 16 y) ---- */
typedef struct DosLabel {
    int16_t col, row;
    int32_t l, t, r, b;                     /* its pixels (text and shadow), DOS pixels, unwrapped */
    char name[33];
} DosLabel;
static PdosSurf g_dsurf;
static int g_dalloc;                        /* g_dsurf allocated */
static int g_dvalid;
static int g_dtried;
static uint32_t g_dgen;
static PmapDosKey g_dkey[SQ_COLS * SQ_ROWS];
static PmapDosKey g_dnew[SQ_COLS * SQ_ROWS];
static DosLabel g_dlab[128];
static DosLabel g_dlab_new[128];
static int g_dnlab;
static uint8_t g_ddirty[SQ_COLS * SQ_ROWS];
/* ---- end of extension D6d ---- */

void pmap_world_free(void)
{
    free(g_canvas);
    g_canvas = NULL;
    free(g_wprov);
    g_wprov = NULL;
    mw_prov_plane = NULL;
    mw_prov_canvas = NULL;
    g_valid = 0;
    g_tried = 0;
    g_res_seen = 0u;
    g_gen = 0u;
    g_nlab = 0;
    mw_res_free();
    /* ---- extension D6d ---- */
    if (g_dalloc) {
        pdos_surf_free(&g_dsurf);
    }
    memset(&g_dsurf, 0, sizeof g_dsurf);
    g_dalloc = 0;
    g_dvalid = 0;
    g_dtried = 0;
    g_dgen = 0u;
    g_dnlab = 0;
    /* ---- end of extension D6d ---- */
}

uint32_t pmap_ring_word(int32_t x, int32_t y)
{
    if (g_wprov == NULL || g_canvas == NULL || !g_valid || x < 0 || y < 0 || x >= PMAP_WORLD_W || y >= PMAP_WORLD_H) {
        return 0u;
    }
    return g_wprov[(size_t)y * PMAP_WORLD_W + (size_t)x];
}

uint8_t pmap_ring_px(int32_t x, int32_t y)
{
    if (g_canvas == NULL || !g_valid) {
        return PMAP_BLACK;
    }
    return g_canvas[(size_t)y * PMAP_WORLD_W + (size_t)x];
}

/* ---- extension D6d ---- */
uint8_t pmap_ring_px_dos(int32_t x, int32_t y)
{
    if (!g_dalloc || !g_dvalid) {
        return PMAP_DOS_BLACK;
    }
    return g_dsurf.px[(size_t)(y >> 1) * (size_t)g_dsurf.stride + (size_t)(x >> 1)];
}
/* ---- end of extension D6d ---- */

int pmap_world_stale(void)
{
    if (pmap_layer_profile() == PRESENT_PROFILE_SNES) {
        return 0;                               /* extension SNZ: the SNES world is its play frame's (psnes_zoom.c) */
    }
    /* ---- extension D6d: the canvas of the layer's profile ---- */
    if (pmap_g.ready && pmap_g.level < 0 && pmap_layer_profile() == PRESENT_PROFILE_DOS) {
        return pdos_assets_status() == PDOS_OK && (!g_dtried || g_dgen != pmap_snap_latest()->gen);
    }
    /* ---- end of extension D6d ---- */
    return pmap_g.ready && pmap_g.level < 0 &&
           (!g_tried || g_gen != pmap_snap_latest()->gen);
}

static void describe(const PmapSrc *s, int x, int y, MapSqDesc *d)
{
    int known;
    int civ = 0;
    int u;
    memset(d, 0, sizeof *d);
    if ((s->vis(s, x * 50 + y) & (uint8_t)s->viewer_mask) == 0u) {
        d->black = 1u;
        return;
    }
    d->key = mw_key(s, x, y);
    d->terrain = (int16_t)mw_terrain(s, x, y);
    if (s->draw_mode != 2) {
        int dir;
        for (dir = 1; dir <= 8; dir += 2) {
            int xx = x + s->dir_dx[dir];
            int i = (xx < 0 ? xx + 80 : (xx >= 80 ? xx - 80 : xx)) * 50 + y + s->dir_dy[dir];
            if (((1 << (s->human & 15)) & s->vis(s, i)) == 0) {
                d->fog |= (uint8_t)(1u << (dir / 2));
            }
        }
    }
    known = mw_known(s, x, y);
    if ((known & 1) && s->draw_mode == 0) {
        int ci = mw_city_at(s, x, y);
        if (ci >= 0) {
            const uint8_t *c = s->city(s, ci);
            int owner = (int8_t)c[0x0B];
            if (owner >= 0 && owner < 8 && (owner == s->human || c[8] != 0u)) {
                d->city = 1u;
                d->owner = (int8_t)owner;
                d->dark = pmap_res.phys[pmap_res.dark[owner]];
                d->size = (int8_t)(owner == s->human ? c[7] : c[8]);
                d->cflags = (uint8_t)((c[6] & 1u) |
                                      ((mw_unit_at(s, x, y, &civ) != -1 || c[0x1A] != 0xFFu) << 1) |
                                      (((c[0] & 0x80u) != 0u) << 2));
            }
        }
    }
    u = mw_top_unit(s, x, y, &civ);
    if (u != -1) {
        const uint8_t *r = s->unit(s, civ, u);
        d->ucivp1 = (uint8_t)(civ + 1);
        d->utype = r[3];
        d->ustat = r[0];
        d->uflags = (uint8_t)(((s->human == civ && r[6] != 0xFFu) ? 1u : 0u) |
                              ((int8_t)r[10] != -1 ? 2u : 0u));
    }
}

/* the labels the core would draw over the whole world, column-major (CollectVisibleCityLabels) */
static int labels(const PmapSrc *s, Label *out)
{
    int n = 0;
    int x;
    int y;
    if (s->draw_mode != 0) {
        return 0;
    }
    for (x = 0; x < SQ_COLS; x++) {
        for (y = 0; y < SQ_ROWS; y++) {
            int ci;
            const uint8_t *c;
            if (!(mw_known(s, x, y) & 1) || (ci = mw_city_at(s, x, y)) < 0) {
                continue;
            }
            c = s->city(s, ci);
            if ((int8_t)c[0x0B] == s->human || c[8] != 0u) {
                Label *l = &out[n];
                memset(l, 0, sizeof *l);
                l->col = (int16_t)x;
                l->row = (int16_t)y;
                strncpy(l->name, s->name(s, c[0x16]), 32);   /* the span: pmap_world_update */
                if (++n == 128) {
                    return n;
                }
            }
        }
    }
    return n;
}

static void mark_square(int x, int y)
{
    if (y >= 0 && y < SQ_ROWS) {
        x = ((x % SQ_COLS) + SQ_COLS) % SQ_COLS;
        g_dirty[x * SQ_ROWS + y] = 1u;
    }
}

/* every square a label can touch: row + 1, the columns of its pixel span */
static void mark_label(const Label *l)
{
    int32_t c0 = (l->l >= 0 ? l->l : l->l - 31) / 32;
    int32_t c1 = (l->r - 1 >= 0 ? l->r - 1 : l->r - 32) / 32;
    int32_t c;
    int32_t r = 32 * l->row + 32;           /* the box's rows [r, r + 20) and the shadow's */
    for (c = c0; c <= c1; c++) {
        mark_square((int)c, (int)(r / 32));
        mark_square((int)c, (int)((r + 21) / 32));
    }
}

static int same_label(const Label *a, const Label *b)
{
    return a->col == b->col && a->row == b->row && strcmp(a->name, b->name) == 0;
}

static void damage_square(int x, int y)
{
    const PmapGeo *g = &pmap_g.geo;
    int64_t k0;
    int64_t k1;
    int64_t k;
    if (!g->valid) {
        return;
    }
    /* every copy of the square the layer's world extent [xo, xo + wl) can show */
    k0 = pmap_fdiv((int64_t)g->xo - 32 * x - 31, PMAP_WORLD_W);
    k1 = pmap_fdiv((int64_t)g->xo + g->wl - 32 * x, PMAP_WORLD_W);
    for (k = k0; k <= k1; k++) {
        int64_t x0 = 32 * (int64_t)x + k * PMAP_WORLD_W;
        pmap_layer_damage_world(x0, 32 * (int64_t)y, x0 + 32, 32 * (int64_t)y + 32);
    }
}

/* G_win (extension D6d: the layer is damaged only while it shows the Windows profile's sources) */
static void world_win_update(void)
{
    static PmapSrc src;
    PmapState *g = &pmap_g;
    const PmapSnap *sn = pmap_snap_latest();
    W16Surf d;
    int changed;
    int all;
    int n = 0;
    int x;
    int y;
    int i;
    int j;
    uint64_t t0;
    if (!g->ready || g->level >= 0) {
        return;
    }
    t0 = pmap_wall_us();
    changed = mw_res_load();
    if (g->n_world_res != g_res_seen) {     /* a change another caller loaded (pmap_check.c) */
        changed = 1;
        g_res_seen = g->n_world_res;
    }
    if (!changed && g_tried && g_gen == sn->gen) {
        return;
    }
    g_tried = 1;
    g_gen = sn->gen;
    if (g_canvas == NULL) {
        g_canvas = (uint8_t *)calloc((size_t)PMAP_WORLD_W * PMAP_WORLD_H, 1u);
        if (g_canvas == NULL) {
            g->n_no_memory++;                   /* the ring stays black (D 18) */
            return;
        }
        g_valid = 0;
    }
    pmap_src_snap(&src, sn);
    if (pmod_map_on()) {                        /* MODERN-03c: the words beside the bytes, drawn whole at first */
        if (g_wprov == NULL) {
            g_wprov = (uint32_t *)calloc((size_t)PMAP_WORLD_W * PMAP_WORLD_H, sizeof(uint32_t));
            changed = 1;
        }
    } else if (g_wprov != NULL) {
        free(g_wprov);
        g_wprov = NULL;
    }
    mw_prov_plane = g_wprov;
    mw_prov_canvas = g_canvas;
    all = changed || !g_valid;
    memset(g_dirty, 0, sizeof g_dirty);
    for (x = 0; x < SQ_COLS; x++) {
        for (y = 0; y < SQ_ROWS; y++) {
            MapSqDesc *e = &g_new[x * SQ_ROWS + y];
            describe(&src, x, y, e);
            if (all || memcmp(e, &g_desc[x * SQ_ROWS + y], sizeof *e) != 0) {
                g_dirty[x * SQ_ROWS + y] = 1u;
            }
        }
    }
    g_nlab_new = labels(&src, g_lab_new);
    for (i = 0; i < g_nlab_new; i++) {
        /* the label's measured span: its text and shadow (DrawTextInRect) beyond the box */
        Label *l = &g_lab_new[i];
        int32_t w = 0;
        int32_t lx;
        {
            /* measured through the rules' font (pmap_win.c) on a scratch surface */
            static uint8_t one[1];
            W16qOp op;
            W16Surf s1;
            memset(&op, 0, sizeof op);
            s1.px = one;
            s1.w = 1;
            s1.h = 1;
            s1.stride = 1;
            s1.mono = 0;
            op.op = W16Q_OP_TEXTOUT;
            op.x0 = -32000;
            op.y0 = -32000;
            op.hfont = pmap_res.font;
            op.text = (const uint8_t *)l->name;
            op.len = (int)strlen(l->name);
            if (w16q_draw_on(&s1, &op) >= 0) {
                w = op.result;
            }
        }
        lx = 32 * l->col - 134 + (300 - w) / 2;
        l->l = 32 * l->col - 134 < lx ? 32 * l->col - 134 : lx;
        l->r = 32 * l->col + 166 > lx + w + 2 ? 32 * l->col + 166 : lx + w + 2;
    }
    for (i = 0; i < g_nlab_new || i < g_nlab; i++) {
        if (all) {
            break;
        }
        if (i < g_nlab_new) {
            for (j = 0; j < g_nlab && !same_label(&g_lab_new[i], &g_lab[j]); j++) {
            }
            if (j == g_nlab || g_lab[j].l != g_lab_new[i].l || g_lab[j].r != g_lab_new[i].r) {
                mark_label(&g_lab_new[i]);
                if (j < g_nlab) {
                    mark_label(&g_lab[j]);
                }
            }
        }
        if (i < g_nlab) {
            for (j = 0; j < g_nlab_new && !same_label(&g_lab[i], &g_lab_new[j]); j++) {
            }
            if (j == g_nlab_new) {
                mark_label(&g_lab[i]);
            }
        }
    }
    if (all) {
        memset(g_dirty, 1, sizeof g_dirty);
    }
    memcpy(g_desc, g_new, sizeof g_desc);
    memcpy(g_lab, g_lab_new, sizeof g_lab);
    g_nlab = g_nlab_new;
    /* the changed squares, then the labels over them, clipped to them */
    d.px = g_canvas;
    d.w = PMAP_WORLD_W;
    d.h = PMAP_WORLD_H;
    d.stride = PMAP_WORLD_W;
    d.mono = 0;
    for (x = 0; x < SQ_COLS; x++) {
        for (y = 0; y < SQ_ROWS; y++) {
            int32_t ox = 32 * x;
            int32_t oy = 32 * y;
            W16Rect cell;
            if (!g_dirty[x * SQ_ROWS + y]) {
                continue;
            }
            n++;
            if (g_desc[x * SQ_ROWS + y].black) {
                int32_t r;
                for (r = 0; r < 32; r++) {
                    memset(g_canvas + (size_t)(oy + r) * PMAP_WORLD_W + (size_t)ox, (int)PMAP_BLACK, 32u);
                    if (g_wprov != NULL) {
                        memset(g_wprov + (size_t)(oy + r) * PMAP_WORLD_W + (size_t)ox, 0, 32u * sizeof(uint32_t));
                    }
                }
            } else {
                mw_square(&src, x, y, &d, ox, oy);
            }
            cell.l = (int16_t)ox;
            cell.t = (int16_t)oy;
            cell.r = (int16_t)(ox + 32);
            cell.b = (int16_t)(oy + 32);
            for (i = 0; i < g_nlab; i++) {
                const Label *l = &g_lab[i];
                int k;
                if (oy + 32 <= 32 * l->row + 32 || oy >= 32 * l->row + 64) {
                    continue;
                }
                for (k = -1; k <= 1; k++) {     /* the copy of the label that meets the cell */
                    int32_t sh = k * PMAP_WORLD_W;
                    if (l->l + sh < ox + 32 && l->r + sh > ox) {
                        mw_label(l->name, 32 * l->col + sh, 32 * l->row, &d, &cell);
                    }
                }
            }
        }
    }
    g_valid = 1;
    t0 = pmap_wall_us() - t0;
    g->world_us += t0;
    g->world_max_us = t0 > g->world_max_us ? t0 : g->world_max_us;
    g->n_world_updates++;
    g->n_world_squares += (uint32_t)n;
    if (g->lprof != PRESENT_PROFILE_WINDOWS) {
        return;                                 /* extension D6d: the layer shows the DOS canvas */
    }
    if (n > DAMAGE_ALL_AT) {
        pmap_layer_damage_follow("zoom layer ring");    /* MODERN-42; MODERN-44: follows the view's move */
    } else {
        for (x = 0; x < SQ_COLS; x++) {
            for (y = 0; y < SQ_ROWS; y++) {
                if (g_dirty[x * SQ_ROWS + y]) {
                    damage_square(x, y);
                }
            }
        }
    }
}

/* ---- extension D6d: G_dos, the DOS ring (draft D 14.9, 7.4) ----------------------------------------------------
 * As G_win: one PmapDosKey per square (the inputs the DOS rules read, pmap_dos_key), recomputed from the latest
 * snapshot when its gen changed; the squares whose key changed are drawn again (black when unseen, else the cell
 * cleared to DOS 0 and R:1AEA:03BA's layers with the top unit, pmap_dos_ring_square, clipped to the cell), then every
 * label whose pixels meet a drawn cell, clipped to it.  Labels: the same list as G_win's (the core's label policy,
 * no 32-label cap, column-major, east-west wrap) at 14.5's ring position (sx - 16, sy + 32) without clamp or
 * truncation; a changed, added or removed label draws the squares under its old and new pixels again. */
static void dos_mark_label(const DosLabel *l)
{
    int32_t c0 = (l->l >= 0 ? l->l : l->l - 15) / 16;
    int32_t c1 = (l->r - 1 >= 0 ? l->r - 1 : l->r - 16) / 16;
    int32_t r0 = l->t / 16;
    int32_t r1 = (l->b - 1) / 16;
    int32_t c;
    int32_t r;
    for (c = c0; c <= c1; c++) {
        for (r = r0; r <= r1; r++) {
            mark_square((int)c, (int)r);
        }
    }
}

static int dos_same_label(const DosLabel *a, const DosLabel *b)
{
    return a->col == b->col && a->row == b->row && strcmp(a->name, b->name) == 0;
}

/* G_dos from s: every square when `all`, else those whose key changed (g_ddirty); returns the squares drawn */
static int world_dos_render(const PmapSrc *s, int all)
{
    static Label tmp[128];
    int n = 0;
    int nl;
    int x;
    int y;
    int i;
    int j;
    if (!g_dalloc) {
        pdos_surf_init(&g_dsurf, PMAP_DOS_W, PMAP_DOS_H, 0);     /* 1,024,000 bytes, black (host_alloc) */
        g_dalloc = 1;
        g_dvalid = 0;
    }
    all = all || !g_dvalid;
    memset(g_dirty, 0, sizeof g_dirty);         /* mark_square's table, used here for G_dos */
    for (x = 0; x < SQ_COLS; x++) {
        for (y = 0; y < SQ_ROWS; y++) {
            PmapDosKey *e = &g_dnew[x * SQ_ROWS + y];
            pmap_dos_key(s, x, y, e);
            if (all || memcmp(e, &g_dkey[x * SQ_ROWS + y], sizeof *e) != 0) {
                g_dirty[x * SQ_ROWS + y] = 1u;
            }
        }
    }
    nl = labels(s, tmp);
    for (i = 0; i < nl; i++) {
        DosLabel *l = &g_dlab_new[i];
        W16Rect sp;
        memset(l, 0, sizeof *l);
        l->col = tmp[i].col;
        l->row = tmp[i].row;
        memcpy(l->name, tmp[i].name, sizeof l->name);
        if (pmap_dos_ring_label(l->name, 16 * l->col, 16 * l->row, NULL, NULL, &sp)) {
            l->l = sp.l;
            l->t = sp.t;
            l->r = sp.r;
            l->b = sp.b;
        }
    }
    for (i = 0; !all && (i < nl || i < g_dnlab); i++) {
        if (i < nl) {
            for (j = 0; j < g_dnlab && !dos_same_label(&g_dlab_new[i], &g_dlab[j]); j++) {
            }
            if (j == g_dnlab || g_dlab[j].l != g_dlab_new[i].l || g_dlab[j].r != g_dlab_new[i].r ||
                g_dlab[j].t != g_dlab_new[i].t || g_dlab[j].b != g_dlab_new[i].b) {
                dos_mark_label(&g_dlab_new[i]);
                if (j < g_dnlab) {
                    dos_mark_label(&g_dlab[j]);
                }
            }
        }
        if (i < g_dnlab) {
            for (j = 0; j < nl && !dos_same_label(&g_dlab[i], &g_dlab_new[j]); j++) {
            }
            if (j == nl) {
                dos_mark_label(&g_dlab[i]);
            }
        }
    }
    if (all) {
        memset(g_dirty, 1, sizeof g_dirty);
    }
    memcpy(g_ddirty, g_dirty, sizeof g_ddirty);
    memcpy(g_dkey, g_dnew, sizeof g_dkey);
    memcpy(g_dlab, g_dlab_new, sizeof g_dlab);
    g_dnlab = nl;
    for (x = 0; x < SQ_COLS; x++) {
        for (y = 0; y < SQ_ROWS; y++) {
            int32_t ox = 16 * x;
            int32_t oy = 16 * y;
            int32_t r;
            W16Rect cell;
            if (!g_ddirty[x * SQ_ROWS + y]) {
                continue;
            }
            n++;
            for (r = 0; r < 16; r++) {
                memset(g_dsurf.px + (size_t)(oy + r) * (size_t)g_dsurf.stride + (size_t)ox, (int)PMAP_DOS_BLACK, 16u);
            }
            cell.l = (int16_t)ox;
            cell.t = (int16_t)oy;
            cell.r = (int16_t)(ox + 16);
            cell.b = (int16_t)(oy + 16);
            if (!g_dkey[x * SQ_ROWS + y].black) {
                pmap_dos_ring_square(s, x, y, &g_dsurf, ox, oy, &cell);
            }
            for (i = 0; i < g_dnlab; i++) {
                const DosLabel *l = &g_dlab[i];
                int k;
                if (l->r <= l->l || oy + 16 <= l->t || oy >= l->b) {
                    continue;
                }
                for (k = -1; k <= 1; k++) {     /* the copy of the label that meets the cell */
                    int32_t sh = k * PMAP_DOS_W;
                    W16Rect sp;
                    if (l->l + sh < ox + 16 && l->r + sh > ox) {
                        (void)pmap_dos_ring_label(l->name, 16 * l->col + sh, 16 * l->row, &g_dsurf, &cell, &sp);
                    }
                }
            }
        }
    }
    g_dvalid = 1;
    return n;
}

static void world_dos_update(void)
{
    static PmapSrc src;
    PmapState *g = &pmap_g;
    const PmapSnap *sn = pmap_snap_latest();
    uint64_t t0;
    int n;
    int x;
    int y;
    if (!g->ready || g->level >= 0 || pdos_assets_status() != PDOS_OK) {
        return;                                 /* no DOS profile: no DOS art (the ring stays black) */
    }
    if (g_dtried && g_dgen == sn->gen) {
        return;
    }
    t0 = pmap_wall_us();
    g_dtried = 1;
    g_dgen = sn->gen;
    pmap_src_snap(&src, sn);
    n = world_dos_render(&src, 0);
    g->world_dos_us += pmap_wall_us() - t0;
    g->n_world_dos_updates++;
    g->n_world_dos_squares += (uint32_t)n;
    if (g->lprof != PRESENT_PROFILE_DOS) {
        return;                                 /* the layer shows G_win */
    }
    if (n > DAMAGE_ALL_AT) {
        pmap_layer_damage_follow("zoom layer ring dos");    /* MODERN-42; MODERN-44: follows the view's move */
    } else {
        for (x = 0; x < SQ_COLS; x++) {
            for (y = 0; y < SQ_ROWS; y++) {
                if (g_ddirty[x * SQ_ROWS + y]) {
                    damage_square(x, y);
                }
            }
        }
    }
}

/* each canvas is a function of the latest snapshot alone, whenever it is brought up to date: the layer's profile's
 * at the tick and the core presents, the other one's when profiles.log samples it (7.4) */
void pmap_world_update_prof(int prof)
{
    if (prof == PRESENT_PROFILE_SNES) {
        return;                                 /* extension SNZ: drawn by the SNES graphics' play frame */
    }
    if (prof == PRESENT_PROFILE_DOS) {
        world_dos_update();
    } else {
        world_win_update();
    }
}

void pmap_world_update(void)
{
    pmap_world_update_prof(pmap_layer_profile());
}

void pmap_test_world_dos(const PmapSrc *s)
{
    (void)world_dos_render(s, 1);
    g_dtried = 1;
    g_dgen = pmap_snap_latest()->gen;
}
/* ---- end of extension D6d ---- */

#else
typedef int pmap_world_unused_t;               /* CIV_OBSERVER 0: no canvas (pmap_zoom.c) */
#endif /* CIV_OBSERVER */
