/*
 * test_pdos_replay.c - the logical replay and the shapes by provenance of extension D6b (present/dos/pdos_replay.c,
 * pdos_prov.c; design docs/verify/ext-d1-draft-B.md 8.1..8.6, 15.1; Choices B8, B9; the D4a second review's S3
 * option a in pdos_shadow.c):
 *   - 8.3's coordinates: ScaleLogical, L(d), L(ScaleLogical(L)) == L for L in 0..639, the exact preimage of a
 *     ScaleLogicalX pair recorded in the frame (v = -3, where L(d) differs), MapLogicalPointToPort's kinds;
 *   - each 8.2 primitive drawn at its logical position: on a dialog's logical shadow (kind 3, the device
 *     primitives and the scaled icon), on a map shadow (kind 2, k 2, both origin parities) and on a half
 *     shadow (kind 1); nothing when its bracket saw no event (every primitive of the table);
 *   - 8.4's colours: an EGA argument, a system index (g_egaToSystemColor), the scene row's table, the nearest
 *     (colour_nearest counted); a text box's PALETTEINDEX colour; extension D6cF (R2): on the A machine's DAC the
 *     nearest skips the cycled play slots 60h..7Fh, on the N machine's it does not;
 *   - the kind check against MapLogicalPointToPort's result and point (kind_checks, kind_mismatch,
 *     point_mismatch), city mode (OB9), the gating (scripted rows, ready N rows, no shadow);
 *   - S3: a flush made inside DrawShapeAndFlush's bracket reaches the window after the DOS drawing; the queue's
 *     limit;
 *   - 8.5: PROF 2.2's sheet rows, the sheet read at ExtractGameSpriteShapes's exit (old entries removed, a handle
 *     in two tables, a recycled cut handle), TileExtract with a rule and without, picture 137, the rule limit,
 *     page-2 drawing and prov_unknown.
 * The streams are synthetic ObsEvent / ObsProbe values (tests/pdos_obs.h), the emulated memory is a table of
 * the test's own and every query is injected (PdosShadowQ, PdosReplayQ, PdosProvQ): no emulation runs.  The
 * font is synthetic and hand-written (glyphs A..D); no DOS byte is held.
 * Usage: test_pdos_replay <gamedata> <outdir>
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../platform/w16/host.h"
#include "../present/dos/pdos_common.h"
#include "../present/dos/pdos_compose.h"
#include "../present/dos/pdos_font.h"
#include "../present/dos/pdos_glyph.h"
#include "../present/dos/pdos_pal.h"
#include "../present/dos/pdos_prov.h"
#include "../present/dos/pdos_replay.h"
#include "../present/dos/pdos_scene.h"
#include "../present/dos/pdos_shadow.h"
#include "../present/dos/pdos_shapes.h"
#include "headless/host_headless.h"
#include "pdos_check.h"
#include "pdos_obs.h"

#define SRCCOPY 0x00CC0020u

/* the core's globals the replay reads (pdos_replay.c; claude/src) */
#define VA_DIALOG_PORT 0x14209948u
#define VA_CITY_MODE 0x1260002Cu
#define VA_SCROLL_Y 0x140800C4u
#define VA_SCROLL_X 0x140800C6u
#define VA_GRAF 0x14209960u
#define VA_CURRENT_GR_PORT 0x142017CCu
#define VA_LAST_NON_MAIN 0x142017AEu
#define VA_MAP_PORT_HDC 0x12D8455Au
#define VA_EGA_TO_SYS 0x12D845BEu
#define VA_MONO 0x12D828FCu
#define VA_MAP_SPRITES 0x14209350u
#define VA_TERRAIN 0x1420972Eu
#define VA_ROADRAIL 0x142096ECu
#define VA_CITY_ICON 0x1420933Au
#define VA_IMPROVEMENT_ICONS 0x142098F4u

/* the test's own far pointers */
#define ARGS 0x30000100u                /* the primitive's argument words */
#define ARGS2 0x30000200u               /* a nested probe's (MapLogicalPointToPort, ScaleLogicalX) */
#define STR1 0x31000100u
#define GRAF 0x32000100u                /* g_graf: +2 hdc */
#define DLGPORT 0x32000200u             /* g_currentDialogPort */
#define CURPORT 0x32000300u             /* g_currentGrPort: +0x18 hdc */
#define LASTPORT 0x32000400u            /* g_lastNonMainGrPort */
#define PXY 0x32000500u                 /* MapLogicalPointToPort's px, py */
#define RECT1 0x32000600u
#define PICPORT 0x32000700u
#define PICPORT2 0x32000740u
#define PICPORT3 0x32000780u
#define CUTRECT 0x32000800u

/* surfaces: bitmaps (hdc, handle) and one window */
#define HDLG 0x0A70u
#define KDLG 0x0070u                    /* a dialog's bitmap: a logical shadow, made lazily */
#define HMAP 0x0A50u
#define KMAP 0x0050u                    /* a map bitmap: claimed at MAP (k 2) */
#define HHALF 0x0A60u
#define KHALF 0x0060u                   /* the status element: claimed at HALF */
#define KWIN 0x0080u                    /* the map window: claimed at MAP */
#define HP98 0x0A90u
#define KP98 0x0090u                    /* OPT-GFX-PC98-06: a logical shadow of unit 2 (k 2, 640 x 400) */

#define RA 0x10200010u
#define RA2 0x10200020u

/* ---- the emulated memory ---------------------------------------------------------------------------- */
#define NSEG 7
static const uint16_t g_sel[NSEG] = {0x1420u, 0x1260u, 0x1408u, 0x12D8u, 0x3000u, 0x3100u, 0x3200u};
static uint8_t g_mem[NSEG][65536];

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
    if (s == NULL) {
        return 0u;
    }
    for (i = 0u; i < n; i++) {
        ((uint8_t *)dst)[i] = s[(vptr + i) & 0xFFFFu];
    }
    return n;
}

static uint32_t m_strn(uint32_t vptr, char *dst, uint32_t max)
{
    uint8_t *s = seg_of(vptr);
    uint32_t i = 0u;
    if (max == 0u) {
        return 0u;
    }
    if (s != NULL) {
        while (i + 1u < max && s[(vptr + i) & 0xFFFFu] != 0u) {
            dst[i] = (char)s[(vptr + i) & 0xFFFFu];
            i++;
        }
    }
    dst[i] = '\0';
    return i;
}

static void w16(uint32_t vptr, uint16_t v)
{
    uint8_t *s = seg_of(vptr);
    s[vptr & 0xFFFFu] = (uint8_t)(v & 0xFFu);
    s[(vptr + 1u) & 0xFFFFu] = (uint8_t)(v >> 8);
}

static void w32(uint32_t vptr, uint32_t v)
{
    w16(vptr, (uint16_t)(v & 0xFFFFu));
    w16(vptr + 2u, (uint16_t)(v >> 16));
}

static void wstr(uint32_t vptr, const char *t)
{
    uint8_t *s = seg_of(vptr);
    size_t i;
    for (i = 0u; i <= strlen(t); i++) {
        s[(vptr + i) & 0xFFFFu] = (uint8_t)t[i];
    }
}

/* the argument words of a probe (a far pointer takes two) */
static void argw(uint32_t base, unsigned i, int v)
{
    w16(base + 2u * i, (uint16_t)(int16_t)v);
}

static void argp(uint32_t base, unsigned i, uint32_t vptr)
{
    w32(base + 2u * i, vptr);
}

/* ---- the injected queries ------------------------------------------------------------------------- */
static uint16_t g_ax;
static int g_lfont = 1;
static const PdosSceneRow *g_top;
static int g_ready;
static PdosSceneRow g_row_n;                 /* an N row with the replay renderer */
static PdosSceneRow g_row_s;                 /* a scripted row */
static const uint8_t g_pairs[1][2] = {{77u, 12u}};
static const PdosColourMap g_cmap = {1u, g_pairs};

static int q_dc(uint16_t hdc, uint8_t *kind, uint16_t *key)
{
    static const uint16_t rows[4][2] = {{HDLG, KDLG}, {HMAP, KMAP}, {HHALF, KHALF}, {HP98, KP98}};
    int i;
    for (i = 0; i < 4; i++) {
        if (rows[i][0] == hdc) {
            *kind = PDOS_SK_BITMAP;
            *key = rows[i][1];
            return 1;
        }
    }
    return 0;
}

static int q_wnd(uint16_t hwnd, int32_t *w, int32_t *h)
{
    if (hwnd != KWIN) {
        return 0;
    }
    *w = 128;
    *h = 96;
    return 1;
}

static uint16_t q_ax(void)
{
    return g_ax;
}

static int q_lfont(uint32_t ra)
{
    (void)ra;
    return g_lfont;
}

static int q_gfont(uint32_t graf)
{
    (void)graf;
    return 1;
}

static int q_rgb(uint16_t idx, uint8_t rgb[3])
{
    if (idx != 77u) {
        return 0;
    }
    rgb[0] = 200u;
    rgb[1] = 0u;
    rgb[2] = 0u;
    return 1;
}

static const PdosSceneRow *q_top(void)
{
    return g_top;
}

static int g_script_below;                   /* a scripted row below the top one */

static int q_scripted(void)
{
    return g_script_below || (g_top != NULL && g_top->renderer == PDOS_RD_SCRIPT);
}

static int q_ready(uint16_t row)
{
    (void)row;
    return g_ready;
}

