/*
 * pdos_scn_leader.glue.c - the DOS leader screen (pdos_scn_leader.h; extension D7k).  Portable C.
 *
 * This is civ64's own part: the core's audience followed, its state given to the program, the store's pictures, the
 * sprites' drawing, the counters.  The screen itself (which files, which rectangles of them, the slots, every place, the
 * order, when a frame is drawn) is the program's own code: O6:1D2B, 21AC and 2362 recompiled from the builder's CIV.EXE,
 * and on the PC-98 driver the PC-98's OVL08 1000:2210, 20F2 and 2424 with its tables (recomp/editions16.py;
 * pdos_scn_leader.spec.py).
 */
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "observe.h"
#include "pdos_assets.h"
#include "pdos_common.h"
#include "pdos_compose.h"
#include "pdos_draw.h"
#include "pdos_ega.h"
#include "pdos_fontmap.h"
#include "pdos_fx.h"
#include "pdos_p98.h"                                /* OPT-GFX-PC98-05 */
#include "pdos_p98st.h"
#include "pdos_pal.h"
#include "pdos_prov.h"
#include "pdos_registry.h"
#include "pdos_scene.h"
#include "pdos_scn_leader.h"
#include "pdos_shadow.h"
#include "pdos_shapes98.h"
#include "pdos_tl.h"
#include "pdos_ui.h"
#include "w16_obs.h"

#include "../../recomp/editions/pdos_scnrc.h"

#if defined(CIV_NO_EDITION) || defined(CIV_NO_DOS)
SC_NO_PROGRAM(rc_leader)
static const uint8_t g_names[0x48] = {0u};
#endif
#if defined(CIV_NO_EDITION) || defined(CIV_NO_PC98)
SC_NO_PROGRAM(rc_leader98)
static const uint8_t g_ds98[0x258] = {0u};
static const uint8_t g_court98[PDOS_LEADER_PORTRAITS98] = {0u};
#endif
/*@RECOMP*/

/* the scene rows (DOS-PROFILE.md 1.2, 1.3) */
#define ROW_DIALOG 19u                      /* dialog 142: the leader window (GR_DialogOpen 1160:2251) */
#define ROW_AUDIENCE 100u                   /* HoldDiplomaticAudience 1160:0000 (extension D7k: its whole span) */
#define TMPL_LEADER 142u

/* the call sites (return addresses) of the core's leader functions (core/seg045_1160_p2_r.c, seg045_1160_p2.c) */
#define RA_LOAD 0x1160225Fu                 /* LoadLeaderScreen(civ) in RequestLeaderAudience, 1160:225C */
#define RA_PIC_KING 0x11602AAAu             /* GR_PicRead(500 + portrait, 48h, temporary port), 1160:2AA5 */
#define RA_PIC_COURT 0x11602BB5u            /* GR_PicRead(400 + GetCourtStyle, 98h, &g_leaderPort), 1160:2BB0 */
#define RA_COPY_ATT 0x11603061u             /* DrawLeaderAnimationFrame: CopyPortToWindow, an attendant, 1160:305C */
#define RA_COPY_UPPER 0x1160317Fu           /* the upper expression, 1160:317A */
#define RA_COPY_LOWER 0x11603246u           /* the lower expression, 1160:3241 */
#define FRAME_RECT_BP 0x16                  /* the copies' rectangle FR_PTR(bp, -22): the frame's bp = it + 16h */
#define FRAME_ARG_UPPER 6                   /* DrawLeaderAnimationFrame(upper, lower, attendant frame) at bp + 6, */
#define FRAME_ARG_LOWER 8                   /* + 8 and + 0Ah (CX_CHK16 of core/seg045_1160_p2.c) */
#define FRAME_ARG_ATT 0x0A

/* the core's globals (claude/src; core/gen/civ_layout.h) */
#define VA_LEADER_CIV 0x13780058u           /* g_leaderCiv */
#define VA_PLAYER_CIV_ID 0x12D84454u        /* g_playerCivId[8] (int): the slot's tribe id 0..15 */
#define VA_CIV_RANK 0x12D83E9Eu             /* g_civRank[8] (int) */
#define VA_LEADER_MOOD 0x1358000Au          /* g_leaderMood: -1 outside an audience */
#define VA_LEADER_PORT 0x13780014u          /* g_leaderPort (a GrPort) */
#define OF_PORT_BITMAP 0x1Au                /* a GrPort's graf hBitmap (pdos_shadow.h, D6a) */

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

static const PdosPic *def_pic(int file)
{
    return pdos_assets_status() == PDOS_OK ? pdos_pic(file) : NULL;
}

static PdosLeaderQ g_q = {def_read, def_pic, pdos_table_u16, pdos_table_u8};

void pdos_leader_set_query(const PdosLeaderQ *q)
{
    g_q.read = def_read;
    g_q.pic = def_pic;
    g_q.u16 = pdos_table_u16;
    g_q.u8 = pdos_table_u8;
    if (q != NULL) {
        if (q->read != NULL) {
            g_q.read = q->read;
        }
        if (q->pic != NULL) {
            g_q.pic = q->pic;
        }
        if (q->u16 != NULL) {
            g_q.u16 = q->u16;
        }
        if (q->u8 != NULL) {
            g_q.u8 = q->u8;
        }
    }
}

/* ---- state ------------------------------------------------------------------------------------------------------- */
enum { PH_NONE = 0, PH_LOADING, PH_SHOWN };
static struct {
    uint8_t phase;                          /* PH_*: LoadLeaderScreen's entry to the window's show, then shown */
    uint8_t hidden;                         /* the DOS pointer hidden */
    uint8_t ready19;                        /* the rows' readiness before the scene (restored at its end) */
    uint8_t ready100;
    int8_t last;                            /* DGROUP:67E8: the attendant frame drawn last, -1 none */
    int16_t core_portrait;                  /* the core's picture - 500 (GR_PicRead 1160:2AA5), -1 unknown */
    uint16_t wnd;                           /* the leader window (dialog 142), 0 none */
    uint16_t bmp;                           /* the leader port's bitmap, 0 none (followed when it is replaced) */
    PdosLeaderScene sc;
} g;
static PdosLeaderDiag g_d;
static struct {                             /* OPT-GFX-PC98-05: the PC-98 files of the screen composed */
    uint8_t ok;
    int8_t p;                               /* the PC-98's portrait */
    int8_t v;                               /* its court */
    PdosP98Spc govt, king, kinga;
} g98;
static char g_line[512];
static void (*g_log)(void *ctx, const struct PdosLogStep *s);
static void *g_log_ctx;

static void log_step(const char *op, const char *dos, int32_t arg, uint64_t t_us)
{
    PdosLogStep s;
    if (g_log == NULL) {
        return;
    }
    s.op = op;
    s.dos = dos;
    s.seq = (uint8_t)PDOS_SEQ_INTRO;        /* no timeline of its own (TS): a probe step, as the palace's */
    s.frame = 0u;
    s.us = t_us;
    s.arg = arg;
    g_log(g_log_ctx, &s);
}

/* ---- reads ------------------------------------------------------------------------------------------------------- */
static uint16_t rd16(uint32_t vptr, int *ok)
{
    uint8_t b[2] = {0u, 0u};
    if (g_q.read(vptr, b, 2u) != 2u) {
        *ok = 0;
        return 0u;
    }
    return (uint16_t)(b[0] | (b[1] << 8));
}

static uint32_t at(uint32_t vptr, uint32_t off)
{
    return (vptr & 0xFFFF0000u) | ((vptr + off) & 0xFFFFu);
}

