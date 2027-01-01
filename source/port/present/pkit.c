/*
 * pkit.c - MODERN-57: the Modern mod kit (pkit.h; docs/ext-MODKIT-record.md).  Portable C.
 *
 * Reads: the catalog compiled in (pkit_catalog.inc), the player's civdata0..4.rsc through host_data_read (only when
 * the player asks for a kit, from the Options dialog or the window menu, while the core waits), the screen the core
 * presented last and its provenance words (copied inside the observer's guard), the probes' picture table (pmod_pic)
 * and the faces' FONT ids (pmod_ui_face_res).  Writes only through the host's sink.  No emulated memory is written; no
 * clock or random number is read (P0).
 */
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "bs/pbs_assets.h"
#include "host.h"
#include "pkit.h"
#include "pmod.h"
#include "png.h"
#include "prov.h"
#include "w16_obs.h"

#include "pkit_catalog.inc"

int pkit_item_count(void)
{
    return PKIT_ITEMS;
}

const PkitItem *pkit_item(int i)
{
    return i >= 0 && i < PKIT_ITEMS ? &g_pkit_items[i] : NULL;
}

/* ---- the screen ----------------------------------------------------------------------------------------------- */
static const uint8_t *g_screen;
static int32_t g_sw, g_sh;
static uint8_t g_rgb[768];

void pkit_note_present(const uint8_t *screen, int32_t w, int32_t h, const uint8_t *rgb768)
{
    g_screen = screen;
    g_sw = w;
    g_sh = h;
    if (rgb768 != NULL) {
        memcpy(g_rgb, rgb768, sizeof g_rgb);
    }
}

int pkit_shot_take(PkitShot *s)
{
    int rc = -1;
#if CIV_OBSERVER
    int guard = !w16q_obs_inside();
    size_t n;
    memset(s, 0, sizeof *s);
    if (guard && !W16_OBS_GUARD_BEGIN(W16_OBS_IN_OTHER, W16_OBS_OTHER_COMMAND)) {
        return -1;
    }
    {
        const uint32_t *top = w16q_prov_screen_top();
        if (g_screen != NULL && top != NULL && g_sw > 0 && g_sh > 0) {
            n = (size_t)g_sw * (size_t)g_sh;
            s->idx = (uint8_t *)host_alloc(n);
            s->top = (uint32_t *)host_alloc(n * sizeof(uint32_t));
            memcpy(s->idx, g_screen, n);
            memcpy(s->top, top, n * sizeof(uint32_t));
            memcpy(s->rgb, g_rgb, sizeof s->rgb);
            s->w = g_sw;
            s->h = g_sh;
            rc = 0;
        }
    }
    if (guard) {
        W16_OBS_GUARD_END();
    }
#else
    memset(s, 0, sizeof *s);
#endif
    return rc;
}

void pkit_shot_free(PkitShot *s)
{
    host_free(s->idx);
    host_free(s->top);
    memset(s, 0, sizeof *s);
}

/* ---- the page ------------------------------------------------------------------------------------------------- */
static size_t pieces_len(const char *const *p)
{
    size_t n = 0u;
    for (; *p != NULL; p++) {
        n += strlen(*p);
    }
    return n;
}

static size_t pieces_cat(char *out, const char *const *p)
{
    size_t n = 0u;
    for (; *p != NULL; p++) {
        size_t k = strlen(*p);
        memcpy(out + n, *p, k);
        n += k;
    }
    return n;
}

int pkit_write_page(const PkitSink *o, PkitStats *st)
{
    size_t n = pieces_len(g_pkit_head) + pieces_len(g_pkit_catalog) + pieces_len(g_pkit_tail);
    char *b = (char *)host_alloc(n + 1u);
    size_t at = 0u;
    int rc;
    at += pieces_cat(b + at, g_pkit_head);
    at += pieces_cat(b + at, g_pkit_catalog);
    at += pieces_cat(b + at, g_pkit_tail);
    rc = o->write(o->ctx, "index.html", (const uint8_t *)b, at);
    host_free(b);
    st->items = PKIT_ITEMS;
    if (rc != 0) {
        st->write_fail++;
    }
    return rc == 0 ? 0 : -1;
}

