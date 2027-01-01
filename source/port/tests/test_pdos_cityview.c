/*
 * test_pdos_cityview.c - the DOS city view, the founding scene and the city animations of extension D7e
 * (present/dos/pdos_scn_cityview.c; docs/verify/BRIEF-d7.md unit D7e, decisions 3 and 9, ruling 6;
 * docs/dos/SCENES-PLAY.md 7.2, 7.3, 7.4):
 *   - the listing's rules: the far table's rectangles and their conversion (O19:1606), the wonders' pictures and the
 *     big wonders' places (O19:0977..09CF), the house, building and road cuts (O19:137F), the road mask with its
 *     linear neighbour index (O19:0B0D..0B88), one cell's drawing with the stub roads and the improvement left out
 *     (O19:0BA9..0C93, 0FF4, 102E, 106C), the citizens (O19:111F), the founding's figures (O22:1042..107F), the
 *     animations' cuts, counters and figures (O19:167B, 18C1, 1AE1);
 *   - the scenes from a synthetic stream through the scene and shadow engines and the module: the view from the city
 *     screen (row 88 ready at its entry, the composition on page 1 and page 0 pixel for pixel, the HILL palette, the
 *     citizens, the cycling slot 4, the window and the port's bitmaps claimed and every core drawing absorbed, the
 *     end at the window's destruction: page 0 black, the play palette at once, no exit kind, the rows back); a new
 *     wonder (pass 1 without it, 60 frames, pass 2 and the dissolve; its end the exit kind 1BEB from the view's
 *     DAC); the founding (rows 109 and 25, the background
 *     and the strip, the steps' figures, the pointer hidden, the fade to black at the window's end, then the view -3
 *     after the fade with the HILL.PAL fade-in, one end); a founding cut short (no view: the exit kind 1BEB at once);
 *     the civil disorder and the invaders over a view -2 (row 112 or 111, the lower half and the figures per core
 *     frame, DAC FDh, the exit kind 1B44); an unreadable state;
 *   - OPT-GFX-PC98-04: the PC-98 edition's rules (docs/pc98-graphics-record.md 4.6): the cells' sprites and places,
 *     the big wonders, the citizens at the PC-98's numbers, the founding's formation, the animations' sprites,
 *     counters, ends and figures (the sprite files themselves: tests/test_pdos_p98.c).
 * The streams are synthetic ObsEvent / ObsProbe values (tests/pdos_obs.h), the emulated memory is a table of the
 * test's own and every query is injected (PdosShadowQ, PdosCityviewQ): no emulation runs.  The pictures, tables,
 * texts and the font are synthetic and hand-written; no DOS byte is held.
 * Usage: test_pdos_cityview <gamedata> <outdir>
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../present/dos/pdos_common.h"
#include "../present/dos/pdos_compose.h"
#include "../present/dos/pdos_draw.h"
#include "../present/dos/pdos_ega.h"
#include "../present/dos/pdos_font.h"
#include "../present/dos/pdos_fx.h"
#include "../present/dos/pdos_glyph.h"
#include "../present/dos/pdos_pal.h"
#include "../present/dos/pdos_prov.h"
#include "../present/dos/pdos_registry.h"
#include "../present/dos/pdos_replay.h"
#include "../present/dos/pdos_scene.h"
#include "../present/dos/pdos_scn_cityview.h"
#include "../present/dos/pdos_shadow.h"
#include "../present/dos/pdos_tl.h"
#include "pdos_check.h"
#include "pdos_obs.h"

/* the core's globals the module reads (pdos_scn_cityview.c; claude/src) */
#define VA_CITIES 0x142054FCu
#define VA_WONDER_CITY 0x12D8393Eu
#define VA_KNOWN_ADV 0x12D83F0Eu
#define VA_HUMAN 0x12D84300u
#define VA_SPECIALISTS 0x126000D4u
#define VA_HAPPY 0x126000DEu
#define VA_UNHAPPY 0x126000E0u

/* the call sites (return addresses) of the core's scene functions */
#define RA_ANY 0x10301234u                      /* a caller (ProcessCity's, the city screen's) */
#define RA_VIEW_DLG 0x11B00A3Bu
#define RA_VIEW_PIC 0x11B00AB5u
#define RA_VIEW_BITS 0x11B01026u
#define RA_VIEW_NAME 0x11B01068u
#define RA_VIEW_LINE 0x11B010ACu
#define RA_VIEW_COPY 0x11B010FEu
#define RA_VIEW_WAIT 0x11B01135u
#define RA_DIS_PIC 0x11B01FE6u
#define RA_DIS_PORT 0x11B02153u
#define RA_DIS_COPY 0x11B022C4u
#define RA_DIS_END 0x11B02324u
#define RA_CAP_PIC 0x11B01BAAu
#define RA_CAP_COPY 0x11B01EF4u
#define RA_FOUND_DLG 0x11B8150Du
#define RA_FOUND_HILL 0x11B8154Eu
#define RA_FOUND_SETTLERS 0x11B81561u
#define RA_FOUND_CAPTION 0x11B81698u
#define RA_FOUND_FIRST 0x11B816DCu
#define RA_FOUND_PORT 0x11B81714u
#define RA_FOUND_STEP 0x11B8181Du
#define RA_OTHER 0x10D01234u                    /* a call outside the scenes' segments */
#define RA_CITY_DLG 0x103000F8u                 /* ProcessCity's GR_DialogOpen (the city window) */

/* the test's own memory: the view's arguments (its frame: BP = ARGS - 6, the grid at BP - 110h), the nested calls'
 * arguments, the ports and the texts */
#define ARGS 0x30008000u
#define ARGS2 0x30009000u
#define GRID (ARGS - 6u - 0x110u)
#define PORT_VIEW 0x3000A000u
#define PORT_WORK 0x3000A100u
#define PORT_HILL 0x3000A200u
#define TEXT_NAME 0x3000B000u
#define TEXT_YEAR 0x3000B100u
#define TEXT_MSG 0x3000B200u
#define TEXT_CAPTION 0x3000B300u

#define WND 0x0148u                             /* the view's window (dialog 148) */
#define WND2 0x0158u                            /* another (the founding's, the next view's) */
#define WND_CITY 0x0168u                        /* the city screen's window (dialog 148 of ProcessCity) */
#define BMP 0x0B10u                             /* the view port's bitmap */
#define BMP2 0x0B20u                            /* its replacement */
#define BMP3 0x0B30u                            /* a work port's */
#define BMP_OTHER 0x0B90u                       /* a bitmap no scene names */

#define CITY 3
#define OWNER 2
#define HUMAN 1
#define W 320
#define H 200

/* ---- the emulated memory ------------------------------------------------------------------------------- */
#define NSEG 4
static const uint16_t g_sel[NSEG] = {0x1260u, 0x12D8u, 0x1420u, 0x3000u};
static uint8_t g_mem[NSEG][65536];
static int g_unreadable;

static uint8_t *seg_of(uint32_t vptr)
{
    int i;
    for (i = 0; i < NSEG; i++) {
        if (g_sel[i] == (uint16_t)(vptr >> 16)) {
            return g_mem[i];
        }
    }
    return NULL;
}

static uint32_t m_read(uint32_t vptr, void *dst, uint32_t n)
{
    uint8_t *s = seg_of(vptr);
    uint32_t i;
    if (s == NULL || g_unreadable) {
        return 0u;
    }
    for (i = 0u; i < n; i++) {
        ((uint8_t *)dst)[i] = s[(vptr + i) & 0xFFFFu];
    }
    return n;
}

static void w8(uint32_t vptr, uint8_t v)
{
    seg_of(vptr)[vptr & 0xFFFFu] = v;
}

static void w16(uint32_t vptr, uint16_t v)
{
    w8(vptr, (uint8_t)(v & 0xFFu));
    w8(vptr + 1u, (uint8_t)(v >> 8));
}

static void wstr(uint32_t vptr, const char *s)
{
    size_t i;
    for (i = 0u; i <= strlen(s); i++) {
        w8(vptr + (uint32_t)i, (uint8_t)s[i]);
    }
}

static void argw(uint32_t base, unsigned i, int v)
{
    w16(base + 2u * i, (uint16_t)(int16_t)v);
}

static void argp(uint32_t base, unsigned i, uint32_t vptr)
{
    w16(base + 2u * i, (uint16_t)(vptr & 0xFFFFu));
    w16(base + 2u * i + 2u, (uint16_t)(vptr >> 16));
}

/* ---- the synthetic pictures and tables ------------------------------------------------------------------ */
static PdosPic g_pic[16];
static uint8_t g_pic_px[16][W * H];
static PdosPic g_hill_pal;
static int g_no_pic;

static const int g_files[] = {PDOS_F_HILL_PIC, PDOS_F_CITYPIX1_PIC, PDOS_F_CITYPIX2_PIC, PDOS_F_CITYPIX3_PIC,
                              PDOS_F_WONDERS_PIC, PDOS_F_WONDERS2_PIC, PDOS_F_POP_PIC, PDOS_F_SETTLERS_PIC,
                              PDOS_F_INVADERS_PIC, PDOS_F_INVADER2_PIC, PDOS_F_INVADER3_PIC, PDOS_F_RIOT_PIC,
                              PDOS_F_RIOT2_PIC, PDOS_F_LOVE1_PIC, PDOS_F_LOVE2_PIC};
#define NPICS ((int)(sizeof g_files / sizeof g_files[0]))

static int pic_index(int file)
{
    int i;
    for (i = 0; i < NPICS; i++) {
        if (g_files[i] == file) {
            return i;
        }
    }
    return -1;
}

/* every picture: a value per pixel, 0 (transparent) at every eleventh diagonal step */
static uint8_t pv(int k, int x, int y)
{
    return (uint8_t)(((x * 7 + y * 3 + k) % 11 == 0) ? 0 : 16 + (x + 2 * y + 5 * k) % 200);
}

static void build_pics(void)
{
    int k, x, y;
    for (k = 0; k < NPICS; k++) {
        for (y = 0; y < H; y++) {
            for (x = 0; x < W; x++) {
                g_pic_px[k][y * W + x] = pv(k, x, y);
            }
        }
        memset(&g_pic[k], 0, sizeof g_pic[k]);
        g_pic[k].w = W;
        g_pic[k].h = H;
        g_pic[k].px = g_pic_px[k];
        g_pic[k].has_m0 = 1u;
        g_pic[k].m0_first = 0u;
        g_pic[k].m0_last = 255u;
        for (x = 0; x < 768; x++) {
            g_pic[k].m0[x] = (uint8_t)((x * 3 + 7 + k) % 64);
        }
        /* an E0 table over 0..255 (the nibbles swapped; VGA ignores it): on EGA the pictures go through it */
        g_pic[k].has_e0 = 1u;
        g_pic[k].e0_first = 0u;
        g_pic[k].e0_last = 255u;
        g_pic[k].e0_n = 256u;
        for (x = 0; x < 256; x++) {
            g_pic[k].e0[x] = (uint8_t)(((x & 15) << 4) | (x >> 4));
        }
    }
    memset(&g_hill_pal, 0, sizeof g_hill_pal);
    g_hill_pal.has_m0 = 1u;
    g_hill_pal.m0_first = 0u;
    g_hill_pal.m0_last = 255u;
    for (x = 0; x < 768; x++) {
        g_hill_pal.m0[x] = (uint8_t)((x * 5 + 1) % 64);
    }
}

