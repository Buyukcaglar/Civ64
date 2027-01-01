/*
 * pdos_aplay.c - the class A elements of the play screen: the small map and the Status window with its unit panel
 * (extension D6e; pdos_aplay.h; design docs/verify/ext-d1-draft-B.md 12.1..12.4, 5.5 item 2).
 *
 * The macros (owner "aplay", DROP, the DOS rule set) bracket the core's drawing of the small map and the Status
 * window; their leaves draw nothing: each element is drawn whole from this module's model at the exit of the
 * function that changed it (pdos_aplay_on_probe, called by the profile at 2.1's exit step 3, after the engine's
 * leaves), into a surface of this module that the A canvas composes at the window's client (pdos_aplay_present).
 * No shadow is claimed: the core's drawing to the two windows has no DOS shadow to reach, so nothing is counted
 * unexplained, and the logical replay's kind 1 finds no status shadow (its no_shadow counter, ext-D6e-record.md
 * "Deviations").
 *
 * Extension DBL (pdos_ublink.h; docs/ext-DBL-record.md): the blink's small-map pixel and "End of Turn" follow the DOS
 * game's own clock (R:0866:0AD6: 10 frames a phase) from BlinkActiveUnitUntilInput's entry to its end, instead of the
 * core's TickCount() % 60 drawing, which they ignore; the map's square follows the same clock (pmap_dos.c).
 *
 * Extension D7n (row 110, BRIEF-d7 decision 11; pdos_aplay.h): the nuclear explosion's element (NUKE1.PIC's cells at
 * 2x over the map window at the core's frames, pace and position, NUKE1's palette on the play palette for the scene,
 * then R:0238:1BEB's return); two DROP macros keep the core's frames out of the DOS map shadows.
 *
 * P0: every read goes through the query (w16q_* under the observer), only this module's memory and the A
 * machine's DAC (the play palette's return) are written, no random number is drawn.  Portable C (DESIGN.md 1).
 */
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "host.h"                          /* PERF-68: host_alloc (the blink's copy of the column) */
#include "observe.h"
#include "pdos_aplay.h"
#include "pdos_assets.h"
#include "pdos_charmap.h"
#include "pdos_common.h"
#include "pdos_compose.h"
#include "pdos_draw.h"
#include "pdos_ega.h"                    /* OPT-GFX-EGA-04 */
#include "pdos_fx.h"                     /* extension D7a: the return's fade-in */
#include "pdos_glyph.h"
#include "pdos_pal.h"
#include "pdos_prov.h"
#include "pdos_registry.h"
#include "pdos_reskin.h"                  /* extension D6fS-a: the windows and popups the DOS graphics hide */
#include "pdos_shadow.h"
#include "pdos_shapes.h"
#include "pdos_shapes98.h"                /* OPT-GFX-PC98-05 */
#include "pdos_p98.h"                      /* OPT-GFX-PC98-06: NUKE1.SPC */
#include "pdos_p98st.h"
#include "pdos_ublink.h"                   /* extension DBL */
#include "pdos_ui.h"
#include "w16_obs.h"

#include "../../recomp/editions/pdos_rc.h"

/* the core's globals (claude/src; core/gen/civ_layout.h) */
#define VA_WORLD_MAP_PORT 0x12B0001Cu      /* g_worldMapWindowPort: +0 hwnd */
#define VA_STATUS_PORT 0x12B00034u         /* g_statusWindowPort: +0 hwnd */
#define VA_SM_DATA 0x142048FAu             /* g_hWorldMapWindowData: the block's +0x2C visible (1210:0A00) */
#define VA_SM_FRAME 0x1420B3CCu            /* g_smMapViewFrame (RECT, 1210:1079) */
#define VA_SM_SCALE 0x14100000u            /* g_smMapScale */
#define VA_VIEW_TOP 0x1330400Eu            /* g_mapViewTop */
#define VA_VIEW_LEFT 0x13304010u           /* g_mapViewLeft */
#define VA_VISIBILITY 0x13E8000Au          /* g_tileVisibility[80 * 50], x * 50 + y */
#define VA_VIEWER_MASK 0x140800CCu         /* g_mapViewerCivMask */
#define VA_SCREEN_BUFFER 0x1420B394u       /* g_lpScreenBuffer (far pointer): the map at (x, y) */
#define VA_TERRAIN_BY_COLOR 0x12D80000u    /* g_terrainByMapColor[256] (int) */
#define VA_CITIES 0x142054FCu              /* g_cities[128], 28 bytes */
#define VA_UNITS 0x142062FCu               /* g_units[8][128], 12 bytes */
#define VA_UNIT_TYPES 0x14201A38u          /* g_unitTypes[28], 22 bytes: +2 domain */
#define VA_HUMAN 0x12D84300u               /* g_humanPlayer */
#define VA_PEACE 0x12D838F0u               /* g_peaceTurns */
#define VA_GOVERNMENT 0x12D83B8Au          /* g_government[8] (int) */
#define VA_KNOWN_ADV 0x12D83F0Eu           /* g_civKnownAdvances[8][5] (words) */
#define VA_EGA_TO_SYS 0x12D845BEu          /* g_egaToSystemColor[16] */
#define VA_STATUS_BACK_BMP 0x12D8459Au     /* g_statusBackPort (12D8:4580) +0x1A: its graf's hBitmap */
#define WS_MINIMIZE_BIT 0x20000000u

#define TERRAIN_OCEAN 10                   /* GetTerrainType's ocean (1210:0BBA) */
#define ADVANCE_MODERN 0x14                /* GetCourtStyle 1160:34C1; R:0238:1C32 */
#define UNIT_END_OF_TURN 0x80              /* DrawUnitInfoPanel 11F0:476D; R:0403:4084 */
/* ---- extension DBL: BlinkActiveUnitUntilInput 11C0:0EC2's calls (their return addresses) ---- */
#define RA_BLINK_HIDE_PLOT 0x11C01014u     /* PlotSmMapSquare in EGA 15 (11C0:100F): the core's hide */
#define RA_BLINK_SHOW_PLOT 0x11C01145u     /* PlotSmMapSquare in EGA 1 or 6 (11C0:1140): the core's show */
#define RA_BLINK_END_UNIT 0x11C011DFu      /* DrawUnit after the input (11C0:11DA): the core's loop has ended */
/* ---- extension D7n: AnimateNuclearExplosion 11B8:0C3D and DOS O22:0967 (SCENES-PLAY 7.5) ---- */
#define VA_MAP_WINDOW_PORT 0x12B00004u     /* g_mapWindowPort: +0 hwnd (the map window, Wn) */
#define VA_SCRATCH_BITMAP 0x12D844BEu      /* g_offscreenPort (12D8:44A4) +0x1A: its graf's hBitmap (S) */
#define RA_NUKE_TILE 0x11B80E78u           /* DrawTile(frame, &g_offscreenPort, 0, 0, 0), 11B8:0E73 */
#define RA_NUKE_COPY 0x11B80E96u           /* CopyPortToWindow(&g_offscreenPort, &g_mapWindowPort, (0, 0, 88, 88),
                                              the frame's rectangle), 11B8:0E91 */
/* ---- end of extension D7n ---- */

/* ---- what the programs of the builder's DOS and PC-98 editions say (recomp/editions16.py) ---- */
#ifdef CIV_NO_DOS
static int rc_play(DosCpu *c)
{
    (void)c;
    return DOSC_LOST;
}
static int rc_icon(DosCpu *c)
{
    (void)c;
    return DOSC_LOST;
}
static int rc_nuke(DosCpu *c)
{
    (void)c;
    return DOSC_LOST;
}
static const uint8_t g_text[1] = {0u}, g_back[1] = {0u};
#endif
#ifdef CIV_NO_PC98
static int rc_play98(DosCpu *c)
{
    (void)c;
    return DOSC_LOST;
}
static int rc_icon98(DosCpu *c)
{
    (void)c;
    return DOSC_LOST;
}
static int rc_nuke98(DosCpu *c)
{
    (void)c;
    return DOSC_LOST;
}
static const uint8_t g_words98[1] = {0u}, g_text98[1] = {0u};
#endif
/*@RECOMP*/

#define COL_W PANEL_W                      /* the DOS column (Choice B18): the status panel, then the unit panel */
#define COL_DY PANEL_Y                     /* a DOS y inside the column is y - COL_DY */
#define UNIT_TOP (UNIT_Y - PANEL_Y)        /* the unit panel's top inside the column */
#define COL_MIN_H 40
#define DOS_EOT_A ((uint8_t)EOT_A)         /* "End of Turn" in phase A and phase B */
#define DOS_EOT_B 0u
#define DOS_SM_A ((uint8_t)SM_BLINK)       /* the small-map pixel in phase A */


/* ---- the queries ------------------------------------------------------------------------------------ */
#if CIV_OBSERVER
static uint32_t def_read(uint32_t vptr, void *dst, uint32_t n)
{
    return w16q_read((vptr_t)vptr, dst, n);
}

/* the client, its visible region and what is drawn over the windows (an open menu's popups, the move or size
 * outline: draft D 6.2, B 6.2; the map element's rule, pmap_check.c pmap_screen_exclusions).  Extension D6fS-a: the
 * A canvas's region (the map element's, pmap_check.c pmap_screen_exclusions_a): the windows the DOS graphics hide
 * (pdos_reskin_hidden_wnds) and every popup left in, the popups not hidden (the system menu's, frame and shadow:
 * pdos_reskin_popups_shown) excluded */
static int def_wnd(uint16_t hwnd, PdosAplayWnd *o)
{
    static W16qWnd w;
    static W16qRgn rgn;
    uint16_t skip[PDOS_R_COVERS];
    int nskip;
    W16Rect band;
    int bw = 0;
    int32_t cx = 0;
    int32_t cy = 0;
    int i;
    memset(o, 0, sizeof *o);
    if (hwnd == 0u || w16q_wnd(hwnd, &w) != 1) {
        return 0;
    }
    o->shown = w.shown;
    o->iconic = (uint8_t)((w.style & WS_MINIMIZE_BIT) != 0u);
    o->cx = w.cr.l;
    o->cy = w.cr.t;
    o->cw = w.cr.r - w.cr.l;
    o->ch = w.cr.b - w.cr.t;
    nskip = pdos_reskin_hidden_wnds(skip, PDOS_R_COVERS);
    if (w16q_wnd_client_vis_skip(hwnd, skip, nskip, &cx, &cy, &rgn) == 0) {
        o->nvis = rgn.n > PDOS_CLIP_MAX ? -1 : rgn.n;
        for (i = 0; i < rgn.n && i < PDOS_CLIP_MAX; i++) {
            o->vis[i].l = rgn.r[i].l;
            o->vis[i].t = rgn.r[i].t;
            o->vis[i].r = rgn.r[i].r;
            o->vis[i].b = rgn.r[i].b;
        }
    }
    o->nexcl = pdos_reskin_popups_shown(o->excl, PDOS_EXCL_MAX);
    if (w16q_sys_track(&band, &bw) && o->nexcl + 4 <= PDOS_EXCL_MAX) {
        PresentRect *x = &o->excl[o->nexcl];
        x[0].l = band.l;                   /* top, bottom, left, right strips */
        x[0].t = band.t;
        x[0].r = band.r;
        x[0].b = band.t + bw;
        x[1].l = band.l;
        x[1].t = band.b - bw;
        x[1].r = band.r;
        x[1].b = band.b;
        x[2].l = band.l;
        x[2].t = band.t;
        x[2].r = band.l + bw;
        x[2].b = band.b;
        x[3].l = band.r - bw;
        x[3].t = band.t;
        x[3].r = band.r;
        x[3].b = band.b;
        o->nexcl += 4;
    }
    return 1;
}

static int def_block(uint16_t h, uint32_t *base, uint32_t *size)
{
    vptr_t b = 0u;
    uint32_t s = 0u;
    if (h == 0u || !w16q_block(h, &b, &s)) {
        return 0;
    }
    *base = (uint32_t)b;
    *size = s;
    return 1;
}

/* extension DBL: the core's loop held by a modal loop of the host: a menu tracked, a window moved or sized */
static int def_modal(void)
{
    W16qMenu mn;
    W16Rect band;
    int bw = 0;
    return w16q_menu_state(&mn) == 1 || w16q_sys_track(&band, &bw) != 0;
}
#else
static uint32_t def_read(uint32_t vptr, void *dst, uint32_t n)
{
    (void)vptr;
    (void)dst;
    (void)n;
    return 0u;
}

static int def_wnd(uint16_t hwnd, PdosAplayWnd *o)
{
    (void)hwnd;
    memset(o, 0, sizeof *o);
    return 0;
}

static int def_block(uint16_t h, uint32_t *base, uint32_t *size)
{
    (void)h;
    (void)base;
    (void)size;
    return 0;
}

static int def_modal(void)
{
    return 0;
}
#endif

static const uint8_t *def_word(int table, uint32_t i, uint32_t *len)
{
    return pdos_assets_status() == PDOS_OK ? pdos_table_str(table, i, len) : NULL;
}

static uint16_t def_u16(int table, uint32_t i)
{
    return pdos_assets_status() == PDOS_OK ? pdos_table_u16(table, i) : 0u;
}

static const PdosPic *def_pic(int file)
{
    return pdos_assets_status() == PDOS_OK ? pdos_pic(file) : NULL;
}

static PdosAplayQ g_q;
/* the DOS words and pictures (tests inject their own: no DOS byte in a test) */
static const uint8_t *(*g_word)(int table, uint32_t i, uint32_t *len) = def_word;
static const PdosPic *(*g_pic)(int file) = def_pic;
static uint16_t (*g_u16)(int table, uint32_t i) = def_u16;

