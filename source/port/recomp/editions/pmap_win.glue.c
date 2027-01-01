/*
 * pmap_win.glue.c - the Windows rules of the map layer's ring (pmap.h; extension M, claude/port/docs/verify/
 * ext-d1-draft-D.md 7.3), civ64's part: a machine of its own for the map drawing of the builder's civ.exe, which
 * recomp/editions16.py puts at the mark below, and what that code draws with.  Portable C.
 *
 * Of civ.exe run, over a PmapSrc (pmap_state.c): the appearance key (ComputeTileAppearanceKey 1118:04B4), the tile from
 * the key (RenderTileFromKey 1118:0000), one square (DrawMapTile 1110:04D0: tile, fog edges, city marker), the unit
 * shown on it (RedrawMapSquare 1110:1461, DrawUnitStack 1110:1516, FindBestDefenderInStack 11C0:1A2C, DrawUnit
 * 1110:0DBA, DrawUnitAt 1110:0FF6) and the city labels (DrawCityLabels 1208:1F64, DrawTextInRect 1098:0ED1).  The
 * machine has its own memory: nothing is written to the emulation (FindUnitAtTile's repair of a stale occupancy byte
 * goes nowhere).  TileCacheLookup (1110:030C) always answers with the tile of the key it is asked for: the world canvas
 * (pmap_world.c) is the ring's own cache.
 *
 * A square's 1024 pixels through the recompiled loops would be slow.  What CopyTile, OverlayTile and
 * CompositeTileToBuffer do with a shape (which of its pixels goes where) is taken from one run of them (learn) and
 * repeated from there as long as the shape has the same pixels.
 *
 * Every thread has its own machine (the Modern layer may ask for keys and tiles from several).
 *
 * Pixels are physical palette indices: w16 colour bitmaps hold them (CreatePortBitmap's 8-bit bits on the palette
 * device, gdi_draw.c), so shape pixels are written as they are; text, pens and solid brushes take the index w16 maps
 * their COLORREF to through the map port DC's palette (W16Q_OP_COLOR).  Shapes are copied through their handles
 * (w16q_block, w16q_read) by mw_res_load, inside the guard; text and wide lines go through w16's own rasterisers
 * (w16q_draw_on, A-3b).  w16 is a palette device and the map port is never scaled: the machine says so.
 * mw_key and mw_render_key follow the core's accepted change F360 (core/seakey.h): an Ocean square with a road has the
 * extended key and is drawn as its coast with the roads over it.
 */
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "host.h"
#include "pmap_int.h"
#include "pmod.h"                              /* MODERN-03c: pmod_map_on */
#include "seakey.h"                            /* F360: the Ocean-road key */
#include "prov.h"                              /* MODERN-03c: the shape blocks' words (w16q_prov_*) */
#include "w16_obs.h"

#if CIV_OBSERVER

PmapWinRes pmap_res;
uint32_t *mw_prov_plane;
const uint8_t *mw_prov_canvas;

#ifndef CIV_NO_EDITION
#if defined(_MSC_VER)
#define MW_TLS __declspec(thread)
#else
#define MW_TLS __thread
#endif
#define DOSC_OWN_MEMORY 1
#include "../../recomp/dosc.h"

/* civ.exe's globals (claude/src; core/gen/civ_layout.h) */
#define VA_MAP_SPRITES 0x14209350u         /* g_mapSprites[320] */
#define VA_WHOLE_TILES 0x142098AEu         /* g_wholeTileShapes[11] */
#define VA_COAST 0x142095E2u               /* g_coastShapes[9][4] */
#define VA_RIVER 0x142096ACu               /* g_riverShapes[32] */
#define VA_TERRAIN_SHAPES 0x1420972Eu      /* g_terrainShapes[12][16] */
#define VA_SHIELD 0x142096AAu              /* g_grasslandShieldShape */
#define VA_ROAD 0x142096ECu                /* g_roadRailShapes[33] */
#define VA_EDGE 0x1420962Au                /* g_unexploredEdgeShapes[4] */
#define VA_CITIZEN 0x142095D0u             /* g_citizenShapes[9] */
#define VA_TRANSPARENT 0x12D844FBu         /* g_shapeTransparentColor */
#define VA_EGA_TO_SYS 0x12D845BEu          /* g_egaToSystemColor[16] */
#define VA_LIGHT 0x12D845CEu               /* g_civLightColor[8] */
#define VA_DARK 0x12D845DEu                /* g_civDarkColor[8] */
#define VA_NEAREST 0x12D845FEu             /* g_egaNearestColors[16] */
#define VA_IS16 0x142017A8u                /* g_is16ColorDisplay */
#define VA_MONO 0x12D828FCu                /* g_monochromeMode */
#define VA_FONTS 0x14205484u               /* g_civFonts[30] */
#define VA_GOD_LOG_PAL 0x14209964u         /* g_hGodLogPalette (LOGPALETTE block) */
#define VA_MAP_PORT_HDC 0x12D8455Au        /* g_mapOffscreenPort.graf.hdc (12D8:4542 + 0x18) */
enum { D_DATA = 0x12D8, D_DGROUP = 0x1420, D_STATICS = 0x12D0, D_DX = 0x12C8, D_MAP = 0x1330, D_LABELS = 0x1408,
       D_SIGHT = 0x13E8, D_SEED = 0x13C0, D_WINDOW = 0x12B0, D_CITYVIEW = 0x1260 };
/* offsets in them */
enum { AT_FONTINDEX = 0x0024, AT_NAMES = 0x04DA, AT_TEXT = 0x24FA, AT_HUMAN = 0x4300, AT_FOUND_CIV = 0x4306,
       NEAREST_AT = (int)(VA_NEAREST & 0xFFFFu), AT_LASTPORT = 0x17AE, AT_PORT = 0x17CC, AT_TERRAIN_TYPES = 0x17D4,
       AT_UNIT_TYPES = 0x1A38, AT_SCREENPORT = 0x2990, AT_LETTERS = 0x2E88, AT_CITIES = 0x54FC, AT_UNITS = 0x62FC,
       AT_BEST = 0xB37E, AT_SHAPES = (int)(VA_MAP_SPRITES & 0xFFFFu), AT_DIALOGPORT = 0x9948, AT_GRAF = 0x9960, AT_SIGHT = 0x000A,
       AT_DRAWMODE = 0x400C, AT_VIEWTOP = 0x400E, AT_VIEWLEFT = 0x4010, AT_MAPWINDOW = 0x0004 };
enum { CITY_BYTES = 28, CITIES = 128, CIV_BYTES = 0x600, UNIT_BYTES = 12, CIVS = 8, TYPES = 28, TYPE_BYTES = 22,
       TERRAINS = 24, TERRAIN_BYTES = 8, TEXT_MAX = 0x400 };
enum { C_STATE = 6, C_SIZE = 7, C_SEEN = 8, C_OWNER = 11, C_NAME = 22 };      /* fields of a city */
enum { GP_DC = 0x18 };                     /* of a port */

static void machine_free(void);

/* ---- resources (inside the guard) --------------------------------------------------------------- */
static const struct { vptr_t va; int n; } g_tables[] = {
    {VA_MAP_SPRITES, 320}, {VA_WHOLE_TILES, 11}, {VA_COAST, 36}, {VA_RIVER, 32},
    {VA_TERRAIN_SHAPES, 192}, {VA_SHIELD, 1}, {VA_ROAD, 33}, {VA_EDGE, 4}, {VA_CITIZEN, 9}};

/* what the resources were made from: a change makes every square render again */
typedef struct ResKey {
    uint16_t h[MW_SH_COUNT];
    uint32_t size[MW_SH_COUNT];
    uint8_t transparent, is16, mono, light[8], dark[8], ega[16], nearest[16];
    uint16_t font, hpal;
    uint8_t phys[17];                       /* the physical indices of GetColorIndexRGB of the text
                                               colours (0 and the 16 EGA colours); the dark civ
                                               colours (the city bevel's pen) can be animated god-
                                               palette entries: they stay out of the key and go into
                                               the city squares' descriptors (pmap_world.c) */
    uint8_t black, white, grey;
    int16_t font_h, font_asc;
} ResKey;
static ResKey g_key;
static int g_key_set;
static uint8_t *g_store;                   /* every shape's pixels */
static size_t g_store_len;
/* MODERN-03c: the shapes' provenance words (their blocks' top planes, one word per byte of g_store), NULL none */
static uint32_t *g_pstore;
static uint32_t g_boff[MW_SH_COUNT + 1];   /* each block's offset in g_store + 1 (0: none) */
/* the words of every loaded shape block (inside the guard): 1 when they were read */
static int prov_load(void)
{
    int n;
    if (g_store == NULL || !w16q_prov_on()) {
        return 0;
    }
    host_free(g_pstore);
    g_pstore = (uint32_t *)host_alloc((g_store_len + 1u) * sizeof(uint32_t));
    memset(g_pstore, 0, (g_store_len + 1u) * sizeof(uint32_t));
    for (n = 0; n < MW_SH_COUNT; n++) {
        vptr_t base;
        uint32_t size;
        uint16_t sel;
        uint32_t idx;
        uint32_t m = 0u;
        const uint32_t *pl;
        if (g_boff[n] == 0u || g_key.h[n] == 0u || w16q_block(g_key.h[n], &base, &size) != 1 ||
            w16q_prov_addr(base, &sel, &idx) != 0 || (pl = w16q_prov_block_plane(sel, 0, 0, &m)) == NULL ||
            (uint64_t)idx + size > m || (size_t)(g_boff[n] - 1u) + size > g_store_len) {
            continue;
        }
        memcpy(g_pstore + (g_boff[n] - 1u), pl + idx, (size_t)size * sizeof(uint32_t));
    }
    return 1;
}

void mw_res_free(void)
{
    if (g_store != NULL) {
        host_free(g_store);
        g_store = NULL;
    }
    host_free(g_pstore);
    g_pstore = NULL;
    g_store_len = 0u;
    memset(&pmap_res, 0, sizeof pmap_res);
    memset(&g_key, 0, sizeof g_key);
    g_key_set = 0;
    machine_free();
}

static uint8_t rd8(vptr_t p, int *ok)
{
    int k = 1;
    uint8_t v = w16q_rd8(p, &k);
    *ok = *ok && k;
    return v;
}

static uint16_t rd16(vptr_t p, int *ok)
{
    int k = 1;
    uint16_t v = w16q_rd16(p, &k);
    *ok = *ok && k;
    return v;
}

