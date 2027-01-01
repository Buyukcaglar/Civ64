/*
 * test_pdos_play.c - the class A play elements of extension D6e (present/dos/pdos_aplay.c; design
 * docs/verify/ext-d1-draft-B.md 12.1..12.4, 5.5 item 2, 15.1) and their rebase on extension MZW:
 *   - the small map drawn from a model (12.2): the image at the core's geometry (the view origin at the frame
 *     origin, scale 2), its east-west wrap copy, colour 0 outside the image, the bevel R:1D05:0A66 at the client's
 *     edges, the view frame's colour-15 outline R:1D05:0A05 one DOS pixel outside the core's frame; MZW: at map
 *     zoom -1 and +1 the outline around the zoom area (and its wrap copies) instead, the image unchanged;
 *     PlotSmMapSquare's square and its wrap rules (1210:0856..08CA); the colour mapping (PROF row 132);
 *   - the small map from the core's state at DrawSmTiles's exit: seen ocean 1, seen land 2, never seen 0, cities in
 *     their owner's main colour (a known size or the human's), the screen buffer's 16-bit offset wrap, a hidden
 *     World Map (its data's visible flag 0) drawing nothing; PlotSmMapSquare's exit from the core's system colour;
 *     the zoom area kept across DrawSmTiles; the element placed and removed (pdos_aplay_present);
 *   - the Status window (12.3): the status panel's lines captured from the core's TEXTOUTs into the Status back
 *     port (another bitmap's ignored), the mini palace's DrawTile handles by slot, the peace turns, the panel's sky
 *     11, peace bar 15 and ground line 2; the unit panel's lines, Veteran, the city's stored units and the stack
 *     ring in the core's order (bounded), "End of Turn" and the blink's colour (7 and 0);
 *   - the play palette's return at RestoreMapAfterDialog (5.5 item 2, OB1): the back file by government and the
 *     modern variant, applied once, then unchanged; no file for a style without one;
 *   - extension DBL (pdos_ublink.h; docs/ext-DBL-record.md): the blink's own clock (10 frames a phase, the grid's
 *     times, the hold of a modal loop and the new grid after it), "End of Turn" and the small-map square on that clock
 *     from BlinkActiveUnitUntilInput's entry to its end, the core's own blink drawing ignored meanwhile and applied
 *     again after it;
 *   - extension D7n (row 110, BRIEF-d7 decision 11): the nuclear explosion's element: NUKE1.PIC's cell of each core
 *     frame (n below 28, else 21 + n mod 7) shown at its CopyPortToWindow to the map window, at that call's rectangle
 *     in the map client at 2x with index 0 transparent (the A frame composed: the cell's colours, the core frame
 *     where it is 0, the client's clip); other call sites ignored; NUKE1's palette applied at the first frame shown;
 *     the DROP brackets on the scratch bitmap and the map window (the DOS rule set) for the function's duration; at
 *     the exit the element removed and the play palette's return R:0238:1BEB (PDOS_EXIT_1BEB, from the scene's DAC to
 *     SP256 with the back file's 128..255); a function that showed no frame changes no palette;
 *   - OPT-GFX-PC98-05 (docs/pc98-graphics-record.md 4.7): the PC-98 driver's World Map (D:1AE2's colours, a city's
 *     value kept, the bevel 2243:0A20(14, 15) and the view frame in colour 14, one pixel wide) and its column on a
 *     surface of k 2 (flat colour 2 panels with the bevel (2, 15), the sky, peace bar and ground lines, the lines'
 *     colours 15 and 0, the unit marks' letter and shadow, "End of Turn" in 13).
 * The emulated memory is the test's own (segments of synthetic bytes), every query is injected (PdosAplayQ and the
 * DOS words and main colours), the streams are synthetic ObsEvent / ObsProbe values (tests/pdos_obs.h).  The DOS
 * data is opened at run time from build\dosdata for the fonts, the palette files and the textures (no DOS byte is
 * held).  Usage: test_pdos_play <gamedata> <outdir>
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../platform/w16/host.h"
#include "../present/dos/pdos_aplay.h"
#include "../present/dos/pdos_assets.h"
#include "../present/dos/pdos_common.h"
#include "../present/dos/pdos_compose.h"
#include "../present/dos/pdos_ega.h"           /* OPT-GFX-EGA-04 */
#include "../present/dos/pdos_fx.h"            /* extension D7n: the return's fade */
#include "../present/dos/pdos_mach.h"
#include "../present/dos/pdos_p98.h"           /* OPT-GFX-PC98-06: NUKE1.SPC */
#include "../present/dos/pdos_p98st.h"
#include "../present/dos/pdos_pal.h"
#include "../present/dos/pdos_registry.h"
#include "../present/dos/pdos_shadow.h"
#include "../present/dos/pdos_ublink.h"
#include "../res/zip.h"
#include "headless/host_headless.h"
#include "pdos_check.h"
#include "pdos_obs.h"

/* the core's globals pdos_aplay.c reads (claude/src; core/gen/civ_layout.h) */
#define VA_WORLD_MAP_PORT 0x12B0001Cu
#define VA_STATUS_PORT 0x12B00034u
#define VA_SM_DATA 0x142048FAu
#define VA_SM_FRAME 0x1420B3CCu
#define VA_SM_SCALE 0x14100000u
#define VA_VIEW_TOP 0x1330400Eu
#define VA_VIEW_LEFT 0x13304010u
#define VA_VISIBILITY 0x13E8000Au
#define VA_VIEWER_MASK 0x140800CCu
#define VA_SCREEN_BUFFER 0x1420B394u
#define VA_TERRAIN_BY_COLOR 0x12D80000u
#define VA_CITIES 0x142054FCu
#define VA_UNITS 0x142062FCu
#define VA_UNIT_TYPES 0x14201A38u
#define VA_HUMAN 0x12D84300u
#define VA_PEACE 0x12D838F0u
#define VA_GOVERNMENT 0x12D83B8Au
#define VA_KNOWN_ADV 0x12D83F0Eu
#define VA_EGA_TO_SYS 0x12D845BEu
#define VA_STATUS_BACK_BMP 0x12D8459Au

/* the test's own handles and segments */
#define H_SM 0x0101u                       /* the World Map window */
#define H_STATUS 0x0202u                   /* the Status window */
#define H_SM_DATA 0x0303u                  /* g_hWorldMapWindowData's block */
#define BMP_STATUS 0x0777u                 /* the Status back port's bitmap */
#define BMP_OTHER 0x0888u
#define SCREEN 0x2000F000u                 /* g_lpScreenBuffer: offset F000h, so rows wrap at 64 KiB */
#define BLOCK 0x21000000u
#define STACK 0x22000100u                  /* the probes' arguments */
#define TEXTS 0x23000000u
#define RA_PLOT_CITY 0x11C01276u
/* extension D7n: the nuclear explosion (AnimateNuclearExplosion 11B8:0C3D) */
#define VA_MAP_WINDOW_PORT 0x12B00004u
#define VA_SCRATCH_BITMAP 0x12D844BEu
#define H_MAP 0x0404u                      /* the map window */
#define BMP_SCRATCH 0x0999u                /* g_offscreenPort's bitmap */
#define RA_NUKE_TILE 0x11B80E78u
#define RA_NUKE_COPY 0x11B80E96u
#define RA_NUKE_CALL 0x10501422u           /* the nuclear attack's call (1050:141D) */
#define NUKE_RECT 0x22000800u              /* the frame's window rectangle (the core's stack) */
#define MAP_X 400                          /* the map client at (400, 20), 600 x 400 */
#define MAP_Y 20

/* ---- the emulated memory: 64 KiB segments ---------------------------------------------------------------- */
#define NSEG 12
static struct {
    uint16_t seg;
    uint8_t mem[0x10000];
} g_seg[NSEG];
static int g_nseg;

static uint8_t *seg_mem(uint16_t seg, int make)
{
    int i;
    for (i = 0; i < g_nseg; i++) {
        if (g_seg[i].seg == seg) {
            return g_seg[i].mem;
        }
    }
    if (!make || g_nseg == NSEG) {
        return NULL;
    }
    g_seg[g_nseg].seg = seg;
    memset(g_seg[g_nseg].mem, 0, sizeof g_seg[g_nseg].mem);
    return g_seg[g_nseg++].mem;
}

static uint8_t *va(uint32_t v)
{
    return seg_mem((uint16_t)(v >> 16), 1) + (v & 0xFFFFu);
}

static void put8(uint32_t v, uint8_t x)
{
    *va(v) = x;
}

static void put16(uint32_t v, uint16_t x)
{
    va(v)[0] = (uint8_t)(x & 0xFFu);
    va(v)[1] = (uint8_t)(x >> 8);
}

static void put32(uint32_t v, uint32_t x)
{
    put16(v, (uint16_t)(x & 0xFFFFu));
    put16(v + 2u, (uint16_t)(x >> 16));
}

static uint32_t q_read(uint32_t vptr, void *dst, uint32_t n)
{
    uint32_t off = vptr & 0xFFFFu;
    uint8_t *m = seg_mem((uint16_t)(vptr >> 16), 0);
    if (m == NULL || off + n > 0x10000u) {
        return 0u;                             /* no such segment, or past its end (no carry) */
    }
    memcpy(dst, m + off, n);
    return n;
}

/* ---- the windows: the World Map at (0, 300) 160 x 100, the Status window at (200, 0) 160 x 330 ------------- */
static int g_sm_shown = 1;

static int q_wnd(uint16_t hwnd, PdosAplayWnd *o)
{
    memset(o, 0, sizeof *o);
    if (hwnd == H_SM) {
        o->shown = (uint8_t)g_sm_shown;
        o->cx = 0;
        o->cy = 300;
        o->cw = 160;
        o->ch = 100;
    } else if (hwnd == H_STATUS) {
        o->shown = 1u;
        o->cx = 200;
        o->cy = 0;
        o->cw = 160;
        o->ch = 330;
    } else if (hwnd == H_MAP) {                /* extension D7n */
        o->shown = 1u;
        o->cx = MAP_X;
        o->cy = MAP_Y;
        o->cw = 600;
        o->ch = 400;
    } else {
        return 0;
    }
    o->nvis = 1;
    o->vis[0].l = o->cx;
    o->vis[0].t = o->cy;
    o->vis[0].r = o->cx + o->cw;
    o->vis[0].b = o->cy + o->ch;
    return 1;
}

