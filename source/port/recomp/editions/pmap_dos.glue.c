/*
 * pmap_dos.glue.c - the DOS rule set of the map display model (pmap_int.h; extension D6c; claude/port/docs/verify/
 * ext-d1-draft-D.md 14.0..14.6, 6.2, 9.3; draft B 6.2 "map client" and 7.5's last bullet).  Portable C.
 *
 * This is civ64's own part: the pens on the map's shadows, the core's state given to the program's words and questions,
 * the program's drawing calls turned into civ64's drawing, the labels' place in a window of any size, the map element,
 * the zoom layer's source, the blink.  What a square, a city and a unit look like, layer by layer, is the program's own
 * code (root 1AEA:03BA, 0E29 and 0FB3; on the PC-98 2016:046E, 0D36 and 0F12), recompiled from the builder's copies
 * (recomp/editions16.py; pmap_dos.spec.py names the routines).  They are drawn where and when the core draws them:
 * pmap_model.c calls these functions at the core's DrawMapTile, DrawUnit, DrawUnitAt and DrawCityLabels (9.3) and at
 * its DrawTile frames inside AnimateUnitMove and ResolveCombat (14.6).  The core's decisions drive the drawing
 * (DOS-PROFILE.md 0.6 rule 1): its terrain (GetTerrainType), the improvements the player knows
 * (GetKnownTileImprovements), its specials and huts (HasSpecialResource, HasHut), its fog test, its unit choice,
 * the city fields the core reads and its label list.
 *
 * Drawing is area B's model of the DOS driver on a k = 2 port (14.1, Choice B23): a DOS pixel (i, j) of a square at map
 * pixel (sx, sy) covers map pixels (sx + 2i, sy + 2j) and the next.  The port's origin carries the position's parity
 * (pen_at), so every DOS position starts at the core's map pixel.  Every primitive is clipped to the shadow.
 *
 * The map element (draft B 6.2; D 17 B-2): Wn_dos, the DOS rule set's shadow of the map window's client, composed
 * on the A canvas at the client's position, compose scale 1 (it is at map pixels), clipped to the client's
 * visible region less what is drawn on the screen over the windows (an open menu's popups and the move or size
 * outline: pmap_screen_exclusions), set at every core present when anything of it changed (pmap_dos_present).
 *
 * Extension D6d (draft D 14.9, 6.2, 14.7): the zoom layer's DOS source.  The ring's squares and labels on G_dos
 * (pmap_dos_ring_square, pmap_dos_ring_label: the same drawing with a k = 1 pen, one DOS pixel per G_dos pixel, so
 * that the layer's m = 2 s_l maps a DOS pixel to k x k host pixels at -1); M_dos, the in-view source: Wn_dos over
 * P_dos inside the map window's visible region, at map pixels, filled at every core present in every profile
 * (pmap_dos_inview_present: only the rows that changed, their damage on the layer only while it shows the DOS
 * profile); the play palette as XRGB (pmap_dos_xrgb: pdos_play_rgb8 of the A DAC, converted again when the play
 * palette's generation changes, i.e. at each step of CyclePaletteColors 1208:22B7's entry probe).
 *
 * Extension MZS (draft D 6.2 "Sizes"): P_dos or Wn_dos of another size than the client gives the pixels it has, the
 * overlap at the same client coordinates; a pixel neither has keeps M_dos's previous one (DOS black only where M_dos
 * never had one), so an open menu or dialog leaves no black block in the layer (md_fill).
 *
 * Extension DBL (pmap_int.h; docs/ext-DBL-record.md): the active unit's square blinks on the DOS game's own clock
 * (dos/pdos_ublink.h).  BlinkActiveUnitUntilInput's entry begins it; its two pictures (the square, then the square and
 * the unit, as the core's hide and show) are drawn once on a scratch copy of P_dos and the DOS clock's one is written
 * over the square of Wn_dos at every core present and tick until the clock's blink ends; P_dos keeps the core's own
 * drawing.
 *
 * P0 (D 1): reads only through the PmapSrc readers (w16q_*) and the DOS store; writes only the shadows' and the
 * canvas's presentation memory; no random number, no emulation write.
 */
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "dos/pdos_assets.h"
#include "dos/pdos_charmap.h"
#include "dos/pdos_compose.h"
#include "dos/pdos_draw.h"
#include "dos/pdos_ega.h"
#include "dos/pdos_glyph.h"
#include "dos/pdos_rdlg.h"            /* extension D7f: the unit stack popup's units */
#include "dos/pdos_reskin.h"
#include "dos/pdos_scn_city.h"          /* extension D7d: the city screen's map hooks */
#include "dos/pdos_shadow.h"
#include "dos/pdos_shapes98.h"          /* OPT-GFX-PC98-04 */
#include "dos/pdos_ui.h"
#include "dos/pdos_ublink.h"            /* extension DBL */
#include "host.h"
#include "pmap_int.h"
#include "present.h"
#include "wl.h"                          /* extension WL */
#include "dosx/pdosx_route.h"            /* MODERN-52: the DOS profile's instances (after the DOS headers) */

#include "../../recomp/editions/pdos_rc.h"

#if CIV_OBSERVER

#ifdef CIV_NO_DOS
static int rc_map(DosCpu *c)
{
    (void)c;
    return DOSC_LOST;
}
static const uint8_t g_text[1] = {0u};
#endif
#ifdef CIV_NO_PC98
static int rc_map98(DosCpu *c)
{
    (void)c;
    return DOSC_LOST;
}
static const uint8_t g_words98[1] = {0u}, g_text98[1] = {0u};
#endif
/*@RECOMP*/

#define OCEAN 10                        /* the core's terrain number (14.0) */
#define LABEL_FONT 1                    /* L23 not settled by the listing (no font set in R:1AEA:0008, 03BA, 0FB3):
                                           area B's font 1 in play (draft B 10.1, inferred) */

static PmapDosDiag g_dd;
static PmapDosRes g_res;
static int g_res_set;
static struct {                         /* the map element last given to pdos_compose (pmap_dos_present) */
    int set;
    PdosElem e;
    int32_t w, h;
} g_el;

/* ---- the art (14.0) ------------------------------------------------------------------------------- */
static const PdosShape *def_shape(int family, int index)
{
    return pdos_assets_status() == PDOS_OK ? pdos_shape(family, index) : NULL;
}

static const PdosPic *def_page2(void)
{
    return pdos_assets_status() == PDOS_OK ? pdos_pic(PDOS_F_SP299_PIC) : NULL;
}

static const PdosPic *def_page3(void)
{
    return pdos_assets_status() == PDOS_OK ? pdos_pic(PDOS_F_SPRITES_PIC) : NULL;
}

static uint16_t def_colour(int table, uint32_t i)
{
    return pdos_assets_status() == PDOS_OK ? pdos_table_u16(table, i) : 0u;
}

void pmap_dos_set_res(const PmapDosRes *r)
{
    memset(&g_res, 0, sizeof g_res);
    g_res_set = r != NULL;
    if (r != NULL) {
        g_res = *r;
    }
}

static const PdosShape *shape(int family, int index)
{
    const PdosShape *s = g_res_set && g_res.shape != NULL ? g_res.shape(family, index) : def_shape(family, index);
    if (s == NULL) {
        g_dd.no_art++;
    }
    return s;
}

static const PdosPic *page2(void)
{
    const PdosPic *p = g_res_set && g_res.page2 != NULL ? g_res.page2() : def_page2();
    if (p == NULL || p->px == NULL || p->w != 320u || p->h != 200u) {
        g_dd.no_art++;
        return NULL;
    }
    return p;
}

static const PdosPic *page3(void)                  /* OPT-GFX-EGA-04 */
{
    const PdosPic *p = g_res_set && g_res.page3 != NULL ? g_res.page3() : def_page3();
    if (p == NULL || p->px == NULL || p->w != 320u || p->h != 200u) {
        g_dd.no_art++;
        return NULL;
    }
    return p;
}

static int ega(void)                                /* OPT-GFX-EGA-04: [D762] == 0 */
{
    return g_res_set && g_res.ega != NULL ? g_res.ega() : pdos_ega_active();
}

static int p98(void)                                /* OPT-GFX-PC98-04: the PC-98 driver's squares */
{
    return g_res_set && g_res.p98 != NULL ? g_res.p98() : pdos_shapes98_store() != NULL && pdos_ega_active();
}

/* the low byte of a civilisation colour word (G#3 and the fill take the low byte) */
static uint8_t colour(int table, int owner)
{
    uint16_t v = g_res_set && g_res.colour != NULL ? g_res.colour(table, (uint32_t)owner)
                                                   : def_colour(table, (uint32_t)owner);
    return (uint8_t)(v & 0xFFu);
}

static void trace(int layer, int step, int32_t x, int32_t y)
{
    if (g_res_set && g_res.trace != NULL) {
        g_res.trace(g_res.ctx, layer, step, x, y);
    }
}

/* ---- the k = 2 port (14.1) ------------------------------------------------------------------------ */
static int g_pk = 2;                    /* extension D6d: the pens' k (1 only inside the DOS ring's calls) */

typedef struct Pen {
    PdosPort p;
    int16_t bx, by;                     /* the DOS position of the map pixel the pen was made for */
    PresentRect bb;                     /* surface pixels the local helpers wrote */
} Pen;

static int32_t odd(int32_t v)
{
    return v % 2 != 0 ? 1 : 0;
}

/* a k = 2 port on `s`, clipped to `clip` (surface coordinates), whose DOS grid starts at the map pixel (sx, sy):
 * the origin is the clip's top-left moved by the position's parity, the largest x and y are the last DOS pixels
 * whose top-left surface pixel lies inside the clip (a block at the right or bottom edge may be cut).  0 when
 * nothing of the clip is on the surface. */
