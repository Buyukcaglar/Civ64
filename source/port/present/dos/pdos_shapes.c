/*
 * pdos_shapes.c - the DOS start-up shape cut O5:1455 (pdos_shapes.h; design ext-d1-draft-E.md E.9).
 *
 * The rectangles are immediates of O5:1455's loops (FORMATS 6.2), kept here as constants with their
 * DOS addresses (the user's decision D6; ext-d1-decisions E.18-5); gen/dos/registry.py check ties
 * each row of g_cuts to its O5 range in the listing (E.13.4) and requires one row per line.  The
 * civilisation colours are the registered tables DGROUP:1946/1956.  The 256-colour path with
 * DGROUP:1A3E taken as 0 (E.9.1): terrain rows 0..5 get all 16 variants; the EGA path (OPT-GFX-EGA-04) as a second
 * table and a second set, cut from the pages the EGA driver leaves (pdos_shapes_ega_pages).  Every grab succeeds (the
 * arena-full case of G#2 is not modelled, E.9.1).  G#2 keeps a row without its leading and trailing
 * zeros and draws inner zeros transparent, so a full w x h array with 0 transparent draws the same.
 */
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "host.h"
#include "pdos_ega.h"
#include "pdos_shapes.h"

#define PAGE_W 320
#define PAGE_H 200
#define CIVS 8u
#define UNIT_CIV_STRIDE 32u           /* D54E + 2(32c + j) */

/* the unit recolouring O5:1A14..1ADB (E.9.4) */
#define PDOS_UNIT_SRC_Y 160u          /* G#20 O5:1A14..1A32: page 1 (0, 160, 320x32) ... */
#define PDOS_UNIT_DST_Y 128u          /* ... to page 1 (0, 128) */
#define PDOS_UNIT_ROWS 32u
#define PDOS_UNIT_W 320u
#define PDOS_UNIT_MAIN_KEY 10u        /* G#3 O5:1A98..1AB8: 10 to the main colour */
#define PDOS_UNIT_SECOND_KEY 2u       /* G#3 O5:1AC0..1ADB: 2 to the secondary colour */
/* O5:1A3F..1A61: main colour 15 recolours 15 to 11; O5:1A6E..1A90: main colour 7 recolours 7 to 3 */

static const uint16_t g_family_count[PDOS_SH_COUNT] = {3, 192, 32, 4, 8, 8, 1, 32, 60, 4, 320, 9,
                                                       1, 1, 1};
static const uint16_t g_family_base[PDOS_SH_COUNT] = {0, 3, 195, 227, 231, 239, 247, 248, 280,
                                                      340, 344, 664, 673, 674, 675};

/* E.9.3 in DOS order: family, source, kind, first, step, rstep, count, per_row, x0, y0, cx, ry, w, h,
 * DOS range (O5, or R:01A8 for TORCH), store displacement.  Row T runs first (R:01A8:0102 precedes
 * R:01A8:0810, and row 15 copies it). */
