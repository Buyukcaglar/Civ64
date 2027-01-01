/*
 * pdos_scn_cityview.glue.c - the DOS city view, the founding scene and the city animations (pdos_scn_cityview.h;
 * extension D7e), and the PC-98's.  What is drawn, where, in what order and for how long is the program's: O19:0000,
 * O19:167B, 18C1, 1AE1 and O22:0EAF (the PC-98's OVL19 and OVL22), recompiled from the builder's own copy
 * (recomp/editions16.py) and run on a machine of this file (pdos_frm.h).  civ64's: the core's state put into the
 * program's words, the drawing its calls do, the timeline's waits, the Windows scene's windows and ports, the rows, the
 * shadows.  Portable C.
 */
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "observe.h"
#include "pdos_assets.h"
#include "pdos_charmap.h"
#include "pdos_common.h"
#include "pdos_compose.h"
#include "pdos_draw.h"
#include "pdos_ega.h"                                /* OPT-GFX-EGA-04 */
#include "../../recomp/editions/pdos_frm.h"
#include "pdos_fx.h"
#include "pdos_glyph.h"
#include "pdos_p98.h"                                /* OPT-GFX-PC98-04 */
#include "pdos_p98st.h"
#include "pdos_pal.h"
#include "pdos_registry.h"
#include "pdos_scene.h"
#include "pdos_scn_cityview.h"
#include "pdos_shadow.h"
#include "pdos_tl.h"
#include "pdos_ui.h"
#include "w16_obs.h"

/* the scene rows (DOS-PROFILE.md 1.2..1.5) */
#define ROW_PICTURE 25u                     /* dialog 148: the scenes' window */
#define ROW_VIEW 88u                        /* ShowCityView 11B0:0000 (City > Aerial View of City) */
#define ROW_CITY 97u                        /* ProcessCity: the DOS city screen (pdos_scn_city) */
#define ROW_FOUND 109u                      /* ShowCityFoundedAnimation 11B8:14E5 */
#define ROW_CAPTURE 111u                    /* PlayCityCaptureAnimation 11B0:1B63 */
#define ROW_DISORDER 112u                   /* PlayCivilDisorderAnimation 11B0:1FAC */
#define ROW_CELEBRATE 113u                  /* PlayCelebrationAnimation 11B0:237C */

/* the call sites (return addresses) of the core's scene functions (core/seg055_11B0_p1_r.c, seg055_11B0_p2.c,
 * seg056_11B8_p2.c) */
#define RA_VIEW_DLG 0x11B00A3Bu             /* GR_DialogOpen(0x94, 0x41, &g_cityViewDialog), 11B0:0A36 */
#define RA_VIEW_NAME 0x11B01068u            /* DrawCenteredShadowedScreenText(name, A0h, 2, 0Eh), 11B0:1063 */
#define RA_VIEW_LINE 0x11B010ACu            /* the year (y 11h) or the pending message (y 0Fh), 11B0:10A7 */
#define RA_VIEW_COPY 0x11B010FEu            /* CopyPortToWindow(g_cityViewPort, ...), 11B0:10F9 */
#define RA_CAPTURE_COPY 0x11B01EF4u         /* CopyPortToWindow: a frame of the capture animation, 11B0:1EEF */
#define RA_DISORDER_COPY 0x11B022C4u        /* the civil disorder animation's frame, 11B0:22BF */
#define RA_CELEBRATE_COPY 0x11B0261Au       /* the celebration's frame, 11B0:2615 */
#define RA_FOUND_DLG 0x11B8150Du            /* GR_DialogOpen(0x94, 0x41, &dialog), 11B8:1508 */
#define RA_FOUND_CAPTION 0x11B81698u        /* DrawCenteredShadowedScreenText(caption, A0h, 4, 0Eh), 11B8:1693 */
#define RA_FOUND_FIRST 0x11B816DCu          /* CopyPortToWindow: the background and the caption, 11B8:16D7 */
#define RA_FOUND_STEP 0x11B8181Du           /* CopyPortToWindow: one step, 11B8:1818 */
#define SEG_VIEW 0x11B0u                    /* the view's and the animations' segment */
#define SEG_FOUND 0x11B8u                   /* the founding scene's segment */

/* the core's globals (claude/src; core/gen/civ_layout.h) */
#define VA_CITIES 0x142054FCu               /* g_cities[128]: 28 bytes (DOS DGROUP:70EC + 1Ch city) */
#define CITY_REC 28u
#define VA_WONDER_CITY 0x12D8393Eu          /* g_wonderCities[22] (DOS DGROUP:6EA8) */
#define VA_KNOWN_ADV 0x12D83F0Eu            /* g_civKnownAdvances[8][5] (DOS DGROUP:E3C8) */
#define VA_HUMAN 0x12D84300u                /* g_humanPlayer (DOS DGROUP:D7EE) */
#define VA_SPECIALISTS 0x126000D4u          /* g_citySpecialistCount (DOS DGROUP:E8B8) */
#define VA_HAPPY 0x126000DEu                /* g_cityHappyCount (DOS DGROUP:70E2) */
#define VA_UNHAPPY 0x126000E0u              /* g_cityUnhappyCount (DOS DGROUP:70E4) */
#define VA_VIEW_PORT 0x13B000F0u            /* g_cityViewPort */
#define OF_PORT_BITMAP 0x1Au                /* a GrPort's graf hBitmap (pdos_shadow.h, D6a) */
#define OF_GRID 0x110u                      /* ShowCityView's grid [bp-110h] (DOS [bp-172h]) */

#define TEXT_MAX 160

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

static uint16_t def_u16(int table, uint32_t i)
{
    return pdos_assets_status() == PDOS_OK ? pdos_table_u16(table, i) : 0u;
}

static PdosCityviewQ g_q = {def_read, def_pic, def_u16};

void pdos_cityview_set_query(const PdosCityviewQ *q)
{
    g_q.read = def_read;
    g_q.pic = def_pic;
    g_q.u16 = def_u16;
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
    }
}

/* ---- state ------------------------------------------------------------------------------------------------------- */
enum { JOB_NONE = 0, JOB_VIEW, JOB_FOUND_FADE, JOB_FOUND_IN };
enum { PC_START = 0, PC_FOUND_FADED, PC_VIEW, PC_RUN, PC_BUILT, PC_WAIT, PC_P98_OUT, PC_P98_SHOW,
       PC_P98_IN, PC_P98_FOUND_IN };
#define BMPS 16
#define PORTS 8

typedef struct Snap {                                /* the view's city, read at the core's copy */
    int8_t grid[PDOS_CV_CELLS];
    uint32_t bld;                                    /* g_cities[city] +0 (DOS [70ECh], [70EEh]) */
    int owner, size;
    uint16_t spec_types;                             /* +14h (R:0D12:6DA1) */
    int16_t wcity[PDOS_CV_WONDERS];
    int human;
    uint16_t adv[2][5];                              /* the advances known: the owner's, the human player's */
    int happy, unhappy, spec;
} Snap;

static struct {
    /* the founding (O22:0EAF) */
    uint8_t found;                                   /* between ShowCityFoundedAnimation's entry and its exit */
    uint8_t found_drawn;                             /* its first copy drawn */
    uint8_t found_view;                              /* a view ran inside it */
    int16_t found_city;
    uint16_t found_steps;
    /* the view (O19:0000) */
    uint8_t view;                                    /* from ShowCityView's entry to its window's end */
    uint8_t view_in;                                 /* inside ShowCityView */
    uint8_t view_drawn;
    uint8_t view_go;                                 /* the program may draw the view (after the founding's fade) */
    uint8_t over_city;                               /* the view entered over the shown DOS city screen (its VIEW) */
    int16_t city, mode;
    uint32_t bp;                                     /* ShowCityView's BP (its entry's arg_base - 6) */
    Snap s;
    /* the animation */
    uint8_t anim;                                    /* PdosCvAnim */
    uint16_t anim_row;
    uint16_t anim_frames;
    int anim_pic;                                    /* the core's picture id, 0 none */
    /* windows, ports */
    uint8_t opening;                                 /* the next dialog 148 is the scene's (to GR_DialogOpen's exit) */
    uint16_t wnd;
    uint32_t pend_port;                              /* the port of the pending GR_PicRead / GR_PortOpen / ... */
    uint32_t port[PORTS];                            /* the scenes' ports (their bitmaps read at the claim) */
    uint8_t nport;
    uint16_t bmp[BMPS];
    uint8_t nbmp;
    /* rows: set, and their readiness before */
    uint8_t r25, r88, r109, ranim;
    uint8_t r25_was, r88_was, r109_was, ranim_was;
    /* the core's strings (folded), ruling 6 */
    uint8_t name[TEXT_MAX], year[TEXT_MAX], msg[TEXT_MAX], caption[TEXT_MAX];
    uint8_t has_msg;
    /* the timeline's job */
    uint8_t job;
    uint16_t at;                                     /* where the view's program goes on, with its mode and pass */
    int16_t run_mode;
    uint8_t run_built;
    /* OPT-GFX-PC98-04: the PC-98 fade root 1000:06A6 (its colours, error terms and target) */
    uint8_t f98_cur[16][3], f98_err[16][3], f98_pal[16][3];
    uint8_t f98_out, f98_pass;
} g;
static PdosCityviewDiag g_d;
static char g_line[512];
static void (*g_log)(void *ctx, const struct PdosLogStep *s);
static void *g_log_ctx;
static uint8_t g_mark;                               /* the claimed shadows' context */
static PdosTl g_tl;                                  /* the TX effects (fades, cycling, the 60 frames, G#10) */
static PdosTlSession g_ses;

static void log_step(const char *op, const char *dos, int32_t arg, uint64_t t_us)
{
    PdosLogStep s;
    if (g_log == NULL) {
        return;
    }
    s.op = op;
    s.dos = dos;
    s.seq = (uint8_t)PDOS_SEQ_INTRO;                 /* a probe step (TS), as the palace's */
    s.frame = 0u;
    s.us = t_us;
    s.arg = arg;
    g_log(g_log_ctx, &s);
}

/* ---- the programs' numbers and routines -------------------------------------------------------------------------- */
#ifdef _MSC_VER
#pragma optimize("", off)                    /* the generated routines take the optimiser very long */
#endif
/*@RECOMP*/
#ifdef _MSC_VER
#pragma optimize("", on)
#endif
#if defined(CIV_NO_EDITION) || defined(CIV_NO_DOS)
static int rc_cv19(DosCpu *c) { (void)c; return DOSC_LOST; }
static int rc_cv22(DosCpu *c) { (void)c; return DOSC_LOST; }
static int rc_cvroot(DosCpu *c) { (void)c; return DOSC_LOST; }
#endif
#if defined(CIV_NO_EDITION) || defined(CIV_NO_PC98)
static int rc_cv98(DosCpu *c) { (void)c; return DOSC_LOST; }
static int rc_cv98f(DosCpu *c) { (void)c; return DOSC_LOST; }
static int rc_cv98root(DosCpu *c) { (void)c; return DOSC_LOST; }
static int rc_cv98spec(DosCpu *c) { (void)c; return DOSC_LOST; }
#endif

/* DGROUP of CIV.EXE, then of the PC-98's */
typedef struct Words {
    uint16_t city, wcity, adv, human, happy, unhappy, spec, spec_city, dx, dy, house, bld, road, wonder, far_, scr, pg,
        text, adx, ady;
} Words;
static const Words W = {0x70EC, 0x6EA8, 0xE3C8, 0xD7EE, 0x70E2, 0x70E4, 0xE8B8, 0x653E, 0x1882, 0x18E4,
                        0x817A, 0x81A2, 0x6880, 0x68A0, 0x6444, 0x00AA, 0x19D4, 0xBA06, 0x4F42, 0x4F4A};
static const Words W98 = {0x7FC2, 0x7F7E, 0xCB26, 0xBFB0, 0x7FB8, 0x7FBA, 0xD01A, 0x7894, 0x1966, 0x19C8,
                          0x9C98, 0x9CC0, 0xBEBC, 0xBFCC, 0x750E, 0x1BE6, 0x1ACC, 0xA3EA, 0x4E80, 0x4E88};
#define D_VGA 0xD762u
#define D98_BUF1 0xBCCCu                    /* the far pointers of the two sprite files that are open */
#define D98_BUF2 0xBCC8u
#define FAR_SEG 0x5000u                     /* where the wonders' rectangles are */
#define CITY_BYTES 0x1Cu                    /* a city's record: +7 the size, +0Bh the owner, +14h the specialists */
#define N_HOUSE 20                          /* the handle tables */
#define N_BLD 23
#define N_BLD_ALL 0x30
#define N_ROAD 16
#define N_CUT 96
#define LOCALS 0x1E0u                       /* room for any frame here */
#define H_CUT 0x1000                        /* a cut of a picture; the PC-98: a file's sprite */
#define H_ROAD 0x2000                       /* slots, for the rules */
#define H_HOUSE 0x2100
#define H_BLD 0x2200
#define H_WONDER 0x2300

/* the pictures' names in DGROUP (ovl19's, ovl22's) */
static const struct { uint16_t off; int16_t file; } g_names[] = {
    {0x4E98, PDOS_F_HILL_PIC}, {0x4EA1, PDOS_F_HILL_PIC}, {0x4EBC, PDOS_F_POP_PIC}, {0x4EC8, PDOS_F_CITYPIX1_PIC},
    {0x4ED5, PDOS_F_CITYPIX3_PIC}, {0x4EE2, PDOS_F_CITYPIX2_PIC}, {0x4EEF, PDOS_F_WONDERS_PIC},
    {0x4EFB, PDOS_F_WONDERS2_PIC}, {0x4F08, PDOS_F_INVADERS_PIC}, {0x4F15, PDOS_F_INVADER2_PIC},
    {0x4F22, PDOS_F_INVADER3_PIC}, {0x4F2F, PDOS_F_RIOT_PIC}, {0x4F38, PDOS_F_RIOT2_PIC}, {0x4F52, PDOS_F_LOVE1_PIC},
    {0x4F5C, PDOS_F_LOVE2_PIC}, {0x536E, PDOS_F_SETTLERS_PIC}, {0x537B, PDOS_F_HILL_PIC}, {0x5384, PDOS_F_HILL_PIC}};