static int pen_at(Pen *pn, PdosSurf *s, const W16Rect *clip, int32_t sx, int32_t sy)
{
    int32_t l = clip->l > 0 ? clip->l : 0;
    int32_t t = clip->t > 0 ? clip->t : 0;
    int32_t r = clip->r < s->w ? clip->r : s->w;
    int32_t b = clip->b < s->h ? clip->b : s->h;
    int32_t ox;
    int32_t oy;
    memset(pn, 0, sizeof *pn);
    if (l >= r || t >= b) {
        return 0;
    }
    /* ---- extension D6d: the k = 1 pen of the DOS ring's canvas G_dos (14.9): (sx, sy) and the surface are in DOS
     * pixels, the port's origin is the clip's top-left ---- */
    if (g_pk == 1) {
        pdos_port_init(&pn->p, s, 1);
        pn->p.ox = (int16_t)l;
        pn->p.oy = (int16_t)t;
        pn->p.maxx = (int16_t)(r - l - 1);
        pn->p.maxy = (int16_t)(b - t - 1);
        pn->p.font = LABEL_FONT;
        pn->bx = (int16_t)(sx - l);
        pn->by = (int16_t)(sy - t);
        return 1;
    }
    /* ---- end of extension D6d ---- */
    ox = l + odd(sx - l);
    oy = t + odd(sy - t);
    if (odd(sx) || odd(sy)) {
        g_dd.odd++;                     /* the core's positions are even (14.1); counted, drawn with the parity */
    }
    pdos_port_init(&pn->p, s, 2);
    pn->p.ox = (int16_t)ox;
    pn->p.oy = (int16_t)oy;
    pn->p.maxx = (int16_t)((r - ox + 1) / 2 - 1);
    pn->p.maxy = (int16_t)((b - oy + 1) / 2 - 1);
    pn->p.font = LABEL_FONT;
    pn->bx = (int16_t)((sx - ox) / 2);  /* exact: sx - ox is even */
    pn->by = (int16_t)((sy - oy) / 2);
    return pn->p.maxx >= 0 && pn->p.maxy >= 0;
}

static void pen_done(Pen *pn)
{
    if (!present_rect_empty(&pn->bb)) {
        pdos_surf_dirty(pn->p.s, pn->bb.l, pn->bb.t, pn->bb.r, pn->bb.b);
        memset(&pn->bb, 0, sizeof pn->bb);
    }
}

/* G#32 DrawSprite of family[index] at the pen's position + (dx, dy), as G#6 (clipped to the port) */
static void sprite(Pen *pn, int layer, int family, int index, int dx, int dy)
{
    const PdosShape *sh = shape(family, index);
    trace(layer, index, pn->bx + dx, pn->by + dy);
    if (sh != NULL) {
        (void)pdos_sprite_clipped(&pn->p, (int16_t)(pn->bx + dx), (int16_t)(pn->by + dy), sh);
    }
}

/* icon `index` */
static void icon(Pen *pn, int layer, int index, int dx, int dy)
{
    sprite(pn, layer, PDOS_SH_ICON, index, dx, dy);
}

/* the 16 x 16 square (x0, y0) of page 2's picture, or of page 3's as the EGA driver holds it, at the pen's position */
static void page_square(Pen *pn, int page, int x0, int y0)
{
    const PdosPic *pic = page == 3 ? page3() : page2();
    int32_t j;
    int32_t i;
    if (pic == NULL) {
        return;
    }
    for (j = 0; j < 16; j++) {
        int32_t yy = pn->by + j;
        /* MODERN-40: the row's pixels inside the port (0 <= pn->bx + i <= maxx) in one call, pdos_put_row: the same
         * stores in the same order (pdos_ega_pic_px reads only the picture) */
        int32_t i0 = pn->bx < 0 ? -(int32_t)pn->bx : 0;
        int32_t i1 = (int32_t)pn->p.maxx - pn->bx + 1 < 16 ? (int32_t)pn->p.maxx - pn->bx + 1 : 16;
        uint8_t row[16];
        if (yy < 0 || yy > pn->p.maxy) {
            continue;
        }
        for (i = i0; i < i1; i++) {
            uint8_t v = pic->px[(size_t)(y0 + j) * 320u + (size_t)(x0 + i)];
            row[i] = page == 3 ? pdos_ega_pic_px(pic, v, x0 + i, y0 + j) : v;
        }
        if (i1 > i0) {
            pdos_put_row(&pn->p, pn->bx + i0, yy, row + i0, i1 - i0, &pn->bb);
        }
    }
    pen_done(pn);
}

/* a fill relative to the pen, inside the port */
static void fill(Pen *pn, int dx, int dy, int w, int h, uint8_t c)
{
    int32_t y;
    int32_t x;
    for (y = pn->by + dy; y < pn->by + dy + h; y++) {
        if (y < 0 || y > pn->p.maxy) {
            continue;
        }
        for (x = pn->bx + dx; x < pn->bx + dx + w; x++) {
            if (x >= 0 && x <= pn->p.maxx) {
                pdos_put(&pn->p, x, y, c, PDOS_OP_STORE, &pn->bb);
            }
        }
    }
    pen_done(pn);
}

/* G#3 RecolourRect (x, y, w, h, old -> nw) relative to the pen, inside the port (w, h > 0) */
static void recolour(Pen *pn, int dx, int dy, int w, int h, uint8_t old, uint8_t nw)
{
    int32_t l = pn->bx + dx;
    int32_t t = pn->by + dy;
    int32_t r = l + w;
    int32_t b = t + h;
    l = l < 0 ? 0 : l;
    t = t < 0 ? 0 : t;
    r = r > pn->p.maxx + 1 ? pn->p.maxx + 1 : r;
    b = b > pn->p.maxy + 1 ? pn->p.maxy + 1 : b;
    if (l < r && t < b) {
        pdos_recolour(&pn->p, (int16_t)l, (int16_t)t, (uint16_t)(r - l), (uint16_t)(b - t), old, nw);
    }
}

/* R:1D05:0A05 outline (x, y) .. (x + w, y + h) inclusive, relative to the pen (its lines clip to the port) */
static void outline(Pen *pn, int dx, int dy, int w, int h, uint8_t c)
{
    pdos_outline(&pn->p, (int16_t)(pn->bx + dx), (int16_t)(pn->by + dy), (int16_t)w, (int16_t)h, c);
}

/* OPT-GFX-PC98-04: the PC-98 program's FillRect 0000:33BA and DrawRect 2243:09B8 (pdos_p98_fill, _frame) at PC-98
 * pixels (dx, dy) from the pen's DOS position, a map pixel each, inside the port */
static void fill98(Pen *pn, int dx, int dy, int w, int h, uint8_t c)
{
    PdosSurf *s = pn->p.s;
    int32_t x0 = 2 * pn->bx + dx;
    int32_t y0 = 2 * pn->by + dy;
    int32_t y;
    int32_t x;
    for (y = y0 < 0 ? 0 : y0; y < y0 + h && y <= 2 * pn->p.maxy + 1; y++) {
        for (x = x0 < 0 ? 0 : x0; x < x0 + w && x <= 2 * pn->p.maxx + 1; x++) {
            int32_t sx = pn->p.ox + x;
            int32_t sy = pn->p.oy + y;
            if (sx >= 0 && sy >= 0 && sx < s->w && sy < s->h) {
                PresentRect r = {sx, sy, sx + 1, sy + 1};
                s->px[(size_t)sy * (size_t)s->stride + (size_t)sx] = c;
                present_rect_union(&pn->bb, &r);
            }
        }
    }
}

/* DrawRect 2243:09B8: (x, y) .. (x + w, y + h), one pixel wide */
static void frame98(Pen *pn, int dx, int dy, int w, int h, uint8_t c)
{
    fill98(pn, dx, dy, w + 1, 1, c);
    fill98(pn, dx, dy + h, w + 1, 1, c);
    fill98(pn, dx + w, dy, 1, h + 1, c);
    fill98(pn, dx, dy, 1, h + 1, c);
}

/* ---- the program's machine ------------------------------------------------------------------------- */
#define DS PDOS_RC_DS
#define CS_MAP 0x1AEAu
#define CS_MAP98 0x1016u                /* (the listing's 2016) */
#define SEG98_TERRAIN 0x5000u           /* the PC-98's far tables: terrain, icons; units (DOS: the visibility) */
#define SEG98_ICON 0x6000u
#define SEG_FAR 0x7000u
#define H_SCREEN 1u                     /* the ports */
#define H_PAGE2 2u
#define H_PAGE3 3u

/* a sprite's handle in the program's tables: the family's place here + 1, the index below it */
static const int g_fams[] = {PDOS_SH_COAST, PDOS_SH_MOUTH, PDOS_SH_RIVER, PDOS_SH_TERRAIN, PDOS_SH_GRASS, PDOS_SH_ICON,
                             PDOS_SH_ROAD, PDOS_SH_RAIL, PDOS_SH_EDGE, PDOS_SH_CITIZEN};
enum { F_COAST, F_MOUTH, F_RIVER, F_TERRAIN, F_GRASS, F_ICON, F_ROAD, F_RAIL, F_EDGE, F_CITIZEN, F_N };
#define HANDLE(f, i) ((uint16_t)((((unsigned)(f) + 1u) << 9) | (unsigned)(i)))

typedef struct MapRun {
    const PmapSrc *s;
    Pen *pn;
    int p98;
    int px, py;                         /* the square's corner on the program's screen */
    int fog;                            /* the core draws the edges of the unknown */
    int drew_box;                       /* the PC-98's city: its first fill and first text were traced */
    int drew_num;
} MapRun;

static uint8_t *g_mem;

static void mw16(uint16_t seg, uint32_t off, int v)
{
    g_mem[((uint32_t)seg << 4) + (off & 0xFFFFu)] = (uint8_t)v;
    g_mem[((uint32_t)seg << 4) + ((off + 1u) & 0xFFFFu)] = (uint8_t)((unsigned)v >> 8);
}

static void put_handles(uint16_t seg, uint32_t off, int fam, int first, int n)
{
    int i;
    for (i = 0; i < n; i++) {
        mw16(seg, off + 2u * (uint32_t)i, HANDLE(fam, first + i));
    }
}

/* what stays: the sprite tables' handles, the ports, the texts.  The PC-98's words lie in the same segment as DOS's, so
 * a change of the program lays them out again */
