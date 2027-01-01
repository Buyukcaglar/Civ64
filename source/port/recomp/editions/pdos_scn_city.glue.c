/*
 * pdos_scn_city.glue.c - the DOS city screen R:0D12:0045 drawn from the core's state (pdos_scn_city.h; extension D7d).
 * Portable C.
 *
 * This is civ64's own part: the session of the screen, the core's state read through the query, the machine's words
 * filled from it, the program's calls (text, fill, copy, sprite, line, map square) turned into civ64's drawing, the
 * core's input made from what the program decides.  What the screen shows, where and in which order, and what a key or a
 * press means, is the program's own code: recompiled from the builder's CIV.EXE (recomp/editions16.py;
 * pdos_scn_city.spec.py names the routines and the addresses the runs begin and end at).
 *
 * The screen has a machine of its own: its frame stays between a render and the input that reads it, and the drawing it
 * calls may run recompiled routines on the shared one (pdos_rc.h).  The core's state is only read; what the program
 * writes to a city stays in the machine.
 */
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "observe.h"
#include "pdos_assets.h"
#include "pdos_charmap.h"
#include "pdos_clock.h"
#include "pdos_common.h"
#include "pdos_compose.h"
#include "pdos_draw.h"
#include "pdos_fx.h"
#include "pdos_glyph.h"
#include "pdos_pal.h"
#include "pdos_registry.h"
#include "pdos_scene.h"
#include "pdos_scn_city.h"
#include "pdos_shadow.h"
#include "pdos_shapes98.h"
#include "pdos_tl.h"
#include "pdos_ui.h"
#include "w16_obs.h"

#include "../../recomp/editions/pdos_rc.h"

#ifdef CIV_NO_EDITION
/* without the DOS edition its profile never shows: the routine ends at once */
static int rc_city(DosCpu *c)
{
    (void)c;
    return DOSC_LOST;
}
#endif
#ifdef _MSC_VER
#pragma optimize("", off)                   /* one function of some ten thousand lines: cl /O2 takes minutes on it */
#endif
/*@RECOMP*/
#ifdef _MSC_VER
#pragma optimize("", on)
#endif
/* the scene rows (DOS-PROFILE.md 1.5) */
#define ROW_PICTURE 25u                     /* dialog 148: the city window (and the city view's) */
#define ROW_CITY 97u                        /* ProcessCity 1030:0000 */

/* the core's call sites (return addresses; core/seg007_1030_p1.c) */
#define RA_OPEN_DLG 0x103000F8u             /* GR_DialogOpen(0x94, ...) in ProcessCity, 1030:00F3 */
#define RA_SCREEN_PORT 0x103001A0u          /* GR_PortOpen(&g_cityScreenPort, ...), 1030:019B */
#define RA_OVERLAY_PORT 0x103001C8u         /* GR_PortOpen(&g_cityOverlayPort, ...), 1030:01C3 */
#define TMPL_CITY 148u
#define OF_PORT_BITMAP 0x1Au                /* a GrPort's graf hBitmap (pdos_shadow.h, D6a) */
#define ROP_SRCCOPY 0x00CC0020u

/* the core's globals (claude/src; core/gen/civ_layout.h) */
#define VA_PANEL 0x12500002u                /* g_cityInfoPanelMode: 0 INFO, 1 HAPPY, 2 MAP, 3 VIEW (DOS [2496]) */
#define VA_RADIUS_DX 0x12580000u            /* g_cityRadiusDX[21] (DOS DGROUP:2498) */
#define VA_RADIUS_DY 0x12600000u            /* g_cityRadiusDY[21] (DOS DGROUP:24C2) */
#define VA_SCROLL_UP_OFF 0x12600030u        /* g_cityScrollUpDisabled: 1 while the list's scroll position is 0 */
#define VA_OVERFLOW 0x126000AEu             /* g_unhappyOverflow (DOS [6542]) */
#define VA_AWAY 0x126000B0u                 /* g_cityMilitaryUnitsAway ([6546]) */
#define VA_CUR_CITY 0x126000B2u             /* g_currentCity ([653E]) */
#define VA_POP_FACTOR 0x126000BCu           /* g_cityPopPollutionFactor ([B882]) */
#define VA_POL_DIVISOR 0x126000C4u          /* g_cityShieldPollutionDivisor ([6C98]) */
#define VA_SETTLERS 0x126000CCu             /* g_citySupportedSettlers ([E3C6]) */
#define VA_SUPPORT 0x126000CEu              /* g_cityShieldSupport ([D2F6]) */
#define VA_CORRUPTION 0x126000D0u           /* g_cityCorruption ([D2E0]) */
#define VA_TAX 0x126000D2u                  /* g_cityTax ([E17A]) */
#define VA_YIELDS 0x126000D6u               /* g_cityYields[3]: food, shields (g_cityShieldTotal), trade ([70DA..]) */
#define VA_LUXURY 0x126000DCu               /* g_cityLuxury ([70E0]) */
#define VA_HAPPY 0x126000DEu                /* g_cityHappyCount ([70E2]) */
#define VA_UNHAPPY 0x126000E0u              /* g_cityUnhappyCount ([70E4]) */
#define VA_SCIENCE 0x126000E2u              /* g_cityScience ([70E6]) */
#define VA_SHIP 0x12D000B6u                 /* g_spaceshipFlags ([4CD8]) */
#define VA_NAMES 0x12D804DAu                /* g_cityNames[256][32] */
#define VA_CAPITAL_X 0x12D8391Eu            /* g_capitalX[8] ([DCEC]) */
#define VA_WONDER_CITY 0x12D8393Eu          /* g_wonderCities[22] ([6EA8]) */
#define VA_SCI_RATE 0x12D839EAu             /* g_scienceRate[8] ([B210]) */
#define VA_TAX_RATE 0x12D839FAu             /* g_taxRate[8] ([DF0E]) */
#define VA_GOVERNMENT 0x12D83B8Au           /* g_government[8] ([DEFC]) */
#define VA_RULES 0x12D83E9Cu                /* g_gameRuleFlags ([E3C4]) */
#define VA_RANK 0x12D83E9Eu                 /* g_civRank[8] ([803C]) */
#define VA_UNIT_COUNT 0x12D83EEEu           /* g_civUnitCount[8] ([6B76]) */
#define VA_CITY_COUNT 0x12D83EFEu           /* g_civCityCount[8] ([6B66]) */
#define VA_KNOWN_ADV 0x12D83F0Eu            /* g_civKnownAdvances[8][5] ([E3C8]) */
#define VA_DIFFICULTY 0x12D842F6u           /* g_difficultyLevel ([6B86]) */
#define VA_YEAR 0x12D842FAu                 /* g_gameYear ([B220]) */
#define VA_HUMAN 0x12D84300u                /* g_humanPlayer ([D7EE]) */
#define VA_WONDER_OBS 0x12C00000u           /* g_wonderObsoleteAdvance[22] ([10FE]) */
#define VA_IMPR_TYPES 0x14201924u           /* g_improvementTypes[46]: 6 bytes, cost +0 */
#define VA_UNIT_TYPES 0x14201A38u           /* g_unitTypes[28]: 22 bytes, domain +2, moves +4, attack +8, cost +0Ch */
#define VA_CITIES 0x142054FCu               /* g_cities[128]: 28 bytes (DOS DGROUP:70EC + 1Ch city) */
#define VA_UNITS 0x142062FCu                /* g_units[8][128]: 12 bytes (DOS DGROUP:81D4 + 600h civ + 0Ch unit) */

#define CITY_REC 28
#define UNIT_REC 12
#define UTYPE_REC 22
#define ITYPE_REC 6
#define TEXT_MAX 64
#define N_UIDS 18                           /* R:0D12:38D4: at most 12h present units */

/* ---- the queries ------------------------------------------------------------------------------------------------- */
#if CIV_OBSERVER
static uint32_t def_read(uint32_t vptr, void *dst, uint32_t n)
{
    return w16q_read((vptr_t)vptr, dst, n);
}
#else
static uint32_t def_read(uint32_t vptr, void *dst, uint32_t n)
{
    (void)vptr;
    (void)dst;
    (void)n;
    return 0u;
}
#endif

static const PdosShape *def_shape(int family, int index)
{
    return pdos_assets_status() == PDOS_OK ? pdos_shape(family, index) : NULL;
}

static const uint8_t *def_str(int table, uint32_t i, uint32_t *len)
{
    return pdos_assets_status() == PDOS_OK ? pdos_table_str(table, i, len) : NULL;
}

static const uint8_t *def_tab(int table, uint32_t *len)
{
    return pdos_assets_status() == PDOS_OK ? pdos_table(table, len) : NULL;
}

static PdosCityQ g_q = {def_read, def_shape, def_str, def_tab};
static const PdosCityMap *g_map;

void pdos_city_set_query(const PdosCityQ *q)
{
    g_q.read = def_read;
    g_q.shape = def_shape;
    g_q.str = def_str;
    g_q.tab = def_tab;
    if (q != NULL) {
        if (q->read != NULL) {
            g_q.read = q->read;
        }
        if (q->shape != NULL) {
            g_q.shape = q->shape;
        }
        if (q->str != NULL) {
            g_q.str = q->str;
        }
        if (q->tab != NULL) {
            g_q.tab = q->tab;
        }
    }
}

void pdos_city_set_map(const PdosCityMap *m)
{
    g_map = m;
}

/* ---- the state a render reads (one snapshot per render) ---------------------------------------------------------- */
typedef struct Snap {
    int city, owner, human, size, cx, cy, status, prod, food, shields, spec;
    uint32_t bld, worked;
    uint16_t spec_types;
    const uint8_t *rec;                     /* cities + 28 city */
    uint8_t cities[128 * CITY_REC];
    uint8_t units[128 * UNIT_REC];          /* the owner's */
    uint8_t utypes[28 * UTYPE_REC];
    uint8_t itypes[46 * ITYPE_REC];
    int16_t gov[8], ncities[8], taxr[8], scir[8], nunits[8], capx[8], rank[8];
    uint16_t adv[8][5];
    int16_t wcity[22], wobs[22];
    int16_t rdx[21], rdy[21];
    int16_t diff, rules, ship, year;
    /* the core's totals (condition 3) */
    int16_t yfood, yshields, ytrade, lux, tax, sci, corr, happy, unhappy, ovf, support, settlers, away, poldiv,
        popfac;
    int16_t cur_city, panel, scroll_up_off;
} Snap;

