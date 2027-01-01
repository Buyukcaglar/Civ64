/*
 * pdos_menu.c - the DOS game's menus in play (pdos_menu.h; extension D6fS-b, docs/ext-D6fS-b-record.md): the bar and the
 * menus' rows are the program's own routines, run with the caller's facts in their words up to the menu box; civ64's the
 * facts, the rows' Windows commands and the surfaces.
 */
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "pdos_assets.h"
#include "pdos_common.h"
#include "pdos_glyph.h"
#include "pdos_mach.h"
#include "pdos_menu.h"
#include "pdos_registry.h"
#include "pdos_reskin.h"
#include "pdos_shapes98.h"                /* OPT-GFX-PC98-05 */
#include "pdos_exe.h"
#include "pdos_tables.h"
#include "../../platform/w16/host.h"
#include "../../recomp/editions/pdos_rc.h"

#define TEXT_MAX 512                     /* the assembled text of one box */

/* ---- the program's side: its DGROUP words and the calls it makes ---- */
#define DS PDOS_RC_DS
#define D_NAMES 0x0282u                  /* the terrains' names */
#define D_NAME_SLOT 0x13u
#define D_RULES 0x044Au                  /* a terrain's effects: irrigation, +4 mining */
#define D_TYPES 0x1138u                  /* a unit type's domain, +10h its role */
#define D_TITLES 0x1D6Fu
#define D_BY_COLOUR 0x2BA6u
#define D_TEXTS 0x2BD4u                  /* the menus' texts */
#define D_TEXTS_END 0x2F36u
#define D_SHIPS 0x4CD8u
#define D_UNITS 0x81D4u                  /* +3 type, +0Ah next */
#define D_TURN 0x81D2u
#define D_DISABLED 0xB276u
#define D_OPTIONS 0x19C0u
#define D_MARKS 0xD7F2u
#define N_COLOURS 16                     /* the words of D_BY_COLOUR */
#define CS_MENU 0x1C84u
#define KEYS 0x22u                       /* ORDERS' frame: [bp-22h] the rows' keys, [bp-2] their number */
#define CH_LF 0x0Au

/* the core's memory (core/gen/civ_layout.h; pdos_menu_facts_read) */
#define VA_GAME_TURN 0x12D842FEu         /* g_gameTurn (DOS [81D2]) */
#define VA_SHIP_FLAGS 0x12D000B6u        /* g_spaceshipFlags (DOS [4CD8]) */
#define VA_ORDERS_GRAYED 0x14202E9Au     /* g_ordersMenuGrayed */
#define VA_UNITS 0x142062FCu             /* g_units[8][128], 12 bytes (DOS DGROUP:81D4) */
#define VA_UNIT_TYPES 0x14201A38u        /* g_unitTypes[28], 16h bytes (DOS DGROUP:1136, 22h bytes with the name) */
#define VA_SCREEN_BUFFER 0x1420B394u     /* g_lpScreenBuffer (far) */
#define VA_TERRAIN_BY_COLOR 0x12D80000u  /* g_terrainByMapColor[], int16 */
#define VA_TERRAIN_RULES 0x12B80000u     /* g_terrainImprovementRules[12], 0Ch bytes (DOS DGROUP:044A) */
#define VA_ADVANCES 0x12D83F0Eu          /* g_civKnownAdvances[8][5] words */
#define SZ_UNIT 12u
#define SZ_UNIT_TYPE 0x16u
#define N_UNIT_TYPES 28u
#define SZ_TERRAIN_RULE 0x0Cu
#define PDOS_M_TERRAINS 12u

#ifdef CIV_NO_DOS
static int rc_menu(DosCpu *c)
{
    (void)c;
    return DOSC_LOST;
}
static int rc_bar(DosCpu *c)
{
    (void)c;
    return DOSC_LOST;
}
#endif
#ifdef CIV_NO_PC98
static int rc_bar98(DosCpu *c)
{
    (void)c;
    return DOSC_LOST;
}
#endif
/*@RECOMP*/

typedef struct Text {
    uint8_t b[TEXT_MAX];
    size_t n;
    uint8_t key[PDOS_R_ROWS];            /* ORDERS: the rows' keys */
    int nkeys;
} Text;

typedef struct Run {
    const PdosMenuFacts *f;              /* a menu's facts */
    Text *t;
    PdosPort *p;                         /* the bar */
    PdosSurf *s;
    int title;
    uint8_t boxed;                       /* the program came to its menu box */
} Run;