void pdos_aplay_set_query(const PdosAplayQ *q)
{
    g_q.read = def_read;
    g_q.wnd = def_wnd;
    g_q.block = def_block;
    g_q.modal = def_modal;                 /* extension DBL */
    if (q != NULL) {
        if (q->read != NULL) {
            g_q.read = q->read;
        }
        if (q->wnd != NULL) {
            g_q.wnd = q->wnd;
        }
        if (q->block != NULL) {
            g_q.block = q->block;
        }
        if (q->modal != NULL) {
            g_q.modal = q->modal;
        }
    }
}

/* test seams of the DOS words and pictures (pdos_aplay.c only; declared by the test) */
void pdos_aplay_test_assets(const uint8_t *(*word)(int table, uint32_t i, uint32_t *len),
                            const PdosPic *(*pic)(int file), uint16_t (*u16)(int table, uint32_t i));
void pdos_aplay_test_assets(const uint8_t *(*word)(int table, uint32_t i, uint32_t *len),
                            const PdosPic *(*pic)(int file), uint16_t (*u16)(int table, uint32_t i))
{
    g_word = word != NULL ? word : def_word;
    g_pic = pic != NULL ? pic : def_pic;
    g_u16 = u16 != NULL ? u16 : def_u16;
}

/* ---- state -------------------------------------------------------------------------------------------- */
static PdosAplayDiag g_d;
static PdosAplaySm g_sm;
static PdosAplayStatus g_st;
static PdosAplayUnit g_un;
static PdosAplayStatus g_pst;              /* captured inside DrawStatusCivPanels */
static PdosAplayUnit g_pun;                /* captured inside DrawUnitInfoPanel */
static int g_open_st, g_open_un, g_open_pal, g_open_rsw;
static int16_t g_pal_x;                    /* DrawMiniPalace's x */
static uint16_t g_bmp;                     /* the Status back port's bitmap when the panel function began */
static struct {
    int set;
    int16_t x, y;
    uint8_t colour;
    uint32_t ra;                           /* the call site: 11C0:1276 plots a city's square */
} g_plot;
static struct {
    int on;
    int32_t l, t, r, b;
} g_zoom;                                  /* extension MZW: the map side's zoom area (pdos_aplay_set_zoom_area) */
static PdosSurf g_sms;                     /* the small map's client: device pixels, DOS colours */
static PdosSurf g_col;                     /* the Status window's DOS column: DOS resolution */
static int g_sms_init, g_col_init;
static void col_render_changed(void);      /* PERF-68: the blink's render, damaged where it changed */
static struct {
    int set;
    PdosElem e;
    int32_t w, h;
} g_el[3];                                 /* [0] the small map, [1] the Status window; extension D7n: [2] the nuclear
                                              explosion */
/* ---- extension D7n: the nuclear explosion (row 110) ---- */
static struct {
    uint8_t open;                          /* inside AnimateNuclearExplosion */
    uint8_t pal;                           /* NUKE1's palette applied (at the first frame shown) */
    uint8_t shown;                         /* a frame shown: the element placed */
    int16_t frames;                        /* the core's DrawTile frames entered */
    int16_t cell;                          /* the last frame's cell, -1: none */
    int16_t x, y;                          /* the core's frame rectangle's top-left (map client pixels) */
    uint8_t spc98_ok;                      /* OPT-GFX-PC98-06: NUKE1.SPC opened (the PC-98 driver) */
    PdosP98Spc spc98;
} g_nk;
static PdosSurf g_nks;                     /* one cell at DOS resolution, composed at 2x */
static int g_nks_init;
static void nuke_enter(void);
static void nuke_tile(const ObsProbe *p);
static void nuke_copy(const ObsProbe *p);
static void nuke_exit(const ObsProbe *p);
static void nuke_place(void);
/* ---- end of extension D7n ---- */

/* ---- reads -------------------------------------------------------------------------------------------- */
static uint16_t rd16(uint32_t vptr, int *ok)
{
    uint8_t b[2] = {0u, 0u};
    if (g_q.read(vptr, b, 2u) != 2u) {
        *ok = 0;
        return 0u;
    }
    return (uint16_t)(b[0] | (b[1] << 8));
}

static int16_t rd16s(uint32_t vptr, int *ok)
{
    return (int16_t)rd16(vptr, ok);
}

static uint32_t rd32(uint32_t vptr, int *ok)
{
    uint8_t b[4] = {0u, 0u, 0u, 0u};
    if (g_q.read(vptr, b, 4u) != 4u) {
        *ok = 0;
        return 0u;
    }
    return (uint32_t)b[0] | ((uint32_t)b[1] << 8) | ((uint32_t)b[2] << 16) | ((uint32_t)b[3] << 24);
}

/* the offset without a segment carry (16-bit offset arithmetic, as the core forms it) */
static uint32_t at(uint32_t vptr, uint32_t off)
{
    return (vptr & 0xFFFF0000u) | ((vptr + off) & 0xFFFFu);
}

static int16_t arg16(const ObsProbe *p, unsigned i)
{
    int ok = 1;
    return rd16s(at(p->arg_base, 2u * i), &ok);
}

static uint32_t arg32(const ObsProbe *p, unsigned i)
{
    int ok = 1;
    uint32_t lo = rd16(at(p->arg_base, 2u * i), &ok);
    uint32_t hi = rd16(at(p->arg_base, 2u * i + 2u), &ok);
    return lo | (hi << 16);
}

/* ---- the small map (12.2) ------------------------------------------------------------------------------ */
/* a block of device pixels, clipped to the surface */
static void block(PdosSurf *s, int32_t x, int32_t y, int32_t w, int32_t h, uint8_t c)
{
    int32_t l = x < 0 ? 0 : x;
    int32_t t = y < 0 ? 0 : y;
    int32_t r = x + w > s->w ? s->w : x + w;
    int32_t b = y + h > s->h ? s->h : y + h;
    int32_t j;
    if (l >= r || t >= b) {
        return;
    }
    for (j = t; j < b; j++) {
        memset(s->px + (size_t)j * (size_t)s->stride + (size_t)l, c, (size_t)(r - l));
    }
    pdos_surf_dirty(s, l, t, r, b);
}

/* ---- the recompiled routines' machine ------------------------------------------------------------------ */
#define DS PDOS_RC_DS                      /* both programs' data segment here */
#define SEG_UNITS 0x262Du                  /* the PC-98's unit records (the routines name this segment themselves) */
#define CS_NUKE 0x2374u                    /* the overlays' places */
#define CS_NUKE98 0x1E00u
#define ICON_SP 0xF800u                    /* the stack of a unit's drawing inside the panel's */

typedef struct Run {
    PdosPort *p;
    PdosMach *m;
    int pc98;
    /* the small map's lines: their place and scale on a surface of device pixels */
    PdosSurf *dst;
    int32_t ox, oy, unit, wide;
    /* the panels' models */
    const PdosAplayStatus *st;
    const PdosAplayUnit *u;
    int32_t h;
    int32_t dy;                            /* the program's screen row of the column's row 0 */
    int ntext, ngarr, nstack, nicon;
    int modern;                            /* R:0238:1BEB: the modern variant, the picture's name */
    char name[16];
} Run;

static uint8_t *g_mem;

static void mw16(uint16_t seg, uint32_t off, int v)
{
    g_mem[((uint32_t)seg << 4) + (off & 0xFFFFu)] = (uint8_t)v;
    g_mem[((uint32_t)seg << 4) + ((off + 1u) & 0xFFFFu)] = (uint8_t)((unsigned)v >> 8);
}

static void mw8(uint16_t seg, uint32_t off, int v)
{
    g_mem[((uint32_t)seg << 4) + (off & 0xFFFFu)] = (uint8_t)v;
}

/* the PC-98's words lie in the same segment as DOS's: a change of the program lays them out again */
static void machine_open(int pc98)
{
    static int have;                       /* 1 DOS's words, 2 the PC-98's */
    if (g_mem != NULL && have == pc98 + 1) {
        return;
    }
    if (g_mem == NULL) {
        g_mem = (uint8_t *)host_alloc(DOSC_MEM);
    }
    have = pc98 + 1;
    memset(g_mem + DS * 16u, 0, 0x10000u);
    if (pc98) {
        if (sizeof g_words98 > 1u) {
            memcpy(g_mem + DS * 16u + 0x1AE2u, g_words98, sizeof g_words98);
            memcpy(g_mem + DS * 16u + 0x22A6u, g_text98, sizeof g_text98);
        }
        mw16(DS, 0x74A8u, SEG_UNITS);
        mw16(DS, 0x74B0u, SEG_UNITS);
        mw16(DS, 0x1BF8u, 1);              /* no message of the population's growth: the core has its own */
        mw16(DS, 0x1BF0u, 9);
        mw16(DS, 0x7C18u, 1);              /* the palace is drawn */
        mw16(DS, 0xBCC4u, -3);             /* the bulb's fraction: its divisor is 4 (status_words) */
        mw16(DS, 0x9D54u, -1);
        mw16(DS, 0xCFFAu, 1);
        return;
    }
    if (sizeof g_text > 1u) {
        memcpy(g_mem + DS * 16u + 0x2BA0u, g_text, sizeof g_text);
        memcpy(g_mem + DS * 16u + 0x1E4Bu, g_back, sizeof g_back);
    }
    mw16(DS, 0x1C28u, 1);
    mw16(DS, 0x1C20u, 9);
    mw16(DS, 0x6B66u, 1);
    mw16(DS, 0xD762u, 1);                  /* a VGA machine */
}

static int run_hook(DosCpu *c, int kind, uint32_t v);

/* dos or pc98 (segment << 16 | offset) run with its n word arguments; on a stack of its own, a unit's drawing */
static void run_on(Run *q, uint16_t sp, uint32_t dos, uint32_t pc98, const int *arg, int n)
{
    DosCpu c;
    uint32_t f = q->pc98 ? pc98 : dos;
    memset(&c, 0, sizeof c);
    c.mem = g_mem;
    c.hook = run_hook;
    c.ctx = q;
    c.ds = c.es = DS;
    c.ss = DS;                             /* (the routines name their locals through ds) */
    c.sp = sp;
    while (n > 0) {
        dosc_push(&c, (uint16_t)arg[--n]);
    }
    dosc_enter(&c, (uint16_t)(f >> 16), (uint16_t)f, 1);
    if (sp == ICON_SP) {
        (void)(q->pc98 ? rc_icon98(&c) : rc_icon(&c));
    } else {
        (void)(q->pc98 ? rc_play98(&c) : rc_play(&c));
    }
}

/* ---- the small map's lines ---- */
/* a coordinate far outside every client keeps its side within the program's words */
static int edge(int32_t v)
{
    return (int)(v < -8000 ? -8000 : v > 20000 ? 20000 : v);
}

static void sm_lines(PdosSurf *dst, int pc98, int32_t unit, int32_t wide, uint32_t dos, uint32_t pc, const int *arg,
                     int n)
{
    Run q;
    memset(&q, 0, sizeof q);
    q.dst = dst;
    q.pc98 = pc98;
    q.unit = unit;
    q.wide = wide;
    machine_open(pc98);
    run_on(&q, PDOS_RC_SP, dos, pc, arg, n);
}

/* ---- OPT-GFX-PC98-05: the PC-98 program's colours (docs/pc98-graphics-record.md 4.7) ---- */
#define P98C(c) ((uint8_t)(PDOS_P98_MAP_DAC + (c)))   /* BASE.PIC's colour c in the play palette */

/* the World Map's colour of a model value: a DOS colour v through the PC-98 file's table of BASE.PIC colours for the
 * DOS program's EGA colours, a value from 16 as it is */
static uint8_t sm98(uint8_t v)
{
    return v < 16u ? P98C(v < sizeof g_words98 ? g_words98[v] : 0u) : v;
}

/* the view frame (D's P9: the core's columns and rows) around the area [l, r) x [t, b): DOS's outline, lines of one
 * DOS pixel (s device pixels); the PC-98's rectangle of one-pixel lines */
static void frame_any(PdosSurf *dst, const PdosAplaySm *m, int32_t l, int32_t t, int32_t r, int32_t b, int32_t s)
{
    int a[5];
    a[0] = edge(l) - (int)s;
    a[1] = edge(t) - (int)s;
    a[2] = edge(r) - a[0];
    a[3] = edge(b) - a[1];
    a[4] = m->p98 ? SM98_FRAME : SM_FRAME;
    sm_lines(dst, m->p98, 1, m->p98 ? 1 : s, 0x1D050A05u, 0x124309B8u, a, 5);
}

/* the bevel at the client's edges, in units of `s` device pixels */
static void sm_bevel(PdosSurf *dst, int pc98, int32_t wd, int32_t hd, int32_t s)
{
    int a[6];
    a[0] = a[1] = 0;
    a[2] = edge(wd) - 1;
    a[3] = edge(hd) - 1;
    a[4] = pc98 ? SM98_LIGHT : SM_LIGHT;
    a[5] = pc98 ? SM98_DARK : SM_DARK;
    sm_lines(dst, pc98, s, s, 0x1D050A66u, 0x12430A20u, a, 6);
}

