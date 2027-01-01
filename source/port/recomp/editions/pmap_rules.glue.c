/*
 * pmap_rules.glue.c - the game's own rules that the map layer and the Modern layer's probes need outside pmap_win.c
 * (pmap_rules.h), civ64's part: it runs routines of the builder's civ.exe, which recomp/editions16.py puts at the mark
 * below, and notes what they do.  Portable C; no memory of the emulation is read.
 *
 * The coast of a land mask is asked of ComputeTileAppearanceKey with neighbours that are land or Ocean as the mask
 * says; the pieces of a tile are the shapes that RenderTileFromKey asks for; how OverlayTile, CompositeTileToBuffer and
 * DrawTileToPortPixels go through a picture is noted from one run with a picture of one colour, and repeated from the
 * note: a list of spans, source and destination side by side.  A run has a machine of its own on the stack.
 */
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "pmap_int.h"
#include "pmod.h"
#include "pmap_rules.h"
#include "seakey.h"

#ifndef CIV_NO_EDITION
#if defined(_MSC_VER)
#define MR_TLS __declspec(thread)
#else
#define MR_TLS __thread
#endif
#define DOSC_OWN_MEMORY 1
#include "../../recomp/dosc.h"

/* civ.exe's selectors and the globals that are asked for (claude/src; core/gen/civ_layout.h) */
enum { D_DGROUP = 0x1420, D_DY = 0x12D0, D_DX = 0x12C8, D_NOCLIP = 0x1398, D_SCALE = 0x13A0, AT_IS16 = 0x17A8 };
enum { AT_WHOLE = 0x98AE, AT_COAST = 0x95E2, AT_RIVER = 0x96AC, AT_TERRAIN = 0x972E, AT_SHIELD = 0x96AA,
       COASTS = 8, RIVERS = 32, TERRAINS = 12, VARIANTS = 16 };
/* the selectors of a run: also the handles of its blocks; RAW and those after it: a port's pixels, 64 KB each */
enum { S_STACK = 1, S_SRC, S_DST, S_PORT, S_RAW = 0x8000, S_RAW_FIRST = 0x4000 };
enum { STACK_BYTES = 0x300, AT_RECTS = 0x10, HEAD = 4 };

typedef struct Span {
    int32_t d, s, n;
} Span;

typedef struct Run {
    DosCpu c;
    /* the key: bit d - 1 of mask: the neighbour in direction d is land */
    uint32_t mask;
    /* the tile */
    int ter;
    PmapTileCell *cell;
    int ncell;
    /* the walks */
    uint16_t sw, sh, dw, dh;
    uint16_t port[10];
    int16_t num, den;
    uint16_t is16, noclip;
    uint8_t px;                            /* the source's every pixel */
    int dst_head;
    int stop;                              /* DrawTileToPortPixels: only to where its copying begins */
    int inside;
    uint16_t cols, rows;
    int32_t s0, d0;                        /* the first pixel's places there */
    int32_t sp_, dp_;                      /* the places read and written last */
    uint16_t so, dofs;
    int wrote, lost;
    Span *span;                            /* the note, NULL: none is taken */
    int nspan, room;
    PmodEmit emit;                         /* or told at once */
    void *ctx;
    int all;
    uint8_t stack[STACK_BYTES];
} Run;

static int32_t raw_at(uint16_t seg, uint16_t off)
{
    return ((int32_t)seg - S_RAW) * 65536 + off;
}

/* a pixel written at place d */
static void put(Run *x, int32_t d, int32_t s)
{
    x->wrote = 1;
    d -= x->d0;
    s -= x->s0;
    if (s + x->s0 >= (int32_t)x->sw * x->sh && x->port[0] == 0u) {
        return;                            /* behind the picture */
    }
    if (x->emit != NULL) {
        x->emit(x->ctx, d + x->d0, s + x->s0, x->all);
    } else if (x->span != NULL) {
        Span *p = x->nspan > 0 ? &x->span[x->nspan - 1] : NULL;
        if (p != NULL && d == p->d + p->n && s == p->s + p->n) {
            p->n++;
        } else if (x->nspan < x->room) {
            p = &x->span[x->nspan++];
            p->d = d;
            p->s = s;
            p->n = 1;
        } else {
            x->lost = 1;
        }
    }
}