static uint8_t *g_mem;                   /* the machine, during a call */

static void put16(uint32_t off, int v)
{
    g_mem[DS * 16u + (off & 0xFFFFu)] = (uint8_t)v;
    g_mem[DS * 16u + ((off + 1u) & 0xFFFFu)] = (uint8_t)((unsigned)v >> 8);
}

static uint32_t get16(uint32_t off)
{
    return (uint32_t)g_mem[DS * 16u + off] | ((uint32_t)g_mem[DS * 16u + off + 1u] << 8);
}

/* n bytes of the program's DGROUP from its file; 0 when that is not there */
static int load(uint16_t off, uint32_t n)
{
    PdosTableDesc d;
    const PdosImage *img = pdos_assets_status() == PDOS_OK ? pdos_assets_image() : NULL;
    const uint8_t *p = NULL;
    const char *why = "";
    uint32_t len = 0u;
    memset(&d, 0, sizeof d);
    d.space = PDOS_SP_ROOT;
    d.kind = PDOS_TK_BYTES;
    d.shape = PDOS_TS_NONE;
    d.seg = DS;
    d.off = off;
    d.count = n;
    d.stride = 1u;
    d.id = "MENUS";
    d.readers = "R:1C84:00AD";
    if (img == NULL || !pdos_table_resolve(&d, img, &p, &len, &why) || p == NULL || len < n) {
        pdos_diag_note(PDOS_DIAG_TABLE);
        return 0;
    }
    memcpy(g_mem + DS * 16u + off, p, n);
    return 1;
}

static int machine_open(void)
{
    g_mem = (uint8_t *)host_alloc(DOSC_MEM);
    if (g_mem == NULL) {
        pdos_diag_note(PDOS_DIAG_NO_MEMORY);
        return 0;
    }
    memset(g_mem + DS * 16u, 0, 0x10000u);
    return 1;
}

static void machine_close(void)
{
    host_free(g_mem);
    g_mem = NULL;
}

static int run_hook(DosCpu *c, int kind, uint32_t value)
{
    Run *q = (Run *)c->ctx;
    const PdosMenuFacts *f = q->f;
    int i;
    if (kind != DOSC_FAR) {
        return DOSC_WAIT;
    }
    switch (value) {
    case 0x1AEA1585u:
        c->ax = f->impr;
        break;
    case 0x1AEA134Au:
        c->ax = 0u;                      /* the one terrain of the run */
        break;
    case 0x04033FD0u:
        c->ax = f->water;
        break;
    case 0x0ADE22B5u:
        c->ax = dosc_arg(c, kind, 1) == (uint16_t)ADV_RAIL ? f->rail : f->fortress;
        break;
    case 0x1D050000u: {                  /* the menu box: what the program has made for it */
        uint32_t o = dosc_arg(c, kind, 0);
        while (q->t->n < TEXT_MAX - 1u && dosc_r8(c, c->ds, (uint16_t)(o + q->t->n)) != 0u) {
            q->t->b[q->t->n] = (uint8_t)dosc_r8(c, c->ds, (uint16_t)(o + q->t->n));
            q->t->n++;
        }
        q->t->nkeys = (int)dosc_r16(c, c->ss, (uint16_t)(c->bp - 2u));
        for (i = 0; i < PDOS_R_ROWS; i++) {
            q->t->key[i] = (uint8_t)dosc_r8(c, c->ss, (uint16_t)(c->bp - KEYS + (unsigned)i));
        }
        q->boxed = 1u;
        return DOSC_WAIT;
    }
    case 0x00000BFAu:                    /* the bar's fill: every row (the Windows bar is a DOS row higher) */
        memset(q->s->px, dosc_arg(c, kind, 5), (size_t)q->s->stride * (size_t)q->s->h);
        break;
    case 0x032101AAu:
        memset(q->s->px, dosc_arg(c, kind, 4), (size_t)q->s->stride * (size_t)q->s->h);
        break;
    case 0x0182005Cu:
    case 0x03210078u: {                  /* a title (the PC-98's: DOS's words at its place, in DOS pixels) */
        int pc98 = value == 0x03210078u;
        uint32_t len = 0u;
        const uint8_t *src = pdos_table_str(PDOS_T_MENU_TITLES, (uint32_t)q->title, &len);
        uint8_t t[24];
        int k = pc98 ? 2 : 1;
        q->title++;
        if (src == NULL) {
            return DOSC_WAIT;
        }
        len = len > sizeof t - 1u ? (uint32_t)sizeof t - 1u : len;
        memcpy(t, src, len);
        t[len] = 0u;
        (void)pdos_text_t(q->p, t, (int16_t)(dosc_arg(c, kind, 1) / k), (int16_t)(dosc_arg(c, kind, 2) / k),
                          (uint8_t)(dosc_arg(c, kind, 3) + (pc98 ? PDOS_P98_MAP_DAC : 0u)));
        break;
    }
    case 0x1AC301A0u:                    /* the PC-98's stack check */
        dosc_ret(c, kind, 0);
        c->sp = (uint16_t)(c->sp - c->ax);
        return 0;
    default:
        return DOSC_WAIT;
    }
    dosc_ret(c, kind, 0);
    return 0;
}