static const PdosShadowQ g_sq = {q_dc, q_wnd, m_read, NULL};
static const PdosReplayQ g_rq = {m_read, m_strn, q_ax, q_dc, q_lfont, q_gfont, q_rgb, q_top, q_ready, q_scripted};
static const PdosProvQ g_pq = {m_read, q_ax};

/* ---- the owner of the map and half shadows ----------------------------------------------------------- */
static int h_claim(uint8_t kind, uint16_t key, int32_t dw, int32_t dh, int rs, PdosShadowRes *res, void **sctx,
                   void *ctx)
{
    (void)ctx;
    *sctx = NULL;
    if (rs != PDOS_RS_DOS) {
        return 0;
    }
    if ((kind == PDOS_SK_BITMAP && key == KMAP) || (kind == PDOS_SK_WINDOW && key == KWIN)) {
        res->res = PDOS_RES_MAP;
        res->w = dw;
        res->h = dh;
        return 1;
    }
    if (kind == PDOS_SK_BITMAP && key == KP98) {
        res->res = PDOS_RES_LOGICAL;
        res->w = 320;
        res->h = 200;
        res->unit = 2u;
        return 1;
    }
    if (kind == PDOS_SK_BITMAP && key == KHALF) {
        res->res = PDOS_RES_HALF;
        res->w = (dw + 1) / 2;
        res->h = (dh + 1) / 2;
        return 1;
    }
    return 0;
}

/* ---- the synthetic font: A solid, B the left half, C the right half, D the left column ---------------- */
static const uint16_t GL[4] = {0xFF00u, 0xF000u, 0x0F00u, 0x8000u};
static uint8_t g_font[44];
static PdosFontSet g_set;

static void build_font(void)
{
    int g;
    int r;
    memset(g_font, 0, sizeof g_font);
    g_font[0] = 1u;                    /* one font */
    g_font[2] = 12u;                   /* its bitmap at 12 */
    g_font[4] = 'A';
    g_font[5] = 'D';
    g_font[6] = 2u;                    /* two bytes per row */
    g_font[7] = 8u;                    /* fixed width 8 */
    g_font[8] = 3u;                    /* height */
    g_font[9] = 1u;                    /* spacing */
    g_font[10] = 1u;                   /* line spacing */
    for (r = 0; r < 3; r++) {
        for (g = 0; g < 4; g++) {
            g_font[12 + r * 8 + g * 2] = (uint8_t)(GL[g] >> 8);
            g_font[12 + r * 8 + g * 2 + 1] = (uint8_t)(GL[g] & 0xFFu);
        }
    }
}

/* ---- events and probes ------------------------------------------------------------------------------ */
static uint64_t g_t;

static void ev_bitmap(uint16_t h, int w, int hh)
{
    ObsEvent e = pdos_mkevent(OBS_BITMAP, 0, ++g_t);
    e.u.bmp.hbmp = h;
    e.u.bmp.op = OBS_BMP_CREATE;
    e.u.bmp.w = (int16_t)w;
    e.u.bmp.h = (int16_t)hh;
    pdos_shadow_on_event(&e);
}

static void ev_window(uint16_t hwnd)
{
    ObsEvent e = pdos_mkevent(OBS_WND_CREATE, hwnd, ++g_t);
    pdos_shadow_on_event(&e);
}

static void ev_draw(uint16_t hbmp, uint16_t op, uint32_t rgb)
{
    ObsDraw d;
    ObsEvent e = pdos_mkevent(OBS_DRAW, 0, ++g_t);
    memset(&d, 0, sizeof d);
    d.op = op;
    d.hbmp = hbmp;
    d.rect.l = 0;
    d.rect.t = 0;
    d.rect.r = 1;
    d.rect.b = 1;
    d.changed = d.rect;
    d.text_rgb = rgb;
    e.u.draw = &d;
    pdos_shadow_on_event(&e);
}

static void ev_fill(uint16_t hbmp)
{
    ev_draw(hbmp, OBS_OP_FILLRECT, 0u);
}

/* a BITBLT of [l, r) x [t, b) from the bitmap src to the same place of the window */
static void ev_flush(uint16_t hwnd, uint16_t src, int l, int t, int r, int b)
{
    ObsDraw d;
    ObsEvent e = pdos_mkevent(OBS_DRAW, hwnd, ++g_t);
    memset(&d, 0, sizeof d);
    d.op = OBS_OP_BITBLT;
    d.screen = 1u;
    d.rect.l = (int16_t)l;
    d.rect.t = (int16_t)t;
    d.rect.r = (int16_t)r;
    d.rect.b = (int16_t)b;
    d.changed = d.rect;
    d.src_hbmp = src;
    d.sx = (int16_t)l;
    d.sy = (int16_t)t;
    d.rop = SRCCOPY;
    e.u.draw = &d;
    pdos_shadow_on_event(&e);
}

/* draft B 2.1's order: at an entry the replay, the shadow engine, the provenance; at an exit the engine, the
 * replay, the provenance (pdos_profile.c) */
static void pin(uint16_t id, uint32_t ra, uint32_t ab)
{
    ObsProbe p = pdos_mkprobe(id, OBS_ENTER, ra, ++g_t);
    p.arg_base = ab;
    pdos_replay_on_probe(&p);
    pdos_shadow_on_probe(&p);
    pdos_prov_on_probe(&p);
}

static void pout(uint16_t id, uint32_t ra, uint32_t ab, uint16_t ax)
{
    ObsProbe p = pdos_mkprobe(id, OBS_EXIT, ra, ++g_t);
    p.arg_base = ab;
    g_ax = ax;
    pdos_shadow_on_probe(&p);
    pdos_replay_on_probe(&p);
    pdos_prov_on_probe(&p);
}

/* MapLogicalPointToPort inside the open primitive: its result and the point it wrote */
static void mlpp(uint16_t kind, int16_t px, int16_t py)
{
    argp(ARGS2, 0u, PXY);
    argp(ARGS2, 2u, PXY + 2u);
    pin(OBS_P_MapLogicalPointToPort, RA2, ARGS2);
    w16(PXY, (uint16_t)px);
    w16(PXY + 2u, (uint16_t)py);
    pout(OBS_P_MapLogicalPointToPort, RA2, ARGS2, kind);
}

/* ---- the run ------------------------------------------------------------------------------------- */
/* the dialog mode (g_currentDialogPort set) or the main window's (0) */
static void set_dialog(int on)
{
    w32(VA_DIALOG_PORT, on ? DLGPORT : 0u);
}

/* every DC the primitives read: g_graf's, g_currentGrPort's, g_lastNonMainGrPort's */
static void set_dc(uint16_t hdc)
{
    w16(GRAF + 2u, hdc);
    w16(CURPORT + 0x18u, hdc);
    w16(LASTPORT + 0x18u, hdc);
}

static void setup(void)
{
    static PdosShadowHooks hooks;
    int c;
    memset(g_mem, 0, sizeof g_mem);
    memset(&hooks, 0, sizeof hooks);
    hooks.rule_sets = (uint8_t)PDOS_RSBIT(PDOS_RS_DOS);
    hooks.claim = h_claim;
    (void)pdos_shadow_hooks("X", &hooks, NULL);
    pdos_diag_reset();
    pdos_compose_reset();
    pdos_shadow_reset();
    pdos_shadow_set_query(&g_sq);
    pdos_replay_set_query(&g_rq);
    pdos_replay_reset();
    pdos_prov_set_query(&g_pq);
    pdos_prov_reset();
    pdos_prov_rules_clear();
    memset(&g_row_n, 0, sizeof g_row_n);
    g_row_n.row = 42u;
    g_row_n.cls = PDOS_N;
    g_row_n.renderer = PDOS_RD_REPLAY;
    memset(&g_row_s, 0, sizeof g_row_s);
    g_row_s.row = 43u;
    g_row_s.cls = PDOS_N;
    g_row_s.renderer = PDOS_RD_SCRIPT;
    g_top = &g_row_n;
    g_ready = 1;
    g_lfont = 1;
    g_script_below = 0;
    w32(VA_GRAF, GRAF);
    w32(VA_CURRENT_GR_PORT, CURPORT);
    w32(VA_LAST_NON_MAIN, LASTPORT);
    w16(VA_MAP_PORT_HDC, HMAP);
    for (c = 0; c < 16; c++) {
        g_mem[3][(VA_EGA_TO_SYS + (uint32_t)c) & 0xFFFFu] = (uint8_t)(100 + c);   /* system index 100 + c */
    }
    set_dialog(1);
    set_dc(HDLG);
    ev_bitmap(KDLG, 512, 320);
    ev_bitmap(KMAP, 128, 96);
    ev_bitmap(KHALF, 200, 100);
    ev_window(KWIN);
}

static PdosSurf *surf(uint8_t kind, uint16_t key)
{
    PdosShadow *s = pdos_shadow_find(kind, key, PDOS_RS_DOS);
    return s != NULL ? pdos_shadow_surf(s) : NULL;
}

static void clear(uint8_t kind, uint16_t key)
{
    PdosSurf *f = surf(kind, key);
    if (f != NULL) {
        pdos_surf_clear(f);
    }
}

static uint8_t px(uint8_t kind, uint16_t key, int x, int y)
{
    PdosSurf *f = surf(kind, key);
    if (f == NULL || x < 0 || y < 0 || x >= f->w || y >= f->h) {
        return 0xFFu;
    }
    return f->px[(size_t)y * (size_t)f->stride + (size_t)x];
}

