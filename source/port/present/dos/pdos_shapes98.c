/*
 * pdos_shapes98.c - the PC-98 driver's shape set (pdos_shapes98.h; docs/pc98-graphics-record.md 4.5).
 *
 * The rows are OVL07 1000:18C0..21C8's loads: one running sprite index per file (DI, [BP-6]), restarted at each
 * file's open (root 2A1B:037C), sprite i read at 2A1B:0392.  A row of `period` 4 is a terrain row of four sprites
 * whose entries 4..15 are copies of entry m & 3 (the loops T[4..15] = T[i & 3]).  CITYTILE (D:9DE8) and GRASS
 * (D:A3B2) are copies of icons 3 and 15 (1EB9..1EC4); RIVER's entries 16..31 (D:7EF4) a copy of 0..15 (1CB9..1CD1).
 */
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "host.h"
#include "pdos_common.h"
#include "pdos_p98.h"
#include "pdos_p98st.h"
#include "pdos_shapes98.h"

/* DGROUP:357C, 3586, 3590, 359A */
static const char *const g_file[PDOS_SPC98_FILES] = {"BASE1.SPC", "BASE2.SPC", "ARMY1.SPC", "ARMY2.SPC"};

#define B1 PDOS_SPC98_BASE1
#define B2 PDOS_SPC98_BASE2
#define A1 PDOS_SPC98_ARMY1
#define A2 PDOS_SPC98_ARMY2