/* a routine on the machine (its two arguments 0: the run's one unit) */
static int run_at(int (*rc)(DosCpu *), Run *q, uint16_t cs, uint16_t ip)
{
    DosCpu c;
    memset(&c, 0, sizeof c);
    c.mem = g_mem;
    c.hook = run_hook;
    c.ctx = q;
    c.ds = c.es = DS;
    c.ss = PDOS_RC_SS;
    c.sp = PDOS_RC_SP;
    c.bp = PDOS_RC_SP - 0x80u;           /* Options runs inside GAME's frame */
    dosc_push(&c, 0u);
    dosc_push(&c, 0u);
    dosc_enter(&c, cs, ip, 1);
    return rc(&c);
}

int pdos_menu_zone(int32_t x)
{
    if (x < 0 || ZONE <= 0) {
        return PDOS_M_GAME;              /* (the program clamps) */
    }
    if (x >= 2 * ZONE && x < PDOS_M_WORLD_X) {
        return PDOS_M_ADVISORS;          /* ruling 3: ADVISORS up to 183 */
    }
    if (x >= PDOS_M_WORLD_X && x < 4 * ZONE) {
        return PDOS_M_WORLD;
    }
    x /= ZONE;
    return x > ZONE_LAST ? ZONE_LAST : (int)x;
}

int16_t pdos_menu_title_x(int menu)
{
    static const int16_t x[PDOS_M_TITLES] = {TITLE0, TITLE1, TITLE2, TITLE3, TITLE4};
    return menu >= 0 && menu < PDOS_M_TITLES ? x[menu] : (int16_t)-1;
}

int pdos_menu_box_xy(int menu, int16_t *x, int16_t *y)
{
    static const int16_t bx[PDOS_M_COUNT] = {GAME_X, ORDERS_X, ADVISORS_X, WORLD_X, PEDIA_X, OPTIONS_X};
    static const int16_t by[PDOS_M_COUNT] = {GAME_Y, ORDERS_Y, ADVISORS_Y, WORLD_Y, PEDIA_Y, OPTIONS_Y};
    static const int16_t bx98[PDOS_M_COUNT] = {GAME98_X / 2, ORDERS98_X / 2, ADVISORS98_X / 2,
                                               WORLD98_X / 2, PEDIA98_X / 2, OPTIONS98_X / 2};
    if (menu < 0 || menu >= PDOS_M_COUNT) {
        return 0;
    }
    *x = pdos_shapes98_store() != NULL ? bx98[menu] : bx[menu];
    *y = by[menu];
    return 1;
}

int pdos_menu_of(int first_cmd)
{
    if (first_cmd == 105) {
        return PDOS_M_OPTIONS;           /* File > Options: commands 105..112 */
    }
    switch (first_cmd / 100) {           /* resources.md MENU 128 */
    case 1:
        return PDOS_M_GAME;
    case 3:
        return PDOS_M_ORDERS;
    case 4:
        return PDOS_M_ADVISORS;
    case 5:
        return PDOS_M_WORLD;
    case 6:
        return PDOS_M_PEDIA;
    default:
        return -1;                       /* Edit, City, Help: Windows-only */
    }
}

int pdos_menu_group(int menu)
{
    static const int8_t g[PDOS_M_COUNT] = {1, 3, 4, 5, 6, 1};
    return menu >= 0 && menu < PDOS_M_COUNT ? g[menu] : 0;
}