static int16_t arg16(const ObsProbe *p, unsigned i, int *ok)
{
    return (int16_t)rd16(at(p->arg_base, 2u * i), ok);
}

static uint32_t arg32(const ObsProbe *p, unsigned i, int *ok)
{
    uint32_t lo = rd16(at(p->arg_base, 2u * i), ok);
    uint32_t hi = rd16(at(p->arg_base, 2u * i + 2u), ok);
    return lo | (hi << 16);
}

/* ---- the program's runs -------------------------------------------------------------------------------------------- */
#define CIVS_TRIBE 0xD7F4u                  /* DOS's words by civilization: tribe, government, rank */
#define CIVS_GOVERNMENT 0xDEFCu
#define CIVS_RANK 0x803Cu
#define D_VGA 0xD762u
#define D_LAST 0x67E8u                      /* the attendant frame drawn last */
#define D_FRAMES 0x67FAu                    /* the frames are cut */
#define D_MODERN 0x67EEu
#define D_CIV 0x67F2u
#define D_PORTRAIT 0x67F8u
#define D_TABLES 0x640Au                    /* the segment of the places' tables, and the tables in it */
#define T_FACE_X 0x10u
#define T_FACE_Y 0x48u
#define T_ATTEND_X 0x80u
#define T_ATTEND_Y 0xF0u
#define D_PORTRAITS 0x3938u                 /* by tribe */
#define D_SLOT_X 0x3AFEu
#define D_NAMES 0x3AD8u                     /* the files' names, the slots' places among them */
#define N_DATA 0x38FAu                      /* the PC-98's: its tables from here, by tribe first */
#define N_CIVS_RANK 0x8BBAu
#define N_LAST 0x78EEu
#define N_CIV 0x78F8u
#define N_PORTRAIT 0x78FEu
#define N_FRAMES 0x7900u
#define N_TABLES 0x74C6u
#define T_COURT 0x10u
#define N_SLOT_X 0x3A62u
#define N_GOVT 0xBCCCu                      /* its two open sprite files */
#define N_KING 0xBCC8u
#define S_TABLES 0x5000u                    /* where the tables' segment is here */

enum { F_GOVT = 1, F_KING = 2 };
enum { NAME_GOVT = 0, NAME_KING, NAME_BACK, NAME_KING_PAL, NAME_BACK_PAL, NAME_KINGA, NAMES };
enum { ASK_NONE = 0, ASK_STYLE, ASK_SLOTS, ASK_FACE, ASK_SPRITE };
typedef struct Cut {                        /* G#2's rectangle, or the PC-98's sprite number */
    uint8_t file;
    int16_t r[4];
    int16_t cell;
} Cut;
typedef struct LeaderRun {
    PdosMach *m;                            /* NULL: nothing is drawn */
    const struct Pics *pp;
    int modern;
    int ask;                                /* ASK_*: the run ends there, its answer: */
    int16_t x, y;
    uint8_t file;                           /* the picture on the page */
    uint8_t failed;
    int n;
    Cut cut[64];
    char name[NAMES][16];
} LeaderRun;

static void leader_sprite(LeaderRun *q, int page, int16_t x, int16_t y, int handle);
static int leader_back(LeaderRun *q);
static void leader_palette(LeaderRun *q);

static void take_name(LeaderRun *q, int i, const uint8_t *s)
{
    size_t k;
    for (k = 0u; k + 1u < sizeof q->name[i] && s[k] != 0u; k++) {
        q->name[i][k] = (char)(s[k] >= (uint8_t)'a' && s[k] <= (uint8_t)'z' ? s[k] - 0x20u : s[k]);
    }
    q->name[i][k] = '\0';
}

static int take_cut(LeaderRun *q, const Cut *k)
{
    if (q->n >= (int)(sizeof q->cut / sizeof q->cut[0])) {
        return 0;
    }
    q->cut[q->n++] = *k;
    return q->n;
}

static int leader_calls(ScRc *r, DosCpu *c, int kind, uint32_t v)
{
    LeaderRun *q = (LeaderRun *)r->user;
    uint16_t a[5];
    unsigned i;
    if (kind == DOSC_PROBE) {
        if (q->ask == ASK_STYLE && c->ip == 0x23AFu) {
            q->x = (int16_t)dosc_r16(c, c->ss, (uint16_t)(c->bp - 0x0Au));
            return DOSC_WAIT;
        }
        if (q->ask == ASK_SLOTS && c->ip == 0x247Du) {
            q->x = (int16_t)c->ax;
            return DOSC_WAIT;
        }
        if (q->ask == ASK_FACE && c->ip == 0x24C5u) {
            q->x = (int16_t)dosc_r16(c, c->ss, (uint16_t)(c->bp - 4u));
            q->y = (int16_t)dosc_r16(c, c->ss, (uint16_t)(c->bp - 6u));
            return DOSC_WAIT;
        }
        return 0;
    }
    if (kind != DOSC_FAR) {
        return SC_OTHER;
    }
    for (i = 0u; i < 5u; i++) {
        a[i] = dosc_arg(c, kind, i);
    }
    switch (v) {
    case 0x1FA10254u:                               /* a picture to the page(page, name) */
        q->file = *sc_mem(r, a[1]) == (uint8_t)'g' ? F_GOVT : *sc_mem(r, a[1]) == (uint8_t)'k' ? F_KING : 0u;
        take_name(q, q->file == F_GOVT ? NAME_GOVT : q->file == F_KING ? NAME_KING : NAME_BACK, sc_mem(r, a[1]));
        if (q->m != NULL && q->file == 0u && !leader_back(q)) {
            q->failed = 1u;
            return DOSC_WAIT;
        }
        break;
    case 0x1FA10288u:                               /* a palette(name, to) */
        take_name(q, *sc_mem(r, a[0]) == (uint8_t)'k' ? NAME_KING_PAL : NAME_BACK_PAL, sc_mem(r, a[0]));
        break;
    case 0x0000077Du: {                             /* G#2(page, x, y, w, h): a sprite cut from the picture */
        Cut k;
        k.file = q->file;
        for (i = 0u; i < 4u; i++) {
            k.r[i] = (int16_t)a[1u + i];
        }
        k.cell = (int16_t)dosc_r16(c, c->ss, (uint16_t)(c->bp - 0x14u));
        c->ax = (uint16_t)take_cut(q, &k);
        break;
    }
    case 0x1A1B0392u: {                             /* the PC-98's sprite n of an open file */
        Cut k;
        memset(&k, 0, sizeof k);
        k.file = (uint8_t)a[1];
        k.r[0] = (int16_t)a[0];
        c->ax = (uint16_t)take_cut(q, &k);
        break;
    }
    case 0x1A1B037Cu:                               /* open(file, name) */
        take_name(q, a[0] == F_GOVT ? NAME_GOVT : q->name[NAME_KING][0] == '\0' ? NAME_KING : NAME_KINGA, sc_mem(r, a[2]));
        break;
    case 0x1A1B0302u:                               /* a picture to the page(page, name, palette) */
        take_name(q, NAME_BACK, sc_mem(r, a[1]));
        break;
    case 0x0000084Du:                               /* a sprite(port, x, y, handle) */
    case 0x00DC02B0u:
        if (q->ask == ASK_SPRITE) {
            q->x = (int16_t)a[1];
            q->y = (int16_t)a[2];
            return DOSC_WAIT;
        }
        if (q->m != NULL) {
            leader_sprite(q, a[0] == SC_PORT(1) ? 1 : 0, (int16_t)a[1], (int16_t)a[2], a[3]);
        }
        break;
    case 0x00000833u:                               /* G#28: the palette's block into the DAC */
        if (q->m != NULL) {
            leader_palette(q);
        }
        break;
    case 0x000006A6u:                               /* the PC-98's(how, palette) */
        if (q->m != NULL && a[0] == 0u) {
            leader_palette(q);
        }
        break;
    case 0x0ADE22B5u:                               /* has the civilization the advance: the court's look */
    case 0x08252508u:
        c->ax = (uint16_t)q->modern;
        break;
    case 0x00000BFAu:
    case 0x000007FBu:
    case 0x032101AAu:
    case 0x00DC0255u:
        if (q->m != NULL) {
            return SC_OTHER;
        }
        break;
    case 0x000007A0u:                               /* the cutting's end, the heap, the disk, the music: nothing here */
    case 0x000007EDu:
    case 0x01A802A4u:
    case 0x1DC4065Fu:
    case 0x00000492u:
    case 0x00DC02A9u:
        break;
    default:
        return SC_OTHER;
    }
    dosc_ret(c, kind, 0u);
    return 0;
}

