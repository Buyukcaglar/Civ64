/*
 * pmap_model.c - the map display model (pmap_int.h; extension D6a, M2 of decision C2; claude/port/docs/
 * verify/ext-d1-draft-D.md 9.1..9.4, draft B 7.5 "D's 9.4 table in this engine").  Portable C (prompt 1).
 *
 * The model is the map's owner "pmap" of area B's shadow engine (dos/pdos_shadow.h, C5): it keeps no shadows of
 * its own.  From pmap_reset it registers
 *   - the hooks of the three map surfaces (9.2), claimed lazily by the core's globals: P, the map port
 *     g_mapOffscreenPort 12D8:4542 (its bitmap 12D8:455C while its DC 12D8:455A has it selected), S, the scratch
 *     port g_offscreenPort 12D8:44A4 (its bitmap 12D8:44BE while its DC 12D8:44BC has it selected: GR_PortOpen
 *     10D0:0141 stores the bitmap at +0x1A, 10D0:0160 the DC at +0x18 of the GrPort, Open D1), and Wn, the map
 *     window's client (g_mapWindowPort 12B0:0004 +0 hwnd); every map shadow has the map resolution
 *     (PDOS_RES_MAP, device pixels);
 *   - the six macros of 9.3: DROP brackets on DrawMapTile 1110:04D0, DrawUnit 1110:0DBA, DrawUnitAt 1110:0FF6 and
 *     DrawCityLabels 1208:1F64 (the target P when the function draws into the map port; the model draws the
 *     function's whole effect at its entry from live state), CONTEXT brackets on AnimateUnitMove 11C0:2C32 and
 *     ResolveCombat 1050:0000.
 * Both rule sets (9.2): DOS always, Windows under --mirror 2 (pmap_mirror_start).  The Windows rule set draws with
 * M's rules (pmap_win.c) over live memory (pmap_src_live) and replays other drawing with w16q_draw_on; the DOS rule
 * set's drawing is D6c's: its shadows exist (black) and its events are absorbed and counted (dos_deferred).
 *
 * Extension D6c (draft D 14, 9.3, 9.4): the DOS rule set draws.  Its macros draw with the DOS rules of pmap_dos.c from
 * live state at the entry (DrawMapTile: the square's DOS layers and, with g_autoFlushToWindow, the labels over the
 * square's part of the client; DrawUnit: R:1AEA:0E29's rules; DrawUnitAt: R:1AEA:0FB3's; DrawCityLabels: the core's
 * list by the DOS label rule, every label whose DOS box meets the rectangle); a black fill outside the macros is DOS
 * colour 0 where it reached the surface; a copy between the DOS map shadows is copied where it reached the
 * destination; a DrawTile frame into P or S is the DOS shape of its handle's index in g_mapSprites (1420:9350, read at
 * each frame), else the context's unit (a temporary shape, 9.3), at the DrawTile position, and its last copy is
 * explained.  Everything else that reaches a DOS map shadow outside the macros (and outside area B's replay
 * brackets) is unexplained: counted (dos_unexplained; the engine counts it too), a line "unexplained dos-draw|dos-copy|
 * dos-bits|dos-tile ..." under --mirror 2, nothing drawn (no pasting, draft B Choice B7).  dos_deferred stays 0.
 *
 * DrawTile 11A8:0CB1 (an entry-only probe, so not a macro) into P or S outside a DROP bracket on that surface is
 * drawn by the Windows rule set at its entry from the shape's own block (the TileBlock of its handle) with
 * DrawTile's and DrawTileImpl's transparency rules (11A8:0CC9, 11A8:0F80, CompositeTileToBuffer 11A8:1453/1462);
 * its last copy (the back buffer into the port, 11A8:135F) is then explained.  Inside the contexts these are the
 * move frames (11C0:2F03) and the combat frames (Open D2: the lunge's call at 1050:093A returns to 1050:093F, the
 * attacker's sprite g_mapSprites[64 + civ * 32 + type] at (2, 2) of S; the explosion's at 1050:0AEA returns to
 * 1050:0AEF, g_mapSprites[32 + frame] at (0, 0) of S, frames 0..7); outside them a DrawTile is counted as
 * unexplained (Open D5).
 *
 * P0 (D 1): the model runs inside the observer's listener; every read is a w16q_* query (or the test seam),
 * every drawing goes to the shadows' presentation memory; nothing calls a w16 API, writes the emulation or draws a
 * random number.
 */
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "dos/pdos_obs44.h"             /* MODERN-44: the switch of label_list's view and copy_in's direct copy */
#include "dos/pdos_shadow.h"
#include "observe.h"
#include "pmap_int.h"
#include "pmap_rules.h"
#include "w16_obs.h"
#include "dosx/pdosx_route.h"            /* MODERN-52: the DOS profile's instances (after the DOS headers) */

#if CIV_OBSERVER

/* the core's globals (claude/src; core/gen/civ_layout.h) */
#define VA_MAP_WINDOW_PORT 0x12B00004u     /* g_mapWindowPort: +0 hwnd */
#define VA_AUTO_FLUSH 0x12B0009Au          /* g_autoFlushToWindow */
#define VA_SCRATCH_PORT 0x12D844A4u        /* g_offscreenPort (GrPort) */
#define VA_SCRATCH_HDC 0x12D844BCu         /* its graf.hdc (+0x18) */
#define VA_SCRATCH_BITMAP 0x12D844BEu      /* its graf.hBitmap (+0x1A) */
#define VA_MAP_PORT 0x12D84542u            /* g_mapOffscreenPort (GrPort) */
#define VA_MAP_PORT_HDC 0x12D8455Au        /* its graf.hdc */
#define VA_MAP_PORT_BITMAP 0x12D8455Cu     /* its graf.hBitmap */
#define VA_VIEW_TOP 0x1330400Eu            /* g_mapViewTop */
#define VA_VIEW_LEFT 0x13304010u           /* g_mapViewLeft */
#define VA_SCALE_NUM 0x13A00000u           /* g_tileScaleNum */
#define VA_SCALE_DEN 0x13A00002u           /* g_tileScaleDen */
#define VA_LABEL_COUNT 0x14080000u         /* g_cityLabelCount */
#define VA_LABEL_IDS 0x14080004u           /* g_cityLabelCityIds[32] */
#define VA_LABEL_Y 0x14080044u             /* g_cityLabelY[32] */
#define VA_LABEL_X 0x14080084u             /* g_cityLabelX[32] */
#define VA_SCROLL_Y 0x140800C4u            /* g_mapScrollY */
#define VA_SCROLL_X 0x140800C6u            /* g_mapScrollX */
#define VA_IS16 0x142017A8u                /* g_is16ColorDisplay */
#define VA_CURRENT_GR_PORT 0x142017CCu     /* g_currentGrPort (far pointer) */
#define VA_WINDOW_DATA 0x1420485Au         /* g_hMapWindowData (GetWindowDataHandle 1008:0D93) */
#define VA_DIALOG_PORT 0x14209948u         /* g_currentDialogPort (far pointer) */
#define VA_GRAF 0x14209960u                /* g_graf (far pointer): +2 hdc */
#define VA_CLIENT_BOUNDS 0x1420B3C2u       /* g_mapClientBounds (RECT) */
#define ROP_SRCCOPY_V 0x00CC0020u
#define BK_OPAQUE 2u
#define LOG_MAX 2000u                      /* unexplained lines written (all are counted) */

#define RS_BOTH ((uint8_t)(PDOS_RSBIT(PDOS_RS_DOS) | PDOS_RSBIT(PDOS_RS_WIN)))

enum { SF_NONE = 0, SF_P, SF_S, SF_WN };
static const char *const sf_name[] = {"-", "P", "S", "Wn"};
static uint8_t g_tag[4];                   /* a map shadow's context: &g_tag[SF_*] */

static PmapModelDiag g_d;
static PmapModelQ g_q;
static int g_q_set;
static int g_win;                          /* the Windows rule set is registered (--mirror 2) */
static void (*g_log)(void *ctx, const char *text);
static void *g_log_ctx;
static uint32_t g_lines;
static uint16_t g_last_probe = 0xFFFFu;    /* the last probe seen (the unexplained lines' hint) */
static uint8_t g_last_phase;
static struct {                            /* the DrawTile drawn at its entry, waiting for its last copy */
    int on;
    int sf;
    int32_t x, y;
} g_tile;
static uint8_t *g_shape;                   /* a DrawTile shape block */
static uint32_t g_shape_cap;
static struct {                            /* a city square's bevel in the undefined colour (bevel_prepare) */
    int on;
    int32_t sx, sy;                        /* the square's position in P */
    uint8_t mask[32 * 32];                 /* its pixels in that colour */
} g_bevel;
static void bevel_fix(void);
/* ---- extension D6c ---- */
#define VA_MAP_SPRITES 0x14209350u         /* g_mapSprites[320] */
static struct {                            /* the DOS rule set's DrawTile drawn at its entry, waiting for its last copy */
    int on;
    int sf;
    int32_t x, y;
} g_tile_dos;
/* ---- end of extension D6c ---- */

/* ---- the queries ------------------------------------------------------------------------------------ */
static uint32_t def_read(uint32_t vptr, void *dst, uint32_t n)
{
    return w16q_read((vptr_t)vptr, dst, n);
}

static uint16_t def_dc_bitmap(uint16_t hdc)
{
    W16qDc dc;
    return hdc != 0u && w16q_dc(hdc, &dc) == 1 ? dc.bitmap : 0u;
}

static int def_dc(uint16_t hdc, W16qDc *out)
{
    return hdc != 0u && w16q_dc(hdc, out) == 1;
}

static int def_block(uint16_t h, uint32_t *base, uint32_t *size)
{
    vptr_t b = 0u;
    uint32_t s = 0u;
    if (h == 0u || w16q_block(h, &b, &s) != 1) {
        return 0;
    }
    *base = b;
    *size = s;
    return 1;
}