void pdos_aplay_sm_render(PdosSurf *dst, const PdosAplaySm *m)
{
    int32_t s = m->scale == 1 ? 1 : 2;
    int32_t ox = m->fl - (int32_t)m->view_left * s;      /* 1210:0EBD: the view origin at the frame origin */
    int32_t oy = m->ft - (int32_t)m->view_top * s;
    int32_t wx = ox > 0 ? ox - 80 * s : ox + 80 * s;     /* 1210:0F03: the wrap copy */
    int32_t wd = dst->w / s;
    int32_t hd = dst->h / s;
    int32_t x;
    int32_t y;
    block(dst, 0, 0, dst->w, dst->h, m->p98 ? P98C(0) : 0u);   /* outside the image: colour 0 (12.2) */
    for (y = 0; y < PDOS_APLAY_SM_H; y++) {
        for (x = 0; x < PDOS_APLAY_SM_W; x++) {
            uint8_t c = m->p98 ? sm98(m->img[y][x]) : m->img[y][x];
            block(dst, ox + s * x, oy + s * y, s, s, c);
            block(dst, wx + s * x, oy + s * y, s, s, c);
        }
    }
    if (m->p98 && dst->w > 0 && dst->h > 0) {
        sm_bevel(dst, 1, dst->w, dst->h, 1);               /* one pixel wide, at the client's edges */
    } else if (!m->p98 && wd > 0 && hd > 0) {
        sm_bevel(dst, 0, wd, hd, s);                       /* one DOS pixel wide */
    }
    if (m->zoomed && m->zr > m->zl && m->zb > m->zt) {
        /* extension MZW: at map zoom -1 and +1 the same outline around the area the main map window shows, and
         * its copies 80 s to either side (the image's east-west wrap, as the Windows World Map's rectangle) */
        int32_t k;
        for (k = -1; k <= 1; k++) {
            frame_any(dst, m, m->zl + k * 80 * s, m->zt, m->zr + k * 80 * s, m->zb, s);
        }
    } else if (m->fr > m->fl && m->fb > m->ft) {
        frame_any(dst, m, m->fl, m->ft, m->fr, m->fb, s);
    }
}

void pdos_aplay_sm_plot(PdosSurf *dst, const PdosAplaySm *m, int16_t x, int16_t y, uint8_t c)
{
    int32_t s = m->scale == 1 ? 1 : 2;
    int32_t l = m->fl + ((int32_t)x - m->view_left) * s;    /* 1210:0856 */
    int32_t t = m->ft + ((int32_t)y - m->view_top) * s;
    if (s * 80 < l + s) {
        l -= s * 80;                                       /* 1210:089C: right edge beyond 80 * scale */
    } else if (l + s < 0) {
        l += s * 80;                                       /* 1210:08CA: right edge negative */
    }
    block(dst, l, t, s, s, m->p98 ? sm98(c) : c);
}

uint8_t pdos_aplay_sm_colour(int ega, int ocean)
{
    if (ega == 6) {
        return (uint8_t)SM_LAND;                           /* PROF row 132: DOS's land versus the core's 6 */
    }
    if (ega >= 0 && ega < 16) {
        return (uint8_t)ega;                               /* the ocean, the blink (SP 6.1), unseen */
    }
    return (uint8_t)(ocean ? SM_OCEAN : SM_LAND);
}

static void sm_size(int32_t cw, int32_t ch)
{
    if (!g_sms_init) {
        pdos_surf_init(&g_sms, cw, ch, 0);
        g_sms.drv = 1u;   /* OPT-GFX-EGA-06: DOS's code draws it: the program's driver's rules */
        g_sms_init = 1;
    } else if (g_sms.w == cw && g_sms.h == ch) {
        return;
    } else {
        pdos_surf_resize(&g_sms, cw, ch);
    }
    if (g_sm.valid) {
        pdos_aplay_sm_render(&g_sms, &g_sm);
    }
}

/* ---- extension MZW (rebase): the zoom area into a model ---- */
static int16_t i16(int32_t v)
{
    return (int16_t)(v < -32768 ? -32768 : v > 32767 ? 32767 : v);
}

static void zoom_into(PdosAplaySm *m)
{
    m->zoomed = (uint8_t)(g_zoom.on ? 1u : 0u);
    m->zl = i16(g_zoom.l);
    m->zt = i16(g_zoom.t);
    m->zr = i16(g_zoom.r);
    m->zb = i16(g_zoom.b);
}

void pdos_aplay_set_zoom_area(int on, int32_t l, int32_t t, int32_t r, int32_t b)
{
    on = on != 0 && r > l && b > t;
    if (!on) {
        l = 0;
        t = 0;
        r = 0;
        b = 0;
    }
    if (on == g_zoom.on && l == g_zoom.l && t == g_zoom.t && r == g_zoom.r && b == g_zoom.b) {
        return;
    }
    g_zoom.on = on;
    g_zoom.l = l;
    g_zoom.t = t;
    g_zoom.r = r;
    g_zoom.b = b;
    g_d.zoom_sets++;
    zoom_into(&g_sm);
    if (g_sm.valid && g_sms_init) {
        pdos_aplay_sm_render(&g_sms, &g_sm);           /* the surface's damage: the next frame shows it */
    }
}
/* ---- end of extension MZW ---- */

static void sm_draw(void)
{
    static uint8_t vis[4000];
    static uint8_t tbm[512];
    static uint8_t cities[128 * 28];
    static uint8_t row[80];
    PdosAplaySm m;
    PdosAplayWnd w;
    int ok = 1;
    uint16_t hd;
    uint32_t base = 0u;
    uint32_t size = 0u;
    uint8_t visible = 0u;
    uint16_t mask;
    int16_t human;
    uint32_t scr;
    uint16_t hwnd;
    int x;
    int y;
    hd = rd16(VA_SM_DATA, &ok);
    if (!ok || !g_q.block(hd, &base, &size) || size <= 0x2Cu || g_q.read(base + 0x2Cu, &visible, 1u) != 1u ||
        visible == 0u) {
        g_d.sm_hidden++;                                   /* 1210:0A00: a hidden window draws nothing */
        return;
    }
    memset(&m, 0, sizeof m);
    m.p98 = (uint8_t)(pdos_shapes98_store() != NULL);    /* OPT-GFX-PC98-05: the PC-98 driver's set open */
    m.scale = rd16s(VA_SM_SCALE, &ok);
    m.fl = rd16s(VA_SM_FRAME, &ok);
    m.ft = rd16s(VA_SM_FRAME + 2u, &ok);
    m.fr = rd16s(VA_SM_FRAME + 4u, &ok);
    m.fb = rd16s(VA_SM_FRAME + 6u, &ok);
    m.view_left = rd16s(VA_VIEW_LEFT, &ok);
    m.view_top = rd16s(VA_VIEW_TOP, &ok);
    mask = rd16(VA_VIEWER_MASK, &ok);
    human = rd16s(VA_HUMAN, &ok);
    scr = rd32(VA_SCREEN_BUFFER, &ok);
    if (!ok || g_q.read(VA_VISIBILITY, vis, sizeof vis) != sizeof vis ||
        g_q.read(VA_TERRAIN_BY_COLOR, tbm, sizeof tbm) != sizeof tbm ||
        g_q.read(VA_CITIES, cities, sizeof cities) != sizeof cities) {
        g_d.bad_read++;
        return;
    }
    for (y = 0; y < PDOS_APLAY_SM_H; y++) {
        uint32_t o = (scr + (uint32_t)y * 320u) & 0xFFFFu;   /* 11E8:0DF3: no segment carry */
        uint32_t n1 = o + 80u > 0x10000u ? 0x10000u - o : 80u;
        if (g_q.read((scr & 0xFFFF0000u) | o, row, n1) != n1 ||
            (n1 < 80u && g_q.read(scr & 0xFFFF0000u, row + n1, 80u - n1) != 80u - n1)) {
            g_d.bad_read++;
            return;
        }
        for (x = 0; x < PDOS_APLAY_SM_W; x++) {
            /* 1210:0B99..0BE4: seen by the viewing civilizations: ocean (GetTerrainType 10) or land; else never
             * seen.  DOS's colours: OB6, R:0866:034C..0376 */
            if ((vis[x * 50 + y] & (uint8_t)mask) != 0u) {
                int16_t t = (int16_t)(tbm[2 * row[x]] | (tbm[2 * row[x] + 1] << 8));
                m.img[y][x] = (uint8_t)(t == TERRAIN_OCEAN ? SM_OCEAN : SM_LAND);
            } else {
                m.img[y][x] = 0u;
            }
        }
    }
    for (x = 0; x < 128; x++) {
        const uint8_t *c = cities + 28 * x;
        int owner = (int8_t)c[0x0B];
        /* 1210:0CA0..0CB5: a used slot, seen by the human (known size) or the human's own */
        if (c[6] == 0xFFu || (c[8] == 0u && owner != human) || owner < 0 || owner > 7 || c[4] >= 80u ||
            c[5] >= 50u) {
            continue;
        }
        /* R:1AEA:17FF: the owner's main colour DGROUP:1946 (OFFSETS.md CIV_MAIN_COLOUR); the PC-98's D:1A2A[owner]
         * (root 2016:03D0) */
        m.img[c[5]][c[4]] = m.p98 ? pdos_shapes98_civ_colour(owner)
                                  : (uint8_t)(g_u16(PDOS_T_CIV_MAIN_COLOUR, (uint32_t)owner) & 0xFFu);
    }
    m.valid = 1u;
    zoom_into(&m);                                         /* extension MZW */
    g_sm = m;
    g_d.sm_draws++;
    hwnd = rd16(VA_WORLD_MAP_PORT, &ok);
    if (ok && g_q.wnd(hwnd, &w) && w.cw > 0 && w.ch > 0) {
        sm_size(w.cw, w.ch);
        pdos_aplay_sm_render(&g_sms, &g_sm);
    } else if (g_sms_init) {
        pdos_aplay_sm_render(&g_sms, &g_sm);
    }
}

#define RA_PLOT_CITY 0x11C01276u             /* MoveUnit's PlotSmMapSquare of a city square (11C0:1271) */

/* the DOS main colour of the core's city on (x, y) (R:1AEA:17FF), or -1 */
static int city_colour(int16_t x, int16_t y)
{
    static uint8_t cities[128 * 28];
    int i;
    if (g_q.read(VA_CITIES, cities, sizeof cities) != sizeof cities) {
        g_d.bad_read++;
        return -1;
    }
    for (i = 0; i < 128; i++) {
        const uint8_t *c = cities + 28 * i;
        int owner = (int8_t)c[0x0B];
        if (c[6] != 0xFFu && c[4] == (uint8_t)x && c[5] == (uint8_t)y && owner >= 0 && owner <= 7) {
            return g_sm.p98 ? (int)pdos_shapes98_civ_colour(owner)
                            : (int)(g_u16(PDOS_T_CIV_MAIN_COLOUR, (uint32_t)owner) & 0xFFu);
        }
    }
    return -1;
}

static void sm_plot(void)
{
    uint8_t sys[16];
    int ega = -1;
    int c = -1;
    int i;
    int in = g_plot.x >= 0 && g_plot.x < PDOS_APLAY_SM_W && g_plot.y >= 0 && g_plot.y < PDOS_APLAY_SM_H;
    if (!g_plot.set || !g_sm.valid) {
        return;
    }
    g_plot.set = 0;
    if (pdos_ub()->active && (g_plot.ra == RA_BLINK_HIDE_PLOT || g_plot.ra == RA_BLINK_SHOW_PLOT)) {
        g_d.blink_core++;                              /* extension DBL: the DOS clock owns the blink's pixel */
        return;
    }
    if (g_plot.ra == RA_PLOT_CITY) {
        c = city_colour(g_plot.x, g_plot.y);           /* the core's g_civLightColor[owner] (11C0:1240) */
    }
    if (c < 0) {
        if (g_q.read(VA_EGA_TO_SYS, sys, sizeof sys) == sizeof sys) {
            for (i = 0; i < 16 && ega < 0; i++) {
                if (sys[i] == g_plot.colour) {
                    ega = i;                           /* 11C0:0FD1, 10B6, 128B: EGA 15, 1 or 6 */
                }
            }
        }
        c = pdos_aplay_sm_colour(ega, in && g_sm.img[g_plot.y][g_plot.x] == SM_OCEAN);
    }
    if (in) {
        g_sm.img[g_plot.y][g_plot.x] = (uint8_t)c;    /* the model follows the screen (a later redraw keeps it) */
    }
    g_d.sm_plots++;
    if (g_sms_init) {
        pdos_aplay_sm_plot(&g_sms, &g_sm, g_plot.x, g_plot.y, (uint8_t)c);
    }
}

/* ---- the Status window (12.3) -------------------------------------------------------------------------- */
static size_t fold(const char *s, uint8_t *out, size_t cap)
{
    size_t n = pdos_fold((const uint8_t *)s, strlen(s), out, cap - 1u);
    out[n] = 0u;
    return n;
}

/* transparent text in colour c (font 1 in play, draft B 10.1) */
static void text(PdosPort *p, const char *s, int16_t x, int16_t y, uint16_t c)
{
    uint8_t b[3 * PDOS_APLAY_TEXT + 1];
    if (fold(s, b, sizeof b) > 0u) {
        (void)pdos_text_t(p, b, x, y, c);
    }
}

/* a DOS word from DGROUP (OFFSETS.md) */
static void word(PdosPort *p, int table, uint32_t i, int16_t x, int16_t y, uint16_t c)
{
    uint8_t b[64];
    uint32_t len = 0u;
    const uint8_t *s = g_word(table, i, &len);
    if (s == NULL || len == 0u) {
        return;
    }
    if (len > sizeof b - 1u) {
        len = sizeof b - 1u;
    }
    memcpy(b, s, len);
    b[len] = 0u;
    (void)pdos_text_t(p, b, x, y, c);
}