/* pixels of value v inside [l, r) x [t, b), and the non-zero pixels of the whole shadow */
static int count_in(uint8_t kind, uint16_t key, uint8_t v, int l, int t, int r, int b)
{
    PdosSurf *f = surf(kind, key);
    int x;
    int y;
    int n = 0;
    if (f == NULL) {
        return -1;
    }
    for (y = t; y < b; y++) {
        for (x = l; x < r; x++) {
            n += x >= 0 && y >= 0 && x < f->w && y < f->h && f->px[(size_t)y * (size_t)f->stride + (size_t)x] == v;
        }
    }
    return n;
}

static int lit(uint8_t kind, uint16_t key)
{
    PdosSurf *f = surf(kind, key);
    int i;
    int n = 0;
    if (f == NULL) {
        return -1;
    }
    for (i = 0; i < f->stride * f->h; i++) {
        n += f->px[i] != 0u;
    }
    return n;
}

/* a primitive with the argument words w[0..n) (far pointers as two words), one drawing event into `ev` (0:
 * none) and, when `check` is 1, MapLogicalPointToPort's exit with (kind, px, py) inside it */
static void prim(uint16_t id, const int *w, int n, uint16_t ev, int check, uint16_t kind, int px_, int py_)
{
    int i;
    for (i = 0; i < n; i++) {
        argw(ARGS, (unsigned)i, w[i]);
    }
    pin(id, RA, ARGS);
    if (check) {
        mlpp(kind, (int16_t)px_, (int16_t)py_);
    }
    if (ev != 0u) {
        ev_fill(ev);
    }
    pout(id, RA, ARGS, 0u);
}

/* ---- 8.3 ------------------------------------------------------------------------------------------- */
static void test_coordinates(void)
{
    int16_t x;
    int16_t y;
    int city;
    int l;
    int bad = 0;
    CHECK(pdos_scale_logical(100) == 160 && pdos_scale_logical(319) == 510 && pdos_scale_logical(-3) == -4 &&
              pdos_scale_logical(-1) == -1,
          "ScaleLogical: v * 160 / 100 truncated");
    CHECK(pdos_scale_logical(30000) == -17536, "ScaleLogical keeps AX (the 16-bit wrap)");
    for (l = 0; l < 640; l++) {
        bad += pdos_logical_of_device(pdos_scale_logical((int16_t)l)) != l;
    }
    CHECK(bad == 0, "L(ScaleLogical(L)) == L for L in 0..639 (%d differ)", bad);
    CHECK(pdos_logical_of_device(16) == 10 && pdos_logical_of_device(47) == 29 && pdos_logical_of_device(-1) == -1 &&
              pdos_logical_of_device(-4) == -2,
          "L(d) = floor((10 d + 9) / 16)");
    CHECK(pdos_replay_kind(100, 50, DLGPORT, 0, 0, 0, &x, &y, &city) == 3 && x == 160 && y == 80 && city == 0,
          "kind 3: a dialog, ScaleLogical");
    CHECK(pdos_replay_kind(210, 18, DLGPORT, 1, 4, 6, &x, &y, &city) == 3 && x == 16 && y == 14 && city == 1,
          "kind 3 in city mode: the map transform");
    CHECK(pdos_replay_kind(199, 0, 0u, 0, 0, 0, &x, &y, &city) == 1 && x == 199 && y == 0, "kind 1: x < 200");
    CHECK(pdos_replay_kind(-1, 9, 0u, 0, 0, 0, &x, &y, &city) == 0, "kind 0: x < 0");
    CHECK(pdos_replay_kind(200, 7, 0u, 0, 0, 0, &x, &y, &city) == 0, "kind 0: the menu bar (y < 8)");
    CHECK(pdos_replay_kind(200, 8, 0u, 0, 0, 0, &x, &y, &city) == 2 && x == 0 && y == 0, "kind 2 at the map origin");
    CHECK(pdos_replay_kind(250, 100, 0u, 0, 10, 20, &x, &y, &city) == 2 && x == 90 && y == 164,
          "kind 2: (x - 200) * 2 - scrollX, (y - 8) * 2 - scrollY");
}

/* ---- 8.2 on a dialog's logical shadow (kind 3, the device forms, the scaled icon) -------------------- */
static void test_logical(void)
{
    const PdosReplayDiag *d = pdos_replay_diag();
    setup();
    {
        const int w[7] = {0, 0, 10, 20, 30, 5, 4};
        prim(OBS_P_FillRectLogical, w, 7, KDLG, 1, 3u, 16, 32);
        CHECK(pdos_shadow_res(pdos_shadow_find(PDOS_SK_BITMAP, KDLG, PDOS_RS_DOS)) == PDOS_RES_LOGICAL,
              "the dialog's logical shadow is made lazily in a ready N replay row");
        CHECK(count_in(PDOS_SK_BITMAP, KDLG, 4u, 10, 20, 40, 25) == 150 && lit(PDOS_SK_BITMAP, KDLG) == 150,
              "FillRectLogical: (10, 20, 30, 5) in colour 4 at its logical position (%d lit)",
              lit(PDOS_SK_BITMAP, KDLG));
        CHECK(d->brackets[3] == 1u && d->draws == 1u && d->kind_checks[3] == 1u && d->kind_mismatch == 0u &&
                  d->point_mismatch == 0u,
              "one kind-3 bracket drawn and its kind checked");
    }
    clear(PDOS_SK_BITMAP, KDLG);
    {
        const int w[5] = {50, 60, 20, 10, 7};
        prim(OBS_P_FrameRectLogical, w, 5, KDLG, 0, 0u, 0, 0);
        CHECK(px(PDOS_SK_BITMAP, KDLG, 50, 60) == 7 && px(PDOS_SK_BITMAP, KDLG, 69, 60) == 7 &&
                  px(PDOS_SK_BITMAP, KDLG, 50, 69) == 7 && px(PDOS_SK_BITMAP, KDLG, 69, 69) == 7 &&
                  px(PDOS_SK_BITMAP, KDLG, 51, 61) == 0 && lit(PDOS_SK_BITMAP, KDLG) == 56,
              "FrameRectLogical: the outline of [50, 70) x [60, 70)");
    }
    clear(PDOS_SK_BITMAP, KDLG);
    {
        const int w[5] = {16, 16, 32, 32, 3};       /* device: L(16) = 10, L(47) + 1 = 30 */
        prim(OBS_P_FrameRectDoubleDevice, w, 5, KDLG, 0, 0u, 0, 0);
        CHECK(px(PDOS_SK_BITMAP, KDLG, 10, 10) == 3 && px(PDOS_SK_BITMAP, KDLG, 29, 29) == 3 &&
                  px(PDOS_SK_BITMAP, KDLG, 11, 11) == 3 && px(PDOS_SK_BITMAP, KDLG, 28, 28) == 3 &&
                  px(PDOS_SK_BITMAP, KDLG, 12, 12) == 0 && px(PDOS_SK_BITMAP, KDLG, 30, 30) == 0,
              "FrameRectDoubleDevice: the device rectangle through L(d), and its inset");
    }
    clear(PDOS_SK_BITMAP, KDLG);
    {
        const int w[5] = {30, 40, 30, 60, 9};
        prim(OBS_P_DrawScreenLine, w, 5, KDLG, 0, 0u, 0, 0);
        CHECK(count_in(PDOS_SK_BITMAP, KDLG, 9u, 30, 40, 31, 61) == 21 && lit(PDOS_SK_BITMAP, KDLG) == 21,
              "DrawScreenLine: (30, 40)..(30, 60)");
    }
    clear(PDOS_SK_BITMAP, KDLG);
    {
        /* DrawScreenLine -> DrawAxisAlignedLine -> FillRectLogical (11E8:0933): the inner bracket on the same
         * surface is muted (7.3), so the line is drawn once, by the outer bracket */
        uint32_t muted = d->muted;
        uint32_t draws = d->draws;
        argw(ARGS, 0u, 30);
        argw(ARGS, 1u, 40);
        argw(ARGS, 2u, 30);
        argw(ARGS, 3u, 60);
        argw(ARGS, 4u, 9);
        pin(OBS_P_DrawScreenLine, RA, ARGS);
        argw(ARGS2, 2u, 30);
        argw(ARGS2, 3u, 40);
        argw(ARGS2, 4u, 1);
        argw(ARGS2, 5u, 21);
        argw(ARGS2, 6u, 9);
        pin(OBS_P_FillRectLogical, RA2, ARGS2);
        ev_fill(KDLG);
        pout(OBS_P_FillRectLogical, RA2, ARGS2, 0u);
        pout(OBS_P_DrawScreenLine, RA, ARGS, 0u);
        CHECK(d->muted == muted + 1u && d->draws == draws + 1u &&
                  count_in(PDOS_SK_BITMAP, KDLG, 9u, 30, 40, 31, 61) == 21 && lit(PDOS_SK_BITMAP, KDLG) == 21,
              "a primitive inside another on its surface: muted, drawn once by the outer one");
    }
    clear(PDOS_SK_BITMAP, KDLG);
    wstr(STR1, "AB");
    {
        const int w[5] = {(int)(STR1 & 0xFFFFu), (int)(STR1 >> 16), 100, 50, 6};
        prim(OBS_P_DrawScreenText, w, 5, KDLG, 0, 0u, 0, 0);
        CHECK(px(PDOS_SK_BITMAP, KDLG, 100, 50) == 6 && px(PDOS_SK_BITMAP, KDLG, 107, 52) == 6 &&
                  px(PDOS_SK_BITMAP, KDLG, 108, 50) == 0 && px(PDOS_SK_BITMAP, KDLG, 109, 50) == 6 &&
                  px(PDOS_SK_BITMAP, KDLG, 113, 50) == 0 && px(PDOS_SK_BITMAP, KDLG, 100, 53) == 0 &&
                  lit(PDOS_SK_BITMAP, KDLG) == 36,
              "DrawScreenText: \"AB\" transparent at (100, 50) in the call site's DOS font");
    }
    clear(PDOS_SK_BITMAP, KDLG);
    wstr(STR1, "A");
    {
        const int w[6] = {(int)(STR1 & 0xFFFFu), (int)(STR1 >> 16), 100, 50, 6, 7};
        prim(OBS_P_DrawScreenTextWithShadow, w, 6, KDLG, 0, 0u, 0, 0);
        CHECK(px(PDOS_SK_BITMAP, KDLG, 100, 53) == 7 && px(PDOS_SK_BITMAP, KDLG, 100, 50) == 6 &&
                  px(PDOS_SK_BITMAP, KDLG, 100, 52) == 6,
              "DrawScreenTextWithShadow: the shadow colour one row below, the text over it");
        clear(PDOS_SK_BITMAP, KDLG);
        w16(VA_MONO, 1u);
        prim(OBS_P_DrawScreenTextWithShadow, w, 6, KDLG, 0, 0u, 0, 0);
        CHECK(px(PDOS_SK_BITMAP, KDLG, 100, 53) == 0 && px(PDOS_SK_BITMAP, KDLG, 100, 50) == 6,
              "monochrome mode (10D8:038D): no shadow");
        w16(VA_MONO, 0u);
    }
    clear(PDOS_SK_BITMAP, KDLG);
    wstr(STR1, "AB");
    {
        const int w[5] = {(int)(STR1 & 0xFFFFu), (int)(STR1 >> 16), 160, 80, 6};
        prim(OBS_P_DrawCenteredScreenText, w, 5, KDLG, 0, 0u, 0, 0);
        CHECK(px(PDOS_SK_BITMAP, KDLG, 151, 80) == 6 && px(PDOS_SK_BITMAP, KDLG, 150, 80) == 0,
              "DrawCenteredScreenText: from cx - W / 2 (W = 18)");
    }
    clear(PDOS_SK_BITMAP, KDLG);
    wstr(STR1, "A");
    {
        const int w[6] = {(int)(STR1 & 0xFFFFu), (int)(STR1 >> 16), 160, 80, 6, 7};
        prim(OBS_P_DrawCenteredScreenTextWithShadow, w, 6, KDLG, 0, 0u, 0, 0);
        CHECK(px(PDOS_SK_BITMAP, KDLG, 156, 83) == 7 && px(PDOS_SK_BITMAP, KDLG, 156, 80) == 6 &&
                  px(PDOS_SK_BITMAP, KDLG, 155, 80) == 0,
              "DrawCenteredScreenTextWithShadow: centred (W = 9), the shadow below");
    }
    clear(PDOS_SK_BITMAP, KDLG);
    {
        const int w[5] = {(int)(STR1 & 0xFFFFu), (int)(STR1 >> 16), -4, 16, 5};
        uint32_t pre = d->preimages;
        prim(OBS_P_DrawTextAtPortXY, w, 5, KDLG, 0, 0u, 0, 0);
        CHECK(lit(PDOS_SK_BITMAP, KDLG) == 18 && px(PDOS_SK_BITMAP, KDLG, 5, 10) == 5 && d->preimages == pre,
              "DrawTextAtPortXY: device (-4, 16) through L(d): x -2 (6 columns of 8 shown)");
        clear(PDOS_SK_BITMAP, KDLG);
        argw(ARGS, 0u, (int)(STR1 & 0xFFFFu));
        argw(ARGS, 1u, (int)(STR1 >> 16));
        argw(ARGS, 2u, -4);
        argw(ARGS, 3u, 16);
        argw(ARGS, 4u, 5);
        pin(OBS_P_DrawTextAtPortXY, RA, ARGS);
        argw(ARGS2, 0u, -3);
        pin(OBS_P_ScaleLogicalX, RA2, ARGS2);  /* ScaleLogicalX(-3) = -4 inside the frame */
        pout(OBS_P_ScaleLogicalX, RA2, ARGS2, 0xFFFCu);
        ev_fill(KDLG);
        pout(OBS_P_DrawTextAtPortXY, RA, ARGS, 0u);
        CHECK(lit(PDOS_SK_BITMAP, KDLG) == 15 && px(PDOS_SK_BITMAP, KDLG, 5, 10) == 0 && d->preimages == pre + 1u,
              "the exact preimage first (Choice B9): -4 is ScaleLogicalX(-3), so x -3 (5 columns shown)");
    }
}