/* ---- the session ------------------------------------------------------------------------------------------------- */
enum { SUB_NONE = 0, SUB_UNIT = 'a', SUB_SELL = 's', SUB_MAP = 'p' };
static struct {
    uint8_t active;                         /* ProcessCity mode 1 entered, not yet ended */
    uint8_t shown;                          /* rows 97 and 25 ready (the session's level topmost) */
    uint8_t opening;                        /* between ProcessCity's entry and GR_DialogOpen's exit at 1030:00F8 */
    uint8_t drawn;                          /* a render reached page 0 */
    uint8_t fade;                           /* DOS [6B64] = 1: the exit kind R:0238:1B44 */
    uint8_t walls;                          /* bit 0: the City Walls seen (bit 7), bit 1: a render made */
    uint8_t ready25, ready97;               /* the rows' readiness before the session */
    int16_t city;
    int16_t nest;                           /* ProcessCity entries inside the session (mode -1 recomputations) */
    int16_t level97;                        /* the stack level of the session's ProcessCity row, -1 none */
    uint16_t wnd;                           /* the city window */
    uint32_t port_scr, port_ovl;            /* the GrPorts (GR_PortOpen's argument at its entry) */
    uint16_t bmp_scr, bmp_ovl;              /* their bitmaps */
    uint8_t in_port;                        /* inside the session's GR_PortOpen: 1 the screen port's, 2 the overlay's */
    /* extension D7o (a D7d follow-up, row 97; D7b's pattern): a DrawTile 11A8:0CB1 on the screen's or the overlay's
       port while the screen shows, until the next probe, and the bitmaps made inside it (DrawTileImpl 11A8:0F56's
       buffer, 11A8:12D5: the destination copied in, the tile composed as raw bits, copied back, deleted) */
    uint8_t tile_open;
    uint16_t tile_bmp[4];
    uint8_t ntile_bmp;
    /* the DOS view's own state (R:0D12:0045's locals of the session) */
    int16_t page_start;                     /* [bp-0DAh]: the first building bit of the list page */
    int16_t next_bit;                       /* [bp-0FEh] */
    uint8_t has_more;                       /* [bp-0CAh] bit 1: MORE drawn (sticky) */
    uint8_t sub;                            /* the sub-mode: SUB_* */
    int16_t sub_i;                          /* 'a': the cell; 's': the row */
    int16_t p_dx, p_dy;                     /* 'p': [bp-0B6h], [bp-0BEh] */
    PdosGrid sub_grid;
    uint32_t sub_phase;                     /* the phase applied, PDOS_NONE none */
    uint8_t save[16 * 16];                  /* 'p': the square under the outline (G#20 to page 1, R:0D12:53F8..) */
    /* the CHANGE blink */
    uint8_t must;
    PdosGrid blink;
    uint32_t blink_phase;                   /* the phase applied, PDOS_NONE none */
    /* the last render's layout, as the DOS input reads it */
    int16_t pitch;                          /* [bp-0F4h]: 6ED4's pitch of the header row */
    int16_t ucnt;                           /* [bp-4Eh]: present units listed */
    int16_t uids[N_UIDS];                   /* [bp-74h] */
    int16_t wrows, brows;                   /* [bp-40h], [bp-0B4h]: wonder and building rows of the page */
    int16_t size, spec, status, owner, human, cx, cy;
    int16_t rdx[21], rdy[21];
} g;
static PdosCityDiag g_d;
static Snap g_s;
static uint64_t g_now_us;
static char g_line[640];
static void (*g_log)(void *ctx, const struct PdosLogStep *s);
static void *g_log_ctx;
static uint8_t g_mark_wnd;                  /* the shadows' contexts: the city window, its two ports */
static uint8_t g_mark_port;

static void log_step(const char *op, const char *dos, int32_t arg, uint64_t t_us)
{
    PdosLogStep s;
    if (g_log == NULL) {
        return;
    }
    s.op = op;
    s.dos = dos;
    s.seq = (uint8_t)PDOS_SEQ_INTRO;        /* no timeline of its own (TS): a probe step, as the reports' */
    s.frame = 0u;
    s.us = t_us;
    s.arg = arg;
    g_log(g_log_ctx, &s);
}

void pdos_city_set_log(void (*fn)(void *ctx, const struct PdosLogStep *s), void *ctx)
{
    g_log = fn;
    g_log_ctx = ctx;
}

/* ---- reads ------------------------------------------------------------------------------------------------------- */
static uint32_t at(uint32_t vptr, uint32_t off)
{
    return (vptr & 0xFFFF0000u) | ((vptr + off) & 0xFFFFu);
}

static int rd(uint32_t vptr, void *dst, uint32_t n)
{
    return g_q.read(vptr, dst, n) == n;
}

static int16_t rd16(uint32_t vptr, int *ok)
{
    uint8_t b[2] = {0u, 0u};
    if (!rd(vptr, b, 2u)) {
        *ok = 0;
        return 0;
    }
    return (int16_t)(uint16_t)(b[0] | (b[1] << 8));
}

static int rd16s(uint32_t vptr, int16_t *dst, int n)
{
    uint8_t b[2 * 64];
    int i;
    if (n > 64 || !rd(vptr, b, (uint32_t)(2 * n))) {
        return 0;
    }
    for (i = 0; i < n; i++) {
        dst[i] = (int16_t)(uint16_t)(b[2 * i] | (b[2 * i + 1] << 8));
    }
    return 1;
}

static int16_t arg16(const ObsProbe *p, unsigned i)
{
    int ok = 1;
    return rd16(at(p->arg_base, 2u * i), &ok);
}

static uint32_t arg32(const ObsProbe *p, unsigned i)
{
    int ok = 1;
    uint32_t lo = (uint16_t)rd16(at(p->arg_base, 2u * i), &ok);
    uint32_t hi = (uint16_t)rd16(at(p->arg_base, 2u * i + 2u), &ok);
    return lo | (hi << 16);
}

static int16_t le16(const uint8_t *p)
{
    return (int16_t)(uint16_t)(p[0] | (p[1] << 8));
}

static uint32_t le32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

/* the snapshot of the session's city: 1, or 0 when a read fails */
static int snap(Snap *s, int city)
{
    int ok = 1;
    uint16_t adv[40];
    int i;
    uint8_t b[64];
    if (city < 0 || city > 127 || !rd(VA_CITIES, s->cities, sizeof s->cities)) {
        return 0;
    }
    s->city = city;
    s->rec = s->cities + CITY_REC * city;
    s->bld = le32(s->rec);
    s->cx = s->rec[4];
    s->cy = s->rec[5];
    s->status = s->rec[6];
    s->size = (int8_t)s->rec[7];
    s->prod = (int8_t)s->rec[9];
    s->owner = (int8_t)s->rec[0x0B];
    s->food = le16(s->rec + 0x0C);
    s->shields = le16(s->rec + 0x0E);
    s->worked = le32(s->rec + 0x10);
    s->spec = (int)((int32_t)s->worked >> 26);              /* R:0D12:03CB..03E2: R:2045:32C0, arithmetic */
    s->spec_types = (uint16_t)le16(s->rec + 0x14);
    if (s->owner < 0 || s->owner > 7 || s->status == 0xFF) {
        return 0;
    }
    s->human = rd16(VA_HUMAN, &ok);
    ok = ok && rd(at(VA_UNITS, 0x600u * (uint32_t)s->owner), s->units, sizeof s->units);
    ok = ok && rd(VA_UNIT_TYPES, s->utypes, sizeof s->utypes) && rd(VA_IMPR_TYPES, s->itypes, sizeof s->itypes);
    ok = ok && rd16s(VA_GOVERNMENT, s->gov, 8) && rd16s(VA_CITY_COUNT, s->ncities, 8) &&
         rd16s(VA_TAX_RATE, s->taxr, 8) && rd16s(VA_SCI_RATE, s->scir, 8) && rd16s(VA_UNIT_COUNT, s->nunits, 8) &&
         rd16s(VA_CAPITAL_X, s->capx, 8) && rd16s(VA_RANK, s->rank, 8) && rd16s(VA_WONDER_CITY, s->wcity, 22) &&
         rd16s(VA_WONDER_OBS, s->wobs, 22) && rd16s(VA_RADIUS_DX, s->rdx, 21) && rd16s(VA_RADIUS_DY, s->rdy, 21) &&
         rd16s(VA_KNOWN_ADV, (int16_t *)adv, 40);
    for (i = 0; i < 40; i++) {
        s->adv[i / 5][i % 5] = adv[i];
    }
    s->diff = rd16(VA_DIFFICULTY, &ok);
    s->rules = rd16(VA_RULES, &ok);
    s->ship = rd16(VA_SHIP, &ok);
    s->year = rd16(VA_YEAR, &ok);
    ok = ok && rd(VA_OVERFLOW, b, 0x36u);                  /* 1260:00AE..00E3: the city scratch globals */
    if (ok) {
        s->ovf = le16(b + 0x00);
        s->away = le16(b + 0x02);
        s->cur_city = le16(b + 0x04);
        s->popfac = le16(b + 0x0E);
        s->poldiv = le16(b + 0x16);
        s->settlers = le16(b + 0x1E);
        s->support = le16(b + 0x20);
        s->corr = le16(b + 0x22);
        s->tax = le16(b + 0x24);
        s->yfood = le16(b + 0x28);
        s->yshields = le16(b + 0x2A);
        s->ytrade = le16(b + 0x2C);
        s->lux = le16(b + 0x2E);
        s->happy = le16(b + 0x30);
        s->unhappy = le16(b + 0x32);
        s->sci = le16(b + 0x34);
    }
    s->panel = rd16(VA_PANEL, &ok);
    s->scroll_up_off = rd16(VA_SCROLL_UP_OFF, &ok);
    return ok && s->human >= 0 && s->human <= 7;
}

