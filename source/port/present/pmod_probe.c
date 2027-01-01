/*
 * pmod_probe.c - MODERN-02b: the probes that keep the provenance of the core's own pixel loops, the picture table,
 * the TILE dictionary, the colour substitutions and the verification (docs/modern-provenance-design.md 2, 4 "Core"
 * and "Verification", with the corrections of its section 10).  Portable C.
 *
 * What moves the words:
 *  - w16 (MODERN-02a): BitBlt SRCCOPY, CreateBitmap/SetBitmapBits/GetBitmapBits/CreateDIBitmap through the block
 *    shadows, fills, lines, glyphs and the chrome;
 *  - w16 and the runtime (this phase, correction 10.2): hmemcpy (kernel_misc.c) and memcpy, _fmemcpy, movedata,
 *    movmem, setmem/_fsetmem/memset (rt_mem.c) copy or fill the block shadows with the bytes, so TileExtract 11A8:05C7
 *    and every cutter built on it (ExtractPictureTile1x 10E8:33B9, ExtractPictureTile2x 11E8:097C, ExtractScaledTile
 *    1160:33FC, PortTileBlt's scaled path), CopyTile 11A8:0328, RawPortToPort 10D0:06C0 and RawPortFillColor
 *    10D0:02BA (MATERIAL) need no probe of their own;
 *  - the probes here, for the loops that write byte by byte, each taking its arguments at the entry (a stack of
 *    captures) and replaying the same geometry on the shadows at the exit:
 *      GR_PicRead 10B8:079D        the port's hRawBits becomes PIC(table index, x, y); the bytes are kept;
 *      RenderTileFromKey 1118:0000 the tile becomes TILE(dict(key, terrain), x, y), below NONE; the bytes are kept;
 *      OverlayTile 11A8:076F       keyed copy (below = the old top), with the core's clipping and its last-pixel
 *                                  omission on the whole-tile path (findings V4);
 *      CompositeTileToBuffer 11A8:13C0 and DrawTileToPortPixels 11A8:15CE: the unkeyed, keyed and DDA-scaled paths
 *                                  with g_tileScaleNum/Den (13A0:0000/0002) as read at the entry;
 *      FillTileRect 11A8:02AD      MATERIAL(colour);
 *      ReplaceTileColor 11A8:022F  (entry) the pair (from, to) is recorded for verification; (exit) the pixels at
 *                                  `to` whose word is NONE become MATERIAL(to) (correction 10.14);
 *      DrawSmTiles 1210:09B4, PlotSmMapSquare 1210:07AE (exit; MODERN-11b): the world-map window's visible client
 *                                  pixels still NONE become MATERIAL(index) (the small map is palette fills).
 *    The game's other palette fills are GDI's (gdi_draw.c: FillRectLogical's pattern brush of one entry is MATERIAL).
 * A key 0 means the shape's first pixel, as in the core (the argument the core overwrites is taken at the entry).
 *
 * The verification (pmod_verify) checks a word against the pixel's index byte: PIC against the table's copy of the
 * picture (or a recorded substitution of it, or two in a row: MODERN-32, a sentried unit's grey), TILE against RenderTileFromKey's bytes, MATERIAL against its index;
 * GLYPH and CHROME are the GDI's own writes and stand.  A word that fails costs only its Modern art.
 *
 * P0: inside the observer's guard, reading through w16q_* only; writing the planes (host memory) and this module's
 * tables.  With the planes off every hit returns at its first branch and nothing is allocated.
 */
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "host.h"
#include "observe.h"
#include "pmod.h"
#include "pmod_int.h"                     /* MODERN-21: pmod_water_key; F360: pmod_water_tile_key */
#include "present.h"
#include "prov.h"
#include "w16_obs.h"
#include "pmap_int.h"
#include "map/pmap_rules.h"
#include "seakey.h"                        /* F360: the Ocean-road key */

/* the core's globals and offsets (core/gen/civ_layout.h) */
#define VA_TILE_SCALE_NUM 0x13A00000u      /* g_tileScaleNum */
#define VA_TILE_SCALE_DEN 0x13A00002u      /* g_tileScaleDen */
#define VA_TILE_NOCLIP 0x13980000u         /* g_tileDrawNoClip */
#define VA_IS16 0x142017A8u                /* g_is16ColorDisplay */
#define OF_PORT_BOUNDS 0x4u                /* GrPort.bounds (RECT) */
#define OF_PORT_W 0xCu
#define OF_PORT_H 0xEu
#define OF_PORT_ROWBYTES 0x10u
#define OF_PORT_RAW 0x12u                  /* GrPort.hRawBits */

/* ---- tables ------------------------------------------------------------------------------------------------- */
static PmodPic g_pic[PMOD_PIC_MAX];
static uint32_t g_npic;

static PmodTile *g_tile;            /* g_ntile entries, g_tcap allocated; id = index + 1 */
static uint32_t g_ntile, g_tcap;
static uint32_t *g_thash;           /* open addressing over (key, terrain): id, 0 empty */
static uint32_t g_thcap;

static uint32_t g_subst[256][8];    /* bit `to` of row `from` */
/* MODERN-32: the substitutions of two steps, bit `to` of row `from` when some m has (from, m) and (m, to) recorded: a
 * sentried unit (DrawUnitAt 1110:10DB..114C) is its civ's sprite, whose key colours InitGameColorTables (10E8:3160,
 * 10E8:3186) made the civ's colours, copied and greyed (the civ's dark colour to the EGA grey 8, its light colour to
 * the grey 7); made again whenever a pair is new (subst_add; rare: the civ colours at a game's start, a grey) */
static uint32_t g_subst2[256][8];
static PmodProbeStats g_st;
static uint32_t g_gen;              /* MODERN-15: changes with what the tables say (pmod_probe_gen) */
static uint32_t g_fresh;                  /* MODERN-27: of g_gen's changes, the new tiles' */

const PmodPic *pmod_pic(uint32_t index)
{
    return index < g_npic && g_pic[index].px != NULL ? &g_pic[index] : NULL;
}

uint32_t pmod_pic_count(void)
{
    return g_npic;
}