/* a run for the scene sc (its portrait p, the PC-98's own there): the words the program reads */
static int leader_begin(ScRc *r, LeaderRun *q, PdosMach *m, PdosPort *cur, int p98, const PdosLeaderScene *sc, int p)
{
    uint16_t civ = (uint16_t)((unsigned)sc->civ & 3u);      /* only its variant matters */
    int rank = sc->rank > 2 * PDOS_LEADER_SLOTS - 1 && sc->rank < 0x7FFF ? 2 * PDOS_LEADER_SLOTS - 1 : sc->rank;
    uint32_t i;
    memset(q, 0, sizeof *q);
    q->m = m;
    if (!sc_begin(r, m, cur, 0, leader_calls, q)) {
        return 0;
    }
    if (p98) {
        sc_edition(r, 1);
        memcpy(sc_mem(r, N_DATA), g_ds98, sizeof g_ds98);
        sc_set(r, N_CIVS_RANK + 2u * civ, rank);
        sc_set(r, N_CIV, civ);
        sc_set(r, N_PORTRAIT, p);
        *sc_mem(r, N_DATA) = (uint8_t)p;                    /* the civilization's tribe is 0 here */
        sc_set(r, N_FRAMES, 1);
        sc_set(r, N_TABLES, S_TABLES);
        for (i = 0u; i < sizeof g_court98; i++) {
            dosc_w8(&r->c, S_TABLES, (uint16_t)(T_COURT + i), g_court98[i]);
        }
        sc_set(r, N_GOVT, F_GOVT);
        sc_set(r, N_KING, F_KING);
        for (i = 0u; i < PDOS_LEADER_SLOTS; i++) {
            sc_set(r, (uint16_t)(N_SLOT_X + 2u * i), g_q.u16(PDOS_T_LEADER_SLOT_X, i));
        }
        return 1;
    }
    /* the core's court style as DOS's government and look: 0..2 and 4..6 a pair of governments each, 3 the third's own */
    q->modern = sc->style > 3;
    memcpy(sc_mem(r, D_NAMES), g_names, sizeof g_names);    /* also where no CIV.EXE is installed */
    sc_set(r, D_MODERN, q->modern);
    sc_set(r, CIVS_GOVERNMENT + 2u * civ, sc->style == 3 ? 3 : 2 * (sc->style & 3));
    sc_set(r, CIVS_RANK + 2u * civ, rank);
    sc_set(r, CIVS_TRIBE + 2u * civ, 0);
    *sc_mem(r, D_PORTRAITS) = (uint8_t)p;
    sc_set(r, D_PORTRAIT, p);
    sc_set(r, D_CIV, civ);
    sc_set(r, D_VGA, !pdos_ega_active());
    sc_set(r, D_FRAMES, 1);
    sc_set(r, D_TABLES, S_TABLES);
    return 1;
}

/* the places' tables, for a frame */
static void leader_tables(ScRc *r)
{
    uint32_t i;
    for (i = 0u; i < PDOS_LEADER_SLOTS; i++) {
        sc_set(r, (uint16_t)(D_SLOT_X + 2u * i), g_q.u16(PDOS_T_LEADER_SLOT_X, i));
    }
    for (i = 0u; i < 2u * PDOS_LEADER_PORTRAITS; i++) {
        dosc_w16(&r->c, S_TABLES, (uint16_t)(T_FACE_X + 2u * i), g_q.u16(PDOS_T_LEADER_FACE_X, i));
        dosc_w16(&r->c, S_TABLES, (uint16_t)(T_FACE_Y + 2u * i), g_q.u16(PDOS_T_LEADER_FACE_Y, i));
    }
    for (i = 0u; i < 2u * PDOS_LEADER_STYLES * PDOS_LEADER_VARIANTS; i++) {
        dosc_w16(&r->c, S_TABLES, (uint16_t)(T_ATTEND_X + 2u * i), g_q.u16(PDOS_T_LEADER_ATTEND_X, i));
        dosc_w16(&r->c, S_TABLES, (uint16_t)(T_ATTEND_Y + 2u * i), g_q.u16(PDOS_T_LEADER_ATTEND_Y, i));
    }
}

static int leader_screen(ScRc *r, int p98, int civ)
{
    if (p98) {
        return sc_call(r, rc_leader98, SC_NOVL, 0x2210u, 1, &civ);
    }
    sc_setloc(r, 6, civ);
    return sc_go(r, rc_leader, SC_DOVL, 0x1E43u);
}

/* the expressions' and the attendants' sprites cut */
static void leader_cuts(ScRc *r, int p98)
{
    if (p98) {
        (void)sc_go(r, rc_leader98, SC_NOVL, 0x20F2u);
        (void)sc_go(r, rc_leader98, SC_NOVL, 0x2165u);
    } else {
        (void)sc_go(r, rc_leader, SC_DOVL, 0x1F99u);
        (void)sc_go(r, rc_leader, SC_DOVL, 0x2076u);
    }
}

static int leader_frame_call(ScRc *r, int p98, int upper, int lower, int attendant, int last)
{
    int a[3];
    a[0] = upper;
    a[1] = lower;
    a[2] = attendant;
    sc_set(r, p98 ? N_LAST : D_LAST, last);
    return sc_call(r, p98 ? rc_leader98 : rc_leader, p98 ? SC_NOVL : SC_DOVL, p98 ? 0x2424u : 0x2362u, 3, a);
}

/* ---- the listing's rules, asked of the program ------------------------------------------------------------------ */
static void plain_scene(PdosLeaderScene *sc)
{
    memset(sc, 0, sizeof *sc);
}

/* rectangle i of the cuts of a part: 0 the screen's (the figures, the body), 1 the expressions' halves, 2 the frames */
static int cut_of(int part, int i, Cut *out)
{
    static const uint16_t from[3] = {0x1E43u, 0x1F99u, 0x2076u};
    PdosLeaderScene sc;
    LeaderRun q;
    ScRc r;
    int ok;
    plain_scene(&sc);
    memset(out, 0, sizeof *out);
    if (!leader_begin(&r, &q, NULL, NULL, 0, &sc, 0)) {
        return 0;
    }
    (void)sc_go(&r, rc_leader, SC_DOVL, from[part]);
    sc_end(&r);
    ok = i < q.n;
    if (ok) {
        *out = q.cut[i];
    }
    return ok;
}