static int q_block(uint16_t h, uint32_t *base, uint32_t *size)
{
    if (h != H_SM_DATA) {
        return 0;
    }
    *base = BLOCK;
    *size = 0x40u;
    return 1;
}

/* the DOS words and main colours (no DOS byte: the test's own) */
static const uint8_t *t_word(int table, uint32_t i, uint32_t *len)
{
    static const char *eot[3] = {"EOT A", "EOT B", "EOT C"};
    const char *s = table == PDOS_T_UNIT_END_TURN && i < 3u ? eot[i] : table == PDOS_T_UNIT_VETERAN ? "VET" :
                    table == PDOS_T_UNIT_MORE ? "+" : NULL;
    *len = s != NULL ? (uint32_t)strlen(s) : 0u;
    return (const uint8_t *)s;
}

static uint16_t t_u16(int table, uint32_t i)
{
    return table == PDOS_T_CIV_MAIN_COLOUR ? (uint16_t)(0x40u + i) : 0u;
}

void pdos_aplay_test_assets(const uint8_t *(*word)(int table, uint32_t i, uint32_t *len),
                            const PdosPic *(*pic)(int file), uint16_t (*u16)(int table, uint32_t i));

/* ---- the probes and events ----------------------------------------------------------------------------- */
static uint64_t g_t;

static void probe(uint16_t id, int phase, uint32_t ra, const int16_t *args, int nargs)
{
    ObsProbe p = pdos_mkprobe(id, phase, ra, g_t += 50u);
    int i;
    for (i = 0; i < nargs; i++) {
        put16(STACK + 2u * (uint32_t)i, (uint16_t)args[i]);
    }
    p.arg_base = STACK;
    pdos_aplay_on_probe(&p);
}

static void call(uint16_t id, const int16_t *args, int nargs)
{
    probe(id, OBS_ENTER, 0x10000010u, args, nargs);
    probe(id, OBS_EXIT, 0x10000010u, args, nargs);
}

static uint32_t g_text_at;

static void textout(uint16_t hbmp, const char *s, uint32_t rgb)
{
    ObsDraw d;
    ObsEvent e = pdos_mkevent(OBS_DRAW, 0u, g_t += 10u);
    size_t n = strlen(s);
    memset(&d, 0, sizeof d);
    memcpy(va(TEXTS + g_text_at), s, n);
    d.op = OBS_OP_TEXTOUT;
    d.hdc = 0x55u;
    d.screen = 0u;
    d.hbmp = hbmp;
    d.text_rgb = rgb;
    d.text_vptr = TEXTS + g_text_at;
    d.text_len = (uint16_t)n;
    g_text_at += (uint32_t)n + 1u;
    e.u.draw = &d;
    pdos_aplay_on_event(&e);
}

/* ---- the pure drawing of the small map ------------------------------------------------------------------- */
static uint8_t px(const PdosSurf *s, int32_t x, int32_t y)
{
    return s->px[(size_t)y * (size_t)s->stride + (size_t)x];
}

static uint8_t pat(int x, int y)
{
    return (uint8_t)(1 + (x * 3 + y) % 3);
}

static void model(PdosAplaySm *m)
{
    int x;
    int y;
    memset(m, 0, sizeof *m);
    m->valid = 1u;
    for (y = 0; y < PDOS_APLAY_SM_H; y++) {
        for (x = 0; x < PDOS_APLAY_SM_W; x++) {
            m->img[y][x] = pat(x, y);
        }
    }
    m->scale = 2;
    m->fl = 66;                                 /* the image's origin (66 - 2 * 50, 40 - 2 * 16) = (-34, 8) */
    m->ft = 40;
    m->fr = 98;
    m->fb = 66;
    m->view_left = 50;
    m->view_top = 16;
}

static void test_render(void)
{
    PdosSurf s;
    PdosAplaySm m;
    uint8_t before[PDOS_APLAY_SM_H][PDOS_APLAY_SM_W];
    model(&m);
    pdos_surf_init(&s, 160, 100, 0);
    pdos_aplay_sm_render(&s, &m);
    CHECK(px(&s, 46, 60) == pat(40, 26) && px(&s, 47, 61) == pat(40, 26),
          "small map: square (40, 26) at (-34 + 80, 8 + 52), 2 x 2: %u", (unsigned)px(&s, 46, 60));
    CHECK(px(&s, 146, 48) == pat(10, 20), "small map: the wrap copy 160 to the right: square (10, 20) at x 146");
    CHECK(px(&s, 50, 4) == 0u, "small map: colour 0 above the image (rows 0..7)");
    CHECK(px(&s, 80, 0) == 8u && px(&s, 80, 99) == 15u && px(&s, 159, 50) == 8u && px(&s, 0, 50) == 15u &&
              px(&s, 80, 1) == 8u,
          "small map: the bevel R:1D05:0A66(0, 0, 79, 49, 15, 8): top %u bottom %u right %u left %u",
          (unsigned)px(&s, 80, 0), (unsigned)px(&s, 80, 99), (unsigned)px(&s, 159, 50), (unsigned)px(&s, 0, 50));
    CHECK(px(&s, 80, 38) == 15u && px(&s, 80, 39) == 15u && px(&s, 80, 66) == 15u && px(&s, 98, 50) == 15u &&
              px(&s, 64, 50) == 15u && px(&s, 65, 50) == 15u && px(&s, 80, 50) == pat(57, 21) &&
              px(&s, 66, 50) == pat(50, 21),
          "small map: the view frame's outline, colour 15, one DOS pixel outside the core's frame (66, 40)-(98, 66)");
    /* extension MZW: the zoom area instead of the core's frame */
    memcpy(before, m.img, sizeof before);
    m.zoomed = 1u;
    m.zl = 50;
    m.zt = 20;
    m.zr = 110;
    m.zb = 80;
    pdos_aplay_sm_render(&s, &m);
    CHECK(px(&s, 70, 18) == 15u && px(&s, 48, 50) == 15u && px(&s, 110, 50) == 15u && px(&s, 70, 80) == 15u &&
              px(&s, 64, 50) == pat(49, 21) && px(&s, 80, 38) == pat(57, 15) && px(&s, 98, 50) == pat(66, 21),
          "MZW: the outline around the zoom area (50, 20)-(110, 80); the core's frame shows the image");
    CHECK(memcmp(before, m.img, sizeof before) == 0, "MZW: the model's squares unchanged by the zoom area");
    m.zl = -10;                                 /* across the image's west edge: the copy 160 to the right */
    m.zr = 40;
    pdos_aplay_sm_render(&s, &m);
    CHECK(px(&s, 40, 50) == 15u && px(&s, 148, 50) == 15u && px(&s, 149, 50) == 15u && px(&s, 150, 50) != 15u,
          "MZW: the zoom area's wrap copy: the right edge at 40, the copy's left edge at 148..149");
    m.zoomed = 0u;
    pdos_aplay_sm_render(&s, &m);
    CHECK(px(&s, 64, 50) == 15u && px(&s, 48, 50) != 15u, "MZW: not zoomed: the core's frame again");
    /* PlotSmMapSquare's square (1210:0856..08CA) */
    pdos_aplay_sm_plot(&s, &m, 60, 20, 15u);
    CHECK(px(&s, 86, 48) == 15u && px(&s, 87, 49) == 15u, "PlotSmMapSquare: square (60, 20) at (86, 48)");
    pdos_aplay_sm_plot(&s, &m, 5, 20, 14u);
    CHECK(px(&s, 136, 48) == 14u && px(&s, 137, 49) == 14u,
          "PlotSmMapSquare: right edge below 0: 160 to the right (x 136)");
    m.fl = 100;
    m.view_left = 0;
    pdos_aplay_sm_plot(&s, &m, 79, 20, 13u);
    CHECK(px(&s, 98, 48) == 13u, "PlotSmMapSquare: right edge beyond 160: 160 to the left (x 98)");
    pdos_surf_free(&s);
    CHECK(pdos_aplay_sm_colour(6, 0) == 2u && pdos_aplay_sm_colour(1, 1) == 1u && pdos_aplay_sm_colour(15, 0) == 15u &&
              pdos_aplay_sm_colour(0, 1) == 0u && pdos_aplay_sm_colour(-1, 1) == 1u &&
              pdos_aplay_sm_colour(-1, 0) == 2u,
          "the small map's colours: EGA 6 land 2 (PROF row 132), 1, 15 and 0 kept, no EGA: ocean 1 or land 2");
}

/* ---- OPT-GFX-PC98-05: the PC-98 driver's World Map and column ------------------------------------------------ */
static uint8_t c98(int c)
{
    return (uint8_t)(16 + c);                   /* PDOS_P98_MAP_DAC + BASE.PIC's colour c */
}

/* the pixels of colour c in [l, r) x [t, b) */
static int count_px(const PdosSurf *s, int32_t l, int32_t t, int32_t r, int32_t b, uint8_t c)
{
    int n = 0;
    int32_t x;
    int32_t y;
    for (y = t; y < b; y++) {
        for (x = l; x < r; x++) {
            n += px(s, x, y) == c;
        }
    }
    return n;
}