/* MODERN-60 (tiles60): while mw_render_key_words runs, per tile pixel the word of the shape pixel last written there
 * (its block's PIC word, g_pstore; NONE without one or where a fill wrote), else NULL; per thread (mw_render_key's
 * other callers, pmod_comp.c and pmod_probe.c, write no words) */
static MW_TLS uint32_t *g_rk_words;

static uint32_t shape_word(const MwShape *src, size_t k)
{
    if (g_pstore == NULL || src->px < g_store || src->px >= g_store + g_store_len) {
        return W16_PROV_NONE;
    }
    return g_pstore[(size_t)(src->px - g_store) + k];
}

typedef struct Cell {
    const W16Surf *d;
    W16Rect clip;
} Cell;

/* MODERN-03c: the provenance plane of the cell's surface (the world canvas's), NULL none */
static uint32_t *plane_of(const Cell *c)
{
    return mw_prov_plane != NULL && c->d->px == mw_prov_canvas ? mw_prov_plane : NULL;
}

/* the plane cleared (NONE) over [l, r) x [t, b) inside the clip */
static void plane_clear(const Cell *c, int32_t l, int32_t t, int32_t r, int32_t b)
{
    uint32_t *pl = plane_of(c);
    int32_t y;
    if (pl == NULL) {
        return;
    }
    l = l < c->clip.l ? c->clip.l : l;
    t = t < c->clip.t ? c->clip.t : t;
    r = r > c->clip.r ? c->clip.r : r;
    b = b > c->clip.b ? c->clip.b : b;
    for (y = t; y < b && l < r; y++) {
        memset(pl + (size_t)y * (size_t)c->d->stride + (size_t)l, 0, (size_t)(r - l) * sizeof(uint32_t));
    }
}

static void fill(const Cell *c, int32_t l, int32_t t, int32_t r, int32_t b, uint8_t v)
{
    int32_t y;
    l = l < c->clip.l ? c->clip.l : l;
    t = t < c->clip.t ? c->clip.t : t;
    r = r > c->clip.r ? c->clip.r : r;
    b = b > c->clip.b ? c->clip.b : b;
    for (y = t; y < b && l < r; y++) {
        memset(c->d->px + (size_t)y * (size_t)c->d->stride + (size_t)l, v, (size_t)(r - l));
    }
    plane_clear(c, l, t, r, b);
}

/* FrameRect with a solid brush: the 1-pixel frame inside the rectangle */
static void frame(const Cell *c, int32_t l, int32_t t, int32_t r, int32_t b, uint8_t v)
{
    if (r <= l || b <= t) {
        return;
    }
    fill(c, l, t, r, t + 1, v);
    fill(c, l, b - 1, r, b, v);
    fill(c, l, t, l + 1, b, v);
    fill(c, r - 1, t, r, b, v);
}

static void line_w(const Cell *c, int32_t x0, int32_t y0, int32_t x1, int32_t y1, int width, uint8_t v)
{
    W16qOp op;
    memset(&op, 0, sizeof op);
    op.op = W16Q_OP_LINE;
    op.clip = c->clip;
    op.x0 = x0;
    op.y0 = y0;
    op.x1 = x1;
    op.y1 = y1;
    op.fg = v;
    op.pen_width = width;
    (void)w16q_draw_on(c->d, &op);
    plane_clear(c, (x0 < x1 ? x0 : x1) - 2, (y0 < y1 ? y0 : y1) - 2, (x0 > x1 ? x0 : x1) + 3,
                (y0 > y1 ? y0 : y1) + 3);       /* MODERN-03c: the line's pixels show the original */
}

/* TextOut in the CIV font of the labels, transparent background, TA_LEFT | TA_TOP; its width.  MODERN-55: words,
 * when not NULL, receives the text's glyph words (W16qOp.prov_top: a plane of the surface's size) */
static int32_t text_width(const char *t);

/* MODERN-60 (tiles60): on the world canvas the text clears the words of the pixels it changed only (text_w), so the
 * road, railroad and irrigation pieces between a city name's letters keep their claims (before: the text's whole
 * rectangle lost its words and showed those pieces' classic pixels around a name outside the core's view) */
#define TW_W 640
#define TW_H 40
static uint8_t g_tw_px[TW_W * TW_H];

static int32_t text_w(const Cell *c, int32_t x, int32_t y, const char *t, uint8_t v, uint32_t *words)
{
    W16qOp op;
    uint32_t *pl = plane_of(c);
    int32_t fh = pmap_res.font_h > 0 ? pmap_res.font_h : 16;
    int32_t bl = 0;
    int32_t bt = 0;
    int32_t br = 0;
    int32_t bb = 0;
    int32_t tw = 0;
    int saved = 0;
    if (pl != NULL) {
        int32_t yy;
        bl = x < c->clip.l ? c->clip.l : x;
        bt = y < c->clip.t ? c->clip.t : y;
        tw = text_width(t);
        br = x + tw + 1;
        br = br > c->clip.r ? c->clip.r : br;
        bb = y + fh > c->clip.b ? c->clip.b : y + fh;
        saved = br > bl && bb > bt && br - bl <= TW_W && bb - bt <= TW_H;
        for (yy = bt; saved && yy < bb; yy++) {
            memcpy(g_tw_px + (size_t)(yy - bt) * TW_W, c->d->px + (size_t)yy * (size_t)c->d->stride + (size_t)bl,
                   (size_t)(br - bl));
        }
    }
    memset(&op, 0, sizeof op);
    op.prov_top = words;
    op.op = W16Q_OP_TEXTOUT;
    op.clip = c->clip;
    op.x0 = x;
    op.y0 = y;
    op.fg = v;
    op.hfont = pmap_res.font;
    op.text = (const uint8_t *)t;
    op.len = (int)strlen(t);
    if (w16q_draw_on(c->d, &op) < 0) {
        pmap_g.n_bad_read++;
    }
    /* MODERN-60 (names60): the saved box is the text's, clipped like the draw (a label drawn per world cell: a cell
     * the text runs past kept no words before, its classic road and rail pixels showing around the Modern name) */
    if (op.result > 0 && saved && op.result <= tw) {
        int32_t yy;
        for (yy = bt; yy < bb; yy++) {          /* MODERN-60: the changed pixels' words only */
            const uint8_t *now = c->d->px + (size_t)yy * (size_t)c->d->stride;
            const uint8_t *was = g_tw_px + (size_t)(yy - bt) * TW_W;
            uint32_t *pw = pl + (size_t)yy * (size_t)c->d->stride;
            int32_t xx;
            for (xx = bl; xx < br; xx++) {
                if (now[xx] != was[xx - bl]) {
                    pw[xx] = W16_PROV_NONE;
                }
            }
        }
    } else if (op.result > 0) {
        plane_clear(c, x, y, x + op.result + 1, y + fh);   /* MODERN-03c */
    }
    return op.result;
}

static int32_t text(const Cell *c, int32_t x, int32_t y, const char *t, uint8_t v)
{
    return text_w(c, x, y, t, v, NULL);
}

/* GetTextExtent's width, measured on a scratch surface */
static int32_t text_width(const char *t)
{
    static uint8_t scratch[1];
    W16Surf d;
    Cell c;
    d.px = scratch;
    d.w = 1;
    d.h = 1;
    d.stride = 1;
    d.mono = 0;
    c.d = &d;
    c.clip.l = 0;
    c.clip.t = 0;
    c.clip.r = 1;
    c.clip.b = 1;
    return text(&c, -32000, -32000, t, 0u);
}

/* ---- the machine -------------------------------------------------------------------------------------------- */
/* the selectors that are not civ.exe's: the stack; a shape's or a tile's block; the handles that go with them.  The
 * shape of index i has the handle i + 1. */
enum { S_STACK = 1, S_BLOCK = 0x2000, S_GOD = 0x3000, H_HEAP = 0x700, HEAPS = 6, H_TILE = 0x710, H_SRC, H_DST };
enum { RUNS = 4, STACK_RUN = 0x1000, AT_PORTREC = 0x0100, STACK_BYTES = 0x200 + RUNS * STACK_RUN };
enum { BLOCK_HEAD = 4, PIXELS_MAX = 0x4000, OBJS = 16, H_OBJ = 0x40, H_STOCK = 1 };
enum { INK_INDEX = 0x0200 };               /* the high word of a colour that is an index (GetColorIndexRGB's answer) */
enum { L_COPY = 1, L_OVERLAY, L_BLIT, L_BOUNDS };
enum { LEARN_SLOTS = 2048, LEARN_MAX = 1400 };

typedef struct Learned {
    const uint8_t *px;                     /* the shape it was learned with, NULL: a free slot */
    uint8_t *copy;                         /* and its pixels */
    uint16_t *to, *from;                   /* n pixels: written at, read from */
    int n;
    int16_t w, h, x, y;
    uint8_t what, tc;
    int16_t rect[4];                       /* L_BOUNDS */
} Learned;

typedef struct Heap {
    uint8_t *p;                            /* a tile block: w, h, pixels */
    const MwShape *of;                     /* the shape it is a copy of, for its words */
} Heap;

typedef struct Obj {
    uint32_t rgb;
    int pen;                               /* a pen's width, 0: a brush */
} Obj;

/* what only drawing needs, allocated at the thread's first tile and freed by mw_res_free: the variables that the drawing
 * routines keep in civ.exe's two large data segments, the tiles, what was learned */
typedef struct Store {
    uint8_t data[0x10000], dgroup[0x10000];
    Heap heap[HEAPS];
    uint8_t dst[PIXELS_MAX];
    uint16_t map[PIXELS_MAX];              /* each written pixel's source + 1 */
    int nlearned;
    Learned slot[LEARN_SLOTS];
    Learned once;
} Store;