static const PdosCut g_cuts[] = {
    {PDOS_SH_TORCH, PDOS_SRC_TORCH, PDOS_CUT_WHOLE, 0, 1, 0, 1, 1, 0, 0, 0, 0, 13, 14, 0x0102, 0x0116, 0x6E92}, /* T */
    {PDOS_SH_REPORT, PDOS_SRC_SP299, PDOS_CUT_CUT, 0, 1, 0, 3, 3, 160, 142, 42, 0, 41, 58, 0x14AC, 0x14E3, 0xDF62}, /* 1 */
    {PDOS_SH_TERRAIN, PDOS_SRC_TER257, PDOS_CUT_CUT, 0, 1, 16, 96, 16, 0, 0, 16, 16, 16, 16, 0x14FF, 0x1577, 0xB886}, /* 2 */
    {PDOS_SH_TERRAIN, PDOS_SRC_TER257, PDOS_CUT_CUT, 96, 1, 16, 4, 1, 0, 96, 16, 16, 16, 16, 0x14FF, 0x1577, 0xB886}, /* 3 */
    {PDOS_SH_TERRAIN, PDOS_SRC_TER257, PDOS_CUT_COPY_PREV, 97, 1, 16, 60, 15, 0, 0, 0, 0, 0, 0, 0x1506, 0x1518, 0xB886}, /* 4 */
    {PDOS_SH_COAST, PDOS_SRC_TER257, PDOS_CUT_CUT, 0, 4, 0, 8, 8, 0, 176, 16, 0, 8, 8, 0x1579, 0x15F7, 0xD294}, /* 5 k 0 */
    {PDOS_SH_COAST, PDOS_SRC_TER257, PDOS_CUT_CUT, 1, 4, 0, 8, 8, 8, 176, 16, 0, 8, 8, 0x1579, 0x15F7, 0xD294}, /* 5 k 1 */
    {PDOS_SH_COAST, PDOS_SRC_TER257, PDOS_CUT_CUT, 2, 4, 0, 8, 8, 8, 184, 16, 0, 8, 8, 0x1579, 0x15F7, 0xD294}, /* 5 k 2 */
    {PDOS_SH_COAST, PDOS_SRC_TER257, PDOS_CUT_CUT, 3, 4, 0, 8, 8, 0, 184, 16, 0, 8, 8, 0x1579, 0x15F7, 0xD294}, /* 5 k 3 */
    {PDOS_SH_MOUTH, PDOS_SRC_TER257, PDOS_CUT_CUT, 0, 1, 0, 4, 4, 128, 176, 16, 0, 16, 16, 0x15F9, 0x1635, 0xD2D4}, /* 6 */
    {PDOS_SH_ROAD, PDOS_SRC_SP257, PDOS_CUT_CUT, 0, 1, 0, 8, 8, 0, 48, 16, 0, 16, 16, 0x16F5, 0x1745, 0xB27A}, /* 7 */
    {PDOS_SH_RAIL, PDOS_SRC_SP257, PDOS_CUT_CUT, 0, 1, 0, 8, 8, 128, 96, 16, 0, 16, 16, 0x16F5, 0x1745, 0xB29A}, /* 8 */
    {PDOS_SH_CITYTILE, PDOS_SRC_SP257, PDOS_CUT_CUT, 0, 1, 0, 1, 1, 48, 32, 0, 0, 16, 16, 0x1747, 0x1760, 0xB2BA}, /* 9 */
    {PDOS_SH_RIVER, PDOS_SRC_SP257, PDOS_CUT_CUT, 1, 1, 0, 15, 15, 16, 64, 16, 0, 16, 16, 0x1763, 0x17AF, 0x6DFE}, /* 10 */
    {PDOS_SH_RIVER, PDOS_SRC_SP257, PDOS_CUT_CUT, 17, 1, 0, 15, 15, 16, 80, 16, 0, 16, 16, 0x1763, 0x17AF, 0x6E1E}, /* 11 */
    {PDOS_SH_PALACE, PDOS_SRC_SP257, PDOS_CUT_CUT, 0, 1, 20, 60, 20, 160, 0, 7, 16, 7, 15, 0x17B1, 0x1824, 0xD21C}, /* 12 */
    {PDOS_SH_EDGE, PDOS_SRC_SP257, PDOS_CUT_CUT, 0, 1, 0, 4, 4, 80, 128, 16, 0, 16, 16, 0x1826, 0x185B, 0x7EEC}, /* 13 */
    {PDOS_SH_ICON, PDOS_SRC_SP257, PDOS_CUT_CUT, 0, 1, 0, 7, 7, 0, 32, 16, 0, 16, 16, 0x185D, 0x188F, 0xD4CE}, /* 14 */
    {PDOS_SH_ICON, PDOS_SH_TORCH, PDOS_CUT_COPY, 7, 1, 0, 1, 1, 0, 0, 0, 0, 0, 0, 0x1891, 0x1894, 0xD4DC}, /* 15 */
    {PDOS_SH_ICON, PDOS_SRC_SP257, PDOS_CUT_CUT, 8, 1, 4, 8, 4, 129, 33, 8, 8, 7, 7, 0x1897, 0x18D7, 0xD4DE}, /* 16 */
    {PDOS_SH_CITIZEN, PDOS_SRC_SP257, PDOS_CUT_CUT, 0, 1, 0, 9, 9, 0, 128, 8, 0, 8, 16, 0x18D9, 0x190E, 0x6E96}, /* 17 */
    {PDOS_SH_ICON, PDOS_SRC_SP257, PDOS_CUT_CUT, 16, 1, 0, 16, 16, 1, 113, 16, 0, 15, 15, 0x1910, 0x1943, 0xD4EE}, /* 18 */
    {PDOS_SH_ICON, PDOS_SRC_SP257, PDOS_CUT_CUT, 32, 1, 0, 8, 8, 1, 97, 16, 0, 15, 15, 0x1945, 0x1978, 0xD50E}, /* 19 */
    {PDOS_SH_GRASS, PDOS_SRC_SP257, PDOS_CUT_CUT, 0, 1, 0, 1, 1, 153, 41, 0, 0, 7, 7, 0x197A, 0x1993, 0xB880}, /* 20 */
    {PDOS_SH_NEWS, PDOS_SRC_SP257, PDOS_CUT_CUT, 0, 1, 0, 1, 1, 176, 128, 0, 0, 20, 9, 0x1996, 0x19B2, 0xDF0C}, /* 21 */
    {PDOS_SH_ICON, PDOS_SRC_SP257, PDOS_CUT_UNITS, 64, 1, 20, 28, 20, 1, 129, 16, 16, 15, 15, 0x19B5, 0x1A06, 0xD54E}, /* 22 */
};