static const PdosShapeRow98 g_rows[] = {
    /* BASE1.SPC: F:3FE8 + 32t + 2m, DOS B886[16t + m] (reader root 2016:07F1, DOS R:1AEA:0910) */
    {PDOS_SH_TERRAIN, 0, 16, B1, 0, 16, 0x190E},      /* Desert */
    {PDOS_SH_TERRAIN, 16, 16, B1, 16, 4, 0x1942},     /* Plains */
    {PDOS_SH_TERRAIN, 32, 16, B1, 20, 4, 0x19AC},     /* Grassland */
    {PDOS_SH_TERRAIN, 48, 16, B1, 24, 16, 0x1A16},    /* Forest */
    {PDOS_SH_TERRAIN, 64, 16, B1, 40, 16, 0x1A4A},    /* Hills */
    {PDOS_SH_TERRAIN, 80, 16, B1, 56, 16, 0x1A7E},    /* Mountains */
    {PDOS_SH_TERRAIN, 96, 16, B1, 72, 4, 0x1AB2},     /* Tundra */
    {PDOS_SH_TERRAIN, 112, 16, B1, 76, 4, 0x1B1C},    /* Arctic */
    {PDOS_SH_TERRAIN, 128, 16, B1, 80, 4, 0x1B86},    /* Swamp */
    {PDOS_SH_TERRAIN, 144, 16, B1, 84, 16, 0x1BF0},   /* Jungle */
    /* BASE2.SPC */
    {PDOS_SH_COAST, 0, 32, B2, 0, 32, 0x1C4D},        /* D:BC7A, DOS D294 */
    {PDOS_SH_MOUTH, 0, 4, B2, 32, 4, 0x1C80},         /* D:BCBA, DOS D2D4 */
    {PDOS_SH_RIVER, 0, 16, B2, 36, 16, 0x1CA9},       /* D:7ED4, DOS 6DFE; entry 0 the land base (2016:06C0) */
    {PDOS_SH_RIVER, 16, 16, B2, 36, 16, 0x1CC7},      /* D:7EF4, the copy */
    {PDOS_SH_ROAD, 0, 8, B2, 52, 8, 0x1CEC},          /* D:9DA8, DOS B27A */
    {PDOS_SH_RAIL, 0, 8, B2, 60, 8, 0x1D15},          /* D:9DC8, DOS B29A */
    {PDOS_SH_PALACE, 0, 20, B2, 68, 20, 0x1D3E},      /* D:BC02, DOS D21C */
    {PDOS_SH_PALACE, 20, 20, B2, 88, 20, 0x1D67},     /* D:BC2A */
    {PDOS_SH_PALACE, 40, 20, B2, 108, 20, 0x1D90},    /* D:BC52 */
    {PDOS_SH_EDGE, 0, 4, B2, 128, 4, 0x1DB9},         /* D:8A42, DOS 7EEC */
    {PDOS_SH_ICON, 8, 8, B2, 132, 8, 0x1DE8},         /* F:58EC, DOS D4CE[8] (reader root 22FF:00AE, DOS R:1DC4:009A) */
    {PDOS_SH_ICON, 16, 16, B2, 140, 16, 0x1E1C},      /* F:58FC */
    {PDOS_SH_CITIZEN, 0, 9, B2, 156, 9, 0x1E4D},      /* D:7F6C, DOS 6E96 */
    {PDOS_SH_NEWS, 0, 1, B2, 165, 1, 0x1E6B},         /* D:C724, DOS DF0C */
    {PDOS_SH_ICON, 0, 7, B2, 166, 7, 0x1E95},         /* F:58DC */
    {PDOS_SH_CITYTILE, 0, 1, B2, 169, 1, 0x1EB9},     /* D:9DE8 := F:58E2, icon 3; DOS B2BA */
    {PDOS_SH_GRASS, 0, 1, B2, 139, 1, 0x1EC0},        /* D:A3B2 := F:58FA, icon 15; DOS B880 */
    {PDOS_SH_ICON, 32, 8, B2, 173, 8, 0x1EE1},        /* F:591C */
    /* the units, icon 64 + 32c + j (F:595C + 2(32c + j)); each civilization its own sprites, no recolouring */
    {PDOS_SH_ICON, 96, 28, A1, 0, 28, 0x1F46},        /* c 1..4: ARMY1.SPC 28(c - 1) + j */
    {PDOS_SH_ICON, 128, 28, A1, 28, 28, 0x1F46},
    {PDOS_SH_ICON, 160, 28, A1, 56, 28, 0x1F46},
    {PDOS_SH_ICON, 192, 28, A1, 84, 28, 0x1F46},
    {PDOS_SH_ICON, 224, 28, A2, 0, 28, 0x1FBA},       /* c 5, 6: ARMY2.SPC 28(c - 5) + j */
    {PDOS_SH_ICON, 256, 28, A2, 28, 28, 0x1FBA},
    {PDOS_SH_ICON, 67, 1, A2, 98, 1, 0x2001},         /* c 0: nine units only, ARMY2.SPC 98..106 (2001..20F3) */
    {PDOS_SH_ICON, 68, 1, A2, 99, 1, 0x2001},
    {PDOS_SH_ICON, 70, 1, A2, 100, 1, 0x2001},
    {PDOS_SH_ICON, 71, 1, A2, 101, 1, 0x2001},
    {PDOS_SH_ICON, 73, 1, A2, 102, 1, 0x2001},
    {PDOS_SH_ICON, 74, 1, A2, 103, 1, 0x2001},
    {PDOS_SH_ICON, 81, 1, A2, 104, 1, 0x2001},
    {PDOS_SH_ICON, 82, 1, A2, 105, 1, 0x2001},
    {PDOS_SH_ICON, 90, 1, A2, 106, 1, 0x2001},
    {PDOS_SH_ICON, 288, 16, B1, 103, 16, 0x20F7},     /* c 7: BASE1.SPC 103.. (F:5B1C), then ARMY2.SPC 107.. */
    {PDOS_SH_ICON, 304, 12, A2, 107, 12, 0x212C},
};
#define NROWS ((uint32_t)(sizeof g_rows / sizeof g_rows[0]))

#define BLD_FIRST 0x37u               /* OVL01 1000:693E: sprite 37h + n of ARMY2.SPC */
#define BLD_MAX 45
#define EXTRA_FIRST 181u              /* BASE2.SPC 181..196, read outside the families (pdos_shapes98_base2) */
#define EXTRA_COUNT 16u

static PdosShapeStore g_set;
static int g_open98;
static const PdosShape *g_bld[BLD_MAX + 1];
static const PdosShape *g_extra[EXTRA_COUNT];

/* improvement n's sprite in ARMY2.SPC; -1 for none (OVL01 1000:693E) */
static int bld_sprite(int n)
{
    if (n < 1 || n > BLD_MAX || (n >= 22 && n <= 24)) {
        return -1;
    }
    return (int)BLD_FIRST + (n > 24 ? n - 3 : n);
}

const PdosShapeRow98 *pdos_shapes98_table(uint32_t *count)
{
    *count = NROWS;
    return g_rows;
}

/* the store's entry of (family, index): the families' counts summed in enum order (pdos_shapes.c's bases) */
static uint32_t slot_of(int family, uint32_t index)
{
    uint32_t base = 0u;
    int f;
    for (f = 0; f < family; f++) {
        base += (uint32_t)pdos_shape_count(f);
    }
    return base + index;
}