static int def_bitmap(uint16_t h, W16qBitmap *out)
{
    return h != 0u && w16q_bitmap(h, out) == 1;
}

static const PmapSrc *def_src(void)
{
    return pmap_src_live();
}

static int def_res(void)
{
    return mw_res_load();
}

static int def_client_origin(uint16_t hwnd, int32_t *x, int32_t *y)
{
    W16qWnd w;
    if (hwnd == 0u || w16q_wnd(hwnd, &w) != 1) {
        return 0;
    }
    *x = w.cr.l;
    *y = w.cr.t;
    return 1;
}

void pmap_model_set_query(const PmapModelQ *q)
{
    memset(&g_q, 0, sizeof g_q);
    g_q_set = q != NULL;
    if (q != NULL) {
        g_q = *q;
    }
}

static uint32_t q_read(uint32_t vptr, void *dst, uint32_t n)
{
    return g_q_set && g_q.read != NULL ? g_q.read(vptr, dst, n) : def_read(vptr, dst, n);
}

static uint16_t q_dc_bitmap(uint16_t hdc)
{
    return g_q_set && g_q.dc_bitmap != NULL ? g_q.dc_bitmap(hdc) : def_dc_bitmap(hdc);
}

static int q_dc(uint16_t hdc, W16qDc *out)
{
    return g_q_set && g_q.dc != NULL ? g_q.dc(hdc, out) : def_dc(hdc, out);
}

static int q_block(uint16_t h, uint32_t *base, uint32_t *size)
{
    return g_q_set && g_q.block != NULL ? g_q.block(h, base, size) : def_block(h, base, size);
}

static int q_bitmap(uint16_t h, W16qBitmap *out)
{
    return g_q_set && g_q.bitmap != NULL ? g_q.bitmap(h, out) : def_bitmap(h, out);
}

static const PmapSrc *q_src(void)
{
    return g_q_set && g_q.src != NULL ? g_q.src() : def_src();
}

static int q_res(void)
{
    return g_q_set && g_q.res_load != NULL ? g_q.res_load() : def_res();
}

static int q_client_origin(uint16_t hwnd, int32_t *x, int32_t *y)
{
    return g_q_set && g_q.client_origin != NULL ? g_q.client_origin(hwnd, x, y) : def_client_origin(hwnd, x, y);
}

/* ---- reads ------------------------------------------------------------------------------------------ */
static uint32_t va_add(uint32_t p, uint32_t off)  /* offset arithmetic without a segment carry */
{
    return (p & 0xFFFF0000u) | ((p + off) & 0xFFFFu);
}

static uint16_t rd16(uint32_t va)
{
    uint8_t b[2];
    if (q_read(va, b, 2u) < 2u) {
        pmap_g.n_bad_read++;
        return 0u;
    }
    return (uint16_t)(b[0] | (b[1] << 8));
}

/* MODERN-44 (observer agent): the core's label list (the count, ids, y and x: VA_LABEL_COUNT .. + 0xC4) in one view
 * when the default reader would read every word of it whole (w16q_span: the same tile, readable, not g_randSeed:
 * exactly the bytes each rd16 copies, no read failing); NULL with injected queries or otherwise (and with PDOS_OBS44
 * 0): rd16 per word as before */
#define LABEL_LIST_BYTES 0xC4u
static const uint8_t *label_list(void)
{
#if PDOS_OBS44
    return g_q_set && g_q.read != NULL ? NULL : w16q_span((vptr_t)VA_LABEL_COUNT, LABEL_LIST_BYTES);
#else
    return NULL;
#endif
}

static uint16_t label_rd16(const uint8_t *l, uint32_t va)
{
    uint32_t o = va - VA_LABEL_COUNT;
    return l != NULL && o + 2u <= LABEL_LIST_BYTES ? (uint16_t)(l[o] | (l[o + 1u] << 8)) : rd16(va);
}

static uint32_t rd32(uint32_t va)
{
    uint8_t b[4];
    if (q_read(va, b, 4u) < 4u) {
        pmap_g.n_bad_read++;
        return 0u;
    }
    return (uint32_t)b[0] | ((uint32_t)b[1] << 8) | ((uint32_t)b[2] << 16) | ((uint32_t)b[3] << 24);
}

static int16_t arg16(const ObsProbe *p, unsigned i)
{
    return (int16_t)rd16(va_add(p->arg_base, 2u * i));
}

static uint32_t arg32(const ObsProbe *p, unsigned i)
{
    return rd32(va_add(p->arg_base, 2u * i));
}

static void rd_rect(uint32_t va, W16Rect *r)
{
    r->l = (int16_t)rd16(va);
    r->t = (int16_t)rd16(va_add(va, 2u));
    r->r = (int16_t)rd16(va_add(va, 4u));
    r->b = (int16_t)rd16(va_add(va, 6u));
}

static int wrap_x(int x)                    /* WrapMapX 1128:177E: one correction step */
{
    return x < 0 ? x + 80 : (x >= 80 ? x - 80 : x);
}

static int sect(W16Rect *out, const W16Rect *a, const W16Rect *b)   /* a non-empty intersection: 1 */
{
    W16Rect r;
    r.l = a->l > b->l ? a->l : b->l;
    r.t = a->t > b->t ? a->t : b->t;
    r.r = a->r < b->r ? a->r : b->r;
    r.b = a->b < b->b ? a->b : b->b;
    if (r.r <= r.l || r.b <= r.t) {
        memset(out, 0, sizeof *out);
        return 0;
    }
    *out = r;
    return 1;
}

/* ---- the surfaces (9.2) ----------------------------------------------------------------------------- */
static int surface_of(uint8_t kind, uint16_t key)
{
    if (key == 0u) {
        return SF_NONE;
    }
    if (kind == PDOS_SK_WINDOW) {
        return key == rd16(VA_MAP_WINDOW_PORT) ? SF_WN : SF_NONE;
    }
    if (kind != PDOS_SK_BITMAP) {
        return SF_NONE;
    }
    if (key == rd16(VA_MAP_PORT_BITMAP) && q_dc_bitmap(rd16(VA_MAP_PORT_HDC)) == key) {
        return SF_P;
    }
    if (key == rd16(VA_SCRATCH_BITMAP) && q_dc_bitmap(rd16(VA_SCRATCH_HDC)) == key) {
        return SF_S;
    }
    return SF_NONE;
}

static int tag_of(PdosShadow *s)
{
    const void *c = s != NULL ? pdos_shadow_ctx(s) : NULL;
    int i;
    for (i = SF_P; i <= SF_WN; i++) {
        if (c == (const void *)&g_tag[i]) {
            return i;
        }
    }
    return SF_NONE;
}

static W16Surf surf_of(PdosShadow *s, W16Rect *all)
{
    PdosSurf *p = pdos_shadow_surf(s);
    W16Surf w;
    w.px = p->px;
    w.w = p->w;
    w.h = p->h;
    w.stride = p->stride;
    w.mono = 0;
    all->l = 0;
    all->t = 0;
    all->r = (int16_t)(p->w > 32767 ? 32767 : p->w);
    all->b = (int16_t)(p->h > 32767 ? 32767 : p->h);
    return w;
}

/* The part of an event's drawing that reached its surface, in the surface's own coordinates: ObsDraw.changed (the
 * bounding rectangle of the pixels the drawing changed, clipped by the DC: for a window DC its visible region and,
 * inside BeginPaint, the update region) in surface coordinates, the screen's for a window DC (less the client's
 * origin).  0 when nothing changed; the operation's rectangle when a window's origin is unknown. */
static int reached(const ObsDraw *d, int sf, W16Rect *out)
{
    W16Rect c = d->changed;
    if (c.r <= c.l || c.b <= c.t) {
        return 0;
    }
    if (d->screen) {
        int32_t ox = 0;
        int32_t oy = 0;
        if (sf != SF_WN || !q_client_origin(rd16(VA_MAP_WINDOW_PORT), &ox, &oy)) {
            *out = d->rect;
            return 1;
        }
        c.l = (int16_t)(c.l - ox);
        c.t = (int16_t)(c.t - oy);
        c.r = (int16_t)(c.r - ox);
        c.b = (int16_t)(c.b - oy);
    }
    *out = c;
    return 1;
}

static void dirty(PdosShadow *s, int32_t l, int32_t t, int32_t r, int32_t b)
{
    PdosSurf *p = pdos_shadow_surf(s);
    l = l < 0 ? 0 : l;
    t = t < 0 ? 0 : t;
    r = r > p->w ? p->w : r;
    b = b > p->h ? p->h : b;
    if (l < r && t < b) {
        pdos_surf_dirty(p, l, t, r, b);
    }
}

/* ---- the unexplained lines (D5) --------------------------------------------------------------------- */
void pmap_model_set_log(void (*line)(void *ctx, const char *text), void *ctx)
{
    g_log = line;
    g_log_ctx = ctx;
    g_lines = 0u;
}

static void log_event(const char *what, int sf, int op, const W16Rect *r)
{
    char buf[256];
    if (g_log == NULL || g_lines >= LOG_MAX) {
        return;
    }
    g_lines++;
    (void)snprintf(buf, sizeof buf, "unexplained %s virtual_us %llu surface %s op %d rect %d %d %d %d after %s %s",
                   what, (unsigned long long)w16q_now_us(), sf_name[sf], op, r->l, r->t, r->r, r->b,
                   g_last_probe < OBS_NPROBES ? OBS_PROBES[g_last_probe].name : "-",
                   g_last_phase == OBS_EXIT ? "exit" : "enter");
    g_log(g_log_ctx, buf);
}