/* O5:1667..16B1, the EGA path's terrain (SPRITES 5): T[i][0] and T[i][1] cut from page 3 at (16i, 0) and (16i, 16),
 * i 0..11; the same fields as g_cuts */
static const PdosCut g_cuts_ega[] = {
    {PDOS_SH_TERRAIN, PDOS_SRC_SPRITES, PDOS_CUT_CUT, 0, 16, 0, 12, 12, 0, 0, 16, 0, 16, 16, 0x1667, 0x16B1, 0xB886}, /* E1 */
    {PDOS_SH_TERRAIN, PDOS_SRC_SPRITES, PDOS_CUT_CUT, 1, 16, 0, 12, 12, 0, 16, 16, 0, 16, 16, 0x1667, 0x16B1, 0xB888}, /* E2 */
};

#define NCUTS ((uint32_t)(sizeof g_cuts / sizeof g_cuts[0]))
#define NCUTS_EGA ((uint32_t)(sizeof g_cuts_ega / sizeof g_cuts_ega[0]))
#define SET_VGA 0
#define SET_EGA 1

static PdosShapeStore g_store[2];               /* SET_VGA, SET_EGA */
static int g_open[2];
static const PdosShapeStore *g_p98;            /* OPT-GFX-PC98-04: the PC-98 driver's set (pdos_shapes98.c) */
static PdosCut g_ega_table[NCUTS + NCUTS_EGA];
static uint32_t g_ega_rows;
static uint32_t g_gen;                          /* MODERN-44: pdos_shapes_gen (pdos_shapes.h) */

uint32_t pdos_shapes_gen(void)
{
    return g_gen;
}

const PdosCut *pdos_shapes_table(uint32_t *count)
{
    *count = NCUTS;
    return g_cuts;
}