int pdos_leader_cell(int i)
{
    Cut k;
    if (i < 0 || i >= PDOS_LEADER_EXPRESSIONS || !cut_of(1, 2 * i, &k)) {
        return -1;
    }
    return k.cell;
}

int pdos_leader_face_rect(int i, int lower, int16_t r[4])
{
    Cut k;
    if (i < 0 || i >= PDOS_LEADER_EXPRESSIONS || !cut_of(1, 2 * i + (lower != 0), &k)) {
        return 0;
    }
    memcpy(r, k.r, sizeof k.r);
    return 1;
}

void pdos_leader_body_rect(int16_t r[4])
{
    Cut k;
    (void)cut_of(0, PDOS_LEADER_VARIANTS, &k);
    memcpy(r, k.r, sizeof k.r);
}

int pdos_leader_figure_rect(int v, int16_t r[4])
{
    Cut k;
    if (v < 0 || v >= PDOS_LEADER_VARIANTS || !cut_of(0, v, &k)) {
        return 0;
    }
    memcpy(r, k.r, sizeof k.r);
    return 1;
}

int pdos_leader_frame_rect(int v, int a, int16_t r[4])
{
    Cut k;
    if (v < 0 || v >= PDOS_LEADER_VARIANTS || a < 0 || a >= PDOS_LEADER_FRAMES ||
        !cut_of(2, v * PDOS_LEADER_FRAMES + a, &k)) {
        return 0;
    }
    memcpy(r, k.r, sizeof k.r);
    return 1;
}

/* the screen's files for a court style and a portrait, on VGA or as the driver is */
static void leader_names(int style, int portrait, int vga, int id[5])
{
    PdosLeaderScene sc;
    LeaderRun q;
    ScRc r;
    int i;
    plain_scene(&sc);
    sc.style = (int16_t)style;
    memset(&q, 0, sizeof q);
    if (leader_begin(&r, &q, NULL, NULL, 0, &sc, portrait)) {
        if (vga) {
            sc_set(&r, D_VGA, 1);
        }
        (void)leader_screen(&r, 0, 0);
        sc_end(&r);
    }
    for (i = 0; i < 5; i++) {
        id[i] = q.name[i][0] != '\0' ? pdos_file_id(q.name[i]) : -1;
    }
}

int pdos_leader_court_files(int style, int *govt_pic, int *back_pic, int *back_pal)
{
    int id[5];
    if (style < 0 || style >= PDOS_LEADER_STYLES) {
        return 0;
    }
    leader_names(style, 0, 1, id);
    if (govt_pic != NULL) {
        *govt_pic = id[NAME_GOVT];
    }
    if (back_pic != NULL) {
        *back_pic = id[NAME_BACK];
    }
    if (back_pal != NULL) {
        *back_pal = id[NAME_BACK_PAL];
    }
    return 1;
}

int pdos_leader_king_files(int p, int *king_pic, int *king_pal)
{
    int id[5];
    if (p < 0 || p >= PDOS_LEADER_PORTRAITS) {
        return 0;
    }
    leader_names(0, p, 1, id);
    if (king_pic != NULL) {
        *king_pic = id[NAME_KING];
    }
    if (king_pal != NULL) {
        *king_pal = id[NAME_KING_PAL];
    }
    return 1;
}

/* a frame asked for one answer */
static int ask_frame(const PdosLeaderScene *sc, int ask)
{
    LeaderRun q;
    ScRc r;
    q.x = 0;
    if (!leader_begin(&r, &q, NULL, NULL, 0, sc, 0)) {
        return 0;
    }
    q.ask = ask;
    (void)leader_frame_call(&r, 0, -1, -1, 0, -1);
    sc_end(&r);
    return q.x;
}

int pdos_leader_anim_style(int style)
{
    PdosLeaderScene sc;
    if (style < 0 || style >= PDOS_LEADER_STYLES) {
        return -1;
    }
    plain_scene(&sc);
    sc.style = (int16_t)style;
    return ask_frame(&sc, ASK_STYLE);
}

int pdos_leader_slots(int rank)
{
    PdosLeaderScene sc;
    int n;
    plain_scene(&sc);
    sc.rank = (int16_t)rank;
    n = ask_frame(&sc, ASK_SLOTS);
    return n < 0 ? 0 : n > PDOS_LEADER_SLOTS ? PDOS_LEADER_SLOTS : n;
}

void pdos_leader_attend_pos(int16_t slot_x, int v, uint16_t ax0, uint16_t ax1, uint16_t ay0, uint16_t ay1,
                            int16_t *x, int16_t *y)
{
    PdosLeaderScene sc;
    LeaderRun q;
    ScRc r;
    uint16_t at = (uint16_t)(4 * (v & 3));
    plain_scene(&sc);
    sc.civ = (int16_t)v;
    sc.rank = 1;
    memset(&q, 0, sizeof q);
    if (leader_begin(&r, &q, NULL, NULL, 0, &sc, 0)) {
        q.ask = ASK_SPRITE;
        sc_set(&r, D_SLOT_X, slot_x);
        dosc_w16(&r.c, S_TABLES, (uint16_t)(T_ATTEND_X + at), ax0);
        dosc_w16(&r.c, S_TABLES, (uint16_t)(T_ATTEND_X + at + 2u), ax1);
        dosc_w16(&r.c, S_TABLES, (uint16_t)(T_ATTEND_Y + at), ay0);
        dosc_w16(&r.c, S_TABLES, (uint16_t)(T_ATTEND_Y + at + 2u), ay1);
        (void)leader_frame_call(&r, 0, -1, -1, 0, -1);
        sc_end(&r);
    }
    *x = q.x;
    *y = q.y;
}

void pdos_leader_face_pos(uint16_t fx0, uint16_t fx1, uint16_t fy0, uint16_t fy1, int16_t *x, int16_t *y)
{
    PdosLeaderScene sc;
    LeaderRun q;
    ScRc r;
    plain_scene(&sc);
    memset(&q, 0, sizeof q);
    if (leader_begin(&r, &q, NULL, NULL, 0, &sc, 0)) {
        q.ask = ASK_FACE;
        dosc_w16(&r.c, S_TABLES, T_FACE_X, fx0);
        dosc_w16(&r.c, S_TABLES, T_FACE_X + 2u, fx1);
        dosc_w16(&r.c, S_TABLES, T_FACE_Y, fy0);
        dosc_w16(&r.c, S_TABLES, T_FACE_Y + 2u, fy1);
        (void)leader_frame_call(&r, 0, -1, -1, -1, -1);
        sc_end(&r);
    }
    *x = q.x;
    *y = q.y;
}

/* ---- OPT-GFX-PC98-05: the PC-98's (docs/pc98-graphics-record.md 4.12) --------------------------------------------- */
int pdos_leader_portrait98(int tribe, int dos_portrait)
{
    /* DOS's, but where the PC-98's own table has a portrait that DOS has not */
    return tribe >= 0 && tribe < PDOS_LEADER_TRIBES && (int8_t)g_ds98[tribe] >= PDOS_LEADER_PORTRAITS ? g_ds98[tribe]
                                                                                                       : dos_portrait;
}

int pdos_leader_court98(int p)
{
    return p >= 0 && p < PDOS_LEADER_PORTRAITS98 ? (int)(int8_t)g_court98[p] : -1;
}