const PmodTile *pmod_tile(uint32_t id)
{
    return id >= 1u && id <= g_ntile ? &g_tile[id - 1u] : NULL;
}

uint32_t pmod_tile_count(void)
{
    return g_ntile;
}

/* MODERN-31: picture claim w at tile pixel (u, v) of t: its placement noted (once) */
static void place_note(PmodTile *t, uint32_t w, int32_t u, int32_t v)
{
    uint32_t pic = w16q_prov_pic_id(w);
    int32_t dx = (int32_t)w16q_prov_pic_x(w) - u;
    int32_t dy = (int32_t)w16q_prov_pic_y(w) - v;
    uint32_t k;
    for (k = 0u; k < t->nplace; k++) {
        if (t->place[k].pic == pic && t->place[k].dx == dx && t->place[k].dy == dy) {
            return;
        }
    }
    if (t->nplace < PMOD_TILE_PLACE) {
        t->place[t->nplace].pic = (uint16_t)pic;
        t->place[t->nplace].u = (uint8_t)u;
        t->place[t->nplace].v = (uint8_t)v;
        t->place[t->nplace].dx = (int16_t)dx;
        t->place[t->nplace].dy = (int16_t)dy;
        t->nplace++;
    }
}

void pmod_test_tile_place(uint32_t id, uint32_t word, int u, int v)
{
    if (id >= 1u && id <= g_ntile && w16q_prov_kind(word) == W16_PROV_PIC) {
        place_note(&g_tile[id - 1u], word, u, v);
        g_gen++;
    }
}

int pmod_subst(uint8_t from, uint8_t to)
{
    return (g_subst[from][to >> 5] >> (to & 31u)) & 1u;
}

/* MODERN-32: the pair (from, to) recorded, the two-step closure made again when it is new */
static void subst_add(uint8_t from, uint8_t to)
{
    uint32_t a;
    if (pmod_subst(from, to)) {
        return;
    }
    g_gen++;                                  /* MODERN-15 */
    g_subst[from][to >> 5] |= 1u << (to & 31u);
    memset(g_subst2, 0, sizeof g_subst2);
    for (a = 0u; a < 256u; a++) {
        uint32_t j;
        for (j = 0u; j < 8u; j++) {
            uint32_t bits = g_subst[a][j];
            while (bits != 0u) {
                uint32_t b = 0u;
                uint32_t k;
                while (((bits >> b) & 1u) == 0u) {
                    b++;
                }
                bits &= ~(1u << b);
                for (k = 0u; k < 8u; k++) {
                    g_subst2[a][k] |= g_subst[j * 32u + b][k];
                }
            }
        }
    }
}

const PmodProbeStats *pmod_probe_stats(void)
{
    return &g_st;
}

uint32_t pmod_probe_gen(void)
{
    return g_gen;
}

uint32_t pmod_probe_memo_gen(void)
{
    return g_gen - g_fresh;
}

/* MODERN-15: picture table entry t about to hold w x h bytes px: 1 when that is not what it holds */
static int pic_differs(uint32_t t, int32_t w, int32_t h, const uint8_t *px, int32_t stride)
{
    int32_t y;
    if (t >= g_npic || g_pic[t].px == NULL || g_pic[t].w != w || g_pic[t].h != h) {
        return 1;
    }
    for (y = 0; y < h; y++) {
        if (memcmp(g_pic[t].px + (size_t)y * (size_t)w, px + (size_t)y * (size_t)stride, (size_t)w) != 0) {
            return 1;
        }
    }
    return 0;
}

void pmod_probe_reset(void)
{
    uint32_t i;
    for (i = 0u; i < g_npic; i++) {
        host_free(g_pic[i].px);
    }
    memset(g_pic, 0, sizeof g_pic);
    g_npic = 0u;
    host_free(g_tile);
    host_free(g_thash);
    g_tile = NULL;
    g_thash = NULL;
    g_ntile = g_tcap = g_thcap = 0u;
    memset(g_subst, 0, sizeof g_subst);
    memset(g_subst2, 0, sizeof g_subst2);     /* MODERN-32 */
    memset(&g_st, 0, sizeof g_st);
    g_gen++;
}

static uint32_t thash(uint32_t key, int terrain)
{
    uint32_t h = key * 2654435761u ^ ((uint32_t)(terrain + 1) * 40503u);
    return h ^ (h >> 15);
}

/* MODERN-51 (pmod.h): the id of (key, terrain) when the dictionary has it, 0 else */
uint32_t pmod_tile_find(uint32_t key, int terrain)
{
    uint32_t i;
    if (g_thcap == 0u) {
        return 0u;
    }
    for (i = thash(key, terrain) & (g_thcap - 1u);; i = (i + 1u) & (g_thcap - 1u)) {
        uint32_t id = g_thash[i];
        if (id == 0u) {
            return 0u;
        }
        if (g_tile[id - 1u].key == key && g_tile[id - 1u].terrain == terrain) {
            return id;
        }
    }
}

/* the id of (key, terrain), made when new (0: the dictionary is full) */
static uint32_t tile_id(uint32_t key, int terrain, int *fresh)
{
    uint32_t i;
    *fresh = 0;
    if (g_thcap != 0u) {
        for (i = thash(key, terrain) & (g_thcap - 1u);; i = (i + 1u) & (g_thcap - 1u)) {
            uint32_t id = g_thash[i];
            if (id == 0u) {
                break;
            }
            if (g_tile[id - 1u].key == key && g_tile[id - 1u].terrain == terrain) {
                return id;
            }
        }
    }
    if (g_ntile >= PMOD_TILE_MAX) {
        return 0u;
    }
    if (g_ntile == g_tcap) {
        uint32_t cap = g_tcap != 0u ? 2u * g_tcap : 256u;
        PmodTile *t = (PmodTile *)host_alloc((size_t)cap * sizeof *t);
        if (g_tile != NULL) {
            memcpy(t, g_tile, (size_t)g_ntile * sizeof *t);
            host_free(g_tile);
        }
        g_tile = t;
        g_tcap = cap;
    }
    if (2u * (g_ntile + 1u) > g_thcap) {     /* rehash at half load */
        uint32_t cap = g_thcap != 0u ? 2u * g_thcap : 1024u;
        uint32_t k;
        host_free(g_thash);
        g_thash = (uint32_t *)host_alloc((size_t)cap * sizeof(uint32_t));
        g_thcap = cap;
        for (k = 0u; k < g_ntile; k++) {
            for (i = thash(g_tile[k].key, g_tile[k].terrain) & (cap - 1u); g_thash[i] != 0u; i = (i + 1u) & (cap - 1u)) {
            }
            g_thash[i] = k + 1u;
        }
    }
    memset(&g_tile[g_ntile], 0, sizeof g_tile[g_ntile]);
    g_tile[g_ntile].key = key;
    g_tile[g_ntile].terrain = (int16_t)terrain;
    g_ntile++;
    for (i = thash(key, terrain) & (g_thcap - 1u); g_thash[i] != 0u; i = (i + 1u) & (g_thcap - 1u)) {
    }
    g_thash[i] = g_ntile;
    *fresh = 1;
    return g_ntile;
}