static void shape(PdosPort *p, int index, int16_t x, int16_t y)
{
    const PdosShape *sh = pdos_shape(PDOS_SH_ICON, index);
    if (sh != NULL) {
        (void)pdos_sprite_clipped(p, x, y, sh);
    }
}

/* ---- the programs' calls ------------------------------------------------------------------------------ */
static PdosPort port98(const PdosPort *p, int32_t px, int32_t py, int16_t *x, int16_t *y)
{
    return pdos_p98_at(p, px, py, x, y);
}

static void text98(PdosPort *p, const uint8_t *s, int32_t px, int32_t py, int c)
{
    int16_t x;
    int16_t y;
    PdosPort q = port98(p, px, py, &x, &y);
    (void)pdos_text_t(&q, s, x, y, P98C(c));
}

/* a BASE2.SPC sprite (pdos_shapes98_base2) at PC-98 pixel (px, py) */
static void base2_98(PdosPort *p, int sprite, int32_t px, int32_t py)
{
    const PdosShape *sh = pdos_shapes98_base2(sprite);
    int16_t x;
    int16_t y;
    PdosPort q = port98(p, px, py, &x, &y);
    if (sh != NULL) {
        (void)pdos_sprite_clipped(&q, x, y, sh);
    }
}

static void line_hook(Run *q, int x1, int y1, int x2, int y2, int c)
{
    if (q->dst != NULL) {
        if (x2 >= x1 && y2 >= y1) {
            block(q->dst, x1 * q->unit, y1 * q->unit, (x2 - x1) * q->unit + q->wide, (y2 - y1) * q->unit + q->wide,
                  q->pc98 ? P98C(c) : (uint8_t)c);
        }
    } else if (q->pc98) {
        pdos_p98_fill(q->p, x1, y1 - q->dy, x2 - x1 + 1, y2 - y1 + 1, P98C(c));
    } else {
        pdos_line(q->p, (int16_t)x1, (int16_t)(y1 - q->dy), (int16_t)x2, (int16_t)(y2 - q->dy), (uint16_t)c);
    }
}

/* the text the program would draw: the core's line in its place, the DOS word, or a unit's letter */
static void text_hook(Run *q, int x, int y, int c)
{
    int i = q->ntext++;
    int dx = q->pc98 ? x / 2 : x;
    int dy = q->pc98 ? (y - q->dy) / 2 : y - q->dy;
    uint16_t ink = q->pc98 ? P98C(c) : (uint16_t)c;
    if (q->st != NULL) {
        if (i < q->st->nlines && i < 3) {
            text(q->p, q->st->line[i], (int16_t)dx, (int16_t)dy, ink);
        }
    } else if (q->u->unit == UNIT_END_OF_TURN) {
        if (i == 0) {                      /* in the blink's colour */
            ink = !q->pc98 ? q->u->eot_colour : q->u->eot_colour == DOS_EOT_A ? P98C(EOT98_A) : P98C(0);
        }
        word(q->p, PDOS_T_UNIT_END_TURN, (uint32_t)i, (int16_t)dx, (int16_t)dy, ink);
    } else {
        word(q->p, PDOS_T_UNIT_MORE, 0u, (int16_t)dx, (int16_t)dy, ink);
    }
}

static void unit_icon(Run *q, const PdosAplayUnitIcon *u, int x, int y);

/* the unit panel's rectangle: the panel extended to the column's bottom (B18), which becomes the program's screen's;
 * then, but for the end of the turn, the core's lines in the program's rows, and on at its units */
static int unit_lines(Run *q, DosCpu *c, int y0, int h0)
{
    const PdosAplayUnit *u = q->u;
    int y = q->pc98 ? LINE98_Y - 2 * PANEL_Y : LINE_Y - PANEL_Y;
    int step = q->pc98 ? LINE98_STEP : LINE_STEP;
    int i;
    if (!u->valid || u->civ < 0 || u->civ > 7) {
        return DOSC_WAIT;                  /* civ -1: a blank panel */
    }
    if (u->unit == UNIT_END_OF_TURN) {
        return 0;
    }
    for (i = 0; i < u->nlines; i++) {
        uint16_t ink = q->pc98 ? P98C(0) : 0u;
        int vet = u->veteran && i == 2;
        int x = q->pc98 ? (vet ? VET98_X : LINE98_X) / 2 : vet ? VET_X : LINE_X;
        if (vet) {
            word(q->p, PDOS_T_UNIT_VETERAN, 0u, (int16_t)x, (int16_t)(q->pc98 ? y / 2 : y), ink);
        } else {
            text(q->p, u->line[i], (int16_t)x, (int16_t)(q->pc98 ? y / 2 : y), ink);
        }
        y += step;
    }
    q->dy = y0 + h0 - (q->pc98 ? 2 * q->h : q->h);         /* rows counted from the bottom now */
    dosc_w16(c, c->ss, (uint16_t)(c->bp - 0x0Au), (uint16_t)(y + q->dy));
    c->sp = (uint16_t)(c->sp + 8u);        /* the call's arguments */
    c->cs = (uint16_t)((q->pc98 ? 0x14E143D8u : 0x040343D2u) >> 16);
    c->ip = (uint16_t)(q->pc98 ? 0x14E143D8u : 0x040343D2u);
    return 0;
}

static int run_hook(DosCpu *c, int kind, uint32_t v)
{
    Run *q = (Run *)c->ctx;
    int a[8];
    int r = 0;
    unsigned i;
    if (kind == DOSC_PROBE) {
        return 0;
    }
    if (v == 0x1AC301A0u) {                /* the compiler's stack check: ax bytes of locals */
        dosc_ret(c, DOSC_FAR, 0u);
        c->sp = (uint16_t)(c->sp - c->ax);
        return 0;
    }
    for (i = 0u; i < 8u; i++) {
        a[i] = (int16_t)dosc_arg(c, DOSC_FAR, i);          /* (a near call has cs pushed before it) */
    }
    dosc_ret(c, DOSC_FAR, 0u);
    c->ax = 0u;
    switch (v) {
    case 0x0182000Au:                      /* (x1, y1, x2, y2, colour) */
    case 0x03210008u:
        line_hook(q, a[0], a[1], a[2], a[3], a[4]);
        break;
    case 0x02381BB2u:                      /* the textured panel (x, y, w, h) */
        if (q->st != NULL) {
            pdos_panel(q->m, q->p, (int16_t)a[0], (int16_t)(a[1] - q->dy), (int16_t)a[2], (int16_t)a[3]);
        } else {
            pdos_panel(q->m, q->p, (int16_t)a[0], (int16_t)(a[1] - q->dy), (int16_t)a[2],
                       (int16_t)(q->h - (a[1] - q->dy)));
            return unit_lines(q, c, a[1], a[3]);
        }
        break;
    case 0x03581E38u:                      /* the PC-98's */
        if (q->st == NULL) {
            a[7] = a[3];
            a[3] = 2 * q->h - (a[1] - q->dy);
        }
        pdos_p98_fill(q->p, a[0], a[1] - q->dy, a[2], a[3], P98C(PANEL98_FILL));
        pdos_p98_bevel(q->p, a[0], a[1] - q->dy, a[2] - 1, a[3] - 1, P98C(PANEL98_LIGHT), P98C(PANEL98_DARK));
        if (q->st == NULL) {
            return unit_lines(q, c, a[1], a[7]);
        }
        break;
    case 0x00000BFAu:                      /* (port, x, y, w, h, colour) */
        pdos_fill_rect(q->p, (int16_t)a[1], (int16_t)(a[2] - q->dy), (int16_t)a[3], (int16_t)a[4], (uint16_t)a[5]);
        return q->st->valid ? 0 : DOSC_WAIT;               /* without a model the sky alone */
    case 0x032101AAu:                      /* (x, y, w, h, colour) */
        pdos_p98_fill(q->p, a[0], a[1] - q->dy, a[2], a[3], P98C(a[4]));
        return q->st->valid ? 0 : DOSC_WAIT;
    case 0x0182005Cu:                      /* (text, x, y, colour) */
    case 0x03210078u:
        text_hook(q, a[1], a[2], a[3]);
        break;
    case 0x1DC402CDu:                      /* the population, 0: no line */
    case 0x12FF0332u:
        r = q->st->nlines >= 3;
        break;
    case 0x0000084Du:                      /* the palace's strip (port, x, y, slot + 1) */
        (void)pdos_prov_draw(q->p, (int16_t)a[1], (int16_t)(a[2] - q->dy), q->st->palace[a[3] - 1]);
        break;
    case 0x000007FBu:                      /* the bulb, then the warming's sun (.., port, x, y): the core's pictures */
        v = q->nicon++ > 0 ? q->st->warming : q->st->research;
        if (v != 0u) {
            (void)pdos_prov_draw(q->p, (int16_t)a[6], (int16_t)(a[7] - q->dy), (uint16_t)v);
        }
        break;
    case 0x1A1B0392u:                      /* a BASE2.SPC sprite's handle: past the palace's */
        r = a[0] + 0x100;
        break;
    case 0x00DC02B0u:                      /* (port, x, y, handle) */
        if (a[3] < 0x100) {
            (void)pdos_prov_draw(q->p, (int16_t)(a[1] / 2), (int16_t)((a[2] - q->dy) / 2), q->st->palace[a[3] - 1]);
        } else if ((q->nicon++ > 0 ? q->st->warming : q->st->research) != 0u) {
            base2_98(q->p, a[3] - 0x100, a[1], a[2] - q->dy);
        }
        break;
    /* the unit panel's questions: a city when units are stored in it, its two slots */
    case 0x1AEA1585u:
    case 0x1016162Cu:
        r = q->u->ngarrison > 0u;
        break;
    case 0x1AEA0FB3u:                      /* (civ, unit, x, y): the stored units are the program's unit 7Fh */
    case 0x10160F12u:
        if (a[1] == 0x7F) {
            unit_icon(q, &q->u->garrison[q->ngarr++], a[2], a[3] - q->dy);
        } else {
            unit_icon(q, &q->u->stack[q->nstack++], a[2], a[3] - q->dy);
            if (q->pc98) {                 /* the ring: this record again until the core's ends */
                mw8(SEG_UNITS, 0xCEAu + 12u * (uint32_t)a[1], q->nstack < q->u->nstack ? a[1] : -1);
            } else {
                mw8(DS, 0x81DEu + 12u * (uint32_t)a[1], q->nstack < q->u->nstack ? a[1] : -1);
            }
        }
        break;
    /* a unit's drawing */
    case 0x1DC4009Au:                      /* (icon, x, y) */
        shape(q->p, a[0], (int16_t)a[1], (int16_t)a[2]);
        break;
    case 0x12FF00AEu: {
        int16_t x;
        int16_t y;
        PdosPort p = port98(q->p, a[1], a[2], &x, &y);
        shape(&p, a[0], x, y);
        break;
    }
    case 0x01820086u:                      /* (text, x, y, colour) */
        pdos_text_shadow(q->p, g_mem + DS * 16u + (uint16_t)a[0], (int16_t)a[1], (int16_t)a[2], (uint16_t)a[3]);
        break;
    case 0x032100AAu:                      /* the text in play's copy colour a pixel right, then in [BBF0] */
        text98(q->p, g_mem + DS * 16u + (uint16_t)a[0], a[1] + 1, a[2], TEXT98_COPY);
        text98(q->p, g_mem + DS * 16u + (uint16_t)a[0], a[1], a[2], g_mem[DS * 16u + 0xBBF0u]);
        break;
    case 0x1D050A05u:
        pdos_outline(q->p, (int16_t)a[0], (int16_t)a[1], (int16_t)a[2], (int16_t)a[3], (uint16_t)a[4]);
        break;
    case 0x124309B8u:
        pdos_p98_frame(q->p, a[0], a[1], a[2], a[3], P98C(a[4]));
        break;
    case 0x00000784u:                      /* (port, x, y, w, h, old, new) */
        pdos_recolour(q->p, (int16_t)a[1], (int16_t)a[2], (uint16_t)a[3], (uint16_t)a[4], (uint8_t)a[5],
                      (uint8_t)a[6]);
        break;
    /* the play palette's return: the picture's name is made, the rest is pdos_pal.c's */
    case 0x0ADE22B5u:
        r = q->modern;
        break;
    case 0x1FA10288u:
        memcpy(q->name, g_mem + dosc_lin(c->ss, (uint16_t)a[0]), sizeof q->name - 1u);
        return DOSC_WAIT;
    default:                               /* the pointer; the city's index 0; texts the core has made itself */
        break;
    }
    c->ax = (uint16_t)r;
    return 0;
}

/* ---- the Status window's panels ------------------------------------------------------------------------ */
/* the unit's shape and its marks at the column's (x, y) (PC-98 pixels on the PC-98's) */
static void unit_icon(Run *q, const PdosAplayUnitIcon *u, int x, int y)
{
    Run in;
    int a[4];
    int civ = q->u->civ;
    uint32_t rec;
    if (u->type < 0 || u->type >= 28 || civ < 0 || civ > 7) {
        return;
    }
    memset(&in, 0, sizeof in);
    in.p = q->p;
    in.pc98 = q->pc98;
    rec = 0x600u * (uint32_t)civ + 12u;                    /* the program's unit 1 of the civilization */
    if (q->pc98) {
        mw8(SEG_UNITS, 0xCE0u + rec, u->flags);
        mw8(SEG_UNITS, 0xCE3u + rec, u->type);
        mw8(SEG_UNITS, 0xCE6u + rec, u->goto_x);
        mw16(DS, 0x11E6u + 0x24u * (uint32_t)u->type, u->domain);
        mw16(DS, 0xBFB0u, q->u->human);
    } else {
        mw8(DS, 0x81D4u + rec, u->flags);
        mw8(DS, 0x81D7u + rec, u->type);
        mw8(DS, 0x81DAu + rec, u->goto_x);
        mw16(DS, 0x1138u + 0x22u * (uint32_t)u->type, u->domain);
        mw16(DS, 0xD7EEu, q->u->human);
    }
    a[0] = civ;
    a[1] = 1;
    a[2] = x;
    a[3] = y;
    run_on(&in, ICON_SP, 0x1AEA0FB3u, 0x10160F12u, a, 4);
}

