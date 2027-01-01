/*
 * pdos_scn_world.glue.c - the World reports and the historian: the DOS World Map, the historian's mini palace and the
 * places of Top 5's and the Score's wonder icons (pdos_scn_world.h; extension D7c).  Portable C.
 *
 * This is civ64's own part: the core's state read through a function, the machine's words filled from it, the program's
 * calls turned into civ64's drawing.  Which squares show, where and how, and every place are the programs' own code:
 * recompiled from the builder's CIV.EXE of the DOS and the PC-98 edition (recomp/editions16.py; pdos_scn_world.spec.py
 * names the routines).
 */
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "pdos_draw.h"
#include "pdos_prov.h"
#include "pdos_scn_world.h"

#include "../../recomp/editions/pdos_own.h"

#if defined(CIV_NO_EDITION) || defined(CIV_NO_DOS)      /* without the edition nothing is drawn */
static int rc_world(DosCpu *c)
{
    (void)c;
    return DOSC_LOST;
}
static int rc_icons(DosCpu *c)
{
    (void)c;
    return DOSC_LOST;
}
static int rc_score(DosCpu *c)
{
    (void)c;
    return DOSC_LOST;
}
static int rc_lib(DosCpu *c)
{
    (void)c;
    return DOSC_LOST;
}
#endif
#if defined(CIV_NO_EDITION) || defined(CIV_NO_PC98)
static int rc_world98(DosCpu *c)
{
    (void)c;
    return DOSC_LOST;
}
static int rc_lib98(DosCpu *c)
{
    (void)c;
    return DOSC_LOST;
}
#endif
#ifdef _MSC_VER
#pragma optimize("", off)               /* cl /O2 is slow on the large generated functions */
#endif
/*@RECOMP*/
#ifdef _MSC_VER
#pragma optimize("", on)
#endif

/* the core's globals (claude/src; core/gen/civ_layout.h); far pointers, offset then selector */
#define VA_HUMAN 0x12D84300u                /* g_humanPlayer */
#define VA_REVEAL 0x12D84302u               /* g_revealAll */
#define VA_CAPITAL_X 0x12D8391Eu            /* g_capitalX[8] */
#define VA_VISIBILITY 0x13E8000Au           /* g_tileVisibility[80 * 50] */
#define VA_TERRAIN_BY_COLOR 0x12D80000u     /* g_terrainByMapColor[256] (int) */
#define VA_SCREEN_BUFFER 0x1420B394u        /* g_lpScreenBuffer: the 320-wide map page */
#define VA_CITIES 0x142054FCu               /* g_cities[128], 1Ch bytes */
#define VA_UNITS 0x142062FCu                /* g_units[8][128], 12 bytes */
#define SZ_CITY 28u
#define SZ_UNIT 12u
#define OF_UNIT_VIS 9u                      /* 81DD: visibleTo */
static uint32_t at(uint32_t vptr, uint32_t off)
{
    return (vptr & 0xFFFF0000u) | ((vptr + off) & 0xFFFFu);
}

static int rd16s(uint32_t (*read)(uint32_t, void *, uint32_t), uint32_t vptr, int16_t *v)
{
    uint8_t b[2];
    if (read(vptr, b, 2u) != 2u) {
        return 0;
    }
    *v = (int16_t)(uint16_t)(b[0] | (b[1] << 8));
    return 1;
}

/* n bytes of the map page row y from column x0: the offset wraps within the segment (11E8:0DF3: no carry) */
static int page_row(uint32_t (*read)(uint32_t, void *, uint32_t), uint32_t scr, int y, int x0, uint8_t *dst,
                    uint32_t n)
{
    uint32_t o = (scr + (uint32_t)y * 320u + (uint32_t)x0) & 0xFFFFu;
    uint32_t n1 = o + n > 0x10000u ? 0x10000u - o : n;
    if (read((scr & 0xFFFF0000u) | o, dst, n1) != n1) {
        return 0;
    }
    return n1 == n || read(scr & 0xFFFF0000u, dst + n1, n - n1) == n - n1;
}