static const PdosPic *q_pic(int file)
{
    int k = pic_index(file);
    if (g_no_pic) {
        return NULL;
    }
    if (file == PDOS_F_HILL_PAL) {
        return &g_hill_pal;
    }
    return k >= 0 ? &g_pic[k] : NULL;
}

/* the synthetic tables: wonder rectangles as (x, y, x2, y2) with entry 1's third word above 300 (converted), the
 * direction steps in an order of the test's own, the animations' offsets */
static uint16_t g_wr[4 * PDOS_CV_WONDERS];
static const int16_t DX[PDOS_CV_DIRS] = {0, 1, 1, 0, -1, -1, -1, 0, 1};
static const int16_t DY[PDOS_CV_DIRS] = {0, 0, 1, 1, 1, 0, -1, -1, -1};
static const int16_t ADX[4] = {-10, 20, 5, -31};
static const int16_t ADY[4] = {-3, -1, 0, -5};

static void build_tables(void)
{
    int w;
    memset(g_wr, 0, sizeof g_wr);
    for (w = 1; w < PDOS_CV_WONDERS; w++) {
        int x = 10 * w, y = 5 * w;
        g_wr[4 * w] = (uint16_t)x;
        g_wr[4 * w + 1] = (uint16_t)y;
        g_wr[4 * w + 2] = (uint16_t)(x + 20 + w);       /* width 21 + w */
        g_wr[4 * w + 3] = (uint16_t)(y + 30);           /* height 31 */
    }
    g_wr[4 * 1] = 290u;                                 /* entry 1: x2 above 300 */
    g_wr[4 * 1 + 2] = 310u;
}

/* the rectangle the module must use for wonder w: (x, y, x2 - x + 1, y2 - y + 1) */
static void wrect(int w, int r[4])
{
    r[0] = (int16_t)g_wr[4 * w];
    r[1] = (int16_t)g_wr[4 * w + 1];
    r[2] = (int16_t)g_wr[4 * w + 2] - r[0] + 1;
    r[3] = (int16_t)g_wr[4 * w + 3] - r[1] + 1;
}

static uint16_t q_u16(int table, uint32_t i)
{
    if (table == PDOS_T_WONDER_RECTS && i < 4u * PDOS_CV_WONDERS) {
        return g_wr[i];
    }
    if (table == PDOS_T_DIR_DX && i < PDOS_CV_DIRS) {
        return (uint16_t)DX[i];
    }
    if (table == PDOS_T_DIR_DY && i < PDOS_CV_DIRS) {
        return (uint16_t)DY[i];
    }
    if (table == PDOS_T_CITY_ANIM_DX && i < 4u) {
        return (uint16_t)ADX[i];
    }
    if (table == PDOS_T_CITY_ANIM_DY && i < 4u) {
        return (uint16_t)ADY[i];
    }
    return 0u;
}

static const PdosCityviewQ g_cq = {m_read, q_pic, q_u16};

/* ---- the shadow engine's queries ------------------------------------------------------------------------ */
static int q_dc(uint16_t hdc, uint8_t *kind, uint16_t *key)
{
    (void)hdc;
    (void)kind;
    (void)key;
    return 0;
}

static int q_wnd(uint16_t hwnd, int32_t *w, int32_t *h)
{
    if (hwnd != WND && hwnd != WND2) {
        return 0;
    }
    *w = 512;
    *h = 320;
    return 1;
}

static const PdosShadowQ g_sq = {q_dc, q_wnd, m_read, NULL};

/* ---- the synthetic font: eight fonts, '0'..'Z', every glyph a solid 8 x 3 block --------------------------- */
#define F_FIRST 0x30
#define F_LAST 0x5A
#define F_N (F_LAST - F_FIRST + 1)
#define F_NFONTS 8
#define F_P (2 + 2 * F_NFONTS + 8)
static uint8_t g_font[F_P + 4 * F_N * 2];
static PdosFontSet g_set;

static void build_font(void)
{
    int g, r, n;
    memset(g_font, 0, sizeof g_font);
    g_font[0] = F_NFONTS;
    for (n = 1; n <= F_NFONTS; n++) {
        g_font[2 * n] = (uint8_t)F_P;           /* every font the same bitmap */
    }
    g_font[F_P - 8] = F_FIRST;
    g_font[F_P - 7] = F_LAST;
    g_font[F_P - 6] = 2u;
    g_font[F_P - 5] = 8u;
    g_font[F_P - 4] = 3u;
    g_font[F_P - 3] = 1u;
    g_font[F_P - 2] = 1u;
    for (r = 0; r < 3; r++) {
        for (g = 0; g < F_N; g++) {
            g_font[F_P + r * F_N * 2 + g * 2] = 0xFFu;
        }
    }
}

/* ---- the step log ------------------------------------------------------------------------------------- */
#define LOG_MAX 160
static struct {
    char op[24];
    char dos[16];
    int32_t arg;
} g_log[LOG_MAX];
static int g_nlog;

static void log_fn(void *ctx, const PdosLogStep *s)
{
    (void)ctx;
    if (g_nlog < LOG_MAX) {
        (void)snprintf(g_log[g_nlog].op, sizeof g_log[g_nlog].op, "%s", s->op);
        (void)snprintf(g_log[g_nlog].dos, sizeof g_log[g_nlog].dos, "%s", s->dos != NULL ? s->dos : "");
        g_log[g_nlog].arg = s->arg;
    }
    g_nlog++;
}

static int logged(const char *op, int32_t arg)
{
    int i;
    for (i = 0; i < g_nlog && i < LOG_MAX; i++) {
        if (strcmp(g_log[i].op, op) == 0 && g_log[i].arg == arg) {
            return i + 1;
        }
    }
    return 0;
}

static int count_logged(const char *op)
{
    int i, n = 0;
    for (i = 0; i < g_nlog && i < LOG_MAX; i++) {
        n += strcmp(g_log[i].op, op) == 0;
    }
    return n;
}

/* ---- events and probes: pdos_profile.c's order ---------------------------------------------------------- */
static uint64_t g_t;

static void ev(ObsEvent *e)
{
    pdos_scene_on_event(e);
    pdos_cityview_on_event(e);
    pdos_shadow_on_event(e);
}

static void pin_at(uint16_t id, uint32_t ra, uint32_t args)
{
    ObsProbe p = pdos_mkprobe(id, OBS_ENTER, ra, g_t += 100u);
    p.arg_base = args;
    pdos_scene_on_probe(&p);
    pdos_shadow_on_probe(&p);
    pdos_cityview_on_probe(&p);
}

static void pout_at(uint16_t id, uint32_t ra, uint32_t args)
{
    ObsProbe p = pdos_mkprobe(id, OBS_EXIT, ra, g_t += 100u);
    p.arg_base = args;
    pdos_shadow_on_probe(&p);
    pdos_cityview_on_probe(&p);
    pdos_scene_on_probe(&p);
}

static void pin(uint16_t id, uint32_t ra)
{
    pin_at(id, ra, ARGS2);
}

static void pout(uint16_t id, uint32_t ra)
{
    pout_at(id, ra, ARGS2);
}

static void ev_dlg(uint16_t hwnd, uint16_t tmpl)
{
    ObsEvent e = pdos_mkevent(OBS_WND_CREATE, hwnd, g_t += 100u);
    ev(&e);
    e = pdos_mkevent(OBS_DLG_CREATE, hwnd, g_t += 100u);
    e.u.create.tmpl = tmpl;
    ev(&e);
}

static void ev_destroy(uint16_t hwnd)
{
    ObsEvent e = pdos_mkevent(OBS_WND_DESTROY, hwnd, g_t += 100u);
    ev(&e);
}

static void ev_bitmap(uint16_t h, int w, int hh)
{
    ObsEvent e = pdos_mkevent(OBS_BITMAP, 0, g_t += 100u);
    e.u.bmp.hbmp = h;
    e.u.bmp.op = OBS_BMP_CREATE;
    e.u.bmp.w = (int16_t)w;
    e.u.bmp.h = (int16_t)hh;
    ev(&e);
}

/* a FILLRECT of the whole window (screen) or bitmap */
static void ev_fill(uint16_t hwnd, uint16_t hbmp)
{
    ObsDraw d;
    ObsEvent e = pdos_mkevent(OBS_DRAW, hwnd, g_t += 100u);
    memset(&d, 0, sizeof d);
    d.op = OBS_OP_FILLRECT;
    d.screen = (uint8_t)(hwnd != 0u);
    d.hbmp = hbmp;
    d.rect.r = 512;
    d.rect.b = 320;
    d.changed = d.rect;
    e.u.draw = &d;
    ev(&e);
}

/* a SRCCOPY BITBLT: bitmap to the window */
static void ev_blt(uint16_t dst_wnd, uint16_t dst_bmp, uint16_t src_bmp, int w, int hh)
{
    ObsDraw d;
    ObsEvent e = pdos_mkevent(OBS_DRAW, dst_wnd, g_t += 100u);
    memset(&d, 0, sizeof d);
    d.op = OBS_OP_BITBLT;
    d.screen = (uint8_t)(dst_wnd != 0u);
    d.hbmp = dst_bmp;
    d.src_hbmp = src_bmp;
    d.rop = 0x00CC0020u;
    d.rect.r = (int16_t)w;
    d.rect.b = (int16_t)hh;
    d.changed = d.rect;
    e.u.draw = &d;
    ev(&e);
}

static void advance(uint64_t us)
{
    g_t += us;
    pdos_cityview_advance(g_t);
}

/* ---- the reference painter (the test's own) ---------------------------------------------------------------- */
static uint8_t g_exp[W * H];
static int g_ega_ref;                               /* 1: the pictures as E#19 wrote them, through their E0 tables */

static void ref_fill_pic(int file)
{
    const PdosPic *p = q_pic(file);
    int x, y;
    memcpy(g_exp, p->px, sizeof g_exp);
    for (y = 0; g_ega_ref && y < H; y++) {
        for (x = 0; x < W; x++) {
            g_exp[y * W + x] = pdos_ega_pic_px(p, g_exp[y * W + x], x, y);
        }
    }
}

/* colour 0 transparent (on EGA the EGA colour), clipped */
static void ref_blit(uint8_t *dst, int file, int cx, int cy, int cw, int ch, int x, int y)
{
    const PdosPic *p = q_pic(file);
    int r, c;
    for (r = 0; r < ch; r++) {
        for (c = 0; c < cw; c++) {
            int dx = x + c, dy = y + r;
            uint8_t v;
            if (dx < 0 || dx >= W || dy < 0 || dy >= H || cx + c >= W || cy + r >= H) {
                continue;
            }
            v = p->px[(cy + r) * W + cx + c];
            if (g_ega_ref) {
                v = pdos_ega_pic_px(p, v, cx + c, cy + r);
            }
            if (v != 0u) {
                dst[dy * W + dx] = v;
            }
        }
    }
}

/* the pixels of page 0 that differ from g_exp in [l, r) x [t, b), the text boxes (x 100..219, y 0..23) left out */
static int diff_exp(const PdosSurf *s, int l, int t, int r, int b)
{
    int x, y, n = 0;
    for (y = t; y < b; y++) {
        for (x = l; x < r; x++) {
            if (x >= 100 && x < 220 && y < 24) {
                continue;
            }
            n += s->px[(size_t)y * (size_t)s->stride + (size_t)x] != g_exp[y * W + x];
        }
    }
    return n;
}