static void status_panel(PdosPort *p, PdosMach *m, int pc98, const PdosAplayStatus *st)
{
    static const PdosAplayStatus none = {0};
    Run q;
    uint32_t i;
    uint32_t j;
    memset(&q, 0, sizeof q);
    q.p = p;
    q.m = m;
    q.pc98 = pc98;
    q.st = st != NULL && st->valid ? st : &none;
    q.dy = pc98 ? 2 * PANEL_Y : PANEL_Y;
    machine_open(pc98);
    /* the peace's turns, the palace's slots (a slot's pictures all named by it), the bulb's and the sun's stages */
    if (pc98) {
        mw16(DS, 0xBFB0u, 0);
        mw16(DS, 0xBFFAu, q.st->peace);
        mw16(DS, 0x7EC2u, q.st->research_k & 3);
        mw16(DS, 0x9D0Au, q.st->warming != 0u ? 4 * (q.st->warming_k & 3) + 1 : 0);
        for (i = 1u; i < 9u; i++) {        /* (the program has no picture of style 3: style 0, as slot 0 has none) */
            mw16(DS, 0xC114u + 2u * i, q.st->palace[i] != 0u ? 0 : -1);
            mw16(DS, 0x9D56u + 2u * i, (int)i);
            for (j = 0u; j < 5u; j++) {
                mw16(DS, 0xBC02u + 0x28u * (i == 3u ? 0u : i) + 2u * j, (int)i + 1);
            }
        }
    } else {
        mw16(DS, 0xD7EEu, 0);
        mw16(DS, 0xD808u, q.st->peace);
        mw16(DS, 0xB1EAu, q.st->warming != 0u);
        for (i = 0u; i < 9u; i++) {
            mw16(DS, 0xD91Eu + 2u * i, q.st->palace[i] != 0u);
            mw16(DS, 0xB222u + 2u * i, (int)i);
            for (j = 0u; j < 5u; j++) {
                mw16(DS, 0xD21Cu + 0x28u * i + 2u * j, (int)i + 1);
            }
        }
    }
    run_on(&q, PDOS_RC_SP, 0x0238107Eu, 0x03581168u, NULL, 0);
}

static void unit_panel(PdosPort *p, PdosMach *m, int pc98, const PdosAplayUnit *u, int32_t h)
{
    static const PdosAplayUnit none = {0};
    Run q;
    int a[2];
    int i;
    memset(&q, 0, sizeof q);
    q.p = p;
    q.m = m;
    q.pc98 = pc98;
    u = u != NULL ? u : &none;
    q.u = u;
    q.h = h;
    q.dy = pc98 ? 2 * PANEL_Y : PANEL_Y;
    machine_open(pc98);
    a[0] = 0;
    a[1] = u->unit == UNIT_END_OF_TURN ? UNIT_END_OF_TURN : 0;
    i = u->nstack > 0u ? 2 : -1;           /* the ring: unit 0, then unit 2 for each of the others (run_hook) */
    if (pc98) {
        mw8(SEG_UNITS, 0xCEAu, i);
        mw8(DS, 0x7FDCu, u->ngarrison > 0u ? 0 : 0xFF);
        mw8(DS, 0x7FDDu, u->ngarrison > 1u ? 0 : 0xFF);
    } else {
        mw8(DS, 0x81DEu, i);
        mw8(DS, 0x7106u, u->ngarrison > 0u ? 0 : 0xFF);
        mw8(DS, 0x7107u, u->ngarrison > 1u ? 0 : 0xFF);
    }
    run_on(&q, PDOS_RC_SP, 0x04034060u, 0x14E14002u, a, 2);
}
void pdos_aplay_status_render(PdosSurf *dst, PdosMach *m, const PdosAplayStatus *st, const PdosAplayUnit *u)
{
    PdosPort p;
    int32_t h;
    pdos_port_init(&p, dst, 1);                            /* k 2 on a surface of k 2 (OPT-GFX-PC98-05) */
    h = dst->h / p.k;
    if (p.k == 2u) {
        pdos_p98_fill(&p, 0, 0, dst->w, dst->h, P98C(PANEL98_FILL));   /* the client beyond the column */
        status_panel(&p, m, 1, st);
        if (h > UNIT_TOP) {
            unit_panel(&p, m, 1, u, h);
        }
        return;
    }
    pdos_texture(m, &p, 0, 0, (int16_t)(dst->w / p.k), (int16_t)h);   /* the client beyond the column (B18) */
    status_panel(&p, m, 0, st);
    if (h > UNIT_TOP) {
        unit_panel(&p, m, 0, u, h);
    }
}

/* OPT-GFX-PC98-05: on the PC-98 driver (its map set open) the column has two surface pixels a DOS pixel, so the
 * PC-98's sprites draw at full resolution */
static uint8_t col_k(void)
{
    return pdos_shapes98_store() != NULL ? 2u : 1u;
}

static void col_size(int32_t cw, int32_t ch)
{
    int32_t w = (cw + 1) / 2 < COL_W ? COL_W : (cw + 1) / 2;
    int32_t h = (ch + 1) / 2 < COL_MIN_H ? COL_MIN_H : (ch + 1) / 2;
    uint8_t k = col_k();
    if (!g_col_init) {
        pdos_surf_init(&g_col, k * w, k * h, 0);
        g_col_init = 1;
    } else if (g_col.w == k * w && g_col.h == k * h && g_col.k == k) {
        return;
    } else {
        pdos_surf_resize(&g_col, k * w, k * h);
    }
    /* OPT-GFX-EGA-06: DOS's code draws it: the program's driver's rules; OPT-GFX-PC98-05: the PC-98 program's colours
     * (16..31) written plainly */
    g_col.drv = (uint8_t)(k == 1u);
    g_col.k = k;
    if (g_st.valid || g_un.valid) {
        pdos_aplay_status_render(&g_col, pdos_ma(), &g_st, &g_un);
    }
}

static void status_draw(void)
{
    PdosAplayWnd w;
    int ok = 1;
    uint16_t hwnd = rd16(VA_STATUS_PORT, &ok);
    if (ok && g_q.wnd(hwnd, &w) && w.cw > 0 && w.ch > 0) {
        col_size(w.cw, w.ch);
    } else if (!g_col_init) {
        col_size(2 * COL_W, 2 * 165);                      /* the default layout's 160 x 329 client */
    }
    pdos_aplay_status_render(&g_col, pdos_ma(), &g_st, &g_un);
    g_d.status_draws++;
}

static void unit_commit(void)
{
    static uint8_t types[28 * 22];
    static uint8_t cities[128 * 28];
    uint8_t r[12];
    int ok = 1;
    int civ = g_pun.civ;
    int unit = g_pun.unit;
    int next;
    int i;
    g_pun.valid = 1u;
    g_pun.human = rd16s(VA_HUMAN, &ok);
    if (unit == UNIT_END_OF_TURN && pdos_ub()->active && pdos_ub()->unit == UNIT_END_OF_TURN) {
        /* extension DBL: the panel drawn again during the blink keeps the DOS clock's phase */
        g_pun.eot_colour = pdos_ub()->phase == PDOS_UB_A ? DOS_EOT_A : DOS_EOT_B;
    }
    if (civ < 0 || civ > 7 || unit < 0 || unit >= UNIT_END_OF_TURN) {
        g_un = g_pun;
        return;
    }
    if (g_q.read(VA_UNITS + 0x600u * (uint32_t)civ + 12u * (uint32_t)unit, r, sizeof r) != sizeof r ||
        g_q.read(VA_UNIT_TYPES, types, sizeof types) != sizeof types ||
        g_q.read(VA_CITIES, cities, sizeof cities) != sizeof cities) {
        g_d.bad_read++;
        g_un = g_pun;
        return;
    }
    g_pun.veteran = (uint8_t)((r[0] & 0x20u) != 0u);       /* 11F0:4874, R:0403:413F */
    /* the city's two stored units (11F0:4C28..4D3F; R:0403:440E..4482): the square's city (FindCityAt 11C8:00C4) */
    for (i = 0; i < 128; i++) {
        const uint8_t *c = cities + 28 * i;
        if (c[6] != 0xFFu && c[4] == r[1] && c[5] == r[2]) {
            int k;
            for (k = 0; k < 2; k++) {
                if (c[0x1A + k] != 0xFFu) {
                    PdosAplayUnitIcon *g = &g_pun.garrison[g_pun.ngarrison++];
                    g->type = (int8_t)(c[0x1A + k] & 0x3Fu);
                    g->flags = 8u;                          /* fortified, no GoTo (11F0:4CF8, R:0403:4451) */
                    g->goto_x = 0xFFu;
                    g->domain = types[22 * g->type + 2];
                }
            }
            break;
        }
    }
    /* the stack ring, the core's order (rule 1; 11F0:4D9B; R:0403:44D2) */
    next = (int8_t)r[0x0A];
    while (next >= 0 && next < 128 && next != unit && g_pun.nstack < PDOS_APLAY_STACK) {
        uint8_t s[12];
        PdosAplayUnitIcon *ic;
        if (g_q.read(VA_UNITS + 0x600u * (uint32_t)civ + 12u * (uint32_t)next, s, sizeof s) != sizeof s) {
            g_d.bad_read++;
            break;
        }
        ic = &g_pun.stack[g_pun.nstack++];
        ic->type = (int8_t)s[3];
        ic->flags = s[0];
        ic->goto_x = s[6];
        ic->domain = (ic->type >= 0 && ic->type < 28) ? types[22 * ic->type + 2] : 0u;
        next = (int8_t)s[0x0A];
    }
    g_un = g_pun;
}

/* a TEXTOUT's text into a model line */
static void capture(char *dst, const ObsDraw *d)
{
    uint32_t n = d->text_len < PDOS_APLAY_TEXT - 1u ? d->text_len : PDOS_APLAY_TEXT - 1u;
    uint32_t got = g_q.read(d->text_vptr, dst, n);
    uint32_t i;
    dst[got] = '\0';
    for (i = 0u; i < got; i++) {
        if (dst[i] == '\0') {
            break;
        }
    }
    g_d.texts++;
}

/* the blink's colour from the DC's text colour (11C0:1019, 114A: EGA 14 shown, EGA 0 hidden) */
static uint8_t blink_colour(uint32_t rgb)
{
    uint8_t sys[16];
    if ((rgb & 0x00FFFFFFu) == 0u) {
        return 0u;
    }
    if ((rgb >> 24) == 1u && g_q.read(VA_EGA_TO_SYS, sys, sizeof sys) == sizeof sys &&
        (rgb & 0xFFFFu) == sys[0]) {
        return 0u;                                         /* PALETTEINDEX of the system colour of EGA 0 */
    }
    return DOS_EOT_A;
}

void pdos_aplay_on_event(const ObsEvent *e)
{
    const ObsDraw *d;
    if (e->type != OBS_DRAW || (d = e->u.draw) == NULL ||
        (d->op != OBS_OP_TEXTOUT && d->op != OBS_OP_DRAWTEXT) || d->screen != 0u ||
        (g_bmp != 0u && d->hbmp != g_bmp)) {
        return;
    }
    if (g_open_un > 0) {
        if (g_pun.nlines < PDOS_APLAY_LINES) {
            capture(g_pun.line[g_pun.nlines++], d);
        } else {
            g_d.texts_dropped++;
        }
    } else if (g_open_st > 0) {
        if (g_pst.nlines < 3) {
            capture(g_pst.line[g_pst.nlines++], d);
        } else {
            g_d.texts_dropped++;
        }
    } else if (g_open_rsw == 0 && g_un.valid && g_un.civ >= 0 && g_un.unit == UNIT_END_OF_TURN) {
        /* BlinkActiveUnitUntilInput 11C0:1019 / 114A outside the panel functions: the DOS blink R:0866:0AD6 */
        if (pdos_ub()->active && pdos_ub()->unit == UNIT_END_OF_TURN) {
            g_d.blink_core++;                  /* extension DBL: the DOS clock owns the colour (blink_show) */
            return;
        }
        g_un.eot_colour = blink_colour(d->text_rgb);
        g_d.blinks++;
        if (g_col_init) {
            col_render_changed();              /* PERF-68: damaged where it changed */
        }
    }
}