static int spc_of(int file, PdosP98Spc *out)
{
    uint32_t n = 0u;
    const uint8_t *p = pdos_p98_file(g_file[file], &n);
    return p != NULL && pdos_p98_spc_open(p, n, out) == PDOS_D_OK;
}

/* the first row that takes file f */
static uint32_t first_row_of(int f)
{
    uint32_t r = 0u;
    while (r < NROWS && g_rows[r].file != (uint8_t)f) {
        r++;
    }
    return r;
}

static uint32_t half_up(uint16_t v)
{
    return ((uint32_t)v + 1u) / 2u;
}

/* row r's checks against the open files; 0 when it fails */
static int row_ok(const PdosShapeRow98 *w, const PdosP98Spc spc[PDOS_SPC98_FILES])
{
    return w->family < PDOS_SH_COUNT && w->file < PDOS_SPC98_FILES && w->period != 0u && w->count != 0u &&
           (uint32_t)w->index + w->count <= (uint32_t)pdos_shape_count(w->family) &&
           (uint32_t)w->sprite + (w->count < w->period ? w->count : w->period) <= spc[w->file].count;
}

int pdos_shapes98_open(uint32_t *bad_row)
{
    PdosP98Spc spc[PDOS_SPC98_FILES];
    uint16_t shape_no[PDOS_SPC98_FILES][256];          /* 1 + the shape of (file, sprite); 0: none */
    uint32_t r, e, nshapes = 0u, bytes = 0u, at = 0u;
    int f;
    pdos_shapes98_close();
    *bad_row = 0u;
    memset(shape_no, 0, sizeof shape_no);
    memset(spc, 0, sizeof spc);
    for (f = 0; f < PDOS_SPC98_FILES; f++) {
        if (!spc_of(f, &spc[f])) {
            *bad_row = first_row_of(f);
            return PDOS_D_SHAPE;
        }
    }
    for (r = 0u; r < NROWS; r++) {                      /* the sprites the rows take, each once */
        const PdosShapeRow98 *w = &g_rows[r];
        if (!row_ok(w, spc)) {
            *bad_row = r;
            return PDOS_D_SHAPE;
        }
        for (e = 0u; e < w->count; e++) {
            uint32_t s = (uint32_t)w->sprite + e % w->period;
            if (s < 256u && shape_no[w->file][s] == 0u) {
                uint16_t sw = 0u;
                uint16_t sh = 0u;
                pdos_p98_spc_size(&spc[w->file], s, &sw, &sh);
                bytes += 4u * half_up(sw) * half_up(sh);
                shape_no[w->file][s] = (uint16_t)++nshapes;
            }
        }
    }
    for (f = 1; f <= BLD_MAX; f++) {                   /* the building icons */
        int s = bld_sprite(f);
        if (s < 0) {
            continue;
        }
        if ((uint32_t)s >= spc[PDOS_SPC98_ARMY2].count) {
            *bad_row = NROWS;
            return PDOS_D_SHAPE;
        }
        if (shape_no[PDOS_SPC98_ARMY2][s] == 0u) {
            uint16_t sw = 0u;
            uint16_t sh = 0u;
            pdos_p98_spc_size(&spc[PDOS_SPC98_ARMY2], (uint32_t)s, &sw, &sh);
            bytes += 4u * half_up(sw) * half_up(sh);
            shape_no[PDOS_SPC98_ARMY2][s] = (uint16_t)++nshapes;
        }
    }
    for (e = 0u; e < EXTRA_COUNT; e++) {               /* the portraits, the bulbs and the discs */
        uint32_t s = EXTRA_FIRST + e;
        if (s >= spc[PDOS_SPC98_BASE2].count) {
            *bad_row = NROWS;
            return PDOS_D_SHAPE;
        }
        if (shape_no[PDOS_SPC98_BASE2][s] == 0u) {
            uint16_t sw = 0u;
            uint16_t sh = 0u;
            pdos_p98_spc_size(&spc[PDOS_SPC98_BASE2], s, &sw, &sh);
            bytes += 4u * half_up(sw) * half_up(sh);
            shape_no[PDOS_SPC98_BASE2][s] = (uint16_t)++nshapes;
        }
    }
    g_set.shapes = (PdosShape *)host_alloc((size_t)nshapes * sizeof(PdosShape));
    g_set.pixels = (uint8_t *)host_alloc((size_t)(bytes != 0u ? bytes : 1u));
    g_set.nshapes = nshapes;
    g_set.pixel_bytes = bytes;
    for (f = 0; f < PDOS_SPC98_FILES; f++) {            /* each sprite at full resolution, its colours from 16 */
        uint32_t s;
        for (s = 0u; s < 256u; s++) {
            PdosShape *o;
            uint16_t sw = 0u;
            uint16_t sh = 0u;
            uint32_t w2;
            uint32_t h2;
            uint32_t i;
            uint8_t *px;
            if (shape_no[f][s] == 0u) {
                continue;
            }
            pdos_p98_spc_size(&spc[f], s, &sw, &sh);
            w2 = 2u * half_up(sw);
            h2 = 2u * half_up(sh);
            px = g_set.pixels + at;
            pdos_p98_spc_draw(&spc[f], s, px, (int32_t)w2, (int32_t)w2, (int32_t)h2, 0, 0);
            for (i = 0u; i < w2 * h2; i++) {
                if (px[i] != 0u) {
                    px[i] = (uint8_t)(px[i] + PDOS_P98_MAP_DAC);
                }
            }
            o = &g_set.shapes[shape_no[f][s] - 1u];
            o->w = (uint16_t)(w2 / 2u);
            o->h = (uint16_t)(h2 / 2u);
            o->px = px;
            o->k = 2u;
            at += w2 * h2;
        }
    }
    for (r = 0u; r < NROWS; r++) {                      /* the families' entries */
        const PdosShapeRow98 *w = &g_rows[r];
        for (e = 0u; e < w->count; e++) {
            uint32_t at_e = slot_of(w->family, (uint32_t)w->index + e);
            uint32_t s = (uint32_t)w->sprite + e % w->period;
            if (at_e >= PDOS_SHAPE_ENTRIES || g_set.entry[at_e] != NULL) {
                *bad_row = r;
                pdos_shapes_free(&g_set);
                return PDOS_D_SHAPE;
            }
            g_set.entry[at_e] = &g_set.shapes[shape_no[w->file][s] - 1u];
            g_set.owner[at_e] = (uint16_t)at_e;
            g_set.filled++;
        }
    }
    for (f = 1; f <= BLD_MAX; f++) {
        int s = bld_sprite(f);
        g_bld[f] = s >= 0 ? &g_set.shapes[shape_no[PDOS_SPC98_ARMY2][s] - 1u] : NULL;
    }
    for (e = 0u; e < EXTRA_COUNT; e++) {
        g_extra[e] = &g_set.shapes[shape_no[PDOS_SPC98_BASE2][EXTRA_FIRST + e] - 1u];
    }
    g_open98 = 1;
    pdos_shapes_use_p98(&g_set);
    return PDOS_D_OK;
}