static int count_v(const PdosSurf *s, uint8_t v, int l, int t, int r, int b)
{
    int x, y, n = 0;
    for (y = t; y < b; y++) {
        for (x = l; x < r; x++) {
            n += s->px[(size_t)y * (size_t)s->stride + (size_t)x] == v;
        }
    }
    return n;
}

/* ---- the test city -------------------------------------------------------------------------------------- */
static int8_t g_grid[PDOS_CV_CELLS];

static void set_cell(int gx, int gy, int v)
{
    g_grid[12 * gx + gy] = (int8_t)v;
}

/* the grid: roads (5, 4), (6, 4), (4, 5); a house value 3 at (2, 1); building 6 at (12, 2); wonder 4 at (15, 9);
 * 0Fh at (3, 3) (not drawn; its right neighbour gets a stub road) */
static void build_grid(void)
{
    memset(g_grid, -1, sizeof g_grid);
    set_cell(5, 4, -2);
    set_cell(6, 4, -2);
    set_cell(4, 5, -2);
    set_cell(2, 1, 3);
    set_cell(12, 2, 0x10 + 6);
    set_cell(15, 9, 0x40 + 4);
    set_cell(3, 3, 0x0F);
}

/* the city record and the state: buildings `bld`, size 4, owner 2 (knows 25h and 3Ah), human 1 (not 23h), happy 1,
 * unhappy 1, one specialist of type 2; wonder 3 (big) in the city, `w7` the city of wonder 7 */
static void city_mem(uint32_t bld, int w7)
{
    uint32_t rec = VA_CITIES + 28u * CITY;
    int i;
    w16(rec, (uint16_t)(bld & 0xFFFFu));
    w16(rec + 2u, (uint16_t)(bld >> 16));
    w8(rec + 7u, 4u);
    w8(rec + 0x0Bu, OWNER);
    w16(rec + 0x14u, 0x0002u);
    for (i = 0; i < PDOS_CV_WONDERS; i++) {
        w16(VA_WONDER_CITY + 2u * (uint32_t)i, 0xFFFFu);
    }
    w16(VA_WONDER_CITY + 2u * 3u, CITY);
    w16(VA_WONDER_CITY + 2u * 7u, (uint16_t)w7);
    w16(VA_KNOWN_ADV + 10u * OWNER + 2u * (0x25u / 16u), (uint16_t)(1u << (0x25u % 16u)));   /* word 2 bit 5 */
    w16(VA_KNOWN_ADV + 10u * OWNER + 2u * (0x3Au / 16u), (uint16_t)(1u << (0x3Au % 16u)));   /* word 3 bit 10 */
    w16(VA_HUMAN, HUMAN);
    w16(VA_HAPPY, 1u);
    w16(VA_UNHAPPY, 1u);
    w16(VA_SPECIALISTS, 1u);
    for (i = 0; i < PDOS_CV_CELLS; i++) {
        w8(GRID + (uint32_t)i, (uint8_t)g_grid[i]);
    }
    wstr(TEXT_NAME, "ROME");
    wstr(TEXT_YEAR, "4000BC");
    wstr(TEXT_CAPTION, "ROMEFOUNDED");
}

/* the expected page 1 of the test city's view (mode -1: everything; `skip4` 1: wonder 4's cell left out) */
static void ref_view(int skip4)
{
    int r[4];
    ref_fill_pic(PDOS_F_HILL_PIC);
    wrect(3, r);                                     /* big wonder 3: WONDERS2.PIC, (x + 2 + 50h, 0) */
    ref_blit(g_exp, PDOS_F_WONDERS2_PIC, r[0], r[1], r[2], r[3], r[0] + 2 + 0x50, 0);
    /* gy 1: the house b 1, a ((2 + 1) & 1) + 2 (3 & 1) = 3: CITYPIX1 (64 + 1 + 32, 1 + 32) at (32 + 8, 8 + 26) */
    ref_blit(g_exp, PDOS_F_CITYPIX1_PIC, 97, 33, 31, 31, 40, 34);
    /* gy 2: building 6 (CITYPIX3: the owner knows 25h) (51, 101) at (192 - 9, 16 + 16); the stub right of it
     * (gx 13: 13 + 2 odd) mask 0 at (208 - 5, 16 + 50): roads at 51h (the owner knows 3Ah) */
    ref_blit(g_exp, PDOS_F_CITYPIX3_PIC, 51, 101, 49, 49, 183, 32);
    ref_blit(g_exp, PDOS_F_CITYPIX1_PIC, 0, 0x51, 24, 8, 203, 66);
    /* gy 3: the stub at gx 4 (its left cell 0Fh, 4 + 3 odd) at (64 + 8 - 5, 24 + 50) */
    ref_blit(g_exp, PDOS_F_CITYPIX1_PIC, 0, 0x51, 24, 8, 67, 74);
    /* gy 4: road (5, 4) mask 3 at (80 - 5, 32 + 50); road (6, 4) mask 4 at (96 - 5, 82); the stub at gx 7 */
    ref_blit(g_exp, PDOS_F_CITYPIX1_PIC, 72, 0x51, 24, 8, 75, 82);
    ref_blit(g_exp, PDOS_F_CITYPIX1_PIC, 96, 0x51, 24, 8, 91, 82);
    ref_blit(g_exp, PDOS_F_CITYPIX1_PIC, 0, 0x51, 24, 8, 107, 82);
    /* gy 5: road (4, 5) mask 8 (CITYPIX1 (0, 59h)) at (64 + 8 - 5, 40 + 50) */
    ref_blit(g_exp, PDOS_F_CITYPIX1_PIC, 0, 0x59, 24, 8, 67, 90);
    /* gy 9: wonder 4 (WONDERS.PIC) at (240 + 8 - 9, 72 - h + 4Ch - 0Ah); the stub at gx 16 (16 + 9 odd) */
    if (!skip4) {
        wrect(4, r);
        ref_blit(g_exp, PDOS_F_WONDERS_PIC, r[0], r[1], r[2], r[3], 239, 72 - r[3] + 0x42);
    }
    ref_blit(g_exp, PDOS_F_CITYPIX1_PIC, 0, 0x51, 24, 8, 259, 122);
}

/* the citizens of the test city on page 0: happy 0 at 24, content 2 at 44, unhappy 4 at 64, specialist 7 at 88;
 * POP.PIC's lower row (y 52) */
static void ref_citizens(void)
{
    static const int cell[4] = {0, 2, 4, 7};
    static const int x[4] = {24, 44, 64, 88};
    int i;
    for (i = 0; i < 4; i++) {
        ref_blit(g_exp, PDOS_F_POP_PIC, 35 * cell[i] + 1, 52, 34, 50, x[i], 0x8C);
    }
}

static void setup(void)
{
    memset(g_mem, 0, sizeof g_mem);
    g_unreadable = 0;
    g_no_pic = 0;
    g_nlog = 0;
    pdos_diag_reset();
    pdos_compose_reset();
    pdos_scene_reset();
    pdos_shadow_set_query(&g_sq);
    pdos_shadow_reset();
    pdos_cityview_set_query(&g_cq);
    pdos_cityview_reset();
    pdos_cityview_set_log(log_fn, NULL);
    pdos_fx_reset();
    pdos_fx_set_log(log_fn, NULL);
    build_grid();
}