static uint32_t half(uint16_t v, uint16_t off)
{
    return (off & 1u) != 0u ? (uint32_t)v >> 8 : v & 0xFFu;
}

static uint32_t read_slow(Run *x, uint16_t seg, uint16_t off)
{
    uint16_t at = (uint16_t)(off & ~1u);
    switch (seg) {
    case S_SRC:
        if (off < HEAD) {
            return half(off < 2u ? x->sw : x->sh, off);
        }
        x->sp_ += (int16_t)(uint16_t)(off - x->so);
        x->so = off;
        return x->px;
    case S_DST:
        return half(off < 2u ? x->dw : x->dh, off);
    case S_PORT:
        return off < sizeof x->port ? half(x->port[off >> 1], off) : 0u;
    case D_DGROUP:                         /* a shape's handle is its place in the tables */
        return half(at == AT_IS16 ? x->is16 : at, off);
    case D_DY:                             /* the neighbour in direction d is at (0, d) */
        return half((uint16_t)(off >> 1), off);
    case D_NOCLIP:
        return half(x->noclip, off);
    case D_SCALE:
        return off < 4u ? half((uint16_t)(off < 2u ? x->num : x->den), off) : 0u;
    default:
        return 0u;
    }
}

static inline uint32_t dosc_r8(const DosCpu *c, uint16_t seg, uint16_t off)
{
    Run *x = (Run *)c->ctx;
    return seg == S_STACK ? (off < STACK_BYTES ? x->stack[off] : 0u) : read_slow(x, seg, off);
}

static void write_slow(Run *x, uint16_t seg, uint16_t off, int32_t from)
{
    if (seg >= S_RAW_FIRST) {
        put(x, raw_at(seg, off), from);
    } else if (seg == S_DST) {
        x->dp_ += (int16_t)(uint16_t)(off - x->dofs);
        x->dofs = off;
        put(x, x->dp_, from);
    }
}

static inline void dosc_w8(DosCpu *c, uint16_t seg, uint16_t off, uint8_t v)
{
    Run *x = (Run *)c->ctx;
    if (seg == S_STACK) {
        if (off < STACK_BYTES) {
            x->stack[off] = v;
        }
    } else {
        write_slow(x, seg, off, x->sp_);
    }
}

static uint32_t case_at(uint16_t off);

static inline uint32_t dosc_r16(const DosCpu *c, uint16_t seg, uint16_t off)
{
    Run *x = (Run *)c->ctx;
    uint32_t v;
    if (seg == S_STACK) {
        return off < STACK_BYTES - 1 ? (uint32_t)x->stack[off] | ((uint32_t)x->stack[off + 1u] << 8) : 0u;
    }
    if (seg == 0x1118u) {
        return case_at(off);
    }
    v = read_slow(x, seg, off);
    return seg == S_SRC && off >= HEAD ? v * 0x101u : v | (read_slow(x, seg, (uint16_t)(off + 1u)) << 8);
}

static inline void dosc_w16(DosCpu *c, uint16_t seg, uint16_t off, uint16_t v)
{
    Run *x = (Run *)c->ctx;
    if (seg == S_STACK) {
        if (off < STACK_BYTES - 1) {
            x->stack[off] = (uint8_t)v;
            x->stack[off + 1u] = (uint8_t)(v >> 8);
        }
    } else {                               /* two pixels */
        write_slow(x, seg, off, x->sp_);
        write_slow(x, seg, (uint16_t)(off + 1u), x->sp_ + 1);
    }
}

/*@RECOMP*/
/* the switch that ComputeTileAppearanceKey reads from its own segment */
static uint32_t case_at(uint16_t off)
{
    off = (uint16_t)(off - 0x0884u);
    return off < sizeof g_coast_cases - 1u ? (uint32_t)g_coast_cases[off] | ((uint32_t)g_coast_cases[off + 1u] << 8) : 0u;
}

