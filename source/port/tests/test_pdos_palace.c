/*
 * test_pdos_palace.c - the DOS palace of extension D7j (present/dos/pdos_scn_palace.c, pdos_prov.c's T7 rule;
 * docs/verify/BRIEF-d7.md unit D7j, decisions 3 and 8, rulings 3, 8 and 15; docs/dos/SCENES-PLAY.md 7.8):
 *   - the listing's rules: the section shapes (O17:0B1E..0B5D), ComputeSlotPieces O17:0CFE's piece types for the
 *     palace (actual 1) and the preview (actual 0), LoadSprites O17:0E95's cuts (quadrants, the wide pieces), the y
 *     offset index of DrawPiece O17:0E2F, the digit and letter conditions (O17:014E..0168, 01D3), the two choices by
 *     key and by click with the snapping (1158:0261..035F as O17:0231..030C; 1158:0833..0868 as O17:06C8..0708), the
 *     garden and strip files (O17:0C00, 0C40, 08BE);
 *   - OPT-GFX-PC98-06 (docs/pc98-graphics-record.md 4.13): the PC-98's cultures by tribe, the castle file names, the
 *     y offsets D:4A32, the gardens' files and places, the labels' places;
 *   - the composer O17:07EC on synthetic pictures and tables: the x walk from 16 at y 36 (an unbuilt section's step
 *     48, section 2's -24), each piece's cut, place and y offset, colour 0 transparent, the background (CBACK, or SAD
 *     for the sad palace), the strip at y 135 and the gardens at (0 or 184, 94 or 105), a missing picture counted;
 *   - the preview O17:030E..06AE (page 1 on page 0, the panel, the heading, three boxes with the new level's pieces in
 *     the three styles and their digits), the prompt box and a label;
 *   - pdos_prov's T7 rule (pictures 4457..4469, LoadPalaceSectionSprites's device cuts -> CASTLE<L>.PIC pieces);
 *   - the improvement and the view from a synthetic stream through the scene engine, the shadow engine and the module:
 *     the rows ready (124, 104, 25) and the N frame, the palette (the play palette, CBACK's entries over it), the
 *     palace window and port claimed (every core drawing absorbed; the port's replaced bitmap followed at the device
 *     resolution, a DrawTile buffer of the preview with no shadow), the KING box's dialog 136 anchored at DOS's
 *     (20, 16) (a dialog 136 after it not), the prompt and the labels at the core's
 *     positions, the choices at the waits' exits, the preview, the old palace again after the style, row 104 ending
 *     at GR_DialogClose's entry, the reveal G#10(1, 20) on its own grid (146 frames, PDOS_SEQ_FX_DISSOLVE), the end
 *     at the window's destruction (rows back, the exit kind R:0238:1B44 named), the pointer rule, a garden's choice
 *     without a preview, a refused choice, the arrival's call left to D7l, an unreadable state;
 *   - the sad tail helpers for D7l (the fade's condition, page 0 black and SAD's palette).
 * The streams are synthetic ObsEvent / ObsProbe values (tests/pdos_obs.h), the emulated memory is a table of the
 * test's own and every query is injected (PdosShadowQ, PdosPalaceQ): no emulation runs.  The pictures, tables, texts
 * and the font are synthetic and hand-written; no DOS byte is held.
 * Usage: test_pdos_palace <gamedata> <outdir>
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../present/dos/pdos_clock.h"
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
#include "../present/dos/pdos_scene.h"
#include "../present/dos/pdos_scn_palace.h"
#include "../present/dos/pdos_shadow.h"
#include "../present/dos/pdos_tl.h"
#include "pdos_check.h"
#include "pdos_obs.h"

/* the core's globals the module reads (pdos_scn_palace.c; claude/src) */
#define VA_LEVEL 0x135000DCu
#define VA_VARIANT 0x135000C4u
#define VA_PORT_BMP 0x13500070u                 /* g_palacePort 1350:0056 + 1Ah */
#define VA_CLICK_Y 0x1328000Eu
#define VA_CLICK_X 0x13280010u
#define VA_CLICK_BUTTON 0x13280012u

/* the call sites (return addresses) of the core's palace functions (claude/src seg 1158) */
#define RA_ANY 0x12180229u                      /* RunPalaceImprovement's / the view's caller */
#define RA_KING 0x1158004Au
#define RA_VIEW_FIRST 0x11580054u
#define RA_PROMPT 0x115800A2u
#define RA_DIGIT 0x1158016Au
#define RA_LETTER 0x115801EBu
#define RA_WAIT1 0x11580266u
#define RA_WAIT2 0x11580838u
#define RA_VIEW_NEW 0x115808A5u
#define RA_VIEW_ARRIVAL 0x11D806BBu
#define RA_OPEN_DLG 0x115809B9u
#define RA_OPEN_PORT 0x11580A2Cu
#define RA_CLOSE 0x115808BBu                    /* GR_DialogClose in ClosePalaceView (any ra) */
#define RA_FINAL_WAIT 0x11580A90u               /* the view's wait (not one of the module's) */

/* the test's own far pointers */
#define ARGS 0x30000100u
#define STR_TEXT 0x31000100u

#define WND 0x0148u                             /* the palace window (dialog 148) */
#define WND2 0x0150u                            /* the second one (after the commit) */
#define BMP 0x0B10u                             /* the palace port's bitmap */
#define BMP2 0x0B20u                            /* its replacement (GR_PortDataToBitmap in OpenPalaceView) */
#define TILE 0x0B30u                            /* a DrawTile buffer of the preview (DrawTileImpl's image) */
#define KBOX 0x0136u                            /* the KING box's dialog 136 (ShowTextDialog 1158:0045) */
#define KBOX2 0x0137u                           /* a dialog 136 outside it */
#define BG 5u                                   /* CBACK's synthetic pixels */
#define SADV 6u                                 /* SAD's */

#define W 320
#define H 200

/* ---- the emulated memory ------------------------------------------------------------------------------- */
#define NSEG 4
static const uint16_t g_sel[NSEG] = {0x1350u, 0x1328u, 0x3000u, 0x3100u};
static uint8_t g_mem[NSEG][65536];
static int g_unreadable;
static uint16_t g_ax;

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

static uint16_t q_ret_ax(void)
{
    return g_ax;
}

static void w16(uint32_t vptr, uint16_t v)
{
    uint8_t *s = seg_of(vptr);
    s[vptr & 0xFFFFu] = (uint8_t)(v & 0xFFu);
    s[(vptr + 1u) & 0xFFFFu] = (uint8_t)(v >> 8);
}

static void wstr(uint32_t vptr, const char *t)
{
    uint8_t *s = seg_of(vptr);
    size_t i;
    for (i = 0u; i <= strlen(t); i++) {
        s[(vptr + i) & 0xFFFFu] = (uint8_t)t[i];
    }
}

static void argw(unsigned i, int v)
{
    w16(ARGS + 2u * i, (uint16_t)(int16_t)v);
}

static void argp(unsigned i, uint32_t vptr)
{
    w16(ARGS + 2u * i, (uint16_t)(vptr & 0xFFFFu));
    w16(ARGS + 2u * i + 2u, (uint16_t)(vptr >> 16));
}

/* the palace state in the core's memory and in a PdosPalaceState */
static void st_set(PdosPalaceState *st, const int lv[12], const int va[12])
{
    int i;
    for (i = 0; i < PDOS_PALACE_SECTIONS; i++) {
        st->level[i] = (int16_t)lv[i];
        st->variant[i] = (int16_t)va[i];
    }
}

static void mem_state(const PdosPalaceState *st)
{
    int i;
    for (i = 0; i < PDOS_PALACE_SECTIONS; i++) {
        w16(VA_LEVEL + 2u * (uint32_t)i, (uint16_t)st->level[i]);
        w16(VA_VARIANT + 2u * (uint32_t)i, (uint16_t)st->variant[i]);
    }
}

static void click(int button, int x, int y)
{
    w16(VA_CLICK_BUTTON, (uint16_t)button);
    w16(VA_CLICK_X, (uint16_t)(int16_t)x);
    w16(VA_CLICK_Y, (uint16_t)(int16_t)y);
}

/* ---- the synthetic pictures and tables ---------------------------------------------------------------- */
static uint8_t g_castle_px[5][W * H];
static PdosPic g_castle[5];
static uint8_t g_cback_px[W * H];
static PdosPic g_cback;
static uint8_t g_sad_px[W * H];
static PdosPic g_sad;
static uint8_t g_strip_px[3][W * 65];
static PdosPic g_strip[3];
static uint8_t g_brush_px[6][30 * 20];
static PdosPic g_brush[6];
static int g_missing = -1;                      /* a file the store does not give */
static int g_pics_asked;

static uint8_t castle_v(int level, int x, int y)
{
    return (uint8_t)(((x + y) % 5 == 0) ? 0 : 16 + (x * 7 + y * 13 + level * 31) % 230);
}