int pdos_world_read(PdosWorldState *st, uint32_t (*read)(uint32_t vptr, void *dst, uint32_t n),
                    uint16_t (*colour)(int civ))
{
    uint8_t tbm[512];
    uint8_t row[PDOS_WORLD_W];
    uint8_t b[4];
    uint32_t scr;
    int x, y, c;
    memset(st, 0, sizeof *st);
    if (read == NULL || !rd16s(read, VA_HUMAN, &st->human) || !rd16s(read, VA_REVEAL, &st->reveal) ||
        st->human < 0 || st->human > 7 ||
        !rd16s(read, VA_CAPITAL_X + 2u * (uint32_t)st->human, &st->capital_x) ||
        read(VA_VISIBILITY, st->vis, sizeof st->vis) != sizeof st->vis ||
        read(VA_TERRAIN_BY_COLOR, tbm, sizeof tbm) != sizeof tbm ||
        read(VA_CITIES, st->cities, sizeof st->cities) != sizeof st->cities ||
        read(VA_UNITS, st->units, sizeof st->units) != sizeof st->units || read(VA_SCREEN_BUFFER, b, 4u) != 4u) {
        return 0;
    }
    for (c = 0; c < 8; c++) {
        if (read(at(VA_UNITS, 0x600u * (uint32_t)c - SZ_UNIT + OF_UNIT_VIS), &st->before[c], 1u) != 1u) {
            return 0;
        }
        st->colour[c] = colour != NULL ? (uint8_t)(colour(c) & 0xFFu) : (uint8_t)15u;
    }
    scr = (uint32_t)(b[0] | (b[1] << 8)) | ((uint32_t)(b[2] | (b[3] << 8)) << 16);
    for (y = 0; y < PDOS_WORLD_H; y++) {
        /* GetTerrainType 1110:16C0: g_terrainByMapColor[pixel (x, y)] */
        if (!page_row(read, scr, y, 0, row, PDOS_WORLD_W)) {
            return 0;
        }
        for (x = 0; x < PDOS_WORLD_W; x++) {
            st->terrain[y][x] = (int16_t)(uint16_t)(tbm[2 * row[x]] | (tbm[2 * row[x] + 1] << 8));
        }
        /* GetTileImprovements 1110:199B's low nibble: pixel (x, y + 100); GetTileOwner 1110:16EE and GetTileUnitCiv
           1110:18CE: pixel (x + 160, y) */
        if (!page_row(read, scr, y + 100, 0, st->impr[y], PDOS_WORLD_W) ||
            !page_row(read, scr, y, 160, st->occ[y], PDOS_WORLD_W)) {
            return 0;
        }
    }
    return 1;
}

/* ---- the machines -------------------------------------------------------------------------------------------------- */
#define DS PDOS_RC_DS
#define DS98 0x3000u                        /* the PC-98's, clear of its units (nothing reads ds itself) */
#define SEG_VIS 0x5000u                     /* the visibility table's segment (DOS [6434h]) */
#define UNITS98 0x262Du                     /* the PC-98's units' segment */
#define H_PAGE0 1                           /* the ports the program's pointers hold: the screen, page 1, page 2 */
#define H_PAGE1 2
#define H_PAGE2 3
#define CITIES 0x70ECu
#define CITIES98 0x7FC2u
#define CITIES98_N 96                       /* the PC-98 has room for 96 cities, the core 128 */

typedef struct World {
    const PdosWorldState *st;
    const PdosPort *page2;
    PdosPort *dst;                          /* NULL: one square is asked for */
    PdosWorldSquare *q;
    int one;                                /* stop behind the offsets, or behind the first square */
    int flat;                               /* the PC-98's terrain fill comes next */
    int tile;                               /* the terrain has a tile */
    int more;                               /* the PC-98's second part of the cities is still to come */
    int bare;                               /* no city record: the square's mark is left out */
    uint8_t *poked;                         /* the byte before_set changed, and what it was */
    uint8_t kept;
    int n;
} World;
enum { ONE_SQUARE = 1, ONE_LAYOUT = 2 };
static uint8_t *g_mem;

/* unit -1 of a civilization, read when no unit is found at a square: st->before, until the next square */
static void before_set(DosCpu *c, World *w, uint16_t seg, unsigned base, int civ)
{
    uint8_t *p = c->mem + dosc_lin(seg, (uint16_t)(base + 0x600u * (unsigned)(civ & 7) - SZ_UNIT + OF_UNIT_VIS));
    w->poked = p;
    w->kept = *p;
    *p = w->st->before[civ & 7];
}
static void before_back(World *w)
{
    if (w->poked != NULL) {
        *w->poked = w->kept;
        w->poked = NULL;
    }
}