static void test_render98(void)
{
    static const uint8_t c1ae2[4] = {0, 10, 8, 14};
    PdosSurf s;
    PdosSurf c;
    PdosAplaySm m;
    PdosAplayStatus st;
    PdosAplayUnit u;
    model(&m);
    m.p98 = 1u;
    m.img[26][40] = 0u;
    m.img[26][41] = 1u;
    m.img[26][42] = 2u;
    m.img[26][43] = 15u;
    m.img[26][44] = c98(4);
    pdos_surf_init(&s, 160, 100, 0);
    pdos_aplay_sm_render(&s, &m);
    CHECK(px(&s, 46, 60) == c98(0) && px(&s, 48, 60) == c98(10) && px(&s, 50, 61) == c98(8) &&
              px(&s, 52, 60) == c98(13) && px(&s, 54, 60) == c98(4),
          "PC-98 World Map: D:1AE2's unseen 0, ocean 10, land 8, the blink's 15 as 13; a city's value kept");
    CHECK(px(&s, 50, 4) == c98(0), "PC-98 World Map: colour 0 outside the image");
    CHECK(px(&s, 80, 0) == c98(15) && px(&s, 159, 50) == c98(15) && px(&s, 80, 99) == c98(14) &&
              px(&s, 0, 50) == c98(14) && px(&s, 0, 0) == c98(15) && px(&s, 159, 99) == c98(15) &&
              px(&s, 0, 99) == c98(14) && px(&s, 80, 1) != c98(15),
          "PC-98 World Map: the bevel 2243:0A20(14, 15), one pixel: top and right 15, bottom and left 14");
    CHECK(px(&s, 64, 50) == c98(14) && px(&s, 80, 38) == c98(14) && px(&s, 98, 50) == c98(14) &&
              px(&s, 80, 66) == c98(14) && px(&s, 65, 50) == c98(c1ae2[pat(49, 21)]) &&
              px(&s, 63, 50) == c98(c1ae2[pat(48, 21)]) && px(&s, 99, 50) == c98(c1ae2[pat(66, 21)]) &&
              px(&s, 80, 39) == c98(c1ae2[pat(57, 15)]),
          "PC-98 World Map: the view frame 2243:09B8 in 14, two pixels left of and above the core's frame, at its right "
          "and bottom edges, one pixel wide");
    pdos_aplay_sm_plot(&s, &m, 60, 20, 15u);
    CHECK(px(&s, 86, 48) == c98(13) && px(&s, 87, 49) == c98(13), "PC-98 World Map: a plotted 15 as 13");
    pdos_surf_free(&s);

    pdos_surf_init(&c, 2 * 100, 2 * 165, 0);
    c.k = 2u;
    memset(&st, 0, sizeof st);
    st.valid = 1u;
    st.peace = 10;
    st.nlines = 2u;
    snprintf(st.line[0], sizeof st.line[0], "%s", "4000 BC");
    snprintf(st.line[1], sizeof st.line[1], "%s", "50$ 5.4.1");
    memset(&u, 0, sizeof u);
    u.valid = 1u;
    u.civ = 1;
    u.unit = 0;
    u.human = 1;
    u.nstack = 1u;
    u.stack[0].type = 0;
    u.stack[0].flags = 1u;                      /* sentried: 'S' */
    u.stack[0].goto_x = 0xFFu;
    pdos_aplay_status_render(&c, pdos_ma(), &st, &u);
    CHECK(px(&c, 0, 0) == c98(15) && px(&c, 80, 0) == c98(15) && px(&c, 159, 40) == c98(15) &&
              px(&c, 159, 77) == c98(15) && px(&c, 0, 77) == c98(2) && px(&c, 1, 1) == c98(2) &&
              px(&c, 170, 10) == c98(2),
          "PC-98 status panel: flat 2, the bevel (0, 0, 159, 77, 2, 15), colour 2 beyond the column");
    CHECK(px(&c, 6, 4) == c98(5) && px(&c, 45, 7) == c98(5) && px(&c, 46, 4) == c98(9) && px(&c, 6, 8) == c98(9) &&
              px(&c, 153, 24) == c98(9) && px(&c, 6, 25) == c98(8) && px(&c, 153, 26) == c98(8) &&
              px(&c, 6, 27) == c98(2) && px(&c, 5, 25) == c98(2),
          "PC-98 status panel: the sky 9, the peace bar 5 (4n wide), the ground lines 8 at y 25 and 26");
    CHECK(count_px(&c, 1, 46, 159, 62, c98(15)) > 0 && count_px(&c, 1, 62, 159, 77, c98(0)) > 0 &&
              count_px(&c, 1, 30, 159, 46, c98(15)) == 0,
          "PC-98 status panel: the year in 15 at y 46, the treasury in 0 at y 62, no population line");
    CHECK(px(&c, 10, 78) == c98(15) && px(&c, 159, 200) == c98(15) && px(&c, 0, 200) == c98(2) &&
              px(&c, 10, 329) == c98(2),
          "PC-98 unit panel: from y 78 to the bottom, the bevel (2, 15)");
    CHECK(count_px(&c, 18, 100, 40, 118, c98(9)) > 0 && count_px(&c, 18, 100, 40, 118, c98(1)) > 0,
          "PC-98 unit marks: the sentry's 'S' at (x + 10, y + 10) in 9 (civilization 1) with its shadow in 1");
    u.unit = 0x80;
    u.eot_colour = 7u;
    pdos_aplay_status_render(&c, pdos_ma(), &st, &u);
    CHECK(count_px(&c, 0, 132, 160, 148, c98(13)) > 0 && count_px(&c, 0, 156, 160, 180, c98(0)) > 0,
          "PC-98 unit panel: \"End of Turn\" in 13 (phase A) at y 132, the other lines in 0");
    pdos_surf_free(&c);
}

/* ---- the core's state ---------------------------------------------------------------------------------- */
static void core_state(void)
{
    int x;
    int y;
    int i;
    put16(VA_WORLD_MAP_PORT, H_SM);
    put16(VA_STATUS_PORT, H_STATUS);
    put16(VA_SM_DATA, H_SM_DATA);
    put8(BLOCK + 0x2Cu, 1u);                    /* the data's visible flag (1210:0A00) */
    put16(VA_SM_FRAME, 66u);
    put16(VA_SM_FRAME + 2u, 40u);
    put16(VA_SM_FRAME + 4u, 98u);
    put16(VA_SM_FRAME + 6u, 66u);
    put16(VA_SM_SCALE, 2u);
    put16(VA_VIEW_LEFT, 50u);
    put16(VA_VIEW_TOP, 16u);
    put16(VA_VIEWER_MASK, 0x0002u);
    put16(VA_HUMAN, 1u);
    put16(VA_PEACE, 10u);
    put32(VA_SCREEN_BUFFER, SCREEN);
    put16(VA_TERRAIN_BY_COLOR + 2u * 5u, 10u);  /* map colour 5: ocean */
    put16(VA_TERRAIN_BY_COLOR + 2u * 6u, 3u);   /* map colour 6: land */
    put16(VA_STATUS_BACK_BMP, BMP_STATUS);
    for (i = 0; i < 16; i++) {
        put8(VA_EGA_TO_SYS + (uint32_t)i, (uint8_t)(0x30 + i));
    }
    for (y = 0; y < 50; y++) {
        for (x = 0; x < 80; x++) {
            /* 11E8:0DF3: the offset wraps at 64 KiB (rows 13 onward begin below F000h) */
            put8((SCREEN & 0xFFFF0000u) | ((SCREEN + (uint32_t)y * 320u + (uint32_t)x) & 0xFFFFu),
                 (uint8_t)((x + y) % 2 != 0 ? 5 : 6));
            put8(VA_VISIBILITY + (uint32_t)(x * 50 + y),
                 (uint8_t)(x >= 10 && x < 70 && y >= 5 && y < 45 ? 0x02 : 0x04));
        }
    }
    for (i = 0; i < 128; i++) {
        put8(VA_CITIES + 28u * (uint32_t)i + 6u, 0xFFu);   /* unused slots */
    }
    /* city 0 (30, 20) of civ 2, size known; city 1 (31, 21) of civ 3, not known; city 2 (32, 22) the human's */
    put8(VA_CITIES + 4u, 30u);
    put8(VA_CITIES + 5u, 20u);
    put8(VA_CITIES + 6u, 0u);
    put8(VA_CITIES + 8u, 3u);
    put8(VA_CITIES + 0x0Bu, 2u);
    put8(VA_CITIES + 0x1Au, 0x02u);             /* a stored unit of type 2 */
    put8(VA_CITIES + 0x1Bu, 0xFFu);
    put8(VA_CITIES + 28u + 4u, 31u);
    put8(VA_CITIES + 28u + 5u, 21u);
    put8(VA_CITIES + 28u + 6u, 0u);
    put8(VA_CITIES + 28u + 8u, 0u);
    put8(VA_CITIES + 28u + 0x0Bu, 3u);
    put8(VA_CITIES + 56u + 4u, 32u);
    put8(VA_CITIES + 56u + 5u, 22u);
    put8(VA_CITIES + 56u + 6u, 0u);
    put8(VA_CITIES + 56u + 8u, 0u);
    put8(VA_CITIES + 56u + 0x0Bu, 1u);
    for (i = 0; i < 28; i++) {
        put8(VA_UNIT_TYPES + 22u * (uint32_t)i + 2u, (uint8_t)(i == 4 ? 1 : 0));   /* type 4: air */
    }
}

static uint8_t want_square(int x, int y)
{
    if (x == 30 && y == 20) {
        return 0x42u;
    }
    if (x == 32 && y == 22) {
        return 0x41u;
    }
    if (!(x >= 10 && x < 70 && y >= 5 && y < 45)) {
        return 0u;
    }
    return (uint8_t)((x + y) % 2 != 0 ? 1 : 2);
}

