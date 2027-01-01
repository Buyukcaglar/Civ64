/*
 * pdos_prov.c - shapes and pictures by provenance (pdos_prov.h; extension D6b; ext-d1-draft-B.md 8.5).
 * Portable C.
 */
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "host.h"
#include "observe.h"
#include "pdos_assets.h"
#include "pdos_common.h"
#include "pdos_compose.h"
#include "pdos_draw.h"
#include "pdos_prov.h"
#include "pdos_scn_leader.h"                  /* extension D7k: the T2, T3, T5 rectangles (pdos_leader_*_rect) */
#include "pdos_scn_palace.h"                  /* extension D7j: the T7 cut (pdos_palace_cut) */
#include "pdos_scn_space.h"                   /* extension D7l: the T18 records (pdos_space_part_rect) */
#include "pdos_shapes.h"
#include "w16_obs.h"

#define PROV_POOL 4096u              /* entries (the sheet's 775 handles and the D7 rules' cuts) */
#define RULE_MAX 16
#define PORT_MAX 16                  /* the GrPorts a GR_PicRead filled, the most recent kept */
#define CUT_MAX 8                    /* nested TileExtract calls */
#define PIC_EARTH 137u               /* picture 137 is never drawn (8.6) */

/* the handle tables of ExtractGameSpriteShapes 10E8:231F (claude/src; core/gen/civ_layout.h VA_/SZ_) */
static const struct {
    uint32_t addr;
    uint16_t n;
} g_tab[PDOS_PT_COUNT] = {
    {0x14209350u, 320u},             /* g_mapSprites [320] */
    {0x1420972Eu, 192u},             /* g_terrainShapes [12][16] */
    {0x142095E2u, 36u},              /* g_coastShapes [9][4] */
    {0x142096ECu, 33u},              /* g_roadRailShapes [33] */
    {0x142096ACu, 32u},              /* g_riverShapes [32] */
    {0x14209632u, 60u},              /* g_miniPalaceShapes [3][20] */
    {0x1420962Au, 4u},               /* g_unexploredEdgeShapes [4] */
    {0x1420933Au, 11u},              /* g_cityIconShapes [11] */
    {0x142095D0u, 9u},               /* g_citizenShapes [9] */
    {0x142096AAu, 1u},               /* g_grasslandShieldShape */
    {0x142098F4u, 42u},              /* g_improvementIcons [42] */
    {0x142098E4u, 8u},               /* g_statusIconShapes [8] */
    {0x142098AEu, 11u},              /* g_wholeTileShapes [11] */
    {0x142098C4u, 16u},              /* g_windowFrameShapes [16] */
};

typedef struct Ent {
    PdosProvDos d;
    uint16_t h;
    uint8_t used;
    uint8_t sheet;                   /* from the sheet read (removed at the next one) */
} Ent;

typedef struct Rule {
    uint16_t lo, hi;
    PdosProvFn fn;
} Rule;

typedef struct PortPic {
    uint32_t port;                   /* the GrPort far pointer GR_PicRead filled */
    uint16_t pic;
    uint32_t age;
} PortPic;

typedef struct Cut {
    uint32_t ra;
    uint32_t port;
    PresentRect r;
    uint8_t have_r;
} Cut;

static Ent g_pool[PROV_POOL];
static uint16_t g_free[PROV_POOL];
static uint32_t g_nfree;
static uint16_t *g_ix;               /* handle -> pool index + 1, 0: none (host_alloc, 65536) */
static uint32_t g_count;
static uint32_t g_sheet_reads;
static Rule g_rule[RULE_MAX];
static int g_nrule;
static PortPic g_port[PORT_MAX];
static uint32_t g_age;
static Cut g_cut[CUT_MAX];
static int g_ncut;
static PdosProvQ g_q;
static int g_q_set;

/* ---- the queries ---------------------------------------------------------------------------------- */
#if CIV_OBSERVER
static uint32_t def_read(uint32_t vptr, void *dst, uint32_t n)
{
    return w16q_read((vptr_t)vptr, dst, n);
}