/* ---- 8.2: nothing drawn when the bracket saw no event (every primitive of the table) ----------------- */
static void test_nothing(void)
{
    static const uint16_t ids[16] = {
        OBS_P_FillRectLogical, OBS_P_FrameRectLogical, OBS_P_FrameRectDoubleDevice, OBS_P_DrawScreenLine,
        OBS_P_DrawTextAtPortXY, OBS_P_DrawScreenText, OBS_P_DrawShadowedScreenText,
        OBS_P_DrawScreenTextWithShadow, OBS_P_DrawCenteredScreenText, OBS_P_DrawCenteredShadowedScreenText,
        OBS_P_DrawCenteredScreenTextWithShadow, OBS_P_DrawShapeAndFlush, OBS_P_DrawMapSprite,
        OBS_P_DrawImprovementIconLogical, OBS_P_DrawTextInRect, OBS_P_TextBoxDraw};
    const PdosReplayDiag *d = pdos_replay_diag();
    const int w[7] = {(int)(STR1 & 0xFFFFu), (int)(STR1 >> 16), 20, 20, 10, 10, 4};
    int i;
    setup();
    wstr(STR1, "AB");
    w32(RECT1, 0u);
    for (i = 0; i < 16; i++) {
        prim(ids[i], w, 7, 0u, 0, 0u, 0, 0);
    }
    CHECK(d->nothing == 16u && d->draws == 0u, "16 brackets that saw no event draw nothing (%u, %u)",
          (unsigned)d->nothing, (unsigned)d->draws);
    CHECK(lit(PDOS_SK_BITMAP, KDLG) == 0, "the logical shadow stays black");
    CHECK(d->frames == 16u && d->lost == 0u && pdos_shadow_depth() == 0, "every frame closed");
}

/* ---- 8.2 on a map shadow (kind 2, k 2) and a half shadow (kind 1) -------------------------------------- */
static void test_map_half(void)
{
    const PdosReplayDiag *d = pdos_replay_diag();
    setup();
    set_dialog(0);
    {
        const int w[7] = {0, 0, 210, 18, 4, 2, 5};    /* device (20, 20), 8 x 4 */
        prim(OBS_P_FillRectLogical, w, 7, KMAP, 1, 2u, 20, 20);
        CHECK(pdos_shadow_res(pdos_shadow_find(PDOS_SK_BITMAP, KMAP, PDOS_RS_DOS)) == PDOS_RES_MAP &&
                  count_in(PDOS_SK_BITMAP, KMAP, 5u, 20, 20, 28, 24) == 32 && lit(PDOS_SK_BITMAP, KMAP) == 32,
              "FillRectLogical on the map: device [20, 28) x [20, 24) in DOS 2 x 2 pixels");
        CHECK(d->brackets[2] == 1u && d->kind_checks[2] == 1u && d->kind_mismatch == 0u && d->point_mismatch == 0u,
              "a kind-2 bracket and its check");
    }
    clear(PDOS_SK_BITMAP, KMAP);
    w16(VA_SCROLL_X, 1u);
    {
        const int w[7] = {0, 0, 210, 18, 4, 2, 5};    /* device (19, 20): the origin carries the odd column */
        prim(OBS_P_FillRectLogical, w, 7, KMAP, 1, 2u, 19, 20);
        CHECK(count_in(PDOS_SK_BITMAP, KMAP, 5u, 19, 20, 27, 24) == 32 && lit(PDOS_SK_BITMAP, KMAP) == 32,
              "an odd scroll: device [19, 27) x [20, 24), the parity in the port's origin");
    }
    w16(VA_SCROLL_X, 0u);
    clear(PDOS_SK_BITMAP, KMAP);
    {
        const int w[5] = {210, 18, 220, 18, 3};       /* device (20, 20)..(40, 20) */
        prim(OBS_P_DrawScreenLine, w, 5, KMAP, 0, 0u, 0, 0);
        CHECK(count_in(PDOS_SK_BITMAP, KMAP, 3u, 20, 20, 42, 22) == 44 && lit(PDOS_SK_BITMAP, KMAP) == 44,
              "DrawScreenLine on the map: 11 DOS pixels, 22 x 2 device pixels");
    }
    set_dc(HHALF);
    {
        const int w[7] = {0, 0, 10, 20, 4, 2, 6};     /* kind 1: device (10, 20), ScaleLogical's 6 x 3 */
        prim(OBS_P_FillRectLogical, w, 7, KHALF, 1, 1u, 10, 20);
        CHECK(pdos_shadow_res(pdos_shadow_find(PDOS_SK_BITMAP, KHALF, PDOS_RS_DOS)) == PDOS_RES_HALF &&
                  count_in(PDOS_SK_BITMAP, KHALF, 6u, 5, 10, 8, 12) == 6 && lit(PDOS_SK_BITMAP, KHALF) == 6,
              "FillRectLogical on the status element: device [10, 16) x [20, 23) at half resolution");
        CHECK(d->brackets[1] == 1u && d->kind_checks[1] == 1u && d->kind_mismatch == 0u, "a kind-1 bracket");
    }
    {
        const int w[7] = {0, 0, -5, 3, 4, 2, 6};      /* kind 0: nothing drawable, no bracket */
        uint32_t frames = d->frames;
        prim(OBS_P_FillRectLogical, w, 7, 0u, 1, 0u, -5, 3);
        CHECK(d->frames == frames + 1u && d->kind_checks[0] == 1u && d->brackets[0] == 0u && d->nothing == 0u,
              "kind 0: checked, no bracket");
    }
    {
        const int w[7] = {0, 0, 210, 18, 4, 2, 5};    /* a wrong result and a wrong point */
        prim(OBS_P_FillRectLogical, w, 7, 0u, 1, 3u, 20, 20);
        prim(OBS_P_FillRectLogical, w, 7, 0u, 1, 2u, 21, 20);
        CHECK(d->kind_mismatch == 1u && d->point_mismatch == 1u, "kind_mismatch and point_mismatch count");
    }
    set_dialog(1);
    w16(VA_CITY_MODE, 1u);
    {
        const int w[7] = {0, 0, 210, 18, 4, 2, 5};    /* OB9: city mode draws nothing (D7) */
        uint32_t city = d->city;
        uint32_t mm = d->kind_mismatch + d->point_mismatch;
        prim(OBS_P_FillRectLogical, w, 7, KDLG, 1, 3u, 20, 20);
        CHECK(d->city == city + 1u && d->kind_mismatch + d->point_mismatch == mm, "city mode: counted, checked");
    }
    w16(VA_CITY_MODE, 0u);
}