/* ---- the Windows rule set: replays (9.4) ----------------------------------------------------------- */
static uint8_t color_of(uint32_t rgb, uint16_t hpal)
{
    W16qOp op;
    memset(&op, 0, sizeof op);
    op.op = W16Q_OP_COLOR;
    op.colorref = rgb;
    op.hpal = hpal;
    (void)w16q_draw_on(NULL, &op);
    return (uint8_t)op.result;
}

/* 1 when the brush paints the black of the DC's palette everywhere (an 8 x 8 probe of its pattern) */
static int black_brush(uint16_t hbrush, uint16_t hpal, uint32_t text_rgb, uint32_t bk_rgb)
{
    uint8_t px[64];
    W16Surf w;
    W16qOp op;
    uint8_t black = color_of(0x000000u, hpal);
    int i;
    memset(px, (int)(uint8_t)(black ^ 0xFFu), sizeof px);
    w.px = px;
    w.w = 8;
    w.h = 8;
    w.stride = 8;
    w.mono = 0;
    memset(&op, 0, sizeof op);
    op.op = W16Q_OP_FILLRECT;
    op.rect.r = 8;
    op.rect.b = 8;
    op.hbrush = hbrush;
    op.hpal = hpal;
    op.text_rgb = text_rgb;
    op.bk_rgb = bk_rgb;
    if (w16q_draw_on(&w, &op) < 0) {
        return 0;
    }
    for (i = 0; i < 64; i++) {
        if (px[i] != black) {
            return 0;
        }
    }
    return 1;
}

/* an OBS_DRAW event to a Windows-rule map shadow outside the macros: replayed where w16q_draw_on can; 1 when it
 * is a black fill (explained, 9.4), else 0 (the engine counts it) */
static int win_draw(PdosShadow *s, const ObsDraw *d)
{
    W16Rect all;
    W16Surf w = surf_of(s, &all);
    W16qOp op;
    W16qDc dc;
    W16Rect got;
    uint8_t text[512];
    int have;
    if (!reached(d, tag_of(s), &got) || !sect(&got, &got, &all)) {
        g_d.nothing++;
        return 1;                           /* no pixel of the surface changed */
    }
    if (d->op == OBS_OP_FILLRECT &&
        (got.l > d->rect.l || got.t > d->rect.t || got.r < d->rect.r || got.b < d->rect.b)) {
        g_d.clipped++;
    }
    memset(&dc, 0, sizeof dc);
    have = d->hdc != 0u && q_dc(d->hdc, &dc);
    memset(&op, 0, sizeof op);
    op.clip = got;                          /* the drawing's own pixels, where it reached the surface */
    op.hpal = have ? dc.palette : 0u;
    op.text_rgb = d->text_rgb;
    op.bk_rgb = d->bk_rgb;
    switch (d->op) {
    case OBS_OP_FILLRECT:
    case OBS_OP_FRAMERECT:
        op.op = d->op == OBS_OP_FILLRECT ? W16Q_OP_FILLRECT : W16Q_OP_FRAMERECT;
        op.rect = d->rect;
        op.hbrush = d->hbrush;
        if (w16q_draw_on(&w, &op) < 0) {
            pmap_g.n_bad_read++;
        }
        dirty(s, op.changed.l, op.changed.t, op.changed.r, op.changed.b);
        if (d->op == OBS_OP_FILLRECT && black_brush(d->hbrush, op.hpal, d->text_rgb, d->bk_rgb)) {
            g_d.fills++;
            return 1;                       /* unseen squares, scroll strips, the client's erase (9.4) */
        }
        break;
    case OBS_OP_TEXTOUT:
    case OBS_OP_DRAWTEXT: {
        uint32_t n = d->text_len < sizeof text ? d->text_len : (uint32_t)sizeof text;
        n = d->text_vptr != 0u ? q_read(d->text_vptr, text, n) : 0u;
        op.op = d->op == OBS_OP_TEXTOUT ? W16Q_OP_TEXTOUT : W16Q_OP_DRAWTEXT;
        op.x0 = d->x;
        op.y0 = d->y;
        op.rect = d->rect;
        op.align = d->align;
        op.format = d->format;
        op.hfont = d->hfont;
        op.fg = color_of(d->text_rgb, op.hpal);
        op.bg = color_of(d->bk_rgb, op.hpal);
        op.opaque = (uint8_t)(d->bk_mode == BK_OPAQUE);
        op.text = text;
        op.len = (int)n;
        if (w16q_draw_on(&w, &op) < 0) {
            pmap_g.n_bad_read++;
        }
        dirty(s, op.changed.l, op.changed.t, op.changed.r, op.changed.b);
        break;
    }
    default:
        break;                              /* lines, polygons, pixels: not replayed */
    }
    g_d.replays++;
    log_event("draw", tag_of(s), d->op, &d->rect);
    return 0;
}

/* a SRCCOPY into the map shadow `dst` from the pixels `src` (w x h, stride `ss`; the source origin (d->sx, d->sy)
 * at d->rect's top-left), only inside `got` (reached): through a buffer, so a copy within one surface (a scroll)
 * reads the old pixels */
static void copy_in(PdosShadow *dst, const uint8_t *src, int32_t w, int32_t h, int32_t ss, const ObsDraw *d,
                    const W16Rect *got)
{
    PdosSurf *p = pdos_shadow_surf(dst);
    int32_t dx = (int32_t)d->sx - d->rect.l;  /* source x = destination x + dx */
    int32_t dy = (int32_t)d->sy - d->rect.t;
    int32_t l = d->rect.l > got->l ? d->rect.l : got->l;
    int32_t t = d->rect.t > got->t ? d->rect.t : got->t;
    int32_t r = d->rect.r < got->r ? d->rect.r : got->r;
    int32_t b = d->rect.b < got->b ? d->rect.b : got->b;
    int32_t y;
    uint8_t *tmp;
    l = l < 0 ? 0 : l;
    t = t < 0 ? 0 : t;
    r = r > p->w ? p->w : r;
    b = b > p->h ? p->h : b;
    l = l < -dx ? -dx : l;                  /* inside the source */
    t = t < -dy ? -dy : t;
    r = r > w - dx ? w - dx : r;
    b = b > h - dy ? h - dy : b;
    if (l >= r || t >= b) {
        return;
    }
    /* MODERN-44 (observer agent): source rows and destination rows apart (another surface or bitmap: the common case,
     * each map square's port copy): each row copied straight, the same bytes as through the buffer, without its
     * allocation.  Within one surface (a scroll) or any overlap (or PDOS_OBS44 0): the buffer, as before */
#if PDOS_OBS44
    {
        uintptr_t s0 = (uintptr_t)(src + (size_t)(t + dy) * (size_t)ss + (size_t)(l + dx));
        uintptr_t s1 = (uintptr_t)(src + (size_t)(b - 1 + dy) * (size_t)ss + (size_t)(r + dx));
        uintptr_t d0 = (uintptr_t)(p->px + (size_t)t * (size_t)p->stride + (size_t)l);
        uintptr_t d1 = (uintptr_t)(p->px + (size_t)(b - 1) * (size_t)p->stride + (size_t)r);
        if (s1 <= d0 || d1 <= s0) {
            for (y = t; y < b; y++) {
                memcpy(p->px + (size_t)y * (size_t)p->stride + (size_t)l,
                       src + (size_t)(y + dy) * (size_t)ss + (size_t)(l + dx), (size_t)(r - l));
            }
            dirty(dst, l, t, r, b);
            return;
        }
    }
#endif
    tmp = (uint8_t *)host_alloc((size_t)(r - l) * (size_t)(b - t));
    for (y = t; y < b; y++) {
        memcpy(tmp + (size_t)(y - t) * (size_t)(r - l), src + (size_t)(y + dy) * (size_t)ss + (size_t)(l + dx),
               (size_t)(r - l));
    }
    for (y = t; y < b; y++) {
        memcpy(p->px + (size_t)y * (size_t)p->stride + (size_t)l, tmp + (size_t)(y - t) * (size_t)(r - l),
               (size_t)(r - l));
    }
    host_free(tmp);
    dirty(dst, l, t, r, b);
}

/* a copy into a Windows-rule map shadow from an unshadowed source or with another ROP: the pixels of an 8-bit
 * source bitmap (SRCCOPY) are taken as they are (an oracle's replay; the engine counts it) */
static void win_copy_replay(PdosShadow *dst, const ObsDraw *d, const W16Rect *got)
{
    W16qBitmap b;
    if (d->rop != ROP_SRCCOPY_V || d->src_screen || d->src_hbmp == 0u || !q_bitmap(d->src_hbmp, &b) ||
        b.bpp != 8 || b.bits == NULL) {
        return;
    }
    copy_in(dst, b.bits, b.w, b.h, b.w, d, got);
}

/* ---- extension D6c: the DOS rule set's events (9.4) -------------------------------------------------- */
int pmap_model_black_brush(uint16_t hbrush, uint16_t hpal, uint32_t text_rgb, uint32_t bk_rgb)
{
    return black_brush(hbrush, hpal, text_rgb, bk_rgb);
}

static W16Rect whole_of(const PdosSurf *p)
{
    W16Rect a;
    a.l = 0;
    a.t = 0;
    a.r = (int16_t)(p->w > 32767 ? 32767 : p->w);
    a.b = (int16_t)(p->h > 32767 ? 32767 : p->h);
    return a;
}

/* an OBS_DRAW event to a DOS map shadow outside the macros: a black fill is DOS colour 0 where it reached the surface
 * (1, explained); anything else draws nothing and is unexplained (0: the engine counts it too) */