/* the core's map page as the programs read it: the improvements' two nibbles (the second is never asked for here) and
 * the occupancy */
static int pixel(const PdosWorldState *st, int x, int y)
{
    if (x >= 160 && x < 160 + PDOS_WORLD_W && y >= 0 && y < PDOS_WORLD_H) {
        return st->occ[y][x - 160];
    }
    if (x >= 0 && x < PDOS_WORLD_W && y >= 100 && y < 100 + PDOS_WORLD_H) {
        return st->impr[y - 100][x];
    }
    return 0;
}

static int terrain(World *w, int x, int y)
{
    int t = x >= 0 && x < PDOS_WORLD_W && y >= 0 && y < PDOS_WORLD_H ? w->st->terrain[y][x] : -1;
    w->tile = t >= 0 && t <= 15;
    w->flat = 1;
    return t;
}

static int world_hook(DosCpu *c, int kind, uint32_t v)
{
    World *w = (World *)c->ctx;
    int a[8];
    unsigned i;
    if (kind == DOSC_PROBE) {
        switch (v & 0xFFFFu) {
        case 0x0310u:                       /* a square's place is known: it is drawn */
            w->n++;
            if (w->q != NULL) {
                w->q->drawn = 1u;
                w->q->sx = (int16_t)dosc_r16(c, c->ss, (uint16_t)(c->bp - 0x12u));
                w->q->sy = (int16_t)dosc_r16(c, c->ss, (uint16_t)(c->bp - 0x16u));
                w->q->tx = w->q->ty = -1;
            }
            break;
        case 0x01CBu:                       /* the city's number, -1: the core's check (1188:04A6) */
            if (c->ax == 0xFFFFu) {
                c->ip = 0x02AAu;
                return w->one;
            }
            break;
        case 0x01EFu:
        case 0x0266u:
            if (w->q != NULL) {
                w->q->mark = (v & 0xFFFFu) == 0x01EFu ? 1u : 2u;
            }
            break;
        case 0x017Au:                       /* the offsets are known */
            return w->one == ONE_LAYOUT;
        case 0x02AAu:                       /* the next column */
            before_back(w);
            return w->one;
        default:
            break;
        }
        return 0;
    }
    for (i = 0u; i < 8u; i++) {
        a[i] = own_arg(c, i);
    }
    switch (v) {
    case 0x00000BFAu:                       /* (port, x, y, w, h, colour) */
        if (w->dst != NULL) {
            pdos_fill_rect(w->dst, (int16_t)a[1], (int16_t)a[2], (int16_t)a[3], (int16_t)a[4], (uint16_t)a[5]);
        } else if (w->q != NULL) {
            w->q->colour = (uint8_t)a[5];
        }
        break;
    case 0x000007FBu:                       /* G#20 (port, x, y, w, h, port, x, y) */
        if (a[0] != H_PAGE2 || !w->tile) {
            break;
        }
        if (w->q != NULL) {
            w->q->tx = (int16_t)a[1];
            w->q->ty = (int16_t)a[2];
        }
        if (w->dst != NULL && w->page2 != NULL) {
            pdos_copy_rect(w->page2, (int16_t)a[1], (int16_t)a[2], (uint16_t)a[3], (uint16_t)a[4], w->dst, (int16_t)a[6],
                           (int16_t)a[7]);
        }
        break;
    case 0x1AEA134Au:
        c->ax = (uint16_t)terrain(w, a[0], a[1]);
        break;
    case 0x1AEA1326u:                       /* on the map, the city there, the occupancy, the column */
    case 0x1AEA1369u:
    case 0x1AEA1458u:
    case 0x1AEA14E0u:
    case 0x1AEA1585u:
    case 0x1DC400BAu:
    case 0x1E31119Bu:
        return own_sub(c, rc_lib, v);
    case 0x086625F8u:                       /* a pixel of the map page (page, x, y) */
        c->ax = (uint16_t)pixel(w->st, a[1], a[2]);
        break;
    case 0x1AEA17CFu:                       /* (x, y, v, page), a near call: no unit there, the map page put right */
        before_set(c, w, DS, 0x81D4u, pixel(w->st, a[0], a[1]));
        break;
    default:                                /* the pointer */
        break;
    }
    dosc_ret(c, kind, 0u);
    return 0;
}