const PdosCut *pdos_shapes_table_ega(uint32_t *count)
{
    if (g_ega_rows == 0u) {
        uint32_t r;
        uint32_t n = 0u;
        int placed = 0;
        for (r = 0u; r < NCUTS; r++) {
            const PdosCut *c = &g_cuts[r];
            int page = c->kind != PDOS_CUT_COPY;      /* a PDOS_CUT_COPY row names a family, not a page */
            if (page && c->source == PDOS_SRC_TER257) {
                if (!placed) {                         /* step 6 (O5:14E5 jumps to O5:1637) */
                    memcpy(g_ega_table + n, g_cuts_ega, sizeof g_cuts_ega);
                    n += NCUTS_EGA;
                    placed = 1;
                }
                continue;
            }
            g_ega_table[n] = *c;
            if (page && c->source == PDOS_SRC_SP257) {
                g_ega_table[n].source = PDOS_SRC_SPRITES;   /* step 8 cuts page 1, SPRITES.PIC's copy (O5:165F) */
            }
            n++;
        }
        g_ega_rows = n;
    }
    *count = g_ega_rows;
    return g_ega_table;
}

static void replace(uint8_t *page, uint8_t from, uint8_t to)
{
    uint32_t i;
    uint8_t *p = page + PDOS_UNIT_DST_Y * PDOS_UNIT_W;
    for (i = 0u; i < PDOS_UNIT_ROWS * PDOS_UNIT_W; i++) {
        if (p[i] == from) {
            p[i] = to;
        }
    }
}

void pdos_shapes_unit_recolour(uint8_t *page, uint16_t main_colour, uint16_t second_colour)
{
    memcpy(page + PDOS_UNIT_DST_Y * PDOS_UNIT_W, page + PDOS_UNIT_SRC_Y * PDOS_UNIT_W,
           PDOS_UNIT_ROWS * PDOS_UNIT_W);
    if (main_colour == 15u) {                  /* cmp word ptr [bx + 1946h], 0Fh */
        replace(page, 15u, 11u);
    }
    if (main_colour == 7u) {
        replace(page, 7u, 3u);
    }
    replace(page, (uint8_t)PDOS_UNIT_MAIN_KEY, (uint8_t)(main_colour & 0xFFu));
    replace(page, (uint8_t)PDOS_UNIT_SECOND_KEY, (uint8_t)(second_colour & 0xFFu));
}

/* the index and rectangle of entry e of row c (civ: the unit copy) */
static uint32_t entry_index(const PdosCut *c, uint32_t e, uint32_t civ)
{
    uint32_t col = e % c->per_row, row = e / c->per_row;
    return (uint32_t)c->first + (uint32_t)c->step * col + (uint32_t)c->rstep * row + UNIT_CIV_STRIDE * civ;
}

static void entry_rect(const PdosCut *c, uint32_t e, int32_t *x, int32_t *y)
{
    int32_t col = (int32_t)(e % c->per_row), row = (int32_t)(e / c->per_row);
    *x = (int32_t)c->x0 + (int32_t)c->cx * col;
    *y = (int32_t)c->y0 + (int32_t)c->ry * row;
}

static int is_page(const PdosPic *p)
{
    return p != NULL && p->px != NULL && p->w == PAGE_W && p->h == PAGE_H && !p->x1;
}