/* ---- 8.4: colours, text in rectangles and text boxes ------------------------------------------------- */
static void test_colours(void)
{
    const PdosReplayDiag *d = pdos_replay_diag();
    PdosMach *mn;
    setup();
    mn = pdos_mn();
    mn->dac.v[33][0] = 50u;                         /* the nearest of (200, 0, 0) */
    wstr(STR1, "AB");
    w16(RECT1, 16u);                                /* device (16, 16)..(112, 48): DOS [10, 70) x [10, 30) */
    w16(RECT1 + 2u, 16u);
    w16(RECT1 + 4u, 112u);
    w16(RECT1 + 6u, 48u);
    {
        const int w[6] = {(int)(STR1 & 0xFFFFu), (int)(STR1 >> 16), (int)(RECT1 & 0xFFFFu), (int)(RECT1 >> 16), 1,
                          105};
        uint32_t near0 = pdos_diag_count(PDOS_DIAG_COLOUR_NEAREST);
        prim(OBS_P_DrawTextInRect, w, 6, KDLG, 0, 0u, 0, 0);
        CHECK(px(PDOS_SK_BITMAP, KDLG, 31, 18) == 5 && px(PDOS_SK_BITMAP, KDLG, 30, 18) == 0 &&
                  px(PDOS_SK_BITMAP, KDLG, 31, 17) == 0 && pdos_diag_count(PDOS_DIAG_COLOUR_NEAREST) == near0,
              "DrawTextInRect: centred in the rectangle (x 31, y 18), system index 105 is EGA 5");
        clear(PDOS_SK_BITMAP, KDLG);
        argw(ARGS, 4u, 2);
        argw(ARGS, 5u, 77);
        prim(OBS_P_DrawTextInRect, w, 4, KDLG, 0, 0u, 0, 0);
        CHECK(px(PDOS_SK_BITMAP, KDLG, 10, 18) == 33 && pdos_diag_count(PDOS_DIAG_COLOUR_NEAREST) == near0 + 1u,
              "left aligned; an index of no table: the nearest DAC colour, counted");
        clear(PDOS_SK_BITMAP, KDLG);
        g_row_n.colours = &g_cmap;
        prim(OBS_P_DrawTextInRect, w, 4, KDLG, 0, 0u, 0, 0);
        CHECK(px(PDOS_SK_BITMAP, KDLG, 10, 18) == 12 && pdos_diag_count(PDOS_DIAG_COLOUR_NEAREST) == near0 + 1u,
              "the scene row's table first");
        g_row_n.colours = NULL;
        clear(PDOS_SK_BITMAP, KDLG);
        argw(ARGS, 4u, 3 | 0x20);
        argw(ARGS, 5u, 105);
        prim(OBS_P_DrawTextInRect, w, 4, KDLG, 0, 0u, 0, 0);
        CHECK(px(PDOS_SK_BITMAP, KDLG, 52, 18) == 5 && px(PDOS_SK_BITMAP, KDLG, 69, 18) == 0 &&
                  px(PDOS_SK_BITMAP, KDLG, 52, 21) == 0,
              "right aligned (x 52); a black shadow (0x20) shows as black");
        clear(PDOS_SK_BITMAP, KDLG);
        argw(ARGS, 4u, 0);
        prim(OBS_P_DrawTextInRect, w, 4, KDLG, 0, 0u, 0, 0);
        CHECK(lit(PDOS_SK_BITMAP, KDLG) == 0, "flags 0: nothing (1098:0FD6)");
    }
    {
        /* TextBoxSetup (text, rect, delta) -> its handle; TextBoxDraw (handle, justify); the DC's colour */
        argp(ARGS2, 0u, STR1);
        argp(ARGS2, 2u, RECT1);
        argp(ARGS2, 4u, 0u);
        pin(OBS_P_TextBoxSetup, RA2, ARGS2);
        pout(OBS_P_TextBoxSetup, RA2, ARGS2, 0x0444u);
        clear(PDOS_SK_BITMAP, KDLG);
        argw(ARGS, 0u, 0x0444);
        argw(ARGS, 1u, 0);
        pin(OBS_P_TextBoxDraw, RA, ARGS);
        ev_draw(KDLG, OBS_OP_TEXTOUT, 0x01000069u);    /* PALETTEINDEX(105) */
        pout(OBS_P_TextBoxDraw, RA, ARGS, 0u);
        CHECK(px(PDOS_SK_BITMAP, KDLG, 10, 10) == 5 && px(PDOS_SK_BITMAP, KDLG, 19, 10) == 5 && d->text_boxes == 1u,
              "TextBoxDraw: left at the box's DOS corner, the DC's PALETTEINDEX colour");
        clear(PDOS_SK_BITMAP, KDLG);
        argw(ARGS, 1u, 1);
        pin(OBS_P_TextBoxDraw, RA, ARGS);
        ev_draw(KDLG, OBS_OP_TEXTOUT, 0x01000069u);
        pout(OBS_P_TextBoxDraw, RA, ARGS, 0u);
        CHECK(px(PDOS_SK_BITMAP, KDLG, 31, 10) == 5 && px(PDOS_SK_BITMAP, KDLG, 30, 10) == 0,
              "justify 1: centred (1068:2659)");
        /* TextBoxDrawAndClose frees the handle at its exit */
        argw(ARGS2, 0u, 0x0444);
        argw(ARGS2, 1u, 0);
        pin(OBS_P_TextBoxDrawAndClose, RA2, ARGS2);
        pout(OBS_P_TextBoxDrawAndClose, RA2, ARGS2, 0u);
        clear(PDOS_SK_BITMAP, KDLG);
        pin(OBS_P_TextBoxDraw, RA, ARGS);
        ev_draw(KDLG, OBS_OP_TEXTOUT, 0x01000069u);
        pout(OBS_P_TextBoxDraw, RA, ARGS, 0u);
        CHECK(lit(PDOS_SK_BITMAP, KDLG) == 0 && d->text_boxes == 2u, "a closed text box draws nothing");
    }
    {
        /* TruncateStringToLogicalWidth: the DOS truncation of the original ("ABCD" -> "A.C", 18 wide) */
        const int w[5] = {(int)(STR1 & 0xFFFFu), (int)(STR1 >> 16), 100, 50, 6};
        wstr(STR1, "ABCD");
        argp(ARGS2, 0u, STR1);
        argw(ARGS2, 2u, 20);
        pin(OBS_P_TruncateStringToLogicalWidth, RA2, ARGS2);
        pout(OBS_P_TruncateStringToLogicalWidth, RA2, ARGS2, 0u);
        wstr(STR1, "DD");                            /* the core's own truncation in the buffer */
        clear(PDOS_SK_BITMAP, KDLG);
        prim(OBS_P_DrawScreenText, w, 5, KDLG, 0, 0u, 0, 0);
        CHECK(d->truncations == 1u && px(PDOS_SK_BITMAP, KDLG, 101, 50) == 6 &&
                  px(PDOS_SK_BITMAP, KDLG, 110, 50) == 6 && count_in(PDOS_SK_BITMAP, KDLG, 6u, 118, 50, 140, 53) == 0,
              "the original truncated by the DOS rule (R:1F4D:04F7): \"AB.\"");
        clear(PDOS_SK_BITMAP, KDLG);
        prim(OBS_P_DrawScreenText, w, 5, KDLG, 0, 0u, 0, 0);
        CHECK(d->truncations == 1u && px(PDOS_SK_BITMAP, KDLG, 101, 50) == 0 && px(PDOS_SK_BITMAP, KDLG, 109, 50) == 6,
              "the next draw is the buffer's own (\"DD\")");
    }
    {
        const int w[5] = {(int)(STR1 & 0xFFFFu), (int)(STR1 >> 16), 100, 50, 6};
        g_lfont = 0;                                 /* 10.1: a font the DOS view does not draw */
        clear(PDOS_SK_BITMAP, KDLG);
        prim(OBS_P_DrawScreenText, w, 5, KDLG, 0, 0u, 0, 0);
        CHECK(d->font_none == 1u && lit(PDOS_SK_BITMAP, KDLG) == 0, "font not drawn: counted, nothing drawn");
        g_lfont = 1;
    }
}