typedef struct Mach {
    DosCpu c[RUNS];
    int depth;
    const PmapSrc *s;
    /* the key and the tile */
    int land, quarters, terrain;
    uint8_t *out;
    uint32_t *words;
    int ring, top_civ, top_unit;
    /* drawing: everything at (ox, oy) of the cell's surface */
    const Cell *cell;
    int32_t ox, oy;
    int sx, sy;                            /* the map square */
    uint32_t key;
    MwCityMark *rec;                       /* not NULL: nothing is drawn, the marker's text is noted */
    int rec_ci, rec_text;
    const char *label;
    uint32_t *label_words;
    int text_w, text_x, text_y;
    uint32_t rgb;
    int16_t pen_x, pen_y;
    uint16_t pen;
    unsigned nobj;
    Obj obj[OBJS];
    /* the colours' resources (inside the guard) */
    int *ok;
    vptr_t god;
    /* learning */
    MwShape src;
    const uint8_t *src_px;
    int last, dst_base;
    int32_t dst_n;
    uint16_t dst_w, dst_h;
    uint8_t human[8], best[4];             /* of D_DATA at AT_HUMAN, of D_DGROUP at AT_BEST */
    uint8_t stack[STACK_BYTES];
    Store *m;
} Mach;

static MW_TLS Mach g_mach;

static uint32_t rgb_of(const uint8_t b[4])
{
    return (uint32_t)b[0] | ((uint32_t)b[1] << 8) | ((uint32_t)b[2] << 16);
}

static const MwShape *shape_of(const Mach *x, uint16_t h, MwShape *tmp)
{
    if (h >= 1u && h <= MW_SH_COUNT) {
        return &pmap_res.sh[h - 1u];
    }
    tmp->px = NULL;
    if (h >= H_HEAP && h < H_HEAP + HEAPS && x->m != NULL && x->m->heap[h - H_HEAP].p != NULL) {
        const uint8_t *b = x->m->heap[h - H_HEAP].p;
        tmp->w = (int16_t)(uint16_t)(b[0] | (b[1] << 8));
        tmp->h = (int16_t)(uint16_t)(b[2] | (b[3] << 8));
        tmp->px = b + BLOCK_HEAD;
    } else if (h == H_SRC) {
        *tmp = x->src;
    }
    return tmp;
}

/* the handle at an offset of the shapes' tables, -1 outside them */
static int handle_at(uint16_t off)
{
    int t, n = 0;
    for (t = 0; t < (int)(sizeof g_tables / sizeof g_tables[0]); t++) {
        int i = (int)off - (int)(g_tables[t].va & 0xFFFFu);
        if (i >= 0 && i < 2 * g_tables[t].n) {
            n += i / 2;
            return pmap_res.sh[n].px != NULL ? n + 1 : 0;
        }
        n += g_tables[t].n;
    }
    return -1;
}

static uint32_t word_of(const int16_t *t, uint16_t off)
{
    uint16_t v = (uint16_t)t[off >> 1];
    return (off & 1u) != 0u ? v >> 8 : v & 0xFFu;
}

static uint32_t read_dgroup(Mach *x, uint16_t off)
{
    const PmapSrc *s = x->s;
    if (s != NULL) {
        uint32_t o = (uint32_t)off - AT_UNITS;
        if (o < CIVS * CIV_BYTES) {
            return s->unit(s, (int)(o / CIV_BYTES), (int)(o % CIV_BYTES / UNIT_BYTES))[o % UNIT_BYTES];
        }
        o = (uint32_t)off - AT_CITIES;
        if (o < CITIES * CITY_BYTES) {
            if (x->label != NULL) {
                return 0u;
            }
            return s->city(s, (int)(o / CITY_BYTES))[o % CITY_BYTES];
        }
        o = (uint32_t)off - AT_UNIT_TYPES;
        if (o < TYPES * TYPE_BYTES) {
            return s->unit_types[o];
        }
        o = (uint32_t)off - AT_TERRAIN_TYPES;
        if (o < TERRAINS * TERRAIN_BYTES) {
            return s->terrain_types[o];
        }
    }
    if (off >= AT_SHAPES && off < AT_DIALOGPORT) {
        int h = handle_at(off);
        if (h >= 0) {
            return (off & 1u) != 0u ? (uint32_t)h >> 8 : (uint32_t)h & 0xFFu;    /* the tables lie at even offsets */
        }
    }
    if ((uint16_t)(off - AT_BEST) < sizeof x->best) {
        return x->best[off - AT_BEST];
    }
    return x->m != NULL ? x->m->dgroup[off] : 0u;
}

static uint32_t read_block(Mach *x, uint16_t h, uint16_t off)
{
    MwShape tmp;
    const MwShape *sh = shape_of(x, h, &tmp);
    if (h == H_TILE || h == H_DST) {
        uint32_t o = (uint32_t)off - (h == H_TILE ? BLOCK_HEAD : (uint32_t)x->dst_base);
        if (off < (h == H_TILE ? BLOCK_HEAD : x->dst_base)) {
            uint16_t v = off < 2u ? x->dst_w : x->dst_h;
            v = h == H_TILE ? 32u : v;
            return (off & 1u) != 0u ? (uint32_t)v >> 8 : v & 0xFFu;
        }
        return h == H_TILE ? (o < 32u * 32u ? x->out[o] : 0u) : (o < PIXELS_MAX ? x->m->dst[o] : 0u);
    }
    if (sh->px == NULL) {
        return 0u;
    }
    if (off < BLOCK_HEAD) {
        uint16_t v = (uint16_t)(off < 2u ? sh->w : sh->h);
        return (off & 1u) != 0u ? (uint32_t)v >> 8 : v & 0xFFu;
    }
    off = (uint16_t)(off - BLOCK_HEAD);
    if (h == H_SRC) {
        x->last = off;
    }
    return off < (int32_t)sh->w * sh->h ? sh->px[off] : 0u;
}

static uint32_t read_slow(Mach *x, uint16_t seg, uint16_t off)
{
    const PmapSrc *s = x->s;
    switch (seg) {
    case D_DATA:
        if (off < 512u && s != NULL && s->tbm != NULL) {
            return word_of(s->tbm, off);   /* g_currentFontIndex lies inside: nothing here depends on it */
        }
        if (x->label != NULL && off >= AT_NAMES && off < AT_NAMES + TEXT_MAX) {
            size_t n = strlen(x->label);
            return (size_t)(off - AT_NAMES) < n && off - AT_NAMES < TEXT_MAX - 1 ? (uint8_t)x->label[off - AT_NAMES] : 0u;
        }
        if ((uint16_t)(off - AT_HUMAN) < sizeof x->human) {
            return x->human[off - AT_HUMAN];
        }
        return x->m != NULL ? x->m->data[off] : 0u;
    case D_DGROUP:
        return read_dgroup(x, off);
    case D_DX:
        return s != NULL && s->dir_dx != NULL && off < 18u ? word_of(s->dir_dx, off) : 0u;
    case D_STATICS:
        if (x->ok != NULL) {
            return rd8(((vptr_t)D_STATICS << 16) | off, x->ok);
        }
        return s != NULL && s->dir_dy != NULL && off < 18u ? word_of(s->dir_dy, off) : 0u;
    case D_SIGHT:
        return s != NULL ? s->vis(s, (int16_t)(off - AT_SIGHT)) : 0u;
    case D_SEED:
        return s != NULL && off < 2u ? word_of(&s->seed, off) : 0u;
    case D_MAP:
        if (s == NULL) {
            return 0u;
        }
        if (off < 2u) {
            return word_of(&s->city_mode, off);
        }
        if ((off & ~1u) == AT_DRAWMODE) {
            return word_of(&s->draw_mode, (uint16_t)(off & 1u));
        }
        return (off == AT_VIEWLEFT) ? (uint32_t)(x->sx & 0xFF) : (off == AT_VIEWTOP) ? (uint32_t)(x->sy & 0xFF) : 0u;
    case D_LABELS:                         /* one label, of city 0, at 0, 0; the map is not scrolled */
        return off == 0u;
    case D_WINDOW:
        return off == AT_MAPWINDOW;
    case D_CITYVIEW:                       /* g_cityTileDrawMode: points are the map's */
        return (off & 1u) == 0u;
    case S_GOD:
        return x->ok != NULL && x->god != 0u ? rd8(x->god + off, x->ok) : 0u;
    default:
        if (seg > S_BLOCK && seg <= S_BLOCK + H_DST) {
            return read_block(x, (uint16_t)(seg - S_BLOCK), off);
        }
        return 0u;
    }
}

static inline uint32_t dosc_r8(const DosCpu *c, uint16_t seg, uint16_t off)
{
    Mach *x = (Mach *)c->ctx;
    return seg == S_STACK ? (off < STACK_BYTES ? x->stack[off] : 0u) : read_slow(x, seg, off);
}

static void write_slow(Mach *x, uint16_t seg, uint16_t off, uint8_t v)
{
    if (seg == D_DATA && (uint16_t)(off - AT_HUMAN) < sizeof x->human) {
        x->human[off - AT_HUMAN] = v;
    } else if (seg == D_DGROUP && (uint16_t)(off - AT_BEST) < sizeof x->best) {
        x->best[off - AT_BEST] = v;
    } else if (x->m == NULL) {
        return;
    } else if (seg == D_DATA) {
        x->m->data[off] = v;
    } else if (seg == D_DGROUP) {
        x->m->dgroup[off] = v;
    } else if (seg == S_BLOCK + H_TILE) {
        uint32_t o = (uint32_t)off - BLOCK_HEAD;
        if (o < 32u * 32u) {
            x->out[o] = v;
            if (g_rk_words != NULL) {
                g_rk_words[o] = W16_PROV_NONE;  /* MODERN-60: a fill, no picture's */
            }
        }
    } else if (seg == S_BLOCK + H_DST) {
        int32_t o = (int32_t)off - x->dst_base;
        if (o >= 0 && o < x->dst_n) {
            x->m->dst[o] = v;
            x->m->map[o] = (uint16_t)(x->last + 1);
        }
    } else if (seg >= S_BLOCK + H_HEAP && seg < S_BLOCK + H_HEAP + HEAPS) {
        Heap *h = &x->m->heap[seg - S_BLOCK - H_HEAP];
        if (h->p != NULL && off < BLOCK_HEAD + PIXELS_MAX) {
            h->p[off] = v;
        }
    }
}

static inline void dosc_w8(DosCpu *c, uint16_t seg, uint16_t off, uint8_t v)
{
    Mach *x = (Mach *)c->ctx;
    if (seg == S_STACK && off < STACK_BYTES) {
        x->stack[off] = v;
    } else {
        write_slow(x, seg, off, v);
    }
}

static const uint8_t *cases_at(uint16_t seg, uint16_t off);

