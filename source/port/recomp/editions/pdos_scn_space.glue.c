/*
 * pdos_scn_space.glue.c - the DOS spaceship screen and arrival (extensions D7l and D7l2; pdos_scn_space.h).  Where the
 * parts, their frames, the label, the lines and the slots are, how the stars move and what launches the ship is the
 * programs': O18:0000, 0259 and 0C49 (the PC-98's OVL18), recompiled from the builder's own copy (recomp/editions16.py)
 * and run on a machine of this file (pdos_frm.h).  civ64's: the Windows screens followed (their calls, windows and
 * ports), the drawing the programs' calls do, the shadows, the rows, the arrival's steps beside the Windows game's.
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
#include "pdos_ega.h"
#include "../../recomp/editions/pdos_frm.h"
#include "pdos_fx.h"
#include "pdos_glyph.h"
#include "pdos_p98.h"
#include "pdos_p98st.h"
#include "pdos_pal.h"
#include "pdos_prov.h"
#include "pdos_registry.h"
#include "pdos_replay.h"
#include "pdos_scene.h"
#include "pdos_scn_arrive.h"
#include "pdos_scn_palace.h"
#include "pdos_scn_space.h"
#include "pdos_shadow.h"
#include "pdos_shapes98.h"
#include "pdos_tl.h"
#include "pdos_ui.h"
#include "w16_obs.h"

/* the scene rows (DOS-PROFILE.md 1.2..1.5) */
#define ROW_PICTURE 25u                     /* dialog 148: the spaceship window (GR_DialogOpen 1070:0047) */
#define ROW_CHOSEN 78u                      /* World > Spaceships: ShowSpaceshipOfChosenNation 1070:1F58 */
#define ROW_CITY 97u                        /* ProcessCity 1030:0000 (the turn's part and launch calls run in it) */
#define ROW_SCREEN 102u                     /* the spaceship screens: EvaluateAndShowSpaceship 1070:0327 */

/* the call sites (return addresses) of the core's spaceship functions (core/seg015_1070_p1.c, _p1_r.c) */
#define RA_OPEN_DLG 0x1070004Cu             /* GR_DialogOpen(0x94, 0x41, &window), 1070:0047 */
#define RA_OPEN_PORT 0x107000CCu            /* GR_PortOpen(g_spaceshipPort, ...), 1070:00C7 */
#define RA_BAR 0x10700413u                  /* the title bar, 1070:040E */
#define RA_PART 0x1070055Eu                 /* DrawTile of a part, 1070:0559 */
#define RA_FRAME 0x1070068Au                /* FrameRectDoubleDevice, 1070:0685 */
#define RA_MASS 0x10700716u                 /* DrawTile of the mass shape, 1070:0711 */
#define RA_PANEL 0x1070075Cu                /* the panel, 1070:0757 */
#define RA_LINE1 0x10700770u                /* the first line, 1070:076B */
#define RA_LINE2 0x10700786u                /* the second, 1070:0781 */
#define RA_COPY1 0x10700DC2u                /* CopyPortToWindow after AnimateSpaceshipStarfield 1070:0DA4, 1070:0DBD */
#define RA_COPY2 0x10700E8Du                /* the same in the wait loop (1070:0E6F), 1070:0E88 */
#define LAUNCH_ID 0x3E7u                    /* the Launch button's control id (CreateWindow 1070:0D6F) */
#define ROP_SRCCOPY 0x00CC0020u             /* BitBlt's SRCCOPY (the engine's ROP_SRCCOPY_V) */

/* ---- extension D7l2: the arrival ShowSpaceshipArrival 11D8:0000 (core/seg060_11D8.c) ---- */
#define ROW_VIEW 104u                       /* the palace view (OpenPalaceView 1158:08E7) */
#define ROW_ARRIVE 130u                     /* ShowSpaceshipArrival 11D8:0000 */
#define RA_ARR_DLG 0x11D80097u              /* GR_DialogOpen(0x94, 0x41, &window), 11D8:0092 */
#define RA_ARR_STEP 0x11D8051Cu             /* CopyPortToWindow ending the first loop's step, 11D8:0517 */
#define RA_ARR_PANEND 0x11D8054Bu           /* SetGameCursor(0x84) after the first loop, 11D8:0546 */
#define RA_ARR_SOUND 0x11D805ADu            /* PlaySoundEffect(1, 1), the human's ship, 11D8:05A8 */
#define RA_ARR_PALACE 0x11D806BBu           /* OpenPalaceView(1), another civilization's ship, 11D8:06B6 */
#define RA_ARR_POLL 0x11D807E0u             /* PollMouseClick in the second loop, 11D8:07DB */
#define RA_ARR_WAIT 0x11D80821u             /* WaitForKeyOrClick after it, 11D8:081C */
#define RA_ARR_PIC1 0x11D800FBu             /* LoadPictureToPortBitmap(0x15B3, the picture port), 11D8:00F6 */
#define RA_ARR_PIC2 0x11D805CDu             /* LoadPictureToPortBitmap(0x15B4, the picture port), 11D8:05C8 */
#define RA_ARR_CAPPORT 0x11D80363u          /* GR_PortOpen(the caption port, 512 x 30), 11D8:035E */
#define ARR_BITMAPS 8                       /* the arrival's port bitmaps followed at once */
#define ARR_STEP_US ((uint64_t)ARR_STEP_TICKS * 1000000u / 60u)   /* the first loop's step: ticks of TickCount */
#define ARR_DOT_POLLS (ARR_CAPTION_POLLS / 2)   /* the dot's half of a caption's steps */
#define ARR_DEBA 8                          /* DGROUP:DEBA: every disk's file present (inferred) */
#define VA_SHIP_FLAGS 0x12D000B6u           /* g_spaceshipFlags: the civ's launched bit 1 << civ (DOS DGROUP:4CD8) */
#define VA_HUMAN 0x12D84300u                /* g_humanPlayer (DOS DGROUP:D7EE) */
#define VA_SUBST 0x13C80000u                /* g_textSubstParams[5][32] (DOS: the tokens' DGROUP:30B8..30C0) */
#define SUBST_LEN 32u
#define STAR_EFFECT "space_stars"           /* B 9.3: DOS's star rows (R:1DC4:005D at O18:0C77) */

/* the core's globals (claude/src; core/gen/civ_layout.h) */
#define VA_PORT 0x129000D2u                 /* g_spaceshipPort */
#define VA_STAR_Y 0x1290013Eu               /* g_starY[20] (int) */
#define VA_STAR_X 0x12900166u               /* g_starX[20] (int) */
#define VA_PART_TILES 0x14205246u           /* g_spaceshipPartTiles[10] (tile handles) */
#define OF_PORT_BITMAP 0x1Au                /* a GrPort's graf hBitmap (pdos_shadow.h, D6a) */

#define FONT 1                              /* the font in play (inferred: P14, OB4; PDOS_R_FONT) */
#define DOCKER_SPC "DOCKER.SPC"             /* the PC-98's sprites of the parts */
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

/* extension D7l2: a text file's section (pdos_text_section) */
static int def_text(int file, const char *name, const uint8_t **t, uint32_t *len)
{
    return pdos_assets_status() == PDOS_OK ? pdos_text_section(file, name, t, len) : -1;
}

static PdosSpaceQ g_q = {def_read, def_pic, pdos_table_u16, pdos_table_u8, pdos_table_str, def_text};

void pdos_space_set_query(const PdosSpaceQ *q)
{
    g_q.read = def_read;
    g_q.pic = def_pic;
    g_q.u16 = pdos_table_u16;
    g_q.u8 = pdos_table_u8;
    g_q.str = pdos_table_str;
    g_q.text = def_text;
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
        if (q->str != NULL) {
            g_q.str = q->str;
        }
        if (q->text != NULL) {
            g_q.text = q->text;
        }
    }
}

/* ---- state ------------------------------------------------------------------------------------------------------- */
static struct {
    uint8_t opening;                        /* OpenSpaceshipScreen entered, its GR_DialogOpen not returned */
    uint8_t shown;                          /* page 0 holds the screen, its rows ready */
    uint16_t wnd;                           /* the spaceship window (dialog 148), 0 none */
    uint16_t bmp;                           /* the spaceship port's bitmap, 0 none */
    uint16_t button;                        /* the core's Launch button, 0 none */
    uint8_t ready25;                        /* row 25's readiness before the screen */
    int8_t hold97;                          /* row 97's readiness before the screen when it was held, -1 none */
    int16_t civ;                            /* EvaluateAndShowSpaceship's civ */
    int16_t ticks;                          /* its displayTicks (DOS's frames): < 0 the wait for a key or a click */
    uint8_t loop;                           /* the core in that wait (from its first copy, 1070:0DBD) */
    uint8_t erase;                          /* the Launch button destroyed: the core's erase of its place follows */
    uint8_t tile_open;                      /* a DrawTile on the port: its bitmaps declined, its copies dropped */
    uint16_t tile_bmp[4];
    uint8_t ntile_bmp;
    int16_t frame_dev[4];                   /* the last FrameRectDoubleDevice(x, y, w, h) at RA_FRAME (device) */
    uint8_t frame_set;
    uint8_t star_drawn[PDOS_SPACE_STARS];   /* DOS's visible flags (DGROUP:6866) */
    int16_t star_x[PDOS_SPACE_STARS];       /* where they were drawn */
    int16_t star_y[PDOS_SPACE_STARS];
} g;
static PdosSpaceDiag g_d;
static char g_line[512];
static void (*g_log)(void *ctx, const struct PdosLogStep *s);
static void *g_log_ctx;
static uint8_t g_mark_wnd;                  /* the claimed shadows' contexts */
static uint8_t g_mark_port;
static PdosTl g_tl;                         /* the five cycling slots (TX, the screen's own grid) */
static PdosTlSession g_ses;
static PdosReplayPlaceFn g_prev_place;      /* the place hook registered before this module's (the report's) */
static void *g_prev_ctx;
/* ---- extension D7l2: DOS's star motion where the core's stars stand; the arrival ---- */
static PdosSpaceStars g_sf;                 /* DOS's star field as shown (the core's stars at their DOS points) */
static PdosRand g_srand;                    /* the motion's generator (effect "space_stars", B 9.3) */
static int32_t g_st_period;                 /* its frames per step (O18:0B01..0B17) */
static PdosTl g_ts;                         /* the motion (TX: from the showing's first copy) */
static PdosTl g_ta;                         /* the arrival's transition and slots (TX) */
static uint8_t g_mark_awnd;                 /* the arrival's claimed windows */
static PdosDac g_black;                     /* R:0000:04D4's target: every entry 0 */
static PdosMach g_am;                       /* OPT-GFX-PC98-06 (4.18): the arrival's EGA machine on the PC-98 driver */
static uint8_t g_am_on;
static struct {
    uint8_t on;                             /* ShowSpaceshipArrival entered, not returned */
    uint8_t opening;                        /* its GR_DialogOpen (11D8:0092) not returned */
    uint8_t pal_opening;                    /* OpenPalaceView(1) (11D8:06B6) entered, not returned */
    uint8_t shown;                          /* page 0 holds the arrival, its rows ready */
    uint8_t human;                          /* the human's ship (O2:0E5B: the civ DGROUP:D7EE): *SPACE, SPACEST */
    uint8_t text;                           /* the text taken (at the first step) */
    uint8_t pan_done;                       /* the first loop ended: the rest taken (O2:119F) */
    uint8_t pic;                            /* SPACEST or the sad palace on page 0 (O2:1277, O2:1376) */
    uint8_t at_wait;                        /* DOS's key wait (O2:146C) */
    uint8_t dot;                            /* the rest's dot on (O2:1418) */
    uint8_t ready25, ready104, ready130;    /* the rows' readiness before the arrival */
    uint8_t palace98;                       /* OPT-GFX-PC98-06: the PC-98's palace on the N machine (the rest there) */
    uint8_t mkport;                         /* inside the arrival's own port opens (RA_ARR_PIC1/2, RA_ARR_CAPPORT) */
    uint8_t nbmp;
    uint16_t bmp[ARR_BITMAPS];              /* the bitmaps made there or in OpenPalaceView(1): declined */
    int16_t civ;                            /* ShowSpaceshipArrival's arrivingCiv */
    uint16_t wnd;                           /* the arrival's window (dialog 148), 0 none */
    uint16_t pwnd;                          /* the palace window of OpenPalaceView(1), 0 none */
    uint32_t steps;                         /* the core's first-loop steps seen */
    uint64_t step_us;                       /* the last one's copy */
    uint32_t polls;                         /* the core's second-loop steps seen */
    int32_t chunk;                          /* the rest's chunks drawn */
    PdosPalaceState pst;                    /* the core's palace state at OpenPalaceView(1) */
    PdosArrive a;
} ga;
static void stars_stop(uint64_t t_us);