int pdos_menu_bar_draw(PdosSurf *s, int32_t w, int32_t h)
{
    PdosPort p;
    int32_t sw = (w + 1) / 2;
    int32_t sh = (h + 1) / 2;
    Run q;
    uint32_t len = 0u;
    int pc98 = pdos_shapes98_store() != NULL;           /* OPT-GFX-PC98-05: the PC-98 driver's set open */
    if (sw <= 0 || sh <= 0) {
        return -1;
    }
    if (s->px == NULL) {
        pdos_surf_init(s, sw, sh, 0);
    } else if (s->w != sw || s->h != sh) {
        pdos_surf_resize(s, sw, sh);
    }
    s->drv = (uint8_t)!pc98;   /* OPT-GFX-EGA-06: DOS's code draws it: the program's driver's rules (the PC-98's: plainly) */
    if (s->px == NULL) {
        pdos_diag_note(PDOS_DIAG_NO_MEMORY);
        return -1;
    }
    pdos_port_init(&p, s, 1);
    p.font = PDOS_R_FONT;
    memset(&q, 0, sizeof q);
    q.p = &p;
    q.s = s;
    if (!machine_open()) {
        return -1;
    }
    (void)(pc98 ? run_at(rc_bar98, &q, 0x0358u, 0x10D6u) : run_at(rc_bar, &q, 0x0238u, 0x0FEAu));
    machine_close();
    if (q.title < PDOS_M_TITLES || pdos_table_str(PDOS_T_MENU_TITLES, PDOS_M_TITLES - 1, &len) == NULL) {
        return -1;
    }
    pdos_surf_dirty(s, 0, 0, sw, sh);
    return 0;
}

/* ---- the facts ------------------------------------------------------------------------------------------- */
static int rd(uint32_t (*read)(uint32_t, void *, uint32_t), uint32_t vptr, void *dst, uint32_t n)
{
    return read(vptr, dst, n) == n;
}

static int rd16s(uint32_t (*read)(uint32_t, void *, uint32_t), uint32_t vptr, int16_t *v)
{
    uint8_t b[2];
    if (!rd(read, vptr, b, 2u)) {
        return 0;
    }
    *v = (int16_t)(uint16_t)(b[0] | (b[1] << 8));
    return 1;
}

/* GetScreenBufferPixel 11E8:0DDF: 0 off the 320 x 200 page; the offset wraps within the segment (11E8:0DF3) */
static int pixel(uint32_t (*read)(uint32_t, void *, uint32_t), uint32_t scr, int x, int y, uint8_t *v)
{
    uint32_t o;
    if (x < 0 || x >= 320 || y < 0 || y >= 200) {
        *v = 0u;
        return 1;
    }
    o = (scr + ((uint32_t)y * 320u + (uint32_t)x)) & 0xFFFFu;
    return rd(read, (scr & 0xFFFF0000u) | o, v, 1u);
}

/* CivHasAdvance's rule: bit a & 15 of word a >> 4 of the civilization's five */
static int known(uint32_t (*read)(uint32_t, void *, uint32_t), int civ, int a, uint8_t *v)
{
    int16_t w = 0;
    if (!rd16s(read, VA_ADVANCES + 10u * (uint32_t)civ + 2u * (uint32_t)(a >> 4), &w)) {
        return 0;
    }
    *v = (uint8_t)((((uint16_t)w >> (a & 15)) & 1u) != 0u);
    return 1;
}