static void tile(const ObsProbe *p)
{
    uint16_t h = (uint16_t)arg16(p, 0);                    /* DrawTile(hTile, port, x, y, transparent) */
    int16_t x = arg16(p, 3);
    if (g_open_st == 0 || g_open_un > 0 || h == 0u) {
        return;
    }
    if (g_open_pal > 0) {
        /* 1088:1D1A: slot i at x + 14 i */
        int slot = (x - g_pal_x) / 14;
        if (x >= g_pal_x && slot >= 0 && slot < 9) {
            g_pst.palace[slot] = h;
            g_d.tiles_palace++;
        }
        return;
    }
    {
        /* 1088:1678, 16E7: g_statusIconShapes[0..3] the research icon, [4..7] the warming icon */
        uint8_t t[16];
        uint32_t a = pdos_prov_table_addr(PDOS_PT_STATUS);
        int i;
        if (a == 0u || g_q.read(a, t, sizeof t) != sizeof t) {
            return;
        }
        for (i = 0; i < 8; i++) {
            if ((uint16_t)(t[2 * i] | (t[2 * i + 1] << 8)) == h) {
                if (i < 4) {
                    g_pst.research = h;
                    g_pst.research_k = (uint8_t)i;
                } else {
                    g_pst.warming = h;
                    g_pst.warming_k = (uint8_t)(i - 4);
                }
                g_d.tiles_icon++;
                return;
            }
        }
    }
}

/* ---- extension DBL: the blink on the DOS game's own clock (pdos_ublink.h) ------------------------------------ */
/* whether the square is ocean (phase B's colour, R:0866:0C5C..0C6E); the core's terrain of the square as GetTerrainType
 * 1110:16C0 reads it (g_lpScreenBuffer's row y, 11E8:0DF3's offset without a segment carry, through
 * g_terrainByMapColor; sm_draw's reads).  -1 when a read fails */
static int sq_ocean(int x, int y)
{
    int ok = 1;
    uint32_t scr = rd32(VA_SCREEN_BUFFER, &ok);
    uint8_t v = 0u;
    uint8_t t[2] = {0u, 0u};
    uint32_t o;
    if (!ok || x < 0 || x >= PDOS_APLAY_SM_W || y < 0 || y >= PDOS_APLAY_SM_H) {
        return -1;
    }
    o = (scr + (uint32_t)y * 320u + (uint32_t)x) & 0xFFFFu;
    if (g_q.read((scr & 0xFFFF0000u) | o, &v, 1u) != 1u || g_q.read(VA_TERRAIN_BY_COLOR + 2u * v, t, 2u) != 2u) {
        g_d.bad_read++;
        return -1;
    }
    return (int16_t)(t[0] | (t[1] << 8)) == TERRAIN_OCEAN;
}

/* the blink's small-map square (x, y) in colour c; the model follows, as at the core's plots */
static void sm_blink(int x, int y, uint8_t c)
{
    if (!g_sm.valid || x < 0 || x >= PDOS_APLAY_SM_W || y < 0 || y >= PDOS_APLAY_SM_H) {
        return;
    }
    g_sm.img[y][x] = c;
    if (g_sms_init) {
        pdos_aplay_sm_plot(&g_sms, &g_sm, (int16_t)x, (int16_t)y, c);
    }
}

/* PERF-68 (the End of Turn blink): the column drawn again for the blink's colour, damaged only where its pixels
 * changed.  pdos_aplay_status_render draws the whole column and damages all of it, so each phase (about 8.8 a second)
 * composed, scaled and showed the whole side column (163 x 1434 client pixels at 2560 x 1600, 1:1) for one word's
 * colour.  The column's pixels before the render are kept (g_col_was); after it the damage is what it was before
 * plus the bounding rectangle of the pixels that differ, so every changed pixel is still damaged and the pixels
 * drawn are the render's own.  A column without pixels, or of an odd shape, keeps the render's whole damage */
static uint8_t *g_col_was;
static size_t g_col_was_n;

static void col_render_changed(void)
{
    size_t n = (size_t)g_col.stride * (size_t)g_col.h;
    PresentRect d0 = g_col.damage;
    PresentRect c;
    int32_t y;
    if (n == 0u || g_col.px == NULL || g_col.w <= 0 || g_col.w > g_col.stride) {
        pdos_aplay_status_render(&g_col, pdos_ma(), &g_st, &g_un);
        return;
    }
    if (g_col_was_n < n) {
        host_free(g_col_was);
        g_col_was = (uint8_t *)host_alloc(n);
        g_col_was_n = n;                   /* (host_alloc never returns NULL) */
    }
    memcpy(g_col_was, g_col.px, n);
    pdos_aplay_status_render(&g_col, pdos_ma(), &g_st, &g_un);
    memset(&c, 0, sizeof c);
    for (y = 0; y < g_col.h; y++) {
        const uint8_t *a = g_col_was + (size_t)y * (size_t)g_col.stride;
        const uint8_t *b = g_col.px + (size_t)y * (size_t)g_col.stride;
        int32_t l = 0;
        int32_t r = g_col.w;
        if (memcmp(a, b, (size_t)g_col.w) == 0) {
            continue;
        }
        while (a[l] == b[l]) {
            l++;
        }
        while (a[r - 1] == b[r - 1]) {
            r--;
        }
        if (present_rect_empty(&c)) {
            c.l = l;
            c.t = y;
            c.r = r;
            c.b = y + 1;
        } else {
            c.l = l < c.l ? l : c.l;
            c.r = r > c.r ? r : c.r;
            c.b = y + 1;
        }
    }
    g_col.damage = d0;                                     /* (the render's whole column taken back) */
    pdos_surf_dirty(&g_col, c.l, c.t, c.r, c.b);           /* the changed pixels (empty: only gen bumped) */
}

/* the phase of pdos_ub() drawn: the small-map pixel (unit below 80h) or "End of Turn"'s colour (unit 80h) */
static void blink_show(int phase)
{
    const PdosUb *u = pdos_ub();
    if (u->unit == UNIT_END_OF_TURN) {
        uint8_t c = phase == PDOS_UB_A ? DOS_EOT_A : DOS_EOT_B;
        if (g_un.valid && g_un.civ >= 0 && g_un.unit == UNIT_END_OF_TURN && g_un.eot_colour != c) {
            g_un.eot_colour = c;
            if (g_col_init) {
                col_render_changed();                      /* PERF-68: damaged where it changed */
            }
        }
    } else if (phase == PDOS_UB_A) {
        sm_blink(u->x, u->y, DOS_SM_A);
    } else {
        int oc = sq_ocean(u->x, u->y);
        if (oc < 0 && u->x >= 0 && u->x < PDOS_APLAY_SM_W && u->y >= 0 && u->y < PDOS_APLAY_SM_H) {
            oc = g_sm.img[u->y][u->x] == SM_OCEAN;
        }
        sm_blink(u->x, u->y, (uint8_t)(oc > 0 ? SM_OCEAN : SM_LAND));
    }
    g_d.blink_phases++;
}

/* BlinkActiveUnitUntilInput(civ, unit)'s entry: the DOS loop's phase A at once (R:0866:0B75) */
static void blink_start(const ObsProbe *p)
{
    int civ = arg16(p, 0);
    int unit = arg16(p, 1);
    int x = -1;
    int y = -1;
    if (civ < 0 || civ > 7 || unit < 0 || unit > UNIT_END_OF_TURN) {
        return;
    }
    if (unit < UNIT_END_OF_TURN) {
        uint8_t r[3];
        if (g_q.read(VA_UNITS + 0x600u * (uint32_t)civ + 12u * (uint32_t)unit, r, sizeof r) != sizeof r) {
            g_d.bad_read++;
            return;
        }
        x = r[1];                                      /* +1 x, +2 y (11C0:0ED7) */
        y = r[2];
    }
    pdos_ub_start(civ, unit, x, y, p->t_us);
    g_d.blink_starts++;
    blink_show(PDOS_UB_A);
}

/* the core's loop has ended (its exit's DrawUnit, or the function's exit): the DOS loop's last phase B, then none */
static void blink_end(void)
{
    if (!pdos_ub()->active) {
        return;
    }
    blink_show(PDOS_UB_B);
    pdos_ub_stop();
}

void pdos_aplay_advance(uint64_t now_us)
{
    if (pdos_ub()->active && pdos_ub_update(now_us, g_q.modal() != 0)) {
        blink_show(pdos_ub()->phase);
    }
}

/* ---- the play palette's return (draft B 5.5 item 2, decision 5) ------------------------------------------ */
int pdos_aplay_back_file(int government, int modern)
{
    Run q;
    int i;
    int k;
    memset(&q, 0, sizeof q);
    q.modern = modern != 0;
    machine_open(0);
    mw16(DS, 0xD7EEu, 0);
    mw16(DS, 0xDEFCu, government);
    run_on(&q, PDOS_RC_SP, 0x02381BEBu, 0u, NULL, 0);      /* as far as the picture's name */
    for (i = 0; i < PDOS_F_COUNT && q.name[0] != '\0'; i++) {
        const char *n = pdos_pins[i].name;
        for (k = 0; n[k] != '\0' && n[k] == (q.name[k] >= 'a' && q.name[k] <= 'z' ? q.name[k] - 32 : q.name[k]); k++) {
        }
        if (n[k] == '\0' && q.name[k] == '\0') {
            return i;
        }
    }
    return -1;                                             /* not a DOS file */
}

void pdos_aplay_palette_back(void)
{
    PdosDac target;
    PdosDac *dac = &pdos_ma()->dac;
    const PdosPic *sp256;
    const PdosPic *back;
    int ok = 1;
    int16_t human = rd16s(VA_HUMAN, &ok);
    int16_t gov;
    int modern = 0;
    int file;
    int i;
    if (pdos_ega_active()) {
        g_d.pal_ega++;                         /* OPT-GFX-EGA-04: R:0238:1BF2..1C93, palette only: returns at once */
        return;
    }
    if (!ok || human < 0 || human > 7) {
        g_d.pal_none++;
        return;
    }
    /* OB1 (R:0238:1C11..1C46): DGROUP:DEFC[civ] is the government (GetCourtStyle 1160:3487's rule); the modern
     * variant after advance 14h (PlayerKnowsAdvance 1170:3196: never for player 0) */
    gov = rd16s(VA_GOVERNMENT + 2u * (uint32_t)human, &ok);
    if (human != 0) {
        uint16_t w = rd16(VA_KNOWN_ADV + 10u * (uint32_t)human + 2u * (ADVANCE_MODERN / 16), &ok);
        modern = (w >> (ADVANCE_MODERN % 16)) & 1;
    }
    file = pdos_aplay_back_file(gov, modern);
    sp256 = g_pic(PDOS_F_SP256_PAL);
    back = file >= 0 ? g_pic(file) : NULL;
    if (!ok || sp256 == NULL || back == NULL) {
        g_d.pal_none++;
        return;
    }
    memset(&target, 0, sizeof target);
    pdos_recipe_play(&target, sp256, back);
    for (i = 0; i < 256; i++) {
        if ((i < 0x60 || i > 0x7F) && memcmp(target.v[i], dac->v[i], 3u) != 0) {
            break;
        }
    }
    if (i == 256) {
        g_d.pal_same++;                        /* the play palette already shows it (the cycled slots aside) */
        return;
    }
    pdos_play_back(pdos_play(), dac, sp256, back);
    g_d.pal_back++;
}

/* ---- the macros (7.3) ------------------------------------------------------------------------------------- */
static int port_hwnd(uint32_t port, uint16_t *key)
{
    int ok = 1;
    uint16_t h = port != 0u ? rd16(port, &ok) : 0u;        /* WindowPort +0 hwnd */
    if (!ok || h == 0u) {
        return 0;
    }
    *key = h;
    return 1;
}

static int t_port_arg(const ObsProbe *p, uint8_t *kind, uint16_t *key, void *ctx)
{
    (void)ctx;
    *kind = PDOS_SK_WINDOW;
    return port_hwnd(arg32(p, 0), key);                    /* DrawSmTiles, RedrawSmMap, RedrawStatusWindow (port) */
}

static int t_small_map(const ObsProbe *p, uint8_t *kind, uint16_t *key, void *ctx)
{
    (void)p;
    (void)ctx;
    *kind = PDOS_SK_WINDOW;
    return port_hwnd(VA_WORLD_MAP_PORT, key);              /* PlotSmMapSquare: g_worldMapWindowPort.hdc */
}

static int t_status(const ObsProbe *p, uint8_t *kind, uint16_t *key, void *ctx)
{
    (void)p;
    (void)ctx;
    *kind = PDOS_SK_WINDOW;
    return port_hwnd(VA_STATUS_PORT, key);                 /* the panels' CopyPortToWindow to the Status window */
}

static int t_palace(const ObsProbe *p, uint8_t *kind, uint16_t *key, void *ctx)
{
    return g_open_st > 0 ? t_status(p, kind, key, ctx) : 0;  /* only the Status window's palace */
}

/* ---- extension D7n: the nuclear explosion's surfaces, S (the frame drawn, 11B8:0E3D..0E73) and Wn (its window
 * copy, 11B8:0E91): dropped for the DOS rule set, so neither the core's frames nor a stale scratch reach Wn_dos ---- */
static int t_nuke_scratch(const ObsProbe *p, uint8_t *kind, uint16_t *key, void *ctx)
{
    int ok = 1;
    uint16_t h = rd16(VA_SCRATCH_BITMAP, &ok);
    (void)p;
    (void)ctx;
    if (!ok || h == 0u) {
        return 0;
    }
    *kind = PDOS_SK_BITMAP;
    *key = h;
    return 1;
}

static int t_nuke_map(const ObsProbe *p, uint8_t *kind, uint16_t *key, void *ctx)
{
    (void)p;
    (void)ctx;
    *kind = PDOS_SK_WINDOW;
    return port_hwnd(VA_MAP_WINDOW_PORT, key);
}
/* ---- end of extension D7n ---- */