static uint16_t def_ret_ax(void)
{
    return w16q_ret_ax();
}
#else
static uint32_t def_read(uint32_t vptr, void *dst, uint32_t n)
{
    (void)vptr;
    (void)dst;
    (void)n;
    return 0u;
}

static uint16_t def_ret_ax(void)
{
    return 0u;
}
#endif

void pdos_prov_set_query(const PdosProvQ *q)
{
    if (q == NULL) {
        memset(&g_q, 0, sizeof g_q);
        g_q_set = 0;
    } else {
        g_q = *q;
        g_q_set = 1;
    }
}

static uint32_t q_read(uint32_t vptr, void *dst, uint32_t n)
{
    return g_q_set && g_q.read != NULL ? g_q.read(vptr, dst, n) : def_read(vptr, dst, n);
}

static uint16_t q_ret_ax(void)
{
    return g_q_set && g_q.ret_ax != NULL ? g_q.ret_ax() : def_ret_ax();
}

/* the word at a far pointer plus an offset (the offset wraps within the selector) */
static uint16_t rd16_at(uint32_t vptr, uint32_t off)
{
    uint8_t b[2] = {0u, 0u};
    uint32_t p = (vptr & 0xFFFF0000u) | ((vptr + off) & 0xFFFFu);
    if (q_read(p, b, 2u) < 2u) {
        return 0u;
    }
    return (uint16_t)(b[0] | (b[1] << 8));
}

static uint32_t rd32_at(uint32_t vptr, uint32_t off)
{
    return (uint32_t)rd16_at(vptr, off) | ((uint32_t)rd16_at(vptr, off + 2u) << 16);
}

/* ---- the table of entries ------------------------------------------------------------------------- */
static void ensure_ix(void)
{
    if (g_ix == NULL) {
        g_ix = (uint16_t *)host_alloc(65536u * sizeof(uint16_t));
    }
}

static void put(uint16_t h, const PdosProvDos *d, int sheet)
{
    uint16_t k;
    ensure_ix();
    if (h == 0u) {
        return;
    }
    k = g_ix[h];
    if (d == NULL) {
        if (k != 0u) {                                      /* removed: back to the free list */
            memset(&g_pool[k - 1u], 0, sizeof g_pool[0]);
            g_free[g_nfree++] = (uint16_t)(k - 1u);
            g_ix[h] = 0u;
            g_count--;
        }
        return;
    }
    if (k == 0u) {
        if (g_nfree == 0u) {
            pdos_diag_note(PDOS_DIAG_NO_MEMORY);            /* more handles than the pool: unknown */
            return;
        }
        k = (uint16_t)(g_free[--g_nfree] + 1u);
        g_ix[h] = k;
        g_count++;
    }
    g_pool[k - 1u].d = *d;
    g_pool[k - 1u].h = h;
    g_pool[k - 1u].used = 1u;
    g_pool[k - 1u].sheet = (uint8_t)sheet;
}

void pdos_prov_note(uint16_t h, const PdosProvDos *d)
{
    put(h, d, 0);
}

const PdosProvDos *pdos_prov_of(uint16_t h)
{
    uint16_t k;
    if (h == 0u || g_ix == NULL) {
        return NULL;
    }
    k = g_ix[h];
    return k != 0u ? &g_pool[k - 1u].d : NULL;
}

uint32_t pdos_prov_count(void)
{
    return g_count;
}

uint32_t pdos_prov_sheet_reads(void)
{
    return g_sheet_reads;
}

void pdos_prov_reset(void)
{
    uint32_t i;
    ensure_ix();
    memset(g_ix, 0, 65536u * sizeof(uint16_t));
    memset(g_pool, 0, sizeof g_pool);
    for (i = 0u; i < PROV_POOL; i++) {
        g_free[i] = (uint16_t)(PROV_POOL - 1u - i);         /* the lowest index is taken first */
    }
    g_nfree = PROV_POOL;
    g_count = 0u;
    g_sheet_reads = 0u;
    memset(g_port, 0, sizeof g_port);
    g_age = 0u;
    g_ncut = 0;
}