static void world_fill(DosCpu *c, World *w, const PdosWorldState *st)
{
    unsigned i;
    memset(w, 0, sizeof *w);
    w->st = st;
    own_cpu(c, &g_mem, DS, 0, world_hook, w);
    own_w(c, 0x00AAu, H_PAGE0);
    own_w(c, 0x19D4u, H_PAGE1);
    own_w(c, 0x19E8u, H_PAGE2);
    own_w(c, 0xB278u, 1);                   /* no fade of the program's */
    own_w(c, 0x6434u, (int)SEG_VIS);
    own_w(c, 0xD7EEu, st->human & 7);
    own_w(c, 0xD806u, st->reveal);
    for (i = 0u; i < 8u; i++) {
        own_w(c, 0x1946u + 2u * i, st->colour[i]);
    }
    own_w(c, 0xDCECu + 2u * (unsigned)(st->human & 7), st->capital_x);
    own_put(c, CITIES, st->cities, sizeof st->cities);
    own_put(c, 0x81D4u, st->units, sizeof st->units);
    memcpy(c->mem + SEG_VIS * 16u + 0x0740u, st->vis, sizeof st->vis);
}

void pdos_world_layout(const PdosWorldState *st, int16_t *xoff, int16_t *yoff)
{
    DosCpu c;
    World w;
    world_fill(&c, &w, st);
    w.one = ONE_LAYOUT;
    own_fw(&c, -6, 0);
    own_fw(&c, -8, 0);
    (void)own_at(&c, rc_world, OWN_OVL, 0x0048u);    /* to O12:017A, its frame's words filled */
    *xoff = (int16_t)own_fr(&c, -6);
    *yoff = (int16_t)own_fr(&c, -8);
}

void pdos_world_square(const PdosWorldState *st, int16_t xoff, int16_t yoff, int x, int y, PdosWorldSquare *out)
{
    DosCpu c;
    World w;
    memset(out, 0, sizeof *out);
    if (x < 0 || x >= PDOS_WORLD_W || y < 0 || y >= PDOS_WORLD_H) {
        return;
    }
    world_fill(&c, &w, st);
    w.q = out;
    w.one = ONE_SQUARE;
    own_fw(&c, 6, 1);                           /* the argument */
    own_fw(&c, -0x1E, 1 << (st->human & 7));
    own_fw(&c, -6, xoff);
    own_fw(&c, -8, yoff);
    own_fw(&c, -0x0A, x);
    own_fw(&c, -0x10, y);
    (void)own_at(&c, rc_world, OWN_OVL, 0x02B6u);
    if (out->mark == 0u) {
        out->colour = 0u;
    }
}

int pdos_world_draw(const PdosWorldState *st, const PdosPort *page2, PdosPort *dst)
{
    DosCpu c;
    World w;
    world_fill(&c, &w, st);
    w.page2 = page2;
    w.dst = dst;
    dosc_push(&c, 1u);                          /* O12:0000(1), both callers' argument */
    dosc_enter(&c, OWN_OVL, 0x0000u, 1);
    (void)rc_world(&c);
    return w.n;
}

/* ---- OPT-GFX-PC98-05: OVL13 1000:0000 ---- */
static void cities98(DosCpu *c, const PdosWorldState *st, int from)
{
    uint8_t *d = own_ds(c, CITIES98);
    int n = 128 - from < CITIES98_N ? 128 - from : CITIES98_N;
    memset(d, 0xFF, CITIES98_N * SZ_CITY);      /* no owner */
    memcpy(d, st->cities + SZ_CITY * (size_t)from, SZ_CITY * (size_t)n);
}