/* ---- what the routines call ---------------------------------------------------------------------------------- */
static void add_cell(Run *x, int row, int col, int q)
{
    PmapTileCell *l = &x->cell[x->ncell++];
    l->row = row;
    l->col = col;
    l->q = q;
}

/* RenderTileFromKey takes the shape at this place of the tables: its cell of the sheet.  The sheet's rows are ours: 0..9
 * the terrains, 10 the river's ground, the whole coasts and the river mouths, 11 and 12 the rivers, 13 the coasts'
 * quarters, 14 the specials, the hut and the shield */
static void piece(Run *x, uint16_t at)
{
    int i;
    if (x->ncell >= PMAP_TILE_CELLS) {
        return;
    }
    if (at == (uint16_t)AT_GROUND) {
        add_cell(x, 10, 0, -1);
    } else if (at == (uint16_t)AT_HUT) {
        add_cell(x, 14, 12, -1);
    } else if (at == AT_SHIELD) {
        add_cell(x, 14, 13, -1);
    } else if (at >= AT_WHOLE && at < (uint16_t)AT_GROUND) {
        add_cell(x, 10, (at - AT_WHOLE) / 2, -1);
    } else if ((i = (at - (uint16_t)AT_MOUTHS) / 2) >= 0 && at >= (uint16_t)AT_MOUTHS && i < 4) {
        add_cell(x, 10, 7 + i, -1);
    } else if (at >= AT_COAST && (i = (at - AT_COAST) / 2) < 4 * COASTS) {
        add_cell(x, 13, i / 4, i % 4);
    } else if (at >= AT_RIVER && (i = (at - AT_RIVER) / 2) < RIVERS) {
        if (i % VARIANTS != 0) {           /* a river without neighbours has no cell */
            add_cell(x, 11 + i / VARIANTS, i % VARIANTS, -1);
        }
    } else if (x->ter >= 0 && x->ter < TERRAINS) {
        i = (at - AT_TERRAIN) / 2;
        if (at >= AT_TERRAIN && i < 10 * VARIANTS) {
            add_cell(x, i / VARIANTS, i % VARIANTS, -1);
        } else if (at == (uint16_t)(AT_SPECIALS + 2 * x->ter)) {
            add_cell(x, 14, x->ter, -1);
        }
    }
}

static int hook(DosCpu *c, int kind, uint32_t v)
{
    Run *x = (Run *)c->ctx;
    unsigned pop = 0u;
    if (kind == DOSC_PROBE) {
        if (v == 0x11A8149Cu) {            /* the copy by words, whose count is no count for some sizes */
            return (int32_t)(uint16_t)(c->si - HEAD) >= (int32_t)x->sw * x->sh ? DOSC_WAIT : 0;
        }
        x->inside = 1;                     /* DrawTileToPortPixels has clipped */
        x->cols = c->si;
        x->rows = c->di;
        x->so = (uint16_t)dosc_r16(c, c->ss, (uint16_t)(c->bp + L_SRC));
        x->s0 = x->sp_ = (uint16_t)(x->so - HEAD);
        x->d0 = raw_at((uint16_t)dosc_r16(c, c->ss, (uint16_t)(c->bp + L_DST_SEG)),
                       (uint16_t)dosc_r16(c, c->ss, (uint16_t)(c->bp + L_DST)));
        return x->stop ? DOSC_WAIT : 0;
    }
    if (kind != DOSC_FAR && kind != DOSC_NEAR) {
        return DOSC_WAIT;
    }
    kind = DOSC_FAR;                       /* near calls: push cs; call near */
    switch (v) {
    case 0x111016C0u: {                    /* GetTerrainType(x, y) */
        unsigned d = dosc_arg(c, kind, 1);
        c->ax = (uint16_t)x->ter;
        if (x->cell == NULL) {
            c->ax = (uint16_t)(OCEAN + (d > 0u && ((x->mask >> (d - 1u)) & 1u) != 0u));
        }
        break;
    }
    case 0x11A80328u:                      /* CopyTile, OverlayTile(shape, tile, ..) */
    case 0x11A8076Fu:
        piece(x, dosc_arg(c, kind, 0));
        break;
    case 0x1128177Eu:                      /* WrapMapX(x) */
        c->ax = dosc_arg(c, kind, 0);
        break;
    case 0xF0010012u:                      /* GlobalLock: a block's selector is its handle */
        c->dx = dosc_arg(c, kind, 0);
        c->ax = 0u;
        pop = 2u;
        break;
    case 0xF0010013u:
        pop = 2u;
        break;
    default:                               /* nothing built, nothing special */
        c->ax = 0u;
        break;
    }
    dosc_ret(c, kind, pop);
    return 0;
}