/* ---- the verification (design 4) ----------------------------------------------------------------------------- */
int pmod_verify(uint32_t word, uint8_t index, int *subst)
{
    uint32_t k = w16q_prov_kind(word);
    if (subst != NULL) {
        *subst = 0;
    }
    if (k == W16_PROV_PIC) {
        const PmodPic *p = pmod_pic(w16q_prov_pic_id(word));
        uint32_t x = w16q_prov_pic_x(word);
        uint32_t y = w16q_prov_pic_y(word);
        uint8_t b;
        if (p == NULL || (int32_t)x >= p->w || (int32_t)y >= p->h) {
            return 0;
        }
        b = p->px[(size_t)y * (size_t)p->w + x];
        if (b == index) {
            return 1;
        }
        if (pmod_subst(b, index)) {
            if (subst != NULL) {
                *subst = 1;
            }
            return 1;
        }
        if ((g_subst2[b][index >> 5] >> (index & 31u)) & 1u) {
            if (subst != NULL) {
                *subst = 2;                   /* MODERN-32: a sentried unit's grey */
            }
            return 1;
        }
        return 0;
    }
    if (k == W16_PROV_TILE) {
        const PmodTile *t = pmod_tile(w16q_prov_tile_dict(word));
        uint32_t x = w16q_prov_tile_x(word);
        uint32_t y = w16q_prov_tile_y(word);
        return t != NULL && (int32_t)x < t->w && (int32_t)y < t->h && t->ref[y * (uint32_t)t->w + x] == index;
    }
    if (k == W16_PROV_MATERIAL) {
        return w16q_prov_material_index(word) == index;
    }
    return k == W16_PROV_GLYPH || k == W16_PROV_CHROME;
}

/* ---- tests (pmod.h "tests"): the tables as the probes would fill them ---------------------------------------------- */
int pmod_test_pic(uint32_t index, uint16_t id, uint8_t base, int32_t w, int32_t h, const uint8_t *px)
{
    if (index >= PMOD_PIC_MAX || w <= 0 || h <= 0 || px == NULL) {
        return -1;
    }
    if (g_pic[index].id != id || g_pic[index].base != base || pic_differs(index, w, h, px, w)) {
        g_gen++;                              /* MODERN-15 */
    }
    host_free(g_pic[index].px);
    g_pic[index].id = id;
    g_pic[index].base = base;
    g_pic[index].w = w;
    g_pic[index].h = h;
    g_pic[index].px = (uint8_t *)host_alloc((size_t)w * (size_t)h);
    memcpy(g_pic[index].px, px, (size_t)w * (size_t)h);
    if (g_npic <= index) {
        g_npic = index + 1u;
    }
    return 0;
}

uint32_t pmod_test_tile(uint32_t key, int16_t terrain, const uint8_t ref[32 * 32], uint32_t bare_key,
                        const uint8_t *terrain_px)
{
    int fresh = 0;
    uint32_t id = tile_id(key, terrain, &fresh);
    g_gen++;                                  /* MODERN-15 */
    if (id != 0u) {
        PmodTile *t = &g_tile[id - 1u];
        t->w = 32;
        t->h = 32;
        memcpy(t->ref, ref, sizeof t->ref);
        t->bare_key = bare_key;
        t->bare_ok = (uint8_t)(terrain_px != NULL);
        if (terrain_px != NULL) {
            memcpy(t->terrain_px, terrain_px, sizeof t->terrain_px);
        }
    }
    return id;
}

/* DISPLAY-69 (C; the user's request of 2026-11-26: grey out sentried units at zoom -2 in Modern): the zoom layer's
 * world canvas draws a sentried unit's grey copy itself (pmap_win.c unit_at, as DrawUnitAt 1110:1081: the civ's dark
 * colour -> nearest 8, its light -> nearest 7), so the core's ReplaceTileColor need not have shown those pairs; they are
 * recorded as the probe records them (the game's thread: mw_res_load) */
void pmod_subst_note(uint8_t from, uint8_t to)
{
    subst_add(from, to);
}

void pmod_test_subst(uint8_t from, uint8_t to)
{
    subst_add(from, to);                      /* MODERN-15: g_gen when new; MODERN-32: the two-step closure */
}

#if CIV_OBSERVER

static int16_t w16s(int32_t v)
{
    return (int16_t)(uint16_t)(uint32_t)v;
}

/* ---- the planes of a block, by address --------------------------------------------------------------------------- */
typedef struct Pl {
    uint16_t first;
    uint32_t base;              /* the address's index in its block */
    int ok;
} Pl;

static Pl pl_of(vptr_t p)
{
    Pl o;
    memset(&o, 0, sizeof o);
    o.ok = w16q_prov_addr(p, &o.first, &o.base) == 0;
    return o;
}

/* the index of byte off from the plane's address: huge (AHINCR: contiguous) or far (the offset wraps) */
static uint32_t ix(const Pl *p, int32_t off, int huge)
{
    if (huge) {
        return (uint32_t)((int64_t)p->base + off);
    }
    return (p->base & 0xFFFF0000u) | ((p->base + (uint32_t)off) & 0xFFFFu);
}