static void machine_open(int pc98)
{
    static int have;                    /* 1 DOS's words, 2 the PC-98's */
    if (have == pc98 + 1) {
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
        mw16(DS, 0x1BE6u, H_SCREEN);
        mw16(DS, 0x74A4u, SEG98_TERRAIN);
        mw16(DS, 0x74A6u, SEG98_ICON);
        mw16(DS, 0x74A8u, SEG_FAR);
        put_handles(DS, 0xBC7Au, F_COAST, 0, 32);
        put_handles(DS, 0xBCBAu, F_MOUTH, 0, 4);
        put_handles(DS, 0x7ED4u, F_RIVER, 0, 32);
        put_handles(SEG98_TERRAIN, 0x3FE8u, F_TERRAIN, 0, 160);
        put_handles(DS, 0xA3B2u, F_GRASS, 0, 1);
        put_handles(SEG98_ICON, 0x58DCu, F_ICON, 0, 7);
        put_handles(DS, 0x9DA8u, F_ROAD, 0, 8);
        put_handles(DS, 0x9DC8u, F_RAIL, 0, 8);
        put_handles(DS, 0x8A42u, F_EDGE, 0, 4);
        put_handles(DS, 0x7F6Cu, F_CITIZEN, 0, 9);
        mw16(DS, 0x9CF2u, TEXT98_COPY);
        mw16(DS, 0x7D6Eu, 0x7FFF);      /* the label list is the core's: full */
        return;
    }
    if (sizeof g_text > 1u) {
        memcpy(g_mem + DS * 16u + 0x2BA0u, g_text, sizeof g_text);
    }
    mw16(DS, 0x00AAu, H_SCREEN);
    mw16(DS, 0x19E8u, H_PAGE2);
    mw16(DS, 0x19FCu, H_PAGE3);
    mw16(DS, 0x63FAu, SEG_FAR);      /* the visibility table's segment: a byte of it at a time (map_hook) */
    put_handles(DS, 0xD294u, F_COAST, 0, 32);
    put_handles(DS, 0xD2D4u, F_MOUTH, 0, 4);
    put_handles(DS, 0x6DFEu, F_RIVER, 0, 32);
    put_handles(DS, 0xB886u, F_TERRAIN, 0, 160);
    put_handles(DS, 0xB880u, F_GRASS, 0, 1);
    put_handles(DS, 0xD4CEu, F_ICON, 0, 7);
    put_handles(DS, 0xB27Au, F_ROAD, 0, 8);
    put_handles(DS, 0xB29Au, F_RAIL, 0, 8);
    put_handles(DS, 0x7EECu, F_EDGE, 0, 4);
    put_handles(DS, 0x6E96u, F_CITIZEN, 0, 9);
    mw16(DS, 0x6C96u, 0x7FFF);
}

/* ---- the trace's names of the program's calls: the layer by the call's address, a step where there is no sprite ---- */
static int layer_of(const MapRun *q, unsigned at, int fam)
{
    static const struct { uint16_t end; uint8_t layer; } dos[] = {
        {0x0640u, PMAP_DL_OCEAN}, {0x0730u, PMAP_DL_COAST}, {0x0780u, PMAP_DL_MOUTH}, {0x07D4u, PMAP_DL_BASE},
        {0x0800u, PMAP_DL_IRRIGATION}, {0x088Cu, PMAP_DL_RIVER}, {0x099Cu, PMAP_DL_LAND}, {0x0A40u, PMAP_DL_POLLUTION},
        {0x0A80u, PMAP_DL_ROAD}, {0x0AE8u, PMAP_DL_DOT}, {0x0B06u, PMAP_DL_MINE}, {0x0B30u, PMAP_DL_SPECIAL},
        {0x0B56u, PMAP_DL_HUT}, {0x0B6Eu, PMAP_DL_FORTRESS}, {0x0BE0u, PMAP_DL_EDGE}, {0x0E29u, PMAP_DL_CITY},
        {0x0F93u, PMAP_DL_STACK}, {0x0FE8u, PMAP_DL_UNIT}, {0x1004u, PMAP_DL_FORTIFIED}, {0xFFFFu, PMAP_DL_LETTER}};
    static const struct { uint16_t end; uint8_t layer; } pc98[] = {
        {0x0655u, PMAP_DL_OCEAN}, {0x06B7u, PMAP_DL_MOUTH}, {0x06D6u, PMAP_DL_BASE}, {0x0701u, PMAP_DL_IRRIGATION},
        {0x0771u, PMAP_DL_RIVER}, {0x084Eu, PMAP_DL_LAND}, {0x086Fu, PMAP_DL_POLLUTION}, {0x095Du, PMAP_DL_ROAD},
        {0x0987u, PMAP_DL_DOT}, {0x09DBu, PMAP_DL_ROAD}, {0x09FAu, PMAP_DL_MINE}, {0x0A23u, PMAP_DL_SPECIAL},
        {0x0A49u, PMAP_DL_HUT}, {0x0A61u, PMAP_DL_FORTRESS}, {0x0AD0u, PMAP_DL_EDGE}, {0x0D36u, PMAP_DL_CITY},
        {0x0EF1u, PMAP_DL_STACK}, {0x0F5Au, PMAP_DL_UNIT}, {0x0F80u, PMAP_DL_FORTIFIED}, {0xFFFFu, PMAP_DL_LETTER}};
    int i;
    if (fam == F_GRASS) {
        return PMAP_DL_GRASS;
    }
    for (i = 0; at >= (unsigned)(q->p98 ? pc98[i].end : dos[i].end); i++) {
    }
    return q->p98 ? pc98[i].layer : dos[i].layer;
}

/* the city's steps without a sprite (pmap_int.h: 101..106, the PC-98's 111, 115 and 116) */
static int step_of(unsigned at)
{
    return at < 0x0C7Du ? 101 : at < 0x0CACu ? 102 : at < 0x0CE5u ? 103 : at < 0x0D8Du ? 104 : at < 0x0DC2u ? 105 : 106;
}

/* ---- the PC-98's positions: PC-98 pixels, a map pixel each ---- */
/* OPT-GFX-PC98-05: a copy of the pen whose DOS position lies PC-98 pixels (dx, dy) from pn's (an odd value through
 * the origin, as the labels' copy) */
static Pen pen98(const Pen *pn, int dx, int dy)
{
    Pen q = *pn;
    int hx = dx >= 0 ? dx / 2 : -((1 - dx) / 2);       /* floor */
    int hy = dy >= 0 ? dy / 2 : -((1 - dy) / 2);
    q.p.ox = (int16_t)(q.p.ox + (dx - 2 * hx));
    q.p.oy = (int16_t)(q.p.oy + (dy - 2 * hy));
    q.bx = (int16_t)(q.bx + hx);
    q.by = (int16_t)(q.by + hy);
    memset(&q.bb, 0, sizeof q.bb);
    return q;
}

static void text98(const Pen *pn, const uint8_t *s, int dx, int dy, int c)
{
    Pen q = pen98(pn, dx, dy);
    (void)pdos_text_t(&q.p, s, q.bx, q.by, (uint16_t)(PDOS_P98_MAP_DAC + c));
}

/* ---- the program's calls ---------------------------------------------------------------------------- */
static void sprite_hook(MapRun *q, unsigned at, unsigned h, int dx, int dy)
{
    int fam = (int)(h >> 9) - 1;
    int i = (int)(h & 0x1FFu);
    int layer;
    if (fam < 0 || fam >= F_N) {
        return;                         /* no sprite there (and the PC-98's junction patch D:BEF2, which the port has not) */
    }
    layer = layer_of(q, at, fam);
    if (q->p98) {
        Pen p = pen98(q->pn, dx, dy);
        sprite(&p, layer, g_fams[fam], layer == PMAP_DL_RIVER ? i | 16 : i, 0, 0);  /* the store's rivers: 16 + mask */
    } else if (fam == F_RIVER && (i & 15) == 0) {
        trace(layer, i, q->pn->bx, q->pn->by);      /* a river that meets nothing: DOS has no sprite cut for it */
    } else {
        sprite(q->pn, layer, g_fams[fam], i, dx, dy);
    }
}

static const uint8_t *text_at(unsigned off)
{
    return g_mem + DS * 16u + (off & 0xFFFFu);
}