static void open_run(Run *x)
{
    memset(x, 0, offsetof(Run, stack));
    x->c.hook = hook;
    x->c.ctx = x;
}

static uint32_t run(Run *x, int (*prog)(DosCpu *), uint16_t seg, uint16_t off, int n, const uint16_t *arg)
{
    DosCpu *c = &x->c;
    c->ss = S_STACK;
    c->ds = D_DGROUP;
    c->sp = STACK_BYTES;
    c->df = 0u;
    while (n-- > 0) {
        dosc_push(c, arg[n]);
    }
    dosc_enter(c, seg, off, 1);
    (void)prog(c);
    return (uint32_t)c->dx << 16 | c->ax;
}

/* ---- the coast of a land mask (core/seakey.h) ------------------------------------------------------------------ */
/* both answers of a mask, made at its first use: 0 not yet (any thread: all write the same) */
static uint32_t coast(uint32_t mask)
{
    static volatile uint16_t known[256];
    uint32_t v = known[mask &= 0xFFu];
    if (v == 0u) {
        static const uint16_t at[2] = {0, 0};
        Run x;
        uint32_t key;
        open_run(&x);
        x.mask = mask;
        key = run(&x, wr_key, 0x1118u, 0x04B4u, 2, at);
        v = 0x8000u | ((key >> 27) & 7u) << 9 | ((key >> 4) & 0x1FFu);      /* the key's fields: seakey.h */
        known[mask] = (uint16_t)v;
    }
    return v;
}

uint32_t seakey_whole(uint32_t mask)
{
    return (coast(mask) >> 9) & 7u;
}

uint32_t seakey_quarters(uint32_t mask)
{
    return coast(mask) & 0x1FFu;
}

/* ---- a tile's pieces ------------------------------------------------------------------------------------------ */
/* the last answers of this thread, four places for a key */
#define KEPT 1024
typedef struct Kept {
    uint32_t key;
    int32_t ter;
    uint8_t n;                             /* the number of cells and 1; 0: a free place */
    uint16_t cell[PMAP_TILE_CELLS];        /* row, column, q + 1 */
} Kept;

int pmap_rule_tile_cells(uint32_t key, int ter, PmapTileCell *out)
{
    static MR_TLS Kept g_kept[KEPT];
    static MR_TLS uint8_t g_turn;
    uint32_t h = (key ^ (uint32_t)ter * 0x9E37u) * 2654435761u;
    Kept *k = &g_kept[(h >> 24) * 4u];
    uint16_t arg[5];
    Run x;
    int i, n;
    for (i = 0; i < 4; i++) {
        if (k[i].key == key && k[i].ter == ter && k[i].n != 0u) {
            n = k[i].n - 1;
            for (k += i, i = 0; i < n; i++) {
                out[i].row = k->cell[i] >> 8;
                out[i].col = (k->cell[i] >> 4) & 15;
                out[i].q = (k->cell[i] & 15) - 1;
            }
            return n;
        }
    }
    k += g_turn++ & 3u;
    open_run(&x);
    x.ter = ter >= 0 && ter < TERRAINS ? ter : -1;     /* no terrain: its shapes would be roads, which have no cell */
    x.cell = out;
    arg[0] = S_DST;
    arg[1] = (uint16_t)key;
    arg[2] = (uint16_t)(key >> 16);
    arg[3] = arg[4] = 0u;
    (void)run(&x, wr_tile, 0x1118u, 0x0000u, 5, arg);
    k->key = key;
    k->ter = ter;
    k->n = (uint8_t)(x.ncell + 1);
    for (i = 0; i < x.ncell; i++) {
        k->cell[i] = (uint16_t)(out[i].row << 8 | out[i].col << 4 | (out[i].q + 1));
    }
    return x.ncell;
}