/* ---- extension D6cF (R2): the nearest colour on the A machine's DAC is never a cycled play slot ---------------- */
static int count_all(uint8_t kind, uint16_t key, uint8_t v)
{
    PdosSurf *f = surf(kind, key);
    return f != NULL ? count_in(kind, key, v, 0, 0, f->w, f->h) : -1;
}

static void test_nearest_play(void)
{
    static PdosDac keep_a;
    static PdosDac keep_n;
    PdosMach *ma;
    PdosMach *mn;
    /* DrawTextInRect "AB", flags 2 (left), colour 77 (no table: (200, 0, 0), the nearest of the DAC) */
    const int w[6] = {(int)(STR1 & 0xFFFFu), (int)(STR1 >> 16), (int)(RECT1 & 0xFFFFu), (int)(RECT1 >> 16), 2, 77};
    setup();
    ma = pdos_ma();
    mn = pdos_mn();
    keep_a = ma->dac;
    keep_n = mn->dac;
    /* both DACs: entry 61h (in the play slots 60h..7Fh) is the nearest of (200, 0, 0) (v8 50 = 202), entry 33
     * the next (v8 48 = 194), entry 80h further (v8 47 = 190), the rest black */
    memset(ma->dac.v, 0, sizeof ma->dac.v);
    ma->dac.v[0x61][0] = 50u;
    ma->dac.v[33][0] = 48u;
    ma->dac.v[0x80][0] = 47u;
    mn->dac = ma->dac;
    wstr(STR1, "AB");
    w16(RECT1, 16u);
    w16(RECT1 + 2u, 16u);
    w16(RECT1 + 4u, 112u);
    w16(RECT1 + 6u, 48u);
    /* on the map (kind 2 surfaces: the A machine's DAC, 8.4) */
    set_dialog(0);
    set_dc(HMAP);
    {
        uint32_t near0 = pdos_diag_count(PDOS_DIAG_COLOUR_NEAREST);
        prim(OBS_P_DrawTextInRect, w, 6, KMAP, 0, 0u, 0, 0);
        CHECK(count_all(PDOS_SK_BITMAP, KMAP, 33u) > 0 && count_all(PDOS_SK_BITMAP, KMAP, 0x61u) == 0 &&
                  pdos_diag_count(PDOS_DIAG_COLOUR_NEAREST) == near0 + 1u,
              "D6cF R2: on the map's A DAC the nearest skips the play slots 60h..7Fh (33: %d pixels, 61h: %d)",
              count_all(PDOS_SK_BITMAP, KMAP, 33u), count_all(PDOS_SK_BITMAP, KMAP, 0x61u));
    }
    /* on a dialog (a logical shadow: the N machine's DAC, no play slots): every entry is searched */
    set_dialog(1);
    set_dc(HDLG);
    clear(PDOS_SK_BITMAP, KDLG);
    prim(OBS_P_DrawTextInRect, w, 6, KDLG, 0, 0u, 0, 0);
    CHECK(count_all(PDOS_SK_BITMAP, KDLG, 0x61u) > 0 && count_all(PDOS_SK_BITMAP, KDLG, 33u) == 0,
          "D6cF R2: on the N DAC the same colour is entry 61h (%d pixels)", count_all(PDOS_SK_BITMAP, KDLG, 0x61u));
    ma->dac = keep_a;
    mn->dac = keep_n;
}
/* ---- end of extension D6cF ---- */

/* ---- the gating (pdos_replay.h "Which scenes replay") --------------------------------------------------- */
static void test_gating(void)
{
    const PdosReplayDiag *d = pdos_replay_diag();
    const int w[7] = {0, 0, 10, 20, 30, 5, 4};
    setup();
    g_ready = 0;
    prim(OBS_P_FillRectLogical, w, 7, KDLG, 0, 0u, 0, 0);
    CHECK(d->no_shadow == 1u && pdos_shadow_find(PDOS_SK_BITMAP, KDLG, PDOS_RS_DOS) == NULL && d->draws == 0u,
          "an N row not ready: no logical shadow is made");
    g_ready = 1;
    prim(OBS_P_FillRectLogical, w, 7, KDLG, 0, 0u, 0, 0);
    CHECK(d->draws == 1u, "ready: drawn");
    g_ready = 0;
    prim(OBS_P_FillRectLogical, w, 7, KDLG, 0, 0u, 0, 0);
    CHECK(d->no_scene == 1u && d->draws == 1u, "not ready again: the existing logical shadow is not drawn");
    g_ready = 1;
    g_top = NULL;
    prim(OBS_P_FillRectLogical, w, 7, KDLG, 0, 0u, 0, 0);
    CHECK(d->no_scene == 2u && d->draws == 1u, "no scene row: not drawn");
    g_top = &g_row_s;
    prim(OBS_P_FillRectLogical, w, 7, KDLG, 0, 0u, 0, 0);
    CHECK(d->scripted == 1u && d->draws == 1u, "a scripted row: no bracket");
    g_top = &g_row_n;
    g_script_below = 1;
    prim(OBS_P_FillRectLogical, w, 7, KDLG, 0, 0u, 0, 0);
    CHECK(d->scripted == 2u && d->draws == 1u, "a ready replay row over a scripted one (the intro's 148): none");
    g_script_below = 0;
    set_dialog(0);
    {
        const int wm[7] = {0, 0, 10, 20, 4, 2, 6};    /* kind 1 into a DC of no surface */
        uint32_t ns = d->no_shadow;
        set_dc(0x0B00u);
        prim(OBS_P_FillRectLogical, wm, 7, 0u, 0, 0u, 0, 0);
        CHECK(d->no_shadow == ns + 1u, "a DC of no surface: no shadow");
    }
}

/* ---- S3: the flush after the DOS drawing; 8.5's drawing -------------------------------------------------- */
static void fill_page2(int x, int y, int w, int h, uint8_t c)
{
    PdosSurf *pg = &pdos_ma()->page[2];
    int i;
    int j;
    for (j = y; j < y + h; j++) {
        for (i = x; i < x + w; i++) {
            pg->px[(size_t)j * (size_t)pg->stride + (size_t)i] = c;
        }
    }
}

static void test_s3_and_shapes(void)
{
    const PdosReplayDiag *d = pdos_replay_diag();
    PdosProvDos pd;
    setup();
    set_dialog(0);
    fill_page2(161, 50, 18, 10, 9u);
    fill_page2(192, 120, 8, 8, 9u);
    (void)pdos_shadow_get(PDOS_SK_WINDOW, KWIN, PDOS_RS_DOS, 0);
    memset(&pd, 0, sizeof pd);
    pd.how = PDOS_PROV_PAGE2;
    pd.x = 161;
    pd.y = 50;
    pd.w = 18;
    pd.h = 10;
    pdos_prov_note(0x0123u, &pd);
    {
        uint32_t def = pdos_shadow_s3_deferred();
        argw(ARGS, 2u, 210);                         /* DrawShapeAndFlush(port, 210, 18, 0123h): device (20, 20) */
        argw(ARGS, 3u, 18);
        argw(ARGS, 4u, 0x0123);
        pin(OBS_P_DrawShapeAndFlush, RA, ARGS);
        mlpp(2u, 20, 20);
        ev_fill(KMAP);                               /* DrawTile's drawing, dropped */
        ev_flush(KWIN, KMAP, 20, 20, 56, 40);        /* g_autoFlushToWindow's BitBlt, queued */
        CHECK(pdos_shadow_s3_deferred() == def + 1u && count_in(PDOS_SK_WINDOW, KWIN, 9u, 0, 0, 128, 96) == 0,
              "S3: the flush inside the bracket waits for the leave");
        pout(OBS_P_DrawShapeAndFlush, RA, ARGS, 0u);
        CHECK(count_in(PDOS_SK_BITMAP, KMAP, 9u, 20, 20, 56, 40) == 720 && lit(PDOS_SK_BITMAP, KMAP) == 720,
              "the page-2 shape (18 x 10) at k 2 on the map shadow");
        CHECK(count_in(PDOS_SK_WINDOW, KWIN, 9u, 20, 20, 56, 40) == 720 && lit(PDOS_SK_WINDOW, KWIN) == 720,
              "S3: the window shows the DOS shape after the leave");
    }
    {
        int i;
        uint32_t def = pdos_shadow_s3_deferred();
        uint32_t full = pdos_shadow_s3_full();
        pin(OBS_P_DrawShapeAndFlush, RA, ARGS);
        ev_fill(KMAP);
        for (i = 0; i < PDOS_S3_QUEUE + 1; i++) {
            ev_flush(KWIN, KMAP, 0, 0, 8, 8);
        }
        pout(OBS_P_DrawShapeAndFlush, RA, ARGS, 0u);
        CHECK(pdos_shadow_s3_deferred() == def + PDOS_S3_QUEUE && pdos_shadow_s3_full() == full + 1u,
              "S3: eight queued, the ninth applied at once (counted)");
    }
    clear(PDOS_SK_BITMAP, KMAP);
    {
        const int w[3] = {20, 210, 18};              /* DrawMapSprite(20, 210, 18): g_mapSprites[20] */
        pd.x = 192;
        pd.y = 120;
        pd.w = 8;
        pd.h = 8;
        pdos_prov_note(0x0412u, &pd);
        w16(VA_MAP_SPRITES + 40u, 0x0412u);
        prim(OBS_P_DrawMapSprite, w, 3, KMAP, 0, 0u, 0, 0);
        CHECK(count_in(PDOS_SK_BITMAP, KMAP, 9u, 20, 20, 36, 36) == 256 && lit(PDOS_SK_BITMAP, KMAP) == 256,
              "DrawMapSprite: g_mapSprites[20]'s counterpart at k 2");
    }
    set_dialog(1);
    set_dc(HDLG);
    {
        const int w[5] = {0, 0, 40, 30, 0x0999};     /* an unknown handle */
        uint32_t unk = pdos_diag_count(PDOS_DIAG_PROV_UNKNOWN);
        prim(OBS_P_DrawShapeAndFlush, w, 5, KDLG, 0, 0u, 0, 0);
        CHECK(pdos_diag_count(PDOS_DIAG_PROV_UNKNOWN) == unk + 1u && lit(PDOS_SK_BITMAP, KDLG) == 0,
              "prov_unknown: nothing drawn, counted");
    }
    {
        const int w[3] = {1, 40, 30};                /* DrawImprovementIconLogical(1, 40, 30): icons[0] */
        uint32_t draws = d->draws;
        w16(VA_IMPROVEMENT_ICONS, 0x0311u);
        pin(OBS_P_ExtractGameSpriteShapes, RA2, ARGS2);
        pout(OBS_P_ExtractGameSpriteShapes, RA2, ARGS2, 0u);
        prim(OBS_P_DrawImprovementIconLogical, w, 3, KDLG, 0, 0u, 0, 0);
        CHECK(d->brackets[4] == 1u && d->draws == draws + 1u &&
                  count_in(PDOS_SK_BITMAP, KDLG, 9u, 40, 30, 58, 40) == 180 && lit(PDOS_SK_BITMAP, KDLG) == 180,
              "DrawImprovementIconLogical: S18's page-2 icon at its logical position");
    }
}