static int map_hook(DosCpu *c, int kind, uint32_t v)
{
    MapRun *q = (MapRun *)c->ctx;
    const PmapSrc *s = q->s;
    Pen *pn = q->pn;
    unsigned at = (unsigned)c->ip - 5u; /* a far call's own address */
    int a[8];
    int r = 0;
    int civ = 0;
    unsigned i;
    if (kind == DOSC_PROBE) {           /* the visibility byte about to be read */
        uint8_t b = q->fog ? s->vis(s, (int16_t)c->bx) : (uint8_t)0xFFu;
        if (q->p98) {
            dosc_w8(c, c->ds, (uint16_t)(c->bx + VIS98), b);
        } else {
            dosc_w8(c, c->es, (uint16_t)(c->bx + VIS), b);
        }
        return 0;
    }
    for (i = 0u; i < 8u; i++) {
        a[i] = (int16_t)dosc_arg(c, DOSC_FAR, i);   /* (a near call has cs pushed before it: every routine here is far) */
    }
    switch (v) {
    /* the core's answers */
    case 0x1AEA134Au:
    case 0x10161382u:
        r = mw_terrain(s, a[0], a[1]);
        break;
    case 0x1AEA15C1u:
    case 0x10161668u:
        r = mw_known(s, a[0], a[1]);
        break;
    case 0x1AEA1836u:
    case 0x101618DAu:
        r = a[0] >= 0 && a[0] <= 11 && mw_special(s, a[1], a[2]);
        break;
    case 0x1AEA1894u:
    case 0x1016194Cu:
        r = mw_hut(s, a[0], a[1], a[2]) != 0;
        break;
    case 0x1AEA1458u:
    case 0x101614A0u:
        r = mw_unit_at(s, a[0], a[1], &civ);
        break;
    case 0x086625F8u:                   /* a pixel of page 2: the core's layered map */
        r = s->px(s, a[1], a[2]);
        break;
    case 0x1DC400BAu:
    case 0x12FF00DAu: {                 /* the city of the square: its record as the program's city 0 */
        uint8_t cr[28];
        int owner;
        r = mw_city_at(s, a[0], a[1]);
        if (r < 0) {
            return DOSC_WAIT;           /* none: the run ends */
        }
        memcpy(cr, s->city(s, r), sizeof cr);
        owner = (int8_t)cr[0x0B];
        if (owner < 0 || owner > 7) {
            return DOSC_WAIT;
        }
        memcpy(g_mem + DS * 16u + (q->p98 ? 0x7FC2u : 0x70ECu), cr, sizeof cr);
        if (q->p98) {
            mw16(DS, 0x1A2Au + 2u * (uint32_t)owner, pdos_shapes98_civ_colour(owner) - PDOS_P98_MAP_DAC);
        } else {
            mw16(DS, 0x1946u + 2u * (uint32_t)owner, colour(PDOS_T_CIV_MAIN_COLOUR, owner));
            mw16(DS, 0x1956u + 2u * (uint32_t)owner, colour(PDOS_T_CIV_SECOND_COLOUR, owner));
        }
        r = 0;
        break;
    }
    /* DOS's drawing */
    case 0x00000784u:                   /* G#3 (port, x, y, w, h, old, new) */
        if (at >= 0x0C00u && at < 0x0E29u) {
            trace(PMAP_DL_CITY, step_of(at), pn->bx + a[1] - q->px, pn->by + a[2] - q->py);
        } else if (at < 0x0C00u) {
            trace(PMAP_DL_POLLUTION, a[5] * 16 + a[6], pn->bx, pn->by);
        } else if (at < 0x11B0u) {
            trace(PMAP_DL_SENTRY, 0, pn->bx, pn->by);
        }
        recolour(pn, a[1] - q->px, a[2] - q->py, a[3], a[4], (uint8_t)a[5], (uint8_t)a[6]);
        break;
    case 0x000007FBu:                   /* G#20 (port, x, y, w, h, port, x, y) */
        trace(layer_of(q, at, -1), a[1], pn->bx + a[6] - q->px, pn->by + a[7] - q->py);
        page_square(pn, a[0] == (int)H_PAGE3 ? 3 : 2, a[1], a[2]);
        break;
    case 0x0000084Du:                   /* G#32 (port, x, y, sprite) */
        sprite_hook(q, at, (uint16_t)a[3], a[1] - q->px, a[2] - q->py);
        break;
    case 0x1DC4009Au:                   /* (icon, x, y) */
        icon(pn, layer_of(q, at, -1), a[0], a[1] - q->px, a[2] - q->py);
        break;
    case 0x00000BFAu:                   /* (port, x, y, w, h, colour) */
        r = layer_of(q, at, -1);
        trace(r, r == PMAP_DL_CITY ? step_of(at) : a[5], pn->bx + a[1] - q->px, pn->by + a[2] - q->py);
        fill(pn, a[1] - q->px, a[2] - q->py, a[3], a[4], (uint8_t)a[5]);
        break;
    case 0x1D050A05u:                   /* (x, y, w, h, colour) */
        if (at < 0x0E29u) {
            trace(PMAP_DL_CITY, step_of(at), pn->bx + a[0] - q->px, pn->by + a[1] - q->py);
        }
        outline(pn, a[0] - q->px, a[1] - q->py, a[2], a[3], (uint8_t)a[4]);
        break;
    case 0x0182005Cu:                   /* (text, x, y, colour) */
        trace(PMAP_DL_CITY, step_of(at), pn->bx + a[1] - q->px, pn->by + a[2] - q->py);
        (void)pdos_text_t(&pn->p, text_at((uint16_t)a[0]), (int16_t)(pn->bx + a[1] - q->px),
                          (int16_t)(pn->by + a[2] - q->py), (uint16_t)a[3]);
        break;
    case 0x01820086u:
        trace(PMAP_DL_LETTER, text_at((uint16_t)a[0])[0], pn->bx + a[1] - q->px, pn->by + a[2] - q->py);
        pdos_text_shadow(&pn->p, text_at((uint16_t)a[0]), (int16_t)(pn->bx + a[1] - q->px),
                         (int16_t)(pn->by + a[2] - q->py), (uint16_t)a[3]);
        break;
    /* the PC-98's */
    case 0x1AC301A0u:                   /* the compiler's stack check: ax bytes of locals */
        dosc_ret(c, DOSC_FAR, 0u);
        c->sp = (uint16_t)(c->sp - c->ax);
        return 0;
    case 0x00DC02B0u:
        sprite_hook(q, at, (uint16_t)a[3], a[1] - q->px, a[2] - q->py);
        break;
    case 0x12FF00AEu: {
        Pen p = pen98(pn, a[1] - q->px, a[2] - q->py);
        icon(&p, layer_of(q, at, -1), a[0], 0, 0);
        break;
    }
    case 0x032101AAu:                   /* (x, y, w, h, colour) */
        if (layer_of(q, at, -1) == PMAP_DL_DOT) {   /* whole DOS pixels, as the ring's k = 1 pen needs them */
            trace(PMAP_DL_DOT, a[4], pn->bx + (a[0] - q->px) / 2, pn->by + (a[1] - q->py) / 2);
            fill(pn, (a[0] - q->px) / 2, (a[1] - q->py) / 2, a[2] / 2, a[3] / 2, (uint8_t)(PDOS_P98_MAP_DAC + a[4]));
            break;
        }
        if (!q->drew_box) {
            q->drew_box = 1;
            trace(PMAP_DL_CITY, 111, pn->bx + (a[0] - q->px) / 2, pn->by + (a[1] - q->py) / 2);
        }
        fill98(pn, a[0] - q->px, a[1] - q->py, a[2], a[3], (uint8_t)(PDOS_P98_MAP_DAC + a[4]));
        break;
    case 0x124309B8u:
        if (at == 0x0CBCu) {
            trace(PMAP_DL_CITY, 116, pn->bx, pn->by);
        }
        frame98(pn, a[0] - q->px, a[1] - q->py, a[2], a[3], (uint8_t)(PDOS_P98_MAP_DAC + a[4]));
        break;
    case 0x03210078u:                   /* (text, x, y, colour) */
        if (!q->drew_num) {
            q->drew_num = 1;
            trace(PMAP_DL_CITY, 115, pn->bx + (a[1] - q->px) / 2, pn->by + (a[2] - q->py) / 2);
        }
        text98(pn, text_at((uint16_t)a[0]), a[1] - q->px, a[2] - q->py, a[3]);
        break;
    case 0x032100AAu:                   /* the text in [9CF2] a pixel right, then in [BBF0] */
        trace(PMAP_DL_LETTER, text_at((uint16_t)a[0])[0], pn->bx + (a[1] - q->px) / 2, pn->by + (a[2] - q->py) / 2);
        text98(pn, text_at((uint16_t)a[0]), a[1] - q->px + 1, a[2] - q->py, text_at(0x9CF2u)[0]);
        text98(pn, text_at((uint16_t)a[0]), a[1] - q->px, a[2] - q->py, text_at(0xBBF0u)[0]);
        break;
    default:                            /* the pointer shown or hidden */
        break;
    }
    c->ax = (uint16_t)r;
    dosc_ret(c, DOSC_FAR, 0u);
    return 0;
}

/* seg:off run with its n word arguments (pushed last to first) at the square whose corner the program's words name */
static void map_run(MapRun *q, unsigned dos, unsigned pc98, const int *arg, int n)
{
    DosCpu c;
    memset(&c, 0, sizeof c);
    c.mem = g_mem;
    c.hook = map_hook;
    c.ctx = q;
    c.ds = c.es = DS;
    c.ss = PDOS_RC_SS;
    c.sp = PDOS_RC_SP;
    while (n > 0) {
        dosc_push(&c, (uint16_t)arg[--n]);
    }
    dosc_enter(&c, q->p98 ? CS_MAP98 : CS_MAP, (uint16_t)(q->p98 ? pc98 : dos), 1);
    (void)(q->p98 ? rc_map98(&c) : rc_map(&c));
    pen_done(q->pn);
}

/* the machine for a call at the square (x, y), which becomes the map's corner */
static void map_open(MapRun *q, const PmapSrc *s, Pen *pn, int x, int y)
{
    memset(q, 0, sizeof *q);
    q->s = s;
    q->pn = pn;
    q->p98 = p98();
    q->px = q->p98 ? MAP_X98 : MAP_X;
    q->py = q->p98 ? MAP_Y98 : MAP_Y;
    machine_open(q->p98);
    if (q->p98) {
        mw16(DS, 0xBEBAu, x);
        mw16(DS, 0xBEDEu, y);
        mw16(DS, 0xBFB0u, s->human);
    } else {
        mw16(DS, 0xD4CCu, x);
        mw16(DS, 0xD75Eu, y);
        mw16(DS, 0xD7EEu, s->human);
        mw16(DS, 0xD762u, !ega());
    }
}

/* ---- one square (14.2) ------------------------------------------------------------------------------ */
static int wrap_x(int x)                    /* WrapMapX 1128:177E: one correction step */
{
    return x < 0 ? x + 80 : (x >= 80 ? x - 80 : x);
}

static int on_map_row(int y)                /* IsOnMap 1110:168F: rows 0..49 */
{
    return y >= 0 && y < 50;
}

void pmap_dos_square(const PmapSrc *s, int x, int y, PdosSurf *dst, int32_t sx, int32_t sy, const W16Rect *clip)
{
    Pen pn;
    MapRun q;
    int arg[2];
    int d;
    if (dst == NULL || !pen_at(&pn, dst, clip, sx, sy)) {
        return;
    }
    g_dd.squares++;
    map_open(&q, s, &pn, x, y);
    for (d = 0; d <= 8; d++) {
        mw16(DS, (q.p98 ? 0x1966u : 0x1882u) + 2u * (uint32_t)d, s->dir_dx[d]);
        mw16(DS, (q.p98 ? 0x19C8u : 0x18E4u) + 2u * (uint32_t)d, s->dir_dy[d]);
    }
    /* Open D3: the program's word is set only around one full redraw; the core's g_mapDrawMode takes its place (the same
     * layers depend on it in ComputeTileAppearanceKey, DrawMapTile) */
    mw16(DS, q.p98 ? 0xC514u : 0xDCFCu, s->draw_mode != 0);
    /* the core's fog decision (1110:065B: not in the city-screen map, draw mode not 2, the human's bit) */
    q.fog = s->city_mode == 0 && s->draw_mode != 2;
    arg[0] = x;
    arg[1] = y;
    map_run(&q, 0x03BAu, 0x046Eu, arg, 2);
}