/* the checks of E.9.6 before anything is allocated; the counts of shapes and pixels */
static int validate(const PdosCut *cuts, uint32_t ncuts, const PdosPic *const src[PDOS_SRC_COUNT],
                    uint32_t *nshapes, uint32_t *bytes, uint32_t *bad_row)
{
    uint32_t r;
    *nshapes = 0u;
    *bytes = 0u;
    for (r = 0u; r < ncuts; r++) {
        const PdosCut *c = &cuts[r];
        uint32_t civs = c->kind == PDOS_CUT_UNITS ? CIVS : 1u, e, k;
        *bad_row = r;
        if (c->family >= PDOS_SH_COUNT || c->per_row == 0u || c->count == 0u || c->count > 1024u) {
            return PDOS_D_SHAPE;
        }
        for (k = 0u; k < civs; k++) {
            for (e = 0u; e < c->count; e++) {
                if (entry_index(c, e, k) >= g_family_count[c->family]) {
                    return PDOS_D_SHAPE;
                }
            }
        }
        switch (c->kind) {
        case PDOS_CUT_CUT:
        case PDOS_CUT_UNITS:
            if (c->source >= PDOS_SRC_TORCH || !is_page(src[c->source]) || c->w < 1 || c->h < 1) {
                return PDOS_D_SHAPE;
            }
            for (e = 0u; e < c->count; e++) {
                int32_t x, y;
                entry_rect(c, e, &x, &y);
                if (x < 0 || y < 0 || x + c->w > PAGE_W || y + c->h > PAGE_H) {
                    return PDOS_D_SHAPE;
                }
            }
            *nshapes += civs * c->count;
            *bytes += civs * c->count * (uint32_t)c->w * (uint32_t)c->h;
            break;
        case PDOS_CUT_WHOLE: {
            const PdosPic *p = c->source < PDOS_SRC_COUNT ? src[c->source] : NULL;
            if (p == NULL || p->px == NULL || p->w != (uint16_t)c->w || p->h != (uint16_t)c->h ||
                c->count != 1u) {
                return PDOS_D_SHAPE;
            }
            *nshapes += 1u;
            *bytes += (uint32_t)p->w * p->h;
            break;
        }
        case PDOS_CUT_COPY_PREV:
            if (c->first == 0u) {
                return PDOS_D_SHAPE;
            }
            break;
        case PDOS_CUT_COPY:
            if (c->source >= PDOS_SH_COUNT || c->x0 < 0 || (uint32_t)c->x0 >= g_family_count[c->source]) {
                return PDOS_D_SHAPE;
            }
            break;
        default:
            return PDOS_D_SHAPE;
        }
    }
    return PDOS_D_OK;
}

void pdos_shapes_free(PdosShapeStore *s)
{
    g_gen++;                                   /* MODERN-44 */
    host_free(s->shapes);
    host_free(s->pixels);
    memset(s, 0, sizeof *s);
}