static uint32_t *plane(const Pl *p, int below, int create, uint32_t *n)
{
    uint32_t m = 0u;
    uint32_t *q = p->ok ? w16q_prov_block_plane(p->first, below, create, &m) : NULL;
    *n = q != NULL ? m : 0u;
    return q;
}

/* A writer of one replay: the source's planes (none: NONE) and the destination's (made at the first word that is
 * not NONE).  keyed: below = the old top, top = the source's top; opaque: both of the source's. */
typedef struct Wr {
    Pl s, d;
    int s_huge, d_huge;
    const uint32_t *st, *sb;
    uint32_t sn;
    uint32_t *dt, *db;
    uint32_t dn;
    const uint8_t *sbytes;      /* the source's bytes (the key test) */
    int32_t sbn;
    uint8_t key;
    int keyed;
    uint32_t written;
} Wr;

static void wr_open(Wr *w, vptr_t src, int s_huge, vptr_t dst, int d_huge)
{
    uint32_t n;
    memset(w, 0, sizeof *w);
    w->s = pl_of(src);
    w->d = pl_of(dst);
    w->s_huge = s_huge;
    w->d_huge = d_huge;
    w->st = plane(&w->s, 0, 0, &w->sn);
    w->sb = plane(&w->s, 1, 0, &n);
    if (w->sb != NULL && n != w->sn) {
        w->sb = NULL;
    }
    w->dt = plane(&w->d, 0, 0, &w->dn);
    w->db = plane(&w->d, 1, 0, &n);
}

static void wr_put(Wr *w, uint32_t di, uint32_t top, uint32_t below)
{
    uint32_t n;
    if (!w->d.ok) {
        return;
    }
    if (w->dt == NULL) {
        if (top == W16_PROV_NONE && below == W16_PROV_NONE) {
            return;
        }
        w->dt = plane(&w->d, 0, 1, &w->dn);
    }
    if (di >= w->dn) {
        return;
    }
    if (w->db == NULL && below != W16_PROV_NONE) {
        w->db = plane(&w->d, 1, 1, &n);
    }
    w->dt[di] = top;
    if (w->db != NULL) {
        w->db[di] = below;
    }
    w->written++;
}

/* the byte at src offset s goes to dst offset d (the key already tested) */
static void wr_copy(Wr *w, int32_t d, int32_t s)
{
    uint32_t si = ix(&w->s, s, w->s_huge);
    uint32_t di = ix(&w->d, d, w->d_huge);
    uint32_t top = w->st != NULL && si < w->sn ? w->st[si] : W16_PROV_NONE;
    if (w->keyed) {
        uint32_t old = w->dt != NULL && di < w->dn ? w->dt[di] : W16_PROV_NONE;
        wr_put(w, di, top, old);
    } else {
        wr_put(w, di, top, w->sb != NULL && si < w->sn ? w->sb[si] : W16_PROV_NONE);
    }
}

static void wr_emit(void *ctx, int32_t d, int32_t s, int all)
{
    Wr *w = (Wr *)ctx;
    if (!all && (s < 0 || s >= w->sbn || w->sbytes[s] == w->key)) {
        return;
    }
    wr_copy(w, d, s);
}

/* ---- the captures ----------------------------------------------------------------------------------------------- */
#define CAP_DEPTH 16
typedef struct Cap {
    uint16_t id;
    int16_t a[8];
    uint32_t p0, p1;
    int16_t num, den, noclip, is16;
} Cap;
static Cap g_cap[CAP_DEPTH];
static int g_ncap;

static void cap_push(const Cap *c)
{
    if (g_ncap == CAP_DEPTH) {
        memmove(&g_cap[0], &g_cap[1], (CAP_DEPTH - 1) * sizeof g_cap[0]);
        g_ncap--;
    }
    g_cap[g_ncap++] = *c;
}

static int cap_pop(uint16_t id, Cap *out)
{
    int i;
    for (i = g_ncap - 1; i >= 0; i--) {
        if (g_cap[i].id == id) {
            *out = g_cap[i];
            g_ncap = i;                       /* a capture above it lost its exit (an unwound frame) */
            return 1;
        }
    }
    return 0;
}

/* a block by handle: its base and size; the tile header's sides */
static int tile_of(uint16_t h, vptr_t *base, int16_t *tw, int16_t *th)
{
    uint32_t size;
    int ok = 1;
    if (h == 0u || w16q_block(h, base, &size) != 1 || size < 4u) {
        return 0;
    }
    *tw = (int16_t)w16q_rd16(*base, &ok);
    *th = (int16_t)w16q_rd16(*base + 2u, &ok);
    return ok && *tw > 0 && *th > 0 && (uint32_t)*tw * (uint32_t)*th + 4u <= size;
}

/* a host copy of n bytes at p (host_alloc), NULL when unreadable */
static uint8_t *bytes_of(vptr_t p, uint32_t n)
{
    uint8_t *b = (uint8_t *)host_alloc(n != 0u ? n : 1u);
    if (w16q_read(p, b, n) != n) {
        host_free(b);
        return NULL;
    }
    return b;
}