static inline uint32_t dosc_r16(const DosCpu *c, uint16_t seg, uint16_t off)
{
    Mach *x = (Mach *)c->ctx;
    uint32_t lo;
    if (seg == S_STACK && off < STACK_BYTES - 1) {
        return (uint32_t)x->stack[off] | ((uint32_t)x->stack[off + 1u] << 8);
    }
    if (seg == 0x1118u || seg == 0x11E8u) {
        const uint8_t *p = cases_at(seg, off);
        return p != NULL ? (uint32_t)p[0] | ((uint32_t)p[1] << 8) : 0u;
    }
    lo = read_slow(x, seg, off);
    if (seg == S_BLOCK + H_SRC) {
        int first = x->last;
        lo |= read_slow(x, seg, (uint16_t)(off + 1u)) << 8;
        x->last = first;
        return lo;
    }
    return lo | (read_slow(x, seg, (uint16_t)(off + 1u)) << 8);
}

static inline void dosc_w16(DosCpu *c, uint16_t seg, uint16_t off, uint16_t v)
{
    Mach *x = (Mach *)c->ctx;
    if (seg == S_STACK && off < STACK_BYTES - 1) {
        x->stack[off] = (uint8_t)v;
        x->stack[off + 1u] = (uint8_t)(v >> 8);
        return;
    }
    write_slow(x, seg, off, (uint8_t)v);
    x->last++;                             /* a word of pixels has two sources (learn) */
    write_slow(x, seg, (uint16_t)(off + 1u), (uint8_t)(v >> 8));
    x->last--;
}

/*@RECOMP*/
/* the two switches that the code reads from its own segments */
static const uint8_t *cases_at(uint16_t seg, uint16_t off)
{
    if (seg == 0x1118u && (uint16_t)(off - 0x0884u) < sizeof g_coast_cases) {
        return g_coast_cases + (off - 0x0884u);
    }
    if (seg == 0x11E8u && (uint16_t)(off - 0x0D1Du) < sizeof g_font_cases) {
        return g_font_cases + (off - 0x0D1Du);
    }
    return NULL;
}

static int hook(DosCpu *c, int kind, uint32_t v);

static Mach *machine(void)
{
    Mach *x = &g_mach;
    if (x->c[0].ctx == NULL) {
        int i;
        for (i = 0; i < RUNS; i++) {
            x->c[i].hook = hook;
            x->c[i].ctx = x;
        }
        x->stack[AT_PORTREC + GP_DC] = H_STOCK;          /* the ports: one record */
    }
    return x;
}

/* the machine for drawing */
static Mach *artist(void)
{
    Mach *x = machine();
    if (x->m == NULL) {
        static const uint16_t at[5] = {AT_LASTPORT, AT_PORT, AT_SCREENPORT, AT_DIALOGPORT, AT_GRAF};
        int i;
        x->m = (Store *)host_alloc(sizeof *x->m);
        for (i = 0; i < 5; i++) {
            x->m->dgroup[at[i]] = (uint8_t)(AT_PORTREC & 0xFF);
            x->m->dgroup[at[i] + 1] = (uint8_t)(AT_PORTREC >> 8);
            x->m->dgroup[at[i] + 2] = S_STACK;
        }
        memcpy(x->m->dgroup + AT_LETTERS, g_letters, sizeof g_letters);
    }
    return x;
}

static void learned_free(Learned *l)
{
    host_free(l->copy);
    host_free(l->to);
    memset(l, 0, sizeof *l);
}

static void machine_free(void)
{
    Mach *x = &g_mach;
    int i;
    if (x->m == NULL || x->depth != 0) {
        return;
    }
    for (i = 0; i < LEARN_SLOTS; i++) {
        learned_free(&x->m->slot[i]);
    }
    learned_free(&x->m->once);
    for (i = 0; i < HEAPS; i++) {
        host_free(x->m->heap[i].p);
    }
    host_free(x->m);
    x->m = NULL;
}

/* one routine from its start to its end or to a hook that stops it; its arguments, the first first; ax */
static uint16_t run(Mach *x, int (*prog)(DosCpu *), uint16_t seg, uint16_t off, int n, const uint16_t *arg)
{
    DosCpu *c = &x->c[x->depth];
    int r;
    if (x->depth >= RUNS) {
        return 0u;
    }
    x->depth++;
    c->ss = S_STACK;
    c->ds = D_DGROUP;
    c->df = 0u;
    c->sp = (uint16_t)(0x200 + x->depth * STACK_RUN);
    while (n-- > 0) {
        dosc_push(c, arg[n]);
    }
    dosc_enter(c, seg, off, 1);
    r = prog(c);
    x->depth--;
    if (r != DOSC_DONE && r != DOSC_WAIT) {
        pmap_g.n_bad_read++;
    }
    return c->ax;
}

static uint16_t ask(const PmapSrc *s, uint16_t seg, uint16_t off, int n, int a, int b, int d)
{
    Mach *x = machine();
    const PmapSrc *was = x->s;
    uint16_t arg[3], r;
    arg[0] = (uint16_t)a;
    arg[1] = (uint16_t)b;
    arg[2] = (uint16_t)d;
    x->s = s;
    x->human[0] = (uint8_t)s->human;
    x->human[1] = (uint8_t)((uint16_t)s->human >> 8);
    r = run(x, wm_rules, seg, off, n, arg);
    x->s = was;
    return r;
}

/* ---- the colours' resources ------------------------------------------------------------------------------- */
/* GetColorIndexRGB (index 10 matches none of its branches, an uninitialised local in the game: 0 here, recorded) */
static uint32_t color_rgb(int i, vptr_t god, int *ok)
{
    Mach *x = artist();
    uint16_t a = (uint16_t)i;
    uint32_t r;
    memset(x->stack + 0x200 + x->depth * STACK_RUN, 0, STACK_RUN);
    x->ok = ok;
    x->god = god;
    x->m->dgroup[VA_GOD_LOG_PAL & 0xFFFFu] = god != 0u;
    r = run(x, wm_color, 0x1098u, 0x01B0u, 1, &a);
    r |= (uint32_t)x->c[x->depth].dx << 16;
    x->ok = NULL;
    return r;
}

/* the index of the font that SetCivFont takes for the labels and the city sizes */
static int label_font(void)
{
    Mach *x = artist();
    uint16_t a = (uint16_t)LABEL_FONT;
    (void)run(x, wm_color, 0x11E8u, 0x0B40u, 1, &a);
    return x->m->data[AT_FONTINDEX];
}

static uint8_t phys_of(uint32_t rgb, uint16_t hpal)
{
    W16qOp op;
    memset(&op, 0, sizeof op);
    op.op = W16Q_OP_COLOR;
    op.colorref = rgb;
    op.hpal = hpal;
    (void)w16q_draw_on(NULL, &op);
    return (uint8_t)op.result;
}

int mw_res_load(void)
{
    static ResKey k;
    PmapWinRes *r = &pmap_res;
    int ok = 1;
    int i;
    int t;
    int n = 0;
    size_t total = 0u;
    vptr_t god = 0u;
    uint16_t hgod;
    W16qDc dc;
    W16qFont f;
    uint8_t dark[8];
    memset(&k, 0, sizeof k);
    for (t = 0; t < (int)(sizeof g_tables / sizeof g_tables[0]); t++) {
        for (i = 0; i < g_tables[t].n; i++, n++) {
            k.h[n] = rd16(g_tables[t].va + (vptr_t)(2 * i), &ok);
            if (k.h[n] != 0u) {
                vptr_t base;
                uint32_t size;
                if (w16q_block(k.h[n], &base, &size) == 1) {
                    k.size[n] = size;
                } else {
                    pmap_g.n_bad_read++;
                }
            }
        }
    }
    k.transparent = rd8(VA_TRANSPARENT, &ok);
    k.is16 = rd16(VA_IS16, &ok) == 1u;
    k.mono = rd16(VA_MONO, &ok) != 0u;
    for (i = 0; i < 8; i++) {
        k.light[i] = rd8(VA_LIGHT + (vptr_t)i, &ok);
        k.dark[i] = rd8(VA_DARK + (vptr_t)i, &ok);
    }
    for (i = 0; i < 16; i++) {
        k.ega[i] = rd8(VA_EGA_TO_SYS + (vptr_t)i, &ok);
        k.nearest[i] = rd8(VA_NEAREST + (vptr_t)i, &ok);
    }
    k.font = rd16(VA_FONTS + 2u * (uint32_t)label_font(), &ok);
    hgod = rd16(VA_GOD_LOG_PAL, &ok);
    if (hgod != 0u) {
        uint32_t size;
        if (w16q_block(hgod, &god, &size) != 1) {
            god = 0u;
        }
    }
    {
        uint16_t hdc = rd16(VA_MAP_PORT_HDC, &ok);
        if (hdc != 0u && w16q_dc(hdc, &dc) == 1) {
            k.hpal = dc.palette;
        }
    }
    k.phys[0] = phys_of(color_rgb(0, god, &ok), k.hpal);
    for (i = 0; i < 16; i++) {
        k.phys[1 + i] = phys_of(color_rgb(k.ega[i], god, &ok), k.hpal);
    }
    for (i = 0; i < 8; i++) {
        dark[i] = phys_of(color_rgb(k.dark[i], god, &ok), k.hpal);
    }
    k.black = phys_of(0x000000u, k.hpal);
    k.white = phys_of(rgb_of(g_white), k.hpal);
    k.grey = phys_of(rgb_of(g_grey), k.hpal);
    if (k.font != 0u && w16q_font(k.font, &f) == 1) {
        k.font_h = f.height;
        k.font_asc = f.ascent;
    }
    if (!ok) {
        pmap_g.n_bad_read++;
    }
    if (ok && pmod_map_on()) {
        for (i = 0; i < 8; i++) {
            /* DISPLAY-69 (C): the sentried grey's pairs (DrawUnitAt 1110:1081), so Modern's sentry look (MODERN-32)
             * knows them at every zoom level; again after a probe reset (a known pair returns at once) */
            pmod_subst_note(k.dark[i], k.nearest[GREY_FOR_DARK - NEAREST_AT]);
            pmod_subst_note(k.light[i], k.nearest[GREY_FOR_LIGHT - NEAREST_AT]);
        }
    }
    if (g_key_set && memcmp(&k, &g_key, sizeof k) == 0) {
        for (i = 0; i < 8; i++) {
            r->phys[k.dark[i]] = dark[i];
        }
        if (pmod_map_on() && g_pstore == NULL && prov_load()) {
            return 1;                           /* MODERN-03c: the words now, the canvas drawn again with them */
        }
        return 0;
    }
    /* changed: the shapes copied again, the colours mapped again */
    g_key = k;
    g_key_set = 1;
    if (g_store != NULL) {
        host_free(g_store);
        g_store = NULL;
    }
    host_free(g_pstore);
    g_pstore = NULL;
    memset(g_boff, 0, sizeof g_boff);
    memset(r, 0, sizeof *r);
    for (n = 0; n < MW_SH_COUNT; n++) {
        total += k.size[n];
    }
    g_store = (uint8_t *)host_alloc(total + 1u);
    total = 0u;
    for (n = 0; n < MW_SH_COUNT; n++) {
        vptr_t base;
        uint32_t size;
        uint8_t *b = g_store + total;
        if (k.h[n] == 0u || w16q_block(k.h[n], &base, &size) != 1 || size != k.size[n] || size < 4u ||
            w16q_read(base, b, size) < size) {
            continue;                           /* a null handle: the core draws nothing */
        }
        g_boff[n] = (uint32_t)total + 1u;
        total += size;
        {
            int16_t w = (int16_t)(uint16_t)(b[0] | (b[1] << 8));
            int16_t h = (int16_t)(uint16_t)(b[2] | (b[3] << 8));
            if (w < 0 || h < 0 || (uint32_t)w * (uint32_t)h + 4u > size) {
                pmap_g.n_bad_read++;            /* not a shape block (TileBlock, graphics.md 2.4) */
                continue;
            }
            r->sh[n].w = w;
            r->sh[n].h = h;
            r->sh[n].px = b + 4;
        }
    }
    g_store_len = total;
    if (pmod_map_on()) {
        (void)prov_load();                      /* MODERN-03c */
    }
    r->transparent = k.transparent;
    r->is16 = k.is16;
    r->mono = k.mono;
    memcpy(r->light, k.light, sizeof r->light);
    memcpy(r->dark, k.dark, sizeof r->dark);
    memcpy(r->ega, k.ega, sizeof r->ega);
    memcpy(r->nearest, k.nearest, sizeof r->nearest);
    r->font = k.font;
    r->font_h = k.font_h;
    r->font_asc = k.font_asc;
    r->phys[0] = k.phys[0];
    for (i = 0; i < 16; i++) {
        r->phys[k.ega[i]] = k.phys[1 + i];
    }
    for (i = 0; i < 8; i++) {
        r->phys[k.dark[i]] = dark[i];
    }
    r->phys_black = k.black;
    r->phys_white = k.white;
    r->phys_grey = k.grey;
    r->ok = 1;
    pmap_g.n_world_res++;
    return 1;
}