int pdos_shapes_build(PdosShapeStore *out, const PdosCut *cuts, uint32_t ncuts,
                      const PdosPic *const src[PDOS_SRC_COUNT], const uint16_t main_colour[8],
                      const uint16_t second_colour[8], uint32_t *bad_row)
{
    uint32_t nshapes, bytes, r, k = 0u, at = 0u;
    int cur = -1;
    uint8_t *page;
    int result;
    g_gen++;                                   /* MODERN-44 */
    memset(out, 0, sizeof *out);
    result = validate(cuts, ncuts, src, &nshapes, &bytes, bad_row);
    if (result != PDOS_D_OK) {
        return result;
    }
    out->shapes = (PdosShape *)host_alloc((size_t)(nshapes != 0u ? nshapes : 1u) * sizeof(PdosShape));
    out->pixels = (uint8_t *)host_alloc(bytes != 0u ? bytes : 1u);
    page = (uint8_t *)host_alloc((size_t)PAGE_W * PAGE_H);
    for (r = 0u; r < ncuts && result == PDOS_D_OK; r++) {
        const PdosCut *c = &cuts[r];
        uint32_t civs = c->kind == PDOS_CUT_UNITS ? CIVS : 1u, civ, e;
        const PdosShape **fam = &out->entry[g_family_base[c->family]];
        *bad_row = r;
        if ((c->kind == PDOS_CUT_CUT || c->kind == PDOS_CUT_UNITS) && cur != (int)c->source) {
            memcpy(page, src[c->source]->px, (size_t)PAGE_W * PAGE_H);   /* R:1FA1:0254 at (0, 0) */
            cur = (int)c->source;
        }
        for (civ = 0u; civ < civs && result == PDOS_D_OK; civ++) {
            if (c->kind == PDOS_CUT_UNITS) {
                pdos_shapes_unit_recolour(page, main_colour[civ], second_colour[civ]);
            }
            for (e = 0u; e < c->count; e++) {
                uint32_t idx = entry_index(c, e, civ);
                uint32_t slot = g_family_base[c->family] + idx;
                if (fam[idx] != NULL) {
                    result = PDOS_D_SHAPE;                 /* an entry filled twice */
                    break;
                }
                if (c->kind == PDOS_CUT_COPY_PREV) {
                    fam[idx] = fam[idx - 1u];
                    out->owner[slot] = out->owner[slot - 1u];
                } else if (c->kind == PDOS_CUT_COPY) {
                    uint32_t from = g_family_base[c->source] + (uint32_t)c->x0;
                    fam[idx] = out->entry[from];
                    out->owner[slot] = out->owner[from];
                } else {
                    PdosShape *s = &out->shapes[k++];
                    out->owner[slot] = (uint16_t)slot;
                    if (c->kind == PDOS_CUT_WHOLE) {
                        const PdosPic *p = src[c->source];
                        s->w = p->w;
                        s->h = p->h;
                        memcpy(out->pixels + at, p->px, (size_t)p->w * p->h);
                    } else {
                        int32_t x, y, row;
                        entry_rect(c, e, &x, &y);
                        s->w = (uint16_t)c->w;
                        s->h = (uint16_t)c->h;
                        for (row = 0; row < c->h; row++) {         /* G#2(1, x, y, w, h) */
                            memcpy(out->pixels + at + (uint32_t)row * (uint32_t)c->w,
                                   page + (uint32_t)(y + row) * PAGE_W + (uint32_t)x, (size_t)c->w);
                        }
                    }
                    s->px = out->pixels + at;
                    at += (uint32_t)s->w * s->h;
                    fam[idx] = s;
                }
                if (fam[idx] == NULL) {
                    result = PDOS_D_SHAPE;                 /* a copy of an empty entry */
                    break;
                }
            }
        }
    }
    host_free(page);                           /* the work buffer is freed after the cut (E.9.6) */
    if (result != PDOS_D_OK) {
        pdos_shapes_free(out);
        return result;
    }
    out->nshapes = k;
    out->pixel_bytes = at;
    for (r = 0u; r < PDOS_SHAPE_ENTRIES; r++) {
        out->filled += out->entry[r] != NULL ? 1u : 0u;
    }
    return PDOS_D_OK;
}

static int fits(const PdosPic *p)
{
    return p != NULL && p->px != NULL && p->w == PAGE_W && p->h == PAGE_H;
}

int pdos_shapes_ega_pages(const PdosPic *sp299, const PdosPic *sprites, uint8_t *page1, uint8_t *page3)
{
    int32_t x;
    int32_t y;
    if (!fits(sp299) || !fits(sprites)) {
        return 0;
    }
    for (y = 0; y < PAGE_H; y++) {
        for (x = 0; x < PAGE_W; x++) {
            size_t i = (size_t)y * PAGE_W + (size_t)x;
            page1[i] = pdos_ega_pic_px(sp299, sp299->px[i], x, y);
            page3[i] = pdos_ega_pic_px(sprites, sprites->px[i], x, y);
        }
    }
    return 1;
}

static void close_set(int k)
{
    if (g_open[k]) {
        pdos_shapes_free(&g_store[k]);
    }
    g_open[k] = 0;
}

int pdos_shapes_open(const PdosPic *const src[PDOS_SRC_COUNT], const uint16_t main_colour[8],
                     const uint16_t second_colour[8], uint32_t *bad_row)
{
    int r;
    close_set(SET_VGA);
    r = pdos_shapes_build(&g_store[SET_VGA], g_cuts, NCUTS, src, main_colour, second_colour, bad_row);
    g_open[SET_VGA] = r == PDOS_D_OK;
    return r;
}