/* ---- PROF 2.2 ------------------------------------------------------------------------------------- */
uint32_t pdos_prov_table_addr(int table)
{
    return table >= 0 && table < PDOS_PT_COUNT ? g_tab[table].addr : 0u;
}

int pdos_prov_table_len(int table)
{
    return table >= 0 && table < PDOS_PT_COUNT ? (int)g_tab[table].n : 0;
}

static int shape(PdosProvDos *o, int family, int index, int row)
{
    o->how = PDOS_PROV_SHAPE;
    o->family = (uint8_t)family;
    o->index = (uint16_t)index;
    o->row = (uint8_t)row;
    return 1;
}

static int page2(PdosProvDos *o, int x, int y, int w, int h, int row)
{
    o->how = PDOS_PROV_PAGE2;
    o->x = (int16_t)x;
    o->y = (int16_t)y;
    o->w = (int16_t)w;
    o->h = (int16_t)h;
    o->row = (uint8_t)row;
    return 1;
}

int pdos_prov_sheet(int table, int i, PdosProvDos *o)
{
    memset(o, 0, sizeof *o);
    if (i < 0 || i >= pdos_prov_table_len(table)) {
        return 0;
    }
    switch (table) {
    case PDOS_PT_MAP_SPRITES:                               /* D4CE[i], same index */
        if (i >= 4 && i <= 6) {
            return shape(o, PDOS_SH_ICON, i, 9);            /* S9 */
        }
        if (i >= 8 && i <= 15) {
            return shape(o, PDOS_SH_ICON, i, 10);           /* S10 */
        }
        if (i >= 16 && i <= 31) {
            return shape(o, PDOS_SH_ICON, i, 14);           /* S14 */
        }
        if (i >= 32 && i <= 39) {
            return shape(o, PDOS_SH_ICON, i, 15);           /* S15 */
        }
        if (i >= 64) {
            return shape(o, PDOS_SH_ICON, i, 17);           /* S17: units 64 + 32c + j, E's civ-c copies */
        }
        return 0;                                           /* [0..3], [7], [40..63]: no row */
    case PDOS_PT_TERRAIN:                                   /* S1: T[t][m] at 16t + m, DOS rows 0..9 */
        return i < 160 ? shape(o, PDOS_SH_TERRAIN, i, 1) : 0;
    case PDOS_PT_COAST:
        if (i < 32) {
            return shape(o, PDOS_SH_COAST, i, 2);           /* S2: [i][q] -> 4i + q (q <-> k) */
        }
        return shape(o, PDOS_SH_MOUTH, i - 32, 3);          /* S3: [8][d] -> mouth d */
    case PDOS_PT_ROADRAIL:
        if (i <= 7) {
            return shape(o, PDOS_SH_ROAD, i, 4);            /* S4 */
        }
        if (i >= 16 && i <= 23) {
            return shape(o, PDOS_SH_RAIL, i - 16, 4);       /* S4 */
        }
        if (i == 32) {
            return shape(o, PDOS_SH_CITYTILE, 0, 5);        /* S5 (= D4CE[3]) */
        }
        return 0;
    case PDOS_PT_RIVER:                                     /* S6: [1..15], [17..31] */
        return i != 0 && i != 16 ? shape(o, PDOS_SH_RIVER, i, 6) : 0;
    case PDOS_PT_PALACE:                                    /* S7: [v][i] -> 20v + i */
        return shape(o, PDOS_SH_PALACE, i, 7);
    case PDOS_PT_EDGE:                                      /* S8 */
        return shape(o, PDOS_SH_EDGE, i, 8);
    case PDOS_PT_CITY_ICON:                                 /* S11 open, S12 none (PROF Open 15) */
        return 0;
    case PDOS_PT_CITIZEN:                                   /* S13 */
        return shape(o, PDOS_SH_CITIZEN, i, 13);
    case PDOS_PT_GRASS:                                     /* S16: DGROUP:B880 */
        return shape(o, PDOS_SH_GRASS, 0, 16);
    case PDOS_PT_IMPROVEMENT:
        if (i < 40) {
            return page2(o, 161 + 19 * (i / 5), 50 + 10 * (i % 5), 18, 10, 18);   /* S18: [5c + r] */
        }
        return page2(o, i == 40 ? 161 : 180, 100, 18, 10, 19);                   /* S19 (size: S18's) */
    case PDOS_PT_STATUS:                                    /* S20: bulbs [0..3], discs [4..7], 8 x 8 */
        return page2(o, 160 + 8 * (i & 3), i < 4 ? 120 : 128, 8, 8, 20);
    case PDOS_PT_WHOLE:
        if (i <= 6) {
            return page2(o, 208 + 16 * i, 100, 16, 16, 21);                       /* S21 */
        }
        return page2(o, 256 + 16 * (i - 7), 120, 16, 16, 22);                     /* S22 */
    case PDOS_PT_FRAME:                                     /* S23: [8b + 4row + c] <-> style b */
        return page2(o, ((i / 8) != 0 ? 224 : 192) + 8 * (i % 4), ((i % 8) / 4) != 0 ? 128 : 120, 8, 8, 23);
    default:
        return 0;
    }
}