#define DOS_ONLY PDOS_RSBIT(PDOS_RS_DOS)
static const PdosMacro g_macros[] = {
    {OBS_P_DrawSmTiles, 0u, PDOS_MAC_DROP, DOS_ONLY, t_port_arg, NULL, NULL, NULL},
    {OBS_P_RedrawSmMap, 0u, PDOS_MAC_DROP, DOS_ONLY, t_port_arg, NULL, NULL, NULL},
    {OBS_P_PlotSmMapSquare, 0u, PDOS_MAC_DROP, DOS_ONLY, t_small_map, NULL, NULL, NULL},
    {OBS_P_RedrawStatusWindow, 0u, PDOS_MAC_DROP, DOS_ONLY, t_port_arg, NULL, NULL, NULL},
    {OBS_P_DrawStatusCivPanels, 0u, PDOS_MAC_DROP, DOS_ONLY, t_status, NULL, NULL, NULL},
    {OBS_P_DrawMiniPalace, 0u, PDOS_MAC_DROP, DOS_ONLY, t_palace, NULL, NULL, NULL},
    {OBS_P_DrawUnitInfoPanel, 0u, PDOS_MAC_DROP, DOS_ONLY, t_status, NULL, NULL, NULL},
    {OBS_P_AnimateNuclearExplosion, 0u, PDOS_MAC_DROP, DOS_ONLY, t_nuke_scratch, NULL, NULL, NULL},   /* D7n */
    {OBS_P_AnimateNuclearExplosion, 0u, PDOS_MAC_DROP, DOS_ONLY, t_nuke_map, NULL, NULL, NULL},       /* D7n */
};

/* ---- the run ------------------------------------------------------------------------------------------------ */
static void elem_remove(int i)
{
    if (g_el[i].set) {
        pdos_compose_elem_remove(g_el[i].e.id, PDOS_CV_A);
        g_d.elem_removes++;
    }
    memset(&g_el[i], 0, sizeof g_el[i]);
}

void pdos_aplay_reset(void)
{
    if (g_q.read == NULL) {
        pdos_aplay_set_query(NULL);
    }
    elem_remove(0);
    elem_remove(1);
    elem_remove(2);                                        /* extension D7n */
    if (g_nks_init) {
        pdos_surf_free(&g_nks);
    }
    memset(&g_nks, 0, sizeof g_nks);
    g_nks_init = 0;
    memset(&g_nk, 0, sizeof g_nk);
    g_nk.cell = -1;
    if (g_sms_init) {
        pdos_surf_free(&g_sms);
    }
    if (g_col_init) {
        pdos_surf_free(&g_col);
    }
    host_free(g_col_was);                                  /* PERF-68 */
    g_col_was = NULL;
    g_col_was_n = 0u;
    host_free(g_mem);
    g_mem = NULL;
    memset(&g_sms, 0, sizeof g_sms);
    memset(&g_col, 0, sizeof g_col);
    g_sms_init = 0;
    g_col_init = 0;
    memset(&g_d, 0, sizeof g_d);
    memset(&g_sm, 0, sizeof g_sm);
    memset(&g_st, 0, sizeof g_st);
    memset(&g_un, 0, sizeof g_un);
    memset(&g_pst, 0, sizeof g_pst);
    memset(&g_pun, 0, sizeof g_pun);
    memset(&g_plot, 0, sizeof g_plot);
    memset(&g_zoom, 0, sizeof g_zoom);                     /* extension MZW: the map side sets it again */
    g_open_st = g_open_un = g_open_pal = g_open_rsw = 0;
    g_pal_x = 0;
    g_bmp = 0u;
    pdos_ub_reset();                                       /* extension DBL */
    (void)pdos_shadow_macros("aplay", g_macros, (int)(sizeof g_macros / sizeof g_macros[0]));
}