/* ---- rectangles ----------------------------------------------------------------------------------------------- */
int pmap_rule_sect(const W16Rect *src1, const W16Rect *src2, W16Rect *dst)
{
    uint16_t arg[6];
    const W16Rect *from[2];
    Run x;
    int i;
    open_run(&x);
    from[0] = src1;
    from[1] = src2;
    for (i = 0; i < 3; i++) {
        arg[2 * i] = (uint16_t)(AT_RECTS + 8 * i);
        arg[2 * i + 1] = S_STACK;
        if (i < 2) {
            const W16Rect *r = from[i];
            x.c.ss = S_STACK;
            dosc_w16(&x.c, S_STACK, arg[2 * i], (uint16_t)r->l);
            dosc_w16(&x.c, S_STACK, (uint16_t)(arg[2 * i] + 2u), (uint16_t)r->t);
            dosc_w16(&x.c, S_STACK, (uint16_t)(arg[2 * i] + 4u), (uint16_t)r->r);
            dosc_w16(&x.c, S_STACK, (uint16_t)(arg[2 * i] + 6u), (uint16_t)r->b);
        }
    }
    i = (int)(run(&x, wr_sect, 0x1100u, 0x0685u, 6, arg) & 0xFFu);
    dst->l = (int16_t)dosc_r16(&x.c, S_STACK, arg[4]);
    dst->t = (int16_t)dosc_r16(&x.c, S_STACK, (uint16_t)(arg[4] + 2u));
    dst->r = (int16_t)dosc_r16(&x.c, S_STACK, (uint16_t)(arg[4] + 4u));
    dst->b = (int16_t)dosc_r16(&x.c, S_STACK, (uint16_t)(arg[4] + 6u));
    return i != 0;
}

/* ---- the walks (one thread: the game's) ----------------------------------------------------------------------- */
enum { W_OVERLAY = 1, W_COMPOSITE, W_PORT };
enum { KEYED = 1, FREE = 2, UNKEYED = 0xFF, WALKS = 48, SPANS = 8192, WANTS = 7 };
typedef struct Walk {
    int16_t want[WANTS];                   /* what it depends on */
    uint8_t what, key;
    int all, first, n;
} Walk;
static Walk g_walk[WALKS];
static Span g_span[SPANS];
static int g_nwalk, g_nspan, g_last;

static void go(Run *x, int what, uint8_t key, const int16_t want[WANTS], const PmapPortDraw *p)
{
    uint16_t a[7];
    x->wrote = 0;
    x->sp_ = x->dp_ = 0;
    x->so = HEAD;
    if (what == W_PORT) {
        a[0] = S_SRC;
        a[1] = 0u;
        a[2] = S_PORT;
        a[3] = (uint16_t)p->x;
        a[4] = (uint16_t)p->y;
        a[5] = key;
        (void)run(x, wr_port, 0x11A8u, 0x15CEu, 6, a);
    } else if (what == W_OVERLAY) {
        x->dofs = HEAD;
        a[0] = S_SRC;
        a[1] = S_DST;
        a[2] = (uint16_t)want[4];
        a[3] = (uint16_t)want[5];
        a[4] = key;
        (void)run(x, wr_shape, 0x11A8u, 0x076Fu, 5, a);
    } else {
        x->dofs = 0u;
        a[0] = 0u;
        a[1] = S_SRC;
        a[2] = 0u;
        a[3] = S_DST;
        a[4] = key;
        a[5] = (uint16_t)want[2];
        a[6] = (uint16_t)want[3];
        (void)run(x, wr_shape, 0x11A8u, 0x13C0u, 7, a);
    }
}