/* ---- the listing's rules ------------------------------------------------------------------------------- */
static void test_rules(void)
{
    int16_t r[4];
    int16_t x, y;
    PdosCvCut c;
    PdosCvCell cell, stub;
    PdosCvCitizen cz[40];
    int16_t rects[PDOS_CV_WONDERS][4];
    uint16_t t[4 * PDOS_CV_WONDERS];
    int8_t grid[PDOS_CV_CELLS];
    int n, cel, i;
    setup();
    CHECK(pdos_cityview_wonder_rect(g_wr, 4, r) && r[0] == 40 && r[1] == 20 && r[2] == 25 && r[3] == 31,
          "entry 1's x2 above 300: (x, y, x2 - x + 1, y2 - y + 1) (O19:1611..1641)");
    memcpy(t, g_wr, sizeof t);
    t[6] = 300u;
    CHECK(pdos_cityview_wonder_rect(t, 4, r) && r[2] == 64 && r[3] == 50,
          "entry 1's third word 300: the words as they are (O19:1618 jle)");
    CHECK(!pdos_cityview_wonder_rect(g_wr, 0, r) && !pdos_cityview_wonder_rect(g_wr, 22, r),
          "no rectangle for 0 or 22");
    CHECK(pdos_cityview_wonder_file(1) == PDOS_F_WONDERS2_PIC && pdos_cityview_wonder_file(3) == PDOS_F_WONDERS2_PIC &&
              pdos_cityview_wonder_file(7) == PDOS_F_WONDERS2_PIC &&
              pdos_cityview_wonder_file(15) == PDOS_F_WONDERS2_PIC &&
              pdos_cityview_wonder_file(2) == PDOS_F_WONDERS_PIC && pdos_cityview_wonder_file(21) == PDOS_F_WONDERS_PIC,
          "WONDERS2.PIC for the bits of 808Ah (1, 3, 7, 15), else WONDERS.PIC");
    r[0] = 5;
    r[1] = 30;
    pdos_cityview_big_wonder_pos(r, 1, &x, &y);
    CHECK(x == 4 && y == 0, "big wonder 1 at x 5: (x - 1, 0)");
    r[0] = 20;
    pdos_cityview_big_wonder_pos(r, 3, &x, &y);
    CHECK(x == 102 && y == 0, "big wonder 3 at x 20: (x + 2 + 50h, 0)");
    pdos_cityview_big_wonder_pos(r, 15, &x, &y);
    CHECK(x == 22 && y == 24, "big wonder 15: (x + 2, y - 6)");
    CHECK(pdos_cityview_house_cut(2, 3, 0, &c) && c.file == PDOS_F_CITYPIX1_PIC && c.x == 161 && c.y == 33 &&
              c.w == 31 && c.h == 31,
          "house slot (2, 3): CITYPIX1 (64 b + 1 + 32 (a & 1), 1 + 32 (a >> 1), 31, 31)");
    CHECK(pdos_cityview_house_cut(5, 1, 1, &c) && c.file == PDOS_F_CITYPIX3_PIC && c.x == 1 && c.y == 51 &&
              c.w == 49,
          "house slot (5, 1) is building slot 1 (DGROUP:817A + 8 * 5 + 2 = 81A4h): CITYPIX3 with advance 25h");
    CHECK(pdos_cityview_building_cut(6, 0, &c) && c.file == PDOS_F_CITYPIX2_PIC && c.x == 51 && c.y == 101 &&
              c.h == 49 && !pdos_cityview_building_cut(23, 0, &c),
          "building slot 6: CITYPIX2 (50 (i / 4) + 1, 50 (i & 3) + 1, 49, 49); none past 22");
    CHECK(pdos_cityview_road_cut(10, 0, &c) && c.x == 48 && c.y == 0x49 && c.w == 24 && c.h == 8 &&
              pdos_cityview_road_cut(10, 1, &c) && c.y == 0x59 && !pdos_cityview_road_cut(16, 0, &c),
          "road slot 10: (24 (i & 7), 41h or 51h + 8 (i / 8), 24, 8)");
    CHECK(pdos_cityview_road_mask(g_grid, 5, 4, DX, DY) == 3 && pdos_cityview_road_mask(g_grid, 6, 4, DX, DY) == 4 &&
              pdos_cityview_road_mask(g_grid, 4, 5, DX, DY) == 8,
          "the road masks of the test grid (the odd directions, their parity adjustment)");
    memset(grid, -1, sizeof grid);
    grid[12 * 3 + 11] = -2;                          /* (3, 11): the row above (4, 0) wraps into column 3 */
    CHECK(pdos_cityview_road_mask(grid, 4, 0, DX, DY) == 8,
          "the neighbour (4, -1) of an even row is the byte before the column: (3, 11) (O19:0B37..0B46)");
    memset(grid, -2, sizeof grid);
    CHECK(pdos_cityview_road_mask(grid, 0, 0, DX, DY) == 1,
          "outside the grid's bytes: -1 (of (0, 0)'s odd neighbours only (1, 0) is inside)");
    for (i = 0; i < PDOS_CV_WONDERS; i++) {
        (void)pdos_cityview_wonder_rect(g_wr, i, rects[i]);
    }
    memset(rects[0], 0, sizeof rects[0]);
    pdos_cityview_cell(g_grid, 2, 1, CITY, -1, DX, DY, (const int16_t(*)[4])rects, &cell, &stub);
    CHECK(cell.kind == PDOS_CV_HOUSE && cell.slot == 7 && cell.x == 40 && cell.y == 34 && stub.kind == PDOS_CV_NONE,
          "house value 3 at (2, 1): b 1, a ((gx + gy) & 1) + 2 (v & 1) = 3, at (16 gx + 8, 8 gy + 1Ah)");
    set_cell(2, 1, 1);
    pdos_cityview_cell(g_grid, 2, 1, CITY, -1, DX, DY, (const int16_t(*)[4])rects, &cell, &stub);
    CHECK(cell.kind == PDOS_CV_HOUSE && cell.slot == 3, "house value 1: b 0, a 2 (v & 1) + (city & 1) = 3");
    set_cell(2, 1, 3);
    pdos_cityview_cell(g_grid, 12, 2, CITY, -1, DX, DY, (const int16_t(*)[4])rects, &cell, &stub);
    CHECK(cell.kind == PDOS_CV_BUILDING && cell.slot == 6 && cell.x == 183 && cell.y == 32,
          "building value 16h: slot 6 at (clamp(16 gx + 8 (gy & 1) - 9, 0, 999), 8 gy + 10h)");
    pdos_cityview_cell(g_grid, 12, 2, CITY, 8, DX, DY, (const int16_t(*)[4])rects, &cell, &stub);
    CHECK(cell.kind == PDOS_CV_NONE, "mode 8: value mode + 0Eh left out (O19:0C61..0C6D)");
    pdos_cityview_cell(g_grid, 15, 9, CITY, -1, DX, DY, (const int16_t(*)[4])rects, &cell, &stub);
    CHECK(cell.kind == PDOS_CV_WONDER && cell.slot == 4 && cell.x == 239 && cell.y == 72 - 31 + 0x42,
          "wonder value 44h: wonder 4 at (clamp(x - 9), 8 gy - h + 4Ch - 0Ah)");
    pdos_cityview_cell(g_grid, 15, 9, CITY, 0x1C, DX, DY, (const int16_t(*)[4])rects, &cell, &stub);
    CHECK(cell.kind == PDOS_CV_NONE, "mode 1Ch: value mode + 28h left out (O19:0C70..0C7C)");
    pdos_cityview_cell(g_grid, 4, 3, CITY, -1, DX, DY, (const int16_t(*)[4])rects, &cell, &stub);
    CHECK(cell.kind == PDOS_CV_NONE && stub.kind == PDOS_CV_ROAD && stub.slot == 0 && stub.x == 67 && stub.y == 74,
          "-1 at (4, 3), its left 0Fh, 4 + 3 odd: a stub road mask 0 (O19:0BC1..0BEC)");
    pdos_cityview_cell(g_grid, 3, 1, CITY, -1, DX, DY, (const int16_t(*)[4])rects, &cell, &stub);
    CHECK(cell.kind == PDOS_CV_NONE && stub.kind == PDOS_CV_NONE, "-1 at (3, 1): 3 + 1 even, no stub");
    set_cell(1, 3, 3);
    pdos_cityview_cell(g_grid, 2, 3, CITY, -1, DX, DY, (const int16_t(*)[4])rects, &cell, &stub);
    CHECK(cell.kind == PDOS_CV_NONE && stub.kind == PDOS_CV_NONE, "gx 2 (2 + 3 odd, its left 3): no stub (O19:0BC6)");
    set_cell(1, 3, -1);
    pdos_cityview_cell(g_grid, 0, 0, CITY, -1, DX, DY, (const int16_t(*)[4])rects, &cell, &stub);
    CHECK(cell.kind == PDOS_CV_NONE && stub.kind == PDOS_CV_NONE, "-1: nothing");
    set_cell(0, 0, 0x10);
    pdos_cityview_cell(g_grid, 0, 0, CITY, -1, DX, DY, (const int16_t(*)[4])rects, &cell, &stub);
    CHECK(cell.kind == PDOS_CV_BUILDING && cell.x == 0 && cell.y == 0x10, "the x clamped at 0");
    set_cell(0, 0, 0x10 + 40);
    pdos_cityview_cell(g_grid, 0, 0, CITY, -1, DX, DY, (const int16_t(*)[4])rects, &cell, &stub);
    CHECK(cell.kind == PDOS_CV_BUILDING && cell.bad == 1, "building slot 40: no slot loaded, marked bad");
    set_cell(0, 0, -1);
    n = pdos_cityview_citizens(4, 1, 1, 1, 0x0002u, 0x18, 0x100, cz, 40);
    CHECK(n == 4 && cz[0].cell == 0 && cz[0].x == 24 && cz[1].cell == 2 && cz[1].x == 44 && cz[2].cell == 4 &&
              cz[2].x == 64 && cz[3].cell == 7 && cz[3].x == 88,
          "citizens of size 4 (1 happy, 1 content, 1 unhappy, 1 specialist of type 2): gaps 8, 8, 12");
    n = pdos_cityview_citizens(30, 0, 0, 0, 0u, 0, 0x100, cz, 40);
    CHECK(n == 30 && cz[1].x - cz[0].x == 8 && cz[0].cell == 2 && cz[1].cell == 3,
          "size 30 over 256 pixels: the pitch 256 / 30 = 8, content cells 2, 3");
    n = pdos_cityview_citizens(6, 5, 5, 2, 0u, 0, 0x100, cz, 40);
    CHECK(n == 6 && cz[0].cell == 0 && cz[1].cell == 1 && cz[2].cell == 4 && cz[2].x == 24 + 8 &&
              cz[4].cell == 5 && cz[4].x == 24 + 8 + 24 + 12,
          "5 happy and 5 unhappy over 4 places: both lowered to 2, no content gap");
    n = pdos_cityview_citizens(10, 0, 0, 10, 0xFFFFu, 0, 0x100, cz, 40);
    CHECK(n == 10 && cz[0].cell == 8 && cz[7].cell == 8 && cz[8].cell == 6 && cz[9].cell == 6,
          "the ninth specialist on: type 1 (cell 6)");
    pdos_cityview_found_figure(0x50, 1, &x, &y, &cel);
    CHECK(x == 93 && y == 130 && cel == 1, "founding step 50h, figure 1: (x + 13, 120 + 10), cell (1 + x) & 3");
    pdos_cityview_found_figure(0x51, 2, &x, &y, &cel);
    CHECK(x == 107 && y == 124 && cel == 3, "step 51h, figure 2: (x + 26, 120 + (20 & 15)), cell 3");
    CHECK(pdos_cityview_anim_cut(0xD10, 5, &c) && c.file == PDOS_F_INVADERS_PIC && c.x == 79 && c.y == 63 &&
              c.w == 78 && c.h == 60 && pdos_cityview_anim_cut(0xD11, 0, &c) && c.file == PDOS_F_INVADER2_PIC &&
              c.y == 2,
          "INVADERS / INVADER2 cut i: (79 (i %% 4), 61 (i / 4) + 2, 78, 60)");
    CHECK(pdos_cityview_anim_cut(0xD12, 9, &c) && c.file == PDOS_F_INVADER3_PIC && c.x == 80 && c.y == 133 &&
              c.h == 65,
          "INVADER3 cut 9: (79 + 1, 132 + 1, 78, 65)");
    CHECK(pdos_cityview_anim_cut(0xD0E, 6, &c) && c.file == PDOS_F_RIOT_PIC && c.x == 159 && c.y == 65 &&
              c.w == 78 && c.h == 63 && pdos_cityview_anim_cut(0xD0F, 6, &c) && c.file == PDOS_F_RIOT2_PIC &&
              c.x == 151 && c.y == 67 && c.w == 74,
          "RIOT cut 6: (159, 65, 78, 63); RIOT2: (151, 67, 74, 65)");
    CHECK(pdos_cityview_anim_cut(0xD0C, 1, &c) && c.file == PDOS_F_LOVE1_PIC && c.x == 80 &&
              pdos_cityview_anim_cut(0xD0D, 1, &c) && c.file == PDOS_F_LOVE2_PIC &&
              !pdos_cityview_anim_cut(0xD05, 1, &c) &&
              !pdos_cityview_anim_cut(0xD10, 10, &c),
          "LOVE1 / LOVE2; no cut for another picture or past 9");
    CHECK(pdos_cityview_anim_counter(PDOS_CV_ANIM_INVADERS, 0) == -50 &&
              pdos_cityview_anim_counter(PDOS_CV_ANIM_INVADERS, 10) == 0 &&
              pdos_cityview_anim_counter(PDOS_CV_ANIM_RIOT, 0) == -47 &&
              pdos_cityview_anim_counter(PDOS_CV_ANIM_RIOT, 20) == 52 &&
              pdos_cityview_anim_counter(PDOS_CV_ANIM_LOVE, 0) == 420,
          "the DOS counters: the core's DI (-80 + 8f, -76 + 8f, 2A0h - 8f) * 10 / 16");
    CHECK(pdos_cityview_anim_figure(PDOS_CV_ANIM_INVADERS, 100, 13, 1, ADX, ADY, &x, &y, &cel) && x == 52 &&
              y == 0x84 && cel == 3 && !pdos_cityview_anim_figure(PDOS_CV_ANIM_INVADERS, 100, 13, 7, ADX, ADY, &x, &y,
                                                                    &cel),
          "invader 1 at c 100: (c - 48, 84h), cell f %% 10; invader 7 off the screen (x <= -48)");
    CHECK(pdos_cityview_anim_figure(PDOS_CV_ANIM_RIOT, 10, 4, 2, ADX, ADY, &x, &y, &cel) && x == 15 && y == 0x84 &&
              cel == 0,
          "rioter 2: (c + dx, dy + 84h), cell (f + 3k) %% 10");
    CHECK(pdos_cityview_anim_figure(PDOS_CV_ANIM_LOVE, 0, 0, 3, ADX, ADY, &x, &y, &cel) && x == -46 &&
              y == 0x84 - 5 && !pdos_cityview_anim_figure(PDOS_CV_ANIM_LOVE, -2, 0, 3, ADX, ADY, &x, &y, &cel) &&
              !pdos_cityview_anim_figure(PDOS_CV_ANIM_LOVE, 320, 0, 2, ADX, ADY, &x, &y, &cel),
          "celebrant 3: c + 3 dx / 2 truncated (-93 / 2 = -46); drawn only for -48 < x < 320");
    CHECK(pdos_cityview_anim_figures(PDOS_CV_ANIM_INVADERS) == 8 && pdos_cityview_anim_figures(PDOS_CV_ANIM_RIOT) == 4,
          "8 invaders, 4 rioters");
}