/* ---- units (14.3) ----------------------------------------------------------------------------------- */
static int domain_of(const PmapSrc *s, int type)       /* the core's g_unitTypes[type] +2 */
{
    const uint8_t *t;
    if (type < 0 || type >= 28) {
        return 0;
    }
    t = s->unit_types + 22 * type + 2;
    return (int16_t)(uint16_t)(t[0] | (t[1] << 8));
}

void pmap_dos_unit(const PmapSrc *s, int civ, int unit, PdosSurf *dst, int32_t sx, int32_t sy, const W16Rect *clip,
                   int which)
{
    uint8_t r[12];
    Pen pn;
    MapRun q;
    int arg[4];
    int type;
    uint32_t rec;
    if (dst == NULL || civ < 0 || civ > 7 || unit < 0 || unit > 127) {
        return;
    }
    memcpy(r, s->unit(s, civ, unit), sizeof r);     /* the core's record has the program's layout */
    type = (int8_t)r[3];
    if (type < 0 || type >= 28 || !pen_at(&pn, dst, clip, sx, sy)) {
        return;
    }
    /* a carried unit is not drawn (the core's DrawUnit 1110:0ECE decides the same): not counted */
    if (!(which == MW_UNIT_STACK && mw_terrain(s, r[1], r[2]) == OCEAN && (r[0] & 1u) && domain_of(s, type) != 2)) {
        g_dd.units++;
    }
    map_open(&q, s, &pn, r[1], r[2]);
    rec = 0x600u * (uint32_t)civ + 12u * (uint32_t)unit;
    if (q.p98) {
        memcpy(g_mem + SEG_FAR * 16u + 0x0CE0u + rec, r, sizeof r);
        mw16(DS, 0x11E6u + 0x24u * (uint32_t)type, domain_of(s, type));
    } else {
        memcpy(g_mem + DS * 16u + 0x81D4u + rec, r, sizeof r);
        mw16(DS, 0x1138u + 0x22u * (uint32_t)type, domain_of(s, type));
    }
    arg[0] = civ;
    arg[1] = unit;
    arg[2] = q.px;
    arg[3] = q.py;
    if (which == MW_UNIT_STACK) {
        map_run(&q, 0x0E29u, 0x0D36u, arg, 2);
    } else {
        map_run(&q, 0x0FB3u, 0x0F12u, arg, 4);
    }
}

/* ---- the move and combat frames (14.6) ------------------------------------------------------------ */
void pmap_dos_sprite(int index, PdosSurf *dst, int32_t x, int32_t y, const W16Rect *clip)
{
    Pen pn;
    if (dst == NULL || index < 0 || index >= 320 || !pen_at(&pn, dst, clip, x, y)) {
        return;
    }
    g_dd.sprites++;
    icon(&pn, PMAP_DL_SPRITE, index, 0, 0);
}

/* ---- labels (14.5) ---------------------------------------------------------------------------------- */
/* The program's numbers in map pixels, two for a DOS pixel.  Its map's edges are its screen's; here the client's stand
 * for them, so the place and the width are formed from the distances to them. */
typedef struct LabelAt {
    int32_t left, down;                 /* the label's place from the square's corner */
    int32_t foot;                       /* no label for a square with less room below its top than this */
    int32_t over;                       /* the room for the text beyond the right edge */
} LabelAt;

static LabelAt label_at(void)
{
    LabelAt a;
    if (p98()) {
        a.left = LAB98_LEFT;
        a.down = LAB98_DOWN;
        a.foot = 400 - LAB98_LAST;      /* the screen's height */
        a.over = LAB98_RIGHT - MAP98_RIGHT;
    } else {
        a.left = 2 * LAB_LEFT;
        a.down = 2 * LAB_DOWN;
        a.foot = 2 * (200 - LAB_LAST);
        a.over = 2 * (LAB_RIGHT - MAP_RIGHT);
    }
    return a;
}

/* the label's map position for the square's corner (sx, sy) and the room for its text in DOS pixels; 0: no label */
static int label_place(int32_t sx, int32_t sy, const W16Rect *edge, int32_t *lx, int32_t *ly, int32_t *maxw)
{
    LabelAt a = label_at();
    int32_t rx = sx - edge->l;
    int32_t w = edge->r - edge->l + a.over - rx;
    if (sy - edge->t + a.foot >= edge->b - edge->t) {
        return 0;
    }
    *lx = edge->l + (rx > a.left ? rx - a.left : 0);
    *ly = sy + a.down;
    w = w >= 0 ? w / 2 : -((1 - w) / 2);
    *maxw = w < -32768 ? -32768 : (w > 32767 ? 32767 : w);
    return 1;
}

/* the label's text (folded, Choice B13) truncated in the label font, and its map position (*lx, *ly); 0: not drawn */
static int label_text(const char *name, int32_t sx, int32_t sy, const W16Rect *edge, uint8_t *buf, size_t cap,
                      int32_t *lx, int32_t *ly)
{
    PdosPort fp;                        /* the font only: widths (R:0182:00EF) */
    int32_t maxw;
    if (!label_place(sx, sy, edge, lx, ly, &maxw)) {
        return 0;
    }
    (void)pdos_fold((const uint8_t *)name, strlen(name), buf, cap);
    memset(&fp, 0, sizeof fp);
    fp.font = LABEL_FONT;
    fp.k = 2u;
    pdos_truncate(&fp, buf, (int16_t)maxw);
    return buf[0] != 0u;
}

int pmap_dos_label_box(const char *name, int32_t sx, int32_t sy, const W16Rect *edge, W16Rect *box)
{
    PdosPort fp;
    uint8_t buf[100];
    int32_t lx = 0;
    int32_t ly = 0;
    int32_t w;
    int32_t h;
    memset(box, 0, sizeof *box);
    if (!label_text(name, sx, sy, edge, buf, sizeof buf, &lx, &ly)) {
        return 0;
    }
    memset(&fp, 0, sizeof fp);
    fp.font = LABEL_FONT;
    fp.k = 2u;
    w = 2 * pdos_text_width(&fp, buf) + (p98() ? 1 : 0);   /* PC-98: its copy one pixel right (root 1321:00AA) */
    h = 2 * (pdos_line_height(LABEL_FONT) + 1);   /* the text and its shadow one DOS row below (R:0182:0086) */
    if (w <= 0 || h <= 2) {
        return 0;
    }
    box->l = (int16_t)lx;
    box->t = (int16_t)ly;
    box->r = (int16_t)(lx + w > 32767 ? 32767 : lx + w);
    box->b = (int16_t)(ly + h > 32767 ? 32767 : ly + h);
    return 1;
}

/* MODERN-37 (pmap_int.h): 0 when no name's box of pmap_dos_label_box at (sx, sy) can meet upd: label_place bounds it
 * (pdos_truncate leaves a text at most maxw DOS pixels wide, or none), so a label far from a square costs no text work
 * (DrawMapTile's flush looks at every label for every square) */
int pmap_dos_label_may_meet(int32_t sx, int32_t sy, const W16Rect *edge, const W16Rect *upd)
{
    int32_t lx;
    int32_t ly;
    int32_t maxw;
    int32_t r;
    int32_t b;
    if (!label_place(sx, sy, edge, &lx, &ly, &maxw)) {
        return 0;
    }
    if (lx < -32768 || lx > 32767 || ly < -32768 || ly > 32767) {
        return 1;                       /* (not reached on a map surface: the whole test decides) */
    }
    r = lx + 2 * maxw + (p98() ? 1 : 0);  /* the box's widest right edge */
    r = r > 32767 ? 32767 : r;
    b = ly + 2 * (pdos_line_height(LABEL_FONT) + 1);
    b = b > 32767 ? 32767 : b;
    return (lx > upd->l ? lx : upd->l) < (r < upd->r ? r : upd->r) &&
           (ly > upd->t ? ly : upd->t) < (b < upd->b ? b : upd->b);
}

void pmap_dos_label(const char *name, int32_t sx, int32_t sy, PdosSurf *dst, const W16Rect *edge, const W16Rect *clip)
{
    uint8_t buf[100];
    int32_t lx = 0;
    int32_t ly = 0;
    Pen pn;
    if (dst == NULL || !label_text(name, sx, sy, edge, buf, sizeof buf, &lx, &ly) || !pen_at(&pn, dst, clip, lx, ly)) {
        return;
    }
    g_dd.labels++;
    trace(PMAP_DL_LABEL, (int)strlen((const char *)buf), pn.bx, pn.by);
    if (p98()) {
        text98(&pn, buf, 1, 0, LAB98_COPY);
        text98(&pn, buf, 0, 0, LAB98_INK);
        return;
    }
    pdos_text_shadow(&pn.p, buf, pn.bx, pn.by, LAB_INK);
}

/* ---- the map element (draft B 6.2; D 6.2, 17 B-2) ------------------------------------------------- */
static void elem_remove(void)
{
    if (g_el.set) {
        pdos_compose_elem_remove(g_el.e.id, PDOS_CV_A);
        g_dd.elem_removes++;
    }
    memset(&g_el, 0, sizeof g_el);
}

void pmap_dos_surface_freed(const PdosSurf *s)
{
    if (g_el.set && g_el.e.s == s) {
        elem_remove();                  /* before the shadow's surface goes */
    }
}