static int dos_draw(PdosShadow *s, const ObsDraw *d)
{
    PdosSurf *p = pdos_shadow_surf(s);
    W16Rect all = whole_of(p);
    W16Rect got;
    W16Rect fr;
    W16qDc dc;
    int sf = tag_of(s);
    if (!reached(d, sf, &got) || !sect(&got, &got, &all)) {
        g_d.dos_nothing++;
        return 1;                           /* no pixel of the surface changed */
    }
    if (d->op == OBS_OP_FILLRECT) {
        int have;
        memset(&dc, 0, sizeof dc);
        have = d->hdc != 0u && q_dc(d->hdc, &dc);
        if (black_brush(d->hbrush, have ? dc.palette : 0u, d->text_rgb, d->bk_rgb)) {
            if (sect(&fr, &d->rect, &got)) {
                int32_t y;
                for (y = fr.t; y < fr.b; y++) {
                    memset(p->px + (size_t)y * (size_t)p->stride + (size_t)fr.l, 0, (size_t)(fr.r - fr.l));
                }
                dirty(s, fr.l, fr.t, fr.r, fr.b);
            }
            g_d.dos_fills++;
            return 1;                       /* unseen squares, scroll strips, the client's erase: DOS black 0 */
        }
    }
    g_d.dos_unexplained++;
    log_event("dos-draw", sf, d->op, &d->rect);
    return 0;
}

/* a copy into a DOS map shadow: DrawTileImpl's last copy of a frame drawn at its entry; a SRCCOPY between the DOS
 * map shadows where it reached the destination (both at the map resolution); anything else is unexplained */
static int dos_copy(PdosShadow *dst, PdosShadow *src, const ObsDraw *d, int sf)
{
    W16Rect got;
    if (g_tile_dos.on && g_tile_dos.sf == sf && d->rect.l == g_tile_dos.x && d->rect.t == g_tile_dos.y) {
        g_tile_dos.on = 0;                  /* 11A8:135F: drawn at the entry */
        return 1;
    }
    if (!reached(d, sf, &got)) {
        g_d.dos_nothing++;
        return 1;
    }
    if (src != NULL && d->rop == ROP_SRCCOPY_V && tag_of(src) != SF_NONE) {
        PdosSurf *sp = pdos_shadow_surf(src);
        copy_in(dst, sp->px, sp->w, sp->h, sp->stride, d, &got);
        g_d.dos_copies++;
        return 1;
    }
    g_d.dos_unexplained++;                  /* another ROP, or an unshadowed source (B7: never pasted) */
    log_event("dos-copy", sf, d->op, &d->rect);
    return 0;
}
/* ---- end of extension D6c ---- */

/* ---- the hooks (9.4; draft B 7.5) ------------------------------------------------------------------- */
static int h_claim(uint8_t kind, uint16_t key, int32_t dev_w, int32_t dev_h, int rule_set, PdosShadowRes *res,
                   void **sctx, void *ctx)
{
    int sf = surface_of(kind, key);
    (void)rule_set;
    (void)ctx;
    if (sf == SF_NONE) {
        return 0;
    }
    if (dev_w < 1 || dev_h < 1) {
        g_d.unsized++;                      /* a surface of unknown size: 1 x 1 until it is resized */
    }
    res->res = PDOS_RES_MAP;
    res->w = dev_w < 1 ? 1 : dev_w;
    res->h = dev_h < 1 ? 1 : dev_h;
    *sctx = &g_tag[sf];
    return 1;
}

static int h_draw(PdosShadow *s, const ObsDraw *d, void *ctx)
{
    (void)ctx;
    if (tag_of(s) == SF_NONE) {
        return 0;
    }
    if (pdos_shadow_rule_set(s) == PDOS_RS_DOS) {
        return dos_draw(s, d);              /* extension D6c */
    }
    return win_draw(s, d);
}

static int h_copy(PdosShadow *dst, PdosShadow *src, const ObsDraw *d, void *ctx)
{
    int sf = tag_of(dst);
    W16Rect got;
    (void)ctx;
    if (sf == SF_NONE) {
        return 0;                           /* a copy out of a map shadow into another owner's: the engine's */
    }
    if (pdos_shadow_rule_set(dst) == PDOS_RS_DOS) {
        return dos_copy(dst, src, d, sf);   /* extension D6c */
    }
    if (g_tile.on && g_tile.sf == sf && d->rect.l == g_tile.x && d->rect.t == g_tile.y) {
        g_tile.on = 0;                      /* DrawTileImpl's last copy 11A8:135F: drawn at the entry */
        return 1;
    }
    if (!reached(d, sf, &got)) {
        g_d.nothing++;
        return 1;                           /* no pixel of the surface changed */
    }
    if (got.l > d->rect.l || got.t > d->rect.t || got.r < d->rect.r || got.b < d->rect.b) {
        g_d.clipped++;
    }
    if (src != NULL && d->rop == ROP_SRCCOPY_V && tag_of(src) != SF_NONE) {
        /* between map shadows (7.4; both at the map resolution): where the copy reached the surface */
        PdosSurf *sp;
        if (tag_of(src) == SF_P) {
            bevel_fix();                    /* the flush's CopyPortToWindow after the square's bevel */
        }
        sp = pdos_shadow_surf(src);
        copy_in(dst, sp->px, sp->w, sp->h, sp->stride, d, &got);
        g_d.copies++;
        return 1;
    }
    win_copy_replay(dst, d, &got);
    g_d.replays++;
    log_event("copy", sf, d->op, &d->rect);
    return 0;
}

static void h_resize(PdosShadow *s, int32_t dev_w, int32_t dev_h, void *ctx)
{
    (void)s;
    (void)dev_w;
    (void)dev_h;
    (void)ctx;
    g_d.resizes++;                          /* black at the new size (the core repaints it) */
}

static void h_free(PdosShadow *s, void *ctx)
{
    (void)ctx;
    if (pdos_shadow_rule_set(s) == PDOS_RS_WIN && g_tile.on && g_tile.sf == tag_of(s)) {
        g_tile.on = 0;
    }
    /* ---- extension D6c: the DOS frame's copy forgotten; the map element that shows Wn_dos removed first ---- */
    if (pdos_shadow_rule_set(s) == PDOS_RS_DOS) {
        if (g_tile_dos.on && g_tile_dos.sf == tag_of(s)) {
            g_tile_dos.on = 0;
        }
        pmap_dos_surface_freed(pdos_shadow_surf(s));
    }
    /* ---- end of extension D6c ---- */
}

/* ---- the macros (9.3) ------------------------------------------------------------------------------- */
static int map_port_bitmap(uint8_t *kind, uint16_t *key)
{
    uint16_t b = rd16(VA_MAP_PORT_BITMAP);
    if (b == 0u) {
        return 0;
    }
    *kind = PDOS_SK_BITMAP;
    *key = b;
    return 1;
}

/* DrawMapTile(x, y, screenX, screenY): the map port (g_currentGrPort null or &g_mapOffscreenPort, 1110:0502), a map
 * row (1110:04E2), an open map window (1110:04F3), the 1:1 scale */
static int t_map_tile(const ObsProbe *p, uint8_t *kind, uint16_t *key, void *ctx)
{
    int y = arg16(p, 1);
    uint32_t cur = rd32(VA_CURRENT_GR_PORT);
    (void)ctx;
    if (y < 0 || y >= 50 || rd16(VA_MAP_WINDOW_PORT) == 0u || (cur != 0u && cur != VA_MAP_PORT) ||
        rd16(VA_SCALE_NUM) != rd16(VA_SCALE_DEN)) {
        return 0;
    }
    return map_port_bitmap(kind, key);
}

/* DrawUnit(civ, unit): no dialog (MapLogicalPointToPort 1220:0F39 would draw into it), the map port current */
static int t_unit(const ObsProbe *p, uint8_t *kind, uint16_t *key, void *ctx)
{
    uint32_t cur = rd32(VA_CURRENT_GR_PORT);
    (void)p;
    (void)ctx;
    if (rd32(VA_DIALOG_PORT) != 0u || (cur != 0u && cur != VA_MAP_PORT)) {
        return 0;
    }
    return map_port_bitmap(kind, key);
}

/* DrawUnitAt(civ, unit, vx, vy): no dialog and a map point (1220:100B: vy >= 8, vx >= 200) */
static int t_unit_at(const ObsProbe *p, uint8_t *kind, uint16_t *key, void *ctx)
{
    int vx = arg16(p, 2);
    int vy = arg16(p, 3);
    (void)ctx;
    if (rd32(VA_DIALOG_PORT) != 0u || vy < 8 || vx < 200) {
        return 0;
    }
    return map_port_bitmap(kind, key);
}

/* DrawCityLabels(rect): the current graf's DC (g_graf +2, DrawTextInRect 1098:0ED1) draws into the map port */
static int t_labels(const ObsProbe *p, uint8_t *kind, uint16_t *key, void *ctx)
{
    uint32_t graf = rd32(VA_GRAF);
    uint16_t b = rd16(VA_MAP_PORT_BITMAP);
    (void)p;
    (void)ctx;
    if (graf == 0u || b == 0u || q_dc_bitmap(rd16(va_add(graf, 2u))) != b) {
        return 0;
    }
    *kind = PDOS_SK_BITMAP;
    *key = b;
    return 1;
}

/* DrawCityLabels 1208:1F64: every collected label whose box meets `upd`, whole (pmap_check.c labels) */
static void labels(const PmapSrc *s, const W16Surf *w, const W16Rect *all, const W16Rect *upd)
{
    const uint8_t *l = label_list();          /* MODERN-44 */
    int n = (int16_t)label_rd16(l, VA_LABEL_COUNT);
    int i;
    n = n > 32 ? 32 : n;
    for (i = 0; i < n; i++) {
        int x = (int16_t)label_rd16(l, VA_LABEL_X + 2u * (uint32_t)i);
        int y = (int16_t)label_rd16(l, VA_LABEL_Y + 2u * (uint32_t)i);
        int id = (int16_t)label_rd16(l, VA_LABEL_IDS + 2u * (uint32_t)i);
        W16Rect box;
        W16Rect cut;
        box.l = (int16_t)(x - 134);
        box.t = (int16_t)(y + 32);
        box.r = (int16_t)(x + 166);
        box.b = (int16_t)(y + 52);
        if (pmap_rule_sect(&box, upd, &cut)) {     /* 1208:1FC9 */
            char name[33];
            strncpy(name, s->name(s, s->city(s, id)[0x16]), 32);
            name[32] = '\0';
            mw_label(name, x, y, w, all);
        }
    }
}