/* ---- the view from a synthetic stream -------------------------------------------------------------------- */
/* ShowCityView(CITY, mode) up to its copy into its window `wnd`: the dialog, the picture into the view port (its
 * bitmap BMP created inside), the texts, the grid and state in memory */
static void view_open(int mode, uint16_t wnd)
{
    argw(ARGS, 0, CITY);
    argw(ARGS, 1, mode);
    pin_at(OBS_P_ShowCityView, RA_ANY, ARGS);
    pin(OBS_P_GR_DialogOpen, RA_VIEW_DLG);
    ev_dlg(wnd, 148u);
    pout(OBS_P_GR_DialogOpen, RA_VIEW_DLG);
    argw(ARGS2, 0, 0xD05);
    argw(ARGS2, 1, 0);
    argp(ARGS2, 2, PORT_VIEW);
    pin(OBS_P_GR_PicRead, RA_VIEW_PIC);
    ev_bitmap(BMP, 512, 320);
    w16(PORT_VIEW + 0x1Au, BMP);
    pout(OBS_P_GR_PicRead, RA_VIEW_PIC);
    argp(ARGS2, 0, TEXT_NAME);
    argw(ARGS2, 2, 0xA0);
    argw(ARGS2, 3, 2);
    pin(OBS_P_DrawCenteredShadowedScreenText, RA_VIEW_NAME);
    pout(OBS_P_DrawCenteredShadowedScreenText, RA_VIEW_NAME);
    argp(ARGS2, 0, TEXT_YEAR);
    argw(ARGS2, 3, 0x11);
    pin(OBS_P_DrawCenteredShadowedScreenText, RA_VIEW_LINE);
    pout(OBS_P_DrawCenteredShadowedScreenText, RA_VIEW_LINE);
    pin(OBS_P_CopyPortToWindow, RA_VIEW_COPY);
    ev_blt(wnd, 0u, BMP, 512, 320);
    pout(OBS_P_CopyPortToWindow, RA_VIEW_COPY);
}

static int spr_is(const PdosCv98Spr *s, const char *file, int index, int x, int y)
{
    return s->file != NULL && strcmp(s->file, file) == 0 && s->index == index && s->x == x && s->y == y;
}

static void test_p98_rules(void)
{
    PdosCvCell c;
    PdosCv98Spr s;
    PdosCvCitizen cz[40];
    int16_t r[4] = {131, 0, 40, 30};
    int16_t dx[4] = {-96, -36, 0, -56};
    int16_t dy[4] = {-6, -4, -2, 0};
    int16_t x, y;
    int n, cel;
    memset(&c, 0, sizeof c);
    c.kind = PDOS_CV_ROAD;
    c.slot = 5;
    c.x = 27;
    c.y = 74;
    CHECK(pdos_cv98_cell(&c, 0, 0, &s) && spr_is(&s, "CITYPIX1.SPC", 0x19, 54, 158) &&
              pdos_cv98_cell(&c, 0, 1, &s) && spr_is(&s, "CITYPIX1.SPC", 0x29, 54, 158),
          "PC-98 road: CITYPIX1[mask + 14h or 24h], DOS's place doubled and 10 lower");
    c.kind = PDOS_CV_HOUSE;
    c.slot = 3;
    CHECK(pdos_cv98_cell(&c, 1, 0, &s) && spr_is(&s, "CITYPIX1.SPC", 3, 54, 158), "PC-98 house: CITYPIX1[4b + a]");
    c.slot = 21;
    CHECK(pdos_cv98_cell(&c, 1, 0, &s) && spr_is(&s, "CITYPIX3.SPC", 1, 54, 158),
          "PC-98 house slot 21: building slot 1 (the handle table runs on)");
    c.kind = PDOS_CV_BUILDING;
    c.slot = 22;
    CHECK(pdos_cv98_cell(&c, 0, 0, &s) && spr_is(&s, "CITYPIX2.SPC", 22, 54, 158), "PC-98 building: CITYPIX2[slot]");
    c.slot = 23;
    CHECK(!pdos_cv98_cell(&c, 0, 0, &s) && s.file == NULL, "PC-98 building slot 23: none loaded");
    c.kind = PDOS_CV_WONDER;
    c.slot = 7;
    CHECK(pdos_cv98_cell(&c, 0, 0, &s) && spr_is(&s, "WONDERS1.SPC", 7, 54, 150), "PC-98 wonder 7: WONDERS1[7], 2 lower");
    c.slot = 8;
    CHECK(pdos_cv98_cell(&c, 0, 0, &s) && spr_is(&s, "WONDERS2.SPC", 0, 54, 150), "PC-98 wonder 8: WONDERS2[0]");
    c.slot = 21;
    CHECK(pdos_cv98_cell(&c, 0, 0, &s) && spr_is(&s, "WONDERS2.SPC", 13, 54, 150), "PC-98 wonder 21: WONDERS2[13]");
    c.slot = 22;
    CHECK(!pdos_cv98_cell(&c, 0, 0, &s), "PC-98 wonder 22: none");
    c.slot = 7;
    c.bad = 1u;
    CHECK(!pdos_cv98_cell(&c, 0, 0, &s), "PC-98: a bad cell draws nothing");
    CHECK(pdos_cv98_big_wonder(r, 1, &s) && spr_is(&s, "WONDERS1.SPC", 1, 264, 0), "PC-98 big wonder 1 at (264, 0)");
    r[0] = 88;
    CHECK(pdos_cv98_big_wonder(r, 3, &s) && spr_is(&s, "WONDERS1.SPC", 3, 338, 0), "PC-98 big wonder 3 at (338, 0)");
    r[0] = 1;
    CHECK(pdos_cv98_big_wonder(r, 7, &s) && spr_is(&s, "WONDERS1.SPC", 7, 1, 0), "PC-98 big wonder 7 at (1, 0)");
    r[1] = 14;
    CHECK(pdos_cv98_big_wonder(r, 15, &s) && spr_is(&s, "WONDERS2.SPC", 7, 1, 22), "PC-98 big wonder 15 at (1, 22)");
    CHECK(pdos_cv98_slot(17, 1, 0x5A, 0x0E, &s) && spr_is(&s, "CITYPIX3.SPC", 17, 0x5A, 0x0E) &&
              !pdos_cv98_slot(23, 0, 0, 0, &s),
          "PC-98 slots 0..22 of CITYPIX2/3");
    n = pdos_cv98_citizens(5, 1, 1, 1, 0x0002u, cz, 40);
    CHECK(n == 5 && cz[0].cell == 0 && cz[0].x == 48 && cz[1].cell == 2 && cz[1].x == 88 && cz[2].cell == 3 &&
              cz[2].x == 112 && cz[3].cell == 4 && cz[3].x == 152 && cz[4].cell == 7 && cz[4].x == 200,
          "PC-98 citizens: from 30h, pitch 24, gaps 16, 16 and 24 (1000:1384)");
    n = pdos_cv98_citizens(12, 0, 0, 0, 0u, cz, 40);
    CHECK(n == 12 && cz[1].x - cz[0].x == 24 && cz[0].x == 48, "PC-98 citizens of 12: pitch 24 (13F8..1405: 12 * size)");
    n = pdos_cv98_citizens(21, 0, 0, 0, 0u, cz, 40);
    CHECK(n == 21 && cz[1].x - cz[0].x == 24, "PC-98 citizens of 21: pitch 24");
    n = pdos_cv98_citizens(22, 0, 0, 0, 0u, cz, 40);
    CHECK(n == 22 && cz[1].x - cz[0].x == 11, "PC-98 citizens of 22: pitch 256 / 22 (width 100h)");
    pdos_cv98_found_figure(0x50, 2, &x, &y, &cel);
    CHECK(x == 120 && y == 266 && cel == 2, "PC-98 founding figure 2: (x + 40, 266), cel (x + 2) & 3");
    pdos_cv98_found_figure(0x51, 3, &x, &y, &cel);
    CHECK(x == 0x51 + 120 && y == 260 && cel == 0, "PC-98 founding figure 3: (x + 120, 260)");
    CHECK(pdos_cv98_anim_sprite(0xD0C, 7, &s) && strcmp(s.file, "LOVE1B.SPC") == 0 && s.index == 2 &&
              pdos_cv98_anim_sprite(0xD0D, 3, &s) && strcmp(s.file, "LOVE2.SPC") == 0 && s.index == 3 &&
              pdos_cv98_anim_sprite(0xD12, 9, &s) && strcmp(s.file, "INVADER3.SPC") == 0 && s.index == 9 &&
              pdos_cv98_anim_sprite(0xD0F, 0, &s) && strcmp(s.file, "RIOT2.SPC") == 0 &&
              !pdos_cv98_anim_sprite(0xD13, 0, &s) && !pdos_cv98_anim_sprite(0xD10, 10, &s),
          "PC-98 animation sprites: the SPC of the picture's name, LOVE's B files for cels 5..9");
    CHECK(pdos_cv98_anim_counter(PDOS_CV_ANIM_INVADERS, 10) == 20 &&
              pdos_cv98_anim_counter(PDOS_CV_ANIM_RIOT, -0x30) == -0x60 &&
              pdos_cv98_anim_counter(PDOS_CV_ANIM_LOVE, 0x1A4) == 0x1A4 &&
              pdos_cv98_anim_counter(PDOS_CV_ANIM_LOVE, 0x1A1) == 0x19E,
          "PC-98 counters: 2c, the celebration from 1A4h at twice DOS's step");
    CHECK(!pdos_cv98_anim_done(PDOS_CV_ANIM_INVADERS, 0x293) && pdos_cv98_anim_done(PDOS_CV_ANIM_INVADERS, 0x294) &&
              !pdos_cv98_anim_done(PDOS_CV_ANIM_RIOT, 0x333) && pdos_cv98_anim_done(PDOS_CV_ANIM_RIOT, 0x334) &&
              !pdos_cv98_anim_done(PDOS_CV_ANIM_LOVE, -0x2F) && pdos_cv98_anim_done(PDOS_CV_ANIM_LOVE, -0x30),
          "PC-98 ends: 294h, 334h, -30h");
    CHECK(pdos_cv98_anim_figure(PDOS_CV_ANIM_INVADERS, 200, 13, 1, dx, dy, &x, &y, &cel) && x == 104 && y == 264 &&
              cel == 3,
          "PC-98 invader 1: (c - 96, 108h), cel f %% 10");
    CHECK(pdos_cv98_anim_figure(PDOS_CV_ANIM_INVADERS, 200, 13, 3, dx, dy, &x, &y, &cel) && x == -88 &&
              !pdos_cv98_anim_figure(PDOS_CV_ANIM_INVADERS, 200, 13, 4, dx, dy, &x, &y, &cel),
          "PC-98 invaders: drawn while x > -60h");
    CHECK(pdos_cv98_anim_figure(PDOS_CV_ANIM_RIOT, 100, 2, 1, dx, dy, &x, &y, &cel) && x == 64 && y == 260 && cel == 5,
          "PC-98 riot figure 1: (c + dx, dy + 108h), dx and dy not doubled");
    CHECK(pdos_cv98_anim_figure(PDOS_CV_ANIM_LOVE, 100, 2, 3, dx, dy, &x, &y, &cel) && x == 16 && y == 264 && cel == 1,
          "PC-98 celebration figure 3: c + 3 dx / 2");
    CHECK(!pdos_cv98_anim_figure(PDOS_CV_ANIM_RIOT, 0x280, 2, 2, dx, dy, &x, &y, &cel),
          "PC-98: no figure at x 280h");
}