static void test_small_map(void)
{
    const PdosAplaySm *m = pdos_aplay_sm();
    const PdosAplayDiag *d = pdos_aplay_diag();
    const PdosSurf *s;
    int bad = 0;
    int x;
    int y;
    int16_t args[3];
    put8(BLOCK + 0x2Cu, 0u);
    call(OBS_P_DrawSmTiles, NULL, 0);
    CHECK(d->sm_hidden == 1u && !m->valid && pdos_aplay_sm_surf() == NULL,
          "DrawSmTiles with the data's visible flag 0 (1210:0A00): nothing drawn");
    put8(BLOCK + 0x2Cu, 1u);
    call(OBS_P_DrawSmTiles, NULL, 0);
    for (y = 0; y < 50; y++) {
        for (x = 0; x < 80; x++) {
            bad += m->img[y][x] != want_square(x, y);
        }
    }
    CHECK(m->valid && d->sm_draws == 1u && bad == 0 && m->scale == 2 && m->fl == 66 && m->fb == 66 &&
              m->view_left == 50 && m->view_top == 16,
          "DrawSmTiles's exit: never seen 0, ocean 1, land 2 (through the screen buffer's 16-bit offset wrap), the "
          "known city in civ 2's main colour, the human's own; city 1 (not known) not shown (%d squares differ)", bad);
    s = pdos_aplay_sm_surf();
    CHECK(s != NULL && s->w == 160 && s->h == 100 && px(s, 46, 60) == want_square(40, 26),
          "the element's surface: the World Map's client 160 x 100, drawn from the model");
    pdos_aplay_present();
    CHECK(pdos_compose_elem_count(PDOS_CV_A) == 1 && d->elem_sets == 1u, "the small map's element on the A canvas");
    pdos_aplay_present();
    CHECK(d->elem_sets == 1u, "an unchanged present sets nothing");
    /* MZW: the zoom area */
    pdos_aplay_set_zoom_area(1, 50, 20, 110, 80);
    CHECK(d->zoom_sets == 1u && m->zoomed && m->zl == 50 && m->zb == 80 && px(s, 48, 50) == 15u &&
              px(s, 64, 50) == want_square(49, 21),
          "MZW: the zoom area set: the outline moved, the core's frame shows the squares");
    pdos_aplay_set_zoom_area(1, 50, 20, 110, 80);
    CHECK(d->zoom_sets == 1u, "MZW: the same area again: nothing");
    call(OBS_P_DrawSmTiles, NULL, 0);
    CHECK(m->zoomed && m->zl == 50 && d->sm_draws == 2u && px(s, 48, 50) == 15u,
          "MZW: DrawSmTiles keeps the zoom area");
    pdos_aplay_set_zoom_area(1, 60, 20, 60, 80);
    CHECK(!m->zoomed && d->zoom_sets == 2u && px(s, 64, 50) == 15u, "MZW: an empty area is no area: the core's frame");
    /* PlotSmMapSquare (x, y, colour): the core's system colour of EGA 15 */
    args[0] = 40;
    args[1] = 26;
    args[2] = 0x30 + 15;
    call(OBS_P_PlotSmMapSquare, args, 3);
    CHECK(d->sm_plots == 1u && m->img[26][40] == 15u && px(s, 46, 60) == 15u,
          "PlotSmMapSquare's exit: EGA 15 (the blink) in colour 15, the model follows");
    args[2] = 0x30 + 6;
    call(OBS_P_PlotSmMapSquare, args, 3);
    CHECK(m->img[26][40] == 2u && px(s, 46, 60) == 2u, "PlotSmMapSquare: EGA 6 land in colour 2");
    args[0] = 30;
    args[1] = 20;
    args[2] = 0x30 + 6;
    probe(OBS_P_PlotSmMapSquare, OBS_ENTER, RA_PLOT_CITY, args, 3);
    probe(OBS_P_PlotSmMapSquare, OBS_EXIT, RA_PLOT_CITY, args, 3);
    CHECK(m->img[20][30] == 0x42u, "PlotSmMapSquare from MoveUnit 11C0:1276: the city's owner's main colour");
    g_sm_shown = 0;
    pdos_aplay_present();
    CHECK(pdos_compose_elem_count(PDOS_CV_A) == 0 && d->elem_removes == 1u, "the World Map hidden: element removed");
    g_sm_shown = 1;
}

/* ---- the Status window -------------------------------------------------------------------------------------- */
static int zeros(const PdosSurf *s, int32_t x0, int32_t y0, int32_t x1, int32_t y1)
{
    int n = 0;
    int32_t x;
    int32_t y;
    for (y = y0; y < y1 && y < s->h; y++) {
        for (x = x0; x < x1 && x < s->w; x++) {
            n += px(s, x, y) == 0u;
        }
    }
    return n;
}

static void test_status(void)
{
    const PdosAplayStatus *st = pdos_aplay_status();
    const PdosAplayUnit *u = pdos_aplay_unit();
    const PdosAplayDiag *d = pdos_aplay_diag();
    const PdosSurf *s;
    PdosSurf *page2 = &pdos_ma()->page[2];
    int16_t a[5];
    int i;
    /* the texture copies the A machine's page 2: colour 9 there, so the panels' black texts show */
    memset(page2->px, 9, (size_t)page2->stride * (size_t)page2->h);
    probe(OBS_P_DrawStatusCivPanels, OBS_ENTER, 0x10000010u, NULL, 0);
    textout(BMP_STATUS, "1,000,000", 0u);
    textout(BMP_OTHER, "elsewhere", 0u);
    textout(BMP_STATUS, "3600 BC", 0u);
    textout(BMP_STATUS, "50 5.3.2", 0u);
    a[0] = 1;
    a[1] = 3;
    a[2] = 20;
    a[3] = 60;
    probe(OBS_P_DrawMiniPalace, OBS_ENTER, 0x10000010u, a, 4);      /* DrawMiniPalace(civ, count, x, y) */
    a[0] = 0x0501;
    a[1] = 0;
    a[2] = 0;
    a[3] = 20;
    a[4] = 56;
    probe(OBS_P_DrawTile, OBS_ENTER, 0x10000010u, a, 5);            /* DrawTile(h, port, x, y, transparent) */
    a[0] = 0x0502;
    a[3] = 48;
    probe(OBS_P_DrawTile, OBS_ENTER, 0x10000010u, a, 5);
    a[0] = 0x0503;
    a[3] = 10;
    probe(OBS_P_DrawTile, OBS_ENTER, 0x10000010u, a, 5);
    probe(OBS_P_DrawMiniPalace, OBS_EXIT, 0x10000010u, NULL, 0);
    probe(OBS_P_DrawStatusCivPanels, OBS_EXIT, 0x10000010u, NULL, 0);
    CHECK(st->valid && st->nlines == 3 && strcmp(st->line[0], "1,000,000") == 0 &&
              strcmp(st->line[1], "3600 BC") == 0 &&
              strcmp(st->line[2], "50 5.3.2") == 0 && st->peace == 10,
          "DrawStatusCivPanels: the three lines into the Status back port (another bitmap's ignored), peace %d",
          (int)st->peace);
    CHECK(st->palace[0] == 0x0501u && st->palace[2] == 0x0502u && st->palace[1] == 0u && d->tiles_palace == 2u,
          "DrawMiniPalace: the DrawTile handles by slot (x - x0) / 14 (1088:1D1A), one left of x0 ignored");
    s = pdos_aplay_status_surf();
    CHECK(s != NULL && s->w == 80 && s->h == 165 && d->status_draws == 1u,
          "the DOS column of a 160 x 330 client: 80 x 165 (Choice B18)");
    if (s != NULL) {
        CHECK(px(s, 40, 8) == 11u && px(s, 10, 2) == 15u && px(s, 30, 2) == 11u && px(s, 40, 13) == 2u,
              "the status panel: the sky 11, the peace bar 2 n wide in 15 (n 10), the ground line 2: %u %u %u %u",
              (unsigned)px(s, 40, 8), (unsigned)px(s, 10, 2), (unsigned)px(s, 30, 2), (unsigned)px(s, 40, 13));
    }
    pdos_aplay_present();
    CHECK(pdos_compose_elem_count(PDOS_CV_A) == 2, "both elements on the A canvas");
    /* the unit panel: civ 1's unit 3 (veteran, on city 0's square), the ring 3 -> 7 -> 9 -> 3 */
    put8(VA_UNITS + 0x600u + 36u, 0x20u);
    put8(VA_UNITS + 0x600u + 36u + 1u, 30u);
    put8(VA_UNITS + 0x600u + 36u + 2u, 20u);
    put8(VA_UNITS + 0x600u + 36u + 3u, 0u);
    put8(VA_UNITS + 0x600u + 36u + 6u, 0xFFu);
    put8(VA_UNITS + 0x600u + 36u + 0x0Au, 7u);
    put8(VA_UNITS + 0x600u + 84u, 0x08u);
    put8(VA_UNITS + 0x600u + 84u + 3u, 4u);
    put8(VA_UNITS + 0x600u + 84u + 6u, 0xFFu);
    put8(VA_UNITS + 0x600u + 84u + 0x0Au, 9u);
    put8(VA_UNITS + 0x600u + 108u, 0x01u);
    put8(VA_UNITS + 0x600u + 108u + 3u, 1u);
    put8(VA_UNITS + 0x600u + 108u + 6u, 12u);
    put8(VA_UNITS + 0x600u + 108u + 0x0Au, 3u);
    a[0] = 1;
    a[1] = 3;
    probe(OBS_P_DrawUnitInfoPanel, OBS_ENTER, 0x10000010u, a, 2);
    textout(BMP_STATUS, "Roman", 0u);
    textout(BMP_STATUS, "Settlers", 0u);
    textout(BMP_STATUS, "Veteran", 0u);
    textout(BMP_STATUS, "Moves: 1", 0u);
    textout(BMP_STATUS, "Rome", 0u);
    textout(BMP_STATUS, "(Grassland)", 0u);
    probe(OBS_P_DrawUnitInfoPanel, OBS_EXIT, 0x10000010u, a, 2);
    CHECK(u->valid && u->civ == 1 && u->unit == 3 && u->human == 1 && u->nlines == 6 && u->veteran &&
              strcmp(u->line[3], "Moves: 1") == 0,
          "DrawUnitInfoPanel: the six lines, Veteran from the unit's flag 20h");
    CHECK(u->ngarrison == 1 && u->garrison[0].type == 2 && u->garrison[0].flags == 8u && u->nstack == 2 &&
              u->stack[0].type == 4 && u->stack[0].flags == 8u && u->stack[0].domain == 1u && u->stack[1].type == 1 &&
              u->stack[1].flags == 1u && u->stack[1].goto_x == 12u && d->status_draws == 2u,
          "the city's stored unit (fortified), then the stack ring in the core's order: %d garrison, %d stack",
          (int)u->ngarrison, (int)u->nstack);
    CHECK(s != NULL && zeros(s, 4, 41, 40, 48) > 0 && zeros(s, 74, 157, 82, 165) == 0,
          "the unit panel's first line drawn at DOS (4, 99); no \"+\" while the stack fits");
    /* a ring that never returns to the unit: bounded */
    for (i = 10; i < 12; i++) {
        put8(VA_UNITS + 0x600u + 12u * (uint32_t)i + 3u, 1u);
        put8(VA_UNITS + 0x600u + 12u * (uint32_t)i + 0x0Au, (uint8_t)(i == 10 ? 11 : 10));
    }
    put8(VA_UNITS + 0x600u + 36u + 0x0Au, 10u);
    probe(OBS_P_DrawUnitInfoPanel, OBS_ENTER, 0x10000010u, a, 2);
    probe(OBS_P_DrawUnitInfoPanel, OBS_EXIT, 0x10000010u, a, 2);
    CHECK(u->nstack == PDOS_APLAY_STACK, "a ring that never returns: %d units at most", (int)u->nstack);
    CHECK(s != NULL && zeros(s, 74, 157, 82, 165) > 0,
          "the stack beyond the panel: \"+\" (DGROUP:20F1) at (74, the bottom - 8) (R:0403:44F1)");
    /* end of turn and the blink */
    a[0] = 1;
    a[1] = 0x80;
    call(OBS_P_DrawUnitInfoPanel, a, 2);
    CHECK(u->valid && u->unit == 0x80 && u->eot_colour == 0u, "DrawUnitInfoPanel(civ, 80h): End of Turn");
    textout(BMP_STATUS, "End of Turn", 0x00FFFF00u);
    CHECK(u->eot_colour == 7u && d->blinks == 1u, "the blink shown (yellow): colour 7");
    textout(BMP_STATUS, "End of Turn", 0u);
    CHECK(u->eot_colour == 0u && d->blinks == 2u, "the blink hidden (black): colour 0");
    a[0] = -1;
    a[1] = 0;
    call(OBS_P_DrawUnitInfoPanel, a, 2);
    CHECK(u->valid && u->civ == -1, "DrawUnitInfoPanel(-1, 0): a blank panel");
}