/* ---- extension D6c: DrawCityLabels by the DOS label rule (14.5) --------------------------------------- */
/* every label of the core's list (g_cityLabelCount 1408:0000, ids, y, x) whose DOS box meets `upd`, whole: the D6c
 * decision (the DOS label's own pixels, not the Windows box, so a square drawn over part of a DOS label redraws it) */
static void labels_dos(const PmapSrc *s, PdosSurf *p, const W16Rect *upd)
{
    W16Rect all = whole_of(p);
    const uint8_t *l = label_list();          /* MODERN-44: one view of the list, not 1 + 3 n reads per square */
    int n = (int16_t)label_rd16(l, VA_LABEL_COUNT);
    int i;
    n = n > 32 ? 32 : n;
    for (i = 0; i < n; i++) {
        int x = (int16_t)label_rd16(l, VA_LABEL_X + 2u * (uint32_t)i);
        int y = (int16_t)label_rd16(l, VA_LABEL_Y + 2u * (uint32_t)i);
        int id = (int16_t)label_rd16(l, VA_LABEL_IDS + 2u * (uint32_t)i);
        W16Rect box;
        W16Rect cut;
        char name[33];
        if (id < 0 || id > 127 || !pmap_dos_label_may_meet(x, y, &all, upd)) {
            continue;                   /* MODERN-37: a label whose box cannot meet upd is not looked at */
        }
        strncpy(name, s->name(s, s->city(s, id)[0x16]), 32);
        name[32] = '\0';
        if (pmap_dos_label_box(name, x, y, &all, &box) && sect(&cut, &box, upd)) {
            pmap_dos_label(name, x, y, p, &all, &all);
        }
    }
    if (n == 32) {
        /* FORUM-63: the cities the core's walk found after its list was full (pmap_names.c), by the same rule and in
         * the same order, so every city of the view has its name */
        uint8_t core[LABEL_LIST_BYTES];
        const PmapName *e;
        int ne = 0;
        if (l != NULL) {
            memcpy(core, l, sizeof core);
        } else {
            uint32_t o;
            for (o = 0u; o + 2u <= LABEL_LIST_BYTES; o += 2u) {
                uint16_t v = rd16(VA_LABEL_COUNT + o);
                core[o] = (uint8_t)(v & 0xFFu);
                core[o + 1u] = (uint8_t)(v >> 8);
            }
        }
        e = pmap_names_cur(core, &ne);
        for (i = 0; i < ne; i++) {
            W16Rect box;
            W16Rect cut;
            char name[33];
            if (!pmap_dos_label_may_meet(e[i].x, e[i].y, &all, upd)) {
                continue;
            }
            strncpy(name, s->name(s, s->city(s, e[i].ci)[0x16]), 32);
            name[32] = '\0';
            if (pmap_dos_label_box(name, e[i].x, e[i].y, &all, &box) && sect(&cut, &box, upd)) {
                pmap_dos_label(name, e[i].x, e[i].y, p, &all, &all);
            }
        }
    }
}

/* DrawMapTile by the DOS rules: the square, then the flush's labels (1110:0CF1) */
static void map_tile_dos_surf(PdosSurf *p, int x, int y, int32_t sx, int32_t sy)
{
    W16Rect all = whole_of(p);
    const PmapSrc *s = q_src();
    pmap_dos_square(s, x, y, p, sx, sy, &all);
    if (rd16(VA_AUTO_FLUSH) != 0u) {
        W16Rect rc;
        W16Rect cr = {0, 0, 0, 0};
        uint32_t base = 0u;
        uint32_t size = 0u;
        uint16_t hd = rd16(VA_WINDOW_DATA);
        rc.l = (int16_t)sx;
        rc.t = (int16_t)sy;
        rc.r = (int16_t)(sx + 32);
        rc.b = (int16_t)(sy + 32);
        if (hd != 0u && q_block(hd, &base, &size) && size >= 12u) {
            rd_rect(va_add(base, 4u), &cr);
        }
        (void)pmap_rule_sect(&rc, &cr, &rc);      /* the flush's SectRect (1110:0CF1) */
        labels_dos(s, p, &rc);
    }
}

static void map_tile_dos(PdosShadow *dst, int x, int y, int32_t sx, int32_t sy)
{
    map_tile_dos_surf(pdos_shadow_surf(dst), x, y, sx, sy);   /* extension DBL: the surface's part shared */
    g_d.dos_squares++;
}
/* ---- end of extension D6c ---- */

/* GetColorIndexRGB 1098:01B0 returns its uninitialised local for index 10 (claude/src seg019, ORIGINAL BUG), so the
 * pen of a city square's dark bevel (DrawMapTile 1110:0985, CreatePen of GetColorIndexRGB(g_civDarkColor[owner]))
 * has no defined colour when that civ's dark colour is 10.  The model draws the square by M's rules and marks the
 * pixels in that colour: the square drawn twice into a scratch cell with two values for it, the pixels that differ.
 * They are taken from the core's own map port (bevel_fix) before the square's first copy out of P and at the
 * bracket's end: the one value the original leaves undefined. */
static void bevel_prepare(const PmapSrc *s, int x, int y, int32_t sx, int32_t sy)
{
    static uint8_t ca[32 * 32];
    static uint8_t cb[32 * 32];
    W16Surf a;
    W16Surf b;
    W16Rect cell = {0, 0, 32, 32};
    uint8_t keep = pmap_res.phys[10];
    int ci = mw_city_at(s, x, y);
    int owner;
    int i;
    int n = 0;
    g_bevel.on = 0;
    if (ci < 0) {
        return;
    }
    owner = (int8_t)s->city(s, ci)[0x0B];
    if (owner < 0 || owner > 7 || pmap_res.dark[owner] != 10u) {
        return;
    }
    memset(ca, 0, sizeof ca);
    memset(cb, 0, sizeof cb);
    a.px = ca;
    a.w = 32;
    a.h = 32;
    a.stride = 32;
    a.mono = 0;
    b = a;
    b.px = cb;
    pmap_res.phys[10] = 0x00u;
    mw_square_clip(s, x, y, &a, 0, 0, &cell, MW_PART_TILE);
    pmap_res.phys[10] = 0xFFu;
    mw_square_clip(s, x, y, &b, 0, 0, &cell, MW_PART_TILE);
    pmap_res.phys[10] = keep;
    for (i = 0; i < 32 * 32; i++) {
        g_bevel.mask[i] = (uint8_t)(ca[i] != cb[i]);
        n += g_bevel.mask[i];
    }
    if (n > 0) {
        g_bevel.on = 1;
        g_bevel.sx = sx;
        g_bevel.sy = sy;
    }
}

/* the marked pixels from the core's map port bitmap into P's Windows-rule shadow */
static void bevel_fix(void)
{
    W16qBitmap b;
    PdosShadow *ps;
    PdosSurf *d;
    uint16_t h = rd16(VA_MAP_PORT_BITMAP);
    int r;
    int k;
    if (!g_bevel.on) {
        return;
    }
    g_bevel.on = 0;
    ps = h != 0u ? pdos_shadow_find(PDOS_SK_BITMAP, h, PDOS_RS_WIN) : NULL;
    if (ps == NULL || tag_of(ps) != SF_P || !q_bitmap(h, &b) || b.bpp != 8 || b.bits == NULL) {
        return;
    }
    d = pdos_shadow_surf(ps);
    for (r = 0; r < 32; r++) {
        int32_t yy = g_bevel.sy + r;
        for (k = 0; k < 32; k++) {
            int32_t xx = g_bevel.sx + k;
            if (g_bevel.mask[r * 32 + k] && xx >= 0 && yy >= 0 && xx < d->w && yy < d->h && xx < b.w && yy < b.h) {
                d->px[(size_t)yy * (size_t)d->stride + (size_t)xx] = b.bits[(size_t)yy * (size_t)b.w + (size_t)xx];
            }
        }
    }
    dirty(ps, g_bevel.sx, g_bevel.sy, g_bevel.sx + 32, g_bevel.sy + 32);
    g_d.bevels++;
}

static void l_map_tile(const ObsProbe *p, PdosShadow *dst, int rule_set, const PdosBracket *b, void *ctx)
{
    (void)p;
    (void)dst;
    (void)b;
    (void)ctx;
    if (rule_set == PDOS_RS_WIN) {
        bevel_fix();
    }
}

static void e_map_tile(const ObsProbe *p, PdosShadow *dst, int rule_set, void *ctx)
{
    int x = arg16(p, 0);
    int y = arg16(p, 1);
    int32_t sx = arg16(p, 2);
    int32_t sy = arg16(p, 3);
    W16Rect all;
    W16Surf w;
    const PmapSrc *s;
    (void)ctx;
    if (dst != NULL && rule_set == PDOS_RS_DOS) {
        map_tile_dos(dst, x, y, sx, sy);    /* extension D6c: the DOS rule set's square */
        return;
    }
    if (dst == NULL || rule_set != PDOS_RS_WIN) {
        return;
    }
    w = surf_of(dst, &all);
    (void)q_res();
    s = q_src();
    mw_square_clip(s, x, y, &w, sx, sy, &all, MW_PART_TILE);
    bevel_prepare(s, x, y, sx, sy);
    dirty(dst, sx, sy, sx + 32, sy + 32);
    g_d.squares++;
    if (rd16(VA_AUTO_FLUSH) != 0u) {
        /* 1110:0CF1  the flush: the labels over the square's part of the client, then the copy to the window
         * (an engine copy P -> Wn of the bracket's own drawing) */
        W16Rect rc;
        W16Rect cr = {0, 0, 0, 0};
        uint32_t base = 0u;
        uint32_t size = 0u;
        uint16_t hd = rd16(VA_WINDOW_DATA);
        rc.l = (int16_t)sx;
        rc.t = (int16_t)sy;
        rc.r = (int16_t)(sx + 32);
        rc.b = (int16_t)(sy + 32);
        if (hd != 0u && q_block(hd, &base, &size) && size >= 12u) {
            rd_rect(va_add(base, 4u), &cr);
        }
        (void)pmap_rule_sect(&rc, &cr, &rc);      /* the flush's SectRect (1110:0CF1) */
        labels(s, &w, &all, &rc);
    }
}