int pdos_leader_files98(int p, char govt[16], char back[16], char king[16], char kinga[16])
{
    PdosLeaderScene sc;
    LeaderRun q;
    ScRc r;
    if (p < 0 || p >= PDOS_LEADER_PORTRAITS98) {
        return 0;
    }
    plain_scene(&sc);
    memset(&q, 0, sizeof q);
    if (leader_begin(&r, &q, NULL, NULL, 1, &sc, p)) {
        (void)leader_screen(&r, 1, 0);
        (void)sc_go(&r, rc_leader98, SC_NOVL, 0x20F2u);
        sc_end(&r);
    }
    memcpy(govt, q.name[NAME_GOVT], 16u);
    memcpy(back, q.name[NAME_BACK], 16u);
    memcpy(king, q.name[NAME_KING], 16u);
    memcpy(kinga, q.name[NAME_KINGA], 16u);
    return 1;
}

int pdos_leader_face98(int p, int lower, int16_t *x, int16_t *y)
{
    PdosLeaderScene sc;
    LeaderRun q;
    ScRc r;
    if (p < 0 || p >= PDOS_LEADER_PORTRAITS98) {
        return 0;
    }
    plain_scene(&sc);
    memset(&q, 0, sizeof q);
    if (leader_begin(&r, &q, NULL, NULL, 1, &sc, p)) {
        q.ask = ASK_SPRITE;
        (void)leader_frame_call(&r, 1, lower ? -1 : 0, lower ? 0 : -1, -1, -1);
        sc_end(&r);
    }
    *x = q.x;
    *y = q.y;
    return 1;
}

int pdos_leader_attend98(int v, int var, int16_t slot_x, int16_t *x, int16_t *y)
{
    PdosLeaderScene sc;
    LeaderRun q;
    ScRc r;
    if (v < 0 || v >= PDOS_LEADER_COURTS98 || var < 0 || var >= PDOS_LEADER_VARIANTS) {
        return 0;
    }
    plain_scene(&sc);
    sc.civ = (int16_t)var;
    sc.rank = 1;
    memset(&q, 0, sizeof q);
    if (leader_begin(&r, &q, NULL, NULL, 1, &sc, 0)) {
        q.ask = ASK_SPRITE;
        sc_set(&r, N_SLOT_X, slot_x);
        dosc_w8(&r.c, S_TABLES, T_COURT, (uint8_t)v);
        (void)leader_frame_call(&r, 1, -1, -1, 0, -1);
        sc_end(&r);
    }
    *x = q.x;
    *y = q.y;
    return 1;
}

/* ---- drawing ----------------------------------------------------------------------------------------------------- */
/* G#32 of a rectangle of a picture (a sprite G#2 cut from the picture's page): colour 0 transparent; clipped to the
 * surface (the DOS G#32 does not clip; the listing's places lie inside the page).  OPT-GFX-EGA-05: on EGA the page
 * holds the picture through its E0 table (loaded at (0, 0)), and EGA colour 0 is transparent */
static void sprite(PdosSurf *dst, int32_t x, int32_t y, const PdosPic *pic, const int16_t r[4])
{
    int32_t row, c;
    int ega;
    if (pic == NULL || pic->px == NULL) {
        return;
    }
    ega = pdos_surf_ega(dst) != NULL;
    for (row = 0; row < r[3]; row++) {
        int32_t dy = y + row;
        int32_t py = r[1] + row;
        if (dy < 0 || dy >= dst->h || py < 0 || py >= (int32_t)pic->h) {
            continue;
        }
        for (c = 0; c < r[2]; c++) {
            int32_t dx = x + c;
            int32_t px = r[0] + c;
            uint8_t v;
            if (dx < 0 || dx >= dst->w || px < 0 || px >= (int32_t)pic->w) {
                continue;
            }
            v = pic->px[(size_t)py * pic->w + (size_t)px];
            if (ega) {
                v = pdos_ega_pic_px(pic, v, px, py);
            }
            if (v != 0u) {
                dst->px[(size_t)dy * (size_t)dst->stride + (size_t)dx] = v;
            }
        }
    }
    pdos_surf_dirty(dst, x < 0 ? 0 : x, y < 0 ? 0 : y, x + r[2], y + r[3]);
}

/* R:1FA1:0254: a picture's rows written to the page from row 0 (palette not applied); 0 when not a page picture.
 * OPT-GFX-EGA-05: on EGA E#19 writes them through the picture's E0 table */
static int rows_to(PdosSurf *dst, const PdosPic *pic)
{
    int ega = pdos_surf_ega(dst) != NULL;
    int32_t r;
    if (pic == NULL || pic->px == NULL || pic->w != PDOS_SCR_W) {
        return 0;
    }
    for (r = 0; r < (int32_t)pic->h && r < dst->h; r++) {
        uint8_t *row = dst->px + (size_t)r * (size_t)dst->stride;
        memcpy(row, pic->px + (size_t)r * PDOS_SCR_W, PDOS_SCR_W);
        if (ega) {
            int32_t x;
            for (x = 0; x < PDOS_SCR_W; x++) {
                row[x] = pdos_ega_pic_px(pic, row[x], x, r);
            }
        }
    }
    pdos_surf_dirty(dst, 0, 0, PDOS_SCR_W, (int32_t)pic->h);
    return 1;
}

typedef struct Pics {
    const PdosPic *govt, *back, *back_pal, *king, *king_pal;
    const PdosP98Pic *back98;
} Pics;

/* the scene's pictures: 1, or 0 (counted) when a file id or a picture is missing */
static int pics_of(const PdosLeaderScene *sc, Pics *pp)
{
    int id[5];
    memset(pp, 0, sizeof *pp);
    if (sc->style < 0 || sc->style >= PDOS_LEADER_STYLES || sc->portrait < 0 || sc->portrait >= PDOS_LEADER_PORTRAITS) {
        g_d.table_bad++;
        return 0;
    }
    leader_names(sc->style, sc->portrait, 0, id);       /* on EGA two leaders have pictures of their own */
    pp->govt = id[NAME_GOVT] >= 0 ? g_q.pic(id[NAME_GOVT]) : NULL;
    pp->back = id[NAME_BACK] >= 0 ? g_q.pic(id[NAME_BACK]) : NULL;
    pp->back_pal = id[NAME_BACK_PAL] >= 0 ? g_q.pic(id[NAME_BACK_PAL]) : NULL;
    pp->king = id[NAME_KING] >= 0 ? g_q.pic(id[NAME_KING]) : NULL;
    pp->king_pal = id[NAME_KING_PAL] >= 0 ? g_q.pic(id[NAME_KING_PAL]) : NULL;
    if (pp->govt == NULL || pp->back == NULL || pp->back_pal == NULL || pp->king == NULL || pp->king_pal == NULL) {
        g_d.pic_missing++;
        return 0;
    }
    return 1;
}

/* OPT-GFX-PC98-05: a sprite file of the PC-98 store opened */
static int spc98(const char *name, PdosP98Spc *out)
{
    uint32_t len = 0u;
    const uint8_t *b = pdos_p98_file(name, &len);
    return b != NULL && pdos_p98_spc_open(b, len, out) == PDOS_D_OK;
}

/* a sprite of the scene at its place, counted: on page 1 the figures and the body, on page 0 a frame's */
static void leader_sprite(LeaderRun *q, int page, int16_t x, int16_t y, int handle)
{
    PdosSurf *s = &q->m->page[page];
    const Cut *k;
    if (handle < 1 || handle > q->n) {
        return;
    }
    k = &q->cut[handle - 1];
    if (q->m->p98 != 0u) {
        pdos_p98_sprite(s, k->file == F_GOVT ? &g98.govt : page == 1 ? &g98.king : &g98.kinga, (uint32_t)(uint16_t)k->r[0], x,
                        y);
    } else {
        sprite(s, x, y, k->file == F_GOVT ? q->pp->govt : q->pp->king, k->r);
    }
    if (page == 1) {
        g_d.figures += k->file == F_GOVT;
    } else if (k->file == F_GOVT) {
        g_d.attendants++;
    } else {
        g_d.faces++;
    }
}