void pmap_dos_present(void)
{
    const PmapMap *m = &pmap_g.map;
    PdosShadow *wn;
    PdosElem e;
    int i;
    int nav = 0;
    /* extension D6fS-a: the A canvas's region (without the popups and windows the DOS graphics hide) */
    const PresentRect *av = pmap_a_vis(m, &nav);
    if (m->hwnd == 0u || !m->shown || m->iconic || m->cw < 1 || m->ch < 1 || nav == 0) {
        elem_remove();                  /* nothing of the client shows */
        return;
    }
    if (nav < 0 || nav > PDOS_CLIP_MAX) {
        g_dd.clip_over++;               /* a visible region of more rectangles than an element keeps */
        elem_remove();
        return;
    }
    wn = pdos_shadow_find(PDOS_SK_WINDOW, m->hwnd, PDOS_RS_DOS);
    if (wn == NULL) {
        elem_remove();                  /* no event has reached the client yet */
        return;
    }
    memset(&e, 0, sizeof e);
    e.id = m->hwnd;
    e.canvas = PDOS_CV_A;
    e.s = pdos_shadow_surf(wn);
    e.x = m->cx;
    e.y = m->cy;
    e.k = 1u;                           /* Wn_dos is at map pixels: DOS art at 2x already */
    e.opaque = 1u;                      /* index 0 is the play palette's black */
    e.visible = 1u;
    e.rgb8 = NULL;                      /* the play palette (the A machine's DAC, 5.5) */
    e.nclip = nav;
    for (i = 0; i < nav; i++) {
        e.clip[i] = av[i];
    }
    /* ---- extension D6c: drawn on the screen over the windows (pdos_compose.h PdosElem.excl); extension D6fS-a: the
     * popups the DOS graphics do not hide ---- */
    e.nexcl = pmap_screen_exclusions_a(m, e.excl, PDOS_EXCL_MAX);
    if (g_el.set && g_el.e.id != e.id) {
        elem_remove();
    }
    if (!g_el.set || memcmp(&g_el.e, &e, sizeof e) != 0 || g_el.w != e.s->w || g_el.h != e.s->h) {
        if (pdos_compose_elem_set(&e) == 0) {
            g_el.set = 1;
            memcpy(&g_el.e, &e, sizeof e);  /* the padding too (the memcmp above) */
            g_el.w = e.s->w;
            g_el.h = e.s->h;
            g_dd.elem_sets++;
        } else {
            memset(&g_el, 0, sizeof g_el);
        }
    }
}

/* ---- extension D6d: the DOS ring's squares and labels (14.9), M_dos (6.2) and the play palette (14.7) ---------- */
static struct {                         /* the play palette as XRGB (pmap_dos_xrgb) */
    int set;
    uint32_t gen;
    uint32_t xrgb[256];
} g_pal;

static void blink_reset(void);
static void city_hooks(void);          /* extension D7d */

void pmap_dos_reset(void)
{
    elem_remove();                      /* (a no-op after pdos_compose_reset, which removed every element) */
    memset(&g_dd, 0, sizeof g_dd);
    blink_reset();                      /* extension DBL */
    memset(&g_pal, 0, sizeof g_pal);    /* extension D6d: the palette converted again (a new run's play palette) */
    city_hooks();                       /* extension D7d: pdos_scn_city's map hooks */
}

const PmapDosDiag *pmap_dos_diag(void)
{
    return &g_dd;
}

/* MODERN-52 (pmap_int.h) */
void pmap_dos_unbind(void)
{
    elem_remove();
}

void pmap_dos_rebind(void)
{
    memset(&g_el, 0, sizeof g_el);
    blink_reset();
    memset(&g_pal, 0, sizeof g_pal);
    pmap_dos_inview_free();             /* M_dos taken whole again from the new shadows */
}

void pmap_dos_key(const PmapSrc *s, int x, int y, PmapDosKey *k)
{
    int d;
    int civ = 0;
    int u;
    memset(k, 0, sizeof *k);            /* the padding too: keys are compared whole */
    if ((s->vis(s, x * 50 + y) & (uint8_t)s->viewer_mask) == 0u) {
        k->black = 1u;                  /* DrawTilesToPort mode 0 (1208:1866): FillRect BLACK_BRUSH (7.4) */
        return;
    }
    k->mode = s->draw_mode;
    k->t = (int16_t)mw_terrain(s, x, y);
    k->known = (int16_t)mw_known(s, x, y);
    for (d = 1; d <= 8; d++) {          /* what pmap_dos_square reads, in its own forms (wrapped or not) */
        k->tn[d - 1] = (int16_t)mw_terrain(s, wrap_x(x + s->dir_dx[d]), y + s->dir_dy[d]);
        k->kn[d - 1] = (int16_t)mw_known(s, x + s->dir_dx[d], y + s->dir_dy[d]);
    }
    for (d = 1; d <= 8; d += 2) {
        k->tu[d / 2] = (int16_t)mw_terrain(s, x + s->dir_dx[d], y + s->dir_dy[d]);
        if (((1 << (s->human & 15)) & s->vis(s, wrap_x(x + s->dir_dx[d]) * 50 + y + s->dir_dy[d])) == 0) {
            k->fog |= (uint8_t)(1u << (d / 2));
        }
    }
    k->p2 = (uint8_t)(s->px(s, x, y + 150) & 8u);
    k->special = (uint8_t)(k->t >= 0 && k->t <= 11 && mw_special(s, x, y));
    k->hut = (uint8_t)(mw_hut(s, k->t, x, y) != 0);
    if ((k->known & 1) && k->mode == 0) {
        int ci = mw_city_at(s, x, y);
        if (ci >= 0) {
            uint8_t cr[28];
            int owner;
            memcpy(cr, s->city(s, ci), sizeof cr);
            owner = (int8_t)cr[0x0B];
            if (!(owner < 0 || owner > 7 || (owner != s->human && cr[8] == 0u))) {   /* city()'s skip */
                k->city = 1u;
                k->owner = (int8_t)owner;
                k->size = (int8_t)(owner == s->human ? cr[7] : cr[8]);
                k->cflags = (uint8_t)((cr[6] & 1u) |
                                      ((mw_unit_at(s, x, y, &civ) != -1 || cr[0x1A] != 0xFFu) ? 2u : 0u) |
                                      ((cr[0] & 0x80u) ? 4u : 0u));
            }
        }
    }
    u = mw_top_unit(s, x, y, &civ);
    if (u >= 0 && u <= 127 && civ >= 0 && civ <= 7) {
        uint8_t r[12];
        memcpy(r, s->unit(s, civ, u), sizeof r);
        k->ucivp1 = (uint8_t)(civ + 1);
        k->utype = r[3];
        k->ustat = r[0];
        k->uflags = (uint8_t)(((mw_terrain(s, r[1], r[2]) == OCEAN && (r[0] & 1u) &&
                                domain_of(s, (int8_t)r[3]) != 2) ? 1u : 0u) |
                              (r[10] != 0xFFu ? 2u : 0u) | ((civ == s->human && r[6] != 0xFFu) ? 4u : 0u));
    }
}

void pmap_dos_ring_square(const PmapSrc *s, int x, int y, PdosSurf *dst, int32_t dx, int32_t dy, const W16Rect *clip)
{
    uint32_t sq = g_dd.squares;
    uint32_t un = g_dd.units;
    int civ = 0;
    int u;
    if (dst == NULL) {
        return;
    }
    g_pk = 1;
    /* RedrawMapSquare 1110:1461's two calls as the model draws them (9.3): DrawMapTile (R:1AEA:03BA's layers), then
     * DrawUnitStack's unit through DrawUnit (R:1AEA:0E29 with the stack shadow) */
    pmap_dos_square(s, x, y, dst, dx, dy, clip);
    u = mw_top_unit(s, x, y, &civ);
    if (u != -1) {
        pmap_dos_unit(s, civ, u, dst, dx, dy, clip, MW_UNIT_STACK);
    }
    g_pk = 2;
    g_dd.ring_squares += g_dd.squares - sq;
    g_dd.ring_units += g_dd.units - un;
    g_dd.squares = sq;
    g_dd.units = un;
}

int pmap_dos_ring_label(const char *name, int32_t dx, int32_t dy, PdosSurf *dst, const W16Rect *clip, W16Rect *span)
{
    uint8_t buf[100];
    PdosPort fp;
    Pen pn;
    /* the label's place without the clamp and the truncation (14.5 "In the DOS ring": those belong to the DOS screen's
     * edges) */
    int32_t lx = dx - LAB_LEFT;
    int32_t ly = dy + LAB_DOWN;
    int32_t w;
    int32_t h;
    memset(span, 0, sizeof *span);
    (void)pdos_fold((const uint8_t *)name, strlen(name), buf, sizeof buf);
    if (buf[0] == 0u) {
        return 0;
    }
    memset(&fp, 0, sizeof fp);
    fp.font = LABEL_FONT;
    fp.k = 1u;
    w = pdos_text_width(&fp, buf);
    h = pdos_line_height(LABEL_FONT) + 1;           /* the text and its shadow one row below (R:0182:0086) */
    if (w <= 0 || h <= 1) {
        return 0;
    }
    span->l = (int16_t)lx;
    span->t = (int16_t)ly;
    span->r = (int16_t)(lx + w);
    span->b = (int16_t)(ly + h);
    if (dst != NULL) {
        g_pk = 1;
        if (pen_at(&pn, dst, clip, lx, ly)) {
            g_dd.ring_labels++;
            trace(PMAP_DL_LABEL, (int)strlen((const char *)buf), pn.bx, pn.by);
            pdos_text_shadow(&pn.p, buf, pn.bx, pn.by, LAB_INK);
        }
        g_pk = 2;
    }
    return 1;
}

/* M_dos (6.2): the client's DOS pixels, Wn_dos where the client is visible, P_dos where covered */
static struct {
    uint8_t *px;                        /* w x h DOS indices */
    uint8_t *row;                       /* one row of scratch */
    int32_t w, h;
    int valid;
    const PdosSurf *ws, *ps;            /* Wn_dos's and P_dos's surfaces at the last fill, and their gens */
    uint32_t wgen, pgen;
    int32_t cx, cy;                     /* the map window at the last fill: its client origin and visible region */
    int nvis;
    PresentRect vis[PMAP_VIS_MAX];
    uint32_t cgen;                      /* extension D6fS-a: pdos_r_cover_gen at the last fill */
} g_md;

void pmap_dos_inview_free(void)
{
    if (g_md.px != NULL) {
        host_free(g_md.px);
    }
    if (g_md.row != NULL) {
        host_free(g_md.row);
    }
    memset(&g_md, 0, sizeof g_md);
}

static int md_alloc(int32_t w, int32_t h)
{
    if (g_md.px != NULL && g_md.w == w && g_md.h == h) {
        return 1;
    }
    pmap_dos_inview_free();
    if (w < 1 || h < 1) {
        return 0;
    }
    g_md.px = (uint8_t *)host_alloc((size_t)w * (size_t)h);
    g_md.row = (uint8_t *)host_alloc((size_t)w);
    g_md.w = w;
    g_md.h = h;
    return g_md.px != NULL && g_md.row != NULL;
}

static int md_same_map(const PmapMap *m)
{
    int i;
    if (g_md.cx != m->cx || g_md.cy != m->cy || g_md.nvis != m->nvis || g_md.cgen != pdos_r_cover_gen()) {
        return 0;
    }
    for (i = 0; i < m->nvis && i < PMAP_VIS_MAX; i++) {
        if (g_md.vis[i].l != m->vis[i].l || g_md.vis[i].t != m->vis[i].t || g_md.vis[i].r != m->vis[i].r ||
            g_md.vis[i].b != m->vis[i].b) {
            return 0;
        }
    }
    return 1;
}