int pdos_menu_facts_read(PdosMenuFacts *f, uint32_t (*read)(uint32_t vptr, void *dst, uint32_t n), int civ, int unit)
{
    uint8_t u[SZ_UNIT];
    uint8_t ty[SZ_UNIT_TYPE];
    uint8_t sb[4];
    uint8_t c0 = 0u;
    uint8_t lo = 0u;
    uint8_t hi = 0u;
    int16_t v = 0;
    int16_t grayed = 0;
    int16_t terr = -1;
    uint32_t scr;
    memset(f, 0, sizeof *f);
    f->irr = -1;
    f->mine = -1;
    if (read == NULL || !rd16s(read, VA_GAME_TURN, &v)) {
        return 0;
    }
    f->turn0 = (uint8_t)(v == 0);
    if (!rd16s(read, VA_SHIP_FLAGS, &v)) {
        return 0;
    }
    f->replay = (uint8_t)(((uint16_t)v & (uint16_t)REPLAY_BIT) != 0u);
    f->spaceships = (uint8_t)(((uint16_t)v & (uint16_t)SHIP_BITS) != 0u);
    if (civ < 0 || civ > 7 || unit < 0 || unit >= 0x80) {
        return 1;                                         /* no unit: no ORDERS box (R:1C84:01E0..01F0) */
    }
    if (!rd16s(read, VA_ORDERS_GRAYED, &grayed) ||
        !rd(read, VA_UNITS + 0x600u * (uint32_t)civ + SZ_UNIT * (uint32_t)unit, u, SZ_UNIT)) {
        return 0;
    }
    if (grayed != 0 || u[3] >= N_UNIT_TYPES) {
        return 1;                                         /* the core's no-unit state, or a free slot (type FFh) */
    }
    if (!rd(read, VA_UNIT_TYPES + SZ_UNIT_TYPE * (uint32_t)u[3], ty, SZ_UNIT_TYPE) ||
        !rd(read, VA_SCREEN_BUFFER, sb, 4u)) {
        return 0;
    }
    scr = (uint32_t)(sb[0] | (sb[1] << 8)) | ((uint32_t)(sb[2] | (sb[3] << 8)) << 16);
    if (!pixel(read, scr, u[1], u[2] + 100, &lo) || !pixel(read, scr, u[1], u[2] + 150, &hi) ||
        !pixel(read, scr, u[1], u[2], &c0) || !rd16s(read, VA_TERRAIN_BY_COLOR + 2u * c0, &terr) ||
        !known(read, civ, ADV_RAIL, &f->rail) || !known(read, civ, ADV_FORTRESS, &f->fortress)) {
        return 0;
    }
    if (terr >= 0 && terr < (int)PDOS_M_TERRAINS &&
        (!rd16s(read, VA_TERRAIN_RULES + SZ_TERRAIN_RULE * (uint32_t)terr, &f->irr) ||
         !rd16s(read, VA_TERRAIN_RULES + SZ_TERRAIN_RULE * (uint32_t)terr + 4u, &f->mine))) {
        return 0;
    }
    f->unit = 1u;
    f->type = u[3];
    f->next = u[10];
    f->domain = ty[2];                                    /* +2 domain (its low byte: 0, 1 or 2) */
    f->role = ty[0x12];                                   /* +12h the AI role */
    f->impr = (uint8_t)((unsigned)lo + ((unsigned)hi << 4));   /* 1110:19D5: low + (high << 4) */
    return 1;
}

/* ---- the boxes ------------------------------------------------------------------------------------------- */
/* a terrain's effect for the run: a colour outside the table (never with the game's rules) names nothing */
static int effect(int16_t v)
{
    return v >= N_COLOURS ? N_COLOURS : v;
}

/* the program's routine at `ip` with the facts in its words, up to its menu box: the text, 0 without the DOS data */
static int build(uint16_t ip, const PdosMenuFacts *f, Text *t, uint32_t *disabled, uint32_t *marks)
{
    Run q;
    memset(t, 0, sizeof *t);
    *disabled = *marks = 0u;
    if (!machine_open()) {
        return 0;
    }
    if (!load(D_NAMES, PDOS_M_TERRAINS * D_NAME_SLOT) || !load(D_BY_COLOUR, 2u * N_COLOURS) ||
        !load(D_TEXTS, D_TEXTS_END - D_TEXTS)) {
        machine_close();
        return 0;
    }
    put16(D_BY_COLOUR + 2u * N_COLOURS, PDOS_M_TERRAINS);      /* (the name behind the last: empty) */
    put16(D_TURN, !f->turn0);
    put16(D_SHIPS, (f->replay ? REPLAY_BIT : 0) | (f->spaceships ? SHIP_BITS : 0));
    put16(D_OPTIONS, f->options);
    put16(D_RULES, effect(f->irr));
    put16(D_RULES + 4u, effect(f->mine));
    put16(D_TYPES + 0x22u * f->type, f->domain);
    put16(D_TYPES + 0x22u * f->type + 0x10u, f->role);
    g_mem[DS * 16u + D_UNITS + 3u] = f->type;
    g_mem[DS * 16u + D_UNITS + 0x0Au] = f->next;
    memset(&q, 0, sizeof q);
    q.f = f;
    q.t = t;
    (void)run_at(rc_menu, &q, CS_MENU, ip);
    *disabled = get16(D_DISABLED);
    *marks = get16(D_MARKS);
    machine_close();
    return q.boxed;
}