/* ---- shapes ------------------------------------------------------------------------------------------------- */
/* what routine `what` does with a shape: run once, then kept while the shape has the same pixels (keep 0: run anew) */
static const Learned *learn(Mach *x, int what, const MwShape *sh, int px, int py, uint8_t tc, int keep)
{
    Learned *l = &x->m->once;
    int32_t n = (int32_t)sh->w * sh->h;
    int32_t i;
    uint16_t a[7];
    int k = 0;
    if (sh->px == NULL || sh->w <= 0 || sh->h <= 0 || n + sh->h > PIXELS_MAX) {
        return NULL;
    }
    if (keep) {
        uint32_t h = (uint32_t)((uintptr_t)sh->px >> 2) * 2654435761u;
        h ^= (uint32_t)(what * 31 + px * 7 + py * 3 + tc) * 40503u;
        for (h ^= h >> 15;; h++) {
            l = &x->m->slot[h % LEARN_SLOTS];
            if (l->px == NULL || (l->px == sh->px && l->what == what && l->x == px && l->y == py && l->tc == tc &&
                                  l->w == sh->w && l->h == sh->h)) {
                break;
            }
        }
        if (l->px != NULL && memcmp(l->copy, sh->px, (size_t)n) == 0) {
            return l;
        }
        if (l->px == NULL && ++x->m->nlearned > LEARN_MAX) {
            for (i = 0; i < LEARN_SLOTS; i++) {
                learned_free(&x->m->slot[i]);
            }
            x->m->nlearned = 1;
        }
    }
    learned_free(l);
    x->src = *sh;
    memset(x->m->map, 0, sizeof x->m->map);
    x->last = -1;
    x->dst_base = BLOCK_HEAD;
    x->dst_w = x->dst_h = 32u;
    x->dst_n = 32 * 32;
    a[k++] = H_SRC;
    switch (what) {
    case L_COPY:
        a[k++] = H_DST;
        (void)run(x, wm_shape, 0x11A8u, 0x0328u, k, a);
        break;
    case L_OVERLAY:
        a[k++] = H_DST;
        a[k++] = (uint16_t)px;
        a[k++] = (uint16_t)py;
        a[k++] = tc;
        (void)run(x, wm_shape, 0x11A8u, 0x076Fu, k, a);
        break;
    case L_BLIT:                           /* as DrawTileImpl on a palette device: not scaled, rows of even length */
        x->dst_base = 0;
        x->dst_n = ((sh->w + 1) & ~1) * (int32_t)sh->h;
        a[0] = 0u;
        a[k++] = S_BLOCK + H_SRC;
        a[k++] = 0u;
        a[k++] = S_BLOCK + H_DST;
        a[k++] = tc;
        a[k++] = 0u;
        a[k++] = 1u;
        (void)run(x, wm_shape, 0x11A8u, 0x13C0u, k, a);
        break;
    default:                               /* L_BOUNDS: the rectangle goes to the destination's first 8 bytes */
        x->dst_base = 0;
        x->dst_n = 8;
        a[k++] = 0u;
        a[k++] = S_BLOCK + H_DST;
        a[k++] = tc;
        memset(x->m->dst, 0, 8u);
        (void)run(x, wm_shape, 0x11A8u, 0x00FEu, k, a);
        for (i = 0; i < 4; i++) {
            l->rect[i] = (int16_t)(uint16_t)(x->m->dst[2 * i] | (x->m->dst[2 * i + 1] << 8));
        }
        x->dst_n = 0;
        break;
    }
    l->to = (uint16_t *)host_alloc((size_t)(2 * x->dst_n) * sizeof(uint16_t));
    l->from = l->to + x->dst_n;
    for (i = 0; i < x->dst_n; i++) {
        if (x->m->map[i] != 0u && x->m->map[i] <= n) {
            l->to[l->n] = (uint16_t)i;
            l->from[l->n++] = (uint16_t)(x->m->map[i] - 1u);
        }
    }
    if (keep) {
        l->copy = (uint8_t *)host_alloc((size_t)n);
        memcpy(l->copy, sh->px, (size_t)n);
    }
    l->px = sh->px;
    l->w = sh->w;
    l->h = sh->h;
    l->x = (int16_t)px;
    l->y = (int16_t)py;
    l->what = (uint8_t)what;
    l->tc = tc;
    return l;
}

/* CopyTile or OverlayTile of a shape into the 32 x 32 tile */
static void into_tile(Mach *x, int what, uint16_t h, int px, int py, uint8_t tc)
{
    MwShape tmp;
    const MwShape *sh = shape_of(x, h, &tmp);
    const Learned *l = learn(x, what, sh, px, py, tc, 1);
    int i;
    for (i = 0; l != NULL && i < l->n; i++) {
        x->out[l->to[i]] = sh->px[l->from[i]];
        if (g_rk_words != NULL) {              /* MODERN-60 */
            g_rk_words[l->to[i]] = shape_word(sh, l->from[i]);
        }
    }
}

/* DrawTileImpl with the transparent colour tc.  MODERN-03c: a shape of the blocks carries their PIC words.  DISPLAY-69
 * (C): a recoloured copy (the sentried unit's grey) keeps its sprite's words, so the Modern layer draws it (its sentry
 * look: pmod_verify's second substitution) where it reads the world canvas (pmap_layer.c sprite_word outside the
 * core's view, zoom levels != 0); without them every pixel had word 0 and the classic grey sprite stayed */
static void blit(Mach *x, uint16_t h, int32_t px, int32_t py, uint8_t tc)
{
    MwShape tmp;
    const MwShape *sh = shape_of(x, h, &tmp);
    const MwShape *of = sh == &tmp ? x->m->heap[h - H_HEAP].of : sh;
    const Learned *l;
    const Cell *c = x->cell;
    uint32_t *pl;
    const uint32_t *pw = NULL;
    int row = (sh->w + 1) & ~1;
    int i;
    if (c == NULL || sh->px == NULL || (l = learn(x, L_BLIT, sh, 0, 0, tc, sh != &tmp)) == NULL) {
        return;
    }
    pl = plane_of(c);
    if (pl != NULL && g_pstore != NULL && of != NULL && of->px != NULL && of->w == sh->w && of->h == sh->h &&
        of->px >= g_store && of->px < g_store + g_store_len) {
        pw = g_pstore + (of->px - g_store);
    }
    for (i = 0; i < l->n; i++) {
        int32_t yy = py + l->to[i] / row;
        int32_t xx = px + l->to[i] % row;
        if (xx >= c->clip.l && xx < c->clip.r && yy >= c->clip.t && yy < c->clip.b) {
            size_t at = (size_t)yy * (size_t)c->d->stride + (size_t)xx;
            c->d->px[at] = sh->px[l->from[i]];
            if (pl != NULL) {
                pl[at] = pw != NULL ? pw[l->from[i]] : 0u;
            }
        }
    }
}

/* MODERN-60 (tiles60; the user's report of 2026-11-14: at zoom -2 the roads, railroads and irrigation outside the
 * core's view drew in the classic look): mw_render_key, with words[] the word of each pixel's shape (shape_word) */
static void render_key_words(uint32_t key, int terrain, uint8_t out[32 * 32], uint32_t words[32 * 32])
{
    memset(words, 0, 32u * 32u * sizeof(uint32_t));
    g_rk_words = words;
    mw_render_key(key, terrain, out);
    g_rk_words = NULL;
}

static PmapSrc g_rk_base;                   /* MODERN-60: tile_words' source */

static uint8_t rk_bare_px(const PmapSrc *s, int32_t x, int32_t y)
{
    (void)s;
    if (x >= 80 && x < 160 && y >= 100 && y < 200) {
        return 0u;                              /* the human's known-improvement layer, cleared (pmod_probe.c) */
    }
    return g_rk_base.px(&g_rk_base, x, y);
}