/* ---- the references ------------------------------------------------------------------------------------------- */
static int put_png(const PkitSink *o, PkitStats *st, const char *dir, const char *safe, const uint32_t *px, int32_t w,
                   int32_t h, int alpha)
{
    char rel[256];
    size_t n = 0u;
    uint8_t *png = png_encode_small(px, w, h, alpha, &n);
    int rc;
    if (png == NULL) {
        return -1;
    }
    snprintf(rel, sizeof rel, "%s/%s.png", dir, safe);
    rc = o->write(o->ctx, rel, png, n);
    host_free(png);
    if (rc != 0) {
        st->write_fail++;
    }
    return rc;
}

int pkit_write_refs(const PkitSink *o, PkitStats *st)
{
    static const char *const names[5] = {"CivData0.rsc", "CivData1.rsc", "CivData2.rsc", "CivData3.rsc", "CivData4.rsc"};
    uint8_t *done = (uint8_t *)host_alloc((size_t)PKIT_ITEMS);
    int f;
    memset(done, 0, (size_t)PKIT_ITEMS);
    for (f = 0; f < 5; f++) {
        uint32_t size = 0u;
        uint32_t got = 0u;
        uint8_t *buf;
        int i;
        int r = host_data_read(names[f], NULL, 0u, &size);
        if ((r != HOST_DATA_SIZE && r != HOST_DATA_OK) || size == 0u) {
            continue;
        }
        buf = (uint8_t *)host_alloc(size);
        if (host_data_read(names[f], buf, size, &got) != HOST_DATA_OK || got != size) {
            host_free(buf);
            continue;
        }
        /* each picture of this file decoded once, for all its items (in the catalog's order) */
        for (i = 0; i < PKIT_ITEMS; i++) {
            const PkitItem *it = &g_pkit_items[i];
            uint32_t off = 0u;
            uint32_t len = 0u;
            PbsPic pic;
            int j;
            if (done[i] || it->file != f || it->pic < 0) {
                continue;
            }
            memset(&pic, 0, sizeof pic);
            if (pbs_rsc_find(buf, size, "CvPc", it->pic, &off, &len) != 1 ||
                pbs_cvpc_decode(buf + off, len, 0u, &pic) != PBS_DEC_OK) {
                for (j = i; j < PKIT_ITEMS; j++) {
                    if (!done[j] && g_pkit_items[j].file == f && g_pkit_items[j].pic == it->pic) {
                        done[j] = 1u;
                        st->ref_fail++;
                    }
                }
                continue;
            }
            for (j = i; j < PKIT_ITEMS; j++) {
                const PkitItem *q = &g_pkit_items[j];
                uint32_t *px;
                int32_t x;
                int32_t y;
                int tr = -1;
                int any_clear = 0;
                if (done[j] || q->file != f || q->pic != it->pic) {
                    continue;
                }
                done[j] = 1u;
                if (q->w <= 0 || q->h <= 0 || q->x < 0 || q->y < 0 || q->x + q->w > (int32_t)pic.w ||
                    q->y + q->h > (int32_t)pic.h) {
                    st->ref_fail++;
                    continue;
                }
                tr = q->alpha == PKIT_ALPHA_KEY ? q->key :
                     q->alpha == PKIT_ALPHA_TOPLEFT ? pic.px[(size_t)q->y * pic.w + (size_t)q->x] :
                     q->alpha == PKIT_ALPHA_PIC_TOPLEFT ? pic.px[0] : -1;
                px = (uint32_t *)host_alloc((size_t)q->w * (size_t)q->h * sizeof(uint32_t));
                for (y = 0; y < q->h; y++) {
                    for (x = 0; x < q->w; x++) {
                        uint8_t v = pic.px[(size_t)(q->y + y) * pic.w + (size_t)(q->x + x)];
                        uint32_t c = v < pic.ncolors ? ((uint32_t)pic.rgb[3 * v] << 16) |
                                                           ((uint32_t)pic.rgb[3 * v + 1] << 8) | pic.rgb[3 * v + 2]
                                                     : 0u;
                        if ((int)v == tr) {
                            px[(size_t)y * (size_t)q->w + (size_t)x] = 0u;
                            any_clear = 1;
                        } else {
                            px[(size_t)y * (size_t)q->w + (size_t)x] = 0xFF000000u | c;
                        }
                    }
                }
                if (put_png(o, st, "ref", q->safe, px, q->w, q->h, any_clear) == 0) {
                    st->refs++;
                }
                host_free(px);
            }
            pbs_pic_free(&pic);
        }
        host_free(buf);
    }
    for (f = 0; f < PKIT_ITEMS; f++) {
        if (!done[f] && g_pkit_items[f].file >= 0) {
            st->ref_fail++;                     /* its civdata file is missing */
        }
    }
    host_free(done);
    return 0;
}