/* tells the walk to emit, its places from (d0, s0) on; x is ready for a run of it */
static void walk(Run *x, int what, uint8_t key, const int16_t want[WANTS], const PmapPortDraw *p, PmodEmit emit, void *ctx)
{
    Walk *w = NULL;
    int32_t d0 = x->d0, s0 = x->s0;
    int i, k;
    for (i = 0; i < g_nwalk; i++) {
        k = (g_last + i) % g_nwalk;
        if (g_walk[k].what == what && g_walk[k].key == key && memcmp(g_walk[k].want, want, sizeof g_walk[k].want) == 0) {
            w = &g_walk[k];
            g_last = k;
            break;
        }
    }
    if (w == NULL) {
        Walk t;
        memset(&t, 0, sizeof t);
        memcpy(t.want, want, sizeof t.want);
        t.what = (uint8_t)what;
        t.key = key;
        x->stop = 0;
        x->px = key;                       /* is a pixel of the key's colour copied too? */
        go(x, what, key, want, p);
        t.all = x->wrote;
        x->px = FREE;
        for (k = 0; k < 2; k++) {          /* a full book is begun again */
            if (k != 0 || g_nwalk == WALKS) {
                g_nwalk = g_nspan = 0;
            }
            x->span = g_span + g_nspan;
            x->room = SPANS - g_nspan;
            x->nspan = x->lost = 0;
            go(x, what, key, want, p);
            if (!x->lost) {
                break;
            }
        }
        x->span = NULL;
        if (x->lost) {                     /* too long for the book: told as it runs */
            x->emit = emit;
            x->ctx = ctx;
            x->all = t.all;
            go(x, what, key, want, p);
            return;
        }
        t.first = g_nspan;
        t.n = x->nspan;
        g_nspan += x->nspan;
        g_last = g_nwalk;
        w = &g_walk[g_nwalk++];
        *w = t;
    }
    for (i = 0; i < w->n; i++) {
        const Span *q = &g_span[w->first + i];
        int32_t d = d0 + q->d, s = s0 + q->s;
        for (k = 0; k < q->n; k++) {
            emit(ctx, d + k, s + k, w->all);
        }
    }
}

int pmod_replay_composite(int16_t sw, int16_t sh, uint8_t key, int scaled, int pad, int16_t num, int16_t den,
                          PmodEmit emit, void *ctx)
{
    int16_t want[WANTS] = {0};
    Run x;
    if (sw <= 0 || sh <= 0 || (scaled && (den <= 0 || num <= 0))) {
        return -1;
    }
    open_run(&x);
    want[0] = sw;
    want[1] = sh;
    want[2] = scaled != 0;
    want[3] = pad == 1;
    if (scaled) {
        want[4] = x.num = num;
        want[5] = x.den = den;
    }
    x.sw = (uint16_t)sw;
    x.sh = (uint16_t)sh;
    walk(&x, W_COMPOSITE, key == UNKEYED ? UNKEYED : KEYED, want, NULL, emit, ctx);
    return 0;
}

void pmap_rule_overlay(int16_t sw, int16_t sh, int16_t dw, int16_t dh, int16_t x, int16_t y, PmodEmit emit, void *ctx)
{
    int16_t want[WANTS] = {0};
    Run r;
    open_run(&r);
    want[0] = sw;
    want[1] = sh;
    want[2] = dw;
    want[3] = dh;
    want[4] = x;
    want[5] = y;
    r.sw = (uint16_t)sw;
    r.sh = (uint16_t)sh;
    r.dw = (uint16_t)dw;
    r.dh = (uint16_t)dh;
    walk(&r, W_OVERLAY, KEYED, want, NULL, emit, ctx);
}