static int leader_back(LeaderRun *q)
{
    return rows_to(&q->m->page[1], q->pp->back);
}

static void leader_palette(LeaderRun *q)
{
    PdosMach *m = q->m;
    PdosDac rec;
    int i;
    if (m->p98 != 0u) {
        pdos_p98_dac(&m->dac, q->pp->back98);        /* at once (port choice: no fade) */
        for (i = 0; i < 16; i++) {                   /* the boxes' colours (PDOS_P98_MAP_DAC + c) BACK's too: the
                                                        PC-98 draws them on the page */
            pdos_dac_set(&m->dac, (int)PDOS_P98_MAP_DAC + i, m->dac.v[i][0], m->dac.v[i][1], m->dac.v[i][2]);
        }
        return;
    }
    memset(&rec, 0, sizeof rec);
    pdos_recipe_king(&rec, q->pp->back_pal, q->pp->king_pal);
    pdos_dac_copy_range(&m->dac, &pdos_ma()->dac, 0, 255);   /* PDOS_PAL_KEEP: the play palette in the DAC */
    if (q->pp->back_pal->has_m0 && m->vga) {        /* the block's first..last; on EGA the M0 block does nothing (E#28:
                                                       E0, E1 or null only) */
        pdos_dac_copy_range(&m->dac, &rec, q->pp->back_pal->m0_first, q->pp->back_pal->m0_last);
    }
}

/* the throne room on page 1, page 0 black and page 1 to it: 0 when the program is not there or a picture failed */
static int leader_compose(PdosMach *m, const PdosLeaderScene *sc, const Pics *pp, int p)
{
    PdosPort p0;
    const PdosPort *mp = pdos_mach_port(m, 0);
    LeaderRun q;
    ScRc r;
    int k;
    if (mp != NULL) {
        p0 = *mp;
    } else {
        pdos_port_init(&p0, &m->page[0], 1);
    }
    if (!leader_begin(&r, &q, m, &p0, m->p98 != 0u, sc, p)) {
        return 0;
    }
    q.pp = pp;
    if (m->p98 == 0u) {
        leader_tables(&r);
    }
    k = leader_screen(&r, m->p98 != 0u, sc->civ & 3);
    sc_end(&r);
    return k != DOSC_LOST && !q.failed;
}

static void leader_frame(PdosMach *m, const PdosLeaderScene *sc, const Pics *pp, int p, int upper, int lower,
                         int attendant, int *last)
{
    int p98 = m->p98 != 0u;
    LeaderRun q;
    ScRc r;
    if (attendant == *last) {
        attendant = -1;
    }
    if (attendant != -1 && (attendant < 0 || attendant >= PDOS_LEADER_FRAMES)) {
        g_d.frame_bad++;
        attendant = -1;
    }
    if (upper != -1 && (upper < 0 || upper >= PDOS_LEADER_EXPRESSIONS)) {
        g_d.frame_bad++;
        upper = -1;
    }
    if (lower != -1 && (lower < 0 || lower >= PDOS_LEADER_EXPRESSIONS)) {
        g_d.frame_bad++;
        lower = -1;
    }
    if (!leader_begin(&r, &q, m, m->cur, p98, sc, p)) {
        return;
    }
    q.pp = pp;
    if (!p98) {
        leader_tables(&r);
    }
    q.m = NULL;
    leader_cuts(&r, p98);
    q.m = m;
    (void)leader_frame_call(&r, p98, upper, lower, attendant, *last);
    if (attendant != -1) {
        *last = sc_get(&r, p98 ? N_LAST : D_LAST);
    }
    sc_end(&r);
}

/* OVL08 1000:2210: the throne room from the PC-98's files */
static int compose98(PdosMach *m, const PdosLeaderScene *sc)
{
    char gn[16], bn[16], kn[16], an[16];
    Pics pp;
    int p = pdos_leader_portrait98(sc->tribe, sc->portrait);
    memset(&pp, 0, sizeof pp);
    g98.ok = 0u;
    if (!pdos_leader_files98(p, gn, bn, kn, an)) {
        g_d.table_bad++;
        return 0;
    }
    pp.back98 = pdos_p98_pic(bn);
    if (pp.back98 == NULL || !spc98(gn, &g98.govt) || !spc98(kn, &g98.king) || !spc98(an, &g98.kinga) ||
        !pdos_load_p98_pic(m, 1, pp.back98, 1, 0) || !leader_compose(m, sc, &pp, p)) {
        g_d.pic_missing++;
        return 0;
    }
    g98.p = (int8_t)p;
    g98.v = (int8_t)pdos_leader_court98(p);
    g98.ok = 1u;
    g_d.composed++;
    return 1;
}

int pdos_leader_words98(void)
{
    return g.phase == PH_SHOWN && g98.ok && pdos_mn()->p98 != 0u ? (int)PDOS_P98W_COURT(g98.v) : 0;
}

int pdos_leader_compose(PdosMach *m, const PdosLeaderScene *sc)
{
    Pics pp;
    if (m != NULL && sc != NULL && m->p98 != 0u) {
        return compose98(m, sc);                    /* OPT-GFX-PC98-05 */
    }
    if (m == NULL || sc == NULL || !pics_of(sc, &pp)) {
        return 0;
    }
    if (!leader_compose(m, sc, &pp, sc->portrait)) {
        g_d.pic_missing++;
        return 0;
    }
    g_d.composed++;
    return 1;
}

void pdos_leader_frame(PdosMach *m, const PdosLeaderScene *sc, int upper, int lower, int attendant, int *last)
{
    Pics pp;
    if (m != NULL && sc != NULL && last != NULL && m->p98 != 0u) {      /* OPT-GFX-PC98-05 */
        int p = pdos_leader_portrait98(sc->tribe, sc->portrait);
        if (!g98.ok || g98.p != p) {
            g_d.pic_missing++;                      /* not composed: nothing drawn */
            return;
        }
        leader_frame(m, sc, NULL, p, upper, lower, attendant, last);
        return;
    }
    if (m == NULL || sc == NULL || last == NULL || !pics_of(sc, &pp)) {
        return;
    }
    leader_frame(m, sc, &pp, sc->portrait, upper, lower, attendant, last);
}

/* ---- the scene --------------------------------------------------------------------------------------------------- */
static void rows(int on)
{
    if (on) {
        g.ready19 = (uint8_t)pdos_scene_is_ready(ROW_DIALOG);
        g.ready100 = (uint8_t)pdos_scene_is_ready(ROW_AUDIENCE);
        pdos_scene_set_ready(ROW_DIALOG, 1);
        pdos_scene_set_ready(ROW_AUDIENCE, 1);
    } else {
        pdos_scene_set_ready(ROW_DIALOG, g.ready19);
        pdos_scene_set_ready(ROW_AUDIENCE, g.ready100);
    }
}