/* ---- the rules (2.3) ------------------------------------------------------------------------------- */
int pdos_prov_rule(uint16_t pic_lo, uint16_t pic_hi, PdosProvFn fn)
{
    int i;
    if (fn == NULL || pic_hi < pic_lo) {
        return -1;
    }
    for (i = 0; i < g_nrule; i++) {              /* extension D7a: a renderer's reset registers its rule again */
        if (g_rule[i].lo == pic_lo && g_rule[i].hi == pic_hi && g_rule[i].fn == fn) {
            return 0;
        }
    }
    if (g_nrule >= RULE_MAX) {
        return -1;
    }
    g_rule[g_nrule].lo = pic_lo;
    g_rule[g_nrule].hi = pic_hi;
    g_rule[g_nrule].fn = fn;
    g_nrule++;
    return 0;
}

void pdos_prov_rules_clear(void)
{
    memset(g_rule, 0, sizeof g_rule);
    g_nrule = 0;
}

/* ---- extension D7a: PROF 2.3's T1 (LoadAdvisors 10E8:31AA; SPRITES 7; DOS-PROFILE T1) ---------------------------- */
int pdos_prov_t1(uint16_t pic, const PresentRect *r, PdosProvDos *out)
{
    int32_t dx;
    int n;
    if (pic < PDOS_PROV_T1_PIC_LO || pic > PDOS_PROV_T1_PIC_HI || r == NULL) {
        return 0;
    }
    /* 10E8:325F..3290: SetRect(0, 0, 35h, 60h), OffsetRect(g_advisorPortraitX[n], 0A1h): 53 x 96 at
       (538 + 105n, 161) */
    dx = r->l - PDOS_PROV_T1_X0;
    if (r->t != PDOS_PROV_T1_Y || r->r - r->l != PDOS_PROV_T1_W || r->b - r->t != PDOS_PROV_T1_H || dx < 0 ||
        dx % PDOS_PROV_T1_DX != 0) {
        return 0;
    }
    n = (int)(dx / PDOS_PROV_T1_DX);
    if (n > 3) {
        return 0;
    }
    memset(out, 0, sizeof *out);
    out->how = PDOS_PROV_PAGE2;
    out->x = (int16_t)(160 + 40 * n);                /* SPRITES 7: page 2 (160 + 40n, 140, 40, 60), O5:1B68..1B84 */
    out->y = 140;
    out->w = 40;
    out->h = 60;
    out->row = 101u;                                 /* T1 */
    return 1;
}