static void test_view(void)
{
    PdosMach *m;
    PdosSurf *p0;
    PdosShadow *s;
    int i, n;
    const PdosCityviewDiag *d;
    setup();
    m = pdos_mn();
    p0 = &m->page[0];
    memset(p0->px, 3, (size_t)p0->stride * (size_t)p0->h);
    for (i = 0; i < 256; i++) {
        pdos_ma()->dac.v[i][0] = 33u;
        m->dac.v[i][0] = 1u;
    }
    city_mem(0u, 0xFF);
    /* the city screen below: ProcessCity's row 97 and its window's row 25, both ready (pdos_scn_city) */
    pin_at(OBS_P_ProcessCity, RA_ANY, ARGS2);
    pin(OBS_P_GR_DialogOpen, RA_CITY_DLG);
    ev_dlg(WND_CITY, 148u);
    pout(OBS_P_GR_DialogOpen, RA_CITY_DLG);
    pdos_scene_set_ready(97u, 1);
    pdos_scene_set_ready(25u, 1);
    CHECK(pdos_scene_depth() == 2 && pdos_scene_at(0)->row == 97u && pdos_scene_top()->row == 25u &&
              pdos_scene_hwnd_at(1) == WND_CITY && pdos_cityview_wnd() == 0u,
          "the city screen: ProcessCity's row 97, its window's row 25 bound above it (not the scenes')");
    argw(ARGS, 0, CITY);
    argw(ARGS, 1, -1);
    pin_at(OBS_P_ShowCityView, RA_ANY, ARGS);
    CHECK(pdos_cityview_shown() && pdos_scene_top() != NULL && pdos_scene_top()->row == 88u &&
              pdos_scene_is_ready(88u) && pdos_scene_wants_n() && logged("cityview", -1) != 0,
          "ShowCityView over the ready city screen: row 88 ready at once (page 0 keeps the screen), logged");
    CHECK(count_v(p0, 3u, 0, 0, W, H) == W * H && !pdos_cityview_pointer_hidden(),
          "page 0 untouched before the copy; the pointer shown");
    pin(OBS_P_GR_DialogOpen, RA_VIEW_DLG);
    CHECK(pdos_scene_is_ready(25u), "the view's GR_DialogOpen: row 25 ready (its window's row)");
    ev_dlg(WND, 148u);
    pout(OBS_P_GR_DialogOpen, RA_VIEW_DLG);
    CHECK(pdos_cityview_wnd() == WND, "the view's dialog 148 is its window (I-wait's class X)");
    argw(ARGS2, 0, 0xD05);
    argp(ARGS2, 2, PORT_VIEW);
    pin(OBS_P_GR_PicRead, RA_VIEW_PIC);
    ev_bitmap(BMP, 512, 320);
    w16(PORT_VIEW + 0x1Au, BMP);
    pout(OBS_P_GR_PicRead, RA_VIEW_PIC);
    ev_fill(0u, BMP);
    ev_fill(WND, 0u);
    s = pdos_shadow_find(PDOS_SK_BITMAP, BMP, PDOS_RS_DOS);
    CHECK(s != NULL && pdos_cityview_owns(s) && pdos_shadow_res(s) == PDOS_RES_MAP,
          "the view port's bitmap, created inside GR_PicRead: claimed at the device resolution");
    s = pdos_shadow_find(PDOS_SK_WINDOW, WND, PDOS_RS_DOS);
    CHECK(s != NULL && pdos_cityview_owns(s) && pdos_shadow_res(s) == PDOS_RES_LOGICAL &&
              pdos_cityview_diag()->absorbed >= 2u,
          "the window claimed at the logical resolution; the core's drawings on both absorbed");
    /* the port's bitmap replaced (GR_PortDataToBitmap): read at the claim */
    argp(ARGS2, 0, PORT_VIEW);
    pin(OBS_P_GR_PortDataToBitmap, RA_VIEW_BITS);
    w16(PORT_VIEW + 0x1Au, BMP2);
    pout(OBS_P_GR_PortDataToBitmap, RA_VIEW_BITS);
    ev_bitmap(BMP_OTHER, 64, 64);
    ev_fill(0u, BMP2);
    ev_fill(0u, BMP_OTHER);
    s = pdos_shadow_find(PDOS_SK_BITMAP, BMP2, PDOS_RS_DOS);
    CHECK(s != NULL && pdos_cityview_owns(s) &&
              !pdos_cityview_owns(pdos_shadow_find(PDOS_SK_BITMAP, BMP_OTHER, PDOS_RS_DOS)),
          "the replacing bitmap claimed (the port read at the exit); another bitmap not");
    argp(ARGS2, 0, TEXT_NAME);
    argw(ARGS2, 3, 2);
    pin(OBS_P_DrawCenteredShadowedScreenText, RA_VIEW_NAME);
    pout(OBS_P_DrawCenteredShadowedScreenText, RA_VIEW_NAME);
    argp(ARGS2, 0, TEXT_YEAR);
    argw(ARGS2, 3, 0x11);
    pin(OBS_P_DrawCenteredShadowedScreenText, RA_VIEW_LINE);
    pout(OBS_P_DrawCenteredShadowedScreenText, RA_VIEW_LINE);
    CHECK(pdos_cityview_diag()->texts == 2u, "the name and the year taken (ruling 6)");
    pin(OBS_P_CopyPortToWindow, RA_VIEW_COPY);
    d = pdos_cityview_diag();
    CHECK(d->renders == 1u && d->houses == 1u && d->roads == 7u && d->buildings == 1u && d->wonders == 2u &&
              d->cell_bad == 0u && d->citizens == 4u,
          "the copy: one pass (1 house, 3 roads and 4 stubs, 1 building, big wonder 3 and wonder 4), 4 citizens "
          "(%u %u %u %u %u %u)", d->houses, d->roads, d->buildings, d->wonders, d->cell_bad, d->citizens);
    ref_view(0);
    ref_citizens();
    CHECK(diff_exp(p0, 0, 0, W, H) == 0, "page 0: the DOS view pixel for pixel (%d differ)", diff_exp(p0, 0, 0, W, H));
    CHECK(count_v(p0, 15u, 120, 2, 200, 6) > 0 && count_v(p0, 15u, 120, 15, 200, 19) > 0 &&
              count_v(p0, 0u, 121, 3, 201, 7) > 0,
          "the name at y 2 and the year at y 15 in colour 15 over their colour-0 shadows (font 6)");
    CHECK(m->dac.v[100][0] == g_pic[pic_index(PDOS_F_HILL_PIC)].m0[300] && pdos_ma()->dac.v[100][0] == 33u,
          "the N DAC: HILL.PIC's (R:1FA1:026C); the play palette untouched");
    CHECK(pdos_scene_is_ready(88u) && pdos_scene_is_ready(25u) && logged("cityview_draw", 1) != 0 &&
              logged("cityview_cycle", 4) != 0,
          "rows 88 and 25 ready; logged cityview_draw and the cycling slot 4");
    pout(OBS_P_CopyPortToWindow, RA_VIEW_COPY);
    n = 0;
    advance(3000000u);
    for (i = 0x40; i <= 0x4F; i++) {
        n += m->dac.v[i][0] != g_pic[pic_index(PDOS_F_HILL_PIC)].m0[3 * i];
    }
    CHECK(n > 0 && m->dac.v[0x50][0] == g_pic[pic_index(PDOS_F_HILL_PIC)].m0[3 * 0x50],
          "three seconds on: slot 4 (40h..4Fh) has cycled, 50h not");
    pin(OBS_P_WaitForKeyOrClick, RA_VIEW_WAIT);
    pout(OBS_P_WaitForKeyOrClick, RA_VIEW_WAIT);
    ev_destroy(WND);
    CHECK(count_v(p0, 0u, 0, 0, W, H) == W * H && m->dac.v[100][0] == 33u && m->dac.v[7][0] == 33u &&
              pdos_fx_exit_pending() < 0 && logged("cityview_end", PDOS_EXIT_1BEB) != 0 &&
              pdos_cityview_diag()->back_to_city == 1u,
          "the window destroyed over the city screen: page 0 black, R:0238:1BEB's end (the play palette) at once, no "
          "exit kind (the city screen's own end gives it; O19:0FC7..0FCF)");
    CHECK(pdos_scene_is_ready(25u) && pdos_scene_is_ready(88u) && !pdos_cityview_shown(),
          "row 25 back to the city window's readiness; row 88 kept to ShowCityView's return");
    pout_at(OBS_P_ShowCityView, RA_ANY, ARGS);
    CHECK(!pdos_scene_is_ready(88u) && pdos_scene_depth() == 2 && pdos_scene_top()->row == 25u &&
              pdos_scene_is_ready(97u) && pdos_scene_is_ready(25u) && pdos_cityview_wnd() == 0u,
          "ShowCityView's return: row 88 back, the city screen's rows on top again");
    ev_destroy(WND_CITY);
    pout_at(OBS_P_ProcessCity, RA_ANY, ARGS2);
    pdos_scene_set_ready(97u, 0);
    pdos_scene_set_ready(25u, 0);

    /* a new wonder (mode 1Ch: wonder 4): pass 1 without it, 60 frames, then pass 2 and the dissolve */
    setup();
    city_mem(0u, 0xFF);
    view_open(0x1C, WND);
    ref_view(1);
    CHECK(pdos_cityview_diag()->renders == 1u && diff_exp(p0, 0, 0, W, H) == 0 && pdos_scene_wants_n() &&
              logged("cityview_built", 60) != 0,
          "mode 1Ch: pass 1 without wonder 4, no citizens (%d differ); the 60 frames (O19:0F3D)",
          diff_exp(p0, 0, 0, W, H));
    advance(500000u);
    CHECK(pdos_cityview_diag()->renders == 1u, "half a second on: still pass 1");
    advance(5000000u);
    ref_view(0);
    CHECK(pdos_cityview_diag()->renders == 2u && pdos_cityview_diag()->dissolves == 1u &&
              diff_exp(p0, 0, 0, W, H) == 0,
          "after them: pass 2 with the wonder dissolved in (G#10(1, 10)) (%d differ)", diff_exp(p0, 0, 0, W, H));
    ev_destroy(WND);
    pout_at(OBS_P_ShowCityView, RA_ANY, ARGS);
    CHECK(!pdos_cityview_shown() && !pdos_scene_is_ready(88u) && pdos_fx_exit_pending() == PDOS_EXIT_1BEB &&
              m->dac.v[100][0] == g_pic[pic_index(PDOS_F_HILL_PIC)].m0[300] && pdos_cityview_diag()->back_to_city == 0u,
          "its end to the play frame: the exit kind 1BEB from the view's DAC (decision 3), not back to a city screen");

    /* an unreadable state at the copy */
    setup();
    city_mem(0u, 0xFF);
    memset(p0->px, 3, (size_t)p0->stride * (size_t)p0->h);
    argw(ARGS, 0, CITY);
    argw(ARGS, 1, -1);
    pin_at(OBS_P_ShowCityView, RA_ANY, ARGS);
    g_unreadable = 1;
    pin(OBS_P_CopyPortToWindow, RA_VIEW_COPY);
    g_unreadable = 0;
    CHECK(pdos_cityview_diag()->unread == 1u && pdos_cityview_diag()->renders == 0u && !pdos_scene_is_ready(88u) &&
              count_v(p0, 3u, 0, 0, W, H) == W * H,
          "the state unreadable at the copy: counted, nothing drawn, row 88 not ready");
    pout(OBS_P_CopyPortToWindow, RA_VIEW_COPY);
    pout_at(OBS_P_ShowCityView, RA_ANY, ARGS);
    CHECK(!pdos_cityview_shown(), "its end without a window");

    /* walls (wonder 7 here: from 2Dh), the coast and the 1000h improvement */
    setup();
    city_mem(0x40000u | 0x80u | 0x1000u, CITY);
    view_open(-1, WND);
    {
        PdosCvCut c;
        int bad = 0;
        (void)pdos_cityview_building_cut(17, 1, &c);
        /* (10, 30) under no wall; (50, 30) the wall slot at x 2Dh, row 28 of the cut */
        bad += p0->px[30 * W + 10] != g_pic[pic_index(PDOS_F_HILL_PIC)].px[30 * W + 10];
        bad += p0->px[30 * W + 50] != (q_pic(c.file)->px[(c.y + 28) * W + c.x + 5] != 0u
                                           ? q_pic(c.file)->px[(c.y + 28) * W + c.x + 5]
                                           : g_pic[pic_index(PDOS_F_HILL_PIC)].px[30 * W + 50]);
        CHECK(bad == 0, "the walls from 2Dh when wonder 7 is the city's (O19:09F5)");
        (void)pdos_cityview_building_cut(22, 1, &c);
        bad = 0;
        /* the coast's piece at x 0 (y 6Ch); x 0ACh skipped to 0BFh */
        bad += p0->px[(0x6C + 3) * W + 2] != (q_pic(c.file)->px[(c.y + 3) * W + c.x + 2] != 0u
                                                  ? q_pic(c.file)->px[(c.y + 3) * W + c.x + 2]
                                                  : g_pic[pic_index(PDOS_F_HILL_PIC)].px[(0x6C + 3) * W + 2]);
        CHECK(bad == 0 && pdos_cityview_diag()->buildings == 6u + 7u + 1u + 7u + 1u + 1u,
              "the coast's piece at (0, 6Ch); 6 walls, 7 coast pieces (0ACh skipped) and the pier, 7 pieces of 1000h "
              "and the end, the grid's building (%u)", pdos_cityview_diag()->buildings);
    }
    ev_destroy(WND);
    pout_at(OBS_P_ShowCityView, RA_ANY, ARGS);
}