void pdos_aplay_on_probe(const ObsProbe *p)
{
    int ok = 1;
    if (p->phase == OBS_ENTER) {
        switch (p->id) {
        case OBS_P_DrawStatusCivPanels:
            memset(&g_pst, 0, sizeof g_pst);
            g_open_st++;
            g_bmp = rd16(VA_STATUS_BACK_BMP, &ok);
            break;
        case OBS_P_DrawMiniPalace:
            g_open_pal++;
            g_pal_x = arg16(p, 2);                         /* DrawMiniPalace(civ, count, x, y) */
            break;
        case OBS_P_DrawUnitInfoPanel:
            memset(&g_pun, 0, sizeof g_pun);
            g_pun.civ = arg16(p, 0);                       /* DrawUnitInfoPanel(civ, unit) */
            g_pun.unit = arg16(p, 1);
            g_pun.eot_colour = 0u;
            g_open_un++;
            g_bmp = rd16(VA_STATUS_BACK_BMP, &ok);
            break;
        case OBS_P_RedrawStatusWindow:
            g_open_rsw++;
            break;
        case OBS_P_DrawTile:
            nuke_tile(p);                                  /* extension D7n: the explosion's frame */
            tile(p);
            break;
        case OBS_P_AnimateNuclearExplosion:
            nuke_enter();                                  /* extension D7n */
            break;
        case OBS_P_CopyPortToWindow:
            nuke_copy(p);                                  /* extension D7n: the frame reaches the window */
            break;
        case OBS_P_PlotSmMapSquare:
            g_plot.set = 1;                                /* PlotSmMapSquare(x, y, colour) */
            g_plot.x = arg16(p, 0);
            g_plot.y = arg16(p, 1);
            g_plot.colour = (uint8_t)(arg16(p, 2) & 0xFF);
            g_plot.ra = p->ra;
            break;
        case OBS_P_RestoreMapAfterDialog:
            pdos_aplay_palette_back();                                /* decision 5: the trigger of R:0238:1BEB */
            if (pdos_ega_active() && pdos_fx_exit_pending() >= 0) {
                /* OPT-GFX-EGA-04: on EGA no return fades (R:0238:1B56, R:0238:1C93): the scene's kind taken as none */
                pdos_fx_exit_set(PDOS_EXIT_NONE);
            }
            /* extension D7a (decision 3, ruling 3): the N scene that ended named its exit kind; its fade-in starts
               here, after the play palette was set (pdos_fx.h).  The scene's DAC is the N machine's */
            (void)pdos_fx_return(&pdos_ma()->dac, &pdos_mn()->dac, p->t_us);
            break;
        case OBS_P_BlinkActiveUnitUntilInput:
            blink_start(p);                                /* extension DBL */
            break;
        case OBS_P_DrawUnit:
            if (p->ra == RA_BLINK_END_UNIT) {
                blink_end();                               /* extension DBL: the loop ended; the core redraws */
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
    case OBS_P_DrawSmTiles:
        OBS_AT_EXIT(OBS_P_DrawSmTiles);
        sm_draw();
        break;
    case OBS_P_PlotSmMapSquare:
        OBS_AT_EXIT(OBS_P_PlotSmMapSquare);
        sm_plot();
        break;
    case OBS_P_DrawMiniPalace:
        OBS_AT_EXIT(OBS_P_DrawMiniPalace);
        g_open_pal = g_open_pal > 0 ? g_open_pal - 1 : 0;
        break;
    case OBS_P_DrawStatusCivPanels:
        OBS_AT_EXIT(OBS_P_DrawStatusCivPanels);
        g_open_st = g_open_st > 0 ? g_open_st - 1 : 0;
        g_pst.peace = rd16s(VA_PEACE, &ok);
        g_pst.valid = 1u;
        g_st = g_pst;
        status_draw();
        break;
    case OBS_P_DrawUnitInfoPanel:
        OBS_AT_EXIT(OBS_P_DrawUnitInfoPanel);
        g_open_un = g_open_un > 0 ? g_open_un - 1 : 0;
        unit_commit();
        status_draw();
        break;
    case OBS_P_RedrawStatusWindow:
        OBS_AT_EXIT(OBS_P_RedrawStatusWindow);
        g_open_rsw = g_open_rsw > 0 ? g_open_rsw - 1 : 0;
        status_draw();
        break;
    case OBS_P_BlinkActiveUnitUntilInput:
        OBS_AT_EXIT(OBS_P_BlinkActiveUnitUntilInput);
        blink_end();                                       /* extension DBL ("End of Turn": the function's exit) */
        break;
    case OBS_P_AnimateNuclearExplosion:
        OBS_AT_EXIT(OBS_P_AnimateNuclearExplosion);
        nuke_exit(p);                                      /* extension D7n: the element gone, the map palette back */
        break;
    default:
        break;
    }
}

/* extension D7n: `opaque` (0: index 0 transparent, the explosion's cells) */
static void elem_set(int i, uint16_t hwnd, PdosSurf *s, const PdosAplayWnd *w, uint8_t k, uint8_t opaque)
{
    PdosElem e;
    int j;
    memset(&e, 0, sizeof e);
    e.id = hwnd;
    e.canvas = PDOS_CV_A;
    e.s = s;
    e.x = w->cx;
    e.y = w->cy;
    e.k = k;
    e.opaque = opaque;                                     /* 1: index 0 is the play palette's black */
    e.visible = 1u;
    e.rgb8 = NULL;                                         /* the play palette (5.5) */
    e.nclip = w->nvis;
    for (j = 0; j < w->nvis && j < PDOS_CLIP_MAX; j++) {
        e.clip[j] = w->vis[j];
    }
    e.nexcl = w->nexcl;
    for (j = 0; j < w->nexcl && j < PDOS_EXCL_MAX; j++) {
        e.excl[j] = w->excl[j];
    }
    if (g_el[i].set && g_el[i].e.id != e.id) {
        elem_remove(i);
    }
    if (!g_el[i].set || memcmp(&g_el[i].e, &e, sizeof e) != 0 || g_el[i].w != s->w || g_el[i].h != s->h) {
        if (pdos_compose_elem_set(&e) == 0) {
            g_el[i].set = 1;
            memcpy(&g_el[i].e, &e, sizeof e);              /* the padding too (the memcmp above) */
            g_el[i].w = s->w;
            g_el[i].h = s->h;
            g_d.elem_sets++;
        } else {
            memset(&g_el[i], 0, sizeof g_el[i]);
        }
    }
}

static int usable(const PdosAplayWnd *w)
{
    return w->shown && !w->iconic && w->cw > 0 && w->ch > 0 && w->nvis > 0;
}

void pdos_aplay_present(void)
{
    PdosAplayWnd w;
    int ok = 1;
    uint16_t h = rd16(VA_WORLD_MAP_PORT, &ok);
    if (ok && g_sm.valid && h != 0u && g_q.wnd(h, &w) && usable(&w)) {
        sm_size(w.cw, w.ch);
        elem_set(0, h, &g_sms, &w, 1u, 1u);                /* device pixels: the core's scale is in the drawing */
    } else {
        elem_remove(0);
    }
    ok = 1;
    h = rd16(VA_STATUS_PORT, &ok);
    if (ok && (g_st.valid || g_un.valid) && h != 0u && g_q.wnd(h, &w) && usable(&w)) {
        col_size(w.cw, w.ch);
        elem_set(1, h, &g_col, &w, 2u, 1u);                /* DOS resolution at 2x from the client's top-left (the
                                                            * PC-98's surface pixels at 1x: pdos_compose.h) */
    } else {
        elem_remove(1);
    }
    nuke_place();                                          /* extension D7n */
}

int pdos_aplay_ready(unsigned expected)
{
    return (!(expected&1u)||g_el[0].set)&&(!(expected&2u)||g_el[1].set);
}

/* ---- extension D7n: the nuclear explosion (row 110; BRIEF-d7 decision 11; SCENES-PLAY 7.5) -----------------
 * The DOS routine cuts cells from NUKE1.PIC, loaded with its palette, and shows them one by one, each drawn transparent
 * over the map, the rectangle restored after each; then R:0238:1BEB.  Decision 11: the core's frames, pace and position
 * (TC).  The core's frame n (11B8:0E50..0E6F) is the cell of the DOS routine's frame n; it is shown when its
 * CopyPortToWindow reaches the map window (11B8:0E91), at that call's
 * destination rectangle (the core's 88 x 88 square, WrapMapX(x - g_mapViewLeft) * 32 - g_mapScrollX - 28 and
 * (y - g_mapViewTop) * 32 - g_mapScrollY - 28), as the cell at 2x with index 0 transparent over the map element.
 * NUKE1's palette (G#28 on the play palette) comes with the first frame shown: DOS loads it just before its first
 * frame, while the core's 0AAh-tick wait (11B8:0DC2) lies between its own palette (11B8:0C8B) and its first frame.
 * At the exit the element goes and R:0238:1BEB (O22:0AEB) returns: the play palette (D6e's palette_back) faded in
 * from the scene's DAC (decision 3, ruling 3: PDOS_EXIT_1BEB). */
/* the explosion as the edition's own routine makes it (O22:0967; the PC-98's OVL22 1000:09F6): its cells' places in the
 * picture and the cell of each frame, from one run without a screen */
typedef struct NukeList {
    uint8_t ready;
    int ncells, nframes;
    int16_t size;                          /* a cell's side */
    int16_t x[64], y[64];
    uint8_t frame[64];
} NukeList;

static int nuke_hook(DosCpu *c, int kind, uint32_t v)
{
    NukeList *k = (NukeList *)c->ctx;
    int a[8];
    unsigned i;
    if (kind == DOSC_PROBE) {
        return 0;
    }
    if (v == 0x1AC301A0u) {
        dosc_ret(c, DOSC_FAR, 0u);
        c->sp = (uint16_t)(c->sp - c->ax);
        return 0;
    }
    for (i = 0u; i < 8u; i++) {
        a[i] = (int16_t)dosc_arg(c, DOSC_FAR, i);
    }
    dosc_ret(c, DOSC_FAR, 0u);
    c->ax = 0u;
    switch (v) {
    case 0x01A802A4u:                      /* shown at all */
    case 0x00000492u:
        c->ax = 1u;
        break;
    case 0x0000077Du:                      /* a cell cut: (page, x, y, w, h) */
        if (k->ncells < 64) {
            k->x[k->ncells] = (int16_t)a[1];
            k->y[k->ncells] = (int16_t)a[2];
            k->size = (int16_t)a[3];
            c->ax = (uint16_t)++k->ncells;
        }
        break;
    case 0x1A1B0392u:                      /* the PC-98's: a sprite of the file */
        if (k->ncells < 64) {
            c->ax = (uint16_t)++k->ncells;
        }
        break;
    case 0x00000797u:                      /* a frame: (port, x, y, cell) */
    case 0x00DC01F3u:
        if (k->nframes < 64 && a[3] > 0) {
            k->frame[k->nframes++] = (uint8_t)(a[3] - 1);
        }
        break;
    case 0x00DC0255u:                      /* the square saved and restored: (port, x, y, w, h, ..) */
        k->size = (int16_t)a[3];
        break;
    default:
        break;
    }
    return 0;
}

static const NukeList *nuke_list(int pc98)
{
    static NukeList l[2];
    NukeList *k = &l[pc98 != 0];
    if (!k->ready) {
        DosCpu c;
        k->ready = 1u;
        machine_open(pc98 != 0);
        memset(&c, 0, sizeof c);
        c.mem = g_mem;
        c.hook = nuke_hook;
        c.ctx = k;
        c.ds = c.es = c.ss = DS;
        c.sp = PDOS_RC_SP;
        dosc_push(&c, 0u);
        dosc_push(&c, 0u);
        dosc_enter(&c, pc98 ? CS_NUKE98 : CS_NUKE, pc98 ? 0x09F6u : 0x0967u, 1);
        (void)(pc98 ? rc_nuke98(&c) : rc_nuke(&c));
    }
    return k;
}

/* the cell of the core's frame n: the program's, its last run of cells again for the core's further frames */
static int nuke_cell(int n)
{
    const NukeList *k = nuke_list(pdos_mn()->p98);
    int more = k->nframes - k->ncells;
    if (n >= k->nframes) {
        if (more <= 0) {
            return -1;
        }
        n = k->ncells + (n - k->ncells) % more;
    }
    return k->frame[n];
}

/* OPT-GFX-PC98-06 (docs/pc98-graphics-record.md 4.20): on the PC-98 driver OVL22  1000:09F6 draws
 * NUKE1.SPC's sprites in DOS's sequence over the saved square; no palette of its own, and its end sets the play palette at
 * once (1358:1DBC).  The cell is that sprite at the PC-98's resolution (k 2) in BASE's colours (PDOS_P98_MAP_DAC + c, as
 * the map's sprites), index 0 transparent; no palette is applied, so the exit has no return.  0 without the file or the
 * sprite. */
static int nuke98_cell(int cell)
{
    const int32_t n = nuke_list(1)->size;
    int32_t j;
    int32_t i;
    if (!g_nk.spc98_ok) {
        uint32_t len = 0u;
        const uint8_t *b = pdos_p98_file("NUKE1.SPC", &len);
        if (b == NULL || pdos_p98_spc_open(b, len, &g_nk.spc98) != PDOS_D_OK) {
            return 0;
        }
        g_nk.spc98_ok = 1u;
    }
    if (n <= 0 || cell < 0 || (uint32_t)cell >= g_nk.spc98.count) {
        return 0;
    }
    if (!g_nks_init) {
        pdos_surf_init(&g_nks, n, n, 0);
        g_nks_init = 1;
    } else if (g_nks.w != n || g_nks.h != n) {
        pdos_surf_resize(&g_nks, n, n);
    }
    g_nks.k = 2u;
    for (j = 0; j < n; j++) {
        memset(g_nks.px + (size_t)j * (size_t)g_nks.stride, 0, (size_t)n);
    }
    pdos_p98_spc_draw(&g_nk.spc98, (uint32_t)cell, g_nks.px, g_nks.stride, n, n, 0, 0);   /* 1000:0AF0 */
    for (j = 0; j < n; j++) {
        uint8_t *row = g_nks.px + (size_t)j * (size_t)g_nks.stride;
        for (i = 0; i < n; i++) {
            if (row[i] != 0u) {
                row[i] = (uint8_t)(row[i] + PDOS_P98_MAP_DAC);
            }
        }
    }
    pdos_surf_dirty(&g_nks, 0, 0, n, n);
    return 1;
}

static const PdosPic *nuke_pic(void)
{
    const PdosPic *pic = g_pic(PDOS_F_NUKE1_PIC);
    const NukeList *k = nuke_list(0);
    int i;
    if (pic == NULL || pic->px == NULL) {
        return NULL;
    }
    for (i = 0; i < k->ncells; i++) {
        if (pic->w < k->x[i] + k->size || pic->h < k->y[i] + k->size) {
            return NULL;
        }
    }
    return pic;
}

static void nuke_enter(void)
{
    if (g_nk.open) {
        elem_remove(2);                                    /* a nested entry: the open one ends */
    }
    memset(&g_nk, 0, sizeof g_nk);
    g_nk.open = 1u;
    g_nk.cell = -1;
    g_d.nukes++;
}

static void nuke_tile(const ObsProbe *p)
{
    if (!g_nk.open || p->ra != RA_NUKE_TILE) {
        return;
    }
    g_nk.cell = (int16_t)nuke_cell(g_nk.frames);
    if (g_nk.frames < 0x7FFF) {
        g_nk.frames++;
    }
}

static void nuke_copy(const ObsProbe *p)
{
    const PdosPic *pic;
    int ok = 1;
    uint32_t r;
    int16_t x;
    int16_t y;
    int32_t sx;
    int32_t sy;
    int32_t j;
    const NukeList *k;
    if (!g_nk.open || p->ra != RA_NUKE_COPY || g_nk.cell < 0) {
        return;
    }
    r = arg32(p, 6u);                                      /* CopyPortToWindow(src, dst, srcRect, dstRect) */
    x = rd16s(r, &ok);
    y = rd16s(at(r, 2u), &ok);
    if (r == 0u || !ok) {
        g_d.nuke_unread++;
        return;
    }
    if (pdos_mn()->p98) {
        if (!nuke98_cell(g_nk.cell)) {
            g_d.nuke_pic_missing++;                        /* OPT-GFX-PC98-06: NUKE1.SPC or its sprite missing */
            return;
        }
        g_nk.x = x;
        g_nk.y = y;
        g_nk.shown = 1u;
        g_d.nuke_frames++;
        nuke_place();
        return;
    }
    pic = nuke_pic();
    k = nuke_list(0);
    if (pic == NULL || g_nk.cell >= k->ncells) {
        g_d.nuke_pic_missing++;
        return;
    }
    if (!g_nks_init) {
        pdos_surf_init(&g_nks, k->size, k->size, 0);
        g_nks_init = 1;
    } else if (g_nks.w != k->size || g_nks.k != 1u) {
        pdos_surf_resize(&g_nks, k->size, k->size);   /* after the PC-98's cell (OPT-GFX-PC98-06) */
    }
    g_nks.k = 1u;
    sx = k->x[g_nk.cell];
    sy = k->y[g_nk.cell];
    for (j = 0; j < k->size; j++) {
        memcpy(g_nks.px + (size_t)j * (size_t)g_nks.stride, pic->px + (size_t)(sy + j) * (size_t)pic->w + (size_t)sx,
               (size_t)k->size);
        if (pdos_ega_active()) {
            /* OPT-GFX-EGA-04: on EGA the picture's page holds it as E#19 wrote it, through its E0 table */
            uint8_t *row = g_nks.px + (size_t)j * (size_t)g_nks.stride;
            int32_t i;
            for (i = 0; i < k->size; i++) {
                row[i] = pdos_ega_pic_px(pic, row[i], sx + i, sy + j);
            }
        }
    }
    pdos_surf_dirty(&g_nks, 0, 0, k->size, k->size);
    g_nk.x = x;
    g_nk.y = y;
    g_nk.shown = 1u;
    g_d.nuke_frames++;
    if (!g_nk.pal && !pdos_ega_active()) {               /* EGRAPHIC takes no M0 (OPT-GFX-EGA-04) */
        pdos_dac_load_m0(&pdos_ma()->dac, pic);           /* R:1FA1:0220 with its palette: G#28 */
        g_nk.pal = 1u;
        g_d.nuke_palettes++;
    }
    nuke_place();
}

static void nuke_place(void)
{
    PdosAplayWnd w;
    int ok = 1;
    uint16_t h;
    if (!g_nk.shown) {
        elem_remove(2);
        return;
    }
    h = rd16(VA_MAP_WINDOW_PORT, &ok);
    if (ok && h != 0u && g_q.wnd(h, &w) && usable(&w)) {
        w.cx += g_nk.x;                                    /* the core's rectangle in the map client */
        w.cy += g_nk.y;
        elem_set(2, PDOS_APLAY_NUKE_ID, &g_nks, &w, 2u, 0u);   /* DOS resolution at 2x, index 0 transparent */
    } else {
        elem_remove(2);
    }
}

static void nuke_exit(const ObsProbe *p)
{
    PdosDac scene;
    if (!g_nk.open) {
        return;
    }
    elem_remove(2);
    if (g_nk.pal) {
        scene = pdos_ma()->dac;                            /* NUKE1's colours as the scene left them */
        pdos_aplay_palette_back();                                    /* O22:0AEB R:0238:1BEB: the play palette */
        pdos_fx_exit_set(PDOS_EXIT_1BEB);
        (void)pdos_fx_return(&pdos_ma()->dac, &scene, p->t_us);   /* ruling 3: faded in from the scene's DAC */
        g_d.nuke_returns++;
    }
    memset(&g_nk, 0, sizeof g_nk);
    g_nk.cell = -1;
}

const PdosSurf *pdos_aplay_nuke_surf(void)
{
    return g_nks_init ? &g_nks : NULL;
}

/* the diag line (the harness's presentation-diag.log) */
static char g_line[640];

static size_t line_field(size_t at, const char *name, uint32_t v)
{
    char digits[10];
    size_t n = 0u;
    if (at + 1u < sizeof g_line) {
        g_line[at++] = ' ';
    }
    while (*name != '\0' && at + 1u < sizeof g_line) {
        g_line[at++] = *name++;
    }
    if (at + 1u < sizeof g_line) {
        g_line[at++] = ' ';
    }
    do {
        digits[n++] = (char)('0' + (int)(v % 10u));
        v /= 10u;
    } while (v != 0u && n < sizeof digits);
    while (n > 0u && at + 1u < sizeof g_line) {
        g_line[at++] = digits[--n];
    }
    g_line[at] = '\0';
    return at;
}

const char *pdos_aplay_diag_line(void)
{
    size_t at;
    memcpy(g_line, "aplay", 6u);
    at = 5u;
    at = line_field(at, "sm_draws", g_d.sm_draws);
    at = line_field(at, "sm_plots", g_d.sm_plots);
    at = line_field(at, "sm_hidden", g_d.sm_hidden);
    at = line_field(at, "status_draws", g_d.status_draws);
    at = line_field(at, "texts", g_d.texts);
    at = line_field(at, "texts_dropped", g_d.texts_dropped);
    at = line_field(at, "tiles_palace", g_d.tiles_palace);
    at = line_field(at, "tiles_icon", g_d.tiles_icon);
    at = line_field(at, "blinks", g_d.blinks);
    at = line_field(at, "pal_back", g_d.pal_back);
    at = line_field(at, "pal_same", g_d.pal_same);
    at = line_field(at, "pal_none", g_d.pal_none);
    at = line_field(at, "pal_ega", g_d.pal_ega);
    at = line_field(at, "bad_read", g_d.bad_read);
    at = line_field(at, "elem_sets", g_d.elem_sets);
    at = line_field(at, "elem_removes", g_d.elem_removes);
    at = line_field(at, "zoom_sets", g_d.zoom_sets);
    at = line_field(at, "blink_starts", g_d.blink_starts);
    at = line_field(at, "blink_phases", g_d.blink_phases);
    at = line_field(at, "blink_core", g_d.blink_core);
    at = line_field(at, "nukes", g_d.nukes);
    at = line_field(at, "nuke_frames", g_d.nuke_frames);
    at = line_field(at, "nuke_palettes", g_d.nuke_palettes);
    at = line_field(at, "nuke_returns", g_d.nuke_returns);
    at = line_field(at, "nuke_pic_missing", g_d.nuke_pic_missing);
    (void)line_field(at, "nuke_unread", g_d.nuke_unread);
    return g_line;
}
/* ---- end of extension D7n ---- */

/* ---- diagnostics and test seams --------------------------------------------------------------------- */
const PdosAplayDiag *pdos_aplay_diag(void)
{
    return &g_d;
}

const PdosAplaySm *pdos_aplay_sm(void)
{
    return &g_sm;
}

const PdosAplayStatus *pdos_aplay_status(void)
{
    return &g_st;
}

const PdosAplayUnit *pdos_aplay_unit(void)
{
    return &g_un;
}

const PdosSurf *pdos_aplay_sm_surf(void)
{
    return g_sms_init ? &g_sms : NULL;
}

const PdosSurf *pdos_aplay_status_surf(void)
{
    return g_col_init ? &g_col : NULL;
}