static void open_port(Run *x, const PmapPortDraw *p)
{
    open_run(x);
    x->sw = (uint16_t)p->tw;
    x->sh = (uint16_t)p->th;
    x->port[0] = 1u;                       /* (a port's run) */
    x->port[2] = (uint16_t)p->bl;
    x->port[3] = (uint16_t)p->bt;
    x->port[6] = (uint16_t)p->pw;
    x->port[7] = (uint16_t)p->ph;
    x->port[8] = (uint16_t)p->rb;
    x->port[9] = S_RAW;
    x->num = p->num;
    x->den = p->den;
    x->noclip = p->noclip;
    x->stop = 1;
}

uint8_t pmap_rule_port_key(uint8_t key, int is16, uint8_t first)
{
    static uint16_t known[2][512];         /* 0 not yet; the second half: by the first pixel */
    uint16_t *k = &known[is16 != 0][key != 0u ? key : 256u + first];
    if (*k == 0u) {
        PmapPortDraw p;
        Run x;
        memset(&p, 0, sizeof p);
        p.tw = p.th = p.pw = p.ph = p.rb = p.num = p.den = 1;
        open_port(&x, &p);
        x.is16 = is16 != 0;
        x.px = first;
        go(&x, W_PORT, key, NULL, &p);
        *k = (uint16_t)(0x100u | dosc_r8(&x.c, S_STACK, (uint16_t)(x.c.bp + L_KEY)));
    }
    return (uint8_t)*k;
}

int pmap_rule_port(const PmapPortDraw *p, PmodEmit emit, void *ctx)
{
    uint8_t key = p->key == UNKEYED ? UNKEYED : KEYED;
    int16_t want[WANTS] = {0};
    Run x;
    open_port(&x, p);
    x.px = FREE;
    go(&x, W_PORT, key, NULL, p);
    if (!x.inside) {
        return 0;
    }
    if (x.d0 < 0 || emit == NULL) {
        return 1;
    }
    if (p->num != p->den) {
        if (p->num <= 0 || p->den <= 0) {
            return -1;
        }
        want[4] = p->num;
        want[5] = p->den;
        want[6] = 1;
    }
    want[0] = (int16_t)x.cols;             /* where it lies does not matter any more */
    want[1] = (int16_t)x.rows;
    want[2] = (int16_t)dosc_r16(&x.c, S_STACK, (uint16_t)(x.c.bp + L_SRC_SKIP));
    want[3] = (int16_t)dosc_r16(&x.c, S_STACK, (uint16_t)(x.c.bp + L_DST_SKIP));
    walk(&x, W_PORT, key, want, p, emit, ctx);
    return 1;
}

#else
/* without the Windows program there are no rules, and no Windows game to draw with them */
uint32_t seakey_whole(uint32_t mask) { (void)mask; return 0u; }
uint32_t seakey_quarters(uint32_t mask) { (void)mask; return 0u; }
int pmap_rule_tile_cells(uint32_t key, int ter, PmapTileCell *out) { (void)key; (void)ter; (void)out; return 0; }
uint8_t pmap_rule_port_key(uint8_t key, int is16, uint8_t first) { (void)is16; (void)first; return key; }

int pmap_rule_sect(const W16Rect *src1, const W16Rect *src2, W16Rect *dst)
{
    (void)src1; (void)src2;
    memset(dst, 0, sizeof *dst);
    return 0;
}

int pmod_replay_composite(int16_t sw, int16_t sh, uint8_t key, int scaled, int pad, int16_t num, int16_t den,
                          PmodEmit emit, void *ctx)
{
    (void)sw; (void)sh; (void)key; (void)scaled; (void)pad; (void)num; (void)den; (void)emit; (void)ctx;
    return -1;
}

void pmap_rule_overlay(int16_t sw, int16_t sh, int16_t dw, int16_t dh, int16_t x, int16_t y, PmodEmit emit, void *ctx)
{
    (void)sw; (void)sh; (void)dw; (void)dh; (void)x; (void)y; (void)emit; (void)ctx;
}

int pmap_rule_port(const PmapPortDraw *p, PmodEmit emit, void *ctx)
{
    (void)p; (void)emit; (void)ctx;
    return 0;
}
#endif /* CIV_NO_EDITION */