/* the unit's square in the map window (DrawUnit 1110:0DEB), 0 when IsRectOnMapScreen 1208:2061 says it is off */
static int unit_square(const PmapSrc *s, int civ, int unit, int32_t *ox, int32_t *oy)
{
    const uint8_t *r = s->unit(s, civ, unit);
    W16Rect rc;
    W16Rect b;
    W16Rect cut;
    int16_t px = (int16_t)((wrap_x((int)r[1] - (int16_t)rd16(VA_VIEW_LEFT)) << 5) - (int16_t)rd16(VA_SCROLL_X));
    int16_t py = (int16_t)((((int)r[2] - (int16_t)rd16(VA_VIEW_TOP)) << 5) - (int16_t)rd16(VA_SCROLL_Y));
    rc.l = px;
    rc.t = py;
    rc.r = (int16_t)(px + 32);
    rc.b = (int16_t)(py + 32);
    rd_rect(VA_CLIENT_BOUNDS, &b);
    *ox = px;
    *oy = py;
    return pmap_rule_sect(&rc, &b, &cut);        /* IsRectOnMapScreen 1208:2061 */
}

static void e_unit(const ObsProbe *p, PdosShadow *dst, int rule_set, void *ctx)
{
    int civ = arg16(p, 0);
    int unit = arg16(p, 1);
    int32_t ox = 0;
    int32_t oy = 0;
    W16Rect all;
    W16Surf w;
    const PmapSrc *s;
    (void)ctx;
    if (dst == NULL || civ < 0 || civ > 7 || unit < 0 || unit > 127) {
        return;
    }
    if (rule_set == PDOS_RS_DOS) {
        /* ---- extension D6c: R:1AEA:0E29 at the core's position ---- */
        PdosSurf *dp = pdos_shadow_surf(dst);
        W16Rect pall = whole_of(dp);
        s = q_src();
        if (unit_square(s, civ, unit, &ox, &oy)) {
            pmap_dos_unit(s, civ, unit, dp, ox, oy, &pall, MW_UNIT_STACK);
            g_d.dos_units++;
        }
        return;
    }
    if (rule_set != PDOS_RS_WIN) {
        return;
    }
    w = surf_of(dst, &all);
    (void)q_res();
    s = q_src();
    if (!unit_square(s, civ, unit, &ox, &oy)) {
        return;                             /* 1110:0E58 */
    }
    mw_unit(s, civ, unit, &w, ox, oy, &all, MW_UNIT_STACK);
    dirty(dst, ox, oy, ox + 66, oy + 66);
    g_d.units++;
}

static void e_unit_at(const ObsProbe *p, PdosShadow *dst, int rule_set, void *ctx)
{
    int civ = arg16(p, 0);
    int unit = arg16(p, 1);
    int vx = arg16(p, 2);
    int vy = arg16(p, 3);
    int32_t ox;
    int32_t oy;
    W16Rect all;
    W16Surf w;
    const PmapSrc *s;
    (void)ctx;
    if (dst == NULL || (rule_set != PDOS_RS_WIN && rule_set != PDOS_RS_DOS) || civ < 0 || civ > 7 || unit < 0 ||
        unit > 127) {
        return;
    }
    /* MapLogicalPointToPort 1220:101E: the map window's pixels */
    ox = (int16_t)((vx - 200) * 2 - (int16_t)rd16(VA_SCROLL_X));
    oy = (int16_t)((vy - 8) * 2 - (int16_t)rd16(VA_SCROLL_Y));
    if (rule_set == PDOS_RS_DOS) {
        /* ---- extension D6c: R:1AEA:0FB3 (the shape and its marks) at that position ---- */
        PdosSurf *dp = pdos_shadow_surf(dst);
        W16Rect pall = whole_of(dp);
        pmap_dos_unit(q_src(), civ, unit, dp, ox, oy, &pall, MW_UNIT_AT);
        g_d.dos_units++;
        return;
    }
    w = surf_of(dst, &all);
    (void)q_res();
    s = q_src();
    mw_unit(s, civ, unit, &w, ox, oy, &all, MW_UNIT_AT);
    dirty(dst, ox, oy, ox + 66, oy + 66);
    g_d.units++;
}

static void e_labels(const ObsProbe *p, PdosShadow *dst, int rule_set, void *ctx)
{
    W16Rect upd;
    W16Rect all;
    W16Surf w;
    (void)ctx;
    if (dst != NULL && rule_set == PDOS_RS_DOS) {
        rd_rect(arg32(p, 0), &upd);         /* extension D6c: the core's list by the DOS label rule */
        labels_dos(q_src(), pdos_shadow_surf(dst), &upd);
        g_d.dos_label_calls++;
        return;
    }
    if (dst == NULL || rule_set != PDOS_RS_WIN) {
        return;
    }
    rd_rect(arg32(p, 0), &upd);
    w = surf_of(dst, &all);
    (void)q_res();
    labels(q_src(), &w, &all, &upd);
    dirty(dst, 0, 0, all.r, all.b);
    g_d.label_calls++;
}

/* ---- extension DBL: the DOS blink's two pictures of the unit's square (pmap_int.h) ---------------------------- */
static void blink_cut(const PdosSurf *sc, int32_t sx, int32_t sy, uint8_t *out)
{
    int32_t j;
    int32_t i;
    for (j = 0; j < PMAP_BLINK_SQ; j++) {
        for (i = 0; i < PMAP_BLINK_SQ; i++) {
            int32_t xx = sx + i;
            int32_t yy = sy + j;
            out[j * PMAP_BLINK_SQ + i] = xx >= 0 && yy >= 0 && xx < sc->w && yy < sc->h
                                             ? sc->px[(size_t)yy * (size_t)sc->stride + (size_t)xx]
                                             : PMAP_DOS_BLACK;
        }
    }
}

int pmap_model_blink_pics(int civ, int unit, PmapBlinkPics *o)
{
    uint16_t bmp = rd16(VA_MAP_PORT_BITMAP);
    PdosShadow *ps = bmp != 0u ? pdos_shadow_find(PDOS_SK_BITMAP, bmp, PDOS_RS_DOS) : NULL;
    const PmapSrc *s;
    const uint8_t *r;
    PdosSurf *p;
    PdosSurf sc;
    W16Rect all;
    W16Rect cr = {0, 0, 0, 0};
    uint32_t base = 0u;
    uint32_t size = 0u;
    uint16_t hd;
    int x;
    int y;
    int32_t ox = 0;
    int32_t oy = 0;
    int32_t j;
    memset(o, 0, sizeof *o);
    if (ps == NULL || civ < 0 || civ > 7 || unit < 0 || unit > 127 || rd16(VA_MAP_WINDOW_PORT) == 0u) {
        return 0;                           /* no P_dos; DrawMapTile 1110:04F3: no map window */
    }
    if (rd16(VA_AUTO_FLUSH) == 0u) {
        return 0;                           /* 1110:0CF6, 11E8:07FE: neither the hide nor the show reaches the client */
    }
    if (rd16(VA_SCALE_NUM) != rd16(VA_SCALE_DEN) || rd32(VA_DIALOG_PORT) != 0u) {
        return 0;                           /* the model draws neither (t_map_tile, t_unit): the core's drawing stays */
    }
    p = pdos_shadow_surf(ps);
    s = q_src();
    r = s->unit(s, civ, unit);
    x = r[1];
    y = r[2];
    if (p->w < 1 || p->h < 1 || y >= 50) {
        return 0;                           /* DrawMapTile 1110:04E2: a row outside the map draws nothing */
    }
    /* RestoreBlockXY 1110:045D, 0480 (16-bit): the square in the map port; DrawUnit's square is the same */
    o->sx = (int16_t)((wrap_x(x - (int16_t)rd16(VA_VIEW_LEFT)) << 5) - (int16_t)rd16(VA_SCROLL_X));
    o->sy = (int16_t)(((y - (int16_t)rd16(VA_VIEW_TOP)) << 5) - (int16_t)rd16(VA_SCROLL_Y));
    /* the flush's rectangle (1110:0CF1): the square within the map window data's client bounds */
    o->fl.l = (int16_t)o->sx;
    o->fl.t = (int16_t)o->sy;
    o->fl.r = (int16_t)(o->sx + PMAP_BLINK_SQ);
    o->fl.b = (int16_t)(o->sy + PMAP_BLINK_SQ);
    hd = rd16(VA_WINDOW_DATA);
    if (hd != 0u && q_block(hd, &base, &size) && size >= 12u) {
        rd_rect(va_add(base, 4u), &cr);
        (void)pmap_rule_sect(&o->fl, &cr, &o->fl);
    }
    /* a scratch of P_dos's size (the labels' clamp reads the surface's edges) holding P_dos's square and a margin:
     * RestoreBlockXY's DrawMapTile over it as the model draws it at the core's hide, then DrawUnit as at its show */
    pdos_surf_init(&sc, p->w, p->h, 0);
    for (j = o->sy - 2; j < o->sy + PMAP_BLINK_SQ + 2; j++) {
        int32_t l = o->sx - 2 < 0 ? 0 : o->sx - 2;
        int32_t rr = o->sx + PMAP_BLINK_SQ + 2 > p->w ? p->w : o->sx + PMAP_BLINK_SQ + 2;
        if (j >= 0 && j < p->h && l < rr) {
            memcpy(sc.px + (size_t)j * (size_t)sc.stride + (size_t)l, p->px + (size_t)j * (size_t)p->stride + (size_t)l,
                   (size_t)(rr - l));
        }
    }
    map_tile_dos_surf(&sc, x, y, o->sx, o->sy);
    blink_cut(&sc, o->sx, o->sy, o->a);
    all = whole_of(&sc);
    if (unit_square(s, civ, unit, &ox, &oy)) {  /* IsRectOnMapScreen 1208:2061 (DrawUnit 1110:0E58) */
        pmap_dos_unit(s, civ, unit, &sc, ox, oy, &all, MW_UNIT_STACK);
    }
    blink_cut(&sc, o->sx, o->sy, o->b);
    pdos_surf_free(&sc);
    o->ok = 1;
    return 1;
}
/* ---- end of extension DBL ---- */