/* ---- page 0 ------------------------------------------------------------------------------------------------------ */
static PdosPort g_p;                        /* page 0, font 2 (R:0D12:050E, 3A8A) */
static PdosPort *g_p2;                      /* page 2: the panel texture and the building icons */

static void port_open(void)
{
    pdos_port_init(&g_p, &pdos_mn()->page[0], 1);
    g_p.font = 2u;
    g_p2 = pdos_mach_port(pdos_mn(), 2);
}

static int16_t clamp(int v, int lo, int hi)
{
    v = v < lo ? lo : v;
    return (int16_t)(v > hi ? hi : v);
}

static void recolour(int x, int y, int w, int h, int old, int nw)   /* G#3 */
{
    if (w <= 0 || h <= 0) {
        return;                                              /* (0 would run 65536 passes on the DOS card) */
    }
    pdos_recolour(&g_p, (int16_t)x, (int16_t)y, (uint16_t)w, (uint16_t)h, (uint8_t)old, (uint8_t)nw);
}

static void shape(int family, int i, int x, int y)       /* G#32 (clipped to the page) */
{
    const PdosShape *sh = g_q.shape(family, i);
    if (sh != NULL) {
        (void)pdos_sprite_clipped(&g_p, (int16_t)x, (int16_t)y, sh);
    }
}

static const PresentRect g_clip = {0, 0, PDOS_N_W, PDOS_N_H};


/* ---- the machine ------------------------------------------------------------------------------------------------- */
#define DS PDOS_RC_DS
#define CS_CITY 0x0D12u
#define FRAME 0xF000u                       /* bp of R:0D12:0045's frame: kept between the runs */
#define FRAME_LOW (FRAME - 0x10Cu - 4u)     /* sp in it */
#define FRAME2 0xC000u                      /* the pure parts' */
#define SEEN_SEG 0x5000u                    /* the visibility table's segment ([63F2]) */
#define H_PAGE0 0xF800u                     /* the handles the program's pointers hold */
#define H_PAGE1 0xF840u
#define H_PAGE2 0xF880u
#define H_CITIZEN 0xF900u
#define H_POLLUTION 0xF9FFu
#define CITY_AT(c) (0x70ECu + 0x1Cu * (uint32_t)(c))

enum { RUN_DRAW = 0, RUN_INPUT, RUN_SELL, RUN_PURE };
typedef struct Run {
    int kind;
    int mute;                               /* a cursor's first half passed without drawing */
    int waits;                              /* R:0182:0134 calls to pass */
    int key;                                /* the DOS key word, -1 none */
    int b98;                                /* the PC-98's building icon drawn instead of the copy */
    int happy, unhappy;                     /* at R:0D12:32E0 */
} Run;

static uint8_t g_mem[0x110000];

static void mw(uint32_t off, int v)
{
    g_mem[DS * 16u + off] = (uint8_t)v;
    g_mem[DS * 16u + off + 1u] = (uint8_t)((unsigned)v >> 8);
}

static int16_t mr(uint32_t off)
{
    return le16(g_mem + DS * 16u + off);
}

static uint8_t *frame_at(int off)
{
    return g_mem + PDOS_RC_SS * 16u + FRAME + off;
}

static void fw(int off, int v)
{
    frame_at(off)[0] = (uint8_t)v;
    frame_at(off)[1] = (uint8_t)((unsigned)v >> 8);
}

static int16_t fr(int off)
{
    return le16(frame_at(off));
}

static void mws(uint32_t off, const int16_t *v, int n)
{
    int i;
    for (i = 0; i < n; i++) {
        mw(off + 2u * (uint32_t)i, v[i]);
    }
}

/* string i of a registered table at its place in DGROUP; `cap` bytes with the terminator */
static void put_str(int table, uint32_t i, uint32_t off, uint32_t cap)
{
    uint32_t len = 0u;
    const uint8_t *s = g_q.str(table, i, &len);
    uint8_t *d = g_mem + DS * 16u + off;
    memset(d, 0, cap);
    if (s != NULL) {
        memcpy(d, s, len < cap ? len : cap - 1u);
    }
}

static void put_tab(int table, uint32_t off, uint32_t cap)
{
    uint32_t len = 0u;
    const uint8_t *t = g_q.tab(table, &len);
    memset(g_mem + DS * 16u + off, 0, cap);
    if (t != NULL) {
        memcpy(g_mem + DS * 16u + off, t, len < cap ? len : cap);
    }
}

static int has_dots(void)                   /* the MAP tab's 2 x 2 offsets are there */
{
    uint32_t a = 0u;
    uint32_t b = 0u;
    return g_q.tab(PDOS_T_CITY_MAP_DX, &a) != NULL && g_q.tab(PDOS_T_CITY_MAP_DY, &b) != NULL && a >= 4u && b >= 4u;
}

/* the texts' places in DGROUP (docs/dos/OFFSETS.md; the routine's own operands) and their room */
static void fill_texts(void)
{
    static const struct { uint8_t table, i; uint16_t off, cap; } t[] = {
        {PDOS_T_CITY_POP, 0, 0x24EC, 7}, {PDOS_T_CITY_POP, 1, 0x24F3, 2},
        {PDOS_T_FAME_POP, 0, 0x2FD2, 2}, {PDOS_T_FAME_POP, 1, 0x2FD4, 2}, {PDOS_T_FAME_POP, 2, 0x2FD6, 8},
        {PDOS_T_CITY_TABS, 0, 0x25EA, 5}, {PDOS_T_CITY_TABS, 1, 0x25EF, 6}, {PDOS_T_CITY_TABS, 2, 0x25F5, 4},
        {PDOS_T_CITY_TABS, 3, 0x25F9, 5}, {PDOS_T_CITY_TABS, 4, 0x25FE, 8},
        {PDOS_T_CITY_PANEL, 0, 0x262A, 5}, {PDOS_T_CITY_PANEL, 1, 0x262F, 6}, {PDOS_T_CITY_PANEL, 2, 0x2635, 7},
        {PDOS_T_CITY_PANEL, 3, 0x263C, 4}, {PDOS_T_CITY_PANEL, 4, 0x2640, 13}, {PDOS_T_CITY_PANEL, 5, 0x264D, 15},
        {PDOS_T_CITY_PANEL, 6, 0x265C, 3}, {PDOS_T_CITY_PANEL, 7, 0x265F, 3}, {PDOS_T_CITY_PANEL, 8, 0x2662, 5},
        {PDOS_T_CITY_PANEL, 9, 0x2667, 7}};
    unsigned i;
    for (i = 0u; i < sizeof t / sizeof t[0]; i++) {
        put_str(t[i].table, t[i].i, t[i].off, t[i].cap);
    }
    put_tab(PDOS_T_CITY_MAP_DX, 0x280Cu, 4u);
    put_tab(PDOS_T_CITY_MAP_DY, 0x2810u, 4u);
    put_tab(PDOS_T_IMPR_RECORDS, 0x0BB8u, 45u * 0x1Eu);
}

/* the program's words from the core's state (the DGROUP addresses beside the VA_ names above) */
static void fill_state(const Snap *s)
{
    uint8_t tt[24 * 8];
    uint8_t ir[12 * 12];
    int i, k;
    fill_texts();
    memcpy(g_mem + DS * 16u + 0x70ECu, s->cities, sizeof s->cities);
    memcpy(g_mem + DS * 16u + 0x81D4u + 0x600u * (uint32_t)s->owner, s->units, sizeof s->units);
    for (i = 0; i < 28; i++) {                               /* the unit types: domain, attack, cost */
        uint32_t d = 0x112Au + 0x22u * (uint32_t)i;
        mw(d + 0x0Eu, le16(s->utypes + UTYPE_REC * i + 2));
        mw(d + 0x14u, le16(s->utypes + UTYPE_REC * i + 8));
        mw(d + 0x18u, le16(s->utypes + UTYPE_REC * i + 0x0C));
    }
    for (i = 1; i < 46; i++) {                               /* the improvements' costs */
        mw(0x0BB2u + 0x1Eu * (uint32_t)i, le16(s->itypes + ITYPE_REC * i));
    }
    if (!rd(0x142017D4u, tt, sizeof tt) || !rd(0x12B80000u, ir, sizeof ir)) {   /* g_terrainTypes, ImprovementRules */
        memset(tt, 0, sizeof tt);
        memset(ir, 0, sizeof ir);
    }
    for (i = 0; i < 24; i++) {
        for (k = 0; k < 3; k++) {
            g_mem[DS * 16u + 0x0290u + 0x13u * (uint32_t)i + (uint32_t)k] = tt[8 * i + 2 + k];
        }
    }
    memcpy(g_mem + DS * 16u + 0x044Au, ir, sizeof ir);
    mws(0x2498u, s->rdx, 21);
    mws(0x24C2u, s->rdy, 21);
    mws(0x10FEu, s->wobs, 22);
    mws(0x6EA8u, s->wcity, 22);
    mws(0xDCECu, s->capx, 8);
    mws(0xDEFCu, s->gov, 8);
    mws(0x803Cu, s->rank, 8);
    mws(0x6B76u, s->nunits, 8);
    mws(0x6B66u, s->ncities, 8);
    for (i = 0; i < 40; i++) {
        mw(0xE3C8u + 2u * (uint32_t)i, s->adv[i / 5][i % 5]);
    }
    mw(0xE3C4u, s->rules);
    mw(0x6B86u, s->diff);
    mw(0xB220u, s->year);
    mw(0xD7EEu, s->human);
    mw(0x4CD8u, s->ship);
    mw(0x63F2u, (int)SEEN_SEG);
    mw(0x2494u, 0);
    mw(0x00AAu, (int)H_PAGE0);
    mw(0x19D4u, (int)H_PAGE1);
    mw(0x19E8u, (int)H_PAGE2);
    for (i = 0; i < 9; i++) {
        mw(0x6E96u + 2u * (uint32_t)i, (int)H_CITIZEN + i);
    }
    mw(0xB2BAu, (int)H_POLLUTION);
    mw(0xD762u, pdos_mn()->vga != 0u && g_p2 != NULL);       /* without page 2: the plain panels of EGA */
}