int pdos_prov_t1_header(int header)
{
    return header >= 3 && header <= 6 ? header - 3 : -1;     /* T1: advisor n <-> text-box header 3 + n (CORR 5) */
}
/* ---- end of extension D7a ---- */

/* ---- extension D7j: T7 (pdos_prov.h) ---- */
int pdos_prov_t7(uint16_t pic, const PresentRect *r, PdosProvDos *out)
{
    static const int files[5] = {PDOS_F_CASTLE0_PIC, PDOS_F_CASTLE1_PIC, PDOS_F_CASTLE2_PIC, PDOS_F_CASTLE3_PIC,
                                 PDOS_F_CASTLE4_PIC};
    static const int variant_of[3] = {0, 2, 1};      /* the Windows picture p -> the variant (1158:154A..1566) */
    int level, v, t, wide;
    int16_t cut[4];
    if (pic < PDOS_PROV_T7_PIC_LO || pic > PDOS_PROV_T7_PIC_HI || r == NULL) {
        return 0;
    }
    if (pic == PDOS_PROV_T7_PIC_LO) {
        level = 0;                                   /* 1158:156D: picture 1169h for level 0 */
        v = 0;
    } else {
        level = (int)(pic - PDOS_PROV_T7_PIC_LO - 1u) / 3 + 1;     /* 1158:1576: 116Ah + 3 (L - 1) + p */
        v = variant_of[(pic - PDOS_PROV_T7_PIC_LO - 1u) % 3u];
    }
    if (r->t != 2 || r->b != 0x9E + 2) {            /* 1158:1592..15DC: cropTop 2, bottom cropTop + 9Eh */
        return 0;
    }
    wide = 0;
    if (r->l == 0 && r->r == 0x54) {                 /* 1158:15C3: 0..54h */
        t = 0;
    } else if (r->l == 0x55 && r->r == 0x7C) {       /* 1158:161A */
        t = 1;
    } else if (r->l == 0x7D && r->r == 0xA4) {       /* 1158:1631 */
        t = 2;
    } else if (r->l == 0xA5 && (r->r == 0xD2 || r->r == 0xDC)) {   /* 1158:166A, 1681 */
        t = 3;
        wide = r->r == 0xDC;
    } else if ((r->l == 0xD3 && r->r == 0x100) || (r->l == 0xDC && r->r == 0x113)) {   /* 1158:16FE, 1715 */
        t = 4;
        wide = r->l == 0xDC;
    } else {
        return 0;
    }
    if (wide) {
        v = 1;                                       /* the wide cut is variant 1's (O17:0F55..0FDC) */
    }
    if (!pdos_palace_cut(t, v, wide, cut)) {
        return 0;
    }
    memset(out, 0, sizeof *out);
    out->how = PDOS_PROV_FILE;
    out->file = (uint16_t)files[level];
    out->x = cut[0];
    out->y = cut[1];
    out->w = cut[2];
    out->h = cut[3];
    out->row = 107u;                                 /* T7 */
    return 1;
}
/* ---- end of extension D7j ---- */

/* ---- extension D7l: T18 (pdos_prov.h) ---- */
int pdos_prov_t18(uint16_t pic, const PresentRect *r, PdosProvDos *out)
{
    /* g_spaceshipPartSprites 1420:12AA's (top, width, height) of part k (the Windows image's initial data; left 0) */
    static const int16_t win[PDOS_SPACE_PARTS][3] = {{0, 24, 24},   {24, 24, 24},   {48, 24, 24},  {72, 48, 24},
                                                     {96, 24, 24},  {120, 48, 48},  {168, 48, 48}, {216, 48, 48},
                                                     {264, 48, 48}, {312, 48, 48}};
    int k;
    int16_t cut[4];
    if (pic != PDOS_PROV_T18_PIC || r == NULL || r->l != 0) {
        return 0;
    }
    for (k = 0; k < PDOS_SPACE_PARTS; k++) {
        if (r->t == win[k][0] && r->r == win[k][1] && r->b == win[k][0] + win[k][2]) {
            break;
        }
    }
    if (k == PDOS_SPACE_PARTS || !pdos_space_part_rect(k, cut)) {
        return 0;
    }
    memset(out, 0, sizeof *out);
    out->how = PDOS_PROV_FILE;
    out->file = (uint16_t)PDOS_F_DOCKER_PIC;
    out->x = cut[0];
    out->y = cut[1];
    out->w = cut[2];
    out->h = cut[3];
    out->row = 118u;                                 /* T18 */
    return 1;
}
/* ---- end of extension D7l ---- */