static const PdosMacro g_macros[6] = {
    {OBS_P_DrawMapTile, 0u, PDOS_MAC_DROP, RS_BOTH, t_map_tile, e_map_tile, l_map_tile, NULL},
    {OBS_P_DrawUnit, 0u, PDOS_MAC_DROP, RS_BOTH, t_unit, e_unit, NULL, NULL},
    {OBS_P_DrawUnitAt, 0u, PDOS_MAC_DROP, RS_BOTH, t_unit_at, e_unit_at, NULL, NULL},
    {OBS_P_DrawCityLabels, 0u, PDOS_MAC_DROP, RS_BOTH, t_labels, e_labels, NULL, NULL},
    {OBS_P_AnimateUnitMove, 0u, PDOS_MAC_CONTEXT, RS_BOTH, NULL, NULL, NULL, NULL},
    {OBS_P_ResolveCombat, 0u, PDOS_MAC_CONTEXT, RS_BOTH, NULL, NULL, NULL, NULL},
};

static void model_hooks(PdosShadowHooks *h, int win)
{
    memset(h, 0, sizeof *h);
    h->rule_sets = (uint8_t)(PDOS_RSBIT(PDOS_RS_DOS) | (win ? PDOS_RSBIT(PDOS_RS_WIN) : 0u));
    h->claim = h_claim;
    h->on_draw = h_draw;
    h->on_copy = h_copy;
    h->on_resize = h_resize;
    h->on_free = h_free;
}

/* MODERN-52: the visible map drawn by the bound instance's driver into the map port's DOS shadow (its squares as
 * DrawMapTile's, the top unit of each square without a city as DrawUnit's, the labels as DrawCityLabels'), then the
 * port copied into the map window's (CopyPortToWindow).  The core's own drawing replaces any of it as it comes. */
static void dos_redraw(void)
{
    uint16_t hwnd = rd16(VA_MAP_WINDOW_PORT);
    uint16_t bmp = rd16(VA_MAP_PORT_BITMAP);
    PdosShadow *ps;
    PdosShadow *ws;
    PdosSurf *p;
    const PmapSrc *s;
    W16Rect all;
    int32_t left, top, scx, scy, r, c;
    if (hwnd == 0u || bmp == 0u || rd16(VA_SCALE_NUM) != rd16(VA_SCALE_DEN)) {
        return;
    }
    ps = pdos_shadow_get(PDOS_SK_BITMAP, bmp, PDOS_RS_DOS, 0);
    ws = pdos_shadow_get(PDOS_SK_WINDOW, hwnd, PDOS_RS_DOS, 0);
    if (ps == NULL || tag_of(ps) != SF_P) {
        return;
    }
    (void)q_res();
    s = q_src();
    p = pdos_shadow_surf(ps);
    all = whole_of(p);
    left = (int16_t)rd16(VA_VIEW_LEFT);
    top = (int16_t)rd16(VA_VIEW_TOP);
    scx = (int16_t)rd16(VA_SCROLL_X);
    scy = (int16_t)rd16(VA_SCROLL_Y);
    for (r = 0; r * 32 - scy < p->h && r < 64; r++) {
        for (c = 0; c * 32 - scx < p->w && c < 80; c++) {
            int x = wrap_x(left + c);
            int y = top + r;
            int civ = 0;
            int u;
            if (y < 0 || y >= 50 || x < 0 || x >= 80) {
                continue;
            }
            pmap_dos_square(s, x, y, p, c * 32 - scx, r * 32 - scy, &all);
            if (mw_city_at(s, x, y) < 0 && (u = mw_top_unit(s, x, y, &civ)) >= 0) {
                pmap_dos_unit(s, civ, u, p, c * 32 - scx, r * 32 - scy, &all, MW_UNIT_STACK);
            }
        }
    }
    labels_dos(s, p, &all);
    dirty(ps, 0, 0, p->w, p->h);
    if (ws != NULL && tag_of(ws) == SF_WN) {
        PdosSurf *w = pdos_shadow_surf(ws);
        int32_t n = w->w < p->w ? w->w : p->w;
        int32_t y;
        for (y = 0; y < w->h && y < p->h && n > 0; y++) {
            memcpy(w->px + (size_t)y * (size_t)w->stride, p->px + (size_t)y * (size_t)p->stride, (size_t)n);
        }
        dirty(ws, 0, 0, w->w, w->h);
    }
}

void pmap_model_move(int i)
{
    PdosShadowHooks h;
    if (i == pdosx_map_index()) {
        return;
    }
    pmap_dos_unbind();                      /* in the bound instance, before its shadows go */
    pdos_shadow_unhook("pmap");
    pdosx_bind_map(i);
    model_hooks(&h, g_win);
    (void)pdos_shadow_macros("pmap", g_macros, (int)(sizeof g_macros / sizeof g_macros[0]));
    (void)pdos_shadow_hooks("pmap", &h, NULL);
    pmap_dos_rebind();
    dos_redraw();
}

int pmap_model_register(int win)
{
    PdosShadowHooks h;
    int rc = 0;
    model_hooks(&h, win);
    if (!win) {
        memset(&g_d, 0, sizeof g_d);        /* a run's model counters (pmap_reset) */
        memset(&g_tile, 0, sizeof g_tile);
        memset(&g_bevel, 0, sizeof g_bevel);
        memset(&g_tile_dos, 0, sizeof g_tile_dos);   /* extension D6c */
        pmap_dos_reset();
        g_last_probe = 0xFFFFu;
        if (pdos_shadow_macros("pmap", g_macros, (int)(sizeof g_macros / sizeof g_macros[0])) != 0) {
            rc = -1;
        }
    }
    if (pdos_shadow_hooks("pmap", &h, NULL) != 0) {
        rc = -1;
    }
    g_win = win;
    return rc;
}

/* ---- DrawTile 11A8:0CB1 (an entry-only probe) ------------------------------------------------------- */
static void tile_entry(const ObsProbe *p)
{
    uint16_t h = (uint16_t)arg16(p, 0);
    uint32_t port = arg32(p, 1);
    int32_t x = arg16(p, 3);
    int32_t y = arg16(p, 4);
    uint8_t tc = (uint8_t)arg16(p, 5);
    int sf = port == VA_MAP_PORT ? SF_P : (port == VA_SCRATCH_PORT ? SF_S : SF_NONE);
    uint16_t key;
    PdosShadow *s;
    PdosSurf *d;
    uint32_t base = 0u;
    uint32_t size = 0u;
    int32_t w;
    int32_t ht;
    int32_t r;
    int32_t k;
    int opaque;
    g_tile.on = 0;
    if (sf == SF_NONE || h == 0u) {
        return;                             /* another port; a null tile draws nothing (11A8:0CC3) */
    }
    key = rd16(sf == SF_P ? VA_MAP_PORT_BITMAP : VA_SCRATCH_BITMAP);
    if (key == 0u || (pdos_shadow_dropping(PDOS_SK_BITMAP, key) & PDOS_RSBIT(PDOS_RS_WIN)) != 0u) {
        return;                             /* a macro draws the square, the unit or the label */
    }
    s = pdos_shadow_get(PDOS_SK_BITMAP, key, PDOS_RS_WIN, 0);
    if (s == NULL || tag_of(s) != sf) {
        return;
    }
    if (rd16(VA_SCALE_NUM) != rd16(VA_SCALE_DEN)) {
        g_d.scaled++;                       /* the scaled branch is not reimplemented: its copy is unexplained */
        return;
    }
    if (!q_block(h, &base, &size) || size < 4u) {
        pmap_g.n_bad_read++;
        return;
    }
    if (size > g_shape_cap) {
        uint8_t *n = (uint8_t *)host_alloc(size);
        if (g_shape != NULL) {
            host_free(g_shape);
        }
        g_shape = n;
        g_shape_cap = size;
    }
    if (q_read(base, g_shape, size) < size) {
        pmap_g.n_bad_read++;
        return;
    }
    w = (int16_t)(uint16_t)(g_shape[0] | (g_shape[1] << 8));
    ht = (int16_t)(uint16_t)(g_shape[2] | (g_shape[3] << 8));
    if (w < 0 || ht < 0 || (uint32_t)w * (uint32_t)ht + 4u > size) {
        pmap_g.n_bad_read++;                /* not a TileBlock */
        return;
    }
    /* DrawTile 11A8:0CC9: a transparent draw on a 16-colour display uses 0x1A; DrawTileImpl 11A8:0F80 and
     * CompositeTileToBuffer 11A8:1453: 0 is the top-left pixel; 11A8:1462: 0xFF copies every pixel only when the
     * width is even (no row padding), else 0xFF pixels are skipped like any transparent colour */
    if (tc != 0xFFu && rd16(VA_IS16) == 1u) {
        tc = 0x1Au;
    }
    if (tc == 0u && w > 0 && ht > 0) {
        tc = g_shape[4];
    }
    opaque = tc == 0xFFu && (w % 2) == 0;
    d = pdos_shadow_surf(s);
    for (r = 0; r < ht; r++) {
        int32_t yy = y + r;
        if (yy < 0 || yy >= d->h) {
            continue;
        }
        for (k = 0; k < w; k++) {
            int32_t xx = x + k;
            uint8_t v = g_shape[4 + (size_t)r * (size_t)w + (size_t)k];
            if (xx >= 0 && xx < d->w && (opaque || v != tc)) {
                d->px[(size_t)yy * (size_t)d->stride + (size_t)xx] = v;
            }
        }
    }
    dirty(s, x, y, x + w, y + ht);
    g_tile.on = 1;
    g_tile.sf = sf;
    g_tile.x = x;
    g_tile.y = y;
    if (pdos_shadow_context(OBS_P_AnimateUnitMove) != NULL || pdos_shadow_context(OBS_P_ResolveCombat) != NULL) {
        g_d.tiles++;                        /* the move and combat frames (9.3) */
    } else {
        W16Rect rc;
        rc.l = (int16_t)x;
        rc.t = (int16_t)y;
        rc.r = (int16_t)(x + w);
        rc.b = (int16_t)(y + ht);
        g_d.tiles_outside++;
        g_d.unexplained++;
        log_event("tile", sf, 0, &rc);
    }
}