/* the core's totals win (condition 3): in place of the program's from the resources on */
static void fill_totals(const Snap *s)
{
    mw(0x70DAu, s->yfood);
    mw(0x70DCu, s->yshields);
    mw(0x70DEu, s->ytrade);
    mw(0x70E0u, s->lux);
    mw(0x70E2u, s->happy);
    mw(0x70E4u, s->unhappy);
    mw(0x70E6u, s->sci);
    mw(0xE17Au, s->tax);
    mw(0xD2E0u, s->corr);
    mw(0xD2F6u, s->support);
    mw(0xE3C6u, s->settlers);
    mw(0x6542u, s->ovf);
    mw(0xB882u, s->popfac);
    mw(0x6C98u, s->poldiv != 0 ? s->poldiv : 1);             /* 0: no pollution is drawn (sprite_hook) */
}

/* the core's name of city c (g_cityNames[nameIndex]) behind the text at DGROUP:BA06, folded to DOS bytes (R:1459:08C6);
 * the table's word for -1 */
static void cat_city_name(int c)
{
    uint8_t *d = g_mem + DS * 16u + 0xBA06u;
    uint8_t b[TEXT_MAX];
    size_t n = strlen((const char *)d);
    b[0] = 0u;
    if (c < 0 || c > 127) {
        uint32_t len = 0u;
        const uint8_t *s = g_q.str(PDOS_T_CITY_NONE, 0u, &len);
        if (s != NULL && len < sizeof b) {
            memcpy(b, s, len);
            b[len] = 0u;
        }
    } else {
        char raw[33];
        memset(raw, 0, sizeof raw);
        if (rd(at(VA_NAMES, 32u * g_s.cities[CITY_REC * c + 0x16]), raw, 32u)) {
            raw[32] = '\0';
            (void)pdos_fold((const uint8_t *)raw, strlen(raw), b, sizeof b);
        }
    }
    memcpy(d + n, b, strlen((const char *)b) + 1u);
}

static void copy_hook(Run *q, unsigned src, int sx, int sy, int w, int h, unsigned dst, int dx, int dy)
{
    PdosSurf *p0 = &pdos_mn()->page[0];
    int r;
    if (src == H_PAGE2) {                                    /* the texture, a building icon */
        if (q->b98) {
            q->b98 = 0;
        } else if (g_p2 != NULL) {
            pdos_copy_rect(g_p2, (int16_t)sx, (int16_t)sy, (uint16_t)w, (uint16_t)h, &g_p, (int16_t)dx, (int16_t)dy);
        }
        return;
    }
    /* the square under the map cursor, to page 1 and back: kept here instead */
    if (src == H_PAGE1) {
        sx = dx;
        sy = dy;
    }
    for (r = 0; r < 16; r++) {
        if (sy + r >= 0 && sy + r < p0->h && sx >= 0 && sx + 16 <= p0->w) {
            uint8_t *px = p0->px + (size_t)(sy + r) * (size_t)p0->stride + (size_t)sx;
            if (dst == H_PAGE1) {
                memcpy(g.save + 16 * r, px, 16u);
            } else {
                memcpy(px, g.save + 16 * r, 16u);
            }
        }
    }
    if (src == H_PAGE1) {
        pdos_surf_dirty(p0, sx, sy, sx + 16, sy + 16);
    }
}

/* the sprite of a handle the program keeps (G#32) */
static void sprite_hook(unsigned handle, int x, int y)
{
    if (handle == H_POLLUTION) {
        if (g_s.poldiv != 0) {
            shape(PDOS_SH_CITYTILE, 0, x, y);
        }
    } else if (handle >= H_CITIZEN && handle < H_CITIZEN + 9u) {
        shape(PDOS_SH_CITIZEN, (int)(handle - H_CITIZEN), x, y);
    }
}

/* the calls that only draw */
static void draw_hook(Run *q, DosCpu *c, uint32_t v)
{
    int a[8];
    const uint8_t *s;
    unsigned i;
    for (i = 0u; i < 8u; i++) {
        a[i] = (int16_t)dosc_arg(c, DOSC_FAR, i);
    }
    s = g_mem + DS * 16u + (uint16_t)a[0];
    switch (v) {
    case 0x00000784u:                                        /* G#3 (port, x, y, w, h, old, new) */
        recolour(a[1], a[2], a[3], a[4], a[5], a[6]);
        break;
    case 0x000007FBu:                                        /* G#20 (port, x, y, w, h, port, x, y) */
        copy_hook(q, (uint16_t)a[0], a[1], a[2], a[3], a[4], (uint16_t)a[5], a[6], a[7]);
        break;
    case 0x0000084Du:                                        /* G#32 (port, x, y, sprite) */
        sprite_hook((uint16_t)a[3], a[1], a[2]);
        break;
    case 0x00000BFAu:                                        /* (port, x, y, w, h, colour) */
        pdos_fill_rect(&g_p, (int16_t)a[1], (int16_t)a[2], (int16_t)a[3], (int16_t)a[4], (uint16_t)a[5]);
        break;
    case 0x0182000Au:
        pdos_line(&g_p, (int16_t)a[0], (int16_t)a[1], (int16_t)a[2], (int16_t)a[3], (uint16_t)a[4]);
        break;
    case 0x0182005Cu:
        (void)pdos_text_t(&g_p, s, (int16_t)a[1], (int16_t)a[2], (uint16_t)a[3]);
        break;
    case 0x018200B3u:
        pdos_text_centred(&g_p, s, (int16_t)a[1], (int16_t)a[2], (uint16_t)a[3]);
        break;
    case 0x1D050A05u:
        pdos_outline(&g_p, (int16_t)a[0], (int16_t)a[1], (int16_t)a[2], (int16_t)a[3], (uint16_t)a[4]);
        break;
    case 0x1DC4009Au:                                        /* an icon (i, x, y) */
        shape(PDOS_SH_ICON, a[0], a[1], a[2]);
        break;
    case 0x1AEA03BAu:                                        /* a map square, the map's corner at [D4CC], [D75E] */
    case 0x1AEA11D4u: {
        int px = 16 * (a[0] - mr(0xD4CCu)) + 80;
        int py = 16 * (a[1] - mr(0xD75Eu)) + 8;
        if (g_map != NULL && v == 0x1AEA03BAu && g_map->square != NULL) {
            g_map->square(a[0], a[1], &pdos_mn()->page[0], px, py, &g_clip);
        } else if (g_map != NULL && v == 0x1AEA11D4u && g_map->square_unit != NULL) {
            g_map->square_unit(a[0], a[1], &pdos_mn()->page[0], px, py, &g_clip);
        }
        break;
    }
    case 0x1AEA0FB3u:                                        /* (civ, unit, x, y) */
        if (g_map != NULL && g_map->unit != NULL) {
            g_map->unit(a[0], a[1], &pdos_mn()->page[0], a[2], a[3], &g_clip);
        }
        break;
    default:                                                 /* the pointer shown or hidden, the music, .. */
        break;
    }
}

/* the calls that answer; 0 when v is another */
static int ask_hook(Run *q, DosCpu *c, uint32_t v)
{
    int x = (int16_t)dosc_arg(c, DOSC_FAR, 0u);
    int y = (int16_t)dosc_arg(c, DOSC_FAR, 1u);
    int r, civ = -1;
    switch (v) {
    case 0x1AEA134Au:
        r = g_map != NULL ? g_map->terrain(x, y) : 0;
        break;
    case 0x1AEA1458u:
        r = (g_map != NULL && g_map->unit_at != NULL) ? g_map->unit_at(x, y, &civ) : -1;
        r = r >= 0 && r < 128 ? r : -1;
        break;
    case 0x1AEA14E0u:
        r = (g_map != NULL && g_map->unit_civ != NULL) ? g_map->unit_civ(x, y) : -1;
        break;
    case 0x1AEA1585u:
        r = g_map != NULL ? g_map->real(x, y) : 0;
        break;
    case 0x1AEA1836u:                                        /* (terrain, x, y) */
        r = g_map != NULL ? g_map->special(y, (int16_t)dosc_arg(c, DOSC_FAR, 2u)) : 0;
        break;
    case 0x1AEA1942u:
        r = g_map != NULL ? g_map->body(x, y) : 0;
        break;
    case 0x20452098u:                                        /* a key waits */
        r = q->key != -1;
        break;
    case 0x1D050AC9u:
        r = q->key;
        break;
    case 0x1F4D04F7u:
        pdos_truncate(&g_p, g_mem + DS * 16u + (uint16_t)x, (int16_t)y);
        r = x;
        break;
    case 0x145908C6u:
        cat_city_name(x);
        r = 0;
        break;
    default:
        return 0;
    }
    c->ax = (uint16_t)r;
    return 1;
}

/* the byte of the visibility table that the next instruction reads (es:[bx + 740h]) */
static void see(DosCpu *c, int x, int y, int there)
{
    int v = there && g_map != NULL && g_map->seen != NULL ? g_map->seen(x, y) : 0;
    c->mem[dosc_lin(c->es, (uint16_t)(c->bx + 0x740u))] = (uint8_t)v;
}