/* extension D6fS-a: Wn_dos's row y over [l, r) (client pixels) into row, but not under a closing cover (screen
 * rectangles cov[0..ncov); pdos_reskin.h): the window beneath is being repainted there (an erased square, its drawing in
 * progress), so P_dos's pixels, already in row, stay until the cover is released */
static void ws_run(uint8_t *row, const PdosSurf *ws, const PmapMap *m, int32_t y, int32_t l, int32_t r,
                   const PresentRect *cov, int ncov)
{
    int32_t x = l;
    int32_t sy = y + m->cy;
    while (x < r) {
        int32_t end = x;
        int32_t next = r;
        int k;
        for (k = 0; k < ncov; k++) {
            if (sy >= cov[k].t && sy < cov[k].b && cov[k].l - m->cx <= x && cov[k].r - m->cx > end) {
                end = cov[k].r - m->cx;
            }
        }
        if (end > x) {
            x = end < r ? end : r;
            continue;
        }
        for (k = 0; k < ncov; k++) {
            if (sy >= cov[k].t && sy < cov[k].b && cov[k].l - m->cx > x && cov[k].l - m->cx < next) {
                next = cov[k].l - m->cx;
            }
        }
        memcpy(row + x, ws->px + (size_t)y * (size_t)ws->stride + (size_t)x, (size_t)(next - x));
        x = next;
    }
}

/* M_dos's rows from P_dos ps where covered and Wn_dos ws where the client is visible (NULL: none).  Extension MZS (the
 * user's MZW-8 report: a black block at -1 and +1 under an open menu or dialog with civ64's layout, the port's bitmap
 * one column wider than the client): each surface gives the pixels it has, the overlap at the same client
 * coordinates (as WdwMapProc's WM_PAINT 1208:0332 copies the port); a pixel neither has keeps M_dos's previous one,
 * DOS black where M_dos never had one.  The changed rows' damage on the layer */
static void md_fill(const PmapMap *m, const PdosSurf *ws, const PdosSurf *ps)
{
    PmapState *s = &pmap_g;
    PresentRect bb;
    PresentRect cov[PDOS_R_COVERS];
    int ncov = pdos_r_covers(cov, PDOS_R_COVERS, 1);     /* extension D6fS-a: the closing covers */
    int32_t y;
    int i;
    memset(&bb, 0, sizeof bb);
    for (y = 0; y < m->ch; y++) {
        uint8_t *row = g_md.row;
        uint8_t *dst = g_md.px + (size_t)y * (size_t)g_md.w;
        int32_t a;
        int32_t z;
        if (g_md.valid) {
            memcpy(row, dst, (size_t)m->cw);
        } else {
            memset(row, (int)PMAP_DOS_BLACK, (size_t)m->cw);
        }
        if (ps != NULL && y < ps->h) {
            int32_t n = ps->w < m->cw ? ps->w : m->cw;
            if (n > 0) {
                memcpy(row, ps->px + (size_t)y * (size_t)ps->stride, (size_t)n);
            }
        }
        for (i = 0; ws != NULL && y < ws->h && i < m->nvis && i < PMAP_VIS_MAX; i++) {
            int32_t l = m->vis[i].l - m->cx;
            int32_t r = m->vis[i].r - m->cx;
            if (y < m->vis[i].t - m->cy || y >= m->vis[i].b - m->cy) {
                continue;
            }
            l = l < 0 ? 0 : l;
            r = r > m->cw ? m->cw : r;
            r = r > ws->w ? ws->w : r;
            if (l < r) {
                ws_run(row, ws, m, y, l, r, cov, ncov);   /* extension D6fS-a: not under a closing cover */
            }
        }
        if (g_md.valid && memcmp(row, dst, (size_t)m->cw) == 0) {
            continue;
        }
        for (a = 0; g_md.valid && a < m->cw && row[a] == dst[a]; a++) {
        }
        for (z = m->cw; g_md.valid && z > a && row[z - 1] == dst[z - 1]; z--) {
        }
        if (!g_md.valid) {
            a = 0;
            z = m->cw;
        }
        memcpy(dst + a, row + a, (size_t)(z - a));
        {
            PresentRect c;
            c.l = a;
            c.t = y;
            c.r = z;
            c.b = y + 1;
            present_rect_union(&bb, &c);
        }
    }
    g_md.valid = 1;
    g_md.ws = ws;
    g_md.ps = ps;
    g_md.wgen = ws != NULL ? ws->gen : 0u;
    g_md.pgen = ps != NULL ? ps->gen : 0u;
    g_md.cx = m->cx;
    g_md.cy = m->cy;
    g_md.nvis = m->nvis;
    g_md.cgen = pdos_r_cover_gen();     /* extension D6fS-a */
    for (i = 0; i < m->nvis && i < PMAP_VIS_MAX; i++) {
        g_md.vis[i] = m->vis[i];
    }
    if (!present_rect_empty(&bb)) {
        s->n_dos_fills++;
        if (s->active && s->lprof == PRESENT_PROFILE_DOS && s->view.gen != 0u) {
            pmap_layer_damage_world((int64_t)s->view.xv + bb.l, (int64_t)s->view.yv + bb.t,
                                    (int64_t)s->view.xv + bb.r, (int64_t)s->view.yv + bb.b);
        }
    }
}

void pmap_dos_inview_present(void)
{
    PmapState *s = &pmap_g;
    const PmapMap *m = &s->map;
    PdosShadow *sh;
    PdosSurf *ws;
    PdosSurf *ps;
    if (s->level == 0 || m->hwnd == 0u || m->cw < 1 || m->ch < 1 || pdos_assets_status() != PDOS_OK) {
        pmap_dos_inview_free();             /* taken again whole when the level leaves 0 */
        return;
    }
    sh = pdos_shadow_find(PDOS_SK_WINDOW, m->hwnd, PDOS_RS_DOS);
    ws = sh != NULL ? pdos_shadow_surf(sh) : NULL;
    sh = s->port_bmp != 0u ? pdos_shadow_find(PDOS_SK_BITMAP, s->port_bmp, PDOS_RS_DOS) : NULL;
    ps = sh != NULL ? pdos_shadow_surf(sh) : NULL;
    if ((ws != NULL && (ws->w != m->cw || ws->h != m->ch)) || (ps != NULL && (ps->w != m->cw || ps->h != m->ch))) {
        s->n_dos_port_size++;               /* the overlaps, the rest kept (6.1 "Sizes", extension MZS) */
    }
    if (!md_alloc(m->cw, m->ch)) {
        return;
    }
    if (g_md.valid && md_same_map(m) && ws == g_md.ws && ps == g_md.ps && (ws == NULL || ws->gen == g_md.wgen) &&
        (ps == NULL || ps->gen == g_md.pgen)) {
        return;                             /* nothing of either shadow or of the region changed */
    }
    md_fill(m, ws, ps);
}

int pmap_dos_in_view(int64_t x, int64_t y)
{
    const PmapView *v = &pmap_g.view;
    return g_md.valid && x >= v->xv && x < (int64_t)v->xv + v->cw && y >= v->yv && y < (int64_t)v->yv + v->ch &&
           v->cw == g_md.w && v->ch == g_md.h;
}

uint8_t pmap_dos_m_px(int64_t x, int64_t y)
{
    return g_md.px[(size_t)(y - pmap_g.view.yv) * (size_t)g_md.w + (size_t)(x - pmap_g.view.xv)];
}

int pmap_dos_inview_ready(void)
{
    return g_md.valid && g_md.px != NULL && g_md.w == pmap_g.view.cw && g_md.h == pmap_g.view.ch;
}

int pmap_dos_frame_ok(void)
{
    return pdos_assets_status() == PDOS_OK && pdos_compose_kind() == PDOS_FRAME_A;
}

/* ---- extension D6f: the re-skins over the layer (pmap_int.h) ---- */
int pmap_dos_cover(const PresentLayout *L, PresentRect *host, int max)
{
    PresentRect a[PMAP_COVER_MAX];
    int n = pwl_geo_active() ? pwl_float_rects(a, max < PMAP_COVER_MAX ? max : PMAP_COVER_MAX)   /* extension WL */
                             : pdos_reskin_a_rects(a, max < PMAP_COVER_MAX ? max : PMAP_COVER_MAX);
    int k = 0;
    int i;
    for (i = 0; i < n; i++) {
        present_host_rect(L, &a[i], &host[k]);  /* every host pixel the element's pixels reach */
        if (host[k].r > host[k].l && host[k].b > host[k].t) {
            k++;
        }
    }
    return k;
}

const uint32_t *pmap_dos_xrgb(uint32_t *gen)
{
    uint32_t g = 0u;
    const uint8_t *t = pdos_play_rgb8(pdos_play(), &pdos_ma()->dac, &g);
    if (!g_pal.set || g != g_pal.gen) {
        int i;
        for (i = 0; i < 256; i++) {
            g_pal.xrgb[i] = ((uint32_t)t[3 * i] << 16) | ((uint32_t)t[3 * i + 1] << 8) | t[3 * i + 2];
        }
        g_pal.gen = g;
        g_pal.set = 1;
    }
    *gen = g;
    return g_pal.xrgb;
}

void pmap_test_dos(int prof, int fill)
{
    const PmapMap *m = &pmap_g.map;
    const PmapView *v = &pmap_g.view;
    int32_t x;
    int32_t y;
    pmap_g.force_prof = prof;
    pmap_g.recheck = 1;
    pmap_dos_inview_free();
    if (fill == -2 || !md_alloc(m->cw, m->ch)) {
        return;                             /* no M_dos */
    }
    for (y = 0; y < m->ch; y++) {
        for (x = 0; x < m->cw; x++) {
            int64_t wx = (int64_t)v->xv + x;
            int64_t wy = (int64_t)v->yv + y;
            g_md.px[(size_t)y * (size_t)m->cw + (size_t)x] =
                (uint8_t)(fill >= 0 ? fill : (int)((pmap_fdiv(wx, 2) + 3 * pmap_fdiv(wy, 2)) & 0xFF));
        }
    }
    g_md.valid = 1;
    g_md.cx = m->cx;
    g_md.cy = m->cy;
    g_md.nvis = m->nvis;
    g_md.cgen = pdos_r_cover_gen();     /* extension D6fS-a */
}