/* the text's lines as rows of s: a line starting with one of two bytes is a row (the row's text after that byte), else
 * a header line; cmd[k] for row k */
static int put_lines(PdosRSpec *s, const Text *t, const uint16_t *cmd, int ncmd)
{
    size_t a = 0u;
    while (a < t->n) {
        size_t b = a;
        int mark;
        while (b < t->n && t->b[b] != CH_LF) {
            b++;
        }
        mark = b > a && (t->b[a] == (uint8_t)ROW_A || t->b[a] == (uint8_t)ROW_B);
        if (mark || b == a) {                             /* (an empty line: a row) */
            int row = pdos_r_spec_row(s, t->b + a + mark, b - a - (size_t)mark, 0, 0u, NULL, -1, 0);
            if (row < 0) {
                return -1;
            }
            s->cmd[row] = row < ncmd ? cmd[row] : PDOS_M_GAP;
        } else {
            (void)pdos_r_spec_header(s, t->b + a, b - a, 0);
        }
        a = b + 1u;
    }
    return s->nrows;
}

/* the ORDERS command of a row's key (resources.md MENU 128) */
static uint16_t order_cmd(uint8_t key)
{
    static const struct {
        int16_t key;
        uint16_t cmd;
    } k[] = {
        {K_NONE, 301u},                  /* No Orders */
        {K_CITY, 302u},                  /* Found New City / Add to City */
        {K_ROAD, 303u},                  /* Build Road / RailRoad */
        {K_WATER, 304u},                 /* irrigation */
        {K_MINE, 305u},                  /* mines */
        {K_CLEAN, 306u},                 /* Clean up Pollution */
        {K_FORT, 307u},                  /* Build Fortress / Fortify */
        {K_WAIT, 308u},                  /* Wait */
        {K_SENTRY, 309u},                /* Sentry */
        {K_GOTO, 310u},                  /* GoTo */
        {K_PILLAGE, 311u},               /* Pillage */
        {K_HOME, 312u},                  /* Home City */
        {K_UNLOAD, 313u},                /* Unload */
        {K_DISBAND, 318u},               /* Disband Unit */
    };
    size_t i;
    for (i = 0u; i < sizeof k / sizeof k[0]; i++) {
        if (key != 0u && key == (uint8_t)k[i].key) {
            return k[i].cmd;
        }
    }
    return PDOS_M_GAP;                   /* the blank row's 0 */
}

int pdos_menu_spec(int menu, const PdosMenuFacts *f, PdosRSpec *s)
{
    /* the rows' Windows commands */
    static const struct {
        uint16_t ip;                     /* the program's routine */
        uint16_t cmd[10];
    } m[PDOS_M_COUNT] = {
        {0x00ADu, {102u, 103u, 104u, PDOS_M_POPUP | 105u, 101u, 113u, PDOS_M_GAP, 114u, 115u, PDOS_M_GAP}},
        {0x01D8u, {0u}},
        {0x0615u, {401u, 402u, 403u, 404u, 405u, 406u}},
        {0x06E4u, {501u, 502u, 503u, 504u, 505u, 506u}},
        {0x07AFu, {601u, 602u, 603u, 604u, 605u, 606u}},
        {0x013Bu, {105u, 106u, 107u, 108u, 109u, 110u, 111u, 112u}},
    };
    static Text t;
    uint16_t cmd[PDOS_R_ROWS];
    uint32_t dis = 0u;
    uint32_t marks = 0u;
    int16_t x = 0;
    int16_t y = 0;
    int i;
    int n;
    if (!pdos_menu_box_xy(menu, &x, &y)) {
        return -1;
    }
    s->x = x;
    s->y = y;
    if (menu == PDOS_M_ORDERS && !f->unit) {
        return 0;                                         /* no box */
    }
    if (!build(m[menu].ip, f, &t, &dis, &marks)) {
        return -1;
    }
    if (menu == PDOS_M_ORDERS) {
        for (i = 0; i < PDOS_R_ROWS; i++) {
            cmd[i] = i < t.nkeys ? order_cmd(t.key[i]) : PDOS_M_GAP;
        }
        n = put_lines(s, &t, cmd, t.nkeys);
    } else {
        n = put_lines(s, &t, m[menu].cmd, 10);
    }
    if (n > 0) {
        s->disabled |= dis;
        if (menu == PDOS_M_OPTIONS) {
            s->marks = marks;                             /* a bit a row */
        }
    }
    return n;
}