/* ---- extension D6c: DrawTile by the DOS rule set (9.3 "Shape identity", 14.6) ------------------------------ */
static void tile_entry_dos(const ObsProbe *p)
{
    uint16_t h = (uint16_t)arg16(p, 0);
    uint32_t port = arg32(p, 1);
    int32_t x = arg16(p, 3);
    int32_t y = arg16(p, 4);
    int sf = port == VA_MAP_PORT ? SF_P : (port == VA_SCRATCH_PORT ? SF_S : SF_NONE);
    const ObsProbe *ctx;
    uint8_t tab[640];
    uint16_t key;
    PdosShadow *s;
    PdosSurf *d;
    W16Rect all;
    int idx = -1;
    int i;
    g_tile_dos.on = 0;
    if (sf == SF_NONE || h == 0u) {
        return;                             /* another port; a null tile draws nothing (11A8:0CC3) */
    }
    key = rd16(sf == SF_P ? VA_MAP_PORT_BITMAP : VA_SCRATCH_BITMAP);
    if (key == 0u || (pdos_shadow_dropping(PDOS_SK_BITMAP, key) & PDOS_RSBIT(PDOS_RS_DOS)) != 0u) {
        return;                             /* a macro draws the square, the unit or the label */
    }
    s = pdos_shadow_get(PDOS_SK_BITMAP, key, PDOS_RS_DOS, 0);
    if (s == NULL || tag_of(s) != sf) {
        return;
    }
    if (rd16(VA_SCALE_NUM) != rd16(VA_SCALE_DEN)) {
        g_d.dos_scaled++;                   /* not drawn: its copy is unexplained */
        return;
    }
    /* the handle's index in g_mapSprites (1420:9350, 320 handles), read at each frame (a loaded game cuts new
     * handles; the D6c deviation from "read once per run") */
    if (q_read(VA_MAP_SPRITES, tab, (uint32_t)sizeof tab) == (uint32_t)sizeof tab) {
        for (i = 0; i < 320 && idx < 0; i++) {
            if ((uint16_t)(tab[2 * i] | (tab[2 * i + 1] << 8)) == h) {
                idx = i;
            }
        }
    }
    ctx = pdos_shadow_context(OBS_P_AnimateUnitMove);
    if (ctx == NULL) {
        ctx = pdos_shadow_context(OBS_P_ResolveCombat);
    }
    if (idx < 0 && ctx != NULL) {
        /* a temporary shape (a grey copy): the context's unit, AnimateUnitMove(civ, unit, dir) or ResolveCombat's
         * attacker (attackerCiv, attackerUnit, ...): D4CE[64 + 32 civ + type] */
        int civ = arg16(ctx, 0);
        int unit = arg16(ctx, 1);
        if (civ >= 0 && civ <= 7 && unit >= 0 && unit <= 127) {
            int type = (int8_t)q_src()->unit(q_src(), civ, unit)[3];
            if (type >= 0 && type < 28) {
                idx = 64 + 32 * civ + type;
                g_d.dos_tile_ctx++;
            }
        }
    }
    d = pdos_shadow_surf(s);
    all = whole_of(d);
    if (idx >= 0) {
        pmap_dos_sprite(idx, d, x, y, &all);
    } else {
        g_d.dos_tile_unknown++;
    }
    g_tile_dos.on = 1;
    g_tile_dos.sf = sf;
    g_tile_dos.x = x;
    g_tile_dos.y = y;
    if (ctx != NULL) {
        g_d.dos_tiles++;                    /* the move and combat frames (14.6) */
    } else {
        W16Rect rc;
        rc.l = (int16_t)x;
        rc.t = (int16_t)y;
        rc.r = (int16_t)(x + 32);
        rc.b = (int16_t)(y + 32);
        g_d.dos_tiles_outside++;
        g_d.dos_unexplained++;
        log_event("dos-tile", sf, 0, &rc);
    }
}
/* ---- end of extension D6c ---- */

void pmap_model_probe(const ObsProbe *p)
{
    if (g_win && p->id == OBS_P_DrawTile && p->phase == OBS_ENTER) {
        tile_entry(p);
    }
    if (p->id == OBS_P_DrawTile && p->phase == OBS_ENTER) {
        tile_entry_dos(p);                  /* extension D6c */
    }
    if (p->id == OBS_P_CollectVisibleCityLabels && p->phase == OBS_ENTER) {
        /* FORUM-63: the core's walk without its 32-label cap (pmap_names.c), from the state the core reads now */
        pmap_names_collect(q_src(), arg16(p, 0), arg16(p, 1), arg16(p, 2), arg16(p, 3), (int16_t)rd16(VA_SCROLL_X),
                           (int16_t)rd16(VA_SCROLL_Y));
    }
    g_last_probe = p->id;
    g_last_phase = p->phase;
}

/* raw bits into a map bitmap with a Windows-rule shadow outside the macros (the engine counted it): the bitmap's
 * pixels are taken as they are */
void pmap_model_event(const ObsEvent *e)
{
    PdosShadow *s;
    W16qBitmap b;
    PdosSurf *d;
    int32_t y;
    /* ---- extension D6c: raw bits into a DOS map shadow outside the macros: unexplained, never pasted (B7) ---- */
    if (e->type == OBS_BITMAP && e->u.bmp.op == OBS_BMP_BITS) {
        PdosShadow *sd = pdos_shadow_find(PDOS_SK_BITMAP, e->u.bmp.hbmp, PDOS_RS_DOS);
        if (sd != NULL && tag_of(sd) != SF_NONE &&
            (pdos_shadow_dropping(PDOS_SK_BITMAP, e->u.bmp.hbmp) & PDOS_RSBIT(PDOS_RS_DOS)) == 0u) {
            W16Rect rc;
            rc.l = e->u.bmp.r.l;
            rc.t = e->u.bmp.r.t;
            rc.r = e->u.bmp.r.r;
            rc.b = e->u.bmp.r.b;
            g_d.dos_bits++;
            g_d.dos_unexplained++;
            log_event("dos-bits", tag_of(sd), 0, &rc);
        }
    }
    /* ---- end of extension D6c ---- */
    if (!g_win || e->type != OBS_BITMAP || e->u.bmp.op != OBS_BMP_BITS) {
        return;
    }
    s = pdos_shadow_find(PDOS_SK_BITMAP, e->u.bmp.hbmp, PDOS_RS_WIN);
    if (s == NULL || tag_of(s) == SF_NONE ||
        (pdos_shadow_dropping(PDOS_SK_BITMAP, e->u.bmp.hbmp) & PDOS_RSBIT(PDOS_RS_WIN)) != 0u) {
        return;
    }
    d = pdos_shadow_surf(s);
    if (q_bitmap(e->u.bmp.hbmp, &b) && b.bpp == 8 && b.bits != NULL) {
        for (y = 0; y < b.h && y < d->h; y++) {
            memcpy(d->px + (size_t)y * (size_t)d->stride, b.bits + (size_t)y * (size_t)b.w,
                   (size_t)(b.w < d->w ? b.w : d->w));
        }
        dirty(s, 0, 0, d->w, d->h);
    }
    g_d.bits++;
    {
        W16Rect rc;
        rc.l = e->u.bmp.r.l;
        rc.t = e->u.bmp.r.t;
        rc.r = e->u.bmp.r.r;
        rc.b = e->u.bmp.r.b;
        log_event("bits", tag_of(s), 0, &rc);
    }
}

const PmapModelDiag *pmap_model_diag(void)
{
    return &g_d;
}

#else /* CIV_OBSERVER 0: no model (draft A 9; the map entries are stubs) */

int pmap_model_register(int win)
{
    (void)win;
    return 0;
}

void pmap_model_move(int i)
{
    (void)i;
}

void pmap_model_probe(const struct ObsProbe *p)
{
    (void)p;
}

void pmap_model_event(const struct ObsEvent *e)
{
    (void)e;
}

void pmap_model_set_log(void (*line)(void *ctx, const char *text), void *ctx)
{
    (void)line;
    (void)ctx;
}

const PmapModelDiag *pmap_model_diag(void)
{
    static PmapModelDiag z;
    return &z;
}

#endif /* CIV_OBSERVER */