/* ---- GR_PicRead 10B8:079D (exit) ------------------------------------------------------------------------------- */
static void pic_read(const Cap *c)
{
    vptr_t port = c->p0;
    uint16_t id = (uint16_t)c->a[0];
    uint8_t base = (uint8_t)c->a[1];
    int ok = 1;
    int32_t w;
    int32_t h;
    int32_t rb;
    uint16_t hraw;
    vptr_t raw;
    uint32_t size;
    uint32_t t;
    uint8_t *buf;
    uint32_t *top;
    uint32_t n;
    Pl pl;
    int32_t x;
    int32_t y;
    if (w16q_ret_ax() != 0u) {
        return;                               /* the conversion cancelled: no picture */
    }
    w = (int16_t)w16q_rd16(port + OF_PORT_W, &ok);
    h = (int16_t)w16q_rd16(port + OF_PORT_H, &ok);
    rb = (int16_t)w16q_rd16(port + OF_PORT_ROWBYTES, &ok);
    hraw = w16q_rd16(port + OF_PORT_RAW, &ok);
    if (!ok || w <= 0 || h <= 0 || rb < w || hraw == 0u || w16q_block(hraw, &raw, &size) != 1 ||
        (uint64_t)rb * (uint64_t)h > size) {
        g_st.refused++;
        return;
    }
    for (t = 0u; t < g_npic && !(g_pic[t].id == id && g_pic[t].base == base); t++) {
    }
    if (t == g_npic) {
        if (g_npic == PMOD_PIC_MAX) {
            g_st.pic_full++;
            return;
        }
        g_npic++;
        g_pic[t].id = id;
        g_pic[t].base = base;
        g_gen++;                              /* MODERN-15 */
    }
    buf = bytes_of(raw, (uint32_t)(rb * h));
    if (buf == NULL) {
        g_st.refused++;
        return;
    }
    if (pic_differs(t, w, h, buf, rb)) {
        g_gen++;                              /* MODERN-15: the picture read again, other bytes */
    }
    host_free(g_pic[t].px);
    g_pic[t].w = w;
    g_pic[t].h = h;
    g_pic[t].px = (uint8_t *)host_alloc((size_t)w * (size_t)h);
    for (y = 0; y < h; y++) {
        memcpy(g_pic[t].px + (size_t)y * (size_t)w, buf + (size_t)y * (size_t)rb, (size_t)w);
    }
    host_free(buf);
    pl = pl_of(raw);
    top = plane(&pl, 0, 1, &n);
    if (top != NULL) {
        uint32_t nb = 0u;
        uint32_t *below = plane(&pl, 1, 0, &nb);
        if (below != NULL && nb != n) {
            below = NULL;
        }
        for (y = 0; y < h; y++) {
            for (x = 0; x < rb; x++) {
                uint32_t i = ix(&pl, y * rb + x, 1);
                if (i < n) {
                    top[i] = x < w && x <= 0x7FF && y <= 0x3FF ? w16q_prov_pic(t, (uint32_t)x, (uint32_t)y)
                                                                : W16_PROV_NONE;
                    if (below != NULL) {
                        below[i] = W16_PROV_NONE;
                    }
                }
            }
        }
    }
    g_st.pic_reads++;
}

/* ---- RenderTileFromKey 1118:0000 (exit) --------------------------------------------------------------------------- */
static PmapSrc g_bare_base;

static uint8_t bare_px(const PmapSrc *s, int32_t x, int32_t y)
{
    (void)s;
    if (x >= 80 && x < 160 && y >= 100 && y < 200) {
        return 0u;                            /* the human's known-improvement layer (pmap_modern.c) */
    }
    return g_bare_base.px(&g_bare_base, x, y);
}

/* MODERN-21: the ocean bodies of the live map (pmod_water_sync), asked by an open-sea key: the map's terrain bytes
 * read again each time (50 rows; a new game or a loaded save changes them), the Ocean flags made again only when they
 * changed, and the bodies only when those did (the map layer syncs the same table from its snapshot) */
static void water_live(const PmapSrc *src)
{
    static uint8_t raw[4000];
    static uint8_t last[4000];
    static uint8_t sea[4000];
    static int have;
    int i;
    if (!pmap_live_map(raw)) {
        return;
    }
    if (!have || memcmp(raw, last, sizeof raw) != 0) {
        memcpy(last, raw, sizeof raw);
        for (i = 0; i < 4000; i++) {
            sea[i] = (uint8_t)(src->tbm[raw[i]] == 10);   /* GetTerrainType: Ocean */
        }
        have = 1;
    }
    (void)pmod_water_sync(sea);
}

static void tile_render(const Cap *c)
{
    uint16_t ht = (uint16_t)c->a[0];
    uint32_t key = (uint32_t)(uint16_t)c->a[1] | ((uint32_t)(uint16_t)c->a[2] << 16);
    int x = c->a[3];
    int y = c->a[4];
    const PmapSrc *src = pmap_src_live();
    int terrain = src != NULL && src->px != NULL && src->tbm != NULL ? mw_terrain(src, x, y) : -1;
    vptr_t base;
    int16_t tw;
    int16_t th;
    uint8_t *b;
    uint32_t id;
    uint32_t dkey = key;            /* MODERN-21: the dictionary's key, PMOD_KEY_STILL for the open sea */
    int fresh;
    Pl pl;
    uint32_t *top;
    uint32_t *below;
    uint32_t n;
    uint32_t nb = 0u;
    int32_t u;
    int32_t v;
    if (!tile_of(ht, &base, &tw, &th) || tw > 32 || th > 32) {
        g_st.refused++;
        return;
    }
    b = bytes_of(base + 4u, (uint32_t)(tw * th));
    if (b == NULL) {
        g_st.refused++;
        return;
    }
    if (terrain == 10 && (pmod_water_open_key(key) || seakey_is(key))) {
        water_live(src);
        dkey = pmod_water_tile_key(key, x, y);   /* F360: an open-sea square with a road or railroad still too */
    }
    id = tile_id(dkey, terrain, &fresh);
    if (id == 0u) {
        g_st.tile_full++;
    } else {
        PmodTile *t = &g_tile[id - 1u];
        if (fresh || t->w != tw || t->h != th || memcmp(t->ref, b, (size_t)(tw * th)) != 0) {
            g_gen++;                          /* MODERN-15 */
            /* MODERN-27: a new tile: no word held its id before (the ids are given here, in order, never again but
             * after pmod_probe_reset), so no pixel composed before read it: the caches only (pmod_probe_memo_gen) */
            g_fresh += (uint32_t)(fresh != 0);
        }
        t->w = tw;
        t->h = th;
        memcpy(t->ref, b, (size_t)(tw * th));
        if (fresh && tw == 32 && th == 32 && terrain >= 0) {
            /* the square's bare appearance (pmap_modern.c's rule: the known-improvement layer cleared) */
            uint8_t bare[32 * 32];
            PmapSrc w = *src;
            int k;
            g_bare_base = *src;
            w.px = bare_px;
            (void)mw_res_load();               /* the shapes the bare tile is drawn from (read, P0) */
            t->bare_key = mw_key(&w, x, y);
            mw_render_key(t->bare_key, terrain, bare);
            t->bare_key |= dkey & PMOD_KEY_STILL;         /* MODERN-21 */
            for (k = 0; k < 32 * 32; k++) {
                t->terrain_px[k] = (uint8_t)(bare[k] == t->ref[k]);
            }
            t->bare_ok = 1u;
        }
    }
    host_free(b);
    pl = pl_of(base + 4u);
    top = plane(&pl, 0, id != 0u, &n);
    below = plane(&pl, 1, 0, &nb);
    if (below != NULL && nb != n) {
        below = NULL;
    }
    if (top != NULL) {
        PmodTile *t = id != 0u ? &g_tile[id - 1u] : NULL;
        PmodPlace pp0[PMOD_TILE_PLACE];
        uint8_t np0 = 0u;
        if (t != NULL) {
            np0 = t->nplace;                  /* MODERN-31: the placements of this render */
            memcpy(pp0, t->place, sizeof pp0);
            t->nplace = 0u;
        }
        for (v = 0; v < th; v++) {
            for (u = 0; u < tw; u++) {
                uint32_t i = ix(&pl, v * tw + u, 0);
                if (i < n) {
                    if (t != NULL && t->bare_ok && !t->terrain_px[v * tw + u] &&
                        w16q_prov_kind(top[i]) == W16_PROV_PIC) {
                        place_note(t, top[i], u, v);   /* MODERN-31 */
                        continue;   /* design correction 10.12: a road, river or improvement pixel keeps the
                                       picture claim the composites gave it (its own asset; overflow 10.13) */
                    }
                    top[i] = id != 0u ? w16q_prov_tile(id, (uint32_t)u, (uint32_t)v) : W16_PROV_NONE;
                    if (below != NULL) {
                        below[i] = W16_PROV_NONE;
                    }
                }
            }
        }
        if (t != NULL && (t->nplace != np0 || memcmp(pp0, t->place, (size_t)np0 * sizeof pp0[0]) != 0)) {
            g_gen++;                          /* MODERN-31: what the covered squares draw changed */
            g_fresh += (uint32_t)(fresh != 0);   /* a new tile's: no pixel composed before read them (MODERN-27) */
        }
    }
    g_st.tile_renders++;
}