static int probe_hook(Run *q, DosCpu *c, uint32_t v)
{
    const uint8_t *bp = g_mem + PDOS_RC_SS * 16u + c->bp;
    switch (v & 0xFFFFu) {
    case 0x0643u:
        see(c, le16(bp - 0xC6), le16(bp - 0xD2), 1);
        break;
    case 0x55DFu:
        see(c, g.cx + le16(bp - 0xB6), g.cy + le16(bp - 0xBE), 1);
        break;
    case 0x5AFDu: {
        int k = le16(bp - 0xEA);
        see(c, g.cx + g.rdx[k], g.cy + g.rdy[k], k >= 0 && k < 21);
        break;
    }
    case 0x733Cu:
        see(c, le16(bp - 2), le16(bp - 6), has_dots());
        break;
    case 0x32E0u:
        q->happy = mr(0x70E2u);
        q->unhappy = mr(0x70E4u);
        break;
    case 0x40BAu:
        fill_totals(&g_s);
        break;
    case 0x7045u: {                                          /* OPT-GFX-PC98-04: the PC-98's sprite (OVL01 1000:693E) */
        const PdosShape *b98 = pdos_mn()->p98 != 0u ? pdos_shapes98_building((int16_t)dosc_arg(c, DOSC_FAR, 0u)) : NULL;
        q->b98 = b98 != NULL;
        if (b98 != NULL) {
            (void)pdos_sprite_clipped(&g_p, (int16_t)dosc_arg(c, DOSC_FAR, 1u), (int16_t)dosc_arg(c, DOSC_FAR, 2u), b98);
        }
        break;
    }
    case 0x6F09u:                                            /* [bp-2] is never written there: non-zero (inferred) */
        dosc_w16(c, c->ss, (uint16_t)(c->bp - 2u), 1u);
        return q->kind == RUN_PURE;
    case 0x3D82u:
    case 0x69B6u:
        return q->kind == RUN_PURE;
    case 0x58ACu:
        return q->kind == RUN_SELL;
    default:                                                 /* a cursor goes on, the full recomputation */
        return q->kind != RUN_DRAW;
    }
    return 0;
}

static int city_hook(DosCpu *c, int kind, uint32_t v)
{
    Run *q = (Run *)c->ctx;
    if (kind == DOSC_PROBE) {
        return probe_hook(q, c, v) ? DOSC_WAIT : 0;
    }
    if (kind == DOSC_INT && c->cs == CS_CITY && c->ip == 0x3F7Au) {    /* a city of size 0: the widest food row */
        c->ax = 0x7Fu;
        c->ip = 0x3F7Cu;
        return 0;
    }
    if (kind != DOSC_FAR) {
        return DOSC_LOST;
    }
    if (v == 0x01820134u) {                                  /* a cursor's half done */
        dosc_ret(c, kind, 0u);
        q->mute = 0;
        return q->waits-- > 0 ? 0 : DOSC_WAIT;
    }
    if (!ask_hook(q, c, v) && !q->mute) {
        draw_hook(q, c, v);
    }
    dosc_ret(c, kind, 0u);
    return 0;
}

static void rc_open(DosCpu *c, Run *q, int kind)
{
    memset(q, 0, sizeof *q);
    q->kind = kind;
    q->key = -1;
    pdos_rc_cpu(c, NULL, city_hook, q);
    c->mem = g_mem;
}

/* runs the routine in its frame from `ip`: the address it stopped at, 0 when it did not stop */
static uint16_t rc_run(Run *q, uint16_t ip)
{
    DosCpu c;
    Run q0 = *q;
    int r;
    rc_open(&c, q, q0.kind);
    *q = q0;
    if (ip == 0x0045u) {                                     /* the call itself: (city, mode 1) */
        c.sp = (uint16_t)(FRAME + 6u);
        dosc_w16(&c, c.ss, (uint16_t)(FRAME + 6u), (uint16_t)g.city);
        dosc_w16(&c, c.ss, (uint16_t)(FRAME + 8u), 1u);
        dosc_enter(&c, CS_CITY, ip, 1);
    } else {
        c.bp = FRAME;
        c.sp = FRAME_LOW;
        c.cs = CS_CITY;
        c.ip = ip;
    }
    r = rc_city(&c);
    return r == DOSC_STOP || r == DOSC_WAIT ? c.ip : 0u;
}

static Run run_kind(int kind, int key)
{
    Run q;
    memset(&q, 0, sizeof q);
    q.kind = kind;
    q.key = key;
    return q;
}

/* a session's start: nothing of another city */
static void rc_clear(int city)
{
    memset(g_mem, 0, sizeof g_mem);
    fw(6, city);
    fw(8, 1);
}

/* ---- pure parts (the routine's own computations; any time) -------------------------------------------------------- */
#define NO_CITY 129                         /* a record behind the cities' */

static uint16_t pure(uint16_t ip, DosCpu *c, Run *q, int args)
{
    int i;
    rc_open(c, q, RUN_PURE);
    c->bp = FRAME2;
    c->sp = FRAME2 - 0x110u;
    c->cs = CS_CITY;
    c->ip = ip;
    for (i = 0; i < args; i++) {                             /* a call: bp is made there */
        c->sp = (uint16_t)(c->sp - 2u);
    }
    dosc_w16(c, c->ss, FRAME2 + 6u, NO_CITY);
    return c->sp;
}

int pdos_city_pitch(int size, int width)
{
    DosCpu c;
    Run q;
    uint16_t sp = pure(0x6ED4u, &c, &q, 5);                  /* (city, x, y, specialists, width) */
    g_mem[DS * 16u + CITY_AT(NO_CITY) + 7u] = (uint8_t)size;
    dosc_w16(&c, c.ss, sp, NO_CITY);
    dosc_w16(&c, c.ss, (uint16_t)(sp + 8u), (uint16_t)width);
    dosc_enter(&c, CS_CITY, 0x6ED4u, 1);
    return rc_city(&c) == DOSC_WAIT ? (int16_t)dosc_r16(&c, c.ss, (uint16_t)(c.bp - 8u)) : 1;
}

int pdos_city_icon_step(int total)
{
    DosCpu c;
    Run q;
    (void)pure(0x699Du, &c, &q, 0);
    dosc_w16(&c, c.ss, FRAME2 - 0x10u, (uint16_t)total);
    return rc_city(&c) == DOSC_WAIT ? (int16_t)c.ax : 1;
}

int pdos_city_box_k(int cost, int stored)
{
    DosCpu c;
    Run q;
    (void)pure(0x3D54u, &c, &q, 0);
    mw(CITY_AT(NO_CITY) + 0x0Eu, stored);
    dosc_w16(&c, c.ss, FRAME2 - 0xDEu, (uint16_t)cost);
    return rc_city(&c) == DOSC_WAIT ? (int16_t)c.ax : 1;
}

/* the computation's results of one render, for the self-check */
typedef struct Calc {
    int food, shields, trade;               /* the worked squares' sums, the bonus, the routes (condition 2) */
    int happy, unhappy;                     /* the happiness stages' result */
} Calc;

/* the self-check (condition 2): the transcription's totals against the core's, for the session's city */
static void check(const Snap *s, const Calc *c)
{
    if (s->cur_city != s->city) {
        g_d.stale++;
        return;
    }
    g_d.checks++;
    g_d.mismatch_food += c->food != s->yfood;
    g_d.mismatch_shields += c->shields != s->yshields;
    g_d.mismatch_trade += c->trade != s->ytrade;
    g_d.mismatch_happy += c->happy != s->happy;
    g_d.mismatch_unhappy += c->unhappy != s->unhappy;
}

/* the CHANGE face's phase p (0: its colour 9 -> 14; R:0D12:49EF / 4A16) */
static void blink_apply(uint32_t phase)
{
    Run q = run_kind(RUN_DRAW, -1);
    fw(-0xC0, (int)(~phase & 1u));           /* the program counts first: even is 9 -> 14 */
    (void)rc_run(&q, 0x49E0u);
    g_d.blinks++;
}

/* the program's screen: its parts in its order; 1 when the production must change */
static int screen(const Snap *s, Calc *c)
{
    Run q = run_kind(RUN_DRAW, -1);
    int i;
    (void)rc_run(&q, 0x0045u);               /* the state, the header, the map; the page and the tab are reset there */
    fw(-0xDA, g.page_start);
    fw(-0xCA, g.has_more ? 2 : 0);
    mw(0x2496u, s->panel);
    for (i = 0; i < 4; i++) {
        mw(0x70DAu + 2u * (uint32_t)i, 0);
    }
    fw(-0xEA, 0);                            /* every worked square (its count is no limit here), in index order */
    fw(-0x50, 64);
    (void)rc_run(&q, 0x0D8Bu);
    fw(-8, s->spec);
    fw(-0x50, s->spec);
    (void)rc_run(&q, 0x1357u);
    (void)rc_run(&q, 0x2687u);
    (void)rc_run(&q, 0x283Bu);
    c->food = mr(0x70DAu);
    c->shields = mr(0x70DCu);
    c->trade = mr(0x70DEu);
    mw(0x70E0u, s->lux);                     /* the core's luxury and absent units (condition 3) */
    mw(0x6546u, s->away);
    fw(-0xC0, 0);
    (void)rc_run(&q, 0x2AF2u);
    c->happy = q.happy;
    c->unhappy = q.unhappy;
    g.next_bit = fr(-0xFE);
    g.has_more = (uint8_t)((fr(-0xCA) & 2) != 0);
    g.pitch = fr(-0xF4);
    g.wrows = fr(-0x40);
    g.brows = fr(-0xB4);
    g.ucnt = clamp(fr(-0x4E), 0, N_UIDS);
    for (i = 0; i < g.ucnt; i++) {
        g.uids[i] = fr(-0x74 + 2 * i);
    }
    return fr(-0xC0) != 0;
}