/* LoadLeaderScreen's entry (O6:17D1, O6:1D2B): the civ, its tribe, portrait and rank */
static void begin(const ObsProbe *p)
{
    int ok = 1;
    int16_t civ = arg16(p, 0u, &ok);
    int16_t tribe = 0, rank = 0;
    if (ok && civ >= 0 && civ < 8) {
        tribe = (int16_t)rd16(VA_PLAYER_CIV_ID + 2u * (uint32_t)civ, &ok);
        rank = (int16_t)rd16(VA_CIV_RANK + 2u * (uint32_t)civ, &ok);
    } else {
        ok = 0;
    }
    if (!ok) {
        g_d.unread++;
        return;
    }
    g.phase = PH_LOADING;
    g.hidden = 1u;                                  /* O6:17D1: R:01A8:0268 */
    g.last = -1;                                    /* O6:183F: [67E8] = FFFFh */
    g.core_portrait = -1;
    g.sc.civ = civ;
    g.sc.tribe = tribe;
    g.sc.rank = rank;
    g.sc.style = -1;
    g.sc.portrait = -1;
    if (tribe >= 0 && tribe < PDOS_LEADER_TRIBES) {
        g.sc.portrait = (int16_t)g_q.u8(PDOS_T_LEADER_PORTRAIT, (uint32_t)tribe);   /* O6:1EDC..1EEA */
    }
}

/* the leader window shown (ShowWindow 1160:2DD3): O6:1D2B's screen, O6:21AC's throne room */
static void show(uint64_t t_us)
{
    PdosMach *m = pdos_mn();
    g.hidden = 0u;                                  /* O6:2332, O6:180A: R:01A8:0250 */
    g.phase = PH_NONE;
    if (g.sc.style < 0 || g.sc.portrait < 0) {
        g_d.unread++;                               /* the court picture's read was not seen: no DOS screen */
        return;
    }
    if (g.core_portrait >= 0 && g.core_portrait != g.sc.portrait) {
        g_d.portrait_differs++;
    }
    if (!pdos_leader_compose(m, &g.sc)) {
        return;                                     /* counted: the rows stay not ready (the A frame) */
    }
    pdos_compose_note_n_drawn();
    g.phase = PH_SHOWN;
    rows(1);
    g_d.screens++;
    log_step("leader", "O6:1D2B", g.sc.civ, t_us);
}

static void end(uint64_t t_us)
{
    if (g.phase == PH_SHOWN) {
        int kind = g98.ok ? PDOS_EXIT_NONE : PDOS_EXIT_1B44;   /* OPT-GFX-PC98-05: the PC-98 sets BASE.PIC's palette
                                                                 at once (1358:1E78), no fade from black */
        rows(0);
        pdos_fx_exit_set(kind);                     /* O6:16B9: R:0238:1B44 */
        g_d.ends++;
        log_step("leader_end", g98.ok ? "OVL08 1000:18CE" : "O6:16B9", (int32_t)kind, t_us);
    }
    g98.ok = 0u;
    memset(&g, 0, sizeof g);
    g.last = -1;
    g.core_portrait = -1;
}

/* the leader port's bitmap now (g_leaderPort +1Ah), 0 before the court picture's read or when unreadable */
static uint16_t port_bitmap(void)
{
    int ok = 1;
    uint16_t h;
    if (g.bmp == 0u) {
        return 0u;
    }
    h = rd16(at(VA_LEADER_PORT, OF_PORT_BITMAP), &ok);
    return ok ? h : 0u;
}

/* an idle frame of the core (DrawLeaderAnimationFrame's copy at ra): its arguments through the copy's rectangle */
static void idle(const ObsProbe *p)
{
    int ok = 1;
    uint32_t rect = arg32(p, 4u, &ok);              /* CopyPortToWindow(port, window, srcRect, dstRect): words 4, 5 */
    uint32_t bp = at(rect, FRAME_RECT_BP);
    int16_t v;
    if (!ok || rect == 0u) {
        g_d.unread++;
        return;
    }
    if (p->ra == RA_COPY_ATT) {
        v = (int16_t)rd16(at(bp, FRAME_ARG_ATT), &ok);
        if (ok) {
            int last = g.last;
            pdos_leader_frame(pdos_mn(), &g.sc, -1, -1, v, &last);
            g.last = (int8_t)last;
        }
    } else if (p->ra == RA_COPY_UPPER) {
        v = (int16_t)rd16(at(bp, FRAME_ARG_UPPER), &ok);
        if (ok) {
            int last = g.last;
            pdos_leader_frame(pdos_mn(), &g.sc, v, -1, -1, &last);
        }
    } else {
        v = (int16_t)rd16(at(bp, FRAME_ARG_LOWER), &ok);
        if (ok) {
            int last = g.last;
            pdos_leader_frame(pdos_mn(), &g.sc, -1, v, -1, &last);
        }
    }
    if (!ok) {
        g_d.unread++;
        return;
    }
    g_d.idle++;
    pdos_compose_note_n_drawn();
}

void pdos_leader_on_probe(const ObsProbe *p)
{
    int ok = 1;
    if (p->phase == OBS_ENTER) {
        switch (p->id) {
        case OBS_P_LoadLeaderScreen:
            if (p->ra == RA_LOAD) {
                begin(p);
            }
            break;
        case OBS_P_GR_PicRead:
            if (g.phase == PH_LOADING && p->ra == RA_PIC_COURT) {
                int16_t pic = arg16(p, 0u, &ok);
                if (ok && pic >= 400 && pic < 400 + PDOS_LEADER_STYLES) {
                    g.sc.style = (int16_t)(pic - 400);   /* GetCourtStyle 1160:2B9A (DOS O6:1E53..1E8C) */
                } else {
                    g_d.unread++;
                }
            } else if (g.phase == PH_LOADING && p->ra == RA_PIC_KING) {
                int16_t pic = arg16(p, 0u, &ok);
                if (ok && pic >= 500 && pic < 500 + PDOS_LEADER_PORTRAITS) {
                    g.core_portrait = (int16_t)(pic - 500);
                }
            }
            break;
        case OBS_P_CopyPortToWindow:
            if (g.phase == PH_SHOWN && (p->ra == RA_COPY_ATT || p->ra == RA_COPY_UPPER || p->ra == RA_COPY_LOWER)) {
                idle(p);
            }
            break;
        case OBS_P_MenuZ:
            if (g.phase == PH_LOADING) {
                g.phase = PH_NONE;                  /* a box before the screen showed: no DOS screen, the pointer */
                g.hidden = 0u;
                g_d.unread++;
            }
            break;
        default:
            break;
        }
        return;
    }
    if (p->phase == OBS_EXIT && p->id == OBS_P_GR_PicRead && p->ra == RA_PIC_COURT && g.phase == PH_LOADING) {
        uint16_t h;
        OBS_AT_EXIT(OBS_P_GR_PicRead);
        h = rd16(at(VA_LEADER_PORT, OF_PORT_BITMAP), &ok);
        g.bmp = ok ? h : 0u;                        /* the leader port's first bitmap (the court picture) */
    }
}

void pdos_leader_on_event(const ObsEvent *e)
{
    switch (e->type) {
    case OBS_DLG_CREATE:
        if (e->hwnd != 0u && e->u.create.tmpl == TMPL_LEADER) {
            if (g.phase == PH_SHOWN) {
                end(e->t_us);                       /* a screen without its end: forget it */
            }
            g.wnd = e->hwnd;                        /* the leader window (GR_DialogOpen(8Eh, ...) 1160:2251) */
            g.bmp = 0u;
        }
        break;
    case OBS_WND_SHOW:
        if (e->hwnd != 0u && e->hwnd == g.wnd && g.phase == PH_LOADING) {
            show(e->t_us);                          /* ShowWindow 1160:2DD3 at LoadLeaderScreen's end */
        }
        break;
    case OBS_WND_DESTROY:
        if (e->hwnd != 0u && e->hwnd == g.wnd) {
            end(e->t_us);                           /* CloseLeaderScreen 1160:2E03 (O6:16AC) */
        }
        break;
    default:
        break;
    }
}