/* ---- the contexts --------------------------------------------------------------------------------------------- */
#define CTX_NEAR 96                             /* the hits that join the first one's cluster */
#define CTX_PAD 40
#define CTX_MIN_W 220
#define CTX_MIN_H 160
#define CTX_MAX_W 640
#define CTX_MAX_H 440

typedef struct Hit {
    int32_t n, fx, fy, l, t, r, b;
} Hit;

static void hit_add(Hit *h, int32_t x, int32_t y)
{
    if (h->n == 0) {
        h->fx = x;
        h->fy = y;
        h->l = x;
        h->t = y;
        h->r = x + 1;
        h->b = y + 1;
    } else if (x >= h->fx - CTX_NEAR && x <= h->fx + CTX_NEAR && y >= h->fy - CTX_NEAR && y <= h->fy + CTX_NEAR) {
        h->l = x < h->l ? x : h->l;
        h->t = y < h->t ? y : h->t;
        h->r = x + 1 > h->r ? x + 1 : h->r;
        h->b = y + 1 > h->b ? y + 1 : h->b;
    }
    h->n++;
}

/* a picture's items by pixel: the smallest item holding each pixel (+1; 0 none) and the whole-picture item */
typedef struct PicMap {
    int16_t pic;
    int32_t w, h;
    int32_t *cell;
    int32_t whole;              /* the item covering the whole picture, -1 none */
} PicMap;

static PicMap *picmap_get(PicMap *maps, int *nmaps, int16_t pic)
{
    PicMap *m;
    int i;
    int32_t w = 0;
    int32_t h = 0;
    for (i = 0; i < *nmaps; i++) {
        if (maps[i].pic == pic) {
            return &maps[i];
        }
    }
    if (*nmaps >= 256) {
        return NULL;
    }
    m = &maps[(*nmaps)++];
    memset(m, 0, sizeof *m);
    m->pic = pic;
    m->whole = -1;
    for (i = 0; i < PKIT_ITEMS; i++) {
        const PkitItem *it = &g_pkit_items[i];
        if (it->mk == PKIT_MK_PIC && it->pic == pic) {
            w = it->x + it->w > w ? it->x + it->w : w;
            h = it->y + it->h > h ? it->y + it->h : h;
        }
    }
    m->w = w;
    m->h = h;
    if (w <= 0 || h <= 0) {
        return m;
    }
    m->cell = (int32_t *)host_alloc((size_t)w * (size_t)h * sizeof(int32_t));
    memset(m->cell, 0, (size_t)w * (size_t)h * sizeof(int32_t));
    /* larger items first, so a smaller one inside wins its pixels */
    {
        int pass;
        for (pass = 0; pass < 2; pass++) {
            for (i = 0; i < PKIT_ITEMS; i++) {
                const PkitItem *it = &g_pkit_items[i];
                int32_t x;
                int32_t y;
                int whole;
                if (it->mk != PKIT_MK_PIC || it->pic != pic) {
                    continue;
                }
                whole = it->x == 0 && it->y == 0 && it->w == w && it->h == h;
                if (whole) {
                    m->whole = i;
                    continue;
                }
                if ((pass == 0) != ((int64_t)it->w * it->h > 4096)) {
                    continue;
                }
                for (y = it->y; y < it->y + it->h; y++) {
                    for (x = it->x; x < it->x + it->w; x++) {
                        int32_t *c = &m->cell[(size_t)y * (size_t)w + (size_t)x];
                        const PkitItem *old = *c > 0 ? &g_pkit_items[*c - 1] : NULL;
                        if (old == NULL || (int64_t)it->w * it->h <= (int64_t)old->w * old->h) {
                            *c = i + 1;
                        }
                    }
                }
            }
        }
    }
    return m;
}