/* the whole DOS screen from the live state into page 0 */
static void render(uint64_t t_us)
{
    Snap *s = &g_s;
    Calc c;
    int must;
    if (!snap(s, g.city)) {
        g_d.no_state++;
        return;
    }
    port_open();
    memset(&c, 0, sizeof c);
    g.size = (int16_t)s->size;
    g.spec = (int16_t)s->spec;
    g.status = (int16_t)s->status;
    g.owner = (int16_t)s->owner;
    g.human = (int16_t)s->human;
    g.cx = (int16_t)s->cx;
    g.cy = (int16_t)s->cy;
    memcpy(g.rdx, s->rdx, sizeof g.rdx);
    memcpy(g.rdy, s->rdy, sizeof g.rdy);
    g.sub_phase = PDOS_NONE;                 /* the cursor's state is the render's (no save under it) */
    fill_state(s);
    must = screen(s, &c);
    check(s, &c);
    if ((g.walls & 2u) != 0u && (g.walls & 1u) != 0u && (s->bld & 0x80u) == 0u) {
        g.fade = 1u;                         /* R:0D12:589B: the City Walls sold, [6B64] = 1 */
    }
    g.walls = (uint8_t)(2u | ((s->bld & 0x80u) != 0u ? 1u : 0u));
    if (must && (s->owner == s->human)) {
        if (!g.must) {
            g.blink.t0_us = t_us;            /* the blink's own grid from the render that found it (M1) */
            g.must = 1u;
        }
        g.blink_phase = PDOS_NONE;
    } else {
        g.must = 0u;
    }
    g.drawn = 1u;
    g_d.renders++;
    pdos_compose_note_n_drawn();
    log_step("city_draw", "R:0D12:0483", (int32_t)g_d.renders, t_us);
    pdos_city_advance(t_us);
}

/* ---- the sub-modes' cursors (R:0D12:4FFF.., 522A.., 53D2..) ------------------------------------------------------ */
/* phase p of the sub-mode's cursor: even the first half (hidden / recoloured / outlined), odd the second */
static void sub_apply(uint32_t p)
{
    Run q = run_kind(RUN_DRAW, -1);
    uint16_t ip;
    port_open();
    fw(-0x106, g.sub_i);
    q.waits = (int)(p & 1u);                                 /* the second half: the first passed unseen */
    q.mute = q.waits;
    switch (g.sub) {
    case SUB_UNIT:
        ip = 0x504Bu;
        if (g.ucnt <= 0) {
            return;
        }
        break;
    case SUB_SELL:
        ip = 0x5230u;
        if (g.brows <= 0) {
            return;
        }
        break;
    case SUB_MAP:
        fw(-0xB6, g.p_dx);
        fw(-0xBE, g.p_dy);
        ip = 0x53EDu;
        break;
    default:
        return;
    }
    (void)rc_run(&q, ip);
    g_d.blinks++;
}

/* the cursor's second half drawn back (its square restored, the row's colour back, the unit drawn) */
static void sub_restore(void)
{
    if (g.sub != SUB_NONE && g.sub_phase != PDOS_NONE && (g.sub_phase & 1u) == 0u) {
        sub_apply(g.sub_phase + 1u);
    }
    g.sub_phase = PDOS_NONE;
}

void pdos_city_advance(uint64_t now_us)
{
    uint32_t p;
    if (!g.active || !g.shown || !g.drawn) {
        return;
    }
    if (g.sub != SUB_NONE) {
        p = pdos_frames_done(&g.sub_grid, now_us) / 10u;
        if (p != g.sub_phase) {
            if (g.sub_phase == PDOS_NONE || ((p ^ g.sub_phase) & 1u) != 0u) {
                sub_apply(p);
                pdos_compose_note_n_drawn();
            }
            g.sub_phase = p;
        }
        return;
    }
    if (g.must) {
        p = pdos_frames_done(&g.blink, now_us) / 10u;
        if (p != g.blink_phase) {
            if (g.blink_phase == PDOS_NONE || ((p ^ g.blink_phase) & 1u) != 0u) {
                port_open();
                if (g.blink_phase == PDOS_NONE && (p & 1u) != 0u) {
                    /* the face is the render's 9: an odd phase leaves it */
                } else {
                    blink_apply(p);
                }
                pdos_compose_note_n_drawn();
            }
            g.blink_phase = p;
        }
    }
}

/* ---- the shadow owner "city" (draft B 7.5) --------------------------------------------------------------------- */
/* extension D7o (a D7d follow-up, row 97): a bitmap made inside a DrawTile on the screen's ports while it shows */
static int tile_made(uint16_t key)
{
    unsigned i;
    if (!g.tile_open || !g.shown) {
        return 0;
    }
    for (i = 0u; i < g.ntile_bmp; i++) {
        if (g.tile_bmp[i] == key) {
            return 1;
        }
    }
    return 0;
}

static int own_claim(uint8_t kind, uint16_t key, int32_t dev_w, int32_t dev_h, int rule_set, PdosShadowRes *res,
                     void **sctx, void *ctx)
{
    int32_t w = pdos_shadow_logical_size(dev_w);
    int32_t h = pdos_shadow_logical_size(dev_h);
    (void)ctx;
    if (rule_set != PDOS_RS_DOS || !g.active || key == 0u) {
        return 0;
    }
    if (kind == PDOS_SK_WINDOW && key == g.wnd) {
        *sctx = &g_mark_wnd;
    } else if (kind == PDOS_SK_BITMAP && (key == g.bmp_scr || key == g.bmp_ovl)) {
        *sctx = &g_mark_port;
    } else if (kind == PDOS_SK_BITMAP && tile_made(key)) {
        return -1;                          /* extension D7o: a DrawTile's buffer on the screen's ports (copied in from
                                               the port, composed as raw bits, copied back, deleted inside the call,
                                               never shown after the screen: docs/ext-D7o-record.md): no DOS
                                               counterpart, no shadow (pdos_shadow.h) */
    } else {
        return 0;
    }
    res->res = PDOS_RES_LOGICAL;
    res->w = w < 1 ? 1 : w;
    res->h = h < 1 ? 1 : h;
    return 1;
}

int pdos_city_owns(struct PdosShadow *s)
{
    void *m = s != NULL ? pdos_shadow_ctx(s) : NULL;
    return m != NULL && (m == (void *)&g_mark_wnd || m == (void *)&g_mark_port);
}

static int own_draw(PdosShadow *s, const struct ObsDraw *d, void *ctx)
{
    (void)s;
    (void)d;
    (void)ctx;
    g_d.draws++;                                     /* the core's composition: the DOS screen is drawn instead */
    return 1;
}

static int own_copy(PdosShadow *dst, PdosShadow *src, const struct ObsDraw *d, void *ctx)
{
    (void)src;
    (void)ctx;
    g_d.copies++;
    if (dst != NULL && pdos_shadow_ctx(dst) == (void *)&g_mark_wnd && d->rop == ROP_SRCCOPY && g.active &&
        g.shown) {
        sub_restore();
        render(g_now_us);                            /* CopyPortToWindow: the core's screen is complete */
    }
    return 1;
}

static const PdosShadowHooks g_hooks = {(uint8_t)PDOS_RSBIT(PDOS_RS_DOS), own_claim, own_draw, own_copy, NULL, NULL};

/* ---- the session ------------------------------------------------------------------------------------------------- */
static void set_rows(int on)
{
    pdos_scene_set_ready(ROW_CITY, on ? 1 : (int)g.ready97);
    pdos_scene_set_ready(ROW_PICTURE, on ? 1 : (int)g.ready25);
}

static void begin(const ObsProbe *p, int city)
{
    int d = pdos_scene_depth();
    const PdosSceneRow *top = pdos_scene_top();
    memset(&g, 0, sizeof g);
    g.active = 1u;
    rc_clear(city);
    g.opening = 1u;
    g.city = (int16_t)city;
    g.level97 = (int16_t)((top != NULL && top->row == ROW_CITY) ? d - 1 : -1);
    g.ready97 = (uint8_t)pdos_scene_is_ready(ROW_CITY);
    g.ready25 = (uint8_t)pdos_scene_is_ready(ROW_PICTURE);
    g.sub_phase = PDOS_NONE;
    g.blink_phase = PDOS_NONE;
    g_d.sessions++;
    log_step("city", "R:0D12:0045", city, p->t_us);
}

static void end(uint64_t t_us)
{
    int kind = g.fade ? PDOS_EXIT_1B44 : PDOS_EXIT_NONE;
    if (!g.active) {
        return;
    }
    if (g.shown) {
        set_rows(0);
    }
    pdos_fx_exit_set(kind);                          /* the return trigger follows (R:0D12:5CC2, R:0ADE:03EA) */
    g_d.ends++;
    log_step("city_end", "R:0D12:5CC2", kind, t_us);
    memset(&g, 0, sizeof g);
    g.level97 = -1;
}

/* the session's start of its screen on page 0: the play palette, page 0 black (R:0D12:04A2) */
static void show_start(void)
{
    PdosPort *p0 = pdos_mach_port(pdos_mn(), 0);
    pdos_dac_copy_range(&pdos_mn()->dac, &pdos_ma()->dac, 0, 255);   /* PDOS_PAL_KEEP: the play palette */
    if (p0 != NULL) {
        pdos_fill_rect(p0, 0, 0, PDOS_N_W, PDOS_N_H, 0u);
    }
    pdos_compose_note_n_drawn();
}

/* a level of the session: its ProcessCity row or a recomputation's above it (ProcessCity(city, -1) from the screen's
 * handlers), or a row bound to the city window */
static int mine(int l, const PdosSceneRow *r)
{
    return (r != NULL && r->row == ROW_CITY && g.level97 >= 0 && l >= g.level97) ||
           (g.wnd != 0u && pdos_scene_hwnd_at(l) == g.wnd);
}