/* ---- extension D7k: T2, T3 and T5 (pdos_prov.h) ---- */
static int leader_file(PdosProvDos *out, int file, const int16_t cut[4], uint8_t row)
{
    memset(out, 0, sizeof *out);
    out->how = PDOS_PROV_FILE;
    out->file = (uint16_t)file;
    out->x = cut[0];
    out->y = cut[1];
    out->w = cut[2];
    out->h = cut[3];
    out->row = row;
    return 1;
}

int pdos_prov_t2(uint16_t pic, const PresentRect *r, PdosProvDos *out)
{
    int16_t cut[4];
    int king;
    int32_t col, row, k, i;
    if (pic < PDOS_PROV_T2_PIC_LO || pic > PDOS_PROV_T2_PIC_HI || r == NULL ||
        !pdos_leader_king_files((int)(pic - PDOS_PROV_T2_PIC_LO), &king, NULL)) {
        return 0;
    }
    pdos_leader_body_rect(cut);
    /* 1160:3411..3464: SetRect(x * 85h / 64h, y * 10h / 0Ah, (x + w) * 85h / 64h, (y + h) * 10h / 0Ah) */
    if (r->l == cut[0] * 0x85 / 0x64 && r->t == cut[1] * 0x10 / 0x0A && r->r == (cut[0] + cut[2]) * 0x85 / 0x64 &&
        r->b == (cut[1] + cut[3]) * 0x10 / 0x0A) {
        return leader_file(out, king, cut, 102u);    /* T2: the body */
    }
    /* 1160:2B0E..2B7A: the cells of 4Fh x 51h from x 0, y 1; the upper half 1Eh high, the lower 28h high at + 1Eh */
    if (r->r - r->l != 0x4F || r->l < 0 || r->l % 0x4F != 0 || r->t < 1) {
        return 0;
    }
    col = r->l / 0x4F;
    row = (r->t - 1) / 0x51;
    if (col > 4 || ((r->t - 1) % 0x51 != 0 && (r->t - 1) % 0x51 != 0x1E)) {
        return 0;
    }
    k = row * 5 + col;
    for (i = 0; i < 14; i++) {                       /* the expression whose cell is k (cells 8, 9, 13, 14 none) */
        if (pdos_leader_cell((int)i) == (int)k) {
            break;
        }
    }
    if (i == 14) {
        return 0;
    }
    if ((r->t - 1) % 0x51 == 0 && r->b - r->t == 0x1E && pdos_leader_face_rect((int)i, 0, cut)) {
        return leader_file(out, king, cut, 103u);    /* T3: the upper half */
    }
    if ((r->t - 1) % 0x51 == 0x1E && r->b - r->t == 0x28 && pdos_leader_face_rect((int)i, 1, cut)) {
        return leader_file(out, king, cut, 103u);    /* T3: the lower half */
    }
    return 0;
}