/* ---- OPT-GFX-EGA-04: the view and the founding with the program's driver EGA ------------------------------------ */
static void found_open(void);
static void found_steps(int n);

static void test_ega(void)
{
    PdosMach *m;
    PdosSurf *p0;
    PdosDac dac;
    int k, n, i;
    setup();
    pdos_ega_select(1);
    m = pdos_mn();
    p0 = &m->page[0];
    dac = m->dac;
    city_mem(0u, 0xFF);
    view_open(-1, WND);
    g_ega_ref = 1;
    ref_view(0);
    ref_citizens();
    CHECK(pdos_cityview_diag()->renders == 1u && diff_exp(p0, 0, 0, W, H) == 0,
          "EGA: the view's pictures through their E0 tables, EGA colour 0 transparent (%d differ)",
          diff_exp(p0, 0, 0, W, H));
    CHECK(memcmp(m->dac.v, dac.v, sizeof dac.v) == 0 && logged("cityview_cycle", 4) == 0,
          "EGA: no HILL.PIC palette (EGRAPHIC takes no M0) and no cycling slot 4 (O19:0EC1)");
    advance(3000000u);
    CHECK(memcmp(m->dac.v, dac.v, sizeof dac.v) == 0, "EGA: three seconds on, the DAC unchanged");
    ev_destroy(WND);
    n = count_v(p0, 0u, 0, 0, W, H);
    CHECK(n < W * H && diff_exp(p0, 0, 0, W, H) == 0 && pdos_fx_exit_pending() < 0 &&
              logged("cityview_end", PDOS_EXIT_NONE) != 0 && logged("cityview_end", PDOS_EXIT_1BEB) == 0,
          "EGA: the window destroyed: O19:0FAD to 0FD4, page 0 keeps the view, no R:0238:1BEB, no exit kind");
    pout_at(OBS_P_ShowCityView, RA_ANY, ARGS);
    CHECK(!pdos_cityview_shown() && count_logged("cityview_end") == 1, "EGA: the view's return, one end");

    /* the founding, cut short: HILL.PIC and the settlers through E0, no fade (O22:10EC), no black DAC at its end */
    setup();
    pdos_ega_select(1);                             /* pdos_compose_reset gives VGA again (pdos_mach_reset) */
    dac = m->dac;
    city_mem(0u, 0xFF);
    found_open();
    pin(OBS_P_CopyPortToWindow, RA_FOUND_FIRST);
    pout(OBS_P_CopyPortToWindow, RA_FOUND_FIRST);
    ref_fill_pic(PDOS_F_HILL_PIC);
    CHECK(pdos_scene_is_ready(109u) && diff_exp(p0, 0, 12, W, H) == 0 && memcmp(m->dac.v, dac.v, sizeof dac.v) == 0,
          "EGA founding: the first copy, HILL.PIC through its E0, no palette (O22:0F54) (%d differ)",
          diff_exp(p0, 0, 12, W, H));
    found_steps(3);
    for (k = 0; k < 4; k++) {
        int x = 0x52, cel = (k + x) & 3;
        ref_blit(g_exp, PDOS_F_SETTLERS_PIC, 1, 16 * cel + 1, 0x2F, 0x0F, x + 13 * k, 120 + ((10 * k) & 15));
    }
    CHECK(diff_exp(p0, 0, 12, W, H) == 0, "EGA founding: the figures through SETTLERS.PIC's E0 (%d differ)",
          diff_exp(p0, 0, 12, W, H));
    ev_destroy(WND2);
    advance(3000000u);
    CHECK(logged("found_fade", 10) == 0 && memcmp(m->dac.v, dac.v, sizeof dac.v) == 0,
          "EGA founding: its window closed, no fade to black (O22:10EC, VGA only)");
    pout_at(OBS_P_ShowCityFoundedAnimation, RA_ANY, ARGS2 + 0x100u);
    n = 0;
    for (i = 0; i < 256; i++) {
        n += memcmp(m->dac.v[i], dac.v[i], 3) != 0;
    }
    CHECK(!pdos_cityview_shown() && count_v(p0, 0u, 0, 0, W, H) == W * H && n == 0 &&
              logged("found_end", PDOS_EXIT_1BEB) != 0,
          "EGA founding, no view: page 0 black and R:0238:1BEB's kind (O22:1123..113E, ungated), the DAC kept (%d)", n);
    g_ega_ref = 0;
    pdos_ega_select(0);
    CHECK(m->vga == 1u && pdos_ma()->vga == 1u && !pdos_ega_active(), "the driver VGA again");
}

/* ---- the founding --------------------------------------------------------------------------------------- */
static void found_open(void)
{
    argw(ARGS2 + 0x100u, 0, CITY);
    pin_at(OBS_P_ShowCityFoundedAnimation, RA_ANY, ARGS2 + 0x100u);
    pin(OBS_P_GR_DialogOpen, RA_FOUND_DLG);
    ev_dlg(WND2, 148u);
    pout(OBS_P_GR_DialogOpen, RA_FOUND_DLG);
    argw(ARGS2, 0, 0xD05);
    argp(ARGS2, 2, PORT_HILL);
    pin(OBS_P_LoadPictureToPortBitmap, RA_FOUND_HILL);
    ev_bitmap(BMP3, 512, 320);
    w16(PORT_HILL + 0x1Au, BMP3);
    pout(OBS_P_LoadPictureToPortBitmap, RA_FOUND_HILL);
    argp(ARGS2, 0, TEXT_CAPTION);
    argw(ARGS2, 3, 4);
    pin(OBS_P_DrawCenteredShadowedScreenText, RA_FOUND_CAPTION);
    pout(OBS_P_DrawCenteredShadowedScreenText, RA_FOUND_CAPTION);
}

static void found_steps(int n)
{
    int k;
    for (k = 0; k < n; k++) {
        pin(OBS_P_CopyPortToWindow, RA_FOUND_STEP);
        pout(OBS_P_CopyPortToWindow, RA_FOUND_STEP);
    }
}