/* ---- extension DBL: the blink on the DOS game's own clock (pdos_ublink.h) ------------------------------------- */
static int g_modal;

static int t_modal(void)
{
    return g_modal;
}

static void test_ub_clock(void)
{
    PdosGrid g;
    g.t0_us = 1000000u;
    CHECK(pdos_frame_us(&g, PDOS_UB_PHASE_FRAMES) - g.t0_us == 142678u &&
              pdos_frame_us(&g, 2u * PDOS_UB_PHASE_FRAMES) - g.t0_us == 285355u,
          "DOS clock: 10 frames of 17,024 PIT clocks end at +142,678 us, 20 at +285,355 us (R:0866:0C0E, 0CCC)");
    CHECK(pdos_ub_phase_at(&g, g.t0_us) == PDOS_UB_A && pdos_ub_phase_at(&g, g.t0_us + 142677u) == PDOS_UB_A &&
              pdos_ub_phase_at(&g, g.t0_us + 142678u) == PDOS_UB_B &&
              pdos_ub_phase_at(&g, g.t0_us + 285354u) == PDOS_UB_B &&
              pdos_ub_phase_at(&g, g.t0_us + 285355u) == PDOS_UB_A && pdos_ub_phase_at(&g, 0u) == PDOS_UB_A,
          "the phase: A for frames 0..9, B for 10..19, A again (a time before the start: A)");
    CHECK(pdos_ub_next(&g, g.t0_us) == g.t0_us + 142678u && pdos_ub_next(&g, g.t0_us + 142678u) == g.t0_us + 285355u &&
              pdos_ub_next(&g, g.t0_us + 200000u) == g.t0_us + 285355u && pdos_ub_next(&g, 5u) == g.t0_us,
          "the next change of phase: +142,678, +285,355 us; before the start: the start");
    pdos_ub_reset();
    CHECK(!pdos_ub()->active && pdos_ub_update(g.t0_us, 0) == 0, "no blink: no phase");
    pdos_ub_start(1, 5, 40, 26, 2000000u);
    CHECK(pdos_ub()->active && pdos_ub()->phase == PDOS_UB_A && pdos_ub_update(2142677u, 0) == 0 &&
              pdos_ub_update(2142678u, 0) == 1 && pdos_ub()->phase == PDOS_UB_B,
          "start: phase A at once, B from +142,678 us");
    CHECK(pdos_ub_update(2150000u, 1) == 0 && pdos_ub()->held && pdos_ub_update(2400000u, 1) == 0 &&
              pdos_ub()->phase == PDOS_UB_B && pdos_ub_update(2500000u, 0) == 1 && pdos_ub()->phase == PDOS_UB_A &&
              pdos_ub()->grid.t0_us == 2500000u && !pdos_ub()->held && pdos_ub_update(2642678u, 0) == 1,
          "a modal loop holds phase B; its end starts the grid again with phase A (the DOS loop called again)");
    pdos_ub_stop();
    CHECK(!pdos_ub()->active && pdos_ub()->phase == PDOS_UB_NONE && pdos_ub_update(3000000u, 0) == 0,
          "stop: no phase");
    pdos_ub_reset();
}

static void args2(int16_t *a, int civ, int unit)
{
    a[0] = (int16_t)civ;
    a[1] = (int16_t)unit;
}

static void test_blink_eot(void)
{
    const PdosAplayUnit *u = pdos_aplay_unit();
    const PdosAplayDiag *d = pdos_aplay_diag();
    const PdosSurf *s = pdos_aplay_status_surf();
    uint8_t *pa = NULL;
    uint8_t *pb = NULL;
    size_t n = 0u;
    uint64_t t0;
    uint32_t blinks;
    uint32_t core;
    int16_t a[2];
    args2(a, 1, 0x80);
    call(OBS_P_DrawUnitInfoPanel, a, 2);
    CHECK(u->valid && u->unit == 0x80 && u->eot_colour == 0u && s != NULL, "DBL: End of Turn in the unit panel");
    if (s == NULL) {
        return;
    }
    n = (size_t)s->stride * (size_t)s->h;
    pa = (uint8_t *)malloc(n);
    pb = (uint8_t *)malloc(n);
    if (pa == NULL || pb == NULL) {
        free(pa);
        free(pb);
        return;
    }
    blinks = d->blinks;
    probe(OBS_P_BlinkActiveUnitUntilInput, OBS_ENTER, 0x10000010u, a, 2);
    t0 = g_t;
    memcpy(pa, s->px, n);
    CHECK(pdos_ub()->active && pdos_ub()->unit == 0x80 && pdos_ub()->grid.t0_us == t0 && u->eot_colour == 7u &&
              d->blink_starts == 1u,
          "DBL: BlinkActiveUnitUntilInput(civ, 80h)'s entry: phase A at once (R:0866:0B75), colour 7 (R:0866:0BC9)");
    core = d->blink_core;
    textout(BMP_STATUS, "End of Turn", 0u);
    textout(BMP_STATUS, "End of Turn", 0x00FFFF00u);
    CHECK(u->eot_colour == 7u && d->blink_core == core + 2u && d->blinks == blinks,
          "DBL: the core's own blink TEXTOUTs (11C0:1049, 117A) ignored during the DOS blink");
    pdos_aplay_advance(t0 + 142677u);
    CHECK(u->eot_colour == 7u, "DBL: phase A for 10 frames");
    pdos_aplay_advance(t0 + 142678u);
    memcpy(pb, s->px, n);
    CHECK(u->eot_colour == 0u && memcmp(pa, pb, n) != 0, "DBL: phase B from frame 10, colour 0 (R:0866:0C86)");
    pdos_aplay_advance(t0 + 285355u);
    CHECK(u->eot_colour == 7u && memcmp(pa, s->px, n) == 0, "DBL: phase A again from frame 20: the same picture");
    call(OBS_P_DrawUnitInfoPanel, a, 2);
    CHECK(u->eot_colour == 7u && memcmp(pa, s->px, n) == 0,
          "DBL: the panel drawn again during the blink keeps the DOS clock's phase");
    g_modal = 1;
    pdos_aplay_advance(t0 + 300000u);
    CHECK(u->eot_colour == 0u && pdos_ub()->held, "DBL: a menu tracked (a modal loop of the host): phase B held");
    pdos_aplay_advance(t0 + 700000u);
    CHECK(u->eot_colour == 0u, "DBL: still held");
    g_modal = 0;
    pdos_aplay_advance(t0 + 800000u);
    CHECK(u->eot_colour == 7u && pdos_ub()->grid.t0_us == t0 + 800000u,
          "DBL: the menu closed: phase A again, the grid from there (the DOS main loop calls the blink again)");
    pdos_aplay_advance(t0 + 800000u + 142678u);
    CHECK(u->eot_colour == 0u, "DBL: then phase B 10 frames later");
    pdos_aplay_advance(t0 + 800000u + 285355u);
    probe(OBS_P_BlinkActiveUnitUntilInput, OBS_EXIT, 0x10000010u, a, 2);
    CHECK(!pdos_ub()->active && u->eot_colour == 0u && memcmp(pb, s->px, n) == 0,
          "DBL: the function's exit ends the blink with phase B (the DOS loop ends after phase B, R:0866:0CD8)");
    textout(BMP_STATUS, "End of Turn", 0x00FFFF00u);
    CHECK(u->eot_colour == 7u && d->blinks == blinks + 1u, "DBL: outside the blink the core's TEXTOUTs apply again");
    textout(BMP_STATUS, "End of Turn", 0u);
    free(pa);
    free(pb);
}