int pdos_leader_shown(void)
{
    return g.phase == PH_SHOWN;
}

uint16_t pdos_leader_wnd(void)
{
    return g.wnd;
}

int pdos_leader_pointer_hidden(void)
{
    return g.hidden != 0u;
}

int pdos_leader_box_font(int *font)
{
    int ok = 1;
    int16_t mood = (int16_t)rd16(VA_LEADER_MOOD, &ok);
    int16_t civ, tribe;
    if (!ok || mood == -1) {
        return 0;
    }
    civ = (int16_t)rd16(VA_LEADER_CIV, &ok);
    tribe = ok && civ >= 0 && civ < 8 ? (int16_t)rd16(VA_PLAYER_CIV_ID + 2u * (uint32_t)civ, &ok) : (int16_t)-1;
    if (!ok || tribe < 0 || tribe >= PDOS_LEADER_TRIBES) {
        return 0;
    }
    if (font != NULL) {
        *font = pdos_leader_font(g_q.u8(PDOS_T_LEADER_FONT, (uint32_t)tribe));   /* O6:180F..1833 */
    }
    return 1;
}

int pdos_leader_box_place(uint16_t hwnd, int16_t *x, int16_t *y)
{
    if (hwnd == 0u || hwnd != g.wnd) {
        return 0;
    }
    *x = BOX_X;                         /* O6:254E..2554, R:0238:0008(text, 24h, 8Bh) */
    *y = BOX_Y;
    return 1;
}

int pdos_leader_claim(uint8_t kind, uint16_t key, int32_t dev_w, int32_t dev_h, int rule_set, PdosShadowRes *res)
{
    if (rule_set != PDOS_RS_DOS || key == 0u || g.wnd == 0u || g.phase == PH_NONE) {
        return 0;                                   /* only in the audience: from LoadLeaderScreen's entry at
                                                       RequestLeaderAudience's call (1160:225F) while the screen
                                                       loads or shows; any other dialog 142 window is the scene
                                                       engine's (row 19's N window) */
    }
    if (kind == PDOS_SK_WINDOW && key == g.wnd) {
        int32_t w = pdos_shadow_logical_size(dev_w);
        int32_t h = pdos_shadow_logical_size(dev_h);
        res->res = PDOS_RES_LOGICAL;                /* the leader window */
        res->w = w < 1 ? 1 : w;
        res->h = h < 1 ? 1 : h;
        return 1;
    }
    if (kind == PDOS_SK_BITMAP && (key == g.bmp || key == port_bitmap())) {
        g.bmp = key;                                /* the leader port's bitmap (replaced: followed) */
        res->res = PDOS_RES_MAP;                    /* at the device resolution, as the palace port's (D7j) */
        res->w = dev_w < 1 ? 1 : dev_w;
        res->h = dev_h < 1 ? 1 : dev_h;
        return 1;
    }
    return 0;
}

void pdos_leader_absorb(void)
{
    g_d.absorbed++;
}

static uint8_t g_mark;                      /* the claimed shadows' context */

void pdos_leader_note_box(int16_t x, int16_t y, int16_t first, int16_t rows, int16_t h, int font)
{
    g_d.boxes++;
    if (g_d.boxes == 1u || (g_d.box_rows < 2 && rows > g_d.box_rows)) {   /* the first choice kept */
        g_d.box_x = x;
        g_d.box_y = y;
        g_d.box_first = first;
        g_d.box_rows = rows;
        g_d.box_h = h;
        g_d.box_font = (int16_t)font;
    }
}

void *pdos_leader_mark(void)
{
    return &g_mark;
}

int pdos_leader_owns(PdosShadow *s)
{
    return s != NULL && pdos_shadow_ctx(s) == (void *)&g_mark;
}

void pdos_leader_set_log(void (*fn)(void *ctx, const struct PdosLogStep *s), void *ctx)
{
    g_log = fn;
    g_log_ctx = ctx;
}

void pdos_leader_reset(void)
{
    const uint8_t *t = NULL;
    uint32_t len = 0u;
    if (g_q.read == NULL) {
        pdos_leader_set_query(NULL);
    }
    memset(&g, 0, sizeof g);
    g.last = -1;
    g.core_portrait = -1;
    memset(&g_d, 0, sizeof g_d);
    memset(&g98, 0, sizeof g98);
    if (pdos_assets_status() == PDOS_OK) {
        t = pdos_table(PDOS_T_LEADER_FONT, &len);   /* [DGROUP:640A]:0000, 16 bytes by tribe (B 10.1, OB8) */
    }
    pdos_fontmap_set_leader_table(t != NULL && len >= PDOS_LEADER_TRIBES ? t : NULL);
    (void)pdos_prov_rule(PDOS_PROV_T2_PIC_LO, PDOS_PROV_T2_PIC_HI, pdos_prov_t2);
    (void)pdos_prov_rule(PDOS_PROV_T5_PIC_LO, PDOS_PROV_T5_PIC_HI, pdos_prov_t5);
}

const PdosLeaderDiag *pdos_leader_diag(void)
{
    return &g_d;
}

static size_t line_field(size_t pos, const char *name, uint32_t v)
{
    char digits[10];
    size_t n = 0u;
    if (pos + 1u < sizeof g_line) {
        g_line[pos++] = ' ';
    }
    while (*name != '\0' && pos + 1u < sizeof g_line) {
        g_line[pos++] = *name++;
    }
    if (pos + 1u < sizeof g_line) {
        g_line[pos++] = ' ';
    }
    do {
        digits[n++] = (char)('0' + (int)(v % 10u));
        v /= 10u;
    } while (v != 0u && n < sizeof digits);
    while (n > 0u && pos + 1u < sizeof g_line) {
        g_line[pos++] = digits[--n];
    }
    g_line[pos] = '\0';
    return pos;
}

const char *pdos_leader_diag_line(void)
{
    size_t pos;
    memcpy(g_line, "leader", 7u);
    pos = 6u;
    pos = line_field(pos, "screens", g_d.screens);
    pos = line_field(pos, "composed", g_d.composed);
    pos = line_field(pos, "figures", g_d.figures);
    pos = line_field(pos, "idle", g_d.idle);
    pos = line_field(pos, "faces", g_d.faces);
    pos = line_field(pos, "attendants", g_d.attendants);
    pos = line_field(pos, "frame_bad", g_d.frame_bad);
    pos = line_field(pos, "pic_missing", g_d.pic_missing);
    pos = line_field(pos, "table_bad", g_d.table_bad);
    pos = line_field(pos, "portrait_differs", g_d.portrait_differs);
    pos = line_field(pos, "ends", g_d.ends);
    pos = line_field(pos, "absorbed", g_d.absorbed);
    pos = line_field(pos, "unread", g_d.unread);
    pos = line_field(pos, "boxes", g_d.boxes);
    pos = line_field(pos, "box_x", (uint32_t)(uint16_t)g_d.box_x);
    pos = line_field(pos, "box_y", (uint32_t)(uint16_t)g_d.box_y);
    pos = line_field(pos, "box_first", (uint32_t)(uint16_t)g_d.box_first);
    pos = line_field(pos, "box_rows", (uint32_t)(uint16_t)g_d.box_rows);
    pos = line_field(pos, "box_h", (uint32_t)(uint16_t)g_d.box_h);
    (void)line_field(pos, "box_font", (uint32_t)(uint16_t)g_d.box_font);
    return g_line;
}