static void log_step(const char *op, const char *dos, int32_t arg, uint64_t t_us)
{
    PdosLogStep s;
    if (g_log == NULL) {
        return;
    }
    s.op = op;
    s.dos = dos;
    s.seq = (uint8_t)PDOS_SEQ_INTRO;        /* no timeline of its own (TS): a probe step, as the report's */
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

/* ---- OPT-GFX-PC98-06: the PC-98's OVL18 (docs/pc98-graphics-record.md 4.17) ------------------------------------ */
static uint8_t star_get(const PdosPort *p, int16_t x, int16_t y);
static void star_put(PdosPort *p, int16_t x, int16_t y, uint8_t c);

/* ---- the programs (pdos_scn_space.spec.py) ----------------------------------------------------------------------- */
#ifdef _MSC_VER
#pragma optimize("", off)                    /* the generated routines take the optimiser very long */
#endif
/*@RECOMP*/
#ifdef _MSC_VER
#pragma optimize("", on)
#endif
#if defined(CIV_NO_EDITION) || defined(CIV_NO_DOS)
static int rc_space(DosCpu *c) { (void)c; return DOSC_LOST; }
#endif
#if defined(CIV_NO_EDITION) || defined(CIV_NO_PC98)
static int rc_space98(DosCpu *c) { (void)c; return DOSC_LOST; }
static const uint8_t g_pal98[16 * 3] = {0u};
#endif

/* the slots' numbers are the program's */
#define SLOT(i) {(uint8_t)SLOT##i##_NO, (uint8_t)SLOT##i##_RATE, (uint8_t)SLOT##i##_LO, (uint8_t)SLOT##i##_HI}
const PdosSpaceSlot pdos_space_slots[PDOS_SPACE_SLOTS] = {SLOT(0), SLOT(1), SLOT(2), SLOT(3), SLOT(4)};

/* the frame of O18:0259, the PC-98's OVL18 0196 alike */
#define F_SIZE 0x40u
#define F_CIV 6
#define F_TYPE (-0x08)
#define F_COL (-0x0A)
#define F_ROW (-0x10)
#define F_KEY (-0x16)
#define F_W (-0x1A)
#define F_H (-0x1E)
#define F_SHOWN (-0x02)
/* DGROUP: DOS's, then the PC-98's where it differs */
#define D_PORT 0x00AAu
#define D98_PORT 0x1BE6u
#define D_VGA 0xD762u
#define D_FLAGS 0x4CD8u                     /* the civilizations whose ships are launched */
#define D_BUTTON 0xDB3Au                    /* the mouse's button, x, y */
#define D_MOUSE_X 0xDB3Cu
#define D_MOUSE_Y 0xDB3Eu
#define D_SHAPES 0x682Au                    /* the parts' handles */
#define D98_SHAPES 0x7934u
#define D_COLOUR 0x1000u                    /* where the glue puts the civilization's colour */
typedef struct StarWords { uint16_t x, y, drawn, count; } StarWords;
static const StarWords g_sw[2] = {{0x683Eu, 0x6852u, 0x6866u, 0x687Au}, {0x7948u, 0x795Cu, 0x7970u, 0x7984u}};
#define STAR98_TOP 8                        /* the PC-98's rows count from the field's top, DOS's from the screen's */

typedef struct Run {
    PdosPort *p;                            /* what is drawn on, NULL: nothing is */
    PdosMach *m;
    PdosTl *tl;
    PdosRand *r;
    const PdosPic *pal;                     /* DOCKER.PIC */
    const uint8_t *text;                    /* LAUNCH */
    uint8_t *colour;                        /* the stars' colours wanted, in their order */
    int bare;                               /* the label without its box */
    int line;                               /* the line wanted, counted down; its end 0 */
    int nsetup;
    int n;                                  /* the calls that drew */
    int a[4];                               /* the last one's arguments */
    int wait;                               /* R:0182:0134's frames */
} Run;

static int hook(DosCpu *c, int kind, uint32_t v)
{
    static const char *const setup_dos[PDOS_SPACE_SLOTS] = {"O18:00E0", "O18:00F8", "O18:0110", "O18:0128",
                                                            "O18:0140"};
    Run *q = (Run *)c->ctx;
    int a[6];
    unsigned i;
    for (i = 0u; i < 6u; i++) {
        a[i] = (int16_t)dosc_arg(c, kind, i);
    }
    switch (v) {
    case 0x1AC301A0u:                       /* the PC-98's locals: ax bytes */
        dosc_ret(c, kind, 0u);
        c->sp = (uint16_t)(c->sp - c->ax);
        return 0;
    case 0x00000382u:                       /* (slot, rate, from, to) */
        if (q->tl != NULL && q->nsetup < PDOS_SPACE_SLOTS) {
            pdos_tl_step(q->tl, "space_slot", setup_dos[q->nsetup], a[1]);   /* the slot's rate before its setup */
            (void)pdos_tl_cycle_setup(q->tl, (uint8_t)a[0], (uint16_t)a[1], (uint8_t)a[2], (uint8_t)a[3],
                                      setup_dos[q->nsetup]);
            q->nsetup++;
        }
        break;
    case 0x000003FAu:
        if (q->tl != NULL) {
            pdos_tl_cycle_start(q->tl, (uint8_t)a[0], "O18:0157");
        }
        break;
    case 0x0000042Bu:
        if (q->tl != NULL) {
            pdos_tl_cycle_stop(q->tl, (uint8_t)a[0], "O18:0192");
        }
        break;
    case 0x00000BFAu:                       /* the page (port, x, y, w, h, colour) */
        if (q->p != NULL) {
            pdos_fill_rect(q->p, (int16_t)a[1], (int16_t)a[2], (int16_t)a[3], (int16_t)a[4], (uint16_t)a[5]);
        }
        break;
    case 0x032101AAu:                       /* the PC-98's (x, y, w, h, colour) */
        if (q->p != NULL) {
            pdos_fill_rect(q->p, (int16_t)(a[0] / 2), (int16_t)(a[1] / 2), (int16_t)(a[2] / 2), (int16_t)(a[3] / 2),
                           (uint16_t)a[4]);
        }
        break;
    case 0x1FA104C0u:                       /* DOCKER.PIC with its palette; EGA: E#28 ignores M0 */
        if (q->m != NULL && q->m->vga != 0u && q->pal != NULL) {
            pdos_dac_load_m0(&q->m->dac, q->pal);
        }
        break;
    case 0x00DC0286u:                       /* the PC-98's palette D:4B5C */
        if (q->m != NULL) {
            uint8_t pal[16][3];
            int k;
            for (k = 0; k < 16; k++) {
                pdos_space_pal98(k, pal[k]);
            }
            pdos_p98_dac_rgb4(&q->m->dac, pal);
        }
        break;
    case 0x0000084Du:                       /* G#32 (port, x, y, shape) */
    case 0x00DC02B0u:
        memcpy(q->a, a, sizeof q->a);
        q->n++;
        break;
    case 0x1D050A05u:                       /* (x, y, w, h, colour) */
        if (q->p != NULL && !q->bare) {
            pdos_outline(q->p, (int16_t)a[0], (int16_t)a[1], (int16_t)a[2], (int16_t)a[3], (uint16_t)a[4]);
        }
        break;
    case 0x124309B8u:                       /* the PC-98's */
        if (q->p != NULL) {
            pdos_p98_frame(q->p, a[0], a[1], a[2], a[3], (uint8_t)a[4]);
        }
        break;
    case 0x0182005Cu:                       /* (string, x, y, colour) */
        if (q->p != NULL) {
            (void)pdos_text_t(q->p, q->text, (int16_t)a[1], (int16_t)a[2], (uint16_t)a[3]);
        }
        break;
    case 0x03210008u:                       /* the PC-98's line (x0, y0, x1, y1, colour), one pixel wide */
        if (q->p != NULL && q->line-- == 0) {
            pdos_p98_fill(q->p, a[0], a[1], a[2] - a[0] + 1, a[3] - a[1] + 1, (uint8_t)a[4]);
        }
        break;
    case 0x01820134u:
        q->wait = a[0];
        break;
    case 0x1DC4005Du:                       /* random(n), the PC-98's 12FF:005E */
    case 0x12FF005Eu:
        c->ax = q->r != NULL ? (uint16_t)pdos_random(q->r, (int16_t)a[0]) : 0u;
        break;
    case 0x000007D1u:                       /* G#14 (page, x, y) */
        c->ax = q->p != NULL ? star_get(q->p, (int16_t)a[1], (int16_t)a[2]) : 0u;
        break;
    case 0x00DC022Bu:
        c->ax = q->p != NULL ? star_get(q->p, (int16_t)(a[1] / 2), (uint8_t)(a[2] / 2)) : 0u;
        break;
    case 0x0000104Fu:                       /* (port, x, y, colour) */
    case 0x00DC0711u:
        if (q->colour != NULL && q->n < PDOS_SPACE_STARS) {
            q->colour[q->n++] = (uint8_t)a[3];
        }
        if (q->p != NULL) {
            if (v == 0x0000104Fu) {
                star_put(q->p, (int16_t)a[1], (int16_t)a[2], (uint8_t)a[3]);
            } else {
                star_put(q->p, (int16_t)(a[1] / 2), (uint8_t)(a[2] / 2), (uint8_t)a[3]);
            }
        }
        break;
    default:                                /* the library's pictures and handles, the pointer, the keys */
        break;
    }
    dosc_ret(c, kind, 0u);
    return 0;
}

static void start(DosCpu *c, Run *q)
{
    int k;
    memset(q, 0, sizeof *q);
    frm_begin(c, hook, q);
    frm_w(D_PORT, FRM_PORT(0));
    frm_w(D98_PORT, FRM_PORT(0));
    for (k = 0; k < PDOS_SPACE_PARTS; k++) {
        frm_w(D_SHAPES + 2u * (unsigned)k, k);
        frm_w(D98_SHAPES + 2u * (unsigned)k, k);
    }
    frm_fw(F_SHOWN, 1);
}

static int go(DosCpu *c, int pc98, uint16_t ip)
{
    return frm_run(c, pc98 ? rc_space98 : rc_space, pc98 ? FRM_OVL98 : FRM_OVL, ip, F_SIZE) == DOSC_STOP;
}

/* the drawing of a part at a cell, of a part's frame, of the mass shape */
static void put_cell(int col, int row, int k, int w, int h)
{
    frm_fw(F_COL, col);
    frm_fw(F_ROW, row);
    frm_fw(F_TYPE, k);
    frm_fw(F_W, w);
    frm_fw(F_H, h);
}

/* ---- the program's rules ----------------------------------------------------------------------------------------- */
static int p98(void)
{
    return pdos_mn()->p98 != 0u;
}

void pdos_space_pal98(int i, uint8_t rgb4[3])
{
    int j;
    for (j = 0; j < 3; j++) {
        rgb4[j] = i >= 0 && i < 16 ? g_pal98[3 * i + j] : 0u;
    }
}

uint8_t pdos_space_civ_colour98(int civ)
{
    uint8_t c = pdos_shapes98_civ_colour(civ);     /* D:1A2A[civ] as PDOS_P98_MAP_DAC + c */
    return c != 0u ? (uint8_t)(c - PDOS_P98_MAP_DAC) : 0u;
}

/* the core's colour argument on the PC-98: civ + 10h (10h..17h) as D:1A2A[civ], another stays */
static uint8_t civ98(int16_t c)
{
    return c >= 0x10 && c <= 0x17 ? pdos_space_civ_colour98(c - 0x10) : (uint8_t)(c & 0xFF);
}

void pdos_space_star_px98(int16_t x, int16_t y, int32_t *px, int32_t *py)
{
    *px = 2 * (int32_t)x;
    *py = 2 * (int32_t)y;
}

/* a star's pixel at DOS's (x, y): on a port of k 2 the PC-98's one pixel (OVL18 0BBE: GetPixel and SetPixel at
 * (2x, 2y + 16), its y DOS's less 8); else G#14 and the point.  Outside the surface: not 0 (not drawn) */
static uint8_t star_get(const PdosPort *p, int16_t x, int16_t y)
{
    int32_t px, py;
    if (p->k != 2u) {
        return pdos_get(p, x, y);
    }
    pdos_space_star_px98(x, y, &px, &py);
    px += p->ox;
    py += p->oy;
    if (px < 0 || py < 0 || px >= p->s->w || py >= p->s->h) {
        return 1u;
    }
    return p->s->px[(size_t)py * (size_t)p->s->stride + (size_t)px];
}

static void star_put(PdosPort *p, int16_t x, int16_t y, uint8_t c)
{
    int32_t px, py;
    if (p->k != 2u) {
        pdos_pixel(p, x, y, c);
        return;
    }
    pdos_space_star_px98(x, y, &px, &py);
    px += p->ox;
    py += p->oy;
    if (px < 0 || py < 0 || px >= p->s->w || py >= p->s->h) {
        return;
    }
    p->s->px[(size_t)py * (size_t)p->s->stride + (size_t)px] = c;
    pdos_surf_dirty(p->s, px, py, px + 1, py + 1);
}

static int16_t rec_word(int k, int off)
{
    uint32_t i = (uint32_t)(k * PDOS_SPACE_REC + off);
    return (int16_t)(g_q.u8(PDOS_T_SPACE_PARTS, i) | (g_q.u8(PDOS_T_SPACE_PARTS, i + 1u) << 8));
}

int pdos_space_part_rect(int k, int16_t rect[4])
{
    int i;
    if (k < 0 || k >= PDOS_SPACE_PARTS) {
        return 0;
    }
    for (i = 0; i < 4; i++) {
        rect[i] = rec_word(k, 18 + 2 * i);          /* DGROUP:4BE2 + 26k: x, y, w, h (O18:005D..0069) */
    }
    return rect[2] > 0 && rect[3] > 0;
}

int pdos_space_part_mass(int k)
{
    if (k < 0 || k >= PDOS_SPACE_PARTS) {
        return 0;
    }
    return rec_word(k, 16);                          /* DGROUP:4BE0 + 26k (O18:04F7) */
}

int pdos_space_cell(int16_t dev_x, int16_t dev_y, int *col, int *row)
{
    const int32_t cw = CORE_CELL > 0 ? CORE_CELL : 1;   /* the Windows game's: 0 without the edition */
    int32_t x = (int32_t)dev_x - CORE_X0;
    int32_t y = (int32_t)dev_y - CORE_Y0;
    if (x < 0 || y < 0 || CORE_CELL <= 0) {
        *col = 0;
        *row = 0;
        return 0;
    }
    *col = (int)(x / cw);
    *row = (int)(y / cw);
    return x % cw == 0 && y % cw == 0;
}

void pdos_space_cell_xy(int col, int row, int16_t *x, int16_t *y)
{
    DosCpu c;
    Run q;
    start(&c, &q);
    put_cell(col, row, 0, 0, 0);
    c.ax = 0u;
    (void)go(&c, 0, 0x038Fu);
    *x = (int16_t)q.a[1];
    *y = (int16_t)q.a[2];
}

void pdos_space_part_cells(int type, int *w, int *h)
{
    DosCpu c;
    Run q;
    start(&c, &q);
    put_cell(0, 0, type, 1, 1);
    (void)go(&c, 0, 0x03B7u);
    *w = frm_fr(F_W);
    *h = frm_fr(F_H);
}

void pdos_space_star_xy(int16_t dev_x, int16_t dev_y, int16_t *x, int16_t *y)
{
    *x = (int16_t)pdos_shadow_dev_to_px(PDOS_RES_LOGICAL, dev_x);
    *y = (int16_t)pdos_shadow_dev_to_px(PDOS_RES_LOGICAL, dev_y);
}

/* a run of the star routine on a field: DOS's on a port of k 1, the PC-98's on one of k 2 */
static void star_frame(DosCpu *c, Run *q, PdosSpaceStars *s, int pc98)
{
    const StarWords *w = &g_sw[pc98];
    const int top = pc98 ? STAR98_TOP : 0;
    int i;
    for (i = 0; i < PDOS_SPACE_STARS; i++) {
        frm_at((uint32_t)w->x + (uint32_t)i)[0] = s->x[i];
        frm_at((uint32_t)w->y + (uint32_t)i)[0] = (uint8_t)(s->y[i] - top);
        frm_at((uint32_t)w->drawn + (uint32_t)i)[0] = s->drawn[i];
    }
    frm_w(w->count, s->count);
    if (frm_call(c, pc98 ? rc_space98 : rc_space, pc98 ? FRM_OVL98 : FRM_OVL, pc98 ? 0x0BBEu : 0x0C49u, 1, NULL, 0) !=
        DOSC_DONE) {
        return;
    }
    (void)q;
    for (i = 0; i < PDOS_SPACE_STARS; i++) {
        s->x[i] = frm_at((uint32_t)w->x + (uint32_t)i)[0];
        s->y[i] = (uint8_t)(frm_at((uint32_t)w->y + (uint32_t)i)[0] + top);
        s->drawn[i] = frm_at((uint32_t)w->drawn + (uint32_t)i)[0];
    }
    s->count = (uint16_t)frm_r(w->count);
}

/* star i's colour: what the routine gives it on an empty sky (both programs' are the same) */
uint8_t pdos_space_star_colour(int i)
{
    static uint8_t col[PDOS_SPACE_STARS];
    static uint8_t known;
    if (!known) {
        PdosSpaceStars s;
        DosCpu c;
        Run q;
        memset(&s, 0, sizeof s);
        memset(s.y, STAR98_TOP, sizeof s.y);
        start(&c, &q);
        q.colour = col;
        star_frame(&c, &q, &s, 0);
        if (q.n == 0) {
            start(&c, &q);
            q.colour = col;
            star_frame(&c, &q, &s, 1);
        }
        known = 1u;
    }
    return col[i & 3];
}

uint8_t pdos_space_civ_colour(int16_t c)
{
    if (c >= 0x10 && c <= 0x17) {
        return (uint8_t)(g_q.u16(PDOS_T_CIV_MAIN_COLOUR, (uint32_t)(c - 0x10)) & 0xFFu);   /* DGROUP:1946 + 2 civ */
    }
    return (uint8_t)(c & 0xFF);
}

/* extension D7l2: O18:0C49 (the PC-98's OVL18 0BBE) */
void pdos_space_stars_step(PdosSpaceStars *s, PdosPort *p, PdosRand *r)
{
    DosCpu c;
    Run q;
    start(&c, &q);
    q.p = p;
    q.r = r;
    star_frame(&c, &q, s, p->k == 2u);
}

/* ---- drawing ----------------------------------------------------------------------------------------------------- */
int pdos_space_shape(PdosPort *p, int k, int16_t x, int16_t y)
{
    const PdosPic *pic = g_q.pic(PDOS_F_DOCKER_PIC);
    int16_t r[4];
    int32_t row, col;
    PdosSurf *s;
    int ega;
    if (p == NULL || p->s == NULL || pic == NULL || pic->px == NULL || !pdos_space_part_rect(k, r)) {
        g_d.pic_missing++;
        return 0;
    }
    s = p->s;
    ega = pdos_surf_ega(s) != NULL;                  /* OPT-GFX-EGA-06: page 1's EGA colours, E#19 through DOCKER's E0 */
    for (row = 0; row < r[3]; row++) {
        int32_t dy = (int32_t)y + row;
        int32_t py = (int32_t)r[1] + row;
        if (dy < 0 || dy >= s->h || py < 0 || py >= (int32_t)pic->h) {
            continue;
        }
        for (col = 0; col < r[2]; col++) {
            int32_t dx = (int32_t)x + col;
            int32_t px = (int32_t)r[0] + col;
            uint8_t v;
            if (dx < 0 || dx >= s->w || px < 0 || px >= (int32_t)pic->w) {
                continue;
            }
            v = pic->px[(size_t)py * pic->w + (size_t)px];
            if (ega) {
                v = pdos_ega_pic_px(pic, v, px, py);  /* the picture at (0, 0) of page 1 (R:1FA1:04C0) */
            }
            if (v != 0u) {                           /* G#32: colour 0 is transparent */
                s->px[(size_t)dy * (size_t)s->stride + (size_t)dx] = v;
            }
        }
    }
    pdos_surf_dirty(s, x < 0 ? 0 : x, y < 0 ? 0 : y, (int32_t)x + r[2], (int32_t)y + r[3]);
    return 1;
}

void pdos_space_frame(PdosPort *p, int col, int row, int w, int h)
{
    DosCpu c;
    Run q;
    start(&c, &q);
    q.p = p;
    put_cell(col, row, 0, w, h);
    (void)go(&c, 0, 0x0480u);
}

/* OPT-GFX-PC98-06: a sprite of the PC-98's file, at DOS's place doubled */
int pdos_space_shape98(PdosPort *p, int k, int16_t x, int16_t y)
{
    uint32_t len = 0u;
    const uint8_t *b = pdos_p98_file(DOCKER_SPC, &len);   /* OVL18 0000: 2A1B:037C, 2A1B:0392 */
    PdosP98Spc spc;
    uint16_t w = 0u, h = 0u;
    if (p == NULL || p->s == NULL || p->k != 2u || k < 0 || b == NULL ||
        pdos_p98_spc_open(b, len, &spc) != PDOS_D_OK) {
        g_d.pic_missing++;
        return 0;
    }
    pdos_p98_spc_size(&spc, (uint32_t)k, &w, &h);
    if (w == 0u || h == 0u) {
        g_d.pic_missing++;
        return 0;
    }
    pdos_p98_sprite(p->s, &spc, (uint32_t)k, p->ox + 2 * (int32_t)x, p->oy + 2 * (int32_t)y);
    return 1;
}

void pdos_space_frame98(PdosPort *p, int col, int row, int w, int h)
{
    DosCpu c;
    Run q;
    start(&c, &q);
    q.p = p;
    put_cell(col, row, 0, w, h);
    (void)go(&c, 1, 0x03DAu);
}

/* the program's label: its string, then its box (pc98: the PC-98's box) */
static void launch_text(PdosPort *p, int pc98)
{
    uint32_t len = 0u;
    const uint8_t *t = g_q.str(PDOS_T_SPACE_LAUNCH, 0u, &len);   /* DGROUP:4D8E */
    uint8_t txt[16];
    size_t n = 0u;
    DosCpu c;
    Run q;
    if (t != NULL && len > 0u) {
        n = len < sizeof txt - 1u ? len : sizeof txt - 1u;
        memcpy(txt, t, n);
    }
    txt[n] = 0u;
    p->font = FONT;
    start(&c, &q);
    q.p = p;
    q.text = txt;
    q.bare = pc98;
    (void)go(&c, 0, 0x0AA8u);
    if (pc98) {
        start(&c, &q);
        q.p = p;
        (void)go(&c, 1, 0x0A1Du);
    }
}

void pdos_space_launch_label(PdosPort *p)
{
    launch_text(p, 0);
}

void pdos_space_launch_label98(PdosPort *p)
{
    launch_text(p, 1);                               /* DOS's English label at DOS's place */
}

/* the PC-98's two lines beside the ship, one PC-98 pixel wide (OVL18 04AE..04DF): the first or the second */
static void line98(PdosPort *p, int which, uint8_t colour)
{
    DosCpu c;
    Run q;
    start(&c, &q);
    q.p = p;
    q.line = which;
    frm_w(D_COLOUR, colour);
    c.si = (uint16_t)D_COLOUR;
    (void)go(&c, 1, 0x04AEu);
}

/* a shape where the program puts it: part k at the cell, or the mass shape */
static int shape_at(PdosPort *p, int mass, int k, int col, int row)
{
    DosCpu c;
    Run q;
    int pc98 = p98();
    start(&c, &q);
    put_cell(col, row, k, 1, 1);
    c.ax = (uint16_t)k;
    (void)go(&c, pc98, pc98 ? (mass ? 0x046Du : 0x02D6u) : mass ? 0x051Cu : 0x038Fu);
    if (q.n == 0) {
        return 0;
    }
    return pc98 ? pdos_space_shape98(p, q.a[3], (int16_t)(q.a[1] / 2), (int16_t)(q.a[2] / 2))
                : pdos_space_shape(p, q.a[3], (int16_t)q.a[1], (int16_t)q.a[2]);
}

/* ---- page 0 and the shadows -------------------------------------------------------------------------------------- */
/* [l, r) x [t, b) DOS pixels of src to the same place of dst (both clipped; OPT-GFX-PC98-06: either of k 2) */
static void copy_same(PdosSurf *dst, const PdosSurf *src, int32_t l, int32_t t, int32_t r, int32_t b)
{
    if (dst != src) {
        (void)pdos_surf_copy_units(dst, l, t, src, l, t, r, b);
    }
}

/* the window's shadow changed in [l, r) x [t, b): page 0 shows it (its client is the N canvas, 320 x 200) */
static void show(PdosShadow *w, int32_t l, int32_t t, int32_t r, int32_t b)
{
    if (!g.shown || w == NULL) {
        return;
    }
    copy_same(&pdos_mn()->page[0], pdos_shadow_surf(w), l, t, r, b);
    pdos_compose_note_n_drawn();
}

static PdosShadow *port_shadow(void)
{
    PdosShadow *s = g.bmp != 0u ? pdos_shadow_get(PDOS_SK_BITMAP, g.bmp, PDOS_RS_DOS, 0) : NULL;
    return (s != NULL && pdos_shadow_ctx(s) == (void *)&g_mark_port) ? s : NULL;
}

static int tile_made(uint16_t key)
{
    unsigned i;
    if (!g.tile_open) {
        return 0;
    }
    for (i = 0u; i < g.ntile_bmp; i++) {
        if (g.tile_bmp[i] == key) {
            return 1;
        }
    }
    return 0;
}

/* the spaceship port's bitmap as the core's port holds it now (g_spaceshipPort + 1Ah), 0 unreadable */
static uint16_t port_bitmap(void)
{
    int ok = 1;
    uint16_t h = rd16(at(VA_PORT, OF_PORT_BITMAP), &ok);
    return ok ? h : 0u;
}

/* extension D7l2: the index of an arrival port bitmap while the arrival runs, -1 none */
static int arrive_bitmap(uint16_t key)
{
    int i;
    for (i = 0; ga.on && i < (int)ga.nbmp; i++) {
        if (ga.bmp[i] == key) {
            return i;
        }
    }
    return -1;
}

static int own_claim(uint8_t kind, uint16_t key, int32_t dev_w, int32_t dev_h, int rule_set, PdosShadowRes *res,
                     void **sctx, void *ctx)
{
    int32_t w = pdos_shadow_logical_size(dev_w);
    int32_t h = pdos_shadow_logical_size(dev_h);
    (void)ctx;
    if (rule_set == PDOS_RS_DOS && kind == PDOS_SK_BITMAP && key != 0u && arrive_bitmap(key) >= 0) {
        return -1;                          /* extension D7l2: the arrival's port bitmaps (the picture, the caption
                                               strip, the palace port): no DOS counterpart, no shadow */
    }
    if (rule_set == PDOS_RS_DOS && kind == PDOS_SK_WINDOW && key != 0u && (key == ga.wnd || key == ga.pwnd)) {
        *sctx = &g_mark_awnd;               /* extension D7l2: the arrival's window or its palace window */
        res->res = PDOS_RES_LOGICAL;
        res->w = w < 1 ? 1 : w;
        res->h = h < 1 ? 1 : h;
        return 1;
    }
    if (rule_set != PDOS_RS_DOS || key == 0u || (g.wnd == 0u && g.bmp == 0u)) {
        return 0;
    }
    if (kind == PDOS_SK_WINDOW && key == g.wnd) {
        *sctx = &g_mark_wnd;
    } else if (kind == PDOS_SK_BITMAP && (key == g.bmp || (g.bmp == 0u && !tile_made(key) && key == port_bitmap()))) {
        g.bmp = key;                        /* the port's bitmap (a draw inside GR_PortOpen comes before its return) */
        *sctx = &g_mark_port;
    } else if (kind == PDOS_SK_BITMAP && tile_made(key)) {
        return -1;                          /* a bitmap of a part's DrawTile (its buffer or its image and mask): the
                                               DOS shape is drawn at the DrawTile's entry */
    } else {
        return 0;
    }
    res->res = PDOS_RES_LOGICAL;
    res->w = w < 1 ? 1 : w;
    res->h = h < 1 ? 1 : h;
    res->unit = (uint8_t)(p98() ? 2u : 1u);         /* OPT-GFX-PC98-06: the PC-98 program's pixels drawable */
    return 1;
}

/* DOS pixels of either surface (OPT-GFX-PC98-06: the shadows of k 2 on the PC-98 driver) */
static void fill(PdosSurf *s, int32_t l, int32_t t, int32_t r, int32_t b, uint8_t c)
{
    int32_t k = pdos_surf_unit(s);
    int32_t y;
    if (l < 0) {
        l = 0;
    }
    if (t < 0) {
        t = 0;
    }
    if (r > s->w / k) {
        r = s->w / k;
    }
    if (b > s->h / k) {
        b = s->h / k;
    }
    if (l >= r || t >= b) {
        return;
    }
    for (y = k * t; y < k * b; y++) {
        memset(s->px + (size_t)y * (size_t)s->stride + (size_t)(k * l), c, (size_t)(k * (r - l)));
    }
    pdos_surf_dirty(s, k * l, k * t, k * r, k * b);
}

static int own_draw(PdosShadow *s, const struct ObsDraw *d, void *ctx)
{
    void *mark = pdos_shadow_ctx(s);
    (void)ctx;
    if (mark == (void *)&g_mark_awnd) {
        g_d.arrive_absorbed++;              /* extension D7l2: the core's arrival (page 0 is DOS's) */
        return 1;
    }
    if (d->op == OBS_OP_SETPIXEL || (mark == (void *)&g_mark_port && g.tile_open)) {
        g_d.absorbed++;                     /* the core's stars (SetPortPixelIndex 1070:124E), a DrawTile's bits */
        return 1;
    }
    if (d->op == OBS_OP_FILLRECT && mark == (void *)&g_mark_port && g.erase) {
        g.erase = 0u;                       /* FillRect 1070:0EE7 over the Launch button's place: DOS keeps its label */
        g_d.erases++;
        return 1;
    }
    if (d->op == OBS_OP_FILLRECT) {
        /* the window's background and the port's clear: DOS's page is black (O18:0025..0038) */
        PresentRect r = pdos_shadow_map_rect(PDOS_RES_LOGICAL, d->rect.l, d->rect.t, d->rect.r, d->rect.b);
        fill(pdos_shadow_surf(s), r.l, r.t, r.r, r.b, 0u);
        if (mark == (void *)&g_mark_wnd) {
            show(s, r.l, r.t, r.r, r.b);
        }
        return 1;
    }
    return 0;                               /* anything else stays the engine's: unexplained (7.6) */
}

/* CopyPortToWindow (a SRCCOPY BitBlt): the port's shadow to the window's, pixel for pixel as the engine's copy maps it
 * (7.4), then to page 0; a copy into the port (a DrawTile's) is dropped */
static int own_copy(PdosShadow *dst, PdosShadow *src, const struct ObsDraw *d, void *ctx)
{
    PresentRect r;
    int32_t x, y, j, kd, ks;
    PdosSurf *ds;
    const PdosSurf *ss;
    (void)ctx;
    if (dst != NULL && pdos_shadow_ctx(dst) == (void *)&g_mark_awnd) {
        g_d.arrive_absorbed++;              /* extension D7l2: a copy to the arrival's windows */
        return 1;
    }
    if (dst != NULL && pdos_shadow_ctx(dst) == (void *)&g_mark_port) {
        g_d.absorbed++;                     /* a DrawTile's copy (its DOS shape drawn at the entry) */
        return 1;
    }
    if (dst == NULL || src == NULL || dst == src || pdos_shadow_ctx(dst) != (void *)&g_mark_wnd ||
        pdos_shadow_res(src) != PDOS_RES_LOGICAL || d->rop != ROP_SRCCOPY) {
        return 0;                           /* the engine's (or unexplained) */
    }
    ds = pdos_shadow_surf(dst);
    ss = pdos_shadow_surf(src);
    kd = pdos_surf_unit(ds);                         /* OPT-GFX-PC98-06: DOS pixels of either surface */
    ks = pdos_surf_unit(ss);
    r = pdos_shadow_map_rect(PDOS_RES_LOGICAL, d->rect.l, d->rect.t, d->rect.r, d->rect.b);
    if (r.l < 0) {
        r.l = 0;
    }
    if (r.t < 0) {
        r.t = 0;
    }
    if (r.r > ds->w / kd) {
        r.r = ds->w / kd;
    }
    if (r.b > ds->h / kd) {
        r.b = ds->h / kd;
    }
    for (y = r.t; y < r.b; y++) {
        int32_t dev_y = pdos_shadow_px_to_dev(PDOS_RES_LOGICAL, y) - d->rect.t;
        int32_t sy = pdos_shadow_dev_to_px(PDOS_RES_LOGICAL, d->sy + (dev_y < 0 ? 0 : dev_y));
        for (x = r.l; x < r.r; x++) {
            int32_t dev_x = pdos_shadow_px_to_dev(PDOS_RES_LOGICAL, x) - d->rect.l;
            int32_t sx = pdos_shadow_dev_to_px(PDOS_RES_LOGICAL, d->sx + (dev_x < 0 ? 0 : dev_x));
            if (sx < 0 || sy < 0 || sx >= ss->w / ks || sy >= ss->h / ks) {
                continue;
            }
            if (kd != ks) {
                pdos_surf_unit_put(ds, x, y, pdos_surf_unit_get(ss, sx, sy));
                continue;
            }
            for (j = 0; j < kd; j++) {                   /* the whole block: the PC-98's one-pixel lines and stars */
                memcpy(ds->px + (size_t)(kd * y + j) * (size_t)ds->stride + (size_t)(kd * x),
                       ss->px + (size_t)(ks * sy + j) * (size_t)ss->stride + (size_t)(ks * sx), (size_t)kd);
            }
        }
    }
    if (r.l < r.r && r.t < r.b) {
        pdos_surf_dirty(ds, kd * r.l, kd * r.t, kd * r.r, kd * r.b);
        show(dst, r.l, r.t, r.r, r.b);
    }
    g_d.copies++;
    return 1;
}

static const PdosShadowHooks g_hooks = {(uint8_t)PDOS_RSBIT(PDOS_RS_DOS), own_claim, own_draw, own_copy, NULL, NULL};

/* ---- the replay's place hook (pdos_replay.h; ruling 4: only where O18:0259 draws differently) -------------------- */
static int space_place(PdosReplaySite *st, PdosShadow *dst, void *ctx)
{
    (void)ctx;
    if (dst != NULL && pdos_shadow_ctx(dst) == (void *)&g_mark_awnd) {
        return 0;                           /* extension D7l2: the arrival's windows: page 0 is DOS's arrival */
    }
    if (g.wnd != 0u && dst != NULL && pdos_shadow_ctx(dst) == (void *)&g_mark_port) {
        switch (st->ra) {
        case RA_BAR:                        /* DOS's colour for the core's; the rest of both is the same */
        case RA_PANEL:
            st->a[4] = (int16_t)(p98() ? civ98(st->a[4]) : pdos_space_civ_colour(st->a[4]));
            return 1;
        case RA_LINE1:
        case RA_LINE2:
            if (p98()) {
                /* OPT-GFX-PC98-06: OVL18 0196's DrawLines, one PC-98 pixel wide */
                PdosPort pp = pdos_shadow_port(dst);
                uint8_t c = civ98(st->a[4]);
                line98(&pp, st->ra == RA_LINE2, c);
                g_d.lines98++;
                return 0;
            }
            st->a[4] = (int16_t)pdos_space_civ_colour(st->a[4]);
            return 1;
        case RA_FRAME:
            if (st->id == OBS_P_FrameRectDoubleDevice && g.frame_set) {
                const int cw = CORE_CELL > 0 ? CORE_CELL : 1;
                int col, row;
                PdosPort pp = pdos_shadow_port(dst);
                (void)pdos_space_cell(g.frame_dev[0], g.frame_dev[1], &col, &row);
                if (p98()) {
                    pdos_space_frame98(&pp, col, row, g.frame_dev[2] / cw, g.frame_dev[3] / cw);
                } else {
                    pdos_space_frame(&pp, col, row, g.frame_dev[2] / cw, g.frame_dev[3] / cw);
                }
                g.frame_set = 0u;
                g_d.frames++;
            }
            return 0;                       /* drawn here at DOS's grid, not the replay's frame */
        default:
            break;
        }
    }
    return g_prev_place != NULL ? g_prev_place(st, dst, g_prev_ctx) : 1;
}

/* ---- the slots' timeline ----------------------------------------------------------------------------------------- */
static int slots_prog(PdosTl *tl)
{
    DosCpu c;
    Run q;
    start(&c, &q);
    q.tl = tl;
    frm_w(D_VGA, pdos_mn()->vga != 0u);
    if (tl->pc == 0) {
        (void)go(&c, 0, 0x00D0u);
        if (!pdos_mn()->vga) {
            g_d.ega_slots++;                /* OPT-GFX-EGA-06: O18:0148 skips the starts, O18:0183 the stops */
        }
        tl->pc = 1;
        pdos_tl_hold(tl, "O18:0168");       /* the screen's life: the close wakes it */
        return 1;
    }
    (void)go(&c, 0, 0x0183u);
    return 0;
}

/* ---- the screen -------------------------------------------------------------------------------------------------- */
static int on_stack(uint16_t row)
{
    int i;
    for (i = 0; i < pdos_scene_depth(); i++) {
        const PdosSceneRow *r = pdos_scene_at(i);
        if (r != NULL && r->row == row) {
            return 1;
        }
    }
    return 0;
}

static void rows(int on)
{
    pdos_scene_set_ready(ROW_SCREEN, on);
    pdos_scene_set_ready(ROW_CHOSEN, on);
    pdos_scene_set_ready(ROW_PICTURE, on ? 1 : (int)g.ready25);
    if (on && on_stack(ROW_CITY)) {
        g.hold97 = (int8_t)pdos_scene_is_ready(ROW_CITY);
        pdos_scene_set_ready(ROW_CITY, 1);
        g_d.holds97++;
    } else if (!on && g.hold97 >= 0) {
        pdos_scene_set_ready(ROW_CITY, g.hold97);
        g.hold97 = -1;
    }
}

/* O18:0000: the DOCKER palette over the play palette, page 0 black, the slots; the N frame from here */
static void begin(uint64_t t_us)
{
    PdosMach *m = pdos_mn();
    PdosPort *p0 = pdos_mach_port(m, 0);
    const PdosPic *docker = g_q.pic(PDOS_F_DOCKER_PIC);
    DosCpu c;
    Run q;
    pdos_dac_copy_range(&m->dac, &pdos_ma()->dac, 0, 255);   /* PDOS_PAL_KEEP: the play palette in the DAC */
    if (!m->p98 && docker == NULL) {
        g_d.pic_missing++;
    }
    start(&c, &q);
    q.p = p0;
    q.m = m;
    q.pal = docker;
    (void)go(&c, m->p98 != 0u, m->p98 ? 0x0026u : 0x0025u);   /* the page black, the palette (EGA: none) */
    memset(g.star_drawn, 0, sizeof g.star_drawn);    /* O18:00BD: DGROUP:6866 = 0 */
    g.ready25 = (uint8_t)pdos_scene_is_ready(ROW_PICTURE);
    g.hold97 = -1;
    g.shown = 1u;
    rows(1);
    if (pdos_tl_running(&g_tl)) {
        pdos_tl_abandon(&g_tl, t_us);
    }
    pdos_tl_start(&g_tl, PDOS_SEQ_FX_FADE, t_us);    /* the slots' setup and start at the instant (M2) */
    pdos_compose_note_n_drawn();
    g_d.opens++;
    log_step("space", "O18:0000", on_stack(ROW_CHOSEN) ? (int32_t)ROW_CHOSEN : (int32_t)ROW_SCREEN, t_us);
}

static void end(uint64_t t_us)
{
    stars_stop(t_us);                                /* extension D7l2 */
    if (g.wnd == 0u && !g.shown) {
        memset(&g, 0, sizeof g);
        g.hold97 = -1;
        return;
    }
    if (pdos_tl_running(&g_tl)) {
        pdos_tl_run(&g_tl, t_us);
        pdos_tl_wake(&g_tl, t_us);                   /* O18:016D: the slots stopped */
    }
    if (g.shown) {
        /* O18:0250: R:0238:1B44 (decision 3: the fade-in only); OPT-GFX-PC98-06: OVL18 0150 sets the play palette at
           once (SetPalette(D:BEF6), 1358:1DBC) */
        int kind = p98() ? (int)PDOS_EXIT_NONE : (int)PDOS_EXIT_1B44;
        rows(0);
        pdos_fx_exit_set(kind);
        g_d.ends++;
        log_step("space_end", p98() ? "OVL18 0150" : "O18:016D", (int32_t)kind, t_us);
    }
    memset(&g, 0, sizeof g);
    g.hold97 = -1;
}

/* a part's or the mass shape's DrawTile on the port (1070:0559, 0711): DOS's G#32 at the entry */
static void tile(const ObsProbe *p)
{
    uint16_t h = (uint16_t)arg16(p, 0u);             /* DrawTile(hTile, port far, x, y, transparent) */
    uint32_t port = arg32(p, 1u);
    int16_t dx = arg16(p, 3u), dy = arg16(p, 4u);
    uint8_t t[2 * PDOS_SPACE_PARTS];
    int k, col, row;
    PdosShadow *s;
    PdosPort pp;
    if (port != VA_PORT || (s = port_shadow()) == NULL) {
        return;
    }
    g.tile_open = 1u;
    g.ntile_bmp = 0u;
    if (g_q.read(VA_PART_TILES, t, sizeof t) != sizeof t) {
        g_d.unread++;
        return;
    }
    for (k = 0; k < PDOS_SPACE_PARTS; k++) {
        if ((uint16_t)(t[2 * k] | (t[2 * k + 1] << 8)) == h) {
            break;
        }
    }
    if (k == PDOS_SPACE_PARTS) {
        g_d.tile_unknown++;
        return;
    }
    pp = pdos_shadow_port(s);
    if (p->ra == RA_MASS) {
        if (shape_at(&pp, 1, k, 0, 0)) {
            g_d.masses++;
        }
        return;
    }
    (void)pdos_space_cell(dx, dy, &col, &row);
    if (shape_at(&pp, 0, k, col, row)) {
        g_d.parts++;
    }
}

/* O18:0C49 on the core's stars, at the copy that shows them (CopyPortToWindow 1070:0DBD, 0E88) */
static void stars(void)
{
    int16_t sx[PDOS_SPACE_STARS], sy[PDOS_SPACE_STARS];
    uint8_t b[4 * PDOS_SPACE_STARS];
    PdosShadow *s = port_shadow();
    PdosPort pp;
    int i;
    if (s == NULL) {
        return;
    }
    if (g_q.read(VA_STAR_X, b, 2u * PDOS_SPACE_STARS) != 2u * PDOS_SPACE_STARS ||
        g_q.read(VA_STAR_Y, b + 2u * PDOS_SPACE_STARS, 2u * PDOS_SPACE_STARS) != 2u * PDOS_SPACE_STARS) {
        g_d.unread++;
        return;
    }
    for (i = 0; i < PDOS_SPACE_STARS; i++) {
        sx[i] = (int16_t)(b[2 * i] | (b[2 * i + 1] << 8));
        sy[i] = (int16_t)(b[2 * PDOS_SPACE_STARS + 2 * i] | (b[2 * PDOS_SPACE_STARS + 2 * i + 1] << 8));
    }
    pp = pdos_shadow_port(s);
    for (i = 0; i < PDOS_SPACE_STARS; i++) {   /* star by star, as O18:0CFF..0D44: its erase, then its point */
        int16_t x, y;
        if (g.star_drawn[i]) {
            star_put(&pp, g.star_x[i], g.star_y[i], 0u);     /* O18:0D08..0D22: the visible star put back to 0 */
            g.star_drawn[i] = 0u;
        }
        pdos_space_star_xy(sx[i], sy[i], &x, &y);
        g_sf.x[i] = (uint8_t)(x < 0 ? 0 : x > 0xFF ? 0xFF : x);   /* extension D7l2: DOS's bytes (DGROUP:683E, 6852) */
        g_sf.y[i] = (uint8_t)(y < 0 ? 0 : y > 0xFF ? 0xFF : y);
        g_sf.drawn[i] = 0u;
        if (x < 0 || y < 0 || x >= pdos_shadow_surf(s)->w / pdos_surf_unit(pdos_shadow_surf(s)) ||
            y >= pdos_shadow_surf(s)->h / pdos_surf_unit(pdos_shadow_surf(s))) {
            continue;
        }
        if (star_get(&pp, x, y) != 0u) {             /* O18:0C9C..0CA9: G#14 reads the pixel */
            g_d.stars_hidden++;
            continue;
        }
        star_put(&pp, x, y, pdos_space_star_colour(i));     /* O18:0CAB..0CC6 */
        g_sf.drawn[i] = 1u;
        g.star_drawn[i] = 1u;
        g.star_x[i] = x;
        g.star_y[i] = y;
        g_d.stars++;
    }
    g_d.star_frames++;
}

static void launch_label(uint64_t t_us)
{
    PdosShadow *s = port_shadow();
    PdosPort pp;
    if (s == NULL) {
        return;
    }
    pp = pdos_shadow_port(s);
    if (p98()) {
        pdos_space_launch_label98(&pp);              /* OPT-GFX-PC98-06: OVL18 0196 */
    } else {
        pdos_space_launch_label(&pp);
    }
    g_d.labels++;
    log_step("space_launch_label", "O18:0AA8", 0, t_us);
}

/* ---- extension D7l2: DOS's star motion where the core's stars stand (O18:0AF3..0B38) ----------------------------- */
static PdosShadow *wnd_shadow(void)
{
    PdosShadow *s = g.wnd != 0u ? pdos_shadow_find(PDOS_SK_WINDOW, g.wnd, PDOS_RS_DOS) : NULL;
    return (s != NULL && pdos_shadow_ctx(s) == (void *)&g_mark_wnd) ? s : NULL;
}

/* the port's shadow's DOS pixel (x, y) to the window's shadow and page 0 (OPT-GFX-PC98-06: its block of k 2, the
 * PC-98's star pixel with it) */
static void mirror_px(PdosShadow *ps, PdosShadow *ws, int32_t x, int32_t y)
{
    if (ws == NULL || x < 0 || y < 0) {
        return;
    }
    (void)pdos_surf_copy_units(pdos_shadow_surf(ws), x, y, pdos_shadow_surf(ps), x, y, x + 1, y + 1);
    show(ws, x, y, x + 1, y + 1);
}

/* one DOS star frame (O18:0AF9: O18:0C49) on the port's shadow, shown as a copy to the window would show it */
static void stars_move(void)
{
    PdosShadow *ps = port_shadow();
    PdosShadow *ws = wnd_shadow();
    uint8_t ox[PDOS_SPACE_STARS], oy[PDOS_SPACE_STARS];
    PdosPort pp;
    int i;
    if (ps == NULL || !g.shown) {
        return;
    }
    memcpy(ox, g_sf.x, sizeof ox);
    memcpy(oy, g_sf.y, sizeof oy);
    pp = pdos_shadow_port(ps);
    pdos_space_stars_step(&g_sf, &pp, &g_srand);
    for (i = 0; i < PDOS_SPACE_STARS; i++) {
        mirror_px(ps, ws, ox[i], oy[i]);
        mirror_px(ps, ws, g_sf.x[i], g_sf.y[i]);
        g.star_drawn[i] = g_sf.drawn[i];             /* the core's next star frame puts them back (stars()) */
        g.star_x[i] = g_sf.x[i];
        g.star_y[i] = g_sf.y[i];
    }
    g_d.star_moves++;
}

/* the loop's wait R:0182:0134 (O18:0B01..0B18), then O18:0C49 again (the core's star frame was the first) */
static int stars_prog(PdosTl *tl)
{
    if (tl->pc != 0u) {
        stars_move();
    }
    tl->pc = 1u;
    pdos_tl_wait_frames(tl, g_st_period, "O18:0B18");
    return 1;
}

static void stars_stop(uint64_t t_us)
{
    if (pdos_tl_running(&g_ts)) {
        pdos_tl_abandon(&g_ts, t_us);                /* its steps up to t_us first */
    }
}

/* at the showing's first copy (1070:0DBD): DOS's wait loop O18:0AF3..0B38 runs in a timed showing and in the wait for
 * a key alike; the core moves its stars only in the wait after the launch (1070:0E59..0E88) */
static void stars_start(uint64_t t_us)
{
    int ok = 1;
    uint16_t f;
    int launched;
    if (g.ticks == 0 || port_shadow() == NULL) {
        return;
    }
    f = rd16(VA_SHIP_FLAGS, &ok);
    if (!ok) {
        g_d.unread++;
        return;
    }
    launched = g.civ >= 0 && g.civ < 16 && (f & (1u << g.civ)) != 0u;   /* O18:0B01..0B0D: DGROUP:4CD8 */
    if (g.ticks < 0 && launched) {
        return;                                      /* the core's own frames (RA_COPY2) */
    }
    {
        DosCpu c;
        Run q;
        start(&c, &q);
        frm_fw(F_CIV, 0);
        frm_w(D_FLAGS, launched);
        (void)go(&c, 0, 0x0B01u);
        g_st_period = q.wait;
    }
    if (g_st_period <= 0) {
        return;                                      /* no DOS edition */
    }
    pdos_fx_rand(&g_srand, STAR_EFFECT, pdos_fx_start(STAR_EFFECT));   /* RV2-18: a probe step */
    pdos_tl_start(&g_ts, PDOS_SEQ_FX_FADE, t_us);
    log_step("space_stars", "O18:0AF3", g_st_period, t_us);
}

/* ---- OPT-GFX-PC98-06 (docs/pc98-graphics-record.md 4.18): the arrival on the PC-98 driver --------------------------
 * The PC-98 has no PLANET pictures and no SPACEST.PIC (its human arrival, OVL04 08D2, loads a file its disks lack):
 * DOS's EGA arrival runs on a machine of its own (320 x 200, the EGA driver, the root's palette map) and its shown page
 * is doubled onto page 0 with its 16 colours in the DAC's entries 0..15 (port choice: DOS's pictures where the PC-98
 * has none).  Another civilization's ship: the PC-98's normal palace on the N machine (OVL17:040C(0), 4.13), the
 * rest's captions over it there. */
static void am_open(void)
{
    int i;
    if (!g_am_on) {
        pdos_mach_init(&g_am);
        g_am_on = 1u;
    } else {
        pdos_mach_reset(&g_am);
    }
    for (i = 0; i < PDOS_PAGES; i++) {
        g_am.page[i].mach = &g_am;                   /* its own EGA driver (pdos_surf_ega) */
    }
    pdos_ega_mode(&g_am, 1);
    pdos_ega_root_map(&g_am);                        /* O2:020E's map and its DAC */
}

static void am_close(void)
{
    if (g_am_on) {
        pdos_mach_free(&g_am);
        g_am_on = 0u;
    }
}

/* the machine the arrival draws on now */
static PdosMach *arr_m(void)
{
    return pdos_mn()->p98 && g_am_on && !ga.palace98 ? &g_am : pdos_mn();
}

/* the EGA machine's shown page doubled onto page 0, its colours into the DAC's 0..15 */
static void am_show(void)
{
    PdosMach *n = pdos_mn();
    if (arr_m() != &g_am) {
        return;
    }
    (void)pdos_surf_copy_units(&n->page[0], 0, 0, &g_am.page[g_am.shown < PDOS_PAGES ? g_am.shown : 0], 0, 0,
                               PDOS_SCR_W, PDOS_SCR_H);
    pdos_dac_copy_range(&n->dac, &g_am.dac, 0, 15);
}

/* ---- extension D7l2: the arrival O2:0BD7 over ShowSpaceshipArrival 11D8:0000 (TC, TX) ---------------------------- */
/* GR_DialogOpen returned (11D8:0097): O2:0BD7..0ED5's set-up; the N frame from here */
static void arrive_begin(uint64_t t_us)
{
    PdosMach *m = pdos_mn();
    const PdosPic *p2 = g_q.pic(PDOS_F_PLANET2_PIC);
    pdos_dac_copy_range(&m->dac, &pdos_ma()->dac, 0, 255);   /* PDOS_PAL_KEEP: the play palette in the DAC */
    if (m->p98) {
        am_open();                                   /* OPT-GFX-PC98-06 */
    }
    if (!pdos_arrive_begin(&ga.a, arr_m(), g_q.pic(PDOS_F_PLANET1_PIC), p2) || p2 == NULL) {
        g_d.arrive_missing++;
    }
    am_show();
    ga.ready25 = (uint8_t)pdos_scene_is_ready(ROW_PICTURE);
    ga.ready104 = (uint8_t)pdos_scene_is_ready(ROW_VIEW);
    ga.ready130 = (uint8_t)pdos_scene_is_ready(ROW_ARRIVE);
    pdos_scene_set_ready(ROW_ARRIVE, 1);
    pdos_scene_set_ready(ROW_PICTURE, 1);
    ga.shown = 1u;
    pdos_compose_note_n_drawn();
    g_d.arrivals++;
    log_step("arrive", "O2:0BD7", ga.civ, t_us);
}

/* O2:0D52..0ECA: the KING.TXT section with the core's five token strings (g_textSubstParams, filled at 11D8:0125..0294
 * after the dialog opened, read at the first step), folded (B 10.4) */
static void arrive_text(void)
{
    char name[16];
    uint8_t raw[SUBST_LEN + 1u];
    char folded[PDOS_TOKENS][3u * SUBST_LEN + 1u];
    const char *vals[PDOS_TOKENS];
    const uint8_t *t = NULL;
    uint32_t len = 0u;
    uint32_t sl = 0u;
    const uint8_t *sn = g_q.str(ga.human ? PDOS_T_SPACE_SECTION : PDOS_T_SPACE2_SECTION, 0u, &sl);
    int i;
    ga.text = 1u;
    for (i = 0; i < PDOS_TOKENS; i++) {
        memset(raw, 0, sizeof raw);
        if (g_q.read(VA_SUBST + SUBST_LEN * (uint32_t)i, raw, SUBST_LEN) != SUBST_LEN) {
            g_d.unread++;
            raw[0] = 0u;
        }
        (void)pdos_fold(raw, strlen((const char *)raw), (uint8_t *)folded[i], sizeof folded[i]);
        vals[i] = folded[i];                         /* $US, $THEM, $BUCKS, $RPLC1, $RPLC2 */
    }
    if (sn != NULL && sl > 0u && sl < sizeof name) {
        memcpy(name, sn, sl);
        name[sl] = '\0';
        if (g_q.text(PDOS_F_KING_TXT, name, &t, &len) < 0) {
            t = NULL;
            len = 0u;
        }
    }
    if (t == NULL) {
        g_d.arrive_missing++;
    }
    pdos_arrive_text(&ga.a, t, len, vals);
}

/* the pan's columns before `col` (O2:10D7..10C8 each) */
static void pan_to(int32_t col)
{
    PdosMach *m = arr_m();
    uint32_t steps = ga.a.steps;
    uint32_t chunks = ga.a.chunks;
    if (col > PDOS_ARRIVE_COLS) {
        col = PDOS_ARRIVE_COLS;
    }
    while (ga.a.k < col) {
        if (!pdos_arrive_step(&ga.a, m)) {
            break;
        }
    }
    if (ga.a.steps != steps) {
        g_d.pan_steps += ga.a.steps - steps;
        g_d.chunks += ga.a.chunks - chunks;
        am_show();
        pdos_compose_note_n_drawn();
    }
}

/* TC: the core's step s (its copy at step_us) covers its share of DOS's columns, spread evenly over its ticks from the
 * copy and never past them */
static int32_t pan_target(uint64_t t_us)
{
    const int32_t n = ARR_STEPS > 0 ? ARR_STEPS : 1;   /* the Windows game's: 0 without the edition */
    const uint64_t len = ARR_STEP_US > 0u ? ARR_STEP_US : 1u;
    int32_t s, from, to, j;
    uint64_t dt;
    if (ga.steps == 0u || ARR_STEPS <= 0) {
        return 0;
    }
    s = (int32_t)(ga.steps > (uint32_t)n ? (uint32_t)n : ga.steps) - 1;
    from = PDOS_ARRIVE_COLS * s / n;
    to = PDOS_ARRIVE_COLS * (s + 1) / n;
    dt = t_us > ga.step_us ? t_us - ga.step_us : 0u;
    if (dt >= len) {
        return to;
    }
    j = (int32_t)(dt * (uint64_t)(to - from) / len) + 1;
    return from + (j < to - from ? j : to - from);
}

/* the core's step copy (11D8:0517): the previous step's columns completed, this step's begin */
static void arrive_step(uint64_t t_us)
{
    if (!ga.shown || ga.pan_done) {
        return;
    }
    if (!ga.text) {
        arrive_text();
    }
    if (ga.steps == 0u) {
        log_step("arrive_pan", "O2:10D7", 0, t_us);
    } else {
        pan_to(pan_target(UINT64_MAX));
    }
    ga.steps++;
    g_d.core_steps++;
    ga.step_us = t_us;
    pan_to(pan_target(t_us));
}

/* the first loop's end (SetGameCursor 11D8:0546): the pan's remaining columns, the rest (O2:119F..11DC) */
static void arrive_pan_end(uint64_t t_us)
{
    if (!ga.shown || ga.pan_done) {
        return;
    }
    if (!ga.text) {
        arrive_text();
    }
    pan_to(PDOS_ARRIVE_COLS);
    pdos_arrive_page0(&ga.a, arr_m());               /* O2:11AB..11B6: G#31(0), on EGA page 0 shown again */
    am_show();
    pdos_compose_note_n_drawn();
    pdos_arrive_rest(&ga.a);
    ga.pan_done = 1u;
    log_step("arrive_rest", "O2:119F", (int32_t)ga.a.steps, t_us);
}

/* DOS's key wait (O2:146C): no further chunk, the dot off */
static void arrive_wait(uint64_t t_us)
{
    if (ga.at_wait) {
        return;
    }
    ga.at_wait = 1u;
    if (ga.dot) {
        pdos_arrive_dot(arr_m(), 0);
        ga.dot = 0u;
        am_show();
        pdos_compose_note_n_drawn();
    }
    log_step("arrive_wait", "O2:146C", ga.chunk, t_us);
}

/* TC: the core's second-loop step n (PollMouseClick 11D8:07DB) shows the rest's chunk of its caption (O2:137E..142D),
 * the dot on for the first half of the caption's steps (O2:1418..1457); a chunk past the last is DOS's key wait */
static void rest_sync(uint64_t t_us)
{
    PdosMach *m = arr_m();
    const uint32_t each = ARR_CAPTION_POLLS > 0 ? ARR_CAPTION_POLLS : 1;   /* 0 without the Windows edition */
    uint32_t n, c;
    int on;
    if (!ga.pic || ga.polls == 0u || ARR_CAPTION_POLLS <= 0) {
        return;
    }
    n = ga.polls - 1u;
    c = n / each;
    while (!ga.at_wait && ga.chunk <= (int32_t)c) {
        uint32_t chunks = ga.a.chunks;
        if (!pdos_arrive_next(&ga.a)) {
            arrive_wait(t_us);
            break;
        }
        pdos_arrive_chunk(&ga.a, m);                 /* the band, the chunk, the dot on */
        ga.dot = 1u;
        g_d.chunks += ga.a.chunks - chunks;
        log_step("arrive_chunk", "O2:13BE", ga.chunk, t_us);
        ga.chunk++;
        am_show();
        pdos_compose_note_n_drawn();
    }
    on = !ga.at_wait && n % each < (uint32_t)ARR_DOT_POLLS;
    if (on != (int)ga.dot) {
        pdos_arrive_dot(m, on);                      /* O2:1418..142D on, O2:143C..1450 off */
        ga.dot = (uint8_t)on;
        am_show();
        pdos_compose_note_n_drawn();
    }
}

/* TX: the human's SPACEST (O2:11FF..134C) or the sad palace (O2:1356..1376), then the slots until the end */
static int arrive_prog(PdosTl *tl)
{
    static const char *const setup_dos[PDOS_ARRIVE_SLOTS] = {"O2:12B1", "O2:12C9", "O2:12E1", "O2:12F9", "O2:1311",
                                                             "O2:1329"};
    PdosMach *m = tl->m;
    int i;
    switch (tl->pc) {
    case 0u:
        if (ga.human) {
            if (!pdos_arrive_page1(arr_m(), g_q.pic(PDOS_F_SPACEST_PIC))) {   /* O2:11FF..120C: R:1FA1:0254 */
                g_d.arrive_missing++;
            }
            pdos_tl_step(tl, "arrive_spacest", "O2:11FF", 0);
            tl->pc = 1u;
            if (m->vga) {
                pdos_tl_fade(tl, &g_black, FADE_SPACEST, "O2:122B");
            } else {
                pdos_tl_wait_frames(tl, 0, "O2:121B");   /* OPT-GFX-EGA-06: DGROUP:D762 clear, no fade */
            }
        } else {
            ga.palace98 = m->p98;                    /* OPT-GFX-PC98-06: the PC-98's palace (OVL04 08D2: 040C(0)) */
            (void)pdos_palace_compose(m, &ga.pst, 1);                        /* O2:1356: O17:07EC(1) */
            pdos_tl_step(tl, "arrive_sad", "O2:1356", 1);
            tl->pc = 1u;
            if (pdos_palace_sad_fades(m->vga, ARR_DEBA)) {                   /* O17:0CA2..0CAE */
                pdos_tl_fade(tl, &g_black, FADE_SAD, "O17:0CB5");
            } else {
                pdos_tl_wait_frames(tl, 0, "O17:0CA2");
            }
        }
        pdos_tl_tail(tl);                            /* the core's end in the fade: the rest at once */
        return 1;
    case 1u:
        if (ga.human) {
            pdos_arrive_show(arr_m(), g_q.pic(PDOS_F_SPACEST_PIC));         /* O2:1233..128F */
            am_show();
        } else {
            pdos_palace_sad_finish(m);                                       /* O17:0CD4..0CE0 */
            pdos_arrive_copy1(m);                                            /* O2:1376 */
        }
        ga.pic = 1u;
        pdos_compose_note_n_drawn();
        pdos_tl_step(tl, "arrive_shown", ga.human ? "O2:1277" : "O2:1376", 0);
        if (ga.human && !m->vga) {
            g_d.ega_slots++;                         /* OPT-GFX-EGA-06: O2:1297 jumps to O2:137E, O2:1479 skips */
        }
        if (ga.human && m->vga) {                                            /* DGROUP:D762 set (O2:1297) */
            for (i = 0; i < PDOS_ARRIVE_SLOTS; i++) {
                const PdosArriveSlot *sl = &pdos_arrive_slots[i];
                (void)pdos_tl_cycle_setup(tl, sl->slot, sl->rate, sl->lo, sl->hi, setup_dos[i]);
            }
            for (i = 0; i < PDOS_ARRIVE_SLOTS; i++) {
                pdos_tl_cycle_start(tl, pdos_arrive_slots[i].slot, "O2:133B");   /* O2:1331..134C */
            }
        }
        rest_sync(tl->now_us);                       /* a chunk the core's second loop has reached already */
        tl->pc = 2u;
        pdos_tl_hold(tl, "O2:146C");                 /* to the end */
        return 1;
    default:
        if (ga.human && m->vga) {
            for (i = 0; i < PDOS_ARRIVE_SLOTS; i++) {
                pdos_tl_cycle_stop(tl, pdos_arrive_slots[i].slot, "O2:148A");   /* O2:1480..149B */
            }
        }
        return 0;
    }
}

/* the core's branch after the first loop: PlaySoundEffect(1) (11D8:05A8, the human's) or OpenPalaceView(1)
 * (11D8:06B6, another civilization's) */
static void arrive_trans(int human, uint64_t t_us)
{
    if (!ga.shown || ga.pic || pdos_tl_running(&g_ta)) {
        return;
    }
    arrive_pan_end(t_us);
    ga.human = (uint8_t)(human != 0);
    if (!human && !pdos_palace_read_state(&ga.pst)) {
        g_d.unread++;
        memset(&ga.pst, 0xFF, sizeof ga.pst);       /* nothing built */
    }
    pdos_tl_start(&g_ta, PDOS_SEQ_FX_FADE, t_us);
}

/* ShowSpaceshipArrival returned: the slots stopped (O2:1480..149B), page 0 black (O2:1500..1513), the rows back, the
 * exit kind R:0238:1B44 (the caller's R:0238:0792; decision 3: the fade-in only).  OPT-GFX-EGA-06: on EGA page 0
 * shown (the pan's G#31(0), when the core ended before it) and SPRITES.PIC back into page 3 first (O2:14C6) */
static void arrive_end(uint64_t t_us)
{
    if (ga.shown) {
        if (pdos_tl_running(&g_ta)) {
            pdos_tl_wake(&g_ta, t_us);
        }
        if (pdos_tl_running(&g_ta)) {
            pdos_tl_abandon(&g_ta, t_us);            /* still in its fade */
        }
        int kind = pdos_mn()->p98 ? (int)PDOS_EXIT_NONE : (int)PDOS_EXIT_1B44;
        if (!pdos_mn()->vga) {
            pdos_arrive_page0(&ga.a, arr_m());
        }
        if (pdos_mn()->p98) {
            /* OPT-GFX-PC98-06: OVL04 08D2's end: FillRect black, the play palette at once (1358:1DBC) */
            pdos_fill_rect(pdos_mach_port(pdos_mn(), 0), 0, 0, PDOS_SCR_W, PDOS_SCR_H, 0u);
            am_close();
        } else {
            pdos_arrive_clear(pdos_mn(), g_q.pic(PDOS_F_SPRITES_PIC));
        }
        pdos_compose_note_n_drawn();
        pdos_scene_set_ready(ROW_ARRIVE, ga.ready130);
        pdos_scene_set_ready(ROW_PICTURE, ga.ready25);
        pdos_scene_set_ready(ROW_VIEW, ga.ready104);
        pdos_fx_exit_set(kind);
        g_d.arrive_ends++;
        log_step("arrive_end", pdos_mn()->p98 ? "OVL04 08D2" : "R:0238:0792", (int32_t)kind, t_us);
    }
    am_close();
    memset(&ga, 0, sizeof ga);
}

static void run_tl(uint64_t t_us)
{
    if (pdos_tl_running(&g_ta)) {
        pdos_tl_run(&g_ta, t_us);
    }
    if (pdos_tl_running(&g_ts)) {
        pdos_tl_run(&g_ts, t_us);
    }
}

static void arrive_enter(const ObsProbe *p)
{
    int ok = 1;
    int16_t h;
    switch (p->id) {
    case OBS_P_ShowSpaceshipArrival:
        if (ga.on) {
            arrive_end(p->t_us);                     /* an arrival without its return: forget it */
        }
        memset(&ga, 0, sizeof ga);
        ga.on = 1u;
        ga.opening = 1u;
        ga.civ = arg16(p, 0u);                       /* (arrivingCiv) */
        h = (int16_t)rd16(VA_HUMAN, &ok);
        if (!ok) {
            g_d.unread++;
        }
        ga.human = (uint8_t)(!ok || h == ga.civ);    /* O2:0E5B..0E66 */
        break;
    case OBS_P_CopyPortToWindow:
        if (p->ra == RA_ARR_STEP) {
            arrive_step(p->t_us);
        }
        break;
    case OBS_P_SetGameCursor:
        if (p->ra == RA_ARR_PANEND) {
            arrive_pan_end(p->t_us);
        }
        break;
    case OBS_P_PlaySoundEffect:
        if (p->ra == RA_ARR_SOUND) {
            arrive_trans(1, p->t_us);
        }
        break;
    case OBS_P_OpenPalaceView:
        if (p->ra == RA_ARR_PALACE) {
            ga.pal_opening = 1u;
            if (ga.shown) {
                pdos_scene_set_ready(ROW_VIEW, 1);   /* the palace view's row over the arrival's */
                arrive_trans(0, p->t_us);
            }
        }
        break;
    case OBS_P_LoadPictureToPortBitmap:
    case OBS_P_GR_PortOpen:
        if (p->ra == RA_ARR_PIC1 || p->ra == RA_ARR_PIC2 || p->ra == RA_ARR_CAPPORT) {
            ga.mkport = 1u;                          /* its bitmap's creation follows */
        }
        break;
    case OBS_P_PollMouseClick:
        if (p->ra == RA_ARR_POLL && ga.shown) {
            ga.polls++;
            g_d.polls++;
            rest_sync(p->t_us);
        }
        break;
    case OBS_P_WaitForKeyOrClick:
        if (p->ra == RA_ARR_WAIT && ga.shown) {
            rest_sync(p->t_us);
            arrive_wait(p->t_us);
        }
        break;
    default:
        break;
    }
}

static void arrive_exit(const ObsProbe *p)
{
    switch (p->id) {
    case OBS_P_GR_DialogOpen:
        if (p->ra == RA_ARR_DLG && ga.opening) {
            ga.opening = 0u;
            if (ga.wnd != 0u) {
                arrive_begin(p->t_us);
            }
        }
        break;
    case OBS_P_OpenPalaceView:
        if (p->ra == RA_ARR_PALACE) {
            ga.pal_opening = 0u;
        }
        break;
    case OBS_P_LoadPictureToPortBitmap:
    case OBS_P_GR_PortOpen:
        if (p->ra == RA_ARR_PIC1 || p->ra == RA_ARR_PIC2 || p->ra == RA_ARR_CAPPORT) {
            ga.mkport = 0u;
        }
        break;
    case OBS_P_ShowSpaceshipArrival:
        arrive_end(p->t_us);
        break;
    default:
        break;
    }
}

void pdos_space_on_probe(const ObsProbe *p)
{
    run_tl(p->t_us);                                 /* extension D7l2: the TX timelines reach the probe's time */
    if (ga.on || p->id == OBS_P_ShowSpaceshipArrival) {
        if (p->phase == OBS_ENTER) {
            arrive_enter(p);
        } else if (p->phase == OBS_EXIT) {
            arrive_exit(p);
        }
    }
    if (p->phase == OBS_ENTER && p->id != OBS_P_CompositeTileToBuffer) {
        /* MODERN-02b's probe of CompositeTileToBuffer lies inside the DrawTile (DrawTileImpl 11A8:1333, 104A): not
           its end */
        g.tile_open = 0u;                            /* a DrawTile's events end at the next probe */
        g.ntile_bmp = 0u;
        switch (p->id) {
        case OBS_P_OpenSpaceshipScreen:
            if (g.wnd != 0u) {
                end(p->t_us);                        /* a screen without its end (a lost window): forget it */
            }
            g.opening = 1u;
            break;
        case OBS_P_EvaluateAndShowSpaceship:
            stars_stop(p->t_us);                     /* extension D7l2 */
            g.civ = arg16(p, 0u);           /* (civ, displayTicks, allowLaunch) */
            g.ticks = arg16(p, 1u);
            g.loop = 0u;
            g.erase = 0u;
            break;
        case OBS_P_LaunchSpaceship:
            g.loop = 0u;                    /* the launch (its boxes are R boxes) */
            stars_stop(p->t_us);                     /* extension D7l2 */
            break;
        case OBS_P_DrawTile:
            if (g.shown && (p->ra == RA_PART || p->ra == RA_MASS)) {
                tile(p);
            }
            break;
        case OBS_P_FrameRectDoubleDevice:
            if (g.shown && p->ra == RA_FRAME) {
                int i;
                for (i = 0; i < 4; i++) {
                    g.frame_dev[i] = arg16(p, (unsigned)i);
                }
                g.frame_set = 1u;
            }
            break;
        case OBS_P_CopyPortToWindow:
            if (g.shown && (p->ra == RA_COPY1 || p->ra == RA_COPY2)) {
                stars_stop(p->t_us);                 /* extension D7l2: the core's star frame ends DOS's motion */
                stars();
            }
            if (g.shown && p->ra == RA_COPY1 && g.ticks < 0) {
                g.loop = 1u;                /* the wait follows (1070:0E0E..0E59; O18:0AF3..0B4C) */
            }
            if (g.shown && p->ra == RA_COPY1) {
                stars_start(p->t_us);                /* extension D7l2 */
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
    switch (p->id) {
    case OBS_P_EvaluateAndShowSpaceship:
        g.loop = 0u;
        stars_stop(p->t_us);                         /* extension D7l2 */
        break;
    case OBS_P_GR_DialogOpen:
        if (p->ra == RA_OPEN_DLG && g.opening) {
            g.opening = 0u;
            if (g.wnd != 0u) {
                begin(p->t_us);
            }
        }
        break;
    case OBS_P_GR_PortOpen:
        if (p->ra == RA_OPEN_PORT && g.wnd != 0u) {
            g.bmp = port_bitmap();
            if (g.bmp == 0u) {
                g_d.unread++;
            }
        }
        break;
    default:
        break;
    }
}

void pdos_space_on_event(const ObsEvent *e)
{
    /* ---- extension D7l2: the arrival's port bitmaps and windows ---- */
    if (ga.on && e->type == OBS_BITMAP && e->u.bmp.hbmp != 0u) {
        int i = arrive_bitmap(e->u.bmp.hbmp);
        if (e->u.bmp.op == OBS_BMP_CREATE && i < 0 && (ga.mkport || ga.pal_opening) && ga.nbmp < ARR_BITMAPS) {
            ga.bmp[ga.nbmp++] = e->u.bmp.hbmp;
            g_d.arrive_bitmaps++;
        } else if (e->u.bmp.op == OBS_BMP_DELETE && i >= 0) {
            ga.bmp[i] = ga.bmp[--ga.nbmp];          /* deleted (GR_PortClose 11D8:059C, 069E, 084F) */
        }
    }
    if (ga.on && e->hwnd != 0u) {
        if (e->type == OBS_DLG_CREATE && e->u.create.tmpl == 148u && ga.opening) {
            ga.wnd = e->hwnd;                        /* the arrival's window (GR_DialogOpen(0x94, ...) 11D8:0092) */
        } else if (e->type == OBS_DLG_CREATE && e->u.create.tmpl == 148u && ga.pal_opening) {
            ga.pwnd = e->hwnd;                       /* the palace window of OpenPalaceView(1) */
        } else if (e->type == OBS_WND_CREATE || e->type == OBS_WND_DESTROY) {
            if (e->hwnd == ga.wnd) {
                ga.wnd = 0u;                         /* GR_DialogClose 11D8:06AC or 085D, or a recycled handle */
            }
            if (e->hwnd == ga.pwnd) {
                ga.pwnd = 0u;
            }
        }
    }
    switch (e->type) {
    case OBS_DLG_CREATE:
        if (g.opening && e->hwnd != 0u && e->u.create.tmpl == 148u) {
            g.wnd = e->hwnd;                         /* the spaceship window (GR_DialogOpen(0x94, ...)) */
        }
        break;
    case OBS_WND_CREATE:
        if (e->hwnd != 0u && e->hwnd == g.wnd) {
            end(e->t_us);                            /* a recycled handle: the spaceship window is gone */
        } else if (g.shown && e->hwnd != 0u && e->u.create.parent == g.wnd && e->u.create.id == LAUNCH_ID) {
            g.button = e->hwnd;                      /* the Launch button (CreateWindow 1070:0D6F) */
            launch_label(e->t_us);
        }
        break;
    case OBS_BITMAP:
        if (g.tile_open && e->u.bmp.op == OBS_BMP_CREATE && g.ntile_bmp < 4u) {
            g.tile_bmp[g.ntile_bmp++] = e->u.bmp.hbmp;   /* made by a part's DrawTile */
        }
        break;
    case OBS_WND_DESTROY:
        if (e->hwnd != 0u && e->hwnd == g.button) {
            g.button = 0u;                           /* DestroyButtonWindow 1070:0E9B: its erase follows */
            g.erase = g.shown;
        } else if (e->hwnd != 0u && e->hwnd == g.wnd) {
            end(e->t_us);                            /* CloseSpaceshipScreen's GR_DialogClose: O18:016D */
        }
        break;
    default:
        break;
    }
}

void pdos_space_advance(uint64_t t_us)
{
    if (pdos_tl_running(&g_tl)) {
        pdos_tl_run(&g_tl, t_us);
    }
    run_tl(t_us);                                    /* extension D7l2: the motion, the arrival's transition */
    if (ga.shown && ga.steps > 0u && !ga.pan_done) {
        pan_to(pan_target(t_us));                    /* the pan between the core's steps (TC) */
    }
}

int pdos_space_shown(void)
{
    return g.shown;
}

uint16_t pdos_space_wnd(void)
{
    return g.shown ? g.wnd : 0u;
}

int pdos_space_waiting(void)
{
    return g.shown && g.loop;
}

uint16_t pdos_space_launch_wnd(void)
{
    return g.shown && g.loop ? g.button : 0u;
}

int pdos_space_words98(void)
{
    return g.shown && p98() ? (int)PDOS_P98W_SPACE : 0;   /* OPT-GFX-PC98-06: OVL18 0F40's [7BE2] 13 */
}

/* ---- extension D7l2 ---- */
int pdos_space_arrive_shown(void)
{
    return ga.shown;
}

uint16_t pdos_space_arrive_wnd(void)
{
    return ga.shown ? (ga.pwnd != 0u ? ga.pwnd : ga.wnd) : 0u;
}

int pdos_space_pointer_hidden(void)
{
    return ga.shown;                                 /* R:0238:073B .. the end: never shown in between */
}

/* O18:0B6C..0B89: 1 when the press or the key asks for the launch */
static int launches(int button, int x, int y, int key)
{
    DosCpu c;
    Run q;
    start(&c, &q);
    frm_w(D_BUTTON, button);
    frm_w(D_MOUSE_X, x);
    frm_w(D_MOUSE_Y, y);
    frm_fw(F_KEY, key);
    return go(&c, 0, 0x0B6Cu) && c.ip == 0x0B89u;
}

static int fit(int32_t v)
{
    return v < INT16_MIN ? INT16_MIN : v > INT16_MAX ? INT16_MAX : (int)v;
}

int pdos_space_launch_hit(int32_t x, int32_t y)
{
    return launches(1, fit(x), fit(y), 0);
}

int pdos_space_launch_key(int ch)
{
    return launches(0, 0, 0, fit(ch));
}

void pdos_space_set_log(void (*fn)(void *ctx, const struct PdosLogStep *s), void *ctx)
{
    g_log = fn;
    g_log_ctx = ctx;
    pdos_tl_set_log(&g_tl, fn, ctx);
    pdos_tl_set_log(&g_ta, fn, ctx);                 /* extension D7l2 (the motion's steps are not logged) */
}

void pdos_space_reset(void)
{
    PdosReplayPlaceFn prev;
    void *prev_ctx = NULL;
    if (g_q.read == NULL) {
        pdos_space_set_query(NULL);
    }
    memset(&g, 0, sizeof g);
    g.hold97 = -1;
    memset(&g_d, 0, sizeof g_d);
    pdos_tl_session_init(&g_ses);
    g_ses.fade_measured = 1u;                        /* M4: in play the session's first fade is long past */
    pdos_tl_bind(&g_tl, slots_prog, pdos_mn(), &g_ses, NULL);
    pdos_tl_set_log(&g_tl, g_log, g_log_ctx);
    memset(&ga, 0, sizeof ga);                       /* extension D7l2 */
    am_close();                                      /* OPT-GFX-PC98-06 */
    memset(&g_sf, 0, sizeof g_sf);
    g_st_period = 0;
    pdos_tl_bind(&g_ta, arrive_prog, pdos_mn(), &g_ses, NULL);
    pdos_tl_set_log(&g_ta, g_log, g_log_ctx);
    pdos_tl_bind(&g_ts, stars_prog, pdos_mn(), &g_ses, NULL);
    (void)pdos_shadow_hooks("space", &g_hooks, NULL);
    (void)pdos_prov_rule(PDOS_PROV_T18_PIC, PDOS_PROV_T18_PIC, pdos_prov_t18);
    prev = pdos_replay_place(&prev_ctx);
    if (prev != space_place) {                       /* chained to the hook registered before (the report's) */
        g_prev_place = prev;
        g_prev_ctx = prev_ctx;
    }
    pdos_replay_set_place(space_place, NULL);
}

const PdosSpaceDiag *pdos_space_diag(void)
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

const char *pdos_space_diag_line(void)
{
    size_t pos;
    memcpy(g_line, "space", 6u);
    pos = 5u;
    pos = line_field(pos, "opens", g_d.opens);
    pos = line_field(pos, "ends", g_d.ends);
    pos = line_field(pos, "parts", g_d.parts);
    pos = line_field(pos, "masses", g_d.masses);
    pos = line_field(pos, "frames", g_d.frames);
    pos = line_field(pos, "tile_unknown", g_d.tile_unknown);
    pos = line_field(pos, "labels", g_d.labels);
    pos = line_field(pos, "erases", g_d.erases);
    pos = line_field(pos, "star_frames", g_d.star_frames);
    pos = line_field(pos, "stars", g_d.stars);
    pos = line_field(pos, "stars_hidden", g_d.stars_hidden);
    pos = line_field(pos, "copies", g_d.copies);
    pos = line_field(pos, "holds97", g_d.holds97);
    pos = line_field(pos, "absorbed", g_d.absorbed);
    pos = line_field(pos, "pic_missing", g_d.pic_missing);
    pos = line_field(pos, "unread", g_d.unread);
    pos = line_field(pos, "star_moves", g_d.star_moves);         /* extension D7l2 */
    pos = line_field(pos, "arrivals", g_d.arrivals);
    pos = line_field(pos, "arrive_ends", g_d.arrive_ends);
    pos = line_field(pos, "pan_steps", g_d.pan_steps);
    pos = line_field(pos, "core_steps", g_d.core_steps);
    pos = line_field(pos, "chunks", g_d.chunks);
    pos = line_field(pos, "polls", g_d.polls);
    pos = line_field(pos, "arrive_absorbed", g_d.arrive_absorbed);
    pos = line_field(pos, "arrive_missing", g_d.arrive_missing);
    pos = line_field(pos, "arrive_bitmaps", g_d.arrive_bitmaps);
    pos = line_field(pos, "ega_slots", g_d.ega_slots);
    (void)line_field(pos, "lines98", g_d.lines98);
    return g_line;
}