static const struct { uint16_t off; const char *file; } g_names98[] = {
    {0x4E3E, "POP.SPC"}, {0x4E46, "INVADERS.SPC"}, {0x4E53, "INVADER2.SPC"}, {0x4E60, "INVADER3.SPC"},
    {0x4E6D, "RIOT.SPC"}, {0x4E76, "RIOT2.SPC"}, {0x4E90, "LOVE1.SPC"}, {0x4E9A, "LOVE1B.SPC"}, {0x4EA5, "LOVE2.SPC"},
    {0x4EAF, "LOVE2B.SPC"}, {0x4EBA, "CITYPIX1.SPC"}, {0x4EC7, "CITYPIX3.SPC"}, {0x4ED4, "CITYPIX2.SPC"},
    {0x4EE1, "WONDERS1.SPC"}, {0x4EEE, "WONDERS2.SPC"}, {0x5311, "SETTLERS.SPC"}};
#define N_OF(a) ((int)(sizeof(a) / sizeof((a)[0])))

/* the animations' routines: the pictures' loading, the saved half, a frame, one figure of it; the PC-98's loading and
 * its loop of figures, in which x is known at `at98` */
typedef struct AnimAt {
    uint16_t load, loaded, save, saved, frame, framed, body, next, load98, loaded98, loop98, looped98, at98;
} AnimAt;
static const AnimAt g_at[4] = {
    {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {0x16AA, 0x17AC, 0x17AC, 0x17CF, 0x17EE, 0x187D, 0x1816, 0x1852, 0x163E, 0x16DB, 0x1757, 0x179F, 0x1797},
    {0x18D7, 0x19BE, 0x19BE, 0x19E1, 0x1A00, 0x1AA2, 0x1A28, 0x1A73, 0x1832, 0x18B7, 0x1933, 0x1992, 0x197E},
    {0x1AF2, 0x1B74, 0x1B79, 0x1B9C, 0x1BBA, 0x1C64, 0x1BE2, 0x1C35, 0x1A1F, 0x1ACE, 0x1B4C, 0x1BB8, 0x1BA4}};
/* the core's picture: its animation, and what the loading is told about the advances it asks for (bit 0 first) */
static const struct { int16_t id, kind; uint32_t known; } g_pics[] = {
    {0xD10, PDOS_CV_ANIM_INVADERS, 3u}, {0xD11, PDOS_CV_ANIM_INVADERS, 1u}, {0xD12, PDOS_CV_ANIM_INVADERS, 0u},
    {0xD0E, PDOS_CV_ANIM_RIOT, 1u}, {0xD0F, PDOS_CV_ANIM_RIOT, 0u},
    {0xD0C, PDOS_CV_ANIM_LOVE, 0u}, {0xD0D, PDOS_CV_ANIM_LOVE, 1u}};

/* a sprite call that is taken down and not drawn */
typedef struct Shot {
    uint16_t ip;                            /* behind the call */
    int16_t x, y, k;                        /* k: the animations' figure */
    uint16_t h;
} Shot;
typedef struct Run {
    PdosMach *m;
    PdosTl *tl;
    uint16_t end[2];                        /* the probes at which the run ends */
    uint8_t forced;                         /* the questions after an advance are answered by `known`, bit 0 first */
    uint8_t black;                          /* R:0238:1BEB was reached */
    uint32_t known;
    int file;                               /* the picture on page 1 that cuts are taken of */
    PdosCvCut cut[N_CUT];
    int ncut;
    int file98[3];                          /* the open sprite files */
    Shot *shot;
    int nshot, max;
    int k, x;                               /* the figure whose x is wanted */
} Run;

/* ---- the machine ------------------------------------------------------------------------------------------------- */
static int blit(PdosSurf *dst, int32_t x, int32_t y, const PdosCvCut *c);
static int pic_to(PdosSurf *dst, int file);
static PdosPort port_page(PdosMach *m, int page);
static void message_box(PdosMach *m, PdosPort *p1, int16_t x, int16_t y);
static int draw98(PdosSurf *dst, const PdosCv98Spr *sp);

static PdosPort port_rec(const Run *q, uint16_t rec)
{
    PdosPort p = port_page(q->m, frm_r(rec) & 3);
    p.font = (uint16_t)frm_r(rec + 0x10u);
    return p;
}

/* the handle of a PC-98 sprite is its file (1..) and its number */
static int spr_of(uint16_t h, PdosCv98Spr *out)
{
    int f = (h - H_CUT) >> 8;
    memset(out, 0, sizeof *out);
    if (h < H_CUT || f >= N_OF(g_names98)) {
        return 0;
    }
    out->file = g_names98[f].file;
    out->index = (int16_t)(h & 0xFF);
    return 1;
}

/* G#6, G#32 and the PC-98's G6, G33 (port, x, y, handle); ip: behind the call, which says what is drawn */
static void sprite(Run *q, uint16_t ip, uint16_t rec, int x, int y, uint16_t h, int p98)
{
    static const struct { uint16_t ip; uint8_t what; } at_[2][5] = {
        {{0x09D9, 5}, {0x1029, 1}, {0x1066, 2}, {0x10B7, 3}, {0x111A, 4}},
        {{0x0AEC, 5}, {0x1264, 1}, {0x12AB, 2}, {0x0ED4, 3}, {0x0F63, 4}}};
    PdosSurf *dst;
    int ok = 0;
    int i;
    int what = 0;
    if (q->shot != NULL) {
        if (q->nshot < q->max) {
            Shot *s = &q->shot[q->nshot];
            s->ip = ip;
            s->x = (int16_t)x;
            s->y = (int16_t)y;
            s->h = h;
            s->k = frm_fr(-0x24);
        }
        q->nshot++;
        return;
    }
    if (q->m == NULL) {
        return;
    }
    dst = &q->m->page[frm_r(rec) & 3];
    if (p98) {
        PdosCv98Spr sp;
        if (spr_of(h, &sp)) {
            sp.x = (int16_t)x;
            sp.y = (int16_t)y;
            ok = draw98(dst, &sp);
        }
    } else if (h >= H_CUT && h < H_CUT + q->ncut) {
        const PdosCvCut *c = &q->cut[h - H_CUT];
        ok = c->w > 0 && c->h > 0 && blit(dst, x, y, c);
    }
    for (i = 0; i < 5; i++) {
        if (at_[p98][i].ip == ip) {
            what = at_[p98][i].what;
        }
    }
    if (what == 0) {
        if (ip < 0x1111u) {
            g_d.buildings += (uint32_t)(ok && ip >= 0x0A1Fu);   /* the walls, the coast and the 1000h row */
        } else if (ip < 0x1622u) {
            g_d.citizens += (uint32_t)ok;
        }
        return;
    }
    if (!ok) {
        g_d.cell_bad++;
    } else if (what == 1) {
        g_d.roads++;
    } else if (what == 2) {
        g_d.houses++;
    } else if (what == 3) {
        g_d.buildings++;
    } else {
        g_d.wonders++;
    }
}

/* in a hook of a far call: the program's own routine is run on the same stack */
static int sub(DosCpu *c, int (*prog)(DosCpu *), uint16_t seg, uint16_t ip)
{
    uint16_t cs = c->cs;
    uint16_t back = c->ip;
    int k;
    dosc_w16(c, c->ss, c->sp, DOSC_END_IP);
    dosc_w16(c, c->ss, (uint16_t)(c->sp + 2u), DOSC_END_CS);
    c->cs = seg;
    c->ip = ip;
    k = prog(c);
    c->cs = cs;
    c->ip = back;
    return k == DOSC_DONE ? 0 : DOSC_WAIT;
}

/* the answer to a question after an advance: the program's, unless it is given */
static int asked(Run *q, DosCpu *c, int kind, int (*prog)(DosCpu *), uint32_t v)
{
    if (!q->forced) {
        return sub(c, prog, (uint16_t)(v >> 16), (uint16_t)v);
    }
    c->ax = (uint16_t)(q->known & 1u);
    q->known >>= 1;
    dosc_ret(c, kind, 0u);
    return 0;
}

static void put_text(uint16_t off, const uint8_t *s)
{
    memcpy(frm_at(off), s, strlen((const char *)s) + 1u);
}

/* what the timeline's calls do: 1 when the program waits there */
static int timeline(Run *q, DosCpu *c, uint32_t v, const int *a)
{
    PdosTl *tl = q->tl;
    PdosDac to;
    if (tl == NULL) {
        return 0;
    }
    switch (v) {
    case 0x000004AAu: {                     /* (steps, palette): HILL.PAL's */
        const PdosPic *pal = g_q.pic(PDOS_F_HILL_PAL);
        if (pal == NULL) {
            g_d.pic_missing++;
            return 0;
        }
        pdos_dac_from_m0(&to, pal);
        pdos_tl_step(tl, "cityview_fade_in", "O19:0EB9", a[0]);
        g_d.fades++;
        pdos_tl_fade(tl, &to, a[0], "O19:0EB9");
        return 1;
    }
    case 0x000004D4u:                       /* (steps, r, g, b) */
        pdos_dac_fill(&to, (uint8_t)a[1], (uint8_t)a[2], (uint8_t)a[3]);
        pdos_tl_step(tl, "found_fade", "O22:10FC", a[0]);
        g_d.fades++;
        pdos_tl_fade(tl, &to, a[0], "O22:10FC");
        return 1;
    case 0x00000382u:                       /* (slot, rate, first, last) */
        (void)pdos_tl_cycle_setup(tl, a[0], a[1], a[2], a[3], "O19:0ED8");
        return 0;
    case 0x000003FAu:
        pdos_tl_cycle_start(tl, a[0], "O19:0EE4");
        pdos_tl_step(tl, "cityview_cycle", "O19:0ED8", a[0]);
        return 0;
    case 0x0000042Bu:
        pdos_tl_cycle_stop(tl, a[0], "O19:0FE6");
        return 0;
    case 0x01820134u:                       /* (frames) */
        pdos_tl_step(tl, "cityview_built", "O19:0F3D", a[0]);
        pdos_tl_wait_frames(tl, a[0], "O19:0F3D");
        return 1;
    case 0x000007B5u:                       /* (page, n) */
        pdos_tl_step(tl, "cityview_dissolve", "O19:0E3C", a[1]);
        g_d.dissolves++;
        pdos_tl_dissolve(tl, a[0], (uint16_t)a[1], "O19:0E3C");
        return 1;
    case 0x14590918u:                       /* a key: the end is the core's (its window) */
        pdos_tl_hold(tl, "O19:0F7D");
        c->ip = 0x0F7Du;
        return 1;
    default:
        return 0;
    }
}

static int probe(Run *q, DosCpu *c)
{
    int i;
    for (i = 0; i < 2; i++) {
        if (q->end[i] == c->ip) {
            return DOSC_WAIT;
        }
    }
    if (c->cs == FRM_OVL) {
        switch (c->ip) {
        case 0x0A2F:                        /* the lone roads: the core has cleaned its grid */
            c->ip = 0x0AFAu;
            break;
        case 0x0B4A:                        /* a neighbour outside the grid (the frame's bytes there) is nothing */
            if (c->di >= PDOS_CV_CELLS) {
                c->ax = 0x00FFu;
            }
            break;
        case 0x0E14:
            g_d.renders++;
            break;
        case 0x0E94:                        /* page 1 is on the screen */
            if (q->tl != NULL) {
                pdos_compose_note_n_drawn();
                pdos_tl_step(q->tl, "cityview_draw", "O19:0E47", 1);
            }
            break;
        case 0x0F1F:
            if (frm_fr(8) == -1 && frm_fr(-0x82) == 0) {
                pdos_compose_note_n_drawn();        /* the citizens */
            }
            break;
        default:
            break;
        }
    } else {
        switch (c->ip) {
        case 0x0B58:                        /* as O19:0A2F */
            c->ip = 0x0C9Au;
            break;
        case 0x0D4C:                        /* as O19:0B4A */
            if ((uint16_t)(c->bx - c->bp) >= PDOS_CV_CELLS) {
                c->ax = 0x00FFu;
            }
            break;
        case 0x1797:
        case 0x197E:
        case 0x1BA4:                        /* a figure's x */
            if (frm_fr(-0x24) == q->k) {
                q->x = (int16_t)c->si;
            }
            break;
        default:
            break;
        }
    }
    return 0;
}

static int hook(DosCpu *c, int kind, uint32_t v)
{
    Run *q = (Run *)c->ctx;
    PdosMach *m = q->m;
    PdosPort p, d;
    int a[8];
    unsigned i;
    if (kind == DOSC_PROBE) {
        return probe(q, c);
    }
    if (kind == DOSC_INT) {                 /* the overlay call at ovl19's 15EB: a specialist's type */
        int k;
        dosc_push(c, 0u);
        dosc_push(c, 0u);
        k = sub(c, rc_cv98spec, FRM_OVL98, 0x662Au);
        c->ip = 0x15F0u;
        return k;
    }
    if (kind != DOSC_FAR) {
        return DOSC_WAIT;
    }
    for (i = 0u; i < 8u; i++) {
        a[i] = (int16_t)dosc_arg(c, kind, i);
    }
    switch (v) {
    case 0x1DC4007Cu:
    case 0x0D126DA1u:
        return sub(c, rc_cvroot, (uint16_t)(v >> 16), (uint16_t)v);
    case 0x0ADE22B5u:
        return asked(q, c, kind, rc_cvroot, v);
    case 0x12FF0088u:
        return sub(c, rc_cv98root, 0x12FFu, 0x0088u);
    case 0x08252508u:
        return asked(q, c, kind, rc_cv98root, v);
    case 0x204532B4u: {                     /* a long shifted left by cl */
        uint32_t t = (((uint32_t)c->dx << 16) | c->ax) << (c->cx & 31u);
        c->ax = (uint16_t)t;
        c->dx = (uint16_t)(t >> 16);
        break;
    }
    case 0x1AC301A0u:                       /* the PC-98's locals: ax bytes */
        dosc_ret(c, kind, 0u);
        c->sp = (uint16_t)(c->sp - c->ax);
        return 0;
    case 0x0000077Du:                       /* G#2 (page, x, y, w, h) */
        c->ax = 0u;
        if (q->ncut < N_CUT) {
            PdosCvCut *k = &q->cut[q->ncut];
            k->file = q->file;
            k->x = (int16_t)a[1];
            k->y = (int16_t)a[2];
            k->w = (int16_t)a[3];
            k->h = (int16_t)a[4];
            c->ax = (uint16_t)(H_CUT + q->ncut++);
        }
        break;
    case 0x1FA10254u:                       /* (page, name): only HILL.PIC is seen on it */
        q->file = -1;
        for (i = 0u; i < (unsigned)N_OF(g_names); i++) {
            if (g_names[i].off == (uint16_t)a[1]) {
                q->file = g_names[i].file;
            }
        }
        if (m != NULL && q->file == PDOS_F_HILL_PIC) {
            (void)pic_to(&m->page[a[0] & 3], q->file);
        }
        break;
    case 0x1FA1026Cu:                       /* HILL.PIC's palette (EGRAPHIC takes none) */
        if (m != NULL && m->vga) {
            const PdosPic *hill = g_q.pic(PDOS_F_HILL_PIC);
            if (hill != NULL) {
                pdos_dac_load_m0(&m->dac, hill);
            }
        }
        break;
    case 0x1A1B037Cu:                       /* (buffer, its segment, name) */
        for (i = 0u; i < (unsigned)N_OF(g_names98); i++) {
            if (g_names98[i].off == (uint16_t)a[2]) {
                q->file98[a[0] == 2 ? 2 : 1] = (int)i;
            }
        }
        break;
    case 0x1A1B0392u:                       /* (number, buffer, its segment) */
        c->ax = (uint16_t)(H_CUT + (q->file98[a[1] == 2 ? 2 : 1] << 8) + (a[0] & 0xFF));
        break;
    case 0x1A1B0322u: {                     /* (page, name, ..): HILL.PIC */
        const PdosP98Pic *hill = pdos_p98_pic("HILL.PIC");
        if (m != NULL && (hill == NULL || !pdos_load_p98_pic(m, a[0] & 3, hill, 1, 0))) {
            g_d.pic_missing++;
        }
        break;
    }
    case 0x00000797u:
    case 0x0000084Du:
        sprite(q, c->ip, (uint16_t)a[0], a[1], a[2], (uint16_t)a[3], 0);
        break;
    case 0x00DC01F3u:
    case 0x00DC02B0u:
        sprite(q, c->ip, (uint16_t)a[0], a[1], a[2], (uint16_t)a[3], 1);
        break;
    case 0x000007FBu:                       /* G#20 (port, x, y, w, h, port, x, y) */
        if (m != NULL) {
            p = *pdos_mach_port(m, frm_r((uint16_t)a[0]) & 3);
            d = *pdos_mach_port(m, frm_r((uint16_t)a[5]) & 3);
            pdos_copy_rect(&p, (int16_t)a[1], (int16_t)a[2], (uint16_t)a[3], (uint16_t)a[4], &d, (int16_t)a[6],
                           (int16_t)a[7]);
        }
        break;
    case 0x00000BFAu:                       /* (port, x, y, w, h, colour) */
        if (m != NULL) {
            p = port_rec(q, (uint16_t)a[0]);
            pdos_fill_rect(&p, (int16_t)a[1], (int16_t)a[2], (int16_t)a[3], (int16_t)a[4], (uint16_t)a[5]);
        }
        break;
    case 0x1DC40698u:                       /* (entry, r, g, b) */
        if (m != NULL) {
            pdos_dac_set(&m->dac, a[0], (uint8_t)a[1], (uint8_t)a[2], (uint8_t)a[3]);
        }
        break;
    case 0x02381BEBu:
        q->black = 1u;
        break;
    case 0x145908C6u:                       /* the city's name, the year: the core's strings */
        put_text(W.text, g.found && !g.view ? g.caption : g.name);
        break;
    case 0x02381720u:
        if (!g.found || g.view) {
            put_text(W.text, g.year);
        }
        break;
    case 0x194C0998u:
        put_text(W98.text, g.name);
        break;
    case 0x03581840u:
        put_text(W98.text, g.year);
        break;
    case 0x018200B3u:                       /* (string, x, y, colour) on the screen's port */
        if (m != NULL) {
            p = port_rec(q, (uint16_t)frm_r(W.scr));
            pdos_text_centred(&p, frm_at((uint16_t)a[0]), (int16_t)a[1], (int16_t)a[2], (uint16_t)a[3]);
        }
        break;
    case 0x032100E0u:
        if (m != NULL) {
            p = port_rec(q, (uint16_t)frm_r(W98.scr));
            pdos_text98_centred(&p, frm_at((uint16_t)a[0]), (int16_t)a[1], (int16_t)a[2], (uint16_t)a[3]);
        }
        break;
    case 0x1D050018u:                       /* (text, x, y): the message */
    case 0x12430028u:                       /* the PC-98's, in its pixels; drawn on the page */
        if (m != NULL) {
            int z = v == 0x12430028u ? 2 : 1;
            p = port_page(m, 1);
            message_box(m, &p, (int16_t)(a[1] / z), (int16_t)(a[2] / z));
        }
        break;
    case 0x20452098u:                       /* no key is waiting: the core sees them */
        c->ax = 0u;
        break;
    default:                                /* the timeline; the sound, the pointer, the handles' release: nothing */
        if (timeline(q, c, v, a)) {
            return DOSC_WAIT;
        }
        break;
    }
    dosc_ret(c, kind, 0u);
    return 0;
}

static void start(DosCpu *c, Run *q, PdosMach *m)
{
    memset(q, 0, sizeof *q);
    q->m = m;
    q->file = -1;
    frm_begin(c, hook, q);
    memset(g_frm + FAR_SEG * 16u, 0, 8u * PDOS_CV_WONDERS);
    frm_w(W.scr, FRM_PORT(0));
    frm_w(W.pg, FRM_PORT(1));
    frm_w(W.far_, FAR_SEG);
    frm_w(D_VGA, m != NULL && m->vga != 0u);
}

static void start98(DosCpu *c, Run *q, PdosMach *m)
{
    start(c, q, m);
    memset(frm_at(0u), 0, 0xF000u);
    frm_w(W98.scr, FRM_PORT(0));
    frm_w(W98.pg, FRM_PORT(1));
    frm_w(W98.far_, FAR_SEG);
    frm_w(D98_BUF1, 1);
    frm_w(D98_BUF2, 2);
}

static int go(DosCpu *c, int (*prog)(DosCpu *), uint16_t from, uint16_t to)
{
    Run *q = (Run *)c->ctx;
    q->end[0] = to;
    return frm_run(c, prog, (uint16_t)(prog == rc_cv98 || prog == rc_cv98f ? FRM_OVL98 : FRM_OVL), from, LOCALS) ==
               DOSC_WAIT &&
           (c->ip == to || c->ip == q->end[1]);
}

/* a whole routine of the city view's overlay with its words */
static int whole(DosCpu *c, int p98, uint16_t ip, int a0, int a1, int a2, int a3)
{
    int a[4];
    a[0] = a0;
    a[1] = a1;
    a[2] = a2;
    a[3] = a3;
    return frm_call(c, p98 ? rc_cv98 : rc_cv19, (uint16_t)(p98 ? FRM_OVL98 : FRM_OVL), ip, 1, a, 4) == DOSC_DONE;
}

static void put_far(int w, int k, int v)
{
    uint8_t *b = g_frm + FAR_SEG * 16u + 8u * (unsigned)w + 2u * (unsigned)k;
    b[0] = (uint8_t)v;
    b[1] = (uint8_t)((unsigned)v >> 8);
}

static void put_words(uint32_t off, const int16_t *v, int n)
{
    int i;
    for (i = 0; i < n; i++) {
        frm_w(off + 2u * (uint32_t)i, v[i]);
    }
}

/* every cut of the view is made: all the buildings and the wonders are the city's (0) for that */
static int all_cuts(DosCpu *c, const uint16_t t[4 * PDOS_CV_WONDERS], int owner)
{
    int i;
    for (i = 0; t != NULL && i < 4 * PDOS_CV_WONDERS; i++) {
        put_far(i / 4, i % 4, t[i]);
    }
    for (i = 0; i < 4; i++) {
        *frm_at(W.city + (uint32_t)i) = 0xFFu;
    }
    return whole(c, 0, 0x137Fu, 0, owner, 0, 0);
}

static int all_cuts98(DosCpu *c, int owner)
{
    return whole(c, 1, 0x1C2Eu, 0, owner, 0, 0) && whole(c, 1, 0x1D84u, 0, owner, 0, 0);
}

/* the cut of the handle in a table */
static int cut_at(const Run *q, uint32_t off, PdosCvCut *c)
{
    int h = frm_r(off) - H_CUT;
    if (h < 0 || h >= q->ncut) {
        return 0;
    }
    *c = q->cut[h];
    return 1;
}

static int view_cut(uint32_t off, uint32_t known, PdosCvCut *out)
{
    DosCpu c;
    Run q;
    memset(out, 0, sizeof *out);
    out->file = -1;
    start(&c, &q, NULL);
    q.forced = 1u;
    q.known = known;
    return all_cuts(&c, NULL, 0) && cut_at(&q, off, out);
}

/* ---- the listing's rules ----------------------------------------------------------------------------------------- */
int pdos_cityview_wonder_rect(const uint16_t t[4 * PDOS_CV_WONDERS], int w, int16_t r[4])
{
    DosCpu c;
    Run q;
    int i;
    if (w < 1 || w >= PDOS_CV_WONDERS) {
        return 0;
    }
    memset(r, 0, 4u * sizeof r[0]);
    start(&c, &q, NULL);
    for (i = 0; i < 4 * PDOS_CV_WONDERS; i++) {
        put_far(i / 4, i % 4, t[i]);
    }
    if (!whole(&c, 0, 0x1606u, w, 0, 0, 0) || q.ncut != 1) {
        return 0;
    }
    r[0] = q.cut[0].x;
    r[1] = q.cut[0].y;
    r[2] = q.cut[0].w;
    r[3] = q.cut[0].h;
    return 1;
}

int pdos_cityview_wonder_file(int w)
{
    PdosCvCut c;
    return w >= 1 && w < PDOS_CV_WONDERS && view_cut(W.wonder + 2u * (uint32_t)w, 0u, &c) ? c.file : PDOS_F_WONDERS_PIC;
}

/* the big wonder w alone: its place from its rectangle's corner */
static int big_wonder(int p98, int x, int y, int w, Shot *s)
{
    DosCpu c;
    Run q;
    memset(s, 0, sizeof *s);
    (p98 ? start98 : start)(&c, &q, NULL);
    q.shot = s;
    q.max = 1;
    put_far(w, 0, x);
    put_far(w, 1, y);
    frm_fw(p98 ? -0x8A : -0x88, w);
    return (p98 ? go(&c, rc_cv98, 0x0A88u, 0x0A4Au) : go(&c, rc_cv19, 0x0977u, 0x0939u)) && q.nshot == 1;
}

void pdos_cityview_big_wonder_pos(const int16_t r[4], int w, int16_t *x, int16_t *y)
{
    Shot s;
    (void)big_wonder(0, r[0], r[1], w, &s);
    *x = s.x;
    *y = s.y;
}

/* what the loading is told: the roads' advance for each of the 16, then the buildings' */
static uint32_t known_of(int pix3, int alt)
{
    return (alt ? 0xFFFFu : 0u) | (pix3 ? 0x10000u : 0u);
}

int pdos_cityview_building_cut(int i, int pix3, PdosCvCut *c)
{
    if (i < 0 || i >= N_BLD) {
        c->file = -1;
        return 0;
    }
    return view_cut(W.bld + 2u * (uint32_t)i, known_of(pix3, 0), c);
}

int pdos_cityview_house_cut(int b, int a, int pix3, PdosCvCut *c)
{
    int s = 4 * b + a;
    if (b < 0 || a < 0 || a > 3 || s >= N_HOUSE + N_BLD) {
        c->file = -1;
        return 0;
    }
    return view_cut(W.house + 2u * (uint32_t)s, known_of(pix3, 0), c);      /* the buildings' handles follow */
}

int pdos_cityview_road_cut(int i, int alt, PdosCvCut *c)
{
    if (i < 0 || i >= N_ROAD) {
        c->file = -1;
        return 0;
    }
    return view_cut(W.road + 2u * (uint32_t)i, known_of(0, alt), c);
}

/* the grid's frame: the cell (gx, gy) */
static void put_grid(const int8_t grid[PDOS_CV_CELLS], int gx, int gy, int p98)
{
    int d = p98 ? -2 : 0;
    memcpy(frm_f(-0x172 + d), grid, PDOS_CV_CELLS);
    frm_fw(-0x176 + d, gx);
    frm_fw(-0x178 + d, gy);
}

int pdos_cityview_road_mask(const int8_t grid[PDOS_CV_CELLS], int gx, int gy, const int16_t dx[PDOS_CV_DIRS],
                            const int16_t dy[PDOS_CV_DIRS])
{
    DosCpu c;
    Run q;
    start(&c, &q, NULL);
    put_grid(grid, gx, gy, 0);
    put_words(W.dx, dx, PDOS_CV_DIRS);
    put_words(W.dy, dy, PDOS_CV_DIRS);
    return go(&c, rc_cv19, 0x0B0Du, 0x0B88u) ? frm_fr(-0x86) : 0;
}

static void cell_of(const Shot *s, PdosCvCell *out)
{
    out->kind = (uint8_t)(s->ip == 0x1029u ? PDOS_CV_ROAD : s->ip == 0x1066u ? PDOS_CV_HOUSE
                          : s->ip == 0x10B7u ? PDOS_CV_BUILDING : PDOS_CV_WONDER);
    out->x = s->x;
    out->y = s->y;
    out->slot = (int16_t)(s->h & 0xFF);
    if (s->h < H_ROAD) {                    /* no handle there */
        memset(out, 0, sizeof *out);
        out->bad = 1u;
    } else if (out->kind == PDOS_CV_HOUSE && s->h >= H_BLD) {
        out->slot = (int16_t)(out->slot + N_HOUSE);
    } else if (out->kind == PDOS_CV_BUILDING) {
        out->bad = (uint8_t)(out->slot >= N_BLD);
    }
}

void pdos_cityview_cell(const int8_t grid[PDOS_CV_CELLS], int gx, int gy, int city, int mode,
                        const int16_t dx[PDOS_CV_DIRS], const int16_t dy[PDOS_CV_DIRS],
                        const int16_t rects[PDOS_CV_WONDERS][4], PdosCvCell *out, PdosCvCell *stub)
{
    DosCpu c;
    Run q;
    Shot s[2];
    int i;
    int k = 0;
    memset(out, 0, sizeof *out);
    if (stub != NULL) {
        memset(stub, 0, sizeof *stub);
    }
    if (gx < 0 || gx >= PDOS_CV_GX || gy < 0 || gy >= PDOS_CV_GY) {
        return;
    }
    start(&c, &q, NULL);
    q.shot = s;
    q.max = 2;
    put_grid(grid, gx, gy, 0);
    put_words(W.dx, dx, PDOS_CV_DIRS);
    put_words(W.dy, dy, PDOS_CV_DIRS);
    frm_fw(6, city);
    frm_fw(8, mode);
    for (i = 0; rects != NULL && i < 4 * PDOS_CV_WONDERS; i++) {
        put_far(i / 4, i % 4, rects[i / 4][i % 4]);
    }
    for (i = 0; i < N_HOUSE; i++) {
        frm_w(W.house + 2u * (uint32_t)i, H_HOUSE + i);
    }
    for (i = 0; i < N_BLD_ALL; i++) {
        frm_w(W.bld + 2u * (uint32_t)i, H_BLD + i);
    }
    for (i = 0; i < 0x40; i++) {
        frm_w(W.wonder + 2u * (uint32_t)i, H_WONDER + i);
    }
    for (i = 0; i < N_ROAD; i++) {
        frm_w(W.road + 2u * (uint32_t)i, H_ROAD + i);
    }
    if (!go(&c, rc_cv19, 0x0BA9u, 0x0B9Bu) || q.nshot == 0) {
        return;
    }
    if (grid[12 * gx + gy] == -1) {         /* a road's stub before nothing */
        if (stub != NULL) {
            cell_of(&s[0], stub);
        }
        k = 1;
    }
    if (q.nshot > k) {
        cell_of(&s[k], out);
        if (out->kind == PDOS_CV_WONDER &&
            (out->slot < 1 || out->slot >= PDOS_CV_WONDERS || rects == NULL)) {
            out->bad = 1u;
            out->y = 0;
        }
    }
}

/* the citizens' sprites; the handles are made in the cells' order */
static int citizens_at(int p98, int size, int happy, int unhappy, int spec, uint16_t types, int x0, int width,
                       PdosCvCitizen *out, int max)
{
    const Words *w = p98 ? &W98 : &W;
    DosCpu c;
    Run q;
    Shot s[128];
    int i, ok;
    (p98 ? start98 : start)(&c, &q, NULL);
    q.forced = 1u;
    q.known = 0xFFFFu;
    q.shot = s;
    q.max = 128;
    *frm_at(w->city + 7u) = (uint8_t)size;
    frm_w(w->city + 0x14u, types);
    frm_w(w->happy, happy);
    frm_w(w->unhappy, unhappy);
    frm_w(w->spec, spec);
    if (p98) {
        ok = go(&c, rc_cv98, 0x10F2u, 0x1108u);
    } else {
        ok = whole(&c, 0, 0x111Fu, 0, x0, 0, width);
    }
    if (!ok) {
        return 0;
    }
    for (i = 0; i < q.nshot && i < max && i < q.max; i++) {
        out[i].cell = (int8_t)(s[i].h & 0x0F);
        out[i].x = s[i].x;
    }
    return i;
}

int pdos_cityview_citizens(int size, int happy, int unhappy, int spec, uint16_t spec_types, int x0, int width,
                           PdosCvCitizen *out, int max)
{
    return citizens_at(0, size, happy, unhappy, spec, spec_types, x0, width, out, max);
}

void pdos_cityview_found_figure(int x, int k, int16_t *fx, int16_t *fy, int *cel)
{
    DosCpu c;
    Run q;
    Shot s;
    int i;
    memset(&s, 0, sizeof s);
    start(&c, &q, NULL);
    q.shot = &s;
    q.max = 1;
    for (i = 0; i < 4; i++) {
        frm_fw(-8 + 2 * i, i);
    }
    frm_fw(-0x0A, x);
    frm_fw(-0x0C, k);
    (void)go(&c, rc_cv22, 0x1047u, 0x1078u);
    *fx = s.x;
    *fy = s.y;
    *cel = s.h;
}

/* the animation's pictures are loaded: its handles are in the frame */
static int anim_load(DosCpu *c, Run *q, int pic_id, PdosMach *m, int p98)
{
    int i;
    (p98 ? start98 : start)(c, q, m);
    for (i = 0; i < N_OF(g_pics); i++) {
        if (g_pics[i].id == pic_id) {
            const AnimAt *t = &g_at[g_pics[i].kind];
            int ok;
            q->forced = 1u;
            q->known = g_pics[i].known;
            ok = p98 ? go(c, rc_cv98, t->load98, t->loaded98) : go(c, rc_cv19, t->load, t->loaded);
            q->forced = 0u;
            return ok;
        }
    }
    return 0;
}

int pdos_cityview_anim_cut(int pic_id, int i, PdosCvCut *c)
{
    DosCpu mc;
    Run q;
    c->file = -1;
    return i >= 0 && i <= 9 && anim_load(&mc, &q, pic_id, NULL, 0) &&
           cut_at(&q, (uint32_t)((int)FRM_BP - 0x20 + 2 * i), c);
}

int pdos_cityview_anim_counter(int kind, int f)
{
    static const int16_t from[4][2] = {{0, 0}, {CV_INV_DI, CV_INV_STEP}, {CV_RIOT_DI, CV_RIOT_STEP},
                                       {CV_LOVE_DI, -(CV_LOVE_STEP)}};
    if (kind < 1 || kind > 3) {
        return 0;
    }
    return (from[kind][0] + from[kind][1] * f) * 10 / 16;   /* the core's 16/10 logical x back to DOS (truncated) */
}

int pdos_cityview_anim_figures(int kind)
{
    return kind == PDOS_CV_ANIM_INVADERS ? CV_INV_LAST + 1 : kind == PDOS_CV_ANIM_LOVE ? CV_LOVE_N : CV_RIOT_N;
}

static void put_anim(const Words *w, int c, int f, const int16_t dx[4], const int16_t dy[4])
{
    put_words(w->adx, dx, 4);
    put_words(w->ady, dy, 4);
    frm_fw(-0x22, c);
    frm_fw(-0x28, f);
}

int pdos_cityview_anim_figure(int kind, int c, int f, int k, const int16_t dx[4], const int16_t dy[4], int16_t *x,
                              int16_t *y, int *cel)
{
    DosCpu mc;
    Run q;
    Shot s;
    int i;
    if (kind < 1 || kind > 3 || k < 0 || k >= pdos_cityview_anim_figures(kind)) {
        return 0;
    }
    memset(&s, 0, sizeof s);
    start(&mc, &q, NULL);
    q.shot = &s;
    q.max = 1;
    put_anim(&W, c, f, dx, dy);
    for (i = 0; i < 10; i++) {
        frm_fw(-0x20 + 2 * i, i);
    }
    frm_fw(-0x24, k);
    if (!go(&mc, rc_cv19, g_at[kind].body, g_at[kind].next)) {
        return 0;
    }
    *x = frm_fr(-0x26);
    *y = s.y;
    *cel = s.h;
    return q.nshot != 0;
}

/* ---- OPT-GFX-PC98-04: the PC-98 edition's rules (docs/pc98-graphics-record.md 4.6) --------------------------------- */
static int spr98(uint32_t off, uint32_t known, int x, int y, PdosCv98Spr *out)
{
    DosCpu c;
    Run q;
    memset(out, 0, sizeof *out);
    start98(&c, &q, NULL);
    q.forced = 1u;
    q.known = known;
    if (!all_cuts98(&c, 0) || !spr_of((uint16_t)frm_r(off), out)) {
        return 0;
    }
    out->x = (int16_t)x;
    out->y = (int16_t)y;
    return 1;
}

int pdos_cv98_wonder(int w, PdosCv98Spr *out)
{
    memset(out, 0, sizeof *out);
    return w >= 1 && w < PDOS_CV_WONDERS && spr98(W98.wonder + 2u * (uint32_t)w, 0u, 0, 0, out);
}

int pdos_cv98_slot(int i, int pix3, int32_t x, int32_t y, PdosCv98Spr *out)
{
    memset(out, 0, sizeof *out);
    return i >= 0 && i < N_BLD && spr98(W98.bld + 2u * (uint32_t)i, known_of(pix3, 0), (int)x, (int)y, out);
}

/* a DOS cell's place in the PC-98's: the grid's part doubled, each program's own offsets */
int pdos_cv98_cell(const PdosCvCell *c, int pix3, int road_alt, PdosCv98Spr *out)
{
    memset(out, 0, sizeof *out);
    if (c->bad || c->slot < 0) {
        return 0;
    }
    switch (c->kind) {
    case PDOS_CV_ROAD:
        return c->slot < N_ROAD && spr98(W98.road + 2u * (uint32_t)c->slot, known_of(pix3, road_alt),
                                         2 * (c->x + CV_ROAD_X) - CV98_ROAD_X, 2 * (c->y - CV_ROAD_Y) + CV98_ROAD_Y, out);
    case PDOS_CV_HOUSE:
        return c->slot < N_HOUSE + N_BLD && spr98(W98.house + 2u * (uint32_t)c->slot, known_of(pix3, road_alt), 2 * c->x,
                                                  2 * (c->y - CV_HOUSE_Y) + CV98_HOUSE_Y, out);
    case PDOS_CV_BUILDING:
        return pdos_cv98_slot(c->slot, pix3, 2 * (c->x + CV_BLD_X) - CV98_BLD_X, 2 * (c->y - CV_BLD_Y) + CV98_BLD_Y, out);
    case PDOS_CV_WONDER:
        if (!pdos_cv98_wonder(c->slot, out)) {
            return 0;
        }
        out->x = (int16_t)(2 * (c->x + CV_BLD_X) - CV98_WONDER_X);
        /* the PC-98's rectangle holds twice y2 - y1, one less than the height */
        out->y = (int16_t)(2 * (c->y - CV_WONDER_Y + CV_WONDER_UP) + 2 + CV98_WONDER_Y - CV98_WONDER_UP);
        return 1;
    default:
        return 0;
    }
}

int pdos_cv98_big_wonder(const int16_t r[4], int w, PdosCv98Spr *out)
{
    Shot s;
    if (!pdos_cv98_wonder(w, out) || !big_wonder(1, 2 * r[0], 2 * r[1], w, &s)) {
        return 0;
    }
    out->x = s.x;
    out->y = s.y;
    return 1;
}

int pdos_cv98_citizens(int size, int happy, int unhappy, int spec, uint16_t spec_types, PdosCvCitizen *out, int max)
{
    return citizens_at(1, size, happy, unhappy, spec, spec_types, 0, 0, out, max);
}

void pdos_cv98_found_figure(int x, int k, int16_t *fx, int16_t *fy, int *cel)
{
    DosCpu c;
    Run q;
    Shot s[4];
    int i;
    memset(s, 0, sizeof s);
    start98(&c, &q, NULL);
    q.shot = s;
    q.max = 4;
    for (i = 0; i < 4; i++) {
        frm_fw(-0x0A + 2 * i, i);
    }
    frm_fw(-0x0C, x);
    (void)go(&c, rc_cv98f, 0x1124u, 0x1174u);
    k &= 3;
    *fx = s[k].x;
    *fy = s[k].y;
    *cel = s[k].h;
}

int pdos_cv98_anim_sprite(int pic_id, int cel, PdosCv98Spr *out)
{
    DosCpu c;
    Run q;
    memset(out, 0, sizeof *out);
    return cel >= 0 && cel <= 9 && anim_load(&c, &q, pic_id, NULL, 1) && spr_of((uint16_t)frm_fr(-0x20 + 2 * cel), out);
}

int pdos_cv98_anim_counter(int kind, int c)
{
    return kind == PDOS_CV_ANIM_LOVE ? 2 * c - CV98_LOVE_FROM : 2 * c;
}

int pdos_cv98_anim_done(int kind, int c)
{
    switch (kind) {
    case PDOS_CV_ANIM_INVADERS:
        return c >= CV98_INV_END;
    case PDOS_CV_ANIM_RIOT:
        return c >= CV98_RIOT_END;
    case PDOS_CV_ANIM_LOVE:
        return c <= CV98_LOVE_END;
    default:
        return 1;
    }
}

int pdos_cv98_anim_figure(int kind, int c, int f, int k, const int16_t dx[4], const int16_t dy[4], int16_t *x,
                          int16_t *y, int *cel)
{
    DosCpu mc;
    Run q;
    Shot s[8];
    int i;
    if (kind < 1 || kind > 3 || k < 0) {
        return 0;
    }
    start98(&mc, &q, NULL);
    q.shot = s;
    q.max = 8;
    q.k = k;
    q.x = 0x8000;
    put_anim(&W98, c, f, dx, dy);
    for (i = 0; i < 10; i++) {
        frm_fw(-0x20 + 2 * i, i);
    }
    if (!go(&mc, rc_cv98, g_at[kind].loop98, g_at[kind].looped98) || q.x == 0x8000) {
        return 0;
    }
    *x = (int16_t)q.x;
    *y = 0;
    *cel = 0;
    for (i = 0; i < q.nshot && i < q.max; i++) {
        if (s[i].k == k) {
            *y = s[i].y;
            *cel = s[i].h;
            return 1;
        }
    }
    return 0;
}

/* ---- reads ------------------------------------------------------------------------------------------------------- */
static uint32_t at(uint32_t vptr, uint32_t off)
{
    return (vptr & 0xFFFF0000u) | ((vptr + off) & 0xFFFFu);
}

static uint16_t rd16(uint32_t vptr, int *ok)
{
    uint8_t b[2] = {0u, 0u};
    if (g_q.read(vptr, b, 2u) != 2u) {
        *ok = 0;
        return 0u;
    }
    return (uint16_t)(b[0] | (b[1] << 8));
}

static int16_t arg16(const ObsProbe *p, unsigned i)
{
    int ok = 1;
    return (int16_t)rd16(at(p->arg_base, 2u * i), &ok);
}

static uint32_t arg32(const ObsProbe *p, unsigned i)
{
    int ok = 1;
    uint32_t lo = rd16(at(p->arg_base, 2u * i), &ok);
    uint32_t hi = rd16(at(p->arg_base, 2u * i + 2u), &ok);
    return lo | (hi << 16);
}

/* the core's string at vptr, folded to the DOS font's bytes (B13) */
static void rd_text(uint32_t vptr, uint8_t *dst, uint32_t max)
{
    char raw[TEXT_MAX];
    uint32_t i;
    size_t n;
    raw[0] = '\0';
    for (i = 0u; vptr != 0u && i + 1u < sizeof raw; i++) {
        uint8_t c = 0u;
        if (g_q.read(at(vptr, i), &c, 1u) != 1u || c == 0u) {
            break;
        }
        raw[i] = (char)c;
    }
    raw[i < sizeof raw ? i : sizeof raw - 1u] = '\0';
    n = pdos_fold((const uint8_t *)raw, strlen(raw), dst, (size_t)max - 1u);
    dst[n < max ? n : max - 1u] = 0u;
}

static int read_adv(int civ, uint16_t adv[5])
{
    int ok = 1;
    int i;
    memset(adv, 0, 5u * sizeof adv[0]);
    if (civ <= 0 || civ > 7) {
        return 1;                                    /* no civilization: nothing */
    }
    for (i = 0; i < 5; i++) {
        adv[i] = rd16(VA_KNOWN_ADV + 10u * (uint32_t)civ + 2u * (uint32_t)i, &ok);
    }
    return ok;
}

static int read_snap(Snap *s, int city)
{
    uint8_t rec[CITY_REC];
    int ok = 1;
    int i;
    if (city < 0 || city > 127 || g.bp == 0u) {
        return 0;
    }
    if (g_q.read(at(g.bp, (uint32_t)-(int32_t)OF_GRID), s->grid, PDOS_CV_CELLS) != PDOS_CV_CELLS ||
        g_q.read(VA_CITIES + CITY_REC * (uint32_t)city, rec, CITY_REC) != CITY_REC) {
        return 0;
    }
    s->bld = (uint32_t)rec[0] | ((uint32_t)rec[1] << 8) | ((uint32_t)rec[2] << 16) | ((uint32_t)rec[3] << 24);
    s->size = (int8_t)rec[7];
    s->owner = (int8_t)rec[0x0B];
    s->spec_types = (uint16_t)(rec[0x14] | (rec[0x15] << 8));
    for (i = 0; i < PDOS_CV_WONDERS; i++) {
        s->wcity[i] = (int16_t)rd16(VA_WONDER_CITY + 2u * (uint32_t)i, &ok);
    }
    s->human = (int16_t)rd16(VA_HUMAN, &ok);
    ok = read_adv(s->owner, s->adv[0]) && ok;
    ok = read_adv(s->human, s->adv[1]) && ok;
    s->happy = (int16_t)rd16(VA_HAPPY, &ok);
    s->unhappy = (int16_t)rd16(VA_UNHAPPY, &ok);
    s->spec = (int16_t)rd16(VA_SPECIALISTS, &ok);
    return ok;
}

/* ---- drawing ----------------------------------------------------------------------------------------------------- */
/* G#6 / G#32 of a cut (a G#2 sprite of the picture on page 1): colour 0 transparent, clipped to the page (G#6 clips;
 * the DOS G#32 does not, and no placement of the listing leaves the page but the clamp's x of a wonder at the grid's
 * right edge).  OPT-GFX-EGA-04: on EGA the grab holds the EGA colours E#19 wrote for the picture at (0, 0), through its
 * E0 table (pdos_ega_pic_px), and EGA colour 0 is transparent */
static int blit(PdosSurf *dst, int32_t x, int32_t y, const PdosCvCut *c)
{
    const PdosPic *pic = c->file >= 0 ? g_q.pic(c->file) : NULL;
    int ega = pdos_surf_ega(dst) != NULL;
    int32_t r, k;
    if (pic == NULL || pic->px == NULL) {
        g_d.pic_missing++;
        return 0;
    }
    for (r = 0; r < c->h; r++) {
        int32_t dy = y + r;
        int32_t py = c->y + r;
        if (dy < 0 || dy >= dst->h || py < 0 || py >= (int32_t)pic->h) {
            continue;
        }
        for (k = 0; k < c->w; k++) {
            int32_t dx = x + k;
            int32_t px = c->x + k;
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
    pdos_surf_dirty(dst, x < 0 ? 0 : x, y < 0 ? 0 : y, x + c->w, y + c->h);
    return 1;
}

/* R:1FA1:0254: a picture's rows to the page at (0, 0) (palette not applied); 0 when missing.  OPT-GFX-EGA-04: on EGA
 * E#19 writes them through the picture's E0 table */
static int pic_to(PdosSurf *dst, int file)
{
    const PdosPic *pic = g_q.pic(file);
    int ega = pdos_surf_ega(dst) != NULL;
    int32_t r;
    if (pic == NULL || pic->px == NULL || pic->w != PDOS_SCR_W) {
        g_d.pic_missing++;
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

static PdosPort port_page(PdosMach *m, int page)
{
    PdosPort p;
    pdos_port_init(&p, &m->page[page], 1);
    return p;
}

/* a wonder's rectangle as O19:1606 leaves it, from the table's words */
static void wonder_size(const uint16_t t[4 * PDOS_CV_WONDERS], int w, int16_t r[4])
{
    memset(r, 0, 4u * sizeof r[0]);
    (void)pdos_cityview_wonder_rect(t, w, r);
}

static void dirs(int16_t dx[PDOS_CV_DIRS], int16_t dy[PDOS_CV_DIRS])
{
    int d;
    for (d = 0; d < PDOS_CV_DIRS; d++) {
        dx[d] = (int16_t)g_q.u16(PDOS_T_DIR_DX, (uint32_t)d);
        dy[d] = (int16_t)g_q.u16(PDOS_T_DIR_DY, (uint32_t)d);
    }
}

/* the message box (O19:0DF1..0E0B: R:1D05:0018, with DGROUP:DB38 set: drawn only) on page 1 at
 * (x, y).  OPT-GFX-PC98-05: on the PC-98 driver the PC-98's routine (2243:0028) in play's colour words (OVL19 sets
 * none); port choice: moved left as far as its English text needs to stay on the screen */
static void message_box(PdosMach *m, PdosPort *p1, int16_t x, int16_t y)
{
    int16_t l, t, r, b;
    PdosMenuBox box;
    uint8_t buf[TEXT_MAX];
    const uint8_t *lines[8];
    size_t len = strlen((const char *)g.msg);
    size_t i;
    int n = 0;
    memcpy(buf, g.msg, len + 1u);
    lines[n++] = buf;                                /* every line ended by 0Ah (R:1D05:0475) */
    for (i = 0u; i < len && n < 8; i++) {
        if (buf[i] == 0x0Au || buf[i] == 0x0Du) {
            buf[i] = 0u;
            if (i + 1u < len && buf[i + 1u] != 0x0Au) {
                lines[n++] = buf + i + 1u;
            }
        }
    }
    p1->font = (uint16_t)(m->p98 ? CV98_FONT : CV_FONT);
    memset(&box, 0, sizeof box);
    box.h8 = 0u;                                     /* DGROUP:3936 taken as FFFFh, as the other boxes of play */
    box.p98 = (uint8_t)(m->p98 ? PDOS_P98W_PLAY : 0u);
    (void)pdos_menubox_layout(&box, m, p1, lines, n, x, y);
    pdos_menubox_extent(&box, &l, &t, &r, &b);
    if (box.p98 && r > PDOS_SCR_W) {
        x = (int16_t)(x - (r - PDOS_SCR_W) < 0 ? 0 : x - (r - PDOS_SCR_W));
        (void)pdos_menubox_layout(&box, m, p1, lines, n, x, y);
    }
    pdos_menubox_draw(m, p1, &box, lines);
}

/* ---- OPT-GFX-PC98-04: the PC-98 drawing ------------------------------------------------------------------------- */
/* the PC-98 sprite files, opened at their first use in a scene (the store's bytes, pdos_p98st.h) */
#define SPC98_MAX 16
static struct {
    const char *name[SPC98_MAX];
    PdosP98Spc spc[SPC98_MAX];
    uint8_t ok[SPC98_MAX];
    int n;
} g_spc98;

static void spc98_forget(void)
{
    g_spc98.n = 0;
}

static const PdosP98Spc *spc98(const char *name)
{
    const uint8_t *p;
    uint32_t len = 0u;
    int i;
    for (i = 0; i < g_spc98.n; i++) {
        if (strcmp(g_spc98.name[i], name) == 0) {
            return g_spc98.ok[i] ? &g_spc98.spc[i] : NULL;
        }
    }
    if (g_spc98.n >= SPC98_MAX) {
        return NULL;
    }
    i = g_spc98.n++;
    g_spc98.name[i] = name;
    p = pdos_p98_file(name, &len);
    g_spc98.ok[i] = (uint8_t)(p != NULL && pdos_p98_spc_open(p, len, &g_spc98.spc[i]) == PDOS_D_OK);
    return g_spc98.ok[i] ? &g_spc98.spc[i] : NULL;
}

/* G6 / G33 (NGRAPHIC 1000:1855 / 195F) of a sprite on a page: colour 0 transparent, clipped (G33 does not clip; no
 * placement of the listing leaves the page but a wonder's at the grid's right edge) */
static int draw98(PdosSurf *dst, const PdosCv98Spr *sp)
{
    const PdosP98Spc *s = sp->file != NULL ? spc98(sp->file) : NULL;
    uint16_t w = 0u;
    uint16_t h = 0u;
    if (s != NULL) {
        pdos_p98_spc_size(s, (uint32_t)(uint16_t)sp->index, &w, &h);
    }
    if (w == 0u || h == 0u) {
        g_d.pic_missing++;
        return 0;
    }
    pdos_p98_sprite(dst, s, (uint32_t)(uint16_t)sp->index, sp->x, sp->y);
    return 1;
}

/* root 1000:06A6(out, pal): its start (the DAC's entries 0..15 written: black for a fade in) */
static void fade98_begin(PdosMach *m, int out, const uint8_t pal[16][3])
{
    memcpy(g.f98_pal, pal, sizeof g.f98_pal);
    pdos_p98_fade_begin(g.f98_cur, g.f98_err, g.f98_pal, out);
    pdos_p98_dac_rgb4(&m->dac, g.f98_cur);
    g.f98_out = (uint8_t)out;
    g.f98_pass = 0u;
    g_d.fades++;
}

/* one pass and its frame (a pass a frame: port choice, as the Birth's); 0 when the passes are done */
static int fade98_step(PdosTl *tl, int pc, const char *dos)
{
    if (g.f98_pass >= PDOS_P98_FADE_PASSES) {
        return 0;
    }
    pdos_p98_fade_pass(g.f98_cur, g.f98_err, g.f98_pal, g.f98_out);
    pdos_p98_dac_rgb4(&tl->m->dac, g.f98_cur);
    g.f98_pass++;
    pdos_tl_step(tl, g.f98_out ? "cityview_fade_out" : "cityview_fade_in", dos, g.f98_pass);
    tl->pc = (uint16_t)pc;
    pdos_tl_wait_frames(tl, 1, dos);
    return 1;
}

/* the HILL.PIC palette (BEF6 after 2A1B:0302 / 0360), else the colours now */
static void hill_pal98(PdosMach *m, uint8_t pal[16][3])
{
    const PdosP98Pic *hill = pdos_p98_pic("HILL.PIC");
    if (hill != NULL) {
        memcpy(pal, hill->rgb4, 16u * 3u);
    } else {
        pdos_p98_rgb4_of_dac(&m->dac, pal);
    }
}

/* whole rows from a page to a page */
static void rows(PdosMach *m, int from, int y, int h, int to, int y2)
{
    pdos_copy_rect(pdos_mach_port(m, from), 0, (int16_t)y, PDOS_SCR_W, (uint16_t)h, pdos_mach_port(m, to), 0, (int16_t)y2);
}

/* ---- the view on page 1 ------------------------------------------------------------------------------------------ */
/* the city's words, the grid, the texts: all that O19:0000 and the PC-98's read */
static void put_view(const Words *w, int mode, int built)
{
    const Snap *s = &g.s;
    uint32_t rec = w->city + CITY_BYTES * (uint32_t)g.city;
    int i;
    int16_t dx[PDOS_CV_DIRS], dy[PDOS_CV_DIRS];
    dirs(dx, dy);
    put_words(w->dx, dx, PDOS_CV_DIRS);
    put_words(w->dy, dy, PDOS_CV_DIRS);
    for (i = 0; i < 4; i++) {
        *frm_at(w->city + (uint32_t)i) = 0u;
    }
    for (i = 0; i < 4; i++) {
        *frm_at(rec + (uint32_t)i) = (uint8_t)(s->bld >> (8 * i));
    }
    *frm_at(rec + 7u) = (uint8_t)s->size;
    *frm_at(rec + 0x0Bu) = (uint8_t)s->owner;
    frm_w(rec + 0x14u, s->spec_types);
    put_words(w->wcity, s->wcity, PDOS_CV_WONDERS);
    frm_w(w->spec_city, g.city);
    frm_w(w->happy, s->happy);
    frm_w(w->unhappy, s->unhappy);
    frm_w(w->spec, s->spec);
    put_grid(s->grid, 0, 0, w == &W98);
    frm_fw(6, g.city);
    frm_fw(8, mode);
    *frm_f(-0x80) = g.has_msg;              /* the message's first byte: whether there is one */
    frm_fw(-0x82, built);
}

/* the advances the program asks after: the owner's and the human player's */
static void put_known(const Words *w)
{
    const Snap *s = &g.s;
    if (s->owner > 0 && s->owner <= 7) {
        put_words(w->adv + 10u * (uint32_t)s->owner, (const int16_t *)s->adv[0], 5);
    }
    if (s->human > 0 && s->human <= 7) {
        put_words(w->adv + 10u * (uint32_t)s->human, (const int16_t *)s->adv[1], 5);
    }
    frm_w(w->human, s->human);
}

/* the machine is made ready for O19:0000 in the middle, its cuts taken */
static int view_ready(DosCpu *c, Run *q, int mode, int built)
{
    uint16_t t[4 * PDOS_CV_WONDERS];
    int i;
    for (i = 0; i < 4 * PDOS_CV_WONDERS; i++) {
        t[i] = g_q.u16(PDOS_T_WONDER_RECTS, (uint32_t)i);
    }
    start(c, q, pdos_mn());
    put_known(&W);
    if (!all_cuts(c, t, g.s.owner)) {
        return 0;
    }
    put_view(&W, mode, built);
    return 1;
}

/* the PC-98's picture on page 2 (the port's page 1).  The name and the year, which it writes on the screen after the
 * copy, are written on the page before it: the same picture once shown.  Its box before the view (a message, 120
 * frames) is drawn into the view at its place: port choice */
static void compose98(int mode)
{
    DosCpu c;
    Run q;
    uint16_t t[4 * PDOS_CV_WONDERS];
    int16_t r[PDOS_CV_WONDERS][4];
    int i, w;
    spc98_forget();
    for (i = 0; i < 4 * PDOS_CV_WONDERS; i++) {
        t[i] = g_q.u16(PDOS_T_WONDER_RECTS, (uint32_t)i);
    }
    for (w = 0; w < PDOS_CV_WONDERS; w++) {
        wonder_size(t, w, r[w]);
    }
    start98(&c, &q, pdos_mn());
    put_known(&W98);
    put_view(&W98, mode, 0);
    for (w = 1; w < PDOS_CV_WONDERS; w++) { /* its rectangles: DOS's doubled, with x2 - x1 and y2 - y1 */
        put_far(w, 0, 2 * r[w][0]);
        put_far(w, 1, 2 * r[w][1]);
        put_far(w, 2, 2 * (r[w][2] - 1));
        put_far(w, 3, 2 * (r[w][3] - 1));
    }
    (void)go(&c, rc_cv98, 0x0A02u, 0x106Du);
    if (!g.has_msg) {
        frm_w(FRM_PORT(0), 1);
        (void)go(&c, rc_cv98, 0x1111u, 0x119Bu);
    }
    g_d.renders++;
}

/* OVL19 1000:1384 on the screen (page 0) */
static void citizens98(PdosMach *m)
{
    DosCpu c;
    Run q;
    start98(&c, &q, m);
    put_known(&W98);
    put_view(&W98, -1, 0);
    (void)go(&c, rc_cv98, 0x10F2u, 0x1108u);
}

/* O19:0913..0E14: the view on page 1; mode the improvement left out (-1: none) */
static void compose(int mode)
{
    DosCpu c;
    Run q;
    if (pdos_mn()->p98 != 0u) {
        compose98(mode);                    /* OPT-GFX-PC98-04 */
        return;
    }
    if (view_ready(&c, &q, mode, 0) && go(&c, rc_cv19, 0x0913u, 0x0E14u)) {
        g_d.renders++;
    }
}

/* ---- the timeline (TX) ------------------------------------------------------------------------------------------- */
/* O19:0000 from g.at on: 1 when it waits (g.at is where it goes on), 0 at its end */
static int view_run(PdosTl *tl)
{
    DosCpu c;
    Run q;
    if (!view_ready(&c, &q, g.run_mode, g.run_built)) {
        pdos_tl_hold(tl, "O19:0F7D");
        return 1;
    }
    q.tl = tl;
    if (go(&c, rc_cv19, g.at, 0x0FEEu)) {
        return 0;
    }
    g.at = c.ip;
    g.run_mode = frm_fr(8);
    g.run_built = (uint8_t)frm_fr(-0x82);
    return 1;
}

static int prog(PdosTl *tl)
{
    PdosMach *m = tl->m;
    DosCpu c;
    Run q;
    for (;;) {
        switch (tl->pc) {
        case PC_START:
            if (g.job == JOB_FOUND_IN) {
                tl->pc = PC_P98_FOUND_IN;            /* OPT-GFX-PC98-04: the founding's fade in (OVL22 1000:0FB6) */
                break;
            }
            tl->pc = PC_VIEW;
            if (g.job == JOB_FOUND_FADE) {           /* O22:10CC..1104: the fade (none on EGA) */
                tl->pc = PC_FOUND_FADED;
                if (m->p98 == 0u) {
                    start(&c, &q, m);
                    q.tl = tl;
                    if (!go(&c, rc_cv22, 0x10CCu, 0x1104u) && c.ip == 0x1101u) {
                        return 1;
                    }
                }
            }
            break;
        case PC_FOUND_FADED:
            if (!g.view_go) {                        /* O22:1109: the view follows unless a key is pending */
                pdos_tl_hold(tl, "O22:1109");
                return 1;
            }
            tl->pc = PC_VIEW;
            break;
        case PC_VIEW:
            if (m->p98 != 0u) {
                /* OPT-GFX-PC98-04, OVL19 1000:0000's first pass: the fade out of the screen (over the DOS city screen
                 * or the founding, which page 0 shows; over the play frame page 0 is black at once: port choice) */
                uint8_t now[16][3];
                pdos_p98_rgb4_of_dac(&m->dac, now);
                fade98_begin(m, 1, now);
                tl->pc = g.over_city || g.found ? PC_P98_OUT : PC_P98_SHOW;
                break;
            }
            g.at = 0x0E47u;
            g.run_mode = g.mode;
            g.run_built = 0u;
            tl->pc = PC_RUN;
            break;
        case PC_RUN:
            return view_run(tl);
        case PC_BUILT:                               /* the PC-98's second pass */
            compose(-1);
            pdos_tl_step(tl, "cityview_dissolve", "O19:0E3C", CV_DISSOLVE);
            g_d.dissolves++;
            tl->pc = PC_WAIT;
            pdos_tl_dissolve(tl, 1, CV_DISSOLVE, "O19:0E3C");
            return 1;
        case PC_P98_OUT:
            if (fade98_step(tl, PC_P98_OUT, "OVL19:0000")) {
                return 1;
            }
            tl->pc = PC_P98_SHOW;
            break;
        case PC_P98_SHOW: {
            /* the HILL palette into BEF6, page 2 to the screen (CopyRect, slot 20), the fade in */
            uint8_t pal[16][3];
            hill_pal98(m, pal);
            fade98_begin(m, 0, pal);
            {
                PdosPort p0 = port_page(m, 0);
                pdos_fill_rect(&p0, 0, 0, PDOS_SCR_W, PDOS_SCR_H, 0u);
                rows(m, 1, 0, PDOS_SCR_H, 0, 0);
                pdos_compose_note_n_drawn();
            }
            pdos_tl_step(tl, "cityview_draw", "OVL19:0000", 1);
            tl->pc = PC_P98_IN;
            break;
        }
        case PC_P98_IN:
            if (fade98_step(tl, PC_P98_IN, "OVL19:0000")) {
                return 1;
            }
            if (g.mode == -2) {
                return 0;                            /* before an animation */
            }
            if (g.mode == -1) {
                citizens98(m);
                pdos_compose_note_n_drawn();
            }
            tl->pc = g.mode >= 0 ? PC_BUILT : PC_WAIT;   /* no 60-frame wait before the second pass */
            break;
        case PC_P98_FOUND_IN:
            if (fade98_step(tl, PC_P98_FOUND_IN, "OVL22:0FB6")) {
                return 1;
            }
            return 0;
        default:                                     /* O19:0F7D: R:1459:0918; the end is the core's (its window) */
            tl->pc = PC_WAIT;
            pdos_tl_hold(tl, "O19:0F7D");
            return 1;
        }
    }
}

/* ---- rows -------------------------------------------------------------------------------------------------------- */
static void row_on(uint16_t row, uint8_t *set, uint8_t *was)
{
    if (!*set) {
        *was = (uint8_t)pdos_scene_is_ready(row);
        *set = 1u;
    }
    pdos_scene_set_ready(row, 1);
}

static void row_off(uint16_t row, uint8_t *set, uint8_t *was)
{
    if (*set) {
        pdos_scene_set_ready(row, *was);
        *set = 0u;
    }
}

/* the row of the topmost non-R level below the stack's top when it is a ready N row (page 0 shows an N scene now),
 * else 0 */
static uint16_t n_below(void)
{
    int l;
    for (l = pdos_scene_depth() - 2; l >= 0; l--) {
        const PdosSceneRow *r = pdos_scene_at(l);
        if (r == NULL || r->cls == PDOS_R) {
            continue;
        }
        return (uint16_t)((r->cls == PDOS_N && pdos_scene_is_ready(r->row)) ? r->row : 0u);
    }
    return 0u;
}

/* 1 when the view enters over the shown DOS city screen: below the stack's top, past R levels and the city window's
 * dialog-148 row 25 (pdos_scn_city binds and readies it with row 97), the session's ProcessCity row 97, ready (rows 97
 * and 25 are ready only while the city screen shows; pdos_city_sync hides it only after this entry) */
static int over_city(void)
{
    int l;
    for (l = pdos_scene_depth() - 2; l >= 0; l--) {
        const PdosSceneRow *r = pdos_scene_at(l);
        if (r == NULL || r->cls == PDOS_R || r->row == ROW_PICTURE) {
            continue;
        }
        return r->row == ROW_CITY && pdos_scene_is_ready(ROW_CITY);
    }
    return 0;
}

/* ---- the shadow owner "cityview" (B 7.5) ------------------------------------------------------------------------- */
static int my_bmp(uint16_t key)
{
    int i;
    for (i = 0; i < (int)g.nbmp; i++) {
        if (g.bmp[i] == key) {
            return 1;
        }
    }
    return 0;
}

static void add_bmp(uint16_t key)
{
    if (key != 0u && !my_bmp(key) && g.nbmp < BMPS) {
        g.bmp[g.nbmp++] = key;
    }
}

static void add_port(uint32_t port)
{
    int i;
    if (port == 0u) {
        return;
    }
    for (i = 0; i < (int)g.nport; i++) {
        if (g.port[i] == port) {
            return;
        }
    }
    if (g.nport < PORTS) {
        g.port[g.nport++] = port;
    }
}

/* 1 when key is the bitmap one of the scenes' ports holds now ([port + 1Ah], read at the claim, as the palace's) */
static int port_bmp(uint16_t key)
{
    int i;
    for (i = 0; i < (int)g.nport; i++) {
        int ok = 1;
        uint16_t h = rd16(at(g.port[i], OF_PORT_BITMAP), &ok);
        if (ok && h == key) {
            return 1;
        }
    }
    return 0;
}

static int active(void)
{
    return g.found || g.view || g.anim != PDOS_CV_ANIM_NONE;
}

static int own_claim(uint8_t kind, uint16_t key, int32_t dev_w, int32_t dev_h, int rule_set, PdosShadowRes *res,
                     void **sctx, void *ctx)
{
    int32_t w = pdos_shadow_logical_size(dev_w);
    int32_t h = pdos_shadow_logical_size(dev_h);
    (void)ctx;
    if (rule_set != PDOS_RS_DOS || !active() || key == 0u) {
        return 0;
    }
    if (kind == PDOS_SK_WINDOW && key == g.wnd) {
        res->res = PDOS_RES_LOGICAL;                 /* the scene's dialog 148 */
        res->w = w < 1 ? 1 : w;
        res->h = h < 1 ? 1 : h;
    } else if (kind == PDOS_SK_BITMAP && (my_bmp(key) || port_bmp(key))) {
        add_bmp(key);
        res->res = PDOS_RES_MAP;                     /* a port of the scene: at the device resolution, so the tiles
                                                        cut from it (TileExtract) get no logical shadow */
        res->w = dev_w < 1 ? 1 : dev_w;
        res->h = dev_h < 1 ? 1 : dev_h;
    } else {
        return 0;
    }
    *sctx = &g_mark;
    return 1;
}

int pdos_cityview_owns(struct PdosShadow *s)
{
    return s != NULL && pdos_shadow_ctx(s) == (void *)&g_mark;
}

static int own_draw(PdosShadow *s, const struct ObsDraw *d, void *ctx)
{
    (void)s;
    (void)d;
    (void)ctx;
    g_d.absorbed++;                                  /* the Windows scene: the DOS one is drawn here */
    return 1;
}

static int own_copy(PdosShadow *dst, PdosShadow *src, const struct ObsDraw *d, void *ctx)
{
    (void)d;
    (void)ctx;
    if (!pdos_cityview_owns(dst) && !pdos_cityview_owns(src)) {
        return 0;
    }
    g_d.absorbed++;
    return 1;
}

static const PdosShadowHooks g_hooks = {(uint8_t)PDOS_RSBIT(PDOS_RS_DOS), own_claim, own_draw, own_copy, NULL, NULL};

/* ---- the scenes -------------------------------------------------------------------------------------------------- */
/* the end of every scene: the claimed surfaces forgotten when none runs any more */
static void forget_surfaces(void)
{
    if (!active()) {
        g.wnd = 0u;
        g.nbmp = 0u;
        g.nport = 0u;
        g.pend_port = 0u;
        g.opening = 0u;
    }
}

/* the end of O19:0000 (O19:0FAD) or of the founding without a view (O22:1123): page 0 black, then R:0238:1BEB; on EGA
 * the view's has neither: 0.  The PC-98 has the founding's only.  To the play frame: the exit kind 1BEB (decision 3: the
 * play palette faded in from the DAC the scene left, which the N machine keeps).  Back to the DOS city screen (the view
 * from its VIEW, over_city): the fade runs over the black page 0 before the screen is drawn again (inferred), so the N
 * DAC takes its end, the play palette, at once, and no exit kind is set: the city screen's own end gives the return's
 * (pdos_scn_city; it does not load the palette when it shows again) */
static int exit_1beb(uint64_t t_us, const char *op, const char *dos, int found, int over_city)
{
    PdosMach *m = pdos_mn();
    if (m->p98 != 0u) {
        PdosPort p0 = port_page(m, 0);
        if (!found) {
            return 0;
        }
        pdos_fill_rect(&p0, 0, 0, PDOS_SCR_W, PDOS_SCR_H, 0u);
    } else {
        DosCpu c;
        Run q;
        start(&c, &q, m);
        (void)(found ? go(&c, rc_cv22, 0x1123u, 0x1143u) : go(&c, rc_cv19, 0x0FADu, 0x0FD4u));
        if (!q.black) {
            return 0;
        }
    }
    pdos_compose_note_n_drawn();
    if (over_city) {
        pdos_dac_copy_range(&m->dac, &pdos_ma()->dac, 0, 255);
        g_d.back_to_city++;
    } else {
        pdos_fx_exit_set(PDOS_EXIT_1BEB);
    }
    g_d.ends++;
    log_step(op, dos, (int32_t)PDOS_EXIT_1BEB, t_us);
    return 1;
}

static void view_begin(const ObsProbe *p)
{
    g.view = 1u;
    g.view_in = 1u;
    g.view_drawn = 0u;
    g.view_go = 0u;
    g.city = arg16(p, 0u);
    g.mode = arg16(p, 1u);
    g.bp = at(p->arg_base, (uint32_t)-6);           /* push bp; mov bp, sp: the arguments at [bp+6] */
    g.opening = 1u;
    g.has_msg = 0u;
    g.name[0] = 0u;
    g.year[0] = 0u;
    g.msg[0] = 0u;
    g_d.views++;
    if (g.found) {
        g.found_view = 1u;
    }
    g.over_city = (uint8_t)over_city();              /* the city screen not yet hidden: pdos_city_sync follows */
    if (n_below() != 0u) {
        row_on(ROW_VIEW, &g.r88, &g.r88_was);        /* page 0 keeps the screen below until the view is drawn */
    }
    log_step("cityview", "O19:0000", g.mode, p->t_us);
}

static void view_end(uint64_t t_us)
{
    if (!g.view) {
        return;
    }
    if (pdos_tl_running(&g_tl) && g.job == JOB_VIEW) {
        pdos_tl_abandon(&g_tl, t_us);
    } else if (pdos_tl_running(&g_tl) && g.job == JOB_FOUND_FADE) {
        pdos_tl_abandon(&g_tl, t_us);
    }
    g.view = 0u;
    g.view_go = 0u;
    if (g.mode != -2 && g.view_drawn && pdos_mn()->p98 != 0u && g.over_city) {
        /* OPT-GFX-PC98-04: back to the DOS city screen, which does not load its palette when it shows again: the play
         * palette in the N DAC at once (the view loaded HILL's; port choice, as R:0238:1BEB's end below) */
        pdos_dac_copy_range(&pdos_mn()->dac, &pdos_ma()->dac, 0, 255);
        g_d.back_to_city++;
    }
    if (g.mode != -2 && g.view_drawn) {
        if (!exit_1beb(t_us, "cityview_end", "O19:0FCF", 0, g.over_city)) {
            /* OPT-GFX-EGA-04: the view stays on the screen until the caller draws (the PC-98's the same) */
            g_d.ends++;
            log_step("cityview_end", "O19:0FD4", (int32_t)PDOS_EXIT_NONE, t_us);
        }
    } else {
        g_d.ends++;
        log_step("cityview_end", "O19:0FEE", (int32_t)PDOS_EXIT_NONE, t_us);
    }
    g.view_drawn = 0u;
    row_off(ROW_PICTURE, &g.r25, &g.r25_was);
    if (!g.view_in) {
        row_off(ROW_VIEW, &g.r88, &g.r88_was);
    }
    forget_surfaces();
}

/* the core's copy into the view's window (11B0:10F9): the view drawn, its program started */
static void view_draw(uint64_t t_us)
{
    if (!read_snap(&g.s, g.city)) {
        g_d.unread++;
        return;                                      /* nothing to draw: the rows stay as they are */
    }
    g.view_drawn = 1u;
    compose(g.mode);                                 /* page 1, the improvement left out for mode >= 0 */
    row_on(ROW_VIEW, &g.r88, &g.r88_was);
    row_on(ROW_PICTURE, &g.r25, &g.r25_was);
    g.view_go = 1u;
    if (pdos_tl_running(&g_tl) && g.job == JOB_FOUND_FADE) {
        pdos_tl_wake(&g_tl, t_us);                   /* after the founding's fade (O22:1119) */
    } else {
        if (pdos_tl_running(&g_tl)) {
            pdos_tl_abandon(&g_tl, t_us);
        }
        g.job = JOB_VIEW;
        pdos_tl_start(&g_tl, PDOS_SEQ_FX_FADE, t_us);
    }
}

static void found_begin(const ObsProbe *p)
{
    g.found = 1u;
    g.found_drawn = 0u;
    g.found_view = 0u;
    g.found_steps = 0u;
    g.found_city = arg16(p, 0u);
    g.opening = 1u;
    g.caption[0] = 0u;
    g_d.founds++;
    log_step("found", "O22:0EAF", g.found_city, p->t_us);
}

/* OPT-GFX-PC98-04, OVL22 1000:0FB6: HILL.PIC on the page with its palette, the caption (the core's: the PC-98's Japanese suffix is not used), the page to page 2 (the strip saved as DOS's); the fade out at
 * the scene's start (the play frame: black at once, port choice), the fade in after the first frame */
static void found_first98(uint64_t t_us)
{
    PdosMach *m = pdos_mn();
    PdosPort p0 = port_page(m, 0);
    const PdosP98Pic *hill = pdos_p98_pic("HILL.PIC");
    uint8_t pal[16][3];
    DosCpu c;
    Run q;
    spc98_forget();
    hill_pal98(m, pal);
    if (pdos_tl_running(&g_tl)) {
        pdos_tl_abandon(&g_tl, t_us);
    }
    fade98_begin(m, 0, pal);                         /* the DAC black, the fade's start */
    if (hill == NULL || !pdos_load_p98_pic(m, 1, hill, 1, 0)) {
        g_d.pic_missing++;
    }
    pdos_fill_rect(&p0, 0, 0, PDOS_SCR_W, PDOS_SCR_H, 0u);
    pdos_copy_rect(pdos_mach_port(m, 1), 0, 0, PDOS_SCR_W, PDOS_SCR_H, pdos_mach_port(m, 0), 0, 0);
    start98(&c, &q, m);
    put_text(W98.text, g.caption);
    (void)go(&c, rc_cv98f, 0x1080u, 0x10A9u);
    rows(m, 1, CV98_STRIP_Y / 2, CV98_STRIP_H / 2, 1, 0);
    pdos_compose_note_n_drawn();
    g.found_drawn = 1u;
    row_on(ROW_FOUND, &g.r109, &g.r109_was);
    row_on(ROW_PICTURE, &g.r25, &g.r25_was);
    g.job = JOB_FOUND_IN;
    pdos_tl_start(&g_tl, PDOS_SEQ_FX_FADE, t_us);
}

/* O22:0F25..0FFD at the core's first copy (11B8:16D7) */
static void found_first(uint64_t t_us)
{
    PdosMach *m = pdos_mn();
    DosCpu c;
    Run q;
    if (m->p98 != 0u) {
        found_first98(t_us);
        return;
    }
    start(&c, &q, m);
    (void)go(&c, rc_cv22, 0x0F25u, 0x0FFDu);
    pdos_compose_note_n_drawn();
    g.found_drawn = 1u;
    row_on(ROW_FOUND, &g.r109, &g.r109_was);
    row_on(ROW_PICTURE, &g.r25, &g.r25_was);
}

/* the step x: O22:101F..10A7 */
static void found_step(int x)
{
    PdosMach *m = pdos_mn();
    const uint32_t cit = g_d.citizens;      /* the settlers are not among the view's cuts */
    const uint32_t bld = g_d.buildings;
    DosCpu c;
    Run q;
    if (m->p98 != 0u) {                     /* drawn on page 1 as DOS's; the PC-98 flips its pages */
        const int y = CV98_STRIP_Y / 2;
        const int h = CV98_STRIP_H / 2;
        rows(m, 1, 0, h, 1, y);
        start98(&c, &q, m);
        frm_w(FRM_PORT(0), 1);
        if (go(&c, rc_cv98f, 0x0FF3u, 0x102Du)) {
            frm_fw(-0x0C, x);
            (void)go(&c, rc_cv98f, 0x1124u, 0x1174u);
        }
        rows(m, 1, y, h, 0, y);
    } else {
        start(&c, &q, m);
        if (go(&c, rc_cv22, 0x0EDCu, 0x0F25u)) {
            frm_fw(-0x0A, x);
            (void)go(&c, rc_cv22, 0x101Fu, 0x10A7u);
        }
    }
    g_d.citizens = cit;
    g_d.buildings = bld;
    pdos_compose_note_n_drawn();
    g_d.found_steps++;
}

static void found_end(uint64_t t_us)
{
    if (!g.found) {
        return;
    }
    if (pdos_tl_running(&g_tl) && (g.job == JOB_FOUND_FADE || g.job == JOB_FOUND_IN)) {
        pdos_tl_abandon(&g_tl, t_us);                /* the fade (or the hold after it) ends with the scene */
    }
    if (g.found_drawn && !g.found_view) {
        if (pdos_mn()->vga) {
            pdos_dac_fill(&pdos_mn()->dac, 0, 0, 0);   /* the fade to black cut short: its end (O22:10FC; not EGA) */
        }
        (void)exit_1beb(t_us, "found_end", "O22:113E", 1, 0);   /* no view */
    } else {
        g_d.ends++;
        log_step("found_end", "O22:1143", (int32_t)PDOS_EXIT_NONE, t_us);
    }
    g.found = 0u;
    g.found_drawn = 0u;
    g.found_view = 0u;
    row_off(ROW_FOUND, &g.r109, &g.r109_was);
    row_off(ROW_PICTURE, &g.r25, &g.r25_was);
    forget_surfaces();
}

static void anim_begin(const ObsProbe *p, int kind, uint16_t row)
{
    PdosMach *m = pdos_mn();
    static const char *const dos[4] = {"-", "O19:167B", "O19:18C1", "O19:1AE1"};
    DosCpu c;
    Run q;
    g.anim = (uint8_t)kind;
    g.anim_row = row;
    g.anim_frames = 0u;
    g.anim_pic = 0;
    g_d.anims++;
    log_step("anim", dos[kind], kind, p->t_us);
    if (pdos_tl_running(&g_tl)) {
        pdos_tl_abandon(&g_tl, p->t_us);             /* the view's program (mode -2) has ended */
    }
    if (!g.view || !g.view_drawn) {
        return;                                      /* no DOS view under it: the rows stay (the A frame) */
    }
    spc98_forget();
    if (m->p98 != 0u) {                     /* the saved half at the top of page 1, as DOS's */
        rows(m, 0, CV98_HALF / 2, CV98_HALF / 2, 1, 0);
    } else {
        start(&c, &q, m);
        if (kind == PDOS_CV_ANIM_INVADERS) {
            (void)go(&c, rc_cv19, 0x1687u, 0x16A0u);    /* a colour of its own (VGA) */
        }
        (void)go(&c, rc_cv19, g_at[kind].save, g_at[kind].saved);
    }
    row_on(row, &g.ranim, &g.ranim_was);
}

/* one core frame f (0-based) of the animation */
static void anim_frame(int f)
{
    PdosMach *m = pdos_mn();
    const AnimAt *t = &g_at[g.anim];
    int16_t dx[4], dy[4];
    DosCpu mc;
    Run q;
    int c = pdos_cityview_anim_counter(g.anim, f);
    int k;
    for (k = 0; k < 4; k++) {
        dx[k] = (int16_t)g_q.u16(PDOS_T_CITY_ANIM_DX, (uint32_t)k);
        dy[k] = (int16_t)g_q.u16(PDOS_T_CITY_ANIM_DY, (uint32_t)k);
    }
    if (m->p98 != 0u) {
        c = pdos_cv98_anim_counter(g.anim, c);       /* OPT-GFX-PC98-04 */
        if (pdos_cv98_anim_done(g.anim, c)) {
            g.anim_frames++;                         /* the PC-98's loop has ended: the screen keeps its last frame */
            return;
        }
        rows(m, 1, 0, CV98_HALF / 2, 1, CV98_HALF / 2);
        if (anim_load(&mc, &q, g.anim_pic, m, 1)) {
            frm_w(FRM_PORT(0), 1);
            put_anim(&W98, c, f, dx, dy);
            (void)go(&mc, rc_cv98, t->loop98, t->looped98);
        }
        rows(m, 1, CV98_HALF / 2, CV98_HALF / 2, 0, CV98_HALF / 2);
    } else {
        (void)anim_load(&mc, &q, g.anim_pic, m, 0);     /* without a picture of the core's: no figures */
        put_anim(&W, c, f, dx, dy);
        (void)go(&mc, rc_cv19, t->frame, t->framed);
    }
    pdos_compose_note_n_drawn();
    g.anim_frames++;
    g_d.anim_frames++;
}

static void anim_end(uint64_t t_us)
{
    if (g.anim == PDOS_CV_ANIM_NONE) {
        return;
    }
    if (g.ranim) {
        pdos_fx_exit_set(PDOS_EXIT_1B44);            /* SCENES-PLAY 7.3: then R:0238:1B44 */
    }
    g_d.ends++;
    log_step("anim_end", "O19:18A2", (int32_t)g.anim_frames, t_us);
    row_off(g.anim_row, &g.ranim, &g.ranim_was);
    g.anim = PDOS_CV_ANIM_NONE;
    g.anim_row = 0u;
    if (g.view && g.wnd == 0u) {
        g.view = 0u;                                 /* its window went with the animation's GR_DialogClose */
    }
    forget_surfaces();
}

static int my_call(const ObsProbe *p)
{
    uint32_t seg = p->ra >> 16;
    return active() && (seg == SEG_VIEW || seg == SEG_FOUND);
}

void pdos_cityview_on_probe(const ObsProbe *p)
{
    if (pdos_tl_running(&g_tl)) {
        pdos_tl_run(&g_tl, p->t_us);
    }
    if (p->phase == OBS_ENTER) {
        switch (p->id) {
        case OBS_P_ShowCityFoundedAnimation:
            if (g.found) {
                found_end(p->t_us);
            }
            found_begin(p);
            break;
        case OBS_P_ShowCityView:
            if (g.view) {
                view_end(p->t_us);
            }
            view_begin(p);
            break;
        case OBS_P_PlayCityCaptureAnimation:
            anim_begin(p, PDOS_CV_ANIM_INVADERS, ROW_CAPTURE);
            break;
        case OBS_P_PlayCivilDisorderAnimation:
            anim_begin(p, PDOS_CV_ANIM_RIOT, ROW_DISORDER);
            break;
        case OBS_P_PlayCelebrationAnimation:
            anim_begin(p, PDOS_CV_ANIM_LOVE, ROW_CELEBRATE);
            break;
        case OBS_P_GR_DialogOpen:
            if (g.view_in && p->ra == RA_VIEW_DLG && g.r88) {
                row_on(ROW_PICTURE, &g.r25, &g.r25_was);   /* its row is pushed now: page 0 stays shown */
            }
            break;
        case OBS_P_GR_PicRead:
            if (g.anim != PDOS_CV_ANIM_NONE && g.anim_pic == 0 && (p->ra >> 16) == SEG_VIEW) {
                PdosCvCut cut;
                int id = arg16(p, 0u);
                if (pdos_cityview_anim_cut(id, 0, &cut)) {
                    g.anim_pic = id;                 /* the animation's picture (11B0:1BA5, 1C28, 1CAB, 1FE1, ...) */
                }
            }
            if (my_call(p)) {
                g.pend_port = arg32(p, 2u);
                add_port(g.pend_port);
            }
            break;
        case OBS_P_LoadPictureToPortBitmap:
            if (my_call(p)) {
                g.pend_port = arg32(p, 2u);
                add_port(g.pend_port);
            }
            break;
        case OBS_P_GR_PortOpen:
        case OBS_P_GR_PortDataToBitmap:
            if (my_call(p)) {
                g.pend_port = arg32(p, 0u);
                add_port(g.pend_port);
            }
            break;
        case OBS_P_DrawCenteredShadowedScreenText:
            if (g.view_in && p->ra == RA_VIEW_NAME) {
                rd_text(arg32(p, 0u), g.name, sizeof g.name);
                g_d.texts++;
            } else if (g.view_in && p->ra == RA_VIEW_LINE) {
                if (arg16(p, 3u) == CV_Y_MESSAGE) {
                    rd_text(arg32(p, 0u), g.msg, sizeof g.msg);
                    g.has_msg = (uint8_t)(g.msg[0] != 0u);
                } else {
                    rd_text(arg32(p, 0u), g.year, sizeof g.year);
                }
                g_d.texts++;
            } else if (g.found && p->ra == RA_FOUND_CAPTION) {
                rd_text(arg32(p, 0u), g.caption, sizeof g.caption);
                g_d.texts++;
            }
            break;
        case OBS_P_CopyPortToWindow:
            if (g.view_in && p->ra == RA_VIEW_COPY) {
                view_draw(p->t_us);
            } else if (g.found && p->ra == RA_FOUND_FIRST) {
                found_first(p->t_us);
            } else if (g.found && g.found_drawn && p->ra == RA_FOUND_STEP) {
                g.found_steps++;
                found_step(CV_FOUND_X0 + (int)g.found_steps - 1);   /* the core's DI (11B8:1767) */
            } else if (g.ranim && (p->ra == RA_CAPTURE_COPY || p->ra == RA_DISORDER_COPY ||
                                   p->ra == RA_CELEBRATE_COPY)) {
                anim_frame((int)g.anim_frames);
            }
            break;
        default:
            break;
        }
        return;
    }
    if (p->phase != OBS_EXIT) {
        return;
    }
    switch (p->id) {                                 /* the scenes' own exits are taken even after their ends */
    case OBS_P_GR_DialogOpen:
        OBS_AT_EXIT(OBS_P_GR_DialogOpen);
        if (p->ra == RA_VIEW_DLG || p->ra == RA_FOUND_DLG) {
            g.opening = 0u;
        }
        break;
    case OBS_P_GR_PicRead:
    case OBS_P_LoadPictureToPortBitmap:
    case OBS_P_GR_PortOpen:
    case OBS_P_GR_PortDataToBitmap:
        OBS_AT_EXIT(OBS_P_GR_PicRead);
        OBS_AT_EXIT(OBS_P_LoadPictureToPortBitmap);
        OBS_AT_EXIT(OBS_P_GR_PortOpen);
        OBS_AT_EXIT(OBS_P_GR_PortDataToBitmap);
        if (my_call(p) && g.pend_port != 0u) {
            int ok = 1;
            uint16_t h = rd16(at(g.pend_port, OF_PORT_BITMAP), &ok);
            if (ok) {
                add_bmp(h);                          /* the port's bitmap now (followed when replaced) */
            }
            g.pend_port = 0u;
        }
        break;
    case OBS_P_ShowCityView:
        OBS_AT_EXIT(OBS_P_ShowCityView);
        g.view_in = 0u;
        g.opening = 0u;
        if (g.view && g.mode == -2 && g.wnd != 0u) {
            /* before an animation: the view stays on page 0 under it (its rows pop with ShowCityView's) */
            row_off(ROW_PICTURE, &g.r25, &g.r25_was);
        } else if (g.view) {
            view_end(p->t_us);                       /* no window (GR_DialogOpen failed), or still open */
        }
        row_off(ROW_VIEW, &g.r88, &g.r88_was);       /* its row pops now (pdos_scene's own exit) */
        forget_surfaces();
        break;
    case OBS_P_ShowCityFoundedAnimation:
        OBS_AT_EXIT(OBS_P_ShowCityFoundedAnimation);
        found_end(p->t_us);
        break;
    case OBS_P_PlayCityCaptureAnimation:
    case OBS_P_PlayCivilDisorderAnimation:
    case OBS_P_PlayCelebrationAnimation:
        OBS_AT_EXIT(OBS_P_PlayCityCaptureAnimation);
        OBS_AT_EXIT(OBS_P_PlayCivilDisorderAnimation);
        OBS_AT_EXIT(OBS_P_PlayCelebrationAnimation);
        anim_end(p->t_us);
        break;
    default:
        break;
    }
}

void pdos_cityview_on_event(const ObsEvent *e)
{
    if (pdos_tl_running(&g_tl)) {
        pdos_tl_run(&g_tl, e->t_us);
    }
    switch (e->type) {
    case OBS_BITMAP:
        if (active() && g.pend_port != 0u && e->u.bmp.op == OBS_BMP_CREATE && e->u.bmp.hbmp != 0u) {
            add_bmp(e->u.bmp.hbmp);                  /* claimed before any drawing inside the port's call */
        }
        break;
    case OBS_DLG_CREATE:
        if (active() && g.opening && e->hwnd != 0u && e->u.create.tmpl == 148u) {
            g.wnd = e->hwnd;                         /* the scene's window (GR_DialogOpen(0x94, ...)) */
        }
        break;
    case OBS_WND_CREATE:
    case OBS_WND_DESTROY:
        if (e->hwnd == 0u || e->hwnd != g.wnd) {
            break;
        }
        g.wnd = 0u;
        if (g.view) {
            if (g.anim != PDOS_CV_ANIM_NONE || g.mode == -2) {
                g.view = 0u;                         /* the animation's GR_DialogClose: the frames stay */
                g.view_drawn = 0u;
                row_off(ROW_PICTURE, &g.r25, &g.r25_was);
                g_d.ends++;
                log_step("cityview_end", "O19:0FEE", (int32_t)PDOS_EXIT_NONE, e->t_us);
            } else {
                view_end(e->t_us);                   /* GR_DialogClose 11B0:114B: the view's wait took its key */
            }
        } else if (g.found) {
            /* the founding's window closed (11B8:18A2): the fade to black, then the view (O22:10CC..1119) */
            row_off(ROW_PICTURE, &g.r25, &g.r25_was);
            if (g.found_drawn) {
                if (pdos_tl_running(&g_tl)) {
                    pdos_tl_abandon(&g_tl, e->t_us);
                }
                g.job = JOB_FOUND_FADE;
                g.view_go = 0u;
                pdos_tl_start(&g_tl, PDOS_SEQ_FX_FADE, e->t_us);
            }
        }
        break;
    default:
        break;
    }
}

void pdos_cityview_advance(uint64_t t_us)
{
    if (pdos_tl_running(&g_tl)) {
        pdos_tl_run(&g_tl, t_us);
    }
}

int pdos_cityview_shown(void)
{
    return active();
}

uint16_t pdos_cityview_wnd(void)
{
    return active() ? g.wnd : 0u;
}

int pdos_cityview_pointer_hidden(void)
{
    return (g.found && g.found_drawn) || g.ranim;
}

void pdos_cityview_set_log(void (*fn)(void *ctx, const struct PdosLogStep *s), void *ctx)
{
    g_log = fn;
    g_log_ctx = ctx;
    pdos_tl_set_log(&g_tl, fn, ctx);
}

void pdos_cityview_reset(void)
{
    if (g_q.read == NULL) {
        pdos_cityview_set_query(NULL);
    }
    memset(&g, 0, sizeof g);
    memset(&g_d, 0, sizeof g_d);
    pdos_tl_session_init(&g_ses);
    g_ses.fade_measured = 1u;                        /* M4: in play the session's first fade is long past */
    pdos_tl_bind(&g_tl, prog, pdos_mn(), &g_ses, NULL);
    pdos_tl_set_log(&g_tl, g_log, g_log_ctx);
    (void)pdos_shadow_hooks("cityview", &g_hooks, NULL);
}

const PdosCityviewDiag *pdos_cityview_diag(void)
{
    return &g_d;
}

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

const char *pdos_cityview_diag_line(void)
{
    size_t n;
    memcpy(g_line, "cityview", 9u);
    n = 8u;
    n = line_field(n, "views", g_d.views);
    n = line_field(n, "renders", g_d.renders);
    n = line_field(n, "houses", g_d.houses);
    n = line_field(n, "roads", g_d.roads);
    n = line_field(n, "buildings", g_d.buildings);
    n = line_field(n, "wonders", g_d.wonders);
    n = line_field(n, "cell_bad", g_d.cell_bad);
    n = line_field(n, "citizens", g_d.citizens);
    n = line_field(n, "texts", g_d.texts);
    n = line_field(n, "founds", g_d.founds);
    n = line_field(n, "found_steps", g_d.found_steps);
    n = line_field(n, "anims", g_d.anims);
    n = line_field(n, "anim_frames", g_d.anim_frames);
    n = line_field(n, "fades", g_d.fades);
    n = line_field(n, "dissolves", g_d.dissolves);
    n = line_field(n, "ends", g_d.ends);
    n = line_field(n, "back_to_city", g_d.back_to_city);
    n = line_field(n, "absorbed", g_d.absorbed);
    n = line_field(n, "pic_missing", g_d.pic_missing);
    (void)line_field(n, "unread", g_d.unread);
    return g_line;
}