static void build_pics(void)
{
    int l, x, y, i;
    for (l = 0; l < 5; l++) {
        for (y = 0; y < H; y++) {
            for (x = 0; x < W; x++) {
                g_castle_px[l][y * W + x] = castle_v(l, x, y);
            }
        }
        memset(&g_castle[l], 0, sizeof g_castle[l]);
        g_castle[l].w = W;
        g_castle[l].h = H;
        g_castle[l].px = g_castle_px[l];
    }
    memset(g_cback_px, BG, sizeof g_cback_px);
    memset(&g_cback, 0, sizeof g_cback);
    g_cback.w = W;
    g_cback.h = H;
    g_cback.px = g_cback_px;
    g_cback.has_m0 = 1u;
    g_cback.m0_first = 0u;
    g_cback.m0_last = 15u;
    for (i = 0; i < 48; i++) {
        g_cback.m0[i] = (uint8_t)(40 + i % 20);
    }
    memset(g_sad_px, SADV, sizeof g_sad_px);
    g_sad = g_cback;
    g_sad.px = g_sad_px;
    g_sad.m0_first = 0u;
    g_sad.m0_last = 255u;
    for (i = 0; i < 768; i++) {
        g_sad.m0[i] = (uint8_t)(i % 61);
    }
    for (l = 0; l < 3; l++) {
        memset(g_strip_px[l], 200 + l, sizeof g_strip_px[l]);
        memset(&g_strip[l], 0, sizeof g_strip[l]);
        g_strip[l].w = W;
        g_strip[l].h = 65;
        g_strip[l].px = g_strip_px[l];
    }
    for (l = 0; l < 6; l++) {
        for (i = 0; i < 30 * 20; i++) {
            g_brush_px[l][i] = (uint8_t)(i % 3 == 0 ? 0 : 220 + l);
        }
        memset(&g_brush[l], 0, sizeof g_brush[l]);
        g_brush[l].w = 30;
        g_brush[l].h = 20;
        g_brush[l].px = g_brush_px[l];
    }
}

static const PdosPic *q_pic(int file)
{
    g_pics_asked++;
    if (file == g_missing) {
        return NULL;
    }
    if (file >= PDOS_F_CASTLE0_PIC && file <= PDOS_F_CASTLE0_PIC + 4) {
        return &g_castle[file - PDOS_F_CASTLE0_PIC];
    }
    if (file == PDOS_F_CBACK_PIC) {
        return &g_cback;
    }
    if (file == PDOS_F_SAD_PIC) {
        return &g_sad;
    }
    if (file >= PDOS_F_CBACKS1_PIC && file <= PDOS_F_CBACKS1_PIC + 2) {
        return &g_strip[file - PDOS_F_CBACKS1_PIC];
    }
    if (file >= PDOS_F_CBRUSH0_PIC && file <= PDOS_F_CBRUSH0_PIC + 5) {
        return &g_brush[file - PDOS_F_CBRUSH0_PIC];
    }
    return NULL;
}

/* synthetic tables: the widths (40, 20, 21, 22, 23), the y offsets i mod 4, the prompt "AB" and the heading "CD" */
static const uint16_t WID[5] = {40u, 20u, 21u, 22u, 23u};

static uint16_t q_u16(int table, uint32_t i)
{
    return (table == PDOS_T_PALACE_WIDTHS && i < 5u) ? WID[i] : 0u;
}

static uint8_t q_u8(int table, uint32_t i)
{
    return (table == PDOS_T_PALACE_YOFS && i < 75u) ? (uint8_t)(i % 4u) : 0u;
}

static const uint8_t *q_str(int table, uint32_t i, uint32_t *len)
{
    (void)i;
    if (table == PDOS_T_PALACE_PROMPT) {
        *len = 2u;
        return (const uint8_t *)"AB";
    }
    if (table == PDOS_T_PALACE_SELECT) {
        *len = 2u;
        return (const uint8_t *)"CD";
    }
    return NULL;
}

static const PdosPalaceQ g_pq = {m_read, q_ret_ax, q_pic, q_u16, q_u8, q_str};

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

/* ---- the synthetic font: '0'..'D', every glyph a solid 8 x 3 block --------------------------------------- */
#define F_FIRST 0x30
#define F_LAST 0x44
#define F_N (F_LAST - F_FIRST + 1)
static uint8_t g_font[12 + 4 * F_N * 2];     /* height 3 + the extra row (blank) */
static PdosFontSet g_set;

static void build_font(void)
{
    int g;
    int r;
    memset(g_font, 0, sizeof g_font);
    g_font[0] = 1u;                    /* one font */
    g_font[2] = 12u;                   /* its bitmap at 12 */
    g_font[4] = F_FIRST;
    g_font[5] = F_LAST;
    g_font[6] = 2u;                    /* two bytes per row */
    g_font[7] = 8u;                    /* fixed width 8 */
    g_font[8] = 3u;                    /* height */
    g_font[9] = 1u;                    /* spacing */
    g_font[10] = 1u;                   /* line spacing */
    for (r = 0; r < 3; r++) {
        for (g = 0; g < F_N; g++) {
            g_font[12 + r * F_N * 2 + g * 2] = 0xFFu;
            g_font[12 + r * F_N * 2 + g * 2 + 1] = 0x00u;
        }
    }
}

/* ---- the step log ------------------------------------------------------------------------------------- */
#define LOG_MAX 64
static struct {
    char op[24];
    char dos[16];
    uint8_t seq;
    int32_t arg;
    uint32_t frame;
    uint64_t us;
} g_log[LOG_MAX];
static int g_nlog;