static void test_blink_unit(void)
{
    const PdosAplaySm *m = pdos_aplay_sm();
    const PdosAplayDiag *d = pdos_aplay_diag();
    const PdosSurf *s = pdos_aplay_sm_surf();
    uint64_t t0;
    uint32_t core;
    uint32_t plots;
    int16_t a[3];
    /* civ 1's unit 5 at (40, 26): land (the screen buffer's colour 6); unit 6 at (41, 26): ocean (colour 5) */
    put8(VA_UNITS + 0x600u + 60u + 1u, 40u);
    put8(VA_UNITS + 0x600u + 60u + 2u, 26u);
    put8(VA_UNITS + 0x600u + 72u + 1u, 41u);
    put8(VA_UNITS + 0x600u + 72u + 2u, 26u);
    CHECK(m->valid && s != NULL, "DBL: the small map is drawn");
    if (s == NULL) {
        return;
    }
    args2(a, 1, 5);
    probe(OBS_P_BlinkActiveUnitUntilInput, OBS_ENTER, 0x10000010u, a, 2);
    t0 = g_t;
    CHECK(pdos_ub()->active && pdos_ub()->x == 40 && pdos_ub()->y == 26 && m->img[26][40] == 15u &&
              px(s, 46, 60) == 15u,
          "DBL: the unit's entry: its small-map square in colour 15 at once (R:0866:0BB1)");
    core = d->blink_core;
    plots = d->sm_plots;
    a[0] = 40;
    a[1] = 26;
    a[2] = 0x30 + 6;
    probe(OBS_P_PlotSmMapSquare, OBS_ENTER, 0x11C01145u, a, 3);
    probe(OBS_P_PlotSmMapSquare, OBS_EXIT, 0x11C01145u, a, 3);
    CHECK(m->img[26][40] == 15u && d->blink_core == core + 1u && d->sm_plots == plots,
          "DBL: the core's show plot (11C0:1140) ignored during the DOS blink");
    pdos_aplay_advance(t0 + 142678u);
    CHECK(m->img[26][40] == 2u && px(s, 46, 60) == 2u, "DBL: phase B: land in colour 2 (R:0866:0C5C..0C6E)");
    a[2] = 0x30 + 15;
    probe(OBS_P_PlotSmMapSquare, OBS_ENTER, 0x11C01014u, a, 3);
    probe(OBS_P_PlotSmMapSquare, OBS_EXIT, 0x11C01014u, a, 3);
    CHECK(m->img[26][40] == 2u && d->blink_core == core + 2u, "DBL: the core's hide plot (11C0:100F) ignored");
    pdos_aplay_advance(t0 + 285355u);
    CHECK(m->img[26][40] == 15u, "DBL: phase A again");
    args2(a, 1, 5);
    probe(OBS_P_DrawUnit, OBS_ENTER, 0x11C011DFu, a, 2);
    CHECK(!pdos_ub()->active && m->img[26][40] == 2u,
          "DBL: DrawUnit after the input (11C0:11DA): the blink ends with phase B");
    a[0] = 40;
    a[1] = 26;
    a[2] = 0x30 + 6;
    probe(OBS_P_PlotSmMapSquare, OBS_ENTER, 0x11C012AEu, a, 3);
    probe(OBS_P_PlotSmMapSquare, OBS_EXIT, 0x11C012AEu, a, 3);
    CHECK(d->sm_plots == plots + 1u && m->img[26][40] == 2u, "DBL: the core's plot after the blink (11C0:12A9) applies");
    args2(a, 1, 5);
    probe(OBS_P_BlinkActiveUnitUntilInput, OBS_EXIT, 0x10000010u, a, 2);
    CHECK(!pdos_ub()->active && m->img[26][40] == 2u, "DBL: the function's exit after the end: nothing");
    /* an ocean square's phase B */
    args2(a, 1, 6);
    probe(OBS_P_BlinkActiveUnitUntilInput, OBS_ENTER, 0x10000010u, a, 2);
    t0 = g_t;
    CHECK(m->img[26][41] == 15u, "DBL: unit 6's entry: colour 15");
    g_modal = 1;
    pdos_aplay_advance(t0 + 1000u);
    CHECK(m->img[26][41] == 1u, "DBL: held by a modal loop: phase B, ocean in colour 1");
    g_modal = 0;
    probe(OBS_P_BlinkActiveUnitUntilInput, OBS_EXIT, 0x10000010u, a, 2);
    CHECK(!pdos_ub()->active && m->img[26][41] == 1u, "DBL: the exit: phase B");
}

/* ---- extension D7n: the nuclear explosion (row 110) -------------------------------------------------------------- */
#define CORE_W 1000
#define CORE_H 430
static uint32_t g_core_px[CORE_W * CORE_H];

/* AnimateNuclearExplosion's probes, through the shadow engine too (the DROP brackets), as the profile orders them */
static void nprobe(uint16_t id, int phase, uint32_t ra)
{
    ObsProbe p = pdos_mkprobe(id, phase, ra, g_t += 50u);
    p.arg_base = STACK;
    if (phase == OBS_ENTER) {
        pdos_shadow_on_probe(&p);
        pdos_aplay_on_probe(&p);
    } else {
        pdos_aplay_on_probe(&p);
        pdos_shadow_on_probe(&p);
    }
}

/* one core frame: its DrawTile, then its CopyPortToWindow of (x, y, x + 88, y + 88) */
static void nuke_frame(int16_t x, int16_t y)
{
    put16(STACK, 0x0123u);                       /* DrawTile(handle, S, 0, 0, 0) */
    nprobe(OBS_P_DrawTile, OBS_ENTER, RA_NUKE_TILE);
    put16(NUKE_RECT, (uint16_t)x);
    put16(NUKE_RECT + 2u, (uint16_t)y);
    put16(NUKE_RECT + 4u, (uint16_t)(x + 88));
    put16(NUKE_RECT + 6u, (uint16_t)(y + 88));
    put32(STACK, 0x12D844A4u);                   /* CopyPortToWindow(&g_offscreenPort, &g_mapWindowPort, src, dst) */
    put32(STACK + 4u, VA_MAP_WINDOW_PORT);
    put32(STACK + 8u, NUKE_RECT + 8u);
    put32(STACK + 12u, NUKE_RECT);
    nprobe(OBS_P_CopyPortToWindow, OBS_ENTER, RA_NUKE_COPY);
    nprobe(OBS_P_CopyPortToWindow, OBS_EXIT, RA_NUKE_COPY);
}

/* the cell c of NUKE1.PIC equals the element's surface */
static int cell_is(const PdosPic *pic, int c)
{
    const PdosSurf *s = pdos_aplay_nuke_surf();
    int x;
    int y;
    if (s == NULL || s->w != 44 || s->h != 44) {
        return 0;
    }
    for (y = 0; y < 44; y++) {
        for (x = 0; x < 44; x++) {
            if (px(s, x, y) != pic->px[(size_t)(45 * (c / 7) + 1 + y) * pic->w + (size_t)(45 * (c % 7) + 1 + x)]) {
                return 0;
            }
        }
    }
    return 1;
}

static uint32_t xrgb(const uint8_t *rgb8, uint8_t i)
{
    return ((uint32_t)rgb8[3 * i] << 16) | ((uint32_t)rgb8[3 * i + 1] << 8) | (uint32_t)rgb8[3 * i + 2];
}