/* ---- OverlayTile 11A8:076F (exit) ------------------------------------------------------------------------------ */
static void overlay(const Cap *c)
{
    vptr_t sb;
    vptr_t db;
    int16_t sw;
    int16_t sh;
    int16_t dw;
    int16_t dh;
    int16_t x = c->a[2];
    int16_t y = c->a[3];
    uint8_t *bytes;
    Wr w;
    if (!tile_of((uint16_t)c->a[0], &sb, &sw, &sh) || !tile_of((uint16_t)c->a[1], &db, &dw, &dh) ||
        (bytes = bytes_of(sb + 4u, (uint32_t)(sw * sh))) == NULL) {
        g_st.refused++;
        return;
    }
    wr_open(&w, sb + 4u, 0, db + 4u, 0);
    w.sbytes = bytes;
    w.sbn = sw * sh;
    w.key = (uint8_t)c->a[4] != 0u ? (uint8_t)c->a[4] : bytes[0];
    w.keyed = 1;
    pmap_rule_overlay(sw, sh, dw, dh, x, y, wr_emit, &w);
    host_free(bytes);
    g_st.overlays++;
}

/* ---- CompositeTileToBuffer 11A8:13C0 (its walk: pmap_rules.c) ------------------------------------------------------- */
static void composite(const Cap *c)
{
    vptr_t tile = c->p0;
    vptr_t dst = c->p1;
    int ok = 1;
    int16_t sw = (int16_t)w16q_rd16(tile, &ok);
    int16_t sh = (int16_t)w16q_rd16(tile + 2u, &ok);
    uint8_t *bytes;
    Wr w;
    if (!ok || sw <= 0 || sh <= 0 || (bytes = bytes_of(tile + 4u, (uint32_t)(sw * sh))) == NULL) {
        g_st.refused++;
        return;
    }
    wr_open(&w, tile + 4u, 0, dst, 0);
    if (w.st == NULL && w.dt == NULL) {
        host_free(bytes);                     /* NONE over NONE */
        g_st.composites++;
        return;
    }
    w.sbytes = bytes;
    w.sbn = sw * sh;
    w.key = (uint8_t)c->a[4] != 0u ? (uint8_t)c->a[4] : bytes[0];
    w.keyed = w.key != 0xFFu;
    (void)pmod_replay_composite(sw, sh, w.key, c->a[5] != 0, c->a[6] == 1, c->num, c->den, wr_emit, &w);
    host_free(bytes);
    g_st.composites++;
}

/* ---- DrawTileToPortPixels 11A8:15CE (exit) ----------------------------------------------------------------------- */
static void port_draw(const Cap *c)
{
    vptr_t port = c->p1;
    int ok = 1;
    int r;
    vptr_t tile;
    vptr_t raw;
    uint32_t size;
    uint16_t hraw;
    uint8_t *bytes;
    PmapPortDraw d;
    Wr w;
    d.x = c->a[3];
    d.y = c->a[4];
    d.num = c->num;
    d.den = c->den;
    d.noclip = c->noclip != 0;
    d.pw = (int16_t)w16q_rd16(port + OF_PORT_W, &ok);
    d.ph = (int16_t)w16q_rd16(port + OF_PORT_H, &ok);
    d.rb = (int16_t)w16q_rd16(port + OF_PORT_ROWBYTES, &ok);
    d.bl = (int16_t)w16q_rd16(port + OF_PORT_BOUNDS, &ok);
    d.bt = (int16_t)w16q_rd16(port + OF_PORT_BOUNDS + 2u, &ok);
    hraw = w16q_rd16(port + OF_PORT_RAW, &ok);
    if (!ok || !tile_of((uint16_t)c->a[0], &tile, &d.tw, &d.th) || hraw == 0u || w16q_block(hraw, &raw, &size) != 1 ||
        (bytes = bytes_of(tile + 4u, (uint32_t)(d.tw * d.th))) == NULL) {
        g_st.refused++;
        return;
    }
    d.key = pmap_rule_port_key((uint8_t)c->a[5], c->is16 == 1, bytes[0]);
    wr_open(&w, tile + 4u, 0, raw, 1);
    w.sbytes = bytes;
    w.sbn = d.tw * d.th;
    w.key = d.key;
    w.keyed = d.key != 0xFFu;
    r = pmap_rule_port(&d, w.st == NULL && w.dt == NULL ? NULL : wr_emit, &w);     /* NULL: NONE over NONE */
    host_free(bytes);
    if (r < 0) {
        g_st.refused++;
    } else if (r > 0) {
        g_st.port_draws++;
    }
}