/* the first row of table t that cuts from page `source`; 0 when none */
static uint32_t first_row(const PdosCut *t, uint32_t n, int source)
{
    uint32_t r;
    for (r = 0u; r < n; r++) {
        if (t[r].kind != PDOS_CUT_COPY && t[r].source == (uint8_t)source) {
            return r;
        }
    }
    return 0u;
}

int pdos_shapes_open_ega(const PdosPic *const src[PDOS_SRC_COUNT], const uint16_t main_colour[8],
                         const uint16_t second_colour[8], uint32_t *bad_row)
{
    const PdosPic *pages[PDOS_SRC_COUNT];
    PdosPic page1;
    PdosPic page3;
    uint32_t n;
    const PdosCut *t = pdos_shapes_table_ega(&n);
    uint8_t *b1;
    uint8_t *b3;
    int r;
    int i;
    close_set(SET_EGA);
    if (!fits(src[PDOS_SRC_SP299]) || !fits(src[PDOS_SRC_SPRITES])) {
        *bad_row = first_row(t, n, fits(src[PDOS_SRC_SP299]) ? PDOS_SRC_SPRITES : PDOS_SRC_SP299);
        return PDOS_D_SHAPE;
    }
    b1 = (uint8_t *)host_alloc((size_t)PAGE_W * PAGE_H);
    b3 = (uint8_t *)host_alloc((size_t)PAGE_W * PAGE_H);
    (void)pdos_shapes_ega_pages(src[PDOS_SRC_SP299], src[PDOS_SRC_SPRITES], b1, b3);
    memset(&page1, 0, sizeof page1);
    page1.w = PAGE_W;
    page1.h = PAGE_H;
    page1.px = b1;
    page3 = page1;
    page3.px = b3;
    for (i = 0; i < PDOS_SRC_COUNT; i++) {
        pages[i] = src[i];
    }
    pages[PDOS_SRC_SP299] = &page1;
    pages[PDOS_SRC_SPRITES] = &page3;
    r = pdos_shapes_build(&g_store[SET_EGA], t, n, pages, main_colour, second_colour, bad_row);
    host_free(b1);                             /* the shapes hold copies */
    host_free(b3);
    g_open[SET_EGA] = r == PDOS_D_OK;
    return r;
}

void pdos_shapes_close(void)
{
    close_set(SET_VGA);
    close_set(SET_EGA);
}

const PdosShapeStore *pdos_shapes_store(void)
{
    return g_open[SET_VGA] ? &g_store[SET_VGA] : NULL;
}

void pdos_shapes_use_p98(const PdosShapeStore *s)
{
    g_gen++;                                   /* MODERN-44 */
    g_p98 = s;
}

const PdosShapeStore *pdos_shapes_store_ega(void)
{
    return g_open[SET_EGA] ? &g_store[SET_EGA] : NULL;
}

int pdos_shape_count(int family)
{
    return family >= 0 && family < PDOS_SH_COUNT ? (int)g_family_count[family] : 0;
}

const PdosShape *pdos_shape(int family, int index)
{
    const PdosShape *s;
    int k;
    if (family < 0 || family >= PDOS_SH_COUNT || index < 0 || index >= (int)g_family_count[family]) {
        pdos_diag_note(PDOS_DIAG_SHAPE_RANGE);
        return NULL;
    }
    k = pdos_ega_active() ? SET_EGA : SET_VGA;    /* DGROUP:D762: the set O5:1455 cut on the program's driver */
    if (k == SET_EGA && g_p98 != NULL) {
        s = g_p98->entry[g_family_base[family] + (uint32_t)index];
        if (s != NULL) {
            return s;                              /* OPT-GFX-PC98-04: the PC-98 program's sprite */
        }
    }
    if (!g_open[k]) {
        pdos_diag_note(PDOS_DIAG_CLOSED);
        return NULL;
    }
    s = g_store[k].entry[g_family_base[family] + (uint32_t)index];
    if (s == NULL) {
        pdos_diag_note(PDOS_DIAG_SHAPE_UNCUT);
    }
    return s;
}