static void test_nuke(void)
{
    const PdosAplayDiag *d = pdos_aplay_diag();
    const PdosPic *pic = pdos_pic(PDOS_F_NUKE1_PIC);
    const PdosPic *sp256 = pdos_pic(PDOS_F_SP256_PAL);
    const PdosPic *back = pdos_pic(PDOS_F_BACK1M_PAL);
    const PdosFxReturnDiag *fd = pdos_fx_return_diag();
    PresentFrame core;
    const PresentFrame *f;
    PresentRect dmg;
    PresentRect all;
    PdosDac want;
    PdosDac scene;
    const uint8_t *rgb8;
    uint32_t gen = 0u;
    uint32_t taken0;
    int nel;
    int n;
    int i;
    int x;
    int y;
    int ok;
    int cells;
    if (pic == NULL || pic->px == NULL || sp256 == NULL || back == NULL) {
        CHECK(0, "D7n: NUKE1.PIC, SP256.PAL or back1m.pal not in the DOS copy");
        return;
    }
    put16(VA_MAP_WINDOW_PORT, H_MAP);
    put16(VA_SCRATCH_BITMAP, BMP_SCRATCH);
    put16(VA_GOVERNMENT + 2u, 2u);               /* back1m.pal again (test_palette left style 7) */
    nel = pdos_compose_elem_count(PDOS_CV_A);
    taken0 = fd->taken[PDOS_EXIT_1BEB];
    /* a function that shows no frame: no element, no palette */
    want = pdos_ma()->dac;
    nprobe(OBS_P_AnimateNuclearExplosion, OBS_ENTER, RA_NUKE_CALL);
    CHECK(d->nukes == 1u && (pdos_shadow_dropping(PDOS_SK_BITMAP, BMP_SCRATCH) & PDOS_RSBIT(PDOS_RS_DOS)) != 0u &&
              (pdos_shadow_dropping(PDOS_SK_WINDOW, H_MAP) & PDOS_RSBIT(PDOS_RS_DOS)) != 0u &&
              (pdos_shadow_dropping(PDOS_SK_WINDOW, H_MAP) & PDOS_RSBIT(PDOS_RS_WIN)) == 0u,
          "D7n: the entry: S and Wn dropped for the DOS rule set only");
    nprobe(OBS_P_AnimateNuclearExplosion, OBS_EXIT, RA_NUKE_CALL);
    CHECK(pdos_shadow_dropping(PDOS_SK_BITMAP, BMP_SCRATCH) == 0u &&
              pdos_shadow_dropping(PDOS_SK_WINDOW, H_MAP) == 0u &&
              d->nuke_frames == 0u && d->nuke_returns == 0u && pdos_compose_elem_count(PDOS_CV_A) == nel &&
              memcmp(want.v, pdos_ma()->dac.v, sizeof want.v) == 0 && fd->taken[PDOS_EXIT_1BEB] == taken0,
          "D7n: no frame shown: no element, the DAC unchanged, no return; the brackets closed");
    /* frames: DrawTile + CopyPortToWindow; the element at the rectangle, NUKE1's palette at the first */
    nprobe(OBS_P_AnimateNuclearExplosion, OBS_ENTER, RA_NUKE_CALL);
    put16(STACK, 0x0123u);
    nprobe(OBS_P_DrawTile, OBS_ENTER, 0x11C02F08u);   /* another call site's DrawTile and copy: not a frame */
    nprobe(OBS_P_CopyPortToWindow, OBS_ENTER, 0x11C02F40u);
    CHECK(d->nuke_frames == 0u && pdos_aplay_nuke_surf() == NULL, "D7n: other call sites ignored");
    pdos_dac_copy_range(&want, &pdos_ma()->dac, 0, 255);
    pdos_dac_load_m0(&want, pic);
    nuke_frame(100, 60);
    CHECK(d->nuke_frames == 1u && d->nuke_palettes == 1u && cell_is(pic, 0) &&
              pdos_compose_elem_count(PDOS_CV_A) == nel + 1 && memcmp(want.v, pdos_ma()->dac.v, sizeof want.v) == 0,
          "D7n: frame 0: cell 0, one element, NUKE1's palette (G#28) on the play palette");
    memset(&core, 0, sizeof core);
    memset(g_core_px, 0, sizeof g_core_px);
    core.w = CORE_W;
    core.h = CORE_H;
    core.px = g_core_px;
    all.l = 0;
    all.t = 0;
    all.r = CORE_W;
    all.b = CORE_H;
    for (i = 0; i < CORE_W * CORE_H; i++) {
        g_core_px[i] = 0x00010203u;              /* the core frame (the map element's place) */
    }
    pdos_compose_core_present(all);
    f = pdos_compose_frame(&core, &dmg);
    rgb8 = pdos_play_rgb8(pdos_play(), &pdos_ma()->dac, &gen);
    ok = f != NULL && f->w == CORE_W;
    cells = 0;
    for (y = 0; ok && y < 88; y++) {
        for (x = 0; ok && x < 88; x++) {
            uint8_t v = pic->px[(size_t)(1 + y / 2) * pic->w + (size_t)(1 + x / 2)];
            uint32_t got = f->px[(size_t)(MAP_Y + 60 + y) * CORE_W + (size_t)(MAP_X + 100 + x)];
            ok = got == (v != 0u ? xrgb(rgb8, v) : 0x00010203u);
            cells += v != 0u;
        }
    }
    CHECK(ok && cells > 0 && f->px[(size_t)(MAP_Y + 59) * CORE_W + (size_t)(MAP_X + 100)] == 0x00010203u &&
              f->px[(size_t)(MAP_Y + 60) * CORE_W + (size_t)(MAP_X + 188)] == 0x00010203u,
          "D7n: the A frame: the cell at 2x at the client + the rectangle, index 0 the frame beneath (%d pixels drawn)",
          cells);
    for (n = 1; n < 28; n++) {
        nuke_frame(100, 60);
    }
    CHECK(d->nuke_frames == 28u && cell_is(pic, 27), "D7n: frames 1..27: cells 1..27");
    nuke_frame(100, 60);
    ok = cell_is(pic, 21);
    for (n = 29; n < 35; n++) {
        nuke_frame(100, 60);
        ok = ok && cell_is(pic, 21 + n % 7);
    }
    CHECK(ok && d->nuke_palettes == 1u, "D7n: frames 28..34: cells 21..27 again (DOS's 35 steps); the palette once");
    for (n = 35; n < 63; n++) {
        nuke_frame(100, 60);
    }
    CHECK(d->nuke_frames == 63u && cell_is(pic, 21 + 62 % 7), "D7n: the core's 63 frames: frame 62 is cell 27");
    /* the edge: a rectangle outside the client's top-left is clipped to the client */
    nuke_frame(-28, -28);
    f = pdos_compose_frame(&core, &dmg);
    CHECK(f->px[(size_t)(MAP_Y + 10) * CORE_W + (size_t)(MAP_X - 1)] == 0x00010203u &&
              f->px[(size_t)(MAP_Y - 1) * CORE_W + (size_t)(MAP_X + 10)] == 0x00010203u,
          "D7n: clipped to the map client");
    /* the exit: the element gone, R:0238:1BEB from the scene's DAC to the play palette */
    scene = pdos_ma()->dac;
    nprobe(OBS_P_AnimateNuclearExplosion, OBS_EXIT, RA_NUKE_CALL);
    CHECK(pdos_compose_elem_count(PDOS_CV_A) == nel && d->nuke_returns == 1u &&
              fd->taken[PDOS_EXIT_1BEB] == taken0 + 1u && pdos_fx_return_active() &&
              memcmp(scene.v, pdos_ma()->dac.v, sizeof scene.v) == 0 &&
              pdos_shadow_dropping(PDOS_SK_WINDOW, H_MAP) == 0u,
          "D7n: the exit: the element removed, the return R:0238:1BEB started from the scene's DAC");
    (void)pdos_fx_return_run(&pdos_ma()->dac, g_t + 2000000u);
    memset(&want, 0, sizeof want);
    pdos_recipe_play(&want, sp256, back);
    ok = !pdos_fx_return_active();
    for (i = 0; ok && i < 256; i++) {
        ok = (i >= 0x60 && i <= 0x7F) || memcmp(want.v[i], pdos_ma()->dac.v[i], 3u) == 0;
    }
    CHECK(ok, "D7n: the fade's end: SP256.PAL with back1m.pal's 128..255 (the cycled slots aside)");
}

/* ---- OPT-GFX-PC98-06: the nuclear explosion on the PC-98 driver (docs/pc98-graphics-record.md 4.20) ------------ */
static int nz_read(void *ctx, const char *name, uint8_t *buf, uint32_t capacity)
{
    const ZipArchive *z = (const ZipArchive *)ctx;
    char err[300];
    int i = zip_find(z, name);
    if (i < 0) {
        return -1;
    }
    if (buf == NULL) {
        return (int)z->entries[i].usize;
    }
    if (capacity < z->entries[i].usize || zip_extract(z, (uint32_t)i, buf, err, sizeof err) != 0) {
        return -1;
    }
    return (int)z->entries[i].usize;
}

/* sprite c of NUKE1.SPC as the element's cell: 88 x 88, colour 0 transparent, 16 + c (BASE's colours over the map) */
static void nuke98_ref(const PdosP98Spc *spc, int c, uint8_t ref[88 * 88])
{
    int i;
    memset(ref, 0, 88u * 88u);
    pdos_p98_spc_draw(spc, (uint32_t)c, ref, 88, 88, 88, 0, 0);
    for (i = 0; i < 88 * 88; i++) {
        if (ref[i] != 0u) {
            ref[i] = (uint8_t)(ref[i] + 16u);
        }
    }
}

static int nuke98_is(const uint8_t ref[88 * 88])
{
    const PdosSurf *s = pdos_aplay_nuke_surf();
    int y;
    if (s == NULL || s->w != 88 || s->h != 88 || s->k != 2u) {
        return 0;
    }
    for (y = 0; y < 88; y++) {
        if (memcmp(s->px + (size_t)y * (size_t)s->stride, ref + 88 * y, 88u) != 0) {
            return 0;
        }
    }
    return 1;
}