/* ---- FillTileRect 11A8:02AD (exit) ------------------------------------------------------------------------------ */
static void fill_tile(const Cap *c)
{
    vptr_t base;
    int16_t tw;
    int16_t th;
    int16_t l = c->a[1];
    int16_t t = c->a[2];
    int16_t r = c->a[3];
    int16_t b = c->a[4];
    uint32_t word = w16q_prov_material((uint8_t)c->a[5]);
    int16_t yy;
    Wr w;
    if (!tile_of((uint16_t)c->a[0], &base, &tw, &th)) {
        g_st.refused++;
        return;
    }
    wr_open(&w, 0u, 0, base + 4u, 0);
    for (yy = t; yy < b; yy = w16s(yy + 1)) {
        int32_t d = w16s(w16s(yy * tw) + l);
        int16_t xx;
        for (xx = l; xx < r; xx = w16s(xx + 1)) {
            wr_put(&w, ix(&w.d, d++, 0), word, W16_PROV_NONE);
        }
    }
    g_st.fills++;
}

/* ---- ReplaceTileColor 11A8:022F (exit; correction 10.14) ---------------------------------------------------------
 * A pixel the call left at `to` whose word is NONE (a block the core filled itself: TileNew's zeroes recoloured into
 * DrawMapTile's city box, 1110:0884) becomes MATERIAL(to); a word that is not NONE keeps its kind and verifies through
 * the recorded substitution.  The count is the core's 16-bit product (findings H60); a product that is not positive
 * is refused. */
static void recolour(const Cap *c)
{
    vptr_t base;
    int16_t tw;
    int16_t th;
    int16_t n16;
    uint8_t to = (uint8_t)c->a[2];
    uint32_t word = w16q_prov_material(to);
    uint8_t *px;
    int32_t i;
    Wr w;
    if (!tile_of((uint16_t)c->a[0], &base, &tw, &th)) {
        g_st.refused++;
        return;
    }
    n16 = w16s((int32_t)tw * (int32_t)th);
    if (n16 <= 0 || (px = bytes_of(base + 4u, (uint32_t)n16)) == NULL) {
        g_st.refused++;
        return;
    }
    wr_open(&w, 0u, 0, base + 4u, 0);
    for (i = 0; i < n16; i++) {
        uint32_t di = ix(&w.d, i, 0);
        if (px[i] == to && (w.dt == NULL || di >= w.dn || w.dt[di] == W16_PROV_NONE)) {
            wr_put(&w, di, word, W16_PROV_NONE);
        }
    }
    host_free(px);
    g_st.recolours++;
}

/* ---- DrawSmTiles 1210:09B4 and PlotSmMapSquare 1210:07AE (exit; MODERN-11b) --------------------------------------
 * The small map is palette fills written byte by byte: DrawSmTiles fills the raw bits of a port of its own with the
 * ocean, land and unseen colours of every square and the cities' dots (1210:0B64..0D79), PlotSmMapSquare a 2 x 2
 * stack buffer with one colour (1210:07BD); each makes a bitmap of them (CreatePortBitmap) and blits it into the
 * world-map window, so the words there are NONE (neither buffer has a claim).  At their exits the window's visible
 * client pixels that are still NONE become MATERIAL(their index); the claims there (the view frame's FrameRect, a
 * window over it) stay. */
#define VA_WORLD_MAP_PORT 0x12B0001Cu      /* g_worldMapWindowPort (WindowPort.hwnd at +0) */

static void sm_map_fills(void)
{
    W16qRgn rg;
    int32_t cx;
    int32_t cy;
    int ok = 0;
    uint16_t hwnd = w16q_rd16(VA_WORLD_MAP_PORT, &ok);
    int i;
    if (!ok || hwnd == 0u || w16q_wnd_client_vis(hwnd, &cx, &cy, &rg) != 0) {
        g_st.refused++;
        return;
    }
    for (i = 0; i < rg.n; i++) {
        w16q_prov_screen_claim_fills(&rg.r[i]);
    }
    g_st.fills++;
}