/* ---- 8.5: provenance ----------------------------------------------------------------------------------- */
static int is_shape(int table, int i, int family, int index, int row)
{
    PdosProvDos o;
    return pdos_prov_sheet(table, i, &o) && o.how == PDOS_PROV_SHAPE && o.family == family && o.index == index &&
           o.row == row;
}

static int is_page2(int table, int i, int x, int y, int w, int h, int row)
{
    PdosProvDos o;
    return pdos_prov_sheet(table, i, &o) && o.how == PDOS_PROV_PAGE2 && o.x == x && o.y == y && o.w == w &&
           o.h == h && o.row == row;
}

static int none(int table, int i)
{
    PdosProvDos o;
    return !pdos_prov_sheet(table, i, &o) && o.how == PDOS_PROV_NONE;
}

static int rule_fn(uint16_t pic, const PresentRect *r, PdosProvDos *out)
{
    out->how = PDOS_PROV_FILE;
    out->file = (uint16_t)(pic - 48u);
    out->x = (int16_t)(r->l / 2);
    out->y = (int16_t)(r->t / 2);
    out->w = (int16_t)((r->r - r->l) / 2);
    out->h = (int16_t)((r->b - r->t) / 2);
    out->row = 101u;
    return 1;
}

static void cut(uint32_t port, uint16_t h)
{
    argp(ARGS, 0u, port);
    argp(ARGS, 2u, CUTRECT);
    pin(OBS_P_TileExtract, RA, ARGS);
    pout(OBS_P_TileExtract, RA, ARGS, h);
}

static void pic_read(uint16_t pic, uint32_t port)
{
    argw(ARGS, 0u, pic);
    argw(ARGS, 1u, 0);
    argp(ARGS, 2u, port);
    pin(OBS_P_GR_PicRead, RA, ARGS);
    pout(OBS_P_GR_PicRead, RA, ARGS, 0u);
}

static void test_prov(void)
{
    const PdosProvDos *e;
    int i;
    int ok = 1;
    CHECK(pdos_prov_table_addr(PDOS_PT_MAP_SPRITES) == 0x14209350u && pdos_prov_table_len(PDOS_PT_MAP_SPRITES) == 320 &&
              pdos_prov_table_addr(PDOS_PT_FRAME) == 0x142098C4u && pdos_prov_table_len(PDOS_PT_FRAME) == 16 &&
              pdos_prov_table_len(PDOS_PT_TERRAIN) == 192 && pdos_prov_table_len(PDOS_PT_COUNT) == 0,
          "the sheet's handle tables");
    CHECK(none(PDOS_PT_MAP_SPRITES, 3) && is_shape(PDOS_PT_MAP_SPRITES, 5, PDOS_SH_ICON, 5, 9) &&
              is_shape(PDOS_PT_MAP_SPRITES, 8, PDOS_SH_ICON, 8, 10) && none(PDOS_PT_MAP_SPRITES, 7) &&
              is_shape(PDOS_PT_MAP_SPRITES, 31, PDOS_SH_ICON, 31, 14) &&
              is_shape(PDOS_PT_MAP_SPRITES, 39, PDOS_SH_ICON, 39, 15) && none(PDOS_PT_MAP_SPRITES, 40) &&
              is_shape(PDOS_PT_MAP_SPRITES, 64, PDOS_SH_ICON, 64, 17) &&
              is_shape(PDOS_PT_MAP_SPRITES, 319, PDOS_SH_ICON, 319, 17) && none(PDOS_PT_MAP_SPRITES, 320),
          "S9, S10, S14, S15, S17: g_mapSprites -> D4CE, same index");
    CHECK(is_shape(PDOS_PT_TERRAIN, 159, PDOS_SH_TERRAIN, 159, 1) && none(PDOS_PT_TERRAIN, 160) &&
              is_shape(PDOS_PT_COAST, 31, PDOS_SH_COAST, 31, 2) && is_shape(PDOS_PT_COAST, 32, PDOS_SH_MOUTH, 0, 3) &&
              is_shape(PDOS_PT_COAST, 35, PDOS_SH_MOUTH, 3, 3),
          "S1, S2, S3");
    CHECK(is_shape(PDOS_PT_ROADRAIL, 7, PDOS_SH_ROAD, 7, 4) && none(PDOS_PT_ROADRAIL, 8) &&
              is_shape(PDOS_PT_ROADRAIL, 16, PDOS_SH_RAIL, 0, 4) && is_shape(PDOS_PT_ROADRAIL, 23, PDOS_SH_RAIL, 7, 4) &&
              is_shape(PDOS_PT_ROADRAIL, 32, PDOS_SH_CITYTILE, 0, 5) && none(PDOS_PT_RIVER, 0) &&
              none(PDOS_PT_RIVER, 16) && is_shape(PDOS_PT_RIVER, 17, PDOS_SH_RIVER, 17, 6) &&
              is_shape(PDOS_PT_PALACE, 59, PDOS_SH_PALACE, 59, 7) && is_shape(PDOS_PT_EDGE, 3, PDOS_SH_EDGE, 3, 8) &&
              none(PDOS_PT_CITY_ICON, 0) && is_shape(PDOS_PT_CITIZEN, 8, PDOS_SH_CITIZEN, 8, 13) &&
              is_shape(PDOS_PT_GRASS, 0, PDOS_SH_GRASS, 0, 16),
          "S4..S8, S11/S12 (none), S13, S16");
    CHECK(is_page2(PDOS_PT_IMPROVEMENT, 0, 161, 50, 18, 10, 18) && is_page2(PDOS_PT_IMPROVEMENT, 7, 180, 70, 18, 10, 18) &&
              is_page2(PDOS_PT_IMPROVEMENT, 39, 294, 90, 18, 10, 18) &&
              is_page2(PDOS_PT_IMPROVEMENT, 40, 161, 100, 18, 10, 19) &&
              is_page2(PDOS_PT_IMPROVEMENT, 41, 180, 100, 18, 10, 19),
          "S18, S19: page-2 icons");
    CHECK(is_page2(PDOS_PT_STATUS, 0, 160, 120, 8, 8, 20) && is_page2(PDOS_PT_STATUS, 3, 184, 120, 8, 8, 20) &&
              is_page2(PDOS_PT_STATUS, 4, 160, 128, 8, 8, 20) && is_page2(PDOS_PT_STATUS, 7, 184, 128, 8, 8, 20) &&
              is_page2(PDOS_PT_WHOLE, 0, 208, 100, 16, 16, 21) && is_page2(PDOS_PT_WHOLE, 6, 304, 100, 16, 16, 21) &&
              is_page2(PDOS_PT_WHOLE, 7, 256, 120, 16, 16, 22) && is_page2(PDOS_PT_WHOLE, 10, 304, 120, 16, 16, 22) &&
              is_page2(PDOS_PT_FRAME, 0, 192, 120, 8, 8, 23) && is_page2(PDOS_PT_FRAME, 3, 216, 120, 8, 8, 23) &&
              is_page2(PDOS_PT_FRAME, 4, 192, 128, 8, 8, 23) && is_page2(PDOS_PT_FRAME, 8, 224, 120, 8, 8, 23) &&
              is_page2(PDOS_PT_FRAME, 15, 248, 128, 8, 8, 23),
          "S20..S23");

    setup();
    {
        PdosProvDos pd;
        memset(&pd, 0, sizeof pd);
        pd.how = PDOS_PROV_FILE;
        pdos_prov_note(0x0103u, &pd);                /* a cut's handle, recycled by the sheet below */
    }
    w16(VA_TERRAIN + 10u, 0x0101u);                  /* g_terrainShapes[5] */
    w16(VA_ROADRAIL + 64u, 0x0102u);                 /* g_roadRailShapes[32] */
    w16(VA_CITY_ICON, 0x0102u);                      /* g_cityIconShapes[0]: the same handle, no row */
    w16(VA_CITY_ICON + 2u, 0x0103u);                 /* g_cityIconShapes[1] */
    pin(OBS_P_ExtractGameSpriteShapes, RA, ARGS);
    pout(OBS_P_ExtractGameSpriteShapes, RA, ARGS, 0u);
    e = pdos_prov_of(0x0101u);
    CHECK(e != NULL && e->how == PDOS_PROV_SHAPE && e->family == PDOS_SH_TERRAIN && e->index == 5u && e->row == 1u &&
              pdos_prov_sheet_reads() == 1u,
          "the sheet read at ExtractGameSpriteShapes's exit");
    e = pdos_prov_of(0x0102u);
    CHECK(e != NULL && e->family == PDOS_SH_CITYTILE && pdos_prov_of(0x0103u) == NULL && pdos_prov_count() == 2u,
          "a handle in two tables keeps its row; a recycled cut handle with no row is removed");
    w16(VA_TERRAIN + 10u, 0u);
    pin(OBS_P_ExtractGameSpriteShapes, RA, ARGS);
    pout(OBS_P_ExtractGameSpriteShapes, RA, ARGS, 0u);
    CHECK(pdos_prov_of(0x0101u) == NULL && pdos_prov_of(0x0102u) != NULL && pdos_prov_count() == 1u &&
              pdos_prov_sheet_reads() == 2u,
          "a second read removes the old sheet's entries first");

    CHECK(pdos_prov_rule(50u, 60u, rule_fn) == 0 && pdos_prov_rule(130u, 140u, rule_fn) == 0 &&
              pdos_prov_rule(5u, 4u, rule_fn) == -1 && pdos_prov_rule(1u, 1u, NULL) == -1,
          "rules registered; a bad range or no function refused");
    w16(CUTRECT, 32u);
    w16(CUTRECT + 2u, 16u);
    w16(CUTRECT + 4u, 64u);
    w16(CUTRECT + 6u, 48u);
    pic_read(55u, PICPORT);
    pic_read(137u, PICPORT2);
    pic_read(70u, PICPORT3);
    cut(PICPORT, 0x0201u);
    e = pdos_prov_of(0x0201u);
    CHECK(e != NULL && e->how == PDOS_PROV_FILE && e->file == 7u && e->x == 16 && e->y == 8 && e->w == 16 &&
              e->h == 16 && e->row == 101u,
          "TileExtract: the rule of the port's picture maps (picture, rectangle)");
    cut(PICPORT2, 0x0202u);
    CHECK(pdos_prov_of(0x0202u) == NULL, "picture 137 is never mapped (8.6)");
    cut(PICPORT3, 0x0201u);
    CHECK(pdos_prov_of(0x0201u) == NULL, "a recycled handle cut without a rule loses its entry");
    cut(PICPORT, 0x0201u);
    argp(ARGS, 0u, PICPORT);
    argp(ARGS, 2u, CUTRECT);
    pin(OBS_P_TileExtract, RA, ARGS);
    pin(OBS_P_TileExtract, RA2, ARGS);
    pout(OBS_P_TileExtract, RA, ARGS, 0x0203u);      /* the inner call's exit lost under the outer one */
    CHECK(pdos_prov_of(0x0203u) != NULL, "nested cuts: the outer exit closes both");
    for (i = 0; i < 14; i++) {
        ok &= pdos_prov_rule((uint16_t)(200 + i), (uint16_t)(200 + i), rule_fn) == 0;
    }
    CHECK(ok && pdos_prov_rule(300u, 300u, rule_fn) == -1, "at most 16 rules");
    pdos_prov_rules_clear();
    CHECK(pdos_prov_rule(300u, 300u, rule_fn) == 0, "rules cleared");
    pdos_prov_rules_clear();
    pdos_prov_reset();
    CHECK(pdos_prov_count() == 0u && pdos_prov_of(0x0102u) == NULL && pdos_prov_sheet_reads() == 0u,
          "the reset forgets the handles");
    {
        PdosPort p;
        PdosSurf s;
        pdos_surf_init(&s, 16, 16, 0);
        pdos_port_init(&p, &s, 1);
        CHECK(pdos_prov_draw(&p, 0, 0, 0x0102u) == 0 && pdos_diag_count(PDOS_DIAG_PROV_UNKNOWN) == 1u,
              "pdos_prov_draw: an unknown handle is 0 and counted");
        pdos_surf_free(&s);
    }
}