/* extension MZS: M_dos filled from ws and ps as at a core present (valid 0: a new M_dos's fill) */
void pmap_test_dos_fill(const PdosSurf *ws, const PdosSurf *ps, int valid)
{
    const PmapMap *m = &pmap_g.map;
    if (!md_alloc(m->cw, m->ch)) {
        return;
    }
    if (!valid) {
        g_md.valid = 0;
    }
    md_fill(m, ws, ps);
}
/* ---- end of extension D6d ---- */

/* ---- extension DBL: the active unit's square on the DOS game's own blink clock (pmap_int.h) ---------------------- */
static struct {
    int on;                             /* a blink of (civ, unit) began and the DOS clock has not ended it */
    int stale;                          /* the pictures to be drawn (again) before the next write */
    int16_t civ, unit;
    PmapBlinkPics p;
} g_bl;
static PmapDosBlinkDiag g_bd;

static void blink_reset(void)
{
    memset(&g_bl, 0, sizeof g_bl);
    memset(&g_bd, 0, sizeof g_bd);
}

void pmap_dos_blink_begin(int civ, int unit)
{
    memset(&g_bl, 0, sizeof g_bl);
    if (civ < 0 || civ > 7 || unit < 0 || unit > 127 || pdos_assets_status() != PDOS_OK) {
        return;                         /* unit 80h: "End of Turn" (pdos_aplay.c); no DOS art: no DOS map */
    }
    g_bl.on = 1;
    g_bl.stale = 1;
    g_bl.civ = (int16_t)civ;
    g_bl.unit = (int16_t)unit;
    g_bd.begins++;
}

void pmap_dos_blink_stale(void)
{
    if (g_bl.on) {
        g_bl.stale = 1;
    }
}

/* the pictures drawn without counting them as the core's drawing (the counters and the test seam's trace kept) */
static void blink_render(void)
{
    PmapDosDiag keep = g_dd;
    void (*tr)(void *ctx, int layer, int step, int32_t x, int32_t y) = g_res.trace;
    g_res.trace = NULL;
    (void)pmap_model_blink_pics(g_bl.civ, g_bl.unit, &g_bl.p);
    g_res.trace = tr;
    g_dd = keep;
    g_bl.stale = 0;
    g_bd.renders++;
}

int pmap_dos_blink_apply(void)
{
    const PdosUb *u = pdos_ub();
    const PmapMap *m = &pmap_g.map;
    const uint8_t *pic;
    PdosShadow *wn;
    PdosSurf *ws;
    PresentRect ch;
    int32_t l;
    int32_t t;
    int32_t r;
    int32_t b;
    int32_t y;
    if (!g_bl.on) {
        return 0;
    }
    if (!u->active || u->civ != g_bl.civ || u->unit != g_bl.unit || u->phase == PDOS_UB_NONE) {
        g_bl.on = 0;                    /* the blink ended (its end drew the core's square: DrawUnit 11C0:11DA) */
        g_bd.stops++;
        return 0;
    }
    if (g_bl.stale) {
        blink_render();
    }
    if (!g_bl.p.ok || m->hwnd == 0u) {
        return 0;
    }
    wn = pdos_shadow_find(PDOS_SK_WINDOW, m->hwnd, PDOS_RS_DOS);
    if (wn == NULL) {
        return 0;
    }
    ws = pdos_shadow_surf(wn);
    pic = u->phase == PDOS_UB_A ? g_bl.p.a : g_bl.p.b;
    /* the flushes' rectangle within the square and the shadow */
    l = g_bl.p.fl.l > g_bl.p.sx ? g_bl.p.fl.l : g_bl.p.sx;
    t = g_bl.p.fl.t > g_bl.p.sy ? g_bl.p.fl.t : g_bl.p.sy;
    r = g_bl.p.fl.r < g_bl.p.sx + PMAP_BLINK_SQ ? g_bl.p.fl.r : g_bl.p.sx + PMAP_BLINK_SQ;
    b = g_bl.p.fl.b < g_bl.p.sy + PMAP_BLINK_SQ ? g_bl.p.fl.b : g_bl.p.sy + PMAP_BLINK_SQ;
    l = l < 0 ? 0 : l;
    t = t < 0 ? 0 : t;
    r = r > ws->w ? ws->w : r;
    b = b > ws->h ? ws->h : b;
    memset(&ch, 0, sizeof ch);
    for (y = t; y < b && l < r; y++) {
        const uint8_t *src = pic + (size_t)(y - g_bl.p.sy) * PMAP_BLINK_SQ + (size_t)(l - g_bl.p.sx);
        uint8_t *dst = ws->px + (size_t)y * (size_t)ws->stride + (size_t)l;
        if (memcmp(dst, src, (size_t)(r - l)) != 0) {
            PresentRect c;
            memcpy(dst, src, (size_t)(r - l));
            c.l = l;
            c.t = y;
            c.r = r;
            c.b = y + 1;
            present_rect_union(&ch, &c);
        }
    }
    if (present_rect_empty(&ch)) {
        return 0;
    }
    pdos_surf_dirty(ws, ch.l, ch.t, ch.r, ch.b);
    g_bd.writes++;
    return 1;
}

const PmapDosBlinkDiag *pmap_dos_blink_diag(void)
{
    return &g_bd;
}
/* ---- end of extension DBL ---- */

/* ---- extension D7d: the DOS city screen's map hooks (pdos_scn_city.h PdosCityMap; R:0D12:0045's squares, units and
 * the reads of its yield and happiness transcription) from the live state (pmap_src_live, inside the observer's
 * guard), at k = 1 into the N page.  Registered at every reset of the model (pmap_dos_reset). ---- */
static void city_clip(const PresentRect *c, W16Rect *w)
{
    w->l = (int16_t)c->l;
    w->t = (int16_t)c->t;
    w->r = (int16_t)c->r;
    w->b = (int16_t)c->b;
}

static int ch_terrain(int x, int y)
{
    return on_map_row(y) ? mw_terrain(pmap_src_live(), wrap_x(x), y) : -1;
}

static int ch_real(int x, int y)
{
    return on_map_row(y) ? mw_real(pmap_src_live(), wrap_x(x), y) : 0;
}

static int ch_special(int x, int y)
{
    return on_map_row(y) ? mw_special(pmap_src_live(), wrap_x(x), y) : 0;
}

static int ch_body(int x, int y)                /* GetBodyId 1110:1D99: g_lpScreenBuffer (x, y + 50) */
{
    const PmapSrc *s = pmap_src_live();
    return on_map_row(y) ? (int)s->px(s, wrap_x(x), y + 50) : 0;
}

static int ch_unit_civ(int x, int y)            /* GetTileUnitCiv 1110:18CE: (x + 160, y) bit 8 set: bits 0..2 */
{
    const PmapSrc *s = pmap_src_live();
    uint8_t v;
    if (!on_map_row(y)) {
        return -1;
    }
    v = s->px(s, wrap_x(x) + 160, y);
    return (v & 8u) ? (int)(v & 7u) : -1;
}

static int ch_unit_at(int x, int y, int *civ)
{
    *civ = -1;
    return on_map_row(y) ? mw_unit_at(pmap_src_live(), wrap_x(x), y, civ) : -1;
}

static int ch_seen(int x, int y)
{
    const PmapSrc *s = pmap_src_live();
    return on_map_row(y) ? (int)s->vis(s, wrap_x(x) * 50 + y) : 0;
}

/* the map's counters stay the map element's and the ring's: the city screen's squares and units are counted by
 * pdos_scn_city (its renders) */
static void ch_square(int x, int y, PdosSurf *dst, int32_t dx, int32_t dy, const PresentRect *clip)
{
    W16Rect c;
    PmapDosDiag keep = g_dd;
    if (!on_map_row(y)) {
        return;
    }
    city_clip(clip, &c);
    g_pk = 1;                                   /* R:1AEA:03BA at DOS pixels (the ring's k = 1 pen, 14.9) */
    pmap_dos_square(pmap_src_live(), wrap_x(x), y, dst, dx, dy, &c);
    g_pk = 2;
    g_dd = keep;
}

static void ch_square_unit(int x, int y, PdosSurf *dst, int32_t dx, int32_t dy, const PresentRect *clip)
{
    W16Rect c;
    PmapDosDiag keep = g_dd;
    if (!on_map_row(y)) {
        return;
    }
    city_clip(clip, &c);
    /* R:1AEA:11D4: the square (03BA), then the top unit R:1AEA:1458 with the stack rule R:1AEA:0E29, as the ring */
    pmap_dos_ring_square(pmap_src_live(), wrap_x(x), y, dst, dx, dy, &c);
    g_dd = keep;
}

static void ch_unit(int civ, int unit, PdosSurf *dst, int32_t dx, int32_t dy, const PresentRect *clip)
{
    W16Rect c;
    PmapDosDiag keep = g_dd;
    city_clip(clip, &c);
    g_pk = 1;
    pmap_dos_unit(pmap_src_live(), civ, unit, dst, dx, dy, &c, MW_UNIT_AT);   /* R:1AEA:0FB3 */
    g_pk = 2;
    g_dd = keep;
}

static void city_hooks(void)
{
    static const PdosCityMap h = {ch_terrain, ch_real, ch_special, ch_body, ch_unit_civ, ch_unit_at, ch_seen,
                                  ch_square, ch_square_unit, ch_unit};
    pdos_city_set_map(&h);
    pdos_rdlg_set_unit(ch_unit);        /* extension D7f: the unit stack popup's shapes (R:0866:2013, SCENES-PLAY 7.19) */
}
/* ---- end of extension D7d ---- */

#else /* CIV_OBSERVER 0: no model (draft A 9; the map entries are stubs) */

void pmap_dos_present(void)
{
}

void pmap_dos_reset(void)
{
}

void pmap_dos_unbind(void)
{
}

void pmap_dos_rebind(void)
{
}

const PmapDosDiag *pmap_dos_diag(void)
{
    static PmapDosDiag z;
    return &z;
}

#endif /* CIV_OBSERVER */