/* MODERN-60: the world canvas's words of square (x, y)'s tile, as the core's tile gets them (pmod_probe.c, the
 * RenderTileFromKey probe; design correction 10.12): a pixel that is not the square's bare appearance (the
 * known-improvement layer cleared: its road, railroad, irrigation, mine, fortress, pollution or hut) keeps its
 * shape's PIC word, every other pixel a TILE word at its tile pixel (dictionary 0: the ring keeps none; the zoom
 * layer reads a TILE claim's kind only, the square's terrain under the pieces' instances, pmod_map_under).  Before,
 * the ring's tile pixels kept no word: the zoom layer drew those pieces' classic pixels outside the core's view
 * (levels below 0), and a terrain pixel between two of them (pmod_map_world's neighbour rule) as well. */
static void tile_words(const PmapSrc *s, int x, int y, uint32_t key, int terrain, uint8_t tile[32 * 32],
                       uint32_t words[32 * 32])
{
    static uint8_t bare[32 * 32];
    PmapSrc w = *s;
    int k;
    render_key_words(key, terrain, tile, words);
    g_rk_base = *s;
    w.px = rk_bare_px;
    mw_render_key(mw_key(&w, x, y), terrain, bare);
    for (k = 0; k < 32 * 32; k++) {
        if (bare[k] == tile[k] || w16q_prov_kind(words[k]) != W16_PROV_PIC) {
            words[k] = w16q_prov_tile(0u, (uint32_t)(k & 31), (uint32_t)(k >> 5));
        }
    }
}

/* PortTileBlt of the cached tile: the tile of the key, clipped */
static void put_tile(Mach *x)
{
    static uint8_t tile[32 * 32];
    static uint32_t words[32 * 32];             /* MODERN-60 */
    const Cell *c = x->cell;
    const W16Surf *dst = c->d;
    uint32_t *pl = plane_of(c);
    int32_t ox = x->ox, oy = x->oy, r, l0, l1;
    if (pl != NULL) {
        tile_words(x->s, x->sx, x->sy, x->key, x->terrain, tile, words);   /* MODERN-60 */
    } else {
        mw_render_key(x->key, x->terrain, tile);
    }
    l0 = ox < c->clip.l ? c->clip.l - ox : 0;
    l1 = ox + 32 > c->clip.r ? c->clip.r - ox : 32;
    for (r = 0; r < 32 && l0 < l1; r++) {
        if (oy + r >= c->clip.t && oy + r < c->clip.b) {
            size_t at = (size_t)(oy + r) * (size_t)dst->stride + (size_t)(ox + l0);
            memcpy(dst->px + at, tile + 32 * r + l0, (size_t)(l1 - l0));
            if (pl != NULL) {                   /* MODERN-60 */
                memcpy(pl + at, words + 32 * r + l0, (size_t)(l1 - l0) * sizeof(uint32_t));
            }
        }
    }
}

/* ---- the Windows services and what the routines call outside themselves --------------------------------------- */
static uint8_t ink(uint32_t rgb)
{
    const PmapWinRes *r = &pmap_res;
    if ((rgb >> 16) == INK_INDEX) {
        return r->phys[rgb & 0xFFu];
    }
    return rgb == rgb_of(g_white) ? r->phys_white : rgb == rgb_of(g_grey) ? r->phys_grey : r->phys_black;
}

static uint16_t object(Mach *x, uint32_t rgb, int pen)
{
    unsigned i = x->nobj++ % OBJS;
    x->obj[i].rgb = rgb;
    x->obj[i].pen = pen;
    return (uint16_t)(H_OBJ + i);
}

static void text_out(Mach *x, DosCpu *c, int16_t tx, int16_t ty, uint16_t seg, uint16_t off, uint16_t n)
{
    char s[TEXT_MAX + 1];
    int i;
    for (i = 0; i < (int)n && i < TEXT_MAX; i++) {
        s[i] = (char)dosc_r8(c, seg, (uint16_t)(off + i));
    }
    s[i] = '\0';
    x->text_x = tx;
    x->text_y = ty;
    x->rec_text = 1;
    if (x->cell != NULL) {
        (void)text_w(x->cell, x->ox + tx, x->oy + ty, s, ink(x->rgb), x->label_words);
    }
}

static int measure(DosCpu *c, uint16_t seg, uint16_t off, uint16_t n)
{
    char s[TEXT_MAX + 1];
    int i;
    for (i = 0; i < (int)n && i < TEXT_MAX; i++) {
        s[i] = (char)dosc_r8(c, seg, (uint16_t)(off + i));
    }
    s[i] = '\0';
    return (int)text_width(s);
}

static int probe(Mach *x, DosCpu *c, uint32_t where)
{
    switch (where) {
    case 0x1118055Bu:                      /* F360: the land mask */
        x->land = (int)dosc_r16(c, c->ss, (uint16_t)(c->bp + L_LAND));
        return 0;
    case 0x11180870u:                      /* ... counts with a road only */
        if ((dosc_r16(c, c->ss, (uint16_t)(c->bp + L_KNOWN)) & KNOWN_ROAD) == 0u) {
            x->land = -1;
        }
        return 0;
    case 0x1118005Cu:                      /* F360: the quarter sets of the mask */
        if (x->quarters >= 0) {
            dosc_w16(c, c->ss, (uint16_t)(c->bp + L_QUARTERS), (uint16_t)x->quarters);
        }
        return 0;
    case 0x111015FDu:                      /* the next of a stack at sea: a broken ring shows nothing (the game reads */
        return c->ax == 0xFFFFu || ++x->ring > CITIES;       /* the record before the civilization's) */
    case 0x11100F1Bu:                      /* DrawUnit draws this one */
        x->top_civ = c->si;
        x->top_unit = c->di;
        return 1;
    case 0x11100756u: {                    /* the city of the square */
        const uint8_t *r = c->ax < CITIES ? x->s->city(x->s, c->ax) : NULL;
        return r == NULL || r[C_OWNER] >= CIVS || (x->rec != NULL && c->ax != x->rec_ci);
    }
    case 0x11100789u:                      /* it has a marker */
        if (x->rec != NULL) {
            x->rec->owner = x->s->city(x->s, x->rec_ci)[C_OWNER];
        }
        return 0;
    case 0x11100C06u:                      /* its size or the disorder is drawn */
        return x->rec != NULL;
    default:
        return 0;
    }
}

static void rect_get(const DosCpu *c, uint16_t seg, uint16_t off, int16_t r[4])
{
    int i;
    for (i = 0; i < 4; i++) {
        r[i] = (int16_t)dosc_r16(c, seg, (uint16_t)(off + 2 * i));
    }
}

static void rect_put(DosCpu *c, uint16_t seg, uint16_t off, int l, int t, int r, int b)
{
    dosc_w16(c, seg, off, (uint16_t)l);
    dosc_w16(c, seg, (uint16_t)(off + 2u), (uint16_t)t);
    dosc_w16(c, seg, (uint16_t)(off + 4u), (uint16_t)r);
    dosc_w16(c, seg, (uint16_t)(off + 6u), (uint16_t)b);
}