void pdos_city_sync(uint64_t t_us)
{
    int d, l;
    int want = 0;
    if (!g.active) {
        return;
    }
    d = pdos_scene_depth();
    for (l = d - 1; l >= 0; l--) {                   /* every non-R level down to the session's is the session's */
        const PdosSceneRow *r = pdos_scene_at(l);
        if (r != NULL && r->cls == PDOS_R) {
            continue;
        }
        want = mine(l, r);
        if (!want || l <= g.level97 || g.level97 < 0) {
            break;
        }
    }
    if (want == (int)g.shown) {
        return;
    }
    g.shown = (uint8_t)want;
    set_rows(want);
    if (want) {
        if (g.drawn) {
            render(t_us);                            /* back from a scene over it: page 0 shows that scene */
        } else {
            show_start();
        }
    }
}

void pdos_city_on_probe(const ObsProbe *p)
{
    g_now_us = p->t_us;
    if (p->id == OBS_P_CompositeTileToBuffer) {
        return;                                      /* MODERN-02b's probe inside the DrawTile (DrawTileImpl 11A8:1333,
                                                        104A): not its end, nothing of the city screen */
    }
    g.tile_open = 0u;                                /* extension D7o: a DrawTile's events end at the next probe */
    g.ntile_bmp = 0u;
    if (p->phase == OBS_ENTER && p->id == OBS_P_DrawTile && g.active && g.shown) {
        uint32_t port = arg32(p, 1u);                /* DrawTile(hTile, port far, x, y, transparent) */
        int ok = 1;
        uint16_t h = port != 0u ? (uint16_t)rd16(at(port, OF_PORT_BITMAP), &ok) : 0u;
        if (ok && h != 0u && (h == g.bmp_scr || h == g.bmp_ovl)) {
            g.tile_open = 1u;                        /* extension D7o: on the screen's or the overlay's port */
        }
        return;
    }
    if (p->phase == OBS_ENTER) {
        if (p->id == OBS_P_ProcessCity) {
            if (g.active) {
                g.nest++;                            /* a recomputation inside the session (mode -1) */
            } else if (arg16(p, 1u) == 1) {
                begin(p, arg16(p, 0u));
            }
            return;
        }
        if (!g.active) {
            return;
        }
        if (p->id == OBS_P_GR_PortOpen) {
            if (p->ra == RA_SCREEN_PORT) {
                g.port_scr = arg32(p, 0u);
                g.in_port = 1u;
            } else if (p->ra == RA_OVERLAY_PORT) {
                g.port_ovl = arg32(p, 0u);
                g.in_port = 2u;
            }
        } else if (p->id == OBS_P_ShowCityView || p->id == OBS_P_PromptCityName) {
            g.fade = 1u;                             /* [6B64] = 1: R:0D12:4FE3 (VIEW), R:0D12:56BF (RENAME) */
        }
        return;
    }
    if (p->phase != OBS_EXIT || !g.active) {
        return;
    }
    switch (p->id) {
    case OBS_P_GR_DialogOpen:
        if (p->ra == RA_OPEN_DLG) {
            g.opening = 0u;
        }
        break;
    case OBS_P_GR_PortOpen:
        if (p->ra == RA_SCREEN_PORT || p->ra == RA_OVERLAY_PORT) {
            uint32_t port = p->ra == RA_SCREEN_PORT ? g.port_scr : g.port_ovl;
            int ok = 1;
            uint16_t h = port != 0u ? (uint16_t)rd16(at(port, OF_PORT_BITMAP), &ok) : 0u;
            if (ok && h != 0u) {                     /* the port's bitmap (the one its creation named, else) */
                if (p->ra == RA_SCREEN_PORT) {
                    g.bmp_scr = h;
                } else {
                    g.bmp_ovl = h;
                }
            }
            g.in_port = 0u;
        }
        break;
    case OBS_P_ProcessCity:
        OBS_AT_EXIT(OBS_P_ProcessCity);
        if (g.nest > 0) {
            g.nest--;
        } else {
            end(p->t_us);                            /* the screen's ProcessCity returned */
        }
        break;
    default:
        break;
    }
}

void pdos_city_on_event(const ObsEvent *e)
{
    g_now_us = e->t_us;
    if (!g.active) {
        return;
    }
    switch (e->type) {
    case OBS_BITMAP:
        if (g.tile_open && e->u.bmp.op == OBS_BMP_CREATE && e->u.bmp.hbmp != 0u && g.ntile_bmp < 4u) {
            g.tile_bmp[g.ntile_bmp++] = e->u.bmp.hbmp;   /* extension D7o: made by a DrawTile on the screen's ports */
        }
        if (g.in_port != 0u && e->u.bmp.op == OBS_BMP_CREATE && e->u.bmp.hbmp != 0u) {
            if (g.in_port == 1u) {
                g.bmp_scr = e->u.bmp.hbmp;           /* claimed before any drawing inside GR_PortOpen */
            } else {
                g.bmp_ovl = e->u.bmp.hbmp;
            }
        }
        break;
    case OBS_DLG_CREATE:
        if (g.opening && e->hwnd != 0u && e->u.create.tmpl == TMPL_CITY && g.wnd == 0u) {
            g.wnd = e->hwnd;                         /* the city window (GR_DialogOpen(0x94) at 1030:00F3) */
        }
        break;
    case OBS_WND_CREATE:
        if (e->hwnd != 0u && e->hwnd == g.wnd) {
            end(e->t_us);                            /* a recycled handle: the city's window is gone */
        }
        break;
    case OBS_WND_DESTROY:
        if (e->hwnd != 0u && e->hwnd == g.wnd) {
            end(e->t_us);                            /* GR_DialogClose 1030:78D9: the screen left */
        }
        break;
    default:
        break;
    }
}

int pdos_city_shown(void)
{
    return g.active && g.shown;
}

int pdos_city_pointer_hidden(void)
{
    return pdos_city_shown() && g.sub != SUB_NONE;
}

uint16_t pdos_city_wnd(void)
{
    return pdos_city_shown() ? g.wnd : 0u;
}

void pdos_city_reset(void)
{
    if (g_q.read == NULL) {
        pdos_city_set_query(NULL);
    }
    memset(&g, 0, sizeof g);
    g.level97 = -1;
    memset(&g_d, 0, sizeof g_d);
    g_now_us = 0u;
    (void)pdos_shadow_hooks("city", &g_hooks, NULL);
}

const PdosCityDiag *pdos_city_diag(void)
{
    return &g_d;
}

/* " name value" appended at g_line[at] (no stdio: the include rule of gen/dos/registry.py) */
static size_t line_field(size_t at_, const char *name, uint32_t v)
{
    char digits[10];
    size_t n = 0u;
    if (at_ + 1u < sizeof g_line) {
        g_line[at_++] = ' ';
    }
    while (*name != '\0' && at_ + 1u < sizeof g_line) {
        g_line[at_++] = *name++;
    }
    if (at_ + 1u < sizeof g_line) {
        g_line[at_++] = ' ';
    }
    do {
        digits[n++] = (char)('0' + (int)(v % 10u));
        v /= 10u;
    } while (v != 0u && n < sizeof digits);
    while (n > 0u && at_ + 1u < sizeof g_line) {
        g_line[at_++] = digits[--n];
    }
    g_line[at_] = '\0';
    return at_;
}

const char *pdos_city_diag_line(void)
{
    size_t a = 4u;
    memcpy(g_line, "city", 5u);
    a = line_field(a, "sessions", g_d.sessions);
    a = line_field(a, "ends", g_d.ends);
    a = line_field(a, "renders", g_d.renders);
    a = line_field(a, "draws", g_d.draws);
    a = line_field(a, "copies", g_d.copies);
    a = line_field(a, "blinks", g_d.blinks);
    a = line_field(a, "checks", g_d.checks);
    a = line_field(a, "mismatch_food", g_d.mismatch_food);
    a = line_field(a, "mismatch_shields", g_d.mismatch_shields);
    a = line_field(a, "mismatch_trade", g_d.mismatch_trade);
    a = line_field(a, "mismatch_happy", g_d.mismatch_happy);
    a = line_field(a, "mismatch_unhappy", g_d.mismatch_unhappy);
    a = line_field(a, "no_state", g_d.no_state);
    a = line_field(a, "stale", g_d.stale);
    a = line_field(a, "keys", g_d.keys);
    a = line_field(a, "presses", g_d.presses);
    a = line_field(a, "views", g_d.views);
    (void)line_field(a, "refused", g_d.refused);
    return g_line;
}

/* ---- input (I-city; R:0D12:4A4E..5CCF) --------------------------------------------------------------------------- */
#define VK_RETURN_ 0x0Du
#define VK_ESCAPE_ 0x1Bu
#define VK_SPACE_ 0x20u
#define VK_PRIOR_ 0x21u
#define VK_NEXT_ 0x22u
#define VK_END_ 0x23u
#define VK_HOME_ 0x24u
#define VK_LEFT_ 0x25u
#define VK_UP_ 0x26u
#define VK_RIGHT_ 0x27u
#define VK_DOWN_ 0x28u
#define VK_NUMPAD0_ 0x60u
#define VK_NUMPAD9_ 0x69u

void pdos_city_map_point(int dx, int dy, int16_t *x, int16_t *y)
{
    *x = (int16_t)(140 + 15 * (dx + 2));             /* (x - 133) / 15 - 2 = dx (1030:656A) */
    *y = (int16_t)(34 + 15 * (dy + 2));              /* (y - 27) / 15 - 2 = dy */
}

void pdos_city_unit_point(int n, int16_t *x, int16_t *y)
{
    *x = (int16_t)(168 + (45 * (n % 6)) / 2);        /* ((x * 16) / 10 - 250) / 36 = n % 6 (1030:63D1) */
    *y = (int16_t)(116 + 20 * (n / 6));              /* ((y * 16) / 10 - 170) / 32 = n / 6 */
}

void pdos_city_list_point(int r, int16_t *x, int16_t *y)
{
    *x = 260;                                        /* x 215..318 (1030:611E) */
    *y = (int16_t)((15 * r + 7) / 2);                /* y * 160 / 100 / 12 = r (1030:6160) */
}

static void out_key(PdosCityIn *out, int c)
{
    out->act = (uint8_t)PDOS_CITY_KEY;
    out->key = (uint8_t)c;
}