static void test_nuke98(const char *gamedata)
{
    static uint8_t ref[88 * 88];
    const PdosAplayDiag *d = pdos_aplay_diag();
    const PdosFxReturnDiag *fd = pdos_fx_return_diag();
    char path[1100];
    char err[300];
    ZipArchive z;
    PdosP98Spc spc;
    PresentFrame core;
    const PresentFrame *f;
    PresentRect dmg;
    PresentRect all;
    PdosDac want;
    const uint8_t *rgb8;
    const uint8_t *b;
    const char *bad = NULL;
    uint8_t *zip = NULL;
    uint32_t len = 0u;
    uint32_t gen = 0u;
    uint32_t missing0;
    uint32_t frames0;
    uint32_t pals0;
    uint32_t rets0;
    uint32_t taken0;
    long n = 0;
    FILE *fp;
    int nel;
    int ok;
    int i;
    int x;
    int y;
    int cells = 0;
    int big = 0;
    put16(VA_MAP_WINDOW_PORT, H_MAP);
    put16(VA_SCRATCH_BITMAP, BMP_SCRATCH);
    pdos_mach_set_p98(pdos_mn(), 1);
    nel = pdos_compose_elem_count(PDOS_CV_A);
    want = pdos_ma()->dac;
    missing0 = d->nuke_pic_missing;
    frames0 = d->nuke_frames;
    pals0 = d->nuke_palettes;
    rets0 = d->nuke_returns;
    taken0 = fd->taken[PDOS_EXIT_1BEB];
    nprobe(OBS_P_AnimateNuclearExplosion, OBS_ENTER, RA_NUKE_CALL);
    nuke_frame(100, 60);
    nprobe(OBS_P_AnimateNuclearExplosion, OBS_EXIT, RA_NUKE_CALL);
    CHECK(d->nuke_pic_missing == missing0 + 1u && d->nuke_frames == frames0 && d->nuke_palettes == pals0 &&
              d->nuke_returns == rets0 && pdos_compose_elem_count(PDOS_CV_A) == nel &&
              memcmp(want.v, pdos_ma()->dac.v, sizeof want.v) == 0,
          "PC-98 nuke without the PC-98 store: the frame counted missing, nothing shown, no palette, no return");
    snprintf(path, sizeof path, "%s\\..\\pc98data\\Civ-PC98.zip", gamedata);
    fp = fopen(path, "rb");
    if (fp == NULL) {
        printf("SKIP: PC-98 nuke: no %s\n", path);
        pdos_mach_set_p98(pdos_mn(), 0);
        return;
    }
    if (fseek(fp, 0, SEEK_END) == 0 && (n = ftell(fp)) > 0 && fseek(fp, 0, SEEK_SET) == 0) {
        zip = (uint8_t *)malloc((size_t)n);
        if (zip != NULL && fread(zip, 1, (size_t)n, fp) != (size_t)n) {
            free(zip);
            zip = NULL;
        }
    }
    fclose(fp);
    if (zip == NULL || zip_open(&z, zip, (uint32_t)n, err, sizeof err) != 0 ||
        !pdos_p98_store_open(nz_read, &z, &bad)) {
        CHECK(0, "PC-98 nuke: %s opens as the PC-98 store (%s)", path, bad != NULL ? bad : "-");
        free(zip);
        pdos_mach_set_p98(pdos_mn(), 0);
        return;
    }
    b = pdos_p98_file("NUKE1.SPC", &len);
    ok = b != NULL && pdos_p98_spc_open(b, len, &spc) == PDOS_D_OK && spc.count == 28u;
    for (i = 0; ok && i < 28; i++) {
        uint16_t w = 0u;
        uint16_t h = 0u;
        pdos_p98_spc_size(&spc, (uint32_t)i, &w, &h);
        big += w > 88u || h > 88u;
    }
    CHECK(ok && big == 0, "PC-98 nuke: NUKE1.SPC holds 28 sprites, none over 88 x 88 (%u bytes)", len);
    if (!ok) {
        pdos_p98_store_close();
        zip_close(&z);
        free(zip);
        pdos_mach_set_p98(pdos_mn(), 0);
        return;
    }
    nprobe(OBS_P_AnimateNuclearExplosion, OBS_ENTER, RA_NUKE_CALL);
    nuke_frame(100, 60);
    nuke98_ref(&spc, 0, ref);
    CHECK(nuke98_is(ref) && d->nuke_frames == frames0 + 1u && d->nuke_palettes == pals0 &&
              pdos_compose_elem_count(PDOS_CV_A) == nel + 1 && memcmp(want.v, pdos_ma()->dac.v, sizeof want.v) == 0,
          "PC-98 nuke frame 0: NUKE1.SPC's sprite 0 at k 2 in 16 + c (OVL22 1000:0AF0), one element, no palette");
    memset(&core, 0, sizeof core);
    memset(g_core_px, 0, sizeof g_core_px);
    core.w = CORE_W;
    core.h = CORE_H;
    core.px = g_core_px;
    all.l = 0;
    all.t = 0;
    all.r = CORE_W;
    all.b = CORE_H;
    for (i = 0; i < CORE_W * CORE_H; i++) {
        g_core_px[i] = 0x00010203u;
    }
    pdos_compose_core_present(all);
    f = pdos_compose_frame(&core, &dmg);
    rgb8 = pdos_play_rgb8(pdos_play(), &pdos_ma()->dac, &gen);
    ok = f != NULL && f->w == CORE_W;
    for (y = 0; ok && y < 88; y++) {
        for (x = 0; ok && x < 88; x++) {
            uint8_t v = ref[88 * y + x];
            uint32_t got = f->px[(size_t)(MAP_Y + 60 + y) * CORE_W + (size_t)(MAP_X + 100 + x)];
            ok = got == (v != 0u ? xrgb(rgb8, v) : 0x00010203u);
            cells += v != 0u;
        }
    }
    CHECK(ok && cells > 0, "PC-98 nuke: the A frame: the sprite 1:1 at the client + the rectangle, 0 the frame beneath "
          "(%d pixels drawn)", cells);
    for (i = 1; i < 28; i++) {
        nuke_frame(100, 60);
    }
    nuke98_ref(&spc, 27, ref);
    ok = nuke98_is(ref);
    nuke_frame(100, 60);
    nuke98_ref(&spc, 21, ref);
    ok = ok && nuke98_is(ref);
    for (i = 29; i < 35; i++) {
        nuke_frame(100, 60);
    }
    nuke98_ref(&spc, 27, ref);
    CHECK(ok && nuke98_is(ref) && d->nuke_frames == frames0 + 35u,
          "PC-98 nuke: frames 27, 28 and 34 are sprites 27, 21 and 27 (i < 28 ? i : i - 7, 1000:0AD5..0AE5)");
    nprobe(OBS_P_AnimateNuclearExplosion, OBS_EXIT, RA_NUKE_CALL);
    CHECK(pdos_compose_elem_count(PDOS_CV_A) == nel && d->nuke_returns == rets0 && d->nuke_palettes == pals0 &&
              fd->taken[PDOS_EXIT_1BEB] == taken0 && !pdos_fx_return_active() &&
              memcmp(want.v, pdos_ma()->dac.v, sizeof want.v) == 0,
          "PC-98 nuke exit: the element removed; no return, the play palette as it was (1358:1DBC at once)");
    pdos_p98_store_close();
    zip_close(&z);
    free(zip);
    pdos_mach_set_p98(pdos_mn(), 0);
}

/* ---- the play palette's return ---------------------------------------------------------------------------------- */
static void test_palette(void)
{
    const PdosAplayDiag *d = pdos_aplay_diag();
    CHECK(pdos_aplay_back_file(0, 0) == PDOS_F_BACK0A_PAL && pdos_aplay_back_file(0, 1) == PDOS_F_BACK0M_PAL &&
              pdos_aplay_back_file(1, 0) == PDOS_F_BACK0A_PAL && pdos_aplay_back_file(2, 1) == PDOS_F_BACK1M_PAL &&
              pdos_aplay_back_file(3, 1) == PDOS_F_BACK3A_PAL && pdos_aplay_back_file(4, 0) == PDOS_F_BACK2A_PAL &&
              pdos_aplay_back_file(5, 1) == PDOS_F_BACK2M_PAL && pdos_aplay_back_file(6, 0) == PDOS_F_BACK3A_PAL &&
              pdos_aplay_back_file(6, 1) == -1,
          "OB1: back<g><a|m>.pal by GetCourtStyle's rule (3 alone, no back3m)");
    pdos_aplay_test_assets(t_word, NULL, t_u16);        /* the DOS data's palette files */
    put16(VA_GOVERNMENT + 2u, 2u);                       /* the human (civ 1): government 2 */
    put16(VA_KNOWN_ADV + 10u + 2u, 0x0010u);             /* advance 14h known: the modern variant */
    probe(OBS_P_RestoreMapAfterDialog, OBS_ENTER, 0x10981500u, NULL, 0);
    CHECK(d->pal_back == 1u && d->pal_none == 0u, "RestoreMapAfterDialog: SP256.PAL with back1m.pal (pal_back %u)",
          (unsigned)d->pal_back);
    probe(OBS_P_RestoreMapAfterDialog, OBS_ENTER, 0x10981500u, NULL, 0);
    CHECK(d->pal_back == 1u && d->pal_same == 1u, "again: the play palette already shows it (pal_same)");
    put16(VA_GOVERNMENT + 2u, 6u);
    probe(OBS_P_RestoreMapAfterDialog, OBS_ENTER, 0x10981500u, NULL, 0);
    CHECK(d->pal_none == 1u, "style 7 (government 6, modern): no such file, nothing");
    /* OPT-GFX-EGA-04: with the driver EGA the return is R:0238:1BF2..1C93's (palette only): nothing, and a scene's
     * exit kind starts no fade (R:0238:1B56) */
    {
        const PdosFxReturnDiag *fd = pdos_fx_return_diag();
        PdosDac a = pdos_ma()->dac;
        PdosDac n = pdos_mn()->dac;
        PdosDac e;
        uint32_t none0 = fd->taken[PDOS_EXIT_NONE];
        pdos_ega_select(1);
        e = pdos_ma()->dac;
        put16(VA_GOVERNMENT + 2u, 2u);
        pdos_fx_exit_set(PDOS_EXIT_1BEB);
        probe(OBS_P_RestoreMapAfterDialog, OBS_ENTER, 0x10981500u, NULL, 0);
        CHECK(d->pal_ega == 1u && d->pal_back == 1u && d->pal_same == 1u && d->pal_none == 1u &&
                  fd->taken[PDOS_EXIT_NONE] == none0 + 1u && !pdos_fx_return_active() && pdos_fx_exit_pending() < 0 &&
                  memcmp(e.v, pdos_ma()->dac.v, sizeof e.v) == 0,
              "EGA: RestoreMapAfterDialog sets no palette; the scene's 1BEB taken as no fade");
        pdos_ega_select(0);
        pdos_dac_copy_range(&pdos_ma()->dac, &a, 0, 255);
        pdos_dac_copy_range(&pdos_mn()->dac, &n, 0, 255);
    }
}

int main(int argc, char **argv)
{
    long live0;
    char dos[1100];
    char full[1100];
    PdosAplayQ q;
    if (argc < 3) {
        printf("usage: test_pdos_play <gamedata> <outdir>\n");
        return 2;
    }
    snprintf(dos, sizeof dos, "%s\\..\\dosdata", argv[1]);
    if (_fullpath(full, dos, sizeof full) != NULL) {
        snprintf(dos, sizeof dos, "%s", full);
    }
    if (hh_set_dos_source(dos) != 0 || pdos_assets_open() != PDOS_OK) {
        CHECK(0, "the DOS copy %s does not open: %s", dos, pdos_assets_message());
        return pdos_check_finish("test_pdos_play");
    }
    pdos_compose_reset();
    (void)pdos_mn();
    pdos_shadow_reset();
    live0 = hh_live_allocs;
    test_render();
    memset(&q, 0, sizeof q);
    q.read = q_read;
    q.wnd = q_wnd;
    q.block = q_block;
    q.modal = t_modal;                          /* extension DBL */
    pdos_aplay_set_query(&q);
    pdos_aplay_test_assets(t_word, NULL, t_u16);
    core_state();
    pdos_aplay_reset();
    test_small_map();
    test_status();
    test_render98();                            /* OPT-GFX-PC98-05 */
    test_ub_clock();                            /* extension DBL */
    test_blink_eot();
    test_blink_unit();
    test_palette();
    test_nuke();                                /* extension D7n */
    test_nuke98(argv[1]);                       /* OPT-GFX-PC98-06 */
    pdos_aplay_reset();
    pdos_aplay_set_query(NULL);
    pdos_aplay_test_assets(NULL, NULL, NULL);
    pdos_compose_reset();
    CHECK(pdos_compose_elem_count(PDOS_CV_A) == 0, "the elements removed at the reset");
    CHECK(hh_live_allocs == live0, "host allocations at the end: %ld", hh_live_allocs - live0);
    pdos_assets_close();
    return pdos_check_finish("test_pdos_play");
}