/* returns the bytes of arguments that a Windows function takes off the stack */
static unsigned serve(Mach *x, DosCpu *c, int kind, uint32_t v)
{
#define ARG(i) dosc_arg(c, kind, i)
#define SARG(i) ((int16_t)dosc_arg(c, kind, i))
    const PmapSrc *s = x->s;
    int16_t q[4];
    switch (v) {
    case 0x11E80DCFu:                      /* GetScreenBufferPixel(x, y) */
        c->ax = s->px(s, SARG(0), SARG(1));
        return 0u;
    case 0x111016C0u:                      /* GetTerrainType, for RenderTileFromKey alone */
        c->ax = (uint16_t)x->terrain;
        return 0u;
    case 0x11C01A81u: {                    /* RateDefenderCallback(civ, unit), which ForEachUnitInStack calls by its address */
        uint16_t a[2];
        a[0] = ARG(0);
        a[1] = ARG(1);
        (void)run(x, wm_rules, 0x11C0u, 0x1A81u, 2, a);
        return 0u;
    }
    case 0x12082061u:                      /* IsRectOnMapScreen, SectRect: everything is, the clip decides */
    case 0x11000685u:
        c->ax = 1u;
        return 0u;
    case 0x111804B4u:                      /* ComputeTileAppearanceKey(x, y) */
        x->key = x->rec != NULL ? 0u : mw_key(s, SARG(0), SARG(1));
        c->ax = (uint16_t)x->key;
        c->dx = (uint16_t)(x->key >> 16);
        return 0u;
    case 0x1110030Cu:                      /* TileCacheLookup(key, terrain) */
        x->terrain = (int16_t)mw_terrain(s, x->sx, x->sy);
        c->ax = H_STOCK;
        return 0u;
    case 0x11A80450u:                      /* PortTileBlt */
        if (x->cell != NULL) {
            put_tile(x);
        }
        return 0u;
    case 0x11A80F56u:                      /* DrawTileImpl(tile, port, x, y, transparent colour) */
        blit(x, ARG(0), x->ox + SARG(3), x->oy + SARG(4), (uint8_t)ARG(5));
        return 0u;
    case 0x11A80328u: {                    /* CopyTile(from, to) */
        uint16_t to = ARG(1);
        if (to == H_TILE) {
            into_tile(x, L_COPY, ARG(0), 0, 0, 0u);
        } else if (to >= H_HEAP && to < H_HEAP + HEAPS && ARG(0) >= 1u && ARG(0) <= MW_SH_COUNT) {
            uint16_t a[2];
            a[0] = ARG(0);
            a[1] = to;
            x->m->heap[to - H_HEAP].of = &pmap_res.sh[a[0] - 1u];
            (void)run(x, wm_shape, 0x11A8u, 0x0328u, 2, a);
        }
        return 0u;
    }
    case 0x11A8076Fu:                      /* OverlayTile(from, to, x, y, transparent colour) */
        into_tile(x, L_OVERLAY, ARG(0), SARG(2), SARG(3), (uint8_t)ARG(4));
        return 0u;
    case 0x11A8022Fu:                      /* ReplaceTileColor(tile, from, to) */
        if (x->cell != NULL) {
            uint16_t a[3];
            a[0] = ARG(0);
            a[1] = ARG(1);
            a[2] = ARG(2);
            (void)run(x, wm_shape, 0x11A8u, 0x022Fu, 3, a);
        }
        return 0u;
    case 0x11A800FEu: {                    /* GetTileOpaqueBounds(tile, rectangle, transparent colour) */
        MwShape tmp;
        const Learned *l = learn(x, L_BOUNDS, shape_of(x, ARG(0), &tmp), 0, 0, (uint8_t)ARG(3), 1);
        rect_put(c, ARG(2), ARG(1), l ? l->rect[0] : 0, l ? l->rect[1] : 0, l ? l->rect[2] : 0, l ? l->rect[3] : 0);
        return 0u;
    }
    case 0x109801B0u:                      /* GetColorIndexRGB(index) */
        c->ax = ARG(0) & 0xFFu;
        c->dx = INK_INDEX;
        return 0u;
    case 0x10980E0Bu:                      /* SetForeColor(index): the text colour */
        x->rgb = ((uint32_t)INK_INDEX << 16) | (ARG(0) & 0xFFu);
        return 0u;
    case 0x110009C6u:                      /* GetPort(&port) */
        dosc_w16(c, ARG(1), ARG(0), AT_PORTREC);
        dosc_w16(c, ARG(1), (uint16_t)(ARG(0) + 2u), S_STACK);
        return 0u;
    case 0xF001000Fu: {                    /* GlobalAlloc(flags, size) */
        int i;
        uint32_t n = ((uint32_t)ARG(1) << 16) | ARG(0);
        c->ax = 0u;
        for (i = 0; i < HEAPS && n <= BLOCK_HEAD + PIXELS_MAX; i++) {
            if (x->m->heap[i].p == NULL) {
                x->m->heap[i].p = (uint8_t *)host_alloc(BLOCK_HEAD + PIXELS_MAX);
                x->m->heap[i].of = NULL;
                c->ax = (uint16_t)(H_HEAP + i);
                break;
            }
        }
        return 6u;
    }
    case 0xF0010011u: {                    /* GlobalFree */
        uint16_t h = ARG(0);
        if (h >= H_HEAP && h < H_HEAP + HEAPS) {
            host_free(x->m->heap[h - H_HEAP].p);
            x->m->heap[h - H_HEAP].p = NULL;
        }
        c->ax = 0u;
        return 2u;
    }
    case 0xF0010012u:                      /* GlobalLock */
        c->dx = (uint16_t)(ARG(0) == 0u ? 0u : x->ok != NULL ? S_GOD : S_BLOCK + ARG(0));
        c->ax = 0u;
        return 2u;
    case 0xF0010013u:
        c->ax = 0u;
        return 2u;
    case 0xF001015Cu: {                    /* hmemcpy(to, from, n) */
        uint32_t n = ((uint32_t)ARG(1) << 16) | ARG(0);
        uint16_t k;
        for (k = 0u; k < n && k < PIXELS_MAX; k++) {
            uint8_t b = (uint8_t)dosc_r8(c, ARG(3), (uint16_t)(ARG(2) + k));
            dosc_w8(c, ARG(5), (uint16_t)(ARG(4) + k), b);
        }
        return 12u;
    }
    case 0xF0020048u:                      /* SetRect(rectangle, l, t, r, b) */
        rect_put(c, ARG(5), ARG(4), SARG(3), SARG(2), SARG(1), SARG(0));
        return 12u;
    case 0xF002004Du:                      /* OffsetRect, InflateRect(rectangle, dx, dy) */
        rect_get(c, ARG(3), ARG(2), q);
        rect_put(c, ARG(3), ARG(2), q[0] + SARG(1), q[1] + SARG(0), q[2] + SARG(1), q[3] + SARG(0));
        return 8u;
    case 0xF002004Eu:
        rect_get(c, ARG(3), ARG(2), q);
        rect_put(c, ARG(3), ARG(2), q[0] - SARG(1), q[1] - SARG(0), q[2] + SARG(1), q[3] + SARG(0));
        return 8u;
    case 0xF0020053u:                      /* FrameRect(dc, rectangle, brush) */
        rect_get(c, ARG(2), ARG(1), q);
        if (x->cell != NULL) {
            frame(x->cell, x->ox + q[0], x->oy + q[1], x->ox + q[2], x->oy + q[3],
                  ink(x->obj[(ARG(0) - H_OBJ) & (OBJS - 1)].rgb));
        }
        return 8u;
    case 0xF0030002u:                      /* SetBkMode, SetTextAlign */
    case 0xF003015Au:
        return 4u;
    case 0xF0030009u: {                    /* SetTextColor(dc, colour) */
        uint32_t was = x->rgb;
        x->rgb = ((uint32_t)ARG(1) << 16) | ARG(0);
        c->ax = (uint16_t)was;
        c->dx = (uint16_t)(was >> 16);
        return 6u;
    }
    case 0xF0030013u:                      /* LineTo(dc, x, y) */
        if (x->cell != NULL && x->pen >= H_OBJ) {
            const Obj *o = &x->obj[x->pen - H_OBJ];
            line_w(x->cell, x->ox + x->pen_x, x->oy + x->pen_y, x->ox + SARG(1), x->oy + SARG(0), o->pen, ink(o->rgb));
        }
        x->pen_x = SARG(1);
        x->pen_y = SARG(0);
        return 6u;
    case 0xF0030014u:                      /* MoveTo(dc, x, y) */
        x->pen_x = SARG(1);
        x->pen_y = SARG(0);
        return 6u;
    case 0xF0030021u:                      /* TextOut(dc, x, y, text, n) */
        text_out(x, c, SARG(4), SARG(3), ARG(2), ARG(1), ARG(0));
        return 12u;
    case 0xF003002Du: {                    /* SelectObject(dc, object): only pens matter, there is one font */
        uint16_t h = ARG(0);
        c->ax = H_STOCK;
        if (h == H_STOCK || (h >= H_OBJ && h < H_OBJ + OBJS && x->obj[h - H_OBJ].pen != 0)) {
            c->ax = x->pen != 0u ? x->pen : H_STOCK;
            x->pen = h;
        }
        return 4u;
    }
    case 0xF003003Du:                      /* CreatePen(style, width, colour) */
        c->ax = object(x, ((uint32_t)ARG(1) << 16) | ARG(0), ARG(2));
        return 8u;
    case 0xF0030042u:                      /* CreateSolidBrush(colour) */
        c->ax = object(x, ((uint32_t)ARG(1) << 16) | ARG(0), 0);
        return 4u;
    case 0xF0030045u:                      /* DeleteObject */
        return 2u;
    case 0xF003005Bu:                      /* GetTextExtent(dc, text, n) */
        x->text_w = measure(c, ARG(2), ARG(1), ARG(0));
        c->ax = (uint16_t)x->text_w;
        c->dx = (uint16_t)pmap_res.font_h;
        return 8u;
    case 0xF003005Du:                      /* GetTextMetrics(dc, metrics): tmHeight, tmAscent */
        dosc_w16(c, ARG(1), ARG(0), (uint16_t)(x->rec != NULL ? x->rec->label_h : pmap_res.font_h));
        dosc_w16(c, ARG(1), (uint16_t)(ARG(0) + 2u), (uint16_t)pmap_res.font_asc);
        return 6u;
    default:                               /* what has no effect here */
        c->ax = 0u;
        return 0u;
    }
#undef ARG
#undef SARG
}

static int hook(DosCpu *c, int kind, uint32_t v)
{
    Mach *x = (Mach *)c->ctx;
    unsigned pop;
    if (kind == DOSC_PROBE) {
        return probe(x, c, v) ? DOSC_WAIT : 0;
    }
    if (kind != DOSC_FAR && kind != DOSC_NEAR) {
        return DOSC_WAIT;
    }
    pop = serve(x, c, DOSC_FAR, v);        /* near calls: push cs; call near */
    dosc_ret(c, DOSC_FAR, pop);
    return 0;
}

/* ---- the map queries ------------------------------------------------------------------------------------------ */
int mw_terrain(const PmapSrc *s, int x, int y)
{
    return (int16_t)ask(s, 0x1110u, 0x16C0u, 2, x, y, 0);
}

int mw_known(const PmapSrc *s, int x, int y)
{
    return (int16_t)ask(s, 0x1110u, 0x19E0u, 2, x, y, 0);
}

int mw_real(const PmapSrc *s, int x, int y)
{
    return (int16_t)ask(s, 0x1110u, 0x199Bu, 2, x, y, 0);
}

int mw_special(const PmapSrc *s, int x, int y)
{
    return (int16_t)ask(s, 0x1110u, 0x1C72u, 3, 0, x, y);
}

int mw_hut(const PmapSrc *s, int terrain, int x, int y)
{
    return (int16_t)ask(s, 0x1110u, 0x1CD9u, 3, terrain, x, y);
}

uint32_t mw_key(const PmapSrc *s, int x, int y)
{
    Mach *m = machine();
    uint32_t key;
    m->land = -1;
    key = ask(s, 0x1118u, 0x04B4u, 2, x, y, 0);
    key |= (uint32_t)m->c[m->depth].dx << 16;
    return m->land >= 0 ? seakey_make(key, (uint32_t)m->land) : key;     /* F360: the extended key keeps the coast */
}

void mw_render_key(uint32_t key, int terrain, uint8_t out[32 * 32])
{
    Mach *x = artist();
    uint8_t *was = x->out;
    int was_terrain = x->terrain;
    uint16_t a[5];
    memset(out, 0, 32u * 32u);                  /* TileNew: zeroed */
    x->quarters = -1;
    if (seakey_is(key)) {                       /* F360: the original key, the quarter sets of the mask */
        x->quarters = (int)seakey_quarters(key);
        key = seakey_classic(key);
    }
    x->out = out;
    x->terrain = terrain;
    x->m->data[VA_TRANSPARENT & 0xFFFFu] = pmap_res.transparent;
    a[0] = H_TILE;
    a[1] = (uint16_t)key;
    a[2] = (uint16_t)(key >> 16);
    a[3] = a[4] = 0u;
    (void)run(x, wm_tile, 0x1118u, 0x0000u, 5, a);
    x->out = was;
    x->terrain = was_terrain;
}

int mw_city_at(const PmapSrc *s, int x, int y)
{
    return (int16_t)ask(s, 0x11C8u, 0x00C4u, 2, x, y, 0);
}

int mw_unit_at(const PmapSrc *s, int x, int y, int *civ)
{
    int u = (int16_t)ask(s, 0x1110u, 0x180Eu, 2, x, y, 0);
    if (u != -1) {
        *civ = g_mach.human[AT_FOUND_CIV - AT_HUMAN];
    }
    return u;
}