static void out_click(PdosCityIn *out, int16_t x, int16_t y)
{
    out->act = (uint8_t)PDOS_CITY_CLICK;
    out->x = x;
    out->y = y;
}

/* DOS's re-display without the core (R:0D12:12C2 for a view action): the screen again from the state */
static void view_render(uint64_t t_us)
{
    g_d.views++;
    if (g.shown) {
        sub_restore();
        render(t_us);
    }
}

static void sub_start(int sub, uint64_t t_us)
{
    g.sub = (uint8_t)sub;
    g.sub_grid.t0_us = t_us;
    g.sub_phase = PDOS_NONE;
    g_d.views++;
    pdos_city_advance(t_us);
}

static void sub_end(void)
{
    sub_restore();
    g.sub = SUB_NONE;
}

/* the sale of building bit b (the program's choice) as the core's list click */
static void sell(int b, PdosCityIn *out)
{
    int16_t x, y;
    int row = 0;
    int j;
    for (j = 0; j < b; j++) {
        row += (int)((g_s.bld >> j) & 1u);
    }
    for (j = 1; j <= 0x15; j++) {
        row += g_s.wcity[j] == g.city;
    }
    if (g_s.scroll_up_off != 1 || row >= 12) {
        g_d.refused++;                       /* the core's list not at its top, or the row past its 12 */
        return;
    }
    pdos_city_list_point(row, &x, &y);
    out_click(out, x, y);
}

/* the DOS key word of a key: the scan code in the high byte for a key without a character (R:1D05:0AC9) */
static int dos_key(unsigned vk, int c)
{
    static const struct { uint8_t vk; uint16_t word; } k[] = {
        {VK_HOME_, 0x4700}, {VK_UP_, 0x4800}, {VK_PRIOR_, 0x4900}, {VK_LEFT_, 0x4B00}, {VK_RIGHT_, 0x4D00},
        {VK_END_, 0x4F00}, {VK_DOWN_, 0x5000}, {VK_NEXT_, 0x5100}, {VK_RETURN_, 0x0D}, {VK_ESCAPE_, 0x1B},
        {VK_SPACE_, 0x20}};
    unsigned i;
    for (i = 0u; i < sizeof k / sizeof k[0]; i++) {
        if (k[i].vk == vk && (c == 0 || c < ' ' + 1 || g.sub != SUB_NONE)) {
            return k[i].word;
        }
    }
    if (c == 0 || (vk > VK_NUMPAD0_ && vk <= VK_NUMPAD9_ && vk != VK_NUMPAD0_ + 5u)) {
        return 0x7F00;                       /* NumLock's keypad digits: BIOS words, unhandled */
    }
    return c;
}

/* the core's input for the address where the program's decision ended */
static void decide(uint16_t ip, int key, uint64_t t_us, PdosCityIn *out)
{
    static const char tabkey[4] = {'i', 'h', 'm', 'v'};
    int16_t x, y;
    int i;
    switch (ip) {
    case 0x4AC9u:                                            /* Auto Production (the core lowers its keys) */
        out_key(out, 'a');
        return;
    case 0x4BF7u:                                            /* BUY */
        out_key(out, 'b');
        return;
    case 0x4EA0u:                                            /* CHANGE */
        out_key(out, 'c');
        return;
    case 0x4FAFu:                                            /* a tab: [2496]; the page keeps the old until drawn */
        i = clamp(mr(0x2496u), 0, 3);
        mw(0x2496u, g_s.panel);
        out_key(out, tabkey[i]);
        g.fade = (uint8_t)(i == 3 ? 1 : g.fade);
        return;
    case 0x56A6u:                                            /* RENAME */
        out_key(out, 'r');
        g.fade = 1u;
        return;
    case 0x5342u:                                            /* a specialist's digit */
        out_key(out, key);
        return;
    case 0x504Bu:                                            /* the unit cursor, at the first unit without orders */
        g.sub_i = fr(-0x106);
        if (g.sub_i >= g.ucnt) {
            g.sub_i = 0;
        }
        sub_start(SUB_UNIT, t_us);
        return;
    case 0x5230u:
        g.sub_i = fr(-0x106);
        sub_start(SUB_SELL, t_us);
        return;
    case 0x53EDu:
        g.p_dx = fr(-0xB6);
        g.p_dy = fr(-0xBE);
        g.fade = 1u;                                         /* R:0D12:54A1: [6B64] = 1 */
        sub_start(SUB_MAP, t_us);
        return;
    case 0x5661u:                                            /* MORE */
    case 0x570Du:
        g.page_start = fr(-0xDA);
        view_render(t_us);
        return;
    case 0x57A5u:                                            /* a sale */
        sell(fr(-0xBC), out);
        return;
    case 0x5953u:                                            /* too small for specialists: the core's message */
        out_click(out, 10, 10);
        return;
    case 0x5911u:
        i = fr(-0xEA);
        out_key(out, i >= 9 ? '#' : '1' + i);
        return;
    case 0x59CDu:                                            /* a present unit */
        pdos_city_unit_point(fr(-0x106), &x, &y);
        out_click(out, x, y);
        return;
    case 0x5B13u:                                            /* a square of the map */
        pdos_city_map_point(fr(-0xF6), fr(-0xFC), &x, &y);
        out_click(out, x, y);
        return;
    case 0x5CB7u:                                            /* the full recomputation */
    case 0x045Fu:
        out_key(out, '#');
        return;
    default:                                                 /* R:0D12:5CC2: the screen left */
        out->act = (uint8_t)PDOS_CITY_EXIT;
        return;
    }
}

static void key_decide(unsigned vk, unsigned ch, uint64_t t_us, PdosCityIn *out)
{
    Run q;
    uint16_t ip;
    int i, bit;
    int c = (int)(ch & 0xFFu);
    memset(out, 0, sizeof *out);
    if (!pdos_city_shown()) {
        return;
    }
    g_d.keys++;
    vk &= 0xFFu;
    if (g.owner != g.human) {
        out->act = (uint8_t)PDOS_CITY_EXIT;          /* R:0D12:5CBD: R:1459:0918, any key */
        return;
    }
    q = run_kind(RUN_INPUT, dos_key(vk, c));
    mw(0xDB3Au, 0);                                  /* no button */
    mw(0xDB3Cu, 0);
    mw(0xDB3Eu, 0);
    fw(-0xB8, 0);                                    /* no map cursor */
    fw(-0x106, g.sub_i);
    if (g.sub == SUB_UNIT) {
        ip = rc_run(&q, 0x50D2u);
        i = fr(-0x106);
        sub_restore();                               /* (at the old cell) */
        g.sub_i = (int16_t)i;
        if (ip == 0x51FEu) {                         /* Escape */
            sub_end();
            view_render(t_us);
            return;
        }
        if (ip == 0x5171u && g.sub_i >= 0 && g.sub_i < g.ucnt) {
            int16_t x, y;
            pdos_city_unit_point(g.sub_i, &x, &y);
            out_click(out, x, y);                    /* the unit woken */
        }
        pdos_city_advance(t_us);
        return;
    }
    if (g.sub == SUB_SELL) {
        q.kind = RUN_SELL;
        fw(-0xEA, g.sub_i);                          /* (the program takes a stale word here for a key but up, down) */
        fw(-0xF0, 's');                              /* the key that began it: Escape goes on with it, unhandled */
        ip = rc_run(&q, 0x52B5u);
        i = fr(-0x106);
        bit = fr(-0xBC);
        sub_restore();
        if (ip == 0x5230u) {
            g.sub_i = (int16_t)i;
            pdos_city_advance(t_us);
            return;
        }
        sub_end();
        if (ip == 0x57A5u) {
            sell(bit, out);
        } else if (ip != 0x58ACu) {                  /* 58AC: nothing sold */
            out->act = (uint8_t)PDOS_CITY_EXIT;
        }
        return;
    }
    if (g.sub == SUB_MAP) {
        int dx, dy;
        fw(-0xB6, g.p_dx);
        fw(-0xBE, g.p_dy);
        ip = rc_run(&q, 0x54B4u);
        if (ip == 0x53EDu) {
            dx = fr(-0xB6);
            dy = fr(-0xBE);
            if (dx != g.p_dx || dy != g.p_dy) {      /* moved: the blink from here */
                sub_restore();
                g.p_dx = (int16_t)dx;
                g.p_dy = (int16_t)dy;
                g.sub_grid.t0_us = t_us;
                pdos_city_advance(t_us);
            }
            return;
        }
        if (ip == 0x5636u) {                         /* Escape: the full recomputation */
            sub_end();
            out_key(out, '#');
            return;
        }
        sub_restore();                               /* the square toggled (the mode stays) */
        decide(ip, c, t_us, out);
        return;
    }
    decide(rc_run(&q, 0x4A4Eu), c, t_us, out);
}

void pdos_city_key(unsigned vk, unsigned ch, uint64_t t_us, PdosCityIn *out)
{
    key_decide(vk, ch, t_us, out);
    out->rep = (uint8_t)(pdos_city_shown() && g.sub != SUB_NONE);   /* the BIOS typematic in a DOS cursor */
}

void pdos_city_press(int right, int32_t x, int32_t y, uint64_t t_us, PdosCityIn *out)
{
    Run q;
    memset(out, 0, sizeof *out);
    if (!pdos_city_shown()) {
        return;
    }
    g_d.presses++;
    if (g.owner != g.human) {
        out->act = (uint8_t)PDOS_CITY_EXIT;          /* R:0D12:5CBD: any button */
        return;
    }
    if (g.sub != SUB_NONE) {
        return;                                      /* the sub-modes poll no mouse */
    }
    q = run_kind(RUN_INPUT, -1);
    mw(0xDB3Au, right ? 2 : 1);
    mw(0xDB3Cu, (int)x);
    mw(0xDB3Eu, (int)y);
    fw(-0xB8, 0);
    decide(rc_run(&q, 0x4A4Eu), 0, t_us, out);
}