static void test_found(void)
{
    PdosMach *m;
    PdosSurf *p0;
    PdosDac target;
    int k, bad, i;
    setup();
    m = pdos_mn();
    p0 = &m->page[0];
    for (i = 0; i < 256; i++) {
        pdos_ma()->dac.v[i][0] = 33u;
    }
    city_mem(0u, 0xFF);
    found_open();
    CHECK(pdos_cityview_shown() && !pdos_scene_is_ready(109u) && !pdos_cityview_pointer_hidden() &&
              pdos_cityview_diag()->texts == 1u && logged("found", CITY) != 0,
          "ShowCityFoundedAnimation: the scene runs, row 109 not ready before its first copy; the caption taken");
    pin(OBS_P_CopyPortToWindow, RA_FOUND_FIRST);
    pout(OBS_P_CopyPortToWindow, RA_FOUND_FIRST);
    ref_fill_pic(PDOS_F_HILL_PIC);
    CHECK(pdos_scene_is_ready(109u) && pdos_scene_is_ready(25u) && pdos_scene_wants_n() &&
              pdos_cityview_pointer_hidden() && diff_exp(p0, 0, 12, W, H) == 0 &&
              m->dac.v[9][1] == g_pic[pic_index(PDOS_F_HILL_PIC)].m0[28] && count_v(p0, 0u, 100, 4, 220, 7) > 0,
          "the first copy: rows 109 and 25 ready, HILL.PIC with its palette, the caption at (160, 4) in colour 0, "
          "the pointer hidden (O22:0ED2)");
    found_steps(3);
    ref_fill_pic(PDOS_F_HILL_PIC);
    for (k = 0; k < 4; k++) {
        int x = 0x52, cel = (k + x) & 3;
        ref_blit(g_exp, PDOS_F_SETTLERS_PIC, 1, 16 * cel + 1, 0x2F, 0x0F, x + 13 * k, 120 + ((10 * k) & 15));
    }
    CHECK(pdos_cityview_diag()->found_steps == 3u && diff_exp(p0, 0, 12, W, H) == 0,
          "three step copies: the strip restored and the figures of step 52h only (%d differ)",
          diff_exp(p0, 0, 12, W, H));
    ev_destroy(WND2);
    CHECK(!pdos_scene_is_ready(25u) && pdos_scene_is_ready(109u) && logged("found_fade", 10) != 0,
          "the founding's window closed: row 25 back, the fade to black R:0000:04D4(10) (O22:10FC)");
    /* the view (-3) at once, as the core does */
    argw(ARGS, 0, CITY);
    argw(ARGS, 1, -3);
    pin_at(OBS_P_ShowCityView, RA_ANY, ARGS);
    CHECK(pdos_scene_is_ready(88u), "ShowCityView(-3) over the ready founding: row 88 ready at once");
    pin(OBS_P_GR_DialogOpen, RA_VIEW_DLG);
    ev_dlg(WND, 148u);
    pout(OBS_P_GR_DialogOpen, RA_VIEW_DLG);
    pin(OBS_P_CopyPortToWindow, RA_VIEW_COPY);
    pout(OBS_P_CopyPortToWindow, RA_VIEW_COPY);
    ref_fill_pic(PDOS_F_HILL_PIC);
    for (k = 0; k < 4; k++) {
        int x = 0x52, cel = (k + x) & 3;
        ref_blit(g_exp, PDOS_F_SETTLERS_PIC, 1, 16 * cel + 1, 0x2F, 0x0F, x + 13 * k, 120 + ((10 * k) & 15));
    }
    CHECK(pdos_cityview_diag()->renders == 1u && diff_exp(p0, 0, 12, W, H) == 0,
          "the view composed while the fade runs: page 0 still the founding");
    advance(3000000u);
    ref_view(0);
    CHECK(pdos_cityview_diag()->fades == 2u && diff_exp(p0, 0, 0, W, H) == 0,
          "after the fade: the view on page 0 (no citizens for -3), its fade-in started (%d differ)",
          diff_exp(p0, 0, 0, W, H));
    advance(3000000u);
    pdos_dac_from_m0(&target, &g_hill_pal);
    bad = 0;
    for (i = 0; i < 256; i++) {
        bad += memcmp(m->dac.v[i], target.v[i], 3) != 0 && (i < 0x40 || i > 0x4F);
    }
    CHECK(bad == 0, "the fade-in to HILL.PAL (R:0000:04AA(15), O19:0EB9) reached (%d entries differ)", bad);
    CHECK(pdos_cityview_pointer_hidden(), "the pointer hidden through the view inside the founding");
    ev_destroy(WND);
    pout_at(OBS_P_ShowCityView, RA_ANY, ARGS);
    CHECK(count_v(p0, 0u, 0, 0, W, H) == W * H && pdos_fx_exit_pending() == PDOS_EXIT_1BEB &&
              logged("cityview_end", PDOS_EXIT_1BEB) != 0,
          "the view's end: page 0 black, the exit kind 1BEB");
    pout_at(OBS_P_ShowCityFoundedAnimation, RA_ANY, ARGS2 + 0x100u);
    CHECK(!pdos_cityview_shown() && !pdos_cityview_pointer_hidden() && !pdos_scene_is_ready(109u) &&
              !pdos_scene_is_ready(88u) && logged("found_end", PDOS_EXIT_NONE) != 0 &&
              count_logged("cityview_end") == 1,
          "the founding's return: one end (the view's), the rows back, the pointer shown");

    /* cut short: a key pending, no view */
    setup();
    city_mem(0u, 0xFF);
    found_open();
    pin(OBS_P_CopyPortToWindow, RA_FOUND_FIRST);
    pout(OBS_P_CopyPortToWindow, RA_FOUND_FIRST);
    found_steps(2);
    ev_destroy(WND2);
    pout_at(OBS_P_ShowCityFoundedAnimation, RA_ANY, ARGS2 + 0x100u);
    CHECK(!pdos_cityview_shown() && count_v(p0, 0u, 0, 0, W, H) == W * H &&
              pdos_fx_exit_pending() == PDOS_EXIT_1BEB && logged("found_end", PDOS_EXIT_1BEB) != 0 &&
              !pdos_scene_is_ready(109u) && !pdos_cityview_pointer_hidden(),
          "no view: the fade cut short with the scene, page 0 black and R:0238:1BEB at once (O22:1123..113E)");
    CHECK(pdos_mn()->dac.v[9][1] == 0u && pdos_mn()->dac.v[200][2] == 0u, "the N DAC black (the fade's end)");
}

/* ---- the animations ------------------------------------------------------------------------------------- */
static void test_anim(void)
{
    PdosMach *m;
    PdosSurf *p0;
    int f, k;
    uint8_t up[W * 100];
    setup();
    m = pdos_mn();
    p0 = &m->page[0];
    city_mem(0u, 0xFF);
    view_open(-2, WND);
    ref_view(0);
    CHECK(diff_exp(p0, 0, 0, W, H) == 0 && pdos_cityview_diag()->citizens == 0u && logged("cityview_cycle", 4) != 0,
          "the view -2: drawn at once, no citizens, the cycling started and stopped (O19:0FE6)");
    pout_at(OBS_P_ShowCityView, RA_ANY, ARGS);
    CHECK(pdos_cityview_shown() && !pdos_scene_is_ready(88u) && !pdos_scene_is_ready(25u),
          "its return before the animation: rows 88 and 25 back, the view kept (its window open)");
    memcpy(up, p0->px, sizeof up);
    pin_at(OBS_P_PlayCivilDisorderAnimation, RA_ANY, ARGS);
    CHECK(pdos_scene_top() != NULL && pdos_scene_top()->row == 112u && pdos_scene_is_ready(112u) &&
              pdos_scene_wants_n() && pdos_cityview_pointer_hidden() && logged("anim", PDOS_CV_ANIM_RIOT) != 0,
          "PlayCivilDisorderAnimation: row 112 ready, the pointer hidden");
    argw(ARGS2, 0, 0xD0E);
    argp(ARGS2, 2, PORT_WORK);
    pin(OBS_P_GR_PicRead, RA_DIS_PIC);
    ev_bitmap(BMP3, 512, 320);
    w16(PORT_WORK + 0x1Au, BMP3);
    pout(OBS_P_GR_PicRead, RA_DIS_PIC);
    ev_fill(0u, BMP3);
    CHECK(pdos_cityview_owns(pdos_shadow_find(PDOS_SK_BITMAP, BMP3, PDOS_RS_DOS)),
          "the animation's work port claimed");
    for (f = 0; f <= 20; f++) {
        pin(OBS_P_CopyPortToWindow, RA_DIS_COPY);
        pout(OBS_P_CopyPortToWindow, RA_DIS_COPY);
    }
    ref_view(0);
    for (k = 0; k < 4; k++) {
        int x = 52 + ADX[k], y = ADY[k] + 0x84, cel = (20 + 3 * k) % 10;
        ref_blit(g_exp, PDOS_F_RIOT_PIC, 79 * (cel % 4) + 1, 64 * (cel / 4) + 1, 78, 63, x, y);
    }
    CHECK(pdos_cityview_diag()->anim_frames == 21u && memcmp(up, p0->px, sizeof up) == 0 &&
              diff_exp(p0, 0, 0, W, H) == 0,
          "21 frames: the upper half kept, the lower half restored with the four rioters of frame 20 at c 52 "
          "(%d differ)", diff_exp(p0, 0, 0, W, H));
    pin(OBS_P_CopyPortToWindow, RA_DIS_END);
    pout(OBS_P_CopyPortToWindow, RA_DIS_END);
    CHECK(pdos_cityview_diag()->anim_frames == 21u, "the closing copy draws no frame");
    ev_destroy(WND);
    CHECK(pdos_scene_is_ready(112u) && pdos_cityview_shown(), "the view's window closed inside: the frame stays");
    pout_at(OBS_P_PlayCivilDisorderAnimation, RA_ANY, ARGS);
    CHECK(!pdos_cityview_shown() && !pdos_scene_is_ready(112u) && pdos_fx_exit_pending() == PDOS_EXIT_1B44 &&
              logged("anim_end", 21) != 0 && !pdos_cityview_pointer_hidden(),
          "its return: the exit kind 1B44, row 112 back, the pointer shown");

    /* the invaders: DAC FDh (3, 3, 3), eight figures */
    setup();
    city_mem(0u, 0xFF);
    view_open(-2, WND);
    pout_at(OBS_P_ShowCityView, RA_ANY, ARGS);
    pin_at(OBS_P_PlayCityCaptureAnimation, RA_ANY, ARGS);
    CHECK(pdos_scene_is_ready(111u) && m->dac.v[0xFD][0] == 3u && m->dac.v[0xFD][1] == 3u && m->dac.v[0xFD][2] == 3u,
          "PlayCityCaptureAnimation: row 111 ready, DAC FDh = (3, 3, 3) (O19:1698)");
    argw(ARGS2, 0, 0xD11);
    argp(ARGS2, 2, PORT_WORK);
    pin(OBS_P_GR_PicRead, RA_CAP_PIC);
    pout(OBS_P_GR_PicRead, RA_CAP_PIC);
    for (f = 0; f <= 20; f++) {
        pin(OBS_P_CopyPortToWindow, RA_CAP_COPY);
        pout(OBS_P_CopyPortToWindow, RA_CAP_COPY);
    }
    ref_view(0);
    for (k = 7; k >= 0; k--) {
        int x = 50 - 48 * k, cel = 20 % 10;          /* frame 20: c = (-80 + 160) * 10 / 16 = 50 */
        if (x > -48) {
            ref_blit(g_exp, PDOS_F_INVADER2_PIC, 79 * (cel % 4), 61 * (cel / 4) + 2, 78, 60, x, 0x84);
        }
    }
    CHECK(diff_exp(p0, 0, 100, W, H) == 0,
          "frame 20: INVADER2's invaders 0, 1 and 2 at c 50 (x 50, 2, -46) (%d differ)",
          diff_exp(p0, 0, 100, W, H));
    ev_destroy(WND);
    pout_at(OBS_P_PlayCityCaptureAnimation, RA_ANY, ARGS);
    CHECK(!pdos_cityview_shown() && pdos_fx_exit_pending() == PDOS_EXIT_1B44, "its end: 1B44");

    /* an animation with no DOS view under it: nothing drawn, no row */
    setup();
    pin_at(OBS_P_PlayCelebrationAnimation, RA_ANY, ARGS);
    CHECK(!pdos_scene_is_ready(113u) && pdos_cityview_shown(), "a celebration without a view: row 113 not ready");
    pin(OBS_P_CopyPortToWindow, 0x11B0261Au);
    pout_at(OBS_P_PlayCelebrationAnimation, RA_ANY, ARGS);
    CHECK(!pdos_cityview_shown() && pdos_cityview_diag()->anim_frames == 0u && pdos_fx_exit_pending() == -1,
          "no frame drawn, no exit kind");
    CHECK(strncmp(pdos_cityview_diag_line(), "cityview views 0 renders 0", 26) == 0, "the diag line: \"%s\"",
          pdos_cityview_diag_line());
}

int main(int argc, char **argv)
{
    (void)argc;
    (void)argv;
    build_font();
    build_pics();
    build_tables();
    CHECK(pdos_font_parse(g_font, sizeof g_font, &g_set) == PDOS_D_OK, "the synthetic font parses");
    pdos_glyph_fonts(&g_set);
    test_rules();
    test_p98_rules();
    test_view();
    test_found();
    test_anim();
    test_ega();
    pdos_cityview_set_log(NULL, NULL);
    pdos_cityview_set_query(NULL);
    pdos_fx_set_log(NULL, NULL);
    pdos_shadow_set_query(NULL);
    pdos_shadow_reset();
    pdos_scene_reset();
    pdos_glyph_fonts(NULL);
    return pdos_check_finish("test_pdos_cityview");
}