int pdos_prov_t5(uint16_t pic, const PresentRect *r, PdosProvDos *out)
{
    int16_t cut[4];
    int govt;
    int32_t c, v;
    if (pic < PDOS_PROV_T5_PIC_LO || pic > PDOS_PROV_T5_PIC_HI || r == NULL ||
        !pdos_leader_court_files((int)(pic - PDOS_PROV_T5_PIC_LO), &govt, NULL, NULL)) {
        return 0;
    }
    /* 1160:2CF9..2D42: SetRect(0, 0, 26h, 28h), OffsetRect((3 (v / 2) + a) 26h + 200h, (v mod 2) 28h + 50h) */
    if (r->r - r->l != 0x26 || r->b - r->t != 0x28 || r->l < 0x200 || (r->l - 0x200) % 0x26 != 0 || r->t < 0x50 ||
        (r->t - 0x50) % 0x28 != 0) {
        return 0;
    }
    c = (r->l - 0x200) / 0x26;
    v = (r->t - 0x50) / 0x28;                         /* the row: v mod 2 */
    if (c > 5 || v > 1) {
        return 0;
    }
    v += (c / 3) * 2;
    if (!pdos_leader_frame_rect((int)v, (int)(c % 3), cut)) {
        return 0;
    }
    return leader_file(out, govt, cut, 105u);        /* T5 */
}
/* ---- end of extension D7k ---- */

static void port_note(uint32_t port, uint16_t pic)
{
    int i;
    int oldest = 0;
    g_age++;
    for (i = 0; i < PORT_MAX; i++) {
        if (g_port[i].age != 0u && g_port[i].port == port) {
            g_port[i].pic = pic;
            g_port[i].age = g_age;
            return;
        }
        if (g_port[i].age < g_port[oldest].age) {
            oldest = i;
        }
    }
    g_port[oldest].port = port;
    g_port[oldest].pic = pic;
    g_port[oldest].age = g_age;
}

static int port_pic(uint32_t port, uint16_t *pic)
{
    int i;
    for (i = 0; i < PORT_MAX; i++) {
        if (g_port[i].age != 0u && g_port[i].port == port) {
            *pic = g_port[i].pic;
            return 1;
        }
    }
    return 0;
}

/* the cut's handle: a rule's counterpart, or none (a new cut overwrites, 8.5) */
static void cut_done(const Cut *c, uint16_t h)
{
    uint16_t pic = 0u;
    int i;
    if (h == 0u) {
        return;
    }
    if (c->have_r && port_pic(c->port, &pic) && pic != PIC_EARTH) {
        for (i = 0; i < g_nrule; i++) {
            PdosProvDos d;
            memset(&d, 0, sizeof d);
            if (pic >= g_rule[i].lo && pic <= g_rule[i].hi && g_rule[i].fn(pic, &c->r, &d) && d.how != 0u) {
                put(h, &d, 0);
                return;
            }
        }
    }
    put(h, NULL, 0);
}

/* the sheet: the old sheet entries go, then every table's handles are read once.  A handle in two tables takes
 * the row of the last table that names one (g_roadRailShapes[32] is g_mapSprites[3], PROF S5); a table entry
 * that no row names removes only a cut's entry left under a recycled handle. */
static void read_sheet(void)
{
    uint32_t k;
    int t;
    ensure_ix();
    for (k = 0u; k < PROV_POOL; k++) {
        if (g_pool[k].used && g_pool[k].sheet) {
            put(g_pool[k].h, NULL, 0);
        }
    }
    for (t = 0; t < PDOS_PT_COUNT; t++) {
        int i;
        for (i = 0; i < (int)g_tab[t].n; i++) {
            uint16_t h = rd16_at(g_tab[t].addr, 2u * (uint32_t)i);
            PdosProvDos d;
            if (h == 0u) {
                continue;
            }
            if (pdos_prov_sheet(t, i, &d)) {
                put(h, &d, 1);
            } else if (g_ix[h] == 0u || !g_pool[g_ix[h] - 1u].sheet) {
                put(h, NULL, 0);                            /* a recycled cut handle; this read's row stays */
            }
        }
    }
    g_sheet_reads++;
}