int mw_best_defender(const PmapSrc *s, int civ, int unit)
{
    return (int16_t)ask(s, 0x11C0u, 0x1A2Cu, 2, civ, unit, 0);
}

int mw_top_unit(const PmapSrc *s, int x, int y, int *civ)
{
    Mach *m = machine();
    m->top_unit = -1;
    m->ring = 0;
    (void)ask(s, 0x1110u, 0x1461u, 2, x, y, 0);
    if (m->top_unit != -1) {
        *civ = m->top_civ;
    }
    return m->top_unit;
}

/* ---- drawing on the canvas ------------------------------------------------------------------------------------ */
static void draw(const PmapSrc *s, const Cell *c, int32_t ox, int32_t oy, int sx, int sy, uint16_t seg, uint16_t off,
                 int n, int a, int b, int d, int e)
{
    Mach *x = artist();
    const PmapWinRes *r = &pmap_res;
    uint16_t arg[4];
    arg[0] = (uint16_t)a;
    arg[1] = (uint16_t)b;
    arg[2] = (uint16_t)d;
    arg[3] = (uint16_t)e;
    x->m->data[VA_TRANSPARENT & 0xFFFFu] = r->transparent;
    x->m->dgroup[VA_IS16 & 0xFFFFu] = r->is16;
    x->m->data[VA_MONO & 0xFFFFu] = r->mono;
    memcpy(x->m->data + (VA_LIGHT & 0xFFFFu), r->light, sizeof r->light);
    memcpy(x->m->data + (VA_DARK & 0xFFFFu), r->dark, sizeof r->dark);
    memcpy(x->m->data + (VA_EGA_TO_SYS & 0xFFFFu), r->ega, sizeof r->ega);
    memcpy(x->m->data + (VA_NEAREST & 0xFFFFu), r->nearest, sizeof r->nearest);
    if (s != NULL) {
        x->human[0] = (uint8_t)s->human;
        x->human[1] = (uint8_t)((uint16_t)s->human >> 8);
    }
    x->s = s;
    x->cell = c;
    x->ox = ox;
    x->oy = oy;
    x->sx = sx;
    x->sy = sy;
    x->pen = 0u;
    (void)run(x, wm_draw, seg, off, n, arg);
    x->s = NULL;
    x->cell = NULL;
}

/* DrawUnit (its stack shadow too) or DrawUnitAt at (ox, oy) */
static void unit_at(const PmapSrc *s, const Cell *c, int civ, int unit, int32_t ox, int32_t oy, int stack)
{
    const uint8_t *r = s->unit(s, civ, unit);
    if (r[3] >= 128u || 32 * civ + r[3] + 64 >= 320) {
        return;                                 /* no sprite */
    }
    if (stack) {
        draw(s, c, ox, oy, r[1], r[2], 0x1110u, 0x0DBAu, 2, civ, unit, 0, 0);
    } else {
        draw(s, c, ox, oy, r[1], r[2], 0x1110u, 0x0FF6u, 4, civ, unit, MAP_VX, MAP_VY);
    }
}

void mw_square(const PmapSrc *s, int x, int y, const W16Surf *dst, int32_t ox, int32_t oy)
{
    W16Rect cell;
    cell.l = (int16_t)ox;
    cell.t = (int16_t)oy;
    cell.r = (int16_t)(ox + 32);
    cell.b = (int16_t)(oy + 32);
    mw_square_clip(s, x, y, dst, ox, oy, &cell, MW_PART_TILE | MW_PART_UNIT);
}

void mw_square_clip(const PmapSrc *s, int x, int y, const W16Surf *dst, int32_t ox, int32_t oy,
                    const W16Rect *clip, int parts)
{
    Cell c;
    int unit;
    int civ = 0;
    c.d = dst;
    c.clip = *clip;
    if (parts & MW_PART_TILE) {
        draw(s, &c, ox, oy, x, y, 0x1110u, 0x04D0u, 4, x, y, 0, 0);
    }
    /* RedrawMapSquare 1110:147F  the unit */
    unit = (parts & MW_PART_UNIT) ? mw_top_unit(s, x, y, &civ) : -1;
    if (unit != -1) {
        unit_at(s, &c, civ, unit, ox, oy, 1);
    }
}

/* extension D6a (the map display model, pmap_model.c) */
void mw_unit(const PmapSrc *s, int civ, int unit, const W16Surf *dst, int32_t ox, int32_t oy, const W16Rect *clip,
             int which)
{
    Cell c;
    c.d = dst;
    c.clip = *clip;
    if (civ < 0 || civ > 7 || unit < 0 || unit > 127) {
        return;
    }
    unit_at(s, &c, civ, unit, ox, oy, which == MW_UNIT_STACK);
}

void mw_label(const char *name, int32_t sx, int32_t sy, const W16Surf *dst, const W16Rect *clip)
{
    mw_label_words(name, sx, sy, dst, clip, NULL);
}

/* MODERN-55: mw_label, its glyph words also written to words (a plane of dst's size; NULL: none) */
void mw_label_words(const char *name, int32_t sx, int32_t sy, const W16Surf *dst, const W16Rect *clip,
                    uint32_t *words)
{
    static const PmapSrc none = {0};
    Mach *x = machine();
    Cell c;
    c.d = dst;
    c.clip = *clip;
    x->label = name;
    x->label_words = words;
    draw(&none, dst != NULL ? &c : NULL, sx, sy, 0, 0, 0x1208u, 0x1F64u, 2, 0, 0, 0, 0);
    x->label = NULL;
    x->label_words = NULL;
}

/* MODERN-17: the marker that DrawMapTile would draw for city record ci and the layout of its label */
int mw_city_marker(const PmapSrc *s, int ci, MwCityMark *m)
{
    static const W16Rect nowhere = {0, 0, 0, 0};
    Mach *x = machine();
    const uint8_t *cr;
    int32_t fh = pmap_res.font_h > 0 ? pmap_res.font_h : 14;
    memset(m, 0, sizeof *m);
    m->owner = -1;
    if (ci < 0 || ci >= CITIES || s->draw_mode != 0) {
        return -1;
    }
    cr = s->city(s, ci);
    if (cr[C_STATE] == 0xFFu || cr[4] >= 80u || cr[5] >= 50u) {
        return -1;
    }
    m->label_h = fh;
    x->rec = m;
    x->rec_ci = ci;
    x->rec_text = 0;
    draw(s, NULL, 0, 0, cr[4], cr[5], 0x1110u, 0x04D0u, 4, cr[4], cr[5], 0, 0);
    if (m->owner >= 0) {
        if (x->rec_text) {
            m->digits = 1;
            m->dl = x->text_x;
            m->dt = x->text_y;
            m->dr = m->dl + x->text_w;
            m->db = m->dt + fh;
        }
        mw_label(s->name(s, s->city(s, ci)[C_NAME]), 0, 0, NULL, &nowhere);
        m->label_w = x->text_w;
        m->label_t = x->text_y;
        m->label_h = fh + 1;                    /* and the shadow's row */
    } else {
        m->label_h = 0;
    }
    x->rec = NULL;
    return m->owner;
}

#else
/* without the Windows program there are no rules, and no Windows game whose map they would draw */
int mw_res_load(void) { return 0; }
void mw_res_free(void) { memset(&pmap_res, 0, sizeof pmap_res); }
int mw_terrain(const PmapSrc *s, int x, int y) { (void)s; (void)x; (void)y; return 0; }
int mw_known(const PmapSrc *s, int x, int y) { (void)s; (void)x; (void)y; return 0; }
int mw_real(const PmapSrc *s, int x, int y) { (void)s; (void)x; (void)y; return 0; }
int mw_special(const PmapSrc *s, int x, int y) { (void)s; (void)x; (void)y; return 0; }
int mw_hut(const PmapSrc *s, int terrain, int x, int y) { (void)s; (void)terrain; (void)x; (void)y; return 0; }
uint32_t mw_key(const PmapSrc *s, int x, int y) { (void)s; (void)x; (void)y; return 0u; }
void mw_render_key(uint32_t key, int terrain, uint8_t out[32 * 32]) { (void)key; (void)terrain; memset(out, 0, 1024u); }
int mw_city_at(const PmapSrc *s, int x, int y) { (void)s; (void)x; (void)y; return -1; }
int mw_unit_at(const PmapSrc *s, int x, int y, int *civ) { (void)s; (void)x; (void)y; (void)civ; return -1; }
int mw_best_defender(const PmapSrc *s, int civ, int unit) { (void)s; (void)civ; return unit; }
int mw_top_unit(const PmapSrc *s, int x, int y, int *civ) { (void)s; (void)x; (void)y; (void)civ; return -1; }

void mw_square(const PmapSrc *s, int x, int y, const W16Surf *dst, int32_t ox, int32_t oy)
{
    (void)s; (void)x; (void)y; (void)dst; (void)ox; (void)oy;
}

void mw_square_clip(const PmapSrc *s, int x, int y, const W16Surf *dst, int32_t ox, int32_t oy, const W16Rect *clip,
                    int parts)
{
    (void)s; (void)x; (void)y; (void)dst; (void)ox; (void)oy; (void)clip; (void)parts;
}

void mw_unit(const PmapSrc *s, int civ, int unit, const W16Surf *dst, int32_t ox, int32_t oy, const W16Rect *clip,
             int which)
{
    (void)s; (void)civ; (void)unit; (void)dst; (void)ox; (void)oy; (void)clip; (void)which;
}

void mw_label(const char *name, int32_t sx, int32_t sy, const W16Surf *dst, const W16Rect *clip)
{
    (void)name; (void)sx; (void)sy; (void)dst; (void)clip;
}

void mw_label_words(const char *name, int32_t sx, int32_t sy, const W16Surf *dst, const W16Rect *clip, uint32_t *words)
{
    (void)name; (void)sx; (void)sy; (void)dst; (void)clip; (void)words;
}

int mw_city_marker(const PmapSrc *s, int ci, MwCityMark *m)
{
    (void)s; (void)ci;
    memset(m, 0, sizeof *m);
    m->owner = -1;
    return -1;
}
#endif /* CIV_NO_EDITION */

#else
typedef int pmap_win_unused_t;                 /* CIV_OBSERVER 0: no rules (pmap_zoom.c) */
#endif /* CIV_OBSERVER */