static void ctx_render(const PkitSink *o, PkitStats *st, const PkitShot *s, const char *safe, const Hit *h)
{
    int32_t bw = h->r - h->l;
    int32_t bh = h->b - h->t;
    int32_t w = bw + 2 * CTX_PAD;
    int32_t ht = bh + 2 * CTX_PAD;
    int32_t cx = (h->l + h->r) / 2;
    int32_t cy = (h->t + h->b) / 2;
    int32_t l;
    int32_t t;
    int32_t x;
    int32_t y;
    uint32_t *px;
    w = w < CTX_MIN_W ? CTX_MIN_W : w > CTX_MAX_W ? CTX_MAX_W : w;
    ht = ht < CTX_MIN_H ? CTX_MIN_H : ht > CTX_MAX_H ? CTX_MAX_H : ht;
    w = w > s->w ? s->w : w;
    ht = ht > s->h ? s->h : ht;
    l = cx - w / 2;
    t = cy - ht / 2;
    l = l < 0 ? 0 : l + w > s->w ? s->w - w : l;
    t = t < 0 ? 0 : t + ht > s->h ? s->h - ht : t;
    px = (uint32_t *)host_alloc((size_t)w * (size_t)ht * sizeof(uint32_t));
    for (y = 0; y < ht; y++) {
        for (x = 0; x < w; x++) {
            uint8_t v = s->idx[(size_t)(t + y) * (size_t)s->w + (size_t)(l + x)];
            px[(size_t)y * (size_t)w + (size_t)x] =
                0xFF000000u | ((uint32_t)s->rgb[3 * v] << 16) | ((uint32_t)s->rgb[3 * v + 1] << 8) | s->rgb[3 * v + 2];
        }
    }
    /* the outline: two pixels round the cluster, yellow and black dashes (seen on any picture) */
    {
        int32_t ol = h->l - 3 - l;
        int32_t ot = h->t - 3 - t;
        int32_t orr = h->r + 2 - l;
        int32_t ob = h->b + 2 - t;
        int k;
        for (k = 0; k < 2; k++) {
            for (x = ol + k; x <= orr - k; x++) {
                uint32_t c = ((x / 4) & 1) ? 0xFF101010u : 0xFFFFE000u;
                if (x >= 0 && x < w && ot + k >= 0 && ot + k < ht) px[(size_t)(ot + k) * (size_t)w + (size_t)x] = c;
                if (x >= 0 && x < w && ob - k >= 0 && ob - k < ht) px[(size_t)(ob - k) * (size_t)w + (size_t)x] = c;
            }
            for (y = ot + k; y <= ob - k; y++) {
                uint32_t c = ((y / 4) & 1) ? 0xFF101010u : 0xFFFFE000u;
                if (y >= 0 && y < ht && ol + k >= 0 && ol + k < w) px[(size_t)y * (size_t)w + (size_t)(ol + k)] = c;
                if (y >= 0 && y < ht && orr - k >= 0 && orr - k < w) px[(size_t)y * (size_t)w + (size_t)(orr - k)] = c;
            }
        }
    }
    if (put_png(o, st, "ctx", safe, px, w, ht, 0) == 0) {
        st->ctx_new++;
    }
    host_free(px);
}

/* the TILE words' dictionary ids to their sheet cells (pmod_tile_cells), remembered for one pass */
#define TILE_MEMO 4096
typedef struct TileMemo {
    int set;
    uint32_t id;
    int n;
    int cells[8];
} TileMemo;