static int world98_hook(DosCpu *c, int kind, uint32_t v)
{
    World *w = (World *)c->ctx;
    const PdosWorldState *st = w->st;
    int a[5];
    unsigned i;
    if (kind == DOSC_PROBE) {
        if ((v & 0xFFFFu) == 0x013Au) {         /* the cities are looked through: the core's others */
            if (w->more) {
                w->more = 0;
                cities98(c, st, CITIES98_N);
                c->ip = 0x00F4u;
            }
        } else if ((v & 0xFFFFu) == 0x01E9u) {
            before_back(w);
            w->n++;
        } else if ((v & 0xFFFFu) == 0x023Du && w->bare) {
            c->ip = 0x0377u;
        }
        return 0;
    }
    if (kind != DOSC_FAR) {
        return 0;
    }
    for (i = 0u; i < 5u; i++) {
        a[i] = own_arg(c, i);
    }
    switch (v) {
    case 0x1AC301A0u:                           /* the stack for a routine's locals */
        dosc_ret(c, kind, 0u);
        c->sp = (uint16_t)(c->sp - c->ax);
        return 0;
    case 0x032101AAu:                           /* (x, y, w, h, colour) */
        if (!w->flat || w->tile) {
            pdos_p98_fill(w->dst, a[0], a[1], a[2], a[3], (uint8_t)a[4]);
        }
        w->flat = 0;
        break;
    case 0x124309B8u:
        /* the program gives the far corner as the width and height; port choice: the frame those corners mean */
        pdos_p98_frame(w->dst, a[0], a[1], a[2] - a[0], a[3] - a[1], (uint8_t)a[4]);
        break;
    case 0x10161382u:
        c->ax = (uint16_t)terrain(w, a[0], a[1]);
        break;
    case 0x10161356u:                           /* on the map, the occupancy, the column */
    case 0x101613A4u:
    case 0x101614A0u:
    case 0x10161574u:
    case 0x1016162Cu:
    case 0x135612F8u:
        return own_sub(c, rc_lib98, v);
    case 0x00920259u:                           /* a pixel of the map page (x, y) */
        c->ax = (uint16_t)pixel(st, a[0], a[1]);
        break;
    case 0x00920296u:                           /* no unit there: the machine's byte before the civilization's units */
        before_set(c, w, UNITS98, 0x0CE0u, pixel(st, a[0], a[1]));
        break;
    case 0x12FF00DAu: {                         /* the first used city there, its record at the first place */
        unsigned k;
        for (k = 0u; k < 128u; k++) {
            const uint8_t *r = st->cities + SZ_CITY * k;
            if (r[6] != 0xFFu && r[4] == a[0] && r[5] == a[1]) {
                break;
            }
        }
        w->bare = k == 128u;                    /* the core's check, as above */
        if (k < 128u) {
            own_put(c, CITIES98, st->cities + SZ_CITY * k, SZ_CITY);
        }
        c->ax = 0u;
        break;
    }
    default:                                    /* the pointer, the key wait's palette */
        break;
    }
    dosc_ret(c, kind, 0u);
    return 0;
}

int pdos_world_draw98(const PdosWorldState *st, PdosPort *dst)
{
    DosCpu c;
    World w;
    unsigned i;
    memset(&w, 0, sizeof w);
    w.st = st;
    w.dst = dst;
    w.more = 1;
    own_cpu(&c, &g_mem, DS98, 0, world98_hook, &w);
    own_w(&c, 0x9DA6u, 1);                      /* no fade */
    own_w(&c, 0xBFB0u, st->human & 7);
    own_w(&c, 0xBFF8u, st->reveal);
    for (i = 0u; i < 8u; i++) {                 /* the colours are mapped already (the caller's) */
        own_w(&c, 0x1A2Au + 2u * i, (int)i);
        *own_ds(&c, 0x1AE2u + i) = st->colour[i];
    }
    own_w(&c, 0xC504u + 2u * (unsigned)(st->human & 7), st->capital_x);
    cities98(&c, st, 0);
    own_put(&c, 0x8BF6u, st->vis, sizeof st->vis);
    memcpy(c.mem + UNITS98 * 16u + 0x0CE0u, st->units, sizeof st->units);
    dosc_push(&c, 1u);
    dosc_enter(&c, OWN_OVL98, 0x0000u, 1);
    (void)rc_world98(&c);
    return w.n;
}

/* ---- the palace, the icons ---------------------------------------------------------------------------------------- */
typedef struct Palace {
    PdosPort *p;
} Palace;