/* ---- the listener --------------------------------------------------------------------------------------------- */
void pmod_on_probe(const ObsProbe *p)
{
    Cap c;
    int i;
    if (!w16q_prov_on()) {
        return;
    }
    switch (p->id) {
    case OBS_P_DrawSmTiles:
    case OBS_P_PlotSmMapSquare:
        if (p->phase == OBS_EXIT) {
            OBS_AT_EXIT(OBS_P_DrawSmTiles);
            OBS_AT_EXIT(OBS_P_PlotSmMapSquare);
            sm_map_fills();
        }
        return;
    case OBS_P_GR_PicRead:
    case OBS_P_RenderTileFromKey:
    case OBS_P_OverlayTile:
    case OBS_P_CompositeTileToBuffer:
    case OBS_P_DrawTileToPortPixels:
    case OBS_P_FillTileRect:
        break;
    case OBS_P_ReplaceTileColor:
        if (p->phase == OBS_ENTER) {          /* the pair (from, to): design 6 */
            uint8_t from = (uint8_t)w16q_arg16(p, 1);
            uint8_t to = (uint8_t)w16q_arg16(p, 2);
            subst_add(from, to);              /* MODERN-15: g_gen when new; MODERN-32: the two-step closure */
            g_st.substs++;
        }
        break;
    default:
        return;
    }
    if (p->phase == OBS_ENTER) {
        memset(&c, 0, sizeof c);
        c.id = p->id;
        for (i = 0; i < 8; i++) {
            c.a[i] = w16q_arg16(p, (unsigned)i);
        }
        if (p->id == OBS_P_GR_PicRead) {
            c.p0 = w16q_argptr(p, 2);
        } else if (p->id == OBS_P_CompositeTileToBuffer) {
            c.p0 = w16q_argptr(p, 0);
            c.p1 = w16q_argptr(p, 2);
            c.a[4] = w16q_arg16(p, 4);
            c.a[5] = w16q_arg16(p, 5);
            c.a[6] = w16q_arg16(p, 6);
        } else if (p->id == OBS_P_DrawTileToPortPixels) {
            c.p1 = w16q_argptr(p, 1);
            c.a[3] = w16q_arg16(p, 3);
            c.a[4] = w16q_arg16(p, 4);
            c.a[5] = w16q_arg16(p, 5);
        }
        c.num = (int16_t)w16q_rd16(VA_TILE_SCALE_NUM, NULL);
        c.den = (int16_t)w16q_rd16(VA_TILE_SCALE_DEN, NULL);
        c.noclip = (int16_t)w16q_rd16(VA_TILE_NOCLIP, NULL);
        c.is16 = (int16_t)w16q_rd16(VA_IS16, NULL);
        cap_push(&c);
        return;
    }
    if (!cap_pop(p->id, &c)) {
        return;
    }
    switch (p->id) {
    case OBS_P_GR_PicRead:
        OBS_AT_EXIT(OBS_P_GR_PicRead);
        pic_read(&c);
        break;
    case OBS_P_RenderTileFromKey:
        OBS_AT_EXIT(OBS_P_RenderTileFromKey);
        tile_render(&c);
        break;
    case OBS_P_OverlayTile:
        OBS_AT_EXIT(OBS_P_OverlayTile);
        overlay(&c);
        break;
    case OBS_P_CompositeTileToBuffer:
        OBS_AT_EXIT(OBS_P_CompositeTileToBuffer);
        composite(&c);
        break;
    case OBS_P_DrawTileToPortPixels:
        OBS_AT_EXIT(OBS_P_DrawTileToPortPixels);
        port_draw(&c);
        break;
    case OBS_P_ReplaceTileColor:
        OBS_AT_EXIT(OBS_P_ReplaceTileColor);
        recolour(&c);
        break;
    default:
        OBS_AT_EXIT(OBS_P_FillTileRect);
        fill_tile(&c);
        break;
    }
}

/* ---- the screen's statistics --------------------------------------------------------------------------------------- */
int pmod_region_stats(const PresentRect *r, PmodRegionStats *st)
{
    const uint32_t *top = w16q_prov_screen_top();
    int32_t sw;
    int32_t sh;
    const uint8_t *scr = w16q_screen(&sw, &sh);
    int32_t x;
    int32_t y;
    memset(st, 0, sizeof *st);
    if (!w16q_prov_on() || scr == NULL) {
        return -1;
    }
    for (y = r->t < 0 ? 0 : r->t; y < r->b && y < sh; y++) {
        for (x = r->l < 0 ? 0 : r->l; x < r->r && x < sw; x++) {
            uint32_t word = top != NULL ? top[(size_t)y * (size_t)sw + (size_t)x] : W16_PROV_NONE;
            uint32_t k = w16q_prov_kind(word);
            st->total++;
            st->kind[k]++;
            if (k != W16_PROV_NONE && pmod_verify(word, scr[(size_t)y * (size_t)sw + (size_t)x], NULL)) {
                st->verified[k]++;
            }
        }
    }
    return 0;
}

uint32_t *pmod_kinds_image(const PresentRect *r, int32_t *w, int32_t *h)
{
    const uint32_t *top = w16q_prov_screen_top();
    int32_t sw;
    int32_t sh;
    const uint8_t *scr = w16q_screen(&sw, &sh);
    PresentRect c = *r;
    uint32_t *img;
    int32_t x;
    int32_t y;
    if (!w16q_prov_on() || scr == NULL) {
        return NULL;
    }
    present_rect_clip(&c, sw, sh);
    if (present_rect_empty(&c)) {
        return NULL;
    }
    *w = c.r - c.l;
    *h = c.b - c.t;
    img = (uint32_t *)host_alloc((size_t)*w * (size_t)*h * sizeof(uint32_t));
    for (y = c.t; y < c.b; y++) {
        for (x = c.l; x < c.r; x++) {
            uint32_t word = top != NULL ? top[(size_t)y * (size_t)sw + (size_t)x] : W16_PROV_NONE;
            uint32_t k = w16q_prov_kind(word);
            int v = k != W16_PROV_NONE && pmod_verify(word, scr[(size_t)y * (size_t)sw + (size_t)x], NULL);
            uint32_t col;
            switch (k) {
            case W16_PROV_NONE: col = 0x000000u; break;
            case W16_PROV_PIC: col = v ? 0x00C000u : 0xFF0000u; break;
            case W16_PROV_TILE: col = v ? 0x2060FFu : 0xFF00FFu; break;
            case W16_PROV_GLYPH: col = 0xFFFFFFu; break;
            case W16_PROV_MATERIAL: col = v ? 0x808080u : 0x804040u; break;
            case W16_PROV_CHROME: col = 0xFFFF00u; break;
            default: col = 0x00FFFFu; break;
            }
            img[(size_t)(y - c.t) * (size_t)*w + (size_t)(x - c.l)] = col;
        }
    }
    return img;
}

#else
void pmod_on_probe(const ObsProbe *p)
{
    (void)p;
}
int pmod_region_stats(const PresentRect *r, PmodRegionStats *st)
{
    (void)r;
    memset(st, 0, sizeof *st);
    return -1;
}
uint32_t *pmod_kinds_image(const PresentRect *r, int32_t *w, int32_t *h)
{
    (void)r;
    *w = 0;
    *h = 0;
    return NULL;
}
#endif /* CIV_OBSERVER */