int pkit_write_contexts(const PkitSink *o, const PkitShot *s, PkitStats *st)
{
    Hit *hits;
    Hit *tile;                  /* by the terrain sheet's cell (row * 16 + column) */
    TileMemo *memo;
    Hit glyph[64];
    Hit mat[256];
    Hit chrome[64];
    PicMap *maps;
    int nmaps = 0;
    int i;
    int32_t x;
    int32_t y;
    if (s == NULL || s->idx == NULL || s->top == NULL || s->w <= 0 || s->h <= 0) {
        return -1;
    }
    hits = (Hit *)host_alloc((size_t)PKIT_ITEMS * sizeof(Hit));
    memset(hits, 0, (size_t)PKIT_ITEMS * sizeof(Hit));
    tile = (Hit *)host_alloc(256 * sizeof(Hit));
    memset(tile, 0, 256 * sizeof(Hit));
    memo = (TileMemo *)host_alloc(TILE_MEMO * sizeof(TileMemo));
    memset(memo, 0, TILE_MEMO * sizeof(TileMemo));
    memset(glyph, 0, sizeof glyph);
    memset(mat, 0, sizeof mat);
    memset(chrome, 0, sizeof chrome);
    maps = (PicMap *)host_alloc(256 * sizeof(PicMap));
    for (y = 0; y < s->h; y++) {
        for (x = 0; x < s->w; x++) {
            uint32_t wd = s->top[(size_t)y * (size_t)s->w + (size_t)x];
            switch (w16q_prov_kind(wd)) {
            case W16_PROV_PIC: {
                const PmodPic *pp = pmod_pic(w16q_prov_pic_id(wd));
                PicMap *m;
                int32_t u = (int32_t)w16q_prov_pic_x(wd);
                int32_t v = (int32_t)w16q_prov_pic_y(wd);
                if (pp == NULL || (m = picmap_get(maps, &nmaps, (int16_t)pp->id)) == NULL) {
                    break;
                }
                if (m->whole >= 0) {
                    hit_add(&hits[m->whole], x, y);
                }
                if (m->cell != NULL && u < m->w && v < m->h && m->cell[(size_t)v * (size_t)m->w + (size_t)u] > 0) {
                    hit_add(&hits[m->cell[(size_t)v * (size_t)m->w + (size_t)u] - 1], x, y);
                }
                break;
            }
            case W16_PROV_TILE:
            {
                uint32_t id = w16q_prov_tile_dict(wd);
                TileMemo *t = &memo[id % TILE_MEMO];
                int k;
                if (!t->set || t->id != id) {
                    t->set = 1;
                    t->id = id;
                    t->n = pmod_tile_cells(id, t->cells, 8);
                }
                for (k = 0; k < t->n; k++) {
                    if (t->cells[k] >= 0 && t->cells[k] < 256) hit_add(&tile[t->cells[k]], x, y);
                }
            }
                break;
            case W16_PROV_GLYPH:
                hit_add(&glyph[w16q_prov_glyph_face(wd) & 63u], x, y);
                break;
            case W16_PROV_MATERIAL:
                hit_add(&mat[w16q_prov_material_index(wd)], x, y);
                break;
            case W16_PROV_CHROME:
                hit_add(&chrome[w16q_prov_chrome_element(wd) & 63u], x, y);
                break;
            default:
                break;
            }
        }
    }
    /* the keyed kinds to their items */
    for (i = 0; i < PKIT_ITEMS; i++) {
        const PkitItem *it = &g_pkit_items[i];
        if (it->mk == PKIT_MK_TILE) {
            if (it->mi >= 0 && it->mi < 256) hits[i] = tile[it->mi];
        } else if (it->mk == PKIT_MK_MATERIAL && it->mi >= 0 && it->mi < 256) {
            hits[i] = mat[it->mi];
        } else if (it->mk == PKIT_MK_CHROME && it->mi >= 0 && it->mi < 64) {
            hits[i] = chrome[it->mi];
        } else if (it->mk == PKIT_MK_GLYPH) {
            int f;
            for (f = 0; f < 64; f++) {
                int res = pmod_ui_face_res((uint32_t)f);
                if (glyph[f].n > 0 && (it->mi == -1 ? f == 0 : it->mi == -2 ? f == W16_PROV_FACE_CHROME
                                                                            : res == it->mi)) {
                    hits[i] = glyph[f];
                    break;
                }
            }
        }
    }
    for (i = 0; i < PKIT_ITEMS; i++) {
        char rel[256];
        const PkitItem *it = &g_pkit_items[i];
        snprintf(rel, sizeof rel, "ctx/%s.png", it->safe);
        if (hits[i].n > 0) {
            st->ctx_seen++;
            if (!o->exists(o->ctx, rel)) {
                ctx_render(o, st, s, it->safe, &hits[i]);
            }
        }
        if (o->exists(o->ctx, rel)) {
            st->ctx_have++;
        }
    }
    for (i = 0; i < nmaps; i++) {
        host_free(maps[i].cell);
    }
    host_free(maps);
    host_free(hits);
    host_free(tile);
    host_free(memo);
    return 0;
}