static void log_fn(void *ctx, const PdosLogStep *s)
{
    (void)ctx;
    if (g_nlog < LOG_MAX) {
        (void)snprintf(g_log[g_nlog].op, sizeof g_log[g_nlog].op, "%s", s->op);
        (void)snprintf(g_log[g_nlog].dos, sizeof g_log[g_nlog].dos, "%s", s->dos);
        g_log[g_nlog].seq = s->seq;
        g_log[g_nlog].arg = s->arg;
        g_log[g_nlog].frame = s->frame;
        g_log[g_nlog].us = s->us;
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
    pdos_palace_on_event(e);
    pdos_shadow_on_event(e);
}

static void pin(uint16_t id, uint32_t ra)
{
    ObsProbe p = pdos_mkprobe(id, OBS_ENTER, ra, g_t += 100u);
    p.arg_base = ARGS;
    pdos_scene_on_probe(&p);
    pdos_shadow_on_probe(&p);
    pdos_palace_on_probe(&p);
}

static void pout(uint16_t id, uint32_t ra)
{
    ObsProbe p = pdos_mkprobe(id, OBS_EXIT, ra, g_t += 100u);
    p.arg_base = ARGS;
    pdos_shadow_on_probe(&p);
    pdos_palace_on_probe(&p);
    pdos_scene_on_probe(&p);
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
    d.rect.l = 0;
    d.rect.t = 0;
    d.rect.r = 512;
    d.rect.b = 320;
    d.changed = d.rect;
    e.u.draw = &d;
    ev(&e);
}

/* a bitmap's raw bits (SetBitmapBits, the whole bitmap) or its delete */
static void ev_bits(uint16_t h, uint16_t op, int w, int hh)
{
    ObsEvent e = pdos_mkevent(OBS_BITMAP, 0, g_t += 100u);
    e.u.bmp.hbmp = h;
    e.u.bmp.op = op;
    e.u.bmp.r.l = 0;
    e.u.bmp.r.t = 0;
    e.u.bmp.r.r = (int16_t)w;
    e.u.bmp.r.b = (int16_t)hh;
    ev(&e);
}

/* a BITBLT between two memory bitmaps */
static void ev_blt(uint16_t dst, uint16_t src, uint32_t rop, int w, int hh)
{
    ObsDraw d;
    ObsEvent e = pdos_mkevent(OBS_DRAW, 0u, g_t += 100u);
    memset(&d, 0, sizeof d);
    d.op = OBS_OP_BITBLT;
    d.hbmp = dst;
    d.src_hbmp = src;
    d.rop = rop;
    d.rect.r = (int16_t)w;
    d.rect.b = (int16_t)hh;
    d.changed = d.rect;
    e.u.draw = &d;
    ev(&e);
}

/* ---- pixels ------------------------------------------------------------------------------------------------ */
static uint8_t at_px(const PdosSurf *s, int x, int y)
{
    return s != NULL ? s->px[(size_t)y * (size_t)s->stride + (size_t)x] : 0xEEu;
}

static int count_v(const PdosSurf *s, uint8_t v, int l, int t, int r, int b)
{
    int x, y, n = 0;
    for (y = t; y < b; y++) {
        for (x = l; x < r; x++) {
            n += at_px(s, x, y) == v;
        }
    }
    return n;
}

static int diff_surf(const PdosSurf *a, const PdosSurf *b)
{
    int x, y, n = 0;
    for (y = 0; y < H; y++) {
        for (x = 0; x < W; x++) {
            n += at_px(a, x, y) != at_px(b, x, y);
        }
    }
    return n;
}

/* the expected canvas: a machine of the test's own */
static PdosMach g_exp;

static void exp_fill(uint8_t v)
{
    PdosSurf *s = &g_exp.page[0];
    int y;
    for (y = 0; y < s->h; y++) {
        memset(s->px + (size_t)y * (size_t)s->stride, v, (size_t)s->w);
    }
}

/* G#32 as the test reads the listing: the picture's rectangle at (x, y), colour 0 transparent */
static void exp_blit(int x, int y, const PdosPic *pic, int sx, int sy, int w, int h)
{
    PdosSurf *s = &g_exp.page[0];
    int r, c;
    for (r = 0; r < h; r++) {
        for (c = 0; c < w; c++) {
            uint8_t v;
            if (y + r < 0 || y + r >= s->h || x + c < 0 || x + c >= s->w || sy + r >= pic->h || sx + c >= pic->w) {
                continue;
            }
            v = pic->px[(size_t)(sy + r) * pic->w + (size_t)(sx + c)];
            if (v != 0u) {
                s->px[(size_t)(y + r) * (size_t)s->stride + (size_t)(x + c)] = v;
            }
        }
    }
}

static PdosPort exp_port(void)
{
    PdosPort p = *pdos_mach_port(&g_exp, 0);
    p.font = 1;
    return p;
}

static void setup(void)
{
    memset(g_mem, 0, sizeof g_mem);
    g_unreadable = 0;
    g_ax = 0u;
    g_nlog = 0;
    g_missing = -1;
    pdos_diag_reset();
    pdos_compose_reset();
    pdos_scene_reset();
    pdos_shadow_set_query(&g_sq);
    pdos_shadow_reset();
    pdos_prov_rules_clear();
    pdos_palace_set_query(&g_pq);
    pdos_palace_reset();
    pdos_palace_set_log(log_fn, NULL);
    pdos_fx_reset();
    pdos_fx_set_log(log_fn, NULL);
}

/* ---- the listing's rules ------------------------------------------------------------------------------- */
/* state A: sections 2..6 built (1, 2, 3, 1, 0), 3 in style 1, 5 in style 2; gardens 1, 2, 0 */
static const int LA[12] = {-1, -1, 1, 2, 3, 1, 0, -1, -1, 1, 2, 0};
static const int VA[12] = {0, 0, 0, 1, 0, 2, 0, 0, 0, 0, 0, 0};

static void test_rules(void)
{
    PdosPalaceState st;
    int8_t ty[2];
    int16_t r[4];
    st_set(&st, LA, VA);
    CHECK(pdos_palace_shape(&st, 1) == 0 && pdos_palace_shape(&st, 2) == 0 && pdos_palace_shape(&st, 3) == 1 &&
              pdos_palace_shape(&st, 4) == 2 && pdos_palace_shape(&st, 5) == 1 && pdos_palace_shape(&st, 6) == 3 &&
              pdos_palace_shape(&st, 7) == 3,
          "shapes: 1 and 2 left ends (0), 3 and 5 inner (1), 4 the centre (2), 6 and 7 right ends (3)");

    ty[0] = ty[1] = -1;
    pdos_palace_types(&st, 2, 1, ty);
    CHECK(ty[0] == 3 && ty[1] == -1, "section 2 (left end, not 3), actual: type 3 only (%d, %d)", ty[0], ty[1]);
    ty[0] = ty[1] = -1;
    pdos_palace_types(&st, 2, 0, ty);
    CHECK(ty[0] == 3 && ty[1] == 1, "the preview's (actual 0): 3 and, level 1 not 0, 1 (%d, %d)", ty[0], ty[1]);
    ty[0] = ty[1] = -1;
    pdos_palace_types(&st, 3, 1, ty);
    CHECK(ty[0] == 1 && ty[1] == 2, "section 3 (inner): 1 (section 1 unbuilt) and 2 (%d, %d)", ty[0], ty[1]);
    ty[0] = ty[1] = -1;
    pdos_palace_types(&st, 4, 1, ty);
    CHECK(ty[0] == 0 && ty[1] == -1, "the centre: type 0 alone");
    ty[0] = ty[1] = -1;
    pdos_palace_types(&st, 5, 1, ty);
    CHECK(ty[0] == 1 && ty[1] == 2, "section 5: 1 (s 5) and 2");
    ty[0] = ty[1] = -1;
    pdos_palace_types(&st, 6, 1, ty);
    CHECK(ty[0] == -1 && ty[1] == 4, "section 6 (right end, not 5), actual: type 4 only (%d, %d)", ty[0], ty[1]);
    ty[0] = ty[1] = -1;
    pdos_palace_types(&st, 6, 0, ty);
    CHECK(ty[0] == 1 && ty[1] == 4, "its preview's: 1 (section 5 higher) and 4 (%d, %d)", ty[0], ty[1]);

    CHECK(pdos_palace_cut(0, 0, 0, r) && r[0] == 0 && r[1] == 1 && r[2] == 52 && r[3] == 99, "type 0, style 0");
    CHECK(pdos_palace_cut(1, 1, 0, r) && r[0] == 160 + 53 && r[1] == 1 && r[2] == 24, "type 1, style 1: x 160 + 53");
    CHECK(pdos_palace_cut(2, 2, 0, r) && r[0] == 78 && r[1] == 101 && r[2] == 24 && r[3] == 99,
          "type 2, style 2: x 78, y 100 + 1");
    CHECK(pdos_palace_cut(3, 3, 0, r) && r[0] == 160 + 103 && r[1] == 101 && r[2] == 28, "type 3, style 3 (28 wide)");
    CHECK(pdos_palace_cut(3, 3, 1, r) && r[0] == 160 && r[1] == 101 && r[2] == 35 && r[3] == 99,
          "type 3 wide: (160, 101) 35 wide in every style");
    CHECK(pdos_palace_cut(4, 0, 0, r) && r[0] == 132 && r[1] == 1 && r[2] == 27, "type 4, style 0 (27 wide at 132)");
    CHECK(pdos_palace_cut(4, 2, 1, r) && r[0] == 196 && r[1] == 101 && r[2] == 35, "type 4 wide: (196, 101)");
    CHECK(!pdos_palace_cut(5, 0, 0, r) && !pdos_palace_cut(-1, 0, 0, r), "no other type (the listing's FFh)");

    CHECK(pdos_palace_yofs_index(1, 2, 3) == 28 && pdos_palace_yofs_index(4, 2, 4) == 74 &&
              pdos_palace_yofs_index(4, 3, 0) == -1 && pdos_palace_yofs_index(0, 0, -1) == -1,
          "the y offset index 15 level + 5 variant + type inside 75 bytes");

    CHECK(pdos_palace_digit_shown(&st, 1) && pdos_palace_digit_shown(&st, 6) && !pdos_palace_digit_shown(&st, 7),
          "digits: 1 (section 2 above 0), 6 (built at 0), not 7 (unbuilt, 6 at 0, 8 unbuilt)");
    st.level[4] = 4;
    CHECK(!pdos_palace_digit_shown(&st, 4), "no digit at level 4");
    st.level[4] = 3;
    CHECK(pdos_palace_letter_shown(&st, 0) && pdos_palace_letter_shown(&st, 1) && pdos_palace_letter_shown(&st, 2),
          "letters for gardens below 3");
    st.level[11] = 3;
    CHECK(!pdos_palace_letter_shown(&st, 2), "none at 3");
    st.level[11] = 0;

    /* the first choice */
    CHECK(pdos_palace_choose_section(&st, '3', 0, 0, 0) == 3, "key 3: section 3");
    CHECK(pdos_palace_choose_section(&st, '1', 0, 0, 0) == 1, "key 1: section 1 (2 built above 0: no snapping)");
    CHECK(pdos_palace_choose_section(&st, '7', 0, 0, 0) == 6, "key 7: snapped to 6 (7 unbuilt, 6 at level 0)");
    CHECK(pdos_palace_choose_section(&st, 'a', 0, 0, 0) == 9 && pdos_palace_choose_section(&st, 'c', 0, 0, 0) == 11,
          "a and c: gardens 9 and 11 (key - 58h)");
    CHECK(pdos_palace_choose_section(&st, 'A', 0, 0, 0) == 9, "A: the core lowers it (1158:02AF), garden 9");
    CHECK(pdos_palace_choose_section(&st, 0x1B, 0, 0, 0) == -1 && pdos_palace_choose_section(&st, '8', 0, 0, 0) == -1 &&
              pdos_palace_choose_section(&st, '9', 0, 0, 0) == -1 && pdos_palace_choose_section(&st, 'd', 0, 0, 0) == -1,
          "Escape, 8, 9 and d choose nothing: the wait goes on");
    CHECK(pdos_palace_choose_section(&st, 0, 1, 100, 50) == 3 && pdos_palace_choose_section(&st, 0, 1, 0, 0) == 1,
          "a click above y 9Ah: (x + 12) / 48 + 1");
    CHECK(pdos_palace_choose_section(&st, 0, 1, 300, 10) == 6, "x 300: 7, snapped to 6");
    CHECK(pdos_palace_choose_section(&st, 0, 1, 110, 160) == 10 && pdos_palace_choose_section(&st, 0, 1, 0, 0x9A) == 9,
          "below: the garden x / 107 + 9");
    st.level[4] = 4;
    CHECK(pdos_palace_choose_section(&st, '4', 0, 0, 0) == -1, "a level 4 section is refused");
    st.level[4] = 3;
    st.level[10] = 3;
    CHECK(pdos_palace_choose_section(&st, 'b', 0, 0, 0) == -1, "a garden at level 3 is refused");
    st.level[10] = 2;

    /* the second choice */
    CHECK(pdos_palace_choose_style('1', 0, 0) == 0 && pdos_palace_choose_style('3', 0, 0) == 2 &&
              pdos_palace_choose_style('4', 0, 0) == -1 && pdos_palace_choose_style(0x1B, 0, 0) == -1,
          "the style keys 1..3; 4 and Escape wait again");
    CHECK(pdos_palace_choose_style(0, 1, 0) == 0 && pdos_palace_choose_style(0, 1, 107) == 1 &&
              pdos_palace_choose_style(0, 1, 214) == 2,
          "a click: x / 107");

    CHECK(pdos_palace_garden_file(1, 0) == PDOS_F_CBRUSH0_PIC && pdos_palace_garden_file(1, 1) == PDOS_F_CBRUSH0_PIC + 1 &&
              pdos_palace_garden_file(3, 1) == PDOS_F_CBRUSH0_PIC + 5 && pdos_palace_garden_file(0, 0) == -1 &&
              pdos_palace_garden_file(4, 0) == -1,
          "gardens: CBRUSH<2L - 2 + right>, none outside 1..3");
    CHECK(pdos_palace_strip_file(2) == PDOS_F_CBACKS1_PIC + 1 && pdos_palace_strip_file(0) == -1 &&
              pdos_palace_strip_file(4) == -1,
          "the strip: CBACKS<L>");
}

/* ---- the composer ------------------------------------------------------------------------------------ */
/* OPT-GFX-PC98-06: OVL17's tables and names */
static void test_p98_rules(void)
{
    char a[16], b[16], c[16];
    int16_t x = 0, y = 0;
    CHECK(pdos_palace_culture98(1) == 1 && pdos_palace_culture98(2) == 2 && pdos_palace_culture98(3) == 0 &&
              pdos_palace_culture98(10) == 3 && pdos_palace_culture98(13) == 3 && pdos_palace_culture98(14) == 0 &&
              pdos_palace_culture98(16) == -1 && pdos_palace_culture98(-1) == -1,
          "D:4A82: Romans G, Babylonians A, Germans E, tribe 10 J, Chinese J, English E");
    CHECK(pdos_palace_files98(0, a, b, c) && strcmp(a, "ECASTLE1.SPC") == 0 && strcmp(b, "ECASTLE2.SPC") == 0 &&
              strcmp(c, "ECASTLE.PIC") == 0 && pdos_palace_files98(3, a, b, c) && strcmp(a, "JCASTLE1.SPC") == 0 &&
              pdos_palace_files98(1, a, b, c) && strcmp(c, "GCASTLE.PIC") == 0 && !pdos_palace_files98(4, a, b, c),
          "0B5C: the culture's castle files");
    CHECK(pdos_palace_yofs98(0, 1, 0) == 76 && pdos_palace_yofs98(0, 1, 2) == 58 && pdos_palace_yofs98(2, 0, 1) == 26 &&
              pdos_palace_yofs98(1, 0, 1) == 20 && pdos_palace_yofs98(3, 3, 0) == 31 && pdos_palace_yofs98(2, 3, 0) == 32 &&
              pdos_palace_yofs98(4, 0, 0) == 0 && pdos_palace_yofs98(0, 0, 5) == 0,
          "D:4A32: the y offsets by level, culture and kind");
    CHECK(pdos_palace_brush98(1, 0, a, &x, &y) && strcmp(a, "BRUSH0.SPC") == 0 && x == 0 && y == 170 &&
              pdos_palace_brush98(3, 0, a, &x, &y) && strcmp(a, "BRUSH4.SPC") == 0 && y == 200 &&
              pdos_palace_brush98(2, 1, a, &x, &y) && strcmp(a, "BRUSH3.SPC") == 0 && x == 340 && y == 160 &&
              pdos_palace_brush98(3, 1, a, &x, &y) && strcmp(a, "BRUSH5.SPC") == 0 && y == 194 &&
              !pdos_palace_brush98(0, 0, a, &x, &y) && !pdos_palace_brush98(4, 1, a, &x, &y),
          "09D3..0AB1: the gardens' sprites and places");
    CHECK(pdos_palace_label98((const uint8_t *)"1", &x, &y) && x == 24 && y == 140 &&
              pdos_palace_label98((const uint8_t *)"7", &x, &y) && x == 600 &&
              pdos_palace_label98((const uint8_t *)"C", &x, &y) && x == 560 && y == 320 &&
              !pdos_palace_label98((const uint8_t *)"8", &x, &y) && !pdos_palace_label98((const uint8_t *)"12", &x, &y),
          "012B..0223: the digits at (96 k - 72, 140), the letters at (240 j + 80, 320)");
}

static void test_compose(void)
{
    static const int L1[12] = {-1, -1, -1, -1, 2, -1, -1, -1, -1, 0, 0, 0};
    static const int V1[12] = {0};
    static const int L2[12] = {-1, -1, -1, 1, 1, 1, -1, -1, -1, 0, 0, 0};
    static const int L3[12] = {-1, -1, -1, -1, 1, -1, -1, -1, -1, 2, 3, 1};
    PdosPalaceState st;
    PdosMach *m;
    PdosSurf *p1;
    const PdosPalaceDiag *d;
    setup();
    m = pdos_mn();
    p1 = &m->page[1];

    /* the centre alone: x 16 - 24 (section 2 unbuilt) + 3 x 48 = 136, the piece at x - 2 = 134, y 36 + YOFS[30] (2)
       + level 2 = 40, type 0 of quadrant 0 */
    st_set(&st, L1, V1);
    CHECK(pdos_palace_compose(m, &st, 0) == 1, "the centre alone composes");
    exp_fill(BG);
    exp_blit(134, 40, &g_castle[2], 0, 1, 52, 99);
    CHECK(diff_surf(p1, &g_exp.page[0]) == 0, "page 1: CBACK, the centre's piece at (134, 40) (%d pixels differ)",
          diff_surf(p1, &g_exp.page[0]));
    d = pdos_palace_diag();
    CHECK(d->composed == 1u && d->pieces == 1u && d->pic_missing == 0u, "one composition, one piece");

    /* sections 3..5 at level 1: A (3, half 1) at 88 + 22, y 36 + 0 + 1; B (3, half 0) at 88, y 36 + 2 + 1; C (4) at
       130 - 2, y 36 + 3 + 1; D (5, half 0) at 170, y 37; E (5, half 1) at 190 - 2, y 36 + 3 + 1 */
    st_set(&st, L2, V1);
    CHECK(pdos_palace_compose(m, &st, 0) == 1, "sections 3, 4 and 5 compose");
    exp_fill(BG);
    exp_blit(110, 37, &g_castle[1], 0x35, 1, 24, 99);
    exp_blit(88, 39, &g_castle[1], 0x67, 1, 28, 99);
    exp_blit(128, 40, &g_castle[1], 0, 1, 52, 99);
    exp_blit(170, 37, &g_castle[1], 0x35, 1, 24, 99);
    exp_blit(188, 40, &g_castle[1], 0x84, 1, 27, 99);
    CHECK(diff_surf(p1, &g_exp.page[0]) == 0, "the x walk and every piece's cut and y (%d pixels differ)",
          diff_surf(p1, &g_exp.page[0]));
    CHECK(pdos_palace_diag()->pieces == 6u, "five more pieces");

    /* the strip and the gardens: CBACKS3 at y 135, CBRUSH2 (garden 9 at 2) at (0, 94), CBRUSH1 (garden 11 at 1) at
       (184, 105); then the sad palace's background */
    st_set(&st, L3, V1);
    CHECK(pdos_palace_compose(m, &st, 0) == 1, "with the strip and the gardens");
    exp_fill(BG);
    exp_blit(0, 135, &g_strip[2], 0, 0, W, 65);
    exp_blit(134, 36 + 3 + 1, &g_castle[1], 0, 1, 52, 99);   /* the centre at level 1: YOFS[15] 3 */
    exp_blit(0, 94, &g_brush[2], 0, 0, 30, 20);
    exp_blit(184, 105, &g_brush[1], 0, 0, 30, 20);
    CHECK(diff_surf(p1, &g_exp.page[0]) == 0, "strip, centre, gardens (%d pixels differ)", diff_surf(p1, &g_exp.page[0]));
    CHECK(pdos_palace_compose(m, &st, 1) == 1 && at_px(p1, 319, 0) == SADV && at_px(p1, 0, 135) == 202,
          "sad: SAD.PIC's background, the strip over it");

    /* a missing picture */
    g_missing = PDOS_F_CASTLE0_PIC + 1;
    CHECK(pdos_palace_compose(m, &st, 0) == 0 && pdos_palace_diag()->pic_missing == 1u, "CASTLE1 missing: counted");
    g_missing = PDOS_F_CBRUSH0_PIC + 2;
    CHECK(pdos_palace_compose(m, &st, 0) == 0 && pdos_palace_diag()->pic_missing == 2u, "a garden missing: counted");
    g_missing = -1;
}

/* ---- the preview, the prompt and a label -------------------------------------------------------------- */
static void test_preview(void)
{
    PdosPalaceState st;
    PdosMach *m;
    PdosPort ep;
    int k;
    setup();
    m = pdos_mn();
    st_set(&st, LA, VA);
    memset(m->page[1].px, BG, (size_t)m->page[1].stride * (size_t)m->page[1].h);
    memset(m->page[0].px, 77, (size_t)m->page[0].stride * (size_t)m->page[0].h);
    CHECK(pdos_palace_preview(m, &st, 3) == 1, "section 3's preview (level 2 -> 3)");
    exp_fill(BG);
    ep = exp_port();
    pdos_fill_rect(&ep, 16, 2, 288, 102, 9u);
    pdos_text_centred(&ep, (const uint8_t *)"CD", 160, 3, 15u);
    for (k = 1; k <= 3; k++) {
        static const int y0[3] = {3, 4, 1};       /* YOFS[45 + 5 (k - 1) + 1] + 1 */
        static const int y1[3] = {4, 1, 2};       /* YOFS[45 + 5 (k - 1) + 2] + 1 */
        int qx = ((k - 1) & 1) * 160;
        int qy = ((k - 1) & 2) * 50;
        char dg[2];
        pdos_fill_rect(&ep, (int16_t)(100 * k - 80), 10, 80, 92, 1u);
        exp_blit(100 * k - 64, y0[k - 1], &g_castle[3], qx + 0x35, qy + 1, 24, 99);   /* type 1 */
        exp_blit(100 * k - 64 + 20, y1[k - 1], &g_castle[3], qx + 0x4E, qy + 1, 24, 99);   /* type 2 */
        dg[0] = (char)('0' + k);
        dg[1] = '\0';
        pdos_text_shadow(&ep, (const uint8_t *)dg, (int16_t)(100 * k - 44), 12, 15u);
    }
    CHECK(diff_surf(&m->page[0], &g_exp.page[0]) == 0,
          "page 0: page 1, the panel, the heading, three boxes in colour 1 with the level-3 pieces in styles 0..2 and "
          "the digits (%d pixels differ)",
          diff_surf(&m->page[0], &g_exp.page[0]));
    CHECK(at_px(&m->page[0], 56, 12) == 15u && at_px(&m->page[0], 56, 15) == 0u && at_px(&m->page[0], 21, 100) == 1u,
          "the digit 1 at (56, 12), its shadow at y + 1; a box in colour 1");
    CHECK(pdos_palace_diag()->previews == 1u && pdos_palace_diag()->pieces == 6u, "one preview, six pieces");
    CHECK(pdos_palace_preview(m, &st, 9) == 0 && pdos_palace_preview(m, &st, 0) == 0, "no preview for a garden or 0");

    /* the prompt box (R:1D05:0018 at (40, 16), drawn only) and a label */
    memset(m->page[0].px, BG, (size_t)m->page[0].stride * (size_t)m->page[0].h);
    pdos_palace_prompt(m);
    CHECK(at_px(&m->page[0], 41, 17) != BG && at_px(&m->page[0], 39, 16) == BG && at_px(&m->page[0], 40, 15) == BG,
          "the prompt box from (40, 16)");
    CHECK(count_v(&m->page[0], BG, 0, 30, W, H) == W * (H - 30) && pdos_palace_diag()->prompts == 1u,
          "nothing below it (one line)");
    pdos_palace_label(m, (const uint8_t *)"1", 100, 150, 14u);
    CHECK(at_px(&m->page[0], 100, 150) == 14u && at_px(&m->page[0], 107, 152) == 14u &&
              at_px(&m->page[0], 100, 153) == 0u && at_px(&m->page[0], 108, 150) == BG,
          "a label: colour 14 at y, the shadow at y + 1 in colour 0");
}

/* ---- pdos_prov's T7 rule ------------------------------------------------------------------------------ */
static void test_t7(void)
{
    PdosProvDos o;
    PresentRect r;
    r.t = 2;
    r.b = 160;
    r.l = 0;
    r.r = 0x54;
    CHECK(pdos_prov_t7(0x1169u, &r, &o) == 1 && o.how == PDOS_PROV_FILE && o.file == PDOS_F_CASTLE0_PIC && o.x == 0 &&
              o.y == 1 && o.w == 52 && o.h == 99 && o.row == 107u,
          "picture 4457, device 0..54h: CASTLE0's type 0 (0, 1, 52 x 99), row T7");
    r.l = 0x55;
    r.r = 0x7C;
    CHECK(pdos_prov_t7(0x116Au, &r, &o) == 1 && o.file == PDOS_F_CASTLE0_PIC + 1 && o.x == 0x35 && o.y == 1 && o.w == 24,
          "4458 (level 1, Windows picture 0: variant 0), 55h..7Ch: type 1 of quadrant 0");
    r.l = 0x7D;
    r.r = 0xA4;
    CHECK(pdos_prov_t7(0x116Bu, &r, &o) == 1 && o.file == PDOS_F_CASTLE0_PIC + 1 && o.x == 0x4E && o.y == 101,
          "4459 (picture 1: variant 2), 7Dh..A4h: type 2 of quadrant 2");
    r.l = 0xA5;
    r.r = 0xDC;
    CHECK(pdos_prov_t7(0x116Cu, &r, &o) == 1 && o.x == 160 && o.y == 101 && o.w == 35,
          "4460 (picture 2: variant 1), A5h..DCh: the wide type 3");
    r.l = 0xA5;
    r.r = 0xD2;
    CHECK(pdos_prov_t7(0x116Bu, &r, &o) == 1 && o.x == 0x67 && o.y == 101 && o.w == 28, "narrow type 3 of quadrant 2");
    r.l = 0xD3;
    r.r = 0x100;
    CHECK(pdos_prov_t7(0x1175u, &r, &o) == 1 && o.file == PDOS_F_CASTLE0_PIC + 4 && o.x == 160 + 0x84 && o.y == 1 &&
              o.w == 27,
          "4469 (level 4, picture 2: variant 1), D3h..100h: narrow type 4 of quadrant 1");
    r.l = 0xDC;
    r.r = 0x113;
    CHECK(pdos_prov_t7(0x1170u, &r, &o) == 1 && o.x == 196 && o.y == 101 && o.w == 35, "DCh..113h: the wide type 4");
    CHECK(pdos_prov_t7(0x1168u, &r, &o) == 0 && pdos_prov_t7(0x1176u, &r, &o) == 0, "pictures 4457..4469 only");
    r.l = 0x10;
    CHECK(pdos_prov_t7(0x116Au, &r, &o) == 0, "another rectangle");
    r.l = 0;
    r.r = 0x54;
    r.b = 159;
    CHECK(pdos_prov_t7(0x116Au, &r, &o) == 0 && pdos_prov_t7(0x116Au, NULL, &o) == 0, "another height, or none");
}

/* ---- the improvement and the view through the engines ---------------------------------------------------- */
static void open_window(uint16_t wnd)
{
    argw(0u, 0x94);
    pin(OBS_P_GR_DialogOpen, RA_OPEN_DLG);
    ev_dlg(wnd, 148u);
    pout(OBS_P_GR_DialogOpen, RA_OPEN_DLG);
    ev_bitmap(BMP, 512, 320);
    pin(OBS_P_GR_PortOpen, RA_OPEN_PORT);
    w16(VA_PORT_BMP, BMP);
    pout(OBS_P_GR_PortOpen, RA_OPEN_PORT);
}

static void label_probe(uint32_t ra, const char *t, int x, int y)
{
    wstr(STR_TEXT, t);
    argp(0u, STR_TEXT);
    argw(2u, x);
    argw(3u, y);
    argw(4u, 14);
    pin(OBS_P_DrawShadowedScreenText, ra);
    pout(OBS_P_DrawShadowedScreenText, ra);
}

static void test_improvement(void)
{
    PdosPalaceState st;
    PdosMach *m;
    PdosSurf *p0;
    PdosGrid g;
    int i, f;
    uint64_t t0;
    const PdosPalaceDiag *d;
    setup();
    m = pdos_mn();
    p0 = &m->page[0];
    st_set(&st, LA, VA);
    mem_state(&st);
    memset(p0->px, 3, (size_t)p0->stride * (size_t)p0->h);
    for (i = 0; i < 256; i++) {
        pdos_ma()->dac.v[i][0] = 33u;
        m->dac.v[i][0] = 1u;
    }

    pin(OBS_P_RunPalaceImprovement, RA_ANY);
    CHECK(pdos_palace_shown() && pdos_palace_pointer_hidden() && pdos_palace_phase() == PDOS_PALACE_SELECT,
          "RunPalaceImprovement's entry: the palace shows, the pointer hidden (O17:0009)");
    CHECK(pdos_scene_top() != NULL && pdos_scene_top()->row == 124u && pdos_scene_is_ready(124u) &&
              pdos_scene_is_ready(104u) && pdos_scene_is_ready(25u) && pdos_scene_wants_n(),
          "row 124 on top, rows 124, 104 and 25 ready: the N frame");
    (void)pdos_palace_compose(&g_exp, &st, 0);
    CHECK(diff_surf(p0, &g_exp.page[1]) == 0 && diff_surf(&m->page[1], &g_exp.page[1]) == 0,
          "page 1 the palace, and page 0 its copy (G#20)");
    CHECK(m->dac.v[200][0] == 33u && m->dac.v[3][0] == g_cback.m0[9] && m->dac.v[15][2] == g_cback.m0[47],
          "the DAC: the play palette with CBACK's entries 0..15 over it");
    CHECK(logged("palace", 124) != 0, "logged: palace (row 124)");

    pin(OBS_P_ShowTextDialog, RA_KING);
    CHECK(!pdos_palace_pointer_hidden(), "the KING box shows the pointer (R:1D05:0135)");
    ev_dlg(KBOX, 136u);
    CHECK(pdos_palace_diag()->king_boxes == 1u,
          "the KING box's dialog 136 is anchored at DOS's (20, 16) (O17:00C5..00D2: R:1D05:0018(KING, 14h, 10h))");
    ev_destroy(KBOX);
    pout(OBS_P_ShowTextDialog, RA_KING);
    ev_dlg(KBOX2, 136u);
    CHECK(pdos_palace_diag()->king_boxes == 1u, "a dialog 136 after the KING box keeps its own place");
    ev_destroy(KBOX2);

    pin(OBS_P_OpenPalaceView, RA_VIEW_FIRST);
    CHECK(pdos_scene_top()->row == 104u, "OpenPalaceView: row 104 over 124");
    open_window(WND);
    CHECK(pdos_palace_wnd() == WND && pdos_scene_top()->row == 25u, "dialog 148 is the palace window (row 25)");
    ev_fill(WND, 0u);
    ev_fill(0u, BMP);
    CHECK(diff_surf(p0, &g_exp.page[1]) == 0 && pdos_palace_diag()->absorbed == 2u,
          "the core's fills of the window and the port are absorbed: page 0 unchanged");
    CHECK(pdos_shadow_n_attached() == NULL, "the owner's shadows are never attached to page 0");
    /* the port's bitmap replaced (GR_PortDataToBitmap after the raw bits): the new one is the palace port's, at the
       device resolution; the preview's DrawTile buffer (the port's square copied in, raw bits, copied back with a
       mask ROP) gets no shadow, so nothing on it is unexplained */
    ev_bitmap(BMP2, 512, 320);
    w16(VA_PORT_BMP, BMP2);
    ev_bits(BMP, OBS_BMP_DELETE, 512, 320);
    ev_fill(0u, BMP2);
    CHECK(pdos_palace_diag()->absorbed == 3u && pdos_shadow_find(PDOS_SK_BITMAP, BMP2, PDOS_RS_DOS) != NULL &&
              pdos_shadow_res(pdos_shadow_find(PDOS_SK_BITMAP, BMP2, PDOS_RS_DOS)) == PDOS_RES_MAP,
          "the replaced port bitmap is followed: claimed at the device resolution, its fill absorbed");
    ev_bitmap(TILE, 40, 158);
    ev_blt(TILE, BMP2, 0x00CC0020u, 40, 158);
    ev_bits(TILE, OBS_BMP_BITS, 40, 158);
    ev_blt(BMP2, TILE, 0x008800C6u, 40, 158);
    CHECK(pdos_shadow_find(PDOS_SK_BITMAP, TILE, PDOS_RS_DOS) == NULL && pdos_shadow_unexplained() == 0u &&
              pdos_palace_diag()->absorbed == 4u && diff_surf(p0, &g_exp.page[1]) == 0,
          "a DrawTile buffer: no shadow, its raw bits not unexplained, the copy back absorbed");
    ev_bits(TILE, OBS_BMP_DELETE, 40, 158);
    pout(OBS_P_OpenPalaceView, RA_VIEW_FIRST);
    CHECK(pdos_scene_top()->row == 25u && pdos_scene_is_ready(104u), "row 104 stays after OpenPalaceView's exit");

    pin(OBS_P_DrawCenteredShadowedScreenText, RA_PROMPT);
    pout(OBS_P_DrawCenteredShadowedScreenText, RA_PROMPT);
    CHECK(pdos_palace_diag()->prompts == 1u && at_px(p0, 41, 17) != at_px(&g_exp.page[1], 41, 17),
          "the prompt box drawn at the core's prompt");
    label_probe(RA_DIGIT, "1", 12, 144);
    label_probe(RA_LETTER, "B", 160, 160);
    label_probe(0x11580300u, "C", 200, 100);
    CHECK(at_px(p0, 12, 144) == 14u && at_px(p0, 12, 147) == 0u && at_px(p0, 160, 160) == 14u,
          "the labels at the core's positions in colour 14 (shadow at y + 1)");
    CHECK(pdos_palace_diag()->labels == 2u && at_px(p0, 200, 100) == at_px(&g_exp.page[1], 200, 100),
          "a text at another call site is not a label");

    pin(OBS_P_WaitForKeyOrClick, RA_WAIT1);
    CHECK(pdos_palace_phase() == PDOS_PALACE_SELECT && !pdos_palace_pointer_hidden(), "the first wait: the pointer shown");
    g_ax = '8';
    click(0, 0, 0);
    pout(OBS_P_WaitForKeyOrClick, RA_WAIT1);
    CHECK(pdos_palace_phase() == PDOS_PALACE_SELECT && pdos_palace_diag()->previews == 0u,
          "key 8 chooses nothing: still the first wait");
    pin(OBS_P_WaitForKeyOrClick, RA_WAIT1);
    g_ax = 0u;
    click(1, 100, 50);                          /* section 3 */
    pout(OBS_P_WaitForKeyOrClick, RA_WAIT1);
    CHECK(pdos_palace_phase() == PDOS_PALACE_BUSY && pdos_palace_pointer_hidden() && logged("palace_choice", 3) != 0 &&
              logged("palace_preview", 3) != 0,
          "a click at (100, 50): section 3, its preview (level 3), the pointer hidden (O17:030E)");
    CHECK(pdos_palace_diag()->previews == 1u && at_px(p0, 17, 3) == 9u && at_px(p0, 21, 11) != at_px(&g_exp.page[1], 21, 11),
          "page 0 shows the preview");

    pin(OBS_P_WaitForKeyOrClick, RA_WAIT2);
    CHECK(pdos_palace_phase() == PDOS_PALACE_SELECT && !pdos_palace_pointer_hidden(), "the second wait (O17:06C3)");
    click(1, 150, 40);
    pout(OBS_P_WaitForKeyOrClick, RA_WAIT2);
    CHECK(pdos_palace_phase() == PDOS_PALACE_BUSY && pdos_palace_pointer_hidden() && logged("palace_style", 1) != 0,
          "a click at x 150: style 1");
    CHECK(diff_surf(p0, &g_exp.page[1]) == 0, "page 0 the palace as it was (O17:071C..073F)");
    CHECK(count_logged("palace_choice") == 1 && count_logged("palace_style") == 1, "one choice of each logged");

    /* the commit, the first window's close: row 104 ends at GR_DialogClose's entry, the scene goes on */
    st.level[3] = 3;
    st.variant[3] = 1;
    mem_state(&st);
    pin(OBS_P_GR_DialogClose, RA_CLOSE);
    CHECK(pdos_scene_top()->row == 124u && pdos_scene_wants_n(), "GR_DialogClose's entry pops 104 and 25; 124 holds N");
    ev_destroy(WND);
    pout(OBS_P_GR_DialogClose, RA_CLOSE);
    CHECK(pdos_palace_shown() && pdos_palace_wnd() == 0u && pdos_palace_diag()->ends == 0u,
          "the first window's end does not end the scene");

    /* the reveal */
    pin(OBS_P_OpenPalaceView, RA_VIEW_NEW);
    t0 = g_t;
    g.t0_us = t0;
    CHECK(pdos_scene_top()->row == 104u && pdos_palace_diag()->reveals == 1u && pdos_palace_phase() == PDOS_PALACE_BUSY,
          "the second OpenPalaceView: the reveal starts");
    (void)pdos_palace_compose(&g_exp, &st, 0);
    CHECK(diff_surf(&m->page[1], &g_exp.page[1]) == 0, "page 1 the new palace");
    f = logged("palace_reveal", PDOS_PALACE_DISSOLVE);
    CHECK(f != 0 && g_log[f - 1].seq == (uint8_t)PDOS_SEQ_FX_DISSOLVE && g_log[f - 1].frame == 0u &&
              g_log[f - 1].us == t0,
          "logged: palace_reveal at frame 0 of its own grid (PDOS_SEQ_FX_DISSOLVE)");
    open_window(WND2);
    pout(OBS_P_OpenPalaceView, RA_VIEW_NEW);
    pdos_palace_advance(pdos_frame_us(&g, 73u));
    CHECK(pdos_palace_phase() == PDOS_PALACE_BUSY && diff_surf(p0, &g_exp.page[1]) > 0,
          "frame 73: the dissolve half done");
    pdos_palace_advance(pdos_frame_us(&g, 145u));
    CHECK(pdos_palace_phase() == PDOS_PALACE_BUSY && pdos_palace_diag()->reveal_frames == 0u,
          "frame 145: the dissolve still runs");
    pdos_palace_advance(pdos_frame_us(&g, 146u));
    CHECK(diff_surf(p0, &g_exp.page[1]) == 0 && pdos_palace_phase() == PDOS_PALACE_WAIT && pdos_palace_pointer_hidden(),
          "frame 146: G#10(1, 20) done, page 0 the new palace; the last wait keeps the pointer hidden");
    f = logged("palace_reveal_end", 146);
    CHECK(f != 0 && g_log[f - 1].frame == 146u && pdos_palace_diag()->reveal_frames == 146u,
          "logged: palace_reveal_end at frame 146");
    pin(OBS_P_WaitForKeyOrClick, RA_FINAL_WAIT);
    pout(OBS_P_WaitForKeyOrClick, RA_FINAL_WAIT);

    /* the end */
    pin(OBS_P_GR_DialogClose, RA_CLOSE);
    ev_destroy(WND2);
    CHECK(!pdos_palace_shown() && !pdos_palace_pointer_hidden() && pdos_palace_wnd() == 0u,
          "the second window's destruction ends the scene");
    CHECK(!pdos_scene_is_ready(124u) && !pdos_scene_is_ready(104u) && !pdos_scene_is_ready(25u) && !pdos_scene_wants_n(),
          "rows 124, 104, 25 not ready: the A frame");
    CHECK(pdos_fx_exit_pending() == PDOS_EXIT_1B44 && logged("palace_end", PDOS_EXIT_1B44) != 0,
          "the exit kind R:0238:1B44 named (O17:07DC), logged");
    pout(OBS_P_GR_DialogClose, RA_CLOSE);
    pout(OBS_P_RunPalaceImprovement, RA_ANY);
    d = pdos_palace_diag();
    CHECK(pdos_scene_depth() == 0 && d->ends == 1u && d->improvements == 1u, "row 124 popped; one end");
    CHECK(strstr(pdos_palace_diag_line(), "palace improvements 1 views 0 composed ") == pdos_palace_diag_line() &&
              strstr(pdos_palace_diag_line(), " reveal_frames 146 ends 1 absorbed 4 unread 0") != NULL &&
              strstr(pdos_palace_diag_line(), " king_boxes 1 ") != NULL,
          "the diag line: %s", pdos_palace_diag_line());
}

static void test_garden_view(void)
{
    PdosPalaceState st;
    setup();
    st_set(&st, LA, VA);
    mem_state(&st);
    pdos_scene_set_ready(25u, 1);

    /* a garden: no preview, from the first choice to the commit */
    pin(OBS_P_RunPalaceImprovement, RA_ANY);
    pin(OBS_P_OpenPalaceView, RA_VIEW_FIRST);
    open_window(WND);
    pout(OBS_P_OpenPalaceView, RA_VIEW_FIRST);
    pin(OBS_P_WaitForKeyOrClick, RA_WAIT1);
    g_ax = 'a';
    click(0, 0, 0);
    pout(OBS_P_WaitForKeyOrClick, RA_WAIT1);
    CHECK(logged("palace_choice", 9) != 0 && pdos_palace_diag()->previews == 0u &&
              pdos_palace_phase() == PDOS_PALACE_BUSY && pdos_palace_pointer_hidden(),
          "key a: garden 9, no preview (O17:0289 -> 0747)");
    pout(OBS_P_RunPalaceImprovement, RA_ANY);
    CHECK(!pdos_palace_shown() && pdos_palace_diag()->ends == 1u && pdos_scene_is_ready(25u),
          "RunPalaceImprovement's exit without the reveal still ends it; row 25's readiness restored (1)");
    ev_destroy(WND);
    CHECK(pdos_palace_diag()->ends == 1u, "ended once");
    pdos_scene_reset();

    /* the view (R:0403:0796): from the Status window */
    pdos_scene_set_ready(25u, 0);
    pin(OBS_P_OpenPalaceView, RA_ANY);
    CHECK(pdos_palace_shown() && pdos_palace_pointer_hidden() && pdos_palace_phase() == PDOS_PALACE_WAIT &&
              pdos_scene_top()->row == 104u && pdos_scene_wants_n() && logged("palace", 104) != 0,
          "the view: row 104 ready, the N frame, the pointer hidden, logged");
    open_window(WND);
    pout(OBS_P_OpenPalaceView, RA_ANY);
    CHECK(!pdos_palace_pointer_hidden() && pdos_scene_top()->row == 25u, "OpenPalaceView's exit: the pointer shown");
    pin(OBS_P_WaitForKeyOrClick, RA_FINAL_WAIT);
    pout(OBS_P_WaitForKeyOrClick, RA_FINAL_WAIT);
    pin(OBS_P_GR_DialogClose, RA_CLOSE);
    ev_destroy(WND);
    pout(OBS_P_GR_DialogClose, RA_CLOSE);
    CHECK(!pdos_palace_shown() && !pdos_scene_wants_n() && !pdos_scene_is_ready(104u) &&
              pdos_fx_exit_pending() == PDOS_EXIT_1B44 && pdos_palace_diag()->views == 1u,
          "its end: the A frame, the exit kind 1B44 (R:0403:0826)");
    CHECK(pdos_scene_depth() == 0, "the stack empty");

    /* the arrival's palace is D7l's */
    pdos_fx_reset();
    pin(OBS_P_OpenPalaceView, RA_VIEW_ARRIVAL);
    CHECK(!pdos_palace_shown() && pdos_palace_diag()->views == 1u, "OpenPalaceView in the arrival: not this scene");
    pin(OBS_P_GR_DialogClose, RA_CLOSE);
    pout(OBS_P_GR_DialogClose, RA_CLOSE);
    pout(OBS_P_OpenPalaceView, RA_VIEW_ARRIVAL);

    /* an unreadable state */
    g_unreadable = 1;
    pin(OBS_P_RunPalaceImprovement, RA_ANY);
    CHECK(!pdos_palace_shown() && !pdos_scene_wants_n() && pdos_palace_diag()->unread == 1u,
          "an unreadable state: nothing shown, counted");
    pout(OBS_P_RunPalaceImprovement, RA_ANY);
    g_unreadable = 0;
}

/* ---- the sad tail for D7l ------------------------------------------------------------------------------- */
static void test_sad(void)
{
    PdosMach *m;
    setup();
    m = pdos_mn();
    CHECK(pdos_palace_sad_fades(1, 8) && !pdos_palace_sad_fades(1, 7) && !pdos_palace_sad_fades(0, 9),
          "the fade runs with the VGA driver and DGROUP:DEBA above 7");
    CHECK(pdos_fade_frames(PDOS_PALACE_SAD_FADE_STEPS) == 30u, "its 5 steps are 30 frames (M5)");
    memset(m->page[0].px, 9, (size_t)m->page[0].stride * (size_t)m->page[0].h);
    pdos_palace_sad_finish(m);
    CHECK(count_v(&m->page[0], 0u, 0, 0, W, H) == W * H && m->dac.v[1][0] == g_sad.m0[3] &&
              m->dac.v[255][2] == g_sad.m0[767],
          "page 0 black, SAD.PIC's palette (O17:0CD4, 0CE0)");
}

/* ---- OPT-GFX-EGA-06: the palace on the EGA driver ---------------------------------------------------- */
static uint8_t e0_of(uint8_t c)
{
    return (uint8_t)((c * 37u + 11u) & 0xFFu);
}

/* the castles, the strips and the brushes with E0 tables (on 1), or without (on 0) */
static void ega_tables(int on)
{
    PdosPic *pics[14];
    int i, c, n = 0;
    for (i = 0; i < 5; i++) {
        pics[n++] = &g_castle[i];
    }
    for (i = 0; i < 3; i++) {
        pics[n++] = &g_strip[i];
    }
    for (i = 0; i < 6; i++) {
        pics[n++] = &g_brush[i];
    }
    for (i = 0; i < n; i++) {
        pics[i]->has_e0 = (uint8_t)on;
        pics[i]->e0_first = 0u;
        pics[i]->e0_last = 255u;
        pics[i]->e0_n = on ? 256u : 0u;
        for (c = 0; c < 256; c++) {
            pics[i]->e0[c] = on ? e0_of((uint8_t)c) : 0u;
        }
    }
}

/* the EGA colour of index v at (x, y) as E#19 writes it: the pair's high nibble at even x + y (EGA-DRIVER.md 4.1) */
static uint8_t ega_px(const PdosPic *pic, uint8_t v, int x, int y)
{
    uint8_t e;
    if (!pic->has_e0) {
        return (uint8_t)(v & 15u);
    }
    e = pic->e0[v];
    return ((x + y) & 1) == 0 ? (uint8_t)(e >> 4) : (uint8_t)(e & 15u);
}

/* G#32 of a cut from the picture's page (whole 0: E#19's phase at the picture's place) or of R:1FA1:044C's sprite
 * (whole 1: E#35's, the opposite), EGA colour 0 transparent */
static void exp_blit_ega(int x, int y, const PdosPic *pic, int sx, int sy, int w, int h, int whole)
{
    PdosSurf *s = &g_exp.page[0];
    int r, c;
    for (r = 0; r < h; r++) {
        for (c = 0; c < w; c++) {
            uint8_t v;
            if (y + r < 0 || y + r >= s->h || x + c < 0 || x + c >= s->w || sy + r >= pic->h || sx + c >= pic->w) {
                continue;
            }
            v = ega_px(pic, pic->px[(size_t)(sy + r) * pic->w + (size_t)(sx + c)], sx + c + whole, sy + r);
            if (v != 0u) {
                s->px[(size_t)(y + r) * (size_t)s->stride + (size_t)(x + c)] = v;
            }
        }
    }
}

/* the rows of R:1FA1:01A2 at (0, y0): every pixel written, the phase at the screen's place */
static void exp_rows_ega(int y0, const PdosPic *pic)
{
    PdosSurf *s = &g_exp.page[0];
    int r, x;
    for (r = 0; r < pic->h && y0 + r < s->h; r++) {
        for (x = 0; x < pic->w; x++) {
            s->px[(size_t)(y0 + r) * (size_t)s->stride + (size_t)x] = ega_px(pic, pic->px[(size_t)r * pic->w + x], x,
                                                                              y0 + r);
        }
    }
}

static int all_ega(const PdosSurf *s)
{
    int x, y, ok = 1;
    for (y = 0; y < s->h; y++) {
        for (x = 0; x < s->w; x++) {
            ok &= at_px(s, x, y) < 16u;
        }
    }
    return ok;
}

static void test_ega(void)
{
    static const int L3[12] = {-1, -1, -1, -1, 1, -1, -1, -1, -1, 2, 3, 1};
    static const int V1[12] = {0};
    PdosPalaceState st;
    PdosMach *m;
    PdosSurf *p0, *p1;
    PdosDac dac;
    ega_tables(1);
    setup();
    pdos_ega_select(1);                              /* pdos_compose_reset gives VGA again (pdos_mach_reset) */
    m = pdos_mn();
    p0 = &m->page[0];
    p1 = &m->page[1];

    /* O17:07EC: CBACK (no E0: its low nibble), the strip CBACKS3 through its table at the screen's (x, 135 + r), the
       centre's cut through CASTLE1's at the picture's place, the gardens CBRUSH2 and CBRUSH1 in E#35's phase */
    st_set(&st, L3, V1);
    CHECK(pdos_palace_compose(m, &st, 0) == 1, "EGA: the strip, the centre and the gardens compose");
    exp_fill((uint8_t)(BG & 15u));
    exp_rows_ega(135, &g_strip[2]);
    exp_blit_ega(134, 36 + 3 + 1, &g_castle[1], 0, 1, 52, 99, 0);
    exp_blit_ega(0, 94, &g_brush[2], 0, 0, 30, 20, 1);
    exp_blit_ega(184, 105, &g_brush[1], 0, 0, 30, 20, 1);
    CHECK(diff_surf(p1, &g_exp.page[0]) == 0 && all_ega(p1),
          "EGA: page 1 through the tables, pixel for pixel, every pixel below 16 (%d pixels differ)",
          diff_surf(p1, &g_exp.page[0]));
    CHECK(at_px(p1, 0, 135) == (e0_of(202u) & 15u) && at_px(p1, 1, 135) == (e0_of(202u) >> 4) &&
              at_px(p1, 0, 136) == (e0_of(202u) >> 4),
          "EGA: the strip by the screen's phase: (0, 135) the low nibble, (1, 135) and (0, 136) the high one");

    /* O17:059F..05AC: the preview's boxes in 3 */
    st_set(&st, LA, VA);
    memset(p1->px, 5, (size_t)p1->stride * (size_t)p1->h);
    CHECK(pdos_palace_preview(m, &st, 3) == 1 && at_px(p0, 21, 100) == 3u && at_px(p0, 121, 100) == 3u &&
              at_px(p0, 221, 100) == 3u,
          "EGA: the preview's boxes in colour 3 (O17:05A9)");

    /* O17:0CE0: SAD.PIC's M0 ignored */
    dac = m->dac;
    memset(p0->px, 9, (size_t)p0->stride * (size_t)p0->h);
    pdos_palace_sad_finish(m);
    CHECK(count_v(p0, 0u, 0, 0, W, H) == W * H && memcmp(&dac.v, &m->dac.v, sizeof dac.v) == 0,
          "EGA: the sad tail fills page 0 black and leaves the DAC (E#28 ignores M0)");
    CHECK(!pdos_palace_sad_fades(m->vga, 9), "EGA: no sad fade (O17:0CA2)");

    /* the improvement: no CBACK palette at its start; its end fills page 0 black before R:0238:1B44 (O17:07BA) */
    mem_state(&st);
    dac = pdos_ma()->dac;
    pin(OBS_P_RunPalaceImprovement, RA_ANY);
    CHECK(pdos_palace_shown() && memcmp(&m->dac.v, &dac.v, sizeof dac.v) == 0 && diff_surf(p0, p1) == 0 &&
              all_ega(p0),
          "EGA: the improvement shows the palace on page 0 in the play palette's DAC (no CBACK M0)");
    pout(OBS_P_RunPalaceImprovement, RA_ANY);
    CHECK(!pdos_palace_shown() && count_v(p0, 0u, 0, 0, W, H) == W * H && pdos_palace_diag()->ega_black == 1u &&
              pdos_fx_exit_pending() == PDOS_EXIT_1B44,
          "EGA: its end fills page 0 black (O17:07C1..07D4), then R:0238:1B44");

    /* VGA again */
    ega_tables(0);
    setup();
    m = pdos_mn();
    st_set(&st, LA, VA);
    mem_state(&st);
    pin(OBS_P_RunPalaceImprovement, RA_ANY);
    pout(OBS_P_RunPalaceImprovement, RA_ANY);
    CHECK(pdos_palace_diag()->ega_black == 0u && at_px(&m->page[0], 0, 0) != 0u,
          "VGA: the end leaves page 0 to R:0238:1B44's fade");
}

int main(int argc, char **argv)
{
    (void)argc;
    (void)argv;
    build_font();
    build_pics();
    CHECK(pdos_font_parse(g_font, sizeof g_font, &g_set) == PDOS_D_OK, "the synthetic font parses");
    pdos_glyph_fonts(&g_set);
    pdos_mach_init(&g_exp);
    test_rules();
    test_p98_rules();                   /* OPT-GFX-PC98-06 */
    test_compose();
    test_preview();
    test_t7();
    test_improvement();
    test_garden_view();
    test_sad();
    test_ega();                         /* OPT-GFX-EGA-06 */
    pdos_palace_set_log(NULL, NULL);
    pdos_palace_set_query(NULL);
    pdos_fx_set_log(NULL, NULL);
    pdos_shadow_set_query(NULL);
    pdos_shadow_reset();
    pdos_scene_reset();
    pdos_prov_rules_clear();
    pdos_glyph_fonts(NULL);
    pdos_mach_free(&g_exp);
    return pdos_check_finish("test_pdos_palace");
}