static int palace_hook(DosCpu *c, int kind, uint32_t v)
{
    Palace *q = (Palace *)c->ctx;
    if (kind == DOSC_FAR && v == 0x0182000Au) {             /* (x0, y0, x1, y1, colour) */
        pdos_line(q->p, own_arg(c, 0u), own_arg(c, 1u), own_arg(c, 2u), own_arg(c, 3u), (uint16_t)own_arg(c, 4u));
    } else if (kind == DOSC_FAR && v == 0x0000084Du) {      /* G#32 (port, x, y, handle): by provenance */
        (void)pdos_prov_draw(q->p, own_arg(c, 1u), own_arg(c, 2u), (uint16_t)own_arg(c, 3u));
    }
    dosc_ret(c, kind, 0u);
    return 0;
}

int pdos_world_palace(PdosPort *p, int16_t x, int16_t y, const uint16_t h[9])
{
    DosCpu c;
    Palace q;
    int i, n = 0;
    q.p = p;
    own_cpu(&c, &g_mem, DS, 0, palace_hook, &q);
    dosc_push(&c, (uint16_t)y);                             /* (civ, size, x, y): the ground line */
    dosc_push(&c, (uint16_t)x);
    dosc_push(&c, 0u);
    dosc_push(&c, 0u);
    dosc_enter(&c, 0x0238u, 0x14A3u, 1);
    (void)rc_lib(&c);
    for (i = 0; i < 9; i++) {                               /* slot i, its shape the core's */
        if (h[i] != 0u) {
            own_cpu(&c, &g_mem, DS, 0, palace_hook, &q);
            own_fw(&c, 0x0A, x);
            own_fw(&c, 0x0C, y);
            own_fw(&c, -8, i);
            own_w(&c, 0xD21Cu, h[i]);                       /* the shapes' table, entry 0 */
            (void)own_at(&c, rc_lib, 0x0238u, 0x16B6u);
            n++;
        }
    }
    return n;
}

typedef struct Icon {
    int j, k, x;
} Icon;

static int icon_hook(DosCpu *c, int kind, uint32_t v)
{
    Icon *q = (Icon *)c->ctx;
    if (v == 0x1DC4007Cu) {
        return own_sub(c, rc_lib, v);
    }
    if (kind == DOSC_PROBE) {                               /* O3:0BFA: the city has another wonder */
        return q->k++ > q->j;
    }
    if (v == 0x0D127045u && q->k == q->j + 1) {             /* (icon, x, y) */
        q->x = own_arg(c, 1u);
    }
    dosc_ret(c, kind, 0u);
    return 0;
}

int16_t pdos_world_top5_icon_x(int size, int j)
{
    DosCpu c;
    Icon q;
    unsigned i;
    q.j = j;
    q.k = 0;
    q.x = -1;
    own_cpu(&c, &g_mem, DS, 0, icon_hook, &q);
    *own_ds(&c, CITIES + 7u) = (uint8_t)size;               /* city 0, and every wonder in it */
    for (i = 0u; i < 22u; i++) {
        own_w(&c, 0x6EA8u + 2u * i, 0);
    }
    own_fw(&c, -0x12, 0);
    c.si = 0u;
    if (j >= 0) {
        (void)own_at(&c, rc_icons, OWN_OVL, 0x0BA5u);
    }
    return (int16_t)q.x;
}

static int score_hook(DosCpu *c, int kind, uint32_t v)
{
    if (v == 0x0D127045u) {                                 /* (icon, x, y) */
        *(int *)c->ctx = own_arg(c, 2u);
    }
    dosc_ret(c, kind, 0u);
    return 0;
}

int16_t pdos_world_score_icon_y(int16_t core_y, int16_t spacing)
{
    DosCpu c;
    int y = 0;
    int o = -2;                                             /* the core's: 1040:1513, 152E and 1545 by its row spacing */
    if (spacing <= 10) {
        o += 2;
        if (spacing <= 8) {
            o += 1;
        }
    }
    own_cpu(&c, &g_mem, DS, 0, score_hook, &y);
    own_w(&c, 0xB2BCu, core_y - o - 0x12);                  /* the line of the citizens, 12h above the core's first */
    (void)own_at(&c, rc_score, OWN_OVL, 0x0EF9u);           /* DOS's first line, then an icon on it */
    (void)own_at(&c, rc_score, OWN_OVL, 0x0F80u);
    return (int16_t)y;
}