void pdos_shapes98_close(void)
{
    int n;
    if (g_open98) {
        pdos_shapes_use_p98(NULL);
        pdos_shapes_free(&g_set);
    }
    g_open98 = 0;
    for (n = 0; n <= BLD_MAX; n++) {
        g_bld[n] = NULL;
    }
    for (n = 0; n < (int)EXTRA_COUNT; n++) {
        g_extra[n] = NULL;
    }
}

uint8_t pdos_shapes98_civ_colour(int civ)
{
    /* D:1A2A (file CIV.EXE 0x2FA4A), the words' low bytes: red, white, green, blue, yellow, light green, cyan, grey in
     * BASE.PIC's palette */
    static const uint8_t c1a2a[8] = {4, 13, 7, 9, 5, 6, 14, 2};
    return civ >= 0 && civ < 8 ? (uint8_t)(PDOS_P98_MAP_DAC + c1a2a[civ]) : 0u;
}

const PdosShape *pdos_shapes98_building(int n)
{
    return g_open98 && n >= 0 && n <= BLD_MAX ? g_bld[n] : NULL;
}

const PdosShape *pdos_shapes98_base2(int sprite)
{
    return g_open98 && sprite >= (int)EXTRA_FIRST && sprite < (int)(EXTRA_FIRST + EXTRA_COUNT)
               ? g_extra[sprite - (int)EXTRA_FIRST]
               : NULL;
}

const PdosShapeStore *pdos_shapes98_store(void)
{
    return g_open98 ? &g_set : NULL;
}