static void test_diag_line(void)
{
    const char *l;
    setup();
    l = pdos_replay_diag_line();
    CHECK(strncmp(l, "replay frames 0 ", 16) == 0 && strstr(l, " kind_mismatch 0 ") != NULL &&
              strstr(l, " point_mismatch 0 ") != NULL && strstr(l, " kind_checks3 0 ") != NULL &&
              strstr(l, " s3_deferred 0 ") != NULL,
          "the diagnostic line");
    CHECK(strcmp(pdos_diag_name(PDOS_DIAG_COLOUR_NEAREST), "colour_nearest") == 0 &&
              strcmp(pdos_diag_name(PDOS_DIAG_PROV_UNKNOWN), "prov_unknown") == 0,
          "the two presentation counters' names");
    CHECK(pdos_shadow_macro_count() == 16, "the replay's 16 macros (owner \"replay\")");
}

/* ---- OPT-GFX-PC98-06: on a logical shadow of unit 2 while the reports' PC-98 rule is on (pdos_replay_set_p98_shadow),
 * a frame and a line one PC-98 pixel wide through DOS's points doubled (DrawRect 2243:09B8, DrawLine 1321:0008); off,
 * DOS's form (each DOS pixel a 2 x 2 block) ---------------------------------------------------------------------- */
static void test_p98(void)
{
    const int fr[5] = {50, 60, 20, 10, 7};
    const int ln[5] = {30, 40, 30, 60, 9};
    setup();
    set_dc(HP98);
    ev_bitmap(KP98, 512, 320);
    pdos_replay_set_p98_shadow(1);
    prim(OBS_P_FrameRectLogical, fr, 5, KP98, 0, 0u, 0, 0);
    CHECK(surf(PDOS_SK_BITMAP, KP98) != NULL && surf(PDOS_SK_BITMAP, KP98)->k == 2u &&
              px(PDOS_SK_BITMAP, KP98, 100, 120) == 7 && px(PDOS_SK_BITMAP, KP98, 138, 120) == 7 &&
              px(PDOS_SK_BITMAP, KP98, 100, 138) == 7 && px(PDOS_SK_BITMAP, KP98, 138, 138) == 7 &&
              px(PDOS_SK_BITMAP, KP98, 101, 121) == 0 && px(PDOS_SK_BITMAP, KP98, 139, 120) == 0 &&
              px(PDOS_SK_BITMAP, KP98, 100, 139) == 0 && lit(PDOS_SK_BITMAP, KP98) == 2 * 39 + 2 * 19 - 4,
          "PC-98: FrameRectLogical [50, 70) x [60, 70) as DrawRect(100, 120, 38, 18), one pixel wide (%d lit)",
          lit(PDOS_SK_BITMAP, KP98));
    clear(PDOS_SK_BITMAP, KP98);
    prim(OBS_P_DrawScreenLine, ln, 5, KP98, 0, 0u, 0, 0);
    CHECK(count_in(PDOS_SK_BITMAP, KP98, 9u, 60, 80, 61, 121) == 41 && lit(PDOS_SK_BITMAP, KP98) == 41,
          "PC-98: DrawScreenLine (30, 40)..(30, 60) as DrawLine(60, 80, 60, 120), one pixel wide");
    clear(PDOS_SK_BITMAP, KP98);
    pdos_replay_set_p98_shadow(0);
    prim(OBS_P_FrameRectLogical, fr, 5, KP98, 0, 0u, 0, 0);
    CHECK(lit(PDOS_SK_BITMAP, KP98) == 4 * 56 && px(PDOS_SK_BITMAP, KP98, 101, 121) == 7,
          "without the PC-98 rule: DOS's outline, each pixel a 2 x 2 block");
    clear(PDOS_SK_BITMAP, KP98);
}

int main(int argc, char **argv)
{
    (void)argc;
    (void)argv;
    build_font();
    CHECK(pdos_font_parse(g_font, sizeof g_font, &g_set) == PDOS_D_OK, "the synthetic font parses");
    pdos_glyph_fonts(&g_set);
    test_coordinates();
    test_logical();
    test_p98();                         /* OPT-GFX-PC98-06 */
    test_nothing();
    test_map_half();
    test_colours();
    test_nearest_play();                            /* extension D6cF (R2) */
    test_gating();
    test_s3_and_shapes();
    test_prov();
    test_diag_line();
    {
        PdosShadowHooks none;
        memset(&none, 0, sizeof none);
        (void)pdos_shadow_macros("replay", NULL, 0);
        (void)pdos_shadow_hooks("X", &none, NULL);
    }
    pdos_shadow_set_query(NULL);
    pdos_replay_set_query(NULL);
    pdos_prov_set_query(NULL);
    pdos_shadow_reset();
    pdos_glyph_fonts(NULL);
    return pdos_check_finish("test_pdos_replay");
}