void pdos_prov_on_probe(const ObsProbe *p)
{
    switch (p->id) {
    case OBS_P_GR_PicRead:                                  /* GR_PicRead(picId, colorBase, port far) */
        if (p->phase == OBS_ENTER) {
            port_note(rd32_at(p->arg_base, 4u), rd16_at(p->arg_base, 0u));
        }
        break;
    case OBS_P_TileExtract:                                 /* TileExtract(port far, pRect far) */
        if (p->phase == OBS_ENTER) {
            Cut *c;
            uint32_t rp;
            if (g_ncut >= CUT_MAX) {
                pdos_diag_note(PDOS_DIAG_BRACKET_DEEP);
                break;
            }
            c = &g_cut[g_ncut++];
            memset(c, 0, sizeof *c);
            c->ra = p->ra;
            c->port = rd32_at(p->arg_base, 0u);
            rp = rd32_at(p->arg_base, 4u);
            if (rp != 0u) {
                c->r.l = (int16_t)rd16_at(rp, 0u);
                c->r.t = (int16_t)rd16_at(rp, 2u);
                c->r.r = (int16_t)rd16_at(rp, 4u);
                c->r.b = (int16_t)rd16_at(rp, 6u);
                c->have_r = 1u;
            }
        } else if (p->phase == OBS_EXIT) {
            int i;
            OBS_AT_EXIT(OBS_P_TileExtract);
            for (i = g_ncut - 1; i >= 0; i--) {
                if (g_cut[i].ra == p->ra) {
                    Cut c = g_cut[i];
                    g_ncut = i;                             /* that call and every call above it */
                    cut_done(&c, q_ret_ax());
                    break;
                }
            }
        }
        break;
    case OBS_P_ExtractGameSpriteShapes:
        if (p->phase == OBS_EXIT) {
            OBS_AT_EXIT(OBS_P_ExtractGameSpriteShapes);
            read_sheet();
        }
        break;
    default:
        break;
    }
}

/* ---- drawing -------------------------------------------------------------------------------------- */
/* the rectangle (x, y, w, h) of an indexed image of iw x ih pixels as a sprite at (dx, dy) of p */
static void rect_sprite(PdosPort *p, int16_t dx, int16_t dy, const uint8_t *px, int32_t iw, int32_t ih,
                        int32_t stride, const PdosProvDos *d)
{
    PdosShape sh;
    uint8_t *buf;
    int32_t y;
    if (px == NULL || d->w <= 0 || d->h <= 0) {
        return;
    }
    buf = (uint8_t *)host_alloc((size_t)d->w * (size_t)d->h);
    for (y = 0; y < d->h; y++) {
        int32_t x;
        for (x = 0; x < d->w; x++) {
            int32_t sx = d->x + x;
            int32_t sy = d->y + y;
            buf[(size_t)y * (size_t)d->w + (size_t)x] =
                sx >= 0 && sy >= 0 && sx < iw && sy < ih ? px[(size_t)sy * (size_t)stride + (size_t)sx] : 0u;
        }
    }
    sh.w = (uint16_t)d->w;
    sh.h = (uint16_t)d->h;
    sh.px = buf;
    sh.k = 0u;                                          /* w x h pixels (was left unset: macOS 1.3) */
    (void)pdos_sprite_clipped(p, dx, dy, &sh);
    host_free(buf);
}

int pdos_prov_draw(PdosPort *p, int16_t x, int16_t y, uint16_t h)
{
    const PdosProvDos *d = pdos_prov_of(h);
    if (d == NULL) {
        pdos_diag_note(PDOS_DIAG_PROV_UNKNOWN);             /* 8.5: an unknown handle draws nothing */
        return 0;
    }
    if (d->how == PDOS_PROV_SHAPE) {
        const PdosShape *sh = pdos_shape(d->family, d->index);
        if (sh != NULL) {
            (void)pdos_sprite_clipped(p, x, y, sh);
        }
    } else if (d->how == PDOS_PROV_PAGE2) {
        const PdosSurf *s = &pdos_ma()->page[2];
        rect_sprite(p, x, y, s->px, s->w, s->h, s->stride, d);
    } else if (d->how == PDOS_PROV_FILE) {
        const PdosPic *pic = pdos_pic(d->file);
        if (pic != NULL && pic->px != NULL) {
            rect_sprite(p, x, y, pic->px, pic->w, pic->h, pic->w, d);
        }
    }
    return 1;
}
